// native_rom_ai.cpp -- Clean native C++ AI/CPU decision engine, plan setters,
// situation choosers, move list builders, and weighted selectors (Batch 64: 45 functions).

// The CPU-controlled wrestler's decision layer. All functions act on the "current" AI record,
// wrestler and target selected by the nm::ai_*_now() accessors. Groups: plan setters (store a
// plan id and reset its step counters), situation choosers that pick the next plan, move-list
// builders, small condition tests, and a handful of trivial per-plan step functions.
#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "native_direct_call.h"

namespace {

constexpr u32 kAddrWrestlers = nm::addr::wrestler_records;                   // stride 0x358
constexpr u32 kWrestlerStride = nm::consts::RecordSize::kWrestler;

// Signed 32-bit guest read.
inline s32 rd_s32(u32 addr) { return nm::ref<s32>(addr); }
// Signed 32-bit guest write.
inline void wr_s32(u32 addr, s32 v) { nm::ref<s32>(addr) = v; }
// Reads a guest float in place.
inline f32 rd_f32(u32 addr) { return *P<f32>(addr); }

// Ground-plane (XZ) distance between two guest position vectors.
inline f32 native_distance_xz(u32 a, u32 b) {
    return native::math_distance_xz(static_cast<s32>(a), static_cast<s32>(b));
}

// Angle from position `a` toward position `b`.
inline s32 native_angle_to(u32 a, u32 b) {
    return native::math_angle_to(static_cast<s32>(a), static_cast<s32>(b));
}

// Rolls a `chance`-in-1000 probability; non-zero on success.
inline s32 call_chance_in_1000(s32 chance) {
    return native::core_chance_in_1000(chance);
}

// Shared plan setter: stores the plan, zeroes step and substep, snapshots the target's state,
// then clears the two low AI flag bits and sets `flag_bit` in their place.
inline void ai_set_plan_common(s32 plan, u8 flag_bit) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const auto target = nm::view::wrestler(nm::ai_target_now());
    ai.plan() = plan;
    ai.plan_step() = 0;
    ai.plan_substep() = 0;
    ai.target_state_at_plan() = static_cast<s16>(target.state());
    const u8 cleared = static_cast<u8>(ai.ai_flags() & 0xFCu);
    ai.ai_flags() = cleared;
    const auto ai_again = nm::view::ai_record(nm::ai_record_now());
    const u32 updated = static_cast<u32>(ai_again.ai_flags()) | static_cast<u32>(flag_bit);
    ai_again.ai_flags() = static_cast<u8>(updated);
}

} // namespace

namespace native {

// func_800FD684 (ai_constant_230)
// Returns the constant distance 230.0 used by callers as a range threshold.
f32 ai_constant_230(void) {
    return 230.0f;
}

// func_800FD68C (ai_empty_step)
// Plan step that intentionally does nothing.
void ai_empty_step(void) {}

// func_800FCEB4 (ai_set_plan)
// Starts `plan` for the current AI wrestler and sets AI flag bit 0.
void ai_set_plan(s32 plan) {
    ai_set_plan_common(plan, 1u);
}

// func_800FCEFC (ai_set_plan_2)
// Starts `plan` like ai_set_plan but sets AI flag bit 1 instead.
void ai_set_plan_2(s32 plan) {
    ai_set_plan_common(plan, 2u);
}

// func_800FCF44 (ai_set_plan_and_mark)
// Starts `plan` and also sets bit 0 of the wrestler's flags_88 word.
void ai_set_plan_and_mark(s32 plan) {
    ai_set_plan(plan);
    const auto wrestler = nm::view::wrestler(nm::ai_wrestler_now());
    wrestler.flags_88() = static_cast<u16>(wrestler.flags_88() | 1u);
}

// func_800FCF74 (ai_set_plan_if_new)
// Starts `plan` only if it differs from the plan already running (avoids restarting its steps).
void ai_set_plan_if_new(s32 plan) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    if (ai.plan() != plan) {
        ai_set_plan(plan);
    }
}

