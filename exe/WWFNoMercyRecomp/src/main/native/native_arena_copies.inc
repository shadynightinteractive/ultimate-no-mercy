// native_arena_copies.inc -- Native C++ implementations of arena-relocated game functions
// (included by native_arena_copies.cpp): rope vertices, close-up/backstage scene build/frame/rebuild,
// announce table setup/reset/frame, stage set free, nameplate font, entrance effect sets, and VS screen.

// Layout used throughout: a bone is 0xDC bytes (BoneView: parent, next, draw_object, hidden flag 0x80,
// and transform matrix at +0x1C); a draw object uses DrawObjectView (depth_bias at +0x24, depth_f at +0x28).
// A part record is 0x34 bytes. Relocated arena table addresses read through lift_bases.arena_lists / arena_close / arena_table.
namespace native {

namespace {

// Division checks matching N64 MIPS break-on-zero / INT32_MIN / -1 semantics.
inline void lift_div_check(s32 dividend, s32 divisor) {
    if (divisor == 0 || (divisor == -1 && dividend == INT32_MIN)) do_break(0);
}
#define LIFT_DIV_CHECK(p, q) lift_div_check((s32)(p), (s32)(q))
#define LIFT_DIVU_CHECK(q) lift_div_check(0, (s32)(q))

// Pre-multiplies an in-RDRAM 4x4 float matrix by a native 4x4 float matrix (dst = lhs * dst).
inline void close_premul_rdram_mtx(const f32 lhs[4][4], u32 dst_addr) {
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

// 12-byte VS screen piece descriptor: +0 id (0 terminates; bit 15 = half-alpha plain quad),
// +2 left/centre_x (or anchor value on the terminating entry), +4 top, +6 right/width, +8 bottom/height.
struct VsScreenPieceView {
    u32 a;
    explicit constexpr VsScreenPieceView(u32 addr) : a(addr) {}
    explicit inline VsScreenPieceView(P<void> p) : a(p.a) {}
    template <class T> explicit inline VsScreenPieceView(P<T> p) : a(p.a) {}
    template <class T> explicit inline VsScreenPieceView(Ref<P<T>> r) : a(static_cast<P<T>>(r).a) {}
    static constexpr u32 kStride = 0xCu;
    constexpr VsScreenPieceView next() const { return VsScreenPieceView(a + kStride); }
    Ref<s16> id() const { return nm::ref<s16>(a + 0x0u); }
    Ref<u16> id_u() const { return nm::ref<u16>(a + 0x0u); }
    Ref<s16> left() const { return nm::ref<s16>(a + 0x2u); }
    Ref<s16> top() const { return nm::ref<s16>(a + 0x4u); }
    Ref<u16> right() const { return nm::ref<u16>(a + 0x6u); }
    Ref<u16> bottom() const { return nm::ref<u16>(a + 0x8u); }
};

// Close-up/backstage scene root bone and associated matrix, pool, and part group.
constexpr u32 kCloseSceneRootBone = nm::addr::arena_frame_count + 0x10u;
constexpr u32 kCloseSceneRootMatrix = kCloseSceneRootBone + 0x1Cu;
constexpr u32 kCloseSceneRootPool = kCloseSceneRootBone + 0xDCu;
constexpr u32 kCloseSceneRootParts = kCloseSceneRootBone + 0xE0u;

// Close-up/backstage scene secondary/overlay bone and associated matrix, pool, and part group.
constexpr u32 kCloseSceneOverlayBone = nm::addr::stage_quintet_bones - 0x3F8u;
constexpr u32 kCloseSceneOverlayMatrix = kCloseSceneOverlayBone + 0x1Cu;
constexpr u32 kCloseSceneOverlayPool = kCloseSceneOverlayBone + 0xDCu;
constexpr u32 kCloseSceneOverlayParts = kCloseSceneOverlayBone + 0xE0u;

// Close-up/backstage scene prop parts (61 bones starting at stage_quintet_bones).
constexpr u32 kCloseScenePropParts = nm::addr::stage_quintet_bones + 0x3470u;

// Close-up/backstage scene break piece bone matrix/stride addresses and parts (9 bones).
constexpr u32 kCloseSceneBreakMatrix = nm::addr::backstage_break_piece_bones + 0x1Cu;
constexpr u32 kCloseSceneBreakNextBone = nm::addr::backstage_break_piece_bones + 0xDCu;
constexpr u32 kCloseSceneBreakPiece4Matrix = nm::addr::backstage_break_piece_bones + 4u * 0xDCu + 0x1Cu;
constexpr u32 kCloseSceneBreakParts = nm::addr::backstage_break_piece_bones + 0x7C0u;

// Animated screen (tron 0 and tron 1) bone matrices and part groups.
constexpr u32 kTron0Matrix = nm::addr::tron_anim_node_0 + 0x1Cu;
constexpr u32 kTron0Parts = nm::addr::tron_anim_frames_0 + 0x48u;
constexpr u32 kTron1Matrix = nm::addr::tron_anim_node_1 + 0x1Cu;
constexpr u32 kTron1Parts = nm::addr::tron_anim_frames_1 + 0x40u;

// Close-up scene origin Vec3f base address (x, y, z floats).
constexpr u32 kCloseSceneOrigin = nm::addr::ring_rope_side_bones - 0x18u;

// Announce table first bone transform matrix address.
constexpr u32 kAnnounceTableMatrix = nm::addr::announce_table_bones + 0x1Cu;

// Announce table break timer bytes immediately following break_table_state.
constexpr u32 kBreakTableFrame = nm::addr::break_table_state + 1u;
constexpr u32 kBreakTableSlow = nm::addr::break_table_state + 2u;
constexpr u32 kBreakTableSlowDelay = nm::addr::break_table_state + 3u;

// Backstage scene 0x15 piece 4 fixed coordinates (entry 4 = +0x30 bytes).
constexpr u32 kBackstagePiece4PlaceX = nm::addr::backstage_piece_places + 0x30u;
constexpr u32 kBackstagePiece4PlaceY = nm::addr::backstage_piece_places_y + 0x30u;
constexpr u32 kBackstagePiece4PlaceZ = nm::addr::backstage_piece_places_z + 0x30u;

// ROM f64 unsigned-to-double fixup constants adjacent to f64_2_pow_31_2.
constexpr u32 kF64UnsignedFixBuildTron0 = nm::addr::f64_2_pow_31_2 + 0x10u;
constexpr u32 kF64UnsignedFixBuildTron1 = nm::addr::f64_2_pow_31_2 + 0x18u;
constexpr u32 kF64UnsignedFixScene15Phase1 = nm::addr::f64_2_pow_31_2 + 0x20u;
constexpr u32 kF64UnsignedFixScene15Phase2 = nm::addr::f64_2_pow_31_2 + 0x28u;
constexpr u32 kF64UnsignedFixScene15Phase3 = nm::addr::f64_2_pow_31_2 + 0x30u;
constexpr u32 kF64UnsignedFixScene18Phase1 = nm::addr::f64_2_pow_31_2 + 0x38u;
constexpr u32 kF64UnsignedFixRebuildTron0 = nm::addr::f64_2_pow_31_2 + 0x40u;
constexpr u32 kF64UnsignedFixRebuildTron1 = nm::addr::f64_2_pow_31_2 + 0x48u;

// Entrance effect records base (32 records of 0xF4 bytes; timer field of record 0 is at +0xEC).
constexpr u32 kEntranceEffectRecords = nm::addr::effect_records_timer - 0xECu;

// VS screen two-sides picture scale factor constant (ovl_c rodata).
constexpr u32 kF64VsTwoSidesScale = nm::addr::team_name_separator_text - 0x8u;

}  // namespace

// native::ring_side_rope_points
// Fills the side ropes' vertices (referenced by bone arg0's vertex pointer): seven columns of three rows of four
// vertices, each given its x, a texture s with a random 0 to 7 jitter, the t of its place in the quad, and the
// RGBA colour of rope set arg1.
void ring_side_rope_points(P<void> arg0, s32 arg1) {
    lists_base();

    nm::view::VertexView vertex(nm::view::BoneView(arg0).vertices());
    const s32 colour_set = nm::ref<u8>((s32) (s16) arg1 + lift_bases.arena_lists + 0x2854);
    s32 column = 0;
    const s32 colour_offset = colour_set * 4;
    uint8_t custom_ropes[3][4][3];
    const bool has_custom_ropes = arcade_arenas_rope_colors(custom_ropes);
    const bool per_rope = !has_custom_ropes && arcade_arenas_per_rope_colors();
    s32 column_shifted = 0 << 0x10;
    s32 next_column;
    do {
        const s32 rope_x = ((column_shifted >> 0x10) * 0x4A) - 0xE0;
        s32 row = 0;
        do {
            s32 corner = 0;
            const s32 row_off = per_rope ? (row * 4) : colour_offset;
            P<u8> blue_table(row_off + (lift_bases.arena_lists + 0x2878u));
            P<u8> green_table(row_off + (lift_bases.arena_lists + 0x286Cu));
            P<u8> red_table(row_off + (lift_bases.arena_lists + 0x2860u));
            do {
                vertex.x() = rope_x;
                // s = (x + 0xE0 + random % 8) << 5 (signed C remainder so negative rolls stay negative).
                const s32 roll = native::math_next_random();
                s32 roll_rounded = roll;
                const s32 roll_value = roll_rounded;
                if (roll_value < 0) {
                    roll_rounded = roll_value + 7;
                }
                vertex.s() = (s16) ((rope_x + ((roll_value - ((roll_rounded >> 3) * 8)) + 0xE0)) << 5);
                vertex.t() = (s16) ((s32) (nm::ref<u8>(corner + nm::addr::arena_rope_uv_table) << 0x18) >> 0x13);
                if (has_custom_ropes) {
                    vertex.r() = custom_ropes[row][corner][0];
                    vertex.g() = custom_ropes[row][corner][1];
                    vertex.b() = custom_ropes[row][corner][2];
                } else {
                    vertex.r() = (u8) *red_table;
                    const u32 green = *green_table;
                    const u32 blue = *blue_table;
                    vertex.g() = green;
                    vertex.b() = blue;
                }
                vertex.a_() = 0xFF;
                corner += 1;
                red_table += 1;
                green_table += 1;
                blue_table += 1;
                vertex = vertex[1];
            } while (corner < 4);
            row += 1;
        } while (row < 3);
        next_column = column + 1;
        column = next_column;
        column_shifted = column << 0x10;
    } while ((s32) (s16) next_column < 7);
}

// native::close_scene_build
// Builds close-up scene arg0 at the placement arg2 ({x, y, z, turn}) with scale arg1: the main object, the optional
// second object, the two animated screens, the 61 prop bones, and the 9 break pieces, each driven by the scene's tables.
void close_scene_build(s32 arg0, s32 arg1, P<void> arg2) {
    close_base();
    f32 turn_matrix[4][4];
    f32 scale_matrix[4][4];
    f32 place_matrix[4][4];

    const nm::view::PlacementView place(arg2);
    const nm::view::Vec3fView scene_origin(kCloseSceneOrigin);

    // Keep the place and the scene, clear the break state, and make the place matrix (turn * scale).
    scene_origin.x() = place.x();
    scene_origin.y() = place.y();
    scene_origin.z() = place.z();
    const s32 angle_bits = place.angle_c();
    nm::closeup_scene_index() = arg0;
    nm::ref<s32>(nm::addr::break_frame_count) = 0;
    nm::ref<s16>(nm::addr::break_phase) = 0;
    nm::break_slow() = 0;
    nm::break_slow_countdown() = 0;
    native::awa_make_rotation_y_native(turn_matrix, nm_arg<f32>(angle_bits));
    const f32 scale_f = nm_arg<f32>(arg1);
    native::math_mtx_scale_native(scale_matrix, scale_f, scale_f, scale_f);
    native::math_mtx_cat_f_native(turn_matrix, scale_matrix, place_matrix);
    s32 main_list_a;
    s32 main_scene_x4;
    s32 main_scene;
    // The main object: its group (the list depends on match rule 0x200000), placed and turned, depth bias 1000.
    if (nm::match_rules() & 0x200000) {
        main_scene = nm::closeup_scene_index();
        main_scene_x4 = main_scene * 4;
        main_list_a = nm::ref<s32>(main_scene_x4 + lift_bases.arena_close + 0x22BC);
    } else {
        main_scene = nm::closeup_scene_index();
        main_scene_x4 = main_scene * 4;
        main_list_a = nm::ref<s32>(main_scene_x4 + lift_bases.arena_close + 0x2280);
    }
    const s32 main_list_b = nm::ref<s32>(main_scene_x4 + lift_bases.arena_close + 0x22F8);
    const s32 main_count = nm::ref<s16>((main_scene * 2) + lift_bases.arena_close + 0x2334);
    const s32 main_pool = (s32) native::gcf_load_model_parts((s32) kCloseSceneRootParts, P<s16>(main_list_a), P<u16>(main_list_b), (s32) main_count).a;
    *(P<s32>)kCloseSceneRootPool = main_pool;
    native::eng_init_bone(kCloseSceneRootBone, 0, place.x_i(), place.y_i(), place.z_i());
    close_premul_rdram_mtx(place_matrix, kCloseSceneRootMatrix);
    native::core_attach_part_mesh_to_bone(kCloseSceneRootBone, (s32) kCloseSceneRootParts, *(P<s32>)kCloseSceneRootPool, 0);
    native::qcs_add_to_draw_list_once(kCloseSceneRootBone);
    const nm::view::BoneView root_bone(kCloseSceneRootBone);
    const nm::view::DrawObjectView main_draw(root_bone.draw_object());
    root_bone.next() = 0;
    main_draw.depth_bias() = 1000.0f;
    // The second object, a child of the main one: loaded and placed if the scene has it, else empty and hidden.
    const nm::view::BoneView overlay_bone(kCloseSceneOverlayBone);
    native::eng_init_bone(kCloseSceneOverlayBone, 0, 0, 0, 0);
    const s32 second_scene = nm::closeup_scene_index();
    const s32 second_scene_x4 = second_scene * 4;
    const s32 second_list_a = nm::ref<s32>(second_scene_x4 + lift_bases.arena_close + 0x2354);
    if (second_list_a != 0) {
        const s32 second_pool = (s32) native::gcf_load_model_parts((s32) kCloseSceneOverlayParts, P<s16>(second_list_a), P<u16>(nm::ref<s32>(second_scene_x4 + lift_bases.arena_close + 0x2390)), (s32) nm::ref<s16>((second_scene * 2) + lift_bases.arena_close + 0x23CC)).a;
        const s32 second_scene_x12 = (s32) nm::closeup_scene_index() * 0xC;
        const s32 second_x = nm::ref<s32>(second_scene_x12 + lift_bases.arena_close + 0x23EC);
        const s32 second_y = nm::ref<s32>(second_scene_x12 + lift_bases.arena_close + 0x23F0);
        const s32 second_z = nm::ref<s32>(second_scene_x12 + lift_bases.arena_close + 0x23F4);
        *(P<s32>)kCloseSceneOverlayPool = second_pool;
        native::math_mtx_translate(kCloseSceneOverlayMatrix, second_x, second_y, second_z);
        native::core_attach_part_mesh_to_bone(kCloseSceneOverlayBone, (s32) kCloseSceneOverlayParts, *(P<s32>)kCloseSceneOverlayPool, 0);
    } else {
        native::eng_give_bone_draw_object(kCloseSceneOverlayBone, 0);
        overlay_bone.hidden() = 0x80;
    }
    native::qcs_add_to_draw_list_once(kCloseSceneOverlayBone);
    overlay_bone.parent() = P<void>(kCloseSceneRootBone);
    const nm::view::DrawObjectView second_draw(overlay_bone.draw_object());
    overlay_bone.next() = 0;
    second_draw.depth_bias() = 500.0f;
    // The first animated screen (tron 0): one single-part group per frame of its animation, or empty and hidden when
    // the scene has none.
    const nm::view::BoneView tron0_bone(nm::addr::tron_anim_node_0);
    native::eng_init_bone(nm::addr::tron_anim_node_0, 0, 0, 0, 0);
    const s32 tron0_scene = nm::closeup_scene_index();
    const s32 tron0_frames = nm::ref<u16>((tron0_scene * 2) + lift_bases.arena_close + 0x2738);
    const u32 tron0_scene_bits = (u16) nm::ref<u16>(nm::addr::closeup_scene_index);
    if (tron0_frames == 0) {
        native::eng_give_bone_draw_object(nm::addr::tron_anim_node_0, 0);
        tron0_bone.hidden() = 0x80;
    } else {
        s32 frame_idx = 0;
        s32 scene_shifted = tron0_scene_bits << 0x10;
        s32 scene_now;
        do {
            const s32 scene_x4 = scene_shifted >> 0xE;
            const s32 anim_frame = frame_idx & 0xFFFF;
            const s32 frame_x4 = anim_frame * 4;
            const s32 frame_pool = (s32) native::gcf_load_model_parts((anim_frame * 0x34) + kTron0Parts, P<s16>(nm::ref<s32>((lift_bases.arena_close + 0x26C0u) + scene_x4)), P<u16>(nm::ref<s32>(frame_x4 + nm::ref<s32>((lift_bases.arena_close + 0x26FCu) + scene_x4))), 1).a;
            scene_now = nm::closeup_scene_index();
            frame_idx += 1;
            nm::ref<s32>(nm::addr::tron_anim_frames_0 + frame_x4) = frame_pool;
            scene_shifted = (u16) nm::ref<u16>(nm::addr::closeup_scene_index) << 0x10;
        } while ((u32) (frame_idx & 0xFFFF) < (u16) nm::ref<u16>((lift_bases.arena_close + 0x2738u) + (scene_now * 2)));
        native::math_mtx_translate(kTron0Matrix, place.x_i(), place.y_i(), place.z_i());
        close_premul_rdram_mtx(place_matrix, kTron0Matrix);
        native::core_attach_part_mesh_to_bone(nm::addr::tron_anim_node_0, (s32) kTron0Parts, nm::ref<s32>(nm::addr::tron_anim_frames_0), 0);
    }
    native::qcs_add_to_draw_list_once(nm::addr::tron_anim_node_0);
    // Its depth bias is the scene's (an unsigned word: a negative conversion is corrected by the constant).
    const s32 tron0_depth_scene = nm::closeup_scene_index();
    tron0_bone.next() = 0;
    const s32 tron0_depth_int = nm::ref<s32>((tron0_depth_scene * 4) + lift_bases.arena_close + 0x27EC);
    f64 tron0_depth = (f64) tron0_depth_int;
    if (tron0_depth_int < 0) {
        tron0_depth += *(P<f64>)kF64UnsignedFixBuildTron0;
    }
    nm::view::DrawObjectView(tron0_bone.draw_object()).depth_bias() = (f32) tron0_depth;
    // The second animated screen (tron 1), the same way.
    const nm::view::BoneView tron1_bone(nm::addr::tron_anim_node_1);
    native::eng_init_bone(nm::addr::tron_anim_node_1, 0, 0, 0, 0);
    const s32 tron1_scene = nm::closeup_scene_index();
    const s32 tron1_frames = nm::ref<u16>((tron1_scene * 2) + lift_bases.arena_close + 0x27CC);
    const u32 tron1_scene_bits = (u16) nm::ref<u16>(nm::addr::closeup_scene_index);
    if (tron1_frames == 0) {
        native::eng_give_bone_draw_object(nm::addr::tron_anim_node_1, 0);
        tron1_bone.hidden() = 0x80;
    } else {
        s32 frame_idx = 0;
        s32 scene_shifted = tron1_scene_bits << 0x10;
        s32 scene_now;
        do {
            const s32 scene_x4 = scene_shifted >> 0xE;
            const s32 anim_frame = frame_idx & 0xFFFF;
            const s32 frame_x4 = anim_frame * 4;
            const s32 frame_pool = (s32) native::gcf_load_model_parts((anim_frame * 0x34) + kTron1Parts, P<s16>(nm::ref<s32>((lift_bases.arena_close + 0x2758u) + scene_x4)), P<u16>(nm::ref<s32>(frame_x4 + nm::ref<s32>((lift_bases.arena_close + 0x2790u) + scene_x4))), 1).a;
            scene_now = nm::closeup_scene_index();
            frame_idx += 1;
            nm::ref<s32>(nm::addr::tron_anim_frames_1 + frame_x4) = frame_pool;
            scene_shifted = (u16) nm::ref<u16>(nm::addr::closeup_scene_index) << 0x10;
        } while ((u32) (frame_idx & 0xFFFF) < (u16) nm::ref<u16>((lift_bases.arena_close + 0x27CCu) + (scene_now * 2)));
        native::math_mtx_translate(kTron1Matrix, place.x_i(), place.y_i(), place.z_i());
        close_premul_rdram_mtx(place_matrix, kTron1Matrix);
        native::core_attach_part_mesh_to_bone(nm::addr::tron_anim_node_1, (s32) kTron1Parts, nm::ref<s32>(nm::addr::tron_anim_frames_1), 0);
    }
    native::qcs_add_to_draw_list_once(nm::addr::tron_anim_node_1);
    const s32 tron1_depth_scene = nm::closeup_scene_index();
    tron1_bone.next() = 0;
    const s32 tron1_depth_int = nm::ref<s32>((tron1_depth_scene * 4) + lift_bases.arena_close + 0x27EC);
    const nm::view::DrawObjectView tron1_draw(tron1_bone.draw_object());
    f64 tron1_depth = (f64) tron1_depth_int;
    if (tron1_depth_int < 0) {
        tron1_depth += *(P<f64>)kF64UnsignedFixBuildTron1;
    }
    // The 61 prop bones: the scene's own get their part and picture, the rest stay empty and hidden; the last of the
    // scene's own ends the chain. Venue mode 1 gives all these bones mode 4 instead of 0.
    s32 prop_bone = nm::addr::stage_quintet_bones;
    s32 prop_part = kCloseScenePropParts;
    s32 prop_idx = 0;
    const s32 venue_mode = nm::venue_mode();
    tron1_draw.depth_bias() = (f32) tron1_depth;
    const s32 bone_mode = (venue_mode == 1) * 4;
    const s32 bone_mode_arg = (s32) (s8) bone_mode;
    do {
        const nm::view::BoneView bone(prop_bone);
        native::misc_set_up_bone(prop_bone, prop_part, bone_mode_arg, place.x_i(), place.y_i(), place.z_i());
        const s32 scene_now = nm::closeup_scene_index();
        const u32 prop = prop_idx & 0xFFFF;
        if (prop < (u16) nm::ref<u16>((lift_bases.arena_close + 0x2518u) + (scene_now * 2))) {
            const s32 prop_x2 = prop * 2;
            native::brc_set_up_bone_part(prop_bone, prop_part, 0, (s32) nm::ref<s16>(prop_x2 + nm::ref<s32>((lift_bases.arena_close + 0x24A0u) + (scene_now * 4))), 0, 0, prop_bone + 0xDC);
            const s32 bone_matrix = prop_bone + 0x1C;
            close_premul_rdram_mtx(place_matrix, static_cast<u32>(bone_matrix));
            const s32 picture_id = nm::ref<u16>(prop_x2 + nm::ref<s32>((lift_bases.arena_close + 0x24DCu) + (nm::closeup_scene_index() * 4)));
            native::misc_set_part_picture(prop_part, (s32) (s16) (picture_id + 1), (s32) (s16) picture_id);
        } else {
            native::eng_give_bone_draw_object(prop_bone, 0);
            native::qcs_add_to_draw_list_once(prop_bone);
            bone.hidden() = 0x80;
        }
        const s32 scene_after = nm::closeup_scene_index();
        nm::view::DrawObjectView(bone.draw_object()).depth_bias() = 20.0f;
        if ((prop_idx & 0xFFFF) == (nm::ref<u16>((lift_bases.arena_close + 0x2518u) + (scene_after * 2)) - 1)) {
            bone.next() = 0;
        }
        prop_idx += 1;
        prop_bone += 0xDC;
        prop_part += 0x34;
    } while ((u32) (prop_idx & 0xFFFF) < 0x3DU);
    // The 9 break pieces, turned by the scene's own angle. Scene kinds 0x15 and 0x18 (the scene number + 10) offset each
    // piece by a table and give it its own depth bias.
    s32 piece_bone = nm::addr::backstage_break_piece_bones;
    s32 piece_part = kCloseSceneBreakParts;
    s32 piece_idx = 0;
    const s32 piece_scene = nm::closeup_scene_index();
    s32 piece_matrix = kCloseSceneBreakMatrix;
    s32 next_piece_bone = kCloseSceneBreakNextBone;
    native::awa_make_rotation_y_native(turn_matrix, (f32) nm::ref<s32>((piece_scene * 4) + lift_bases.arena_close + 0x2684));
    native::math_mtx_cat_f_native(turn_matrix, scale_matrix, place_matrix);
    do {
        const nm::view::BoneView bone(piece_bone);
        const s32 scene_now = nm::closeup_scene_index();
        const u32 piece = piece_idx & 0xFFFF;
        const s32 scene_kind = scene_now + 0xA;
        if (piece < (u16) nm::ref<u16>((lift_bases.arena_close + 0x25B0u) + (scene_now * 2))) {
            if (scene_kind == 0x15) {
                const s32 piece_x2 = piece * 2;
                const nm::view::Vec3fView piece_place = nm::view::Vec3fView(nm::addr::backstage_piece_places)[piece];
                native::misc_set_up_bone(piece_bone, piece_part, bone_mode_arg, __builtin_bit_cast(s32, lift_plain((f32) (place.x() + piece_place.x()))), __builtin_bit_cast(s32, lift_plain((f32) (place.y() + piece_place.y()))), __builtin_bit_cast(s32, lift_plain((f32) (place.z() + piece_place.z()))));
                native::brc_set_up_bone_part(piece_bone, piece_part, 0, (s32) nm::ref<s16>(piece_x2 + nm::ref<s32>((lift_bases.arena_close + 0x2538u) + (nm::closeup_scene_index() * 4))), 0, 0, next_piece_bone);
                close_premul_rdram_mtx(place_matrix, static_cast<u32>(piece_matrix));
                const s32 picture_id = nm::ref<u16>(piece_x2 + nm::ref<s32>((lift_bases.arena_close + 0x2574u) + (nm::closeup_scene_index() * 4)));
                native::misc_set_part_picture(piece_part, (s32) (s16) (picture_id + 1), (s32) (s16) picture_id);
                nm::view::DrawObjectView(bone.draw_object()).depth_bias() = 75.0f;
            } else if (scene_kind == 0x18) {
                const nm::view::Vec3fView scene_offset = nm::view::Vec3fView(lift_bases.arena_close + 0x25D0u)[scene_now];
                native::misc_set_up_bone(piece_bone, piece_part, bone_mode_arg, __builtin_bit_cast(s32, lift_plain((f32) (place.x() + scene_offset.x()))), __builtin_bit_cast(s32, lift_plain((f32) (place.y() + scene_offset.y()))), __builtin_bit_cast(s32, lift_plain((f32) (place.z() + scene_offset.z()))));
                const s32 piece_x2 = piece * 2;
                native::brc_set_up_bone_part(piece_bone, piece_part, 0, (s32) nm::ref<s16>(piece_x2 + nm::ref<s32>((lift_bases.arena_close + 0x2538u) + (nm::closeup_scene_index() * 4))), 0, 0, next_piece_bone);
                close_premul_rdram_mtx(place_matrix, static_cast<u32>(piece_matrix));
                const s32 picture_id = nm::ref<u16>(piece_x2 + nm::ref<s32>((lift_bases.arena_close + 0x2574u) + (nm::closeup_scene_index() * 4)));
                native::misc_set_part_picture(piece_part, (s32) (s16) (picture_id + 1), (s32) (s16) picture_id);
                if (((piece == 0) | (piece == 3)) != 0) {
                    nm::view::DrawObjectView(bone.draw_object()).depth_bias() = 60.0f;
                } else {
                    nm::view::DrawObjectView(bone.draw_object()).depth_bias() = 80.0f;
                }
            } else {
                native::misc_set_up_bone(piece_bone, piece_part, bone_mode_arg, place.x_i(), place.y_i(), place.z_i());
                const s32 piece_x2 = (piece_idx & 0xFFFF) * 2;
                native::brc_set_up_bone_part(piece_bone, piece_part, 0, (s32) nm::ref<s16>(piece_x2 + nm::ref<s32>((lift_bases.arena_close + 0x2538u) + (nm::closeup_scene_index() * 4))), 0, 0, next_piece_bone);
                close_premul_rdram_mtx(place_matrix, static_cast<u32>(piece_matrix));
                const s32 picture_id = nm::ref<u16>(piece_x2 + nm::ref<s32>((lift_bases.arena_close + 0x2574u) + (nm::closeup_scene_index() * 4)));
                native::misc_set_part_picture(piece_part, (s32) (s16) (picture_id + 1), (s32) (s16) picture_id);
            }
        } else {
            native::misc_set_up_bone(piece_bone, piece_part, 0, 0, 0, 0);
            native::eng_give_bone_draw_object(piece_bone, 0);
            native::qcs_add_to_draw_list_once(piece_bone);
            bone.hidden() = 0x80;
        }
        if ((piece_idx & 0xFFFF) == (nm::ref<u16>((lift_bases.arena_close + 0x25B0u) + (nm::closeup_scene_index() * 2)) - 1)) {
            bone.next() = 0;
        }
        piece_idx += 1;
        piece_matrix += 0xDC;
        next_piece_bone += 0xDC;
        piece_bone += 0xDC;
        piece_part += 0x34;
    } while ((u32) (piece_idx & 0xFFFF) < 9U);
    // Finish each object the scene has.
    native::gameplay_scene_world_matrices((s32) kCloseSceneRootBone);
    if (nm::ref<s32>((nm::closeup_scene_index() * 4) + lift_bases.arena_close + 0x2354) != 0) {
        native::gameplay_scene_world_matrices((s32) kCloseSceneOverlayBone);
    }
    if (nm::ref<u16>((nm::closeup_scene_index() * 2) + lift_bases.arena_close + 0x2738) != 0) {
        native::gameplay_scene_world_matrices((s32) nm::addr::tron_anim_node_0);
    }
    if (nm::ref<u16>((nm::closeup_scene_index() * 2) + lift_bases.arena_close + 0x27CC) != 0) {
        native::gameplay_scene_world_matrices((s32) nm::addr::tron_anim_node_1);
    }
    native::gameplay_scene_world_matrices((s32) nm::addr::stage_quintet_bones);
    if (nm::ref<u16>((nm::closeup_scene_index() * 2) + lift_bases.arena_close + 0x25B0) != 0) {
        native::gameplay_scene_world_matrices((s32) nm::addr::backstage_break_piece_bones);
    }
}

// native::close_scene_frame
// Advances one frame of the close-up scene: ticks the frame counter (one in three while the slow flag is set), steps
// the two animated screens, and drives the break sequence of scene kinds 0x15 and 0x18 through its phases.
void close_scene_frame(void) {
    close_base();

    const nm::view::Vec3fView scene_origin(kCloseSceneOrigin);

    // The frame counter; while the slow flag is set it waits two frames after each count.
    const s32 slow_countdown = nm::break_slow_countdown();
    s32 new_countdown;
    if (slow_countdown == 0) {
        const s32 slow = nm::ref<u16>(nm::addr::break_slow);
        nm::break_frame_count() = (u32) (nm::break_frame_count() + 1);
        new_countdown = 2;
        if (slow != 0) {
            nm::break_slow_countdown() = new_countdown;
        }
    } else {
        new_countdown = slow_countdown - 1;
        nm::break_slow_countdown() = new_countdown;
    }
    // Each screen shows frame (count / rate) % frames of its animation, changed when the count is a multiple of the rate.
    s32 scene = nm::closeup_scene_index();
    s32 scene_x2 = scene * 2;
    const s32 tron0_frames = nm::ref<u16>(scene_x2 + lift_bases.arena_close + 0x2738);
    if (tron0_frames != 0) {
        const s32 anim_rate = nm::ref<u8>(scene + lift_bases.arena_close + 0x2828);
        const u32 frame = nm::break_frame_count();
        LIFT_DIVU_CHECK(anim_rate);
        if (LIFT_REMU(frame, anim_rate) == 0) {
            LIFT_DIVU_CHECK(tron0_frames);
            native::util_set_word_10(nm::addr::tron_anim_node_0, nm::ref<s32>((LIFT_REMU((u32) LIFT_DIVU(frame, anim_rate), tron0_frames) * 4) + nm::addr::tron_anim_frames_0));
        }
        scene = nm::closeup_scene_index();
        scene_x2 = scene * 2;
    }
    const s32 tron1_frames = nm::ref<u16>(scene_x2 + lift_bases.arena_close + 0x27CC);
    if (tron1_frames != 0) {
        const s32 anim_rate = nm::ref<u8>(scene + lift_bases.arena_close + 0x2828);
        const u32 frame = nm::break_frame_count();
        LIFT_DIVU_CHECK(anim_rate);
        if (LIFT_REMU(frame, anim_rate) == 0) {
            LIFT_DIVU_CHECK(tron1_frames);
            native::util_set_word_10(nm::addr::tron_anim_node_1, nm::ref<s32>((LIFT_REMU((u32) LIFT_DIVU(frame, anim_rate), tron1_frames) * 4) + nm::addr::tron_anim_frames_1));
        }
    }
    const s32 scene_kind = nm::closeup_scene_index() + 0xA;
    // The break sequence, by scene kind (the scene number + 10) and phase. Phase 0 is idle.
    if (scene_kind == 0x18) {
        const s32 phase = nm::break_phase();
        if (phase == 1) {
            // Phase 1, six frames: the six pieces fly apart, three to each side, turning by 8 * frame while they
            // move 4 * frame outwards in x and z and 15 * frame down from their table places.
            u32 piece = 0;
            const f64 unsigned_fix = *(P<f64>)kF64UnsignedFixScene18Phase1;
            s32 piece_matrix = kCloseSceneBreakMatrix;
            do {
                f32 place_z;
                f32 place_y;
                f32 place_x;
                if (piece < 3U) {
                    const u32 frame = nm::break_frame_count();
                    f64 spin = (f64) (s32) (frame * 8);
                    if (frame & 0x10000000) {
                        spin += unsigned_fix;
                    }
                    native::agm_make_rotation_xyz(piece_matrix, 0.0f, (f32) nm::ref<s32>((lift_bases.arena_close + 0x2684u) + (nm::closeup_scene_index() * 4)), -(f32) spin);
                    const u32 frame_now = nm::break_frame_count();
                    const nm::view::Vec3fView scene_offset = nm::view::Vec3fView(lift_bases.arena_close + 0x25D0u)[(s32) nm::closeup_scene_index()];
                    const s32 frame_x4 = frame_now * 4;
                    f64 spread_x = (f64) frame_x4;
                    if (frame_now & 0x20000000) {
                        spread_x += unsigned_fix;
                    }
                    place_x = scene_origin.x() + scene_offset.x() + (f32) spread_x;
                    const s32 frame_x15 = frame_now * 0xF;
                    f64 drop = (f64) frame_x15;
                    if (frame_x15 < 0) {
                        drop += unsigned_fix;
                    }
                    place_y = (scene_origin.y() + scene_offset.y()) - (f32) drop;
                    f64 spread_z = (f64) frame_x4;
                    if (frame_now & 0x20000000) {
                        spread_z += unsigned_fix;
                    }
                    place_z = scene_origin.z() + scene_offset.z() + (f32) spread_z;
                } else {
                    const u32 frame = nm::break_frame_count();
                    f64 spin = (f64) (s32) (frame * 8);
                    if (frame & 0x10000000) {
                        spin += unsigned_fix;
                    }
                    native::agm_make_rotation_xyz(piece_matrix, 0.0f, (f32) nm::ref<s32>((lift_bases.arena_close + 0x2684u) + (nm::closeup_scene_index() * 4)), (f32) spin);
                    const u32 frame_now = nm::break_frame_count();
                    const nm::view::Vec3fView scene_offset = nm::view::Vec3fView(lift_bases.arena_close + 0x25D0u)[(s32) nm::closeup_scene_index()];
                    const s32 frame_x4 = frame_now * 4;
                    f64 spread_x = (f64) frame_x4;
                    if (frame_now & 0x20000000) {
                        spread_x += unsigned_fix;
                    }
                    place_x = (scene_origin.x() + scene_offset.x()) - (f32) spread_x;
                    const s32 frame_x15 = frame_now * 0xF;
                    f64 drop = (f64) frame_x15;
                    if (frame_x15 < 0) {
                        drop += unsigned_fix;
                    }
                    place_y = (scene_origin.y() + scene_offset.y()) - (f32) drop;
                    f64 spread_z = (f64) frame_x4;
                    if (frame_now & 0x20000000) {
                        spread_z += unsigned_fix;
                    }
                    place_z = (scene_origin.z() + scene_offset.z()) - (f32) spread_z;
                }
                native::math_mtx_set_translation(piece_matrix, __builtin_bit_cast(s32, lift_plain(place_x)), __builtin_bit_cast(s32, lift_plain(place_y)), __builtin_bit_cast(s32, lift_plain(place_z)));
                piece += 1;
                piece_matrix += 0xDC;
            } while (piece < 6U);
            if (nm::break_frame_count() == 6) {
                nm::break_frame_count() = 0U;
                nm::break_phase() = 2U;
            }
        } else if (phase == 2) {
            // Phase 2: from frame 32 the pieces' hidden flags flip on every even frame; at frame 60 all are hidden
            // and the sequence is over.
            u32 frame = nm::break_frame_count();
            if ((frame >= 0x1FU) && !(frame & 1)) {
                u32 piece = 0;
                u32 piece_bone = nm::addr::backstage_break_piece_bones;
                do {
                    piece += 1;
                    nm::view::BoneView(piece_bone).hidden() ^= 0x80;
                    piece_bone += 0xDC;
                } while (piece < 6U);
                frame = nm::break_frame_count();
            }
            if (frame == 0x3C) {
                nm::break_phase() = 0U;
                u32 piece = 0;
                u32 piece_bone = nm::addr::backstage_break_piece_bones;
                do {
                    piece += 1;
                    nm::view::BoneView(piece_bone).hidden() |= 0x80;
                    piece_bone += 0xDC;
                } while (piece < 6U);
            }
        }
    } else if (scene_kind == 0x15) {
        const s32 phase = nm::break_phase();
        u32 next_phase;
        if (phase == 1) {
            // Phase 1, three frames: pieces 0 to 3 are hidden; pieces 4 to 8 drop 15 * frame from their table places
            // (never below 0).
            u32 piece = 0;
            const f64 unsigned_fix = *(P<f64>)kF64UnsignedFixScene15Phase1;
            u32 piece_bone = nm::addr::backstage_break_piece_bones;
            P<void> piece_matrix = (P<void>)kCloseSceneBreakMatrix;
            s32 place_offset = 0;
            do {
                const s32 frame_x15 = nm::break_frame_count() * 0xF;
                f64 drop = (f64) frame_x15;
                if (frame_x15 < 0) {
                    drop += unsigned_fix;
                }
                f32 piece_y = nm::ref<f32>(place_offset + nm::addr::backstage_piece_places_y) - (f32) drop;
                if (LIFT_BRANCH((f64) piece_y < 0.0)) {
                    piece_y = 0.0f;
                }
                if (piece < 4U) {
                    nm::view::BoneView(piece_bone).hidden() |= 0x80;
                } else {
                    native::math_mtx_set_translation(piece_matrix, nm::ref<s32>(place_offset + nm::addr::backstage_piece_places), __builtin_bit_cast(s32, lift_plain(piece_y)), nm::ref<s32>(place_offset + nm::addr::backstage_piece_places_z));
                }
                place_offset += 0xC;
                piece += 1;
                piece_bone += 0xDC;
                piece_matrix += 0xDC;
            } while (piece < 9U);
            if (nm::break_frame_count() == 3) {
                nm::break_phase() = 2U;
            }
        } else if (phase == 2) {
            // Phase 2, six frames: piece 4 alone drops 15 * frame from its place.
            const s32 frame_x15 = nm::break_frame_count() * 0xF;
            f64 drop = (f64) frame_x15;
            if (frame_x15 < 0) {
                drop += *(P<f64>)kF64UnsignedFixScene15Phase2;
            }
            native::math_mtx_set_translation(kCloseSceneBreakPiece4Matrix, *(P<s32>)kBackstagePiece4PlaceX, __builtin_bit_cast(s32, lift_plain((*(P<f32>)kBackstagePiece4PlaceY - (f32) drop))), *(P<s32>)kBackstagePiece4PlaceZ);
            next_phase = 3;
            if (nm::break_frame_count() == 6) {
                nm::break_phase() = next_phase;
                nm::break_frame_count() = 0U;
            }
        } else if (phase == 3) {
            // Phase 3, eight frames: every piece is put at its table place (y 0).
            u32 piece = 0;
            const f64 unsigned_fix = *(P<f64>)kF64UnsignedFixScene15Phase3;
            s32 piece_matrix = kCloseSceneBreakMatrix;
            s32 place_offset = 0;
            do {
                // Pieces 5 to 8 also turn: 5 and 7 by the last angle, 6 and 8 by the first, each pair in opposite
                // senses (0x168 - 10 * frame against 10 * frame). The other pieces are only placed.
                bool turns = true;
                f32 turn_first = 0.0f;
                f32 turn_last = 0.0f;
                if (piece == 5) {
                    const s32 angle_int = 0x168 - (nm::break_frame_count() * 0xA);
                    f64 angle = (f64) angle_int;
                    if (angle_int < 0) {
                        angle += unsigned_fix;
                    }
                    turn_last = (f32) angle;
                } else if (piece == 7) {
                    const s32 angle_int = nm::break_frame_count() * 0xA;
                    f64 angle = (f64) angle_int;
                    if (angle_int < 0) {
                        angle += unsigned_fix;
                    }
                    turn_last = (f32) angle;
                } else if ((piece == 6) || (piece == 8)) {
                    s32 angle_int;
                    if (piece == 6) {
                        angle_int = 0x168 - (nm::break_frame_count() * 0xA);
                    } else {
                        angle_int = nm::break_frame_count() * 0xA;
                    }
                    f64 angle = (f64) angle_int;
                    if (angle_int < 0) {
                        angle += unsigned_fix;
                    }
                    turn_first = (f32) angle;
                } else {
                    turns = false;
                }
                if (turns) {
                    native::agm_make_rotation_xyz(piece_matrix, turn_first, 0.0f, turn_last);
                }
                const s32 placed_matrix = piece_matrix;
                const s32 place_x_bits = nm::ref<s32>(place_offset + nm::addr::backstage_piece_places);
                const s32 place_z_bits = nm::ref<s32>(place_offset + nm::addr::backstage_piece_places_z);
                place_offset += 0xC;
                piece += 1;
                piece_matrix += 0xDC;
                native::math_mtx_set_translation(placed_matrix, place_x_bits, 0, place_z_bits);
            } while (piece < 9U);
            next_phase = 4;
            if (nm::break_frame_count() == 8) {
                nm::break_phase() = next_phase;
                nm::break_frame_count() = 0U;
            }
        } else if (phase == 4) {
            // Phase 4: the same blinking out as the other scene's phase 2, for nine pieces.
            u32 frame = nm::break_frame_count();
            if ((frame >= 0x1FU) && !(frame & 1)) {
                u32 piece = 0;
                u32 piece_bone = nm::addr::backstage_break_piece_bones;
                do {
                    piece += 1;
                    nm::view::BoneView(piece_bone).hidden() ^= 0x80;
                    piece_bone += 0xDC;
                } while (piece < 9U);
                frame = nm::break_frame_count();
            }
            if (frame == 0x3C) {
                nm::break_phase() = 0U;
                u32 piece = 0;
                u32 piece_bone = nm::addr::backstage_break_piece_bones;
                do {
                    piece += 1;
                    nm::view::BoneView(piece_bone).hidden() |= 0x80;
                    piece_bone += 0xDC;
                } while (piece < 9U);
            }
        }
    }
    // Finish each object the scene has.
    native::gameplay_scene_world_matrices((s32) kCloseSceneRootBone);
    if (nm::ref<s32>((nm::closeup_scene_index() * 4) + lift_bases.arena_close + 0x2354) != 0) {
        native::gameplay_scene_world_matrices((s32) kCloseSceneOverlayBone);
    }
    if (nm::ref<u16>((nm::closeup_scene_index() * 2) + lift_bases.arena_close + 0x2738) != 0) {
        native::gameplay_scene_world_matrices((s32) nm::addr::tron_anim_node_0);
    }
    if (nm::ref<u16>((nm::closeup_scene_index() * 2) + lift_bases.arena_close + 0x27CC) != 0) {
        native::gameplay_scene_world_matrices((s32) nm::addr::tron_anim_node_1);
    }
    native::gameplay_scene_world_matrices((s32) nm::addr::stage_quintet_bones);
    if (nm::ref<u16>((nm::closeup_scene_index() * 2) + lift_bases.arena_close + 0x25B0) != 0) {
        native::gameplay_scene_world_matrices((s32) nm::addr::backstage_break_piece_bones);
    }
}

// native::close_scene_rebuild
// Changes the close-up scene to arg0 on the existing bones (a no-op when it is already active): frees the previous
// scene's groups and parts, then loads and places the new scene's objects just like close_scene_build.
void close_scene_rebuild(u32 arg0, s32 arg1, P<void> arg2) {
    close_base();
    f32 turn_matrix[4][4];
    f32 scale_matrix[4][4];
    f32 place_matrix[4][4];

    const nm::view::PlacementView place(arg2);
    const s32 old_scene = nm::closeup_scene_index();
    const u16 new_scene_u16 = (u16) arg0;
    const s32 new_scene = (s32) (s16) new_scene_u16;
    if (new_scene != old_scene) {
        // Let the game release the old scene, and make the place matrix (turn * scale).
        native::close_scene_show(0);
        native::misc_wait_for_graphics_thread();
        native::awa_make_rotation_y_native(turn_matrix, nm_arg<f32>(place.angle_c()));
        const f32 scale_f = nm_arg<f32>(arg1);
        native::math_mtx_scale_native(scale_matrix, scale_f, scale_f, scale_f);
        native::math_mtx_cat_f_native(turn_matrix, scale_matrix, place_matrix);
        // The main object: free the old group, then load and place the new scene's.
        native::chs_free_model_parts((s32) kCloseSceneRootParts, *(P<s32>)kCloseSceneRootPool, (s32) nm::ref<s16>((nm::closeup_scene_index() * 2) + lift_bases.arena_close + 0x2334));
        const s32 new_scene_x2 = new_scene * 2;
        const s32 new_scene_x4 = new_scene * 4;
        s32 main_list_a;
        if (nm::match_rules() & 0x200000) {
            main_list_a = nm::ref<s32>(new_scene_x4 + lift_bases.arena_close + 0x22BC);
        } else {
            main_list_a = nm::ref<s32>(new_scene_x4 + lift_bases.arena_close + 0x2280);
        }
        const s32 main_list_b = nm::ref<s32>(new_scene_x4 + lift_bases.arena_close + 0x22F8);
        const s32 main_count = nm::ref<s16>((lift_bases.arena_close + 0x2334u) + new_scene_x2);
        const s32 main_pool = (s32) native::gcf_load_model_parts((s32) kCloseSceneRootParts, P<s16>(main_list_a), P<u16>(main_list_b), (s32) main_count).a;
        *(P<s32>)kCloseSceneRootPool = main_pool;
        native::math_mtx_translate(kCloseSceneRootMatrix, place.x_i(), place.y_i(), place.z_i());
        close_premul_rdram_mtx(place_matrix, kCloseSceneRootMatrix);
        native::core_attach_part_mesh_to_bone(kCloseSceneRootBone, (s32) kCloseSceneRootParts, *(P<s32>)kCloseSceneRootPool, 0);
        const nm::view::BoneView root_bone(kCloseSceneRootBone);
        const nm::view::DrawObjectView main_draw(root_bone.draw_object());
        const s32 old_scene_now = nm::closeup_scene_index();
        root_bone.next() = 0;
        main_draw.depth_bias() = 1000.0f;
        // The second object: free the old scene's if it had one, then load the new scene's or hide the bone.
        if (nm::ref<s32>((old_scene_now * 4) + lift_bases.arena_close + 0x2354) != 0) {
            native::chs_free_model_parts((s32) kCloseSceneOverlayParts, *(P<s32>)kCloseSceneOverlayPool, (s32) nm::ref<s16>((old_scene_now * 2) + lift_bases.arena_close + 0x23CC));
        }
        const nm::view::BoneView overlay_bone(kCloseSceneOverlayBone);
        const s32 second_list_a = nm::ref<s32>((lift_bases.arena_close + 0x2354u) + new_scene_x4);
        if (second_list_a != 0) {
            const s32 new_second_pool = (s32) native::gcf_load_model_parts((s32) kCloseSceneOverlayParts, P<s16>(second_list_a), P<u16>(nm::ref<s32>(new_scene_x4 + lift_bases.arena_close + 0x2390)), (s32) nm::ref<s16>(new_scene_x2 + lift_bases.arena_close + 0x23CC)).a;
            const s32 second_scene_x12 = new_scene * 0xC;
            const s32 second_x = nm::ref<s32>(second_scene_x12 + lift_bases.arena_close + 0x23EC);
            const s32 second_y = nm::ref<s32>(second_scene_x12 + lift_bases.arena_close + 0x23F0);
            const s32 second_z = nm::ref<s32>(second_scene_x12 + lift_bases.arena_close + 0x23F4);
            *(P<s32>)kCloseSceneOverlayPool = new_second_pool;
            native::math_mtx_translate(kCloseSceneOverlayMatrix, second_x, second_y, second_z);
            const s32 second_pool = *(P<s32>)kCloseSceneOverlayPool;
            native::core_attach_part_mesh_to_bone(kCloseSceneOverlayBone, (s32) kCloseSceneOverlayParts, second_pool, 0);
            overlay_bone.parent() = P<void>(kCloseSceneRootBone);
            const nm::view::DrawObjectView second_draw(overlay_bone.draw_object());
            overlay_bone.next() = 0;
            second_draw.depth_bias() = 1000.0f;
        } else {
            overlay_bone.hidden() |= 0x80;
        }
        // The first animated screen (tron 0): free the old scene's frame groups, then load the new scene's or hide the bone.
        const nm::view::BoneView tron0_bone(nm::addr::tron_anim_node_0);
        const s32 old_tron0_frames = nm::ref<u16>((nm::closeup_scene_index() * 2) + lift_bases.arena_close + 0x2738);
        if (old_tron0_frames != 0) {
            u32 frame_idx = 0;
            P<s32> pool_slot = (P<s32>)nm::addr::tron_anim_frames_0;
            s32 group = kTron0Parts;
            s32 scene_now;
            do {
                native::chs_free_model_parts(group, *pool_slot, 1);
                scene_now = nm::closeup_scene_index();
                group += 0x34;
                *pool_slot = 0;
                frame_idx += 1;
                pool_slot += 4;
            } while (frame_idx < (u16) nm::ref<u16>((lift_bases.arena_close + 0x2738u) + (scene_now * 2)));
        }
        const s32 tron0_frames = nm::ref<u16>(new_scene_x2 + lift_bases.arena_close + 0x2738);
        if (tron0_frames != 0) {
            u32 frame_idx = 0;
            P<s32> pool_slot = (P<s32>)nm::addr::tron_anim_frames_0;
            s32 next_group = kTron0Parts;
            do {
                const s32 group = next_group;
                const s32 list_a = nm::ref<s32>((lift_bases.arena_close + 0x26C0u) + new_scene_x4);
                const s32 list_b = nm::ref<s32>((frame_idx * 4) + nm::ref<s32>((lift_bases.arena_close + 0x26FCu) + new_scene_x4));
                next_group += 0x34;
                const s32 frame_pool = (s32) native::gcf_load_model_parts(group, P<s16>(list_a), P<u16>(list_b), 1).a;
                *pool_slot = frame_pool;
                frame_idx += 1;
                pool_slot += 4;
            } while (frame_idx < (u16) nm::ref<u16>((lift_bases.arena_close + 0x2738u) + new_scene_x2));
            native::math_mtx_translate(kTron0Matrix, place.x_i(), place.y_i(), place.z_i());
            close_premul_rdram_mtx(place_matrix, kTron0Matrix);
            native::core_attach_part_mesh_to_bone(nm::addr::tron_anim_node_0, (s32) kTron0Parts, nm::ref<s32>(nm::addr::tron_anim_frames_0), 0);
            const s32 depth_int = nm::ref<s32>(new_scene_x4 + lift_bases.arena_close + 0x27EC);
            f64 depth = (f64) depth_int;
            if (depth_int < 0) {
                depth += *(P<f64>)kF64UnsignedFixRebuildTron0;
            }
            nm::view::DrawObjectView(tron0_bone.draw_object()).depth_bias() = (f32) depth;
            tron0_bone.next() = 0;
        } else {
            tron0_bone.hidden() |= 0x80;
        }
        // The second animated screen (tron 1), the same way.
        const nm::view::BoneView tron1_bone(nm::addr::tron_anim_node_1);
        const s32 old_tron1_frames = nm::ref<u16>((nm::closeup_scene_index() * 2) + lift_bases.arena_close + 0x27CC);
        if (old_tron1_frames != 0) {
            u32 frame_idx = 0;
            P<s32> pool_slot = (P<s32>)nm::addr::tron_anim_frames_1;
            s32 group = kTron1Parts;
            s32 scene_now;
            do {
                native::chs_free_model_parts(group, *pool_slot, 1);
                scene_now = nm::closeup_scene_index();
                group += 0x34;
                *pool_slot = 0;
                frame_idx += 1;
                pool_slot += 4;
            } while (frame_idx < (u16) nm::ref<u16>((lift_bases.arena_close + 0x27CCu) + (scene_now * 2)));
        }
        const s32 tron1_frames = nm::ref<u16>(new_scene_x2 + lift_bases.arena_close + 0x27CC);
        if (tron1_frames != 0) {
            u32 frame_idx = 0;
            P<s32> pool_slot = (P<s32>)nm::addr::tron_anim_frames_1;
            s32 next_group = kTron1Parts;
            do {
                const s32 group = next_group;
                const s32 list_a = nm::ref<s32>((lift_bases.arena_close + 0x2758u) + new_scene_x4);
                const s32 list_b = nm::ref<s32>((frame_idx * 4) + nm::ref<s32>((lift_bases.arena_close + 0x2790u) + new_scene_x4));
                next_group += 0x34;
                const s32 frame_pool = (s32) native::gcf_load_model_parts(group, P<s16>(list_a), P<u16>(list_b), 1).a;
                *pool_slot = frame_pool;
                frame_idx += 1;
                pool_slot += 4;
            } while (frame_idx < (u16) nm::ref<u16>((lift_bases.arena_close + 0x27CCu) + new_scene_x2));
            native::math_mtx_translate(kTron1Matrix, place.x_i(), place.y_i(), place.z_i());
            close_premul_rdram_mtx(place_matrix, kTron1Matrix);
            native::core_attach_part_mesh_to_bone(nm::addr::tron_anim_node_1, (s32) kTron1Parts, nm::ref<s32>(nm::addr::tron_anim_frames_1), 0);
            const s32 depth_int = nm::ref<s32>(new_scene_x4 + lift_bases.arena_close + 0x27EC);
            f64 depth = (f64) depth_int;
            if (depth_int < 0) {
                depth += *(P<f64>)kF64UnsignedFixRebuildTron1;
            }
            nm::view::DrawObjectView(tron1_bone.draw_object()).depth_bias() = (f32) depth;
            tron1_bone.next() = 0;
        } else {
            tron1_bone.hidden() |= 0x80;
        }
        // The props: detach the old scene's, attach and place the new scene's, and end the chain after the last.
        s32 prop_bone = nm::addr::stage_quintet_bones;
        s32 prop_part = kCloseScenePropParts;
        const s32 old_prop_scene = nm::closeup_scene_index();
        const s32 old_props = nm::ref<u16>((old_prop_scene * 2) + lift_bases.arena_close + 0x2518);
        const u8 bone_mode = (u8) ((nm::venue_mode() == 1) * 4);
        u32 old_prop = 0;
        if (old_props != 0) {
            s32 part = kCloseScenePropParts;
            s32 bone = nm::addr::stage_quintet_bones;
            do {
                native::glc_free_part_meshes(bone, part);
                part += 0x34;
                old_prop += 1;
                bone += 0xDC;
            } while (old_prop < (u16) nm::ref<u16>((lift_bases.arena_close + 0x2518u) + (nm::closeup_scene_index() * 2)));
        }
        const s32 props = nm::ref<u16>(new_scene_x2 + lift_bases.arena_close + 0x2518);
        u32 prop = 0;
        if (props != 0) {
            do {
                const s32 prop_x2 = prop * 2;
                const s32 next_bone = prop_bone + 0xDC;
                native::brc_set_up_bone_part(prop_bone, prop_part, 0, (s32) nm::ref<s16>(prop_x2 + nm::ref<s32>((lift_bases.arena_close + 0x24A0u) + new_scene_x4)), 0, 0, next_bone);
                const s32 bone_matrix = prop_bone + 0x1C;
                native::math_mtx_translate(bone_matrix, place.x_i(), place.y_i(), place.z_i());
                close_premul_rdram_mtx(place_matrix, static_cast<u32>(bone_matrix));
                const s32 picture_id = nm::ref<u16>(prop_x2 + nm::ref<s32>((lift_bases.arena_close + 0x24DCu) + new_scene_x4));
                native::misc_set_part_picture(prop_part, (s32) (s16) (picture_id + 1), (s32) (s16) picture_id);
                prop += 1;
                nm::view::BoneView(prop_bone).hidden() = bone_mode;
                prop_part += 0x34;
                prop_bone = next_bone;
            } while (prop < (u16) nm::ref<u16>((lift_bases.arena_close + 0x2518u) + new_scene_x2));
        }
        // The break pieces: detach the old scene's, then attach, place, and turn the new scene's.
        const s32 old_piece_scene = nm::closeup_scene_index();
        nm::view::BoneView(prop_bone - 0xDC).next() = 0;
        s32 piece_bone = nm::addr::backstage_break_piece_bones;
        const s32 old_pieces = nm::ref<u16>((old_piece_scene * 2) + lift_bases.arena_close + 0x25B0);
        s32 piece_part = kCloseSceneBreakParts;
        if (old_pieces != 0) {
            u32 old_piece = 0;
            s32 part = kCloseSceneBreakParts;
            s32 bone = nm::addr::backstage_break_piece_bones;
            do {
                native::glc_free_part_meshes(bone, part);
                part += 0x34;
                old_piece += 1;
                bone += 0xDC;
            } while (old_piece < (u16) nm::ref<u16>((lift_bases.arena_close + 0x25B0u) + (nm::closeup_scene_index() * 2)));
        }
        if (nm::ref<u16>((lift_bases.arena_close + 0x25B0u) + new_scene_x2) != 0) {
            native::awa_make_rotation_y_native(turn_matrix, (f32) nm::ref<s32>(new_scene_x4 + lift_bases.arena_close + 0x2684));
            native::math_mtx_cat_f_native(turn_matrix, scale_matrix, place_matrix);
            u32 piece = 0;
            if (nm::ref<u16>((lift_bases.arena_close + 0x25B0u) + new_scene_x2) != 0) {
                const P<s32> piece_part_ids(new_scene_x4 + (lift_bases.arena_close + 0x2538u));
                const P<s32> piece_picture_ids(new_scene_x4 + (lift_bases.arena_close + 0x2574u));
                const P<u16> piece_count(new_scene_x2 + (lift_bases.arena_close + 0x25B0u));
                const nm::view::Vec3fView scene_offset = nm::view::Vec3fView(lift_bases.arena_close + 0x25D0u)[new_scene];
                const s32 scene_kind = new_scene + 0xA;
                s32 piece_matrix = kCloseSceneBreakMatrix;
                s32 piece_x2 = 0;
                do {
                    const nm::view::BoneView bone(piece_bone);
                    native::brc_set_up_bone_part(piece_bone, piece_part, 0, (s32) nm::ref<s16>(piece_x2 + *piece_part_ids), 0, 0, piece_bone + 0xDC);
                    if (scene_kind == 0x15) {
                        const nm::view::Vec3fView piece_place = nm::view::Vec3fView(nm::addr::backstage_piece_places)[piece];
                        native::math_mtx_translate(piece_matrix, __builtin_bit_cast(s32, lift_plain((f32) (place.x() + piece_place.x()))), __builtin_bit_cast(s32, lift_plain((f32) (place.y() + piece_place.y()))), __builtin_bit_cast(s32, lift_plain((f32) (place.z() + piece_place.z()))));
                        nm::view::DrawObjectView(bone.draw_object()).depth_bias() = 75.0f;
                    } else if (scene_kind == 0x18) {
                        native::math_mtx_translate(piece_matrix, __builtin_bit_cast(s32, lift_plain((f32) (place.x() + scene_offset.x()))), __builtin_bit_cast(s32, lift_plain((f32) (place.y() + scene_offset.y()))), __builtin_bit_cast(s32, lift_plain((f32) (place.z() + scene_offset.z()))));
                        if (((piece == 0) | (piece == 3)) != 0) {
                            nm::view::DrawObjectView(bone.draw_object()).depth_bias() = 60.0f;
                        } else {
                            nm::view::DrawObjectView(bone.draw_object()).depth_bias() = 80.0f;
                        }
                    } else {
                        native::math_mtx_translate(piece_matrix, place.x_i(), place.y_i(), place.z_i());
                    }
                    close_premul_rdram_mtx(place_matrix, static_cast<u32>(piece_matrix));
                    const s32 picture_id = nm::ref<u16>(piece_x2 + *piece_picture_ids);
                    native::misc_set_part_picture(piece_part, (s32) (s16) (picture_id + 1), (s32) (s16) picture_id);
                    piece += 1;
                    piece_matrix += 0xDC;
                    bone.hidden() = bone_mode;
                    piece_bone += 0xDC;
                    piece_part += 0x34;
                    piece_x2 += 2;
                } while (piece < (u16) *piece_count);
            }
            nm::view::BoneView(piece_bone - 0xDC).next() = 0;
        }
        // Finish each object the new scene has, clear the break state, and make the new scene the current one.
        native::gameplay_scene_world_matrices((s32) kCloseSceneRootBone);
        if (nm::ref<s32>(new_scene_x4 + lift_bases.arena_close + 0x2354) != 0) {
            native::gameplay_scene_world_matrices((s32) kCloseSceneOverlayBone);
        }
        if (nm::ref<u16>(new_scene_x2 + lift_bases.arena_close + 0x2738) != 0) {
            native::gameplay_scene_world_matrices((s32) nm::addr::tron_anim_node_0);
        }
        if (nm::ref<u16>(new_scene_x2 + lift_bases.arena_close + 0x27CC) != 0) {
            native::gameplay_scene_world_matrices((s32) nm::addr::tron_anim_node_1);
        }
        native::gameplay_scene_world_matrices((s32) nm::addr::stage_quintet_bones);
        if (nm::ref<u16>(new_scene_x2 + lift_bases.arena_close + 0x25B0) != 0) {
            native::gameplay_scene_world_matrices((s32) nm::addr::backstage_break_piece_bones);
        }
        nm::ref<s32>(nm::addr::break_frame_count) = 0;
        nm::ref<s16>(nm::addr::break_phase) = 0;
        nm::break_slow() = 0;
        nm::break_slow_countdown() = 0;
        nm::closeup_scene_index() = (s16) new_scene_u16;
    }
}

// native::table_again
// Restores the announcers' table (4 bones) and the two trios beside it (3 bones each) for another match. When already
// loaded, hides them if the match suppresses the table or resets them otherwise; when not loaded, attaches their parts.
void table_again(void) {
    table_base();

    const bool hide_table = (nm::match_rules() & 0x100000) || arena_no_table() || (nm::match_flags() & 0x10000);
    const bool hide_steps = (nm::match_rules() & 0x100000) || arena_no_steps() || (nm::match_flags() & 0x10000);

    if ((s32) nm::announce_table_loaded() != 0) {
        if (hide_table) {
            u32 table_idx = 0;
            u32 table_bone = nm::addr::announce_table_bones;
            do {
                table_idx += 1;
                nm::view::BoneView(table_bone).hidden() |= 0x80;
                table_bone += 0xDC;
            } while (table_idx < 4U);
            native::gameplay_scene_world_matrices((s32) nm::addr::announce_table_bones);
            g_table2_scene_hidden = true;
            if (g_table2_bones) {
                for (u32 i = 0; i < 4U; ++i) {
                    nm::view::BoneView(g_table2_bones + i * 0xDCu).hidden() |= 0x80;
                }
                native::gameplay_scene_world_matrices((s32) g_table2_bones);
            }
        } else {
            native::table_back();
        }
        if (hide_steps) {
            s32 hidden_trio = 0;
            s32 trio_bones = nm::addr::stage_trio_bones;
            do {
                native::wh_hide_stage_trio(hidden_trio);
                native::gameplay_scene_world_matrices(trio_bones);
                hidden_trio += 1;
                trio_bones += 0x294;
            } while ((u32) hidden_trio < 2U);
        } else {
            s32 shown_trio = 0;
            do {
                native::wh_show_stage_trio(shown_trio);
                shown_trio += 1;
            } while ((u32) shown_trio < 2U);
        }
    } else {
        // The table's four bones: part, picture, and depth bias (70, the fourth 60); the fourth ends the chain.
        s32 table_bone = nm::addr::announce_table_bones;
        s32 table_part = nm::addr::announce_table_parts;
        u32 table_idx = 0;
        P<u16> table_picture_ids = (P<u16>)(lift_bases.arena_table + 0xF0u);
        P<s16> table_part_ids = (P<s16>)(lift_bases.arena_table + 0xE8u);
        do {
            native::brc_set_up_bone_part(table_bone, table_part, 0, (s32) *table_part_ids, 0, 0, table_bone + 0xDC);
            const u32 picture_id = *table_picture_ids;
            native::misc_set_part_picture(table_part, (s32) (s16) (picture_id + 1), (s32) (s16) picture_id);
            const nm::view::DrawObjectView draw_obj(nm::view::BoneView(table_bone).draw_object());
            draw_obj.depth_bias() = (table_idx == 3) ? 60.0f : 70.0f;
            if (hide_table) {
                nm::view::BoneView(table_bone).hidden() |= 0x80;
            }
            table_picture_ids += 2;
            table_part_ids += 2;
            table_idx += 1;
            table_bone += 0xDC;
            table_part += 0x34;
        } while (table_idx < 4U);
        nm::view::BoneView(table_bone - 0xDC).next() = 0;
        nm::break_table_state() = hide_table ? 3 : 0;
        // Secondary blank announce table (screen-right): mirror the 4 parts and pictures.
        if (ensure_table2_storage()) {
            if (g_table2_has_parts) {
                for (u32 i = 0; i < 4U; ++i) {
                    native::glc_free_part_meshes((s32)(g_table2_bones + i * 0xDCu), (s32)(g_table2_parts + i * 0x34u));
                }
                g_table2_has_parts = false;
            }
            s32 t2_bone = (s32) g_table2_bones;
            s32 t2_part = (s32) g_table2_parts;
            P<u16> t2_pic = (P<u16>)(lift_bases.arena_table + 0xF0u);
            P<s16> t2_pid = (P<s16>)(lift_bases.arena_table + 0xE8u);
            for (u32 i = 0; i < 4U; ++i) {
                const u32 pos_base = lift_bases.arena_table + 0xB8u + i * 0xCu;
                native::math_mtx_translate(P<void>((u32)t2_bone + 0x1Cu), table2_x_bits_from_table1(pos_base), nm::ref<s32>(pos_base + 4u), nm::ref<s32>(pos_base + 8u));
                native::brc_set_up_bone_part(t2_bone, t2_part, 0, (s32) *t2_pid, 0, 0, t2_bone + 0xDC);
                const u32 pic_id = *t2_pic;
                native::misc_set_part_picture(t2_part, (s32)(s16)(pic_id + 1), (s32)(s16)pic_id);
                nm::view::DrawObjectView(nm::view::BoneView(t2_bone).draw_object()).depth_bias() = (i == 3U) ? 60.0f : 70.0f;
                if (hide_table) {
                    nm::view::BoneView(t2_bone).hidden() |= 0x80;
                }
                t2_pic += 2;
                t2_pid += 2;
                t2_bone += 0xDC;
                t2_part += 0x34;
            }
            nm::view::BoneView(t2_bone - 0xDC).next() = 0;
            g_table1_broken = false;
            native::table2_reset_intact();
            g_table2_has_parts = true;
            g_table2_scene_hidden = hide_table;
            native::gameplay_scene_world_matrices((s32) g_table2_bones);
        }
        // The two trios (steel ring steps): each bone gets its part, its picture, and depth bias 20.
        u32 trio = 0;
        native::gameplay_scene_world_matrices((s32) nm::addr::announce_table_bones);
        P<s16> trio_part_ids = (P<s16>)(lift_bases.arena_table + 0x4Cu);
        s32 trio_parts_offset = 0;
        s32 trio_bones = nm::addr::stage_trio_bones;
        s32 trio_offset = 0;
        P<u16> trio_picture_ids = (P<u16>)(lift_bases.arena_table + 0x58u);
        do {
            s32 part = trio_parts_offset + nm::addr::stage_trio_parts;
            u32 trio_bone = 0;
            P<u16> picture_ids = trio_picture_ids;
            P<s16> part_ids = trio_part_ids;
            s32 bone = trio_offset + nm::addr::stage_trio_bones;
            do {
                const s32 part_id = *part_ids;
                part_ids += 2;
                trio_bone += 1;
                const s32 next_bone = bone + 0xDC;
                native::brc_set_up_bone_part(bone, part, 0, (s32) part_id, 0, 0, next_bone);
                const u32 picture_id = *picture_ids;
                picture_ids += 2;
                native::misc_set_part_picture(part, (s32) (s16) (picture_id + 1), (s32) (s16) picture_id);
                part += 0x34;
                nm::view::DrawObjectView(nm::view::BoneView(bone).draw_object()).depth_bias() = 20.0f;
                if (hide_steps) {
                    nm::view::BoneView(bone).hidden() |= 0x80;
                }
                bone = next_bone;
            } while (trio_bone < 3U);
            nm::view::BoneView(bone - 0xDC).next() = 0;
            trio_part_ids += 6;
            native::gameplay_scene_world_matrices(trio_bones);
            trio_parts_offset += 0x9C;
            trio += 1;
            trio_bones += 0x294;
            trio_offset += 0x294;
            trio_picture_ids += 6;
        } while (trio < 2U);
        nm::announce_table_loaded() = 1U;
    }
}

// native::table_setup_game
// Sets up the announcers' table and the two trios (steel ring steps) as a match starts. When the match suppresses
// the table or steps (match rule 0x100000, arena suppression, or match flag 0x10000), those bones are created empty
// and hidden; otherwise each is placed and given its part.
void table_setup_game(void) {
    table_base();

    const bool hide_table = (nm::match_rules() & 0x100000) || arena_no_table() || ((nm::match_flags() & 0x10000) != 0);
    const bool hide_steps = (nm::match_rules() & 0x100000) || arena_no_steps() || ((nm::match_flags() & 0x10000) != 0);

    s32 table_bone = nm::addr::announce_table_bones;
    s32 table_part = nm::addr::announce_table_parts;
    u32 table_idx = 0;
    if (hide_table) {
        // No table: four empty hidden bones, table state 3 (gone).
        do {
            const nm::view::BoneView bone(table_bone);
            const s32 part = table_part;
            table_idx += 1;
            table_part += 0x34;
            native::misc_set_up_bone(table_bone, part, 5, 0, 0, 0);
            native::eng_give_bone_draw_object(table_bone, 0);
            native::qcs_add_to_draw_list_once(table_bone);
            bone.hidden() = 0x80;
            bone.next() = 0;
            table_bone += 0xDC;
        } while (table_idx < 4U);
        nm::break_table_state() = 3;
        g_table2_has_parts = false;
        g_table2_scene_hidden = true;
        if (ensure_table2_storage()) {
            s32 t2_bone = (s32) g_table2_bones;
            s32 t2_part = (s32) g_table2_parts;
            for (u32 i = 0; i < 4U; ++i) {
                const nm::view::BoneView bone(t2_bone);
                native::misc_set_up_bone(t2_bone, t2_part, 5, 0, 0, 0);
                native::eng_give_bone_draw_object(t2_bone, 0);
                native::qcs_add_to_draw_list_once(t2_bone);
                bone.hidden() = 0x80;
                bone.next() = 0;
                t2_bone += 0xDC;
                t2_part += 0x34;
            }
        }
    } else {
        // The table's four bones at their places (12 bytes each in the arena's table), depth bias 70 (the fourth 60).
        P<u16> table_picture_ids = (P<u16>)(lift_bases.arena_table + 0xF0u);
        P<s16> table_part_ids = (P<s16>)(lift_bases.arena_table + 0xE8u);
        s32 place_offset = 0;
        do {
            native::misc_set_up_bone(table_bone, table_part, 5, nm::ref<s32>(place_offset + lift_bases.arena_table + 0xB8), nm::ref<s32>(place_offset + lift_bases.arena_table + 0xBC), nm::ref<s32>(place_offset + lift_bases.arena_table + 0xC0));
            native::brc_set_up_bone_part(table_bone, table_part, 0, (s32) *table_part_ids, 0, 0, table_bone + 0xDC);
            const u32 picture_id = *table_picture_ids;
            native::misc_set_part_picture(table_part, (s32) (s16) (picture_id + 1), (s32) (s16) picture_id);
            const nm::view::DrawObjectView draw_obj(nm::view::BoneView(table_bone).draw_object());
            draw_obj.depth_bias() = (table_idx == 3) ? 60.0f : 70.0f;
            table_picture_ids += 2;
            table_part_ids += 2;
            place_offset += 0xC;
            table_idx += 1;
            table_bone += 0xDC;
            table_part += 0x34;
        } while (table_idx < 4U);
        nm::view::BoneView(table_bone - 0xDC).next() = 0;
        nm::break_table_state() = 0;
        native::gameplay_scene_world_matrices((s32) nm::addr::announce_table_bones);
        // Secondary blank announce table (screen-right), placed symmetrically across the center gap.
        g_table2_scene_hidden = false;
        g_table2_has_parts = false;
        if (ensure_table2_storage()) {
            s32 t2_bone = (s32) g_table2_bones;
            s32 t2_part = (s32) g_table2_parts;
            P<u16> t2_pic = (P<u16>)(lift_bases.arena_table + 0xF0u);
            P<s16> t2_pid = (P<s16>)(lift_bases.arena_table + 0xE8u);
            for (u32 i = 0; i < 4U; ++i) {
                const u32 pos_base = lift_bases.arena_table + 0xB8u + i * 0xCu;
                native::misc_set_up_bone(t2_bone, t2_part, 5, table2_x_bits_from_table1(pos_base), nm::ref<s32>(pos_base + 4u), nm::ref<s32>(pos_base + 8u));
                native::brc_set_up_bone_part(t2_bone, t2_part, 0, (s32) *t2_pid, 0, 0, t2_bone + 0xDC);
                const u32 pic_id = *t2_pic;
                native::misc_set_part_picture(t2_part, (s32)(s16)(pic_id + 1), (s32)(s16)pic_id);
                nm::view::DrawObjectView(nm::view::BoneView(t2_bone).draw_object()).depth_bias() = (i == 3U) ? 60.0f : 70.0f;
                t2_pic += 2;
                t2_pid += 2;
                t2_bone += 0xDC;
                t2_part += 0x34;
            }
            nm::view::BoneView(t2_bone - 0xDC).next() = 0;
            g_table1_broken = false;
            native::table2_reset_intact();
            g_table2_has_parts = true;
            native::gameplay_scene_world_matrices((s32) g_table2_bones);
        }
    }

    if (hide_steps) {
        u32 hidden_trio = 0;
        s32 hidden_parts_offset = 0;
        s32 hidden_trio_offset = 0;
        do {
            s32 bone = hidden_trio_offset + nm::addr::stage_trio_bones;
            s32 next_part = hidden_parts_offset + nm::addr::stage_trio_parts;
            u32 trio_bone = 0;
            do {
                const nm::view::BoneView bone_view(bone);
                const s32 part = next_part;
                trio_bone += 1;
                next_part += 0x34;
                native::misc_set_up_bone(bone, part, 0, 0, 0, 0);
                native::eng_give_bone_draw_object(bone, 0);
                native::qcs_add_to_draw_list_once(bone);
                bone_view.hidden() = 0x80;
                bone_view.next() = 0;
                bone += 0xDC;
            } while (trio_bone < 3U);
            hidden_parts_offset += 0x9C;
            hidden_trio += 1;
            hidden_trio_offset += 0x294;
        } while (hidden_trio < 2U);
    } else {
        // The two trios (steel ring steps), depth bias -10.
        u32 trio = 0;
        P<s16> trio_part_ids = (P<s16>)(lift_bases.arena_table + 0x4Cu);
        s32 trio_parts_offset = 0;
        s32 trio_bones = nm::addr::stage_trio_bones;
        s32 trio_offset = 0;
        P<u16> trio_picture_ids = (P<u16>)(lift_bases.arena_table + 0x58u);
        do {
            s32 trio_part = trio_parts_offset + nm::addr::stage_trio_parts;
            u32 trio_bone = 0;
            P<u16> picture_ids = trio_picture_ids;
            P<s16> part_ids = trio_part_ids;
            s32 bone = trio_offset + nm::addr::stage_trio_bones;
            do {
                trio_bone += 1;
                native::misc_set_up_bone(bone, trio_part, 0, 0, 0, 0);
                const s32 part_id = *part_ids;
                part_ids += 2;
                const s32 next_bone = bone + 0xDC;
                native::brc_set_up_bone_part(bone, trio_part, 0, (s32) part_id, 0, 0, next_bone);
                const u32 picture_id = *picture_ids;
                picture_ids += 2;
                native::misc_set_part_picture(trio_part, (s32) (s16) (picture_id + 1), (s32) (s16) picture_id);
                trio_part += 0x34;
                nm::view::DrawObjectView(nm::view::BoneView(bone).draw_object()).depth_bias() = -10.0f;
                bone = next_bone;
            } while (trio_bone < 3U);
            nm::view::BoneView(bone - 0xDC).next() = 0;
            trio_part_ids += 6;
            native::gameplay_scene_world_matrices(trio_bones);
            trio_parts_offset += 0x9C;
            trio += 1;
            trio_bones += 0x294;
            trio_offset += 0x294;
            trio_picture_ids += 6;
        } while (trio < 2U);
    }
    nm::ref<s16>(nm::addr::announce_table_loaded) = (!hide_table || !hide_steps) ? 1 : 0;
}

// native::table_frame_game
// Advances one frame of the announcers' table: steps its break state (0 standing, 1 breaking, 2 blinking out, 3 gone)
// and updates the table's and trios' draw flags (hidden 0x80, or ordered by depth against the ring).
void table_frame_game(void) {
    table_base();

    const bool hide_table = (nm::match_rules() & 0x100000) || arena_no_table() || ((nm::match_flags() & 0x10000) != 0);
    const bool hide_steps = (nm::match_rules() & 0x100000) || arena_no_steps() || ((nm::match_flags() & 0x10000) != 0);

    if (!hide_table) {
        const s32 state = nm::ref<u8>(nm::addr::break_table_state);
        s32 table_flags = 5;
        bool by_depth = false;   // states 0 and 1 end by choosing the table's flags from its depth
        if (state == 1) {
            // The break advances one frame per call, or one frame in three while the slow flag (kBreakTableSlow) is set.
            const s32 delay = *(P<u8>)kBreakTableSlowDelay;
            if (delay != 0) {
                *(P<u8>)kBreakTableSlowDelay = (u32) (delay - 1);
            } else {
                const u32 slow = *(P<u8>)kBreakTableSlow;
                *(P<u8>)kBreakTableFrame = (u8) (*(P<u8>)kBreakTableFrame + 1);
                if (slow != 0) {
                    *(P<u8>)kBreakTableSlowDelay = 2U;
                }
            }
            // Pieces 0 to 2 tip from frame 4 on (10 a frame, piece 2 the other way); piece 3 drops 15 a frame for 7 frames.
            u32 piece = 0;
            s32 place_offset = 0;
            s32 bone_matrix = kAnnounceTableMatrix;
            do {
                if (piece == 0) {
                    const s32 frame = *(P<u8>)kBreakTableFrame;
                    if (frame >= 4U) {
                        native::agm_make_rotation_xyz(bone_matrix, 0.0f, 0.0f, (f32) (s32) ((frame - 3) * 0xA));
                        const s32 place_x = nm::ref<s32>(place_offset + lift_bases.arena_table + 0xB8);
                        const f32 place_y = nm::ref<f32>(place_offset + lift_bases.arena_table + 0xBC);
                        const s32 place_z = nm::ref<s32>(place_offset + lift_bases.arena_table + 0xC0);
                        native::math_mtx_set_translation(bone_matrix, place_x, __builtin_bit_cast(s32, lift_plain(place_y)), place_z);
                    }
                } else if (piece == 1) {
                    const s32 frame = *(P<u8>)kBreakTableFrame;
                    if (frame >= 4U) {
                        native::agm_make_rotation_xyz(bone_matrix, (f32) (s32) ((frame - 3) * 0xA), 0.0f, 0.0f);
                        const s32 place_x = *(P<s32>)(lift_bases.arena_table + 0xC4u);
                        const f32 place_y = *(P<f32>)(lift_bases.arena_table + 0xC8u);
                        const s32 place_z = *(P<s32>)(lift_bases.arena_table + 0xCCu);
                        native::math_mtx_set_translation(bone_matrix, place_x, __builtin_bit_cast(s32, lift_plain(place_y)), place_z);
                    }
                } else if (piece == 2) {
                    const s32 frame = *(P<u8>)kBreakTableFrame;
                    if (frame >= 4U) {
                        native::agm_make_rotation_xyz(bone_matrix, 0.0f, 0.0f, (f32) (s32) ((3 - frame) * 0xA));
                        const s32 place_x = *(P<s32>)(lift_bases.arena_table + 0xD0u);
                        const f32 place_y = *(P<f32>)(lift_bases.arena_table + 0xD4u);
                        const s32 place_z = *(P<s32>)(lift_bases.arena_table + 0xD8u);
                        native::math_mtx_set_translation(bone_matrix, place_x, __builtin_bit_cast(s32, lift_plain(place_y)), place_z);
                    }
                } else if (piece == 3) {
                    const s32 frame = *(P<u8>)kBreakTableFrame;
                    if (frame < 7U) {
                        const f32 drop_y = (f32) *(P<f32>)(lift_bases.arena_table + 0xE0u) - (f32) (s32) (frame * 0xF);
                        native::agm_make_rotation_xyz(bone_matrix, 0.0f, 0.0f, 0.0f);
                        const s32 place_x = *(P<s32>)(lift_bases.arena_table + 0xDCu);
                        const s32 place_z = *(P<s32>)(lift_bases.arena_table + 0xE4u);
                        native::math_mtx_set_translation(bone_matrix, place_x, __builtin_bit_cast(s32, lift_plain(drop_y)), place_z);
                    }
                }
                bone_matrix += 0xDC;
                piece += 1;
                place_offset += 0xC;
            } while (piece < 4U);
            // Twelve frames end the break: state 2.
            if (*(P<u8>)kBreakTableFrame == 0xC) {
                nm::ref<u8>(nm::addr::break_table_state) = 2U;
                *(P<u8>)kBreakTableFrame = 0U;
            }
            by_depth = true;
        } else if (state == 0) {
            by_depth = true;
        } else if (state == 2) {
            // After the break: from frame 31 the pieces blink (shown on even frames only), and at frame 60 they go for good.
            const s32 frame = *(P<u8>)kBreakTableFrame;
            if (frame == 0x3C) {
                nm::ref<u8>(nm::addr::break_table_state) = 3U;
                table_flags = 0x80;
            } else if (frame >= 0x1FU) {
                table_flags = 0x80;
                if (!(frame & 1)) {
                    table_flags = 5;
                }
            }
            *(P<u8>)kBreakTableFrame = (u8) (*(P<u8>)kBreakTableFrame + 1);
        } else if (state == 3) {
            table_flags = 0x80;
        }
        if (by_depth) {
            table_flags = 0;
            if (nm::view::DrawObjectView(nm::view::BoneView(nm::addr::announce_table_bones).draw_object()).depth_f() < nm::view::DrawObjectView(nm::ring_object()).depth_f()) {
                table_flags = 5;
            }
        }
        u32 table_idx = 0;
        // The table's four bones take the flags.
        u32 table_bone = nm::addr::announce_table_bones;
        do {
            nm::view::BoneView(table_bone).hidden() = (u8) table_flags;
            table_idx += 1;
            table_bone += 0xDC;
        } while (table_idx < 4U);
        native::gameplay_scene_world_matrices((s32) nm::addr::announce_table_bones);
        // Secondary blank announce table: runs its own independent break/collapse/blink/hide state machine
        // identical to Table 1, driven by g_table2_break_state (0=intact, 1=breaking, 2=blinking, 3=gone).
        if (state == 0) {
            g_table1_broken = false;
            g_table2_scene_hidden = false;
        } else if (state == 1) {
            g_table1_broken = true;
        }
        if (g_table2_bones && g_table2_has_parts) {
            const bool t2_scene_hide = g_table2_scene_hidden || (!g_table2_replay_active && state >= 2 && !g_table1_broken);
            u8 t2_flags = 0x80u;
            bool t2_by_depth = false;
            if (!t2_scene_hide) {
                if (g_table2_break_state == 1u) {
                    if (g_table2_break_slow_delay != 0u) {
                        g_table2_break_slow_delay -= 1u;
                    } else {
                        g_table2_break_frame += 1u;
                        if (g_table2_break_slow != 0u) g_table2_break_slow_delay = 2u;
                    }
                    const u32 f2 = g_table2_break_frame;
                    for (u32 piece = 0; piece < 4u; ++piece) {
                        const s32 bm = static_cast<s32>(g_table2_bones + piece * 0xDCu + nm::consts::RecordSize::kBoneMatrixOffset);
                        const u32 pos_base = lift_bases.arena_table + 0xB8u + piece * 0xCu;
                        const s32 px = table2_x_bits_from_table1(pos_base);
                        const f32 py = static_cast<f32>(nm::ref<f32>(pos_base + 4u));
                        const s32 pz = nm::ref<s32>(pos_base + 8u);
                        if (piece == 0u && f2 >= 4u) {
                            native::agm_make_rotation_xyz(bm, 0.0f, 0.0f, (f32)(s32)((f2 - 3u) * 0xAu));
                            native::math_mtx_set_translation(bm, px, __builtin_bit_cast(s32, lift_plain(py)), pz);
                        } else if (piece == 1u && f2 >= 4u) {
                            native::agm_make_rotation_xyz(bm, (f32)(s32)((f2 - 3u) * 0xAu), 0.0f, 0.0f);
                            native::math_mtx_set_translation(bm, px, __builtin_bit_cast(s32, lift_plain(py)), pz);
                        } else if (piece == 2u && f2 >= 4u) {
                            native::agm_make_rotation_xyz(bm, 0.0f, 0.0f, (f32)(s32)((3 - (s32)f2) * 0xA));
                            native::math_mtx_set_translation(bm, px, __builtin_bit_cast(s32, lift_plain(py)), pz);
                        } else if (piece == 3u && f2 < 7u) {
                            const f32 drop_y = py - (f32)(s32)(f2 * 0xFu);
                            native::agm_make_rotation_xyz(bm, 0.0f, 0.0f, 0.0f);
                            native::math_mtx_set_translation(bm, px, __builtin_bit_cast(s32, lift_plain(drop_y)), pz);
                        }
                    }
                    if (g_table2_break_frame >= 0xCu) {
                        g_table2_break_state = 2u;
                        g_table2_break_frame = 0u;
                    }
                    t2_by_depth = true;
                } else if (g_table2_break_state == 0u) {
                    t2_by_depth = true;
                } else if (g_table2_break_state == 2u) {
                    const u32 f2 = g_table2_break_frame;
                    if (f2 == 0x3Cu) {
                        g_table2_break_state = 3u;
                        t2_flags = 0x80u;
                    } else if (f2 >= 0x1Fu) {
                        t2_flags = (f2 & 1u) ? 0x80u : 5u;
                    } else {
                        t2_by_depth = true;
                    }
                    g_table2_break_frame += 1u;
                } else {
                    t2_flags = 0x80u;
                }
                if (t2_by_depth) {
                    t2_flags = 0u;
                    if (nm::view::DrawObjectView(nm::view::BoneView(g_table2_bones).draw_object()).depth_f() < nm::view::DrawObjectView(nm::ring_object()).depth_f()) {
                        t2_flags = 5u;
                    }
                }
            }
            for (u32 i = 0; i < 4U; ++i) {
                nm::view::BoneView(g_table2_bones + i * 0xDCu).hidden() = t2_flags;
            }
            native::gameplay_scene_world_matrices((s32) g_table2_bones);
        }
    }

    if (!hide_steps) {
        // Each trio (steel ring steps): hidden if its first bone is, otherwise 4 when its depth is less than the ring's and 0 when not.
        u32 trio = 0;
        s32 trio_bones = nm::addr::stage_trio_bones;
        do {
            const nm::view::BoneView trio_root(trio_bones);
            s32 trio_flags;
            if (trio_root.hidden() & 0x80) {
                trio_flags = 0x80;
            } else {
                trio_flags = 0;
                if (nm::view::DrawObjectView(trio_root.draw_object()).depth_f() < nm::view::DrawObjectView(nm::ring_object()).depth_f()) {
                    trio_flags = 4;
                }
            }
            u32 trio_bone = 0;
            u32 bone_addr = (u32) trio_bones;
            do {
                nm::view::BoneView(bone_addr).hidden() = (u8) trio_flags;
                trio_bone += 1;
                bone_addr += 0xDC;
            } while (trio_bone < 3U);
            native::gameplay_scene_world_matrices(trio_bones);
            trio_bones += 0x294;
            trio += 1;
        } while (trio < 2U);
    }
}

// native::stage_set_free
// Frees the stage set's parts group using the count built for the active arena and clears its pool pointer.
void stage_set_free(void) {
    const s32 pool = nm::ref<s32>(nm::addr::stage_set_parts_count);
    const s32 built_count = (s32)arena_set_built();   // (the count built: the arena's set is larger than the game's array)
    native::chs_free_model_parts((s32)arena_set_parts(), pool, (s32) built_count);
    nm::ref<s32>(nm::addr::stage_set_parts_count) = 0;
}

// native::nameplate_font
// Loads the nameplate font selected by (max(arg0, 0) % 10) from the arena's font table into the proportional glyph table.
void nameplate_font(s32 arg0) {
    native::files_read_native((s32) nm::ref<u16>((((s32) (arg0 & ((s32) ~arg0 >> 0x1F)) % 10) * 2) + arena_table_of(T_FONT)), (s32) nm::addr::proportional_font_glyphs);
}

// native::entrance_effect_sets
// Chooses the entrance's two effect sets from arg0 (venue 0..9, or 10..19 with its own stage set), arg1 (colour mode),
// and arg2 (variant below 5, or set index from 5), builds their records, and hides the unused records up to 32.
void entrance_effect_sets(s32 arg0, s32 arg1, s32 arg2) {
    if (arg0 >= 0) {
        // -1 = no set. Each of the two slots holds a set index, variant, and record offset.
        s32 sets[2] = { -1, -1 };
        s32 variants[2] = { 0, 0 };
        s32 offsets[2] = { 0, 0 };
        if (arg0 < 0xA) {
            if (arg2 < 5) {
                if (arg2 >= 0) {
                    sets[1] = arg0 + 0x14;
                    variants[1] = arg2;
                }
            } else {
                sets[1] = arg2 - 5;
            }
        } else if (arg0 < 0x14) {
            if ((arg1 >= 0) && !arcade_arenas_own_pieces()) {   // (no No Mercy stage spotlight flares on WWE '13 stages)
                sets[0] = arg0;
                if (((arg1 == 2) | (arg1 == 9)) != 0) {
                    variants[0] = 1;
                }
            }
            if (arg2 >= 5) {
                sets[1] = arg2 - 5;
            } else if (arg2 >= 0) {
                sets[1] = arg0 + 0xA;
                variants[1] = arg2;
                offsets[1] = -0xA28;
            }
        }
        native::eng_reset_effect_particles();
        if ((sets[0] < 0) && (sets[1] < 0)) {
            nm::effect_colour_mode() = -1;
            nm::scene_effects_state() = -1;
            return;
        }
        // Build each chosen set's records, one run after the other (a record is 0xF4 bytes).
        s32 record = kEntranceEffectRecords;
        nm::scene_effects_state() = 0;
        nm::effect_highest_flag7_group() = 0;
        nm::effect_group_set() = 1;
        nm::effect_colour_mode() = arg1;
        nm::effect_record_count() = 0;
        for (s32 set_idx = 0; set_idx < 2; ++set_idx) {
            const s32 set = sets[set_idx];
            if (set >= 0) {
                record += native::ovl_add_effect_records_from_set(P<void>((set * 8) + arena_table_of(T_FX)), P<P<u8>>(record), variants[set_idx], offsets[set_idx]) * 0xF4;
            }
        }
        // Hide the records left over, up to 32.
        s32 record_count = nm::effect_record_count();
        if (record_count < 0x20) {
            do {
                const nm::view::EffectRecordView effect(record);
                const s32 flags = effect.bone_hidden_u();
                record_count += 1;
                effect.bone_next() = 0;
                effect.bone_hidden_u() = (u8) (flags | 0x80);
                record += 0xF4;
            } while (record_count < 0x20);
        }
        if (nm::effects_flag() != 0) {
            native::core_prewarm_effect_particles();
        }
        return;
    }
    nm::scene_effects_state() = -1;
}

// native::vs_screen_pieces
// Draws the venue's versus-screen pieces into the display list at *arg0 (arg1 = y offset, arg2 = alpha). A piece is 12
// bytes: an id (0 terminates the list; bit 15 marks a half-alpha plain quad) and four 16-bit position and size values.
// Returns the s16 anchor value following the terminating id.
s32 vs_screen_pieces(P<P<s32>> arg0, s32 arg1, s32 arg2) {
    // Two fixed display lists come first (0xDE = call a list).
    u32 dl = *P<u32>(arg0.a);
    const nm::view::GfxView list_start(dl);
    const s32 venue = nm::venue();
    list_start[0].w1() = 0xF3780;
    list_start[0].w0() = 0xDE000000;
    list_start[1].w0() = 0xDE000000;
    list_start[1].w1() = 0xF3748;
    VsScreenPieceView piece(nm::ref<P<s16>>((venue * 4) + arena_table_of(T_VS_PIECES)));
    const s32 first_id = piece.id();
    dl = list_start[2].a;
    u32 id_bits = (u16) piece.id_u();
    s32 colour_state = 0;

    // [Phase 1] Native full-color RGBA8 HD VS screen banner & logo (fallback to CI8 nameplate.bin if absent).
    const s32 picked_vs = arcade_choice_picked_native();
    if (picked_vs >= 10) {
        const std::filesystem::path hd_bar = arcade_choice_hd_nameplate_bar_path(picked_vs);
        const std::filesystem::path hd_logo = arcade_choice_hd_nameplate_logo_path(picked_vs);
        if (!hd_bar.empty() || !hd_logo.empty()) {
            // Half-alpha dark backing strip across the full VS banner band.
            {
                const nm::view::GfxView colour_cmd(dl);
                dl = colour_cmd[1].a;
                colour_cmd[0].w0() = 0xFA000000;
                colour_cmd[0].w1() = (s32) ((arg2 / 2) & 0xFF);
                const nm::view::GfxView gfx(dl);
                const s32 top = -40, bottom = 40, left = 0, right = 480;
                gfx[0].w0() = 0x02180000;
                gfx[0].w1() = (s32) (((u32) ((arg1 + top) << 0x12) >> 0x10) | (left << 0x12));
                gfx[1].w0() = 0x02180002;
                gfx[1].w1() = (s32) (((u32) ((arg1 + top) << 0x12) >> 0x10) | (right << 0x12));
                gfx[2].w0() = 0x02180004;
                gfx[2].w1() = (s32) (((u32) ((arg1 + bottom) << 0x12) >> 0x10) | (left << 0x12));
                gfx[3].w0() = 0x02180006;
                gfx[3].w1() = (s32) (((u32) ((arg1 + bottom) << 0x12) >> 0x10) | (right << 0x12));
                gfx[4].w0() = 0xDE000000;
                gfx[4].w1() = 0x14A568;
                dl = gfx[5].a;
            }
            const float alpha = float(arg2 & 0xFF) / 255.0f;
            if (!hd_bar.empty() && alpha > 0.005f) {
                arcade_hd::OverlayCmd c;
                c.path = hd_bar; c.x0 = 24.0f; c.y0 = float(arg1 - 34); c.x1 = 456.0f; c.y1 = float(arg1 + 34); c.alpha = alpha;
                const nm::view::GfxView cmd_v(dl);
                cmd_v[0].w0() = (s32) arcade_hd::G_EX_HD_OVERLAY;
                cmd_v[0].w1() = (s32) arcade_view_queue_hd_overlay(c);
                dl = cmd_v[1].a;
            }
            if (!hd_logo.empty() && alpha > 0.005f) {
                arcade_hd::OverlayCmd c;
                // 102/480 x 68/240 = exact 1.00:1 physical square on 4:3/16:9 (previously 80px wide was squished 22%)
                c.path = hd_logo; c.x0 = 32.0f; c.y0 = float(arg1 - 34); c.x1 = 134.0f; c.y1 = float(arg1 + 34); c.alpha = alpha;
                const nm::view::GfxView cmd_v(dl);
                cmd_v[0].w0() = (s32) arcade_hd::G_EX_HD_OVERLAY;
                cmd_v[0].w1() = (s32) arcade_view_queue_hd_overlay(c);
                dl = cmd_v[1].a;
            }
            // Leave full-alpha combiner state set for match header text & wrestler names that follow.
            {
                const nm::view::GfxView colour_cmd(dl);
                colour_cmd[0].w0() = 0xFA000000;
                colour_cmd[0].w1() = (s32) (arg2 & 0xFF);
                colour_cmd[1].w0() = 0xFC5196A3;
                colour_cmd[1].w1() = 0x112CFE7F;
                dl = colour_cmd[2].a;
            }
            *P<u32>(arg0.a) = dl;
            return 240;
        }
    }
    if (picked_vs >= 10 && arcade_choice_has_nameplate_native(picked_vs)) {
        // Half-alpha dark backing strip across the full VS banner band (matching stock xvs_struct).
        {
            const nm::view::GfxView colour_cmd(dl);
            dl = colour_cmd[1].a;
            colour_cmd[0].w0() = 0xFA000000;
            colour_cmd[0].w1() = (s32) ((arg2 / 2) & 0xFF);
            const nm::view::GfxView gfx(dl);
            const s32 top = -40, bottom = 40, left = 0, right = 480;
            gfx[0].w0() = 0x02180000;
            gfx[0].w1() = (s32) (((u32) ((arg1 + top) << 0x12) >> 0x10) | (left << 0x12));
            gfx[1].w0() = 0x02180002;
            gfx[1].w1() = (s32) (((u32) ((arg1 + top) << 0x12) >> 0x10) | (right << 0x12));
            gfx[2].w0() = 0x02180004;
            gfx[2].w1() = (s32) (((u32) ((arg1 + bottom) << 0x12) >> 0x10) | (left << 0x12));
            gfx[3].w0() = 0x02180006;
            gfx[3].w1() = (s32) (((u32) ((arg1 + bottom) << 0x12) >> 0x10) | (right << 0x12));
            gfx[4].w0() = 0xDE000000;
            gfx[4].w1() = 0x14A568;
            dl = gfx[5].a;
        }
        // Full-alpha combiner for the arena's own bar + left-aligned show logo.
        {
            const nm::view::GfxView colour_cmd(dl);
            colour_cmd[0].w0() = 0xFA000000;
            colour_cmd[0].w1() = (s32) (arg2 & 0xFF);
            colour_cmd[1].w0() = 0xFC5196A3;
            colour_cmd[1].w1() = 0x112CFE7F;
            dl = colour_cmd[2].a;
        }
        const u32 f0 = arcade_choice_nameplate_file0_native(picked_vs);
        struct VsQuad { u32 fid; s32 x0; s32 y0; s32 x1; s32 y1; };
        const VsQuad vq[4] = {
            { f0 + 0u,  24, arg1 - 34, 240, arg1 + 34 }, // arena bar left
            { f0 + 1u, 240, arg1 - 34, 456, arg1 + 34 }, // arena bar right
            { f0 + 2u,  32, arg1 - 34, 112, arg1      }, // show logo top
            { f0 + 3u,  32, arg1,      112, arg1 + 34 }, // show logo bottom
        };
        for (const VsQuad& q : vq) {
            const s32 picture = native::gta_load_menu_picture_block_dl(dl, (s32) q.fid);
            if (picture != 0) {
                *P<u32>(arg0.a) = dl;
                native::ama_set_quad_screen_and_texture(arg0, 0, q.x0, q.y0, q.x1, q.y1, 0, 0, 64, 32);
                dl = *P<u32>(arg0.a);
            }
        }
        *P<u32>(arg0.a) = dl;
        return 240;
    }

    if (first_id != 0) {
        do {
            // 0xFA sets the colour; colour_state remembers which alpha (0x80 half, 0xFF full) is set, to set it only once.
            if (id_bits & 0x8000) {
                if (colour_state != 0x80) {
                    const nm::view::GfxView colour_cmd(dl);
                    colour_state = 0x80;
                    dl = colour_cmd[1].a;
                    colour_cmd[0].w0() = 0xFA000000;
                    colour_cmd[0].w1() = (s32) ((arg2 / 2) & 0xFF);
                }
                // A plain quad: move the four corners of a ready-made quad (0x0218000n = corner n's screen x and y),
                // then draw it with a fixed display list.
                const nm::view::GfxView gfx(dl);
                gfx[0].w0() = 0x02180000;
                const s32 top = piece.top();
                const s32 left = piece.left();
                gfx[1].w0() = 0x02180002;
                gfx[0].w1() = (s32) (((u32) ((arg1 + top) << 0x12) >> 0x10) | (left << 0x12));
                const s32 top_again = piece.top();
                const s32 right = piece.right();
                gfx[2].w0() = 0x02180004;
                gfx[1].w1() = (s32) (((u32) ((arg1 + top_again) << 0x12) >> 0x10) | (right << 0x12));
                const s32 bottom = piece.bottom();
                const s32 left_again = piece.left();
                gfx[3].w0() = 0x02180006;
                gfx[2].w1() = (s32) (((u32) ((arg1 + bottom) << 0x12) >> 0x10) | (left_again << 0x12));
                const s32 bottom_again = piece.bottom();
                const s32 right_again = piece.right();
                dl = gfx[5].a;
                gfx[4].w0() = 0xDE000000;
                gfx[4].w1() = 0x14A568;
                gfx[3].w1() = (s32) (((u32) ((arg1 + bottom_again) << 0x12) >> 0x10) | (right_again << 0x12));
            } else {
                if (colour_state != 0xFF) {
                    colour_state = 0xFF;
                    const nm::view::GfxView colour_cmd(dl);
                    colour_cmd[0].w1() = (s32) (arg2 & 0xFF);
                    colour_cmd[0].w0() = 0xFA000000;
                    dl = colour_cmd[2].a;
                    colour_cmd[1].w0() = 0xFC5196A3;
                    colour_cmd[1].w1() = 0x112CFE7F;
                }
                // A picture: looked up by id, then drawn centred on x with its own width and height.
                const s32 found = native::gta_load_menu_picture_block_dl(dl, (s32) piece.id());
                const s32 picture = found;
                if (picture != 0) {
                    const nm::view::PictureFileView pic(picture);
                    const s32 centre_x = piece.left();
                    const u32 half_width = (u16) piece.right() >> 1;
                    *P<u32>(arg0.a) = dl;
                    native::ama_set_quad_screen_and_texture(arg0, 0, centre_x - half_width, arg1 + piece.top(), centre_x + half_width, arg1 + piece.top() + piece.bottom(), 0, 0, (s32) pic.width(), (s32) pic.height());
                    dl = *P<u32>(arg0.a);
                }
            }
            piece = piece.next();
            id_bits = (u16) piece.id_u();
        } while ((s16) piece.id() != 0);
    }
    // Leave the full-alpha colour set, and hand the cursor back.
    if (colour_state != 0xFF) {
        const nm::view::GfxView colour_cmd(dl);
        colour_cmd[0].w0() = 0xFA000000;
        colour_cmd[0].w1() = (s32) (arg2 & 0xFF);
        dl = colour_cmd[2].a;
        colour_cmd[1].w0() = 0xFC5196A3;
        colour_cmd[1].w1() = 0x112CFE7F;
    }
    *P<u32>(arg0.a) = dl;
    return piece.left();
}

// native::vs_screen_card
// Draws the versus card into the display list at *arg0: the venue's pieces (arg2 = alpha), three match header draws
// aligned to the returned anchor, the two-sides picture scaled by arg3, and the championship belt picture when a title
// is on the line.
void vs_screen_card(P<P<void>> arg0, s32 arg2, s32 arg3) {
    const s32 anchor = native::vs_screen_pieces(P<P<s32>>(arg0.a), 0xC8, arg2);
    u32 dl = *P<u32>(arg0.a);
    const nm::view::GfxView gfx_start(dl);
    dl = gfx_start[1].a;
    gfx_start.w0() = 0xDE000000;
    gfx_start.w1() = 0xF3780;
    native::awa_load_shared_palette_dl(dl);
    *P<u32>(arg0.a) = dl;
    native::glc_draw_vs_card_match_title(P<s32>(arg0.a), anchor, 0xAA);
    native::gam_draw_vs_card_names(P<s32>(arg0.a), anchor, 0xA0);
    // The picture's x shift by match type: 0x23, or 0x2B with bit 2, 0x30 with bit 7, 0x39 with both.
    int rr_humans[4]{};
    int rr_human_count = 0;
    const bool rr_human_vs = native::rumble_random_vs_humans(rr_humans, rr_human_count);
    if (!(rr_human_vs && rr_human_count == 1)) {
        const s32 match_type = nm::match_type();
        s32 x_shift = 0x23;
        if (rr_human_vs) {
            x_shift = (rr_human_count == 3) ? 0x2B : 0x23;
        } else if (match_type & 0x80) {
            x_shift = (-((match_type & 4) != 0) & 0x39) | 0x30;
        } else if (match_type & 4) {
            x_shift = 0x2B;
        }
        native::gam_draw_menu_picture_at(arg0, (s32) nm::two_sides_picture(), (s32) (s16) anchor, x_shift + 0xA0, (s32) (s16) LIFT_TRUNC_W_D(((f64) arg3 * *(P<f64>)kF64VsTwoSidesScale)), 0xC00);
    }
    // A title on the line: its picture comes from table A, or in mode 3 from table B -- and then only when the entrant
    // list count is two short of the entrant count.
    s32 belt_picture = 0;
    if (nm::title_on_the_line() >= 0) {
        const s32 mode = native::ovl_menu_context();
        s32 title_raw = nm::title_on_the_line();
        s32 title = title_raw;
        if (const native::ImportedBeltInfo* imp = native::belts_imported_at(title_raw)) {
            native::belts_sync_active_from_title_index(title_raw);
            title = native::belts_stock_slot_for_id(imp->id);
            if (title < 0 || title >= 7) title = 0;
        }
        s32 title_x4;
        s32 belt_table;
        if (mode == 3) {
            if (nm::entrant_list_count() == (nm::entrant_count() - 2)) {
                belt_table = (s32)arena_table_of(T_VS_B);
                title_x4 = title * 4;
                belt_picture = nm::ref<s32>((nm::venue() * 4) + (((title_x4 + title) * 8) + belt_table));
            }
        } else {
            belt_table = (s32)arena_table_of(T_VS_A);
            title_x4 = title * 4;
            belt_picture = nm::ref<s32>((nm::venue() * 4) + (((title_x4 + title) * 8) + belt_table));
        }
    }
    if (belt_picture != 0) {
        const nm::view::GfxView gfx(*P<u32>(arg0.a));
        *P<u32>(arg0.a) = gfx[1].a;
        gfx.w0() = 0xFA000000;
        gfx.w1() = 0xFF;
        s32 vs_belt_file = 0x458E;
        s32 vs_belt_scale = 0xC0;
        if (native::belts_active_is_non_wwf()) {
            const u16 custom_icon = native::belts_active_icon_file_id();
            if (custom_icon != 0u) {
                vs_belt_file = static_cast<s32>(custom_icon);
                vs_belt_scale = 0x90;
            }
        }
        native::gam_draw_menu_picture_at(arg0, vs_belt_file, (s32) (s16) belt_picture, 0xAA, vs_belt_scale, 0xC00);
    }
    const nm::view::GfxView gfx_last(*P<u32>(arg0.a));
    const u32 gfx_end = gfx_last[1].a;
    gfx_last.w0() = 0xDE000000;
    gfx_last.w1() = 0xF37B0;
    *P<u32>(arg0.a) = gfx_end;
}

}  // namespace native
