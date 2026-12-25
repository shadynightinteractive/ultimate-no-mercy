// native_rom_hook_orig_hud.cpp -- Clean native C++ original-tier implementations
// for wrestler rope rebound (state 4), match HUD panel updates, and Royal Rumble /
// run-in entrant walk-in (state 163).

#include <cstdint>
#include "lift_call.h"
#include "lift_bases.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "nm_constants.h"
#include "native_direct_call.h"
#include "native_hud_layout.h"
#include "nm_libultra.h"

namespace native {
namespace {

// Copies the 8-word (16-color CI4) HUD palette for `wanted_layout` into `panel`'s
// live HUD picture palette buffer whenever the panel's selected layout changes.
void apply_hud_layout_palette(u32 panel, u8 wanted_layout) {
    const auto choice_ref = nm::ref<u8>(nm::addr::player_hud_palette_choice + panel);
    if (wanted_layout == (u8)choice_ref) {
        return;
    }
    const u32 src = nm::ref<u32>(nm::addr::hud_layout_palette_lists + (u32)wanted_layout * 8u);
    const u32 dst = nm::ref<u32>(nm::addr::player_hud_picture_palettes + panel * 8u);
    for (u32 i = 0; i < 8u; ++i) {
        nm::ref<s32>(dst + i * 4u) = nm::ref<s32>(src + i * 4u);
    }
    choice_ref = wanted_layout;
}

// Reproduces the MIPS unsigned float-to-word truncation sequence (`trunc.w.s` with
// 2^31 bias fold) used by the HUD spirit color ramp.
s32 trunc_f32_to_u32_bits(f32 x) {
    if (x >= 2.1474836e9f) {
        return LIFT_TRUNC_W_S(x - 2.1474836e9f) | (s32)0x80000000u;
    }
    return LIFT_TRUNC_W_S(x);
}

// Reproduces the MIPS unsigned double-to-word truncation sequence (`trunc.w.d` with
// 2^31 bias fold) used by the HUD spirit flash blend.
s32 trunc_f64_to_u32_bits(f64 x, f64 two_pow_31) {
    if (two_pow_31 <= x) {
        return LIFT_TRUNC_W_D(x - two_pow_31) | (s32)0x80000000u;
    }
    return LIFT_TRUNC_W_D(x);
}

// Native equivalent of the six-man engine's `take_sequence_lock_any_count` helper:
// checks whether any other slot holds the walk-in sequence lock (including wide slots
// 4+ tracked in `nm::rw_seq_lock()` when `his_bit & 0x1000` is set), and sets this
// slot's wide bit only when no other holder is present. Returns a non-zero mask of
// blocking holders, or 0 if the lock may be taken.
u32 take_sequence_lock(s16 slot, u16 his_bit, u16 lock_word) {
    if ((his_bit & nm::consts::MatchWords::kLockWideSlot) == 0u) {
        return (u32)lock_word & ((u32)his_bit ^ 0x300Fu);
    }
    const u32 wide_bit = 1u << ((s32)slot & 31);
    const u32 wide_word = ((lock_word & nm::consts::MatchWords::kLockWideSlot) != 0u) ? (u32)nm::rw_seq_lock() : 0u;
    const u32 holders = (wide_word & ~wide_bit) | ((u32)lock_word & 0x200Fu);
    if (holders == 0u) {
        nm::rw_seq_lock() = (s32)(wide_word | wide_bit);
    }
    return holders;
}

// Native equivalent of the six-man engine's `release_sequence_lock_any_count` helper:
// clears this slot's bit in `nm::rw_seq_lock()` for wide slots (4+) and returns the
// updated 16-bit lock word with `his_bit` cleared once no other wide slot remains.
u16 release_sequence_lock(s16 slot, u16 his_bit, u16 lock_word) {
    if ((his_bit & nm::consts::MatchWords::kLockWideSlot) == 0u) {
        return (u16)(lock_word & ~his_bit);
    }
    const u32 wide_word = (u32)nm::rw_seq_lock() & ~(1u << ((s32)slot & 31));
    nm::rw_seq_lock() = (s32)wide_word;
    return (wide_word == 0u) ? (u16)(lock_word & ~his_bit) : lock_word;
}

}  // namespace

// Advances wrestler state 4 (running rope rebound): starts the rebound animation and
// faces the rope side (phase 0), knocks apron wrestlers off while optionally allowing
// springboard/rebound-stop inputs (phase 1), launches the wrestler back across the
// ring into state 3 or idle state 1 (phase 2), handles springboard rebound follow-ups
// (phases 3-4), and drives the angled slide-into-ropes rebound sequence (phases 5-7).
void orig_wrestler_state_4_rope_rebound(P<void> step) {
    const nm::view::StepContextView step_ctx(step);
    const P<void> his_ptr = step_ctx.his_record();
    const nm::view::WrestlerView wrestler(his_ptr);
    const u32 phase = (u32)(s32)wrestler.phase();

    wrestler.last_hopped() = -1;
    wrestler.flags_80() = (u16)((u16)wrestler.flags_80() | nm::consts::WrestlerFlags::Flags80::kRopeReboundStepping);

    if (phase >= 8u) {
        return;
    }

    auto advance_rebound_anim = [&](s32 anim_file_id) {
        native::ama_start_animation(his_ptr, (u32)anim_file_id, 1);
        const s32 corner = (s32)(s16)wrestler.corner();
        const s32 new_facing = nm::ref<s32>(nm::addr::side_angles_2 + (u32)(corner * 4));
        wrestler.phase() = (s32)wrestler.phase() + 1;
        wrestler.facing() = new_facing;
    };

    auto enter_running_phase_2 = [&]() {
        native::wh_change_state((s32)his_ptr.a, static_cast<s32>(nm::consts::WrestlerStateId::kRunning));
        const u8 tie_up = (u8)wrestler.tie_up_bits();
        wrestler.phase() = 2;
        wrestler.tie_up_bits() = (u8)(tie_up & static_cast<u8>(~nm::consts::WrestlerFlags::Misc::kTieUpBit02));
    };

    switch (phase) {
    case 0: {
        const s32 anim_id = (((u8)wrestler.held_flags() & nm::consts::WrestlerFlags::Misc::kHeldFlagsBit01) == 0u)
            ? 0x2EB1
            : (native::pmc_held_weapon_kind(his_ptr) * 2 + 0x2EB7);
        native::ama_start_animation(his_ptr, (u32)anim_id, 1);

        const s32 corner = (s32)(s16)wrestler.corner();
        const u16 bounces_left = (u16)wrestler.unknown_bc();
        const s32 new_facing = nm::ref<s32>(nm::addr::side_angles + (u32)(corner * 4));
        wrestler.unknown_bc() = (s16)(u16)(bounces_left - 1u);
        wrestler.phase() = (s32)wrestler.phase() + 1;
        wrestler.spirit_floor() = (s16)(u16)((u16)wrestler.spirit_floor() + 1u);
        wrestler.facing() = new_facing;
        [[fallthrough]];
    }
    case 1: {
        native::hfs_knock_men_off_apron(his_ptr, 0x800);
        native::gam_move_by_rope_rebound_file(his_ptr);

        bool started_springboard = false;
        if (((u8)wrestler.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kManager) == 0u &&
            ((u8)wrestler.held_flags() & nm::consts::WrestlerFlags::Misc::kHeldFlagsBit01) == 0u &&
            (static_cast<u32>(static_cast<s32>(nm::view::MatchInfoView(wrestler.match_info()).ability_bits())) &
             nm::consts::WrestlerFlags::Misc::kAbilitySpringboard) != 0u) {
            const u16 run_flags = (u16)wrestler.run_flags();
            if ((run_flags & nm::consts::WrestlerFlags::RunFlags::kBit20) != 0u &&
                (run_flags & nm::consts::WrestlerFlags::RunFlags::kSpringboardBlockMask) == 0u) {
                const bool can_rebound_special =
                    (s16)wrestler.spirit_floor() == 1 &&
                    (((u8)wrestler.meter_flags() & nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04) != 0u ||
                     ((u8)nm::view::WrestlerView(step_ctx.target_record()).meter_flags() &
                      nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04) == 0u) &&
                    (s16)wrestler.anim_frame() < 3 &&
                    ((u16)step_ctx.controls_pressed() & nm::consts::Controller::kReboundSpecialButtons) != 0u &&
                    native::gla_roll_chance_by_kind((s32)his_ptr.a, P<void>(0u), 3u) != 0;
                if (can_rebound_special) {
                    if (((u16)step_ctx.controls_pressed() & nm::consts::Controller::kReboundSpecialHoldButton) == 0u) {
                        native::ama_start_animation(his_ptr, 0x2EB3u, 1);
                        wrestler.phase() = 3;
                        started_springboard = true;
                    } else {
                        wrestler.run_flags() = (u16)(
                            (u16)wrestler.run_flags() | nm::consts::WrestlerFlags::RunFlags::kBit200);
                    }
                }
            }
        }

        if (!started_springboard && (s16)wrestler.anim_frames_left() <= 0) {
            advance_rebound_anim((s32)(s16)wrestler.anim_file() + 1);
        }
        break;
    }
    case 2:
        native::gam_move_by_rope_rebound_file(his_ptr);
        if ((s16)wrestler.anim_frames_left() <= 0) {
            wrestler.corner() = (s16)((u16)wrestler.corner() ^ 2u);
            const f32 step_len = native::caa_walk_step_length(his_ptr, 8);
            native::math_vector_from_angle((s32)wrestler.facing(), step_len,
                wrestler.field_ptr<void>(nm::field::Wrestler::slide_x));

            const u16 run_flags = (u16)wrestler.run_flags();
            wrestler.run_flags() = (u16)(
                run_flags & static_cast<u16>(~nm::consts::WrestlerFlags::RunFlags::kBit80));

            // The original word load at +0x84 masks bits 0x220, which lie in the low
            // halfword (+0x86, `run_flags`) on big-endian N64 memory.
            if (((u16)wrestler.run_flags() & nm::consts::WrestlerFlags::RunFlags::kReboundExitMask) ==
                nm::consts::WrestlerFlags::RunFlags::kBit20) {
                if ((s16)wrestler.spirit_floor() >= 2) {
                    native::wh_change_state((s32)his_ptr.a, static_cast<s32>(nm::consts::WrestlerStateId::kIdle));
                } else {
                    enter_running_phase_2();
                }
            } else {
                const s16 bounces_before = (s16)wrestler.unknown_bc();
                wrestler.run_flags() = (u16)(
                    (run_flags & nm::consts::WrestlerFlags::RunFlags::kReboundKeepMask) |
                    nm::consts::WrestlerFlags::RunFlags::kRunningMask);
                if (bounces_before < 0) {
                    wrestler.unknown_bc() = -1;
                }
                if ((s16)wrestler.unknown_bc() == 0) {
                    native::wh_change_state((s32)his_ptr.a, static_cast<s32>(nm::consts::WrestlerStateId::kRunning));
                    wrestler.phase() = 3;
                } else {
                    enter_running_phase_2();
                }
            }
        }
        break;
    case 3:
        native::gam_move_by_rope_rebound_file(his_ptr);
        if ((s16)wrestler.anim_frames_left() <= 0) {
            advance_rebound_anim(0x2EB4);
        }
        break;
    case 4:
        native::gam_move_by_rope_rebound_file(his_ptr);
        native::maf_on_animation_ending(step, 0x44);
        break;
    case 5: {
        const s32 anim_id = (((u8)wrestler.held_flags() & nm::consts::WrestlerFlags::Misc::kHeldFlagsBit01) == 0u)
            ? 0x2EB6
            : (native::pmc_held_weapon_kind(his_ptr) + 0x2EC3);
        native::ama_start_animation(his_ptr, (u32)anim_id, 3);

        const f32 step_len = native::caa_walk_step_length(his_ptr, 8);
        const s32 corner_a = (s32)(s16)wrestler.corner();
        const s32 side_angle = nm::ref<s32>(nm::addr::side_angles + (u32)(corner_a * 4));
        native::math_vector_from_angle(side_angle, step_len, wrestler.field_ptr<void>(nm::field::Wrestler::slide_x));

        const s32 corner_b = (s32)(s16)wrestler.corner();
        const s32 target_angle = nm::ref<s32>(nm::addr::side_angles_2 + (u32)(corner_b * 4));
        const s32 delta = native::math_angle_difference(target_angle, (s32)wrestler.facing());
        wrestler.slide_steps() = 0;
        wrestler.phase() = (s32)wrestler.phase() + 1;
        wrestler.slide_turn() = delta / 6;
        [[fallthrough]];
    }
    case 6: {
        const s16 next_slide_steps = (s16)((u16)wrestler.slide_steps() + 1u);
        wrestler.slide_steps() = next_slide_steps;
        if (next_slide_steps < 7) {
            wrestler.facing() = native::math_add_angles((s32)wrestler.facing(), (s32)wrestler.slide_turn());
        }

        native::qcs_move_wrestler_by((s32)his_ptr.a, (s32)wrestler.field_ptr<void>(nm::field::Wrestler::slide_x).a);
        const s32 wall_hit = native::eng_push_out_of_walls((s32)his_ptr.a, 0x3F800000 /* 1.0f */, 0, 2);

        if ((wall_hit & 0xFFFF) != 0) {
            const s32 corner = (s32)(s16)wrestler.corner();
            const u16 stick_bits = nm::ref<u16>(nm::addr::side_stick_bits + (u32)(corner * 2));
            if (((s32)stick_bits & wall_hit) != 0) {
                const s32 anim_offset =
                    (((u8)wrestler.held_flags() & nm::consts::WrestlerFlags::Misc::kHeldFlagsBit01) == 0u) ? -1 : -4;
                native::ama_start_animation(his_ptr, (u32)((s32)(s16)wrestler.anim_file() + anim_offset), 3);

                const s32 new_corner = (s32)(s16)wrestler.corner();
                wrestler.phase() = (s32)wrestler.phase() + 1;
                wrestler.spirit_floor() = (s16)(u16)((u16)wrestler.spirit_floor() + 1u);
                wrestler.facing() = nm::ref<s32>(nm::addr::side_angles_2 + (u32)(new_corner * 4));
            }
        }
        break;
    }
    case 7:
        native::hfs_knock_men_off_apron(his_ptr, 0x800);
        if ((s16)wrestler.anim_frames_left() <= 0) {
            wrestler.corner() = (s16)((u16)wrestler.corner() ^ 2u);
            const f32 step_len = native::caa_walk_step_length(his_ptr, 8);
            native::math_vector_from_angle((s32)wrestler.facing(), step_len,
                wrestler.field_ptr<void>(nm::field::Wrestler::slide_x));

            wrestler.tie_up_bits() = (u8)(
                (u8)wrestler.tie_up_bits() & static_cast<u8>(~nm::consts::WrestlerFlags::Misc::kTieUpBit02));
            wrestler.run_flags() = (u16)(
                ((u16)wrestler.run_flags() & static_cast<u16>(~nm::consts::WrestlerFlags::RunFlags::kBit80)) |
                nm::consts::WrestlerFlags::RunFlags::kRunningMask);
            native::wh_change_state((s32)his_ptr.a, static_cast<s32>(nm::consts::WrestlerStateId::kRunning));
            wrestler.phase() = 2;
        }
        break;
    }
}

// Updates every placed player HUD panel each frame: refreshes the in-view mask for 3+
// player matches, selects and copies changed panel palettes (including SPECIAL highlights),
// updates each slot's spirit meter, rise/fall flash blend, out-of-view dimming, pulse
// sizing, SPECIAL/DANGER/status-mark quads, spirit-bar quads, panel visibility flags, and
// tag/cage-escape markers before incrementing the HUD frame counter.
void orig_update_hud_panels(void) {
    const u16 placed_initial = (u16)nm::hud_placed_players();
    const bool wide_8 = native::hud_wide_8_active();
    const bool compact_12 = native::hud_compact_12_active();
    static bool s_last_wide_8 = false;
    static bool s_last_compact_12 = false;
    static u16 s_last_placed = 0u;
    if (placed_initial > 6u && (wide_8 != s_last_wide_8 || compact_12 != s_last_compact_12 || placed_initial != s_last_placed)) {
        s_last_wide_8 = wide_8;
        s_last_compact_12 = compact_12;
        s_last_placed = placed_initial;
        // Re-place non-Rumble >6 HUD panels immediately if aspect ratio or compact mode changed mid-match.
        if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kEntrantRotation) == 0u &&
            !native::slots_is_live()) {
            native::gcf_place_player_hud_parts();
        }
    } else if (placed_initial <= 6u) {
        s_last_wide_8 = wide_8;
        s_last_compact_12 = compact_12;
        s_last_placed = placed_initial;
    }

    if (placed_initial >= 3u) {
        const u32 legacy_mask = (u32)game::camera_slot_mask_any_count();
        const u32 wide_view = static_cast<u32>(nm::rw_cam_view());
        const u32 in_view_bits = (wide_view != 0u) ? wide_view : (legacy_mask & 0x3Fu);
        if ((in_view_bits & 0xFFFFu) != (u32)(u16)nm::hud_men_in_view_bits()) {
            nm::hud_men_in_view_bits() = (u16)(in_view_bits & 0xFFFFu);
        }

        if ((u16)nm::hud_placed_players() != 0u) {
            u32 panel = 0u;
            do {
                const u32 slot_off = panel * 0xCu;
                const s32 match_flags = (s32)nm::match_flags();
                const s32 in_view_bit = ((s32)in_view_bits >> (panel & 31u)) & 1;
                const s32 controller_val = nm::ref<s32>(nm::addr::match_slot_controllers + panel * 4u);

                u32 wanted_layout;
                if ((static_cast<u32>(match_flags) & nm::consts::MatchFlags::kMultiSideMask) != 0u) {
                    wanted_layout = (u32)(in_view_bit | (controller_val * 2));
                    if ((static_cast<u32>(match_flags) & nm::consts::MatchFlags::kBit80000) != 0u &&
                        controller_val > 0) {
                        wanted_layout -= 2u;
                    }
                } else {
                    const u32 slot_bit1 = (u32)nm::ref<u8>(nm::addr::player_hud_slots + slot_off) & 2u;
                    wanted_layout = (slot_bit1 | (u32)in_view_bit) + 2u;
                    if (controller_val == 1 &&
                        (static_cast<u32>(match_flags) & nm::consts::MatchFlags::kBit80000) != 0u) {
                        wanted_layout = 0u;
                    }
                }

                if (nm::ref<u8>(nm::addr::player_hud_slot_pulse + slot_off) < 2u &&
                    (native::wh_slot_special_lit((s32)panel) != 0 ||
                     nm::ref<s16>(nm::addr::hud_shown_spirit + slot_off) == 0x64)) {
                    wanted_layout += 0xAu;
                }

                apply_hud_layout_palette(panel, (u8)(wanted_layout & 0xFFu));
                ++panel;
            } while (panel < (u32)(u16)nm::hud_placed_players());
        }
    } else if (placed_initial != 0u) {
        u32 panel = 0u;
        do {
            const u32 slot_off = panel * 0xCu;
            const u32 slot_bit1 = (u32)nm::ref<u8>(nm::addr::player_hud_slots + slot_off) & 2u;
            u32 wanted_layout = slot_bit1 + 3u;
            if (nm::ref<u8>(nm::addr::player_hud_slot_pulse + slot_off) < 2u &&
                (native::wh_slot_special_lit((s32)panel) != 0 ||
                 nm::ref<s16>(nm::addr::hud_shown_spirit + slot_off) == 0x64)) {
                wanted_layout = slot_bit1 | 0xDu;
            }

            apply_hud_layout_palette(panel, (u8)(wanted_layout & 0xFFu));
            ++panel;
        } while (panel < (u32)(u16)nm::hud_placed_players());
    }

    if ((u16)nm::hud_placed_players() != 0u) {
        nm::HudSpriteData quad{};

        const f64 one = nm::f64_1_24();
        const f64 two_pow_31 = nm::f64_2_pow_31_6();
        // Overlay-E rodata doubles immediately following `hud_panels_f64_1_over_60_2`.
        const f64 flash_scale = nm::ref<f64>(nm::addr::hud_panels_f64_1_over_60_2 + 8u);
        const f64 pulse_slope = nm::ref<f64>(nm::addr::hud_panels_f64_1_over_60_2 + 16u);

        u32 player = 0u;
        do {
            const u32 slot_off = player * 0xCu;
            const u32 bone_off = player * nm::consts::RecordSize::kBone;
            const u32 part_off = player * nm::consts::RecordSize::kModelPart;
            const auto spirit_ref = nm::ref<s16>(nm::addr::hud_shown_spirit + slot_off);
            const auto slot_flags_ref = nm::ref<u8>(nm::addr::player_hud_slots + slot_off);

            const s16 old_spirit = (s16)spirit_ref;
            if (native::wrs_hud_spirit_values(
                    (s32)player,
                    P<u16>(nm::addr::hud_shown_spirit + slot_off),
                    P<u16>(nm::addr::hud_slot_special_time + slot_off)) != 0) {
                const s16 new_spirit = (s16)spirit_ref;
                if (new_spirit != old_spirit) {
                    slot_flags_ref = (u8)((u8)slot_flags_ref | ((old_spirit < new_spirit) ? 0x40u : 0x80u));
                    nm::ref<u8>(nm::addr::player_hud_spirit_flash + slot_off) = 6u;
                }
            }

            nm::ref<s8>(nm::addr::model_slot_spirit + player) = (s8)(s16)spirit_ref;

            const s16 spirit_val = (s16)spirit_ref;
            s32 colour_high;
            s32 colour_mid;
            s32 colour_low;
            if (spirit_val < 0x28) {
                const f32 root_mid = native::math_sqrtf((f32)((f64)(f32)spirit_val * nm::f64_0p025()));
                colour_high = 0;
                colour_mid = trunc_f32_to_u32_bits(root_mid * 255.0f);
                const f32 root_low =
                    native::math_sqrtf((f32)((f64)(f32)(0x28 - (s32)(s16)spirit_ref) * nm::f64_0p025_2())) * 255.0f;
                colour_low = trunc_f32_to_u32_bits(root_low);
            } else {
                const f32 root_high =
                    native::math_sqrtf((f32)((f64)(f32)(spirit_val - 0x28) * nm::hud_panels_f64_1_over_60()));
                colour_high = trunc_f32_to_u32_bits(root_high * 255.0f);
                const f32 root_mid =
                    native::math_sqrtf((f32)((f64)(f32)(0x64 - (s32)(s16)spirit_ref) * nm::hud_panels_f64_1_over_60_2())) *
                    255.0f;
                colour_mid = trunc_f32_to_u32_bits(root_mid);
                colour_low = 0;
            }

            const u8 record_flags = (u8)slot_flags_ref;
            if ((record_flags & 0xC0u) != 0u) {
                const auto flash_ref = nm::ref<u8>(nm::addr::player_hud_spirit_flash + slot_off);
                const f32 flash_fraction = (f32)((f64)(f32)(u8)flash_ref * flash_scale);
                const f64 keep = one - (f64)flash_fraction;
                const bool rising = (record_flags & 0x40u) != 0u;
                const f32 target_r = rising ? 255.0f : 64.0f;
                const f32 target_g = rising ? 223.0f : 64.0f;
                const f32 target_b = rising ? 191.0f : 127.0f;

                colour_high = trunc_f64_to_u32_bits(
                    (f64)(colour_high & 0xFF) * keep + (f64)(flash_fraction * target_r), two_pow_31);
                colour_mid = trunc_f64_to_u32_bits(
                    (f64)(colour_mid & 0xFF) * keep + (f64)(flash_fraction * target_g), two_pow_31);
                colour_low = trunc_f64_to_u32_bits(
                    (f64)(colour_low & 0xFF) * keep + (f64)(flash_fraction * target_b), two_pow_31);

                const u8 next_flash = (u8)((u8)flash_ref - 1u);
                flash_ref = next_flash;
                if (next_flash == 0u) {
                    slot_flags_ref = (u8)((u8)slot_flags_ref & 0x3Fu);
                }
            }

            if ((u16)nm::hud_placed_players() >= 3u &&
                (((s32)(u16)nm::hud_men_in_view_bits() >> (player & 31u)) & 1) == 0) {
                colour_high = (s32)((u32)(colour_high & 0xFF) >> 1);
                colour_mid = (s32)((u32)(colour_mid & 0xFF) >> 1);
                colour_low = (s32)((u32)(colour_low & 0xFF) >> 1);
            }

            const s16 spirit_for_pulse = (s16)spirit_ref;
            const s16 pulse_period = (spirit_for_pulse < 0x64)
                ? (s16)LIFT_TRUNC_W_D((f64)(0x64 - (s32)spirit_for_pulse) * pulse_slope + nm::f64_3_2())
                : (s16)5;
            const f64 pulse_period_d = (f64)(s32)pulse_period;
            f64 half_period = pulse_period_d * nm::f64_0p15();
            const auto pulse_ref = nm::ref<u8>(nm::addr::player_hud_slot_pulse + slot_off);
            const s32 pulse_counter = (s32)(u8)pulse_ref;

            s32 pulse_pos_x5;
            if ((f64)pulse_counter <= half_period) {
                pulse_pos_x5 = pulse_counter * 5;
            } else {
                half_period = pulse_period_d * nm::f64_0p85();
                pulse_pos_x5 = ((s32)pulse_period - pulse_counter) * 5;
            }
            s32 pulse_size = LIFT_TRUNC_W_D((f64)(pulse_pos_x5 * 2) / half_period);

            if (((u8)slot_flags_ref & 0xC0u) == 0u) {
                const u8 next_pulse = (u8)((u8)pulse_ref + 1u);
                pulse_ref = next_pulse;
                if ((s32)pulse_period < (s32)next_pulse) {
                    pulse_ref = 0u;
                }
            }

            const u32 slot_corner = (u32)(u8)slot_flags_ref & 0xFu;
            const native::HudPlaceLayout hl = native::hud_place_layout(slot_corner, wide_8, compact_12);
            quad.x = hl.place_x;
            quad.y = hl.place_y;
            quad.red = 0xFFu;
            quad.green = 0xFFu;
            quad.blue = 0xFFu;
            quad.alpha = 0xFFu;

            constexpr s32 kDrawHidden = static_cast<s32>(nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
            const u32 marked_mask = static_cast<u32>(native::wrs_slots_marked_8c_800_mask());
            const u32 special_obj_addr = nm::ref<u32>(nm::addr::hud_special_quad_object + bone_off);
            if (((marked_mask >> (player & 31u)) & 1u) != 0u) {
                const f64 pulse_scaled = (f64)(s32)(s16)pulse_size * nm::f64_0p02();
                nm::ref<s32>(special_obj_addr) = nm::ref<s32>(special_obj_addr) & ~kDrawHidden;
                quad.y = (s16)((u16)quad.y - 5u);
                quad.anchor_x = 0.47f;
                quad.anchor_y = 0.0f;
                quad.scale_x = (f32)(pulse_scaled + nm::f64_1p1());
                quad.scale_y = (f32)(pulse_scaled + nm::f64_0p7_4());
                pulse_size = 0;
                native::maf_place_hud_quad_points_native(
                    P<void>(nm::addr::hud_special_quad_bones + bone_off),
                    P<void>(nm::addr::player_hud_mark_parts + part_off),
                    quad);
            } else {
                const s16 shown_spirit = (s16)spirit_ref;
                if (shown_spirit == 0x64 || shown_spirit == 0) {
                    nm::ref<s32>(special_obj_addr) = nm::ref<s32>(special_obj_addr) & ~kDrawHidden;
                    if ((s16)spirit_ref == 0x64) {
                        const f64 pulse_d = (f64)(s32)(s16)pulse_size;
                        quad.y = (s16)((u16)quad.y + 2u);
                        quad.anchor_x = 0.5f;
                        quad.anchor_y = 0.5f;
                        quad.scale_x = (f32)(pulse_d * nm::f64_0p04() + nm::f64_1p4());
                        quad.scale_y = (f32)(pulse_d * nm::f64_0p02_2() + nm::f64_0p8());
                        native::maf_place_hud_quad_points_native(
                            P<void>(nm::addr::hud_special_quad_bones + bone_off),
                            P<void>(nm::addr::player_hud_special_parts + part_off),
                            quad);
                        pulse_size = 0xA;

                        const auto timer_ref = nm::ref<s16>(nm::addr::hud_slot_special_time + slot_off);
                        if ((s16)timer_ref < 0x96) {
                            const auto blink_ref = nm::ref<u8>(nm::addr::player_hud_special_blink + slot_off);
                            if ((u8)blink_ref == 0u) {
                                const u32 obj_addr = nm::ref<u32>(nm::addr::hud_special_quad_object + bone_off);
                                nm::ref<s32>(obj_addr) = nm::ref<s32>(obj_addr) | kDrawHidden;
                            }
                            const s16 special_timer = (s16)timer_ref;
                            const u8 next_blink = (u8)((u8)blink_ref + 1u);
                            blink_ref = next_blink;
                            const u8 blink_period = nm::ref<u8>(
                                nm::addr::hud_special_blink_periods + (u32)(s32)(s16)((s32)special_timer / 60));
                            if (blink_period < next_blink) {
                                blink_ref = 0u;
                            }
                        }
                    } else {
                        const f64 pulse_scaled = (f64)(s32)(s16)pulse_size * nm::f64_0p02_3();
                        quad.y = (s16)((u16)quad.y - 5u);
                        quad.anchor_x = 0.47f;
                        quad.anchor_y = 0.0f;
                        quad.scale_x = (f32)(pulse_scaled + nm::f64_1p1_2());
                        quad.scale_y = (f32)(pulse_scaled + nm::f64_0p7_5());
                        pulse_size = 0;
                        native::maf_place_hud_quad_points_native(
                            P<void>(nm::addr::hud_special_quad_bones + bone_off),
                            P<void>(nm::addr::player_hud_danger_parts + part_off),
                            quad);
                    }
                } else {
                    nm::ref<s32>(special_obj_addr) = nm::ref<s32>(special_obj_addr) | kDrawHidden;
                }
            }

            quad.x = static_cast<s16>(hl.place_x - hl.bar_x_offset);
            quad.y = hl.place_y;
            quad.anchor_x = hl.bar_anchor_x;
            quad.anchor_y = 0.0f;
            quad.scale_x = (f32)((f64)((f32)((s32)(s16)spirit_ref + (s32)(s16)pulse_size) * 0.5f) + nm::f64_5_2());
            quad.scale_y = 4.0f;
            quad.red = (u8)colour_high;
            quad.green = (u8)colour_mid;
            quad.blue = (u8)colour_low;
            quad.alpha = 0xFFu;
            native::maf_place_hud_quad_points_native(
                P<void>(nm::addr::player_hud_spirit_bar_bones + bone_off),
                P<void>(nm::addr::player_hud_spirit_bar_parts + part_off),
                quad);

            const u32 panel_obj = nm::ref<u32>(nm::addr::player_hud_panel_draw_objects + bone_off);
            const s32 panel_obj_flags = nm::ref<s32>(panel_obj);
            if ((panel_obj_flags & kDrawHidden) != 0) {
                nm::ref<s32>(panel_obj) = panel_obj_flags & ~kDrawHidden;
                const u32 name_obj = nm::ref<u32>(nm::addr::player_hud_name_plate_draw_objects + bone_off);
                nm::ref<s32>(name_obj) = nm::ref<s32>(name_obj) & ~kDrawHidden;
                const u32 bar_obj = nm::ref<u32>(nm::addr::player_hud_spirit_bar_draw_objects + bone_off);
                nm::ref<s32>(bar_obj) = nm::ref<s32>(bar_obj) & ~kDrawHidden;
            }

            bool show_marker = false;
            if ((s16)nm::result_up() == 0) {
                if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) &
                     nm::consts::MatchFlags::kCageOrExtraPiece) == 0u) {
                    show_marker = ((u32)nm::hud_panel_frame_counter() & 8u) == 0u &&
                                  native::pmc_non_legal_man_free_to_act((s32)player) != 0 &&
                                  (s16)nm::camera_area() < nm::consts::Area::kFirstBackstageArea;
                } else {
                    const auto pw = nm::view::WrestlerView(nm::addr::wrestler_records)[player];
                    const bool in_cage_escape = (static_cast<u16>(pw.superstar()) != 0xFFFFu) &&
                        (pw.state() == 0xC4 || (pw.state() == 0xBD && static_cast<s32>(pw.phase()) == 3));
                    show_marker = in_cage_escape &&
                                  ((u32)nm::hud_panel_frame_counter() % 6u) >= 4u;
                }
            }
            const u32 marker_obj = nm::ref<u32>(nm::addr::player_hud_marker_objects + bone_off);
            const s32 marker_flags = nm::ref<s32>(marker_obj);
            nm::ref<s32>(marker_obj) = show_marker ? (marker_flags & ~kDrawHidden) : (marker_flags | kDrawHidden);

            ++player;
        } while (player < (u32)(u16)nm::hud_placed_players());
    }

    nm::hud_panel_frame_counter() = (u32)nm::hud_panel_frame_counter() + 1u;
}