// func_800FD0F0 (ai_set_plan_with_follow_up)
// Starts `plan`, records `follow_up` as the plan to run afterwards, and clears both low AI
// flag bits without setting either.
void ai_set_plan_with_follow_up(s32 plan, s32 follow_up) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const auto target = nm::view::wrestler(nm::ai_target_now());
    ai.plan() = plan;
    ai.follow_up_plan() = static_cast<s16>(follow_up);
    ai.plan_step() = 0;
    ai.plan_substep() = 0;
    ai.target_state_at_plan() = static_cast<s16>(target.state());
    ai.ai_flags() = static_cast<u8>(ai.ai_flags() & 0xFCu);
}

// func_801023CC (ai_plan_27_choose_again)
// Plan 27 step: drop back to plan 0 so the chooser runs again.
void ai_plan_27_choose_again(void) { ai_set_plan(0); }

// func_801023E8 (ai_plan_28_choose_again)
// Plan 28 step: drop back to plan 0 so the chooser runs again.
void ai_plan_28_choose_again(void) { ai_set_plan(0); }

// func_80108FEC (ai_plan_93_choose_again)
// Plan 93 step: drop back to plan 0 so the chooser runs again.
void ai_plan_93_choose_again(void) { ai_set_plan(0); }

// func_8010D6F0 (ai_plan_137_choose_again)
// Plan 137 step: drop back to plan 0 so the chooser runs again.
void ai_plan_137_choose_again(void) { ai_set_plan(0); }

// func_8010DED4 (ai_unreferenced_plan_reset_a)
// Unreferenced step that resets to plan 0.
void ai_unreferenced_plan_reset_a(void) { ai_set_plan(0); }

// func_8010E250 (ai_unreferenced_plan_reset_b)
// Unreferenced step that resets to plan 0.
void ai_unreferenced_plan_reset_b(void) { ai_set_plan(0); }

// func_800F28E0 (ai_chance_by_target_stamina)
// Rolls a chance that scales with the estimated target stamina (clamped to 100..250, giving
// 400..1000 in 1000). Returns 1 on success.
s32 ai_chance_by_target_stamina(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    s32 stamina = static_cast<s32>(ai.target_stamina_estimate());
    if (stamina >= 0xFB) stamina = 0xFA;
    if (stamina < 0x64) stamina = 0x64;
    const f32 pct = static_cast<f32>(static_cast<f64>(static_cast<f32>(stamina) * 0.004f) * 100.0) * 10.0f;
    return (call_chance_in_1000(static_cast<s32>(pct)) != 0) ? 1 : 0;
}

// func_800F2B04 (ai_defend_against_armed_target)
// If the target is holding something, is in situation 2 and faces this wrestler (within
// 0xAA angle units), reacts: plan 0x5F on a skill roll, otherwise a pick from the
// armed-target defence table. Returns 1 if a plan was chosen.
s32 ai_defend_against_armed_target(void) {
    const auto target = nm::view::wrestler(nm::ai_target_now());
    if ((target.held_flags() & nm::consts::WrestlerFlags::Misc::kHeldFlagsBit01) == 0u) return 0;
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    if (ai.target_situation() != 2) return 0;

    const s32 ang = native_angle_to(nm::addr::ai_target_x, nm::addr::ai_own_x);
    const s32 diff = native::math_iabs(native::math_angle_difference(ang, target.facing()));
    if (diff >= 0xAA) return 0;

    if (call_chance_in_1000(ai.skill_chance()) != 0) {
        ai_set_plan(0x5F);
        return 1;
    }
    native::ai_pick_plan_from_table(static_cast<s32>(nm::addr::ai_armed_target_defence_plan_table));
    return 1;
}

