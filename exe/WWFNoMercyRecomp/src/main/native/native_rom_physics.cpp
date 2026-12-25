// native_rom_physics.cpp -- Clean native C++ ring, rope, apron, cage, bounds,
// and wall collision physics helpers (Batch 60: 32 functions).

//
// Groups, in file order: ring rope visibility, rope holders and rope/ringside mesh cleanup; ring
// bounce and rope push setup; per-slot bone bounds and play-area bounds; rope-line and apron
// snapping; cage and ring-step queries; wall collision tests; and tag-team corner/apron rules.
// Positions use the ring's coordinate system, where the rope lines sit at +/-265 on x and z.
#include <cmath>
#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"

namespace {

constexpr u32 kAddrRingRopeBones = nm::addr::ring_rope_side_bones;         // 4 x 0xDC
constexpr u32 kAddrWrestlers = nm::addr::wrestler_records;             // stride 0x358
constexpr u32 kWrestlerStride = nm::consts::RecordSize::kWrestler;

// Read a float from guest memory.
inline f32 rd_f32(u32 addr) { return *P<f32>(addr); }
// Write a float to guest memory.
inline void wr_f32(u32 addr, f32 v) { *P<f32>(addr) = v; }
// Read a signed 32-bit word from guest memory.
inline s32 rd_s32(u32 addr) { return nm::ref<s32>(addr); }
// Write a signed 32-bit word to guest memory.
inline void wr_s32(u32 addr, s32 v) { nm::ref<s32>(addr) = v; }
// Raw bit pattern of a float as a signed word.
inline s32 f32_to_s32(f32 v) { return static_cast<s32>(__builtin_bit_cast(u32, v)); }

// Game-format angle of the (x, z) vector, via the game's own math routine.
inline s32 native_angle_of_vector(f32 x, f32 z) {
    return native::math_angle_of_vector(x, z);
}

// Sum of two game-format angles with wrap-around.
inline s32 native_add_angles(s32 a, s32 b) {
    return native::math_add_angles(a, b);
}

// Horizontal (x/z) distance between two guest vectors.
inline f32 native_distance_xz(u32 a, u32 b) {
    return native::math_distance_xz(static_cast<s32>(a), static_cast<s32>(b));
}

} // namespace

