// [arcade] Controllers for the No Mercy Arcade mod (its operator menu, F2), the way the arcade
// ports have them (Terrordrome's operator menu: CONTROLS):
//   - known layouts: SDL's own, recompcontrollerdb.txt, gamecontrollerdb.txt (the community database,
//     about 2,000 controllers) and controller_map.txt (the ones set up in the operator menu), all next
//     to the exe;
//   - anything else (arcade encoders, odd pads): CONTROLLER SETUP, each control pressed in turn; the
//     result is an SDL layout for that controller (its GUID), saved to controller_map.txt;
//   - player 1 = the first controller, player 2 the second (SWAP CONTROLLERS 1/2);
//   - the pad's BACK / SELECT is the player's coin.
// The mod calls these through RECOMP_IMPORT (recomp_arcade_*). Strings go in and out of the game's
// memory a byte at a time (MEM_B: the game's byte order).
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <fstream>
#include <filesystem>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "SDL.h"
#include "json/json.hpp"
#include "ultramodern/ultramodern.hpp"
#include "arcade_host.h"
#include "recompinput/recompinput.h"
#include "recompinput/players.h"
#include "recompinput/profiles.h"
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"

namespace {

// The game's own folder (a local shorthand).
std::filesystem::path program_folder() { return arcade::program_folder(); }

// The controller a player has: the one recompinput gave the player (a known layout), else one of the
// controllers without a layout (raw joysticks: opened here), in the order they're plugged in.
std::vector<SDL_Joystick*> raw_joys;    // (opened raw joysticks, by device order)

// Keeps the list of raw joysticks (ones SDL has no controller layout for) up
// to date: closes those unplugged or that have a layout now, and opens new
// ones. A scripted run opens none.
void refresh_raw() {
    // close the ones gone or that have a layout now (recompinput has them as controllers)
    for (size_t i = 0; i < raw_joys.size();) {
        SDL_Joystick* j = raw_joys[i];
        bool gone = !SDL_JoystickGetAttached(j);
        SDL_JoystickID id = SDL_JoystickInstanceID(j);
        bool now_known = false;
        for (int d = 0; d < SDL_NumJoysticks(); d++)
            if (SDL_JoystickGetDeviceInstanceID(d) == id && SDL_IsGameController(d)) now_known = true;
        if (gone || now_known) {
            SDL_JoystickClose(j);
            raw_joys.erase(raw_joys.begin() + i);
        } else {
            i++;
        }
    }
    // ([arcade 2026-12-01] a scripted run -- the tests, WCW_INPUT=script -- opens none: the PC's controllers aren't its input)
    if (recompinput::scripted_input()) return;
    for (int d = 0; d < SDL_NumJoysticks(); d++) {
        // (ctrlwiz 2026-11-29: SDL's virtual joysticks too, as any other -- one without a layout is a raw joystick like the rest;
        //  the tests' pads, WCW_VPADS_RAW, are how a raw joystick's setup is tested)
        if (SDL_IsGameController(d)) continue;
        SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(d);
        bool have = false;
        for (SDL_Joystick* j : raw_joys) if (SDL_JoystickInstanceID(j) == id) have = true;
        if (!have) {
            SDL_Joystick* j = SDL_JoystickOpen(d);
            if (j != nullptr) raw_joys.push_back(j);
        }
    }
}

// The controller assigned to a player (0..3), or null if he has none.
SDL_GameController* player_controller(int player) {
    if (player < 0 || player > 3) return nullptr;       // (ctrlfix 2026-11-28: players 1-4 -- CONTROLLER SETUP for P3 and P4)
    if (!recompinput::players::get_player_is_assigned(player)) return nullptr;
    return recompinput::players::get_player(player).controller;
}

// the joystick behind a player's controls (a known controller's, or a raw one)
SDL_Joystick* player_joystick(int player) {
    if (SDL_GameController* c = player_controller(player)) return SDL_GameControllerGetJoystick(c);
    refresh_raw();
    // raw joysticks go to the players without a controller, in order
    int k = 0;
    for (int p = 0; p < 4; p++) {
        if (player_controller(p) != nullptr) continue;
        if (p == player) return k < (int)raw_joys.size() ? raw_joys[k] : nullptr;
        k++;
    }
    return nullptr;
}

// Writes a string into game memory for the menus: upper case, printable ASCII
// only (anything else becomes '?'), cut to fit and zero-terminated.
void put_string(uint8_t* rdram, gpr addr, int len, const std::string& s) {
    int n = 0;
    for (; n < (int)s.size() && n < len - 1; n++) {
        char c = s[n];
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        if (c < 32 || c > 126) c = '?';
        MEM_B(n, addr) = (uint8_t)c;
    }
    MEM_B(n, addr) = 0;
}

// Reads a zero-terminated string of at most max characters from game memory.
std::string get_string(uint8_t* rdram, gpr addr, int max) {
    std::string s;
    for (int i = 0; i < max; i++) {
        char c = (char)MEM_B(i, addr);
        if (!c) break;
        s += c;
    }
    return s;
}

// ---- controller setup ---------------------------------------------------------------------------
Sint16 rest[4][16];
int settle[4];
bool learning[4];       // (a player's CONTROLLER SETUP on: pad_learn_start .. pad_learn_apply -- arcade_pads_capture_hold)
// (ctrlfix 2026-11-28: the mapping wizard's choices must stick and show on the manual mapping pages;
//  they did not. The setup used to write an SDL layout for the controller --
//  controller_map.txt, one line per controller MODEL (its GUID) -- while the BUTTONS & STICK pages show and change the
//  N64 rows (controls_n64.json, by player). So nothing the setup chose ever showed on the pages; every pad of that model,
//  any player's, got it (a second player's setup on the same model of pad undid the first's); and a pad reported under
//  another GUID the next start had none of it. Now a controller the game has a layout for (any it knows, or one set up
//  before) is set up as the pages do it: what each step reads is the controller's own button / stick / trigger, and the
//  setup's end binds the PLAYER'S rows to them (his P1..P4 CONTROLLER: BUTTONS & STICK page, saved in controls_n64.json)
//  -- no layout written. Only a controller without a layout (a raw joystick, an arcade encoder) still gets one, since the
//  game can't read it without; its rows are then the layout's.)
bool learn_logical[4];  // (this setup reads the controller's own controls: learn_read / learn_apply)
recompinput::InputField held_on(SDL_GameController* c, bool sticks_only);
bool learn_bind(int player, const std::vector<std::string>& el);
// (ctrlwiz 2026-11-29, a player report on 0.87.0: an Xbox Series controller's mapping wizard read neither thumbstick, nor a
//  stick click, at its ANALOG STICK step -- every time. A layout in controller_map.txt takes the place of the controller's
//  own: SDL reads the pad through it alone. The setups before ctrlfix (0.86 and the 0.87 work before it) wrote one for
//  every controller set up, known ones too, with only the d-pad and the buttons in it -- no leftx / lefty / rightx / righty,
//  no rightstick (0.86's had no stick steps at all; GitHub issue #3 was its sticks dead after it). An update keeps that
//  file, so such a pad still reads through it: the 0.87.0 wizard, set up on the controller's own controls through its
//  layout, can't see a stick or a click the layout leaves out -- not at the LEFT STICK step, not at the ANALOG STICK step.
//  And a raw joystick's own setup layout (still made by the wizard) has only what its first setup gave it: a second setup
//  read through it couldn't add a stick the first one skipped.
//  So the wizard knows which layouts are its own (the lines of controller_map.txt, as loaded) and what each replaced:
//   - a line over a controller SDL has a layout of its own for (SDL's, the databases': the earlier setups' lines): the setup
//     reads the controller on that own layout -- every stick and click -- binds the player's rows as for any known pad, and
//     the earlier line goes (its choices are the player's rows now); a setup that ends with nothing puts it back;
//   - a line for a controller without one (a raw joystick's): the setup reads the joystick's raw controls again, as its
//     first setup did, and makes its layout anew.)
struct SetupLine { std::string guid, line, own; };   // (own: the controller's own layout the line replaced; "" none -- a raw joystick)
std::vector<SetupLine> setup_lines;                  // (controller_map.txt's lines for this platform, in the file's order)
int learn_retire[4] = { -1, -1, -1, -1 };            // (a setup on a controller's own layout: the index of the line it replaces)

// a GUID with its name's CRC left out (SDL matches a layout to a controller that way)
SDL_JoystickGUID guid_no_crc(SDL_JoystickGUID g) { g.data[2] = 0; g.data[3] = 0; return g; }
// the controller_map.txt line whose layout a joystick has (-1 none)
int setup_line_of(SDL_Joystick* j) {
    if (j == nullptr) return -1;
    const SDL_JoystickGUID g = guid_no_crc(SDL_JoystickGetGUID(j));
    for (int k = 0; k < (int)setup_lines.size(); k++) {
        const SDL_JoystickGUID h = guid_no_crc(SDL_JoystickGetGUIDFromString(setup_lines[k].guid.c_str()));
        if (memcmp(g.data, h.data, sizeof g.data) == 0) return k;
    }
    return -1;
}
// Atomically writes text to `file` via `<file>.tmp` + flush/close check + replace,
// so a crash or full disk mid-write never truncates or corrupts user config files.
bool write_text_atomic(const std::filesystem::path& file, const std::string& content) {
    std::filesystem::path tmp = file;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return false;
        out.write(content.data(), std::streamsize(content.size()));
        out.flush();
        if (!out.good()) {
            out.close();
            std::error_code ec;
            std::filesystem::remove(tmp, ec);
            return false;
        }
        out.close();
        if (out.fail()) {
            std::error_code ec;
            std::filesystem::remove(tmp, ec);
            return false;
        }
    }
#ifdef _WIN32
    if (!MoveFileExW(tmp.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::error_code ec;
        std::filesystem::remove(tmp, ec);
        return false;
    }
    return true;
#else
    std::error_code ec;
    std::filesystem::rename(tmp, file, ec);
    if (ec) {
        std::error_code ec2;
        std::filesystem::remove(tmp, ec2);
        return false;
    }
    return true;
#endif
}
// controller_map.txt written again from setup_lines (after one is replaced or dropped)
void save_setup_lines() {
    // (the lines for other platforms -- not in setup_lines -- are kept as they were)
    std::filesystem::path file = program_folder() / "controller_map.txt";
    std::vector<std::string> keep;
    {
        std::ifstream in(file);
        std::string line;
        while (std::getline(in, line)) {
            if (line.empty() || line[0] == '#') { if (!line.empty()) keep.push_back(line); continue; }
            const size_t p = line.find("platform:");
            if (p != std::string::npos && line.compare(p + 9, strlen(SDL_GetPlatform()), SDL_GetPlatform()) != 0) keep.push_back(line);
        }
    }
    std::string buf;
    for (const std::string& l : keep) { buf += l; buf += '\n'; }
    for (const SetupLine& s : setup_lines) { buf += s.line; buf += '\n'; }
    if (!write_text_atomic(file, buf)) {
        fprintf(stderr, "[pads] NOT saved: could not atomically write controller_map.txt\n");
    }
}
// a setup on a controller's own layout ended: with the player's rows set the earlier line goes; else it's put back
void learn_retire_end(int player, bool set_up) {
    const int k = learn_retire[player];
    learn_retire[player] = -1;
    if (k < 0 || k >= (int)setup_lines.size()) return;
    if (!set_up) {
        SDL_GameControllerAddMapping(setup_lines[k].line.c_str());
        fprintf(stderr, "[pads] mapping wizard (player %d): nothing set -- the controller's earlier setup layout put back\n", player + 1);
        return;
    }
    setup_lines.erase(setup_lines.begin() + k);
    save_setup_lines();
    fprintf(stderr, "[pads] mapping wizard (player %d): the earlier setup's layout for this controller removed from controller_map.txt -- it"
                    " reads on its own layout, the player's rows hold the choices\n", player + 1);
}

// CONTROLLER SETUP, reading: what the player is holding now, as text. For a
// controller with a layout it is one of its own controls; for a raw joystick
// it is a button ("b3"), a hat direction or an axis half. Empty when nothing
// is held; "?" for something held that can't be used.
std::string learn_read(int player) {
    if (learn_logical[player]) {                    // (a controller with a layout: its own controls, as the pages read them)
        SDL_GameController* c = player_controller(player);
        if (c == nullptr) return "";
        const recompinput::InputField f = held_on(c, false);
        if (f.is_empty()) return "";
        char sz[16];
        if (f.input_type == recompinput::InputType::ControllerDigital) snprintf(sz, sizeof sz, "b%d", f.input_id);
        else {
            const int axis = abs(f.input_id) - 1;
            if (axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) snprintf(sz, sizeof sz, "t%d", axis);
            else snprintf(sz, sizeof sz, "%ca%d", f.input_id > 0 ? '+' : '-', axis);   // (a stick's half: "+a2")
        }
        return sz;
    }
    SDL_Joystick* j = player_joystick(player);
    if (j == nullptr) return "";
    if (settle[player] > 0) {                       // (the axes' resting values, the first few reads)
        settle[player]--;
        for (int a = 0; a < 16 && a < SDL_JoystickNumAxes(j); a++) rest[player][a] = SDL_JoystickGetAxis(j, a);
        return "?";
    }
    char sz[16];
    for (int b = 0; b < SDL_JoystickNumButtons(j) && b < 64; b++)
        if (SDL_JoystickGetButton(j, b)) { snprintf(sz, sizeof sz, "b%d", b); return sz; }
    for (int h = 0; h < SDL_JoystickNumHats(j) && h < 4; h++) {
        Uint8 v = SDL_JoystickGetHat(j, h);
        if (v == SDL_HAT_UP || v == SDL_HAT_DOWN || v == SDL_HAT_LEFT || v == SDL_HAT_RIGHT) {
            snprintf(sz, sizeof sz, "h%d.%d", h, v);
            return sz;
        }
    }
    for (int a = 0; a < SDL_JoystickNumAxes(j) && a < 16; a++) {
        int v = SDL_JoystickGetAxis(j, a), r = rest[player][a];
        if (abs(v - r) < 20000) continue;
        if (r < -16000) snprintf(sz, sizeof sz, "a%d", a);            // (a trigger resting at one end)
        else if (r > 16000) snprintf(sz, sizeof sz, "a%d~", a);
        else snprintf(sz, sizeof sz, "%ca%d", v > r ? '+' : '-', a);
        return sz;
    }
    return "";
}

// The layout's targets, in the order the mod asks for the controls (its CONTROLLER SETUP): the pad
// buttons the game's default bindings put the N64's controls on (main.cpp's defaults: move on the
// d-pad / left stick, A south, B west, Z left stick click, L / R the triggers, C up / down north /
// east, C left / right the shoulders), START, and BACK for the coin.
// (2026-11-26, ctrlmap: the mapping wizard must also map the analog stick and SPECIAL) Then the N64
// analog stick and SPECIAL, as the BUTTONS & STICK pages have them (controls_n64.json's STICK_UP .. STICK_RIGHT and
// SPECIAL; factory: the right stick and R3): slots 15-18 the stick's up, down, left, right -- a stick moved comes as its two
// whole axes ("*a3" in 15 for up / down, "*a2" in 17 for left / right, 16 and 18 empty), a stick of buttons as four
// elements; slot 19 SPECIAL. They go on the stick and the button the player's own rows read (wizard_targets).
// (round 2, the same day -- a player, GitHub issue #3: "Input setup doesn't recognize either joystick ... I like to keep
//  movement mapped to both the D-Pad and the left stick ... the left stick isn't recognized". A layout from the setup
//  never had leftx / lefty, and the d-pad rows read the left stick there (factory "D-PAD UP / LEFT STICK UP"): a pad
//  the game doesn't know had no left stick after it. Slots 20 and 21: the LEFT STICK step's two whole axes ("*a0" left /
//  right, "*a1" up / down) -- the layout's leftx / lefty, the player's d-pad rows made to read it too.)
const char* const targets[] = { "dpup", "dpdown", "dpleft", "dpright", "a", "x", "leftstick", "lefttrigger",
    "righttrigger", "y", "b", "leftshoulder", "rightshoulder", "start", "back",
    "-righty", "+righty", "-rightx", "+rightx", "rightstick", "-leftx", "-lefty" };
constexpr int n_targets = sizeof(targets) / sizeof(targets[0]);
constexpr int n_button_targets = 15, slot_stick = 15, slot_special = 19, slot_move = 20;

// (with the bindings, below) the layout's names for the wizard's stick and SPECIAL, from the player's rows as in play; and
// his rows made to read them where they don't
struct WizardTargets { bool left_stick = false; std::string special = "rightstick"; bool bind_stick = false, bind_special = false; };
WizardTargets wizard_targets(int player, bool move);
void wizard_rows(int player, const WizardTargets& t, bool stick, bool special, bool move);

// CONTROLLER SETUP, finishing: turns the inputs the player pressed for each
// prompt into bindings. For a controller with a layout they become his own
// rows; for a raw joystick they become an SDL layout line, saved to
// controller_map.txt and added to SDL so the joystick is a controller from
// then on. If every prompt was skipped nothing changes. Returns whether a
// setup was applied.
bool learn_apply(int player, const std::vector<std::string>& el) {
    bool any = false;
    for (const std::string& e : el) if (!e.empty()) any = true;
    if (!any) { learn_retire_end(player, false); return false; }   // (all skipped: the layout stays as it was)
    if (learn_logical[player]) {                    // (his rows, not a layout: above)
        const bool ok = learn_bind(player, el);
        learn_retire_end(player, ok);
        return ok;
    }
    SDL_Joystick* j = player_joystick(player);
    if (j == nullptr) return false;
    char guid[40];
    SDL_JoystickGetGUIDString(SDL_JoystickGetGUID(j), guid, sizeof guid);
    std::string name = SDL_JoystickName(j) ? SDL_JoystickName(j) : "";
    for (char& c : name) if (c == ',') c = ' ';
    if (name.empty()) name = "Arcade controller";
    std::string map = std::string(guid) + "," + name + ",";
    bool stick = false, special = (int)el.size() > slot_special && !el[slot_special].empty();
    for (int k = slot_stick; k < slot_stick + 4 && k < (int)el.size(); k++) stick |= !el[k].empty();
    const bool move = (int)el.size() > slot_move + 1 && !el[slot_move].empty() && !el[slot_move + 1].empty();
    const WizardTargets wt = wizard_targets(player, move);
    for (int k = 0; k < n_targets && k < (int)el.size(); k++) {
        if (el[k].empty()) continue;
        std::string t = targets[k];
        if (k >= slot_stick && k < slot_stick + 4 && wt.left_stick) t.replace(t.find("right"), 5, "left");
        if (k == slot_special) t = wt.special;
        std::string e = el[k];
        if (e[0] == '*') {                          // (a stick moved: its whole axis, "righty:a3")
            if (k == slot_stick || k == slot_stick + 2 || k >= slot_move) map += t.substr(1) + ":" + e.substr(1) + ",";
            continue;
        }
        // (2026-11-09) A button on a whole axis (`a4`) counts as pressed from the middle of the axis up, so one that reads 0 at rest is
        // held for good: a Switch Pro Controller's ZL / ZR before their first press showed C-right stuck on. A button gets the half of
        // the axis it moves into. The triggers are axes in the layout and keep the whole range. (A stick of buttons: each one on
        // its half of the stick's axis, "-righty:b4".)
        bool trigger = t == "lefttrigger" || t == "righttrigger";
        if (!trigger && e[0] == 'a') e = e.back() == '~' ? "-" + e.substr(0, e.size() - 1) : "+" + e;
        map += t + ":" + e + ",";
    }
    map += std::string("platform:") + SDL_GetPlatform() + ",";   // (ctrlwiz: this system's -- it was "Windows" on every one)
    const bool had_layout = player_controller(player) != nullptr;
    int r = SDL_GameControllerAddMapping(map.c_str());
    // (ctrlwiz) a joystick that had no layout is a controller now -- but SDL announces a controller only when it's plugged in
    // (CONTROLLERDEVICEADDED; a layout added for one already there sends nothing: probe 2026-11-29), and recompinput opens and
    // gives a player a controller on that event. So it's announced here as it would be at plug-in: the player's controller
    // from now on, not only after a restart.
    if (r >= 0 && !had_layout) {
        for (int d = 0; d < SDL_NumJoysticks(); d++) {
            if (SDL_JoystickGetDeviceInstanceID(d) != SDL_JoystickInstanceID(j) || !SDL_IsGameController(d)) continue;
            SDL_Event ev{};
            ev.type = SDL_CONTROLLERDEVICEADDED;
            ev.cdevice.which = d;
            SDL_PushEvent(&ev);
            fprintf(stderr, "[pads] mapping wizard (player %d): the joystick is a controller now (announced as plugged in)\n", player + 1);
        }
    }
    fprintf(stderr, "[arcade] mapping wizard (player %d): %s -> %d %s\n", player + 1, map.c_str() + std::string(guid).size() + 1 + name.size() + 1, r, r < 0 ? SDL_GetError() : "");   // (privacy 2026-11-13: the layout without the controller's ID and name)
    if (r >= 0) wizard_rows(player, wt, stick, special, move);
    // controller_map.txt: this controller's line replaced (ctrlwiz: by the controller, as SDL matches it -- the GUID without
    // its name's CRC; the line's string compared before)
    const int k = setup_line_of(j);
    if (k >= 0) { setup_lines[k].guid = guid; setup_lines[k].line = map; }
    else setup_lines.push_back({ guid, map, "" });
    save_setup_lines();
    return r >= 0;
}

// ---- the exports ---------------------------------------------------------------------------------
// recomp_arcade_pad_name(player, buf, len) -> 1 when the player has a controller (its name in buf; "NONE")
void pad_name(uint8_t* rdram, recomp_context* ctx) {
    int player = _arg<0, int>(rdram, ctx);
    gpr buf = ctx->r5;
    int len = _arg<2, int>(rdram, ctx);
    std::string name = "NONE";
    int ret = 0;
    if (SDL_GameController* c = player_controller(player)) {
        const char* n = SDL_GameControllerName(c);
        name = n ? n : "CONTROLLER";
        ret = 1;
    } else if (SDL_Joystick* j = player_joystick(player)) {
        const char* n = SDL_JoystickName(j);
        name = std::string(n ? n : "CONTROLLER") + " (NO LAYOUT)";
        ret = 2;
    }
    if (len > 0) put_string(rdram, buf, len, name);
    _return(ctx, ret);
}

// recomp_arcade_pad_buttons(player) -> bit 0: BACK (coin), bit 1: START, bit 2: SOUTH, bit 3: EAST,
// bits 4-7: d-pad up, down, left, right (the left stick counts), for the menus and the input test
void pad_buttons(uint8_t* rdram, recomp_context* ctx) {
    int player = _arg<0, int>(rdram, ctx);
    uint32_t bits = 0;
    if (!recompinput::game_input_disabled()) {
        if (SDL_GameController* c = player_controller(player)) {
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_BACK)) bits |= 1;
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_START)) bits |= 2;
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_A)) bits |= 4;
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_B)) bits |= 8;
            int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX), y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_UP) || y < -16000) bits |= 0x10;
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_DOWN) || y > 16000) bits |= 0x20;
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_LEFT) || x < -16000) bits |= 0x40;
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || x > 16000) bits |= 0x80;
        }
    }
    _return(ctx, bits);
}

