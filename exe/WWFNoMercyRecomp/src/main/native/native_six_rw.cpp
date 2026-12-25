// native_six_rw.cpp -- native C++ implementations of all 28 six-man engine stubs, forwarders,
// and rewrites (Layer 4 Batch 50):
//   - 17 six-man entry forwarders (func_* -> rw_*)
//   - 9 six-man register/overlay stubs (rw_dlbase_s2, rw_namebuf_s1, rw_prop_append, rw_wrap_s1_v0,
//     rw_cam_view_a1, rw_cam_view_s5, rw_colrec_fill_s, rw_contacts_s0, rw_run_overlay)
//   - rw_80119C28 (winner-to-show selection for up to 32 slots)
//   - rw_80117438 (match result decision for up to 32 slots; 0-diff over 200,000 fuzz tests)

#include <cstdint>
#include "lifted_overrides.h"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_globals.h"
#include "nm_views.h"

namespace {

// Evaluates the six-man match outcome across up to 32 wrestler slots for KO, count-out, time-limit, and falls rules.
// Classifies active slots into winning/losing sides, resolves health/hit tie-breakers, and triggers crowd_match_end.
static s32 rw_80117438_body(s32 arg0, s32 arg1) {
    s32 slot_falls_buf[33]{};
    s32 draw_slots[33];
    s32 side_b_slots[33];
    s32 side_a_slots[33];
    for (s32 i = 0; i < 33; ++i) {
        draw_slots[i] = -1;
        side_b_slots[i] = -1;
        side_a_slots[i] = -1;
    }
    s32 best_leader_hits = 0;
    s32 finish_reason = 0;
    s32 slot_falls_base = 0;
    s32 falls_rule_flag = 0;
    s32 force_decision = 0;
    s32 side_b_write_idx = 0;
    s32 min_health = 0;
    s32 ffa_flag = 0;
    s32 team_mask_base = 0;
    u32 side_b_hits_hi = 0;
    s32 side_b_health = 0;
    s32 side_b_falls = 0;
    s32 slot_health;
    s32 init_min_health;
    s32 next_max_health;
    s32 max_health;
    s32 side_a_health;
    s32 side_a_write_idx;
    s32 cur_best_hits;
    s32 tl_falls_rule;
    s32 cur_b_idx;
    s32 first_side_a;
    s32 swap_slot;
    s32 runner_up_slot;
    s32 slot_count;
    s32 is_singles;
    s32 is_team_match;
    s32 slot_falls;
    s32 sort_cand_falls;
    s32 ko_match_flags;
    s32 match_flags;
    s32 tl_match_flags;
    s32 cmp_b_health;
    s32 active_b_idx;
    s32 next_max_slot;
    s32 side_b_count;
    s32 next_min_slot;
    s32 max_health_slot;
    s32 side_a_count;
    s32 cmp_b_falls;
    s32 side_a_falls;
    s32 sort_best_falls;
    s32 slot_idx;
    s32 result;
    s32 ctrl_scan_idx;
    s32 min_health_slot;
    s32 ko_scan_idx;
    s32 active_scan_idx;
    P<u16> hit_stat_ptr;
    s32 slot_area_bits;
    u32 new_a_hits_lo;
    u32 slot_hits;
    u32 new_b_hits_lo;
    u32 side_a_hits_lo;
    u32 side_b_hits_lo;
    u32 side_a_hits_hi;
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);

