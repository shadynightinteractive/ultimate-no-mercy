// nm_career_launcher.h -- Programmatic Career Mode Match Launcher & Live Result Capture Bridge.
// Launches any ScheduledMatch (Singles, Tag, Cage, Ladder, Hardcore, First Blood, Falls Count Anywhere,
// Backstage Brawl, Ironman, 4v4 Survivor Series, Lumberjack, 30-Man Royal Rumble) into gameplay with
// full entrances, title belts, and live arenas, then captures exact outcomes back into Career Mode.
#pragma once

#include <cstdint>
#include <string>

namespace native {

// Launches match `match_index` from `universe().current_card.matches` directly into gameplay.
// Returns true on launch (caller should close the Career Hub overlay).
bool career_launch_match(int match_index);

// Called from native_rom_hook_orig_ring.cpp when a live match finishes (winners/losers are -1-terminated slot arrays).
void career_on_live_match_result(const int32_t* winners, const int32_t* losers, int32_t how);

// Per-frame tick called from regular_frame / logic_frame to detect return to menus after a Career match.
void career_launcher_tick();

// Query whether a Career Mode match is currently in flight.
bool career_match_in_flight();

// Fetches a wrestler's authentic catchphrase / insult / finisher line from _voices.json for Career promos.
std::string career_wrestler_voice_line(const std::string& sid, const std::string& field);

// Arms the WM2000 Broadcast Show Opening (camera swoop, 5-group pyro, show theme) once per show.
// Returns true if armed (sets opening_played = true and flushes the save); clears any stale opening otherwise.
bool career_try_arm_show_opening(int32_t arena_choice, const std::string& arena_id,
                                 bool is_backstage, bool handoff_to_cutscene);

} // namespace native
