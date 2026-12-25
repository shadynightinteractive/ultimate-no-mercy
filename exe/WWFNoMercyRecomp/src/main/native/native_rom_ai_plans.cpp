// native_rom_ai_plans.cpp -- Clean native C++ AI plan runners, weighted plan selectors,
// ground pin/reversal evaluators, and positioning choosers (Batch 66: 32 functions).
// Main groups: step-driven plan runners (guard, strike, grapple timing, waits), weighted
// table pickers and the special-meter choosers, ground pin and reversal evaluators, and
// direction helpers (ring side/corner, area exit, free direction around other wrestlers).

#include <cmath>
#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"

namespace {


constexpr u32 kWrestlerStride = nm::consts::RecordSize::kWrestler;

// Signed 32-bit read from game memory.
inline s32 rd_s32(u32 addr) { return nm::ref<s32>(addr); }
// Signed 32-bit write to game memory.
inline void wr_s32(u32 addr, s32 v) { nm::ref<s32>(addr) = v; }
// Float read from game memory.
inline f32 rd_f32(u32 addr) { return *P<f32>(addr); }
// Float write to game memory.
inline void wr_f32(u32 addr, f32 v) { *P<f32>(addr) = v; }

// Angle from point a to point b (addresses of position vectors).
inline s32 native_angle_to(u32 a, u32 b) {
    return native::math_angle_to(static_cast<s32>(a), static_cast<s32>(b));
}

// Rolls a chance out of 1000; nonzero on success.
inline s32 call_chance_in_1000(s32 chance) {
    return native::core_chance_in_1000(chance);
}

// Switches the current AI record to the given plan number.
inline void call_ai_set_plan(s32 plan) {
    native::ai_set_plan(plan);
}

// Classifies where the AI stands relative to a grounded target, as an index 0..7 into the
// ground-position move-slot tables: face-down vs. face-up, near the head (heading within 0x400
// of the target's facing) vs. the feet, plus 4 when the target's flags_80 bit 0x10 is set.
inline s32 ground_position_index(u32 target_addr) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const auto target = nm::view::wrestler(target_addr);
    const s32 heading = ai.heading();
    const s32 mag = native::math_iabs(native::math_angle_difference(heading, target.facing()));
    const bool near_head = mag < 0x400;
    const bool face_down = (target.flags_8a() & 1u) != 0u;
    const bool bit4 = (target.flags_80() & 0x10u) != 0u;
    if (face_down) {
        if (near_head) return bit4 ? 7 : 3;
        return bit4 ? 5 : 1;
    }
    if (near_head) return bit4 ? 4 : 0;
    return bit4 ? 6 : 2;
}

} // namespace

