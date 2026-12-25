// native_rom_hook_orig_arena.cpp -- Clean native C++ hook-original and original-tier
// implementations for arena/stage lighting, close-up scenes, crowd freeing, entrance music,
// match slot and moveset setup, Rumble/run-in entrances, Story Mode casting, and floor height
// queries (9 functions).

#include <cstdint>
#include "lift_call.h"
#include "lift_bases.h"
#include "native_story_rt.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "nm_libultra.h"

bool arcade_media_pre_entrance_active();

namespace native {

namespace {

// Close-up/backstage scene root and secondary overlay bone nodes adjacent to
// arena_frame_count and stage_quintet_bones in arena scene memory.
constexpr u32 kCloseSceneRootBone = nm::addr::arena_frame_count + 0x10u;
constexpr u32 kCloseSceneOverlayBone = nm::addr::stage_quintet_bones - 0x3F8u;

}  // namespace

// Populates the active match's wrestler slots from the player's menu selections when
// `keep_slots <= 0` (handling handicap/tag ordering, Royal Rumble field fill, and the
// 100-opponent gauntlet list), saves the return screen, resets the four slot-extra records,
// and derives the runtime match flags from the selected match type.
s32 orig_set_up_match_from_picks(s32 keep_slots) {
    if (keep_slots <= 0) {
        native::awa_clear_match_slots();
        const s32 kind = nm::match_type();
        if ((kind & 0x80) != 0) {
            if ((kind & 0xC) == 0) {
                native::wrs_put_pick_in_slot(2, 0, 0);
                native::wrs_put_pick_in_slot(0, 1, 0);
                native::wrs_put_pick_in_slot(1, 2, 0);
            } else {
                native::wrs_put_pick_in_slot(3, 0, 0);
                native::wrs_put_pick_in_slot(0, 1, 0);
                native::wrs_put_pick_in_slot(1, 2, 0);
                native::wrs_put_pick_in_slot(2, 3, 0);
            }
        } else if ((kind & 0x200) != 0) {
            native::roster_rumble_fill_field();
        } else if ((kind & 0x20) != 0) {
            native::rom_build_hundred_opponent_list();
        } else if ((kind & 2) != 0) {
            native::wrs_put_pick_in_slot(0, 0, 0);
            native::wrs_put_pick_in_slot(1, 1, 0);
            native::wrs_put_pick_in_slot(2, 2, 0);
            native::wrs_put_pick_in_slot(3, 3, 0);
        } else if ((kind & 0xC) != 0) {
            native::wrs_put_pick_in_slot(0, 0, 0);
            native::wrs_put_pick_in_slot(1, 1, 0);
            native::wrs_put_pick_in_slot(2, 2, 0);
        } else {
            native::wrs_put_pick_in_slot(0, 0, 0);
            native::wrs_put_pick_in_slot(1, 1, 0);
        }
    }

    native::save_return_screen();
    for (u32 i = 0; i < 4u; ++i) {
        native::ovl_reset_pick_extra(P<void>(nm::addr::slot_extras + i * 8u));
    }

    const s32 result = native::sh_always_zero_80135178();
    native::gce_set_match_flags_from_kind();
    return result;
}

// Per-frame manager for ally run-ins and Royal Rumble entrant walk-ins: when run-ins are
// enabled, attempts to bring in a partner for either side in randomized order (or side 2
// when flag 0x20000 is set); otherwise, during Royal Rumble matches with no active area
// transitions, sends every waiting entrant into the entrance walk-in state (0xA3).
void orig_start_run_ins_and_rumble_entrances(void) {
    // Active match slot count is carried in the global pointer register by the six-man engine.
    const s32 slot_count = nm_slot_count();

    if ((nm::match_flags() & 0x1000) != 0 && (nm::match_rules() & 0x200) != 0) {
        if (native::core_chance_in_1000(500) != 0) {
            if (native::agm_try_bring_in_run_in(2, 0) != 0) {
                return;
            }
            if (native::agm_try_bring_in_run_in(3, 1) != 0) {
                return;
            }
        } else {
            if (native::agm_try_bring_in_run_in(3, 1) != 0) {
                return;
            }
            if (native::agm_try_bring_in_run_in(2, 0) != 0) {
                return;
            }
        }
    }

    if ((nm::match_flags() & 0x20000) != 0 && native::agm_try_bring_in_run_in(3, 2) != 0) {
        return;
    }
    if ((nm::match_flags() & 0x4000) == 0) {
        return;
    }
    if (native::wrs_any_wrestler_changing_area() != 0) {
        return;
    }

    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    s32 slot = 0;
    do {
        const nm::view::WrestlerView w = wrestlers[slot];
        const u8 waiting_bits = w.run_in_bits();
        if ((waiting_bits & 1u) != 0u && (static_cast<u16>(w.area_bits()) & 4u) != 0u) {
            const s32 state = w.state();
            if (state == 1 || state == 0x31) {
                w.run_in_bits() = static_cast<u8>(waiting_bits & 0xFEu);
                w.match_flags() = static_cast<u16>(static_cast<u16>(w.match_flags()) & 0xFFFEu);
                native::wh_change_state(static_cast<s32>(w.addr()), 0xA3);
                if ((nm::match_rules() & 0x40000) == 0) {
                    w.phase() = 4;
                }
            }
        }
        ++slot;
    } while (slot < slot_count);
}

// Frees all allocated display lists and mesh parts for the arena crowd tiers (three static
// upper/far groups sized by the active arena's list table, followed by both animation frames
// of the four double-buffered near crowd rows) and clears their display-list pointers.
void orig_func_8001D354(void) {
    native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_screen_mesh_2),
        nm::ref<s32>(nm::addr::arena_screen_verts_2), 5);
    nm::ref<s32>(nm::addr::arena_screen_verts_2) = 0;

    native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_screen_mesh_0),
        nm::ref<s32>(nm::addr::arena_screen_verts_0), 0xF);
    nm::ref<s32>(nm::addr::arena_screen_verts_0) = 0;

    const s32 area = static_cast<s32>(static_cast<s16>(nm::arena_area()));
    const s32 variable_tier_count = static_cast<s32>(
        static_cast<u8>(nm::ref<u8>(lift_bases.arena_lists + 0x1B0u + static_cast<u32>(area))));
    native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_screen_mesh_1),
        nm::ref<s32>(nm::addr::arena_screen_verts_1), variable_tier_count);
    nm::ref<s32>(nm::addr::arena_screen_verts_1) = 0;

    for (u32 frame_idx = 0; frame_idx < 2u; ++frame_idx) {
        const u32 word_off = frame_idx * 4u;

        const u32 pair1_addr = nm::addr::arena_screen_pairs_1 + word_off;
        native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_screen_mesh_4 + frame_idx * 0x9Cu),
            nm::ref<s32>(pair1_addr), 3);
        nm::ref<s32>(pair1_addr) = 0;

        const u32 pair2_addr = nm::addr::arena_screen_pairs_2 + word_off;
        native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_screen_mesh_5 + frame_idx * 0x1D4u),
            nm::ref<s32>(pair2_addr), 9);
        nm::ref<s32>(pair2_addr) = 0;

        const u32 pair3_addr = nm::addr::arena_screen_pairs_3 + word_off;
        native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_screen_mesh_6 + frame_idx * 0x478u),
            nm::ref<s32>(pair3_addr), 0x16);
        nm::ref<s32>(pair3_addr) = 0;

        const u32 pair4_addr = nm::addr::arena_screen_pairs_4 + word_off;
        native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_screen_mesh_7 + frame_idx * 0x478u),
            nm::ref<s32>(pair4_addr), 0x16);
        nm::ref<s32>(pair4_addr) = 0;
    }
}

