// nm_career_engine.h -- Career / Story Engine v2 (Wave 3).
//
// Provides unbounded variables & cast roles, automatic custom story mid-run save/resume
// backed by <save>.career.json, wide-slot match arming (3v3, 4v4, Survivor Series,
// Lumberjack, up to 32 wrestlers), and live championship/career W-L-D outcome commits.
#pragma once

#include <cstdint>
#include <string>

namespace native {

// Unbounded story variables (indices 0..31 mirror to legacy st_var[0..31]).
int64_t career_var_get(uint32_t idx, uint32_t legacy_st_var_addr);
void career_var_set(uint32_t idx, int64_t val, uint32_t legacy_st_var_addr);

// Unbounded cast roles (indices 0..7 mirror to nm::addr::story_champion[0..7]).
uint16_t career_role_get(uint32_t role_idx);
uint8_t career_role_costume_get(uint32_t role_idx);
void career_role_set(uint32_t role_idx, uint16_t id, uint8_t costume);
void career_role_copy(uint32_t dst_role, uint32_t src_role);

// Custom story mid-run autosave / resume / clear (persisted atomically in <save>.career.json).
void career_autosave_story_node(int node, uint32_t legacy_st_var_addr);
bool career_has_story_save(const std::string& story_id);
bool career_resume_story_state(const std::string& story_id, uint32_t legacy_st_var_addr, int* out_node);
void career_clear_story_save(const std::string& story_id);

// Wide-slot match arming for story nodes (3v3, 4v4, Survivor, Lumberjack, Multi-Man, up to 32 wrestlers).
void career_arm_node_match(uint16_t node_id);
void career_disarm_node_match();
// Custom Story Royal Rumble / Battle Royal entrant builder (supports fixed/random order, player_entry 1..N, attires, in_ring).
uint32_t story_setup_custom_rumble(uint16_t node_id);
// Applies per-slot controller & costume overrides for custom story nodes after hooks_story_part().
void story_apply_node_slot_overrides(uint16_t node_id);
// Optional Custom Story Show Opening arming (before a pre-match scene or before match entrances).
bool story_try_arm_node_show_opening(uint16_t node_id, bool for_scene);

// Records W/L/D stats and commits title changes/defenses when a story match concludes.
void career_on_story_match_end(uint16_t node_id, bool player_won, bool is_draw, uint16_t next_node);

}  // namespace native