// The player argument of a mod call, clamped to 0..3.
int arg_player(uint8_t* rdram, recomp_context* ctx) { int p = _arg<0, int>(rdram, ctx); return p < 0 ? 0 : p > 3 ? 3 : p; }

// recomp_arcade_pad_learn_start(player) -> 2 a controller with a layout (its own controls are read; the setup binds the
// player's rows, no COIN step), 1 one without (its raw controls: a layout is made), 0 none. The controls at rest first.
void pad_learn_start(uint8_t* rdram, recomp_context* ctx) {
    int player = arg_player(rdram, ctx);
    memset(rest[player], 0, sizeof rest[player]);
    settle[player] = 15;
    learning[player] = true;
    learn_retire_end(player, false);               // (one left from a setup that never ended: put back first)
    SDL_GameController* c = player_controller(player);
    learn_logical[player] = c != nullptr;
    // (ctrlwiz) a controller whose layout is one of the wizard's own lines (controller_map.txt): read on what it replaced --
    // the controller's own layout, or, for a raw joystick, its raw controls (setup_lines, above)
    const int k = c ? setup_line_of(SDL_GameControllerGetJoystick(c)) : -1;
    if (k >= 0 && setup_lines[k].own.empty()) {
        learn_logical[player] = false;
        fprintf(stderr, "[pads] mapping wizard (player %d): a joystick without a layout of its own -- its raw controls read, its layout"
                        " made again\n", player + 1);
    } else if (k >= 0) {
        const int r = SDL_GameControllerAddMapping(setup_lines[k].own.c_str());
        learn_retire[player] = r >= 0 ? k : -1;
        fprintf(stderr, "[pads] mapping wizard (player %d): an earlier setup's layout replaced this controller's own -- the setup reads it"
                        " on its own layout (%s)\n", player + 1, r >= 0 ? "every stick and button" : SDL_GetError());
    }
    _return(ctx, learn_logical[player] ? 2 : player_joystick(player) != nullptr ? 1 : 0);
}