    slot_count = nm_slot_count();
    force_decision = arg1;
    match_flags = nm::match_flags();
    max_health = wrestlers[0].stamina();
    init_min_health = wrestlers[1].stamina();
    min_health = (s32) init_min_health;
    if (arg0 == static_cast<s32>(nm::consts::MatchResultBits::kDecisionRequest800000)) {
        bool collect_active_slots = (slot_count == 0);
        if (slot_count > 0) {
            collect_active_slots = true;
            ctrl_scan_idx = 0;
            do {
                const nm::view::WrestlerView wrestler = wrestlers[ctrl_scan_idx];
                if ((wrestler.superstar() != nm::consts::Slots::kEmptySuperstar) &&
                    !(wrestler.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kBit04) &&
                    (wrestler.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay) &&
                    !(wrestler.match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kBit200)) {
                    collect_active_slots = (ctrl_scan_idx == slot_count);
                    break;
                }
                ctrl_scan_idx += 1;
            } while (slot_count != ctrl_scan_idx);
        }
        if (!collect_active_slots) {
            if (static_cast<u32>(match_flags) & nm::consts::MatchFlags::kSingles) {
                side_b_slots[0] = 1;
                side_a_slots[0] = 0;
                if (!(wrestlers[0].match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kBit200)) {
                    native::crowd_match_end_native(side_a_slots, side_b_slots, 0x810400, 0);
                } else {
                    native::crowd_match_end_native(side_b_slots, side_a_slots, 0x810400, 0);
                }
            }
            result = 1;
            if ((static_cast<u32>(nm::match_flags()) & nm::consts::MatchFlags::kFreeForAllOrTeamHigh) && (slot_count > 0)) {
                ko_scan_idx = 0;
                for (;;) {
                    const nm::view::WrestlerView wrestler = wrestlers[ko_scan_idx];
                    if ((wrestler.superstar() != nm::consts::Slots::kEmptySuperstar) &&
                        (wrestler.match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kBit200)) {
                        side_b_slots[0] = ko_scan_idx;
                        side_a_slots[0] = wrestler.target_slot();
                        native::crowd_match_end_native(side_a_slots, side_b_slots, 0x810400, 0);
                        result = 1;
                    } else {
                        ko_scan_idx += 1;
                        if (slot_count != ko_scan_idx) {
                            continue;
                        }
                    }
                    break;
                }
            }
        } else {
            if (slot_count > 0) {
                active_scan_idx = 0;
                active_b_idx = 0;
                do {
                    const nm::view::WrestlerView wrestler = wrestlers[active_scan_idx];
                    if (wrestler.superstar() != nm::consts::Slots::kEmptySuperstar) {
                        if (!(wrestler.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kBit04)) {
                            if (wrestler.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay) {
                                side_b_slots[active_b_idx] = active_scan_idx;
                                active_b_idx += 1;
                            }
                        } else {
                            side_a_slots[0] = active_scan_idx;
                        }
                    }
                    active_scan_idx += 1;
                } while (slot_count != active_scan_idx);
            }
            native::crowd_match_end_native(side_a_slots, side_b_slots, 0x810400, 0);
            result = 1;
        }
    } else {
        finish_reason = arg0;
        if (slot_count > 0) {
            falls_rule_flag = static_cast<s32>(static_cast<u32>(nm::match_rules()) & nm::consts::MatchRules::kFallsRule);
            ffa_flag = static_cast<s32>(static_cast<u32>(match_flags) & nm::consts::MatchFlags::kFreeForAll);
            is_singles = static_cast<s32>(static_cast<u32>(match_flags) & nm::consts::MatchFlags::kSingles);
            side_a_write_idx = 0;
            is_team_match = static_cast<s32>(static_cast<u32>(match_flags) & nm::consts::MatchFlags::kTeamMask);
            hit_stat_ptr = nm::ptr<u16>(nm::addr::rw_hit_stat_matrices);
            team_mask_base = nm::addr::six_rw_team_mask_base;
            slot_falls_base = nm::addr::slot_falls;
            slot_idx = 0;
            side_a_count = 0;
            best_leader_hits = 0;
            min_health_slot = 1;
            max_health_slot = 0;
            side_b_falls = 0;
            side_a_falls = 0;
            side_b_hits_hi = 0;
            side_b_hits_lo = 0;
            side_a_hits_hi = 0;
            side_a_hits_lo = 0;
            side_b_health = 0;
            side_a_health = 0;
            side_b_write_idx = 0;
            side_b_count = 0;
            do {
                const nm::view::WrestlerView wrestler = wrestlers[slot_idx];
                if ((wrestler.superstar() != nm::consts::Slots::kEmptySuperstar) &&
                    (wrestler.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay)) {
                    if (static_cast<u32>(match_flags) & nm::consts::MatchFlags::kMultiSideMask) {
                        if (wrestler.area_bits() & nm::consts::WrestlerFlags::AreaBits::kSideAMask) {
                            side_a_slots[side_a_count] = slot_idx;
                            side_a_count += 1;
                        } else if ((wrestler.run_in_bits() & nm::consts::WrestlerFlags::RunInBits::kReplacementQueued) ||
                                   (wrestler.state() == static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn))) {
                            if (force_decision != 1) {
                                return 0;
                            }
                        } else {
                            side_b_slots[side_b_count] = slot_idx;
                            side_b_count += 1;
                        }
                        if (ffa_flag == 0) {
                            next_max_slot = max_health_slot;
                            next_max_health = max_health;
                            next_min_slot = min_health_slot;
                        } else if (falls_rule_flag == 0) {
                            if (max_health == wrestler.stamina()) {
                                cur_best_hits = best_leader_hits;
                                if (cur_best_hits < (s32) *hit_stat_ptr) {
                                    best_leader_hits = (s32) *hit_stat_ptr;
                                    max_health_slot = slot_idx;
                                }
                            }
                            slot_health = wrestler.stamina();
                            next_min_slot = slot_idx;
                            if (slot_health >= min_health) {
                                next_min_slot = min_health_slot;
                            }
                            if (min_health >= slot_health) {
                                min_health = (s32) slot_health;
                            }
                            next_max_health = max_health;
                            if (slot_health >= max_health) {
                                next_max_health = slot_health;
                            }
                            next_max_slot = (max_health < slot_health) ? slot_idx : max_health_slot;
                        } else {
                            side_a_slots[slot_idx] = slot_idx;
                            slot_falls_buf[slot_idx] = nm::ptr<s32>(nm::addr::slot_falls)[slot_idx];
                            next_max_slot = max_health_slot;
                            next_max_health = max_health;
                            next_min_slot = min_health_slot;
                        }
                    } else {
                        next_max_slot = max_health_slot;
                        next_max_health = max_health;
                        next_min_slot = min_health_slot;
                    }
                    if (is_singles != 0) {
                        first_side_a = side_a_slots[0];
                        if (first_side_a != -1) {
                            side_b_slots[0] = slot_idx;
                            side_b_health = (s32) wrestler.stamina();
                            side_b_hits_lo = *hit_stat_ptr;
                            side_b_falls = nm::ptr<s32>(nm::addr::slot_falls)[slot_idx];
                            slot_area_bits = wrestler.area_bits();
                            side_b_hits_hi = 0;
                            side_b_count += (slot_area_bits & nm::consts::WrestlerFlags::AreaBits::kSideAMask) == 0;
                        } else {
                            side_a_slots[0] = slot_idx;
                            side_a_health = wrestler.stamina();
                            side_a_hits_lo = *hit_stat_ptr;
                            side_a_falls = nm::ptr<s32>(nm::addr::slot_falls)[slot_idx];
                            side_a_hits_hi = 0;
                            side_a_count += (wrestler.area_bits() & nm::consts::WrestlerFlags::AreaBits::kSideAMask) == 0;
                        }
                    }
                    if (is_team_match != 0) {
                        if (P<s32>(team_mask_base)[slot_idx] & match_flags) {
                            side_a_slots[side_a_write_idx] = slot_idx;
                            new_a_hits_lo = side_a_hits_lo + *hit_stat_ptr;
                            side_a_health += wrestler.stamina();
                            side_a_falls += nm::ptr<s32>(nm::addr::slot_falls)[slot_idx];
                            side_a_hits_hi += (u32) new_a_hits_lo < side_a_hits_lo;
                            side_a_write_idx += 1;
                            side_a_count += (wrestler.area_bits() & nm::consts::WrestlerFlags::AreaBits::kSideAMask) == 0;
                            side_a_hits_lo = new_a_hits_lo;
                        } else {
                            cur_b_idx = side_b_write_idx;
                            side_b_slots[cur_b_idx] = slot_idx;
                            slot_hits = *hit_stat_ptr;
                            new_b_hits_lo = side_b_hits_lo + slot_hits;
                            slot_falls = P<s32>(slot_falls_base)[slot_idx];
                            side_b_health += wrestler.stamina();
                            side_b_write_idx = cur_b_idx + 1;
                            side_b_falls += slot_falls;
                            side_b_hits_hi += (u32) new_b_hits_lo < side_b_hits_lo;
                            side_b_count += (wrestler.area_bits() & nm::consts::WrestlerFlags::AreaBits::kSideAMask) == 0;
                            side_b_hits_lo = new_b_hits_lo;
                        }
                    }
                    max_health_slot = next_max_slot;
                    max_health = next_max_health;
                    min_health_slot = next_min_slot;
                }
                hit_stat_ptr += 0x42;
                slot_idx += 1;
            } while (slot_count != slot_idx);
        } else {
            side_b_count = 0;
            side_a_health = 0;
            side_b_health = 0;
            side_a_hits_hi = 0;
            side_a_hits_lo = 0;
            side_b_hits_hi = 0;
            side_b_hits_lo = 0;
            side_a_falls = 0;
            side_b_falls = 0;
            max_health_slot = 0;
            min_health_slot = 1;
            side_a_count = 0;
        }
        if (finish_reason != 0x8000) {
            if (finish_reason == 0x80000) {
                ko_match_flags = nm::match_flags();
                if (!(ko_match_flags & 0x8000)) {
                    if (!(ko_match_flags & 0x4000)) {
                        if (!(ko_match_flags & 0x1000)) {
                            if (ko_match_flags & 0x22000) {
                                if ((side_a_count != 0) && (side_b_count != 0)) {
                                    native::crowd_match_end_native(draw_slots, draw_slots, 0x101400, 1);
                                    result = 1;
                                } else {
                                    if (side_a_count == 0) {
                                        native::crowd_match_end_native(side_a_slots, side_b_slots, 0x80400, 1);
                                    }
                                    result = 1;
                                    if (side_b_count == 0) {
                                        native::crowd_match_end_native(side_b_slots, side_a_slots, 0x80400, 1);
                                        result = 1;
                                    }
                                }
                            } else {
                                result = 1;
                            }
                        } else if (side_a_count == side_b_count) {
                            native::crowd_match_end_native(draw_slots, draw_slots, 0x101400, 1);
                            result = 1;
                        } else if (side_a_count < side_b_count) {
                            native::crowd_match_end_native(side_a_slots, side_b_slots, 0x80400, 1);
                            result = 1;
                        } else {
                            native::crowd_match_end_native(side_b_slots, side_a_slots, 0x80400, 1);
                            result = 1;
                        }
                    } else if ((force_decision != 1) && (side_a_count != 1)) {
                        if (side_a_count != 0) {
                            native::crowd_match_end_native(draw_slots, side_b_slots, 0x80000, 0);
                            result = 0;
                        } else {
                            native::crowd_match_end_native(draw_slots, draw_slots, 0x81400, 0);
                            result = 1;
                        }
                    } else {
                        native::crowd_match_end_native(side_a_slots, side_b_slots, 0x80400, 0);
                        result = 1;
                    }
                } else if (side_a_count != 1) {
                    if (side_a_count == 0) {
                        native::crowd_match_end_native(draw_slots, draw_slots, 0x81400, 0);
                        result = 1;
                    } else {
                        native::crowd_match_end_native(draw_slots, side_b_slots, 0x80000, 0);
                        result = 0;
                    }
                } else {
                    native::crowd_match_end_native(side_a_slots, side_b_slots, 0x80400, 0);
                    result = 1;
                }
            } else {
                result = 1;
            }
        } else {
            tl_match_flags = nm::match_flags();
            if (!(tl_match_flags & 0x4000)) {
                tl_falls_rule = nm::match_rules() & 0x80000;
                if (tl_falls_rule != 0) {
                    cmp_b_falls = side_b_falls;
                    if (nm::match_flags() & 0x8000) {
                        if (slot_count >= 3) {
                            for (s32 i = 0; i <= slot_count - 3; ++i) {
                                sort_best_falls = slot_falls_buf[i];
                                for (s32 j = i + 1; j < slot_count - 1; ++j) {
                                    sort_cand_falls = slot_falls_buf[j];
                                    if (sort_best_falls < sort_cand_falls) {
                                        slot_falls_buf[j] = sort_best_falls;
                                        slot_falls_buf[i] = sort_cand_falls;
                                        swap_slot = side_a_slots[j];
                                        side_a_slots[j] = side_a_slots[i];
                                        side_a_slots[i] = swap_slot;
                                        sort_best_falls = sort_cand_falls;
                                    }
                                }
                            }
                        }
                        runner_up_slot = side_a_slots[1];
                        side_b_slots[0] = runner_up_slot;
                        side_a_slots[1] = -1;
                        cmp_b_falls = slot_falls_buf[1];
                        side_a_falls = slot_falls_buf[0];
                    }
                    if (side_a_falls == cmp_b_falls) {
                        native::crowd_match_end_native(draw_slots, draw_slots, 0x9400, 1);
                    } else if (side_a_falls < cmp_b_falls) {
                        native::crowd_match_end_native(side_b_slots, side_a_slots, 0x01008400, 1);
                    } else {
                        native::crowd_match_end_native(side_a_slots, side_b_slots, 0x01008400, 1);
                    }
                    result = 1;
                } else if (!(tl_match_flags & 0x200000)) {
                    native::crowd_match_end_native(draw_slots, draw_slots, 0x9400, 1);
                    result = 1;
                } else {
                    cmp_b_health = side_b_health;
                    if (static_cast<u32>(tl_match_flags) & nm::consts::MatchFlags::kFreeForAll) {
                        side_a_health = wrestlers[max_health_slot].stamina();
                        side_b_slots[1] = -1;
                        side_a_slots[1] = -1;
                        side_a_slots[0] = max_health_slot;
                        side_b_slots[0] = min_health_slot;
                        cmp_b_health = (s32) wrestlers[min_health_slot].stamina();
                        side_a_hits_hi = 0;
                        side_a_hits_lo = nm::ref<u16>(nm::addr::rw_hit_stat_matrices + static_cast<u32>(max_health_slot) * 0x42u);
                        side_b_hits_lo = nm::ref<u16>(nm::addr::rw_hit_stat_matrices + static_cast<u32>(min_health_slot) * 0x42u);
                        side_b_hits_hi = 0;
                    }
                    if (side_a_health == cmp_b_health) {
                        if (((side_a_hits_lo ^ side_b_hits_lo) | (side_a_hits_hi ^ side_b_hits_hi)) == 0) {
                            if (native::core_chance_in_1000(0x1F4) != 0) {
                                native::crowd_match_end_native(side_b_slots, side_a_slots, 0x8C00, 1);
                                result = 1;
                                return result;
                            }
                            native::crowd_match_end_native(side_a_slots, side_b_slots, 0x8C00, 1);
                            result = 1;
                            return result;
                        }
                        if (side_a_hits_hi != side_b_hits_hi) {
                            if (side_a_hits_hi >= side_b_hits_hi) {
                                native::crowd_match_end_native(side_a_slots, side_b_slots, 0x8C00, 1);
                                result = 1;
                                return result;
                            }
                            native::crowd_match_end_native(side_b_slots, side_a_slots, 0x8C00, 1);
                            result = 1;
                            return result;
                        }
                        if ((u32) side_a_hits_lo >= side_b_hits_lo) {
                            native::crowd_match_end_native(side_a_slots, side_b_slots, 0x8C00, 1);
                            result = 1;
                            return result;
                        }
                        native::crowd_match_end_native(side_b_slots, side_a_slots, 0x8C00, 1);
                        result = 1;
                        return result;
                    }
                    if (side_a_health >= cmp_b_health) {
                        native::crowd_match_end_native(side_a_slots, side_b_slots, 0x8C00, 1);
                    } else {
                        native::crowd_match_end_native(side_b_slots, side_a_slots, 0x8C00, 1);
                    }
                    result = 1;
                }
            } else {
                native::crowd_match_end_native(draw_slots, draw_slots, 0x9400, 1);
                result = 1;
            }
        }
    }
    return result;
}

}  // namespace