namespace native {

// func_800F559C (ai_press_c_right_when_free)
// Presses C-right (button bit 1) for the AI when its wrestler is in state 1, in state 0xA with
// turnbuckle bit 2 set, or in state 0x4F at phase 2.
void ai_press_c_right_when_free(void) {
    const auto w = nm::view::wrestler(nm::ai_wrestler_now());
    const s32 state = w.state();
    if (state == static_cast<s32>(nm::consts::WrestlerStateId::kTurnbuckle)) {
        const u32 bit = static_cast<u32>(w.turnbuckle_bits()) & 2u;
        if (bit != 0u) {
            nm::view::ai_record(nm::ai_record_now()).buttons_pressed() = 1u;
        }
    } else if (state < 0xB) {
        if (state == static_cast<s32>(nm::consts::WrestlerStateId::kIdle)) {
            nm::view::ai_record(nm::ai_record_now()).buttons_pressed() = 1u;
        }
    } else if (state == 0x4F) {
        if (w.phase() == 2) {
            nm::view::ai_record(nm::ai_record_now()).buttons_pressed() = 1u;
        }
    } else {
    }
}

// func_800F5D9C (ai_partner_is_pinning)
// Returns 1 when the AI's partner is in the ring area (area bit 0) and pinning: either in state
// 0x42, or in state 0x46 phase 5 / 0x55 / 0x5D / 0x5F with a current move flagged 0x600.
s32 ai_partner_is_pinning(void) {
    const auto partner = nm::view::wrestler(nm::ai_partner_now());
    if ((partner.area_bits() & nm::consts::WrestlerFlags::AreaBits::kBit0) == 0u) return 0;
    const s32 state = partner.state();
    if (state == 0x42) return 1;
    if (state == 0x46) {
        if (partner.phase() != 5) return 0;
    } else if (state != 0x55 && state != 0x5D && state != 0x5F) {
        return 0;
    }
    const s32 move_idx = static_cast<s32>(partner.move_index());
    const s32 slot = static_cast<s32>(partner.slot());
    const s32 flags = rd_s32(nm::addr::slot_move_tables + static_cast<u32>(move_idx * 0x24 + slot * 0x4D10));
    return ((flags & 0x600) != 0) ? 1 : 0;
}

// func_800F609C (ai_place_quadrant_code)
// Compares the AI wrestler's area bits with place_mask and returns a relation code.
// 2 = both in the ring; under match rule 0x4000 the result is 3/4 when both are at area bit 4
// and a quadrant matches, else 1; otherwise 1 or 0 says whether the place counts as reachable.
s32 ai_place_quadrant_code(s32 place_mask, s32 quadrant, s32 quadrant2) {
    const s32 own_area = static_cast<s32>(nm::view::wrestler(nm::ai_wrestler_now()).area_bits());
    const s32 common = own_area & place_mask;
    if ((static_cast<u32>(common) & nm::consts::WrestlerFlags::AreaBits::kBit0) != 0u) return 2;

    if ((nm::match_rules() & 0x4000) != 0) {
        if ((static_cast<u32>(own_area) & nm::consts::WrestlerFlags::AreaBits::kBit2) != 0u &&
            (static_cast<u32>(place_mask) & nm::consts::WrestlerFlags::AreaBits::kBit2) != 0u) {
            const auto ai = nm::view::ai_record(nm::ai_record_now());
            if (static_cast<s32>(ai.own_vector_quadrant()) == quadrant2) return 3;
            if (static_cast<s32>(ai.own_quadrant()) == quadrant) return 4;
        }
        return 1;
    }

    if ((static_cast<u32>(place_mask) & nm::consts::WrestlerFlags::AreaBits::kBit0) != 0u) return 1;
    if ((static_cast<u32>(common) & nm::consts::WrestlerFlags::AreaBits::kBit2) == 0u) return 0;
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    if (static_cast<s32>(ai.own_vector_quadrant()) == quadrant2) return 1;
    return (static_cast<s32>(ai.own_quadrant()) == quadrant) ? 1 : 0;
}

// func_800FCFA4 (ai_pick_plan_from_table)
// Weighted plan pick: rolls 0..999 and walks the 6-byte table entries until one whose threshold
// is not below the roll (or the -1 terminator). Sets that entry's plan and copies its flag byte
// into the low two bits of the AI flags.
void ai_pick_plan_from_table(P<u16> table) {
    const s32 roll = native::math_random_0_to_999();
    u32 at = table.a;
    while (*P<s16>(at) != -1 && static_cast<s32>(*P<s16>(at)) < roll) {
        at += 6u;
    }
    call_ai_set_plan(static_cast<s32>(nm::view::AiPlanEntryView(at).w2()));
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const u8 cleared = static_cast<u8>(ai.ai_flags() & 0xFCu);
    ai.ai_flags() = static_cast<u8>(cleared | nm::view::AiPlanEntryView(at).b5());
}

// func_800FD040 (ai_pick_plan_if_idle)
// Picks a plan from the table only when the AI currently has no plan (plan 0).
void ai_pick_plan_if_idle(P<u16> table) {
    if (nm::view::ai_record(nm::ai_record_now()).plan() == 0) {
        ai_pick_plan_from_table(table);
    }
}

// func_800F7318 (ai_use_special_or_pick_b)
// With a full special meter (meter flag 2) chooses plan 0x32. Otherwise decides by distance:
// far (>170) may start a running attack on a skill roll, close (<160) picks from one of two
// weighted tables chosen by a difficulty-based roll; every other case falls back to plan 0x30.
void ai_use_special_or_pick_b(void) {
    if ((nm::view::wrestler(nm::ai_wrestler_now()).meter_flags() & 2u) != 0u) {
        call_ai_set_plan(0x32);
        return;
    }
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const f64 dist = static_cast<f64>(ai.estimate_of_68());
    if (dist > 170.0) {
        if (call_chance_in_1000(ai.skill_chance()) != 0) {
            native::gcf_ai_choose_running_attack_plan(1);
            return;
        }
        call_ai_set_plan(0x30);
        return;
    }
    if (dist < 160.0) {
        const s32 diff = static_cast<s32>(nm::ai_difficulty());
        const s32 ch = static_cast<s32>(*P<s16>(nm::addr::ai_special_or_pick_b_chances + static_cast<u32>(diff * 2))) * 10;
        ai_pick_plan_from_table(P<u16>(
            (call_chance_in_1000(ch) != 0) ? nm::addr::ai_special_or_pick_b_plan_table : nm::addr::ai_special_or_pick_b_plan_table_2));
        return;
    }
    call_ai_set_plan(0x30);
}

// func_800F7400 (ai_use_special_or_pick_c)
// Variant of the above that first requires a skill roll (failing it gives plan 0x30) and uses
// the "pick C" chance and plan tables when the target is within 160.
void ai_use_special_or_pick_c(void) {
    if ((nm::view::wrestler(nm::ai_wrestler_now()).meter_flags() & 2u) != 0u) {
        call_ai_set_plan(0x32);
        return;
    }
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    if (call_chance_in_1000(ai.skill_chance()) == 0) {
        call_ai_set_plan(0x30);
        return;
    }
    const auto ai2 = nm::view::ai_record(nm::ai_record_now());
    const f64 dist = static_cast<f64>(ai2.estimate_of_68());
    if (dist > 170.0) {
        if (call_chance_in_1000(ai2.skill_chance()) != 0) {
            native::gcf_ai_choose_running_attack_plan(1);
            return;
        }
        call_ai_set_plan(0x30);
        return;
    }
    if (dist > 160.0) {
        call_ai_set_plan(0x30);
        return;
    }
    const s32 diff = static_cast<s32>(nm::ai_difficulty());
    const s32 ch = static_cast<s32>(*P<s16>(nm::addr::ai_special_or_pick_c_chances + static_cast<u32>(diff * 2))) * 10;
    ai_pick_plan_from_table(P<u16>(
        (call_chance_in_1000(ch) != 0) ? nm::addr::ai_special_or_pick_c_plan_table : nm::addr::ai_special_or_pick_c_plan_table_2));
}

// func_800F847C (ai_room_to_run_from_ropes)
// Measures the run-up available toward the rope side opposite the target.
// NOTE: an unconditional `return 0` precedes the range test, so this always reports no room and
// never writes `out`; the code below it is unreachable.
s32 ai_room_to_run_from_ropes(P<void> out) {
    const f32 step_len = native::caa_walk_step_length(P<void>(rd_s32(nm::addr::ai_wrestler_now)), 8);
    const f32 min_dist = static_cast<f32>(static_cast<f64>(step_len * 7.0f) + 60.0);
    const s32 dir = native::sh_direction_to(static_cast<s32>(nm::addr::ai_own_x), static_cast<s32>(nm::addr::ai_target_x));
    const s32 half_dir = dir / 2;
    const s32 opp_side = half_dir ^ 2;
    const f32 rope_dist = native::math_distance_to_rope_side(opp_side, static_cast<s32>(nm::addr::ai_own_x));

    return 0;
    if (min_dist < rope_dist && static_cast<f64>(rope_dist) < 250.0) {
        if (out.a != 0u) {
            wr_s32(out.a + 0u, opp_side);
            const s32 steps = static_cast<s32>((static_cast<f64>(rope_dist) - 60.0) / static_cast<f64>(step_len));
            wr_s32(out.a + 4u, static_cast<s32>(static_cast<s8>(steps)));
        }
        return 1;
    }
}

// func_800F95A0 (ai_ground_move_pins)
// Returns 1 (by chance) when the ground move available at the AI's position over a downed target
// is a pin (move flag 0x200). The roll is certain if the move also has flag 0x8000, otherwise 50%.
// Returns 0 if the target is not down (flags_80 bit 8 clear).
s32 ai_ground_move_pins(void) {
    const auto target = nm::view::wrestler(nm::ai_target_now());
    if ((target.flags_80() & 8u) == 0u) return 0;
    const s32 list_idx = ground_position_index(target.addr());
    const s32 slot_idx = static_cast<s32>(*P<s16>(nm::addr::ai_ground_pin_position_move_slots + static_cast<u32>(list_idx * 2)));
    const u32 move_list = static_cast<u32>(nm::view::ai_record(nm::ai_record_now()).move_list());
    const s32 flags = rd_s32(move_list + static_cast<u32>(slot_idx * 0x24) + 0x20u);
    if ((flags & 0x200) == 0) return 0;
    const s32 chance = ((flags & 0x8000) != 0) ? 1000 : 500;
    return (call_chance_in_1000(chance) != 0) ? 1 : 0;
}

// func_800F9E40 (ai_choose_at_rising_target)
// Chooses what to do while the target is getting up: optionally defer to the move-kind chooser,
// use the special (plan 0x32) when the meter is full, sometimes taunt (plan 0x31, or 0x71 in
// the ring under match flag 0x1000), back off with plan 0x30 if the target is far, or attack.
void ai_choose_at_rising_target(void) {
    if ((nm::view::ai_record(nm::ai_record_now()).place_bits() & 1u) != 0u) {
        const s16 slot = nm::view::wrestler(nm::ai_wrestler_now()).slot();
        if (*P<s8>(nm::addr::ai_slot_prefers_move_kind + static_cast<u32>(slot)) != 0 &&
            native::gce_ai_choose_by_move_kind_at_rising_target() != 0) {
            return;
        }
    }
    // Full special meter: go for the special.
    const u8 meter = nm::view::wrestler(nm::ai_wrestler_now()).meter_flags();
    if ((meter & 2u) != 0u) {
        call_ai_set_plan(0x32);
        return;
    }
    // Target has been down a while and the meter is not flagged 4: maybe taunt, by personality.
    if ((meter & nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04) == 0u && nm::view::ai_record(nm::ai_record_now()).target_down_time() >= 0x51) {
        const s32 pers = static_cast<s32>(nm::ai_personality_2());
        if (call_chance_in_1000(static_cast<s32>(*P<s16>(nm::addr::ai_rising_target_taunt_chances + static_cast<u32>(pers * 2)))) != 0) {
            if ((static_cast<u32>(nm::match_flags()) & nm::consts::MatchFlags::kSingles) != 0u &&
                (nm::view::ai_record(nm::ai_record_now()).place_bits() & 1u) != 0u &&
                call_chance_in_1000(50) != 0) {
                call_ai_set_plan(0x71);
                return;
            }
            call_ai_set_plan(0x31);
            return;
        }
    }
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    if (ai.target_situation() == 0x13 && static_cast<f64>(ai.target_distance()) > 130.0) {
        call_ai_set_plan(0x30);
        return;
    }
    native::gam_ai_choose_attack_kind_at_rising_target();
}

// func_800FBA08 (ai_choose_on_cage_wall_target_in_ring)
// AI is on the cage wall with the target in the ring. Plan 0x81 if the nearest-wall check fires;
// otherwise, on a skill roll and within range, may strike (0x84) or hold A when the target is in
// state 0xC8 and the AI's spirit estimate is low. Falls back to plan 0x7C.
void ai_choose_on_cage_wall_target_in_ring(void) {
    if (native::phys_nearest_wall_kind_800_flag_8(nm::ai_wrestler_now()) != 0) {
        call_ai_set_plan(0x81);
        return;
    }
    if (call_chance_in_1000(nm::view::ai_record(nm::ai_record_now()).skill_chance()) == 0) {
        call_ai_set_plan(0x7C);
        return;
    }
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const f64 dist = static_cast<f64>(ai.estimate_of_68());
    // Close enough to act: test whether a strike off the wall is allowed and roll for it.
    if (dist < 160.0) {
        const s32 tsit = ai.target_situation();
        const bool strike_ok =
            static_cast<f64>(ai.reading_90()) < 180.0 &&
            dist < 130.0 &&
            !(tsit >= 0xF && tsit < 0x15) &&
            (nm::view::wrestler(nm::ai_target_now()).flags_80() & 5u) == 0u;
        if (strike_ok) {
            const s32 cidx = static_cast<s32>(nm::ai_chance_index());
            const s32 diff = static_cast<s32>(nm::ai_difficulty());
            const f32 ch_f = static_cast<f32>(*P<s16>(nm::addr::ai_cage_wall_strike_chances + static_cast<u32>(cidx * 2))) *
                             rd_f32(nm::addr::ai_cage_wall_strike_factors + static_cast<u32>(diff * 4));
            if (call_chance_in_1000(static_cast<s32>(static_cast<s16>(static_cast<s32>(ch_f)))) != 0) {
                call_ai_set_plan(0x84);
                return;
            }
        }
        // Target very close in state 0xC8 and own spirit under 10: hold A on a skill roll.
        const auto ai2 = nm::view::ai_record(nm::ai_record_now());
        if (static_cast<f64>(ai2.estimate_of_68()) < 130.0 &&
            nm::view::wrestler(nm::ai_target_now()).state() == 0xC8 &&
            ai2.own_spirit_estimate() < 10) {
            if (call_chance_in_1000(ai2.skill_chance()) != 0) {
                nm::view::ai_record(nm::ai_record_now()).buttons_held() = 0x8000u;
                return;
            }
        }
    }
    call_ai_set_plan(0x7C);
}

// func_800FEA94 (ai_plan_7_defend_briefly)
// Plan 7: holds R (0x10, guard) for a random 0/4/8/12 extra frames, then clears the plan.
void ai_plan_7_defend_briefly(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 step = ai.plan_step();
    if (step == 0) {
        ai.buttons_held() = 0x10u;
        const s32 r = native::math_random_0_to_999();
        const auto ai2 = nm::view::ai_record(nm::ai_record_now());
        const s32 cnt = r & 0xC;
        ai2.step_counter() = cnt;
        ai2.plan_step() = ai2.plan_step() + 1;
    } else if (step == 1) {
        ai.buttons_held() = 0x10u;
        const s32 next = ai.step_counter() - 1;
        ai.step_counter() = next;
        if (next < 0) {
            call_ai_set_plan(0);
        }
    }
}

// func_800FF1B4 (ai_heading_side_or_corner)
// Returns which ring side (even 0,2,4,6) or corner (odd 1,3,5,7) the AI is heading toward,
// using a 0xAA angle tolerance, or -1 if it is heading at neither.
s32 ai_heading_side_or_corner(void) {
    for (s32 i = 0; i < 4; ++i) {
        const s32 a = rd_s32(nm::addr::side_angles + static_cast<u32>(i * 4));
        const s32 b = nm::view::ai_record(nm::ai_record_now()).heading();
        if (native::math_iabs(native::math_angle_difference(a, b)) < 0xAA) {
            return i * 2;
        }
    }
    for (s32 j = 0; j < 4; ++j) {
        const s32 ang = native_angle_to(nm::addr::ai_own_x, nm::addr::corner_points + static_cast<u32>(j * static_cast<s32>(nm::consts::RecordSize::kVec3f)));
        const s32 h = nm::view::ai_record(nm::ai_record_now()).heading();
        if (native::math_iabs(native::math_angle_difference(ang, h)) < 0xAA) {
            return j * 2 + 1;
        }
    }
    return -1;
}

// func_80100478 (ai_plan_20_pull_up_then_follow_up)
// Plan 20: taps R, waits for the AI's situation to become 0x36 and then to end, and finally
// switches to the stored follow-up plan. Aborts to plan 0 if situation 0x36 never starts.
void ai_plan_20_pull_up_then_follow_up(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 step = ai.plan_step();
    if (step == 0) {
        ai.buttons_held() = 0x10u;
        const s32 next = step + 1;
        ai.plan_step() = next;
    } else if (step == 1) {
        if (ai.own_situation() != 0x36) {
            ai.follow_up_plan() = 0;
            call_ai_set_plan(0);
        } else {
            ai.plan_step() = 2;
        }
    } else if (step == 2) {
        if (ai.own_situation() != 0x36) {
            call_ai_set_plan(static_cast<s32>(ai.follow_up_plan()));
        }
    } else {
    }
}

// func_80100624 (ai_plan_22_strike_lying_target)
// Plan 22: with the target in situation 0xF, presses B (0x4000), waits through own situation 9,
// then switches to the follow-up plan. Aborts to plan 0 if either condition is not met.
void ai_plan_22_strike_lying_target(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 step = ai.plan_step();
    if (step == 0) {
        if (ai.target_situation() != 0xF) {
            ai.follow_up_plan() = 0;
            call_ai_set_plan(0);
            return;
        }
        ai.buttons_held() = 0x4000u;
        const s32 next = step + 1;
        ai.plan_step() = next;
    } else if (step == 1) {
        if (ai.own_situation() != 9) {
            ai.follow_up_plan() = 0;
            call_ai_set_plan(0);
        } else {
            ai.plan_step() = 2;
        }
    } else if (step == 2) {
        if (ai.own_situation() != 9) {
            call_ai_set_plan(static_cast<s32>(ai.follow_up_plan()));
        }
    } else {
    }
}

// func_80100850 (ai_ground_move_here_pins)
// Returns 1 if the ground move for the AI's current position over a downed target is a pin:
// either its move flags have 0x200 set, or its moveset entry maps to file id 0x3E3D.
s32 ai_ground_move_here_pins(void) {
    const auto target = nm::view::wrestler(nm::ai_target_now());
    if ((target.flags_80() & 8u) == 0u) return 0;
    const s32 list_idx = ground_position_index(target.addr());
    const s32 listed = static_cast<s32>(*P<s16>(nm::addr::ai_ground_position_move_slots + static_cast<u32>(list_idx * 2)));
    const u32 move_list = static_cast<u32>(nm::view::ai_record(nm::ai_record_now()).move_list());
    if ((rd_s32(move_list + static_cast<u32>(listed * 0x24) + 0x20u) & 0x200) != 0) {
        return 1;
    }
    const s32 slot = static_cast<s32>(nm::view::wrestler(nm::ai_wrestler_now()).slot());
    const s32 move_id = static_cast<s32>(*P<s16>(nm::addr::slot_moveset_move_ids + static_cast<u32>(slot * 0x448 + listed * 2)));
    return (static_cast<s32>(*P<s16>(nm::addr::match_move_id_table + static_cast<u32>(move_id * 2))) + 0x3322 == 0x3E3D) ? 1 : 0;
}

// func_80101774 (ai_grapple_move_buttons_table)
// Selects the table of button combinations the AI may use from its current grapple and writes
// its address to table_out. The table depends on grab flags: corner (0x100), rear (0x80),
// strong (4), and for a strong front grapple an ability bit. Returns the number of entries.
s32 ai_grapple_move_buttons_table(P<s32> table_out) {
    const auto w = nm::view::wrestler(nm::ai_wrestler_now());
    const s32 gf = w.grab_flags();
    const bool rear = (gf & 0x80) != 0;
    const bool strong = (gf & 4) != 0;
    u32 table;
    s32 count;
    if ((gf & 0x100) != 0) {
        count = 2;
        if (rear) {
            table = strong ? nm::addr::ai_corner_rear_grapple_buttons_flag_4 : nm::addr::ai_corner_rear_grapple_buttons;
        } else {
            table = strong ? nm::addr::ai_corner_grapple_buttons_flag_4 : nm::addr::ai_corner_grapple_buttons;
        }
    } else if (rear) {
        count = 4;
        table = strong ? nm::addr::ai_rear_grapple_buttons_flag_4 : nm::addr::ai_rear_grapple_buttons;
    } else if (strong) {
        const auto mi = nm::view::match_info(w.match_info());
        if ((mi.ability_bits() & 2) != 0) {
            table = nm::addr::ai_front_grapple_buttons_flag_4_ability;
            count = 9;
        } else {
            table = nm::addr::ai_front_grapple_buttons_flag_4;
            count = 8;
        }
    } else {
        table = nm::addr::ai_front_grapple_buttons;
        count = 8;
    }
    *table_out = static_cast<s32>(table);
    return count;
}

// func_80101D4C (ai_direction_toward_area_exit)
// Direction the AI should walk to leave its current area. Backstage areas 0x15..0x18 aim at a
// per-area exit point, later areas pick a random direction 0..7; in ring areas the result
// depends on the wrestler's X: 4 near the middle, 3 on the negative side, 5 on the positive side.
s32 ai_direction_toward_area_exit(void) {
    const s32 area = nm::match_area();
    if (area >= 0x15) {
        if (static_cast<u32>(area - 0x15) < 4u) {
            const auto w = nm::view::wrestler(nm::ai_wrestler_now());
            const nm::Vec3f pt{static_cast<f32>(w.x()), 0.0f, static_cast<f32>(w.z())};
            const nm::Vec3f exit_pt = native::math_read_vec3(
                nm::addr::ai_ground_position_move_slots + static_cast<u32>(area * static_cast<s32>(nm::consts::RecordSize::kVec3f)));
            return native::math_angle_octant(native::math_angle_to_native(pt, exit_pt));
        }
        return native::math_random_0_to_999() % 8;
    }
    const f32 x = nm::view::wrestler(nm::ai_wrestler_now()).x();
    if (std::fabs(x) <= 180.0f) return 4;
    return (x < 0.0f) ? 3 : 5;
}

// func_80101EF0 (ai_directions_of_third_men)
// Writes into out[0..1] the octant directions from the AI to up to two other wrestlers sharing
// its area (excluding itself and its target); unused entries stay -1.
void ai_directions_of_third_men_native(s32 out[2]) {
    const s32 count = nm_slot_count();
    out[0] = -1;
    out[1] = -1;
    u32 w_addr = static_cast<u32>(static_cast<s32>(nm::first_wrestler()));
    s32 found = 0;
    for (s32 i = 0; i < count; ++i) {
        const auto w = nm::view::wrestler(w_addr);
        if (w.superstar() != nm::consts::Slots::kEmptySuperstar) {
            const auto self = nm::view::wrestler(nm::ai_wrestler_now());
            const s16 slot = w.slot();
            if (slot != self.slot() &&
                slot != nm::view::wrestler(nm::ai_target_now()).slot() &&
                (self.area_bits() & w.area_bits() & 0x7FFu) != 0u) {
                const s32 ang = native_angle_to(nm::addr::ai_own_x, w.addr() + nm::field::Wrestler::body_x);
                out[found] = static_cast<s32>(static_cast<s8>(native::math_angle_octant(ang)));
                ++found;
                if (found >= 2) break;
            }
        }
        w_addr += kWrestlerStride;
    }
}

void ai_directions_of_third_men(P<s32> out) {
    s32 dirs[2];
    ai_directions_of_third_men_native(dirs);
    wr_s32(out.a + 0u, dirs[0]);
    wr_s32(out.a + 4u, dirs[1]);
}

// func_80101E44 (ai_pick_free_direction)
// Picks a direction octant for the AI that is not occupied by a third wrestler, trying the
// three candidates listed for its current facing octant; falls back to a random even direction.
s32 ai_pick_free_direction(void) {
    const s32 facing = nm::view::wrestler(nm::ai_wrestler_now()).facing();
    const s32 oct = static_cast<s32>(static_cast<s8>(native::math_angle_octant(facing)));
    s32 dirs[2] = { -1, -1 };
    const s32 count = nm_slot_count();
    u32 w_addr = static_cast<u32>(static_cast<s32>(nm::first_wrestler()));
    s32 found = 0;
    for (s32 i = 0; i < count; ++i) {
        const auto w = nm::view::wrestler(w_addr);
        if (w.superstar() != nm::consts::Slots::kEmptySuperstar) {
            const auto self = nm::view::wrestler(nm::ai_wrestler_now());
            const s16 slot = w.slot();
            if (slot != self.slot() &&
                slot != nm::view::wrestler(nm::ai_target_now()).slot() &&
                (self.area_bits() & w.area_bits() & 0x7FFu) != 0u) {
                const s32 ang = native::math_angle_to(static_cast<s32>(nm::addr::ai_own_x), static_cast<s32>(w.addr() + nm::field::Wrestler::body_x));
                dirs[found] = static_cast<s32>(static_cast<s8>(native::math_angle_octant(ang)));
                ++found;
                if (found >= 2) break;
            }
        }
        w_addr += kWrestlerStride;
    }
    const s32 d0 = dirs[0];
    const s32 d1 = dirs[1];
    const u32 row = nm::addr::ai_free_direction_octant_rows + static_cast<u32>(oct * 3);
    for (u32 i = 0; i < 3u; ++i) {
        const s32 cand = static_cast<s32>(*P<s8>(row + i));
        if (cand != -1 && cand != d0 && cand != d1) {
            return cand;
        }
    }
    return (native::math_random_0_to_999() % 4) * 2;
}

// func_8010257C (ai_plan_30_while_whipped)
// Plan 30, run while being whipped: on a skill roll scaled by the mash rate, taps A or B
// (even odds). When the whip situation (3) ends, clears the plan, or after situation 2 in the
// ring picks plan 0x6B or 0x6C at random.
void ai_plan_30_while_whipped(void) {
    const f32 rate = native::ai_mash_rate(nm::ai_record_now());
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 thresh = static_cast<s32>(static_cast<f32>(ai.skill_chance()) * rate);
    if (call_chance_in_1000(thresh) != 0 && call_chance_in_1000(900) != 0) {
        const u16 btn = (call_chance_in_1000(500) != 0) ? 0x4000u : 0x8000u;
        nm::view::ai_record(nm::ai_record_now()).buttons_pressed() = btn;
    }
    const auto ai2 = nm::view::ai_record(nm::ai_record_now());
    const s32 sit = ai2.own_situation();
    if (sit != 3) {
        s32 plan = 0;
        if (sit == 2) {
            const u32 bit = static_cast<u32>(nm::view::wrestler(nm::ai_wrestler_now()).area_bits()) & nm::consts::WrestlerFlags::AreaBits::kBit0;
            if (bit != 0u) {
                plan = (call_chance_in_1000(500) != 0) ? 0x6B : 0x6C;
            }
        }
        call_ai_set_plan(plan);
    }
}

// func_801042F4 (ai_plan_42_timed_l_stance)
// Plan 42: waits out the frames left in the target's grab, then holds L (0x20) and stays
// in the plan until the wrestler leaves state 0x6B.
void ai_plan_42_timed_l_stance(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 step = ai.plan_step();
    if (step == 0) {
        const s32 frames = native::ai_frames_left_in_target_grab();
        const auto ai2 = nm::view::ai_record(nm::ai_record_now());
        ai2.step_counter() = frames;
        ai2.plan_step() = ai2.plan_step() + 1;
    } else if (step == 1) {
        const s32 next = ai.step_counter() - 1;
        ai.step_counter() = next;
        if (next <= 0) {
            ai.buttons_held() = 0x20u;
            const s32 ns = step + 1;
            ai.plan_step() = ns;
        }
    } else if (step == 2) {
        if (nm::view::wrestler(nm::ai_wrestler_now()).state() != 0x6B) {
            call_ai_set_plan(0);
        }
    } else {
    }
}

// func_80104428 (ai_plan_43_timed_grapple_back)
// Plan 43: waits out the frames left in the target's grab, then holds A (0x8000) and hands
// over to plan 1 at step 1.
void ai_plan_43_timed_grapple_back(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 step = ai.plan_step();
    if (step == 0) {
        const s32 frames = native::ai_frames_left_in_target_grab();
        const auto ai2 = nm::view::ai_record(nm::ai_record_now());
        ai2.step_counter() = frames;
        ai2.plan_step() = ai2.plan_step() + 1;
    } else if (step == 1) {
        const s32 next = ai.step_counter() - 1;
        ai.step_counter() = next;
        if (next <= 0) {
            ai.buttons_held() = 0x8000u;
            call_ai_set_plan(1);
            const auto ai2 = nm::view::ai_record(nm::ai_record_now());
            ai2.plan_step() = 1;
        }
    }
}

// func_801047C4 (ai_plan_46_guard_strike)
// Plan 46: holds R (0x10) while the AI is in situation 0xE and the target stays in the state
// it was in when the plan began, releasing 3 frames before the target's animation ends.
void ai_plan_46_guard_strike(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 step = ai.plan_step();
    if (step == 0) {
        ai.buttons_held() = 0x10u;
        const s32 ns = step + 1;
        ai.plan_step() = ns;
    } else if (step == 1) {
        if (ai.own_situation() == 0xE) {
            const auto target = nm::view::wrestler(nm::ai_target_now());
            const s32 tst = target.state();
            if (static_cast<s32>(ai.target_state_at_plan()) == tst) {
                const s32 limit = static_cast<s32>(target.anim_param()) - 3;
                if (limit >= static_cast<s32>(target.anim_frame())) {
                    ai.buttons_held() = 0x10u;
                } else {
                    call_ai_set_plan(0);
                }
                return;
            }
        }
        call_ai_set_plan(0);
    } else {
    }
}

// func_801057BC (ai_plan_55_wait_for_target)
// Plan 55: waits up to 0x96 frames. Ends early if the target reaches situation 0x10, the AI
// leaves situation 1, or the target's state changes.
void ai_plan_55_wait_for_target(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 step = ai.plan_step();
    if (step == 0) {
        ai.step_counter() = 0x96;
        const s32 ns = step + 1;
        ai.plan_step() = ns;
    } else if (step == 1) {
        if (ai.target_situation() == 0x10) {
            call_ai_set_plan(0);
            return;
        }
        const s32 own_sit = ai.own_situation();
        if (own_sit != 1) {
            call_ai_set_plan(0);
            return;
        }
        const s32 tst = nm::view::wrestler(nm::ai_target_now()).state();
        if (static_cast<s32>(ai.target_state_at_plan()) != tst) {
            call_ai_set_plan(0);
            return;
        }
        const s32 next = ai.step_counter() - 1;
        ai.step_counter() = next;
        if (next < 0) {
            call_ai_set_plan(0);
        }
    } else {
    }
}

// func_80105F14 (ai_pick_reversal_plan)
// On a roll of skill plus spirit estimate, picks a reversal plan for the target's situation:
// situation 8 gives plan 0x2F or 0x2E, situation 0xB gives 0x2A or 0x15. Returns 1 if a plan was set.
s32 ai_pick_reversal_plan(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 ch = ai.skill_chance() + static_cast<s32>(ai.own_spirit_estimate());
    if (call_chance_in_1000(ch) == 0) return 0;
    const s32 tsit = nm::view::ai_record(nm::ai_record_now()).target_situation();
    if (tsit == 8) {
        const s32 didx = static_cast<s32>(nm::ai_difficulty_index());
        const s32 plan = (call_chance_in_1000(static_cast<s32>(*P<s16>(nm::addr::ai_reversal_plan_chances + static_cast<u32>(didx * 2)))) != 0) ? 0x2F : 0x2E;
        call_ai_set_plan(plan);
        return 1;
    }
    if (tsit == 0xB) {
        const s32 midx = static_cast<s32>(nm::ai_mash_level());
        const s32 plan = (call_chance_in_1000(static_cast<s32>(*P<s16>(nm::addr::ai_reversal_plan_chances + static_cast<u32>(midx * 2)))) != 0) ? 0x2A : 0x15;
        call_ai_set_plan(plan);
        return 1;
    }
    return 0;
}

// func_801074E4 (ai_plan_70_answer_strike_counter)
// Plan 70: chooses A or B at random, then holds that button for as long as the AI is in
// situation 0x23; clears the plan when the situation ends.
void ai_plan_70_answer_strike_counter(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 step = ai.plan_step();
    if (step == 0) {
        const u16 btn = (call_chance_in_1000(500) != 0) ? 0x8000u : 0x4000u;
        const auto ai2 = nm::view::ai_record(nm::ai_record_now());
        ai2.built_buttons() = btn;
        const s32 ns = ai2.plan_step() + 1;
        ai2.plan_step() = ns;
    } else if (step == 1) {
        if (ai.own_situation() == 0x23) {
            const u16 built = ai.built_buttons();
            ai.buttons_held() = built;
        } else {
            call_ai_set_plan(0);
        }
    } else {
    }
}

// func_80108A34 (ai_rope_run_step_count)
// Estimates, in walk steps, how long a rope run involving the target will take (distance to the
// rope side, the rebound, and the AI's reach value) and returns it minus (out + a level value).
s32 ai_rope_run_step_count(s32 out) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 lv_6c = static_cast<s32>(*P<s16>(static_cast<u32>(ai.level_values()) + 0x6Cu));
    const s32 dir = native::sh_direction_to(static_cast<s32>(nm::addr::ai_own_x), static_cast<s32>(nm::addr::ai_target_x));
    const f32 dist = native::math_distance_to_rope_side(dir / 2, static_cast<s32>(nm::addr::ai_target_x));
    const f32 step_len = native::caa_walk_step_length(P<void>(rd_s32(nm::addr::ai_target_now)), 8);
    const f32 reach = rd_f32(static_cast<u32>(nm::view::ai_record(nm::ai_record_now()).level_values()) + 0x68u);
    const s32 steps_to_rope = static_cast<s32>((static_cast<f64>(dist) - 100.0) / static_cast<f64>(step_len));
    const s32 steps_p18 = steps_to_rope + 18;
    const f32 rem = static_cast<f32>(460.0 - static_cast<f64>(static_cast<f32>(static_cast<f64>(reach) + 30.0)));
    const s32 adjusted = static_cast<s32>(static_cast<f32>(steps_p18) + (rem / step_len));
    return adjusted - (out + lv_6c);
}