// Updates the twelve overhead arena light flare billboards each frame: when the camera is
// looking upward toward the center of the arena within a narrow heading cone, computes a
// squared-falloff primitive alpha, aligns each flare bone toward the camera eye, and
// rebuilds its world matrix; otherwise hides all twelve flare bones.
void orig_draw_arena_light_flares(void) {
    const nm::Vec3f eye = native::cam_read_eye_native();
    const nm::Vec3f tgt = native::cam_read_target_native();

    const f32 ex = eye.x;
    const f32 ey = eye.y;
    const f32 ez = eye.z;
    const f32 tx = tgt.x;
    const f32 ty = tgt.y;
    const f32 tz = tgt.z;

    s32 alpha = 0;
    f32 intensity = 0.0f;
    if (ey < ty) {
        const f32 view_angle = native::math_atan2f(ex - tx, ez - tz);
        const f32 origin_angle = native::math_atan2f(ex, ez);
        const f32 heading_diff = native::math_fabsf(view_angle - origin_angle);
        const f32 margin = static_cast<f32>(static_cast<f64>(nm::f64_0p2()) - static_cast<f64>(heading_diff));
        if (!(margin < 0.0f)) {
            const f32 scaled = static_cast<f32>(static_cast<f64>(margin) * static_cast<f64>(nm::f64_5()));
            intensity = scaled * scaled;
            const f64 alpha_f = static_cast<f64>(intensity) * static_cast<f64>(nm::f64_128());
            const f64 split = static_cast<f64>(nm::f64_2_pow_31_2());
            if (split <= alpha_f) {
                alpha = LIFT_TRUNC_W_D(alpha_f - split) | static_cast<s32>(1u << 31);
            } else {
                alpha = LIFT_TRUNC_W_D(alpha_f);
            }
        }
    }

    if (intensity > 0.0f) {
        nm::arena_flare_prim_colour_cmd() = static_cast<s32>(0xFA000000u);
        nm::arena_flare_prim_colour() = alpha & 0xFF;

        for (u32 i = 0; i < 12u; ++i) {
            const u32 bone_addr = nm::addr::arena_light_flare_bones + i * 0xDCu;
            const nm::view::BoneView bone(bone_addr);
            bone.hidden() = 5u;

            const u32 matrix_addr = bone_addr + 0x1Cu;
            const f32 flare_y = nm::ref<f32>(nm::addr::arena_light_flare_heights + i * 4u);
            native::rom_gu_align_f(static_cast<s32>(matrix_addr), 0.0f, -ex, flare_y - ey, -ez);
            native::math_mtx_set_translation(P<void>(matrix_addr), 0, __builtin_bit_cast(s32, flare_y), 0);
            native::gameplay_scene_world_matrices(static_cast<s32>(bone_addr));
        }
        return;
    }

    for (u32 i = 0; i < 12u; ++i) {
        const nm::view::BoneView bone(nm::addr::arena_light_flare_bones + i * 0xDCu);
        bone.hidden() = 0x80u;
    }
}