// recomp_arcade_pad_learn_read(player, buf, len) -> 1 while a control is held (its SDL layout element in buf)
void pad_learn_read(uint8_t* rdram, recomp_context* ctx) {
    int player = arg_player(rdram, ctx);
    gpr buf = ctx->r5;
    int len = _arg<2, int>(rdram, ctx);
    std::string e = learn_read(player);
    if (len > 0) put_string(rdram, buf, len, e == "?" ? "" : e);
    _return(ctx, e.empty() ? 0 : 1);
}

// recomp_arcade_pad_learn_apply(player, elements): elements = 22 x 16 bytes (strings, "" = skipped),
// in the order of `targets` -> 1 done
void pad_learn_apply(uint8_t* rdram, recomp_context* ctx) {
    int player = arg_player(rdram, ctx);
    gpr buf = ctx->r5;
    std::vector<std::string> el;
    for (int k = 0; k < n_targets; k++) {
        std::string s = get_string(rdram, buf + k * 16, 15);
        for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32);   // (the mod's buffer may be upper case)
        el.push_back(s);
    }
    learning[player] = false;      // (the setup over -- all skipped or cancelled too: the mod applies nothing then)
    _return(ctx, learn_apply(player, el) ? 1 : 0);
}

// recomp_arcade_pad_swap(): players 1 and 2 trade controllers
void pad_swap(uint8_t* rdram, recomp_context* ctx) {
    recompinput::players::swap_first_two();
}

// recomp_arcade_quit(): the operator menu's QUIT GAME
void arcade_quit(uint8_t* rdram, recomp_context* ctx) {
    ultramodern::quit();
}

// ---- the N64 controls, each one bindable (2026-11-19) ----------------------------------------------------------------
// The operator menu's CONTROLS pages: every input of the N64 pad on a key or a controller's button / stick / trigger.
// The sets ("devices"): 0 the keyboard (player 1's keys); 1 the controllers' default ("CONTROLLER BUTTONS (ALL)"); 2..5
// players 1..4's own (round 2: per player, with the default's row wherever the player hasn't set his own). The
// rows: the buttons, the d-pad (moving), the analog stick's four ways, and SPECIAL: while held, the analog stick pushed
// all the way the d-pad is held (straight up with no direction) -- the specials and taunts the game puts on the stick, on
// a button (factory: R3 on a pad, U on the keyboard). A player's set follows the PLAYER, whatever pad is his: each player
// has a recompinput profile of ours, put back on him whenever recompinput gives him his pad's own (plug order, SWAP
// CONTROLLERS, a pad plugged in again: arcade_pads_player_profile, each read of his controller). SPECIAL is ours
// (arcade_pads_special). Saved in controls_n64.json beside the exe: the keyboard's and the default's rows changed from the
// factory's, each player's own rows -- SDL's names, no controller IDs (controls.json's profiles are keyed by the pad's
// serial number: not that file). Round 1's file (no "players") is read as it was: its "controllers" is the default.
using recompinput::GameInput;
using recompinput::InputDevice;
using recompinput::InputField;
using recompinput::InputType;
using json = nlohmann::json;

constexpr int n_bind_rows = 19, row_special = 18, n_bind_players = 4, n_bind_sets = 2 + n_bind_players;
struct BindRow { const char* id; GameInput input; };
const BindRow bind_rows[n_bind_rows] = {
    { "A", GameInput::A }, { "B", GameInput::B }, { "Z", GameInput::Z }, { "L", GameInput::L }, { "R", GameInput::R },
    { "START", GameInput::START }, { "C_UP", GameInput::C_UP }, { "C_DOWN", GameInput::C_DOWN },
    { "C_LEFT", GameInput::C_LEFT }, { "C_RIGHT", GameInput::C_RIGHT },
    { "UP", GameInput::DPAD_UP }, { "DOWN", GameInput::DPAD_DOWN }, { "LEFT", GameInput::DPAD_LEFT }, { "RIGHT", GameInput::DPAD_RIGHT },
    { "STICK_UP", GameInput::Y_AXIS_POS }, { "STICK_DOWN", GameInput::Y_AXIS_NEG },
    { "STICK_LEFT", GameInput::X_AXIS_NEG }, { "STICK_RIGHT", GameInput::X_AXIS_POS },
    { "SPECIAL", GameInput::COUNT },                         // (not recompinput's: ours)
};
using Binding = std::array<InputField, recompinput::num_bindings_per_input>;
Binding bind_factory[2][n_bind_rows], bind_now[2][n_bind_rows];    // [0 keyboard, 1 the controllers' default][row]
Binding bind_pl[n_bind_players][n_bind_rows];                       // a player's own row ...
bool bind_own[n_bind_players][n_bind_rows];                         // ... when he has one (else the default's)
int pl_profile[n_bind_players] = { -1, -1, -1, -1 };               // each player's recompinput profile (ours)
constexpr const char* bind_file_name = "controls_n64.json";

// The analog stick as one (2026-11-20, controls: the analog stick must be mappable): the menu's
// row for the four STICK rows at once. On a controller it puts the N64 stick on a pad's left or right stick (moved in the
// capture, or LEFT / RIGHT on the row); on the keyboard the mod asks for the four keys in turn (one capture a row).
// The N64 ports' menus have the stick the same way (Zelda64Recomp: the stick's up, down, left and right, each a key or a
// stick's half); none of them has a "walk" key, so neither do we -- a key pushes the stick all the way.
constexpr int row_stick_up = 14, row_stick_all = n_bind_rows;
// The name of a controls row, for the log.
const char* row_id(int row) { return row == row_stick_all ? "STICK (ALL 4)" : row >= 0 && row < n_bind_rows ? bind_rows[row].id : "?"; }
// the stick halves of the four rows, in their order (up, down, left, right; SDL's y is down): which 0 the left stick, 1 the right
InputField stick_half(int which, int k) {
    SDL_GameControllerAxis x = which ? SDL_CONTROLLER_AXIS_RIGHTX : SDL_CONTROLLER_AXIS_LEFTX;
    SDL_GameControllerAxis y = which ? SDL_CONTROLLER_AXIS_RIGHTY : SDL_CONTROLLER_AXIS_LEFTY;
    return k < 2 ? InputField::controller_analog(y, k == 1) : InputField::controller_analog(x, k == 3);
}

// The device a binding set is for: set 0 is the keyboard, the rest are
// controllers.
InputDevice device_of(int set) { return set == 0 ? InputDevice::Keyboard : InputDevice::Controller; }
// A binding set in words, for the log: the keyboard, the controllers'
// default, or one player's own.
std::string set_word(int set) {
    if (set == 0) return "keyboard";
    if (set == 1) return "controllers (the default)";
    return "player " + std::to_string(set - 1);
}
// a row as the set has it in play: a player's own, else the default's
const Binding& effective(int set, int row) {
    if (set >= 2 && !bind_own[set - 2][row]) return bind_now[1][row];
    return set >= 2 ? bind_pl[set - 2][row] : bind_now[set][row];
}

// the bound fields first, no field twice
void compact(Binding& b) {
    Binding out{};
    size_t k = 0;
    for (const InputField& f : b) {
        if (f.is_empty()) continue;
        bool dup = false;
        for (size_t i = 0; i < k; i++) if (out[i] == f) dup = true;
        if (!dup) out[k++] = f;
    }
    b = out;
}

// SDL's name of a field, as the file has it: keyboard "I", "Left Shift"; controller "a", "rightstick", "+lefttrigger",
// "-righty" (the right stick up: SDL's y is down)
std::string field_name(const InputField& f) {
    if (f.input_type == InputType::Keyboard) {
        const char* n = SDL_GetScancodeName((SDL_Scancode)f.input_id);
        return n && n[0] ? std::string(n) : "#" + std::to_string(f.input_id);
    }
    if (f.input_type == InputType::ControllerDigital) {
        const char* n = SDL_GameControllerGetStringForButton((SDL_GameControllerButton)f.input_id);
        return n ? std::string(n) : "";
    }
    if (f.input_type == InputType::ControllerAnalog) {
        const char* n = SDL_GameControllerGetStringForAxis((SDL_GameControllerAxis)(abs(f.input_id) - 1));
        return n ? std::string(f.input_id > 0 ? "+" : "-") + n : "";
    }
    return "";
}

// Turns a saved binding name back into an input: for the keyboard a key name
// or "#scancode"; for a controller a button name or an axis with its
// direction sign. An unknown name gives an empty input.
InputField field_from_name(bool keyboard, const std::string& s) {
    if (s.empty()) return {};
    if (keyboard) {
        if (s[0] == '#') { int sc = atoi(s.c_str() + 1); return sc > 0 && sc < SDL_NUM_SCANCODES ? InputField::keyboard((SDL_Scancode)sc) : InputField{}; }
        SDL_Scancode sc = SDL_GetScancodeFromName(s.c_str());
        return sc != SDL_SCANCODE_UNKNOWN ? InputField::keyboard(sc) : InputField{};
    }
    if (s[0] == '+' || s[0] == '-') {
        SDL_GameControllerAxis a = SDL_GameControllerGetAxisFromString(s.c_str() + 1);
        return a != SDL_CONTROLLER_AXIS_INVALID ? InputField::controller_analog(a, s[0] == '+') : InputField{};
    }
    SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(s.c_str());
    return b != SDL_CONTROLLER_BUTTON_INVALID ? InputField::controller_digital(b) : InputField{};
}

// the menu's name of a field (put_string makes it capitals)
std::string field_text(const InputField& f) {
    std::string n = field_name(f);
    if (f.input_type == InputType::Keyboard) return n == "Return" ? "ENTER" : n;
    static const char* const map[][2] = {
        { "a", "A" }, { "b", "B" }, { "x", "X" }, { "y", "Y" }, { "back", "BACK" }, { "guide", "GUIDE" }, { "start", "START" },
        { "leftstick", "L3" }, { "rightstick", "R3" }, { "leftshoulder", "LB" }, { "rightshoulder", "RB" },
        { "dpup", "D-PAD UP" }, { "dpdown", "D-PAD DOWN" }, { "dpleft", "D-PAD LEFT" }, { "dpright", "D-PAD RIGHT" },
        { "misc1", "MISC" }, { "paddle1", "PADDLE 1" }, { "paddle2", "PADDLE 2" }, { "paddle3", "PADDLE 3" }, { "paddle4", "PADDLE 4" },
        { "touchpad", "TOUCHPAD" }, { "+lefttrigger", "LT" }, { "+righttrigger", "RT" }, { "-lefttrigger", "LT (RELEASED)" },
        { "-righttrigger", "RT (RELEASED)" },
        { "-leftx", "LEFT STICK LEFT" }, { "+leftx", "LEFT STICK RIGHT" }, { "-lefty", "LEFT STICK UP" }, { "+lefty", "LEFT STICK DOWN" },
        { "-rightx", "RIGHT STICK LEFT" }, { "+rightx", "RIGHT STICK RIGHT" }, { "-righty", "RIGHT STICK UP" }, { "+righty", "RIGHT STICK DOWN" },
    };
    for (const auto& m : map) if (n == m[0]) return m[1];
    return n;
}

