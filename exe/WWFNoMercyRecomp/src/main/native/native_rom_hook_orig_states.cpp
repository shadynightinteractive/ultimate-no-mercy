// native_rom_hook_orig_states.cpp -- Clean native C++ original-tier implementations
// for arena crowd/stage geometry, match setup menus, area transitions, and wrestler
// rope/outside dive states (8 functions).

#include <array>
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
#include "native_belts.h"
#include "nm_libultra.h"

bool arena_without_table();
bool arena_without_steps();

namespace native {
namespace {

struct CrowdBoneSetup {
    u32 bone_addr;
    u32 next_bone_addr;
    s32 init_y;
    u32 mesh_addr;
    u32 verts_addr;
    f32 depth_bias;
};

struct CrowdAnimLayer {
    u32 bone_addr;
    u32 next_bone_addr;
    u32 parts_base;
    u32 parts_stride;
    u32 pairs_base;
    u32 meshes_off;
    u32 pics_off;
    s32 part_count;
};

constexpr CrowdBoneSetup kCrowdBoneSetup[7] = {
    {nm::addr::arena_screen_bone_0, nm::addr::arena_screen_bone_1, 0,          nm::addr::arena_screen_mesh_0, nm::addr::arena_screen_verts_0, 20000.0f},
    {nm::addr::arena_screen_bone_1, nm::addr::arena_screen_bone_2, 0,          nm::addr::arena_screen_mesh_1, nm::addr::arena_screen_verts_1, 40000.0f},
    {nm::addr::arena_screen_bone_2, nm::addr::arena_screen_bone_4, 0x43A50000, nm::addr::arena_screen_mesh_2, nm::addr::arena_screen_verts_2, 500.0f},
    {nm::addr::arena_screen_bone_4, nm::addr::arena_screen_bone_5, 0,          nm::addr::arena_screen_mesh_4, nm::addr::arena_screen_pairs_1, 2500.0f},
    {nm::addr::arena_screen_bone_5, nm::addr::arena_screen_bone_6, 0,          nm::addr::arena_screen_mesh_5, nm::addr::arena_screen_pairs_2, 2000.0f},
    {nm::addr::arena_screen_bone_6, nm::addr::arena_screen_bone_7, 0,          nm::addr::arena_screen_mesh_6, nm::addr::arena_screen_pairs_3, 1500.0f},
    {nm::addr::arena_screen_bone_7, 0u,                            0,          nm::addr::arena_screen_mesh_7, nm::addr::arena_screen_pairs_4, 500.0f},
};

constexpr CrowdAnimLayer kCrowdAnimLayers[4] = {
    {nm::addr::arena_screen_bone_4, nm::addr::arena_screen_bone_5, nm::addr::arena_screen_mesh_4, 3u * nm::consts::RecordSize::kModelPart,    nm::addr::arena_screen_pairs_1, 0x1BCu, 0x1D4u, 3},
    {nm::addr::arena_screen_bone_5, nm::addr::arena_screen_bone_6, nm::addr::arena_screen_mesh_5, 9u * nm::consts::RecordSize::kModelPart,    nm::addr::arena_screen_pairs_2, 0x1DCu, 0x218u, 9},
    {nm::addr::arena_screen_bone_6, nm::addr::arena_screen_bone_7, nm::addr::arena_screen_mesh_6, 0x16u * nm::consts::RecordSize::kModelPart, nm::addr::arena_screen_pairs_3, 0x220u, 0x2A4u, 0x16},
    {nm::addr::arena_screen_bone_7, 0u,                            nm::addr::arena_screen_mesh_7, 0x16u * nm::consts::RecordSize::kModelPart, nm::addr::arena_screen_pairs_4, 0x2ACu, 0x330u, 0x16},
};

// Opens the Championship Title selection page (screen 12) if any title belt is unlocked;
// otherwise proceeds directly to `fallback_screen`.
s32 choose_title_or_screen(s32 fallback_screen) {
    if (native::menus_is_large_tag_match()) {
        nm::title_on_the_line() = -1;
        nm::remembered_title() = -1;
        native::belts_sync_active_from_title_index(-1);
        return fallback_screen;
    }
    if (native::save_any_category_8_unlocked() != 0) {
        native::lkd_layout_title_page_rows(0x15);
        return static_cast<s32>(nm::consts::MenuScreenId::kTitle);
    }
    return fallback_screen;
}

}  // namespace

// Builds the arena's crowd, backdrop, and screen scene-graph nodes from the active arena
// asset lists (`lift_bases.arena_lists`): loads the three static layer sets and four
// two-frame animated crowd layers, attaches all seven child bones under the screen root
// bone with their draw depth biases, and refreshes the root hierarchy's world matrices.
void orig_func_8001CD34(void) {
    const u32 lists = lift_bases.arena_lists;

    const s32 area_for_layer2 = (s32)(s16)nm::arena_area();
    const u32 layer2_pics = nm::ref<u32>(lists + 0x78Cu + (u32)(area_for_layer2 * 4));
    nm::ref<P<void>>(nm::addr::arena_screen_verts_2) = native::gcf_load_model_parts((s32)nm::addr::arena_screen_mesh_2, P<s16>(lists + 0x780u), P<u16>(layer2_pics), 5);

    nm::ref<P<void>>(nm::addr::arena_screen_verts_0) = native::gcf_load_model_parts((s32)nm::addr::arena_screen_mesh_0, P<s16>(lists + 0xF8u), P<u16>(lists + 0x118u), 0xF);

    const s32 area_for_layer1 = (s32)(s16)nm::arena_area();
    const u32 area_word_off = (u32)(area_for_layer1 * 4);
    const u32 layer1_meshes = nm::ref<u32>(lists + 0x160u + area_word_off);
    const u32 layer1_pics = nm::ref<u32>(lists + 0x188u + area_word_off);
    const s32 layer1_count = (s32)nm::ref<u8>(lists + 0x1B0u + (u32)area_for_layer1);
    nm::ref<P<void>>(nm::addr::arena_screen_verts_1) = native::gcf_load_model_parts((s32)nm::addr::arena_screen_mesh_1, P<s16>(layer1_meshes), P<u16>(layer1_pics), layer1_count);

    for (u32 frame_idx = 0; frame_idx < 2u; ++frame_idx) {
        const u32 pair_off = frame_idx * 4u;
        for (const CrowdAnimLayer& layer : kCrowdAnimLayers) {
            const u32 parts_addr = layer.parts_base + frame_idx * layer.parts_stride;
            const u32 pics_addr = nm::ref<u32>(lists + layer.pics_off + pair_off);
            nm::ref<P<void>>(layer.pairs_base + pair_off) = native::gcf_load_model_parts((s32)parts_addr, P<s16>(lists + layer.meshes_off), P<u16>(pics_addr), layer.part_count);
        }
    }

    const P<void> root_ptr(nm::addr::arena_screen_root_bone);
    native::eng_init_bone(root_ptr, 0, 0, 0, 0);
    nm::view::BoneView(root_ptr).child() = P<void>(nm::addr::arena_screen_bone_0);

    for (const CrowdBoneSetup& entry : kCrowdBoneSetup) {
        const nm::view::BoneView bone(entry.bone_addr);
        native::eng_init_bone(bone.ptr(), 0, 0, entry.init_y, 0);
        native::core_attach_part_mesh_to_bone(bone.ptr(), (s32)entry.mesh_addr, nm::ref<s32>(entry.verts_addr), 0);
        native::qcs_add_to_draw_list_once(bone.ptr());
        nm::view::DrawObjectView(bone.draw_object()).depth_bias() = entry.depth_bias;
        bone.next() = P<void>(entry.next_bone_addr);
        bone.parent() = root_ptr;
    }

    native::gameplay_scene_world_matrices((s32)nm::addr::arena_screen_root_bone);
}

// Shows (`(s16)shown != 0`) or hides the ring arena's stage, crowd, screen, announce-table,
// and stage-trio bone visibility flags, updates the breakable announce-table state, and
// forwards the visibility state to the ring ropes.
void orig_show_arena(s32 shown) {
    const s32 show_flag = (s32)(s16)shown;

    if (show_flag != 0) {
        constexpr u8 kShowBoneMask = static_cast<u8>(~nm::consts::WrestlerFlags::Misc::kBoneHidden);
        const s32 ring_count = (s32)nm::ring_bone_count();
        for (s32 i = 0; i < ring_count; ++i) {
            const auto flag = nm::ref<u8>(nm::addr::arena_stage_hidden + (u32)i * nm::consts::RecordSize::kBone);
            flag = (u8)((u8)flag & kShowBoneMask);
        }

        if ((s32)nm::arena_stage_objects_pool() != 0) {
            for (u32 i = 0; i < 4u; ++i) {
                const nm::view::BoneView bone(nm::addr::arena_ring_bones_15 + i * (3u * nm::consts::RecordSize::kBone));
                bone.hidden() = (u8)((u8)bone.hidden() | nm::consts::WrestlerFlags::Misc::kBoneHidden);
            }
        }

        if ((s32)nm::arena_extra_piece_pool() != 0) {
            nm::arena_extra_piece_hidden() = (u8)((u8)nm::arena_extra_piece_hidden() & kShowBoneMask);
        }

        if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) != 0u) {
            for (u32 i = 0; i < 7u; ++i) {
                const auto flag = nm::ref<u8>(nm::addr::arena_stage_set_bone_flags + i * nm::consts::RecordSize::kBone);
                flag = (u8)((u8)flag & kShowBoneMask);
            }
            nm::arena_crowd_bone_hidden() = (u8)((u8)nm::arena_crowd_bone_hidden() & kShowBoneMask);
        }

