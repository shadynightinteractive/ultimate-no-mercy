// native_arena_build_ring.inc -- Ring build/rebuild paths for arenas with their own pieces
// (included by native_arena_build.cpp). Diverges from the stock ring builders only where the
// arena supplies its own groups/parts: the barricade's ten bones (own_bone_part), the floor's
// two-part group (own_group), and, when own_ring is active, the mat/apron groups
// (own_group_piece) and each corner's three bones (own_corner_part).

namespace {

constexpr u32 kRingBoneStride = 0xDCu;
constexpr u32 kRingPartStride = 0x34u;
constexpr u32 kRingBoneMtxOffset = 0x1Cu;

// Fixed ROM ring/cage part-ID tables (not relocated through lift_bases.arena_lists).
constexpr u32 kRingExtraPieceMesh = nm::addr::shared_part_palette_unloaded + 0x64u;
constexpr u32 kRingExtraPiecePic = nm::addr::shared_part_palette_unloaded + 0x68u;
constexpr u32 kRingStagePartMeshes = nm::addr::shared_part_palette_unloaded + 0x304u;
constexpr u32 kRingStageWallMesh = nm::addr::shared_part_palette_unloaded + 0x314u;
constexpr u32 kRingStagePartPics = nm::addr::shared_part_palette_unloaded + 0x318u;
constexpr u32 kRingStageWallPic = nm::addr::shared_part_palette_unloaded + 0x328u;

// ROM double constants for unsigned-to-double bias and per-corner Y-rotation step (90 degrees).
constexpr u32 kRingF64U32SignBias = nm::addr::f64_0p1 - 0x10u;
constexpr u32 kRingF64CornerAngleStep = nm::addr::f64_0p1 - 0x8u;

// Pre-multiplies an in-RDRAM 4x4 float matrix by a native 4x4 float matrix (dst = lhs * dst).
inline void ring_premul_rdram_mtx(const f32 lhs[4][4], u32 dst_addr) {
    f32 rhs[4][4], out[4][4];
    for (u32 r = 0; r < 4u; ++r) {
        for (u32 c = 0; c < 4u; ++c) {
            rhs[r][c] = nm::ref<f32>(dst_addr + (r * 4u + c) * 4u);
        }
    }
    native::math_mtx_cat_f_native(lhs, rhs, out);
    for (u32 r = 0; r < 4u; ++r) {
        for (u32 c = 0; c < 4u; ++c) {
            nm::ref<f32>(dst_addr + (r * 4u + c) * 4u) = out[r][c];
        }
    }
}

}  // namespace

// Layout used throughout: a bone is 0xDC bytes (+8 the next bone, +0x14 its draw object, +0x18 its flags with 0x80 =
// hidden, +0x1C its matrix), and a draw object's f32 at +0x24 is its depth bias. A part record is 0x34 bytes.