// A row's bindings as text for the menu ("A / B"), or the given word when the
// row has none.
std::string binding_text(const Binding& b, const char* none) {
    std::string s;
    for (const InputField& f : b) {
        if (f.is_empty()) continue;
        if (!s.empty()) s += " / ";
        s += field_text(f);
    }
    return s.empty() ? std::string(none) : s;
}

// Makes a row's binding from a list of inputs, keeping as many as a row holds
// and closing any gaps.
Binding from_vector(const std::vector<InputField>& v) {
    Binding b{};
    for (size_t i = 0; i < v.size() && i < b.size(); i++) b[i] = v[i];
    compact(b);
    return b;
}

// Whether an input profile is one of the players' own.
bool is_player_profile(int i) {
    for (int p = 0; p < n_bind_players; p++) if (pl_profile[p] == i) return true;
    return false;
}
// Writes a row's bindings into an input profile.
void put_row(int profile, int row, const Binding& b) {
    for (size_t k = 0; k < b.size(); k++) recompinput::profiles::set_input_binding(profile, bind_rows[row].input, k, b[k]);
}

// one row of a set as it is now, into recompinput:
//  keyboard: its default and player 1's keyboard profiles (the single-player one and the multiplayer one of player 1; the
//    other players' keyboard profiles are empty on purpose, recompinput's [wcw fix]);
//  the default: recompinput's default (pads' own profiles, made from it), every pad's profile, and each player's profile
//    where he has no row of his own;
//  a player's: his profile.
void apply_row(int set, int row) {
    if (row == row_special) return;
    GameInput input = bind_rows[row].input;
    if (set >= 2) {
        int p = set - 2;
        if (pl_profile[p] >= 0) put_row(pl_profile[p], row, effective(set, row));
        return;
    }
    const Binding& b = bind_now[set][row];
    std::vector<InputField> v;
    for (const InputField& f : b) if (!f.is_empty()) v.push_back(f);
    recompinput::replace_default_mapping(device_of(set), input, v);
    const std::string p1_mp_keyboard = recompinput::profiles::get_mp_keyboard_profile_key(0);
    for (int i = 0; i < recompinput::profiles::get_input_profile_count(); i++) {
        if (recompinput::profiles::get_input_profile_device(i) != device_of(set) || is_player_profile(i)) continue;
        if (set == 0) {
            const std::string& key = recompinput::profiles::get_input_profile_key(i);
            if (i != recompinput::profiles::get_sp_keyboard_profile_index() && key != p1_mp_keyboard) continue;
        }
        put_row(i, row, b);
    }
    if (set == 1)
        for (int p = 0; p < n_bind_players; p++)
            if (!bind_own[p][row] && pl_profile[p] >= 0) put_row(pl_profile[p], row, b);
}

// The rows marked for inclusion as a JSON object: row id to list of input
// names.
json rows_json(const Binding* rows, const bool* include) {
    json o = json::object();
    for (int r = 0; r < n_bind_rows; r++) {
        if (!include[r]) continue;
        json a = json::array();
        for (const InputField& f : rows[r]) if (!f.is_empty()) a.push_back(field_name(f));
        o[bind_rows[r].id] = a;
    }
    return o;
}

// Saves the controls file. Only rows that differ from the factory's (and the
// players' own rows) are written. Returns whether the file was written.
bool bind_save() {
    json j;
    j["about"] = "The N64 controls as set in the operator menu (F2: CONTROLS), saved as soon as one is set. \"keyboard\": player 1's "
                 "keys; \"controllers\": the default for every player's controller (CONTROLLER BUTTONS (ALL)); \"players\": a "
                 "player's own rows (P1..P4 CONTROLLER BUTTONS), his other rows are the default's. Only the keyboard's and the "
                 "default's rows changed from the factory's are here. A row is a list of up to two SDL names (keyboard: key "
                 "names; controllers: button names, or an axis with + / -: \"-righty\" is the right stick up); an empty list is no "
                 "binding. Rows: A B Z L R START C_UP C_DOWN C_LEFT C_RIGHT, UP DOWN LEFT RIGHT (the d-pad: moving), STICK_UP "
                 "STICK_DOWN STICK_LEFT STICK_RIGHT (the analog stick: \"-lefty\" \"+lefty\" \"-leftx\" \"+leftx\" is the left stick; a row left out is the factory's), SPECIAL (while held: the stick pushed the way the d-pad is "
                 "held, up with none). Delete the file for the factory bindings.";
    for (int set = 0; set < 2; set++) {
        bool changed[n_bind_rows];
        for (int r = 0; r < n_bind_rows; r++) changed[r] = bind_now[set][r] != bind_factory[set][r];
        j[set == 0 ? "keyboard" : "controllers"] = rows_json(bind_now[set], changed);
    }
    json pl = json::object();
    for (int p = 0; p < n_bind_players; p++) {
        bool any = false;
        for (int r = 0; r < n_bind_rows; r++) any |= bind_own[p][r];
        if (any) pl[std::to_string(p + 1)] = rows_json(bind_pl[p], bind_own[p]);
    }
    j["players"] = pl;
    return write_text_atomic(program_folder() / bind_file_name, j.dump(2) + "\n");
}

// Logs what a row is now bound to and whether that was saved.
void bind_log(int set, int row, bool saved) {
    fprintf(stderr, "[pads] %s: %s = %s%s (%s %s)\n", set_word(set).c_str(), bind_rows[row].id,
        binding_text(effective(set, row), "(none)").c_str(), set >= 2 && !bind_own[set - 2][row] ? " (the default's)" : "",
        saved ? "saved in" : "NOT saved: could not write", bind_file_name);
}
// a set's rows in play, in the log (a player's: his profile's, as the game reads his controller)
void log_in_use(int set) {
    int p = set == 0 ? recompinput::profiles::get_sp_keyboard_profile_index() : set == 1 ? recompinput::profiles::get_sp_controller_profile_index() : pl_profile[set - 2];
    std::string s;
    for (int r = 0; r < n_bind_rows; r++) {
        Binding b{};
        if (r == row_special) b = effective(set, r);
        else if (p >= 0) for (size_t k = 0; k < b.size(); k++) b[k] = recompinput::profiles::get_input_binding(p, bind_rows[r].input, k);
        s += std::string(r ? ", " : "") + bind_rows[r].id + "=" + binding_text(b, "-");
        if (set >= 2 && bind_own[set - 2][r]) s += " (own)";
    }
    fprintf(stderr, "[pads] %s in use: %s\n", set_word(set).c_str(), s.c_str());
}

// bindings set: each field on its row's first place (a second binding stays), and off every other row of the set ("a key
// does one thing": STICK_UP on the left stick takes it off UP). On a player's page the rows touched become his own. Several
// rows at once (the whole stick): one save.
void bind_set_rows(int set, const int* rows, const InputField* fields, int count) {
    bool changed[n_bind_rows] = {};
    auto rowref = [set](int r) -> Binding& { return set >= 2 ? bind_pl[set - 2][r] : bind_now[set][r]; };
    for (int i = 0; i < count; i++) {
        const int row = rows[i];
        const InputField& f = fields[i];
        for (int r = 0; r < n_bind_rows; r++) {
            if (r == row) continue;
            Binding b = effective(set, r);
            bool hit = false;
            for (InputField& g : b) if (g == f) { g = InputField{}; hit = true; }
            if (!hit) continue;
            compact(b);
            rowref(r) = b;
            if (set >= 2) bind_own[set - 2][r] = true;
            changed[r] = true;
        }
        Binding b = effective(set, row);
        // (round 2, GitHub issue #3 -- movement on the d-pad and the left stick both: a row's second binding set again
        //  comes first and the first stays, second -- UP bound to the left stick up keeps D-PAD UP; it used to overwrite
        //  the first and drop the copy, the d-pad gone)
        if (b[1] == f) std::swap(b[0], b[1]);
        else b[0] = f;
        compact(b);
        rowref(row) = b;
        if (set >= 2) bind_own[set - 2][row] = true;
        changed[row] = true;
    }
    for (int r = 0; r < n_bind_rows; r++) if (changed[r]) apply_row(set, r);
    bool saved = bind_save();
    for (int r = 0; r < n_bind_rows; r++) if (changed[r]) bind_log(set, r, saved);
    log_in_use(set);
}
// Binds one input to one row of a set (the single-row form of bind_set_rows).
void bind_set(int set, int row, const InputField& f) { bind_set_rows(set, &row, &f, 1); }

// the N64 stick on a pad's left (which 0) or right (1) stick: the four STICK rows at once (a controllers' set only)
void bind_stick_set(int set, int which) {
    int rows[4];
    InputField fields[4];
    for (int k = 0; k < 4; k++) { rows[k] = row_stick_up + k; fields[k] = stick_half(which, k); }
    fprintf(stderr, "[pads] %s: the analog stick = the %s stick\n", set_word(set).c_str(), which ? "right" : "left");
    bind_set_rows(set, rows, fields, 4);
}
// which of a pad's sticks the four STICK rows are on: 0 left, 1 right; -1 none of the rows bound, -2 something else
int stick_of(int set) {
    for (int which = 0; which < 2; which++) {
        bool all = true;
        for (int k = 0; k < 4; k++) {
            const Binding& b = effective(set, row_stick_up + k);
            all &= std::find(b.begin(), b.end(), stick_half(which, k)) != b.end();
        }
        if (all) return which;
    }
    for (int k = 0; k < 4; k++) if (!effective(set, row_stick_up + k)[0].is_empty()) return -2;
    return -1;
}

