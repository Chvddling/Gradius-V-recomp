// Gradius V: the player's save states. Up to kGvMaxSaves, each with a name; made only from the menu's Save states page, never over another one.
// One of them is the "load button's": the one saved or loaded last. It is kept unpacked in the memory, so that the button gives it back at once.
//
// Not a header: system.cpp includes it once, after gv_replay.inc. A file is a few lines of text (as a replay's) and the packed machine. Saving and
// loading run on the emulation thread at the frame boundary; the list belongs to all threads (g_lock); files are written, renamed and
// deleted by quick's worker, whose jobs run in order, so a name given while the file is still being written is not lost.

namespace gvs {

namespace fs = std::filesystem;
using Bytes = std::vector<std::uint8_t>;

std::mutex g_lock;                    // g_list, g_listed, g_ask*, g_active*, g_data*
std::vector<GvSave> g_list;           // the newest first
bool g_listed = false;
std::string g_active;                 // the load button's: a path, "" when there is none
std::shared_ptr<const Bytes> g_data;  // its machine, unpacked
std::string g_data_of;                // whose g_data is
bool g_ask_save = false, g_ask_load = false;
std::string g_ask_path;
std::atomic<bool> g_busy{false};      // something is asked for and not answered yet
int g_tries = 0;

fs::path folder() { return quick::base_dir() / "savestates"; }

std::string clean(const std::string &name) {  // one line, no control characters, at most kGvSaveName letters
    std::string out;
    std::size_t letters = 0;
    for (std::size_t i = 0; i < name.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(name[i]);
        if ((c & 0xC0) != 0x80) {
            if (c < 32 || c == 127) continue;
            if (letters == kGvSaveName) break;
            ++letters;
        }
        out += name[i];
    }
    const std::size_t a = out.find_first_not_of(' '), b = out.find_last_not_of(' ');
    return a == std::string::npos ? std::string() : out.substr(a, b - a + 1);
}

std::string default_name(const GvSave &s) {
    if (!s.in_game) return "Menu";
    std::string name = "Stage " + std::to_string(s.stage) + "-" + std::to_string(s.area);
    if (s.loop > 1) name += " loop " + std::to_string(s.loop);
    return name;
}

std::string head_of(const GvSave &s) {
    char numbers[256];
    std::snprintf(numbers, sizeof numbers, "stage %d\narea %d\nloop %d\ndifficulty %d\ntraining %d\nscoreattack %d\ningame %d\nscore %u\n", s.stage, s.area, s.loop, s.difficulty,
                  s.training ? 1 : 0, s.score_attack ? 1 : 0, s.in_game ? 1 : 0, s.score);
    return "GVSAVE 1\nname " + s.name + "\ndate " + s.date + "\n" + numbers;
}

using Head = std::map<std::string, std::string>;
std::uint64_t num(const Head &h, const char *key, int base = 10) {
    const auto it = h.find(key);
    return it == h.end() ? 0 : std::strtoull(it->second.c_str(), nullptr, base);
}
bool read_head(std::istream &in, GvSave &s, Head &h) {
    std::string line;
    if (!std::getline(in, line) || line != "GVSAVE 1") return false;
    for (int n = 0; n < 64 && std::getline(in, line); ++n) {
        if (line == "END") {
            s.name = h["name"];
            s.date = h["date"];
            s.stage = static_cast<int>(num(h, "stage"));
            s.area = static_cast<int>(num(h, "area"));
            s.loop = static_cast<int>(num(h, "loop"));
            s.difficulty = static_cast<int>(num(h, "difficulty"));
            s.training = num(h, "training") != 0;
            s.score_attack = num(h, "scoreattack") != 0;
            s.in_game = num(h, "ingame") != 0;
            s.score = static_cast<std::uint32_t>(num(h, "score"));
            return true;
        }
        const std::size_t space = line.find(' ');
        if (space != std::string::npos) h[line.substr(0, space)] = line.substr(space + 1);
    }
    return false;
}

bool is_old(const std::string &path) { return path.size() > 6 && path.compare(path.size() - 6, 6, ".state") == 0; }  // a quick save of an earlier version (F5)

std::shared_ptr<const Bytes> unpack(const std::string &path) {
    auto data = std::make_shared<Bytes>();
    if (is_old(path)) {
        if (!quick::read_whole(os::path(path), *data)) return nullptr;
    } else {
        std::ifstream in(os::path(path), std::ios::binary);
        GvSave s;
        Head h;
        if (!in || !read_head(in, s, h)) return nullptr;
        const std::size_t raw = num(h, "raw"), packed = num(h, "packed");
        if (raw > (256u << 20) || packed > (256u << 20)) return nullptr;
        Bytes z(packed);
        in.read(reinterpret_cast<char *>(z.data()), static_cast<std::streamsize>(packed));
        data->resize(raw);
        std::size_t made = 0;
        const char *trouble = nullptr;
        if (static_cast<std::size_t>(in.gcount()) != packed || !inflate_raw(z.data(), packed, data->data(), raw, &made, &trouble) || made != raw ||
            quick::hash_bytes(data->data(), raw) != num(h, "sum", 16)) return nullptr;
    }
    if (!quick::looks_like_state(*data)) return nullptr;
    return data;
}

bool write_file(const GvSave &s, const Bytes &raw, std::string &why) {
    gvr::Packer packer;
    packer.run(raw.data(), raw.size());
    char sizes[96];
    std::snprintf(sizes, sizeof sizes, "raw %zu\nsum %016llx\npacked %zu\nEND\n", raw.size(), static_cast<unsigned long long>(quick::hash_bytes(raw.data(), raw.size())), packer.out.size());
    const std::string head = head_of(s) + sizes;
    Bytes out(head.begin(), head.end());
    out.insert(out.end(), packer.out.begin(), packer.out.end());
    std::error_code error;
    fs::create_directories(folder(), error);
    if (!quick::write_whole(os::path(s.path), out.data(), out.size(), why)) return false;
    std::fprintf(stderr, "[saves] %s written (%s)\n", os::utf8(os::path(s.path).filename()).c_str(), quick::megabytes(out.size()).c_str());
    return true;
}

fs::path active_file() { return folder() / "load_button.txt"; }
void keep_active(const std::string &path) {  // (g_lock is held) written down for the next start
    if (g_active == path) return;
    g_active = path;
    quick::worker().post([path]() {
        const std::string name = os::utf8(os::path(path).filename()) + "\n";
        std::error_code error;
        fs::create_directories(folder(), error);
        std::string why;
        quick::write_whole(active_file(), reinterpret_cast<const std::uint8_t *>(name.data()), name.size(), why);
    });
}

void sort_list() {
    std::stable_sort(g_list.begin(), g_list.end(), [](const GvSave &a, const GvSave &b) { return a.date > b.date; });
}

void read_list() {  // (g_lock is held) once: from then on the list is kept in step with what is done here
    if (g_listed) return;
    g_listed = true;
    std::error_code error;
    for (fs::directory_iterator it(folder(), error), end; !error && it != end; it.increment(error)) {
        if (it->path().extension() != ".gvsave") continue;
        std::ifstream in(it->path(), std::ios::binary);
        GvSave s;
        Head h;
        if (!in || !read_head(in, s, h)) continue;
        s.path = os::utf8(it->path());
        g_list.push_back(std::move(s));
    }
    for (const fs::path &file : quick::quick_states()) {
        GvSave s;
        s.path = os::utf8(file);
        s.date = os::utf8(file.filename()).substr(6, 19);
        s.name = "Old quick save";
        s.in_game = false;
        g_list.push_back(std::move(s));
    }
    sort_list();
    std::ifstream in(active_file());
    std::string name;
    if (in && std::getline(in, name) && !name.empty())
        for (const GvSave &s : g_list) if (os::utf8(os::path(s.path).filename()) == name) g_active = s.path;
}

// the program has started: the load button's state is unpacked in the background, so that its first press is as quick as the others
void begin() {
    std::lock_guard<std::mutex> hold(g_lock);
    read_list();
    if (g_active.empty()) return;
    quick::worker().post([path = g_active]() {
        auto data = unpack(path);
        std::lock_guard<std::mutex> again(g_lock);
        if (data && g_active == path && !g_data) { g_data = std::move(data); g_data_of = path; }
    });
}

bool wanted() { return g_busy.load(std::memory_order_relaxed); }

void save() {
    if (gv_replay_playing()) { quick::notice(4, "Stop the replay first"); return; }
    {
        std::lock_guard<std::mutex> hold(g_lock);
        read_list();
        if (g_list.size() >= kGvMaxSaves) { quick::notice(4, "All " + std::to_string(kGvMaxSaves) + " places are taken. Delete one first."); return; }
    }
    state::Writer w;
    std::string why;
    const quick::Serialized done = quick::serialize(w, why);
    if (done == quick::Serialized::busy && ++g_tries < quick::kTries) {
        std::lock_guard<std::mutex> hold(g_lock);
        g_ask_save = true;
        return;
    }
    g_tries = 0;
    if (done != quick::Serialized::done) { quick::notice(4, "Could not save: " + why); return; }
    quick::record_stop();
    GvSave s;
    const gvr::Peek p = gvr::peek();
    if (p.ok()) {
        GvReplay r;
        gvr::look(p, r);
        const int scene = p.b(12);
        s.in_game = p.b(3) != 0 && p.b(1) == 0 && scene >= 10 && scene <= 17;
        s.stage = r.stage; s.area = r.area; s.loop = r.loop; s.difficulty = r.difficulty; s.training = r.training; s.score_attack = r.score_attack;
        s.score = std::max(r.score, r.score2);
    }
    s.date = quick::stamp();
    s.name = default_name(s);
    auto data = std::make_shared<Bytes>(std::move(w.out));
    std::lock_guard<std::mutex> hold(g_lock);
    fs::path file = folder() / (s.date + ".gvsave");
    std::error_code error;
    const auto taken = [&](const fs::path &f) {
        const std::string path = os::utf8(f);
        return fs::exists(f, error) || std::any_of(g_list.begin(), g_list.end(), [&](const GvSave &o) { return o.path == path; });
    };
    for (int n = 2; taken(file); ++n) file = folder() / (s.date + "_" + std::to_string(n) + ".gvsave");
    s.path = os::utf8(file);
    g_list.insert(g_list.begin(), s);
    sort_list();
    g_data = data;
    g_data_of = s.path;
    gvr::saved(file);
    quick::worker().post([s, data]() {
        std::string trouble;
        if (write_file(s, *data, trouble)) return;
        quick::notice(4, "The save state could not be written: " + trouble);
        std::lock_guard<std::mutex> again(g_lock);
        std::erase_if(g_list, [&](const GvSave &o) { return o.path == s.path; });
        if (g_active == s.path) g_active.clear();
    });
    keep_active(s.path);
    std::fprintf(stderr, "[saves] %s saved at frame %llu\n", os::utf8(file.filename()).c_str(), static_cast<unsigned long long>(g_frames));
    quick::notice(1, "Saved: " + s.name);
}

void load(std::string path) {
    if (gv_replay_playing()) { quick::notice(4, "Stop the replay first"); return; }
    std::shared_ptr<const Bytes> data;
    std::string name;
    {
        std::lock_guard<std::mutex> hold(g_lock);
        read_list();
        if (path.empty()) path = g_active;
        for (const GvSave &s : g_list) if (s.path == path) name = s.name;
        if (g_data && g_data_of == path) data = g_data;
    }
    if (path.empty() || name.empty()) { quick::notice(4, "No save state for the load button. F5: make or choose one."); return; }
    if (!data) {
        quick::worker().drain(20000);  // it may still be on its way to the disk
        {
            std::lock_guard<std::mutex> hold(g_lock);
            if (g_data && g_data_of == path) data = g_data;
        }
        if (!data) data = unpack(path);
    }
    if (!data) { quick::notice(4, "This save state cannot be read"); return; }
    state::Writer before;  // to go back to, should the load fail half way
    std::string why;
    if (quick::serialize(before, why) != quick::Serialized::done) before.out.clear();
    try {
        state::Reader r(data->data(), data->size());
        machine_state(r);
    } catch (const std::exception &e) {
        std::fprintf(stderr, "[saves] load failed: %s\n", e.what());
        try {
            if (before.out.empty()) throw std::runtime_error("nothing to go back to");
            state::Reader back(before.out.data(), before.out.size());
            machine_state(back);
            quick::notice(4, "Could not load it; the game goes on where it was");
        } catch (const std::exception &) {
            halt("a save state failed to load and could not be undone");
            quick::notice(4, "The load failed and the game cannot go on");
        }
        return;
    }
    program_after_load();
    apply_patches(false);
    check_program_units();
    g_resumed = true;
    quick::record_stop();
    gvr::loaded(os::path(path));
    {
        std::lock_guard<std::mutex> hold(g_lock);
        g_data = data;
        g_data_of = path;
        keep_active(path);
    }
    std::fprintf(stderr, "[saves] %s loaded (frame %llu)\n", os::utf8(os::path(path).filename()).c_str(), static_cast<unsigned long long>(g_frames));
    quick::notice(2, "Loaded: " + name);
}

// Tests without a window: PS2_GV_SAVES="3000:save,3200:load"
bool test_keys() {
    static std::string todo = os::env("PS2_GV_SAVES");
    if (todo.empty()) return false;
    const std::size_t colon = todo.find(':');
    if (colon == std::string::npos || g_frames < std::strtoull(todo.c_str(), nullptr, 10)) return false;
    static std::uint64_t last = 0;  // a load goes back in time: only frames count that are new
    if (g_frames <= last) return false;
    last = g_frames;
    const std::size_t comma = todo.find(',');
    const std::string what = todo.substr(colon + 1, comma == std::string::npos ? comma : comma - colon - 1);
    todo = comma == std::string::npos ? "" : todo.substr(comma + 1);
    if (what == "save") gv_save_new();
    else gv_save_load("");
    return true;
}

bool tick() {
    test_keys();
    return wanted();
}

void service() {
    if (!g_busy.exchange(false)) return;
    const auto t0 = quick::Clock::now();
    bool want_save, want_load;
    std::string path;
    {
        std::lock_guard<std::mutex> hold(g_lock);
        want_save = std::exchange(g_ask_save, false);
        want_load = std::exchange(g_ask_load, false);
        path = g_ask_path;
    }
    if (want_save) save();
    if (want_load) load(path);
    {
        std::lock_guard<std::mutex> hold(g_lock);
        if (g_ask_save) { g_busy.store(true); return; }  // the machine was busy: at the next frame
    }
    std::fprintf(stderr, "[saves] the game stood still for %.0f ms\n", std::chrono::duration<double, std::milli>(quick::Clock::now() - t0).count());
}

}  // namespace gvs