        for (u32 i = 0; i < 7u; ++i) {
            const auto flag = nm::ref<u8>(nm::addr::arena_screen_bone_1_hidden + i * nm::consts::RecordSize::kBone);
            flag = (u8)((u8)flag & kShowBoneMask);
        }

        const nm::view::BoneView stage_child(nm::addr::stage_set_child_bone);
        stage_child.hidden() = (u8)((u8)stage_child.hidden() & kShowBoneMask);

        const bool match_suppress =
            ((static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kRule100000) != 0u) ||
            ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) != 0u);
        if (!match_suppress && !arena_without_table()) {
            for (u32 i = 0; i < 4u; ++i) {
                const auto flag = nm::ref<u8>(nm::addr::announce_table_bone_flags + i * nm::consts::RecordSize::kBone);
                flag = (u8)((u8)flag & kShowBoneMask);
            }
            native::table2_show(true);
            nm::break_table_state() = 0;
        }
        if (!match_suppress && !arena_without_steps()) {
            for (u32 group = 0; group < 2u; ++group) {
                for (u32 member = 0; member < 3u; ++member) {
                    const nm::view::BoneView bone(
                        nm::addr::stage_trio_bones +
                        group * (3u * nm::consts::RecordSize::kBone) +
                        member * nm::consts::RecordSize::kBone);
                    bone.hidden() = (u8)((u8)bone.hidden() & kShowBoneMask);
                }
            }
        }
    } else {
        for (u32 i = 0; i < nm::consts::Area::kRingBonesFull; ++i) {
            const auto flag = nm::ref<u8>(nm::addr::arena_stage_hidden + i * nm::consts::RecordSize::kBone);
            flag = (u8)((u8)flag | nm::consts::WrestlerFlags::Misc::kBoneHidden);
        }

        if ((s32)nm::arena_extra_piece_pool() != 0) {
            nm::arena_extra_piece_hidden() =
                (u8)((u8)nm::arena_extra_piece_hidden() | nm::consts::WrestlerFlags::Misc::kBoneHidden);
        }

        if (nm::ref<s32>(nm::addr::arena_venue_mode) == 0) {
            for (u32 i = 0; i < 7u; ++i) {
                const auto flag = nm::ref<u8>(nm::addr::arena_stage_set_bone_flags + i * nm::consts::RecordSize::kBone);
                flag = (u8)((u8)flag | nm::consts::WrestlerFlags::Misc::kBoneHidden);
            }
            nm::arena_crowd_bone_hidden() =
                (u8)((u8)nm::arena_crowd_bone_hidden() | nm::consts::WrestlerFlags::Misc::kBoneHidden);
        }

        for (u32 i = 0; i < 8u; ++i) {
            const auto flag = nm::ref<u8>(nm::addr::arena_screen_bones_hidden + i * nm::consts::RecordSize::kBone);
            flag = (u8)((u8)flag | nm::consts::WrestlerFlags::Misc::kBoneHidden);
        }

        for (u32 i = 0; i < 2u; ++i) {
            const auto flag = nm::ref<u8>(nm::addr::stage_set_root_bone_hidden + i * nm::consts::RecordSize::kBone);
            flag = (u8)((u8)flag | nm::consts::WrestlerFlags::Misc::kBoneHidden);
        }

        for (u32 i = 0; i < 4u; ++i) {
            const auto flag = nm::ref<u8>(nm::addr::announce_table_bone_flags + i * nm::consts::RecordSize::kBone);
            flag = (u8)((u8)flag | nm::consts::WrestlerFlags::Misc::kBoneHidden);
        }
        native::table2_show(false);
        nm::break_table_state() = 3;

        for (u32 group = 0; group < 2u; ++group) {
            for (u32 member = 0; member < 3u; ++member) {
                const nm::view::BoneView bone(
                    nm::addr::stage_trio_bones +
                    group * (3u * nm::consts::RecordSize::kBone) +
                    member * nm::consts::RecordSize::kBone);
                bone.hidden() = (u8)((u8)bone.hidden() | nm::consts::WrestlerFlags::Misc::kBoneHidden);
            }
        }
    }

    native::phys_show_ring_ropes(show_flag);
}