// CONTROLLER SETUP on a controller with a layout (ctrlfix 2026-11-28; learn_apply): the player's rows from the steps, as his
// CONTROLLER: BUTTONS & STICK page would set them. The mod's slots (the order of `targets`): 0-3 the d-pad rows, 4-13 A B Z
// L R C-UP C-DOWN C-LEFT C-RIGHT START, 14 COIN (not asked: the controller's BACK is the coin), 15-18 the analog stick (a
// stick moved: "*a<y>" in 15, "*a<x>" in 17 -- the controller's own axis numbers, the left stick 0 / 1, the right 2 / 3;
// else four elements), 19 SPECIAL, 20 / 21 the left stick that moves him ("*a<x>", "*a<y>"). An element: "b<n>" the
// controller's button n, "+a<n>" / "-a<n>" a stick's half, "t<n>" a trigger.
InputField learn_field(const std::string& e) {
    if (e.size() < 2) return {};
    if (e[0] == 'b') return InputField::controller_digital((SDL_GameControllerButton)atoi(e.c_str() + 1));
    if (e[0] == 't') return InputField::controller_analog((SDL_GameControllerAxis)atoi(e.c_str() + 1), true);
    if ((e[0] == '+' || e[0] == '-') && e[1] == 'a') return InputField::controller_analog((SDL_GameControllerAxis)atoi(e.c_str() + 2), e[0] == '+');
    return {};
}
// CONTROLLER SETUP for a controller that already has a layout: the pressed
// controls become the player's own rows instead of a new layout.
bool learn_bind(int player, const std::vector<std::string>& el) {
    const int set = 2 + player;
    static const int slot_row[14] = { 10, 11, 12, 13, 0, 1, 2, 3, 4, 6, 7, 8, 9, 5 };   // (bind_rows' order)
    auto at = [&](int k) -> const std::string& { static const std::string none; return k < (int)el.size() ? el[k] : none; };
    std::vector<int> rows;
    std::vector<InputField> fields;
    auto add = [&](int row, const InputField& f) { if (!f.is_empty()) { rows.push_back(row); fields.push_back(f); } };
    for (int k = 0; k < 14; k++) add(slot_row[k], learn_field(at(k)));
    int stick = -1;                                  // (a stick moved for the N64 stick: 0 the left, 1 the right)
    if (!at(slot_stick).empty() && at(slot_stick)[0] == '*') stick = atoi(at(slot_stick).c_str() + 2) >= 2 ? 1 : 0;
    else for (int k = 0; k < 4; k++) add(row_stick_up + k, learn_field(at(slot_stick + k)));
    add(row_special, learn_field(at(slot_special)));
    int move = -1;                                   // (the stick that moves him, beside the d-pad)
    if (!at(slot_move).empty() && at(slot_move)[0] == '*') move = atoi(at(slot_move).c_str() + 2) >= 2 ? 1 : 0;
    fprintf(stderr, "[pads] mapping wizard (player %d): the controller's own controls -- the player's rows set from the setup (%zu, the"
                    " analog stick %s, the stick that moves the wrestler %s); no layout written\n", player + 1, rows.size(),
        stick < 0 ? "as its rows" : stick ? "the right stick" : "the left stick", move < 0 ? "none" : move ? "the right stick" : "the left stick");
    if (!rows.empty()) bind_set_rows(set, rows.data(), fields.data(), (int)rows.size());
    if (move >= 0) {                                 // (his d-pad rows read that stick too: its halves their second bindings)
        const int prow = set - 2;
        bool added = false;
        for (int k = 0; k < 4; k++) {
            const int row = 10 + k;
            const InputField half = stick_half(move, k);
            Binding b = effective(set, row);
            if (std::find(b.begin(), b.end(), half) != b.end()) continue;
            if (b[0].is_empty()) b[0] = half; else b[1] = half;
            compact(b);
            bind_pl[prow][row] = b;
            bind_own[prow][row] = true;
            apply_row(set, row);
            added = true;
        }
        if (added) { const bool saved = bind_save(); for (int k = 0; k < 4; k++) bind_log(set, 10 + k, saved); }
    }
    if (stick >= 0) bind_stick_set(set, stick);
    log_in_use(set);
    return true;
}

// CONTROLLER SETUP's stick and SPECIAL (learn_apply, 2026-11-26): the layout puts them where the player's rows as in play
// read them -- the N64 stick on the pad's left stick when his four STICK rows are there, else on the right (the factory's);
// SPECIAL on the button of his SPECIAL row when it's a button the setup gives nothing else, else on R3 (the factory's).
// Where his rows don't read them, they're made his own rows, as his CONTROLLER: BUTTONS & STICK page sets them (saved).
// (with the LEFT STICK step's stick, the left stick moves him: the N64 stick is then the right one, the factory's)
WizardTargets wizard_targets(int player, bool move) {
    WizardTargets t;
    const int set = 2 + player, w = stick_of(set);
    t.left_stick = w == 0 && !move;
    t.bind_stick = move ? w != 1 : w != 0 && w != 1;
    t.bind_special = true;
    for (const InputField& f : effective(set, row_special)) {
        if (f.input_type != InputType::ControllerDigital) continue;
        const std::string n = field_name(f);
        bool taken = n.empty();
        for (int k = 0; k < n_button_targets; k++) taken |= n == targets[k];
        if (taken) continue;
        t.special = n;
        t.bind_special = false;
        break;
    }
    return t;
}
// Applies what the setup wizard found to a player's rows: the stick, the
// special button and movement, each only if asked for and if the wizard has a
// target for it. When the left stick is given, the d-pad rows read it as well
// as what they had.
void wizard_rows(int player, const WizardTargets& t, bool stick, bool special, bool move) {
    const int set = 2 + player;
    if (stick && t.bind_stick) bind_stick_set(set, 1);
    if (special && t.bind_special) bind_set(set, row_special, InputField::controller_digital(SDL_CONTROLLER_BUTTON_RIGHTSTICK));
    // the left stick given: his d-pad rows read it too, each its half of the stick beside what the row has (UP: D-PAD UP /
    // LEFT STICK UP, the factory's) -- the row's first binding kept, the half its second where it hasn't one already
    int added = 0;
    if (move) {
        const int prow = set - 2;
        for (int k = 0; k < 4; k++) {
            const int row = 10 + k;                                  // (bind_rows: UP DOWN LEFT RIGHT)
            const InputField half = k < 2 ? InputField::controller_analog(SDL_CONTROLLER_AXIS_LEFTY, k == 1)
                                          : InputField::controller_analog(SDL_CONTROLLER_AXIS_LEFTX, k == 3);
            Binding b = effective(set, row);
            if (std::find(b.begin(), b.end(), half) != b.end()) continue;
            if (b[0].is_empty()) b[0] = half; else b[1] = half;
            compact(b);
            bind_pl[prow][row] = b;
            bind_own[prow][row] = true;
            apply_row(set, row);
            added++;
        }
        if (added) {
            const bool saved = bind_save();
            for (int k = 0; k < 4; k++) bind_log(set, 10 + k, saved);
        }
    }
    fprintf(stderr, "[pads] mapping wizard (player %d): the analog stick %s, SPECIAL %s, the left stick %s\n", player + 1,
        !stick ? "skipped" : t.left_stick ? "on the left stick" : t.bind_stick ? "on the right stick (the player's STICK rows set to it)" : "on the right stick",
        !special ? "skipped" : (t.special + (t.bind_special ? " (the player's SPECIAL row set to it)" : "")).c_str(),
        !move ? "skipped" : added ? "moves the wrestler (the player's d-pad rows set to read it too)" : "moves the wrestler");
}

// what's held now: a key (not ESC -- cancel --, F2 -- the menu --, F4 -- reset to title -- or F11 -- full screen), or a controller's button or a
// stick / trigger past 60% (only == nullptr: any SDL game controller; else that one, a player's own)
InputField held_key() {
    int n = 0;
    const Uint8* k = recompinput::keyboard_state(&n);   // (the PC's keyboard, or a scripted run's own)
    if (k == nullptr) return {};
    for (int sc = SDL_SCANCODE_A; sc < n && sc < SDL_NUM_SCANCODES; sc++) {
        if (!k[sc] || sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_F2 || sc == SDL_SCANCODE_F4 || sc == SDL_SCANCODE_F11) continue;
        return InputField::keyboard((SDL_Scancode)sc);
    }
    return {};
}
// How many connected joysticks SDL has a controller layout for.
int controllers_with_layout() {
    int c = 0;
    for (int d = 0; d < SDL_NumJoysticks(); d++)
        if (SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(d)) != nullptr) c++;
    return c;
}
// (sticks_only: the whole stick's capture -- only a stick moved counts, the buttons and triggers don't)
InputField held_on(SDL_GameController* c, bool sticks_only = false) {
    for (int b = 0; b < SDL_CONTROLLER_BUTTON_MAX && !sticks_only; b++)
        if (SDL_GameControllerGetButton(c, (SDL_GameControllerButton)b)) return InputField::controller_digital((SDL_GameControllerButton)b);
    for (int a = 0; a < SDL_CONTROLLER_AXIS_MAX; a++) {
        int v = SDL_GameControllerGetAxis(c, (SDL_GameControllerAxis)a);
        bool trigger = a == SDL_CONTROLLER_AXIS_TRIGGERLEFT || a == SDL_CONTROLLER_AXIS_TRIGGERRIGHT;
        if (trigger && sticks_only) continue;
        if (v > 19660) return InputField::controller_analog((SDL_GameControllerAxis)a, true);
        if (!trigger && v < -19660) return InputField::controller_analog((SDL_GameControllerAxis)a, false);
    }
    return {};
}
// a player's own controller (any player 1..4; recompinput's)
SDL_GameController* player_pad(int p) {
    if (p < 0 || p >= n_bind_players || !recompinput::players::get_player_is_assigned(p)) return nullptr;
    return recompinput::players::get_player(p).controller;
}
// The input being held on a player's controller, or on any controller when
// player is negative. sticks_only limits it to stick directions.
InputField held_pad(int player, bool sticks_only = false) {
    if (player >= 0) { SDL_GameController* c = player_pad(player); return c ? held_on(c, sticks_only) : InputField{}; }
    for (int d = 0; d < SDL_NumJoysticks(); d++) {
        SDL_GameController* c = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(d));
        if (c == nullptr) continue;
        InputField f = held_on(c, sticks_only);
        if (!f.is_empty()) return f;
    }
    return {};
}

// (done: the binding set and saved, the press that set it not let go yet -- bind_poll)
struct { int set = -1, row = 0; bool released = false, done = false; } capture;

// The binding-set argument of a mod call; out of range means the controllers'
// default.
int arg_set(uint8_t* rdram, recomp_context* ctx) { int s = _arg<0, int>(rdram, ctx); return s < 0 || s >= n_bind_sets ? 1 : s; }

// recomp_arcade_bind_name(set, row, buf, len) -> bit 0: the row is bound (as in play), bit 1: a player's own row; its text in
// buf ("D-PAD UP / LEFT STICK UP", "NONE"). Row 19 (row_stick_all), the whole stick: a pad's "LEFT STICK" / "RIGHT STICK"
// ("NONE"; "MIXED: THE 4 ROWS" when the rows are on something else), the keyboard's four keys ("I K J L")
void bind_name(uint8_t* rdram, recomp_context* ctx) {
    int set = arg_set(rdram, ctx), row = _arg<1, int>(rdram, ctx);
    gpr buf = ctx->r6;
    int len = _arg<3, int>(rdram, ctx);
    if (row == row_stick_all) {
        std::string s;
        int flags = 0;
        for (int k = 0; k < 4; k++) {
            const Binding& b = effective(set, row_stick_up + k);
            if (!b[0].is_empty()) flags |= 1;
            if (set >= 2 && bind_own[set - 2][row_stick_up + k]) flags |= 2;
            if (set == 0) s += (k ? "  " : "") + (b[0].is_empty() ? std::string("-") : field_text(b[0]));
        }
        if (set != 0) {
            int w = stick_of(set);
            s = w == 0 ? "LEFT STICK" : w == 1 ? "RIGHT STICK" : w == -1 ? "NONE" : "MIXED: THE 4 ROWS";
        }
        if (len > 0) put_string(rdram, buf, len, s);
        _return(ctx, flags);
        return;
    }
    if (row < 0 || row >= n_bind_rows) { if (len > 0) put_string(rdram, buf, len, ""); _return(ctx, 0); return; }
    const Binding& b = effective(set, row);
    if (len > 0) put_string(rdram, buf, len, binding_text(b, "NONE"));
    _return(ctx, (b[0].is_empty() ? 0 : 1) | (set >= 2 && bind_own[set - 2][row] ? 2 : 0));
}

// recomp_arcade_bind_start(set, row) -> 1 the capture started (bind_poll each frame); 0 no controller (the default's page:
// none at all; a player's: none for him); 2 only a controller without a layout (CONTROLLER SETUP first). Row 19 (the whole
// stick, a controllers' set only): the stick moved picks it. Row -1: a capture left unfinished ends (the menu closed).
void bind_start(uint8_t* rdram, recomp_context* ctx) {
    int set = arg_set(rdram, ctx), row = _arg<1, int>(rdram, ctx);
    if (row < 0) { capture.set = -1; capture.done = false; _return(ctx, 0); return; }   // (row -1: a capture left, ended)
    if (row > n_bind_rows || (row == row_stick_all && set == 0)) { _return(ctx, 0); return; }
    if (set == 1 && controllers_with_layout() == 0) {
        refresh_raw();
        _return(ctx, raw_joys.empty() ? 0 : 2);
        return;
    }
    if (set >= 2 && player_pad(set - 2) == nullptr) {
        int p = set - 2;
        _return(ctx, p < 4 && player_joystick(p) != nullptr ? 2 : 0);   // (a raw joystick: players 1-4's, player_joystick)
        return;
    }
    capture.set = set; capture.row = row; capture.released = false; capture.done = false;
    _return(ctx, 1);
}

