// native_rom_hook_orig_ring.cpp -- Clean native C++ original-tier implementations
// for ring arena scene construction, match elimination resolution, and match memory
// initialization (3 functions).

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
#include "native_logic_rumble.h"
#include "native_save_store.h"
#include "nm_career_launcher.h"
#include "nm_libultra.h"

namespace native {
namespace {

constexpr u32 kBoneStride = nm::consts::RecordSize::kBone;
constexpr u32 kPartStride = nm::consts::RecordSize::kModelPart;
constexpr u32 kBoneMtxOffset = nm::consts::RecordSize::kBoneMatrixOffset;

// Fixed ROM ring/cage part-ID tables (not relocated through lift_bases.arena_lists).
constexpr u32 kExtraPieceMesh = nm::addr::shared_part_palette_unloaded + 0x64u;
constexpr u32 kExtraPiecePic = nm::addr::shared_part_palette_unloaded + 0x68u;
constexpr u32 kCagePartMeshes = nm::addr::shared_part_palette_unloaded + 0x304u;
constexpr u32 kCageWallMesh = nm::addr::shared_part_palette_unloaded + 0x314u;
constexpr u32 kCagePartPics = nm::addr::shared_part_palette_unloaded + 0x318u;
constexpr u32 kCageWallPic = nm::addr::shared_part_palette_unloaded + 0x328u;

// ROM double constant holding the per-corner Y-rotation step (90 degrees).
constexpr u32 kF64CornerAngleStep = nm::addr::f64_0p1 - 0x8u;

}  // namespace

// Builds the ring arena's scene graph for venue `arg0`: loads the mat, aprons, floor,
// barricade, four rotated turnbuckle corners, optional cage/extra-piece structures, and
// cage wall overlay through `lift_bases.arena_lists`, computes their world matrices, resets
// ring bounce state, and invokes the crowd, stage set, announce table, and light-flare
// builders when not in the practice/stripped venue (`0x1E`).
void orig_func_8001B548(s32 arg0) {
    const u32 lists = lift_bases.arena_lists;

    s32 area = arg0;
    nm::camera_area() = static_cast<s16>(area);
    nm::arena_area() = static_cast<s16>(area);
    nm::audio_active_mask() = 0u;
    nm::arena_shake_offset() = 0;
    nm::arena_shake_frames() = 0;
    if (static_cast<s32>(static_cast<s16>(arg0)) == nm::consts::Area::kPracticeVenue) {
        area = nm::consts::Area::kPracticeVenueAssetArea;
    }

    const u32 area_word_off = static_cast<u32>(static_cast<s32>(static_cast<s16>(area)) * 4);
    if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) != 0u) {
        const P<void> mat_dl = native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_one_part_group),
            P<s16>(lists + 0x44u), P<u16>(lists + 0x48u), 1);
        const u32 apron_pics = nm::ref<u32>(lists + 0x7D4u + area_word_off);
        nm::arena_one_part_group_list() = static_cast<s32>(mat_dl.a);
        nm::arena_eight_part_group_list() = static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_eight_part_group),
            P<s16>(lists + 0x7C4u), P<u16>(apron_pics), 8).a);
        nm::arena_two_part_group_list() = static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_two_part_group),
            P<s16>(lists + 0x68u), P<u16>(lists + 0x6Cu), 2).a);

        const P<void> cage_dl = native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_stage_set_parts_group),
            P<s16>(kCageWallMesh), P<u16>(kCageWallPic), 1);
        nm::arena_stage_objects_pool() = static_cast<s32>(cage_dl.a);
        native::eng_write_arena_render_modes(cage_dl);
        native::awa_lift_crowd_rows(P<void>(nm::addr::arena_stage_set_parts_group), 0xFF, 0);
    } else {
        const P<void> mat_dl = native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_one_part_group),
            P<s16>(lists + 0x40u), P<u16>(lists + 0x48u), 1);
        const u32 apron_pics = nm::ref<u32>(lists + 0x7D4u + area_word_off);
        nm::arena_one_part_group_list() = static_cast<s32>(mat_dl.a);
        nm::arena_eight_part_group_list() = static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_eight_part_group),
            P<s16>(lists + 0x7B4u), P<u16>(apron_pics), 8).a);
        if (static_cast<s16>(nm::arena_area()) != nm::consts::Area::kPracticeVenue) {
            nm::arena_two_part_group_list() = static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_two_part_group),
                P<s16>(lists + 0x64u), P<u16>(lists + 0x6Cu), 2).a);
        }
        nm::arena_stage_objects_pool() = 0;
    }

    // Bone 0: ring mat.
    const u32 mat_bone_addr = nm::addr::arena_ring_mesh_slots;
    native::misc_set_up_bone(static_cast<s32>(mat_bone_addr), static_cast<s32>(nm::addr::arena_ring_parts), 6, 0, 0, 0);
    native::core_attach_part_mesh_to_bone(P<void>(mat_bone_addr), static_cast<s32>(nm::addr::arena_one_part_group),
        nm::arena_one_part_group_list(), 0);
    native::qcs_add_to_draw_list_once(P<void>(mat_bone_addr));
    const nm::view::BoneView mat_bone(mat_bone_addr);
    nm::view::DrawObjectView(mat_bone.draw_object()).depth_bias() = 0.0f;
    const u32 apron_bone_addr = mat_bone_addr + kBoneStride;
    mat_bone.next() = P<void>(apron_bone_addr);

    // Bone 1: ring aprons.
    native::misc_set_up_bone(static_cast<s32>(apron_bone_addr), static_cast<s32>(nm::addr::arena_ring_parts + kPartStride),
        6, 0, 0, 0);
    native::core_attach_part_mesh_to_bone(P<void>(apron_bone_addr), static_cast<s32>(nm::addr::arena_eight_part_group),
        nm::arena_eight_part_group_list(), 0);
    native::qcs_add_to_draw_list_once(P<void>(apron_bone_addr));
    const nm::view::BoneView apron_bone(apron_bone_addr);
    nm::view::DrawObjectView(apron_bone.draw_object()).depth_bias() = 150.0f;
    u32 cur_bone_addr = apron_bone_addr + kBoneStride;
    apron_bone.next() = P<void>(cur_bone_addr);
    u32 cur_part_addr = nm::addr::arena_ring_parts + 2u * kPartStride;

    // Floor bone and 10 barricade bones (omitted in venue 0x1E).
    if (static_cast<s16>(nm::arena_area()) != nm::consts::Area::kPracticeVenue) {
        native::misc_set_up_bone(static_cast<s32>(cur_bone_addr), static_cast<s32>(cur_part_addr), 0, 0, 0, 0);
        native::core_attach_part_mesh_to_bone(P<void>(cur_bone_addr), static_cast<s32>(nm::addr::arena_two_part_group),
            nm::arena_two_part_group_list(), 0);
        native::qcs_add_to_draw_list_once(P<void>(cur_bone_addr));
        const nm::view::BoneView floor_bone(cur_bone_addr);
        nm::view::DrawObjectView(floor_bone.draw_object()).depth_bias() = 400.0f;
        const u32 next_bone_addr = cur_bone_addr + kBoneStride;
        floor_bone.next() = P<void>(next_bone_addr);
        cur_bone_addr = next_bone_addr;
        cur_part_addr += kPartStride;

        for (u32 i = 0; i < 10u; ++i) {
            native::misc_set_up_bone(static_cast<s32>(cur_bone_addr), static_cast<s32>(cur_part_addr), 0, 0, 0, 0);
            const s32 mesh_id = static_cast<s32>(nm::ref<s16>(lists + 0x70u + i * 2u));
            const u32 next_addr = cur_bone_addr + kBoneStride;
            native::brc_set_up_bone_part(P<void>(cur_bone_addr), P<void>(cur_part_addr), 0, mesh_id, 0, 0,
                static_cast<s32>(next_addr));
            const u32 pic_id = static_cast<u32>(nm::ref<u16>(lists + 0x84u + i * 2u));
            native::misc_set_part_picture(static_cast<s32>(cur_part_addr),
                static_cast<s32>(static_cast<s16>(pic_id + 1u)),
                static_cast<s32>(static_cast<s16>(pic_id)));
            nm::view::DrawObjectView(nm::view::BoneView(cur_bone_addr).draw_object()).depth_bias() = 0.0f;
            cur_part_addr += kPartStride;
            cur_bone_addr = next_addr;
        }
    }

    // Four ring corners (3 parts per corner: post, pads, turnbuckle straps), rotated by 90 deg steps.
    {
        f32 rot_mtx[4][4];
        for (s32 corner = 0; corner < 4; ++corner) {
            const f64 angle_step = nm::ref<f64>(kF64CornerAngleStep);
            const f32 angle = static_cast<f32>(static_cast<f64>(corner) * angle_step);
            native::awa_make_rotation_y_native(rot_mtx, angle);

            for (u32 part_idx = 0; part_idx < 3u; ++part_idx) {
                native::misc_set_up_bone(static_cast<s32>(cur_bone_addr), static_cast<s32>(cur_part_addr), 3, 0, 0, 0);
                const s32 mesh_id =
                    ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) != 0u)
                        ? static_cast<s32>(nm::ref<s16>(lists + 0xA8u + part_idx * 2u))
                        : static_cast<s32>(nm::ref<s16>(lists + 0xA0u + part_idx * 2u));
                const u32 next_addr = cur_bone_addr + kBoneStride;
                native::brc_set_up_bone_part(P<void>(cur_bone_addr), P<void>(cur_part_addr), 0, mesh_id, 0, 0,
                    static_cast<s32>(next_addr));
                const u32 pic_id = static_cast<u32>(nm::ref<u16>(lists + 0xB0u + part_idx * 2u));
                native::misc_set_part_picture(static_cast<s32>(cur_part_addr),
                    static_cast<s32>(static_cast<s16>(pic_id + 1u)),
                    static_cast<s32>(static_cast<s16>(pic_id)));

                const u32 bone_mtx_addr = cur_bone_addr + kBoneMtxOffset;
                f32 bone_mtx[4][4];
                for (u32 r = 0; r < 4u; ++r) {
                    for (u32 c = 0; c < 4u; ++c) {
                        bone_mtx[r][c] = nm::ref<f32>(bone_mtx_addr + (r * 4u + c) * 4u);
                    }
                }
                native::math_mtx_cat_f_native(rot_mtx, bone_mtx, bone_mtx);
                for (u32 r = 0; r < 4u; ++r) {
                    for (u32 c = 0; c < 4u; ++c) {
                        nm::ref<f32>(bone_mtx_addr + (r * 4u + c) * 4u) = bone_mtx[r][c];
                    }
                }

                if (part_idx == 2u &&
                    (static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) != 0u) {
                    const nm::view::BoneView bone(cur_bone_addr);
                    bone.hidden() = static_cast<u8>(
                        static_cast<u8>(bone.hidden()) | nm::consts::WrestlerFlags::Misc::kBoneHidden);
                }

                cur_bone_addr = next_addr;
                cur_part_addr += kPartStride;
            }
        }
    }

    nm::view::BoneView(cur_bone_addr - kBoneStride).next() = P<void>(0u);
    native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::arena_ring_mesh_slots));

    // Optional extra ring piece (enabled when match_flags bit 0x100000 is set).
    const nm::view::BoneView extra_bone(nm::addr::arena_extra_piece_bone);
    native::eng_init_bone(extra_bone.ptr(), 0, 0, 0, 0);
    if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kExtraRingPiece) == 0u) {
        nm::arena_extra_piece_pool() = 0;
        extra_bone.next() = P<void>(0u);
        extra_bone.hidden() = nm::consts::WrestlerFlags::Misc::kBoneHidden;
    } else {
        const P<void> extra_dl = native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_extra_piece_group),
            P<s16>(kExtraPieceMesh), P<u16>(kExtraPiecePic), 1);
        nm::arena_extra_piece_pool() = static_cast<s32>(extra_dl.a);
        native::core_attach_part_mesh_to_bone(extra_bone.ptr(), static_cast<s32>(nm::addr::arena_extra_piece_group),
            static_cast<s32>(extra_dl.a), 0);
        native::qcs_add_to_draw_list_once(extra_bone.ptr());
        nm::view::DrawObjectView(extra_bone.draw_object()).depth_bias() = 0.0f;
        extra_bone.next() = P<void>(0u);
        extra_bone.hidden() = static_cast<u8>(
            static_cast<u8>(extra_bone.hidden()) & static_cast<u8>(~nm::consts::WrestlerFlags::Misc::kBoneHidden));
    }
    native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::arena_extra_piece_bone));

    // Seven cage/stage-set bones and cage wall overlay bone (omitted in venue 0x1E).
    if (static_cast<s16>(nm::arena_area()) != nm::consts::Area::kPracticeVenue) {
        u32 cage_bone_addr = nm::addr::stage_set_bones;
        u32 cage_part_addr = nm::addr::stage_set_parts;
        if (nm::arena_stage_objects_pool() != 0) {
            for (u32 i = 0; i < 7u; ++i) {
                const s32 kind = (i < 3u) ? 5 : 3;
                native::misc_set_up_bone(static_cast<s32>(cage_bone_addr), static_cast<s32>(cage_part_addr),
                    kind, 0, 0, 0);
                const s32 mesh_id = static_cast<s32>(nm::ref<s16>(kCagePartMeshes + i * 2u));
                const u32 next_addr = cage_bone_addr + kBoneStride;
                native::brc_set_up_bone_part(P<void>(cage_bone_addr), P<void>(cage_part_addr), 0, mesh_id, 0, 0,
                    static_cast<s32>(next_addr));
                const u32 pic_id = static_cast<u32>(nm::ref<u16>(kCagePartPics + i * 2u));
                native::misc_set_part_picture(static_cast<s32>(cage_part_addr),
                    static_cast<s32>(static_cast<s16>(pic_id + 1u)),
                    static_cast<s32>(static_cast<s16>(pic_id)));
                nm::view::DrawObjectView(nm::view::BoneView(cage_bone_addr).draw_object()).depth_bias() = 200.0f;
                cage_part_addr += kPartStride;
                cage_bone_addr = next_addr;
            }
            nm::view::BoneView(cage_bone_addr - kBoneStride).next() = P<void>(0u);
        } else {
            for (u32 i = 0; i < 7u; ++i) {
                native::misc_set_up_bone(static_cast<s32>(cage_bone_addr), static_cast<s32>(cage_part_addr),
                    4, 0, 0, 0);
                native::eng_give_bone_draw_object(P<void>(cage_bone_addr), 0);
                native::qcs_add_to_draw_list_once(P<void>(cage_bone_addr));
                const nm::view::BoneView bone(cage_bone_addr);
                bone.hidden() = nm::consts::WrestlerFlags::Misc::kBoneHidden;
                bone.next() = P<void>(0u);
                cage_bone_addr += kBoneStride;
                cage_part_addr += kPartStride;
            }
        }
        native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::stage_set_bones));

        const nm::view::BoneView crowd_bone(nm::addr::arena_crowd_bone);
        native::eng_init_bone(crowd_bone.ptr(), 0, 0, 0, 0);
        const s32 pool_dl = nm::arena_stage_objects_pool();
        if (pool_dl != 0) {
            native::core_attach_part_mesh_to_bone(crowd_bone.ptr(), static_cast<s32>(nm::addr::arena_stage_set_parts_group),
                pool_dl, 0);
            crowd_bone.hidden() = 4u;
            nm::view::DrawObjectView(crowd_bone.draw_object()).depth_bias() = 0.0f;
            native::qcs_add_to_draw_list_once(crowd_bone.ptr());
        } else {
            crowd_bone.next() = P<void>(0u);
            crowd_bone.hidden() = static_cast<u8>(
                static_cast<u8>(crowd_bone.hidden()) | nm::consts::WrestlerFlags::Misc::kBoneHidden);
        }
        native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::arena_crowd_bone));
        nm::ref<s32>(nm::addr::arena_venue_mode) = 0;
    }

    nm::ring_bounce_target() = 0.0f;
    nm::ring_bounce_current() = 0.0f;
    nm::ring_bounce_step() = 0.0f;

    u32 bone_count = nm::consts::Area::kRingBonesPractice;
    if (static_cast<s16>(nm::arena_area()) != nm::consts::Area::kPracticeVenue) {
        native::arena_crowd_build();
        native::stage_set_build();
        native::table_setup();
        if (static_cast<u8>(nm::venue_mode()) != nm::consts::Area::kVenueModeNoFlares) {
            native::gea_build_arena_light_flares();
        }
        bone_count = nm::consts::Area::kRingBonesFull;
    }
    nm::ring_bone_count() = bone_count;
    nm::arena_frame_count() = 0u;
}