// Rebuilds the arena's crowd, backdrop, and screen meshes in place for venue `arg0`:
// frees each previously allocated model-part set (using the prior arena area's count for
// layer 1), reloads all static and two-frame animated crowd layers through
// `lift_bases.arena_lists`, reattaches and relinks the seven child bones, and updates the
// scene root's world matrices.
void orig_func_8001D4D4(s32 arg0) {
    const u32 lists = lift_bases.arena_lists;
    const P<void> root_ptr(nm::addr::arena_screen_root_bone);

    // Layer 0: static 15-part backdrop/screen set.
    native::chs_free_model_parts((s32)nm::addr::arena_screen_mesh_0, nm::ref<s32>(nm::addr::arena_screen_verts_0), 0xF);
    const s32 dl0 = (s32)native::gcf_load_model_parts((s32)nm::addr::arena_screen_mesh_0, P<s16>(lists + 0xF8u), P<u16>(lists + 0x118u), 0xF).a;
    nm::ref<s32>(nm::addr::arena_screen_verts_0) = dl0;
    native::core_attach_part_mesh_to_bone(P<void>(nm::addr::arena_screen_bone_0), (s32)nm::addr::arena_screen_mesh_0, dl0, 0);
    const nm::view::BoneView bone0(nm::addr::arena_screen_bone_0);
    bone0.next() = P<void>(nm::addr::arena_screen_bone_1);
    bone0.parent() = root_ptr;

    // Layer 1: venue-specific variable-count arena set (freed with previous area's count).
    const s32 old_area = (s32)(s16)nm::arena_area();
    const s32 old_layer1_count = (s32)nm::ref<u8>(lists + 0x1B0u + (u32)old_area);
    native::chs_free_model_parts((s32)nm::addr::arena_screen_mesh_1, nm::ref<s32>(nm::addr::arena_screen_verts_1), old_layer1_count);

    const s32 new_area = (s32)(s16)arg0;
    const u32 new_area_word_off = (u32)(new_area * 4);
    const u32 new_layer1_meshes = nm::ref<u32>(lists + 0x160u + new_area_word_off);
    const u32 new_layer1_pics = nm::ref<u32>(lists + 0x188u + new_area_word_off);
    const s32 new_layer1_count = (s32)nm::ref<u8>(lists + 0x1B0u + (u32)new_area);
    const s32 dl1 = (s32)native::gcf_load_model_parts((s32)nm::addr::arena_screen_mesh_1, P<s16>(new_layer1_meshes), P<u16>(new_layer1_pics), new_layer1_count).a;
    nm::ref<s32>(nm::addr::arena_screen_verts_1) = dl1;
    native::core_attach_part_mesh_to_bone(P<void>(nm::addr::arena_screen_bone_1), (s32)nm::addr::arena_screen_mesh_1, dl1, 0);
    const nm::view::BoneView bone1(nm::addr::arena_screen_bone_1);
    bone1.next() = P<void>(nm::addr::arena_screen_bone_2);
    bone1.parent() = root_ptr;

    // Layer 2: 5-part venue header/truss set.
    native::chs_free_model_parts((s32)nm::addr::arena_screen_mesh_2, nm::ref<s32>(nm::addr::arena_screen_verts_2), 5);
    const u32 new_layer2_pics = nm::ref<u32>(lists + 0x78Cu + new_area_word_off);
    const s32 dl2 = (s32)native::gcf_load_model_parts((s32)nm::addr::arena_screen_mesh_2, P<s16>(lists + 0x780u), P<u16>(new_layer2_pics), 5).a;
    nm::ref<s32>(nm::addr::arena_screen_verts_2) = dl2;
    native::core_attach_part_mesh_to_bone(P<void>(nm::addr::arena_screen_bone_2), (s32)nm::addr::arena_screen_mesh_2, dl2, 0);
    const nm::view::BoneView bone2(nm::addr::arena_screen_bone_2);
    bone2.next() = P<void>(nm::addr::arena_screen_bone_4);
    bone2.parent() = root_ptr;

    // Layers 3..6: four paired two-frame animated crowd layers.
    for (const CrowdAnimLayer& layer : kCrowdAnimLayers) {
        for (u32 frame_idx = 0; frame_idx < 2u; ++frame_idx) {
            const u32 parts_addr = layer.parts_base + frame_idx * layer.parts_stride;
            const auto dl_slot = nm::ref<s32>(layer.pairs_base + frame_idx * 4u);
            native::chs_free_model_parts((s32)parts_addr, (s32)dl_slot, layer.part_count);

            const u32 pics_addr = nm::ref<u32>(lists + layer.pics_off + frame_idx * 4u);
            dl_slot = (s32)native::gcf_load_model_parts((s32)parts_addr, P<s16>(lists + layer.meshes_off), P<u16>(pics_addr), layer.part_count).a;
        }

        const nm::view::BoneView bone(layer.bone_addr);
        native::core_attach_part_mesh_to_bone(bone.ptr(), (s32)layer.parts_base, nm::ref<s32>(layer.pairs_base), 0);
        bone.next() = P<void>(layer.next_bone_addr);
        bone.parent() = root_ptr;
    }

    native::gameplay_scene_world_matrices((s32)nm::addr::arena_screen_root_bone);
}