// Builds the ring of an arena that has pieces of its own (arg0 = the area; area 0x1E has no floor, barricade or stage
// set): loads the mat, apron and floor groups, then chains the bones -- mat, aprons, floor, ten barricade bones, four
// corners of three -- and sets up the extra piece, the stage set and the crowd bone.
void ring_build_own(s32 arg0) {
    const bool own_ring = arcade_arenas_own_ring(nullptr);   // (step 9: the arena has its own ring art)
    const bool classic_shell = arcade_arenas_classic_wwe13_active();   // (Classic WWE '13 mode: keep stock N64 floor & 10 square barricade bones)
    const u32 lists = lift_bases.arena_lists;
    f32 corner_matrix[4][4];

    // Record the area (the arena's and the camera's) and clear the shake state. Area 0x1E takes area 1's apron list.
    s32 apron_area = arg0;
    nm::camera_area() = static_cast<s16>(apron_area);
    nm::arena_area() = static_cast<s16>(apron_area);
    nm::audio_active_mask() = 0u;
    nm::arena_shake_offset() = 0;
    nm::arena_shake_frames() = 0;
    if (static_cast<s32>(static_cast<s16>(arg0)) == 0x1E) {
        apron_area = 1;
    }
    const u32 apron_area_off = static_cast<u32>(static_cast<s32>(static_cast<s16>(apron_area)) * 4);
    // The mat, apron and floor groups. Match flag 0x10000 takes the other mat and apron lists and loads the stage objects too.
    if (nm::match_flags() & 0x10000) {
        const s32 mat_pool = own_ring
            ? own_group_piece(nm::addr::arena_one_part_group, 1, PIECE_RING_MAT)
            : static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_one_part_group),
                P<s16>(lists + 0x44u), P<u16>(lists + 0x48u), 1).a);
        const u32 apron_list = nm::ref<u32>(lists + 0x7D4u + apron_area_off);
        nm::arena_one_part_group_list() = mat_pool;
        nm::arena_eight_part_group_list() = own_ring
            ? own_group_piece(nm::addr::arena_eight_part_group, 8, PIECE_RING_APRON)
            : static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_eight_part_group),
                P<s16>(lists + 0x7C4u), P<u16>(apron_list), 8).a);
        nm::arena_two_part_group_list() = classic_shell
            ? static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_two_part_group),
                P<s16>(lists + 0x68u), P<u16>(lists + 0x6Cu), 2).a)
            : own_group(nm::addr::arena_two_part_group, 2);
        const P<void> stage_objects_pool = native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_stage_set_parts_group),
            P<s16>(kRingStageWallMesh), P<u16>(kRingStageWallPic), 1);
        nm::arena_stage_objects_pool() = static_cast<s32>(stage_objects_pool.a);
        native::eng_write_arena_render_modes(stage_objects_pool);
        native::awa_lift_crowd_rows(P<void>(nm::addr::arena_stage_set_parts_group), 0xFF, 0);
    } else {
        const s32 mat_pool = own_ring
            ? own_group_piece(nm::addr::arena_one_part_group, 1, PIECE_RING_MAT)
            : static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_one_part_group),
                P<s16>(lists + 0x40u), P<u16>(lists + 0x48u), 1).a);
        const u32 apron_list = nm::ref<u32>(lists + 0x7D4u + apron_area_off);
        nm::arena_one_part_group_list() = mat_pool;
        const s32 apron_pool = own_ring
            ? own_group_piece(nm::addr::arena_eight_part_group, 8, PIECE_RING_APRON)
            : static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_eight_part_group),
                P<s16>(lists + 0x7B4u), P<u16>(apron_list), 8).a);
        const s32 built_area = nm::arena_area();
        nm::arena_eight_part_group_list() = apron_pool;
        if (built_area != 0x1E) {
            nm::arena_two_part_group_list() = classic_shell
                ? static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_two_part_group),
                    P<s16>(lists + 0x64u), P<u16>(lists + 0x6Cu), 2).a)
                : own_group(nm::addr::arena_two_part_group, 2);
        }
        nm::arena_stage_objects_pool() = 0;
    }
    // Bone 0 the mat, bone 1 the aprons: each gets its part, its group and its depth bias, and points at the next bone.
    const u32 mat_bone_addr = nm::addr::arena_ring_mesh_slots;
    native::misc_set_up_bone(static_cast<s32>(mat_bone_addr), static_cast<s32>(nm::addr::arena_ring_parts), 6, 0, 0, 0);
    native::core_attach_part_mesh_to_bone(P<void>(mat_bone_addr), static_cast<s32>(nm::addr::arena_one_part_group),
        nm::arena_one_part_group_list(), 0);
    native::qcs_add_to_draw_list_once(P<void>(mat_bone_addr));
    const nm::view::BoneView mat_bone(mat_bone_addr);
    nm::view::DrawObjectView(mat_bone.draw_object()).depth_bias() = 0.0f;
    const P<void> apron_bone(mat_bone_addr + kRingBoneStride);
    mat_bone.next() = apron_bone;
    native::misc_set_up_bone(static_cast<s32>(apron_bone.a), static_cast<s32>(nm::addr::arena_ring_parts + kRingPartStride),
        6, 0, 0, 0);
    native::core_attach_part_mesh_to_bone(apron_bone, static_cast<s32>(nm::addr::arena_eight_part_group),
        nm::arena_eight_part_group_list(), 0);
    native::qcs_add_to_draw_list_once(apron_bone);
    const s32 area = nm::arena_area();
    const nm::view::BoneView apron_bone_view(apron_bone.a);
    nm::view::DrawObjectView(apron_bone_view.draw_object()).depth_bias() = 150.0f;
    const P<void> floor_bone = apron_bone + kRingBoneStride;
    apron_bone_view.next() = floor_bone;
    // Outside area 0x1E: bone 2 the floor, then the ten barricade bones, whose parts are the arena's own.
    P<void> bone = floor_bone;
    u32 part = nm::addr::arena_ring_parts + 2u * kRingPartStride;
    if (area != 0x1E) {
        u32 barricade_idx = 0;
        native::misc_set_up_bone(static_cast<s32>(bone.a), static_cast<s32>(part), 0, 0, 0, 0);
        native::core_attach_part_mesh_to_bone(bone, static_cast<s32>(nm::addr::arena_two_part_group),
            nm::arena_two_part_group_list(), 0);
        native::qcs_add_to_draw_list_once(bone);
        const nm::view::BoneView floor_bone_view(bone.a);
        nm::view::DrawObjectView(floor_bone_view.draw_object()).depth_bias() = 400.0f;
        const P<void> barricade_bone = bone + kRingBoneStride;
        floor_bone_view.next() = barricade_bone;
        bone = barricade_bone;
        part = nm::addr::arena_ring_parts + 3u * kRingPartStride;
        do {
            const u32 bi = barricade_idx;
            barricade_idx += 1;
            native::misc_set_up_bone(static_cast<s32>(bone.a), static_cast<s32>(part), 0, 0, 0, 0);
            const P<void> next_bone = bone + kRingBoneStride;
            if (classic_shell) {
                const s32 mesh_id = static_cast<s32>(nm::ref<s16>(lists + 0x70u + bi * 2u));
                native::brc_set_up_bone_part(bone, P<void>(part), 0, mesh_id, 0, 0, static_cast<s32>(next_bone.a));
                const u32 pic_id = static_cast<u32>(nm::ref<u16>(lists + 0x84u + bi * 2u));
                native::misc_set_part_picture(static_cast<s32>(part),
                    static_cast<s32>(static_cast<s16>(pic_id + 1u)),
                    static_cast<s32>(static_cast<s16>(pic_id)));
            } else {
                own_bone_part(bone.a, part, next_bone.a);   // (its picture: the arena's own, in its pieces)
            }
            part += kRingPartStride;
            nm::view::DrawObjectView(nm::view::BoneView(bone.a).draw_object()).depth_bias() = 0.0f;
            bone = next_bone;
        } while (barricade_idx < 0xAU);
    }
    // The four corners, three bones each, turned to their corner (the corner number times the 90-degree step).
    s32 corner = 0;
    do {
        f64 corner_as_f64 = static_cast<f64>(corner);
        if (corner < 0) {
            corner_as_f64 += nm::ref<f64>(kRingF64U32SignBias);
        }
        const f64 angle_per_corner = nm::ref<f64>(kRingF64CornerAngleStep);
        u32 post_piece = 0;
        P<u8> hidden_flag(bone.a + 0x18u);
        P<u16> post_picture_ids(lists + 0xB0u);
        P<s16> post_part_ids(lists + 0xA0u);
        P<s16> post_part_ids_alt(lists + 0xA8u);
        P<void> following_bone = bone + kRingBoneStride;
        native::awa_make_rotation_y_native(corner_matrix, static_cast<f32>(corner_as_f64 * angle_per_corner));
        do {
            native::misc_set_up_bone(static_cast<s32>(bone.a), static_cast<s32>(part), 3, 0, 0, 0);
            const s32 post_part_id = (nm::match_flags() & 0x10000)
                ? static_cast<s32>(*post_part_ids_alt)
                : static_cast<s32>(*post_part_ids);
            const u32 post_part = part;
            if (own_ring) {
                own_corner_part(bone.a, post_part, following_bone.a, PIECE_RING_POST + post_piece);
            } else {
                native::brc_set_up_bone_part(bone, P<void>(post_part), 0, post_part_id, 0, 0, static_cast<s32>(following_bone.a));
            }
            const u32 picture_id = *post_picture_ids;
            if (!own_ring) {
                native::misc_set_part_picture(static_cast<s32>(part),
                    static_cast<s32>(static_cast<s16>(picture_id + 1u)),
                    static_cast<s32>(static_cast<s16>(picture_id)));
            }
            const u32 bone_matrix = bone.a + kRingBoneMtxOffset;
            ring_premul_rdram_mtx(corner_matrix, bone_matrix);
            post_picture_ids += 2;
            // (Steel Cage match flag hides each corner's third bone)
            if ((static_cast<u32>(nm::match_flags()) & nm::consts::MatchFlags::kSteelCage) != 0u && post_piece == 2u) {
                *hidden_flag = static_cast<u8>(static_cast<u8>(*hidden_flag) | 0x80u);
            }
            post_part_ids += 2;
            post_part_ids_alt += 2;
            post_piece += 1;
            hidden_flag += kRingBoneStride;
            following_bone += kRingBoneStride;
            bone += kRingBoneStride;
            part += kRingPartStride;
        } while (post_piece < 3U);
        corner += 1;
    } while (static_cast<u32>(corner) < 4U);
    // The last corner bone ends the chain. Then the extra piece on its own bone: loaded under match flag 0x100000, else hidden.
    nm::view::BoneView(bone.a - kRingBoneStride).next() = P<void>(0u);
    native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::arena_ring_mesh_slots));
    const nm::view::BoneView extra_bone(nm::addr::arena_extra_piece_bone);
    native::eng_init_bone(extra_bone.ptr(), 0, 0, 0, 0);
    u32 extra_flags;
    if (!(nm::match_flags() & 0x100000)) {
        extra_flags = 0x80u;
        nm::arena_extra_piece_pool() = 0;
        extra_bone.next() = P<void>(0u);
    } else {
        const s32 extra_pool = static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_extra_piece_group),
            P<s16>(kRingExtraPieceMesh), P<u16>(kRingExtraPiecePic), 1).a);
        nm::arena_extra_piece_pool() = extra_pool;
        native::core_attach_part_mesh_to_bone(extra_bone.ptr(), static_cast<s32>(nm::addr::arena_extra_piece_group), extra_pool, 0);
        native::qcs_add_to_draw_list_once(extra_bone.ptr());
        nm::view::DrawObjectView(extra_bone.draw_object()).depth_bias() = 0.0f;
        const u32 extra_hidden = nm::arena_extra_piece_hidden();
        extra_bone.next() = P<void>(0u);
        extra_flags = extra_hidden & 0x7Fu;
    }
    nm::arena_extra_piece_hidden() = static_cast<u8>(extra_flags);
    native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::arena_extra_piece_bone));
    // The stage set's seven bones and the crowd bone (not in area 0x1E): attached when the stage objects were loaded,
    // otherwise left empty and hidden.
    s32 area_now = nm::arena_area();
    if (area_now != 0x1E) {
        u32 stage_bone = nm::addr::stage_set_bones;
        u32 stage_part = nm::addr::stage_set_parts;
        u32 stage_idx = 0;
        if (nm::arena_stage_objects_pool() != 0) {
            P<u16> stage_picture_ids(kRingStagePartPics);
            P<s16> stage_part_ids(kRingStagePartMeshes);
            do {
                const s32 bone_mode = (stage_idx < 3U) ? 5 : 3;
                stage_idx += 1;
                native::misc_set_up_bone(static_cast<s32>(stage_bone), static_cast<s32>(stage_part), bone_mode, 0, 0, 0);
                const s32 part_id = *stage_part_ids;
                stage_part_ids += 2;
                const u32 next_bone = stage_bone + kRingBoneStride;
                native::brc_set_up_bone_part(P<void>(stage_bone), P<void>(stage_part), 0, part_id, 0, 0, static_cast<s32>(next_bone));
                const u32 picture_id = *stage_picture_ids;
                stage_picture_ids += 2;
                native::misc_set_part_picture(static_cast<s32>(stage_part),
                    static_cast<s32>(static_cast<s16>(picture_id + 1u)),
                    static_cast<s32>(static_cast<s16>(picture_id)));
                stage_part += kRingPartStride;
                nm::view::DrawObjectView(nm::view::BoneView(stage_bone).draw_object()).depth_bias() = 200.0f;
                stage_bone = next_bone;
            } while (stage_idx < 7U);
            nm::view::BoneView(stage_bone - kRingBoneStride).next() = P<void>(0u);
        } else {
            do {
                const u32 this_part = stage_part;
                stage_idx += 1;
                stage_part += kRingPartStride;
                native::misc_set_up_bone(static_cast<s32>(stage_bone), static_cast<s32>(this_part), 4, 0, 0, 0);
                native::eng_give_bone_draw_object(P<void>(stage_bone), 0);
                native::qcs_add_to_draw_list_once(P<void>(stage_bone));
                const nm::view::BoneView stage_bone_view(stage_bone);
                stage_bone_view.hidden() = 0x80u;
                stage_bone_view.next() = P<void>(0u);
                stage_bone += kRingBoneStride;
            } while (stage_idx < 7U);
        }
        native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::stage_set_bones));
        const nm::view::BoneView crowd_bone(nm::addr::arena_crowd_bone);
        native::eng_init_bone(crowd_bone.ptr(), 0, 0, 0, 0);
        const s32 stage_pool = nm::arena_stage_objects_pool();
        if (stage_pool != 0) {
            native::core_attach_part_mesh_to_bone(crowd_bone.ptr(), static_cast<s32>(nm::addr::arena_stage_set_parts_group), stage_pool, 0);
            nm::arena_crowd_bone_hidden() = 4u;
            nm::view::DrawObjectView(crowd_bone.draw_object()).depth_bias() = 0.0f;
            native::qcs_add_to_draw_list_once(crowd_bone.ptr());
        } else {
            const u8 crowd_hidden = nm::arena_crowd_bone_hidden();
            crowd_bone.next() = P<void>(0u);
            nm::arena_crowd_bone_hidden() = static_cast<u8>(crowd_hidden | 0x80u);
        }
        native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::arena_crowd_bone));
        nm::ref<s32>(nm::addr::arena_venue_mode) = 0;
        area_now = nm::arena_area();
    }
    // Reset the ring's bounce. Outside area 0x1E the game sets up the rest of the arena; the ring counts 25 bones, else 14.
    nm::ring_bounce_target() = 0.0f;
    nm::ring_bounce_current() = 0.0f;
    nm::ring_bounce_step() = 0.0f;
    s32 bone_count = 0xE;
    if (area_now != 0x1E) {
        native::arena_crowd_build();
        native::stage_set_build();
        native::table_setup();
        bone_count = 0x19;
        if (nm::venue_mode() != 3) {
            if (classic_shell) {
                native::gea_build_arena_light_flares();
            } else {
                nm::arena_light_flares_built() = 0;   // (no No Mercy overhead light flares on own-pieces arenas)
            }
            bone_count = 0x19;
        }
    }
    nm::ref<s32>(nm::addr::ring_bone_count) = bone_count;
    nm::ref<s32>(nm::addr::arena_frame_count) = 0;
}