// Shows or hides the active close-up/backstage scene's bone hierarchy: when the low 16 bits
// of `arg0` are non-zero, clears the hidden bit on the root bone and on every overlay,
// TitanTron, static prop, and breakable piece present in the active close-up scene table;
// otherwise sets the hidden bit across all close-up scene bone slots.
void orig_func_8002173C(s32 arg0) {
    const nm::view::BoneView root_bone(kCloseSceneRootBone);
    const nm::view::BoneView overlay_bone(kCloseSceneOverlayBone);
    const nm::view::BoneView tron_0(nm::addr::tron_anim_node_0);
    const nm::view::BoneView tron_1(nm::addr::tron_anim_node_1);

    if (static_cast<s16>(arg0) != 0) {
        const u32 close_base = lift_bases.arena_close;
        const s32 scene = static_cast<s32>(static_cast<s16>(nm::closeup_scene_index()));

        root_bone.hidden() = static_cast<u8>(static_cast<u8>(root_bone.hidden()) & 0x7Fu);

        if (nm::ref<s32>(close_base + 0x2354u + static_cast<u32>(scene * 4)) != 0) {
            overlay_bone.hidden() = static_cast<u8>(static_cast<u8>(overlay_bone.hidden()) & 0x7Fu);
        }
        if (static_cast<u16>(nm::ref<u16>(close_base + 0x2738u + static_cast<u32>(scene * 2))) != 0u) {
            tron_0.hidden() = static_cast<u8>(static_cast<u8>(tron_0.hidden()) & 0x7Fu);
        }
        if (static_cast<u16>(nm::ref<u16>(close_base + 0x27CCu + static_cast<u32>(scene * 2))) != 0u) {
            tron_1.hidden() = static_cast<u8>(static_cast<u8>(tron_1.hidden()) & 0x7Fu);
        }

        const u32 prop_count = static_cast<u32>(
            static_cast<u16>(nm::ref<u16>(close_base + 0x2518u + static_cast<u32>(scene * 2))));
        for (u32 i = 0; i < prop_count; ++i) {
            const nm::view::BoneView bone(nm::addr::stage_quintet_bones + i * 0xDCu);
            bone.hidden() = static_cast<u8>(static_cast<u8>(bone.hidden()) & 0x7Fu);
        }

        const u32 break_count = static_cast<u32>(
            static_cast<u16>(nm::ref<u16>(close_base + 0x25B0u + static_cast<u32>(scene * 2))));
        for (u32 i = 0; i < break_count; ++i) {
            const nm::view::BoneView bone(nm::addr::backstage_break_piece_bones + i * 0xDCu);
            bone.hidden() = static_cast<u8>(static_cast<u8>(bone.hidden()) & 0x7Fu);
        }
        return;
    }

    root_bone.hidden() = static_cast<u8>(static_cast<u8>(root_bone.hidden()) | 0x80u);
    overlay_bone.hidden() = static_cast<u8>(static_cast<u8>(overlay_bone.hidden()) | 0x80u);
    tron_0.hidden() = static_cast<u8>(static_cast<u8>(tron_0.hidden()) | 0x80u);
    tron_1.hidden() = static_cast<u8>(static_cast<u8>(tron_1.hidden()) | 0x80u);

    for (u32 i = 0; i < 0x3Du; ++i) {
        const nm::view::BoneView bone(nm::addr::stage_quintet_bones + i * 0xDCu);
        bone.hidden() = static_cast<u8>(static_cast<u8>(bone.hidden()) | 0x80u);
    }
    for (u32 i = 0; i < 9u; ++i) {
        const nm::view::BoneView bone(nm::addr::backstage_break_piece_bones + i * 0xDCu);
        bone.hidden() = static_cast<u8>(static_cast<u8>(bone.hidden()) | 0x80u);
    }
}