// Advances wrestler state 114 (outside dive to the floor from the ropes): aligns onto the
// ropes (phases 0-1), branches to a simple vault (phase 5) or full diving attack (phases
// 2-4) based on the wrestler's dive move bit, checks dive contact/flight, knocks wrestlers
// off the apron, and transitions to the landing or recovery state when the animation ends.
void orig_wrestler_state_114_outside_dive(P<void> step, s32 radius) {
    const nm::view::StepContextView step_ctx(step);
    const P<void> his_ptr = step_ctx.his_record();
    const nm::view::WrestlerView wrestler(his_ptr);
    const u32 phase = (u32)(s32)wrestler.phase();

    if (phase >= 6u) {
        return;
    }

    switch (phase) {
    case 0: {
        const nm::view::MatchInfoView info(wrestler.match_info());
        wrestler.dive_flags() = 0u;

        s32 file = 0x2F47;
        if (((s32)info.move_bits() & 0x1000) == 0) {
            file = native::cfg_pick_movement_file(step, 0, 0);
        }
        native::ama_start_animation(his_ptr, (u32)file, 2);
        native::glc2_start_placement_slide(his_ptr, P<void>(0u), 0);
        wrestler.phase() = (s32)wrestler.phase() + 1;
        [[fallthrough]];
    }
    case 1:
        if (native::chs_step_timed_slide(his_ptr, 0) != 0) {
            const nm::view::MatchInfoView info(wrestler.match_info());
            if (((s32)info.move_bits() & 0x1000) == 0) {
                native::ama_start_animation(his_ptr, 0x2F48u, 2);
                const u32 wall_normal_addr =
                    nm::view::WallRecordView(wrestler.nearest_wall()).addr() +
                    (u32)nm::field::WallRecord::normal_x;
                const u32 side_mask =
                    (u32)native::phys_wall_side_mask_for_direction((s32)wall_normal_addr);
                wrestler.dive_side_mask() = (u16)side_mask;
                if ((side_mask & 0x300u) != 0u) {
                    wrestler.zone_override() = (s32)nm::addr::dive_zone_override_sides_a;
                }
                if (((u32)(u16)wrestler.dive_side_mask() & 0xC00u) != 0u) {
                    wrestler.zone_override() = (s32)nm::addr::dive_zone_override_sides_b;
                }
                wrestler.phase() = 5;
            } else {
                wrestler.phase() = (s32)wrestler.phase() + 1;
            }
        }
        break;
    case 2:
        if ((s16)wrestler.anim_frames_left() <= 0) {
            native::gameplay_wrestler_set_move((s32)his_ptr.a, (s32)step_ctx.slot(), 0x10C);
            const s32 file = native::movex_anim(his_ptr, 0);
            native::ama_start_animation(his_ptr, (u32)file, 1);
            wrestler.phase() = (s32)wrestler.phase() + 1;
        }
        break;
    case 3:
        if (native::gcf_check_dive_contact(his_ptr, step_ctx.target_record(), radius) != 0) {
            if (((u8)wrestler.dive_flags() & nm::consts::WrestlerFlags::Misc::kDiveFlagsCountHit) != 0u) {
                game::count_hit_stat_native(his_ptr, step_ctx.target_record(), 0u);
            }
            wrestler.phase() = (s32)wrestler.phase() + 1;
        }
        [[fallthrough]];
    case 4:
        if (((u8)wrestler.dive_flags() & nm::consts::WrestlerFlags::Misc::kDiveFlagsCountHit) == 0u) {
            const s32 slot = (s32)step_ctx.slot();
            const s32 replay_bit = nm::ref<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot * 4));
            nm::scene_word() = (s32)nm::scene_word() & ~replay_bit;
        }
        native::glc_check_dive_reach_contact(his_ptr, 0);
        native::maf_step_dive_flight(his_ptr, (s32)P<void>(step_ctx.target_record()).a, 1);
        native::hfs_knock_men_off_apron(his_ptr, 0x400);
        if ((s16)wrestler.anim_frames_left() <= 0) {
            native::wrs_finish_animation_file(his_ptr);
            if (((u8)wrestler.dive_flags() & nm::consts::WrestlerFlags::Misc::kDiveFlagsCountHit) != 0u) {
                native::wh_change_state((s32)his_ptr.a, static_cast<s32>(nm::consts::WrestlerStateId::kAfterDive));
            } else {
                native::tfs_finish_dive(his_ptr);
            }
        }
        break;
    case 5: {
        const s32 sides = (s32)(u16)wrestler.dive_side_mask();
        native::sh_keep_apart_from_others_masked((s32)his_ptr.a, sides, 0x40800000 /* 4.0f */);
        native::eng_push_out_of_walls((s32)his_ptr.a, 0x40800000 /* 4.0f */, 0, 0xFFFFE);
        native::maf_on_animation_ending(step, 0x4B);
        break;
    }
    }
}