// recomp_arcade_bind_poll() -> 0 waiting, 1 bound and saved, 2 cancelled (ESC, or no capture on), 3 bound and saved, the
// press still held. First nothing may be held (the Enter / A that started it), then the first key (keyboard) or button /
// stick / trigger (the default's page: any controller's; a player's: his own only). The whole stick's: the first stick moved
// (its half past 60%), that stick's four ways. Then 3 until that press is let go, and only then 1 -- the capture ends on the
// release, not the press.
// (2026-11-26, ctrlmap -- a play-test report: a key mapped to A also reached the menu as A, and mapping started again. The
//  capture used to end on the frame the key or button was pressed, the binding in play at once. The mod's menu reads the
//  N64 pad the game reads, which had it from the game's next controller read -- after the menu had taken its "what's held
//  now doesn't count" (logic.c menu_tick): the press came in as a new A / START, the capture of the same row again. Ended
//  on the release, the press is the capture's alone: what the menu reads afterwards are new presses.)
// (round 2, the same day -- on that build, pressing A to bind still started mapping again. Ending on the release
//  wasn't enough: the menu reads the game's N64 pad, which runs behind the controller -- a quick tap that binds is let go
//  (here) before the game's own reads have shown it, so the menu's "what's held now doesn't count" came too early and the
//  tap then arrived as a new A. Now the game's N64 pads read nothing while a capture is on, from its start to that release
//  (arcade_pads_capture_hold): no read the menu sees ever has the capture's presses; the reads after it are after the
//  release. And the release waited for is every key's and controller's.)
void bind_poll(uint8_t* rdram, recomp_context* ctx) {
    if (capture.set < 0) { _return(ctx, 2); return; }
    if (capture.done) {                 // (set and saved: the press that set it let go first)
        const bool held = !held_key().is_empty() || !held_pad(-1).is_empty();   // (every key and controller let go)
        if (held) { _return(ctx, 3); return; }
        capture.set = -1; capture.done = false;
        _return(ctx, 1);
        return;
    }
    int n = 0;
    const Uint8* k = recompinput::keyboard_state(&n);   // (the PC's keyboard, or a scripted run's own)
    if (k != nullptr && k[SDL_SCANCODE_ESCAPE]) {
        fprintf(stderr, "[pads] %s: %s not changed (cancelled)\n", set_word(capture.set).c_str(), row_id(capture.row));
        capture.set = -1;
        _return(ctx, 2);
        return;
    }
    const bool whole_stick = capture.row == row_stick_all;
    InputField key = held_key();
    InputField pad = capture.set == 0 ? InputField{} : held_pad(capture.set >= 2 ? capture.set - 2 : -1);
    if (!capture.released) {
        capture.released = key.is_empty() && pad.is_empty();
        _return(ctx, 0);
        return;
    }
    if (whole_stick) pad = held_pad(capture.set >= 2 ? capture.set - 2 : -1, true);
    InputField f = capture.set == 0 ? key : pad;
    if (f.is_empty()) { _return(ctx, 0); return; }
    const int set = capture.set;
    capture.done = true;                // (the press is the capture's until it's let go)
    if (whole_stick) {
        const int axis = abs(f.input_id) - 1;
        bind_stick_set(set, axis == SDL_CONTROLLER_AXIS_RIGHTX || axis == SDL_CONTROLLER_AXIS_RIGHTY ? 1 : 0);
    } else bind_set(set, capture.row, f);
    _return(ctx, 3);
}

// recomp_arcade_bind_clear(set, row): the row unbound (a player's: his own row, empty) (saved); row 19: the stick's four rows
void bind_clear(uint8_t* rdram, recomp_context* ctx) {
    int set = arg_set(rdram, ctx), row = _arg<1, int>(rdram, ctx);
    if (row < 0 || row > n_bind_rows) return;
    const int first = row == row_stick_all ? row_stick_up : row, last = row == row_stick_all ? row_stick_up + 3 : row;
    for (int r = first; r <= last; r++) {
        if (set >= 2) { bind_pl[set - 2][r] = Binding{}; bind_own[set - 2][r] = true; }
        else bind_now[set][r] = Binding{};
        apply_row(set, r);
    }
    bool saved = bind_save();
    for (int r = first; r <= last; r++) bind_log(set, r, saved);
}

// recomp_arcade_bind_stick(set, which) -> 1 set and saved: the N64 stick on the pads' left (0) or right (1) stick (the
// whole stick's row, LEFT / RIGHT; a controllers' set only -- 0 for the keyboard's)
void bind_stick(uint8_t* rdram, recomp_context* ctx) {
    int set = arg_set(rdram, ctx), which = _arg<1, int>(rdram, ctx);
    if (set == 0) { _return(ctx, 0); return; }
    bind_stick_set(set, which ? 1 : 0);
    _return(ctx, 1);
}

// recomp_arcade_bind_reset(set): the keyboard / the default: the factory bindings, every row; a player: the default's,
// every row (his own ones gone) (saved)
void bind_reset(uint8_t* rdram, recomp_context* ctx) {
    int set = arg_set(rdram, ctx);
    for (int r = 0; r < n_bind_rows; r++) {
        if (set >= 2) bind_own[set - 2][r] = false;
        else bind_now[set][r] = bind_factory[set][r];
        apply_row(set, r);
    }
    bool saved = bind_save();
    fprintf(stderr, "[pads] %s: %s, every row (%s %s)\n", set_word(set).c_str(), set >= 2 ? "the default's" : "the factory bindings",
        saved ? "saved in" : "NOT saved: could not write", bind_file_name);
    log_in_use(set);
}

bool bind_from_file[2][n_bind_rows];

// a file's set of rows ({"A": ["Space"], ...}) -> the rows named, through `put`
template <typename Put> int read_rows(const json& sec, bool keyboard, const std::string& what, Put put) {
    int count = 0;
    if (!sec.is_object()) return 0;
    for (auto it = sec.begin(); it != sec.end(); ++it) {
        int r = 0;
        while (r < n_bind_rows && it.key() != bind_rows[r].id) r++;
        if (r == n_bind_rows || !it.value().is_array()) { fprintf(stderr, "[pads] %s: %s: \"%s\" is not a row (left out)\n", bind_file_name, what.c_str(), it.key().c_str()); continue; }
        Binding b{};
        size_t k = 0;
        for (const json& e : it.value()) {
            InputField f = e.is_string() ? field_from_name(keyboard, e.get<std::string>()) : InputField{};
            if (f.is_empty()) { fprintf(stderr, "[pads] %s: %s %s: \"%s\" is not a %s (left out)\n", bind_file_name, what.c_str(), bind_rows[r].id, e.is_string() ? e.get<std::string>().c_str() : "?", keyboard ? "key" : "controller input"); continue; }
            if (k < b.size()) b[k++] = f;
        }
        compact(b);
        put(r, b);
        count++;
    }
    return count;
}

} // namespace

// Start-up, right after main.cpp's defaults and before controls.json: the factory bindings kept (main.cpp's, and SPECIAL:
// R3 on a pad, U on the keyboard -- beside IJKL, the stick's keys, and no one else's: not the keyboard's defaults, the
// arcade's keys, nor the bundled camera mod's free-fly keys), controls_n64.json's keyboard and default rows made
// recompinput's defaults (so every profile made from them, pads plugged in later too, has them), its players' own rows kept.
void arcade_pads_bindings_init() {
    for (int set = 0; set < 2; set++)
        for (int r = 0; r < n_bind_rows; r++) {
            bind_factory[set][r] = r == row_special ? Binding{} : from_vector(recompinput::get_default_mapping_for_input(device_of(set), bind_rows[r].input));
            bind_now[set][r] = bind_factory[set][r];
        }
    bind_factory[0][row_special][0] = InputField::keyboard(SDL_SCANCODE_U);                          // (round 2)
    bind_factory[1][row_special][0] = InputField::controller_digital(SDL_CONTROLLER_BUTTON_RIGHTSTICK);
    bind_now[0][row_special] = bind_factory[0][row_special];
    bind_now[1][row_special] = bind_factory[1][row_special];
    std::ifstream in(program_folder() / bind_file_name);
    if (!in.good()) { fprintf(stderr, "[pads] no %s: the factory bindings\n", bind_file_name); return; }
    const json j = json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) { fprintf(stderr, "[pads] %s is not JSON: the factory bindings\n", bind_file_name); return; }
    int count[2] = {}, own = 0;
    for (int set = 0; set < 2; set++) {
        auto sec = j.find(set == 0 ? "keyboard" : "controllers");
        if (sec == j.end()) continue;
        count[set] = read_rows(*sec, set == 0, set_word(set), [set](int r, const Binding& b) {
            bind_now[set][r] = b;
            bind_from_file[set][r] = true;
            if (r == row_special) return;
            std::vector<InputField> v;
            for (const InputField& f : b) if (!f.is_empty()) v.push_back(f);
            recompinput::replace_default_mapping(device_of(set), bind_rows[r].input, v);
        });
    }
    auto pls = j.find("players");
    if (pls != j.end() && pls->is_object())
        for (auto it = pls->begin(); it != pls->end(); ++it) {
            int p = atoi(it.key().c_str()) - 1;
            if (p < 0 || p >= n_bind_players) { fprintf(stderr, "[pads] %s: players: \"%s\" is not a player 1-4 (left out)\n", bind_file_name, it.key().c_str()); continue; }
            own += read_rows(it.value(), false, set_word(p + 2), [p](int r, const Binding& b) { bind_pl[p][r] = b; bind_own[p][r] = true; });
        }
    fprintf(stderr, "[pads] %s: %d rows for the keyboard, %d for the controllers' default, %d of players' own\n", bind_file_name, count[0], count[1], own);
}

// After controls.json: each player's profile of ours (the default's rows, his own over them) put on him; the file's rows over
// every profile there (only those rows: with no file, nothing changes); the bindings in use, in the log
void arcade_pads_bindings_apply() {
    for (int p = 0; p < n_bind_players; p++) {
        pl_profile[p] = recompinput::profiles::add_input_profile("arcade_player_" + std::to_string(p + 1), "Player " + std::to_string(p + 1), InputDevice::Controller, false);
        recompinput::profiles::reset_profile_bindings(pl_profile[p], InputDevice::Controller);   // (the default's, menu inputs too)
        for (int r = 0; r < n_bind_rows; r++) apply_row(p + 2, r);
        recompinput::profiles::set_input_profile_for_player(p, pl_profile[p], InputDevice::Controller);
    }
    for (int set = 0; set < 2; set++)
        for (int r = 0; r < n_bind_rows; r++)
            if (bind_from_file[set][r]) apply_row(set, r);
    for (int set = 0; set < n_bind_sets; set++) log_in_use(set);
}

// Before a player's controller is read: his profile of ours on him (recompinput gives a player the pad's own profile when a
// pad is assigned to him -- plugged in, SWAP CONTROLLERS, plugged in again: his bindings follow him, not the pad)
void arcade_pads_player_profile(int player) {
    if (player < 0 || player >= n_bind_players || pl_profile[player] < 0) return;
    if (recompinput::profiles::get_input_profile_for_player(player, InputDevice::Controller) == pl_profile[player]) return;
    recompinput::profiles::set_input_profile_for_player(player, pl_profile[player], InputDevice::Controller);
    static int logged;
    if (logged++ < 40) fprintf(stderr, "[pads] player %d: a controller of his -- his bindings on it\n", player + 1);
}