// Rebuilds that ring for another area (arg0) on the bones already standing: frees and reloads the mat, apron and floor
// groups, attaches every bone's part again, and swaps the extra piece and the stage set in or out by the match flags.
void ring_rebuild_own(u32 arg0) {
    const bool own_ring = arcade_arenas_own_ring(nullptr);   // (step 9: the arena has its own ring art)
    const bool classic_shell = arcade_arenas_classic_wwe13_active();   // (Classic WWE '13 mode: keep stock N64 floor & 10 square barricade bones)
    const u32 lists = lift_bases.arena_lists;

    const u32 ring_bone0 = nm::addr::arena_ring_mesh_slots;
    const u32 ring_bone1 = ring_bone0 + kRingBoneStride;
    const u32 ring_bone2 = ring_bone0 + 2u * kRingBoneStride;
    const u32 ring_bone3 = ring_bone0 + 3u * kRingBoneStride;

    // Reset the two turned bone matrices and let the game free what the old area set up.
    native::misc_wait_for_graphics_thread();
    native::awa_make_rotation_y(P<void>(nm::addr::arena_ring_bone_matrix), 0.0f);
    native::awa_make_rotation_y(P<void>(ring_bone2 + kRingBoneMtxOffset), 0.0f);
    native::gameplay_scene_world_matrices(static_cast<s32>(ring_bone0));
    native::table_again();
    const s32 area = static_cast<s32>(static_cast<s16>(arg0));
    native::stage_set_rebuild(area);
    native::arena_crowd_rebuild(area);
    // The mat: free the old group, load the new one and hang it on bone 0.
    native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_one_part_group), nm::arena_one_part_group_list(), 1);
    const s32 match_flags = nm::match_flags();
    const u16 new_area_slot = static_cast<u16>(arg0);
    const u32 mat_list = (match_flags & 0x10000) ? (lists + 0x44u) : (lists + 0x40u);
    const s32 new_mat_pool = own_ring
        ? own_group_piece(nm::addr::arena_one_part_group, 1, PIECE_RING_MAT)
        : static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_one_part_group),
            P<s16>(mat_list), P<u16>(lists + 0x48u), 1).a);
    nm::arena_one_part_group_list() = new_mat_pool;
    const s32 mat_pool = nm::arena_one_part_group_list();
    native::core_attach_part_mesh_to_bone(P<void>(ring_bone0), static_cast<s32>(nm::addr::arena_one_part_group), mat_pool, 0);
    nm::view::BoneView(ring_bone0).next() = P<void>(ring_bone1);
    // The aprons, on bone 1.
    native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_eight_part_group), nm::arena_eight_part_group_list(), 8);
    const u32 apron_area_off = static_cast<u32>(static_cast<s32>(static_cast<s16>(new_area_slot)) * 4);
    const u32 apron_list = nm::ref<u32>(lists + 0x7D4u + apron_area_off);
    const u32 apron_parts = (nm::match_flags() & 0x10000) ? (lists + 0x7C4u) : (lists + 0x7B4u);
    const s32 new_apron_pool = own_ring
        ? own_group_piece(nm::addr::arena_eight_part_group, 8, PIECE_RING_APRON)
        : static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_eight_part_group),
            P<s16>(apron_parts), P<u16>(apron_list), 8).a);
    nm::arena_eight_part_group_list() = new_apron_pool;
    const s32 apron_pool = nm::arena_eight_part_group_list();
    native::core_attach_part_mesh_to_bone(P<void>(ring_bone1), static_cast<s32>(nm::addr::arena_eight_part_group), apron_pool, 0);
    nm::view::BoneView(ring_bone1).next() = P<void>(ring_bone2);
    // The floor (classic stock two-part group when classic_shell, else the arena's own empty group), on bone 2.
    native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_two_part_group), nm::arena_two_part_group_list(), 2);
    const u32 two_meshes = (nm::match_flags() & 0x10000) ? (lists + 0x68u) : (lists + 0x64u);
    const s32 new_floor_pool = classic_shell
        ? static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_two_part_group),
            P<s16>(two_meshes), P<u16>(lists + 0x6Cu), 2).a)
        : own_group(nm::addr::arena_two_part_group, 2);
    nm::arena_two_part_group_list() = new_floor_pool;
    const s32 floor_pool = nm::arena_two_part_group_list();
    u32 part = nm::addr::arena_ring_parts + 3u * kRingPartStride;
    u32 barricade_idx = 0;
    native::core_attach_part_mesh_to_bone(P<void>(ring_bone2), static_cast<s32>(nm::addr::arena_two_part_group), floor_pool, 0);
    nm::view::BoneView(ring_bone2).next() = P<void>(ring_bone3);
    u32 bone = ring_bone3;
    // The ten barricade bones: detach, attach classic stock square barricade (classic_shell) or empty own part, and show the bone.
    do {
        native::glc_free_part_meshes(P<void>(bone), P<void>(part));
        const u32 next_bone = bone + kRingBoneStride;
        if (classic_shell) {
            const s32 mesh_id = static_cast<s32>(nm::ref<s16>(lists + 0x70u + barricade_idx * 2u));
            native::brc_set_up_bone_part(P<void>(bone), P<void>(part), 0, mesh_id, 0, 0, static_cast<s32>(next_bone));
            const u32 pic_id = static_cast<u32>(nm::ref<u16>(lists + 0x84u + barricade_idx * 2u));
            native::misc_set_part_picture(static_cast<s32>(part),
                static_cast<s32>(static_cast<s16>(pic_id + 1u)),
                static_cast<s32>(static_cast<s16>(pic_id)));
        } else {
            own_bone_part(bone, part, next_bone);   // (its picture: the arena's own, in its pieces)
        }
        barricade_idx += 1;
        part += kRingPartStride;
        nm::ref<u8>(bone + 0x18u) = static_cast<u8>(nm::ref<u8>(bone + 0x18u) & 0x7Fu);
        bone = next_bone;
    } while (barricade_idx < 0xAU);
    // The four corners: attach each bone's part again; match flag bit 16 hides each corner's third bone, else it shows.
    u32 corner = 0;
    do {
        u32 post_piece = 0;
        P<u8> hidden_flag(bone + 0x18u);
        u32 following_bone = bone + kRingBoneStride;
        P<u16> post_picture_ids(lists + 0xB0u);
        P<s16> post_part_ids(lists + 0xA0u);
        P<s16> post_part_ids_alt(lists + 0xA8u);
        do {
            native::glc_free_part_meshes(P<void>(bone), P<void>(part));
            const s32 post_part_id = (nm::match_flags() & 0x10000)
                ? static_cast<s32>(*post_part_ids_alt)
                : static_cast<s32>(*post_part_ids);
            const u32 post_part = part;
            if (own_ring) {
                own_corner_part(bone, post_part, following_bone, PIECE_RING_POST + post_piece);
            } else {
                native::brc_set_up_bone_part(P<void>(bone), P<void>(post_part), 0, post_part_id, 0, 0,
                    static_cast<s32>(following_bone));
            }
            const u32 picture_id = *post_picture_ids;
            if (!own_ring) {
                native::misc_set_part_picture(static_cast<s32>(part),
                    static_cast<s32>(static_cast<s16>(picture_id + 1u)),
                    static_cast<s32>(static_cast<s16>(picture_id)));
            }
            const u8 flags = ((static_cast<u32>(nm::match_flags()) & nm::consts::MatchFlags::kSteelCage) != 0u && post_piece == 2u)
                ? static_cast<u8>(static_cast<u8>(*hidden_flag) | 0x80u)
                : static_cast<u8>(static_cast<u8>(*hidden_flag) & 0x7Fu);
            *hidden_flag = flags;
            post_picture_ids += 2;
            post_part_ids += 2;
            post_part_ids_alt += 2;
            post_piece += 1;
            hidden_flag += kRingBoneStride;
            following_bone += kRingBoneStride;
            bone += kRingBoneStride;
            part += kRingPartStride;
        } while (post_piece < 3U);
        corner += 1;
    } while (corner < 4U);
    // End the chain. The extra piece: free it, and load it again only under match flag 0x100000 (else hide its bone).
    const s32 extra_pool = nm::arena_extra_piece_pool();
    nm::view::BoneView(bone - kRingBoneStride).next() = P<void>(0u);
    if (extra_pool != 0) {
        native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_extra_piece_group), extra_pool, 1);
        nm::arena_extra_piece_pool() = 0;
    }
    const nm::view::BoneView extra_bone(nm::addr::arena_extra_piece_bone);
    if (nm::match_flags() & 0x100000) {
        const s32 new_extra_pool = static_cast<s32>(native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_extra_piece_group),
            P<s16>(kRingExtraPieceMesh), P<u16>(kRingExtraPiecePic), 1).a);
        nm::arena_extra_piece_pool() = new_extra_pool;
        native::core_attach_part_mesh_to_bone(extra_bone.ptr(), static_cast<s32>(nm::addr::arena_extra_piece_group), new_extra_pool, 0);
        native::qcs_add_to_draw_list_once(extra_bone.ptr());
        nm::view::DrawObjectView(extra_bone.draw_object()).depth_bias_i() = 0;
        extra_bone.next() = P<void>(0u);
    } else {
        extra_bone.next() = P<void>(0u);
        nm::arena_extra_piece_hidden() = 0x80u;
    }
    // The stage set: detach and free the old one if there was one...
    if (nm::arena_stage_objects_pool() != 0) {
        u32 old_stage_bone = nm::addr::stage_set_bones;
        u32 old_stage_part = nm::addr::stage_set_parts;
        u32 old_stage_idx = 0;
        do {
            native::glc_free_part_meshes(P<void>(old_stage_bone), P<void>(old_stage_part));
            old_stage_idx += 1;
            old_stage_bone += kRingBoneStride;
            old_stage_part += kRingPartStride;
        } while (old_stage_idx < 7U);
        const s32 stage_pool = nm::arena_stage_objects_pool();
        native::chs_free_model_parts(static_cast<s32>(nm::addr::arena_stage_set_parts_group), stage_pool, 1);
        nm::arena_stage_objects_pool() = 0;
    }
    // ...then, under match flag 0x10000, attach it again and show the crowd bone; otherwise empty and hide all eight bones.
    const nm::view::BoneView crowd_bone(nm::addr::arena_crowd_bone);
    u32 stage_idx = 0;
    if (nm::match_flags() & 0x10000) {
        u32 stage_bone = nm::addr::stage_set_bones;
        u32 stage_part = nm::addr::stage_set_parts;
        P<u16> stage_picture_ids(kRingStagePartPics);
        P<s16> stage_part_ids(kRingStagePartMeshes);
        do {
            const s32 part_id = *stage_part_ids;
            stage_part_ids += 2;
            stage_idx += 1;
            const u32 next_bone = stage_bone + kRingBoneStride;
            native::brc_set_up_bone_part(P<void>(stage_bone), P<void>(stage_part), 0, part_id, 0, 0, static_cast<s32>(next_bone));
            const u32 picture_id = *stage_picture_ids;
            stage_picture_ids += 2;
            native::misc_set_part_picture(static_cast<s32>(stage_part),
                static_cast<s32>(static_cast<s16>(picture_id + 1u)),
                static_cast<s32>(static_cast<s16>(picture_id)));
            native::qcs_add_to_draw_list_once(P<void>(stage_bone));
            stage_part += kRingPartStride;
            nm::view::DrawObjectView(nm::view::BoneView(stage_bone).draw_object()).depth_bias() = 200.0f;
            stage_bone = next_bone;
        } while (stage_idx < 7U);
        nm::view::BoneView(stage_bone - kRingBoneStride).next() = P<void>(0u);
        const P<void> new_stage_pool = native::gcf_load_model_parts(static_cast<s32>(nm::addr::arena_stage_set_parts_group),
            P<s16>(kRingStageWallMesh), P<u16>(kRingStageWallPic), 1);
        nm::arena_stage_objects_pool() = static_cast<s32>(new_stage_pool.a);
        native::eng_write_arena_render_modes(new_stage_pool);
        native::core_attach_part_mesh_to_bone(crowd_bone.ptr(), static_cast<s32>(nm::addr::arena_stage_set_parts_group),
            nm::arena_stage_objects_pool(), 0);
        native::qcs_add_to_draw_list_once(crowd_bone.ptr());
        const u8 crowd_hidden = nm::arena_crowd_bone_hidden();
        crowd_bone.next() = P<void>(0u);
        nm::arena_crowd_bone_hidden() = static_cast<u8>(crowd_hidden & 0x7Fu);
        native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::stage_set_bones));
        native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::arena_crowd_bone));
    } else {
        u32 stage_bone = nm::addr::stage_set_bones;
        do {
            native::eng_give_bone_draw_object(P<void>(stage_bone), 0);
            native::qcs_add_to_draw_list_once(P<void>(stage_bone));
            stage_idx += 1;
            const nm::view::BoneView stage_bone_view(stage_bone);
            stage_bone_view.hidden() = 0x80u;
            stage_bone_view.next() = P<void>(0u);
            stage_bone += kRingBoneStride;
        } while (stage_idx < 7U);
        const u8 crowd_hidden = nm::arena_crowd_bone_hidden();
        crowd_bone.next() = P<void>(0u);
        nm::arena_crowd_bone_hidden() = static_cast<u8>(crowd_hidden | 0x80u);
    }
    // The ring counts 25 bones; the new area becomes the arena's and the camera's.
    nm::ref<s32>(nm::addr::ring_bone_count) = 0x19;
    nm::ref<s32>(nm::addr::arena_frame_count) = 0;
    nm::camera_area() = static_cast<s16>(new_area_slot);
    nm::arena_area() = static_cast<s16>(new_area_slot);
}