// Processes a confirmed selection on the match-setup screens (ARENA=5, PLAYER=6, MATCH=7,
// NUMBER=9, TITLE=12, RULES=21): persists remembered page cursors, updates match type /
// rules / arena / title selections according to the active menu context, plays the page-
// transition chime if the screen changes, and returns the destination screen ID.
s32 orig_confirm_match_setup_item(P<void> record, s32 pressed) {
    const nm::view::MenuScreenView screen_view(record);
    const s32 cursor = (s32)(s16)screen_view.cursor();
    s32 next_screen = (s32)(s16)nm::menu_screen();
    const nm::view::MenuRowView row = nm::view::MenuRowView(screen_view.rows())[cursor];

    constexpr s32 kArenaScreen = static_cast<s32>(nm::consts::MenuScreenId::kArena);
    constexpr s32 kPlayerScreen = static_cast<s32>(nm::consts::MenuScreenId::kPlayer);
    constexpr s32 kMatchTypeScreen = static_cast<s32>(nm::consts::MenuScreenId::kMatchType);
    constexpr s32 kNumberScreen = static_cast<s32>(nm::consts::MenuScreenId::kNumber);
    constexpr s32 kTitleScreen = static_cast<s32>(nm::consts::MenuScreenId::kTitle);
    constexpr s32 kRulesScreen = static_cast<s32>(nm::consts::MenuScreenId::kRules);

    switch ((s32)(s16)(next_screen - kArenaScreen)) {
    case kMatchTypeScreen - kArenaScreen: {  // Screen 7: MATCH
        native::eng_clear_picks();
        native::menus_set_match_type();

        if (native::ovl_menu_context() != 2) {
            if ((s32)(s8)nm::remembered_choices() != (s32)(s16)screen_view.cursor()) {
                native::maf_reset_remembered_choices(2);
            }
            nm::remembered_choices() = (s8)(u16)screen_view.cursor();
        }

        const s32 context = native::ovl_menu_context();
        if (context == static_cast<s32>(nm::consts::MenuContext::kMultiPlay)) {
            nm::menu_context() = static_cast<s8>(nm::consts::MenuContext::kMultiPlay);
            const u16 label = row.label();
            u32 mode_bit = 0u;
            if (label == static_cast<u16>(nm::consts::MatchTypeLabel::kMultiPlayA)) {
                mode_bit = nm::consts::MatchType::kMultiPlayLabel8522;
            } else if (label == static_cast<u16>(nm::consts::MatchTypeLabel::kMultiPlayC)) {
                mode_bit = nm::consts::MatchType::kMultiPlayLabel8524;
            } else if (label == static_cast<u16>(nm::consts::MatchTypeLabel::kMultiPlayB)) {
                mode_bit = nm::consts::MatchType::kMultiPlayLabel8523;
            }
            if (mode_bit != 0u) {
                nm::match_type() = static_cast<s32>(mode_bit | nm::consts::MatchType::kRoyalRumble);
                native::hooks_number_setup();
            }
            next_screen = (pressed == 1) ? kNumberScreen : choose_title_or_screen(kRulesScreen);
        } else if (context == 2) {
            if ((s32)(s8)nm::remembered_choices() != (s32)(s16)screen_view.cursor()) {
                native::maf_reset_remembered_choices(4);
            }
            nm::remembered_choices() = (s8)(u16)screen_view.cursor();
            next_screen = (pressed == 1) ? kRulesScreen : choose_title_or_screen(kRulesScreen);
        } else if (pressed == 1) {
            if (native::ovl_menu_context() == 3) {
                next_screen = native::hooks_number_setup();
            } else {
                next_screen = native::agm_init_player_page();
            }
        } else {
            next_screen = choose_title_or_screen(kRulesScreen);
        }
        break;
    }
    case kNumberScreen - kArenaScreen:  // Screen 9: NUMBER
        if (native::ovl_menu_context() != 2) {
            native::hooks_number_confirm();
            if (native::ovl_menu_context() == 3) {
                next_screen = (pressed != 1) ? kMatchTypeScreen : kArenaScreen;
            } else {
                next_screen = (pressed == 1) ? native::agm_init_player_page() : kMatchTypeScreen;
            }
        }
        break;
    case kPlayerScreen - kArenaScreen:  // Screen 6: PLAYER
        native::ctrl_set_pick_controllers_and_reset_select((s32)(u16)row.label());
        nm::remembered_player() = (s8)(u16)screen_view.cursor();
        if (pressed == 1) {
            next_screen = kArenaScreen;
        } else if (native::ovl_menu_context() == static_cast<s32>(nm::consts::MenuContext::kMultiPlay)) {
            next_screen = kNumberScreen;
            native::hooks_number_setup();
        } else {
            next_screen = kMatchTypeScreen;
        }
        break;
    case kArenaScreen - kArenaScreen: {  // Screen 5: ARENA
        const s32 context = native::ovl_menu_context();
        if (context != 2) {
            next_screen = kRulesScreen;
            nm::select_arena() = (u8)((u8)row.label_index() & 0xFu);
            if (context != static_cast<s32>(nm::consts::MenuContext::kContext7) && pressed != 1) {
                if (native::ovl_menu_context() == 3) {
                    next_screen = kNumberScreen;
                    native::hooks_number_setup();
                } else {
                    next_screen = native::agm_init_player_page();
                }
            }
            nm::page_memory() = (s8)((u8)row.label_index() & 0xFu);
        }
        break;
    }
    case kRulesScreen - kArenaScreen:  // Screen 21: RULES
        if ((s8)nm::page_editable() != 0 ||
            native::ovl_menu_context() == static_cast<s32>(nm::consts::MenuContext::kContext7)) {
            native::hooks_rules_apply(0);
            native::gce_set_match_flags_from_kind();
            const s32 context = native::ovl_menu_context();
            if (context != 2) {
                next_screen = kArenaScreen;
                if (context != static_cast<s32>(nm::consts::MenuContext::kContext7)) {
                    if (pressed == 1) {
                        next_screen = choose_title_or_screen(kMatchTypeScreen);
                    }
                    nm::remembered_choice_3() = 1;
                }
            } else {
                const s32 card_mode = (s32)(u16)nm::card_mode();
                nm::remembered_choice_3() = 1;
                if (card_mode == 1) {
                    nm::state::copy_preset_rules_from_rdram(
                        static_cast<u32>(static_cast<s32>(static_cast<s8>(nm::card_current_match()))),
                        nm::addr::rules_page_choices);
                    next_screen = (pressed == 1) ? choose_title_or_screen(kMatchTypeScreen) : kMatchTypeScreen;
                }
            }
        }
        break;
    case kTitleScreen - kArenaScreen:  // Screen 12: TITLE
        native::wr_set_match_title_from_label((s32)(u16)row.label());
        next_screen = (pressed == 1) ? kMatchTypeScreen : kRulesScreen;
        break;
    }

    if (next_screen != (s32)(s16)nm::menu_screen()) {
        nm::screen_changed() = 1;
        nm::menu_sound() = 0x407;
    }
    return next_screen;
}