// SPECIAL, for a player's N64 controller as the game is about to read it: while held, the analog stick all the way the
// d-pad is held (diagonals 0.7 each way), straight up with no direction. The keyboard's only for a player with a keyboard
// profile (player 1); the controllers' -- the player's own row, else the default's -- on the player's own pad.
void arcade_pads_special(int player, uint16_t buttons, float* x, float* y) {
    if (recompinput::game_input_disabled() || player < 0 || player >= (int)recompinput::max_num_players_supported) return;
    bool held = false;
    if (recompinput::profiles::get_input_profile_for_player(player, InputDevice::Keyboard) >= 0)
        for (const InputField& f : bind_now[0][row_special]) if (!f.is_empty() && recompinput::get_input_digital(player, f)) held = true;
    const Binding& pad = player < n_bind_players ? effective(player + 2, row_special) : bind_now[1][row_special];
    for (const InputField& f : pad) if (!f.is_empty() && recompinput::get_input_digital(player, f)) held = true;
    if (!held) return;
    constexpr uint16_t up = 0x0800, down = 0x0400, left = 0x0200, right = 0x0100;
    int dx = ((buttons & right) ? 1 : 0) - ((buttons & left) ? 1 : 0);
    int dy = ((buttons & up) ? 1 : 0) - ((buttons & down) ? 1 : 0);
    if (dx == 0 && dy == 0) dy = 1;
    float m = (dx != 0 && dy != 0) ? 0.7f : 1.0f;
    *x = dx * m;
    *y = dy * m;
    static bool logged[4];
    if (player < 4 && !logged[player]) {         // (the first time for each player: the log shows it works)
        logged[player] = true;
        fprintf(stderr, "[pads] player %d: SPECIAL held -- the stick pushed to x %.1f, y %.1f (logged once)\n", player + 1, *x, *y);
    }
}

// The game's N64 pads while a control is being set in the operator menu (round 2 of ctrlmap, 2026-11-26): a binding's
// capture on (bind_start .. the release of the press that set it, bind_poll) or a CONTROLLER SETUP (pad_learn_start ..
// pad_learn_apply): nothing pressed, the stick at rest, every player. Those presses are the capture's -- the controller
// read the menu goes by runs behind, so a press that reached it then would come in after the capture as a press of its own
// (the binding asked for again). The game itself is held by the menu meanwhile.
void arcade_pads_capture_hold(int player, uint16_t* buttons, float* x, float* y) {
    // (ctrlfix 2026-11-28: the first N64 A of each player's controller this start, in the log -- his rows at work, whichever
    //  of them the game then lets play: "[pads] player 3: N64 A from their controller (first this start)")
    static bool a_seen[4];
    if (player >= 0 && player < 4 && !a_seen[player] && (*buttons & 0x8000)) {
        a_seen[player] = true;
        fprintf(stderr, "[pads] player %d: N64 A from their controller (first this start)\n", player + 1);
    }
    if (capture.set < 0 && !learning[0] && !learning[1] && !learning[2] && !learning[3]) return;
    *buttons = 0;
    *x = 0.0f;
    *y = 0.0f;
}

// ---- a stick's spring-back (2026-11-23) --------------------------------------------------------------------------------
// A play-test report: a phantom LEFT press, noticed mostly on the select menu. A stick let go springs back PAST its
// centre for a moment (worst on a quick flick); where the stick moves the d-pad (the factory rows: LEFT = D-PAD LEFT / LEFT
// STICK LEFT; or a layout from CONTROLLER SETUP that puts the d-pad on a stick's axis, "dpleft:-a0"), that overshoot is a
// press the other way: one step back on the Superstar Select after every step. So for a direction held ONLY by a stick (no
// key, no real button or d-pad): when it comes on within 100 ms of the OPPOSITE direction being let go, it counts only once it
// has been held 50 ms -- a spring-back is over by then, a real reversal is late by 50 ms at most. A key, a d-pad or a button
// is never touched.
namespace {
constexpr int snap_rows[4] = { 10, 11, 12, 13 };                 // bind_rows: UP, DOWN, LEFT, RIGHT
constexpr uint16_t snap_bits[4] = { 0x0800, 0x0400, 0x0200, 0x0100 };
constexpr Uint64 snap_window_ms = 100, snap_hold_ms = 50;
struct SnapState { bool prev[4]; Uint64 released[4], pending[4]; bool pass[4]; };
SnapState snap[n_bind_players];
int snap_count;

// this SDL button on a stick's (or trigger's) axis in the controller's layout
bool button_on_axis(SDL_GameController* c, SDL_GameControllerButton b) {
    return c != nullptr && SDL_GameControllerGetBindForButton(c, b).bindType == SDL_CONTROLLER_BINDTYPE_AXIS;
}
// Whether a button that the layout places on an axis is held, on the player's
// controller, or on any controller when one player is playing alone.
bool button_on_axis_any(int player, SDL_GameControllerButton b) {
    if (!recompinput::players::is_single_player_mode()) return button_on_axis(player_pad(player), b);
    for (int d = 0; d < SDL_NumJoysticks(); d++)                  // (one player: every controller counts, as recompinput reads it)
        if (button_on_axis(SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(d)), b)) return true;
    return false;
}
} // namespace

// Guards a player's direction buttons against stick snap-back: a stick let go
// quickly swings past centre for an instant, and that must not read as the
// opposite direction. Called with the buttons about to be given to the game.
void arcade_pads_snapback(int player, uint16_t* buttons) {
    if (player < 0 || player >= n_bind_players || recompinput::game_input_disabled()) return;
    const bool sp = recompinput::players::is_single_player_mode();
    const int pc = sp ? recompinput::profiles::get_sp_controller_profile_index() : recompinput::profiles::get_input_profile_for_player(player, InputDevice::Controller);
    const int pk = sp ? recompinput::profiles::get_sp_keyboard_profile_index() : recompinput::profiles::get_input_profile_for_player(player, InputDevice::Keyboard);
    const Uint64 now = SDL_GetTicks64();
    SnapState& s = snap[player];
    bool stick[4] = {}, other[4] = {};
    for (int d = 0; d < 4; d++) {
        const GameInput input = bind_rows[snap_rows[d]].input;
        for (int prof : { pc, pk }) {
            if (prof < 0) continue;
            for (size_t k = 0; k < recompinput::num_bindings_per_input; k++) {
                const InputField f = recompinput::profiles::get_input_binding(prof, input, k);
                if (f.is_empty() || !recompinput::get_input_digital(player, f)) continue;
                bool from_stick = f.input_type == InputType::ControllerAnalog ||
                    (f.input_type == InputType::ControllerDigital && button_on_axis_any(player, (SDL_GameControllerButton)f.input_id));
                (from_stick ? stick : other)[d] = true;
            }
        }
    }
    // (the lets-go first, every way: a stick read right one time and left the next has let go of RIGHT by the time LEFT is looked at)
    for (int d = 0; d < 4; d++)
        if (!stick[d] && s.prev[d]) s.released[d] = now;
    for (int d = 0; d < 4; d++) {
        const int opp = d ^ 1;
        if (!stick[d]) {
            s.pass[d] = false;
            s.pending[d] = 0;
        } else if (!s.prev[d]) {                                  // the stick has just come on this way
            const bool after_opp = s.released[opp] != 0 && now - s.released[opp] < snap_window_ms;
            s.pass[d] = !after_opp;
            s.pending[d] = after_opp ? now : 0;
        } else if (!s.pass[d] && now - s.pending[d] >= snap_hold_ms) {
            s.pass[d] = true;                                     // held long enough: a real push
            if (snap_count < 40)
                fprintf(stderr, "[pads] player %d: %s held %d ms: a real push, it counts\n", player + 1,
                    bind_rows[snap_rows[d]].id, int(now - s.pending[d]));
        }
        s.prev[d] = stick[d];
        if (stick[d] && !other[d] && !s.pass[d] && (*buttons & snap_bits[d])) {
            *buttons &= ~snap_bits[d];
            if (s.pending[d] == now && snap_count++ < 40)          // (logged once a spring-back, the first 40)
                fprintf(stderr, "[pads] player %d: %s left out for a moment -- the stick springing back past its centre after %s\n",
                    player + 1, bind_rows[snap_rows[d]].id, bind_rows[snap_rows[opp]].id);
        }
    }
}

// Loads the controller layout files beside the game: gamecontrollerdb.txt,
// then controller_map.txt, whose lines (the setup wizard's own) take
// precedence.
void arcade_pads_load_layouts() {
    for (const char* f : { "gamecontrollerdb.txt", "controller_map.txt" }) {
        std::u8string path = (program_folder() / f).u8string();
        if (!strcmp(f, "controller_map.txt")) {
            // (ctrlwiz) the wizard's own lines, each with the layout SDL has for that controller without it (SDL's, the
            // databases' loaded just before, or one SDL makes for the controller's driver -- XInput, HIDAPI, RAWINPUT); asked
            // before the file is loaded, which then takes their place as before
            setup_lines.clear();
            std::ifstream in(program_folder() / f);
            std::string line;
            int over_own = 0;
            while (std::getline(in, line)) {
                while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
                const size_t comma = line.find(',');
                if (line.empty() || line[0] == '#' || comma == std::string::npos) continue;
                const size_t p = line.find("platform:");
                if (p != std::string::npos && line.compare(p + 9, strlen(SDL_GetPlatform()), SDL_GetPlatform()) != 0) continue;
                SetupLine s{ line.substr(0, comma), line, "" };
                if (char* own = SDL_GameControllerMappingForGUID(SDL_JoystickGetGUIDFromString(s.guid.c_str()))) {
                    s.own = own;
                    SDL_free(own);
                    over_own++;
                }
                setup_lines.push_back(s);
            }
            fprintf(stderr, "[arcade] controller_map.txt: %d mapping wizard layouts, %d of them in place of a controller's own (an"
                            " earlier version's setup: the wizard sets that controller up on its own layout)\n", (int)setup_lines.size(), over_own);
        }
        int n = SDL_GameControllerAddMappingsFromFile(reinterpret_cast<const char*>(path.c_str()));
        fprintf(stderr, "[arcade] controller layouts: %d from %s\n", n, f);
    }
}

// Writes the name of a player's device for the menu and says what it is: 1
// for a controller with a layout, 2 for a raw joystick (its name gets " (NO
// LAYOUT)" added), 0 and "NONE" when the player has neither.
int arcade_pad_name_native(int player, char* buf, int len) {
    std::string name = "NONE";
    int ret = 0;
    if (SDL_GameController* c = player_controller(player)) {
        const char* n = SDL_GameControllerName(c);
        name = n ? n : "CONTROLLER";
        ret = 1;
    } else if (SDL_Joystick* j = player_joystick(player)) {
        const char* n = SDL_JoystickName(j);
        name = std::string(n ? n : "CONTROLLER") + " (NO LAYOUT)";
        ret = 2;
    }
    if (buf && len > 0) {
        int n = static_cast<int>(name.size());
        if (n >= len) n = len - 1;
        std::memcpy(buf, name.data(), static_cast<size_t>(n));
        buf[n] = '\0';
    }
    return ret;
}

// The controller buttons the operator menu reads directly, as bits: 1 Back, 2
// Start, 4 A, 8 B, then 0x10 up, 0x20 down, 0x40 left and 0x80 right (the
// d-pad or the left stick pushed well over). Zero while game input is
// switched off.
uint32_t arcade_pad_buttons_native(int player) {
    uint32_t bits = 0;
    if (!recompinput::game_input_disabled()) {
        if (SDL_GameController* c = player_controller(player)) {
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_BACK)) bits |= 1;
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_START)) bits |= 2;
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_A)) bits |= 4;
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_B)) bits |= 8;
            // The left stick counts as a direction once it is pushed about
            // halfway over.
            int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX), y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_UP) || y < -16000) bits |= 0x10;
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_DOWN) || y > 16000) bits |= 0x20;
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_LEFT) || x < -16000) bits |= 0x40;
            if (SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || x > 16000) bits |= 0x80;
        }
    }
    return bits;
}