// func_80109008 (ai_plan_94_l_at_man_in_corner)
// Plan 94: holds L (0x20), waits for situation 0x15 to start and end, then switches to the
// follow-up plan (restarting at step 1 when that plan is 2).
void ai_plan_94_l_at_man_in_corner(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 step = ai.plan_step();
    if (step == 0) {
        ai.buttons_held() = 0x20u;
        const s32 ns = step + 1;
        ai.plan_step() = ns;
    } else if (step == 1) {
        if (ai.own_situation() != 0x15) {
            ai.follow_up_plan() = 0;
            call_ai_set_plan(0);
        } else {
            ai.plan_step() = 2;
        }
    } else if (step == 2) {
        if (ai.own_situation() != 0x15) {
            call_ai_set_plan(static_cast<s32>(ai.follow_up_plan()));
            const auto ai2 = nm::view::ai_record(nm::ai_record_now());
            const s32 fup = static_cast<s32>(ai2.follow_up_plan());
            if (fup == 2) {
                ai2.plan_step() = 1;
            }
        }
    } else {
    }
}

// func_8010A9F4 (ai_plan_111_112_grapple_press)
// Plans 111/112: while in situation 0xD and holding a rear grapple (grab flag 0x80), presses and
// holds C-down (plan 0x6F) or C-up; clears the plan in any other case.
void ai_plan_111_112_grapple_press(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    if (ai.own_situation() != 0xD) {
        call_ai_set_plan(0);
        return;
    }
    if ((nm::view::wrestler(nm::ai_wrestler_now()).grab_flags() & 0x80) != 0) {
        const u16 btn = (ai.plan() == 0x6F) ? 4u : 8u;
        ai.buttons_pressed() = btn;
        ai.buttons_held() = btn;
    } else {
        call_ai_set_plan(0);
    }
}