// Selects and starts the music track for the current front-end / entrance sequence step
// (handling pre-entrance stingers, entrant theme songs, post-match victory music, silent
// pauses, and stopping playback on unrecognized steps), then advances the entrance timer.
void orig_play_entrance_music(void) {
    const s32 sequence = nm::front_end_sequence();
    s32 song = -1;

    switch (sequence) {
    case 0x1F:
    case 0x20:
    case 0x21:
    case 0x22:
        break;
    case 0x2:
    case 0x8:
    case 0xE:
    case 0x14:
        // Custom pre_entrance.mp4 brings its own embedded audio; do not trigger Jericho's 0x41 countdown over it.
        song = arcade_media_pre_entrance_active() ? 0 : ((nm::front_end_timer() >= 2) ? 0x41 : 0);
        break;
    case 0x3:
    case 0x9:
    case 0xF:
    case 0x15:
        song = native::sls_entrant_entrance_song(nm::front_end_timer());
        break;
    case 0x4:
    case 0x5:
    case 0x6:
    case 0x7:
    case 0xA:
    case 0xB:
    case 0xC:
    case 0xD:
    case 0x10:
    case 0x11:
    case 0x12:
    case 0x13:
    case 0x16:
    case 0x17:
    case 0x18:
    case 0x19:
        song = native::sls_entrant_entrance_song(nm::front_end_timer() + 0x200);
        break;
    case 0x1A:
    case 0x1B:
    case 0x1C:
    case 0x1E:
    case 0x38:
    case 0x39:
    case 0x3A:
    case 0x3B:
    case 0x3C:
    case 0x50:
    case 0x52:
    case 0x55:
    case 0x61:
    case 0x62:
    case 0x63:
        song = 0;
        break;
    case 0x23:
    case 0x24:
    case 0x28:
        song = nm::after_match_song();
        break;
    default:
        native::media_play_song(0, 0, 0);
        break;
    }

    if (song >= 0) {
        native::media_play_song(static_cast<s32>(static_cast<s16>(song)), 0x20, 0x50);
    }

    const s32 step_time = nm::entrance_step_time();
    const s32 frame_ticks = nm::front_end_frame_ticks();
    nm::entrance_step_time() = static_cast<s32>(static_cast<u32>(step_time) + static_cast<u32>(frame_ticks));
}