// func_800F49C8 (ai_choose_elsewhere)
// Top-level chooser used when no closer-range rule applies. Tries, in order: helping a
// partner, joining a two-man move, heading for the corner while in state 0x81, returning to
// the ring, switching target, defending against an armed or special-ready target, backing
// away outside, and finally the generic choice by target situation.
void ai_choose_elsewhere(void) {
    if (native::glc_ai_marked_man_check() != 0 && native::gwm_ai_choose_help_for_partner() != 0) {
        return;
    }
    if ((static_cast<u32>(nm::match_flags()) & nm::consts::MatchFlags::kFreeForAll) != 0u &&
        native::gam_ai_choose_at_target_in_two_man_move() != 0) {
        return;
    }
    // State 0x81: if still far from the own-quadrant corner, hold the stick toward it.
    if (nm::view::wrestler(nm::ai_wrestler_now()).state() == 0x81) {
        const auto ai = nm::view::ai_record(nm::ai_record_now());
        const s32 quad = static_cast<s32>(ai.own_quadrant());
        if (static_cast<f64>(ai.corner_distance_at(quad)) > 130.0) {
            const s32 dir = native::sh_direction_to(static_cast<s32>(nm::addr::ai_own_x), static_cast<s32>(nm::addr::corner_points + static_cast<u32>(quad * static_cast<s32>(nm::consts::RecordSize::kVec3f))));
            nm::view::ai_record(nm::ai_record_now()).buttons_held() = *P<u16>(nm::addr::direction_stick_bits + static_cast<u32>(dir * 2));
        }
        return;
    }
    if (native::ringstage_ai_back_to_ring() != 0) return;
    if (native::gwm_ai_try_switch_target() != 0) return;
    if (native::gcf_ai_try_switch_target_in_tag_match() != 0) return;
    if (ai_defend_against_armed_target() != 0) return;
    if ((nm::view::wrestler(nm::ai_target_now()).meter_flags() & nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04) != 0u &&
        native::sls_ai_react_to_target_special() != 0) {
        return;
    }
    if (native::gam_ai_choose_away_from_target_outside() != 0) return;
    native::gwm_ai_choose_by_target_situation();
}

// func_800F4B30 (ai_try_special_choosers)
// Runs just the target-switch, partner-help and two-man-move choosers; returns 1 if any fired.
s32 ai_try_special_choosers(void) {
    if (native::gwm_ai_try_switch_target() != 0) return 1;
    if (native::gcf_ai_try_switch_target_in_tag_match() != 0) return 1;
    if (native::glc_ai_marked_man_check() != 0 && native::gwm_ai_choose_help_for_partner() != 0) {
        return 1;
    }
    if ((static_cast<u32>(nm::match_flags()) & nm::consts::MatchFlags::kFreeForAll) != 0u &&
        native::gam_ai_choose_at_target_in_two_man_move() != 0) {
        return 1;
    }
    return 0;
}

// func_800F64AC (ai_option_byte_is_2)
// Looks up the AI option byte for the target's posture (lying or standing) and stamina band
// (>= 100 or below) and returns 1 when that option equals 2.
s32 ai_option_byte_is_2(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 target_sit = ai.target_situation();
    const s32 target_stam = static_cast<s32>(ai.target_stamina_estimate());
    s8 opt;
    if (target_sit == 0xF) {
        opt = (target_stam >= 100) ? nm::ai_remembered_attack_kind() : nm::ai_kind_chance_lying();
    } else {
        opt = (target_stam >= 100) ? nm::ai_kind_chance_standing_strong() : nm::ai_kind_chance_standing();
    }
    return (opt == 2) ? 1 : 0;
}

// func_800F7508 (ai_use_special_or_pick)
// With meter flag 2 set, starts plan 0x32; otherwise on a skill roll picks from the far or
// near plan table depending on whether the range estimate exceeds 160.
void ai_use_special_or_pick(void) {
    if ((nm::view::wrestler(nm::ai_wrestler_now()).meter_flags() & 2u) != 0u) {
        ai_set_plan(0x32);
        return;
    }
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const bool far = static_cast<f64>(ai.estimate_of_68()) > 160.0;
    if (call_chance_in_1000(ai.skill_chance()) != 0) {
        native::ai_pick_plan_from_table(static_cast<s32>(
            far ? nm::addr::ai_special_or_pick_plan_table : nm::addr::ai_special_or_pick_near_plan_table));
    }
}

