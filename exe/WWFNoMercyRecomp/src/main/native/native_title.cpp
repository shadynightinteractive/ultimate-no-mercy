// native_title.cpp -- the title's Start without the Rumble Pak notice, as a native override of a converted game function
// (tools/lift/native_overrides.json; docs/DEVELOPING.md "Changing the game natively"). Ultimate No Mercy, rumblenote 2026-12-01.
// Request: the "Rumble Pak supported. Insert a Rumble Pak now." notice after the title is not needed on PC.
//
// How the game makes it. Start (or A) on the title is the title row's menu action 0x400 (do_menu_action, func_8010DAF8, its
// first case, 0x8010EF94): the menu music, the title's counters cleared, the main menu's rows set up (func_8012D2EC(2)),
// then check_controller_pak(0) and start_save_screen(0x401 when that answered 0x40, a Rumble Pak in controller 1; 0x402
// otherwise, kind 1); the action answers the title's own screen (0), so the menus stay on it. start_save_screen
// (func_800E91A0) records the request (0x800A93C4 what, 0x800A10D4 kind, 0x800A9418 state 0) and starts the front end's
// save-screen sequence (0x800A872C = 0x46, its timer 0x8009ED18 = 0): 0x46 dims the title, 0x47 run_save_problem_screen
// shows message page 0x18 (0x401) or 0x19 (0x402) until A, B or Start, 0x4F brightens it again and return_from_save_screen
// sends the menus on: for 0x401 / 0x402 only the screen 0x800457A4 = the kind (1, the way to the main menu). 0x401 and 0x402
// are asked for by nothing else (the other requests: 0x403, 0x404, 0x407, 0x409 and the data page's own | 0x200), and
// do_menu_action is reached only through confirm_menu_item (its callers run_menu_action and menu_start_skip_ahead, which
// confirm_menu_item calls).
//
// The change. native::title_save_screen in place of start_save_screen: for the notice's two requests, made inside the
// title's own confirm, the notice is not made -- the request is recorded as the game records any (what, kind, state 0), no
// save-screen sequence is started, and the screen the notice led to (the kind) is kept for that confirm. The menus' loop
// takes the screen to go to from the confirmed action's answer (v0) -- it sets the screen from it after the action, so a
// screen written during the action would be put back to the title -- so the kept screen is given back as that answer by
// menus_confirm_item (native_menus.cpp, the confirm's own override), as any menu action that moves on names its screen.
//
// Why a value is handed from one override to the other, and how it is kept to the title's own action: the place for this
// change is do_menu_action's case 0x400 (no request; the answer `kind`), but do_menu_action is not in this release (the
// random tester has not reached every instruction of it yet, and the release is not remade before the next conversion
// night), so it cannot be overridden yet; its caller confirm_menu_item is (menus_confirm_item) and the request's maker
// start_save_screen is (here). menus_confirm_item opens a bracket (title_confirm_begin) just before the game's confirm of a
// stock row on the title (screen 0) and closes it (title_confirm_end) just after: the screen is kept only inside that
// bracket, and closing it takes it, so it is used exactly once, by the confirm that asked for it, and never outlives it.
// Outside the bracket (nothing in the game asks for 0x401 / 0x402 there) the request is the game's own (game::orig), notice
// and all, so no request is ever lost. Every other request is the game's own too. Once do_menu_action is released, this
// moves into its case 0x400 and the bracket goes.
//
// The controller check before the request still runs, as before; the Controller Pak menu (Start held at power-on, sequence
// 0x50) and the save screens' other messages are untouched. Rumble in the match is not touched (init_rumble_pak /
// update_rumble).
#include "lifted_overrides.h"
#include "nm_globals.h"
#include "native_title.h"

namespace {

constexpr s32 PAK_NOTICE_RUMBLE = 0x401;         // the title's notice with a Rumble Pak found (message page 0x18)
constexpr s32 PAK_NOTICE_INSERT = 0x402;         // the title's notice without one (message page 0x19)

bool in_title_confirm = false;                   // (inside menus_confirm_item's bracket around the title's confirm)
s32 next_screen = -1;                            // (the screen that confirm goes on to, kept by title_save_screen)

}  // namespace

namespace native {

// Intercepts `start_save_screen` during title-screen confirmation to suppress the N64 Rumble Pak notice
// (requests 0x401 and 0x402), recording the save request fields and capturing the target next screen instead.
void title_save_screen(s32 what, s32 kind) {
    if (!in_title_confirm || (what != PAK_NOTICE_RUMBLE && what != PAK_NOTICE_INSERT)) {
        native::orig_start_save_screen(what, kind);
        return;
    }
    nm::save_request() = what;
    nm::save_screen_kind() = kind;
    nm::save_state() = 0;
    next_screen = kind;                          // (return_from_save_screen's screen for these two)
}

// Opens the title-screen confirmation bracket so `title_save_screen` can intercept Rumble Pak notice requests.
void title_confirm_begin() {
    in_title_confirm = true;
    next_screen = -1;
}

// Closes the title-screen confirmation bracket and returns the intercepted destination screen ID, or -1 if none.
s32 title_confirm_end() {
    const s32 s = next_screen;
    in_title_confirm = false;
    next_screen = -1;
    return s;
}

}  // namespace native
