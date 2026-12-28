#include "quickmenu.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <utility>

namespace quickmenu {
namespace {

// The font: lines on a grid of 9 x 9 points (x and y 0 to 8), square and wide with cut corners, as arcade machines of 2004 wrote; drawn for this project
// (no font file, no licence to carry). Capitals only: small letters look the same. One letter a line: points "xy" joined by commas, a space lifts the pen.
constexpr const char *kFont[69] = {
    "|",  // space
    "40,45 48,48",  // !
    "30,32 50,52",  // "
    "20,28 60,68 03,83 05,85",  // #
    "80,10,01,03,14,74,85,87,78,08 40,48",  // $
    "80,08 10,21,12,01,10 76,87,78,67,76",  // %
    "88,22,30,51,52,15,07,18,58,84",  // &
    "40,42",  // '
    "60,41,47,68",  // (
    "20,41,47,28",  // )
    "41,47 14,74 22,66 62,26",  // *
    "41,47 14,74",  // +
    "47,39",  // ,
    "14,74",  // -
    "48,48",  // .
    "80,08",  // /
    "10,70,81,87,78,18,07,01,10 62,26",  // 0
    "21,40,48",  // 1
    "00,70,81,83,74,14,05,08,88",  // 2
    "00,70,81,83,74,24 74,85,87,78,08",  // 3
    "10,05,85 62,68",  // 4
    "80,00,04,74,85,87,78,08",  // 5
    "70,10,01,07,18,78,87,85,74,04",  // 6
    "00,80,82,45,48",  // 7
    "10,70,81,83,74,14,03,01,10 14,05,07,18,78,87,85,74",  // 8
    "84,14,03,01,10,70,81,87,78,18",  // 9
    "42,42 47,47",  // :
    "42,42 47,39",  // ;
    "",  // <
    "13,73 16,76",  // =
    "",  // >
    "01,10,70,81,83,74,44,45 48,48",  // ?
    "88,18,07,01,10,70,81,85,45,42,82",  // @
    "08,03,30,80,88 05,85",  // A
    "00,70,81,83,74,04 74,85,87,78,08,00",  // B
    "80,10,01,07,18,88",  // C
    "00,60,82,86,68,08,00",  // D
    "80,00,08,88 04,74",  // E
    "80,00,08 04,74",  // F
    "80,10,01,07,18,88,84,44",  // G
    "00,08 80,88 04,84",  // H
    "40,48",  // I
    "80,87,78,18,07,05",  // J
    "00,08 80,34,04 34,88",  // K
    "00,08,88",  // L
    "08,00,44,80,88",  // M
    "08,00,88,80",  // N
    "10,70,81,87,78,18,07,01,10",  // O
    "08,00,70,81,84,75,05",  // P
    "10,70,81,87,78,18,07,01,10 55,88",  // Q
    "08,00,70,81,83,74,04 44,88",  // R
    "80,10,01,03,14,74,85,87,78,08",  // S
    "00,80 40,48",  // T
    "00,07,18,78,87,80",  // U
    "00,03,48,83,80",  // V
    "00,08,44,88,80",  // W
    "00,88 80,08",  // X
    "00,44,80 44,48",  // Y
    "00,80,08,88",  // Z
    "60,30,38,68",  // [
    "00,88",  // backslash
    "20,50,58,28",  // ]
    "23,40,63",  // ^
    "08,88",  // _
    "30,42",  // `
    "60,40,43,24,45,48,68",  // {
    "40,48",  // |
    "20,40,43,64,45,48,28",  // }
    "05,23,65,83",  // ~
};

constexpr int kEntries = 22;
constexpr Command kCommands[kEntries] = {Command::resume,      Command::saves,    Command::load,     Command::replays,       Command::look,       Command::renderer,
                                         Command::scale,       Command::tex_pack, Command::sharp_2d, Command::deinterlace, Command::bilinear,   Command::overscan,
                                         Command::widescreen,  Command::fullscreen, Command::lobby,   Command::sound, Command::all_stages, Command::rank_meter, Command::view_page, Command::keys, Command::change_keys,
                                         Command::quit};
// the program's key for the same thing, shown dim at the right end of the entry
constexpr const char *kKeys[kEntries] = {"F1", "F5", "", "F4", "F2", "", "", "", "", "", "", "", "", "F11", "", "", "", "F3", "F6", "", "", ""};
constexpr int kTableRows = 10, kTableRowsMin = 6;  // lines of the binding table shown at once (fewer in a low window); the table scrolls
constexpr int kMainPageChars = 48, kKeysPageChars = 64;
constexpr int kRoomForRows = 22;  // the main page's letters are chosen as if it had this many rows, so they stay the same with 14 or 19
constexpr Command kSoundRows[] = {Command::volume, Command::mute, Command::music, Command::mute_background, Command::sound_device, Command::sound_slow};
constexpr int kSoundPageChars = 58;
constexpr int kSoundRowCount = 6;  // and "Back" below them

constexpr Command kViewRows[] = {Command::yellow_shots, Command::hitbox, Command::hitbox_hue, Command::hitbox_saturation, Command::hitbox_brightness, Command::hitbox_transparency};
constexpr int kViewRowCount = 6;

constexpr std::uint32_t rgba(int r, int g, int b, int a) {
    return static_cast<std::uint32_t>(r) | static_cast<std::uint32_t>(g) << 8 | static_cast<std::uint32_t>(b) << 16 | static_cast<std::uint32_t>(a) << 24;
}
// The colours of the game's own menus: white letters that turn blue towards the foot, with a strong blue behind them; the bars are its power meter.
constexpr std::uint32_t kPanel = 0, kFrame = rgba(92, 128, 255, 255), kTitle = rgba(150, 214, 255, 255),
                        kText = rgba(236, 243, 255, 255), kBarText = rgba(255, 255, 255, 255),
                        kDim = rgba(132, 150, 206, 255), kBarDim = rgba(176, 196, 255, 255),
                        kRowHighlight = rgba(58, 62, 140, 170), kCaptureBar = rgba(200, 96, 40, 248),
                        kScrim = rgba(2, 4, 18, 215), kPopupBg = rgba(14, 18, 62, 250), kNavy = rgba(8, 10, 58, 255), kBlue = rgba(22, 74, 246, 255), kGold = rgba(255, 214, 96, 255);
constexpr float kTitleSize = 1.4f;  // times the page's letters

std::uint32_t mix(std::uint32_t a, std::uint32_t b, float t) {
    std::uint32_t out = 0;
    for (int i = 0; i < 32; i += 8) out |= static_cast<std::uint32_t>(static_cast<float>(a >> i & 255u) * (1 - t) + static_cast<float>(b >> i & 255u) * t + 0.5f) << i;
    return out;
}

// letters of UTF-8 text, and its first `most` letters
std::size_t letters_of(const std::string &t) {
    std::size_t n = 0;
    for (const char c : t) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
    return n;
}
std::string cut(const std::string &t, std::size_t most) {
    if (letters_of(t) <= most) return t;
    std::size_t n = 0, i = 0;
    for (; i < t.size(); ++i)
        if ((static_cast<unsigned char>(t[i]) & 0xC0) != 0x80 && n++ == most) break;
    return t.substr(0, i);
}

// How much of each pixel a letter covers, for one size: made once
struct Mask {
    int w = 0, h = 0;
    std::vector<std::uint8_t> cover;
};
constexpr float kCapital = 5.8f;  // font pixels: the height of a letter. 4.5 wide, 6 from one to the next
const Mask &mask_of(int glyph, float unit, bool accent) {
    static std::map<std::pair<int, int>, Mask> made;
    if (made.size() > 1500) made.clear();
    Mask &m = made[{glyph * 2 + (accent ? 1 : 0), static_cast<int>(unit * 16.0f + 0.5f)}];
    if (m.w) return m;
    m.w = static_cast<int>(std::ceil(6.5f * unit)) + 2;
    m.h = static_cast<int>(std::ceil(10.0f * unit)) + 2;
    m.cover.assign(static_cast<std::size_t>(m.w) * m.h, 0);
    struct Line { float ax, ay, bx, by; };
    std::vector<Line> lines;
    const auto point = [&](int x, int y, float &px, float &py) {
        px = 1.0f + unit * (0.55f + static_cast<float>(x) * 0.5f);
        py = 1.0f + unit * (1.1f + static_cast<float>(y) * (kCapital - 0.8f) / 8.0f);
    };
    if (accent) {
        Line l{};
        point(3, -1, l.ax, l.ay);
        point(5, -1, l.bx, l.by);
        lines.push_back(l);
    }
    bool down = false;
    float x = 0, y = 0;
    for (const char *p = kFont[glyph]; *p;) {
        float nx, ny;
        point(p[0] - '0', p[1] - '0', nx, ny);
        if (down) lines.push_back({x, y, nx, ny});
        x = nx;
        y = ny;
        down = p[2] == ',';
        p += p[2] ? 3 : 2;
    }
    const float half = std::max(0.42f * unit, 0.55f);
    const bool left = glyph == '<' - 32, right = glyph == '>' - 32;  // the game's pointers: full triangles
    for (int j = 0; j < m.h; ++j)
        for (int i = 0; i < m.w; ++i) {
            float best = 0;
            const float cx = static_cast<float>(i) + 0.5f, cy = static_cast<float>(j) + 0.5f;
            for (const Line &l : lines) {
                const float dx = l.bx - l.ax, dy = l.by - l.ay, len = dx * dx + dy * dy;
                const float t = len > 0 ? std::clamp(((cx - l.ax) * dx + (cy - l.ay) * dy) / len, 0.0f, 1.0f) : 0.0f;
                const float d = std::hypot(cx - l.ax - t * dx, cy - l.ay - t * dy);
                best = std::max(best, std::clamp(half + 0.5f - d, 0.0f, 1.0f));
            }
            if (left || right) {
                const float wide = 3.6f * unit, tall = 2.5f * unit, mid = 1.0f + unit * (0.7f + kCapital / 2.0f);
                const float from = left ? cx - 1.0f - 0.6f * unit : 1.0f + 4.6f * unit - cx;  // from the tip
                best = std::clamp(std::min({from * tall / wide - std::fabs(cy - mid) + 0.5f, wide - from + 0.5f}), 0.0f, 1.0f);
            }
            m.cover[static_cast<std::size_t>(j) * m.w + i] = static_cast<std::uint8_t>(best * 255.0f + 0.5f);
        }
    return m;
}

struct Canvas {
    Picture &p;
    void fill(int x, int y, int w, int h, std::uint32_t color) {
        const int x0 = std::max(0, x), y0 = std::max(0, y), x1 = std::min(p.width, x + w), y1 = std::min(p.height, y + h);
        for (int j = y0; j < y1; ++j)
            for (int i = x0; i < x1; ++i) dot(i, j, color, 255);
    }
    // one pixel over what is there; `cover` 0 to 255
    void dot(int x, int y, std::uint32_t color, int cover) {
        if (x < 0 || y < 0 || x >= p.width || y >= p.height) return;
        std::uint32_t &at = p.rgba[static_cast<std::size_t>(y) * p.width + x];
        const int a = static_cast<int>(color >> 24) * cover / 255, under = static_cast<int>(at >> 24);
        if (a <= 0) return;
        if (a >= 255) { at = color | 0xFF000000u; return; }
        const int all = a * 255 + under * (255 - a);  // of 255 * 255
        std::uint32_t out = static_cast<std::uint32_t>((all + 127) / 255) << 24;
        for (int i = 0; i < 24; i += 8)
            out |= static_cast<std::uint32_t>((static_cast<int>(color >> i & 255u) * a * 255 + static_cast<int>(at >> i & 255u) * under * (255 - a)) / all) << i;
        at = out;
    }
    // One line of text; `unit` is one font pixel in screen pixels, a letter is 6 of them with its gap. `edge`: black round it, for text over the running game
    void text(int x, int y, float unit, const std::string &line, std::uint32_t color, bool edge = false) {
        std::vector<std::pair<int, bool>> glyphs;
        for (std::size_t i = 0; i < line.size(); ++i) {
            unsigned c = static_cast<unsigned char>(line[i]);
            bool accent = false;
            if ((c & 0xE0) == 0xC0 && i + 1 < line.size()) {  // the accented letters of the western languages
                c = (c & 31u) << 6 | (static_cast<unsigned char>(line[++i]) & 63u);
                static const char *const kBase = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYPSAAAAAAACEEEEIIIIDNOOOOO/OUUUUYPY";
                if (c >= 0xC0 && c <= 0xFF) { accent = true; c = static_cast<unsigned char>(kBase[c - 0xC0]); }
                else c = '?';
            } else if (c >= 128) {
                if ((c & 0xC0) == 0x80) continue;
                c = '?';
            }
            if (c >= 'a' && c <= 'z') c -= 32;
            if (c >= '{') c -= 26;
            glyphs.emplace_back(c >= 32 && c - 32 < std::size(kFont) ? static_cast<int>(c) - 32 : '?' - 32, accent);
        }
        const std::uint32_t behind = color == kBarText || color == kBarDim ? kNavy : color == kDim ? rgba(14, 28, 96, 255) : kBlue;
        const int off = std::max(1, static_cast<int>(unit * 0.6f + 0.5f));
        const std::uint32_t foot = mix(color, color == kBarText ? rgba(190, 206, 255, 255) : rgba(110, 160, 255, 255), color == kDim ? 0.1f : 0.55f);
        for (int pass = edge ? 0 : 1; pass < 3; ++pass) {
            float left = static_cast<float>(x);
            for (const auto &[glyph, accent] : glyphs) {
                const Mask &m = mask_of(glyph, unit, accent);
                const int gx = static_cast<int>(left + 0.5f) - 1, gy = y - 1;
                for (int j = 0; j < m.h; ++j) {
                    const std::uint32_t now = pass == 2 ? mix(color, foot, std::clamp((static_cast<float>(j) / unit - 2.6f) / 3.6f, 0.0f, 1.0f)) : 0;
                    for (int i = 0; i < m.w; ++i) {
                        const int cover = m.cover[static_cast<std::size_t>(j) * m.w + i];
                        if (!cover) continue;
                        if (pass == 2) dot(gx + i, gy + j, now, cover);
                        else if (pass == 1) for (int k = 1; k <= off; ++k) dot(gx + i + k, gy + j + k, behind, cover);
                        else for (int dy = -off; dy <= 2 * off; dy += off) for (int dx = -off; dx <= 2 * off; dx += off) dot(gx + i + dx, gy + j + dy, rgba(0, 0, 0, 200), cover);
                    }
                }
                left += 6.0f * unit;
            }
        }
    }
    // the ground of a page: night blue that lets the game through, a little lighter at the top
    void panel() {
        for (int j = 0; j < p.height; ++j) {
            const std::uint32_t color = mix(rgba(20, 26, 92, 150), rgba(4, 6, 30, 170), static_cast<float>(j) / static_cast<float>(std::max(1, p.height - 1)));
            for (int i = 0; i < p.width; ++i) p.rgba[static_cast<std::size_t>(j) * p.width + i] = color;
        }
        const int line = std::max(1, p.height / 400);
        for (int side = 0; side < 2; ++side)
            for (int j = 0; j < line; ++j)
                for (int i = 0; i < p.width; ++i) {
                    const float t = 1.0f - std::fabs(2.0f * static_cast<float>(i) / static_cast<float>(p.width) - 1.0f);
                    dot(i, side ? p.height - 1 - j : j, kFrame, static_cast<int>(255.0f * std::min(1.0f, 2.0f * t)));
                }
    }
    void rule(int x, int y, int w, int h) {  // strong at the left, gone at the right
        for (int i = 0; i < w; ++i)
            for (int j = 0; j < h; ++j) dot(x + i, y + j, kFrame, 235 - 215 * i / std::max(1, w));
    }
    // a cell of the power meter: round corners, light at the top; `level` 0 off, 1 lit, 2 a warning
    void cell(int x, int y, int w, int h, int level) {
        static constexpr std::uint32_t kTop[] = {rgba(92, 90, 190, 235), rgba(112, 146, 255, 252), rgba(255, 168, 92, 252)},
                                       kFoot[] = {rgba(42, 38, 118, 235), rgba(34, 52, 196, 252), rgba(176, 52, 22, 252)},
                                       kRim[] = {rgba(132, 132, 226, 235), rgba(206, 224, 255, 255), rgba(255, 224, 180, 255)};
        const float r = std::max(1.5f, std::min(static_cast<float>(h) * 0.24f, 9.0f)), rim = std::max(1.0f, static_cast<float>(h) / 22.0f);
        for (int j = 0; j < h; ++j) {
            const std::uint32_t color = mix(kTop[level], kFoot[level], static_cast<float>(j) / static_cast<float>(std::max(1, h - 1)));
            for (int i = 0; i < w; ++i) {
                const float cx = static_cast<float>(std::min(i, w - 1 - i)) + 0.5f, cy = static_cast<float>(std::min(j, h - 1 - j)) + 0.5f;
                const float d = cx < r && cy < r ? r - std::hypot(r - cx, r - cy) : std::min(cx, cy);  // how far inside
                if (d <= -0.5f) continue;
                const float edge = std::clamp(rim + 0.5f - d, 0.0f, 1.0f) * (j < h / 2 ? 1.0f : 0.35f);
                dot(x + i, y + j, mix(color, kRim[level], edge), static_cast<int>(255.0f * std::clamp(d + 0.5f, 0.0f, 1.0f)));
            }
        }
    }
    void bar(int x, int y, int w, int h) { cell(x, y, w, h, 1); }
};

// The whole window goes dark behind a page, as behind the game's own menus
void over_dark(int width, int height, Picture &out) {
    if (width <= 0 || height <= 0) return;
    Picture all;
    all.width = std::max(width, out.x + out.width);
    all.height = std::max(height, out.y + out.height);
    const std::uint32_t dark = rgba(0, 1, 10, 150);
    all.rgba.assign(static_cast<std::size_t>(all.width) * all.height, dark);
    Canvas c{all};
    for (int j = 0; j < out.height; ++j)
        for (int i = 0; i < out.width; ++i) c.dot(out.x + i, out.y + j, out.rgba[static_cast<std::size_t>(j) * out.width + i], 255);
    out = std::move(all);
}

// The empty space of a page, in font pixels. Every page is: edge, title, line, rows (with `gap` between groups of them), line, a few lines of
// small print, edge.
struct Space {
    int edge, title, after_line, gap, before_line, below_line, print;
    int without_rows(int gaps, int prints) const { return 2 * edge + title + after_line + gaps * gap + before_line + below_line + (prints - 1) * print + 8; }
};
constexpr Space kRoomy{8, 14, 6, 4, 5, 6, 11}, kTight{3, 10, 2, 2, 2, 3, 9};
constexpr int kRowMin = 9;  // font pixels: a letter with its tail, and one free

struct PageSize {
    int letters;    // one font pixel is this many window pixels: whole numbers only, so that the letters stay sharp
    int row;        // the height of a row in window pixels
    int scrolling;  // how many of the scrolling rows are shown
    int height;     // of the panel, in window pixels
    Space space;
    int text_y() const { return (row - 7 * letters) / 2; }  // in a row; capitals are 7 font pixels high
};

struct PageNeeds {
    int width, height;  // of the page with few rows and roomy spacing, in font pixels: the letters are as big as lets this fill 80 % of the window
    int row;            // the roomy height of a row
    int fixed, scrolling, scrolling_min;  // rows
    int gaps, prints;
    int room_for = 0;  // rows to leave room for when the letters are chosen
};

// The size of the letters depends on the window only, not on how many rows the page has at the moment. More rows first take more of the
// window's height, then stand closer together, then scroll (where the page can).
PageSize page_size(int window_width, int window_height, const PageNeeds &n) {
    const int least = kTight.without_rows(n.gaps, n.prints) + kRowMin * std::max(n.fixed + n.scrolling_min, n.room_for);
    PageSize p{};
    int &s = p.letters;
    s = std::clamp(std::min(window_height * 4 / 5 / n.height, window_width * 23 / 25 / n.width), 1, 6);
    if (s == 1 && 2 * n.width <= window_width && 2 * least <= window_height) s = 2;  // 1x is hard to read: rather a full window
    const int room = std::max(window_height * 23 / 25, std::min(window_height, least * s)), rows = n.fixed + n.scrolling;
    p.space = kRoomy;
    p.row = (room - kRoomy.without_rows(n.gaps, n.prints) * s) / rows;
    if (p.row < 11 * s) {
        p.space = kTight;
        p.row = (room - kTight.without_rows(n.gaps, n.prints) * s) / rows;
    }
    p.row = std::clamp(p.row, kRowMin * s, n.row * s);
    const int rest = p.space.without_rows(n.gaps, n.prints) * s;
    p.scrolling = std::clamp((room - rest) / p.row - n.fixed, std::min(1, n.scrolling), n.scrolling);
    p.height = rest + (n.fixed + p.scrolling) * p.row;
    return p;
}

PageSize main_page_size(int window_width, int window_height, int rows) {
    return page_size(window_width, window_height, {26 + kMainPageChars * 6, 273, 14, rows, 0, 0, 0, 3, kRoomForRows});
}

bool of_the_picture(Command c) { return c == Command::look || c == Command::sharp_2d || c == Command::overscan; }
bool classic_only(Command c) { return c == Command::deinterlace || c == Command::bilinear; }

std::string entry_text(int i, const Values &v, bool quit_armed, bool usable) {
    if (kCommands[i] == Command::renderer) return usable ? "Renderer:  < " + v.renderer + " >" : "Renderer: only one in this program";
    if (!usable) {
        // the sharp looks enlarge the picture without the filter; the other three are greyed because of the renderer
        if (kCommands[i] == Command::bilinear) return "Bilinear filter: for Soft and Crisp looks";
        const char *name = kCommands[i] == Command::look ? "Picture look" : kCommands[i] == Command::sharp_2d ? "Text and menus" : "Overscan crop";
        return std::string(name) + ": not with this renderer";
    }
    switch (kCommands[i]) {
    case Command::resume: return "Resume";
    case Command::saves: return "Save states";
    case Command::load: return "Load state:  " + (v.load_name.empty() ? "none yet" : cut(v.load_name, 20));
    case Command::look: return "Picture look:  < " + v.look + " >";
    case Command::scale: {
        static const char *const kSize[] = {" (480p)", " (720p)", " (1080p)", " (4K)"};
        const int n = std::max(v.scale_next, 1);
        return "Resolution:  < " + std::to_string(n) + "x" + (n <= 4 ? kSize[n - 1] : "") + " >";
    }
    case Command::tex_pack:
        if (!v.tex_pack_loaded) return "Texture pack: no usable files found";
        return std::string("Texture pack:  < ") + (v.tex_pack_on ? "on" : "off") + " >  this run";
    case Command::sharp_2d: {
        static const char *const kNames[] = {"soft", "sharp", "sharpest"};
        const auto name = [](int n) { return kNames[n >= 0 && n <= 2 ? n : 1]; };
        if (v.sharp_locked) return std::string("Text and menus: ") + name(v.sharp_now) + " (set by PS2_SHARP_2D)";
        return std::string("Text and menus:  < ") + name(v.sharp_next) + " >" + (v.sharp_next != v.sharp_now ? "  at the next start" : "");
    }
    case Command::deinterlace: {
        static const char *const kNames[] = {"auto", "off", "blend"};
        return std::string("Deinterlace:  < ") + kNames[std::clamp(v.deinterlace, 0, 2)] + " >";
    }
    case Command::bilinear: {
        static const char *const kNames[] = {"auto", "off", "smooth", "sharp"};
        return std::string("Bilinear filter:  < ") + kNames[std::clamp(v.bilinear, -1, 2) + 1] + " >";
    }
    case Command::overscan: {
        static const char *const kCrop[] = {"off", "3%", "5%", "7%", "10%"};
        return std::string("Overscan crop:  < ") + kCrop[v.overscan >= 0 && v.overscan <= 4 ? v.overscan : 0] + " >";
    }
    case Command::widescreen:
        if (v.widescreen_built) return "Widescreen: 16:9 (built into this game)";
        return std::string("Widescreen:  < ") + (v.widescreen ? "16:9" : "4:3") + " >";
    case Command::fullscreen: return std::string("Full screen: ") + (v.fullscreen ? "on" : "off");
    case Command::sound: return v.mute ? "Sound: muted" : "Sound: volume " + std::to_string(v.volume) + "%";
    case Command::all_stages: return std::string("Stage select:  < ") + (v.all_stages ? "everything open" : "as saved") + " >";
    case Command::rank_meter: return std::string("Rank meter:  < ") + (v.rank_meter ? "on" : "off") + " >";
    case Command::replays: return "Replays";
    case Command::view_page: return std::string("Hitbox and shots: hitbox ") + (v.hitbox ? "on" : "off");
    case Command::keys: return "Show keys";
    case Command::change_keys: return "Change keys";
    case Command::quit: return quit_armed ? "Really quit?  Enter / Cross again" : "Quit the game";
    case Command::lobby: return "Active netplay sessions";
    default: return "";
    }
}

}  // namespace

void Menu::fit_lobby() {
    constexpr int kMaxVisibleRooms = 8;
    const int visible = std::min(lobby_rooms_, kMaxVisibleRooms);
    if (selected_ >= 2 && selected_ < lobby_rooms_ + 2) {
        const int room = selected_ - 2;
        if (room < lobby_top_) lobby_top_ = room;
        if (room >= lobby_top_ + kMaxVisibleRooms) lobby_top_ = room - kMaxVisibleRooms + 1;
    }
    lobby_top_ = std::clamp(lobby_top_, 0, std::max(0, lobby_rooms_ - visible));
}

void Menu::set_picture_entries(bool usable) {
    picture_entries_ = usable;
    if (page_ == Page::main && !visible(selected_)) selected_ = 0;
}

void Menu::set_bilinear_entry(bool usable) {
    bilinear_entry_ = usable;
    if (page_ == Page::main && !this->usable(selected_)) selected_ = 0;
}

std::string Menu::row_text(Command c, const Values &v) const {
    for (int i = 0; i < kEntries; ++i)
        if (kCommands[i] == c) return visible(i) ? entry_text(i, v, quit_armed_, usable(i)) : "";
    return "";
}

void Menu::set_tex_pack_row(bool shown) {
    tex_pack_row_ = shown;
    if (page_ == Page::main && !visible(selected_)) selected_ = 0;
}

bool Menu::visible(int entry) const {
#ifndef PS2_NETPLAY
    if (kCommands[entry] == Command::lobby) return false;
#endif
    if (kCommands[entry] == Command::tex_pack) return tex_pack_row_;
    return picture_entries_ || !classic_only(kCommands[entry]);
}

bool Menu::usable(int entry) const {
    if (!visible(entry)) return false;
    if (kCommands[entry] == Command::bilinear) return bilinear_entry_;
    return kCommands[entry] == Command::renderer ? renderer_entry_ : picture_entries_ || !of_the_picture(kCommands[entry]);
}

int Menu::count() const {
    if (page_ == Page::sound) return kSoundRowCount + 1;
    if (page_ == Page::view) return kViewRowCount + 1;
    if (page_ == Page::lobby) return lobby_rooms_ + 3;
    if (page_ == Page::replays) return replay_rows_ + (replay_on_ ? 2 : 1);
    if (page_ == Page::saves) return save_rows_ + 3;
    if (page_ != Page::keys) return kEntries;
    return header_rows() + table_rows() + footer_rows();
}

void Menu::set_input_mode(int mode) {
    input_mode_ = std::clamp(mode, 0, 1);
    if (input_mode_ == 1) active_col_ = CaptureColumn::Controller;
    else active_col_ = CaptureColumn::KeyboardMouse;
    const int n = count();
    if (selected_ >= n) selected_ = std::max(0, n - 1);
    fit();
}

// ---- the Save states page ----

namespace {
constexpr int kSaveRows = 12, kSaveChars = 69, kSaveCells = 4;
constexpr const char *kSaveCell[kSaveCells] = {"Load", "Rename", "Delete", "Back"};
constexpr int kBoardWide = 13, kBoardRows = 4, kBoardKeys = 4;  // and a last row with four long keys
constexpr const char *kBoard[kBoardRows] = {"ABCDEFGHIJKLM", "NOPQRSTUVWXYZ", "0123456789-.:", "!?'()+/&#,=*_"};
constexpr const char *kBoardKey[kBoardKeys] = {"Space", "Erase", "Cancel", "OK"};
}  // namespace

void Menu::open_page(Page page) {
    page_ = page;
    selected_ = 0;
    top_ = 0;
    save_action_ = -1;
    save_armed_ = naming_ = false;
    stop_capture();
    defaults_popup_ = false;
}

void Menu::open_saves() {
    main_selected_ = static_cast<int>(std::find(std::begin(kCommands), std::end(kCommands), Command::saves) - std::begin(kCommands));
    open_page(Page::saves);
    save_top_ = 0;
}

void Menu::open_keys_at(int row, CaptureColumn col) {
    main_selected_ = static_cast<int>(std::find(std::begin(kCommands), std::end(kCommands), Command::change_keys) - std::begin(kCommands));
    open_page(Page::keys);
    active_col_ = col;
    selected_ = header_rows() + row;
    fit();
}

void Menu::set_saves(int count) {
    if (count != save_rows_ && selected_ == save_rows_ + 2) selected_ = count + 2;  // "Back" stays "Back"
    save_rows_ = count;
    selected_ = std::clamp(selected_, 0, save_rows_ + 2);
    if (save_index() < 0) { save_action_ = -1; save_armed_ = naming_ = false; }
    fit_saves();
}

void Menu::show_save(int index) {
    selected_ = std::clamp(index, 0, std::max(0, save_rows_ - 1)) + 2;
    save_action_ = -1;
    fit_saves();
}

void Menu::fit_saves() {
    const int i = save_index();
    if (i >= 0) {
        if (i < save_top_) save_top_ = i;
        if (i >= save_top_ + save_shown_) save_top_ = i - save_shown_ + 1;
    } else save_top_ = selected_ < 2 ? 0 : save_rows_;
    save_top_ = std::clamp(save_top_, 0, std::max(0, save_rows_ - save_shown_));
}

void Menu::start_naming(const std::string &name, int most) {
    save_action_ = -1;
    naming_ = true;
    name_ = name;
    name_most_ = most;
    name_x_ = 3;  // OK
    name_y_ = kBoardRows;
}

void Menu::type(const std::string &letters) {
    for (std::size_t i = 0; i < letters.size();) {
        const unsigned char c = static_cast<unsigned char>(letters[i]);
        const std::size_t n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
        if (c >= 32 && c != 127 && n <= 2 && static_cast<int>(letters_of(name_)) < name_most_) name_ += letters.substr(i, n);
        i += n;
    }
}

void Menu::erase() {
    while (!name_.empty() && (static_cast<unsigned char>(name_.back()) & 0xC0) == 0x80) name_.pop_back();
    if (!name_.empty()) name_.pop_back();
}

void Menu::name_step(int dx, int dy) {
    const int rows = kBoardRows + 1, was = name_y_;
    name_y_ = (name_y_ + dy + rows) % rows;
    if (was != kBoardRows && name_y_ == kBoardRows) name_x_ = std::min(name_x_ * kBoardKeys / kBoardWide, kBoardKeys - 1);
    if (was == kBoardRows && name_y_ != kBoardRows) name_x_ = (2 * name_x_ + 1) * kBoardWide / (2 * kBoardKeys);
    const int wide = name_y_ == kBoardRows ? kBoardKeys : kBoardWide;
    name_x_ = (name_x_ + dx + wide) % wide;
}

Command Menu::name_done() {
    naming_ = false;
    return Command::save_named;
}

Command Menu::name_press() {
    if (name_y_ < kBoardRows) type(std::string(1, kBoard[name_y_][name_x_]));
    else if (name_x_ == 0) type(" ");
    else if (name_x_ == 1) erase();
    else if (name_x_ == 2) naming_ = false;
    else return name_done();
    return Command::none;
}

void Menu::draw_saves(int window_width, int window_height, const Values &values, Picture &out) {
    set_saves(static_cast<int>(values.saves.size()));
    const int pad = 8, bar_pad = 5, units_w = 2 * pad + 2 * bar_pad + kSaveChars * 6;
    const int list = kSaveRows;  // always the same size: naming needs the room
    const PageSize page = page_size(window_width, window_height, {units_w, 238, 14, 3, list, 1, 2, 2, kSaveRows + 3});
    const int s = page.letters, row_h = page.row, text_dy = page.text_y();
    save_shown_ = std::max(1, page.scrolling);
    fit_saves();
    out.width = units_w * s;
    out.height = page.height;
    out.x = std::max(0, (window_width - out.width) / 2);
    out.y = std::max(0, (window_height - out.height) / 2);
    out.rgba.assign(static_cast<std::size_t>(out.width) * out.height, kPanel);
    Canvas c{out};
    c.panel();
    const int text_x = (pad + bar_pad) * s, inner_w = out.width - 2 * pad * s, right = out.width - text_x;
    const auto column = [&](int letter) { return text_x + letter * 6 * s; };
    int y = page.space.edge * s;
    c.text(text_x, y, s * kTitleSize, "Save states", kTitle);
    const std::string where = (save_rows_ > save_shown_ ? std::to_string(save_top_ + 1) + "-" + std::to_string(save_top_ + save_shown_) + " of " : "") + std::to_string(save_rows_) +
                              (save_rows_ > save_shown_ ? "" : " of " + std::to_string(values.saves_most));
    c.text(right - static_cast<int>(where.size()) * 6 * s, y + s, s, where, kDim);
    y += page.space.title * s;
    c.rule(pad * s, y, inner_w, std::max(1, s / 2));
    y += page.space.after_line * s;
    entry_x_ = out.x + pad * s;
    entry_w_ = inner_w;
    entry_h_ = row_h;
    const bool over = save_action_ >= 0 || naming_;
    const auto row = [&](int index, const std::string &text, const std::string &end, bool dim = false) {
        const bool lit = index == selected_;
        if (lit) c.bar(pad * s, y, inner_w, row_h);
        c.text(text_x, y + text_dy, s, cut(text, kSaveChars), lit ? kBarText : dim ? kDim : kText);
        c.text(right - static_cast<int>(letters_of(end)) * 6 * s, y + text_dy, s, end, lit ? kBarDim : kDim);
        y += row_h;
    };
    header_y_ = out.y + y;
    const bool full = save_rows_ >= values.saves_most;
    row(0, full ? "Full - delete a state to make room" : "Save a new state", full ? "" : "as the game is now", full);
    row(1, "Load button:  " + values.load_bind, "change");
    y += page.space.gap * s;
    rows_y_ = out.y + y;
    const int rows_end = y + save_shown_ * row_h;
    if (!save_rows_) row(-1, "None yet.", "", true);
    for (int i = save_top_; i < std::min(save_rows_, save_top_ + save_shown_); ++i, y += row_h) {
        const Values::SaveRow &save = values.saves[static_cast<std::size_t>(i)];
        const bool lit = i + 2 == selected_;
        const std::uint32_t color = lit ? kBarText : kText, soft = lit ? kBarDim : kDim;
        if (lit) c.bar(pad * s, y, inner_w, row_h);
        c.text(text_x, y + text_dy, s, cut(save.name, 28), color);
        c.text(column(30), y + text_dy, s, save.stage, soft);
        c.text(column(49 - static_cast<int>(save.score.size())), y + text_dy, s, save.score, soft);
        c.text(column(51), y + text_dy, s, save.date, soft);
        if (save.active) c.text(column(64), y + text_dy, s, "<LOAD", lit ? kBarText : kGold);
    }
    y = rows_end;
    y += page.space.gap * s;
    footer_y_ = out.y + y;
    row(save_rows_ + 2, "Back", "");
    y += page.space.before_line * s;
    c.rule(pad * s, y, inner_w, std::max(1, s / 2));
    y += page.space.below_line * s;
    c.text(text_x, y, s, cut(!values.save_note.empty() ? values.save_note : "The load button gives back the state with the mark <LOAD.", kSaveChars), kTitle);
    y += page.space.print * s;
    c.text(text_x, y, s, "Enter/Cross: choose  R/Triangle: rename  Del/Square: delete", kDim);
    if (over) c.fill(0, 0, out.width, out.height, rgba(2, 4, 18, 150));
    if (naming_) { draw_naming(out, s); return; }
    if (save_action_ < 0) return;
    // the meter: what can be done with the state
    const Values::SaveRow &save = values.saves[static_cast<std::size_t>(save_index())];
    const int cell_w = 62 * s, gap = 2 * s, box_w = kSaveCells * cell_w + (kSaveCells - 1) * gap + 24 * s, box_h = 56 * s;
    const int bx = (out.width - box_w) / 2, by = (out.height - box_h) / 2;
    c.fill(bx, by, box_w, box_h, kPopupBg);
    c.rule(bx, by, box_w, std::max(1, s / 2));
    c.rule(bx, by + box_h - std::max(1, s / 2), box_w, std::max(1, s / 2));
    c.text(bx + 12 * s, by + 10 * s, s * 1.2f, cut(save.name, 28), kText);
    cell_x_ = out.x + bx + 12 * s;
    cell_y_ = out.y + by + 30 * s;
    cell_w_ = cell_w + gap;
    cell_h_ = 16 * s;
    for (int i = 0; i < kSaveCells; ++i) {
        const bool lit = i == save_action_, sure = i == 2 && save_armed_;
        const int x = bx + 12 * s + i * (cell_w + gap);
        const std::string word = sure ? "Sure?" : kSaveCell[i];
        c.cell(x, by + 30 * s, cell_w, cell_h_, sure ? 2 : lit ? 1 : 0);
        c.text(x + (cell_w - static_cast<int>(word.size()) * 6 * s) / 2, by + 30 * s + (cell_h_ - 7 * s) / 2, s, word, lit ? kBarText : kBarDim);
    }
}

void Menu::draw_naming(Picture &out, int s) {
    Canvas c{out};
    const int key = 17 * s, high = 15 * s, box_w = kBoardWide * key + 24 * s, box_h = (kBoardRows + 1) * high + 74 * s;
    const int bx = (out.width - box_w) / 2, by = (out.height - box_h) / 2;
    c.fill(bx, by, box_w, box_h, kPopupBg);
    c.rule(bx, by, box_w, std::max(1, s / 2));
    c.rule(bx, by + box_h - std::max(1, s / 2), box_w, std::max(1, s / 2));
    c.text(bx + 12 * s, by + 9 * s, s * 1.2f, "Name", kTitle);
    const std::string left = std::to_string(letters_of(name_)) + "/" + std::to_string(name_most_);
    c.text(bx + box_w - 12 * s - static_cast<int>(left.size()) * 6 * s, by + 10 * s, s, left, kDim);
    c.fill(bx + 12 * s, by + 22 * s, box_w - 24 * s, 15 * s, rgba(2, 3, 20, 255));
    c.rule(bx + 12 * s, by + 37 * s, box_w - 24 * s, std::max(1, s / 2));
    c.text(bx + 16 * s, by + 26 * s, s * 1.15f, name_, kText);
    c.fill(bx + 16 * s + static_cast<int>(static_cast<float>(letters_of(name_)) * 6.9f * static_cast<float>(s)) + s, by + 25 * s, std::max(1, s), 9 * s, kGold);
    const int gx = bx + 12 * s, gy = by + 43 * s;
    cell_x_ = out.x + gx;
    cell_y_ = out.y + gy;
    cell_w_ = key;
    cell_h_ = high;
    for (int r = 0; r < kBoardRows; ++r)
        for (int i = 0; i < kBoardWide; ++i) {
            const bool lit = r == name_y_ && i == name_x_;
            if (lit) c.cell(gx + i * key, gy + r * high, key - s, high - s, 1);
            c.text(gx + i * key + (key - 7 * s) / 2, gy + r * high + (high - 8 * s) / 2, s, std::string(1, kBoard[r][i]), lit ? kBarText : kText);
        }
    const int wide = kBoardWide * key / kBoardKeys;
    for (int i = 0; i < kBoardKeys; ++i) {
        const bool lit = name_y_ == kBoardRows && i == name_x_;
        const std::string word = kBoardKey[i];
        c.cell(gx + i * wide, gy + kBoardRows * high + s, wide - 2 * s, high, lit ? 1 : 0);
        c.text(gx + i * wide + (wide - 2 * s - static_cast<int>(word.size()) * 6 * s) / 2, gy + kBoardRows * high + s + (high - 7 * s) / 2, s, word, lit ? kBarText : kBarDim);
    }
    c.text(bx + 12 * s, by + box_h - 12 * s, s, "Enter/Start: done  Esc: cancel", kDim);
}

int Menu::key_row() const {
    if (page_ != Page::keys) return -1;
    const int h = header_rows(), t = table_rows();
    if (selected_ >= h && selected_ < h + t) return selected_ - h;
    return -1;
}

void Menu::start_capture(CaptureColumn col, int action_row, std::uint32_t now_ms) {
    capture_.column = col;
    capture_.row = action_row;
    capture_.deadline_ms = now_ms + 3000u;
    capture_.last_shown_sec = 3;
}

void Menu::stop_capture() {
    capture_ = CaptureState{};
}

bool Menu::tick_capture(std::uint32_t now_ms, bool &timed_out) {
    timed_out = false;
    if (!capturing()) return false;
    const std::int32_t rem_ms = static_cast<std::int32_t>(capture_.deadline_ms - now_ms);
    if (rem_ms <= 0) {
        stop_capture();
        timed_out = true;
        return true;
    }
    const int sec = std::clamp((rem_ms + 999) / 1000, 1, 3);
    if (sec != capture_.last_shown_sec) {
        capture_.last_shown_sec = sec;
        return true;
    }
    return false;
}

bool Menu::is_in_capture_cell(int x, int y) const {
    return capturing() && cap_w_ > 0 && cap_h_ > 0 &&
           x >= cap_x_ && x < cap_x_ + cap_w_ && y >= cap_y_ && y < cap_y_ + cap_h_;
}

void Menu::defaults_popup_cancel() {
    defaults_popup_ = false;
    defaults_popup_choice_ = 1;
}

int Menu::defaults_popup_hit(int x, int y) const {
    if (!defaults_popup_) return -1;
    if (x >= popup_yes_x_ && x < popup_yes_x_ + popup_yes_w_ && y >= popup_yes_y_ && y < popup_yes_y_ + popup_yes_h_) return 0;
    if (x >= popup_cancel_x_ && x < popup_cancel_x_ + popup_cancel_w_ && y >= popup_cancel_y_ && y < popup_cancel_y_ + popup_cancel_h_) return 1;
    return -1;
}

void Menu::fit() {
    const int t = table_rows();
    const int shown = std::min(t, table_shown_);
    const int row = key_row();
    if (row >= 0) {
        if (row < top_) top_ = row;
        if (row >= top_ + shown) top_ = row - shown + 1;
    }
    top_ = std::clamp(top_, 0, std::max(0, t - shown));
}

bool Menu::back() {
    if (page_ == Page::main) return false;
    if (naming_) { naming_ = false; return true; }
    if (save_action_ >= 0) { save_action_ = -1; save_armed_ = false; return true; }
    if (defaults_popup_) {
        defaults_popup_cancel();
        return true;
    }
    page_ = Page::main;
    selected_ = main_selected_;
    stop_capture();
    defaults_popup_ = false;
    return true;
}

void Menu::open() {
    open_ = true;
    save_action_ = -1;
    save_armed_ = naming_ = false;
    quit_armed_ = false;
    page_ = Page::main;
    stop_capture();
    defaults_popup_ = false;
    defaults_popup_choice_ = 1;
    top_ = 0;
    selected_ = 0;  // always starts on Resume, so a second press of the key that opened it gives the game back
}

void Menu::move(int delta) {
    if (defaults_popup_) {
        defaults_popup_choice_ = (defaults_popup_choice_ + (delta != 0 ? 1 : 0)) % 2;
        return;
    }
    if (naming_) { name_step(0, delta); return; }
    if (save_action_ >= 0) return;
    quit_armed_ = false;
    const int n = count();
    if (n <= 0) return;
    selected_ = (selected_ + delta % n + n) % n;
    while (page_ == Page::main && !usable(selected_)) selected_ = (selected_ + (delta < 0 ? n - 1 : 1)) % n;
    if (page_ == Page::keys) fit();
    if (page_ == Page::lobby) fit_lobby();
    if (page_ == Page::replays) { replay_armed_ = -1; fit_replays(); }
    if (page_ == Page::saves) fit_saves();
}

void Menu::open_replays() {
    main_selected_ = static_cast<int>(std::find(std::begin(kCommands), std::end(kCommands), Command::replays) - std::begin(kCommands));
    page_ = Page::replays;
    selected_ = 0;
    replay_top_ = 0;
    replay_armed_ = -1;
}

void Menu::set_replays(int count, bool playing) {
    replay_rows_ = count;
    replay_on_ = playing;
    selected_ = std::clamp(selected_, 0, replay_rows_ + (replay_on_ ? 1 : 0));
    fit_replays();
}

void Menu::fit_replays() {
    const int i = replay_index();
    if (i >= 0) {
        if (i < replay_top_) replay_top_ = i;
        if (i >= replay_top_ + replay_shown_) replay_top_ = i - replay_shown_ + 1;
    } else if (selected_ > 0) replay_top_ = replay_rows_;  // on "Back": the end of the list
    replay_top_ = std::clamp(replay_top_, 0, std::max(0, replay_rows_ - replay_shown_));
}

Command Menu::ask_delete() {
    if (page_ == Page::saves && save_index() >= 0 && !naming_) {  // the meter opens on Delete; once more: it asks; once more: yes
        if (save_action_ == 2 && save_armed_) { save_action_ = -1; save_armed_ = false; return Command::save_delete; }
        save_action_ = 2;
        save_armed_ = true;
        return Command::none;
    }
    const int i = replay_index();
    if (page_ != Page::replays || i < 0) return Command::none;
    if (replay_armed_ == i) {
        replay_armed_ = -1;
        return Command::replay_delete;
    }
    replay_armed_ = i;
    return Command::none;
}

Command Menu::choose() {
    if (page_ == Page::saves) {
        if (naming_) return name_press();
        if (save_action_ >= 0) {
            if (save_action_ == 2) return ask_delete();
            const int what = save_action_;
            save_action_ = -1;
            return what == 0 ? Command::save_load : what == 1 ? Command::save_name : Command::none;
        }
        if (selected_ == 0) return Command::save_new;
        if (selected_ == 1) return Command::save_bind;
        if (save_index() >= 0) { save_action_ = 0; save_armed_ = false; return Command::none; }
        back();
        return Command::none;
    }
    if (page_ == Page::replays) {
        replay_armed_ = -1;
        if (replay_on_ && selected_ == 0) return Command::replay_stop;
        if (replay_index() >= 0) return Command::replay_play;
        back();
        return Command::none;
    }
    if (page_ == Page::lobby) {
        if (selected_ == 0) return Command::lobby_host;
        if (selected_ == 1) return Command::lobby_refresh;
        if (selected_ == lobby_rooms_ + 2) { back(); return Command::lobby_back; }
        const int room = selected_ - 2;
        if (room < 0 || room >= lobby_rooms_) return Command::none;
        if (static_cast<std::size_t>(room) < lobby_in_progress_.size() && lobby_in_progress_[static_cast<std::size_t>(room)])
            return Command::lobby_full;
        if (static_cast<std::size_t>(room) < lobby_compatible_.size() && !lobby_compatible_[static_cast<std::size_t>(room)])
            return Command::lobby_incompatible;
        return Command::lobby_join;
    }
    if (page_ == Page::keys) {
        if (defaults_popup_) {
            const bool yes = defaults_popup_choice_ == 0;
            defaults_popup_cancel();
            return yes ? Command::key_defaults : Command::none;
        }
        if (selected_ == 0) return Command::input_mode;
        if (input_mode_ == 1 && selected_ == 1) return Command::controller_device;
        const int h = header_rows(), t = table_rows();
        if (selected_ >= h && selected_ < h + t) return Command::key_edit;
        const int f_idx = selected_ - (h + t);
        if (f_idx == 0) {
            defaults_popup_ = true;
            defaults_popup_choice_ = 1;  // default to Cancel for safety
            return Command::none;
        }
        back();
        return Command::none;
    }
    if (page_ == Page::view) {
        if (selected_ < kViewRowCount) return kViewRows[selected_];
        back();
        return Command::none;
    }
    if (page_ == Page::sound) {
        if (selected_ < kSoundRowCount) return kSoundRows[selected_];
        back();
        return Command::none;
    }
    const Command c = kCommands[selected_];
    if (c == Command::replays) {
        open_replays();
        return c;
    }
    if (c == Command::saves) {
        open_saves();
        return c;
    }
    if (c == Command::change_keys || c == Command::sound || c == Command::view_page) {
        main_selected_ = selected_;
        page_ = c == Command::sound ? Page::sound : c == Command::view_page ? Page::view : Page::keys;
        selected_ = 0;
        top_ = 0;
        stop_capture();
        defaults_popup_ = false;
        return c;
    }
    if (c == Command::lobby) {
        main_selected_ = selected_;
        page_ = Page::lobby;
        selected_ = 0;
        lobby_rooms_ = 0;
        lobby_top_ = 0;
        lobby_shown_ = 0;
        lobby_compatible_.clear();
        lobby_in_progress_.clear();
        return c;
    }
    if (c != Command::quit) return c;
    if (quit_armed_) return c;
    quit_armed_ = true;  // asks once
    return Command::none;
}

Command Menu::side(int delta) {
    if (page_ == Page::saves) {
        if (naming_) name_step(delta < 0 ? -1 : 1, 0);
        else if (save_action_ >= 0) { save_action_ = (save_action_ + (delta < 0 ? kSaveCells - 1 : 1)) % kSaveCells; save_armed_ = false; }
        return Command::none;
    }
    if (page_ == Page::keys) {
        if (defaults_popup_) {
            if (delta != 0) defaults_popup_choice_ = (defaults_popup_choice_ + 1) % 2;
            return Command::none;
        }
        if (selected_ == 0) return Command::input_mode;
        if (input_mode_ == 1 && selected_ == 1) return Command::controller_device;
        if (key_row() >= 0 && delta != 0) {
            active_col_ = active_col_ == CaptureColumn::KeyboardMouse ? CaptureColumn::Controller : CaptureColumn::KeyboardMouse;
            return Command::none;
        }
        return Command::none;
    }
    if (page_ == Page::view) return selected_ < kViewRowCount ? kViewRows[selected_] : Command::none;
    if (page_ == Page::sound) return selected_ < kSoundRowCount ? kSoundRows[selected_] : Command::none;
    if (page_ == Page::lobby || page_ == Page::replays) return Command::none;
    const Command c = kCommands[selected_];
    return c == Command::look || c == Command::renderer || c == Command::scale || c == Command::sharp_2d || c == Command::deinterlace ||
                   c == Command::bilinear || c == Command::overscan || c == Command::widescreen || c == Command::fullscreen || c == Command::all_stages || c == Command::rank_meter ||
                   (c == Command::tex_pack && tex_pack_usable_)
               ? c
               : Command::none;
}

bool Menu::select_at(int x, int y) {
    if (page_ == Page::saves) {
        if (naming_) {
            if (cell_w_ <= 0 || x < cell_x_ || y < cell_y_) return false;
            const int r = (y - cell_y_) / cell_h_, wide = kBoardWide * cell_w_;
            if (r > kBoardRows || x >= cell_x_ + wide) return false;
            name_y_ = r;
            name_x_ = r == kBoardRows ? std::min((x - cell_x_) * kBoardKeys / wide, kBoardKeys - 1) : (x - cell_x_) / cell_w_;
            return true;
        }
        if (save_action_ >= 0) {
            if (cell_w_ <= 0 || x < cell_x_ || y < cell_y_ || y >= cell_y_ + cell_h_ || x >= cell_x_ + kSaveCells * cell_w_) return false;
            const int now = (x - cell_x_) / cell_w_;
            if (now != save_action_) save_armed_ = false;
            save_action_ = now;
            return true;
        }
        if (entry_h_ <= 0 || x < entry_x_ || x >= entry_x_ + entry_w_) return false;
        if (y >= header_y_ && y < header_y_ + 2 * entry_h_) selected_ = (y - header_y_) / entry_h_;
        else if (y >= rows_y_ && y < rows_y_ + std::min(save_shown_, save_rows_) * entry_h_) selected_ = 2 + save_top_ + (y - rows_y_) / entry_h_;
        else if (y >= footer_y_ && y < footer_y_ + entry_h_) selected_ = save_rows_ + 2;
        else return false;
        return true;
    }
    if (page_ == Page::keys) {
        if (defaults_popup_) {
            const int hit = defaults_popup_hit(x, y);
            if (hit < 0) return false;
            defaults_popup_choice_ = hit;
            return true;
        }
        if (capturing() || entry_h_ <= 0 || x < entry_x_ || x >= entry_x_ + entry_w_) return false;
        const int h = header_rows(), t = table_rows(), f = footer_rows();
        int now = -1;
        if (y >= header_y_ && y < header_y_ + h * entry_h_) {
            now = (y - header_y_) / entry_h_;
        } else if (t > 0 && y >= rows_y_ && y < rows_y_ + keys_shown_ * entry_h_) {
            now = h + top_ + (y - rows_y_) / entry_h_;
            if (x >= pad_col_x_ && x < pad_col_x_ + pad_col_w_) active_col_ = CaptureColumn::Controller;
            else if (x >= km_col_x_ && x < km_col_x_ + km_col_w_) active_col_ = CaptureColumn::KeyboardMouse;
        } else if (y >= footer_y_ && y < footer_y_ + f * entry_h_) {
            now = h + t + (y - footer_y_) / entry_h_;
        }
        if (now < 0) return false;
        selected_ = now;
        return true;
    }
    if (page_ == Page::lobby) {
        if (entry_h_ <= 0 || x < entry_x_ || x >= entry_x_ + entry_w_ ||
            y < entry_y_ || y >= entry_y_ + (lobby_shown_ + 3) * entry_h_) return false;
        const int row = (y - entry_y_) / entry_h_;
        if (row < 2) selected_ = row;
        else if (row < lobby_shown_ + 2) selected_ = 2 + lobby_top_ + row - 2;
        else selected_ = lobby_rooms_ + 2;
        fit_lobby();
        return true;
    }
    if (page_ == Page::replays) {
        if (entry_h_ <= 0 || x < entry_x_ || x >= entry_x_ + entry_w_) return false;
        const int was = selected_;
        if (replay_on_ && y >= header_y_ && y < header_y_ + entry_h_) selected_ = 0;
        else if (y >= rows_y_ && y < rows_y_ + std::min(replay_shown_, replay_rows_) * entry_h_) selected_ = (replay_on_ ? 1 : 0) + replay_top_ + (y - rows_y_) / entry_h_;
        else if (y >= footer_y_ && y < footer_y_ + entry_h_) selected_ = replay_rows_ + (replay_on_ ? 1 : 0);
        else return false;
        if (selected_ != was) replay_armed_ = -1;
        return true;
    }
    if (page_ == Page::view) {
        if (entry_h_ <= 0 || x < entry_x_ || x >= entry_x_ + entry_w_) return false;
        if (y >= rows_y_ && y < rows_y_ + kViewRowCount * entry_h_) selected_ = (y - rows_y_) / entry_h_;
        else if (y >= footer_y_ && y < footer_y_ + entry_h_) selected_ = kViewRowCount;
        else return false;
        return true;
    }
    if (page_ == Page::sound) {
        if (entry_h_ <= 0 || x < entry_x_ || x >= entry_x_ + entry_w_) return false;
        if (y >= rows_y_ && y < rows_y_ + kSoundRowCount * entry_h_) selected_ = (y - rows_y_) / entry_h_;
        else if (y >= footer_y_ && y < footer_y_ + entry_h_) selected_ = kSoundRowCount;
        else return false;
        return true;
    }
    int shown_entries = 0;
    for (int i = 0; i < kEntries; ++i)
        if (visible(i)) ++shown_entries;
    if (entry_h_ <= 0 || x < entry_x_ || x >= entry_x_ + entry_w_ || y < entry_y_ || y >= entry_y_ + shown_entries * entry_h_) return false;
    const int row = (y - entry_y_) / entry_h_;
    int now = -1, seen = 0;
    for (int i = 0; i < kEntries; ++i) {
        if (!visible(i)) continue;
        if (seen == row) { now = i; break; }
        ++seen;
    }
    if (now < 0 || !usable(now)) return false;
    if (now != selected_) quit_armed_ = false;
    selected_ = now;
    return true;
}

void Menu::draw_keys(int window_width, int window_height, const Values &values, Picture &out) {
    static const std::string kTitleText = "Controls";
    static const std::string kHint = "Enter/click: bind  Left/Right: mode/col  Esc/Circle: back";
    static const std::string kFixed = "Not usable: F1-F6 F9 F11 (the program's)";
    input_mode_ = std::clamp(values.input_mode, 0, 1);
    key_rows_ = static_cast<int>(values.key_rows.size());
    const int h_rows = header_rows();
    const int t_rows = table_rows();
    const int f_rows = footer_rows();
    const int pad = 8, bar_pad = 5;
    const int label_chars = 18, km_chars = 22, pad_chars = 18;
    const int units_w = 2 * pad + 2 * bar_pad + kKeysPageChars * 6;
    const int table = std::min(t_rows, kTableRows);
    const PageSize page = page_size(window_width, window_height, {units_w, 255, 12, h_rows + 1 + f_rows, table, std::min(table, kTableRowsMin), 2, 3});
    const int s = page.letters, row_h = page.row, text_dy = page.text_y();
    const int shown = table_shown_ = keys_shown_ = page.scrolling;
    fit();

    out.width = units_w * s;
    out.height = page.height;
    out.x = std::max(0, (window_width - out.width) / 2);
    out.y = std::max(0, (window_height - out.height) / 2);
    out.rgba.assign(static_cast<std::size_t>(out.width) * out.height, kPanel);
    Canvas c{out};
    c.panel();

    const auto fit_text = [](const std::string &t, std::size_t max) { return t.size() <= max ? t : t.substr(0, max - 3) + "..."; };
    const int text_x = (pad + bar_pad) * s, inner_w = out.width - 2 * pad * s;
    const int km_x_rel = text_x + (label_chars + 1) * 6 * s;
    const int km_w_px = (km_chars + 1) * 6 * s;
    const int pad_x_rel = km_x_rel + km_w_px;
    const int pad_w_px = std::max(1, out.width - pad * s - pad_x_rel);
    km_col_x_ = out.x + km_x_rel;
    km_col_w_ = km_w_px;
    pad_col_x_ = out.x + pad_x_rel;
    pad_col_w_ = pad_w_px;
    cap_x_ = cap_y_ = cap_w_ = cap_h_ = 0;

    int y = page.space.edge * s;
    c.text(text_x, y, s * kTitleSize, kTitleText, kTitle);
    if (t_rows > shown) {
        const std::string where = std::to_string(top_ + 1) + "-" + std::to_string(top_ + shown) + " of " + std::to_string(t_rows);
        c.text(out.width - text_x - static_cast<int>(where.size()) * 6 * s + s, y, s, where, kDim);
    }
    y += page.space.title * s;
    c.rule(pad * s, y, inner_w, std::max(1, s / 2));
    y += page.space.after_line * s;

    entry_x_ = out.x + pad * s;
    entry_w_ = inner_w;
    entry_h_ = row_h;
    header_y_ = out.y + y;

    const auto full_row = [&](int index, const std::string &text) {
        const bool lit = !defaults_popup_ && index == selected_;
        if (lit) c.bar(pad * s, y, inner_w, row_h);
        c.text(text_x, y + text_dy, s, fit_text(text, kKeysPageChars), lit ? kBarText : kText);
        y += row_h;
    };

    // Row 0: Input mode selector
    full_row(0, "Input mode:  < " + values.input_mode_name + " >");
    // Row 1 (Controller mode only): Controller device selector
    if (input_mode_ == 1) {
        const std::string ctrl = values.controller_label.empty() ? "None detected" : values.controller_label;
        full_row(1, "Controller:  < " + ctrl + " >");
    }
    y += page.space.gap * s;

    // 2-column table header
    c.text(text_x, y + text_dy, s, "Action", kDim);
    c.text(km_x_rel, y + text_dy, s, "Keyboard/Mouse", kDim);
    c.text(pad_x_rel, y + text_dy, s, "Controller", kDim);
    y += row_h;
    rows_y_ = out.y + y;

    for (int r = 0; r < shown; ++r) {
        const int action = top_ + r;
        const int idx = h_rows + action;
        const Values::KeyRow &row = values.key_rows[action];
        const bool row_lit = !defaults_popup_ && idx == selected_;
        if (row_lit) c.fill(pad * s, y, inner_w, row_h, kRowHighlight);

        const bool cap_km = capturing() && capture_.row == action && capture_.column == CaptureColumn::KeyboardMouse;
        const bool cap_pad = capturing() && capture_.row == action && capture_.column == CaptureColumn::Controller;
        const bool lit_km = row_lit && active_col_ == CaptureColumn::KeyboardMouse;
        const bool lit_pad = row_lit && active_col_ == CaptureColumn::Controller;

        c.text(text_x, y + text_dy, s, fit_text(row.label, label_chars), row_lit ? kTitle : kText);

        if (cap_km) {
            c.fill(km_x_rel - 2 * s, y, km_w_px, row_h, kCaptureBar);
            cap_x_ = out.x + km_x_rel - 2 * s;
            cap_y_ = out.y + y;
            cap_w_ = km_w_px;
            cap_h_ = row_h;
            const std::string prompt = "Press input... (" + std::to_string(capture_.last_shown_sec) + ")";
            c.text(km_x_rel, y + text_dy, s, fit_text(prompt, km_chars), kText);
        } else {
            if (lit_km) c.bar(km_x_rel - 2 * s, y, km_w_px, row_h);
            c.text(km_x_rel, y + text_dy, s, fit_text(row.keys, km_chars), lit_km ? kBarText : kText);
        }

        if (cap_pad) {
            c.fill(pad_x_rel - 2 * s, y, pad_w_px, row_h, kCaptureBar);
            cap_x_ = out.x + pad_x_rel - 2 * s;
            cap_y_ = out.y + y;
            cap_w_ = pad_w_px;
            cap_h_ = row_h;
            const std::string prompt = "Press input... (" + std::to_string(capture_.last_shown_sec) + ")";
            c.text(pad_x_rel, y + text_dy, s, fit_text(prompt, pad_chars), kText);
        } else {
            if (lit_pad) c.bar(pad_x_rel - 2 * s, y, pad_w_px, row_h);
            c.text(pad_x_rel, y + text_dy, s, fit_text(row.pad, pad_chars), lit_pad ? kBarText : kText);
        }
        y += row_h;
    }

    y += page.space.gap * s;
    footer_y_ = out.y + y;
    full_row(h_rows + t_rows, "Restore Defaults");
    full_row(h_rows + t_rows + 1, "Back");

    y += page.space.before_line * s;
    c.rule(pad * s, y, inner_w, std::max(1, s / 2));
    y += page.space.below_line * s;
    c.text(text_x, y, s, fit_text(values.key_note, kKeysPageChars), kTitle);
    y += page.space.print * s;
    c.text(text_x, y, s, fit_text(kHint, kKeysPageChars), kDim);
    y += page.space.print * s;
    c.text(text_x, y, s, fit_text(kFixed, kKeysPageChars), kDim);

    // Centered modal confirmation popup for Restore Defaults
    popup_yes_x_ = popup_yes_y_ = popup_yes_w_ = popup_yes_h_ = 0;
    popup_cancel_x_ = popup_cancel_y_ = popup_cancel_w_ = popup_cancel_h_ = 0;
    if (defaults_popup_) {
        c.fill(0, 0, out.width, out.height, kScrim);
        const std::string p_title = "Restore Defaults";
        const std::string p_body = "Restore default bindings for the current mode? Are you sure?";
        const int pw = std::min(out.width - 16 * s, static_cast<int>(p_body.size() + 6) * 6 * s);
        const int ph = 68 * s;
        const int px = (out.width - pw) / 2;
        const int py = (out.height - ph) / 2;
        c.fill(px, py, pw, ph, kPopupBg);
        c.rule(px, py, pw, std::max(1, s / 2));
        c.rule(px, py + ph - std::max(1, s / 2), pw, std::max(1, s / 2));

        c.text(px + 10 * s, py + 10 * s, s, p_title, kTitle);
        c.text(px + 10 * s, py + 26 * s, s, fit_text(p_body, static_cast<std::size_t>(std::max(10, pw / (6 * s) - 3))), kText);

        const int btn_w = 60 * s, btn_h = 14 * s, btn_gap = 16 * s;
        const int btn_y = py + ph - btn_h - 10 * s;
        const int yes_x = px + (pw - (2 * btn_w + btn_gap)) / 2;
        const int cancel_x = yes_x + btn_w + btn_gap;

        const bool yes_lit = defaults_popup_choice_ == 0;
        const bool cancel_lit = defaults_popup_choice_ == 1;
        c.cell(yes_x, btn_y, btn_w, btn_h, yes_lit ? 1 : 0);
        c.text(yes_x + (btn_w - 3 * 6 * s) / 2, btn_y + 3 * s, s, "Yes", yes_lit ? kBarText : kText);
        c.cell(cancel_x, btn_y, btn_w, btn_h, cancel_lit ? 1 : 0);
        c.text(cancel_x + (btn_w - 6 * 6 * s) / 2, btn_y + 3 * s, s, "Cancel", cancel_lit ? kBarText : kText);

        popup_yes_x_ = out.x + yes_x;
        popup_yes_y_ = out.y + btn_y;
        popup_yes_w_ = btn_w;
        popup_yes_h_ = btn_h;
        popup_cancel_x_ = out.x + cancel_x;
        popup_cancel_y_ = out.y + btn_y;
        popup_cancel_w_ = btn_w;
        popup_cancel_h_ = btn_h;
    }
}

int Menu::volume_at(int x, int y, bool dragging) const {
    if (page_ != Page::sound || bar_w_ <= 0) return -1;
    if (!dragging && (x < bar_x_ || x >= bar_x_ + bar_w_ || y < bar_y_ || y >= bar_y_ + bar_h_)) return -1;
    return static_cast<int>(static_cast<double>(std::clamp(x - bar_x_, 0, bar_w_)) * 20.0 / bar_w_ + 0.5) * 5;
}

void Menu::draw_sound(int window_width, int window_height, const Values &values, Picture &out) {
    static const std::string kTitleText = "Sound", kHint = "Left / right: change     Esc / Circle: back";
    static const char *const kLabels[kSoundRowCount] = {"Volume", "Mute", "Music", "Mute in the background", "Output device", "When the game is slow"};
    // what the highlighted row does, at most kSoundPageChars letters
    static const char *const kHelp[kSoundRowCount + 1] = {"A short tone lets you hear the new volume.",
                                                          "No sound at all. The game itself runs on as before.",
                                                          "Off: only the sound effects are heard.",
                                                          "Silent while another window is in front.",
                                                          "Where the sound comes out. It changes at once.",
                                                          "Stretched: slower, no gaps. As it comes: with gaps.", ""};
    const int pad = 8, bar_pad = 5, value_col = 28, value_chars = kSoundPageChars - value_col;
    const int units_w = 2 * pad + 2 * bar_pad + kSoundPageChars * 6;
    // 238: about the keys page's height, so that both pages come out in the same size of letters
    const PageSize page = page_size(window_width, window_height, {units_w, 238, 14, kSoundRowCount + 1, 0, 0, 1, 2});
    const int s = page.letters, row_h = page.row, text_dy = page.text_y();
    out.width = units_w * s;
    out.height = page.height;
    out.x = std::max(0, (window_width - out.width) / 2);
    out.y = std::max(0, (window_height - out.height) / 2);
    out.rgba.assign(static_cast<std::size_t>(out.width) * out.height, kPanel);
    Canvas c{out};
    c.panel();
    const auto fit_text = [](const std::string &t, int max) { return static_cast<int>(t.size()) <= max ? t : t.substr(0, static_cast<std::size_t>(max - 3)) + "..."; };
    const auto choice = [&](const std::string &t) { return "< " + fit_text(t, value_chars - 4) + " >"; };
    const std::string shown[kSoundRowCount] = {
        "", choice(values.mute ? "on" : "off"), choice(values.music ? "on" : "off"), choice(values.mute_background ? "on" : "off"),
        values.device_locked ? "set outside the menu" : choice(values.sound_device),
        values.slow_locked ? std::string(values.sound_as_it_comes ? "as it comes" : "stretched") + " (set outside)" : choice(values.sound_as_it_comes ? "as it comes" : "stretched")};
    const int text_x = (pad + bar_pad) * s, inner_w = out.width - 2 * pad * s, value_x = text_x + value_col * 6 * s;
    int y = page.space.edge * s;
    c.text(text_x, y, s * kTitleSize, kTitleText, kTitle);
    y += page.space.title * s;
    c.rule(pad * s, y, inner_w, std::max(1, s / 2));
    y += page.space.after_line * s;
    entry_x_ = out.x + pad * s;
    entry_w_ = inner_w;
    entry_h_ = row_h;
    rows_y_ = out.y + y;
    for (int i = 0; i < kSoundRowCount; ++i, y += row_h) {
        const bool lit = i == selected_;
        const std::uint32_t color = lit ? kBarText : kText;
        if (lit) c.bar(pad * s, y, inner_w, row_h);
        c.text(text_x, y + text_dy, s, kLabels[i], color);
        c.text(value_x, y + text_dy, s, shown[i], color);
        if (kSoundRows[i] != Command::volume) continue;
        // the bar: 20 blocks, one for every 5 percent
        const int block = 6 * s;
        bar_x_ = out.x + value_x;
        bar_y_ = out.y + y;
        bar_w_ = 20 * block;
        bar_h_ = row_h;
        for (int b = 0; b < 20; ++b) {
            const bool on = values.volume >= (b + 1) * 5;
            if (on) c.fill(value_x + b * block, y + text_dy, block - s, 7 * s, color);
            else c.fill(value_x + b * block, y + text_dy + text_dy, block - s, 2 * s, lit ? kBarDim : kDim);
        }
        const std::string percent = std::to_string(values.volume) + "%";
        c.text(value_x + bar_w_ + 6 * s, y + text_dy, s, percent, color);
    }
    y += page.space.gap * s;
    footer_y_ = out.y + y;
    if (selected_ == kSoundRowCount) c.bar(pad * s, y, inner_w, row_h);
    c.text(text_x, y + text_dy, s, "Back", selected_ == kSoundRowCount ? kBarText : kText);
    y += row_h + page.space.before_line * s;
    c.rule(pad * s, y, inner_w, std::max(1, s / 2));
    y += page.space.below_line * s;
    // the line below the rows: the highlighted row's help, or what is special about it now
    const Command at = selected_ < kSoundRowCount ? kSoundRows[selected_] : Command::none;
    std::string help = kHelp[selected_];
    if (at == Command::sound_device && values.device_locked) help = "Set by SDL_AUDIO_DEVICE_NAME; remove it to choose here.";
    else if (at == Command::sound_device && static_cast<int>(values.sound_device.size()) > value_chars - 4) help = values.sound_device;  // too long for its row
    if (at == Command::sound_slow && values.slow_locked) help = "Set by PS2_AUDIO_STRETCH; remove it to choose here.";
    if (!values.sound_note.empty() && (at == Command::sound_device || at == Command::volume || at == Command::none)) help = values.sound_note;
    c.text(text_x, y, s, fit_text(help, kSoundPageChars), kTitle);
    y += page.space.print * s;
    c.text(text_x, y, s, kHint, kDim);
}


void Menu::draw_lobby(int window_width, int window_height, const Values &values, Picture &out) {
    static const std::string title = "Active netplay sessions - DHT + LAN";
    static const std::string hint = "Enter / Cross: select     Esc / Circle: back";
    constexpr int kMaxVisibleRooms = 8;
    lobby_rooms_ = static_cast<int>(values.lobby_rooms.size());
    selected_ = std::clamp(selected_, 0, lobby_rooms_ + 2);
    fit_lobby();
    lobby_shown_ = std::min(lobby_rooms_, kMaxVisibleRooms);
    lobby_compatible_.clear();
    lobby_in_progress_.clear();
    lobby_compatible_.reserve(values.lobby_rooms.size());
    lobby_in_progress_.reserve(values.lobby_rooms.size());
    for (const auto &room : values.lobby_rooms) {
        lobby_compatible_.push_back(room.compatible);
        lobby_in_progress_.push_back(room.in_progress);
    }

    std::vector<std::string> lines;
    lines.reserve(static_cast<std::size_t>(lobby_shown_) + 3);
    lines.emplace_back("Host this game (wait for player 2)");
    lines.emplace_back("Refresh all discovered sessions");
    for (int i = 0; i < lobby_shown_; ++i) {
        const auto &room = values.lobby_rooms[static_cast<std::size_t>(lobby_top_ + i)];
        const bool compatible = room.compatible;
        const bool full = room.in_progress;
        const std::string region = room.pal ? "PAL" : "NTSC";
        const std::string state = !compatible ? (full ? "OTHER/FULL" : "OTHER") : full ? "FULL" : "JOIN";
        const std::string peer = room.address.size() > 8 ? room.address.substr(0, 8) : room.address;
        const std::string short_title = room.title.size() > 30 ? room.title.substr(0, 27) + "..." : room.title;
        lines.push_back(state + "  " + room.game_id + " " + region + "  " + short_title +
                        "  RB:" + std::to_string(room.rollback_frames) + "  " + peer);
    }
    lines.emplace_back("Back");

    std::size_t chars = std::max(title.size(), hint.size());
    chars = std::max(chars, values.lobby_status.size());
    chars = std::max(chars, values.lobby_game_id.size() + 24);
    for (const auto &line : lines) chars = std::max(chars, line.size());
    const int pad = 8, bar_h = 14, bar_pad = 5;
    const int units_w = 2 * pad + 2 * bar_pad + static_cast<int>(chars) * 6;
    const int units_h = pad + 8 + 12 + 8 + 12 + static_cast<int>(lines.size()) * bar_h + 11 + 8 + 8 + 8 + pad;
    const int scale = std::clamp(std::min(window_height * 4 / 5 / units_h, window_width * 23 / 25 / units_w), 1, 6);
    out.width = units_w * scale;
    out.height = units_h * scale;
    out.x = std::max(0, (window_width - out.width) / 2);
    out.y = std::max(0, (window_height - out.height) / 2);
    out.rgba.assign(static_cast<std::size_t>(out.width) * out.height, kPanel);
    Canvas c{out};
    c.panel();
    const int text_x = (pad + bar_pad) * scale;
    const int inner_w = out.width - 2 * pad * scale;
    int y = pad * scale;
    c.text(text_x, y, scale, title, kTitle);
    y += 8 * scale + 6 * scale;
    c.rule(pad * scale, y, inner_w, std::max(1, scale / 2));
    y += 5 * scale;
    const std::string game = "Current: " + values.lobby_game_id + " " + (values.lobby_pal ? "PAL" : "NTSC") +
                             " | discovered: " + std::to_string(values.lobby_rooms.size());
    c.text(text_x, y, scale, game, kDim);
    y += 12 * scale;
    entry_x_ = out.x + pad * scale;
    entry_y_ = out.y + y;
    entry_w_ = inner_w;
    entry_h_ = bar_h * scale;
    const auto trim = [&](const std::string &text) {
        const std::size_t max_chars = static_cast<std::size_t>(chars);
        return text.size() <= max_chars ? text : text.substr(0, max_chars > 3 ? max_chars - 3 : 0) + "...";
    };
    for (std::size_t i = 0; i < lines.size(); ++i) {
        bool lit = false;
        if (i < 2) lit = selected_ == static_cast<int>(i);
        else if (i == lines.size() - 1) lit = selected_ == lobby_rooms_ + 2;
        else lit = selected_ == 2 + lobby_top_ + static_cast<int>(i) - 2;
        if (lit) c.bar(pad * scale, y, inner_w, bar_h * scale);
        c.text(text_x, y + 3 * scale, scale, trim(lines[i]), lit ? kBarText : kText);
        y += bar_h * scale;
    }
    y += 5 * scale;
    c.rule(pad * scale, y, inner_w, std::max(1, scale / 2));
    y += 5 * scale;
    const std::string status = values.lobby_status.empty()
        ? "JOIN = waiting; FULL = two players; OTHER = different game/region"
        : values.lobby_status;
    c.text(text_x, y, scale, trim(status), kTitle);
    y += 12 * scale;
    c.text(text_x, y, scale, hint, kDim);
}

void Menu::draw_view(int window_width, int window_height, const Values &values, Picture &out) {
    static const char *const kLabels[kViewRowCount] = {"Yellow shots", "Show the hitbox", "Hue", "Saturation", "Brightness", "Transparency"};
    static const char *const kHelp[kViewRowCount + 1] = {"The small grey shots in bright yellow.",
                                                         "A dot on the one point of the ship that can be hit.",
                                                         "The dot's colour: red, yellow, green, blue, pink.",
                                                         "0%: white or grey. 100%: the full colour.",
                                                         "0%: black.",
                                                         "How much of the game shows through the dot.", ""};
    constexpr int kChars = 58;
    const int pad = 8, bar_pad = 5, units_w = 2 * pad + 2 * bar_pad + kChars * 6;
    const PageSize page = page_size(window_width, window_height, {units_w, 238, 14, kViewRowCount + 1, 0, 0, 1, 2});
    const int s = page.letters, row_h = page.row, text_dy = page.text_y();
    out.width = units_w * s;
    out.height = page.height;
    out.x = std::max(0, (window_width - out.width) / 2);
    out.y = std::max(0, (window_height - out.height) / 2);
    out.rgba.assign(static_cast<std::size_t>(out.width) * out.height, kPanel);
    Canvas c{out};
    c.panel();
    const int text_x = (pad + bar_pad) * s, inner_w = out.width - 2 * pad * s, value_x = text_x + 20 * 6 * s;
    int y = page.space.edge * s;
    c.text(text_x, y, s * kTitleSize, "Hitbox and shots", kTitle);
    y += page.space.title * s;
    c.rule(pad * s, y, inner_w, std::max(1, s / 2));
    y += page.space.after_line * s;
    entry_x_ = out.x + pad * s;
    entry_w_ = inner_w;
    entry_h_ = row_h;
    rows_y_ = out.y + y;
    const int numbers[kViewRowCount] = {0, 0, values.hitbox_hue, values.hitbox_saturation, values.hitbox_brightness, values.hitbox_transparency};
    for (int i = 0; i < kViewRowCount; ++i, y += row_h) {
        const bool lit = i == selected_;
        const std::uint32_t color = lit ? kBarText : kText;
        if (lit) c.bar(pad * s, y, inner_w, row_h);
        c.text(text_x, y + text_dy, s, kLabels[i], color);
        if (i < 2) {
            c.text(value_x, y + text_dy, s, (i ? values.hitbox : values.yellow_shots) ? "< on >" : "< off >", color);
            continue;
        }
        // the bar: 18 blocks for the hue (20 degrees each), 20 for the others (5 percent each)
        const int blocks = i == 2 ? 18 : 20, step = i == 2 ? 20 : 5, block = 6 * s;
        for (int b = 0; b < blocks; ++b) {
            if (i == 2) {  // the colours themselves, the chosen one in full height
                const auto part = [&](int off) { const int h = (b * 20 + off) % 360, d = h < 180 ? h : 360 - h; return std::clamp((120 - d) * 255 / 60, 0, 255); };
                const std::uint32_t hue = rgba(part(0), part(240), part(120), 255);
                const bool now = numbers[i] / step == b;
                c.fill(value_x + b * block, y + (now ? std::max(0, text_dy - s) : text_dy + 2 * s), block - s, now ? 9 * s : 3 * s, hue);
            } else if (numbers[i] >= (b + 1) * step) c.fill(value_x + b * block, y + text_dy, block - s, 7 * s, color);
            else c.fill(value_x + b * block, y + text_dy + 3 * s, block - s, 2 * s, lit ? kBarDim : kDim);
        }
        c.text(value_x + 21 * block, y + text_dy, s, std::to_string(numbers[i]) + (i == 2 ? "" : "%"), color);
    }
    // the dot as it looks, large, on dark and on light
    const int side = 3 * row_h, px = out.width - (pad + 4) * s - side, py = rows_y_ - out.y + 3 * row_h + (3 * row_h - side) / 2;
    for (int j = 0; j < side; ++j)
        for (int i = 0; i < side; ++i) {
            const int dx = 2 * i - side + 1, dy = 2 * j - side + 1, d = dx * dx + dy * dy, in = side * 11 / 20, rim = side * 15 / 20;
            const std::uint32_t under = i < side / 2 ? rgba(44, 48, 56, 255) : rgba(196, 190, 178, 255), dot = d <= in * in ? values.hitbox_color : values.hitbox_color & 0xFF000000u;
            const int a = d <= rim * rim ? static_cast<int>(dot >> 24) : 0;
            const auto mix = [&](int shift) { return (static_cast<int>(under >> shift & 255u) * (255 - a) + static_cast<int>(dot >> shift & 255u) * a) / 255; };
            c.fill(px + i, py + j, 1, 1, rgba(mix(0), mix(8), mix(16), 255));
        }
    y += page.space.gap * s;
    footer_y_ = out.y + y;
    if (selected_ == kViewRowCount) c.bar(pad * s, y, inner_w, row_h);
    c.text(text_x, y + text_dy, s, "Back", selected_ == kViewRowCount ? kBarText : kText);
    y += row_h + page.space.before_line * s;
    c.rule(pad * s, y, inner_w, std::max(1, s / 2));
    y += page.space.below_line * s;
    c.text(text_x, y, s, kHelp[selected_], kTitle);
    y += page.space.print * s;
    c.text(text_x, y, s, "Left / right: change     Esc / Circle: back", kDim);
}

void Menu::draw_replays(int window_width, int window_height, const Values &values, Picture &out) {
    constexpr int kChars = 69, kRows = 10;
    set_replays(static_cast<int>(values.replays.size()), values.replay_on);
    const int pad = 8, bar_pad = 5, units_w = 2 * pad + 2 * bar_pad + kChars * 6;
    const int list = std::max(1, std::min(replay_rows_, kRows)), extra = replay_on_ ? 1 : 0;
    const PageSize page = page_size(window_width, window_height, {units_w, 238, 14, 1 + extra, list, 1, 1, 2, kRows + 2});
    const int s = page.letters, row_h = page.row, text_dy = page.text_y();
    replay_shown_ = std::max(1, page.scrolling);
    fit_replays();
    out.width = units_w * s;
    out.height = page.height;
    out.x = std::max(0, (window_width - out.width) / 2);
    out.y = std::max(0, (window_height - out.height) / 2);
    out.rgba.assign(static_cast<std::size_t>(out.width) * out.height, kPanel);
    Canvas c{out};
    c.panel();
    const int text_x = (pad + bar_pad) * s, inner_w = out.width - 2 * pad * s;
    int y = page.space.edge * s;
    c.text(text_x, y, s * kTitleSize, "Replays", kTitle);
    if (replay_rows_ > replay_shown_) {
        const std::string where = std::to_string(replay_top_ + 1) + "-" + std::to_string(replay_top_ + replay_shown_) + " of " + std::to_string(replay_rows_);
        c.text(out.width - text_x - static_cast<int>(where.size()) * 6 * s + s, y, s, where, kDim);
    }
    y += page.space.title * s;
    c.rule(pad * s, y, inner_w, std::max(1, s / 2));
    y += page.space.after_line * s;
    entry_x_ = out.x + pad * s;
    entry_w_ = inner_w;
    entry_h_ = row_h;
    const auto row = [&](int index, const std::string &text, bool dim = false) {
        const bool lit = index == selected_;
        if (lit) c.bar(pad * s, y, inner_w, row_h);
        c.text(text_x, y + text_dy, s, text.substr(0, kChars), lit ? kBarText : dim ? kDim : kText);
        y += row_h;
    };
    header_y_ = out.y + y;
    if (replay_on_) row(0, "Stop the replay and go back to your game");
    rows_y_ = out.y + y;
    if (!replay_rows_) row(-1, "None yet. One is saved by itself at every game over.", true);
    for (int i = replay_top_; i < std::min(replay_rows_, replay_top_ + replay_shown_); ++i)
        row(i + extra, replay_armed_ == i ? "Delete this replay?  Delete / Square again: yes" : values.replays[static_cast<std::size_t>(i)]);
    y += page.space.gap * s;
    footer_y_ = out.y + y;
    row(replay_rows_ + extra, "Back");
    y += page.space.before_line * s;
    c.rule(pad * s, y, inner_w, std::max(1, s / 2));
    y += page.space.below_line * s;
    c.text(text_x, y, s, "Enter / Cross: watch   Delete / Square: delete   Esc / Circle: back", kTitle);
    y += page.space.print * s;
    c.text(text_x, y, s, "While one plays: hold Right to go faster, Esc / Circle to stop.", kDim);
}

void Menu::draw_hud(int window_width, int window_height, bool wide, const Hud &hud, const std::string &note, Picture &out) {
    // the game's picture in the window
    int pw = window_width, ph = wide ? window_width * 9 / 16 : window_width * 3 / 4;
    if (ph > window_height) { ph = window_height; pw = wide ? window_height * 16 / 9 : window_height * 4 / 3; }
    const int px = (window_width - pw) / 2, py = (window_height - ph) / 2, s = std::clamp((ph + 60) / 360, 1, 6), edge = 7 * s;
    Picture top;
    if (!note.empty()) draw_note(window_width, window_height, note, top);
    const int strip_h = 22 * s, strip_y = std::max(0, py + ph - edge - strip_h);
    out.x = note.empty() ? px : std::min(px, top.x);
    out.y = note.empty() ? strip_y : std::min(strip_y, top.y);
    out.width = (note.empty() ? px + pw : std::max(px + pw, top.x + top.width)) - out.x;
    out.height = std::min(window_height, strip_y + strip_h) - out.y;
    out.rgba.assign(static_cast<std::size_t>(out.width) * std::max(0, out.height), 0);
    if (!note.empty())
        for (int j = 0; j < top.height && top.y - out.y + j < out.height; ++j)
            std::copy_n(top.rgba.begin() + j * top.width, top.width, out.rgba.begin() + (top.y - out.y + j) * out.width + top.x - out.x);
    Canvas c{out};
    const auto shadowed = [&](int x, int y, const std::string &text, std::uint32_t color) { c.text(x, y, s, text, color, true); };
    const int y = strip_y - out.y, left = px - out.x + edge, right = px - out.x + pw - edge;
    if (hud.rank) {
        const float part = hud.top > 0 ? std::clamp(hud.value / hud.top, 0.0f, 1.0f) : 0.0f;
        // blue, yellow, red as it climbs
        const std::uint32_t color = part < 0.5f ? mix(rgba(96, 176, 255, 255), rgba(255, 220, 80, 255), 2 * part) : mix(rgba(255, 220, 80, 255), rgba(255, 70, 50, 255), 2 * part - 1);
        char text[24];
        std::snprintf(text, sizeof text, "Rank %.2f", static_cast<double>(hud.value));
        shadowed(left, y + s, text, kText);
        const int bar_w = 58 * s, bar_y = y + 11 * s, bar_h = 7 * s, in = std::max(1, s), wide = bar_w - 2 * in;
        c.fill(left - 1, bar_y - 1, bar_w + 2, bar_h + 2, rgba(0, 0, 0, 120));
        c.cell(left, bar_y, bar_w, bar_h, 0);
        c.fill(left + in, bar_y + in, wide, bar_h - 2 * in, rgba(8, 8, 40, 200));
        for (int j = 0; j < bar_h - 2 * in; ++j)
            c.fill(left + in, bar_y + in + j, static_cast<int>(static_cast<float>(wide) * part + 0.5f), 1, mix(mix(color, kText, 0.45f), color, static_cast<float>(j) / static_cast<float>(bar_h - 2 * in)));
        // where it is heading: the game lets it climb to this mark
        const int mark = hud.top > 0 ? static_cast<int>(static_cast<float>(wide - s) * std::clamp(hud.aim / hud.top, 0.0f, 1.0f)) : 0;
        c.fill(left + in + mark, bar_y, s, bar_h, kText);
    }
    if (hud.fast && !hud.replay) shadowed(right - 23 * s, y + 6 * s, ">>4x", kGold);
    if (hud.replay) {
        const std::string title = hud.out_of_step ? "REPLAY - out of step" : hud.fast ? "REPLAY >>" : "REPLAY";
        const auto width = [&](const std::string &t) { return static_cast<int>(t.size()) * 6 * s - s; };
        shadowed(right - width(title), y + s, title, hud.out_of_step ? rgba(255, 110, 90, 255) : kTitle);
        shadowed(right - width(hud.time), y + 12 * s, hud.time, kText);
    }
}

void Menu::draw(int window_width, int window_height, const Values &values, Picture &out) {
    draw_page(window_width, window_height, values, out);
    over_dark(window_width, window_height, out);
}

void Menu::draw_page(int window_width, int window_height, const Values &values, Picture &out) {
    if (page_ == Page::saves) {
        draw_saves(window_width, window_height, values, out);
        return;
    }
    if (page_ == Page::view) {
        draw_view(window_width, window_height, values, out);
        return;
    }
    if (page_ == Page::replays) {
        draw_replays(window_width, window_height, values, out);
        return;
    }
    if (page_ == Page::sound) {
        draw_sound(window_width, window_height, values, out);
        return;
    }
    if (page_ == Page::keys) {
        draw_keys(window_width, window_height, values, out);
        return;
    }
    if (page_ == Page::lobby) {
        draw_lobby(window_width, window_height, values, out);
        return;
    }
    static const std::string kTitleText = "Menu", kHint = "Enter / Cross: OK     F1 / Esc / Circle: back",
                             kLicense[] = {"Beta 1.0.3 - free software, GPL-3.0-or-later", "Source: github.com/Chvddling/Gradius-V-recomp"};
    std::string lines[kEntries];
    int shown_entries = 0;
    for (int i = 0; i < kEntries; ++i) {
        if (!visible(i)) continue;
        lines[i] = entry_text(i, values, quit_armed_, usable(i));
        ++shown_entries;
    }
    const int pad = 8, bar_pad = 5;
    const PageSize page = main_page_size(window_width, window_height, shown_entries);
    const int s = page.letters, row_h = page.row, text_dy = page.text_y();
    out.width = (2 * pad + 2 * bar_pad + kMainPageChars * 6) * s;
    out.height = page.height;
    out.x = std::max(0, (window_width - out.width) / 2);
    out.y = std::max(0, (window_height - out.height) / 2);
    out.rgba.assign(static_cast<std::size_t>(out.width) * out.height, kPanel);
    Canvas c{out};
    c.panel();
    int y = page.space.edge * s;
    c.text((pad + bar_pad) * s, y, s * kTitleSize, kTitleText, kTitle);
    y += page.space.title * s;
    c.rule(pad * s, y, out.width - 2 * pad * s, std::max(1, s / 2));
    y += page.space.after_line * s;
    entry_x_ = out.x + pad * s;
    entry_y_ = out.y + y;
    entry_w_ = out.width - 2 * pad * s;
    entry_h_ = row_h;
    for (int i = 0; i < kEntries; ++i) {
        if (!visible(i)) continue;
        const bool lit = i == selected_;
        if (lit) c.bar(pad * s, y, out.width - 2 * pad * s, row_h);
        c.text((pad + bar_pad) * s, y + text_dy, s, lines[i], lit ? kBarText : usable(i) ? kText : kDim);
        const std::string key = kCommands[i] == Command::load ? cut(values.load_key, 14) : kKeys[i];
        c.text(out.width - (pad + bar_pad) * s - static_cast<int>(key.size()) * 6 * s + s, y + text_dy, s, key, lit ? kBarDim : kDim);
        y += row_h;
    }
    y += page.space.before_line * s;
    c.rule(pad * s, y, out.width - 2 * pad * s, std::max(1, s / 2));
    y += page.space.below_line * s;
    c.text((pad + bar_pad) * s, y, s, kHint, kDim);
    for (const std::string &line : kLicense) c.text((pad + bar_pad) * s, y += page.space.print * s, s, line, kDim);
}

MainSize Menu::main_size(int window_width, int window_height, int rows) {
    const PageSize p = main_page_size(window_width, window_height, rows);
    return {p.letters, p.row, p.height};
}

void Menu::draw_note(int window_width, int window_height, const std::string &text, Picture &out) {
    const int pad = 5, row = 11;  // a '\n' in the text starts another row
    std::vector<std::string> rows(1);
    for (const char ch : text) {
        if (ch == '\n') rows.emplace_back();
        else rows.back() += ch;
    }
    std::size_t longest = 0;
    for (const std::string &r : rows) longest = std::max(longest, letters_of(r));
    const int units_w = 2 * pad + static_cast<int>(longest) * 6, units_h = 2 * pad + 8 + (static_cast<int>(rows.size()) - 1) * row;
    const int s = std::clamp(std::min(window_height / 240, window_width * 9 / 10 / units_w), 1, 6);
    out.width = units_w * s;
    out.height = units_h * s;
    out.x = std::max(0, (window_width - out.width) / 2);
    out.y = std::max(0, window_height / 20);
    out.rgba.assign(static_cast<std::size_t>(out.width) * out.height, kPanel);
    Canvas c{out};
    c.cell(0, 0, out.width, out.height, 0);
    for (std::size_t i = 0; i < rows.size(); ++i)
        c.text((out.width - static_cast<int>(letters_of(rows[i])) * 6 * s) / 2, (pad + static_cast<int>(i) * row) * s, s, rows[i], kBarText);
}

}  // namespace quickmenu