// func_800F7AAC (ai_try_corner_plan)
// Tries a corner-based plan. Plan 0x43 (50% roll) when the AI's place bit 0 is set, the rule
// bit 0x400 is off and the moveset has move bit 0x400000; else plan 0x42 when the target is
// close to its corner and the moveset has the matching in-ring or outside corner move.
s32 ai_try_corner_plan(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const auto wrestler = nm::view::wrestler(nm::ai_wrestler_now());
    const auto mi = nm::view::match_info(wrestler.match_info());
    if ((ai.place_bits() & 1u) != 0u &&
        (static_cast<u32>(nm::match_rules()) & nm::consts::MatchRules::kBit400) == 0u &&
        (mi.move_bits() & 0x400000) != 0 &&
        call_chance_in_1000(500) != 0) {
        ai_set_plan(0x43);
        return 1;
    }

    // Target near its corner: check distance against the level threshold plus 50.
    const auto ai2 = nm::view::ai_record(nm::ai_record_now());
    const s32 corner = static_cast<s32>(ai2.target_corner());
    const f32 dist = native_distance_xz(nm::addr::ai_target_x, nm::addr::corner_points + static_cast<u32>(corner * static_cast<s32>(nm::consts::RecordSize::kVec3f)));
    const u32 level_vals = static_cast<u32>(nm::view::ai_record(nm::ai_record_now()).level_values());
    if (static_cast<f64>(dist) < static_cast<f64>(rd_f32(level_vals + 0x58u)) + 50.0) {
        const u16 target_area = nm::view::wrestler(nm::ai_target_now()).area_bits();
        const s32 move_bits = nm::view::match_info(nm::view::wrestler(nm::ai_wrestler_now()).match_info()).move_bits();
        if (((target_area & nm::consts::WrestlerFlags::AreaBits::kBit0) != 0u && (move_bits & 0x100000) != 0) ||
            ((target_area & nm::consts::WrestlerFlags::AreaBits::kBit2) != 0u && (move_bits & 0x200000) != 0)) {
            ai_set_plan(0x42);
            return 1;
        }
    }
    return 0;
}

// func_800F9C6C (ai_plan_19_unless_target_taken)
// Starts plan 0x13 unless another wrestler is already attacking the target. Returns 1 if set.
s32 ai_plan_19_unless_target_taken(void) {
    if (native::sls_ai_target_under_attack_by_other() == 0) {
        ai_set_plan(0x13);
        return 1;
    }
    return 0;
}

// func_800FAB0C (ai_try_corner_plan_on_down_target)
// When positioned (place bits 0 or 3) over a target that has been down for more than 30
// frames, starts plan 0x43 if the moveset has a normal or (special-ready) special dive.
s32 ai_try_corner_plan_on_down_target(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    if ((ai.place_bits() & 9u) == 0u) return 0;
    if (ai.target_situation() != 0x10 || ai.target_down_time() < 0x1F) return 0;

    const auto wrestler = nm::view::wrestler(nm::ai_wrestler_now());
    const auto mi = nm::view::match_info(wrestler.match_info());
    const bool special_dive = (wrestler.meter_flags() & nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04) != 0u && (mi.special_move_bits() & 0x800u) != 0u;
    const bool normal_dive = (mi.move_bits() & 0x20000) != 0;
    if (special_dive || normal_dive) {
        ai_set_plan(0x43);
        return 1;
    }
    return 0;
}

// func_800FAFDC (ai_split_move_list)
// Splits `count` 4-byte move entries by flag bit 0 of byte 2: flagged move ids go to
// `usable_out`, the rest to `rest_out`. Returns the number written to `usable_out`.
s32 ai_split_move_list_native(s32 count, s32* usable_out, s32* rest_out, P<void> list) {
    u32 list_addr = list.a;
    s32 usable_count = 0;
    s32 rest_count = 0;
    for (s32 i = 0; i < count; ++i) {
        const s32 move_id = static_cast<s32>(*P<s16>(list_addr));
        if ((nm::view::Bytes4View(list_addr).b2() & 1u) != 0u) {
            usable_out[usable_count++] = move_id;
        } else {
            rest_out[rest_count++] = move_id;
        }
        list_addr += 4u;
    }
    return usable_count;
}

s32 ai_split_move_list(s32 count, P<s32> usable_out, P<s32> rest_out, P<void> list) {
    u32 usable_addr = usable_out.a;
    u32 rest_addr = rest_out.a;
    u32 list_addr = list.a;
    s32 usable_count = 0;
    for (s32 i = 0; i < count; ++i) {
        const s32 move_id = static_cast<s32>(*P<s16>(list_addr));
        if ((nm::view::Bytes4View(list_addr).b2() & 1u) != 0u) {
            wr_s32(usable_addr, move_id);
            usable_addr += 4u;
            ++usable_count;
        } else {
            wr_s32(rest_addr, move_id);
            rest_addr += 4u;
        }
        list_addr += 4u;
    }
    return usable_count;
}

