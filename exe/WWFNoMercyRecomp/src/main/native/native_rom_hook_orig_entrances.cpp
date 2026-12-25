// native_rom_hook_orig_entrances.cpp -- Clean native C++ original-tier implementations
// for the eight entrance-system hooks wrapped by native_entrances.cpp:
// menu/entrance camera application, entrance lighting, entrance camera shot selection,
// path point flag/coordinate readers, actor path stepping, and entrance actor phase
// state transitions (8 functions in namespace game::orig).

#include <cstdint>
#include <cstring>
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

namespace game {
namespace orig {

namespace {

// Reinterprets a single-precision float's raw IEEE-754 bit pattern as a 32-bit signed
// integer for camera helpers whose ABI accepts bit-packed float parameters.
inline s32 f32_bits(f32 value) {
    u32 bits = 0u;
    std::memcpy(&bits, &value, sizeof(bits));
    return static_cast<s32>(bits);
}

// Raw scene path waypoint table entry in RDRAM (x, z as s16 coordinates, u16 flags).
struct PathPointEntryView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    Ref<s16> x() const { return at<s16>(0x0); }
    Ref<s16> z() const { return at<s16>(0x2); }
    Ref<u16> flags() const { return at<u16>(0x4); }
};

// Decoded scene path waypoint buffer written by read_path_point (20 bytes:
// float x/y/z position at +0x0/+0x4/+0x8 and facing/flag bits as float at +0x10).
struct PathPointOutView : nm::view::ViewBase {
    using ViewBase::ViewBase;
    Ref<f32> x() const { return at<f32>(0x0); }
    Ref<f32> y() const { return at<f32>(0x4); }
    Ref<f32> z() const { return at<f32>(0x8); }
    Ref<f32> facing_flags() const { return at<f32>(0x10); }
};

}  // namespace

// Builds the front-end / entrance camera transform from the menu camera's position and
// Euler angles, optionally blends both orientation and look-at target toward the focus
// point when camera_focus_blend is active, and submits either a rolled plain view
// (when FOV is 33) or a 4:3 perspective projection and view (near 100, far 4000).
void apply_menu_camera(s32 camera) {
    f32 matrix[4][4];

    const nm::view::Vec3fView pos(nm::addr::menu_camera);
    const nm::view::Vec3fView angles(nm::addr::menu_camera_angles);
    auto& cam_mode = nm::state::tier1().camera_mode;
    f32 (&eye)[3] = cam_mode.menu_eye;
    f32 (&target)[3] = cam_mode.menu_target;
    const nm::view::Vec3fView kept_turn(nm::addr::menu_camera_kept_turn);
    const nm::view::Vec3fView angles_copy(nm::addr::menu_camera_angles_copy);

    native::math_gu_position_f_native(
        matrix,
        static_cast<f32>(angles.x()),
        static_cast<f32>(angles.y()),
        static_cast<f32>(angles.z()),
        1.0f,
        static_cast<f32>(pos.x()),
        static_cast<f32>(pos.y()),
        static_cast<f32>(pos.z()));
    f32 eye_x, eye_y, eye_z;
    native::math_mtx_transform_point_native(matrix, 0.0f, 0.0f, 0.0f, eye_x, eye_y, eye_z);
    eye[0] = eye_x;
    eye[1] = eye_y;
    eye[2] = eye_z;

    if (static_cast<s32>(nm::camera_focus_blend()) != 0) {
        f32 ahead_x, ahead_y, ahead_z;
        native::math_mtx_transform_point_native(matrix, 0.0f, 0.0f, 500.0f, ahead_x, ahead_y, ahead_z);
        native::agm_keep_turn_toward_point(
            P<void>(nm::addr::menu_camera_kept_turn),
            P<void>(nm::addr::menu_camera_focus),
            P<void>(nm::addr::menu_camera));
        native::math_gu_position_f_native(
            matrix,
            static_cast<f32>(kept_turn.x()),
            static_cast<f32>(kept_turn.y()),
            static_cast<f32>(kept_turn.z()),
            1.0f,
            eye[0],
            eye[1],
            eye[2]);
        f32 focus_x, focus_y, focus_z;
        native::math_mtx_transform_point_native(matrix, 0.0f, 0.0f, 500.0f, focus_x, focus_y, focus_z);

        const f32 kept_x = kept_turn.x();
        const f32 kept_y = kept_turn.y();
        const f32 kept_z = kept_turn.z();
        const f32 ang_x = angles.x();
        const f32 ang_y = angles.y();
        const f32 ang_z = angles.z();
        const f32 blend_f = static_cast<f32>(static_cast<s32>(nm::camera_focus_blend()));

        angles.x() = kept_x;
        angles.y() = kept_y;
        angles.z() = kept_z;

        angles_copy.x() = ang_x + ((kept_x - ang_x) * blend_f * 0.00390625f);
        angles_copy.y() = ang_y + ((kept_y - ang_y) * blend_f * 0.00390625f);
        angles_copy.z() = ang_z + ((kept_z - ang_z) * blend_f * 0.00390625f);

        target[0] = ahead_x + ((focus_x - ahead_x) * blend_f * 0.00390625f);
        target[1] = ahead_y + ((focus_y - ahead_y) * blend_f * 0.00390625f);
        target[2] = ahead_z + ((focus_z - ahead_z) * blend_f * 0.00390625f);
    } else {
        angles_copy.x() = static_cast<f32>(angles.x());
        angles_copy.y() = static_cast<f32>(angles.y());
        angles_copy.z() = static_cast<f32>(angles.z());
        f32 target_x, target_y, target_z;
        native::math_mtx_transform_point_native(matrix, 0.0f, 0.0f, 500.0f, target_x, target_y, target_z);
        target[0] = target_x;
        target[1] = target_y;
        target[2] = target_z;
    }

    const s32 fov = static_cast<s32>(nm::menu_camera_fov());
    if (fov == 0x21) {
        const f32 roll_rad = static_cast<f32>(
            static_cast<f64>(static_cast<f32>(nm::menu_camera_angle_3())) *
            static_cast<f64>(nm::f64_0p01745327777777778()));
        native::cam_set_view_rolled_plain(
            camera,
            f32_bits(roll_rad),
            f32_bits(eye[0]),
            f32_bits(eye[1]),
            f32_bits(eye[2]),
            f32_bits(target[0]),
            f32_bits(target[1]),
            f32_bits(target[2]));
        return;
    }

    native::cam_set_projection_and_view(
        camera,
        f32_bits(static_cast<f32>(fov)),
        static_cast<s32>(0x3FAAAAABu),  // 4.0f / 3.0f
        f32_bits(100.0f),
        f32_bits(4000.0f),
        f32_bits(1.0f),
        f32_bits(eye[0]),
        f32_bits(eye[1]),
        f32_bits(eye[2]),
        f32_bits(target[0]),
        f32_bits(target[1]),
        f32_bits(target[2]));
}

// Advances one frame of the active entrant's entrance lighting according to the light
// mode nibble (bits 8..11) returned by superstar_entrance_effects: drives strobes,
// multi-colour cycles, random flash pulses, and static ambient tints via ease_light_colour
// and add_light_colour.
void step_entrance_lighting(void) {
    const u32 entrant_off = static_cast<u32>(static_cast<s32>(nm::entering_entrant()) * 4);
    const s32 superstar = nm::ref<s32>(nm::addr::match_slot_superstars + entrant_off);
    const s32 costume = nm::ref<s32>(nm::addr::match_slot_costumes + entrant_off);
    const s32 light_kind = native::media_entrance_fx(superstar, costume) & 0xF00;
    const s32 timer = static_cast<s32>(nm::front_end_timer());

    s32 r = 0x80;
    s32 g = 0x80;
    s32 b = 0x80;
    s32 step = 0x10;

    switch (light_kind) {
    case 0x100: {
        const s32 phase = (timer / 15) % 4;
        if (phase >= 0 && phase < 2) {
            r = 0x20;
            g = 0x40;
            b = 0x80;
        } else {
            r = 0x80;
            g = 0x80;
            b = 0x80;
        }
        step = 2;
        break;
    }
    case 0x200: {
        const s32 phase = (timer / 15) % 5;
        switch (phase) {
        case 0:
            r = 0x80;
            g = 0x40;
            b = 0x40;
            break;
        case 1:
            r = 0x80;
            g = 0x80;
            b = 0x40;
            break;
        case 2:
            r = 0x80;
            g = 0x40;
            b = 0x80;
            break;
        case 3:
            r = 0x40;
            g = 0x80;
            b = 0x40;
            break;
        default:
            r = 0x40;
            g = 0x40;
            b = 0x80;
            break;
        }
        step = 0x100;
        break;
    }
    case 0x300: {
        const s32 phase = (timer / 9) % 3;
        if (phase == 0) {
            r = 0x80;
            g = 0x40;
            b = 0x40;
        } else if (phase == 1) {
            r = 0x40;
            g = 0x80;
            b = 0x40;
        } else {
            r = 0x40;
            g = 0x40;
            b = 0x80;
        }
        step = 0x100;
        break;
    }
    case 0x400: {
        r = 0x80;
        g = 0x80;
        b = 0x80;
        step = 0x10;
        const s32 random = native::math_next_random();
        if (random == ((random / 10) * 10)) {
            native::cam_add_light_colour(0x20, 0x20, 0x20);
        }
        break;
    }
    case 0x500:
        r = 0x60;
        g = 0x20;
        b = 0x20;
        step = 0x10;
        break;
    case 0x600:
        r = 0x80;
        g = 0x40;
        b = 0x20;
        step = 0x10;
        break;
    case 0x700:
        if ((timer & 0x1F) != 0) {
            r = 0x20;
            g = 0x40;
            b = 0x80;
        } else {
            r = 0xC0;
            g = 0xC0;
            b = 0xC0;
        }
        step = 8;
        break;
    case 0x800:
        r = 0x40;
        g = 0x80;
        b = 0x40;
        step = 8;
        break;
    case 0x900:
        r = 0x50;
        g = 0x50;
        b = 0x50;
        step = 8;
        break;
    case 0xA00:
        r = 0x60;
        g = 0x60;
        b = 0x80;
        step = 8;
        break;
    case 0xB00:
        r = 0x60;
        g = 0x40;
        b = 0x80;
        step = 8;
        break;
    case 0xC00:
        r = ((timer & 0x20) != 0) ? 0x80 : 0x40;
        g = 0x40;
        b = 0x80;
        step = 8;
        break;
    case 0xD00:
        r = 0x80;
        g = 0x60;
        b = 0x60;
        step = 8;
        break;
    case 0xE00:
        if ((timer & 0x1F) != 0) {
            r = 0x40;
            g = 0x60;
            b = 0x80;
        } else {
            r = 0x80;
            g = 0xC0;
            b = 0xA0;
        }
        step = 8;
        break;
    case 0xF00: {
        const s32 phase = (timer / 15) % 4;
        if (phase >= 0 && phase < 2) {
            r = 0x80;
            g = 0x40;
            b = 0x40;
            step = 8;
        } else {
            r = 0x80;
            g = 0x80;
            b = 0x80;
            step = 2;
        }
        break;
    }
    default:
        r = 0x80;
        g = 0x80;
        b = 0x80;
        step = 0x10;
        break;
    }

    if (step > 0) {
        native::cam_ease_light_colour(r, g, b, step);
    }
}

// Triggers entrance camera moves whenever the leading entrance phase changes: dispatches
// custom camera pages (0x29..0x31) during phases 9, 12, 13-14 (after timer 0x181), and 15
// for the six superstars with bespoke paths, and otherwise selects standard walk-path
// camera moves from page 0 to 0xF/0x10/0x11 (phase < 4) or 0x12 (phase >= 4).
void pick_entrance_camera_shots(void) {
    (void)native::util_always_zero_800DD668();

    const s32 lead_phase = static_cast<s32>(nm::scene_men_count());
    switch (lead_phase) {
    case 9: {
        if (static_cast<s32>(nm::entrance_shot_phase()) == lead_phase) {
            return;
        }
        const u32 entrant_off = static_cast<u32>(static_cast<s32>(nm::entering_entrant()) * 4);
        const s32 superstar = nm::ref<s32>(nm::addr::match_slot_superstars + entrant_off);
        nm::entrance_shot_phase() = lead_phase;

        s32 from_page = 0;
        s32 to_page = 0;
        switch (superstar) {
        case 0x001:
            from_page = 0x2C;
            to_page = 0x30;
            break;
        case 0x101:
            from_page = 0x2D;
            to_page = 0x2F;
            break;
        case 0x201:
        case 0x302:
        case 0x401:
            from_page = 0x2B;
            to_page = 0x29;
            break;
        case 0x303:
            from_page = 0x2A;
            to_page = 0x29;
            break;
        default:
            return;
        }
        native::cam_start_menu_move(from_page, to_page);
        break;
    }
    case 10:
    case 11:
        return;
    case 12: {
        if (static_cast<s32>(nm::entrance_shot_phase()) == lead_phase) {
            break;
        }
        const u32 entrant_off = static_cast<u32>(static_cast<s32>(nm::entering_entrant()) * 4);
        const s32 superstar = nm::ref<s32>(nm::addr::match_slot_superstars + entrant_off);
        nm::entrance_shot_phase() = lead_phase;

        s32 from_page = 0;
        s32 to_page = 0;
        switch (superstar) {
        case 0x201:
        case 0x401:
            from_page = 0x2B;
            to_page = 0x2E;
            break;
        case 0x302:
            from_page = 0x2A;
            to_page = 0x30;
            break;
        case 0x303:
            from_page = 0x2A;
            to_page = 0x2E;
            break;
        default:
            return;
        }
        native::cam_start_menu_move(from_page, to_page);
        break;
    }
    case 13:
    case 14: {
        const u32 entrant_off = static_cast<u32>(static_cast<s32>(nm::entering_entrant()) * 4);
        if (static_cast<s32>(nm::entrance_shot_phase()) != lead_phase &&
            nm::ref<s32>(nm::addr::match_slot_superstars + entrant_off) == 0x302 &&
            static_cast<s32>(nm::front_end_timer()) >= 0x181) {
            native::cam_start_menu_move(0x2A, 0x31);
            nm::entrance_shot_phase() = static_cast<s32>(nm::scene_men_count());
            return;
        }
        break;
    }
    case 15: {
        if (static_cast<s32>(nm::entrance_shot_phase()) == lead_phase) {
            break;
        }
        const u32 entrant_off = static_cast<u32>(static_cast<s32>(nm::entering_entrant()) * 4);
        const s32 superstar = nm::ref<s32>(nm::addr::match_slot_superstars + entrant_off);
        nm::entrance_shot_phase() = lead_phase;
        if (superstar == 0x001) {
            native::cam_start_menu_move(0x2C, 0x31);
        }
        break;
    }
    default:
        if (lead_phase >= 4) {
            if (static_cast<s32>(nm::entrance_shot_phase()) != 4) {
                const s32 path = static_cast<s32>(nm::entrance_walk_path());
                nm::entrance_shot_phase() = 4;
                if (path == 0xA || path == 0xB || path == 0x14 || path == 0x16) {
                    native::cam_start_menu_move(0, 0x12);
                }
            }
        } else if (static_cast<s32>(nm::entrance_shot_phase()) != 3) {
            const s32 path = static_cast<s32>(nm::entrance_walk_path());
            nm::entrance_shot_phase() = 3;
            s32 to_page = 0x11;
            if (path == 0xA || path == 0x14) {
                to_page = 0xF;
            } else if (path == 0xB || path == 0x16) {
                to_page = 0x10;
            }
            native::cam_start_menu_move(0, to_page);
        }
        break;
    }
}

// Returns the low flag nibble (flags & 0xF) of waypoint `point` on scene path `path`.
s32 path_point_low_flags(s32 path, s32 point) {
    const PathPointEntryView entry(native::scene_path_point(path, point));
    return static_cast<s32>(static_cast<u16>(entry.flags()) & 0xFu);
}

// Returns the high flag nibble (flags & 0xF0) of waypoint `point` on scene path `path`.
s32 path_point_high_flags(s32 path, s32 point) {
    const PathPointEntryView entry(native::scene_path_point(path, point));
    return static_cast<s32>(static_cast<u16>(entry.flags()) & 0xF0u);
}

// Decodes waypoint `point` of scene path `path` into `out` (x/z floats, y = -400 when
// flag 0x10 is set else 0, +0x10 = flags & 0xFC0 as float) and returns (flags & 0xF) * 4.
s32 read_path_point(s32 path, s32 point, P<void> out) {
    const PathPointEntryView entry(native::scene_path_point(path, point));
    const PathPointOutView dst(out);
    const u16 flags = entry.flags();

    dst.x() = static_cast<f32>(static_cast<s16>(entry.x()));
    dst.z() = static_cast<f32>(static_cast<s16>(entry.z()));
    dst.y() = ((flags & 0x10u) != 0u) ? -400.0f : 0.0f;
    dst.facing_flags() = static_cast<f32>(static_cast<u32>(flags & 0xFC0u));
    return static_cast<s32>(flags & 0xFu) * 4;
}

// Advances scene actor `actor` along its assigned entrance walk path: snaps to waypoint 0
// and faces waypoint 1 initially, then turns toward and steps toward subsequent waypoints
// at either 0xC (for animation 0x2E3F) or the entrance style speed, aligning facing on
// 0x80-flagged points before advancing the waypoint/phase, and updates floor height in
// actor mode -10. Returns the distance stepped this frame.
s32 step_actor_along_path(s32 actor) {
    const nm::view::SceneActorView rec = nm::view::SceneActorView(nm::scene_actors())[actor];

    u32 speed = 0xCu;
    if (static_cast<s16>(rec.wanted_animation()) != 0x2E3F) {
        speed = static_cast<u32>(static_cast<u8>(nm::entrance_style_speed_byte())) >> 5;
    }

    const u32 actor_off = static_cast<u32>(actor) * 4u;
    const s32 walk_path = nm::ref<s32>(nm::addr::entrance_walk_path + actor_off);
    if (walk_path < 0) {
        return 0;
    }

    nm::PathPoint pt{};
    f32 matrix[4][4];

    s32 arrived = 0;
    const s32 point_phase = native::entrances_read_path_point_native(
        walk_path,
        nm::ref<s32>(nm::addr::preview_man_animation + actor_off),
        pt);
    s32 step = 0;

    if (nm::ref<s32>(nm::addr::preview_man_animation + actor_off) == 0) {
        rec.x() = static_cast<f32>(LIFT_TRUNC_W_S(pt.x));
        rec.z() = static_cast<f32>(LIFT_TRUNC_W_S(pt.z));
        rec.y() = static_cast<f32>(LIFT_TRUNC_W_S(pt.y));
        rec.facing() = LIFT_TRUNC_W_S(pt.facing_flags) & 0xF00;

        const s32 next_point = nm::ref<s32>(nm::addr::preview_man_animation + actor_off) + 1;
        nm::ref<s32>(nm::addr::preview_man_animation + actor_off) = next_point;
        native::entrances_read_path_point_native(
            nm::ref<s32>(nm::addr::entrance_walk_path + actor_off),
            next_point,
            pt);

        const s32 dx = LIFT_TRUNC_W_S(pt.x - static_cast<f32>(rec.x()));
        const s32 dz = LIFT_TRUNC_W_S(pt.z - static_cast<f32>(rec.z()));
        const s32 next_facing = native::glc_integer_atan2(dx, dz);
        if (next_facing >= 0) {
            rec.facing() = next_facing;
        }
    } else {
        const s32 cur_phase = nm::ref<s32>(nm::addr::entrance_actor_phases + actor_off);
        if (cur_phase >= point_phase || cur_phase < (point_phase - 3)) {
            s32 dy = LIFT_TRUNC_W_S(pt.y - static_cast<f32>(rec.y()));
            const s32 dx = LIFT_TRUNC_W_S(pt.x - static_cast<f32>(rec.x()));
            const s32 dz = LIFT_TRUNC_W_S(pt.z - static_cast<f32>(rec.z()));
            const s32 target_angle = native::glc_integer_atan2(dx, dz);

            s32 move_angle = 0;
            if (static_cast<s32>(nm::actor_mode()) == -4 && dy != 0) {
                if (dy < -4) {
                    dy = -4;
                } else if (dy >= 5) {
                    dy = 4;
                }
                move_angle = static_cast<s32>(rec.facing());
            } else if (target_angle >= 0) {
                const f32 dist = native::math_sqrtf(static_cast<f32>((dx * dx) + (dz * dz)));
                step = LIFT_TRUNC_W_S(dist);
                if (step < static_cast<s32>(speed)) {
                    // Already within arrival radius: snap cleanly onto the waypoint and stop translating
                    // so multi-frame in-place turns (0x80 waypoints like The Rock's Corner 1 -> Corner 2
                    // transition) never step past the waypoint and bounce back into arrived = 0!
                    arrived = 1;
                    step = 0;
                    rec.x() = static_cast<f32>(pt.x);
                    rec.z() = static_cast<f32>(pt.z);
                    move_angle = static_cast<s32>(rec.facing());
                } else {
                    if (static_cast<s32>(speed) < step) {
                        step = static_cast<s32>(speed);
                    }
                    const s32 pre_delta = ((target_angle - static_cast<s32>(rec.facing()) + 0x800) & 0xFFF) - 0x800;
                    const s32 abs_pre = (pre_delta < 0) ? -pre_delta : pre_delta;
                    // When the waypoint is >90 deg behind the actor, turn in place instead of stepping
                    // perpendicular along turned + ang_delta / 2 (prevents antipodal zig-zag limit cycles).
                    if (abs_pre > 0x400) {
                        const s32 turned = native::math_turn_angle_toward_by(
                            static_cast<s32>(rec.facing()), target_angle, 0x80);
                        rec.facing() = turned;
                        step = 0;
                        move_angle = turned;
                    } else {
                        const s32 turned = native::math_turn_angle_toward_by(
                            static_cast<s32>(rec.facing()), target_angle, 0x40);
                        rec.facing() = turned;
                        // Signed 12-bit modular midpoint: avoids wrapping across 0x000/0x1000 to 0x800 (180-deg spin!).
                        const s32 ang_delta = ((target_angle - turned + 0x800) & 0xFFF) - 0x800;
                        move_angle = (turned + (ang_delta / 2)) & 0xFFF;
                    }
                }
            } else {
                arrived = 1;
                move_angle = static_cast<s32>(rec.facing());
            }

            const f32 heading_deg = static_cast<f32>(
                static_cast<f64>(move_angle) * static_cast<f64>(nm::f64_0p087890625_3()));
            native::math_gu_position_f_native(
                matrix,
                0.0f,
                heading_deg,
                0.0f,
                1.0f,
                static_cast<f32>(rec.x()),
                static_cast<f32>(rec.y()),
                static_cast<f32>(rec.z()));
            f32 nx = 0.0f;
            f32 ny = 0.0f;
            f32 nz = 0.0f;
            native::math_mtx_transform_point_native(
                matrix,
                0.0f,
                static_cast<f32>(dy),
                static_cast<f32>(step),
                nx,
                ny,
                nz);
            rec.x() = nx;
            rec.y() = ny;
            rec.z() = nz;

            if (arrived != 0) {
                bool advance_waypoint = true;
                if ((LIFT_TRUNC_W_S(pt.facing_flags) & 0x80) != 0) {
                    if (static_cast<s16>(rec.wanted_animation()) == 0x2E3F) {
                        rec.wanted_animation() = static_cast<s16>(((actor & 1) != 0) ? 0x31C1 : 0xE1);
                    }
                    const s32 target_facing = LIFT_TRUNC_W_S(pt.facing_flags) & 0xF00;
                    const s32 turned = native::math_turn_angle_toward_by(
                        static_cast<s32>(rec.facing()), target_facing, 0x80);
                    rec.facing() = turned;
                    advance_waypoint = (turned == target_facing);
                }

                if (advance_waypoint) {
                    const s32 phase_now = nm::ref<s32>(nm::addr::entrance_actor_phases + actor_off);
                    const s32 phase_floor = point_phase - 3;
                    if (phase_now >= point_phase) {
                        nm::ref<s32>(nm::addr::preview_man_animation + actor_off) += 1;
                    } else if (phase_now < phase_floor) {
                        nm::ref<s32>(nm::addr::entrance_actor_phases + actor_off) = phase_floor;
                    }
                }
            }
        }
    }

    if (static_cast<s32>(nm::actor_mode()) == -0xA) {
        native::sls_set_floor_height_at(
            rec.field_ptr<void>(nm::field::SceneActor::x),
            nm::ref<s32>(nm::addr::entrance_walk_path + actor_off));
    }
    return step;
}

// Steps entrance actor `actor` through its animation and path-sync phase state machine
// (phases 1, 5, and 9..15): selects ring-entry, apron, and taunt animations based on
// current frame completion, entrance style bits, partner sync flags (0x400 / 0x800 in
// entrance_walk_path), and next-waypoint low/high path flags.
void step_entrance_actor_phases(s32 actor, P<void> record) {
    const nm::view::SceneActorView rec(record);
    const u32 actor_off = static_cast<u32>(actor) * 4u;
    const u32 partner_off = static_cast<u32>(actor ^ 1) * 4u;

    rec.anim_change() = 2;
    const s32 phase = nm::ref<s32>(nm::addr::entrance_actor_phases + actor_off);

    switch (phase) {
    case 1:
    case 5:
        nm::ref<s32>(nm::addr::entrance_actor_phases + actor_off) += 3;
        return;

    case 9:
        if (static_cast<s16>(rec.wanted_animation()) == 0x2F57) {
            const s32 cur_frame = static_cast<s16>(rec.frame());
            const s32 anim_len = static_cast<s16>(rec.length());
            rec.anim_change() = 0;
            if (anim_len < cur_frame) {
                rec.wanted_animation() = 0x2F58;
                nm::ref<s32>(nm::addr::entrance_actor_phases + actor_off) += 1;
                return;
            }
        } else {
            rec.wanted_animation() = 0x2F57;
            return;
        }
        break;

    case 10:
        if (static_cast<s16>(rec.wanted_animation()) == 0x2DE1 &&
            static_cast<s16>(rec.frame()) >= 0xA) {
            rec.frame() = static_cast<s16>(rec.length());
        }
        if (static_cast<s16>(rec.frame()) >= static_cast<s16>(rec.length())) {
            const s32 wanted = static_cast<s16>(rec.wanted_animation());
            if (wanted == 0x2F58) {
                rec.anim_change() = 0;
                native::wh_place_actor_at_wrestler(actor, -1);
                rec.wanted_animation() = 0x2DE1;
                return;
            }
            s16 next_anim = 0x2F5A;
            if (wanted != 0xE2 && (static_cast<s32>(nm::entrance_style()) & 0xF0) != 0) {
                nm::ref<s32>(nm::addr::entrance_walk_path + actor_off) |= 0x800;
                next_anim = 0xE2;
            }
            rec.wanted_animation() = next_anim;
            nm::ref<s32>(nm::addr::entrance_actor_phases + actor_off) += 1;
            return;
        }
        break;

    case 11: {
        const s32 wanted = static_cast<s16>(rec.wanted_animation());
        if (wanted != 0x2DE1 && static_cast<s16>(rec.frame()) >= static_cast<s16>(rec.length())) {
            if (wanted == -8) {
                nm::ref<s32>(nm::addr::entrance_walk_path + actor_off) |= 0x400;
                rec.wanted_animation() = 0x2F5A;
                return;
            }
            if (wanted == 0xE2) {
                if ((static_cast<u16>(rec.move_flags()) & 1u) != 0u) {
                    rec.anim_change() = 0;
                    rec.wanted_animation() = -8;
                    return;
                }
                if ((static_cast<s32>(nm::entrance_style()) & 0xF0) == 0x70) {
                    rec.wanted_animation() = 0xE1;
                    nm::ref<s32>(nm::addr::entrance_actor_phases + actor_off) = 0xF;
                    native::wh_place_actor_at_wrestler(actor, -1);
                    nm::ref<s32>(nm::addr::entrance_walk_path + actor_off) =
                        (nm::ref<s32>(nm::addr::entrance_walk_path + actor_off) & 0xFF00) | 9;
                    nm::ref<s32>(nm::addr::preview_man_animation + actor_off) = 1;
                    rec.anim_change() = 0;
                    rec.frame() = 0;
                    return;
                }
                rec.wanted_animation() = 0x2F5A;
                nm::ref<s32>(nm::addr::entrance_walk_path + actor_off) |= 0x400;
                native::wh_place_actor_at_wrestler(actor, -1);
                return;
            }
            rec.anim_change() = 0;
            nm::ref<s32>(nm::addr::entrance_actor_phases + actor_off) += 1;
            native::wh_place_actor_at_wrestler(actor, -1);
            nm::ref<s32>(nm::addr::entrance_walk_path + actor_off) =
                (nm::ref<s32>(nm::addr::entrance_walk_path + actor_off) & 0xFF00) | 9;
            nm::ref<s32>(nm::addr::preview_man_animation + actor_off) = 1;
            rec.anim_change() = 0;
            rec.wanted_animation() = -9;
            rec.frame() = 0;
            return;
        }
        break;
    }

    case 12:
        if ((nm::ref<s32>(nm::addr::entrance_walk_path + actor_off) & 0x400) != 0) {
            nm::ref<s32>(nm::addr::entrance_actor_phases + actor_off) = 0xF;
            return;
        }
        rec.wanted_animation() = static_cast<s16>(((actor & 1) != 0) ? 0x31C1 : 0xE1);
        return;

    case 13:
        if (native::cam_move_menu(-1, -1) == 0) {
            const s32 cur_point = nm::ref<s32>(nm::addr::preview_man_animation + actor_off);
            const s32 path = nm::ref<s32>(nm::addr::entrance_walk_path + actor_off);
            if (native::entrances_path_low_flags(path, cur_point + 1) == 7) {
                nm::ref<s32>(nm::addr::entrance_actor_phases + actor_off) = 0xF;
                rec.wanted_animation() = -5;
                rec.frame() = 0;
                return;
            }
            nm::ref<s32>(nm::addr::entrance_walk_path + actor_off) |= 0x800;
            const s32 partner_path = nm::ref<s32>(nm::addr::entrance_walk_path + partner_off);
            rec.wanted_animation() = static_cast<s16>(((partner_path & 0x800) != 0) ? 0xE2 : -5);
            nm::ref<s32>(nm::addr::entrance_actor_phases + actor_off) += 1;
            return;
        }
        break;

    case 14: {
        const s32 wanted = static_cast<s16>(rec.wanted_animation());
        if (wanted == -5) {
            if ((nm::ref<s32>(nm::addr::entrance_walk_path + partner_off) & 0x800) != 0) {
                rec.wanted_animation() = 0xE2;
                return;
            }
        } else if (static_cast<s16>(rec.frame()) >= static_cast<s16>(rec.length())) {
            if (wanted == 0xE2 && (static_cast<u16>(rec.move_flags()) & 1u) != 0u) {
                rec.anim_change() = 0;
                rec.wanted_animation() = -8;
                return;
            }
            const s32 high_flags = native::entrances_path_high_flags(
                nm::ref<s32>(nm::addr::entrance_walk_path + actor_off),
                nm::ref<s32>(nm::addr::preview_man_animation + actor_off) + 1);
            if ((high_flags & 0x40) != 0) {
                nm::ref<s32>(nm::addr::preview_man_animation + actor_off) += 1;
                nm::ref<s32>(nm::addr::entrance_actor_phases + actor_off) = 0xC;
                rec.wanted_animation() = static_cast<s16>(((actor & 1) != 0) ? 0x31C1 : 0xE1);
                return;
            }
            nm::ref<s32>(nm::addr::entrance_walk_path + actor_off) |= 0x400;
            native::wh_place_actor_at_wrestler(actor, -1);
            rec.anim_change() = 0;
            rec.wanted_animation() = -9;
            rec.frame() = 0;
            nm::ref<s32>(nm::addr::entrance_actor_phases + actor_off) += 1;
            return;
        }
        break;
    }

    case 15:
        rec.wanted_animation() = -5;
        return;

    default:
        rec.wanted_animation() = static_cast<s16>(((actor & 1) != 0) ? 0x31C1 : 0xE1);
        return;
    }
}

}  // namespace orig
}  // namespace game
