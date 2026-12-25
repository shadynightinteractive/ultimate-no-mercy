// nm_show_opening.h -- Authentic WWF WrestleMania 2000 Show Opening Sequence
// (OVL 0 0x800FC0C0/0x800FC5BC & OVL 2 0x80168A90 camera dive/swoop, 5-group timed stage +
//  ringpost pyro barrage, house lights rise, WM2000 show theme song, and broadcast show card)
// running natively inside WWF No Mercy's scene overlay (ovl_b, run_entrance_step case 0x22).
#pragma once

#include <string>

namespace career_ui { struct Canvas; }

namespace native {

struct ShowOpeningSpec {
    std::string show_name;   // e.g. "RAW IS WAR", "SUNDAY NIGHT HEAT", "WRESTLEMANIA"
    std::string subtitle;    // e.g. "YEAR 1  -  APRIL  WEEK 1" or "YEAR 1  -  MONTHLY PAY-PER-VIEW"
    std::string theme_key;   // "raw" (sound 32), "heat" (sound 41), "rumble" (sound 16)
    int32_t arena_choice = -1; // active arena choice index -> resolves authentic show_open_banner.png & show_open_bug.png
    bool is_ppv = false;     // true = PPV 6-beat crescendo + 4 ringposts + all-5-groups finale; false = TV 4-beat chase
    bool handoff_to_cutscene = false; // true = hand off to story cutscene (seq 0x29) instead of match entrances
};

// Arm a show opening to play automatically on the next entrance sequence (ovl_b step 1 -> step 0x22).
void show_opening_arm(const ShowOpeningSpec& spec);

// Disarm any pending show opening (e.g., if match launch was cancelled).
void show_opening_clear();

// True while a show opening is actively playing inside ovl_b.
bool show_opening_is_active();

// Called from run_entrance_step case 0x1 right after ent::entrances_begin(venue).
// Returns true if a show opening was armed and started (caller should set front_end_sequence = 0x22).
bool show_opening_try_begin(int venue);

// Called every frame from run_entrance_step case 0x22.
// Drives camera swoop, WM2000 timed pyro schedule, lighting flashes/rise, skip input, and seamless
// hand-off to brc_reset_entrance_sequence() when finished.
void show_opening_tick();

// Draws the crisp Attitude Era broadcast show title & season date overlay during the show opening.
void show_opening_draw_overlay(career_ui::Canvas& c);

} // namespace native