namespace native {

// ---- 9 six-man register & overlay stubs ----

// Loads the current wrestler display-list pointer into s2 from either the stock 4-slot table or the six-man table.
void six_rw_dlbase_s2(recomp_context* ctx) {
    if (nm::six_current_count() < 5) {
        const s32 dl = nm::ref<s32>(0u - 0x2720u);
        ctx->r18 = static_cast<gpr>(static_cast<int64_t>(dl));
    } else {
        const s32 dl = nm::ref<s32>(nm::addr::six_display_list_table + static_cast<u32>(ctx->r2));
        ctx->r18 = static_cast<gpr>(static_cast<int64_t>(dl));
    }
}

// Returns the extended six-man wrestler name-buffer base address.
u32 six_rw_namebuf_addr(void) {
    return nm::addr::six_rw_name_buffer;
}

// Loads the extended six-man wrestler name-buffer base address into register s1.
void six_rw_namebuf_s1(recomp_context* ctx) {
    ctx->r17 = static_cast<gpr>(static_cast<int64_t>(static_cast<s32>(six_rw_namebuf_addr())));
}

// Appends prop entry at cursor when fewer than 10 entries (40 bytes) have been written from list, returning the updated cursor.
u32 six_rw_prop_append_at(u32 list, u32 cursor, s32 entry) {
    if (static_cast<s32>(cursor - list) <
        static_cast<s32>(nm::consts::Replay::kContactListEntries * nm::consts::Memory::kGuestPointerBytes)) {
        nm::ref<u32>(cursor) = static_cast<u32>(entry);
        cursor += 4u;
    }
    return cursor;
}

// Appends prop entry pointer v0 to the six-man prop list at s2 if fewer than 10 entries (40 bytes) have been written from s5.
void six_rw_prop_append(recomp_context* ctx) {
    const u32 next = six_rw_prop_append_at(static_cast<u32>(ctx->r21), static_cast<u32>(ctx->r18), static_cast<s32>(ctx->r2));
    ctx->r18 = static_cast<gpr>(static_cast<int64_t>(static_cast<s32>(next)));
}

// Wraps wrestler slot index v0 modulo the active match slot count in gp (r28) and stores the result in s1.
void six_rw_wrap_s1_v0(recomp_context* ctx) {
    const u32 v0 = static_cast<u32>(ctx->r2);
    const u32 gp = static_cast<u32>(nm_slot_count());
    ctx->r17 = static_cast<gpr>(static_cast<int64_t>(static_cast<s32>(v0 < gp ? v0 : v0 - gp)));
}

// Loads the six-man camera view matrix pointer into argument register a1 and clears loop index s0.
void six_rw_cam_view_a1(recomp_context* ctx) {
    const s32 cam_view = nm::rw_cam_view();
    ctx->r5 = static_cast<gpr>(static_cast<int64_t>(cam_view));
    ctx->r16 = 0;
}

// Loads the six-man camera view matrix pointer into register s5.
void six_rw_cam_view_s5(recomp_context* ctx) {
    const s32 cam_view = nm::rw_cam_view();
    ctx->r21 = static_cast<gpr>(static_cast<int64_t>(cam_view));
}

// Calls game::results_columns_fill to populate six-man results columns, then resets s2 to 0 and a0 to 0x80150000 for the caller.
void six_rw_colrec_fill_s(recomp_context* ctx) {
    game::results_columns_fill();
    ctx->r18 = 0;
    ctx->r4 = static_cast<gpr>(static_cast<int64_t>(static_cast<s32>(0x80150000u)));
}

// Returns the extended six-man wrestler contact-array base address.
u32 six_rw_contacts_base_addr(void) {
    return nm::addr::six_rw_contacts_base;
}

// Loads the extended six-man wrestler contact-array base address into register s0.
void six_rw_contacts_s0(recomp_context* ctx) {
    ctx->r16 = static_cast<gpr>(static_cast<int64_t>(static_cast<s32>(six_rw_contacts_base_addr())));
}

// Runs the loaded overlay at 0x800D9960 (ovl_e match engine when arg0 == kOvlERomStart
// or active_overlay == OvlE, otherwise ovl_a front-end entry) with active_slot_count
// and six_current_count set for the overlay, then restores the slot count to 4 on return.
void six_rw_run_overlay_native(s32 arg0) {
    s32 gp = nm::consts::Slots::kStockSlotCount;
    const u32 rom_start = static_cast<u32>(arg0);
    if (rom_start == nm::state::kOvlERomStart) {
        gp = nm::six_match_count();
        nm::six_match_count() = nm::consts::Slots::kStockSlotCount;
        nm::rw_last_match_count() = gp;
    }
    nm::state::tier1().six_man.active_slot_count = gp;
    nm::six_current_count() = gp;
    if (rom_start == nm::state::kOvlERomStart ||
        nm::state::tier2().active_overlay == nm::state::ActiveOverlay::OvlE) {
        native::wrs_run_match_overlay();
    } else {
        native::ovl_front_end_overlay_entry();
    }
    nm::state::tier1().six_man.active_slot_count = nm::consts::Slots::kSlotCountAfterOverlay;
    nm::six_current_count() = nm::consts::Slots::kSlotCountAfterOverlay;
}

// Typed wrapper for six_rw_run_overlay that invokes the loaded overlay for ROM offset arg0.
void six_rw_run_overlay(recomp_context* ctx, s32 arg0) {
    six_rw_run_overlay_native(arg0);
}

// Runs the loaded overlay with active_slot_count and six_current_count set to the requested wrestler slot count, then restores to 4 on return.
void six_rw_run_overlay(recomp_context* ctx) {
    nm::ref<u32>(nm::addr::six_rw_saved_ra) = static_cast<u32>(ctx->r31);
    six_rw_run_overlay_native(static_cast<s32>(ctx->r4));
    const s32 saved_ra = nm::ref<s32>(nm::addr::six_rw_saved_ra);
    ctx->r31 = static_cast<gpr>(static_cast<int64_t>(saved_ra));
}

// ---- rw_80119C28: winner-to-show selection for N slots ----

// Selects the winning wrestler slot to feature in the post-match celebration across up to 32 slots using extended result bitmasks.
// Handles CPU-vs-player camera preference and flags tag partners in team matches when appropriate.
s32 six_rw_80119C28(void) {
    const s32 n = nm_slot_count();
    if (n <= 0) {
        return nm::consts::Slots::kNoSlot;
    }
    s32 win[33];
    s32 lose[33];
    const s32 lim = (n < nm::consts::Slots::kMaxWideSlots) ? n : nm::consts::Slots::kMaxWideSlots;
    for (s32 i = 0; i <= lim; i++) {
        win[i] = nm::consts::Slots::kNoSlot;
        lose[i] = nm::consts::Slots::kNoSlot;
    }
    s32 nw = 0, nl = 0;
    for (s32 i = 0; i < lim; i++) {
        const u32 res = static_cast<u32>(nm::match_result_bits());
        const bool won = (i < nm::consts::Slots::kFirstWideSlot)
            ? ((res & (nm::consts::MatchResultBits::kWinnerSlot0 << i)) != 0u)
            : ((static_cast<u32>(nm::rw_wide_winner_bits()) & (1u << (i - nm::consts::Slots::kFirstWideSlot))) != 0u);
        const bool lost = (i < nm::consts::Slots::kFirstWideSlot)
            ? ((res & (nm::consts::MatchResultBits::kLoserSlot0 << i)) != 0u)
            : ((static_cast<u32>(nm::ref<u32>(nm::addr::kres6lose)) & (1u << (i - nm::consts::Slots::kFirstWideSlot))) != 0u);
        if (won)  win[nw++] = i;
        if (lost) lose[nl++] = i;
    }
    if (nw <= 0 || nw > nm::consts::Slots::kMaxWideSlots) {
        return nm::consts::Slots::kNoSlot;
    }
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    s32 r = win[0];
    const nm::view::WrestlerView w0 = wrestlers[win[0]];
    const u8 l0_flags = (lose[0] < 0)
        ? static_cast<u8>((std::bit_cast<u32>(static_cast<f32>(nm::view::AiRecordView(nm::addr::ai_records).estimate_of_68())) >> 16) & 0xFFu)
        : static_cast<u8>(wrestlers[lose[0]].control_flags());
    if ((w0.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kBit08) &&
        !(l0_flags & nm::consts::WrestlerFlags::ControlFlags::kBit08)) {
        r = lose[0];
    }
    if ((static_cast<u32>(nm::match_flags()) & nm::consts::MatchFlags::kTeamMask) &&
        !(w0.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kBit04)) {
        const s32 p = win[0] ^ 1;
        const nm::view::WrestlerView wp = wrestlers[p];
        if (!(wp.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kBit04)) {
            wp.match_flags() |= nm::consts::WrestlerFlags::SlotMatchFlags::kWinner;
        }
    }
    return r;
}

// ---- rw_80117438: match result decision for N slots ----

// Entry wrapper for the native six-man match decision routine (rw_80117438_body), returning the decision status.
s32 six_rw_80117438(s32 arg0, s32 arg1) {
    return rw_80117438_body(arg0, arg1);
}

// ---- 17 six-man entry forwarders ----
// Six-man entry forwarder for clear_rumble_and_slot_bytes: clears controller rumble and N-slot flags.
void six_fwd_80018258(void) {
    game::clear_pad_rumble_and_slot_bytes();
}
// Six-man entry forwarder for draw_match_clock: renders the MM:SS HUD match clock for any slot count.
void six_fwd_800DFED0(recomp_context* ctx) {
    game::draw_match_clock_any_count(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));
}
// Six-man entry forwarder for draw_rumble_entrant_count: draws the Royal Rumble entrant counter on the HUD.
void six_fwd_800E0D20(recomp_context* ctx) {
    game::draw_rumble_count_any_count(lift_arg<s32>(ctx->r4));
}
// Six-man entry forwarder for clear_hit_stats_of_model: zeroes a wrestler's row in the extended hit-stat matrices.
void six_fwd_800EC940(recomp_context* ctx) {
    game::clear_hit_stat_row(lift_arg<s32>(ctx->r4));
}
// Six-man entry forwarder for add_hit_stat: increments hit counts in the extended 32-slot hit-stat matrices.
void six_fwd_800EC990(recomp_context* ctx) {
    game::count_hit_stat(ctx, lift_arg<P<void>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<u32>(ctx->r6));
}
// Six-man entry forwarder for start_area_change: initiates a backstage/ring area transition for any slot count.
void six_fwd_800EDCF4(recomp_context* ctx) {
    ctx->r2 = lift_ret<s32>(native::ringstage_area_change(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));
}
// Six-man entry forwarder for challenge_hits_condition: checks post-match player hit conditions across all losing slots.
void six_fwd_800EDE48(recomp_context* ctx) {
    ctx->r2 = lift_ret<s32>(game::challenge_hits_condition(lift_arg<s32>(ctx->r4)));
}
// Six-man entry forwarder for cage_escape_and_prize_slot_masks: packs cage-climb and ladder-prize slot masks for N slots.
void six_fwd_800EE130(recomp_context* ctx) {
    ctx->r2 = lift_ret<s32>(game::slots_in_states_c4_bd_mask());
}
// Six-man entry forwarder for camera_slot_mask: builds the camera framing and out-of-play slot bitmask for N slots.
void six_fwd_80116130(recomp_context* ctx) {
    ctx->r2 = lift_ret<s32>(game::camera_slot_mask_any_count());
}
// Six-man entry forwarder for slots_in_view_mask: builds the bitmask of active wrestler slots currently in camera view.
void six_fwd_801162C8(recomp_context* ctx) {
    ctx->r2 = lift_ret<s32>(game::slots_in_view_mask());
}
// Six-man entry forwarder for decide_match_result: invokes the N-slot match winner/loser decision routine.
void six_fwd_80117438(recomp_context* ctx) {
    ctx->r2 = lift_ret<s32>(native::six_rw_80117438(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5)));
}
// Six-man entry forwarder for end_match_with_result: records match finish/eliminations and updates crowd reaction.
void six_fwd_80118A20(recomp_context* ctx) {
    native::crowd_match_end(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));
}
// Six-man entry forwarder for winner-to-show selection: picks the victory-pose wrestler slot across up to 32 slots.
void six_fwd_80119C28(recomp_context* ctx) {
    ctx->r2 = lift_ret<s32>(native::six_rw_80119C28());
}
// Six-man entry forwarder for copy_body_points: copies bone world positions from all N wrestler models into their records.
void six_fwd_8012FEDC(void) {
    game::copy_body_points_from_models();
}
// Six-man entry forwarder for start_replay_rings: initializes instant-replay sample ring buffers for N wrestlers.
void six_fwd_801308FC(void) {
    game::start_replay_rings();
}
// Six-man entry forwarder for record_replay_frame: captures one frame of wrestler and prop poses into the replay rings.
void six_fwd_8013092C(void) {
    game::record_replay_frame_any_count();
}
// Six-man entry forwarder for corner_group_free: checks whether any teammate in the same corner group is in a blocking state.
void six_fwd_8013F820(recomp_context* ctx) {
    ctx->r2 = lift_ret<s32>(game::group_free_of_blocking_states(lift_arg<P<void>>(ctx->r4)));
}

}  // namespace native