// Initiates a backstage/ring area transition when `wrestler` (optionally carrying/dragging
// `partner`) hits a door wall listed in `door_area_table`, supporting any active slot count
// passed in ABI register `$gp` (`ctx->r28`). Resolves the destination area, puts the
// transitioning wrestler(s) into state 190, builds `area_change_slot_order` with the
// initiator(s) first followed by all other active wrestlers sorted by XZ distance, and
// returns 1 if a transition started (0 otherwise).
s32 orig_start_area_change_any_count(P<void> wrestler, s32 partner) {
    const s32 slot_count = nm_slot_count();
    if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kExtraRingPiece) != 0u ||
        (static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kNoAreaChange) != 0u) {
        return 0;
    }

    const nm::view::WrestlerView w(wrestler);
    w.flags_8c() = (u16)((u16)w.flags_8c() | nm::consts::WrestlerFlags::Flags8C::kAreaChangeStarter);
    nm::match_previous_area() = (s32)nm::match_area();

    const u16 target_wall = nm::view::WallRecordView(w.nearest_wall()).wall_number();
    s32 door_code = 0;
    bool found_door = false;
    for (u32 offset = 0;; offset += 4u) {
        const u16 entry_wall = nm::ref<u16>(nm::addr::door_area_table + offset);
        if (entry_wall == 0xFFFFu) {
            break;
        }
        if (entry_wall == target_wall) {
            door_code = (s32)nm::ref<s16>(nm::addr::door_area_table + offset + 2u);
            found_door = true;
            break;
        }
    }
    if (!found_door) {
        return 0;
    }

    const u32 door_bits = (u32)door_code & 0xFFFFu;
    s32 next_area;
    if (door_code < 0) {
        next_area = (s32)nm::match_area() + nm::consts::Area::kRingToBackstageDelta;
    } else if ((u32)door_code >= nm::consts::Area::kDoorToRing) {
        next_area = (s32)nm::match_area() - nm::consts::Area::kRingToBackstageDelta;
    } else if ((u32)door_code >= nm::consts::Area::kDoorToStartVenueBackstage) {
        next_area = static_cast<s32>(nm::match_start_venue()) + nm::consts::Area::kRingToBackstageDelta;
    } else {
        next_area = (s32)(door_bits & nm::consts::Area::kDoorAreaMask);
    }

    nm::match_wanted_area() = next_area;
    native::sh_request_area_change(next_area);
    native::ama_set_wrestler_state(wrestler, static_cast<s32>(nm::consts::WrestlerStateId::kAreaChange));

    u16 flight_frames = 0x2710u;
    if ((door_bits & 0x1000u) != 0u) {
        nm::match_start_flags() = (u8)((u8)nm::match_start_flags() | 4u);
        flight_frames = ((s32)w.prev_state() == static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) ? 6u : 4u;
    }
    w.flight_frames() = (s16)flight_frames;

    if (partner != 0) {
        const P<void> partner_ptr((u32)partner);
        native::ama_set_wrestler_state(partner_ptr, static_cast<s32>(nm::consts::WrestlerStateId::kAreaChange));
        nm::view::WrestlerView(partner_ptr).flight_frames() = (s16)w.flight_frames();
    }

    for (s32 i = 0; i < slot_count; ++i) {
        nm::ref<s32>(nm::addr::area_change_slot_order + (u32)(i * 4)) = nm::consts::Slots::kNoSlot;
    }

    const s32 self_slot = (s32)(s16)w.slot();
    s32 fixed_count;
    if ((s32)w.prev_state() == static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) {
        nm::ref<s32>(nm::addr::area_change_slot_order) = self_slot | 0x100;
        fixed_count = 1;
        w.state_counter() = (u16)((u16)w.state_counter() | 1u);
    } else {
        nm::ref<s32>(nm::addr::area_change_slot_order) = self_slot | 0x200;
        fixed_count = 2;
        nm::ref<s32>(nm::addr::area_change_slot_order + 4u) =
            (s32)(s16)nm::view::WrestlerView(partner).slot() | 0x400;
    }

    std::array<f32, 64> distances{};
    const auto wrestlers = nm::view::WrestlerView::from(nm::addr::wrestler_records);
    const s32 self_pos_addr = (s32)(wrestler.a + (u32)nm::field::Wrestler::x);
    s32 extra_count = 0;

    for (s32 i = 0; i < slot_count; ++i) {
        if ((u16)wrestlers[i].superstar() == nm::consts::Slots::kEmptySuperstar) {
            continue;
        }
        if (i == (nm::ref<s32>(nm::addr::area_change_slot_order) & 0xFF)) {
            continue;
        }
        if (i == (nm::ref<s32>(nm::addr::area_change_slot_order + 4u) & 0xFF)) {
            continue;
        }
        const s32 dst_idx = fixed_count + extra_count;
        nm::ref<s32>(nm::addr::area_change_slot_order + (u32)(dst_idx * 4)) = i;
        const s32 other_pos_addr = (s32)(wrestlers[i].addr() + (u32)nm::field::Wrestler::x);
        distances[(size_t)dst_idx] = native::math_distance_xz(self_pos_addr, other_pos_addr);
        ++extra_count;
    }

    const s32 total = fixed_count + extra_count;
    for (s32 a = fixed_count; a < total - 1; ++a) {
        for (s32 b = a + 1; b < total; ++b) {
            if (distances[(size_t)b] < distances[(size_t)a]) {
                const f32 tmp_dist = distances[(size_t)b];
                distances[(size_t)b] = distances[(size_t)a];
                distances[(size_t)a] = tmp_dist;

                const auto slot_a = nm::ref<s32>(nm::addr::area_change_slot_order + (u32)(a * 4));
                const auto slot_b = nm::ref<s32>(nm::addr::area_change_slot_order + (u32)(b * 4));
                const s32 tmp_slot = (s32)slot_b;
                slot_b = (s32)slot_a;
                slot_a = tmp_slot;
            }
        }
    }

    return 1;
}