// func_800FB038 (ai_build_move_lists)
// Rebuilds the six per-slot move lists (a-f) from the wrestler's moveset and stores each
// list's length in the slot's count record.
void ai_build_move_lists(s32 slot) {
    const u32 counts_base = nm::addr::ai_move_list_counts + static_cast<u32>(slot * 0xC);
    const u32 off_10 = static_cast<u32>(slot * 0x10);
    nm::view::VertexView(counts_base).x() = static_cast<s16>(native::sls_ai_collect_move_list(slot, 0xC, static_cast<s32>(nm::addr::ai_move_list_a + static_cast<u32>(slot * 0x30)), static_cast<s32>(nm::addr::ai_move_list_a_sources)));
    nm::view::VertexView(counts_base).y() = static_cast<s16>(native::sls_ai_collect_move_list(slot, 8, static_cast<s32>(nm::addr::ai_move_list_b + static_cast<u32>(slot << 5)), static_cast<s32>(nm::addr::ai_move_list_b_sources)));
    nm::view::VertexView(counts_base).z() = static_cast<s16>(native::sls_ai_collect_move_list(slot, 4, static_cast<s32>(nm::addr::ai_move_list_c + off_10), static_cast<s32>(nm::addr::ai_move_list_c_sources)));
    nm::view::VertexView(counts_base).flag() = static_cast<s16>(native::sls_ai_collect_move_list(slot, 3, static_cast<s32>(nm::addr::ai_move_list_d + static_cast<u32>(slot * 0xC)), static_cast<s32>(nm::addr::ai_move_list_d_sources)));
    nm::view::VertexView(counts_base).s() = static_cast<s16>(native::sls_ai_collect_move_list(slot, 4, static_cast<s32>(nm::addr::ai_move_list_e + off_10), static_cast<s32>(nm::addr::ai_move_list_e_sources)));
    nm::view::VertexView(counts_base).t() = static_cast<s16>(native::sls_ai_collect_move_list(slot, 4, static_cast<s32>(nm::addr::ai_move_list_f + off_10), static_cast<s32>(nm::addr::ai_move_list_f_sources)));
}

// func_800FB2A4 (ai_check_move_kind_in_moveset)
// Clears the slot's preferred move kind if the wrestler's moveset lacks the normal or
// special move bits that the matching table row requires.
void ai_check_move_kind_in_moveset(s32 slot) {
    const u32 slot_kind_addr = nm::addr::ai_slot_move_kind + static_cast<u32>(slot * 4);
    const s32 wanted_kind = rd_s32(slot_kind_addr);
    for (s32 i = 0; i < 0xF; ++i) {
        const u32 row = nm::addr::ai_move_kind_moveset_rows + static_cast<u32>(i * 0xC);
        if (rd_s32(row) == wanted_kind) {
            const auto mi = nm::view::match_info(nm::view::wrestler(kAddrWrestlers + static_cast<u32>(slot) * kWrestlerStride).match_info());
            const s32 mask = rd_s32(row + 4u);
            const s32 bits = (rd_s32(row + 8u) == 1)
                ? (static_cast<s32>(mi.special_move_bits()) & mask)
                : (mi.move_bits() & mask);
            if (bits == 0) {
                wr_s32(slot_kind_addr, 0);
            }
            return;
        }
    }
}

// func_800FBEB4 (ai_off_own_corner)
// Tag-corner test: returns 1 if this wrestler (when not free to act as the non-legal man) is
// standing in a zone pair but its quadrant is not its own team's corner quadrant.
s32 ai_off_own_corner(void) {
    const auto wrestler = nm::view::wrestler(nm::ai_wrestler_now());
    if (native::pmc_non_legal_man_free_to_act(static_cast<s32>(wrestler.slot())) != 0) {
        return 0;
    }
    const auto w = nm::view::wrestler(nm::ai_wrestler_now());
    const s32 zone = w.zone_index();
    const u16 slot = static_cast<u16>(w.slot());
    if (zone >= 0 && zone < 2) {
        if ((slot & 2u) != 0u) {
            return (nm::view::ai_record(nm::ai_record_now()).own_quadrant() != 0) ? 1 : 0;
        }
        return 0;
    }
    if (zone >= 2 && zone < 4) {
        if ((slot & 2u) == 0u) {
            return (nm::view::ai_record(nm::ai_record_now()).own_quadrant() != 2) ? 1 : 0;
        }
        return 0;
    }
    return 0;
}