namespace native {

// func_80023190 (ring_ropes_shown)
// 1 when the ring ropes are visible (hidden bit 7 of the first rope bone is clear).
s32 phys_ring_ropes_shown(void) {
    return static_cast<s32>(((nm::ring_rope_bone_flags() >> 7) ^ 1u));
}

// func_8002312C (show_ring_ropes)
// Show or hide all four rope sides by clearing or setting the hidden bit on each rope bone.
void phys_show_ring_ropes(s32 shown) {
    const bool show = (shown << 16) != 0;
    for (u32 i = 0; i < 4u; ++i) {
        const u32 addr = nm::addr::ring_rope_bone_flags + i * nm::consts::RecordSize::kBone;
        if (show) {
            *P<u8>(addr) = static_cast<u8>(*P<u8>(addr) & static_cast<u8>(~nm::consts::WrestlerFlags::Misc::kBoneHidden));
        } else {
            *P<u8>(addr) = static_cast<u8>(*P<u8>(addr) | nm::consts::WrestlerFlags::Misc::kBoneHidden);
        }
    }
}

// func_8002240C (set_rope_holder)
// Record which wrestler slot and limb is holding a given rope (0-2) on a given ring side.
void phys_set_rope_holder(s32 slot, s32 limb, s32 side, s32 rope) {
    const u32 off = static_cast<u32>((static_cast<s32>(static_cast<s16>(rope)) * 4) +
                                     (static_cast<s32>(static_cast<s16>(side)) * 0xC));
    *P<s16>(nm::addr::rope_holder_slot + off) = static_cast<s16>(slot);
    *P<s16>(nm::addr::rope_holder_limb + off) = static_cast<s16>(limb);
}

// func_80013E40 (release_slot_rope_hold)
// If the slot's hold entry (0-7) has a rope grabbed, clear that rope's holder limb and mark
// the hold entry free.
void phys_release_slot_rope_hold(s32 slot, s32 hold) {
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    const s32 h = static_cast<s32>(static_cast<s16>(hold));
    const u32 off = static_cast<u32>(s * 8 + h);
    const s8 held_rope = *P<s8>(nm::addr::slot_rope_hold_ropes + off);
    if (held_rope >= 0) {
        const s8 side = *P<s8>(nm::addr::slot_rope_hold_sides + off);
        phys_set_rope_holder(s, 0, static_cast<s32>(side), static_cast<s32>(held_rope));
        *P<s8>(nm::addr::slot_rope_hold_ropes + off) = -1;
    }
}

// func_80013EB0 (release_slot_rope_holds)
// Release all eight rope holds of a wrestler slot.
void phys_release_slot_rope_holds(s32 slot) {
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    for (s32 i = 0; i < 8; ++i) {
        phys_release_slot_rope_hold(s, i);
    }
}

// func_80022098 (free_rope_side_buffers)
// Free a rope side's vertex buffer and display list and clear the bone's pointers to them.
void phys_free_rope_side_buffers(P<void> bone_ptr) {
    const auto bone = nm::view::BoneView(bone_ptr);
    native::mem_heap_free(P<void>(static_cast<u32>(bone.vertices())));
    const u32 dl = static_cast<u32>(bone.display_list());
    bone.vertices() = 0;
    native::mem_heap_free(P<void>(dl));
    bone.display_list() = 0;
}

// func_800230E4 (free_ring_ropes)
// Free the rope meshes of all four ring sides.
void phys_free_ring_ropes(void) {
    for (u32 i = 0; i < 4u; ++i) {
        phys_free_rope_side_buffers(P<void>(kAddrRingRopeBones + i * nm::consts::RecordSize::kBone));
    }
}

// func_80025B4C (free_ringside_objects)
// Free the ringside object model parts (the pool of four and the single one) and clear handles.
void phys_free_ringside_objects(void) {
    native::chs_free_model_parts(static_cast<s32>(nm::addr::ringside_pool_parts), rd_s32(nm::addr::ringside_pool_handle), 4);
    const s32 handle2 = rd_s32(nm::addr::ringside_pool_handle_2);
    wr_s32(nm::addr::ringside_pool_handle, 0);
    native::chs_free_model_parts(static_cast<s32>(nm::addr::ringside_single_parts), handle2, 1);
    wr_s32(nm::addr::ringside_pool_handle_2, 0);
}

// func_8001B018 (bounce_ring)
// Start a ring canvas bounce: look up the target depth for `strength`, start halfway there and
// approach the target in three steps.
void phys_bounce_ring(s32 strength) {
    const u32 off = (static_cast<u32>(strength & 0xFFFF) >> 1) * 4u;
    const f32 target = rd_f32(nm::addr::ring_bounce_targets + off);
    const f32 cur = static_cast<f32>(static_cast<f64>(target) * 0.5);
    const f32 step = static_cast<f32>(static_cast<f64>(target - cur) * (1.0 / 3.0));
    nm::ring_bounce_target() = static_cast<f32>(target);
    nm::ring_bounce_current() = static_cast<f32>(cur);
    nm::ring_bounce_step() = static_cast<f32>(step);
}

// func_800220D0 (start_rope_push)
// Start a rope push at position `along`: store the y/z targets, begin at half of each, and set
// the per-frame steps so the targets are reached in `frames` frames (no motion if frames is 0).
void phys_start_rope_push(P<void> rope_ptr, s32 kind, s32 frames, s32 along, f32 z, f32 y) {
    const auto rope = nm::view::RopePushView(rope_ptr);
    const s32 fr = static_cast<s32>(static_cast<s16>(frames));
    const f32 cur_y = static_cast<f32>(static_cast<f64>(y) * 0.5);
    const f32 cur_z = static_cast<f32>(static_cast<f64>(z) * 0.5);
    rope.place() = along;
    rope.target_y() = y;
    rope.target_z() = z;
    rope.current_y() = cur_y;
    rope.current_z() = cur_z;
    if (fr != 0) {
        const f32 inv = static_cast<f32>(1.0 / static_cast<f64>(fr));
        rope.step_y() = (y - cur_y) * inv;
        rope.step_z() = (z - cur_z) * inv;
    } else {
        rope.step_y() = 0.0f;
        rope.step_z() = 0.0f;
    }
    rope.kind() = static_cast<s16>(kind);
    rope.frames() = static_cast<s16>(frames);
}

// func_800231A4 (build_ring_side_table)
// Rebuild the table saying which of the four ring sides faces the camera (5 if facing, else 0)
// from the on-screen order of each side's two edge points.
void phys_build_ring_side_table(void) {
    for (u32 i = 0; i < 4u; ++i) {
        const s32 left = native::brc_point_is_left_of_on_screen(
            static_cast<s32>(nm::addr::ring_side_edge_points_a + i * nm::consts::RecordSize::kVec3f),
            static_cast<s32>(nm::addr::ring_side_edge_points_b + i * nm::consts::RecordSize::kVec3f));
        wr_s32(nm::addr::ring_side_faces_camera_table + i * 4u, ((left << 16) == 0) ? 0 : 5);
    }
}

// func_80022B98 (set_up_ring_ropes)
// Build the four rope sides: initialise each rope bone, rotate it 90 degrees per side, create
// the rope meshes in the chosen colour (0 if out of range) and clear all rope holders.
void phys_set_up_ring_ropes(s32 colour) {
    const s16 col16 = static_cast<s16>(colour);
    const s32 clamped_colour = (col16 < 11) ? static_cast<s32>(col16) : 0;

    for (s32 i = 0; i < 4; ++i) {
        const u32 bone = kAddrRingRopeBones + static_cast<u32>(i) * nm::consts::RecordSize::kBone;
        const u32 mtx = nm::addr::ring_rope_bone_matrix + static_cast<u32>(i) * nm::consts::RecordSize::kBone;
        native::gwm_push_ropes(0xB, i, 0.0f);
        native::eng_init_bone(static_cast<s32>(bone), 4, 0, 0, static_cast<s32>(0x43660000u));
        const f32 deg = static_cast<f32>(static_cast<f64>(i) * 90.0);
        f32 rot[4][4];
        native::awa_make_rotation_y_native(rot, deg);
        f32 bone_mtx[4][4];
        for (u32 r = 0; r < 4u; ++r) {
            for (u32 c = 0; c < 4u; ++c) {
                bone_mtx[r][c] = rd_f32(mtx + (r * 4u + c) * 4u);
            }
        }
        native::math_mtx_cat_f_native(bone_mtx, rot, bone_mtx);
        for (u32 r = 0; r < 4u; ++r) {
            for (u32 c = 0; c < 4u; ++c) {
                wr_f32(mtx + (r * 4u + c) * 4u, bone_mtx[r][c]);
            }
        }
        native::ring_side_ropes(i, clamped_colour);
        native::gameplay_scene_world_matrices(static_cast<s32>(bone));

        for (u32 j = 0; j < 3u; ++j) {
            const u32 off = static_cast<u32>(i * 0xC) + j * 4u;
            *P<s16>(nm::addr::rope_holder_slot + off) = -1;
            *P<s16>(nm::addr::rope_holder_limb + off) = 0;
        }
    }
}

// func_80011FB8 (compute_slot_bone_bounds)
// Compute the mesh bounding data for each bone of a wrestler slot (bones 1-22 except 20 and 21)
// and store a reference point made of the bounds' centre x/z and the stored y extent.
void phys_compute_slot_bone_bounds(s32 slot) {
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    const u32 bounds_slot_base = nm::addr::slot_bone_bounds + static_cast<u32>(s * 0xB24);
    const u32 model_slot_base = nm::addr::model_slot_bones + static_cast<u32>(s * 0x1810);

    for (u32 i = 1u; i < 0x17u; ++i) {
        if (i - 0x14u >= 2u) {
            const u32 rec = bounds_slot_base + i * 0x7Cu;
            const u32 bone = model_slot_base + i * nm::consts::RecordSize::kBone;
            native::cfg_bone_mesh_bounds(static_cast<s32>(bone), static_cast<s32>(rec + 0x48u), static_cast<s32>(rec + 0x30u), static_cast<s32>(rec + 0x3Cu));
            const f32 cx = rd_f32(rec + 0x48u);
            const f32 my = rd_f32(rec + 0x34u);
            const f32 cz = rd_f32(rec + 0x50u);
            wr_f32(rec + 0x60u, cx);
            wr_f32(rec + 0x64u, my);
            wr_f32(rec + 0x68u, cz);
        }
    }
}

// func_800147DC (inside_area_bounds)
// 1 when (x, z) lies within +/-280 of the ring centre and the current camera area allows it;
// the venue mode 3 case additionally requires the arena to be shown for areas 10 and above.
s32 phys_inside_area_bounds(f32 x, f32 z) {
    if (nm::venue_mode() == nm::consts::Area::kVenueModeNoFlares) {
        if (static_cast<f64>(native::math_fabsf(x)) >= 280.0) return 0;
        if (static_cast<f64>(native::math_fabsf(z)) >= 280.0) return 0;
        if (nm::camera_area() >= nm::consts::Area::kFirstBackstageArea) {
            const s32 shown = native::util_arena_shown();
            if ((shown << 16) == 0) return 0;
        }
        return 1;
    }

    if (static_cast<f64>(native::math_fabsf(x)) >= 280.0) return 0;
    if (static_cast<f64>(native::math_fabsf(z)) >= 280.0) return 0;
    const s16 area = nm::camera_area();
    return (area < nm::consts::Area::kFirstBackstageArea || area == nm::consts::Area::kPracticeVenue) ? 1 : 0;
}

// func_800EBBF4 (snap_to_rope_line)
// Copy the wrestler's body x/z into `out_ptr`, then pin the axis for their ring side (zone 0-3)
// onto the rope line at +/-265.
void phys_snap_to_rope_line(P<void> wrestler, P<void> out_ptr) {
    const auto w = nm::view::wrestler(wrestler);
    const auto out = nm::view::Vec3fView(out_ptr);
    out.x() = w.body_x();
    out.z() = w.body_z();
    switch (w.zone_index()) {
    case 0: out.z() = 265.0f; break;
    case 1: out.x() = 265.0f; break;
    case 2: out.z() = -265.0f; break;
    case 3: out.x() = -265.0f; break;
    default: break;
    }
}

// func_800ED924 (snap_to_rope_line_if_marked)
// If the wrestler carries the rope-line flag (0x800), snap their position to the rope line and
// return 1; otherwise return 0.
s32 phys_snap_to_rope_line_if_marked(P<void> wrestler) {
    const auto w = nm::view::wrestler(wrestler);
    if ((w.flags_8a() & 0x800u) != 0u) {
        phys_snap_to_rope_line(wrestler, w.field_ptr<void>(nm::field::Wrestler::x));
        return 1;
    }
    return 0;
}

// func_800EDC84 (no_one_at_ring_steps)
// 1 when no wrestler is using the ring steps on the given side. Checks wrestlers in the two
// step states for the side's bit; the wrestler count comes from register gp (r28).
s32 phys_no_one_at_ring_steps(s32 side) {
    const s32 count = nm_slot_count();
    const u16 bit = (side == 0) ? 4u : 8u;
    for (s32 i = 0; i < count; ++i) {
        const auto w = nm::view::wrestler(kAddrWrestlers + static_cast<u32>(i) * kWrestlerStride);
        const s32 state = w.state();
        if (static_cast<u32>(state - 0x6E) < 2u) {
            if ((w.state_counter() & bit) != 0u) {
                return 0;
            }
        }
    }
    return 1;
}

// func_800EE640 (slots_on_cage_wall_mask)
// Bit mask of slots whose wrestler is present and on the cage wall (area bit 0x400). The
// wrestler count comes from register gp (r28).
s32 phys_slots_on_cage_wall_mask(void) {
    const s32 count = nm_slot_count();
    s32 mask = 0;
    for (s32 i = 0; i < count; ++i) {
        const auto w = nm::view::wrestler(kAddrWrestlers + static_cast<u32>(i) * kWrestlerStride);
        if (w.superstar() != nm::consts::Slots::kEmptySuperstar && (w.area_bits() & 0x400u) != 0u) {
            mask |= 1 << (i & 31);
        }
    }
    return mask;
}

// func_800F01B4 (cage_fall_file)
// Animation file for falling from the cage, depending on the wrestler's cage bits and counter.
s32 phys_cage_fall_file(P<void> wrestler) {
    const auto w = nm::view::wrestler(wrestler);
    if ((w.cage_bits() & 8u) == 0u) {
        return 0x323D;
    }
    return ((w.state_counter() & 1u) != 0u) ? 0x324C : 0x3248;
}

// func_800FBE54 (nearest_wall_kind_800_flag_8)
// 1 when the wrestler's nearest wall is of kind 0x800 and has flag 8 set.
s32 phys_nearest_wall_kind_800_flag_8(P<void> wrestler) {
    const auto wall = nm::view::WallRecordView(nm::view::wrestler(wrestler).nearest_wall());
    if (wall && (wall.kind() & 0x800u) != 0u) {
        return ((wall.flags() & 8u) != 0u) ? 1 : 0;
    }
    return 0;
}

// func_800FBE84 (nearest_wall_kind_400_flag_4)
// 1 when the wrestler's nearest wall is of kind 0x400 and has flag 4 set.
s32 phys_nearest_wall_kind_400_flag_4(P<void> wrestler) {
    const auto wall = nm::view::WallRecordView(nm::view::wrestler(wrestler).nearest_wall());
    if (wall && (wall.kind() & 0x400u) != 0u) {
        return ((wall.flags() & 4u) != 0u) ? 1 : 0;
    }
    return 0;
}

// func_800FD128 (body_point_ring_quadrant)
// Ring quadrant (0-3) containing the wrestler's body point, from the signs of body x and z.
s32 phys_body_point_ring_quadrant(P<void> wrestler) {
    const auto w = nm::view::wrestler(wrestler);
    const f32 bx = w.body_x();
    const f32 bz = w.body_z();
    if (bx > 0.0f) {
        return (bz > 0.0f) ? 0 : 1;
    }
    return (bz > 0.0f) ? 3 : 2;
}

// func_801202F4 (at_ropes_back_square)
// Test whether the wrestler is squared up against the ropes of their nearest wall, facing along
// or against the wall's reversed normal (which one depends on hit flag bit 25). On success
// stores the wall's quadrant as the wrestler's corner and returns 1.
s32 phys_at_ropes_back_square(P<void> wrestler) {
    const auto w = nm::view::wrestler(wrestler);
    const auto wall = nm::view::WallRecordView(w.nearest_wall());
    const f32 nx = wall.normal_x();
    const f32 nz = wall.normal_z();
    const s32 wall_ang = native_add_angles(native_angle_of_vector(nx, nz), 0x800);
    const s32 diff = native::math_iabs(
        native::math_angle_difference(wall_ang, w.facing()));
    const u32 bit25 = (static_cast<u32>(w.hit_flags()) >> 25) & 1u;
    if ((bit25 != 0u && diff < 0xE3) || (bit25 == 0u && diff >= 0x71D)) {
        w.corner() = static_cast<s16>(native::math_angle_quadrant(wall_ang));
        return 1;
    }
    return 0;
}

// func_8012C0D8 (keep_apart_during_move)
// Keep wrestlers from overlapping during a move: push with a soft factor while inside the move's
// window and a firmer one afterwards, flagging certain end poses for separation.
void phys_keep_apart_during_move(P<void> wrestler) {
    const s32 anim_frame = static_cast<s32>(nm::view::WrestlerView(wrestler).anim_frame());
    const s32 win_end = static_cast<s32>(nm::view::WrestlerView(wrestler).window_end_frame());
    s32 softness_bits;
    if (win_end >= anim_frame) {
        softness_bits = 0x40000000;
    } else {
        softness_bits = 0x40800000;
        const u8 end_pose = nm::view::WrestlerView(wrestler).end_pose();
        if (static_cast<u32>(end_pose - 0x14u) < 0x1Cu || end_pose == 2u) {
            nm::view::WrestlerView(wrestler).flags_8a() = static_cast<u16>(nm::view::WrestlerView(wrestler).flags_8a() | 0x6000u);
        }
    }
    native::gce_touch_and_push_worker(static_cast<s32>(wrestler.a), 0, nm_arg<f32>(softness_bits), 0, -1, 1);
}

// func_8012C884 (wall_hit_at_offset)
// Probe for a wall hit at a displaced position: move the wrestler by `offset`, run the wall
// push-out test in `mode`, move them back, and return the hit bits.
s32 phys_wall_hit_at_offset(s32 wrestler, s32 mode, s32 offset) {
    native::qcs_move_wrestler_by(wrestler, offset);
    const s32 hit = native::otf_push_out_of_walls_worker(wrestler, 0, 0, 1.0f, 0, 0, 0, 0, mode, 0);
    const nm::Vec3f off = native::math_read_vec3(static_cast<u32>(offset));
    native::qcs_move_wrestler_by_vec(wrestler, {-off.x, -off.y, -off.z});
    return hit & 0xFFFF;
}

// Native-vector overload of phys_collide_with_wall_records (no RDRAM scratch point/depth needed).
s32 phys_collide_with_wall_records_vec(s32 wall, const nm::Vec3f& pt, f32 radius, f32& out_penetration) {
    const u32 wall_u = static_cast<u32>(wall);
    const nm::Vec3f normal = native::math_read_vec3(wall_u + 0x18u);

    // Signed distance from the wall plane; reject points outside the radius or behind the wall.
    const nm::Vec3f corner0 = native::math_short_vec_to_float_native(P<void>(wall_u));
    const f32 proj = native::core_projection_along_native(corner0, normal, pt);
    const f32 pen = proj - radius;
    if (static_cast<f64>(pen) >= 0.0) return 0;

    const f64 r64 = static_cast<f64>(radius);
    if (r64 != 0.0 && -radius >= proj) return 0;

    // Project the point onto the plane, then accept if inside the quad or close to an end corner.
    const nm::Vec3f scaled = native::math_vec3_scale_native(normal, -proj);
    const nm::Vec3f proj_pt = native::math_vec3_add_native(pt, scaled);
    const f32 near_limit = static_cast<f32>(r64 * 0.98);

    const nm::Vec3f corners[4] = {
        corner0,
        native::math_short_vec_to_float_native(P<void>(wall_u + 0x6u)),
        native::math_short_vec_to_float_native(P<void>(wall_u + 0xCu)),
        native::math_short_vec_to_float_native(P<void>(wall_u + 0x12u)),
    };
    bool inside = (native::caa_point_in_wall_quad_native(corners, proj_pt) != 0);
    if (!inside) {
        if (native::math_distance_xz_native(corners[0], proj_pt) < near_limit) {
            inside = true;
        }
    }
    if (!inside) {
        if (native::math_distance_xz_native(corners[1], proj_pt) < near_limit) {
            inside = true;
        }
    }
    if (!inside) return 0;

    out_penetration = std::fabs(pen);
    return 1;
}

// func_8012D404 (collide_with_wall_records)
// Sphere-versus-wall test. Returns 1 and writes the penetration depth when `point` with the
// given radius crosses the wall plane within the wall's quad or near either end corner.
s32 phys_collide_with_wall_records(s32 wall, s32 point, f32 radius, P<f32> out_penetration) {
    const nm::Vec3f pt = native::math_read_vec3(static_cast<u32>(point));
    f32 pen = 0.0f;
    const s32 hit = phys_collide_with_wall_records_vec(wall, pt, radius, pen);
    if (hit) *out_penetration = pen;
    return hit;
}

// func_8012ED58 (wall_side_mask_for_direction)
// Wall side mask for a movement direction: 0x300 when nearly parallel to the reference axis,
// 0xC00 when nearly perpendicular, otherwise both (0xF00).
s32 phys_wall_side_mask_for_direction(s32 direction) {
    const f32 c = native::math_vec3_cos_between(P<void>(static_cast<u32>(direction)), P<void>(nm::addr::wall_side_mask_axis));
    const f64 mag = static_cast<f64>(std::fabs(c));
    s32 result = 0xF00;
    if (mag > 0.999390827) {
        result = 0x300;
    }
    if (mag < 0.034899496) {
        result = 0xC00;
    }
    return result;
}

// func_80137FD0 (mark_tag_man_apron_bits)
// In a tag match, update the tag flags that say whether an off-duty partner is standing on the
// apron (bit 8) or at the turnbuckle (bit 0x10), based on their state, area and phase.
void phys_mark_tag_man_apron_bits(P<void> wrestler) {
    if ((static_cast<u32>(nm::match_flags()) & nm::consts::MatchFlags::kTeamLow) == 0u) return;
    if ((nm::match_rules() & 0x40) != 0) return;
    const auto w = nm::view::wrestler(wrestler);
    if (w.partner_slot_c() == static_cast<s32>(w.slot())) return;

    const s32 state = w.state();
    const u16 area = w.area_bits();
    const s32 phase = w.phase();
    u8 new_bits = 0u;
    switch (state) {
    case static_cast<s32>(nm::consts::WrestlerStateId::kIdle):
        if ((area & 2u) != 0u) new_bits = 8u;
        break;
    case static_cast<s32>(nm::consts::WrestlerStateId::kRunning):
        if ((area & 2u) != 0u && phase < 4) new_bits = 8u;
        break;
    case 9:
        new_bits = 8u;
        break;
    case static_cast<s32>(nm::consts::WrestlerStateId::kTurnbuckle):
        if ((w.turnbuckle_bits() & 0xAu) != 0u) new_bits = 0x10u;
        break;
    case 0x1B:
        if (phase == 1 && (area & 2u) != 0u) new_bits = 8u;
        break;
    case 0x95:
        new_bits = (phase < 2) ? 8u : 0x10u;
        break;
    default:
        break;
    }
    w.tag_flags() = static_cast<u8>((w.tag_flags() & 0xE7u) | new_bits);
}

// func_801381E0 (at_own_tag_corner)
// 1 when the wrestler is at their own team's tag corner: either in the corner state at the
// team's corner, or on the apron past 20 units toward that corner on both axes.
s32 phys_at_own_tag_corner(P<void> wrestler) {
    const auto w = nm::view::wrestler(wrestler);
    const u16 area = w.area_bits();
    const u8 ctrl = w.control_flags();
    const bool side_flag = (ctrl & nm::consts::WrestlerFlags::ControlFlags::kSideSelect) != 0u;
    if ((area & nm::consts::WrestlerFlags::AreaBits::kBit0) != 0u &&
        w.state() == static_cast<s32>(nm::consts::WrestlerStateId::kTurnbuckle)) {
        const s16 expected_corner = side_flag ? 0 : 2;
        if (w.corner() == expected_corner) {
            return 1;
        }
    }
    if ((area & 2u) != 0u) {
        const f64 x = static_cast<f64>(w.x());
        const f64 z = static_cast<f64>(w.z());
        if (side_flag) {
            if (x > 20.0 && z > 20.0) return 1;
        } else {
            if (x < -20.0 && z < -20.0) return 1;
        }
    }
    return 0;
}

// func_801384E4 (set_corner_tag_states)
// Put a wrestler and their partner into the paired tag states (which gets which depends on a
// control flag), mark both busy, and optionally start both at phase 2.
void phys_set_corner_tag_states(P<void> wrestler, s32 partner, s32 skip_ahead) {
    const auto w = nm::view::wrestler(wrestler);
    const s32 state1 = ((w.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay) != 0u)
        ? 0x94
        : static_cast<s32>(nm::consts::WrestlerStateId::kTaggedInAtCorner);
    native::ama_set_wrestler_state(static_cast<s32>(w.addr()), state1);
    w.flags_80() = static_cast<u16>(w.flags_80() | 1u);

    const s32 state2 = ((w.control_flags() & nm::consts::WrestlerFlags::ControlFlags::kInPlay) != 0u)
        ? static_cast<s32>(nm::consts::WrestlerStateId::kTaggedInAtCorner)
        : 0x94;
    native::ama_set_wrestler_state(partner, state2);
    const auto p = nm::view::wrestler(partner);
    p.flags_80() = static_cast<u16>(p.flags_80() | 1u);
    p.flags_88() = static_cast<u16>(p.flags_88() | 2u);
    if (skip_ahead != 0) {
        w.phase() = 2;
        p.phase() = 2;
    }
}

// func_8013D9FC (apron_walk_not_blocked)
// 1 when the wrestler may keep walking along the apron: always if the tag partner may roam,
// otherwise only if the wall bit for their side is not set in the apron stick bits.
s32 phys_apron_walk_not_blocked(s32 wrestler) {
    if (native::glc_tag_man_may_roam(wrestler) != 0) {
        return 1;
    }
    const auto w = nm::view::wrestler(wrestler);
    const s32 zone = w.zone_index();
    u16 wall_mask = 0u;
    if ((static_cast<u16>(w.slot()) & 2u) != 0u) {
        if (zone == 0) wall_mask = 0x200u;
        else if (zone == 1) wall_mask = 0x400u;
    } else {
        if (zone == 2) wall_mask = 0x100u;
        else if (zone == 3) wall_mask = 0x800u;
    }
    return ((wall_mask & w.apron_stick_bits()) == 0u) ? 1 : 0;
}

// func_8013F8E4 (snap_to_apron_side)
// Snap a wrestler onto the apron side nearest their body point: set the zone and facing for
// that side and pin the position to the +/-265 line.
void phys_snap_to_apron_side(P<void> wrestler) {
    const auto w = nm::view::wrestler(wrestler);
    w.flags_88() = static_cast<u16>(w.flags_88() & 0xFFFEu);
    const s32 quad = native::math_quadrant_of_vector(w.field_ptr<void>(nm::field::Wrestler::body_x));
    w.zone_index() = quad;
    w.facing() = rd_s32(nm::addr::side_angles_2 + static_cast<u32>(quad * 4));
    w.x() = w.body_x();
    w.z() = w.body_z();
    switch (quad) {
    case 0: w.z() = 265.0f; break;
    case 1: w.x() = 265.0f; break;
    case 2: w.z() = -265.0f; break;
    case 3: w.x() = -265.0f; break;
    default: break;
    }
}

} // namespace native