// Unpacks every occupied match slot's ability parameters and moveset at match initialization.
// For Royal Rumble and team-gauntlet matches (match flag 0x4000), assigns each slot's starting
// entrant index (and team end boundary under flag 0x04000000) before decoding the packed
// moveset record for that entrant.
void orig_unpack_match_movesets(void) {
    // Active match slot count is carried in the global pointer register by the six-man engine.
    const s32 slot_count = nm_slot_count();
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);

    s32 slot = 0;
    do {
        const s16 superstar = nm::ref<s16>(nm::addr::match_memory_slot_superstars + static_cast<u32>(slot * 2));
        if (superstar != -1) {
            const u32 entry_addr = nm::addr::unpacked_movesets + static_cast<u32>(slot * 0x40);
            const s32 flags = nm::match_flags();
            u32 moves_src;

            if ((flags & 0x4000) != 0) {
                const nm::view::WrestlerView w = wrestlers[slot];
                if ((flags & 0x04000000) != 0) {
                    s32 team_start = 0;
                    for (s32 team = 0; team < slot; ++team) {
                        team_start += static_cast<s32>(
                            static_cast<u8>(nm::ref<u8>(nm::addr::team_sizes + static_cast<u32>(team))));
                    }
                    w.rumble_index() = static_cast<u8>(team_start);
                    const s32 team_size = static_cast<s32>(
                        static_cast<u8>(nm::ref<u8>(nm::addr::team_sizes + static_cast<u32>(slot))));
                    w.byte_f9_s() = static_cast<s8>(team_size + team_start);
                } else {
                    w.rumble_index() = static_cast<u8>(slot);
                }

                const u32 packed_src = nm::addr::entrant_record_movesets +
                                       static_cast<u32>(static_cast<u8>(w.rumble_index())) * 0x114u;
                native::wh_unpack_moveset_entry(slot, static_cast<s32>(packed_src));
                moves_src = nm::addr::slot_moveset_source_records +
                            static_cast<u32>(static_cast<u8>(w.rumble_index())) * 0x114u;
            } else {
                const u32 packed_src = nm::addr::entrant_record_movesets + static_cast<u32>(slot * 0x114);
                native::wh_unpack_moveset_entry(slot, static_cast<s32>(packed_src));
                moves_src = nm::addr::slot_moveset_source_records + static_cast<u32>(slot * 0x114);
            }

            native::hooks_match_moves_unpack(slot, static_cast<s32>(moves_src), P<void>(entry_addr));
        }
        ++slot;
    } while (slot < slot_count);
}