namespace {
// Chooser body shared by the three variants below. With the special ready (meter flag 4)
// starts `far_plan` beyond range 130 or plan 2 up close; otherwise falls through the
// armed-target defence, the reaction to a special-ready target, and the generic chooser.
inline void ai_choose_with_special_ready_impl(s32 far_plan) {
    if ((nm::view::wrestler(nm::ai_wrestler_now()).meter_flags() & nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04) != 0u) {
        const bool far = static_cast<f64>(nm::view::ai_record(nm::ai_record_now()).estimate_of_68()) > 130.0;
        native::ai_set_plan(far ? far_plan : 2);
        return;
    }
    if (native::ai_defend_against_armed_target() != 0) return;
    if ((nm::view::wrestler(nm::ai_target_now()).meter_flags() & nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04) != 0u &&
        native::sls_ai_react_to_target_special() != 0) {
        return;
    }
    native::gwm_ai_choose_by_target_situation();
}
} // namespace

// func_800FC5F4 (ai_choose_with_special_ready_a)
// Special-ready chooser using plan 0x30 at long range.
void ai_choose_with_special_ready_a(void) {
    ai_choose_with_special_ready_impl(0x30);
}

// func_800FC6A8 (ai_choose_with_special_ready_b)
// Special-ready chooser using plan 0x3A at long range.
void ai_choose_with_special_ready_b(void) {
    ai_choose_with_special_ready_impl(0x3A);
}

// func_800FC75C (ai_choose_with_special_ready_c)
// Special-ready chooser using plan 0x3A at long range (second table slot, same behaviour).
void ai_choose_with_special_ready_c(void) {
    ai_choose_with_special_ready_impl(0x3A);
}

// func_800FCA9C (ai_someone_on_ladder_in_ring)
// Returns 1 if any active wrestler has both the ladder bit (8) and the in-ring bit (1) set.
// The wrestler count comes in through guest register r28.
s32 ai_someone_on_ladder_in_ring(void) {
    const s32 count = nm_slot_count();
    s32 mask = 0;
    for (s32 i = 0; i < count; ++i) {
        const auto w = nm::view::wrestler(kAddrWrestlers + static_cast<u32>(i) * kWrestlerStride);
        if (w.slot() >= 0) {
            const u16 area = w.area_bits();
            if ((area & 8u) != 0u && (area & nm::consts::WrestlerFlags::AreaBits::kBit0) != 0u) {
                mask |= 1 << (i & 31);
            }
        }
    }
    return (mask != 0) ? 1 : 0;
}

// func_800FCAFC (ai_object_within_reach)
// Asks for the object nearest to this wrestler; returns 1 if one is within 100 units and
// is not of kind 6.
s32 ai_object_within_reach(void) {
    nm::ObjectDistanceEntry list[8]{};
    const auto w = nm::view::wrestler(nm::ai_wrestler_now());
    native::rom_list_objects_by_distance_native(static_cast<s32>(w.addr() + nm::field::Wrestler::x), list);
    const s32 obj_kind = list[0].index;
    if (obj_kind != -1 && static_cast<f64>(list[0].distance) < 100.0) {
        return (obj_kind != 6) ? 1 : 0;
    }
    return 0;
}

// func_800FCB5C (ai_self_in_with_two_out)
// Returns 1 if this wrestler's match flag bit 0 is clear while exactly two wrestlers have it
// set (count taken from guest register r28).
s32 ai_self_in_with_two_out(void) {
    const s32 count = nm_slot_count();
    u32 w_addr = static_cast<u32>(static_cast<s32>(nm::first_wrestler()));
    s32 men_out = 0;
    for (s32 i = 0; i < count; ++i) {
        men_out += static_cast<s32>(nm::view::wrestler(w_addr).match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated);
        w_addr += kWrestlerStride;
    }
    const bool self_in = (nm::view::wrestler(nm::ai_wrestler_now()).match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) == 0u;
    return (self_in && men_out >= 2) ? 1 : 0;
}

// func_800FD6DC (ai_noisy_estimate)
// Returns `value` blurred by a random error. The error band shrinks with the AI's skill
// chance and is capped at value * spread; the result is centred on `value` and never negative.
f32 ai_noisy_estimate(f32 value, f32 spread) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    f32 band = value * static_cast<f32>(1.0 - static_cast<f64>(ai.skill_chance()) * 0.001);
    const f32 cap = value * spread;
    if (cap < band) band = cap;
    const s32 r = native::math_random_0_to_999();
    const f64 b64 = static_cast<f64>(band);
    f32 result = static_cast<f32>((static_cast<f64>(value) + b64 * 0.001 * static_cast<f64>(r)) - b64 * 0.5);
    if (static_cast<f64>(result) < 0.0) result = 0.0f;
    return result;
}