// func_8010C48C (ai_plan_131_guard_while_close)
// Plan 131: once the measured distance drops below a threshold, holds R (0x10) and stays in the
// plan until the wrestler leaves state 0x4C.
void ai_plan_131_guard_while_close(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 step = ai.plan_step();
    if (step == 0) {
        if (static_cast<f64>(ai.reading_90()) < nm::ref<f64>(nm::addr::move_slot_file_ids)) {
            ai.buttons_held() = 0x10u;
            const s32 ns = step + 1;
            ai.plan_step() = ns;
        }
    } else if (step == 1) {
        if (nm::view::wrestler(nm::ai_wrestler_now()).state() != 0x4C) {
            call_ai_set_plan(0);
        }
    }
}

// func_8010C51C (ai_plan_132_strike_from_cage_wall)
// Plan 132: presses B (0x4000), then waits for the wrestler to leave state 0xCC.
void ai_plan_132_strike_from_cage_wall(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 step = ai.plan_step();
    if (step == 0) {
        ai.buttons_held() = 0x4000u;
        const s32 ns = step + 1;
        ai.plan_step() = ns;
    } else if (step == 1) {
        if (nm::view::wrestler(nm::ai_wrestler_now()).state() != 0xCC) {
            call_ai_set_plan(0);
        }
    }
}

} // namespace native