// Decodes the currently highlighted match-type menu row's label ID into the global
// `match_type` bitmask, `picks_wanted` participant count, and (for Multi Play / Royal
// Rumble modes) `mode_number` according to the active menu context.
void orig_set_match_type_from_row(void) {
    const s32 cursor_row = (s32)(s16)nm::match_type_cursor();
    nm::match_type() = 0;

    const nm::view::MenuRowView row = nm::view::MenuRowView((u32)nm::exhibition_screen_rows())[cursor_row];
    const s32 context = native::ovl_menu_context();
    const u16 label = row.label();

    switch (context) {
    case static_cast<s32>(nm::consts::MenuContext::kMultiPlay):  // Multi Play
        if (label == static_cast<u16>(nm::consts::MatchTypeLabel::kMultiPlayA)) {
            nm::match_type() = static_cast<s32>(
                nm::consts::MatchType::kMultiPlayLabel8522 | nm::consts::MatchType::kRoyalRumble);
        } else if (label == static_cast<u16>(nm::consts::MatchTypeLabel::kMultiPlayB)) {
            nm::match_type() = static_cast<s32>(
                nm::consts::MatchType::kMultiPlayLabel8523 | nm::consts::MatchType::kRoyalRumble);
        } else if (label == static_cast<u16>(nm::consts::MatchTypeLabel::kMultiPlayC)) {
            nm::match_type() = static_cast<s32>(
                nm::consts::MatchType::kMultiPlayLabel8524 | nm::consts::MatchType::kRoyalRumble);
        }
        nm::mode_number() = 4;
        nm::picks_wanted() = 4;
        break;
    case static_cast<s32>(nm::consts::MenuContext::kHandicapOrTripleThreat):  // Handicap / Triple Threat category
        nm::match_type() = static_cast<s32>(nm::consts::MatchType::kCategoryHandicapOrTripleThreat);
        if (label == static_cast<u16>(nm::consts::MatchTypeLabel::kRow851C)) {
            nm::match_type() = static_cast<s32>(
                nm::consts::MatchType::kCategoryHandicapOrTripleThreat | nm::consts::MatchType::kLayout2Picks);
            nm::picks_wanted() = 3;
        } else if (label == static_cast<u16>(nm::consts::MatchTypeLabel::kRow851E)) {
            nm::match_type() = static_cast<s32>(
                nm::consts::MatchType::kCategoryHandicapOrTripleThreat | nm::consts::MatchType::kLayout3PicksA);
            nm::picks_wanted() = 4;
        } else if (label == static_cast<u16>(nm::consts::MatchTypeLabel::kRow851F)) {
            nm::match_type() = static_cast<s32>(
                nm::consts::MatchType::kCategoryHandicapOrTripleThreat | nm::consts::MatchType::kLayout3PicksB);
            nm::picks_wanted() = 4;
        }
        break;
    case static_cast<s32>(nm::consts::MenuContext::kCageLadderHardcoreA):
    case static_cast<s32>(nm::consts::MenuContext::kCageLadderHardcoreB): {  // Cage / Ladder / Hardcore category contexts
        const u32 base_bits =
            (native::ovl_menu_context() == static_cast<s32>(nm::consts::MenuContext::kCageLadderHardcoreA))
                ? nm::consts::MatchType::kCategoryContext5
                : nm::consts::MatchType::kCategoryContext6;
        nm::match_type() = static_cast<s32>(base_bits);
        switch (label) {
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow851C):
            nm::picks_wanted() = 2;
            nm::match_type() = static_cast<s32>(base_bits | nm::consts::MatchType::kLayout2Picks);
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow851D):
            nm::picks_wanted() = 4;
            nm::match_type() = static_cast<s32>(base_bits | nm::consts::MatchType::kLayout4Picks);
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow851E):
            nm::picks_wanted() = 3;
            nm::match_type() = static_cast<s32>(base_bits | nm::consts::MatchType::kLayout3PicksA);
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow851F):
            nm::picks_wanted() = 3;
            nm::match_type() = static_cast<s32>(base_bits | nm::consts::MatchType::kLayout3PicksB);
            break;
        default:
            break;
        }
        break;
    }
    default:  // Standard Exhibition / PPV / King of the Ring contexts
        switch (label) {
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow851C):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kLayout2Picks);
            nm::picks_wanted() = 2;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow851D):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kLayout4Picks);
            nm::picks_wanted() = 4;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow851E):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kLayout3PicksA);
            nm::picks_wanted() = 3;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow851F):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kLayout3PicksB);
            nm::picks_wanted() = 3;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow8520):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kLayout2PicksAlt);
            nm::picks_wanted() = 2;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRoyalRumble):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kRoyalRumble);
            nm::picks_wanted() = 4;
            nm::mode_number() = 4;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow8525):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kCategoryContext5 | nm::consts::MatchType::kLayout2Picks);
            nm::picks_wanted() = 2;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow8526):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kCategoryContext5 | nm::consts::MatchType::kLayout4Picks);
            nm::picks_wanted() = 4;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow8527):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kCategoryContext5 | nm::consts::MatchType::kLayout3PicksA);
            nm::picks_wanted() = 3;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow8528):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kCategoryContext5 | nm::consts::MatchType::kLayout3PicksB);
            nm::picks_wanted() = 3;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow8529):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kCategoryHandicapOrTripleThreat | nm::consts::MatchType::kLayout2Picks);
            nm::picks_wanted() = 3;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow852A):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kCategoryHandicapOrTripleThreat | nm::consts::MatchType::kLayout3PicksA);
            nm::picks_wanted() = 4;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow852B):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kCategoryHandicapOrTripleThreat | nm::consts::MatchType::kLayout3PicksB);
            nm::picks_wanted() = 4;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow852C):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kCategoryContext6 | nm::consts::MatchType::kLayout2Picks);
            nm::picks_wanted() = 2;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow852D):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kCategoryContext6 | nm::consts::MatchType::kLayout4Picks);
            nm::picks_wanted() = 4;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow852E):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kCategoryContext6 | nm::consts::MatchType::kLayout3PicksA);
            nm::picks_wanted() = 3;
            break;
        case static_cast<u16>(nm::consts::MatchTypeLabel::kRow852F):
            nm::match_type() = static_cast<s32>(nm::consts::MatchType::kCategoryContext6 | nm::consts::MatchType::kLayout3PicksB);
            nm::picks_wanted() = 3;
            break;
        default: break;
        }
        break;
    }
}