// func_800FD7C0 (ai_pick_from_weighted_table)
// Rolls 0..999 and walks a table of {threshold, value} pairs, returning the value of the
// first row whose threshold covers the roll (0 if the -1 terminator is reached).
u32 ai_pick_from_weighted_table(P<s32> table) {
    const s32 roll = native::math_random_0_to_999();
    u32 at = table.a;
    for (;;) {
        const s32 threshold = rd_s32(at);
        if (threshold == -1) return 0u;
        if (threshold >= roll) {
            return static_cast<u32>(nm::view::AiPlanEntryView(at).w4());
        }
        at += 8u;
    }
}

// func_80102360 (ai_double_team_odds)
// Scores a double-team idea: a base by `kind` (100/200/300) plus half the own spirit, minus
// a quarter of the target's spirit and the target's stamina estimate, all halved.
s32 ai_double_team_odds(s32 kind) {
    s32 base = 100;
    if (kind == 1) base = 200;
    if (kind == 2) base = 300;
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 target_spirit = static_cast<s32>(ai.target_spirit_estimate());
    const s32 own_spirit = static_cast<s32>(ai.own_spirit_estimate());
    const s32 target_stamina = static_cast<s32>(ai.target_stamina_estimate());
    const s32 odds_times_2 = ((own_spirit / 2) + base) - ((target_spirit / 4) + target_stamina);
    return odds_times_2 / 2;
}

// func_801022F0 (ai_double_team_roll)
// Returns 1 on a 15% roll when the kind-1 odds exceed 0x50 and neither this wrestler nor the
// target has a special ready.
s32 ai_double_team_roll(void) {
    if (ai_double_team_odds(1) <= 0x50) return 0;
    if ((nm::view::wrestler(nm::ai_wrestler_now()).meter_flags() & nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04) != 0u) return 0;
    if ((nm::view::wrestler(nm::ai_target_now()).meter_flags() & nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04) != 0u) return 0;
    return (call_chance_in_1000(150) != 0) ? 1 : 0;
}

// func_80102BDC (ai_partner_in_ring_near)
// In a tag match (flag 0x2000), returns 1 if the partner is in the ring within 100 units.
s32 ai_partner_in_ring_near(void) {
    if ((static_cast<u32>(nm::match_flags()) & nm::consts::MatchFlags::kTeamLow) == 0u) return 0;
    const auto partner = nm::view::wrestler(nm::ai_partner_now());
    if ((partner.area_bits() & nm::consts::WrestlerFlags::AreaBits::kBit0) == 0u) return 0;
    const auto self = nm::view::wrestler(nm::ai_wrestler_now());
    const f32 dist = native_distance_xz(self.addr() + nm::field::Wrestler::body_x, partner.addr() + nm::field::Wrestler::body_x);
    return (static_cast<f64>(dist) < 100.0) ? 1 : 0;
}

// func_80103A5C (ai_plan_38_quick_taunt)
// Plan 38: flicks a taunt direction when no meter flag is set and the personality allows,
// then returns to plan 0.
void ai_plan_38_quick_taunt(void) {
    const auto wrestler = nm::view::wrestler(nm::ai_wrestler_now());
    if ((wrestler.meter_flags() & 6u) == 0u && nm::ai_personality_2() != 2) {
        native::rom_ai_pick_taunt_stick_direction();
    }
    ai_set_plan(0);
}

// func_801043B4 (ai_frames_left_in_target_grab)
// If the target is in state 0x50 and a skill roll succeeds, returns how many frames remain
// before its timing window opens (0 otherwise).
s32 ai_frames_left_in_target_grab(void) {
    if (nm::view::wrestler(nm::ai_target_now()).state() != 0x50) return 0;
    if (call_chance_in_1000(nm::view::ai_record(nm::ai_record_now()).skill_chance()) == 0) return 0;
    const auto target = nm::view::wrestler(nm::ai_target_now());
    const s32 left = (static_cast<s32>(target.window_start_frame()) - static_cast<s32>(target.anim_frame())) - 1;
    return (left > 0) ? left : 0;
}

