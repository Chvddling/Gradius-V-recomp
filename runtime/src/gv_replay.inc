// Gradius V: replays of whole games, and what the rank meter shows (host/window.cpp draws both).
//
// Not a header: system.cpp includes it once, after quick_keys.inc, whose helpers it uses. A replay is the machine as it was when a game
// began (packed) and every controller state the game got after that; the emulation is exact, so the same input gives the same game. A
// replay is written by itself when the game is over, when a loop is finished and when a game is given up. Everything here runs on the
// emulation thread at frame boundaries, except packing and writing (quick's worker) and the small public part at the end.
//
// Where the game keeps things (found in the retail US disc, SLUS-20712): scratchpad +4 points to the game block G.
//   G+3 a game is running (0x287560 sets it, 0x287590 clears it)   G+4 & 3: 0 normal, 1 Score Attack, 2 Stage Select   G+1: the title screen's demo   G+10: 0 while GAME OVER shows
//   G+11: 0 while a scene runs, else the scene to load   G+12: scene, 10 to 17 = stage 1 to 8   G+13 area
//   G+0x44: the stage object S   G+0xA0 difficulty, +0xA3 loop, +0xB8 the rank a stage starts from   G+0xD8, +0xF8: the players' scores
//   S+0x170, +0x174 what each player's equipment adds to the rank   S+0x178 rank   S+0x17C rank x difficulty, which the enemies use