// Advances wrestler state 163 (Royal Rumble entrant or run-in ally walk-in): serializes
// entrants through the sequence lock, drives the entrance camera shots, runs the 10-second
// countdown, theme song, nameplate, moveset/model loading (phases 0-12), places the
// wrestler at the ramp or backstage entry point (phase 13), walks down to the ring or
// target while tracking floor height (phases 14-15), and releases the sequence lock once
// the entry animation completes (phase 16).
void orig_wrestler_state_163_rumble_entrant_walk_in(P<void> step) {
    const nm::view::StepContextView step_ctx(step);
    const P<void> his_ptr = step_ctx.his_record();
    const nm::view::WrestlerView wrestler(his_ptr);

    const u8 init_fade_flags = (u8)nm::match_fade_flags();
    wrestler.flags_80() = (u16)((u16)wrestler.flags_80() | nm::consts::WrestlerFlags::Flags80::kWalkInStepping);

    if ((init_fade_flags & nm::consts::MatchWords::kFadeBit40) != 0u &&
        (s32)wrestler.phase() < nm::consts::kWalkInLatePhase) {
        nm::match_lock_bits() = 0u;
        return;
    }

    const s16 wslot = (s16)wrestler.slot();
    const u16 his_bit = nm::ref<u16>(nm::addr::rw_slot_sequence_lock_bits + (u32)((s32)wslot * 2));
    const u16 lock_word = (u16)nm::match_lock_bits();
    if (take_sequence_lock(wslot, his_bit, lock_word) != 0u) {
        wrestler.flags_90() = (u16)((u16)wrestler.flags_90() & 0xFFEFu);
        return;
    }

    const u16 acquired_bits = (u16)(lock_word | his_bit);
    const s32 phase_after_lock = (s32)wrestler.phase();
    nm::match_lock_bits() = (phase_after_lock < nm::consts::kWalkInLatePhase)
        ? acquired_bits
        : (u16)(acquired_bits | nm::consts::MatchWords::kLockLatePhase);

    if (((u8)nm::match_fade_flags() & nm::consts::MatchWords::kFadeBit40) == 0u &&
        (static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSinglesOrTeamHigh) == 0u &&
        (s32)nm::match_area() < nm::consts::Area::kFirstBackstageArea) {
        const s32 cam_phase = (s32)wrestler.phase();
        if (cam_phase < 0xD) {
            if (cam_phase >= 7) {
                const s32 slot = (s32)(s16)wrestler.slot();
                nm::camera_shot() =
                    (s16)(nm::ref<s32>(nm::addr::rumble_walk_in_shot_bits + (u32)(slot * 4)) | 0x24);
            }
        } else {
            const s32 slot = (s32)(s16)wrestler.slot();
            nm::camera_shot() =
                (s16)(nm::ref<s32>(nm::addr::rumble_walk_in_shot_bits + (u32)(slot * 4)) | 0x21);
        }
    }

    const s32 phase = (s32)wrestler.phase();
    if ((u32)phase >= 0x11u) {
        return;
    }

    auto advance_phase = [&]() {
        wrestler.phase() = (s32)wrestler.phase() + 1;
    };

    auto finish_walk_with_anim = [&](s32 anim_file) {
        native::ama_start_animation(his_ptr, (u32)anim_file, 3);
        advance_phase();
    };

    switch (phase) {
    case 0:
        if (((u16)wrestler.flags_90() & 0x10u) != 0u) {
            wrestler.flight_frames() = 0x55;
            advance_phase();
        } else {
            wrestler.phase() = 2;
        }
        break;
    case 1: {
        const u16 remaining = (u16)((u16)wrestler.flight_frames() - 1u);
        wrestler.flight_frames() = (s16)remaining;
        if ((remaining & 0x8000u) != 0u) {
            advance_phase();
        }
        break;
    }
    case 2:
        native::wr_show_rumble_countdown(0xA);
        native::sh_set_clock(P<void>(nm::addr::rumble_walk_in_clock), 0, 0);
        advance_phase();
        break;
    case 3:
        if (native::gta_tick_clock(P<void>(nm::addr::rumble_walk_in_clock), 0x1E) != 0) {
            const s32 countdown_num = (s32)(s16)(0xA - (s32)nm::rumble_entrance_count());
            native::wr_show_rumble_countdown(countdown_num);
            if ((s32)nm::rumble_entrance_count() == 0xA) {
                advance_phase();
            }
        }
        break;
    case 4:
        if ((s16)wrestler.anim_frames_left() <= 0) {
            advance_phase();
        }
        break;
    case 5: {
        const s32 costume = (s32)(s8)wrestler.unknown_e8() & 0xFFFF;
        const s32 entrant = (s32)(s16)(u16)wrestler.rumble_entrant();
        const s32 song_res = native::media_entrant_song(entrant, costume);
        if ((song_res & 0xFFFF) != 0) {
            native::sh_set_clock(P<void>(nm::addr::rumble_walk_in_clock), 0, 0);
            advance_phase();
        } else {
            native::sh_set_clock(P<void>(nm::addr::rumble_walk_in_clock), 0, 3);
            wrestler.phase() = 7;
        }
        break;
    }
    case 6:
        if (native::gta_tick_clock(P<void>(nm::addr::rumble_walk_in_clock), 0x1E) != 0 &&
            (s32)nm::rumble_entrance_count() == 3) {
            if ((s32)nm::match_area() < nm::consts::Area::kFirstBackstageArea) {
                wrestler.phase() = 8;
            } else {
                advance_phase();
            }
        }
        break;
    case 7:
        if (native::gta_tick_clock(P<void>(nm::addr::rumble_walk_in_clock), 0x1E) != 0 &&
            (s32)nm::rumble_entrance_count() == 6) {
            wrestler.state_counter() = (u16)((u16)wrestler.state_counter() | 1u);
            native::awa_set_name_box_superstar(-1, 0);
            advance_phase();
        } else {
            native::awa_set_name_box_superstar((s32)(s16)(u16)wrestler.rumble_entrant(), (s32)(s8)wrestler.unknown_e8());
        }
        break;
    case 8: {
        native::gta_show_model((s32)(s16)wrestler.slot(), 0);
        const s32 rumble_idx = (s32)(u8)wrestler.rumble_index();
        native::wh_unpack_moveset_entry((s32)(s16)wrestler.slot(),
            (s32)(nm::addr::entrant_record_movesets + (u32)(rumble_idx * 0x114)));
        advance_phase();
        break;
    }
    case 9: {
        const s32 rumble_idx = (s32)(u8)wrestler.rumble_index();
        const s32 slot = (s32)(s16)wrestler.slot();
        const P<void> abilities(nm::addr::unpacked_movesets + static_cast<u32>(slot) * nm::consts::RecordSize::kMatchInfo);
        native::hooks_match_moves_unpack(slot,
            (s32)(nm::addr::slot_moveset_source_records + (u32)(rumble_idx * 0x114)),
            abilities);
        advance_phase();
        break;
    }
    case 10:
        native::gea_set_up_wrestler_slot((s32)(s16)wrestler.slot(), (s32)(s16)(u16)wrestler.rumble_entrant(), 1);
        advance_phase();
        break;
    case 11:
        if (native::rom_measure_move_reach_step((s32)(s16)wrestler.slot()) != 0) {
            advance_phase();
        }
        break;
    case 12: {
        const u32 req_res = native::wrs_request_slot_superstar((s32)(s16)wrestler.slot(),
            (s32)(s16)(u16)wrestler.rumble_entrant(), (s32)(s8)wrestler.unknown_e8());
        if ((req_res & 0xFFFFu) == 0u) {
            native::mn_set_up_entrant_name_plate((s32)(s16)wrestler.slot());
            advance_phase();
        }
        break;
    }
    case 13: {
        native::wr_clear_rumble_countdown();
        native::gta_show_model((s32)(s16)wrestler.slot(), 1);

        const s32 partner_slot = (s32)wrestler.partner_slot_c();
        const s32 self_slot = (s32)(s16)wrestler.slot();
        nm::view::WrestlerView::from(nm::addr::wrestler_records)[partner_slot].partner_slot_c() = self_slot;

        if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) &
             nm::consts::MatchFlags::kSinglesOrTeamHigh) != 0u) {
            native::crowd_add_to_spirit(his_ptr, 0x64);
            native::gea_update_spirit_meter(his_ptr, 5u);
            wrestler.run_in_bits() = (u8)((u8)wrestler.run_in_bits() | nm::consts::WrestlerFlags::RunInBits::kRunIn);
            if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kBit400000) == 0u) {
                wrestler.control_flags() = (u8)(
                    (u8)wrestler.control_flags() | nm::consts::WrestlerFlags::ControlFlags::kBit08);
            }
        }

        const s32 area = (s32)nm::match_area();
        if (area < nm::consts::Area::kFirstBackstageArea) {
            wrestler.x() = 0.0f;
            wrestler.facing() = 0x800;
            wrestler.z() = (f32)nm::ref<s16>(nm::addr::walk_in_ring_area_z + (u32)(area * 2));
        } else {
            const s32 start_idx = (area < nm::consts::Area::kWalkInTableSplitArea)
                ? (area + 1)
                : ((area == nm::consts::Area::kWalkInTableSplitArea)
                       ? nm::consts::Area::kWalkInTableArea14Index
                       : area);
            const u32 entry_off = (u32)(start_idx * 6);
            wrestler.x() = (f32)nm::ref<s16>(nm::addr::walk_in_area_start_x + entry_off);
            wrestler.z() = (f32)nm::ref<s16>(nm::addr::walk_in_area_start_z + entry_off);
            const s32 start_facing = (s32)nm::ref<s16>(nm::addr::walk_in_area_start_facing + entry_off);
            wrestler.facing() = start_facing;

            const s32 back_angle = native::math_add_angles(start_facing, 0x800);
            const nm::Vec3f step_vec = native::math_vector_from_angle_native(back_angle, 30.0f);
            const u32 pos_addr = wrestler.field_ptr<void>(nm::field::Wrestler::x).a;
            native::math_write_vec3(pos_addr, native::math_vec3_add_native(native::math_read_vec3(pos_addr), step_vec));
        }

        wrestler.area_bits() = nm::consts::WrestlerFlags::AreaBits::kBit2;
        wrestler.y() = native::ringstage_floor_height((s32)(s16)wrestler.slot());

        const s32 walk_anim = native::cfg_pick_movement_file(step, 5, 0);
        native::ama_start_animation(his_ptr, (u32)walk_anim, 0);

        const f32 base_step = native::caa_walk_step_length(his_ptr, 8);
        const f32 scaled_step = (f32)((f64)base_step * nm::f64_1p25_4());
        native::math_vector_from_angle((s32)wrestler.facing(), scaled_step,
            wrestler.field_ptr<void>(nm::field::Wrestler::slide_x));

        wrestler.slide_steps() = 0;
        advance_phase();
        break;
    }
    case 14: {
        native::qcs_move_wrestler_by((s32)his_ptr.a, (s32)wrestler.field_ptr<void>(nm::field::Wrestler::slide_x).a);
        wrestler.y() = native::ringstage_floor_height((s32)(s16)wrestler.slot());

        const s16 next_steps = (s16)((u16)wrestler.slide_steps() + 1u);
        wrestler.slide_steps() = next_steps;
        if (next_steps == 5) {
            native::brc_compute_body_part_radii(his_ptr);
            if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) &
                 nm::consts::MatchFlags::kSinglesOrTeamHigh) == 0u) {
                const s32 slot_a = (s32)(s16)wrestler.slot();
                nm::ref<u16>(nm::addr::match_slot_entrants + (u32)(slot_a * 2)) =
                    (u16)wrestler.rumble_entrant();
                const s32 costume = (s32)(s8)wrestler.unknown_e8();
                const s32 slot_b = (s32)(s16)wrestler.slot();
                nm::ref<s16>(nm::addr::match_slot_model_costumes + (u32)(slot_b * 2)) = (s16)costume;
                native::pmc_set_weight_class(his_ptr, (s32)(s16)(u16)wrestler.rumble_entrant(),
                    (s32)(s8)wrestler.unknown_e8());
            }
            advance_phase();
        }
        break;
    }
    case 15: {
        const u16 prev_steps = (u16)wrestler.slide_steps();
        wrestler.slide_steps() = (s16)(u16)(prev_steps + 1u);

        if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) &
             nm::consts::MatchFlags::kSinglesOrTeamHigh) == 0u &&
            ((u16)wrestler.state_counter() & 1u) == 0u) {
            if ((u32)((s32)(u32)prev_steps - 5) < 0x59u) {
                native::awa_set_name_box_superstar((s32)(s16)(u16)wrestler.rumble_entrant(), (s32)(s8)wrestler.unknown_e8());
            }
            if ((s16)wrestler.slide_steps() >= 0x5F) {
                native::awa_set_name_box_superstar(-1, 0);
                wrestler.state_counter() = (u16)((u16)wrestler.state_counter() | 1u);
            }
        }

        native::qcs_move_wrestler_by((s32)his_ptr.a, (s32)wrestler.field_ptr<void>(nm::field::Wrestler::slide_x).a);
        wrestler.y() = native::ringstage_floor_height((s32)(s16)wrestler.slot());

        if ((s32)nm::match_area() < nm::consts::Area::kFirstBackstageArea) {
            if ((static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kBit400) == 0u &&
                native::wh_find_touching_wrestler((s32)his_ptr.a, 0x40800000 /* 4.0f */) != -1) {
                finish_walk_with_anim(native::cfg_pick_movement_file(step, 6, 0));
            } else if ((f64)(f32)wrestler.z() < nm::f64_320()) {
                wrestler.area_bits() = nm::consts::WrestlerFlags::AreaBits::kBit0;
                finish_walk_with_anim(0x2E4D);
            }
        } else {
            bool stop_walk =
                native::wh_find_touching_wrestler((s32)his_ptr.a, 0x40800000 /* 4.0f */) != -1;
            if ((native::eng_push_out_of_walls((s32)his_ptr.a, 0x3F800000 /* 1.0f */, 0, 2) &
                 0xFFFF) != 0) {
                stop_walk = true;
            }
            const s32 angle_diff = native::math_angle_difference((s32)wrestler.facing(), (s32)wrestler.travel_angle());
            if (native::math_iabs(angle_diff) >= 0xAB) {
                stop_walk = true;
            }
            if ((f64)(f32)wrestler.target_distance() < nm::f64_400_3()) {
                stop_walk = true;
            }
            if (stop_walk) {
                finish_walk_with_anim(native::cfg_pick_movement_file(step, 6, 0));
            }
        }
        break;
    }
    case 16:
        if (native::maf_on_animation_ending(step, 0) != 0) {
            native::media_entrant_song(-1, 0);
            const s16 end_slot = (s16)wrestler.slot();
            const s32 end_match_flags = (s32)nm::match_flags();
            const u16 end_bit = nm::ref<u16>(
                nm::addr::rw_slot_sequence_lock_bits + (u32)((s32)end_slot * 2));
            const u16 released = release_sequence_lock(end_slot, end_bit, (u16)nm::match_lock_bits());
            nm::match_lock_bits() = (u16)(released & static_cast<u16>(~nm::consts::MatchWords::kLockLatePhase));
            if ((static_cast<u32>(end_match_flags) & nm::consts::MatchFlags::kEntrantRotation) != 0u) {
                wrestler.run_in_bits() = (u8)(
                    (u8)wrestler.run_in_bits() | nm::consts::WrestlerFlags::RunInBits::kWalkInDone);
            }
        }
        break;
    }
}

}  // namespace native