void gv_save_new() {
    std::lock_guard<std::mutex> hold(gvs::g_lock);
    gvs::g_ask_save = true;
    gvs::g_busy.store(true);
}
void gv_save_load(const std::string &path) {
    std::lock_guard<std::mutex> hold(gvs::g_lock);
    gvs::g_ask_load = true;
    gvs::g_ask_path = path;
    gvs::g_busy.store(true);
}
bool gv_save_busy() { return gvs::wanted(); }
std::vector<GvSave> gv_saves() {
    std::lock_guard<std::mutex> hold(gvs::g_lock);
    gvs::read_list();
    std::vector<GvSave> all = gvs::g_list;
    for (GvSave &s : all) s.active = s.path == gvs::g_active;
    return all;
}
bool gv_save_rename(const std::string &path, const std::string &wish) {
    const std::string name = gvs::clean(wish);
    std::lock_guard<std::mutex> hold(gvs::g_lock);
    for (GvSave &s : gvs::g_list) {
        if (s.path != path) continue;
        if (name.empty() || name == s.name) return false;
        s.name = name;
        if (!gvs::is_old(path)) {
            quick::worker().post([path, name]() {
                std::vector<std::uint8_t> all;
                std::string why;
                const std::string tag = "\nname ";
                const std::filesystem::path file = os::path(path);
                if (quick::read_whole(file, all)) {
                    const auto at = std::search(all.begin(), all.begin() + std::min<std::ptrdiff_t>(64, static_cast<std::ptrdiff_t>(all.size())), tag.begin(), tag.end());
                    const auto from = at + static_cast<std::ptrdiff_t>(tag.size()), to = std::find(from, all.end(), '\n');
                    std::vector<std::uint8_t> out(all.begin(), from);
                    out.insert(out.end(), name.begin(), name.end());
                    out.insert(out.end(), to, all.end());
                    if (quick::write_whole(file, out.data(), out.size(), why)) return;
                }
                quick::notice(4, "The new name could not be written: " + why);
            });
            return true;
        }
        // an old quick save becomes one of the new kind with its name
        s.path = os::utf8(gvs::folder() / (s.date + "_f5.gvsave"));
        if (gvs::g_data_of == path) gvs::g_data_of = s.path;
        if (gvs::g_active == path) gvs::keep_active(s.path);
        quick::worker().post([path, s]() {
            const auto data = gvs::unpack(path);
            std::string why = "it cannot be read";
            if (!data || !gvs::write_file(s, *data, why)) { quick::notice(4, "The new name could not be written: " + why); return; }
            std::error_code error;
            for (const char *with : {"", ".ps2", ".inputs", ".prev.inputs", ".inputs.ps2", ".prev.inputs.ps2"})
                std::filesystem::remove(*with ? quick::with_suffix(os::path(path), with) : os::path(path), error);
        });
        return true;
    }
    return false;
}
bool gv_save_delete(const std::string &path) {
    std::lock_guard<std::mutex> hold(gvs::g_lock);
    const auto it = std::find_if(gvs::g_list.begin(), gvs::g_list.end(), [&](const GvSave &s) { return s.path == path; });
    if (it == gvs::g_list.end()) return false;
    gvs::g_list.erase(it);
    if (gvs::g_data_of == path) { gvs::g_data.reset(); gvs::g_data_of.clear(); }
    if (gvs::g_active == path) gvs::keep_active("");
    quick::worker().post([path]() {
        std::error_code error;
        const std::filesystem::path file = os::path(path);
        std::filesystem::remove(file, error);
        if (error) quick::notice(4, "The save state's file could not be deleted");
        if (gvs::is_old(path))
            for (const char *with : {".ps2", ".inputs", ".prev.inputs", ".inputs.ps2", ".prev.inputs.ps2"}) std::filesystem::remove(quick::with_suffix(file, with), error);
    });
    return true;
}