namespace gvr {

namespace fs = std::filesystem;

struct Peek {
    const std::uint8_t *at = nullptr;
    bool ok() const { return at != nullptr; }
    std::uint8_t b(std::uint32_t off) const { return at[off]; }
    std::uint32_t w(std::uint32_t off) const { std::uint32_t v; std::memcpy(&v, at + off, 4); return v; }
    float f(std::uint32_t off) const { float v; std::memcpy(&v, at + off, 4); return v; }
};
// `size` bytes at a guest address, in the main memory or the scratchpad (the game block is in the scratchpad, 0x70000040); not ok: no such place
Peek peek_at(std::uint32_t address, std::uint32_t size) {
    Peek p;
    if (address & 3) return p;
    if ((address >> 28) == 7) {
        const std::uint32_t off = address & 0x0FFFFFFFu;
        if (off && off + size <= kScratchpadSize) p.at = g_spr + off;
    } else if (const std::uint32_t off = address & 0x01FFFFFFu; off >= 0x100000u && off + size <= kRamSize) p.at = g_ram + off;
    return p;
}
Peek peek() {
    std::uint32_t at;
    std::memcpy(&at, g_spr + 4, 4);
    return peek_at(at, 0x158);
}
Peek stage_of(const Peek &p) { return peek_at(p.w(0x44), 0x180); }

// ---- packing: raw deflate (ps2/inflate.hpp reads it), made for speed: one look back per position, a Huffman table per block ----

class Packer {
public:
    std::vector<std::uint8_t> out;
    void run(const std::uint8_t *in, std::size_t n) {
        out.reserve(n / 4);
        std::vector<std::uint32_t> head(1u << 15, 0);  // position + 1
        std::vector<std::uint32_t> tokens;             // literal, or length << 16 | distance with the top bit
        tokens.reserve(kBlock + 8);
        std::size_t i = 0;
        while (i < n) {
            std::size_t len = 0, dist = 0;
            if (i + 4 <= n) {
                std::uint32_t v;
                std::memcpy(&v, in + i, 4);
                std::uint32_t &h = head[(v * 2654435761u) >> 17];
                if (h && i - (h - 1) <= 32768) {
                    const std::size_t at = h - 1, most = std::min<std::size_t>(258, n - i);
                    while (len < most && in[at + len] == in[i + len]) ++len;
                    dist = i - at;
                }
                h = static_cast<std::uint32_t>(i + 1);
            }
            if (len >= 4) {
                tokens.push_back(0x80000000u | static_cast<std::uint32_t>(len) << 16 | static_cast<std::uint32_t>(dist - 1));
                i += len;
            } else tokens.push_back(in[i++]);
            if (tokens.size() >= kBlock) { block(tokens, i >= n); tokens.clear(); if (i >= n) { flush(); return; } }
        }
        block(tokens, true);
        flush();
    }

private:
    static constexpr std::size_t kBlock = 1u << 16;
    std::uint64_t bits_ = 0;
    int count_ = 0;
    void put(std::uint32_t v, int n) {
        bits_ |= static_cast<std::uint64_t>(v) << count_;
        count_ += n;
        while (count_ >= 8) { out.push_back(static_cast<std::uint8_t>(bits_)); bits_ >>= 8; count_ -= 8; }
    }
    void flush() { if (count_) { out.push_back(static_cast<std::uint8_t>(bits_)); bits_ = 0; count_ = 0; } }
    static int length_code(int len, int &extra, int &value) {
        static const int base[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
        static const int bits[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
        int c = 28;
        while (base[c] > len) --c;
        extra = bits[c];
        value = len - base[c];
        return c;
    }
    static int distance_code(int d, int &extra, int &value) {  // d is the distance - 1
        if (d < 4) { extra = value = 0; return d; }
        int top = 31 - __builtin_clz(static_cast<unsigned>(d));
        extra = top - 1;
        value = d & ((1 << extra) - 1);
        return 2 * top + ((d >> extra) & 1);
    }
    // code lengths of at most 15 bits, and the codes with their bits turned round (deflate sends them from the top)
    static void codes(std::vector<std::uint32_t> counts, std::vector<std::uint8_t> &len, std::vector<std::uint16_t> &code) {
        const int n = static_cast<int>(counts.size());
        int used = 0;
        for (std::uint32_t c : counts) used += c != 0;
        for (int i = 0; used < 2; ++i) if (!counts[i]) { counts[i] = 1; ++used; }
        for (;;) {
            len.assign(n, 0);
            struct Node { std::uint64_t w; int a, b; };
            std::vector<Node> nodes;
            std::priority_queue<std::pair<std::uint64_t, int>, std::vector<std::pair<std::uint64_t, int>>, std::greater<>> q;
            for (int i = 0; i < n; ++i) { nodes.push_back({counts[i], -1, -1}); if (counts[i]) q.push({counts[i], i}); }
            while (q.size() > 1) {
                const auto a = q.top(); q.pop();
                const auto b = q.top(); q.pop();
                nodes.push_back({a.first + b.first, a.second, b.second});
                q.push({a.first + b.first, static_cast<int>(nodes.size()) - 1});
            }
            int most = 0;
            std::vector<std::pair<int, int>> todo{{q.top().second, 0}};
            while (!todo.empty()) {
                const auto [at, depth] = todo.back();
                todo.pop_back();
                if (at < n) { len[at] = static_cast<std::uint8_t>(std::min(depth, 255)); most = std::max(most, depth); }
                else { todo.push_back({nodes[at].a, depth + 1}); todo.push_back({nodes[at].b, depth + 1}); }
            }
            if (most <= 15) break;
            for (std::uint32_t &c : counts) if (c) c = c / 4 + 1;
        }
        code.assign(n, 0);
        unsigned next = 0;
        for (int l = 1; l <= 15; ++l) {
            next <<= 1;
            for (int i = 0; i < n; ++i) if (len[i] == l) {
                unsigned v = next++, r = 0;
                for (int k = 0; k < l; ++k) { r = r << 1 | (v & 1); v >>= 1; }
                code[i] = static_cast<std::uint16_t>(r);
            }
        }
    }
    void block(const std::vector<std::uint32_t> &tokens, bool last) {
        std::vector<std::uint32_t> lit(286, 0), dis(30, 0);
        int extra, value;
        for (std::uint32_t t : tokens) {
            if (t & 0x80000000u) { ++lit[257 + length_code((t >> 16) & 0x1FF, extra, value)]; ++dis[distance_code(t & 0xFFFF, extra, value)]; }
            else ++lit[t];
        }
        lit[256] = 1;
        std::vector<std::uint8_t> ll, dl;
        std::vector<std::uint16_t> lc, dc;
        codes(lit, ll, lc);
        codes(dis, dl, dc);
        put(last, 1); put(2, 2); put(286 - 257, 5); put(30 - 1, 5); put(19 - 4, 4);
        static const int order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
        for (int o : order) put(o < 16 ? 4 : 0, 3);  // the code lengths 0 to 15 are sent as they are, 4 bits each
        const auto send = [&](int v) { put(static_cast<std::uint32_t>((v & 1) << 3 | (v & 2) << 1 | (v & 4) >> 1 | (v & 8) >> 3), 4); };
        for (std::uint8_t l : ll) send(l);
        for (std::uint8_t l : dl) send(l);
        for (std::uint32_t t : tokens) {
            if (!(t & 0x80000000u)) { put(lc[t], ll[t]); continue; }
            const int c = 257 + length_code((t >> 16) & 0x1FF, extra, value);
            put(lc[c], ll[c]);
            put(static_cast<std::uint32_t>(value), extra);
            const int d = distance_code(t & 0xFFFF, extra, value);
            put(dc[d], dl[d]);
            put(static_cast<std::uint32_t>(value), extra);
        }
        put(lc[256], ll[256]);
    }
};

// ---- what is recorded ----

struct Packed {  // the machine at the start; packed by the worker, read by it when a replay is written (its jobs run in order)
    std::vector<std::uint8_t> raw, z;
    std::uint64_t raw_size = 0, sum = 0;
};
struct Event {
    std::uint32_t frame;
    std::uint8_t port;
    PadSample pad;
};
struct Check { std::uint32_t frame, hash; };

struct Run {
    bool on = false;
    bool first = true;     // the next latch writes down every port
    bool from_save = false;
    std::shared_ptr<Packed> start;
    std::uint64_t began = 0, rtc = 0;
    bool low_lag = false;
    std::vector<Event> events;
    std::vector<Check> checks;
    std::vector<std::uint32_t> marks;  // frames in which the machine was written out (F5, F9): that hands on what waits on the vector path, a little earlier than else
    PadSample last[2];
    GvReplay info;         // stage, loop, score as last seen
};

struct Play {
    bool on = false;
    std::vector<Event> events;
    std::vector<Check> checks;
    std::vector<std::uint32_t> marks;
    std::size_t next = 0, next_check = 0, next_mark = 0;
    std::uint64_t began = 0, end = 0, good = 0;
    bool out_of_step = false;
    std::string path;
    // where the player was
    std::vector<std::uint8_t> back;
    std::uint64_t back_rtc = 0, back_frame = 0;
    Run back_run;
    bool back_active = false;
    int back_loop = 0;
};

Run g_run;
Play g_play;
bool g_active = false;      // G+3 at the last frame
int g_loop = 0;
bool g_want_start = false;  // a game began: the machine is to be written down at the safe point
bool g_want_from_save = false;
bool g_want_end = false;    // the replay that plays is over
int g_tries = 0;
std::map<std::string, Run> g_saved_runs;  // the recording as it was at each quick save of this session
std::mutex g_ask_lock;
std::string g_ask_play;     // a replay the player chose
std::atomic<bool> g_ask_stop{false}, g_asked{false}, g_playing{false}, g_fast{false};
std::mutex g_status_lock;
GvStatus g_status;
int g_lowlag_was = -1;

fs::path folder() { return quick::base_dir() / "replays"; }

std::uint32_t digest(const Peek &p) {
    std::uint64_t h = quick::hash_bytes(p.at, 0x158);
    const Peek s = stage_of(p);
    if (p.b(11) == 0 && s.ok()) h = quick::mix(h, quick::hash_bytes(s.at + 0x140, 0x40));
    return static_cast<std::uint32_t>(h ^ (h >> 32));
}

void look(const Peek &p, GvReplay &r) {
    const int scene = p.b(12);
    if (scene >= 10 && scene <= 17) { r.stage = scene - 9; r.area = p.b(13) + 1; }
    r.loop = p.b(0xA3) + 1;
    r.difficulty = p.b(0xA0);
    r.training = (p.b(4) & 3) == 2;
    r.score_attack = (p.b(4) & 3) == 1;
    r.score = p.w(0xD8);
    r.score2 = p.b(0xAF) ? p.w(0xF8) : 0;
    r.two_players = p.b(0xAE) && p.b(0xAF);
}

const char *build_name() { return "gradius-v-4"; }

template <class T> void add(std::vector<std::uint8_t> &out, const T &v) {
    const auto *b = reinterpret_cast<const std::uint8_t *>(&v);
    out.insert(out.end(), b, b + sizeof v);
}

// Hands the recording as it is now to the worker, which writes the file.
void write_replay(const Run &run, const std::string &why, bool tell, std::uint64_t end) {
    if (!run.on || !run.start) return;
    GvReplay info = run.info;
    info.how = why;
    info.seconds = static_cast<double>(end - run.began) * 1001.0 / 60000.0;
    info.date = quick::stamp();
    char head[640];
    std::snprintf(head, sizeof head,
                  "GVREPLAY 1\nbuild %s\ndate %s\nhow %s\nstage %d\narea %d\nloop %d\ndifficulty %d\ntraining %d\nscoreattack %d\nplayers %d\nscore %u\nscore2 %u\n"
                  "seconds %.2f\nbegan %llu\nend %llu\nrtc %llu\nlowlag %d\nfromsave %d\nevents %zu\nchecks %zu\nmarks %zu\n",
                  build_name(), info.date.c_str(), why.c_str(), info.stage, info.area, info.loop, info.difficulty, info.training ? 1 : 0, info.score_attack ? 1 : 0, info.two_players ? 2 : 1,
                  info.score, info.score2, info.seconds, static_cast<unsigned long long>(run.began), static_cast<unsigned long long>(end),
                  static_cast<unsigned long long>(run.rtc), run.low_lag ? 1 : 0, run.from_save ? 1 : 0, run.events.size(), run.checks.size(), run.marks.size());
    char tail[64];
    std::snprintf(tail, sizeof tail, "_stage%d-%d_loop%d", info.stage, info.area, info.loop);
    const fs::path dir = folder(), file = dir / (info.date + tail + ".gvreplay");
    quick::worker().post([head = std::string(head), events = run.events, checks = run.checks, marks = run.marks, start = run.start, dir, file, why, tell]() {
        std::vector<std::uint8_t> out(head.begin(), head.end());
        char sizes[96];
        std::snprintf(sizes, sizeof sizes, "raw %llu\nsum %016llx\npacked %zu\nEND\n", static_cast<unsigned long long>(start->raw_size), static_cast<unsigned long long>(start->sum), start->z.size());
        out.insert(out.end(), sizes, sizes + std::strlen(sizes));
        for (const Event &e : events) {
            add(out, e.frame);
            add(out, e.port);
            add(out, static_cast<std::uint8_t>(e.pad.connected));
            add(out, e.pad.buttons);
            for (std::uint8_t a : e.pad.axes) add(out, a);
            add(out, e.pad.l2);
            add(out, e.pad.r2);
        }
        for (const Check &c : checks) { add(out, c.frame); add(out, c.hash); }
        for (std::uint32_t m : marks) add(out, m);
        out.insert(out.end(), start->z.begin(), start->z.end());
        std::error_code error;
        fs::create_directories(dir, error);
        fs::path target = file;
        for (int n = 2; fs::exists(target, error) && n < 100; ++n) { target = file; target.replace_extension("." + std::to_string(n) + ".gvreplay"); }
        std::string trouble;
        if (start->z.empty() || !quick::write_whole(target, out.data(), out.size(), trouble)) {
            quick::notice(4, "The replay could not be saved: " + trouble);
            return;
        }
        std::fprintf(stderr, "[gvreplay] saved %s (%s, %s)\n", os::utf8(target.filename()).c_str(), why.c_str(), quick::megabytes(out.size()).c_str());
        if (tell) quick::notice(6, "Replay saved - F4 to watch it");
    });
}

struct File {
    GvReplay info;
    std::map<std::string, std::string> head;
    std::uint64_t num(const char *key, int base = 10) const { const auto it = head.find(key); return it == head.end() ? 0 : std::strtoull(it->second.c_str(), nullptr, base); }
};
bool read_head(std::istream &in, File &f) {
    std::string line;
    if (!std::getline(in, line) || line != "GVREPLAY 1") return false;
    for (int n = 0; n < 64 && std::getline(in, line); ++n) {
        if (line == "END") {
            GvReplay &r = f.info;
            r.date = f.head["date"];
            r.how = f.head["how"];
            r.stage = static_cast<int>(f.num("stage"));
            r.area = static_cast<int>(f.num("area"));
            r.loop = static_cast<int>(f.num("loop"));
            r.difficulty = static_cast<int>(f.num("difficulty"));
            r.training = f.num("training") != 0;
            r.score_attack = f.num("scoreattack") != 0;
            r.two_players = f.num("players") == 2;
            r.score = static_cast<std::uint32_t>(f.num("score"));
            r.score2 = static_cast<std::uint32_t>(f.num("score2"));
            r.seconds = std::strtod(f.head["seconds"].c_str(), nullptr);
            return true;
        }
        const std::size_t space = line.find(' ');
        if (space != std::string::npos) f.head[line.substr(0, space)] = line.substr(space + 1);
    }
    return false;
}

bool load_machine(const std::vector<std::uint8_t> &data) {
    if (!quick::looks_like_state(data)) return false;
    return load_state(data.data(), data.size());
}

void after_jump() {  // the machine is another one now
    g_lowlag_pending = false;
    g_lowlag_seen = 0;
    std::lock_guard<std::mutex> hold(g_pad_lock);
    g_pad_dirty = 15;
}

// true: try again at the next frame
bool play_begin(const std::string &path) {
    File f;
    std::ifstream in(os::path(path), std::ios::binary);
    if (!in || !read_head(in, f)) { quick::notice(4, "This replay cannot be read"); return false; }
    const std::size_t events = f.num("events"), checks = f.num("checks"), marks = f.num("marks"), packed = f.num("packed"), raw = f.num("raw");
    if (events > 50000000 || checks > 5000000 || marks > 1000000 || packed > (256u << 20) || raw > (256u << 20)) { quick::notice(4, "This replay is damaged"); return false; }
    std::vector<std::uint8_t> body(events * 14 + checks * 8 + marks * 4 + packed);
    in.read(reinterpret_cast<char *>(body.data()), static_cast<std::streamsize>(body.size()));
    std::vector<std::uint8_t> machine(raw);
    std::size_t made = 0;
    const char *trouble = nullptr;
    const std::uint8_t *at = body.data() + events * 14 + checks * 8 + marks * 4;
    if (static_cast<std::size_t>(in.gcount()) != body.size() || !inflate_raw(at, packed, machine.data(), machine.size(), &made, &trouble) || made != raw ||
        quick::hash_bytes(machine.data(), machine.size()) != f.num("sum", 16) || !quick::looks_like_state(machine)) {
        quick::notice(4, "This replay is damaged");
        return false;
    }
    if (!g_play.on) {  // (from one replay to the next the place to go back to stays)
        state::Writer w;
        std::string why;
        const quick::Serialized done = quick::serialize(w, why);
        if (done == quick::Serialized::busy && ++g_tries < quick::kTries) return true;
        g_tries = 0;
        if (done != quick::Serialized::done) { quick::notice(4, "Not now: " + why); return false; }
        quick::record_stop();
        g_play.back = std::move(w.out);
        g_play.back_rtc = g_options.rtc_epoch;
        g_play.back_frame = g_frames;
        g_play.back_run = std::move(g_run);
        g_play.back_active = g_active;
        g_play.back_loop = g_loop;
        g_lowlag_was = g_lowlag_force;
    }
    g_run = Run{};
    g_want_start = false;
    g_play.events.clear();
    g_play.checks.clear();
    const std::uint8_t *p = body.data();
    for (std::size_t i = 0; i < events; ++i, p += 14) {
        Event e{};
        std::memcpy(&e.frame, p, 4);
        e.port = p[4] & 1;
        e.pad.connected = p[5] != 0;
        std::memcpy(&e.pad.buttons, p + 6, 2);
        std::memcpy(e.pad.axes, p + 8, 4);
        e.pad.l2 = p[12];
        e.pad.r2 = p[13];
        g_play.events.push_back(e);
    }
    for (std::size_t i = 0; i < checks; ++i, p += 8) {
        Check c;
        std::memcpy(&c.frame, p, 4);
        std::memcpy(&c.hash, p + 4, 4);
        g_play.checks.push_back(c);
    }
    g_play.marks.resize(marks);
    if (marks) std::memcpy(g_play.marks.data(), p, marks * 4);
    g_play.on = true;
    g_play.next = g_play.next_check = g_play.next_mark = 0;
    g_play.good = 0;
    g_play.out_of_step = false;
    g_play.began = f.num("began");
    g_play.end = f.num("end");
    g_play.path = path;
    g_options.rtc_epoch = f.num("rtc");
    g_lowlag_force = f.num("lowlag") ? 1 : 0;
    if (!load_machine(machine)) halt("a replay could not be started");
    after_jump();
    g_active = true;
    g_playing.store(true);
    std::fprintf(stderr, "[gvreplay] playing %s: frames %llu to %llu, %zu inputs, %zu checks\n", os::utf8(os::path(path).filename()).c_str(),
                 static_cast<unsigned long long>(g_play.began), static_cast<unsigned long long>(g_play.end), g_play.events.size(), g_play.checks.size());
    quick::notice(2, "Replay");
    return false;
}

void play_end(bool stopped) {
    if (!g_play.on) return;
    std::fprintf(stderr, "[gvreplay] %s at frame %llu: %llu checks the same%s\n", stopped ? "stopped" : "over", static_cast<unsigned long long>(g_frames),
                 static_cast<unsigned long long>(g_play.good), g_play.out_of_step ? ", then it went another way" : "");
    g_playing.store(false);
    g_fast.store(false);
    g_options.rtc_epoch = g_play.back_rtc;
    g_lowlag_force = g_lowlag_was;
    if (!load_machine(g_play.back)) halt("the game could not go on after the replay");
    after_jump();
    g_run = std::move(g_play.back_run);
    g_run.first = true;
    g_active = g_play.back_active;
    g_loop = g_play.back_loop;
    g_play = Play{};
    quick::notice(2, stopped ? "Replay stopped" : "The replay is over");
}

// ---- called by the frame ----

void pads_hook(PadSample (&pads)[kPads], unsigned &apply) {
    if (g_play.on) {
        apply = 0;
        for (; g_play.next < g_play.events.size() && g_play.events[g_play.next].frame <= g_frames; ++g_play.next) {
            const Event &e = g_play.events[g_play.next];
            pads[e.port] = e.pad;
            apply |= 1u << e.port;
        }
        return;
    }
    if (!g_run.on) return;
    if (g_run.first) apply |= 3u;
    for (int p = 0; p < 2; ++p) {
        if (!(apply & (1u << p)) || (!g_run.first && pads[p] == g_run.last[p])) continue;  // only what the game is given
        g_run.last[p] = pads[p];
        g_run.events.push_back({static_cast<std::uint32_t>(g_frames), static_cast<std::uint8_t>(p), pads[p]});
    }
    g_run.first = false;
}

void publish(const Peek &p) {
    GvStatus s;
    if (p.ok()) {
        const Peek stage = stage_of(p);
        const int scene = p.b(12);
        if (p.b(11) == 0 && scene >= 10 && scene <= 17 && p.b(3) && stage.ok()) {
            static constexpr float kDifficulty[8] = {0.5f, 0.8f, 1.0f, 1.5f, 2.0f, 1.0f, 1.0f, 1.0f};  // the game's table at 0x4058B0
            const float times = kDifficulty[p.b(0xA0) & 7], top = p.b(0xA3) ? 8.0f : 3.0f;
            const float aim = std::min(top, stage.f(0x174) + stage.f(0x170) + p.f(0xB8));
            const float now = stage.f(0x17C);
            if (now >= 0.0f && now <= 8.0f && aim >= 0.0f) {
                s.in_game = true;
                s.rank = now;
                s.rank_top = std::min(8.0f, top * times);
                s.rank_aim = std::min(8.0f, aim * times);
            }
        }
    }
    s.replay = g_play.on;
    if (g_play.on) {
        s.position = static_cast<double>(g_frames - g_play.began) * 1001.0 / 60000.0;
        s.length = static_cast<double>(g_play.end - g_play.began) * 1001.0 / 60000.0;
        s.out_of_step = g_play.out_of_step;
    }
    s.fast = gv_fast();
    std::lock_guard<std::mutex> hold(g_status_lock);
    g_status = s;
}

// Tests without a window: PS2_GV_PLAY=<file>@<frame> starts that replay there; PS2_GV_STOP=<frame> stops it.
void test_keys() {
    static const std::string play = os::env("PS2_GV_PLAY");
    static bool done = false;
    if (play.empty() || done) return;
    const std::size_t at = play.rfind('@');
    if (at == std::string::npos || g_frames < std::strtoull(play.c_str() + at + 1, nullptr, 10)) return;
    done = true;
    gv_replay_play(play.substr(0, at));
}

bool mark_due() { return g_play.next_mark < g_play.marks.size() && g_play.marks[g_play.next_mark] <= g_frames; }

// Every frame, at the end of vblank's work. True when something waits for the safe point (service).
bool tick() {
    if (g_options.netplay_frame) return false;
    test_keys();
    const Peek p = peek();
    publish(p);
    if (g_play.on) {
        if (p.ok() && g_play.next_check < g_play.checks.size() && g_play.checks[g_play.next_check].frame <= g_frames) {
            const Check c = g_play.checks[g_play.next_check++];
            if (!g_play.out_of_step && c.frame == g_frames) {
                if (digest(p) == c.hash) ++g_play.good;
                else {
                    g_play.out_of_step = true;
                    std::fprintf(stderr, "[gvreplay] DIFFERENT at frame %llu after %llu checks\n", static_cast<unsigned long long>(g_frames), static_cast<unsigned long long>(g_play.good));
                }
            }
        }
        if (g_frames >= g_play.end) g_want_end = true;
        return g_want_end || mark_due() || g_asked.load(std::memory_order_relaxed);
    }
    const bool active = p.ok() && p.b(3) != 0 && (g_active || p.b(1) == 0);
    if (active && !g_active) {
        g_want_start = true;
        g_tries = 0;
        g_loop = p.b(0xA3);
    }
    if (g_run.on) {
        if (active) {
            look(p, g_run.info);
            if (g_frames % 60 == 0) g_run.checks.push_back({static_cast<std::uint32_t>(g_frames), digest(p)});
            if (p.b(0xA3) > g_loop) {
                GvReplay &info = g_run.info;
                const int now = info.loop;
                info.loop = g_loop + 1;
                write_replay(g_run, "Loop " + std::to_string(g_loop + 1) + " cleared", true, g_frames);
                info.loop = now;
            }
        } else {
            const bool over = p.ok() && p.b(10) == 0, cleared = p.ok() && !over && g_run.info.training && p.b(1) == 0;
            if (over || cleared || g_frames - g_run.began >= 1200) write_replay(g_run, over ? "Game over" : cleared ? "Stage cleared" : "Quit", true, g_frames);
            g_run = Run{};
            g_saved_runs.clear();
        }
    }
    if (active) g_loop = p.b(0xA3);
    else g_want_start = false;
    g_active = active;
    return g_want_start || g_asked.load(std::memory_order_relaxed);
}

void start_run() {
    state::Writer w;
    std::string why;
    const auto t0 = quick::Clock::now();
    const quick::Serialized done = quick::serialize(w, why);
    if (done == quick::Serialized::busy && ++g_tries < quick::kTries) return;  // again at the next frame
    g_want_start = false;
    if (done != quick::Serialized::done) {
        std::fprintf(stderr, "[gvreplay] this game is not recorded: %s\n", why.c_str());
        return;
    }
    quick::pin_rtc();
    g_run = Run{};
    g_run.on = true;
    g_run.from_save = g_want_from_save;
    g_want_from_save = false;
    g_run.began = g_frames;
    g_run.rtc = g_options.rtc_epoch;
    g_run.low_lag = lowlag_on();
    g_run.start = std::make_shared<Packed>();
    look(peek(), g_run.info);
    g_run.start->raw = std::move(w.out);
    quick::worker().post([start = g_run.start]() {
        start->raw_size = start->raw.size();
        start->sum = quick::hash_bytes(start->raw.data(), start->raw.size());
        Packer packer;
        packer.run(start->raw.data(), start->raw.size());
        start->z = std::move(packer.out);
        std::vector<std::uint8_t>().swap(start->raw);
    });
    std::fprintf(stderr, "[gvreplay] recording a game from frame %llu (the start took %.0f ms)\n", static_cast<unsigned long long>(g_frames),
                 std::chrono::duration<double, std::milli>(quick::Clock::now() - t0).count());
}

// on the emulation thread, at the safe point
void service() {
    while (g_play.on && mark_due()) {  // as in the game that was recorded
        ++g_play.next_mark;
        state::Writer w;
        std::string why;
        quick::serialize(w, why);
    }
    if (g_want_end) {
        g_want_end = false;
        play_end(false);
    }
    if (g_asked.exchange(false)) {
        std::string path;
        {
            std::lock_guard<std::mutex> hold(g_ask_lock);
            path = g_ask_play;
        }
        if (g_ask_stop.exchange(false)) play_end(true);
        else if (!path.empty()) {
            if (play_begin(path)) g_asked.store(true);
            else {
                std::lock_guard<std::mutex> hold(g_ask_lock);
                if (g_ask_play == path) g_ask_play.clear();
            }
        }
    }
    if (g_want_start && !g_play.on) start_run();
}

// the machine was written out while a game is recorded
void written_out() {
    if (g_run.on) g_run.marks.push_back(static_cast<std::uint32_t>(g_frames));
}

// a quick save was made: the recording up to here belongs to it
void saved(const fs::path &file) {
    if (g_run.on) g_saved_runs[os::utf8(file)] = g_run;
}

// a quick save was loaded: the recording goes back with it, or (a save of an earlier session) starts here
void loaded(const fs::path &file) {
    const auto it = g_saved_runs.find(os::utf8(file));
    const Peek p = peek();
    g_active = p.ok() && p.b(3) != 0;
    g_loop = p.ok() ? p.b(0xA3) : 0;
    g_run = Run{};
    if (it != g_saved_runs.end()) {
        g_run = it->second;
        g_run.first = true;
        g_want_start = false;
    } else {
        g_want_start = g_want_from_save = g_active;
        g_tries = 0;
    }
    after_jump();
}

// the program ends: a game that is still going on is kept, if it was more than a few seconds
void finish() {
    std::uint64_t end = g_frames;
    if (g_play.on) {  // what was interrupted for the replay
        g_run = std::move(g_play.back_run);
        end = g_play.back_frame;
    }
    if (g_run.on && end - g_run.began >= 1200) write_replay(g_run, "Quit", false, end);
    g_run = Run{};
}

}  // namespace gvr

// ---- the hitbox ----
//
// The game tests one point of the ship, its position (+0x28), against the circles of shots and enemies and against the walls. The pictures are counted
// by the engine: 0x499638 is one more than the pictures handed in, 0x499630 the pictures shown. At a pad read (the start of a game frame) the ship is
// where the picture handed in last shows it, so the place is kept under that picture's number.

namespace gvr {
struct Ship { std::uint32_t at = 0; std::uint64_t frame = 0; };
Ship g_ships[2];
struct Place { std::uint32_t picture = ~0u; float at[2][2]; };
Place g_places[8];

void note_ships() {
    const std::uint32_t picture = ld32(0x00499638u) - 1u;
    Place &place = g_places[picture & 7u];
    place.picture = picture;
    const Peek p = peek(), stage = p.ok() ? stage_of(p) : Peek{};
    for (int i = 0; i < 2; ++i) {
        place.at[i][0] = place.at[i][1] = -1.0f;
        const Peek ship = g_ships[i].at ? peek_at(g_ships[i].at, 0x17C) : Peek{};
        if (!stage.ok() || p.b(11) != 0 || !p.b(3) || !ship.ok() || g_ships[i].frame + 4 < g_frames || g_ships[i].frame > g_frames || ship.b(0x104) != 4) continue;
        // the play field on the screen: 7.7256 points across and 7.2117 down for one unit, the camera follows upwards (stage +0x14C)
        const float x = 320.0f + 7.7256f * ship.f(0x28), y = 224.0f - 7.2117f * (ship.f(0x2C) - stage.f(0x14C));
        if (!(x >= 0.0f && x <= 640.0f && y >= 0.0f && y <= 448.0f)) continue;
        place.at[i][0] = x / 640.0f;
        place.at[i][1] = y / 448.0f;
    }
}
std::atomic<bool> g_yellow{os::env("PS2_GV_YELLOW") == "1"}, g_player_fast{false};
std::atomic<std::uint32_t> g_dot{0};
}  // namespace gvr

void gv_ship(Cpu &c) {
    if (snapshot::speculating() || g_spr[0x14]) return;  // (stage 2 and 8 play an earlier self in a second pass)
    const std::uint32_t at = c.r[4].w[0];
    const gvr::Peek ship = gvr::peek_at(at, 0x17C);
    if (ship.ok() && ship.b(0x11) < 2) gvr::g_ships[ship.b(0x11)] = {at, g_frames};
}
void gv_marks(float (&mark)[2][2]) {
    const std::uint32_t shown = ld32(0x00499630u);
    const gvr::Place &place = gvr::g_places[shown & 7u];
    if (place.picture == shown) std::memcpy(mark, place.at, sizeof mark);
}
void gv_set_yellow_shots(bool on) { gvr::g_yellow.store(on, std::memory_order_relaxed); }
bool gv_yellow_shots() { return gvr::g_yellow.load(std::memory_order_relaxed); }
void gv_set_hitbox(bool on, std::uint32_t rgba) { gvr::g_dot.store(on ? rgba : 0u, std::memory_order_relaxed); }
std::uint32_t gv_hitbox() { return gvr::g_dot.load(std::memory_order_relaxed); }
void gv_fast(bool on) { gvr::g_player_fast.store(on, std::memory_order_relaxed); }
bool gv_fast() { return gvr::g_player_fast.load(std::memory_order_relaxed) || gv_replay_fast(); }

GvStatus gv_status() {
    std::lock_guard<std::mutex> hold(gvr::g_status_lock);
    return gvr::g_status;
}
bool gv_replay_playing() { return gvr::g_playing.load(std::memory_order_relaxed); }
void gv_replay_fast(bool on) { gvr::g_fast.store(on, std::memory_order_relaxed); }
bool gv_replay_fast() { return gvr::g_fast.load(std::memory_order_relaxed) && gv_replay_playing(); }
void gv_replay_play(const std::string &path) {
    {
        std::lock_guard<std::mutex> hold(gvr::g_ask_lock);
        gvr::g_ask_play = path;
    }
    gvr::g_ask_stop.store(false);
    gvr::g_asked.store(true);
}
void gv_replay_stop() {
    gvr::g_ask_stop.store(true);
    gvr::g_asked.store(true);
}
std::vector<GvReplay> gv_replays() {
    std::vector<GvReplay> all;
    std::error_code error;
    for (std::filesystem::directory_iterator it(gvr::folder(), error), end; !error && it != end; it.increment(error)) {
        if (it->path().extension() != ".gvreplay") continue;
        std::ifstream in(it->path(), std::ios::binary);
        gvr::File f;
        if (!in || !gvr::read_head(in, f)) continue;
        f.info.path = os::utf8(it->path());
        all.push_back(std::move(f.info));
    }
    std::sort(all.begin(), all.end(), [](const GvReplay &a, const GvReplay &b) { return a.date != b.date ? a.date > b.date : a.path > b.path; });
    return all;
}
bool gv_replay_delete(const std::string &path) {
    const std::filesystem::path file = os::path(path);
    std::error_code error;
    return file.extension() == ".gvreplay" && std::filesystem::remove(file, error);
}
