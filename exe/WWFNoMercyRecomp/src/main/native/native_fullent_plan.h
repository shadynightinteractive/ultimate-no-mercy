// native_fullent_plan.h -- Career Mode Entrance Plan shared across entrances, cutscenes, and media.
#pragma once

#include <cstdint>

namespace fullent {

struct CareerEntrancePlan {
    bool active = false;
    bool pre_cutscene_handoff = false; // Hand off seamlessly in ovl_b straight to seq 0x29 (menu_screen=23) when entrances finish
    uint8_t skip_entrant_mask = 0u;    // Bitmask of entrants 0..3 already in ring (skip all sub-steps)
    uint8_t stage_rush_mask = 0u;      // Bitmask of entrants 0..3 who sprint from stage front down ramp into ring
    bool skip_ring_intros = false;     // Skip steps 0x1A..0x1C straight to match start once entrances finish
};

void set_career_entrance_plan(const CareerEntrancePlan& plan);
void clear_career_entrance_plan();
bool career_plan_active();
bool career_skip_step(int32_t entrant, int32_t substep);
bool career_stage_rush_active();
bool career_pre_cutscene_handoff_active();
bool career_skip_ring_intros_active();
bool place_other_entrance_actors(int32_t first);
int32_t current_group_count();

} // namespace fullent
