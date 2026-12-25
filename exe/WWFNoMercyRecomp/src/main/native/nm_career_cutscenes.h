// nm_career_cutscenes.h -- Dynamic Native 3D Story Mode Cutscenes for Career Mode.
// Compiles in-memory Story JSON scenes (live 3D Titantron interruptions, in-ring callouts,
// backstage locker room / hallway ambushes, 5-on-5 squad recruitment, faction confrontations,
// Rumble qualifiers, and WrestleMania / Starrcade / Tokyo Dome contract signings) and runs
// them natively through WWF No Mercy's 3D scene engine (gla_play_scene_script).
#pragma once

#include <string>

namespace native {

// Launches a real 3D Story Mode cutscene for the given scheduled match on tonight's show card.
// When the cutscene finishes, applies the player's interactive N64 choice to Career Mode state
// and seamlessly launches the match. Returns false if the scene could not be started (caller
// may launch the match directly).
bool career_cutscene_launch_for_match(int match_index);

// Per-frame service called from career_launcher_tick() to detect 3D cutscene completion,
// read player choices, tear down the temporary story pack cleanly, and hand off to the match
// or Career Hub.
void career_cutscene_tick();

// True while a Career Mode 3D cutscene is actively running or awaiting menu handoff.
bool career_cutscene_in_flight();

}  // namespace native