// Casts Story Mode role `part` into match slot `slot`: resolves the first candidate code
// from the part's 12-byte cast table entry whose superstar ID is not already taken by the
// active player/champion/partner slots (or passes special 0x8000/0x8001 role codes directly
// with the cast flag set) and commits the assignment with the current story node parameter.
void orig_cast_story_part(s32 part, s32 slot) {
    s32 taken[4] = {
        static_cast<s32>(static_cast<u16>(nm::story_champion())),
        0xFFF,
        0xFFF,
        0xFFF,
    };

    const u32 story_kind = static_cast<u32>(static_cast<u8>(nm::story_championship()));
    if (story_kind == 1u) {
        taken[2] = static_cast<s32>(static_cast<u16>(nm::story_partner()));
        taken[3] = static_cast<s32>(static_cast<u16>(nm::story_partner_participant()));
    }
    if (story_kind < 7u) {
        taken[1] = static_cast<s32>(static_cast<u16>(nm::story_participant()));
    }

    const u32 entry_addr = native::story_part_addr(static_cast<u32>(part));
    const u16 part_word = nm::ref<u16>(entry_addr);
    s32 cast_flag = 0;
    s32 choice = 0;

    if ((part_word & 0x8000u) != 0u) {
        const u16 base_role = static_cast<u16>(part_word & 0x8FFFu);
        if (base_role == 0x8000u ||
            (base_role == 0x8001u && (nm::match_type() & 0xA) != 0 && slot == 1)) {
            cast_flag = 1;
        }
    } else {
        for (; choice < 4; ++choice) {
            const s32 candidate_id = static_cast<s32>(
                static_cast<u16>(nm::ref<u16>(entry_addr + static_cast<u32>(choice * 2))) & 0xFFFu);
            bool is_taken = false;
            for (s32 j = 0; j < 4; ++j) {
                if (candidate_id == taken[j]) {
                    is_taken = true;
                    break;
                }
            }
            if (!is_taken) {
                break;
            }
        }
    }

    const s32 chosen_code = static_cast<s32>(
        static_cast<u16>(nm::ref<u16>(entry_addr + static_cast<u32>(choice * 2))));
    const u32 story_node = static_cast<u32>(nm::story_node_now());
    const s32 node_param = static_cast<s32>(static_cast<u8>(nm::ref<u8>(story_node + 0xBu)));
    const s32 levels = static_cast<s32>(static_cast<u16>(nm::ref<u16>(entry_addr + 0xAu)));
    (void)native::ama_put_story_cast_in_slot(slot, chosen_code, cast_flag, node_param, levels);
}

// Casts a vertical ray (+/- 1000 units) through the active arena's static floor-quad list
// under wrestler `slot` (for ring venues 0-9) and returns the plane-intersection Y height
// of the first hit floor quad, or 0.0f if no floor piece is hit or the venue is backstage.
f32 orig_floor_height_under_wrestler(s32 slot) {
    const nm::view::WrestlerView wrestler = nm::view::WrestlerView(nm::addr::wrestler_records)[slot];
    if (nm::match_area() >= 0xA) {
        return 0.0f;
    }

    const f32 wx = wrestler.x();
    const f32 wy = wrestler.y();
    const f32 wz = wrestler.z();
    const f64 ray_half_span = nm::f64_1000_5();

    const nm::Vec3f ray_top = {
        wx,
        static_cast<f32>(static_cast<f64>(wy) + ray_half_span),
        wz,
    };
    const nm::Vec3f ray_bot = {
        wx,
        static_cast<f32>(static_cast<f64>(wy) - ray_half_span),
        wz,
    };

    const s32 match_area = nm::match_area();
    u32 entry_addr = nm::ref<u32>(nm::addr::arena_floor_piece_lists + static_cast<u32>(match_area * 4));
    for (u32 piece_addr = nm::ref<u32>(entry_addr); piece_addr != 0u;
         entry_addr += 4u, piece_addr = nm::ref<u32>(entry_addr)) {
        const nm::Vec3f v0 = native::math_short_vec_to_float_native(P<void>(piece_addr));
        const nm::Vec3f v1 = native::math_short_vec_to_float_native(P<void>(piece_addr + 6u));
        const nm::Vec3f v2 = native::math_short_vec_to_float_native(P<void>(piece_addr + 0xCu));
        const nm::Vec3f ab = native::math_vec3_sub_native(v0, v1);
        const nm::Vec3f bc = native::math_vec3_sub_native(v1, v2);
        const nm::Vec3f n = native::math_vec3_cross_native(ab, bc);
        const f32 len = native::math_vec3_length_native(n);
        native::math_write_vec3(piece_addr + 0x18u, { n.x / len, n.y / len, n.z / len });

        if (native::maf_segment_hits_wall_quad_native(
                ray_top, ray_bot, P<void>(piece_addr), nullptr, nullptr, 0) != 0) {
            const nm::view::WallRecordView wall(piece_addr);
            const f32 nx = wall.normal_x();
            const f32 ny = wall.normal_y();
            const f32 nz = wall.normal_z();
            const f32 cur_x = wrestler.x();
            const f32 cur_z = wrestler.z();
            const f32 plane_d = (-(v0.x * nx) - (v0.y * ny)) - (v0.z * nz);
            return ((-(nx * cur_x) - (nz * cur_z)) - plane_d) / ny;
        }
    }

    return 0.0f;
}

}  // namespace native
