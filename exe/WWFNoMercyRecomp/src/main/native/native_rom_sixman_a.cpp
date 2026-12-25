// native_rom_sixman_a.cpp -- Clean native C++ implementations for the six-man
// engine, replay recorder, results-table, HUD clock/rumble counter, ring ropes,
// camera mask, matrix multiply, and body-point routines in namespace game.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "lift_call.h"
#include "lift_bases.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_slots.h"
#include "native_hiac.h"
#include "nm_libultra.h"
#include "../commentary/director.h"

namespace native {
void comm_emit_event(int ev, int slot_a, int slot_b, int arg);
}

namespace game {

namespace {

inline u32 slot_winner_bit(s32 slot) {
    if (static_cast<u32>(slot) < static_cast<u32>(nm::consts::Slots::kFirstWideSlot)) {
        return (static_cast<u32>(nm::match_result_bits()) >> (slot & 31)) & 1u;
    }
    return (static_cast<u32>(nm::rw_wide_winner_bits()) >> ((slot - nm::consts::Slots::kFirstWideSlot) & 31)) & 1u;
}

inline void clear_bone_draw_hidden_flag(u32 bone_addr) {
    const u32 draw_obj = static_cast<P<void>>(nm::view::BoneView(bone_addr).draw_object()).a;
    nm::ref<s32>(draw_obj) &= ~static_cast<s32>(nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
}

inline void set_bone_draw_hidden_flag(u32 bone_addr) {
    const u32 draw_obj = static_cast<P<void>>(nm::view::BoneView(bone_addr).draw_object()).a;
    nm::ref<s32>(draw_obj) |= static_cast<s32>(nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
}

} // namespace

// Records one instant-replay frame (12-byte samples per active wrestler and per
// match prop into the 600-frame ring buffers, carrying arena intact-state bits
// on slot 0), checks whether any replay-worthy move has landed on a legal
// opponent, and initializes replay playback and camera snap flags when due.
// Active wrestler slot count is read from ctx->r28 ($gp).
void record_replay_frame_any_count(void) {
    const s32 slot_count = nm_slot_count();
    const s32 match_area = nm::match_area();

    if (!(nm::scene_word() & 4)) {
        const s32 backstage_bits = static_cast<s32>(nm::backstage_intact_bits());

        if (slot_count > 0) {
            const f64 pos_scale = nm::replay_position_scale();
            for (s32 slot = 0; slot < slot_count; ++slot) {
                const nm::view::WrestlerView wrestler =
                    nm::view::WrestlerView(nm::addr::wrestler_records)[slot];
                const u32 sample_addr =
                    static_cast<u32>(nm::replay_wrestler_rings()) +
                    static_cast<u32>(nm::replay_frame()) * nm::consts::Replay::kSampleBytes +
                    static_cast<u32>(slot) * nm::consts::Replay::kRingBytesPerWrestler;

                nm::ref<u16>(sample_addr + 0xAu) = 0u;

                if (wrestler.superstar() != nm::consts::Slots::kEmptySuperstar) {
                    nm::ref<u16>(sample_addr + 8u) = static_cast<u16>(wrestler.anim_file());

                    s32 frame_idx = static_cast<s32>(wrestler.anim_frame());
                    if (frame_idx <= 1) {
                        frame_idx = 1;
                    }
                    nm::ref<u16>(sample_addr + 0xAu) = static_cast<u16>((frame_idx - 1) & 0x3FF);

                    nm::ref<s16>(sample_addr + 0u) = static_cast<s16>(
                        LIFT_TRUNC_W_D(static_cast<f64>(static_cast<f32>(wrestler.x())) * pos_scale));
                    nm::ref<s16>(sample_addr + 2u) = static_cast<s16>(
                        LIFT_TRUNC_W_D(static_cast<f64>(static_cast<f32>(wrestler.y())) * pos_scale));
                    nm::ref<s16>(sample_addr + 4u) = static_cast<s16>(
                        LIFT_TRUNC_W_D(static_cast<f64>(static_cast<f32>(wrestler.z())) * pos_scale));

                    const s32 facing = wrestler.facing();
                    const u32 packed_facing =
                        ((static_cast<u32>(facing) + (static_cast<u32>(facing >> 31) >> 30)) >> 2) & 0x3FFu;

                    const u16 flags_8e = wrestler.flags_8e();
                    u32 flag_bits = (flags_8e & 4u)
                        ? 0x4000u
                        : ((static_cast<u32>(flags_8e) << 14) & 0x8000u);
                    if (flags_8e & 8u) {
                        flag_bits = 0x2000u;
                    }
                    if (flags_8e & 0x10u) {
                        flag_bits = 0x1000u;
                    }
                    if (flags_8e & 0x20u) {
                        flag_bits = 0x800u;
                    }
                    nm::ref<s16>(sample_addr + 6u) = static_cast<s16>(flag_bits | packed_facing);

                    const s32 start_kind = nm::ref<s32>(
                        nm::addr::slot_animation_start_kind + static_cast<u32>(slot) * 4u);
                    u16 start_bits = 0u;
                    if (static_cast<u32>(start_kind) - 2u < 2u) {
                        start_bits = 0x8000u;
                    } else if (start_kind == 6) {
                        start_bits = 0x4000u;
                    }
                    nm::ref<u16>(sample_addr + 0xAu) =
                        static_cast<u16>(nm::ref<u16>(sample_addr + 0xAu) | start_bits);
                } else {
                    nm::ref<u16>(sample_addr + 8u) = 0xFFFFu;
                }

                if (slot == 0) {
                    u16 arena_bits = 0u;
                    if (match_area < nm::consts::Area::kFirstBackstageArea) {
                        if (backstage_bits & 4) {
                            arena_bits |= 0x2000u;
                        }
                        if (backstage_bits & 1) {
                            arena_bits |= 0x1000u;
                        }
                        if (backstage_bits & 2) {
                            arena_bits |= 0x800u;
                        }
                    } else if (match_area == 0x18) {
                        if (backstage_bits & 0x10) {
                            arena_bits |= 0x2000u;
                        }
                        if (backstage_bits & 0x20) {
                            arena_bits |= 0x1000u;
                        }
                        if (backstage_bits & 0x40) {
                            arena_bits |= 0x800u;
                        }
                    } else if (match_area == 0x15) {
                        if (backstage_bits & 8) {
                            arena_bits |= 0x2000u;
                        }
                    }
                    if (arena_bits != 0u) {
                        nm::ref<u16>(sample_addr + 0xAu) =
                            static_cast<u16>(nm::ref<u16>(sample_addr + 0xAu) | arena_bits);
                    }
                }
            }
        }

        const f64 prop_pos_scale = nm::replay_position_scale();
        const f64 angle_scale = nm::replay_angle_scale();
        for (u32 prop_idx = 0; prop_idx < 7u; ++prop_idx) {
            const nm::view::MatchObjectView prop(nm::addr::match_objects + prop_idx * 0xB4u);
            const u32 prop_sample =
                static_cast<u32>(nm::replay_prop_rings()) +
                static_cast<u32>(nm::replay_frame()) * nm::consts::Replay::kSampleBytes +
                prop_idx * nm::consts::Replay::kRingBytesPerWrestler;

            s32 holder_byte = prop.held_by() & 7;
            if (prop_idx == 6u && static_cast<s16>(prop.flags()) < 0) {
                holder_byte |= 0x80;
            }
            nm::ref<s8>(prop_sample + 0u) = static_cast<s8>(holder_byte);
            nm::ref<s8>(prop_sample + 1u) = static_cast<s8>(prop.kind());

            nm::ref<s16>(prop_sample + 2u) = static_cast<s16>(
                LIFT_TRUNC_W_D(static_cast<f64>(static_cast<f32>(prop.x())) * prop_pos_scale));
            nm::ref<s16>(prop_sample + 4u) = static_cast<s16>(
                LIFT_TRUNC_W_D(static_cast<f64>(static_cast<f32>(prop.y())) * prop_pos_scale));
            nm::ref<s16>(prop_sample + 6u) = static_cast<s16>(
                LIFT_TRUNC_W_D(static_cast<f64>(static_cast<f32>(prop.z())) * prop_pos_scale));

            nm::ref<s8>(prop_sample + 8u) = static_cast<s8>(
                LIFT_TRUNC_W_D(static_cast<f64>(prop.angle_50()) * angle_scale));
            nm::ref<s8>(prop_sample + 9u) = static_cast<s8>(
                LIFT_TRUNC_W_D(static_cast<f64>(prop.angle_54()) * angle_scale));
            nm::ref<s8>(prop_sample + 0xAu) = static_cast<s8>(
                LIFT_TRUNC_W_D(static_cast<f64>(prop.angle_58()) * angle_scale));
            nm::ref<s8>(prop_sample + 0xBu) = static_cast<s8>(
                LIFT_TRUNC_W_D(static_cast<f64>(prop.angle_5c()) * angle_scale));
        }

        native::hiac_replay_record_frame(nm::replay_frame());
        native::table2_replay_record_frame(nm::replay_frame());

        const s32 next_frame = nm::replay_frame() + 1;
        nm::replay_frame() = next_frame;
        if (next_frame >= static_cast<s32>(nm::consts::Replay::kRingFrames)) {
            nm::replay_frame() = 0;
            nm::scene_word() = nm::scene_word() | 0x80000;
        }
    }

    if (!(nm::scene_word() & 0x10000000)) {
        nm::rw_rp_worthy() = 0;
    }

    if (!(nm::match_lock_bits() & 0x300Fu)) {
        if (!(nm::scene_word() & 0x100) && nm::option_946a() == 0u) {
            const s32 scene = nm::scene_word();
            if (slot_count > 0) {
                s32 in_view_count = 0;
                for (s32 slot = 0; slot < slot_count; ++slot) {
                    const nm::view::WrestlerView wrestler =
                        nm::view::WrestlerView(nm::addr::wrestler_records)[slot];
                    if (wrestler.superstar() != nm::consts::Slots::kEmptySuperstar) {
                        in_view_count += (static_cast<u8>(wrestler.control_flags()) >> 4) & 1;
                    }
                }

                const s32 mflags = nm::match_flags();
                if ((static_cast<u32>(mflags) & nm::consts::MatchFlags::kSingles) ||
                    ((static_cast<u32>(mflags) & nm::consts::MatchFlags::kMultiSideMask) && in_view_count < 3)) {
                    const u32 worthy_mask = static_cast<u32>(nm::rw_rp_worthy());
                    for (u32 slot = 0; slot < static_cast<u32>(slot_count); ++slot) {
                        const nm::view::WrestlerView wrestler =
                            nm::view::WrestlerView(nm::addr::wrestler_records)[slot];
                        if (wrestler.superstar() == nm::consts::Slots::kEmptySuperstar) {
                            continue;
                        }
                        if (!(wrestler.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay)) {
                            continue;
                        }
                        const s32 target_slot = wrestler.target_slot();
                        const nm::view::WrestlerView target =
                            nm::view::WrestlerView(nm::addr::wrestler_records)[target_slot];
                        if (!(target.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay)) {
                            continue;
                        }
                        if (static_cast<s32>(static_cast<u8>(wrestler.file_frames_hi8())) + 0xF !=
                            static_cast<s32>(wrestler.anim_frame())) {
                            continue;
                        }
                        const s32 slot_replay_bit =
                            nm::ref<s32>(nm::addr::rw_slot_replay_bits + slot * 4u);
                        if ((slot_replay_bit & scene) == 0) {
                            continue;
                        }
                        if (slot >= static_cast<u32>(nm::consts::Slots::kMaxEngineSlotCount) &&
                            !((worthy_mask >> (slot & 31u)) & 1u)) {
                            continue;
                        }

                        nm::replay_slot_a() = slot;
                        nm::replay_slot_b() = target_slot;
                        nm::scene_word() = (scene & 0x80000) | slot_replay_bit | 1;
                        nm::replay_length() = 2;
                        nm::finish_replay_frames_back() = -15;
                        nm::replay_kind() = 1;
                        nm::replay_ring_position() = nm::replay_frame();
                        nm::replay_end_position() = nm::replay_frame();
                        break;
                    }
                }
            }
        }

        if (!(nm::match_lock_bits() & 0x300Fu) && (nm::scene_word() & 1)) {
            s32 snap_bits = 0;
            for (s32 slot = 0; slot < slot_count; ++slot) {
                snap_bits |= nm::ref<s32>(
                    nm::addr::rw_replay_slot_snap_bits + static_cast<u32>(slot) * 4u);
            }
            nm::scene_word() =
                snap_bits | (nm::scene_word() & static_cast<s32>(0xFFEFFFF4u)) | 0xA;

            s32 pos = nm::finish_replay_frames_back() + nm::replay_ring_position();
            nm::replay_ring_position() = pos;
            if (pos >= static_cast<s32>(nm::consts::Replay::kRingFrames)) {
                nm::replay_ring_position() = pos - static_cast<s32>(nm::consts::Replay::kRingFrames);
            }
            if (nm::replay_ring_position() < 0) {
                s32 wrapped = 0;
                if (nm::scene_word() & 0x80000) {
                    wrapped = nm::replay_ring_position() + static_cast<s32>(nm::consts::Replay::kRingFrames);
                }
                nm::replay_ring_position() = wrapped;
            }

            if (nm::scene_word() & 0x100) {
                const u32 slot_a = nm::replay_slot_a();
                const u32 ring_flags_base =
                    slot_a * nm::consts::Replay::kRingBytesPerWrestler +
                    static_cast<u32>(nm::replay_wrestler_rings()) + 0xAu;
                while ((nm::ref<u16>(
                            ring_flags_base +
                            static_cast<u32>(nm::replay_ring_position()) * nm::consts::Replay::kSampleBytes) &
                        0x3FEu) != 0u) {
                    const s32 cur_pos = nm::replay_ring_position();
                    if (cur_pos <= 0) {
                        if (nm::scene_word() & 0x80000) {
                            nm::replay_ring_position() = cur_pos + 0x257;
                        } else {
                            nm::replay_ring_position() = 0;
                            break;
                        }
                    } else {
                        nm::replay_ring_position() = cur_pos - 1;
                    }
                }
            }

            // replay_step_count at 0x80159418
            nm::ref<s32>(nm::addr::replay_kind + 4u) = 0;
            nm::replay_start_position() = nm::replay_ring_position();
            const s16 cam_slot_word = nm::ref<s16>(
                nm::addr::rw_replay_camera_words + nm::replay_slot_a() * 2u);
            nm::replay_camera_word() = static_cast<s32>(cam_slot_word) | 0xDE;
        }
    }
}

// Populates the four results-table column records (0x1C bytes each) and their
// slot mapping. After a six-or-more-wrestler Royal Rumble (match_type & 0x200),
// orders columns with winners first followed by latest eliminations; otherwise
// maps columns directly to slots 0..3.
void results_columns_fill(void) {
    s8 col_slots[4] = {0, 1, 2, 3};
    bool remapped = false;

    const s32 last_count = nm::rw_last_match_count();
    if (last_count >= nm::consts::Slots::kMaxEngineSlotCount) {
        const u32 rumble_bit = static_cast<u32>(nm::match_type()) & nm::consts::MatchType::kRoyalRumble;
        nm::rw_results_columns_remapped() = static_cast<s8>(rumble_bit >> 9);

        if (rumble_bit != 0u) {
            remapped = true;
            u32 max_idx = static_cast<u32>(last_count - 1);
            if (max_idx >= 31u) {
                max_idx = 31u;
            }

            s32 order[nm::consts::Slots::kMaxWideSlots];
            s32 count = 0;
            for (u32 i = 0; i <= max_idx; ++i) {
                if (nm::ref<s32>(nm::addr::match_slot_superstars + i * 4u) > 0) {
                    order[count++] = static_cast<s32>(i);
                }
            }

            for (s32 k = 0; k < count; ++k) {
                for (s32 m = k + 1; m < count; ++m) {
                    const s32 slot_a = order[k];
                    const s32 slot_b = order[m];
                    const u32 win_a = slot_winner_bit(slot_a);
                    const u32 win_b = slot_winner_bit(slot_b);
                    const s32 elim_a = nm::ref<s32>(
                        nm::addr::slot_elimination_seconds + static_cast<u32>(slot_a) * 4u);
                    const s32 elim_b = nm::ref<s32>(
                        nm::addr::slot_elimination_seconds + static_cast<u32>(slot_b) * 4u);
                    if (win_a < win_b || (win_a == win_b && elim_a < elim_b)) {
                        order[k] = slot_b;
                        order[m] = slot_a;
                    }
                }
            }

            for (s32 col = 0; col < 4; ++col) {
                col_slots[col] = (col < count)
                    ? static_cast<s8>(order[col])
                    : static_cast<s8>(nm::consts::Slots::kNoSlot);
            }
        }
    } else {
        nm::rw_results_columns_remapped() = 0;
    }

    if (!remapped) {
        col_slots[0] = 0;
        col_slots[1] = 1;
        col_slots[2] = 2;
        col_slots[3] = 3;
    }

    for (u32 col = 0; col < 4u; ++col) {
        nm::ref<s8>(nm::addr::rw_results_column_slots + col) = col_slots[col];
    }

    for (u32 col = 0; col < 4u; ++col) {
        const s8 src_slot = col_slots[col];
        const u32 dst_base = nm::addr::rw_results_columns + col * nm::consts::RecordSize::kResultsColumn;
        for (u32 byte_idx = 0; byte_idx < nm::consts::RecordSize::kResultsColumn; ++byte_idx) {
            u8 val = 0u;
            if (src_slot >= 0) {
                val = nm::ref<u8>(
                    nm::addr::slot_result_records +
                    static_cast<u32>(static_cast<u8>(src_slot)) * nm::consts::RecordSize::kResultsColumn +
                    byte_idx);
            }
            nm::ref<u8>(dst_base + byte_idx) = val;
        }
    }
}

// Retargets a wrestler to another active opponent when flags bit 0 is set.
// Ranks all other active slots (below ctx->r28) by XZ floor distance from the
// wrestler's body point: in 5+ slot matches cycles to the next valid opponent
// after the current target; in 4-or-fewer slot matches selects the nearest
// valid opponent (excluding current target and partner_slot_c). Returns 1 if
// a new target was assigned, 0 otherwise.
s32 retarget_nearest_wrestler(P<void> wrestler, s32 flags) {
    const s32 slots = nm_slot_count();
    if (!(flags & 1) || slots <= 0) {
        return 0;
    }

    constexpr s32 kMaxSlots = nm::consts::Slots::kMaxWideSlots;
    const s32 slot_limit = (slots < kMaxSlots) ? slots : kMaxSlots;

    struct Candidate {
        s32 slot;
        f32 dist;
    };
    Candidate candidates[kMaxSlots];
    for (s32 i = 0; i < slot_limit; ++i) {
        candidates[i].slot = nm::consts::Slots::kNoSlot;
        candidates[i].dist = 0.0f;
    }

    const nm::view::WrestlerView self(wrestler);
    const s32 self_slot = static_cast<s32>(self.slot());

    s32 count = 0;
    for (s32 slot = 0; slot < slot_limit; ++slot) {
        const nm::view::WrestlerView other =
            nm::view::WrestlerView(nm::addr::wrestler_records)[slot];
        if (other.superstar() != nm::consts::Slots::kEmptySuperstar && slot != self_slot) {
            candidates[count].slot = slot;
            candidates[count].dist = native::math_distance_xz(
                static_cast<s32>(wrestler.a + 0x120u),
                static_cast<s32>(other.addr() + 0x120u));
            ++count;
        }
    }

    for (s32 a = 0; a < count - 1; ++a) {
        for (s32 b = a + 1; b < count; ++b) {
            if (candidates[b].dist < candidates[a].dist) {
                const Candidate tmp = candidates[a];
                candidates[a] = candidates[b];
                candidates[b] = tmp;
            }
        }
    }

    const s32 current_target = self.target_slot();
    s32 partner_c = self.partner_slot_c();
    // In non-team matches (Singles / HIAC), a run-in interference slot (kRunIn) is a free-agent
    // combatant, NOT a protected tag-team partner — players must be able to focus them immediately!
    if ((static_cast<u32>(nm::match_flags()) & nm::consts::MatchFlags::kTeamLow) == 0u &&
        partner_c >= 0 && partner_c < slot_limit) {
        const auto pw = nm::view::WrestlerView(nm::addr::wrestler_records)[partner_c];
        if ((static_cast<u8>(pw.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kRunIn) != 0u ||
            (static_cast<u8>(pw.run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kRunIn) != 0u) {
            partner_c = -1;
        }
    }

    if (slots >= 5) {
        s32 cand[kMaxSlots];
        s32 cand_n = 0;
        for (s32 i = 0; i < count; ++i) {
            if (candidates[i].slot != partner_c) {
                cand[cand_n++] = candidates[i].slot;
            }
        }
        if (cand_n <= 0) {
            return 0;
        }
        const s32 pool_n = (native::teams_focus_nearest_4_enabled() && cand_n > 4) ? 4 : cand_n;

        s32 current_idx = -1;
        for (s32 i = 0; i < pool_n; ++i) {
            if (cand[i] == current_target) {
                current_idx = i;
                break;
            }
        }

        for (s32 i = 0; i < pool_n; ++i) {
            const s32 pick_idx = (current_idx >= 0) ? LIFT_REM(current_idx + 1 + i, pool_n) : i;
            const s32 candidate_slot = cand[pick_idx];
            if (candidate_slot != current_target) {
                self.target_slot() = candidate_slot;
                native::util_empty_800E144C();
                return 1;
            }
        }
        return 0;
    }

    for (s32 i = 0; i < count; ++i) {
        const s32 candidate_slot = candidates[i].slot;
        if (candidate_slot != nm::consts::Slots::kNoSlot &&
            candidate_slot != partner_c &&
            candidate_slot != current_target) {
            self.target_slot() = candidate_slot;
            native::util_empty_800E144C();
            return 1;
        }
    }
    return 0;
}

// Updates the five "MM:SS" match-clock HUD glyph display lists, rebuilding only
// digits whose value changed since the previous frame. Uses ctx->r28 ($gp) to
// shift the clock into the top HUD strip when more than four wrestlers are in
// the match, and triggers the zero-clock HUD count message when 00:00 is reached.
void draw_match_clock_any_count(s32 seconds, s32 minutes) {
    const s32 slot_count = nm_slot_count();

    const u32 glyph_bones[5] = {
        nm::addr::hud_extra_bones,
        nm::addr::match_clock_glyph_1,
        nm::addr::match_clock_glyph_2,
        nm::addr::match_clock_glyph_3,
        nm::addr::match_clock_glyph_4,
    };

    const u32 first_draw_obj =
        static_cast<P<void>>(nm::view::BoneView(glyph_bones[0]).draw_object()).a;
    if (nm::ref<s32>(first_draw_obj) & static_cast<s32>(nm::consts::WrestlerFlags::Misc::kDrawObjectHidden)) {
        nm::rw_clock_shown_minute_tens() = 0xFFu;
        clear_bone_draw_hidden_flag(glyph_bones[0]);
        nm::rw_clock_shown_minute_units() = 0xFFu;
        clear_bone_draw_hidden_flag(glyph_bones[1]);
        nm::rw_clock_shown_colon() = 0xFFu;
        clear_bone_draw_hidden_flag(glyph_bones[2]);
        nm::rw_clock_shown_second_tens() = 0xFFu;
        clear_bone_draw_hidden_flag(glyph_bones[3]);
        nm::rw_clock_shown_second_units() = 0xFFu;
        clear_bone_draw_hidden_flag(glyph_bones[4]);
    }

    s16 min16 = static_cast<s16>(minutes);
    s16 sec16 = 0;
    if (min16 <= 60) {
        sec16 = static_cast<s16>(seconds);
    }
    if (min16 >= 60) {
        min16 = 60;
    }

    if (min16 == 0 && sec16 == 0 && nm::ref<u16>(nm::addr::hud_count_value) == 0u) {
        native::ui_show_hud_count_message();
    }

    const s32 min_val = static_cast<s32>(min16);
    const s32 sec_val = static_cast<s32>(sec16);
    const s8 min_tens = static_cast<s8>((min_val % 100) / 10);
    const s16 min_units = static_cast<s16>(min_val % 10);
    const s8 sec_tens = static_cast<s8>((sec_val % 100) / 10);
    const s16 sec_units = static_cast<s16>(sec_val % 10);

    auto draw_glyph = [&](u32 glyph_idx, u32 pair_addr) {
        const bool wide_hud = (slot_count > nm::consts::Slots::kStockSlotCount);
        const s32 y_bits = wide_hud ? 0 : nm::rw_clock_y();
        const u16 base_x = nm::ref<u16>(nm::addr::rw_clock_glyph_x + glyph_idx * 2u);
        const s32 x_pos = static_cast<s32>(base_x) + (wide_hud ? 0x1D : 0);
        native::maf_build_picture_display_list(
            P<void>(glyph_bones[glyph_idx]),
            P<void>(pair_addr),
            static_cast<f32>(x_pos),
            y_bits);
    };

    if (static_cast<u8>(min_tens) != nm::rw_clock_shown_minute_tens()) {
        nm::rw_clock_shown_minute_tens() = static_cast<u8>(min_tens);
        draw_glyph(0u, nm::addr::hud_digit_pictures + static_cast<u32>(static_cast<s32>(min_tens) * 8));
    }

    if (static_cast<u8>(min_units) != nm::rw_clock_shown_minute_units()) {
        nm::rw_clock_shown_minute_units() = static_cast<u8>(min_units);
        draw_glyph(1u, nm::addr::hud_digit_pictures + static_cast<u32>(static_cast<s32>(min_units) * 8));
    }

    if (nm::rw_clock_shown_colon() != 0xAu) {
        nm::rw_clock_shown_colon() = 0xAu;
        draw_glyph(2u, nm::addr::hud_digit_colon_picture);
    }

    if (static_cast<u8>(sec_tens) != nm::rw_clock_shown_second_tens()) {
        nm::rw_clock_shown_second_tens() = static_cast<u8>(sec_tens);
        draw_glyph(3u, nm::addr::hud_digit_pictures + static_cast<u32>(static_cast<s32>(sec_tens) * 8));
    }

    if (static_cast<u8>(sec_units) != nm::rw_clock_shown_second_units()) {
        nm::rw_clock_shown_second_units() = static_cast<u8>(sec_units);
        draw_glyph(4u, nm::addr::hud_digit_pictures + static_cast<u32>(static_cast<s32>(sec_units) * 8));
    }
}

// Advances all four ring sides' three-rope bounce physics for one frame: pulls
// ropes toward any active holders, integrates vertical and horizontal swing
// offsets with damped reversals on countdown expiry, and deforms each side's
// rope mesh vertices when present.
void update_ring_ropes(void) {
    native::rom_pull_ropes_to_holders();

    const f64 damp_std = nm::f64_0p6_2();
    const f64 stop_threshold = nm::f64_0p1_2();
    const f64 inv_6 = nm::f64_0p16666666666666666_2();

    for (s32 side = 0; side < 4; ++side) {
        for (s32 strand = 0; strand < 3; ++strand) {
            const u32 rope_addr =
                nm::addr::rope_push_kind + static_cast<u32>(side * 3 + strand) * 0x28u;
            const nm::view::RopePushView rope(rope_addr);

            const f32 step_y = rope.step_y();
            rope.frames() = static_cast<s16>(static_cast<u16>(static_cast<s16>(rope.frames())) - 1u);

            if (step_y != 0.0f) {
                const s16 countdown = rope.frames();
                rope.current_y() = static_cast<f32>(rope.current_y()) + step_y;
                if (countdown <= 0) {
                    const f32 next_swing = static_cast<f32>(
                        static_cast<f64>(-static_cast<f32>(rope.target_y())) * damp_std);
                    rope.target_y() = next_swing;
                    const f32 magnitude = native::math_fabsf(next_swing);
                    if (static_cast<f64>(magnitude) < stop_threshold) {
                        const f32 cur_step_z = rope.step_z();
                        rope.current_y() = 0.0f;
                        rope.target_y() = 0.0f;
                        rope.step_y() = 0.0f;
                        if (cur_step_z == 0.0f) {
                            rope.kind() = 0;
                        }
                    } else {
                        rope.step_y() = static_cast<f32>(
                            static_cast<f64>(
                                static_cast<f32>(rope.target_y()) - static_cast<f32>(rope.current_y())) *
                            inv_6);
                    }
                }
            }

            const f32 step_z = rope.step_z();
            if (step_z != 0.0f) {
                const s16 countdown = rope.frames();
                rope.current_z() = static_cast<f32>(rope.current_z()) + step_z;
                if (countdown <= 0) {
                    const f64 next_swing_z = (rope.kind() != 7)
                        ? (static_cast<f64>(-static_cast<f32>(rope.target_z())) * damp_std)
                        : (static_cast<f64>(-static_cast<f32>(rope.target_z())) * nm::f64_0p7_3());
                    rope.target_z() = static_cast<f32>(next_swing_z);
                    const f32 magnitude_z = native::math_fabsf(static_cast<f32>(rope.target_z()));
                    if (static_cast<f64>(magnitude_z) < stop_threshold) {
                        const f32 cur_step_y = rope.step_y();
                        rope.current_z() = 0.0f;
                        rope.target_z() = 0.0f;
                        rope.step_z() = 0.0f;
                        if (cur_step_y == 0.0f) {
                            rope.kind() = 0;
                        }
                    } else {
                        const f64 diff_z = static_cast<f64>(
                            static_cast<f32>(rope.target_z()) - static_cast<f32>(rope.current_z()));
                        const f64 next_step_z = (rope.kind() != 7)
                            ? (diff_z * inv_6)
                            : (diff_z * nm::f64_0p07692307692307693());
                        rope.step_z() = static_cast<f32>(next_step_z);
                    }
                }
            }

            if (rope.frames() <= 0) {
                if (rope.kind() != 7) {
                    rope.frames() = 6;
                } else {
                    const f32 swing_z = rope.target_z();
                    rope.frames() = 13;
                    if (swing_z > 0.0f) {
                        rope.kind() = 6;
                    }
                }
            }
        }

        const s32 vertices =
            nm::view::BoneView(nm::addr::ring_rope_side_bones + static_cast<u32>(side) * nm::consts::RecordSize::kBone).vertices();
        if (vertices != 0) {
            native::gea_bend_side_ropes(vertices, side);
        }
    }
}

// Evaluates a story/challenge hit-stat condition for the player's slot across
// all losing opponents (match_result_bits 0x10..0x80 for slots 0..3 and the
// wide loser mask at rw_wide_winner_bits + 4 for slots 4..31). Uses matrix 2
// when flags & 0x400 else matrix 0, aggregates via sum (flags & 0x800) or
// minimum, and tests against flags & 0x300 (0: >0, 0x100: ==0, 0x200: <5,
// 0x300: <10). Returns 1 if satisfied, -1 otherwise.
s32 challenge_hits_condition(s32 flags) {
    const s32 player_slot = native::wrs_slot_of_first_champion();
    const u32 row_offset = static_cast<u32>(((player_slot << 5) + ((flags * 2) & 0x800)) * 2);
    const u32 row_base = nm::addr::rw_hit_stat_matrices + row_offset;

    u32 hits = 0u;
    for (s32 s = 0; s < nm::consts::Slots::kStockSlotCount; ++s) {
        if (static_cast<u32>(nm::match_result_bits()) & (nm::consts::MatchResultBits::kLoserSlot0 << s)) {
            hits += nm::ref<u16>(row_base + static_cast<u32>(s) * 2u);
        }
    }
    for (u32 i = 0; i < 28u; ++i) {
        if ((nm::ref<u32>(nm::addr::kres6lose) >> i) & 1u) {
            hits += nm::ref<u16>(row_base + 8u + i * 2u);
        }
    }

    if (!(flags & 0x800)) {
        for (s32 s = 0; s < nm::consts::Slots::kStockSlotCount; ++s) {
            if (static_cast<u32>(nm::match_result_bits()) & (nm::consts::MatchResultBits::kLoserSlot0 << s)) {
                const u16 val = nm::ref<u16>(row_base + static_cast<u32>(s) * 2u);
                if (static_cast<s32>(val) < static_cast<s32>(hits)) {
                    hits = val;
                }
            }
        }
        for (u32 i = 0; i < 28u; ++i) {
            if ((nm::ref<u32>(nm::addr::kres6lose) >> i) & 1u) {
                const u16 val = nm::ref<u16>(row_base + 8u + i * 2u);
                if (static_cast<s32>(val) < static_cast<s32>(hits)) {
                    hits = val;
                }
            }
        }
    }

    switch (flags & 0x300) {
    case 0x300:
        return (static_cast<s32>(hits) < 10) ? 1 : -1;
    case 0x200:
        return (static_cast<s32>(hits) < 5) ? 1 : -1;
    case 0x100:
        return (hits == 0u) ? 1 : -1;
    default:
        return (hits != 0u) ? 1 : -1;
    }
}

// Updates the three-digit Royal Rumble entrant counter HUD objects (clamped to
namespace {

// Native Royal Rumble Final Four / Final Three / Final Two counter state.
// Rendered directly inside player_hud_number_bones[0]'s F3DEX2 display list using
// the game's own proportional font (gam_build_text_texture) so it shares the exact
// HUD lifecycle, depth bias, pause/replay suppression, and widescreen layout.
struct RumbleFinalHudState {
    int stage = 0;          // 0 = numeric/hidden, 4 = FINAL FOUR, 3 = FINAL THREE, 2 = FINAL TWO
    int flash_frames = 0;   // brief emphasis animation countdown on stage change
    int flash_total = 1;
    u32 str_buf = 0u;       // guest RDRAM buffer holding the 3 labels (48 bytes)
    u32 tex_rec[3] = { 0u, 0u, 0u }; // [0]="FINAL FOUR", [1]="FINAL THREE", [2]="FINAL TWO"
};
RumbleFinalHudState g_rr_final{};

inline bool rr_is_valid_rdram_ptr(u32 a) {
    return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd;
}

inline u32 rr_phys_addr(u32 a) {
    return a & nm::consts::Memory::kPhysicalMask;
}

constexpr u32 rr_cc_w0(u32 a0, u32 c0, u32 Aa0, u32 Ac0, u32 a1, u32 c1) {
    return 0xFC000000u | ((a0 & 0xFu) << 20) | ((c0 & 0x1Fu) << 15) | ((Aa0 & 7u) << 12) |
           ((Ac0 & 7u) << 9) | ((a1 & 0xFu) << 5) | (c1 & 0x1Fu);
}

constexpr u32 rr_cc_w1(u32 b0, u32 b1, u32 Aa1, u32 Ac1, u32 d0, u32 Ab0, u32 Ad0, u32 d1, u32 Ab1, u32 Ad1) {
    return ((b0 & 0xFu) << 28) | ((b1 & 0xFu) << 24) | ((Aa1 & 7u) << 21) | ((Ac1 & 7u) << 18) |
           ((d0 & 7u) << 15) | ((Ab0 & 7u) << 12) | ((Ad0 & 7u) << 9) | ((d1 & 7u) << 6) |
           ((Ab1 & 7u) << 3) | (Ad1 & 7u);
}

inline u32 rr_lerp_rgba(u32 c0, u32 c1, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto ch = [t](u32 a, u32 b, int sh) -> u32 {
        const float fa = static_cast<float>((a >> sh) & 0xFFu);
        const float fb = static_cast<float>((b >> sh) & 0xFFu);
        return static_cast<u32>(std::clamp(static_cast<int>(std::lround(fa + (fb - fa) * t)), 0, 255)) << sh;
    };
    return ch(c0, c1, 24) | ch(c0, c1, 16) | ch(c0, c1, 8) | ch(c0, c1, 0);
}

inline u32 rr_ensure_final_text_tex(int idx) {
    if (idx < 0 || idx > 2) return 0u;
    if (rr_is_valid_rdram_ptr(g_rr_final.tex_rec[idx])) {
        return g_rr_final.tex_rec[idx];
    }
    if (!rr_is_valid_rdram_ptr(g_rr_final.str_buf)) {
        const u32 buf = native::mem_heap_alloc(48).a;
        if (!rr_is_valid_rdram_ptr(buf)) return 0u;
        g_rr_final.str_buf = buf;
        static constexpr const char* kLabels[3] = { "FINAL FOUR", "FINAL THREE", "FINAL TWO" };
        for (int k = 0; k < 3; ++k) {
            const char* s = kLabels[k];
            const P<u8> dst(buf + static_cast<u32>(k * 16));
            int i = 0;
            for (; s[i] != '\0' && i < 15; ++i) dst[i] = static_cast<u8>(s[i]);
            dst[i] = 0u;
        }
    }
    const u32 str_addr = g_rr_final.str_buf + static_cast<u32>(idx * 16);
    const u32 rec = static_cast<u32>(native::gam_build_text_texture(str_addr, 0x0020));
    if (rr_is_valid_rdram_ptr(rec)) {
        g_rr_final.tex_rec[idx] = rec;
    }
    return g_rr_final.tex_rec[idx];
}

// Rebuilds player_hud_number_bones[0]'s display list with the styled Final Four / Final Three / Final Two label.
bool rr_build_final_label_dl(int stage, bool wide_hud, int flash_frames, int flash_total) {
    const int idx = (stage == 4) ? 0 : (stage == 3) ? 1 : 2;
    const u32 rec = rr_ensure_final_text_tex(idx);
    if (!rr_is_valid_rdram_ptr(rec)) return false;

    const u32 bone = nm::addr::player_hud_number_bones;
    const u32 dl_base = static_cast<u32>(nm::view::BoneView(bone).display_list());
    if (!rr_is_valid_rdram_ptr(dl_base)) return false;

    const nm::view::TextTextureView tt(rec);
    const u32 texels = static_cast<u32>(tt.picture_u());
    const int stride = static_cast<int>(static_cast<u16>(tt.pitch_u()));
    const int h      = static_cast<int>(static_cast<u16>(tt.height_u()));
    const int w      = static_cast<int>(static_cast<u16>(static_cast<s16>(tt.width())));
    if (!rr_is_valid_rdram_ptr(texels) || stride < 16 || (stride & 15) != 0 || h <= 0 || w <= 0) return false;

    const int bpr = stride / 2;
    int rows = 4096 / bpr;
    if (rows > h) rows = h;
    if (rows <= 0) return false;
    const u32 words = static_cast<u32>(bpr) / 8u;
    const u32 dxt = (2048u + words - 1u) / words;

    // Smooth highlight pulse easing out over flash_total frames.
    const float ft = (flash_frames > 0 && flash_total > 0)
        ? std::clamp(static_cast<float>(flash_frames) / static_cast<float>(flash_total), 0.0f, 1.0f)
        : 0.0f;
    const float pop = ft * ft; // quick punchy pop that settles cleanly

    // Emphasis hierarchy: FINAL FOUR and FINAL TWO get strongest emphasis; FINAL THREE is clean and distinct.
    u32 base_rgba = 0xF4F6FFFFu;
    u32 flash_rgba = 0xFFFFFFFFu;
    u32 outline_base = 0x06060AF4u;
    u32 outline_flash = 0x303848FAu;
    float max_scale = wide_hud ? 1.06f : 1.08f;
    if (stage == 4) {
        base_rgba     = 0xFFE248FFu; // crisp championship gold
        flash_rgba    = 0xFFFFE8FFu; // bright white-gold highlight
        outline_base  = 0x0A0602F6u;
        outline_flash = 0xF08814FFu; // warm amber glow during change
        max_scale     = wide_hud ? 1.08f : 1.18f;
    } else if (stage == 2) {
        base_rgba     = 0xFF6828FFu; // vivid crimson-gold
        flash_rgba    = 0xFFFFEEFFu; // blazing highlight
        outline_base  = 0x100202F8u;
        outline_flash = 0xFF2814FFu; // fiery red-gold halo during change
        max_scale     = wide_hud ? 1.08f : 1.22f;
    }

    const u32 main_rgba = rr_lerp_rgba(base_rgba, flash_rgba, ft);
    const u32 edge_rgba = rr_lerp_rgba(outline_base, outline_flash, pop);
    const float scale = 1.0f + (max_scale - 1.0f) * pop;

    const float sw = static_cast<float>(w) * scale;
    const float sh = static_cast<float>(h) * scale;
    const float base_y = wide_hud ? 1.0f : 18.0f;
    // 4-in-ring: centered at x=240 between left & right HUD panels.
    // Wide HUD (>4): right-aligned to x=222 so it stays clear of the match clock (x=233..305) and y=20 panels.
    const float x0_f = wide_hud ? (222.0f - sw) : (240.0f - 0.5f * sw);
    const float y0_f = wide_hud ? base_y : (base_y - 0.5f * (sh - static_cast<float>(h)));

    const u32 dsdx = static_cast<u32>(std::clamp(static_cast<int>(std::lround(1024.0f / scale)), 256, 4096));
    const u32 dtdy = dsdx;

    u32 dl = dl_base;
    const u32 dl_limit = dl_base + 0x138u * 8u;
    auto emit = [&](u32 w0, u32 w1) {
        if (dl < dl_limit) {
            const nm::view::GfxView cmd(dl);
            cmd.w0_u() = w0;
            cmd.w1_u() = w1;
            dl += 8u;
        }
    };
    auto emit_tr_q = [&](int xq, int yq, int wq, int hq, int s_px, int t_px) {
        if (xq < 0) {
            s_px += static_cast<int>((static_cast<u32>(-xq) * dsdx) >> 12);
            wq += xq;
            xq = 0;
        }
        if (yq < 0) {
            t_px += static_cast<int>((static_cast<u32>(-yq) * dtdy) >> 12);
            hq += yq;
            yq = 0;
        }
        if (wq <= 0 || hq <= 0) return;
        const u32 xl = static_cast<u32>(xq) & 0xFFFu;
        const u32 yl = static_cast<u32>(yq) & 0xFFFu;
        const u32 xh = static_cast<u32>(xq + wq) > 0xFFFu ? 0xFFFu : static_cast<u32>(xq + wq);
        const u32 yh = static_cast<u32>(yq + hq) > 0xFFFu ? 0xFFFu : static_cast<u32>(yq + hq);
        emit(0xE4000000u | (xh << 12) | yh, (xl << 12) | yl);
        emit(0xE1000000u, (static_cast<u32>(s_px << 5) << 16) | (static_cast<u32>(t_px << 5) & 0xFFFFu));
        emit(0xF1000000u, (dsdx << 16) | dtdy);
    };

    // Match HUD 1-cycle XLU setup (with G_TT_NONE so I4 font is unaffected by CI4/CI8 digit TLUTs).
    emit(0xE7000000u, 0u);
    emit(0xE200001Cu, 0x0F0A7008u);
    emit(0xE3000A01u, 0x00000000u); // G_CYC_1CYCLE
    emit(0xE3000E01u, 0x00000000u); // G_TT_NONE
    emit(0xE3000C00u, 0x00000000u);
    emit(0xE3001201u, (scale > 1.01f) ? 0x00002000u : 0x00000000u); // BILERP during scale pop, POINT at 1:1

    constexpr s8 kOff[9][2] = { {-1,0},{1,0},{0,-1},{0,1},{-1,-1},{1,-1},{-1,1},{1,1},{0,0} };
    const int x0_q = static_cast<int>(std::lround(x0_f * 4.0f));
    const int y0_q = static_cast<int>(std::lround(y0_f * 4.0f));
    const int w_q  = static_cast<int>(std::lround(sw * 4.0f));

    for (int r0 = 0; r0 < h; r0 += rows) {
        const int n = (h - r0 < rows) ? (h - r0) : rows;
        const int n_q = static_cast<int>(std::lround(static_cast<float>(n) * scale * 4.0f));
        const int ry_q = y0_q + static_cast<int>(std::lround(static_cast<float>(r0) * scale * 4.0f));

        // Load strip once into TMEM, then draw 8-way outline + main colored text pass.
        emit(0xE7000000u, 0u);
        emit(0xFD000000u | (4u << 21) | (2u << 19), rr_phys_addr(texels + static_cast<u32>(r0 * bpr)));
        emit(0xF5000000u | (4u << 21) | (2u << 19), 0x07000000u);
        emit(0xE6000000u, 0u);
        emit(0xF3000000u, (7u << 24) | (static_cast<u32>(bpr * n / 2 - 1) << 12) | dxt);
        emit(0xE7000000u, 0u);
        emit(0xF5000000u | (4u << 21) | (0u << 19) | (words << 9), 0x00000000u);
        emit(0xF2000000u, (static_cast<u32>((stride - 1) * 4) << 12) | static_cast<u32>((n - 1) * 4));

        // Outline passes (0..7): pure PRIM color with I4 alpha (TEXEL0 * PRIM_A) so edges stay solid & crisp.
        emit(0xE7000000u, 0u);
        emit(rr_cc_w0(8, 16, 1, 3, 8, 16), rr_cc_w1(8, 8, 1, 3, 3, 7, 7, 3, 7, 7));
        emit(0xFA000000u, edge_rgba);
        for (int p = 0; p < 8; ++p) {
            emit_tr_q(x0_q + kOff[p][0] * 4, ry_q + kOff[p][1] * 4, w_q, n_q, 0, 0);
        }

        // Main text pass (8): pure PRIM color with I4 alpha (TEXEL0 * PRIM_A) — zero double-darkening!
        emit(0xE7000000u, 0u);
        emit(rr_cc_w0(8, 16, 1, 3, 8, 16), rr_cc_w1(8, 8, 1, 3, 3, 7, 7, 3, 7, 7));
        emit(0xFA000000u, main_rgba);
        emit_tr_q(x0_q, ry_q, w_q, n_q, 0, 0);
    }

    // Restore standard match HUD RDP state and terminate bone display list.
    emit(0xE7000000u, 0u);
    emit(0xE3000C00u, 0x00080000u);
    emit(0xE3001201u, 0x00002000u);
    emit(0xDF000000u, 0u);
    return true;
}

} // namespace

void reset_rumble_final_hud(void) {
    g_rr_final = RumbleFinalHudState{};
}

void free_rumble_final_hud(void) {
    for (int k = 0; k < 3; ++k) {
        if (rr_is_valid_rdram_ptr(g_rr_final.tex_rec[k])) {
            native::awa_free_text_texture(P<void>(g_rr_final.tex_rec[k]));
            g_rr_final.tex_rec[k] = 0u;
        }
    }
    if (rr_is_valid_rdram_ptr(g_rr_final.str_buf)) {
        native::mem_heap_free(P<void>(g_rr_final.str_buf));
        g_rr_final.str_buf = 0u;
    }
    g_rr_final.stage = 0;
    g_rr_final.flash_frames = 0;
}

// 0..999, or hidden when count < 0, during a scene, or when HUD panels are off).
// Uses ctx->r28 ($gp) to reposition the digits into the top strip for matches
// with more than four wrestlers and to hide all active slots' number objects
// when suppressed.
void draw_rumble_count_any_count(s32 count) {
    const s32 slot_count = nm_slot_count();

    if (native::sh_scene_word_bit_1_set() != 0 || nm::ref<u16>(nm::addr::hud_panels_enabled) == 0u) {
        for (s32 i = 0; i < slot_count; ++i) {
            const u32 group = nm::addr::player_hud_number_bones +
                static_cast<u32>(i) * (3u * nm::consts::RecordSize::kBone);
            set_bone_draw_hidden_flag(group + 0x00u);
            set_bone_draw_hidden_flag(group + nm::consts::RecordSize::kBone);
            set_bone_draw_hidden_flag(group + 2u * nm::consts::RecordSize::kBone);
        }
        return;
    }

    s32 val = static_cast<s32>(static_cast<s16>(count));
    if (val < 0) {
        set_bone_draw_hidden_flag(nm::addr::player_hud_number_bones);
        set_bone_draw_hidden_flag(nm::addr::player_hud_number_bone_1);
        set_bone_draw_hidden_flag(nm::addr::player_hud_number_bone_2);
        return;
    }

    // Standard Royal Rumble (NOT Survival Mode 0x100000 and NOT Team Battle Royal 0x04000000):
    // Replace numeric counter with FINAL FOUR / FINAL THREE / FINAL TWO when total eligible
    // remaining (in-ring + backstage waiting) hits 4, 3, or 2; clear cleanly on winner presentation.
    const bool is_royal_rumble =
        ((nm::match_flags() & 0x4000) != 0) &&
        ((nm::match_flags() & 0x04000000) == 0) &&
        ((nm::match_rules() & 0x100000) == 0);
    if (is_royal_rumble) {
        const bool match_ended = (nm::result_up() != 0 || nm::match_done() != 0 || val < 2);
        if (match_ended) {
            if (g_rr_final.stage != 0) {
                g_rr_final.stage = 0;
                g_rr_final.flash_frames = 0;
                nm::rw_rumble_count_digits() = -1;
                nm::ref<s8>(nm::addr::rw_rumble_count_digits + 1u) = -1;
                nm::ref<s8>(nm::addr::rw_rumble_count_digits + 2u) = -1;
                std::fprintf(stderr, "[rumble-hud] Final countdown marker cleared (winner/end, rem=%d)\n", int(val));
            }
            if (nm::result_up() != 0 || nm::match_done() != 0) {
                set_bone_draw_hidden_flag(nm::addr::player_hud_number_bones);
                set_bone_draw_hidden_flag(nm::addr::player_hud_number_bone_1);
                set_bone_draw_hidden_flag(nm::addr::player_hud_number_bone_2);
                return;
            }
        } else if (val >= 2 && val <= 4) {
            const bool wide_hud = (slot_count > nm::consts::Slots::kStockSlotCount);
            if (g_rr_final.stage != val) {
                const int prev = g_rr_final.stage;
                g_rr_final.stage = val;
                g_rr_final.flash_total = (val == 2) ? 60 : (val == 4 ? 48 : 28);
                g_rr_final.flash_frames = g_rr_final.flash_total;
                // Invalidate numeric digit cache so returning to digits always rebuilds cleanly.
                nm::rw_rumble_count_digits() = -1;
                nm::ref<s8>(nm::addr::rw_rumble_count_digits + 1u) = -1;
                nm::ref<s8>(nm::addr::rw_rumble_count_digits + 2u) = -1;
                std::fprintf(stderr, "[rumble-hud] Countdown label -> %s (prev=%d, rem=%d, wide=%d)\n",
                             (val == 4) ? "FINAL FOUR" : (val == 3 ? "FINAL THREE" : "FINAL TWO"),
                             prev, int(val), wide_hud ? 1 : 0);
                native::comm_emit_event(comm::EV_RUMBLE_FINAL_FOUR, -1, -1, int(val));
            }
            if (rr_build_final_label_dl(val, wide_hud, g_rr_final.flash_frames, g_rr_final.flash_total)) {
                if (g_rr_final.flash_frames > 0) g_rr_final.flash_frames--;
                clear_bone_draw_hidden_flag(nm::addr::player_hud_number_bones);
                set_bone_draw_hidden_flag(nm::addr::player_hud_number_bone_1);
                set_bone_draw_hidden_flag(nm::addr::player_hud_number_bone_2);
                return;
            }
        } else if (g_rr_final.stage != 0) {
            // Returning above 4 (e.g., Continue-mode rejoin or fresh Rumble): reset cleanly to numeric counter.
            g_rr_final.stage = 0;
            g_rr_final.flash_frames = 0;
            nm::rw_rumble_count_digits() = -1;
            nm::ref<s8>(nm::addr::rw_rumble_count_digits + 1u) = -1;
            nm::ref<s8>(nm::addr::rw_rumble_count_digits + 2u) = -1;
        }
    }

    if (val >= 999) {
        val = 999;
    }

    const u32 units = static_cast<u32>(val % 10);
    const u32 tens = static_cast<u32>((val / 10) % 10);
    const u32 hundreds = static_cast<u32>(val / 100);

    const bool wide_hud = (slot_count > nm::consts::Slots::kStockSlotCount);
    const s32 y_bits = wide_hud ? 0 : nm::rw_rumble_count_y();
    const s32 base_x = wide_hud ? 0xCB : 0xF3;

    if (units != (static_cast<u32>(static_cast<s32>(nm::rw_rumble_count_digits())) & 0xFFFFu)) {
        nm::rw_rumble_count_digits() = static_cast<s8>(units);
        native::maf_build_picture_display_list(
            P<void>(nm::addr::player_hud_number_bones),
            P<void>(nm::addr::hud_digit_pictures + units * 8u),
            static_cast<f32>(base_x),
            y_bits);
    }

    if (tens != static_cast<u32>(nm::ref<u8>(nm::addr::rw_rumble_count_digits + 1u))) {
        nm::ref<s8>(nm::addr::rw_rumble_count_digits + 1u) = static_cast<s8>(tens);
        native::maf_build_picture_display_list(
            P<void>(nm::addr::player_hud_number_bone_1),
            P<void>(nm::addr::hud_digit_pictures + tens * 8u),
            static_cast<f32>(base_x - 14),
            y_bits);
    }

    if (hundreds != static_cast<u32>(static_cast<s32>(nm::ref<s8>(nm::addr::rw_rumble_count_digits + 2u)))) {
        nm::ref<s8>(nm::addr::rw_rumble_count_digits + 2u) = static_cast<s8>(hundreds);
        native::maf_build_picture_display_list(
            P<void>(nm::addr::player_hud_number_bone_2),
            P<void>(nm::addr::hud_digit_pictures + hundreds * 8u),
            static_cast<f32>(base_x - 28),
            y_bits);
    }

    clear_bone_draw_hidden_flag(nm::addr::player_hud_number_bones);
    clear_bone_draw_hidden_flag(nm::addr::player_hud_number_bone_1);
    clear_bone_draw_hidden_flag(nm::addr::player_hud_number_bone_2);
}

// Builds the camera's packed 16-bit slot mask across the active match slot
// count in ctx->r28 ($gp): bits 0..5 for slots in play and in camera view,
// bits 6..11 (0x40 << i) for out-of-play or unused slots up to 6, and bits
// 0x1000 / 0x2000 for in-view camera flags. Also records the 32-bit rw_cam_play
// and rw_cam_view bitsets for wide-slot camera readers.
s32 camera_slot_mask_any_count(void) {
    const s32 slot_count = nm_slot_count();
    u32 play_set = 0u;
    u32 view_set = 0u;
    u32 mask = 0u;

    for (s32 slot = 0; slot < slot_count; ++slot) {
        const nm::view::WrestlerView wrestler =
            nm::view::WrestlerView(nm::addr::wrestler_records)[slot];
        const u32 slot_bit = 1u << (static_cast<u32>(slot) & 31u);

        if (wrestler.superstar() != nm::consts::Slots::kEmptySuperstar) {
            if (!(wrestler.match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated)) {
                play_set |= slot_bit;
                if (wrestler.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay) {
                    if (static_cast<u32>(slot) < static_cast<u32>(nm::consts::Slots::kMaxEngineSlotCount)) {
                        mask |= slot_bit;
                    }
                    if (wrestler.flags_80() & nm::consts::WrestlerFlags::Flags80::kCameraInViewMask) {
                        mask |= nm::consts::MatchWords::kCameraFlagA;
                    }
                    mask |= (static_cast<u32>(wrestler.area_bits()) << 11) & nm::consts::MatchWords::kCameraFlagB;
                    view_set |= slot_bit;
                }
            } else if (static_cast<u32>(slot) < static_cast<u32>(nm::consts::Slots::kMaxEngineSlotCount)) {
                mask |= (static_cast<u32>(nm::consts::MatchWords::kCameraOutOfPlayBase) << (static_cast<u32>(slot) & 31u));
            }
        } else {
            play_set |= slot_bit;
        }
    }

    for (s32 slot = (slot_count > 0) ? slot_count : 0; slot < nm::consts::Slots::kMaxEngineSlotCount; ++slot) {
        mask |= (static_cast<u32>(nm::consts::MatchWords::kCameraOutOfPlayBase) << static_cast<u32>(slot));
    }

    nm::rw_cam_play() = static_cast<s32>(play_set);
    nm::rw_cam_view() = static_cast<s32>(view_set);
    return static_cast<s32>(mask & 0xFFFFu);
}

// Selects the post-match result music track across all active slots in ctx->r28
// ($gp). Returns 0xA when rule 0x100000 is active and slot 0 did not win;
// otherwise returns the last winner's entrance theme if within 0x17..0x4F, or
// the default result track 0x16.
s32 result_music_any_count(void) {
    const s32 slot_count = nm_slot_count();

    if ((static_cast<u32>(nm::match_rules()) & nm::consts::MatchRules::kRule100000) &&
        !(static_cast<u32>(nm::match_result_bits()) & nm::consts::MatchResultBits::kWinnerSlot0)) {
        return nm::consts::ResultMusic::kRule100000Slot0Lost;
    }

    s32 music = nm::consts::ResultMusic::kDefaultTrack;
    if (slot_count > 0) {
        s32 winner = nm::consts::Slots::kNoSlot;
        for (s32 slot = 0; slot < slot_count; ++slot) {
            if (slot_winner_bit(slot) != 0u) {
                winner = slot;
            }
        }

        const s32 winner_slot = static_cast<s32>(static_cast<s16>(winner));
        if (winner_slot >= 0) {
            const s32 superstar =
                static_cast<s32>(static_cast<s16>(native::wh_slot_superstar(winner_slot)));
            const s32 costume =
                static_cast<s32>(static_cast<s16>(native::wh_slot_costume(winner_slot)));
            if (superstar > 0) {
                const s32 theme = native::media_entrance_song(superstar, costume);
                music = theme;
                if (static_cast<u32>((theme + 0xFFE9) & 0xFFFF) >= 0x39u) {
                    music = nm::consts::ResultMusic::kDefaultTrack;
                }
            }
        }
    }

    return static_cast<s32>(static_cast<s16>(music));
}

// Returns the outcome code for results-table column `column` (1 = winner,
// 2 = loser, 3 = no winner). Delegates to the standard slot_win_or_loss helper
// unless results_columns_fill remapped the columns for a wide Royal Rumble.
s32 results_column_outcome(s32 column) {
    if (static_cast<u8>(nm::rw_results_columns_remapped()) == 0u) {
        return native::glc_slot_win_or_loss(static_cast<u32>(column));
    }

    const s32 slot = static_cast<s32>(
        nm::ref<s8>(nm::addr::rw_results_column_slots + static_cast<u32>(column & 3)));

    const u32 low_winners = static_cast<u32>(nm::match_result_bits()) & nm::consts::MatchResultBits::kWinnerSlotMask;
    const u32 wide_winners = static_cast<u32>(nm::rw_wide_winner_bits()) & 0x0FFFFFFFu;
    if (low_winners == 0u && wide_winners == 0u) {
        return 3;
    }

    if (slot < 0) {
        return 2;
    }

    return (slot_winner_bit(slot) != 0u) ? 1 : 2;
}

// Multiplies two row-major 4x4 float matrices (`result = left * right`),
// preserving the exact N64 row-by-row multiplication and left-to-right addition
// order without floating-point reassociation.
void multiply_matrices(P<void> left, P<void> right, P<void> result) {
    const nm::view::MtxFView a(left);
    const nm::view::MtxFView b(right);
    const nm::view::MtxFView out(result);

    {
        const f32 r0 = a.m00();
        const f32 r1 = a.m01();
        const f32 r2 = a.m02();
        const f32 r3 = a.m03();
        out.m00() = (((r0 * b.m00()) + (r1 * b.m10())) + (r2 * b.m20())) + (r3 * b.m30());
        out.m01() = (((r0 * b.m01()) + (r1 * b.m11())) + (r2 * b.m21())) + (r3 * b.m31());
        out.m02() = (((r0 * b.m02()) + (r1 * b.m12())) + (r2 * b.m22())) + (r3 * b.m32());
        out.m03() = (((r0 * b.m03()) + (r1 * b.m13())) + (r2 * b.m23())) + (r3 * b.m33());
    }
    {
        const f32 r0 = a.m10();
        const f32 r1 = a.m11();
        const f32 r2 = a.m12();
        const f32 r3 = a.m13();
        out.m10() = (((r0 * b.m00()) + (r1 * b.m10())) + (r2 * b.m20())) + (r3 * b.m30());
        out.m11() = (((r0 * b.m01()) + (r1 * b.m11())) + (r2 * b.m21())) + (r3 * b.m31());
        out.m12() = (((r0 * b.m02()) + (r1 * b.m12())) + (r2 * b.m22())) + (r3 * b.m32());
        out.m13() = (((r0 * b.m03()) + (r1 * b.m13())) + (r2 * b.m23())) + (r3 * b.m33());
    }
    {
        const f32 r0 = a.m20();
        const f32 r1 = a.m21();
        const f32 r2 = a.m22();
        const f32 r3 = a.m23();
        out.m20() = (((r0 * b.m00()) + (r1 * b.m10())) + (r2 * b.m20())) + (r3 * b.m30());
        out.m21() = (((r0 * b.m01()) + (r1 * b.m11())) + (r2 * b.m21())) + (r3 * b.m31());
        out.m22() = (((r0 * b.m02()) + (r1 * b.m12())) + (r2 * b.m22())) + (r3 * b.m32());
        out.m23() = (((r0 * b.m03()) + (r1 * b.m13())) + (r2 * b.m23())) + (r3 * b.m33());
    }
    {
        const f32 r0 = a.m30();
        const f32 r1 = a.m31();
        const f32 r2 = a.m32();
        const f32 r3 = a.m33();
        out.m30() = (((r0 * b.m00()) + (r1 * b.m10())) + (r2 * b.m20())) + (r3 * b.m30());
        out.m31() = (((r0 * b.m01()) + (r1 * b.m11())) + (r2 * b.m21())) + (r3 * b.m31());
        out.m32() = (((r0 * b.m02()) + (r1 * b.m12())) + (r2 * b.m22())) + (r3 * b.m32());
        out.m33() = (((r0 * b.m03()) + (r1 * b.m13())) + (r2 * b.m23())) + (r3 * b.m33());
    }
}

// Copies the 19 body-point positions (bones 1..19) from each active wrestler's
// skeletal model into his wrestler record (+0x120..), then replaces the root
// body point (+0x120..+0x128) with the midpoint of bones 1 and 23. Processes
// all active wrestlers (`nm_slot_count()`).
void copy_body_points_from_models(void) {
    const s32 slot_count = nm_slot_count();
    const f64 half = nm::body_points_f64_0p5();

    if (slot_count <= 0) {
        return;
    }

    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    u32 bone_z_base = nm::addr::wrestler_place_z;

    for (s32 man = 0; man < slot_count; ++man) {
        const u32 bones =
            nm::addr::slot_bone_bounds + static_cast<u32>(man) * 0xB24u + 0x54u;
        const nm::view::WrestlerView wrestler = wrestlers[man];
        const u32 body_points_base = wrestler.addr() + nm::field::Wrestler::body_x;

        u32 bone_z = bone_z_base;
        if (auto* wrec = nm::state::wrestler_at(wrestler.addr())) {
            for (u32 idx = 0u; idx < 57u; idx += 3u, bone_z += 0x7Cu) {
                wrec->body_pts[idx + 0u] = nm::ref<f32>(bone_z - 8u);
                wrec->body_pts[idx + 1u] = nm::ref<f32>(bone_z - 4u);
                wrec->body_pts[idx + 2u] = nm::ref<f32>(bone_z);
            }
        } else {
            for (u32 point_off = 0; point_off < 0xE4u; point_off += nm::consts::RecordSize::kVec3f, bone_z += 0x7Cu) {
                const u32 out_pt = body_points_base + point_off;
                nm::ref<f32>(out_pt + 0u) = nm::ref<f32>(bone_z - 8u);
                nm::ref<f32>(out_pt + 4u) = nm::ref<f32>(bone_z - 4u);
                nm::ref<f32>(out_pt + 8u) = nm::ref<f32>(bone_z);
            }
        }

        const f32 x0 = nm::ref<f32>(bones + 0x7Cu);
        const f32 x1 = nm::ref<f32>(bones + 0xAA8u);
        const f32 y0 = nm::ref<f32>(bones + 0x80u);
        const f32 y1 = nm::ref<f32>(bones + 0xAACu);
        const f32 z0 = nm::ref<f32>(bones + 0x84u);
        const f32 z1 = nm::ref<f32>(bones + 0xAB0u);

        bone_z_base += 0xB24u;

        wrestler.body_x() = static_cast<f32>(half * static_cast<f64>(x0 + x1));
        wrestler.body_y() = static_cast<f32>(half * static_cast<f64>(y0 + y1));
        wrestler.body_z() = static_cast<f32>(half * static_cast<f64>(z0 + z1));
    }
}

// Loads a slot's replay-worthy bitmask from rw_slot_replay_bits for byte offset
// `slot_offset` (slot * 4). For slots 6 and above (offset >= 0x18), also sets the
// slot's individual bit in the wide replay-worthy bitmask rw_rp_worthy.
s32 mark_replay_worthy_wide_slot_native(s32 slot_offset) {
    const u32 slot_x4 = static_cast<u32>(slot_offset);
    const s32 replay_bit = nm::ref<s32>(nm::addr::rw_slot_replay_bits + slot_x4);
    if (slot_x4 >= 0x18u) {
        const u32 wide_bit = 1u << ((slot_x4 >> 2) & 31u);
        nm::rw_rp_worthy() =
            static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::rw_rp_worthy())) | wide_bit);
    }
    return replay_bit;
}

} // namespace game
