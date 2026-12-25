// native_rom_hook_orig_demo.cpp -- Clean native C++ hook-original and original-tier
// implementations for editor video previews, scene overlay frame updates, attract-mode
// demo match setup, and in-place ring arena rebuilding (4 functions).

#include <cstdint>
#include <vector>
#include "lift_call.h"
#include "lift_bases.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "nm_constants.h"
#include "native_direct_call.h"
#include "nm_libultra.h"

const std::vector<uint16_t>& arcade_defaults_attract_pool_native();
const std::vector<uint16_t>& arcade_defaults_fallback_pool_native();

namespace native {
namespace {

// Base address of the stock arena asset data section, used for non-relocated
// match-prop and steel-cage tables in orig_func_8001C62C.
constexpr u32 kStockArenaDataBase = nm::addr::shared_part_palette_unloaded - 0x34u;
constexpr u32 kBoneStride = nm::consts::RecordSize::kBone;
constexpr u32 kPartStride = nm::consts::RecordSize::kModelPart;

}  // namespace

// Updates the editor's video preview widgets in widget pool 3 for the selected `video`
// index: `-1` hides all three preview widgets and clears the tracked video ID; `0`
// displays the static placeholder image (`0x496A`); any other video ID initializes the
// three-slot cycling widget queue from `editor_preview_video_list` when newly selected
// and advances frames each call as `menu_video_frame_timer` expires.
void orig_show_menu_video_preview(s32 video) {
    const s32 video_id = static_cast<s32>(static_cast<s16>(video));
    if (video_id == -1) {
        nm::editor_preview_video_shown() = -1;
        native::gwm_menu_widget_command(3, 0, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(3, 1, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(3, 2, 0, 0x80, 0, 0);
        return;
    }

    const s32 shown = static_cast<s32>(nm::editor_preview_video_shown());
    const u32 entry = nm::ref<u32>(nm::addr::editor_preview_video_list + static_cast<u32>(video_id * 0xC));

    if (video_id != shown) {
        nm::video_preview_depth() = -0x4E20;
        if (video_id == 0) {
            native::cfg_make_file_picture_widget(3, 0, 0x496A);
            native::gwm_menu_widget_command(3, 0, 7, 0x7F, 0, 0);
            const s32 depth = nm::video_preview_depth() + 1;
            nm::video_preview_depth() = depth;
            native::gwm_menu_widget_command(3, 0, 0, 5, depth, 0);
        } else {
            const s32 first_file = static_cast<s32>(nm::ref<s16>(entry));
            const u16 first_timing = nm::ref<u16>(entry + 2u);
            const s16 second_file = nm::ref<s16>(entry + 4u);

            nm::menu_video_next_frame() = 1;
            nm::editor_preview_video_shown() = static_cast<s16>(video_id);
            nm::video_preview_frame_entry() = 0;
            nm::video_preview_frame_widget() = 2u;
            nm::menu_video_frame_timer() = static_cast<s16>(first_timing & 0x7FFFu);

            native::cfg_make_file_picture_widget(3, 0, first_file);
            if (second_file == -1) {
                nm::menu_video_next_frame() = 0;
            }

            const s32 next_idx = static_cast<s32>(nm::menu_video_next_frame());
            const s32 next_file = static_cast<s32>(nm::ref<s16>(entry + static_cast<u32>(next_idx * 4)));
            native::cfg_make_file_picture_widget(3, 1, next_file);
            native::gwm_menu_widget_command(3, 2, 0, 0x80, 0, 0);

            const s32 depth0 = nm::video_preview_depth() + 1;
            nm::video_preview_depth() = depth0;
            native::gwm_menu_widget_command(3, 0, 0, 5, depth0, 0);

            const s32 depth1 = nm::video_preview_depth() + 1;
            nm::video_preview_depth() = depth1;
            native::gwm_menu_widget_command(3, 1, 0, 5, depth1, 0);

            const s32 cur_entry = static_cast<s32>(nm::video_preview_frame_entry());
            if ((static_cast<s32>(nm::ref<s16>(entry + static_cast<u32>(cur_entry * 4) + 2u)) & 0x8000) != 0) {
                native::gwm_menu_widget_command(3, 0, 0xF, static_cast<s32>(nm::menu_video_frame_timer()), 0, 0);
            }
        }
    }

    if (video_id != 0) {
        const u16 timer = static_cast<u16>(static_cast<u16>(nm::menu_video_frame_timer()) - 1u);
        nm::menu_video_frame_timer() = static_cast<s16>(timer);
        if (timer == 0u) {
            const u16 cur_next = static_cast<u16>(nm::menu_video_next_frame());
            const s32 cur_next_s16 = static_cast<s32>(static_cast<s16>(cur_next));
            const s32 after_next_s16 = static_cast<s32>(static_cast<s16>(cur_next + 1u));

            const u32 cur_frame_ptr = entry + static_cast<u32>(cur_next_s16 * 4);
            const u16 cur_timing = nm::ref<u16>(cur_frame_ptr + 2u);
            const u32 next_frame_ptr = entry + static_cast<u32>(after_next_s16 * 4);
            const s16 next_frame_file = nm::ref<s16>(next_frame_ptr);

            nm::video_preview_frame_entry() = static_cast<s16>(cur_next);
            nm::menu_video_next_frame() = static_cast<s16>(cur_next + 1u);
            nm::menu_video_frame_timer() = static_cast<s16>(cur_timing & 0x7FFFu);
            if (next_frame_file == -1) {
                nm::menu_video_next_frame() = static_cast<s16>(nm::ref<u16>(next_frame_ptr + 2u));
            }

            const s32 preload_idx = static_cast<s32>(nm::menu_video_next_frame());
            const s32 widget = static_cast<s32>(static_cast<u8>(nm::video_preview_frame_widget()));
            const s32 preload_file = static_cast<s32>(nm::ref<s16>(entry + static_cast<u32>(preload_idx * 4)));
            nm::video_preview_depth() = -0x4E20;
            native::cfg_make_file_picture_widget(3, widget, preload_file);

            const s32 widget_after = static_cast<s32>(static_cast<u8>(nm::video_preview_frame_widget()));
            const s32 depth_for_preload = nm::video_preview_depth() + 1;
            native::gwm_menu_widget_command(3, widget_after, 0, 5, depth_for_preload, 0);

            const u8 next_widget = static_cast<u8>(static_cast<u8>(nm::video_preview_frame_widget()) + 1u);
            nm::video_preview_frame_widget() = (next_widget < 3u) ? next_widget : static_cast<u8>(0u);
            native::gwm_menu_widget_command(3, static_cast<s32>(static_cast<u8>(nm::video_preview_frame_widget())), 0, 0x80, 0, 0);

            const s32 active_entry = static_cast<s32>(nm::video_preview_frame_entry());
            if ((static_cast<s32>(nm::ref<s16>(entry + static_cast<u32>(active_entry * 4) + 2u)) & 0x8000) != 0) {
                const u8 cur_w = nm::video_preview_frame_widget();
                const s32 fade_widget = (cur_w < 2u) ? static_cast<s32>(cur_w) + 1 : 0;
                native::gwm_menu_widget_command(3, fade_widget, 0xF, static_cast<s32>(nm::menu_video_frame_timer()), 0, 0);
            }

            const u8 cur_w2 = nm::video_preview_frame_widget();
            const s32 show_widget = (cur_w2 < 2u) ? static_cast<s32>(cur_w2) + 1 : 0;
            const s32 depth_out = nm::video_preview_depth() + 1;
            nm::video_preview_depth() = depth_out;
            native::gwm_menu_widget_command(3, show_widget, 0xA, depth_out, 0, 0);
        }
    }
}

// Executes one frame of the scene overlay (openings, entrances, and story cutscenes):
// flips the double-buffered overlay display list, prepares nameplate font or close-up
// scene visibility for the active sequence, advances the sequence and intro skip logic,
// steps screen fade in/out, submits the scene layers, and returns `-1` in v0
// once `front_end_mode < 0` (updating `game_loop_route_flags` for the next state) or `0`
// while continuing.
s32 orig_run_scene_overlay_frame(void) {
    const s32 sequence = nm::front_end_sequence();
    const s32 bank = nm::scene_display_list_bank() ^ 1;
    nm::scene_display_list_bank() = bank;

    const u32 bank_off = static_cast<u32>(bank << 0xF);
    const u32 list_base = nm::addr::scene_overlay_display_lists + bank_off;
    nm::scene_overlay_list_cursor() = static_cast<s32>(list_base + nm::consts::RecordSize::kGfx);
    nm::ref<u32>(list_base) = 0xDF000000u;
    nm::ref<s32>(list_base + 4u) = 0;

    switch (sequence) {
    case 1:
        native::nameplate_font(static_cast<s32>(static_cast<u8>(nm::venue())));
        break;
    case 5:
    case 11:
    case 17:
    case 23:
        native::close_scene_show(1);
        break;
    default:
        native::close_scene_show(0);
        break;
    }

    native::hfs_run_current_sequence();

    const s32 route_flags = nm::game_loop_route_flags();
    if (route_flags == 0x18) {
        if (nm::front_end_sequence() == 0) {
            nm::front_end_mode() = -1;
        }
    } else if ((route_flags & 0x30) == 0) {
        const s32 cur_seq = nm::front_end_sequence();
        if (cur_seq == 0 || cur_seq == 0x51 || cur_seq == 0x62) {
            native::ama_run_intro_frame(cur_seq);
            if (nm::front_end_sequence() == 0 && nm::intro_skippable() != 0) {
                if ((static_cast<u16>(nm::pad_pressed()) & 0x9000u) != 0u) {
                    nm::front_end_mode() = 1;
                }
            }
        }
    }

    if (nm::front_end_mode() > 0) {
        const s32 fade = nm::screen_fade();
        if (fade >= 0) {
            const s32 next_fade = fade + 0x10;
            nm::screen_fade() = next_fade;
            if (next_fade >= 0xFF) {
                nm::screen_fade() = 0xFF;
                if (fade >= 0xFF) {
                    nm::front_end_mode() = -1;
                }
                nm::scene_fade_value() = 0;
            }
        } else {
            const s32 next_fade = fade - 0x10;
            nm::screen_fade() = next_fade;
            if (next_fade < -0xFE) {
                nm::screen_fade() = -0xFF;
                if (fade >= -0xFF) {
                    nm::front_end_mode() = -1;
                }
                nm::scene_fade_value() = 0;
            }
        }
        if (nm::front_end_mode() < 0) {
            native::media_play_song(0, 1, 0x50);
        }
    } else if (nm::intro_fade_level() == 0) {
        if (nm::front_end_sequence() == 0 && nm::intro_skippable() == 0) {
            const s32 fade = nm::screen_fade();
            if (fade <= 0) {
                const s32 next_fade = fade + 0x10;
                nm::screen_fade() = (next_fade > 0) ? 0 : next_fade;
            } else {
                const s32 next_fade = fade - 0x20;
                nm::screen_fade() = (next_fade < 0) ? 0 : next_fade;
            }
        }
    }

    const s32 seq_for_draw = nm::front_end_sequence();
    native::gcf_draw_scene_front_layer(P<P<s32>>(nm::addr::scene_overlay_list_cursor), nm::screen_fade(), (seq_for_draw - 2) / 6);
    native::ssd_update_scene_layer_lists(P<s32>(nm::addr::scene_overlay_list_cursor));

    const s32 mode = nm::front_end_mode();
    if (mode < 0) {
        const s32 flags = nm::game_loop_route_flags();
        nm::scene_fade_value() = 0;
        if ((flags & 0x20) != 0) {
            if (mode == -4) {
                nm::game_loop_route_flags() = 0x2A;
            } else if (mode == -8) {
                nm::game_loop_route_flags() = 2;
            } else if (mode == -3) {
                nm::game_loop_route_flags() = 0xE;
            } else {
                nm::game_loop_route_flags() = 0;
            }
        } else if ((flags & 0x10) != 0) {
            nm::game_loop_route_flags() = (flags != 0x18) ? 0x18 : 0;
        } else {
            nm::game_loop_route_flags() = ((flags & 4) != 0) ? 0xA : 0;
        }
        return -1;
    }

    native::tfs_age_sprite_cache();
    return 0;
}

// Configures an attract-mode demo match for index `demo` (wrapping to `0` once `demo >= 18`):
// shuffles the candidate records for set `demo / 2`, assigns the corresponding match type
// and four initial wrestlers (plus the remaining Royal Rumble field for set 5), applies the
// record's rules preset, venue, and randomized match music track, and returns the clamped
// `demo` counter.
s32 orig_set_up_demo_match(s32 demo) {
    s32 order[32]{};

    const s32 demo_kept = (demo < 0x12) ? demo : 0;
    const s32 set = demo_kept / 2;

    const s32 first = static_cast<s32>(nm::ref<u8>(nm::addr::title_demo_set_first + static_cast<u32>(set)));
    const s32 end = static_cast<s32>(nm::ref<u8>(nm::addr::title_demo_set_end + static_cast<u32>(set)));
    const s32 count = end - first;
    for (s32 i = 0; i < count; ++i) {
        order[i] = first + i;
    }

    native::tfs_shuffle_words_host(order, count);
    const s32 picked_index = order[0];
    const u32 record = nm::addr::demo_match_records + static_cast<u32>(picked_index * 0xA);

    switch (set) {
    case 0:
        nm::match_type() = static_cast<s32>(
            nm::consts::MatchType::kCategoryContext5 | nm::consts::MatchType::kLayout4Picks);
        break;
    case 1:
    case 3:
        nm::match_type() = static_cast<s32>(nm::consts::MatchType::kLayout2Picks);
        break;
    case 2:
        nm::match_type() = static_cast<s32>(
            nm::consts::MatchType::kLayout2PicksAlt | nm::consts::MatchType::kLayout2Picks);
        break;
    case 4:
        nm::match_type() = static_cast<s32>(
            nm::consts::MatchType::kCategoryContext5 | nm::consts::MatchType::kLayout3PicksB);
        break;
    case 5:
        nm::match_type() = static_cast<s32>(
            nm::consts::MatchType::kMultiPlayLabel8522 | nm::consts::MatchType::kRoyalRumble);
        nm::mode_number() = 0x24;
        native::sls_store_team_sizes(0);
        break;
    case 6:
        nm::match_type() = static_cast<s32>(nm::consts::MatchType::kLayout4Picks);
        break;
    case 7:
        nm::match_type() = static_cast<s32>(nm::consts::MatchType::kLayout3PicksA);
        break;
    case 8:
        nm::match_type() = static_cast<s32>(nm::consts::MatchType::kLayout3PicksB);
        break;
    default:
        break;
    }

    const auto& tc_attract = ::arcade_defaults_attract_pool_native();
    std::vector<u16> tc_picks;
    if (tc_attract.size() >= 2u) {
        tc_picks = tc_attract;
        for (size_t i = tc_picks.size(); i > 1u; --i) {
            const size_t j = static_cast<size_t>(static_cast<u32>(native::math_next_random()) % static_cast<u32>(i));
            const u16 tmp = tc_picks[i - 1u];
            tc_picks[i - 1u] = tc_picks[j];
            tc_picks[j] = tmp;
        }
    }
    size_t tc_cursor = 0u;
    for (s32 slot = 0; slot < nm::consts::Slots::kStockSlotCount; ++slot) {
        u32 superstar = static_cast<u32>(nm::ref<u16>(record + static_cast<u32>(slot * 2)));
        if (superstar != 0u && !tc_picks.empty()) {
            superstar = static_cast<u32>(tc_picks[tc_cursor % tc_picks.size()]);
            tc_cursor++;
        }
        native::brc_put_superstar_in_match_slot(slot, superstar);
    }

    if (set == 5) {
        std::vector<u16> tc_rumble = tc_picks;
        if (!tc_rumble.empty()) {
            const auto& fb = ::arcade_defaults_fallback_pool_native();
            for (u16 fid : fb) {
                bool dup = false;
                for (u16 x : tc_rumble) if (x == fid) { dup = true; break; }
                if (!dup) tc_rumble.push_back(fid);
            }
        }
        for (s32 slot = nm::consts::Slots::kFirstWideSlot; slot < static_cast<s32>(nm::mode_number()); ++slot) {
            const u32 idx = static_cast<u32>(slot - nm::consts::Slots::kFirstWideSlot);
            const u16 entrant = !tc_rumble.empty()
                ? tc_rumble[(tc_cursor + idx) % tc_rumble.size()]
                : nm::ref<u16>(nm::addr::demo_rumble_entrants + idx * 2u);
            nm::ref<s16>(nm::addr::entrant_ids_4 + idx * 2u) = static_cast<s16>(entrant & 0xFFFu);
            nm::ref<s8>(nm::addr::entrant_difficulty + static_cast<u32>(slot)) = 3;
            nm::ref<s8>(nm::addr::entrant_costumes + static_cast<u32>(slot)) = static_cast<s8>(entrant >> 0xC);
        }
        const s32 entrant_count = static_cast<s32>(nm::mode_number());
        nm::team_sizes_3() = 0;
        nm::team_sizes_2() = 0;
        nm::team_sizes_1() = 0;
        nm::team_sizes() = 0;
        nm::entrant_list_count() = entrant_count;
    }

    const s32 preset = static_cast<s32>(nm::ref<u16>(record + 8u) & 0xFu) + 0x2D;
    native::wr_apply_rules_preset(preset);
    native::gce_set_match_flags_from_kind();
    native::hooks_build_match_records();

    const u8 arena = static_cast<u8>(nm::ref<u8>(record + 9u) >> 4);
    const s32 place_code = static_cast<s32>((nm::ref<u16>(record + 8u) & 0xF00u) >> 8);
    nm::venue() = arena;
    const s32 place = native::save_story_match_place(static_cast<s32>(arena), place_code);
    nm::match_venue() = static_cast<u8>(place);

    const s32 rng = native::math_next_random();
    nm::match_song() = static_cast<s8>((rng % 6) + 1);
    return demo_kept;
}

// Rebuilds the ring arena's scene-graph geometry in place for venue `arg0` (called when
// transitioning from entrances into the match): synchronizes the graphics thread, resets
// ring bone rotations, rebuilds the announce table, stage set, and crowd, reloads the mat,
// apron, ring-side, corner, extra-prop, and steel-cage meshes from `lift_bases.arena_lists`
// and stock arena tables, and updates the active arena/camera area indices.
void orig_func_8001C62C(u32 arg0) {
    const u32 lists = lift_bases.arena_lists;
    const u16 venue_u16 = static_cast<u16>(arg0);
    const s32 venue_s16 = static_cast<s32>(static_cast<s16>(arg0));

    const u32 ring_bone0 = nm::addr::arena_ring_mesh_slots;
    const u32 ring_bone1 = ring_bone0 + kBoneStride;
    const u32 ring_bone2 = ring_bone0 + 2u * kBoneStride;
    const u32 ring_bone3 = ring_bone0 + 3u * kBoneStride;

    native::misc_wait_for_graphics_thread();
    native::awa_make_rotation_y(P<void>(nm::addr::arena_ring_bone_matrix), 0.0f);
    native::awa_make_rotation_y(P<void>(ring_bone2 + nm::consts::RecordSize::kBoneMatrixOffset), 0.0f);
    native::gameplay_scene_world_matrices(static_cast<s32>(ring_bone0));
    native::table_again();
    native::stage_set_rebuild(venue_s16);
    native::arena_crowd_rebuild(venue_s16);

    constexpr u8 kShowBoneMask = static_cast<u8>(~nm::consts::WrestlerFlags::Misc::kBoneHidden);

    // Bone 0: ring mat (1-part group).
    native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_one_part_group),
        nm::arena_one_part_group_list(), 1);
    const u32 mat_meshes =
        ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) != 0u)
            ? (lists + 0x44u)
            : (lists + 0x40u);
    const s32 mat_dl = static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_one_part_group),
        P<s16>(mat_meshes), P<u16>(lists + 0x48u), 1).a);
    nm::arena_one_part_group_list() = mat_dl;
    native::core_attach_part_mesh_to_bone(P<void>(ring_bone0), static_cast<s32>(nm::addr::arena_one_part_group), mat_dl, 0);
    nm::view::BoneView(ring_bone0).next() = P<void>(ring_bone1);

    // Bone 1: ring apron (8-part group).
    native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_eight_part_group),
        nm::arena_eight_part_group_list(), 8);
    const u32 apron_pics = nm::ref<u32>(lists + 0x7D4u + static_cast<u32>(venue_s16 * 4));
    const u32 apron_meshes =
        ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) != 0u)
            ? (lists + 0x7C4u)
            : (lists + 0x7B4u);
    const s32 apron_dl = static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_eight_part_group),
        P<s16>(apron_meshes), P<u16>(apron_pics), 8).a);
    nm::arena_eight_part_group_list() = apron_dl;
    native::core_attach_part_mesh_to_bone(P<void>(ring_bone1), static_cast<s32>(nm::addr::arena_eight_part_group), apron_dl, 0);
    nm::view::BoneView(ring_bone1).next() = P<void>(ring_bone2);

    // Bone 2: ring sub-structure (2-part group).
    native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_two_part_group),
        nm::arena_two_part_group_list(), 2);
    const u32 two_meshes =
        ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) != 0u)
            ? (lists + 0x68u)
            : (lists + 0x64u);
    const s32 two_dl = static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_two_part_group),
        P<s16>(two_meshes), P<u16>(lists + 0x6Cu), 2).a);
    nm::arena_two_part_group_list() = two_dl;
    native::core_attach_part_mesh_to_bone(P<void>(ring_bone2), static_cast<s32>(nm::addr::arena_two_part_group), two_dl, 0);
    nm::view::BoneView(ring_bone2).next() = P<void>(ring_bone3);

    // Bones 3..12: ten static ring-side and floor pieces.
    u32 bone_addr = ring_bone3;
    u32 part_addr = nm::addr::arena_ring_parts + 3u * kPartStride;
    for (u32 i = 0; i < 0xAu; ++i) {
        const u32 next_bone = bone_addr + kBoneStride;
        native::glc_free_part_meshes(P<void>(bone_addr), P<void>(part_addr));
        const s32 mesh_id = static_cast<s32>(nm::ref<s16>(lists + 0x70u + i * 2u));
        native::brc_set_up_bone_part(P<void>(bone_addr), P<void>(part_addr), 0, mesh_id, 0, 0, static_cast<s32>(next_bone));
        const u16 pic_id = nm::ref<u16>(lists + 0x84u + i * 2u);
        native::misc_set_part_picture(static_cast<s32>(part_addr),
            static_cast<s32>(static_cast<s16>(pic_id + 1u)),
            static_cast<s32>(static_cast<s16>(pic_id)));
        const nm::view::BoneView bone(bone_addr);
        bone.hidden() = static_cast<u8>(static_cast<u8>(bone.hidden()) & kShowBoneMask);
        bone_addr = next_bone;
        part_addr += kPartStride;
    }

    // Bones 13..24: four ring corners, three pieces each (third hidden in cage matches).
    for (u32 corner = 0; corner < 4u; ++corner) {
        for (u32 member = 0; member < 3u; ++member) {
            const u32 next_bone = bone_addr + kBoneStride;
            native::glc_free_part_meshes(P<void>(bone_addr), P<void>(part_addr));
            const u32 mesh_table =
                ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) != 0u)
                    ? (lists + 0xA8u)
                    : (lists + 0xA0u);
            const s32 mesh_id = static_cast<s32>(nm::ref<s16>(mesh_table + member * 2u));
            native::brc_set_up_bone_part(P<void>(bone_addr), P<void>(part_addr), 0, mesh_id, 0, 0, static_cast<s32>(next_bone));
            const u16 pic_id = nm::ref<u16>(lists + 0xB0u + member * 2u);
            native::misc_set_part_picture(static_cast<s32>(part_addr),
                static_cast<s32>(static_cast<s16>(pic_id + 1u)),
                static_cast<s32>(static_cast<s16>(pic_id)));
            const nm::view::BoneView bone(bone_addr);
            if (((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) != 0u) &&
                member == 2u) {
                bone.hidden() = static_cast<u8>(
                    static_cast<u8>(bone.hidden()) | nm::consts::WrestlerFlags::Misc::kBoneHidden);
            } else {
                bone.hidden() = static_cast<u8>(static_cast<u8>(bone.hidden()) & kShowBoneMask);
            }
            bone_addr = next_bone;
            part_addr += kPartStride;
        }
    }
    nm::view::BoneView(bone_addr - kBoneStride).next() = P<void>(0u);

    // Optional extra match prop (match_flags & 0x100000).
    const s32 old_extra_pool = nm::arena_extra_piece_pool();
    if (old_extra_pool != 0) {
        native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_extra_piece_group), old_extra_pool, 1);
        nm::arena_extra_piece_pool() = 0;
    }

    const nm::view::BoneView extra_bone(nm::addr::arena_extra_piece_bone);
    if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kExtraRingPiece) != 0u) {
        const s32 extra_dl = static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_extra_piece_group),
            P<s16>(kStockArenaDataBase + 0x98u), P<u16>(kStockArenaDataBase + 0x9Cu), 1).a);
        nm::arena_extra_piece_pool() = extra_dl;
        native::core_attach_part_mesh_to_bone(extra_bone.ptr(), static_cast<s32>(nm::addr::arena_extra_piece_group), extra_dl, 0);
        native::qcs_add_to_draw_list_once(extra_bone.ptr());
        nm::view::DrawObjectView(extra_bone.draw_object()).depth_bias_i() = 0;
        extra_bone.next() = P<void>(0u);
    } else {
        extra_bone.next() = P<void>(0u);
        extra_bone.hidden() = nm::consts::WrestlerFlags::Misc::kBoneHidden;
    }

    // Steel cage structure (match_flags & 0x10000).
    if (nm::arena_stage_objects_pool() != 0) {
        for (u32 i = 0; i < 7u; ++i) {
            native::glc_free_part_meshes(
                P<void>(nm::addr::stage_set_bones + i * kBoneStride),
                P<void>(nm::addr::stage_set_parts + i * kPartStride));
        }
        native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_stage_set_parts_group),
            nm::arena_stage_objects_pool(), 1);
        nm::arena_stage_objects_pool() = 0;
    }

    const nm::view::BoneView crowd_bone(nm::addr::arena_crowd_bone);
    if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) != 0u) {
        for (u32 i = 0; i < 7u; ++i) {
            const u32 cage_bone_addr = nm::addr::stage_set_bones + i * kBoneStride;
            const u32 cage_part_addr = nm::addr::stage_set_parts + i * kPartStride;
            const u32 next_bone_addr = cage_bone_addr + kBoneStride;
            const s32 mesh_id = static_cast<s32>(nm::ref<s16>(kStockArenaDataBase + 0x338u + i * 2u));
            native::brc_set_up_bone_part(P<void>(cage_bone_addr), P<void>(cage_part_addr),
                0, mesh_id, 0, 0, static_cast<s32>(next_bone_addr));
            const u16 pic_id = nm::ref<u16>(kStockArenaDataBase + 0x34Cu + i * 2u);
            native::misc_set_part_picture(static_cast<s32>(cage_part_addr),
                static_cast<s32>(static_cast<s16>(pic_id + 1u)),
                static_cast<s32>(static_cast<s16>(pic_id)));
            native::qcs_add_to_draw_list_once(P<void>(cage_bone_addr));
            const nm::view::BoneView cage_bone(cage_bone_addr);
            nm::view::DrawObjectView(cage_bone.draw_object()).depth_bias() = 200.0f;
        }
        nm::view::BoneView(nm::addr::stage_set_bones + 6u * kBoneStride).next() = P<void>(0u);

        const s32 cage_dl = static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_stage_set_parts_group),
            P<s16>(kStockArenaDataBase + 0x348u), P<u16>(kStockArenaDataBase + 0x35Cu), 1).a);
        nm::arena_stage_objects_pool() = cage_dl;
        native::eng_write_arena_render_modes(P<void>(static_cast<u32>(cage_dl)));
        native::core_attach_part_mesh_to_bone(crowd_bone.ptr(), static_cast<s32>(nm::addr::arena_stage_set_parts_group), cage_dl, 0);
        native::qcs_add_to_draw_list_once(crowd_bone.ptr());
        crowd_bone.next() = P<void>(0u);
        crowd_bone.hidden() = static_cast<u8>(static_cast<u8>(crowd_bone.hidden()) & kShowBoneMask);
        native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::stage_set_bones));
        native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::arena_crowd_bone));
    } else {
        for (u32 i = 0; i < 7u; ++i) {
            const nm::view::BoneView cage_bone(nm::addr::stage_set_bones + i * kBoneStride);
            native::eng_give_bone_draw_object(cage_bone.ptr(), 0);
            native::qcs_add_to_draw_list_once(cage_bone.ptr());
            cage_bone.hidden() = nm::consts::WrestlerFlags::Misc::kBoneHidden;
            cage_bone.next() = P<void>(0u);
        }
        crowd_bone.next() = P<void>(0u);
        crowd_bone.hidden() = static_cast<u8>(
            static_cast<u8>(crowd_bone.hidden()) | nm::consts::WrestlerFlags::Misc::kBoneHidden);
    }

    nm::ring_bone_count() = nm::consts::Area::kRingBonesFull;
    nm::arena_frame_count() = 0u;
    nm::camera_area() = static_cast<s16>(venue_u16);
    nm::arena_area() = static_cast<s16>(venue_u16);
}

}  // namespace native
