// nm_career_ui.h -- Gamepad & Keyboard Navigable WM2000 Road to WrestleMania Career Hub UI.
#pragma once

#include <cstdint>

namespace native {

// Open or close the full-screen Career Mode Hub overlay.
// When `show_selector` is true (e.g. entering from Single Play -> Career Mode), opens the
// multi-career selector listing saved careers + "New Career Mode". When false (returning
// from a career match or cutscene), resumes directly into the active Career Hub.
void career_hub_open(bool open, bool show_selector = false);
bool career_hub_is_open();

// Called each frame from regular_pads() / logic_pad_hook() to consume gamepad/keyboard navigation
// when the Career Hub is open (or detect the F3 toggle hotkey while in menus).
// Returns true if Career Mode consumed input this frame (caller should blank game pad outputs).
bool career_hub_process_input(const uint16_t* raw_pads, const uint16_t* edge_pads, bool in_menus_ready);

// Called each frame from regular_frame() / logic_frame() to advance timers and check match-return reopen.
void career_hub_frame(bool in_menus_ready);

// True while Career Mode has handed Superstar selection off to native No Mercy SCR_SELECT (screen 26/27).
bool career_superstar_select_active();

// Invoked when the player confirms a Superstar + costume on native SCR_SELECT for a new Career Mode.
void career_on_superstar_picked(uint16_t wid, int costume);

} // namespace native