// CONTROLLER SETUP, starting for a player: clears the remembered rest
// positions and gives the device 15 frames to settle. A controller whose
// layout came from an earlier setup is read on its own original layout (or as
// a raw joystick if it never had one). Returns 2 when a controller with a
// layout will be read, 1 for a raw joystick, 0 when the player has no device.
int arcade_pad_learn_start_native(int p) {
    const int player = p < 0 ? 0 : p > 3 ? 3 : p;
    memset(rest[player], 0, sizeof rest[player]);
    settle[player] = 15;
    learning[player] = true;
    learn_retire_end(player, false);
    SDL_GameController* c = player_controller(player);
    learn_logical[player] = c != nullptr;
    const int k = c ? setup_line_of(SDL_GameControllerGetJoystick(c)) : -1;
    // An earlier setup gave this joystick its layout and it has none of its
    // own: it is read as a raw joystick and its layout made again.
    if (k >= 0 && setup_lines[k].own.empty()) {
        learn_logical[player] = false;
        fprintf(stderr, "[pads] mapping wizard (player %d): a joystick without a layout of its own -- its raw controls read, its layout"
                        " made again\n", player + 1);
    } else if (k >= 0) {
        const int r = SDL_GameControllerAddMapping(setup_lines[k].own.c_str());
        learn_retire[player] = r >= 0 ? k : -1;
        fprintf(stderr, "[pads] mapping wizard (player %d): an earlier setup's layout replaced this controller's own -- the setup reads it"
                        " on its own layout (%s)\n", player + 1, r >= 0 ? "every stick and button" : SDL_GetError());
    }
    return learn_logical[player] ? 2 : player_joystick(player) != nullptr ? 1 : 0;
}

// CONTROLLER SETUP, reading for the menu: copies what is held into buf and
// returns 1 when something is, 0 when nothing is or it can't be used.
int arcade_pad_learn_read_native(int p, char* buf, int len) {
    const int player = p < 0 ? 0 : p > 3 ? 3 : p;
    std::string e = learn_read(player);
    const std::string out = (e == "?") ? "" : e;
    if (buf && len > 0) {
        int n = static_cast<int>(out.size());
        if (n >= len) n = len - 1;
        std::memcpy(buf, out.data(), static_cast<size_t>(n));
        buf[n] = '\0';
    }
    return e.empty() ? 0 : 1;
}

// CONTROLLER SETUP, finishing for the menu: takes the element pressed for
// each prompt (lower-cased) and applies them. Returns 1 if a setup was
// applied.
int arcade_pad_learn_apply_native(int p, const char (*elements)[16]) {
    const int player = p < 0 ? 0 : p > 3 ? 3 : p;
    std::vector<std::string> el;
    for (int k = 0; k < n_targets; k++) {
        std::string s(elements[k], strnlen(elements[k], 15));
        for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
        el.push_back(s);
    }
    learning[player] = false;
    return learn_apply(player, el) ? 1 : 0;
}

// Swaps the first two players' controllers.
void arcade_pad_swap_native() { recompinput::players::swap_first_two(); }

void arcade_pad_cycle_native(int player, int dir) {
    if (player < 0 || player >= 4) return;
    std::vector<SDL_GameController*> open = recompinput::get_open_controllers();
    if (open.empty()) {
        recompinput::players::assign_controller_to_player(player, nullptr);
        return;
    }
    SDL_GameController* cur = player_controller(player);
    // Choices: index 0 = NONE (nullptr), indices 1..N = open[0..N-1]
    int cur_idx = 0;
    for (size_t i = 0; i < open.size(); i++) {
        if (open[i] == cur) { cur_idx = static_cast<int>(i) + 1; break; }
    }
    const int count = static_cast<int>(open.size()) + 1;
    const int step = (dir < 0) ? -1 : 1;
    const int next_idx = (cur_idx + step + count) % count;
    SDL_GameController* next_pad = (next_idx == 0) ? nullptr : open[static_cast<size_t>(next_idx - 1)];
    recompinput::players::assign_controller_to_player(player, next_pad);
}
// Asks the game to close.
void arcade_quit_native() { ultramodern::quit(); }

// Writes what a controls row is bound to, as text for the menu. The result's
// bit 0 is set when the row has a binding and bit 1 when it is the player's
// own (not the default's).
int arcade_bind_name_native(int set_in, int row, char* buf, int len) {
    const int set = set_in < 0 ? 0 : set_in > 5 ? 5 : set_in;
    auto copy_out = [&](const std::string& s) {
        if (!buf || len <= 0) return;
        int n = static_cast<int>(s.size());
        if (n >= len) n = len - 1;
        std::memcpy(buf, s.data(), static_cast<size_t>(n));
        buf[n] = '\0';
    };
    if (row == row_stick_all) {
        std::string s;
        int flags = 0;
        for (int k = 0; k < 4; k++) {
            const Binding& b = effective(set, row_stick_up + k);
            if (!b[0].is_empty()) flags |= 1;
            if (set >= 2 && bind_own[set - 2][row_stick_up + k]) flags |= 2;
            if (set == 0) s += (k ? "  " : "") + (b[0].is_empty() ? std::string("-") : field_text(b[0]));
        }
        if (set != 0) {
            int w = stick_of(set);
            s = w == 0 ? "LEFT STICK" : w == 1 ? "RIGHT STICK" : w == -1 ? "NONE" : "MIXED: THE 4 ROWS";
        }
        copy_out(s);
        return flags;
    }
    if (row < 0 || row >= n_bind_rows) { copy_out(""); return 0; }
    const Binding& b = effective(set, row);
    copy_out(binding_text(b, "NONE"));
    return (b[0].is_empty() ? 0 : 1) | (set >= 2 && bind_own[set - 2][row] ? 2 : 0);
}

// Starts waiting for the player to press something for a controls row; a
// negative row cancels. Returns 0 if it can't be done, 1 normally, and 2 when
// the press will be read from a raw joystick.
int arcade_bind_start_native(int set_in, int row) {
    const int set = set_in < 0 ? 0 : set_in > 5 ? 5 : set_in;
    if (row < 0) { capture.set = -1; capture.done = false; return 0; }
    if (row > n_bind_rows || (row == row_stick_all && set == 0)) return 0;
    if (set == 1 && controllers_with_layout() == 0) {
        refresh_raw();
        return raw_joys.empty() ? 0 : 2;
    }
    if (set >= 2 && player_pad(set - 2) == nullptr) {
        int p = set - 2;
        return (p < 4 && player_joystick(p) != nullptr) ? 2 : 0;
    }
    capture.set = set; capture.row = row; capture.released = false; capture.done = false;
    return 1;
}

// Called each frame while a row waits for its input. Returns 0 while waiting
// (first for everything to be let go, then for a press), 3 on the frame an
// input is taken and bound and for as long as it stays held, 1 once it has
// been released, and 2 when nothing is waiting or the player cancelled with
// Escape.
int arcade_bind_poll_native() {
    if (capture.set < 0) return 2;
    // The input has been taken: keep reporting 3 until everything is let go,
    // then finish.
    if (capture.done) {
        const bool held = !held_key().is_empty() || !held_pad(-1).is_empty();
        if (held) return 3;
        capture.set = -1; capture.done = false;
        return 1;
    }
    int n = 0;
    const Uint8* k = recompinput::keyboard_state(&n);
    // Escape cancels the capture and leaves the row as it was.
    if (k != nullptr && k[SDL_SCANCODE_ESCAPE]) {
        fprintf(stderr, "[pads] %s: %s not changed (cancelled)\n", set_word(capture.set).c_str(), row_id(capture.row));
        capture.set = -1;
        return 2;
    }
    const bool whole_stick = capture.row == row_stick_all;
    InputField key = held_key();
    InputField pad = capture.set == 0 ? InputField{} : held_pad(capture.set >= 2 ? capture.set - 2 : -1);
    // Nothing is taken until every key and button has been let go, so the
    // press that opened the capture isn't read as its answer.
    if (!capture.released) {
        capture.released = key.is_empty() && pad.is_empty();
        return 0;
    }
    if (whole_stick) pad = held_pad(capture.set >= 2 ? capture.set - 2 : -1, true);
    InputField f = capture.set == 0 ? key : pad;
    if (f.is_empty()) return 0;
    const int set = capture.set;
    capture.done = true;
    if (whole_stick) {
        // Whichever stick was pushed, left or right, becomes the four
        // direction rows.
        const int axis = abs(f.input_id) - 1;
        bind_stick_set(set, axis == SDL_CONTROLLER_AXIS_RIGHTX || axis == SDL_CONTROLLER_AXIS_RIGHTY ? 1 : 0);
    } else bind_set(set, capture.row, f);
    return 3;
}

// Clears a controls row (or all four stick rows) in a set.
void arcade_bind_clear_native(int set_in, int row) {
    const int set = set_in < 0 ? 0 : set_in > 5 ? 5 : set_in;
    if (row < 0 || row > n_bind_rows) return;
    const int first = row == row_stick_all ? row_stick_up : row, last = row == row_stick_all ? row_stick_up + 3 : row;
    for (int r = first; r <= last; r++) {
        if (set >= 2) { bind_pl[set - 2][r] = Binding{}; bind_own[set - 2][r] = true; }
        else bind_now[set][r] = Binding{};
        apply_row(set, r);
    }
    bool saved = bind_save();
    for (int r = first; r <= last; r++) bind_log(set, r, saved);
}

// Sets a controller set's four direction rows to the left stick or to the
// d-pad. Returns 0 for the keyboard, which has neither.
int arcade_bind_stick_native(int set_in, int which) {
    const int set = set_in < 0 ? 0 : set_in > 5 ? 5 : set_in;
    if (set == 0) return 0;
    bind_stick_set(set, which ? 1 : 0);
    return 1;
}

// Puts a set's rows back: the keyboard's and the default's to the factory's,
// a player's own back to following the default.
void arcade_bind_reset_native(int set_in) {
    const int set = set_in < 0 ? 0 : set_in > 5 ? 5 : set_in;
    for (int r = 0; r < n_bind_rows; r++) {
        if (set >= 2) bind_own[set - 2][r] = false;
        else bind_now[set][r] = bind_factory[set][r];
        apply_row(set, r);
    }
    bool saved = bind_save();
    fprintf(stderr, "[pads] %s: %s, every row (%s %s)\n", set_word(set).c_str(), set >= 2 ? "the default's" : "the factory bindings",
        saved ? "saved in" : "NOT saved: could not write", bind_file_name);
    log_in_use(set);
}

// Registers the controls functions under the names the mod imports them by.
void arcade_pads_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_pad_name", pad_name);
    recomp::overlays::register_base_export("recomp_arcade_pad_buttons", pad_buttons);
    recomp::overlays::register_base_export("recomp_arcade_pad_learn_start", pad_learn_start);
    recomp::overlays::register_base_export("recomp_arcade_pad_learn_read", pad_learn_read);
    recomp::overlays::register_base_export("recomp_arcade_pad_learn_apply", pad_learn_apply);
    recomp::overlays::register_base_export("recomp_arcade_pad_swap", pad_swap);
    recomp::overlays::register_base_export("recomp_arcade_quit", arcade_quit);
    recomp::overlays::register_base_export("recomp_arcade_bind_name", bind_name);       // (2026-11-19: every N64 input bindable)
    recomp::overlays::register_base_export("recomp_arcade_bind_start", bind_start);
    recomp::overlays::register_base_export("recomp_arcade_bind_poll", bind_poll);
    recomp::overlays::register_base_export("recomp_arcade_bind_clear", bind_clear);
    recomp::overlays::register_base_export("recomp_arcade_bind_reset", bind_reset);
    recomp::overlays::register_base_export("recomp_arcade_bind_stick", bind_stick);     // (2026-11-20: the stick as one)
}
