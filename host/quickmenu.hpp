#pragma once

// The quick menu (F1, or Select then Start / Guide on a controller): a panel drawn over the game picture in the window, while the game
// waits. This file only knows the entries, the highlight and how the panel looks; host/window.cpp opens it, holds the game, feeds it the
// keys and does what an entry asks for. The panel is a picture made here on the CPU (a built-in line font, our own), which the
// window lays over the game's picture: the WebGPU present pass (runtime/src/gs/gpu/overlay.hpp) or the SDL renderer. The game itself,
// its saved pictures and its save states never see it.

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace quickmenu {

enum class Command {
    none, resume, save, load, look, renderer, scale, tex_pack, sharp_2d, deinterlace, bilinear, overscan, widescreen, fullscreen, keys, quit,
    change_keys,        // the main menu's entry that opens the controls/keys page
    input_mode,         // controls page: cycle InputMode (Keyboard + Mouse | Controller)
    controller_device,  // controls page: cycle active Port 1 controller
    key_edit,           // controls page: the highlighted cell waits for input (capturing() is true)
    key_defaults,       // controls page: confirmed restore defaults from modal popup
    sound,              // the main menu's entry that opens the Sound page (the menu switches page by itself)
    volume, mute, music, mute_background, sound_device, sound_slow,  // the Sound page's rows
    all_stages,         // Gradius V: Stage Select offers everything
    rank_meter,         // Gradius V: the rank drawn over the picture
    view_page,          // Gradius V: the main menu's entry that opens the Hitbox and shots page
    yellow_shots, hitbox, hitbox_hue, hitbox_saturation, hitbox_brightness, hitbox_transparency,  // its rows
    replays,            // Gradius V: the main menu's entry that opens the Replays page
    replay_play, replay_stop, replay_delete,  // the Replays page
    saves,              // Gradius V: the main menu's entry that opens the Save states page
    save_new, save_bind, save_load, save_name, save_named, save_delete,  // its rows, what can be done with a state, the end of naming
    lobby, lobby_host, lobby_refresh, lobby_join, lobby_back, lobby_incompatible, lobby_full
};

enum class CaptureColumn : std::uint8_t { None = 0, KeyboardMouse = 1, Controller = 2 };

struct CaptureState {
    CaptureColumn column = CaptureColumn::None;
    int row = -1;                  // Action index (0..kChangeableCount-1)
    std::uint32_t deadline_ms = 0; // now_ms + 3000
    int last_shown_sec = 0;        // 3, 2, 1 (triggers redraw only on tick change)
};

// What the entries show; the window fills it in before each drawing.
struct Values {
    std::string look;       // "Sharp + smooth edges"
    std::string renderer;   // "classic", "new (PCSX2)": who draws
    int scale_now = 1;      // the inner resolution the game runs at
    int scale_next = 1;     // the one written in keys.ini for the next start
    bool scale_locked = false;  // PS2_SCALE is set: keys.ini does not count
    int sharp_now = 1, sharp_next = 1;  // the 2D art filter (0 soft, 1 sharp, 2 sharpest): this run's, and keys.ini's for the next start
    bool sharp_locked = false;  // PS2_SHARP_2D is set
    bool tex_pack_loaded = false;  // the renderer that draws found replacements in the chosen texture pack (else the row says so and cannot switch)
    bool tex_pack_on = true;       // its replacements are drawn
    int overscan = 0;           // overscan crop preset (0 off, 1 3%, 2 5%, 3 7%, 4 10%)
    int deinterlace = 0;        // 0 auto, 1 off, 2 blend (classic renderer only; hidden with PCSX2's)
    int bilinear = -1;          // -1 auto (as the look says), 0 off (nearest), 1 smooth, 2 sharp (classic renderer only; hidden with PCSX2's)
    bool widescreen = false;    // 16:9 picture (and the game's widescreen patch words, when the run has them)
    bool widescreen_built = false;  // the 16:9 picture is built into the game (its patch): the row cannot switch it
    bool fullscreen = false;
    // the controls/keys page: input mode, controller selector, 2-column binding rows, and status note
    int input_mode = 0;            // 0 KeyboardMouse, 1 Controller
    std::string input_mode_name;   // "Keyboard + Mouse", "Controller"
    std::string controller_label;  // "Xbox 360 Controller (1/2)" or "None detected"
    struct KeyRow {
        std::string label, keys, pad;
    };
    std::vector<KeyRow> key_rows;
    std::string key_note;
    std::string lobby_game_id;
    bool lobby_pal = true;
    std::string lobby_status;
    struct LobbyRoom {
        std::string title, address, game_id;
        int port = 28960;
        int rollback_frames = 8;
        bool pal = true;
        bool compatible = true;
        bool in_progress = false;
    };
    std::vector<LobbyRoom> lobby_rooms;
    // the Sound page
    int volume = 100;              // percent
    bool mute = false, mute_background = false, music = true, all_stages = true, rank_meter = true;
    bool yellow_shots = true, hitbox = true;
    int hitbox_hue = 0, hitbox_saturation = 100, hitbox_brightness = 100, hitbox_transparency = 0;
    std::uint32_t hitbox_color = 0;  // as it is drawn, red in the low byte
    struct SaveRow {
        std::string name, stage, score, date;
        bool active = false;       // the load button's
    };
    std::vector<SaveRow> saves;    // the Save states page, the newest first
    int saves_most = 100;
    std::string save_note;         // what happened last
    std::string load_bind, load_key, load_name;  // "F8 / R3", "F8", the load button's state ("" none)
    std::vector<std::string> replays;  // the Replays page: a line for each, the newest first
    bool replay_on = false;        // one plays now
    std::string sound_device;      // what plays now: "System default", "Speakers (USB Audio)"
    bool device_locked = false;    // SDL_AUDIO_DEVICE_NAME is set
    bool sound_as_it_comes = false;
    bool slow_locked = false;      // PS2_AUDIO_STRETCH is set
    std::string sound_note;        // a message about the device ("... is not there: ..."), shown instead of the row's help
};

// The panel: straight (not premultiplied) RGBA, one std::uint32_t per pixel with red in the low byte, placed at x, y in window pixels.
struct Picture {
    std::vector<std::uint32_t> rgba;
    int width = 0, height = 0, x = 0, y = 0;
};

struct MainSize {
    int letters, row, height;  // window pixels: one pixel of the font, a row, the panel
};

class Menu {
public:
    bool is_open() const { return open_; }
    void open();
    void close() { open_ = false; }
    void move(int delta);                      // up (-1) and down (+1), round at the ends
    Command choose();                          // Enter, Cross, a click: what the highlighted entry does (Quit asks once: the first time it only arms itself)
    Command side(int delta = 1);               // left (-1) and right (+1): entries that cycle values or switch binding columns, else none
    bool quit_armed() const { return quit_armed_; }
    bool select_at(int x, int y);
    // --- the controls/keys page (Change keys): input mode, controller selector, 2-column table, 3s capture, defaults popup ---
    bool on_keys_page() const { return page_ == Page::keys; }
    // the renderer that draws does not know the picture look, the 2D filter and the overscan crop (PCSX2's): they are dim and passed over.
    // Deinterlace and Bilinear are Classic-renderer-only and are hidden completely when PCSX2's renderer is active.
    void set_picture_entries(bool usable);
    void set_bilinear_entry(bool usable);  // the look uses the filter (soft and crisp; the sharp looks enlarge in another way); else the entry is dim
    void set_renderer_entry(bool usable) { renderer_entry_ = usable; }  // the program has two renderers; else the entry is dim
    // --- the Replays page: a scrolling list ("Stop the replay" above it while one plays, "Back" below it) ---
    void open_replays();                       // the page by itself (F4)
    bool on_replays_page() const { return page_ == Page::replays; }
    void set_replays(int count, bool playing);
    int replay_index() const { const int i = selected_ - (replay_on_ ? 1 : 0); return i >= 0 && i < replay_rows_ ? i : -1; }
    Command ask_delete();                      // Delete / Square: the first time it only asks
    // --- the Save states page: "Save a new state", "Load button", the states, "Back"; Enter on a state opens a meter with what can be done with it ---
    void open_saves();                         // the page by itself (F5)
    bool on_saves_page() const { return page_ == Page::saves; }
    void set_saves(int count);
    void show_save(int index);                 // moves the highlight there
    int save_index() const { const int i = selected_ - 2; return i >= 0 && i < save_rows_ ? i : -1; }
    bool asks_what() const { return save_action_ >= 0; }
    // naming: letters come from the keyboard (type, erase) or from the board that a controller walks over
    void start_naming(const std::string &name, int most);
    bool naming() const { return naming_; }
    void type(const std::string &letters);     // UTF-8
    void erase();
    const std::string &name() const { return name_; }
    void name_step(int dx, int dy);
    Command name_press();                      // the board's highlighted key; save_named: it is done
    Command name_done();
    void name_cancel() { naming_ = false; }
    void open_keys_at(int row, CaptureColumn col);
    bool on_lobby_page() const { return page_ == Page::lobby; }
    int lobby_room_index() const { return selected_ - 2; }
    void set_lobby_rooms(int count) {
        // Keep the Back row selected as advertisements arrive or expire; otherwise a moving row could become Join.
        if (page_ == Page::lobby && selected_ == lobby_rooms_ + 2) selected_ = count + 2;
        lobby_rooms_ = count;
        selected_ = std::clamp(selected_, 0, lobby_rooms_ + 2);
        fit_lobby();
    }
    void set_tex_pack_row(bool shown);  // a texture pack was chosen for this game (PS2_TEX_PACK); else the menu has no such row
    void set_tex_pack_usable(bool usable) { tex_pack_usable_ = usable; }  // left/right on the texture pack row switch it only when a pack is in use
    std::string row_text(Command c, const Values &v) const;              // the main page's line for `c` as it is drawn; "" when hidden
    void set_key_rows(int count) { key_rows_ = count; }
    void set_input_mode(int mode);             // 0 KeyboardMouse, 1 Controller
    bool capturing() const { return capture_.column != CaptureColumn::None; }
    const CaptureState &capture_state() const { return capture_; }
    CaptureColumn active_column() const { return active_col_; }
    int key_row() const;                       // action index (0..key_rows_-1) when on a binding row, else -1
    void start_capture(CaptureColumn col, int action_row, std::uint32_t now_ms);
    void stop_capture();
    bool tick_capture(std::uint32_t now_ms, bool &timed_out);
    bool is_in_capture_cell(int x, int y) const;
    bool defaults_popup_open() const { return defaults_popup_; }
    void defaults_popup_cancel();
    int defaults_popup_hit(int x, int y) const;  // 0 = Yes, 1 = Cancel, -1 = outside
    bool back();                               // from the keys or the Sound page to the main page (or closes defaults popup); false when already on main
    // --- the Sound page: the same panel, one line per setting ---
    bool on_sound_page() const { return page_ == Page::sound; }
    bool on_view_page() const { return page_ == Page::view; }
    // The mouse on the volume's bar, as the last drawing put it: the percent under the pointer, -1 when it is not on the bar. While the
    // button is held (`dragging`) only the x counts and the ends stop it.
    int volume_at(int x, int y, bool dragging) const;
    void draw(int window_width, int window_height, const Values &values, Picture &out);
    // the main page's size with so many rows (the test asks for more than there are today)
    static MainSize main_size(int window_width, int window_height, int rows);
    // A small panel with one line of text at the top of the window (for a few seconds after the menu is closed: "Saved", "Loaded"), or a few
    // lines ('\n' between them), each in the middle
    static void draw_note(int window_width, int window_height, const std::string &text, Picture &out);

    // Over the running game: the rank (bottom left of the game's picture) and the replay's time (bottom right). `note` as draw_note, if any.
    struct Hud {
        bool rank = false, replay = false, fast = false, out_of_step = false;
        float value = 0, top = 3, aim = 0;
        std::string time;
    };
    static void draw_hud(int window_width, int window_height, bool wide, const Hud &hud, const std::string &note, Picture &out);

private:
    bool open_ = false;
    int selected_ = 0;
    bool picture_entries_ = true, renderer_entry_ = false, bilinear_entry_ = true;
    bool tex_pack_row_ = false, tex_pack_usable_ = false;
    bool usable(int entry) const;
    bool visible(int entry) const;
    bool quit_armed_ = false;  // Quit was chosen once; the next Enter ends the game, anything else takes it back
    enum class Page { main, keys, sound, lobby, replays, view, saves } page_ = Page::main;
    int lobby_rooms_ = 0;
    int lobby_top_ = 0, lobby_shown_ = 0;
    std::vector<bool> lobby_compatible_, lobby_in_progress_;
    void fit_lobby();          // scrolls the discovered-session list around the highlighted session
    void draw_lobby(int window_width, int window_height, const Values &values, Picture &out);
    void draw_view(int window_width, int window_height, const Values &values, Picture &out);
    int replay_rows_ = 0, replay_top_ = 0, replay_shown_ = 10, replay_armed_ = -1;
    bool replay_on_ = false;
    void fit_replays();
    void draw_replays(int window_width, int window_height, const Values &values, Picture &out);
    int save_rows_ = 0, save_top_ = 0, save_shown_ = 10, save_action_ = -1;
    bool save_armed_ = false, naming_ = false;
    std::string name_;
    int name_most_ = 28, name_x_ = 0, name_y_ = 0;
    int cell_x_ = 0, cell_y_ = 0, cell_w_ = 0, cell_h_ = 0;  // the meter's or the board's first cell, as drawn last
    void fit_saves();
    void draw_saves(int window_width, int window_height, const Values &values, Picture &out);
    void draw_naming(Picture &out, int s);
    void open_page(Page page);
    void draw_page(int window_width, int window_height, const Values &values, Picture &out);
    int main_selected_ = 0;    // the main page's highlight while another page is shown
    int input_mode_ = 0;       // 0 KeyboardMouse, 1 Controller
    int key_rows_ = 0, top_ = 0;  // controls page: number of binding actions, first action row shown
    int table_shown_ = 10;     // binding rows that fit in the window
    int keys_shown_ = 0;       // binding rows the last drawing showed
    CaptureColumn active_col_ = CaptureColumn::KeyboardMouse;
    CaptureState capture_;
    bool defaults_popup_ = false;
    int defaults_popup_choice_ = 1;  // 0 = Yes, 1 = Cancel
    int header_rows() const { return input_mode_ == 1 ? 2 : 1; }
    int table_rows() const { return key_rows_; }
    int footer_rows() const { return 2; }  // Restore Defaults, Back
    void fit();                // scrolls the binding table so that the highlighted action row is shown
    int count() const;         // lines that can be highlighted on the current page
    void draw_keys(int window_width, int window_height, const Values &values, Picture &out);
    void draw_sound(int window_width, int window_height, const Values &values, Picture &out);
    int header_y_ = 0, rows_y_ = 0, footer_y_ = 0;
    int km_col_x_ = 0, km_col_w_ = 0, pad_col_x_ = 0, pad_col_w_ = 0;
    int cap_x_ = 0, cap_y_ = 0, cap_w_ = 0, cap_h_ = 0;
    int popup_yes_x_ = 0, popup_yes_y_ = 0, popup_yes_w_ = 0, popup_yes_h_ = 0;
    int popup_cancel_x_ = 0, popup_cancel_y_ = 0, popup_cancel_w_ = 0, popup_cancel_h_ = 0;
    int bar_x_ = 0, bar_y_ = 0, bar_w_ = 0, bar_h_ = 0;  // the volume's bar, in window pixels
    // where the last drawing put the entries, for the mouse
    int entry_x_ = 0, entry_y_ = 0, entry_w_ = 0, entry_h_ = 0;
};

}  // namespace quickmenu