// func_801050D0 (ai_plan_52_lift_lying_target)
// Plan 52: step 0 presses button 2 (pick up the lying target); step 1 waits and returns to
// plan 0 once this wrestler leaves situation 0x35.
void ai_plan_52_lift_lying_target(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 step = ai.plan_step();
    if (step == 0) {
        ai.buttons_held() = 2u;
        const s32 next = step + 1;
        ai.plan_step() = next;
    } else if (step == 1) {
        if (ai.own_situation() != 0x35) {
            ai_set_plan(0);
        }
    } else {
    }
}

// func_80107584 (ai_mash_rate)
// Button-mash rate for escapes: 0.55/0.65/0.75 by falling own-stamina band, adjusted by
// -0.08..+0.08 according to the own spirit estimate.
f32 ai_mash_rate(P<void> ai_ptr) {
    const auto ai = nm::view::ai_record(ai_ptr);
    const s32 stam = static_cast<s32>(ai.own_stamina_estimate());
    f32 rate;
    if (stam >= 0x81) rate = 0.55f;
    else if (stam >= 0x41) rate = 0.65f;
    else rate = 0.75f;
    const s32 spirit = static_cast<s32>(nm::view::ai_record(nm::ai_record_now()).own_spirit_estimate());
    return static_cast<f32>(static_cast<f64>(rate) + static_cast<f64>(((spirit * 16) / 100) - 8) * 0.01);
}

// func_8010761C (ai_plan_71_walk_down_until_z)
// Plan 71: holds stick-down until own Z drops below the stored threshold, then ends the plan.
void ai_plan_71_walk_down_until_z(void) {
    if (static_cast<f64>(rd_f32(nm::addr::ai_own_z)) < nm::ref<f64>(nm::addr::name_entry_text_cursor)) {
        ai_set_plan(0);
    }
    nm::view::ai_record(nm::ai_record_now()).buttons_held() = 0x400u;
}

// func_8010A94C (ai_target_at_enemy_tag_corner)
// In a tag match without rule bit 0x40, returns 1 when the target is at the opposing team's
// corner and both the partner and the other man are on the apron.
s32 ai_target_at_enemy_tag_corner(void) {
    if ((static_cast<u32>(nm::match_flags()) & nm::consts::MatchFlags::kTeamLow) == 0u) return 0;
    if ((nm::match_rules() & 0x40) != 0) return 0;
    const u16 target_slot = static_cast<u16>(nm::view::wrestler(nm::ai_target_now()).slot());
    const s16 target_corner = nm::view::ai_record(nm::ai_record_now()).target_corner();
    const s16 expected = ((target_slot & 2u) != 0u) ? 0 : 2;
    if (target_corner != expected) return 0;
    const u16 p_area = nm::view::wrestler(nm::ai_partner_now()).area_bits();
    const u16 o_area = nm::view::wrestler(nm::ai_other_man()).area_bits();
    return ((p_area & o_area & 2u) != 0u) ? 1 : 0;
}

// func_8010B8B0 (ai_plan_119_steer_run)
// Plan 119: while in situation 2 presses all four stick directions (0xF00); ends the plan
// once the situation is neither 2 nor 4.
void ai_plan_119_steer_run(void) {
    const auto ai = nm::view::ai_record(nm::ai_record_now());
    const s32 own_sit = ai.own_situation();
    if (own_sit == 2) {
        ai.buttons_pressed() = 0xF00u;
    } else {
        if (own_sit != 4) {
            ai_set_plan(0);
        }
    }
}

// func_8010C434 (ai_plan_130_c_up_with_down)
// Plan 130: in state 1 presses C-Up while holding stick-down; ends the plan in any state
// other than 1 or 0x6F.
void ai_plan_130_c_up_with_down(void) {
    const s32 state = nm::view::wrestler(nm::ai_wrestler_now()).state();
    if (state == static_cast<s32>(nm::consts::WrestlerStateId::kIdle)) {
        const auto ai = nm::view::ai_record(nm::ai_record_now());
        ai.buttons_pressed() = 8u;
        ai.buttons_held() = 0x400u;
    } else {
        if (state != 0x6F) {
            ai_set_plan(0);
        }
    }
}

} // namespace native