// Advances wrestler state 113 (running dive over the ropes, e.g., Baseball Slide or Suicide
// Dive): starts the selected moveset entry and rope-side zone override (phase 0), triggers
// the flight animation (phase 1), manages contact windows, apron knock-offs, wall/wrestler
// separation (phases 2-4), and finishes into state 48 or `finish_dive` on completion.
void orig_wrestler_state_113_dive_over_ropes(P<void> step, s32 radius) {
    const nm::view::StepContextView step_ctx(step);
    const P<void> his_ptr = step_ctx.his_record();
    const nm::view::WrestlerView wrestler(his_ptr);
    const u32 phase = (u32)(s32)wrestler.phase();

    if (phase >= 5u) {
        return;
    }

    switch (phase) {
    case 0: {
        wrestler.dive_flags() = 0u;
        native::gameplay_wrestler_set_move((s32)his_ptr.a, (s32)step_ctx.slot(), (s32)(s16)wrestler.move_index());
        const s32 file = native::movex_anim(his_ptr, 0);
        native::ama_start_animation(his_ptr, (u32)file, 1);

        if (((u16)wrestler.unknown_da() & 1u) != 0u) {
            wrestler.dive_side_mask() = 0xC00u;
            wrestler.zone_override() = (s32)nm::addr::dive_zone_override_sides_b;
        } else {
            wrestler.dive_side_mask() = 0x300u;
            wrestler.zone_override() = (s32)nm::addr::dive_zone_override_sides_a;
        }

        if ((s16)wrestler.move_index() == 0x10B) {
            wrestler.phase() = 4;
        } else {
            wrestler.phase() = (s32)wrestler.phase() + 1;
        }
        break;
    }
    case 1:
        if ((s16)wrestler.anim_frames_left() <= 0) {
            const s32 file = native::movex_anim(his_ptr, 1);
            native::ama_start_animation(his_ptr, (u32)file, 1);
            wrestler.phase() = (s32)wrestler.phase() + 1;
        }
        break;
    case 2:
        if ((s32)(s16)wrestler.anim_frame() >= (s32)(u8)wrestler.window_start_frame()) {
            wrestler.area_bits() = (u16)(
                ((u16)wrestler.area_bits() & static_cast<u16>(~nm::consts::WrestlerFlags::AreaBits::kBit0)) |
                nm::consts::WrestlerFlags::AreaBits::kBit2);
        }
        if (native::gcf_check_dive_contact(his_ptr, step_ctx.target_record(), radius) != 0) {
            if (((u8)wrestler.dive_flags() & nm::consts::WrestlerFlags::Misc::kDiveFlagsCountHit) != 0u) {
                game::count_hit_stat_native(his_ptr, step_ctx.target_record(), 0u);
            }
            wrestler.phase() = (s32)wrestler.phase() + 1;
        }
        if ((u8)wrestler.end_level() != 2u) {
            wrestler.area_bits() = (u16)(
                ((u16)wrestler.area_bits() & static_cast<u16>(~nm::consts::WrestlerFlags::AreaBits::kBit2)) |
                nm::consts::WrestlerFlags::AreaBits::kBit0);
        }
        [[fallthrough]];
    case 3:
        wrestler.flags_8a() = (u16)((u16)wrestler.flags_8a() | 0x40u);
        if (((u8)wrestler.dive_flags() & nm::consts::WrestlerFlags::Misc::kDiveFlagsCountHit) == 0u) {
            const s32 slot = (s32)step_ctx.slot();
            const s32 replay_bit = nm::ref<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot * 4));
            nm::scene_word() = (s32)nm::scene_word() & ~replay_bit;
        }
        native::hfs_knock_men_off_apron(his_ptr, 0x400);

        if ((s32)(s16)wrestler.anim_frame() >= (s32)(u8)wrestler.window_end_frame()) {
            wrestler.flags_8a() = (u16)((u16)wrestler.flags_8a() & 0xFFBFu);
            if ((u8)wrestler.end_level() == 2u) {
                native::glc_check_dive_reach_contact(his_ptr, 0);
            } else {
                const s32 sides = (s32)(u16)wrestler.dive_side_mask();
                native::sh_keep_apart_from_others_masked((s32)his_ptr.a, sides, 0x40800000 /* 4.0f */);
            }
            native::eng_push_out_of_walls((s32)his_ptr.a, 0x40800000 /* 4.0f */, 0, 0xFFFFE);
        }

        if ((s16)wrestler.anim_frames_left() <= 0) {
            native::wrs_finish_animation_file(his_ptr);
            if (((u8)wrestler.dive_flags() & nm::consts::WrestlerFlags::Misc::kDiveFlagsCountHit) != 0u) {
                native::wh_change_state((s32)his_ptr.a, static_cast<s32>(nm::consts::WrestlerStateId::kAfterDive));
            } else {
                native::tfs_finish_dive(his_ptr);
            }
        }
        break;
    case 4:
        if ((u8)wrestler.end_level() != 2u) {
            const s32 sides = (s32)(u16)wrestler.dive_side_mask();
            native::sh_keep_apart_from_others_masked((s32)his_ptr.a, sides, 0x40800000 /* 4.0f */);
            native::eng_push_out_of_walls((s32)his_ptr.a, 0x40800000 /* 4.0f */, 0, 0xFFFFE);
        }
        native::maf_on_animation_ending(step, 0x2000);
        break;
    }
}

}  // namespace native