// Host-array variant of orig_eliminate_wrestlers operating directly on host winner/loser slot lists.
void orig_eliminate_wrestlers_native(const s32* winners, const s32* losers, s32 how, s32 tally) {
    const s32 slot_count = nm_slot_count();
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);

    if (tally != 0) {
        native::gwm_tally_match_result_native(winners, losers, how);
        if (native::career_match_in_flight()) {
            native::career_on_live_match_result(winners, losers, how);
        } else {
            native::save_store_record_match_slots(winners, losers, how);
        }
    }

    for (u32 idx = 0; idx < 32u; ++idx) {
        const s32 loser_slot = losers[idx];
        if (loser_slot == nm::consts::Slots::kNoSlot) break;
        const s32 elapsed_seconds = nm::match_minutes() * 60 + nm::match_seconds();
        nm::ref<s32>(nm::addr::slot_elimination_seconds + static_cast<u32>(loser_slot * 4)) =
            elapsed_seconds;
    }

    nm::result_entry() = 0;
    nm::result_time_minutes() = static_cast<s16>(nm::match_minutes());
    nm::result_time_seconds() = static_cast<s16>(nm::match_seconds());

    u16 finish_move = 0xFFFFu;
    if ((static_cast<u32>(how) & nm::consts::MatchResultBits::kFinishMoveMask) != 0u) {
        const s32 first_loser = losers[0];
        if (first_loser != nm::consts::Slots::kNoSlot) {
            finish_move = static_cast<u16>(static_cast<s16>(wrestlers[first_loser].move_value()));
        }
    }
    nm::result_finish_move() = finish_move;
    nm::match_winner_slot() = winners[0];
    nm::match_result_bits() = how;
    nm::rw_wide_winner_bits() = 0;

    if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kTeamMask) != 0u) {
        const s32 first_winner = winners[0];
        if (first_winner != nm::consts::Slots::kNoSlot &&
            losers[0] != nm::consts::Slots::kNoSlot) {
            const s32 side_bit =
                ((static_cast<u8>(wrestlers[first_winner].control_flags()) &
                  nm::consts::WrestlerFlags::ControlFlags::kSideSelect) != 0u)
                    ? static_cast<s32>(nm::consts::MatchResultBits::kWinningSideA)
                    : static_cast<s32>(nm::consts::MatchResultBits::kWinningSideB);
            nm::match_result_bits() = side_bit | how;
        }
    }

    for (s32 s = 0; s < slot_count; ++s) {
        const nm::view::WrestlerView w = wrestlers[s];
        w.match_flags() = static_cast<u16>(
            static_cast<u16>(w.match_flags()) &
            static_cast<u16>(~nm::consts::WrestlerFlags::SlotMatchFlags::kWinner));
    }

    // Mark winners (up to 32, stopping at the first -1) and accumulate their stamina.
    s32 winner_stamina_sum = 0;
    s32 winner_count = 0;
    for (u32 idx = 0; idx < 32u; ++idx) {
        const s32 winner_slot = winners[idx];
        if (winner_slot == nm::consts::Slots::kNoSlot) {
            break;
        }
        if (winner_slot < nm::consts::Slots::kFirstWideSlot) {
            nm::match_result_bits() =
                nm::match_result_bits() |
                static_cast<s32>(nm::consts::MatchResultBits::kWinnerSlot0 << (static_cast<u32>(winner_slot) & 31u));
        } else {
            nm::rw_wide_winner_bits() =
                nm::rw_wide_winner_bits() |
                static_cast<s32>(1u << (static_cast<u32>(winner_slot - nm::consts::Slots::kFirstWideSlot) & 31u));
        }
        const nm::view::WrestlerView w = wrestlers[winner_slot];
        w.match_flags() = static_cast<u16>(
            static_cast<u16>(w.match_flags()) | nm::consts::WrestlerFlags::SlotMatchFlags::kWinner);
        winner_stamina_sum += static_cast<s32>(static_cast<s16>(w.stamina()));
        ++winner_count;
    }
    const s32 avg_winner_stamina = (winner_count != 0) ? LIFT_DIV(winner_stamina_sum, winner_count) : 0;

    // Mark losers (up to 32, stopping at the first -1), record Rumble eliminations, and queue replacements.
    s32 loser_stamina_sum = 0;
    s32 loser_count = 0;
    for (u32 idx = 0; idx < 32u; ++idx) {
        const s32 loser_slot = losers[idx];
        if (loser_slot == nm::consts::Slots::kNoSlot) {
            break;
        }
        if (loser_slot < nm::consts::Slots::kFirstWideSlot) {
            nm::match_result_bits() =
                nm::match_result_bits() |
                static_cast<s32>(nm::consts::MatchResultBits::kLoserSlot0 << (static_cast<u32>(loser_slot) & 31u));
        } else {
            const u32 wide_losers_addr = nm::addr::kres6lose;
            nm::ref<s32>(wide_losers_addr) =
                nm::ref<s32>(wide_losers_addr) |
                static_cast<s32>(1u << (static_cast<u32>(loser_slot - nm::consts::Slots::kFirstWideSlot) & 31u));
        }

        const nm::view::WrestlerView lw = wrestlers[loser_slot];
        lw.match_flags() = static_cast<u16>(
            static_cast<u16>(lw.match_flags()) | nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated);
        native::logic_rr_on_eliminated(loser_slot, static_cast<s32>(nm::match_winner_slot()));
        if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) &
             nm::consts::MatchFlags::kRotationWithBit200000) == nm::consts::MatchFlags::kRotationWithBit200000) {
            lw.control_flags() = static_cast<u8>(
                static_cast<u8>(lw.control_flags()) | nm::consts::WrestlerFlags::ControlFlags::kBit08);
        }

        if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kEntrantRotation) != 0u &&
            (static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kRule100000) != 0u &&
            (static_cast<u16>(wrestlers[0].match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kWinner) != 0u) {
            const u32 rumble_idx = static_cast<u32>(static_cast<u8>(lw.rumble_index()));
            const bool in_low_group = rumble_idx < 0x41u;
            const u32 base_addr = in_low_group ? nm::addr::rumble_out_bits_low : nm::addr::rumble_out_bits_high;
            const u32 bit = (in_low_group ? 0x40u : 0x80u) - rumble_idx;
            const u32 word_addr = base_addr + (((bit & 0x20u) == 0u) ? 4u : 0u);
            nm::ref<s32>(word_addr) =
                nm::ref<s32>(word_addr) | static_cast<s32>(1u << (bit & 31u));
        }

        if (native::rumble_next_entrant(loser_slot) != 0) {
            lw.run_in_bits() = static_cast<u8>(
                static_cast<u8>(lw.run_in_bits()) | nm::consts::WrestlerFlags::RunInBits::kReplacementQueued);
        } else {
            lw.control_flags() = static_cast<u8>(
                static_cast<u8>(lw.control_flags()) &
                static_cast<u8>(~nm::consts::WrestlerFlags::ControlFlags::kInPlay));
        }

        loser_stamina_sum += static_cast<s32>(static_cast<s16>(lw.stamina()));
        ++loser_count;
    }

    const s32 avg_loser_stamina = (loser_count != 0) ? LIFT_DIV(loser_stamina_sum, loser_count) : 0;
    const s32 entry_idx = static_cast<s32>(static_cast<s16>(nm::result_entry()));
    nm::ref<s32>(nm::addr::match_result_entry_bits + static_cast<u32>(entry_idx * 0xC)) =
        nm::match_result_bits();
    native::wr_empty_match_end_hook();

    s32 stamina_margin = avg_winner_stamina - avg_loser_stamina;
    if (stamina_margin < 0) {
        stamina_margin = 0;
    }
    nm::match_end_stamina_margin() = LIFT_TRUNC_W_D(
        static_cast<f64>(nm::match_end_margin_f64_100_over_255()) * static_cast<f64>(stamina_margin));

    if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSingles) != 0u) {
        if ((static_cast<u8>(wrestlers[0].run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kBit08) != 0u) {
            nm::match_event_bits() = nm::match_event_bits() | 1;
        }
        if ((static_cast<u8>(wrestlers[1].run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kBit08) != 0u) {
            nm::match_event_bits() = nm::match_event_bits() | 2;
        }
    }

    if ((static_cast<u32>(how) & nm::consts::MatchResultBits::kArchiveRecords) != 0u) {
        nm::kept_rumble_last_entrant() = nm::rumble_next_entrant() - 1;
        nm::kept_elimination_bits_w0() = static_cast<u32>(nm::rumble_out_bits_low());
        nm::kept_elimination_bits_w1() = static_cast<u32>(nm::match_elimination_bits_w1());
        nm::kept_elimination_bits_w2() = static_cast<u32>(nm::rumble_out_bits_high());
        nm::kept_elimination_bits_w3() = static_cast<u32>(nm::match_elimination_bits_w3());
        nm::last_match_minutes() = static_cast<u8>(nm::match_minutes());
        nm::last_match_seconds() = static_cast<s8>(nm::match_seconds());
        nm::match_finish_area() = static_cast<u8>(nm::match_area());

        for (s32 s = 0; s < slot_count; ++s) {
            const nm::view::WrestlerView w = wrestlers[s];
            if (static_cast<u16>(w.superstar()) != nm::consts::Slots::kEmptySuperstar) {
                nm::ref<s8>(nm::addr::match_end_target_slots + static_cast<u32>(s)) =
                    static_cast<s8>(static_cast<s16>(w.stamina()));
                if ((static_cast<u8>(w.look_bits()) & nm::consts::WrestlerFlags::LookBits::kEndEvent) != 0u) {
                    const s32 slot_bits =
                        nm::ref<s32>(nm::addr::rw_slot_end_event_bits + static_cast<u32>(s * 4));
                    nm::match_event_bits() = nm::match_event_bits() | slot_bits;
                }
            }
        }
    }

    nm::result_entry() = static_cast<s16>(static_cast<u16>(static_cast<s16>(nm::result_entry())) + 1u);
    native::rom_note_match_end_reason(nm::match_result_bits());
    game::results_columns_fill();
}

// Resolves wrestler eliminations and match-end results for the -1-terminated `winners` and
// `losers` slot lists with end flags `how`: tallies match stats when `tally != 0`, stamps
// elimination times and finish move metadata, updates standard and wide (slot 4+) winner/loser
// bitmasks and wrestler flags, queues replacement Royal Rumble entrants, computes the scaled
// winner-over-loser stamina margin, archives end-of-match records when `how & 0x400` is set,
// notes the end reason, and populates the results-table columns.
void orig_eliminate_wrestlers(s32 winners, s32 losers, s32 how, s32 tally) {
    // Active match slot count is carried in the global pointer register by the six-man engine.
    const s32 slot_count = nm_slot_count();
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    const u32 winner_list_addr = static_cast<u32>(winners);
    const u32 loser_list_addr = static_cast<u32>(losers);

    if (tally != 0) {
        native::gwm_tally_match_result(P<s32>(winner_list_addr), P<s32>(loser_list_addr), how);
        s32 w_host[33], l_host[33];
        for (u32 k = 0; k < 32u; ++k) {
            w_host[k] = nm::ref<s32>(winner_list_addr + k * 4u);
            if (w_host[k] == nm::consts::Slots::kNoSlot) break;
        }
        w_host[32] = nm::consts::Slots::kNoSlot;
        for (u32 k = 0; k < 32u; ++k) {
            l_host[k] = nm::ref<s32>(loser_list_addr + k * 4u);
            if (l_host[k] == nm::consts::Slots::kNoSlot) break;
        }
        l_host[32] = nm::consts::Slots::kNoSlot;
        if (native::career_match_in_flight()) {
            native::career_on_live_match_result(w_host, l_host, how);
        } else {
            native::save_store_record_match_slots(w_host, l_host, how);
        }
    }

    for (u32 idx = 0; idx < 32u; ++idx) {
        const s32 loser_slot = nm::ref<s32>(loser_list_addr + idx * 4u);
        if (loser_slot == nm::consts::Slots::kNoSlot) break;
        const s32 elapsed_seconds = nm::match_minutes() * 60 + nm::match_seconds();
        nm::ref<s32>(nm::addr::slot_elimination_seconds + static_cast<u32>(loser_slot * 4)) =
            elapsed_seconds;
    }

    nm::result_entry() = 0;
    nm::result_time_minutes() = static_cast<s16>(nm::match_minutes());
    nm::result_time_seconds() = static_cast<s16>(nm::match_seconds());

    u16 finish_move = 0xFFFFu;
    if ((static_cast<u32>(how) & nm::consts::MatchResultBits::kFinishMoveMask) != 0u) {
        const s32 first_loser = nm::ref<s32>(loser_list_addr);
        if (first_loser != nm::consts::Slots::kNoSlot) {
            finish_move = static_cast<u16>(static_cast<s16>(wrestlers[first_loser].move_value()));
        }
    }
    nm::result_finish_move() = finish_move;
    nm::match_winner_slot() = nm::ref<s32>(winner_list_addr);
    nm::match_result_bits() = how;
    nm::rw_wide_winner_bits() = 0;

    if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kTeamMask) != 0u) {
        const s32 first_winner = nm::ref<s32>(winner_list_addr);
        if (first_winner != nm::consts::Slots::kNoSlot &&
            nm::ref<s32>(loser_list_addr) != nm::consts::Slots::kNoSlot) {
            const s32 side_bit =
                ((static_cast<u8>(wrestlers[first_winner].control_flags()) &
                  nm::consts::WrestlerFlags::ControlFlags::kSideSelect) != 0u)
                    ? static_cast<s32>(nm::consts::MatchResultBits::kWinningSideA)
                    : static_cast<s32>(nm::consts::MatchResultBits::kWinningSideB);
            nm::match_result_bits() = side_bit | how;
        }
    }

    for (s32 s = 0; s < slot_count; ++s) {
        const nm::view::WrestlerView w = wrestlers[s];
        w.match_flags() = static_cast<u16>(
            static_cast<u16>(w.match_flags()) &
            static_cast<u16>(~nm::consts::WrestlerFlags::SlotMatchFlags::kWinner));
    }

    // Mark winners (up to 32, stopping at the first -1) and accumulate their stamina.
    s32 winner_stamina_sum = 0;
    s32 winner_count = 0;
    for (u32 idx = 0; idx < 32u; ++idx) {
        const s32 winner_slot = nm::ref<s32>(winner_list_addr + idx * 4u);
        if (winner_slot == nm::consts::Slots::kNoSlot) {
            break;
        }
        if (winner_slot < nm::consts::Slots::kFirstWideSlot) {
            nm::match_result_bits() =
                nm::match_result_bits() |
                static_cast<s32>(nm::consts::MatchResultBits::kWinnerSlot0 << (static_cast<u32>(winner_slot) & 31u));
        } else {
            nm::rw_wide_winner_bits() =
                nm::rw_wide_winner_bits() |
                static_cast<s32>(1u << (static_cast<u32>(winner_slot - nm::consts::Slots::kFirstWideSlot) & 31u));
        }
        const nm::view::WrestlerView w = wrestlers[winner_slot];
        w.match_flags() = static_cast<u16>(
            static_cast<u16>(w.match_flags()) | nm::consts::WrestlerFlags::SlotMatchFlags::kWinner);
        winner_stamina_sum += static_cast<s32>(static_cast<s16>(w.stamina()));
        ++winner_count;
    }
    const s32 avg_winner_stamina = (winner_count != 0) ? LIFT_DIV(winner_stamina_sum, winner_count) : 0;

    // Mark losers (up to 32, stopping at the first -1), record Rumble eliminations, and queue replacements.
    s32 loser_stamina_sum = 0;
    s32 loser_count = 0;
    for (u32 idx = 0; idx < 32u; ++idx) {
        const s32 loser_slot = nm::ref<s32>(loser_list_addr + idx * 4u);
        if (loser_slot == nm::consts::Slots::kNoSlot) {
            break;
        }
        if (loser_slot < nm::consts::Slots::kFirstWideSlot) {
            nm::match_result_bits() =
                nm::match_result_bits() |
                static_cast<s32>(nm::consts::MatchResultBits::kLoserSlot0 << (static_cast<u32>(loser_slot) & 31u));
        } else {
            const u32 wide_losers_addr = nm::addr::kres6lose;
            nm::ref<s32>(wide_losers_addr) =
                nm::ref<s32>(wide_losers_addr) |
                static_cast<s32>(1u << (static_cast<u32>(loser_slot - nm::consts::Slots::kFirstWideSlot) & 31u));
        }

        const nm::view::WrestlerView lw = wrestlers[loser_slot];
        lw.match_flags() = static_cast<u16>(
            static_cast<u16>(lw.match_flags()) | nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated);
        native::logic_rr_on_eliminated(loser_slot, static_cast<s32>(nm::match_winner_slot()));
        if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) &
             nm::consts::MatchFlags::kRotationWithBit200000) == nm::consts::MatchFlags::kRotationWithBit200000) {
            lw.control_flags() = static_cast<u8>(
                static_cast<u8>(lw.control_flags()) | nm::consts::WrestlerFlags::ControlFlags::kBit08);
        }

        if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kEntrantRotation) != 0u &&
            (static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kRule100000) != 0u &&
            (static_cast<u16>(wrestlers[0].match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kWinner) != 0u) {
            const u32 rumble_idx = static_cast<u32>(static_cast<u8>(lw.rumble_index()));
            const bool in_low_group = rumble_idx < 0x41u;
            const u32 base_addr = in_low_group ? nm::addr::rumble_out_bits_low : nm::addr::rumble_out_bits_high;
            const u32 bit = (in_low_group ? 0x40u : 0x80u) - rumble_idx;
            const u32 word_addr = base_addr + (((bit & 0x20u) == 0u) ? 4u : 0u);
            nm::ref<s32>(word_addr) =
                nm::ref<s32>(word_addr) | static_cast<s32>(1u << (bit & 31u));
        }

        if (native::rumble_next_entrant(loser_slot) != 0) {
            lw.run_in_bits() = static_cast<u8>(
                static_cast<u8>(lw.run_in_bits()) | nm::consts::WrestlerFlags::RunInBits::kReplacementQueued);
        } else {
            lw.control_flags() = static_cast<u8>(
                static_cast<u8>(lw.control_flags()) &
                static_cast<u8>(~nm::consts::WrestlerFlags::ControlFlags::kInPlay));
        }

        loser_stamina_sum += static_cast<s32>(static_cast<s16>(lw.stamina()));
        ++loser_count;
    }

    const s32 avg_loser_stamina = (loser_count != 0) ? LIFT_DIV(loser_stamina_sum, loser_count) : 0;
    const s32 entry_idx = static_cast<s32>(static_cast<s16>(nm::result_entry()));
    nm::ref<s32>(nm::addr::match_result_entry_bits + static_cast<u32>(entry_idx * 0xC)) =
        nm::match_result_bits();
    native::wr_empty_match_end_hook();

    s32 stamina_margin = avg_winner_stamina - avg_loser_stamina;
    if (stamina_margin < 0) {
        stamina_margin = 0;
    }
    nm::match_end_stamina_margin() = LIFT_TRUNC_W_D(
        static_cast<f64>(nm::match_end_margin_f64_100_over_255()) * static_cast<f64>(stamina_margin));

    if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSingles) != 0u) {
        if ((static_cast<u8>(wrestlers[0].run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kBit08) != 0u) {
            nm::match_event_bits() = nm::match_event_bits() | 1;
        }
        if ((static_cast<u8>(wrestlers[1].run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kBit08) != 0u) {
            nm::match_event_bits() = nm::match_event_bits() | 2;
        }
    }

    if ((static_cast<u32>(how) & nm::consts::MatchResultBits::kArchiveRecords) != 0u) {
        nm::kept_rumble_last_entrant() = nm::rumble_next_entrant() - 1;
        nm::kept_elimination_bits_w0() = static_cast<u32>(nm::rumble_out_bits_low());
        nm::kept_elimination_bits_w1() = static_cast<u32>(nm::match_elimination_bits_w1());
        nm::kept_elimination_bits_w2() = static_cast<u32>(nm::rumble_out_bits_high());
        nm::kept_elimination_bits_w3() = static_cast<u32>(nm::match_elimination_bits_w3());
        nm::last_match_minutes() = static_cast<u8>(nm::match_minutes());
        nm::last_match_seconds() = static_cast<s8>(nm::match_seconds());
        nm::match_finish_area() = static_cast<u8>(nm::match_area());

        for (s32 s = 0; s < slot_count; ++s) {
            const nm::view::WrestlerView w = wrestlers[s];
            if (static_cast<u16>(w.superstar()) != nm::consts::Slots::kEmptySuperstar) {
                nm::ref<s8>(nm::addr::match_end_target_slots + static_cast<u32>(s)) =
                    static_cast<s8>(static_cast<s16>(w.stamina()));
                if ((static_cast<u8>(w.look_bits()) & nm::consts::WrestlerFlags::LookBits::kEndEvent) != 0u) {
                    const s32 slot_bits =
                        nm::ref<s32>(nm::addr::rw_slot_end_event_bits + static_cast<u32>(s * 4));
                    nm::match_event_bits() = nm::match_event_bits() | slot_bits;
                }
            }
        }
    }

    nm::result_entry() = static_cast<s16>(static_cast<u16>(static_cast<s16>(nm::result_entry())) + 1u);
    native::rom_note_match_end_reason(nm::match_result_bits());
    game::results_columns_fill();
}

// Initializes runtime match memory and arena collision links: resets the match phase counter
// and backstage intact bitmask, links arena collision walls, and when `again == 0` allocates
// the main match heap block (`0x448E0` bytes) and collision-record buffer, seeds the match RNG,
// copies per-slot superstar/costume/controller tables, loads the ten match data files, unpacks
// wrestler movesets, assigns weight classes and run-in/manager control flags, and clears
// elimination/event bitsets. When `again != 0`, switches into the requested area and steps the
// match frame logic once.
void orig_set_up_match_memory(s32 again) {
    // Active match slot count is carried in the global pointer register by the six-man engine.
    const s32 slot_count = nm_slot_count();

    nm::match_phase_counter() = static_cast<u32>(nm::consts::MatchPhase::kPreMatchInit);
    nm::backstage_intact_bits() = nm::consts::MatchWords::kBackstageAllIntact;
    native::table2_reset_intact();
    native::ssd_link_collision_walls();

    if (again == 0) {
        const s32 big_block = static_cast<s32>(
            native::mem_heap_alloc(static_cast<s32>(nm::consts::RecordSize::kMatchBigBlockBytes)).a);
        const s32 rec_count = nm::collision_record_count();
        nm::match_big_block() = big_block;
        const s32 rec_buf = static_cast<s32>(
            native::mem_heap_alloc(rec_count * static_cast<s32>(nm::consts::RecordSize::kCollisionRecord)).a);
        const s32 cur_venue = static_cast<s32>(static_cast<u8>(nm::venue()));
        nm::record_buffer() = rec_buf;
        const s32 cur_match_venue = static_cast<s32>(static_cast<u8>(nm::match_venue()));

        const s32 s0 = nm::match_slot_superstars();
        const s32 s1 = nm::match_slot_superstar_1();
        const s32 s2 = nm::match_slot_superstar_2();
        const s32 s3 = nm::match_slot_superstar_3();
        nm::match_start_venue() = cur_venue;
        nm::match_area() = cur_match_venue;
        nm::match_wanted_area() = cur_match_venue;
        nm::match_previous_area() = cur_match_venue;
        native::math_seed_match_random((s0 + s1 + s2 + s3) & 0x1F);

        const s32 initial_flags = nm::match_flags();
        nm::ref<s16>(nm::addr::match_hud_suppress_flags) = 0;
        nm::match_fade_flags() = 0u;
        nm::match_start_flags() = 0u;
        if ((static_cast<u32>(initial_flags) & nm::consts::MatchFlags::kBit2000000) != 0u) {
            nm::time_limit() = 7;
            s32 slot = 0;
            do {
                nm::ref<s16>(nm::addr::slot_difficulty + static_cast<u32>(slot * 2)) = 3;
                ++slot;
            } while (slot < slot_count);
        }

        const s32 flags_now = nm::match_flags();
        const s32 cleared_flags = flags_now & static_cast<s32>(nm::consts::MatchFlags::kTeamSizesActiveClearMask);
        nm::match_flags() = cleared_flags;
        if ((static_cast<u32>(flags_now) & nm::consts::MatchFlags::kEntrantRotation) != 0u &&
            static_cast<u8>(nm::ref<u8>(nm::addr::team_sizes)) != 0u) {
            nm::match_flags() = cleared_flags | static_cast<s32>(nm::consts::MatchFlags::kTeamSizesActive);
        }

        const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
        s32 i = 0;
        do {
            const s32 superstar = nm::ref<s32>(nm::addr::match_slot_superstars + static_cast<u32>(i * 4));
            nm::ref<s16>(nm::addr::match_memory_slot_superstars + static_cast<u32>(i * 2)) =
                static_cast<s16>(superstar);
            nm::ref<s16>(nm::addr::match_slot_entrants + static_cast<u32>(i * 2)) =
                static_cast<s16>(superstar);

            const s32 costume = nm::ref<s32>(nm::addr::match_slot_costumes + static_cast<u32>(i * 4));
            nm::ref<s16>(nm::addr::match_slot_model_costumes + static_cast<u32>(i * 2)) =
                static_cast<s16>(costume);

            nm::state::zero_wrestler_at(wrestlers[i].addr());
            ++i;
        } while (i < slot_count);

        native::files_read_native(0x1EE, static_cast<s32>(nm::addr::match_move_records));
        native::files_read_native(0x1F0, static_cast<s32>(nm::addr::match_move_id_table));
        native::files_read_native(0x1F2, static_cast<s32>(nm::addr::move_variant_bits));
        native::files_read_native(0x1F3, static_cast<s32>(nm::addr::move_variant_bits_1));
        native::files_read_native(0x1F4, static_cast<s32>(nm::addr::move_variant_bits_2));
        native::files_read_native(0x1F5, static_cast<s32>(nm::addr::move_variant_bits_3));
        native::files_read_native(0x1F6, static_cast<s32>(nm::addr::move_variant_bits_4));
        native::files_read_native(0x1F7, static_cast<s32>(nm::addr::move_variant_bits_5));
        native::files_read_native(0x1EF, nm::record_buffer());
        native::files_read_native(0x1F1, static_cast<s32>(nm::addr::match_setup_file_buffer));
        native::crowd_unpack_match_movesets();

        s32 j = 0;
        do {
            const nm::view::WrestlerView w = wrestlers[j];
            w.control_flags() = 0u;
            w.run_in_bits() = 0u;
            w.match_info() = P<void>(
                nm::addr::unpacked_movesets + static_cast<u32>(j) * nm::consts::RecordSize::kMatchInfo);

            const s32 entrant = static_cast<s32>(nm::ref<s16>(nm::addr::match_slot_entrants + static_cast<u32>(j * 2)));
            if (entrant != -1) {
                const s32 model_costume =
                    static_cast<s32>(nm::ref<s16>(nm::addr::match_slot_model_costumes + static_cast<u32>(j * 2)));
                native::pmc_set_weight_class(w.ptr(), entrant, model_costume);
            }

            s32 cur_flags = nm::match_flags();
            if ((static_cast<u32>(cur_flags) & nm::consts::MatchFlags::kSinglesCageTest) == nm::consts::MatchFlags::kSingles &&
                (static_cast<u32>(cur_flags) & nm::consts::MatchFlags::kBit80000) == 0u &&
                j >= 2) {
                const u32 paired_off = static_cast<u32>(j & 1) * nm::consts::RecordSize::kMatchInfo;
                const nm::view::AbilityProfileView paired_ap(nm::addr::unpacked_movesets + paired_off);
                const bool is_run_in =
                    (static_cast<u32>(cur_flags) & nm::consts::MatchFlags::kBit400000) != 0u ||
                    static_cast<s32>(static_cast<s16>(static_cast<u16>(paired_ap.ai_word_3()))) !=
                        static_cast<s32>(nm::ref<s16>(nm::addr::match_memory_slot_superstars + static_cast<u32>(j * 2))) ||
                    static_cast<s32>(static_cast<u8>(paired_ap.ai_byte_3())) !=
                        nm::ref<s32>(nm::addr::match_slot_costumes + static_cast<u32>(j * 4));
                if (is_run_in) {
                    w.control_flags() = nm::consts::WrestlerFlags::ControlFlags::kRunIn;
                    w.run_in_bits() = nm::consts::WrestlerFlags::RunInBits::kRunIn;
                } else {
                    w.control_flags() = nm::consts::WrestlerFlags::ControlFlags::kManager;
                }
                cur_flags = nm::match_flags();
            }

            if (j == 3 &&
                (static_cast<u32>(cur_flags) & nm::consts::MatchFlags::kTeamHigh) != 0u &&
                (static_cast<u32>(cur_flags) & nm::consts::MatchFlags::kBit80000) == 0u) {
                w.control_flags() = nm::consts::WrestlerFlags::ControlFlags::kRunIn;
                w.run_in_bits() = nm::consts::WrestlerFlags::RunInBits::kRunIn;
            }
            ++j;
        } while (j < slot_count);

        s32 k = 0;
        do {
            nm::ref<s32>(nm::addr::slot_controllers_in_match + static_cast<u32>(k * 4)) =
                nm::ref<s32>(nm::addr::match_slot_controllers + static_cast<u32>(k * 4));
            nm::ref<s32>(nm::addr::slot_falls + static_cast<u32>(k * 4)) = 0;
            nm::ref<s32>(nm::addr::slot_elimination_seconds + static_cast<u32>(k * 4)) = -1;
            nm::ref<s32>(nm::addr::slot_result_entrant + static_cast<u32>(k) * nm::consts::RecordSize::kResultsColumn) = k;
            ++k;
        } while (k < slot_count);

        nm::rumble_out_bits_low() = 0;
        nm::match_elimination_bits_w1() = 0;
        nm::rumble_out_bits_high() = 0;
        nm::match_elimination_bits_w3() = 0;
        nm::match_event_bits() = 0;
    } else {
        const s32 wanted_area = nm::match_wanted_area();
        nm::match_start_flags() = static_cast<u8>(
            static_cast<u8>(nm::match_start_flags()) | nm::consts::MatchWords::kStartAgain);
        nm::match_area() = wanted_area;
        native::hooks_match_step();
    }
}

}  // namespace native
