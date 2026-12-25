// native_rom_camera.cpp -- Clean native C++ camera, view/projection, menu camera paths,
// edit camera, and scene/actor lighting subsystem (Batch 58: 47 functions).

//
// Groups, in file order:
//   - small accessors (camera mode, eye/target readers, light vector);
//   - view builders that write eye/target and rebuild the perspective + look-at matrices;
//   - the front-end "menu camera": six animated channels (position + angles) driven along
//     per-page paths, with forward/reverse moves between pages;
//   - scene, bone and actor lighting helpers and camera-facing effect particles;
//   - the edit-mode orbit camera and its three-entry history.
// Float arguments that the original passed in integer registers arrive here as raw s32 bit patterns.
#include <cstdint>
#include "lift_call.h"
#include "nm_show_opening.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_constants.h"
#include "nm_globals.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "native_direct_call.h"
#include "native_story_scene_slots.h"

extern "C" {
void func_80001580(uint8_t* rdram, recomp_context* ctx); // set_camera_matrix
}

namespace {

// Camera globals

// Ring / scene / arena globals
constexpr u32 kAddrArenaFlareBones = nm::addr::arena_light_flare_bones;       // 12 x 0xDC

// Menu camera globals

// Effect particles & wrestlers
constexpr u32 kAddrEffectParticles = nm::addr::effect_particles;
constexpr u32 kEffectParticleStride = 0x178u;
constexpr u32 kAddrWrestlers = nm::addr::wrestler_records;
constexpr u32 kWrestlerStride = nm::consts::RecordSize::kWrestler;

// Edit camera globals

// Reinterpret a raw 32-bit pattern as a float (no numeric conversion).
inline f32 bits_to_f32(u32 bits) { return __builtin_bit_cast(f32, bits); }
// Raw 32-bit pattern of a float.
inline u32 f32_to_bits(f32 v) { return __builtin_bit_cast(u32, v); }
// Raw bit pattern of a float as a signed word, for storing floats through s32 parameters.
inline s32 f32_to_s32(f32 v) { return static_cast<s32>(f32_to_bits(v)); }

// Cosine through the game's own math routine, so results match the original exactly.
inline f32 native_cosf(f32 angle) {
    return native::math_cosf(angle);
}

// Store the camera eye and target (raw float bit patterns) in the global camera variables.
inline void write_camera_eye_target(s32 eye_x, s32 eye_y, s32 eye_z,
                                    s32 target_x, s32 target_y, s32 target_z) {
    nm::camera_eye_x() = bits_to_f32(static_cast<u32>(eye_x));
    nm::camera_eye_y() = bits_to_f32(static_cast<u32>(eye_y));
    nm::camera_eye_z() = bits_to_f32(static_cast<u32>(eye_z));
    nm::camera_target_x() = bits_to_f32(static_cast<u32>(target_x));
    nm::camera_target_y() = bits_to_f32(static_cast<u32>(target_y));
    nm::camera_target_z() = bits_to_f32(static_cast<u32>(target_z));
}

} // namespace

namespace native {

// func_800015A4 (set_camera_persp_norm)
// Store the perspective normalisation value in a camera record (16-bit word at offset 4).
void cam_set_persp_norm(P<void> camera, s32 persp_norm) {
    nm::view::ResultRecordView(camera.a).word_4() = static_cast<s16>(persp_norm);
}

// func_800015AC (empty_800015AC)
// Empty stub kept for address traceability; the original function did nothing.
void cam_empty_800015AC(void) {
}

// func_8000E6C0 (set_three_words)
// Write three consecutive words (x, y, z) at `target`.
void cam_set_three_words(P<void> target, s32 x, s32 y, s32 z) {
    const auto v = nm::view::Vec3iView(target);
    v.x() = x;
    v.y() = y;
    v.z() = z;
}

// func_80023234 (ring_side_faces_camera)
// Table lookup: whether ring side (0-3) currently faces the camera.
s32 cam_ring_side_faces_camera(s32 side) {
    return nm::ptr<s32>(nm::addr::ring_side_faces_camera_table)[side & 3];
}

// func_800E4B48 (set_camera_mode)
// Set the global camera mode.
void cam_set_mode(s32 mode) {
    nm::camera_mode() = static_cast<s16>(mode);
}

// func_800E4B54 (camera_mode)
// Return the global camera mode.
s32 cam_get_mode(void) {
    return static_cast<s32>(nm::camera_mode());
}

// func_8010D97C (anim_camera_height_offset)
// Camera height offset for a scene animation, selected by two flag bits of that animation.
s32 cam_anim_height_offset(s32 anim) {
    const u16 flags = nm::ref<u16>(nm::addr::scene_animation_flags + static_cast<u32>(anim * 4));
    const u32 idx = static_cast<u32>((flags >> 11) & 6u);
    return static_cast<s32>(static_cast<s16>(nm::ref<s16>(nm::addr::scene_anim_camera_height_offsets + idx)));
}

// func_8000E670 (read_camera_eye)
// Return the current camera eye position, or copy it into three float outputs.
nm::Vec3f cam_read_eye_native(void) {
    return nm::Vec3f{ nm::camera_eye_x(), nm::camera_eye_y(), nm::camera_eye_z() };
}

void cam_read_eye(P<f32> x, P<f32> y, P<f32> z) {
    const nm::Vec3f eye = cam_read_eye_native();
    *x = eye.x;
    *y = eye.y;
    *z = eye.z;
}

// func_8000E698 (read_camera_target)
// Return the current camera target position, or copy it into three float outputs.
nm::Vec3f cam_read_target_native(void) {
    return nm::Vec3f{ nm::camera_target_x(), nm::camera_target_y(), nm::camera_target_z() };
}

void cam_read_target(P<f32> x, P<f32> y, P<f32> z) {
    const nm::Vec3f tgt = cam_read_target_native();
    *x = tgt.x;
    *y = tgt.y;
    *z = tgt.z;
}

// func_800E20C4 (position_at_menu_camera_target)
// Build an unrotated, unit-scale matrix translated to the menu camera's target point.
void cam_position_at_menu_target(s32 float_matrix) {
    const auto& tgt = nm::state::tier1().camera_mode.menu_target;
    native::math_gu_position_f(
        P<void>(static_cast<u32>(float_matrix)),
        0.0f, 0.0f, 0.0f, 1.0f,
        tgt[0], tgt[1], tgt[2]);
}

// func_800E2784 (set_light_vector)
// Set a light direction vector; simply stores the three components at `vector`.
void cam_set_light_vector(s32 vector, s32 x, s32 y, s32 z) {
    cam_set_three_words(P<void>(static_cast<u32>(vector)), x, y, z);
}

// func_8000E098 (set_camera_view)
// Aim a camera with the standard lens (33 degree FOV, 4:3, near 16, far 8192): stores the eye and
// target, rebuilds the perspective and look-at matrices, and records the perspective norm in `camera`.
void cam_set_view(s32 camera,
                  s32 eye_x, s32 eye_y, s32 eye_z,
                  s32 target_x, s32 target_y, s32 target_z) {
    s16 persp_norm = 0;

    write_camera_eye_target(eye_x, eye_y, eye_z, target_x, target_y, target_z);
    native::math_gu_perspective_f_native(
        static_cast<s32>(nm::addr::camera_perspective_matrix),
        &persp_norm,
        33.0f,
        bits_to_f32(0x3FAAAAABu),
        16.0f,
        32768.0f,
        1.0f);
    native::rom_gu_look_at_f(static_cast<s32>(nm::addr::camera_look_at_matrix), nm_arg<f32>(eye_x), nm_arg<f32>(eye_y), nm_arg<f32>(eye_z), nm_arg<f32>(target_x), nm_arg<f32>(target_y), nm_arg<f32>(target_z), 0.0f, 1.0f, 0.0f);
    native::hooks_camera_build(
        static_cast<s32>(nm::addr::camera_perspective_matrix),
        static_cast<s32>(nm::addr::camera_look_at_matrix));
    cam_set_persp_norm(P<void>(static_cast<u32>(camera)),
                       static_cast<s32>(static_cast<u16>(persp_norm)));
}

// func_8000E538 (set_camera_projection_and_view)
// As cam_set_view but with a caller-supplied lens. fovy, aspect, near_z, far_z and scale are float
// bit patterns passed as s32.
void cam_set_projection_and_view(s32 camera,
                                 s32 fovy, s32 aspect, s32 near_z, s32 far_z, s32 scale,
                                 s32 eye_x, s32 eye_y, s32 eye_z,
                                 s32 target_x, s32 target_y, s32 target_z) {
    s16 persp_norm = 0;

    write_camera_eye_target(eye_x, eye_y, eye_z, target_x, target_y, target_z);
    const f32 far_raw = bits_to_f32(static_cast<u32>(far_z));
    const f32 far_use = (far_raw >= 2000.0f && far_raw < 32768.0f) ? 32768.0f : far_raw;
    native::math_gu_perspective_f_native(
        static_cast<s32>(nm::addr::camera_perspective_matrix),
        &persp_norm,
        bits_to_f32(static_cast<u32>(fovy)),
        bits_to_f32(static_cast<u32>(aspect)),
        bits_to_f32(static_cast<u32>(near_z)),
        far_use,
        bits_to_f32(static_cast<u32>(scale)));
    native::rom_gu_look_at_f(static_cast<s32>(nm::addr::camera_look_at_matrix), nm_arg<f32>(eye_x), nm_arg<f32>(eye_y), nm_arg<f32>(eye_z), nm_arg<f32>(target_x), nm_arg<f32>(target_y), nm_arg<f32>(target_z), 0.0f, 1.0f, 0.0f);
    native::hooks_camera_build(
        static_cast<s32>(nm::addr::camera_perspective_matrix),
        static_cast<s32>(nm::addr::camera_look_at_matrix));
    cam_set_persp_norm(P<void>(static_cast<u32>(camera)),
                       static_cast<s32>(static_cast<u16>(persp_norm)));
}

// func_8000E1D8 (set_camera_view_rolled)
// Aim a camera with a roll angle around the view axis. The up vector is tilted by `roll` relative
// to the eye-to-target heading; `flag` only triggers the empty stub. Counts rolled views per frame.
void cam_set_view_rolled(s32 camera, f32 roll,
                         f32 eye_x, s32 eye_y, f32 eye_z,
                         f32 target_x, s32 target_y, f32 target_z, u16 flag) {
    s16 persp_norm = 0;

    // Derive the rolled up vector from the horizontal heading between eye and target.
    const f32 yaw = native::math_atan2f(eye_x - target_x, target_z - eye_z);
    const f32 sin_roll = native::math_sinf(roll);
    const f32 up_x = sin_roll * native_cosf(yaw);
    const f32 up_z = sin_roll * native::math_sinf(yaw);
    const f32 up_y = native_cosf(roll);

    write_camera_eye_target(
        f32_to_s32(eye_x), eye_y, f32_to_s32(eye_z),
        f32_to_s32(target_x), target_y, f32_to_s32(target_z));

    // Standard lens, then look-at with the rolled up vector.
    native::math_gu_perspective_f_native(
        static_cast<s32>(nm::addr::camera_perspective_matrix),
        &persp_norm,
        33.0f,
        bits_to_f32(0x3FAAAAABu),
        16.0f,
        32768.0f,
        1.0f);
    native::rom_gu_look_at_f(static_cast<s32>(nm::addr::camera_look_at_matrix), eye_x, nm_arg<f32>(eye_y), eye_z, target_x, nm_arg<f32>(target_y), target_z, up_x, up_y, up_z);
    native::hooks_camera_build(
        static_cast<s32>(nm::addr::camera_perspective_matrix),
        static_cast<s32>(nm::addr::camera_look_at_matrix));
    cam_set_persp_norm(P<void>(static_cast<u32>(camera)),
                       static_cast<s32>(static_cast<u16>(persp_norm)));
    if (flag != 0u) {
        cam_empty_800015AC();
    }
    nm::camera_rolled_view_count() = static_cast<u16>(nm::camera_rolled_view_count() + 1u);
}

// func_8000E4BC (set_camera_view_rolled_plain)
// Rolled view taking raw float bit patterns, with the flag cleared.
void cam_set_view_rolled_plain(s32 camera, s32 roll,
                               s32 eye_x, s32 eye_y, s32 eye_z,
                               s32 target_x, s32 target_y, s32 target_z) {
    cam_set_view_rolled(camera,
                        bits_to_f32(static_cast<u32>(roll)),
                        bits_to_f32(static_cast<u32>(eye_x)), eye_y,
                        bits_to_f32(static_cast<u32>(eye_z)),
                        bits_to_f32(static_cast<u32>(target_x)), target_y,
                        bits_to_f32(static_cast<u32>(target_z)), 0u);
}

// func_8000E4F8 (set_camera_view_rolled_flag)
// Rolled view taking raw float bit patterns and an explicit flag.
void cam_set_view_rolled_flag(s32 camera, s32 roll,
                              s32 eye_x, s32 eye_y, s32 eye_z,
                              s32 target_x, s32 target_y, s32 target_z, u16 flag) {
    cam_set_view_rolled(camera,
                        bits_to_f32(static_cast<u32>(roll)),
                        bits_to_f32(static_cast<u32>(eye_x)), eye_y,
                        bits_to_f32(static_cast<u32>(eye_z)),
                        bits_to_f32(static_cast<u32>(target_x)), target_y,
                        bits_to_f32(static_cast<u32>(target_z)), flag);
}

// func_800E19BC (set_front_end_cameras)
// Initialise both front-end camera records to the default shot: eye (0, 400, 500), target (0, 150, 0).
void cam_set_front_end_cameras(s32 cameras) {
    cam_set_view(cameras, 0, static_cast<s32>(0x43C80000u), static_cast<s32>(0x43FA0000u),
                 0, static_cast<s32>(0x43160000u), 0);
    cam_set_view(cameras + 8, 0, static_cast<s32>(0x43C80000u), static_cast<s32>(0x43FA0000u),
                 0, static_cast<s32>(0x43160000u), 0);
}

// func_800E201C (get_menu_camera_values)
// Read the six animated menu-camera channel values (position, then angles).
void cam_get_menu_values(P<f32> x, P<f32> y, P<f32> z,
                         P<f32> angle_x, P<f32> angle_y, P<f32> angle_z) {
    const auto vals = nm::ptr<f32>(nm::addr::menu_camera_values);
    *x = vals[0];
    *y = vals[1];
    *z = vals[2];
    *angle_x = vals[3];
    *angle_y = vals[4];
    *angle_z = vals[5];
}

// func_800E2070 (get_menu_camera_place)
// Read the menu camera position and its copied angles.
void cam_get_menu_place(P<f32> x, P<f32> y, P<f32> z, P<f32> u, P<f32> v, P<f32> w) {
    const auto pos = nm::view::Vec3fView(nm::addr::menu_camera);
    const auto ang = nm::view::Vec3fView(nm::addr::menu_camera_angles_copy);
    *x = pos.x();
    *y = pos.y();
    *z = pos.z();
    *u = ang.x();
    *v = ang.y();
    *w = ang.z();
}

// func_800E2120 (set_menu_camera)
// Write the menu camera's six values (position and angles); z and angle_x are raw bit patterns.
void cam_set_menu(f32 x, f32 y, s32 z, s32 angle_x, f32 angle_y, f32 angle_z) {
    const auto pos = nm::view::Vec3fView(nm::addr::menu_camera);
    pos.x() = x;
    pos.y() = y;
    pos.z_i() = z;
    const auto ang = nm::view::Vec3fView(nm::addr::menu_camera + 12u);
    nm::ref<s32>(nm::addr::menu_camera + 12u) = angle_x;
    ang.y() = angle_y;
    ang.z() = angle_z;
}

// func_800E215C (set_menu_camera_focus)
// Set the menu camera focus point; `reset` clears the focus state so it is re-latched.
void cam_set_menu_focus(f32 x, f32 y, s32 z, s32 reset) {
    const auto focus = nm::view::Vec3fView(nm::addr::menu_camera_focus);
    focus.x() = x;
    focus.y() = y;
    focus.z_i() = z;
    if (reset != 0) {
        nm::menu_camera_focus_state() = 0;
    }
}

// func_800E2284 (set_frame_camera)
// Copy an eye/target pair into the final per-frame camera, negating both z components.
void cam_set_frame(P<void> eye_and_target) {
    auto read_f = [](u32 addr) -> f32 {
        if (const f32* p = nm::state::camera_f32_at(addr)) return *p;
        return static_cast<f32>(nm::ref<f32>(addr));
    };
    auto& dst = nm::state::tier1().camera_mode.final_cam;
    dst[0] = read_f(eye_and_target.a + 0u);
    dst[1] = read_f(eye_and_target.a + 4u);
    dst[2] = -read_f(eye_and_target.a + 8u);
    dst[3] = read_f(eye_and_target.a + 12u);
    dst[4] = read_f(eye_and_target.a + 16u);
    dst[5] = -read_f(eye_and_target.a + 20u);
}

// func_800E1D7C (reset_camera_shot_memory)
// Stop all six menu-camera channels and forget the last shot.
void cam_reset_shot_memory(void) {
    const auto dirs = nm::ptr<s32>(nm::addr::menu_camera_path_directions);
    for (s32 i = 0; i < 6; ++i) {
        dirs[i] = 0;
    }
    nm::camera_shot_memory() = -1;
}

// func_800E18E4 (set_menu_camera_paths)
// Install a table of menu-camera moves and reset to move 0: each channel takes the final value
// of its path, stops, and FOV / focus / shot memory return to defaults.
void cam_set_menu_paths(P<P<s32>> moves) {
    const u32 paths_base = static_cast<P<s32>>(*moves).a;
    nm::menu_camera_moves() = P<s32>(moves.a);
    nm::menu_camera_move() = 0;

    const auto paths = nm::ptr<u32>(paths_base);
    const auto counts = nm::ptr<s32>(nm::addr::menu_camera_path_counts);
    const auto vals = nm::ptr<f32>(nm::addr::menu_camera_values);
    const auto dirs = nm::ptr<s32>(nm::addr::menu_camera_path_directions);
    for (s32 i = 0; i < 6; ++i) {
        const u32 path = paths[i];
        const s32 count = native::core_count_path_points(static_cast<s32>(path));
        counts[i] = count;
        const u32 path_again = paths[i];
        const s16 last_val = nm::ref<s16>(path_again + static_cast<u32>(count * 4 - 4));
        vals[i] = static_cast<f32>(last_val);
        dirs[i] = 0;
    }

    nm::menu_camera_fov() = 0x21;
    nm::menu_camera_focus_state() = 0;
    nm::camera_shot_memory() = -1;
}

// func_800E1A54 (step_menu_camera)
// Advance the menu camera one frame. Each moving channel is stepped along its path forwards or
// backwards by the frame tick count and stops at the end. Unless `hold` is set, the values are
// applied to the menu camera and the focus state is latched on first use.
void cam_step_menu(s32 hold) {
    const s32 move_idx = nm::menu_camera_move();
    const u32 moves_base = static_cast<P<s32>>(nm::menu_camera_moves()).a;
    const u32 paths_base = nm::ref<u32>(moves_base + static_cast<u32>(move_idx * 8));
    const s32 frame_ticks = nm::front_end_frame_ticks();

    const auto dirs = nm::ptr<s32>(nm::addr::menu_camera_path_directions);
    const auto times = nm::ptr<s32>(nm::addr::menu_camera_path_times);
    const auto counts = nm::ptr<s32>(nm::addr::menu_camera_path_counts);
    const auto paths = nm::ptr<s32>(paths_base);

    // Step every channel that is in motion.
    for (s32 i = 0; i < 6; ++i) {
        const u32 val_addr = nm::addr::menu_camera_values + static_cast<u32>(i) * 4u;
        const s32 dir = dirs[i];
        if (dir == 0) continue;

        if (dir > 0) {
            const s32 t = times[i] + frame_ticks;
            times[i] = t;
            const s32 path = paths[i];
            const s32 count = counts[i];
            if (native::brc_path_value_at(path, count, t, static_cast<s32>(val_addr), i) == 0) {
                times[i] = 0;
                dirs[i] = 0;
            }
        } else {
            s32 t = times[i] - frame_ticks;
            if (t < 0) {
                t = 0;
                dirs[i] = 0;
            }
            times[i] = t;
            const s32 path = paths[i];
            const s32 count = counts[i];
            native::brc_path_value_at(path, count, t, static_cast<s32>(val_addr), i);
        }
    }

    // Apply the channel values and latch the kept-turn copy the first time.
    if (hold == 0) {
        const auto vals_f = nm::ptr<f32>(nm::addr::menu_camera_values);
        const auto vals_i = nm::ptr<s32>(nm::addr::menu_camera_values);
        cam_set_menu(vals_f[0], vals_f[1], vals_i[2], vals_i[3], vals_f[4], vals_f[5]);
        if (nm::menu_camera_focus_state() == 0) {
            const f32 v0 = vals_f[0];
            const f32 v1 = vals_f[1];
            const s32 v2 = vals_i[2];
            nm::ref<s32>(nm::addr::menu_camera_extra1) = 0;
            nm::ref<s32>(nm::addr::menu_camera_extra0) = 0;
            nm::menu_camera_focus_state() = -1;
            const auto kept = nm::view::Vec3fView(nm::addr::menu_camera_kept_turn);
            kept.x() = v0;
            kept.y() = v1;
            kept.z_i() = v2;
        }
    }
}

// func_800E1C2C (select_menu_camera_move)
// Jump straight to the end pose of the move that leads to `target_page`. Returns 0 if no move
// targets that page, -1 otherwise (the pose is only rewritten when the page changed).
s32 cam_select_menu_move(s32 target_page) {
    const u32 moves_base = static_cast<P<s32>>(nm::menu_camera_moves()).a;
    s32 found = -1;
    s32 idx = 0;
    u32 rec = moves_base;
    while (nm::ref<u32>(rec) != 0u) {
        if (static_cast<s32>(nm::view::U16Triple2View(rec).w6()) == target_page) {
            found = idx;
        }
        rec += 8u;
        ++idx;
    }
    if (found < 0) return 0;

    if (nm::camera_shot_memory() != target_page) {
        nm::camera_shot_memory() = target_page;
        nm::menu_camera_move() = found;
        const u32 paths_base = nm::ref<u32>(moves_base + static_cast<u32>(found * 8));
        const auto paths = nm::ptr<u32>(paths_base);
        const auto counts = nm::ptr<s32>(nm::addr::menu_camera_path_counts);
        const auto vals_f = nm::ptr<f32>(nm::addr::menu_camera_values);
        const auto vals_i = nm::ptr<s32>(nm::addr::menu_camera_values);
        const auto dirs = nm::ptr<s32>(nm::addr::menu_camera_path_directions);
        for (s32 i = 0; i < 6; ++i) {
            const u32 path = paths[i];
            const s32 count = native::core_count_path_points(static_cast<s32>(path));
            counts[i] = count;
            const u32 path_again = paths[i];
            const s16 last_val = nm::ref<s16>(path_again + static_cast<u32>(count * 4 - 4));
            vals_f[i] = static_cast<f32>(last_val);
            dirs[i] = 0;
        }
        cam_set_menu(vals_f[0], vals_f[1], vals_i[2], vals_i[3], vals_f[4], vals_f[5]);
    }
    return -1;
}

// func_800E1DA8 (move_menu_camera)
// Start an animated camera move between two menu pages. Uses a matching move forwards or its
// opposite in reverse; returns -1 while a move is still running or none exists, 0 once started.
// Equal pages, or very short paths, snap to the destination pose instead.
s32 cam_move_menu(s32 from_page, s32 to_page) {
    if (from_page >= 0 && from_page == to_page) {
        return cam_select_menu_move(to_page);
    }

    // Refuse while any channel is still moving.
    const auto dirs = nm::ptr<s32>(nm::addr::menu_camera_path_directions);
    for (s32 i = 0; i < 6; ++i) {
        if (dirs[i] != 0) {
            return -1;
        }
    }
    if (from_page < 0) {
        return 0;
    }

    // Find a move from -> to, or the reverse one.
    const u32 moves_base = static_cast<P<s32>>(nm::menu_camera_moves()).a;
    s32 fwd = -1;
    s32 rev = -1;
    s32 idx = 0;
    u32 rec = moves_base;
    while (nm::ref<u32>(rec) != 0u) {
        const auto step = nm::view::MenuCamStepView(rec);
        const s32 rec_from = static_cast<s32>(step.x());
        const s32 rec_to = static_cast<s32>(step.y());
        if (rec_from == from_page && rec_to == to_page) {
            fwd = idx;
        }
        if (rec_from == to_page && rec_to == from_page) {
            rev = idx;
        }
        rec += 8u;
        ++idx;
    }

    s32 dir = 1;
    if (fwd >= 0) {
        nm::menu_camera_move() = fwd;
    } else if (rev >= 0) {
        nm::menu_camera_move() = rev;
        dir = -1;
    } else {
        return -1;
    }

    // Count path points; short paths cannot be animated, so snap to the end pose.
    const s32 move_idx = nm::menu_camera_move();
    const u32 paths_base = nm::ref<u32>(moves_base + static_cast<u32>(move_idx * 8));
    const auto paths_i = nm::ptr<s32>(paths_base);
    const auto counts = nm::ptr<s32>(nm::addr::menu_camera_path_counts);
    for (s32 j = 0; j < 6; ++j) {
        const s32 path = paths_i[j];
        const s32 count = native::core_count_path_points(P<void>(path));
        counts[j] = count;
    }

    const s32 count0 = nm::menu_camera_path_counts();
    if (count0 < 4 && count0 != 2) {
        return cam_select_menu_move(to_page);
    }

    // Fit splines and start every channel at the path start (forward) or end (reverse).
    const auto paths_u = nm::ptr<u32>(paths_base);
    const auto times = nm::ptr<s32>(nm::addr::menu_camera_path_times);
    for (s32 k = 0; k < 6; ++k) {
        const s32 count = counts[k];
        const u32 path = paths_u[k];
        if (count != 2) {
            native::maf_fit_path_spline(static_cast<s32>(path), count, static_cast<s32>(nm::addr::menu_camera_path_points + static_cast<u32>(k) * 0x100u));
        }
        if (dir > 0) {
            times[k] = 0;
        } else {
            const s16 end_time = nm::ref<s16>(path + static_cast<u32>(count * 4 - 2));
            times[k] = static_cast<s32>(end_time);
        }
        dirs[k] = dir;
    }

    nm::menu_camera_focus_state() = 0;
    return 0;
}

// func_800E1FE0 (start_menu_camera_move)
// Forget the last shot, then start a camera move between two pages.
void cam_start_menu_move(s32 from_page, s32 to_page) {
    cam_reset_shot_memory();
    cam_move_menu(from_page, to_page);
}

// func_80108D8C (pick_unused_random_camera_shot)
// Pick one of five random camera shots that has not been used yet, mark it used, and move there.
void cam_pick_unused_random_shot(void) {
    s32 used = 0;
    s32 shot = 0;
    do {
        const s32 r = native::math_next_random();
        used = nm::used_camera_shots();
        shot = r % 5;
    } while (((used >> (shot & 31)) & 1) != 0);
    nm::used_camera_shots() = used | (1 << (shot & 31));
    cam_move_menu(1, shot + 4);
}

// func_8010AE7C (start_entrance_end_camera)
// Start the camera move that ends an entrance; the destination page depends on the match type
// bits. Marks the entrant's phase as -2 and starts a fade from full.
void cam_start_entrance_end(s32 page) {
    const u32 mt = static_cast<u32>(static_cast<s32>(nm::match_type()));
    s32 to_page;
    if ((mt & nm::consts::MatchType::kLayout2Picks) != 0u) {
        to_page = page + 0x18;
    } else if ((mt & nm::consts::MatchType::kLayout4Picks) != 0u) {
        to_page = page + 0x1A;
    } else {
        to_page = page + 0x1E;
    }
    nm::ptr<s32>(nm::addr::entrance_actor_phases)[page] = -2;
    {
        native::ui_start_fade_from_full();
    }
    cam_start_menu_move(0, to_page);
}

// func_8011E304 (ease_light_colour)
// Ease the scene light colour toward (r, g, b) by `step`; the channels are passed on negated.
void cam_ease_light_colour(s32 r, s32 g, s32 b, s32 step) {
    native::sls_ease_colour_channels_native(-r, -g, -b, step);
}

// func_8011E33C (add_light_colour)
// Add signed deltas to the light colour channels, clamping each to 0..255.
// During a broadcast Show Opening, cap simultaneous multi-group pyro pulses so the grand
// finale creates a vivid fiery flash without pegging N64 arena lighting to pure 0xFF whiteout.
void cam_add_light_colour(s32 dr, s32 dg, s32 db) {
    const s32 deltas[3] = {dr, dg, db};
    const auto channels = nm::ptr<u16>(nm::addr::light_colour_red);
    const bool opening_cap = native::show_opening_is_active();
    const u16 max_val = opening_cap ? 140u : 0xFFu;
    for (s32 i = 0; i < 3; ++i) {
        const u32 sum = static_cast<u32>(static_cast<u16>(channels[i])) + static_cast<u32>(deltas[i]);
        u16 val = static_cast<u16>(sum);
        if ((sum & 0x8000u) != 0u) {
            val = 0u;
        }
        if (val > max_val) {
            val = max_val;
        }
        channels[i] = val;
    }
    if (opening_cap) {
        if (channels[0] > channels[1] + 44u) channels[1] = static_cast<u16>(channels[0] - 44u);
        if (channels[0] > channels[2] + 68u) channels[2] = static_cast<u16>(channels[0] - 68u);
    }
}

// func_8011E3AC (set_scene_light)
// Scene light switch: off eases to black at once; on eases to mid-grey with `step`, or with
// step 0 passes negative targets for an immediate change.
void cam_set_scene_light(s32 on, s32 step) {
    if (on == 0) {
        cam_ease_light_colour(0, 0, 0, 0);
        return;
    }
    if (step != 0) {
        cam_ease_light_colour(0x80, 0x80, 0x80, step);
    } else {
        cam_ease_light_colour(-0x80, -0x80, -0x80, 0);
    }
}

// func_8010DE5C (update_scene_view)
// Per-frame scene update: step the fade, ease the light, show the cast, then frame the shot
// and refresh the scene text.
void cam_update_scene_view(void) {
    native::ui_step_fade_down_b();
    cam_ease_light_colour(0x80, 0x80, 0x80, nm::light_ease_step());
    native::agm_show_scene_cast();
    native::hooks_scene_request(0);
    native::ama_frame_scene_shot();
    native::sls_set_shown_scene_text();
}

// func_80001AA4 (light_bone_tree)
// Shade a bone tree with a point light at `place`; strength and base are 8-bit intensities.
void cam_light_bone_tree(s32 bone, P<void> place, s32 strength, s32 base) {
    const auto pos = nm::view::Vec3fView(place);
    const f32 px = pos.x();
    const f32 py = pos.y();
    const f32 pz = pos.z();
    nm::point_light_strength() = static_cast<f32>(strength & 0xFF);
    nm::point_light_base() = static_cast<f32>(base & 0xFF);
    const auto light_pos = nm::view::Vec3fView(nm::addr::point_light_x);
    light_pos.x() = px;
    light_pos.y() = py;
    light_pos.z() = pz;
    native::caa_shade_bone_tree(bone);
}

// func_8001EF40 (free_arena_light_parts)
// Free the meshes of the twelve arena light flares, if they were built.
void cam_free_arena_light_parts(void) {
    if (nm::arena_light_flares_built() == 0) return;
    u32 part = nm::addr::arena_light_flare_parts;
    u32 bone = kAddrArenaFlareBones;
    for (u32 i = 0; i < 12u; ++i) {
        native::glc_free_part_meshes(static_cast<s32>(bone), static_cast<s32>(part));
        part += nm::consts::RecordSize::kModelPart;
        bone += nm::consts::RecordSize::kBone;
    }
}

// func_800ED844 (camera_state_bits)
// Camera-relevant state bits for a wrestler slot, derived from its state code and flags.
// Returns 0 when the wrestler's state does not affect the camera.
s32 cam_state_bits(s32 slot) {
    const auto w = nm::view::WrestlerView(kAddrWrestlers + static_cast<u32>(slot * static_cast<s32>(kWrestlerStride)));
    const s32 state = w.state();
    if (state == 0x4A) return 2;
    if (state == 7) {
        return ((w.flags_8c() & 0x10u) != 0u) ? 0x10 : 0;
    }
    if (state == 0x55) {
        return ((w.grab_flags() & 4) != 0) ? 1 : 0;
    }
    if (state == 0x64) return 4;
    return 0;
}

// func_8001076C (palette_channel_to_ia16_light)
// Convert a 16-colour palette in place into IA16 light entries, using one colour channel
// (0 = red, 1 = green, otherwise blue) as intensity.
void cam_palette_channel_to_ia16_light(P<u16> palette, s32 channel) {
    const s32 ch = channel & 0xFF;
    for (s32 i = 0; i < 16; ++i) {
        const u16 c = palette[i];
        u32 v;
        if (ch == 0) {
            v = static_cast<u32>(c) >> 8;
        } else if (ch == 1) {
            v = static_cast<u32>(c) >> 3;
        } else {
            v = static_cast<u32>(c) * 4u;
        }
        u32 low = v & 0xF8u;
        u32 high = low;
        if ((low & 0xFFFFu) != 0u) {
            const u32 t = (low + 7u) & 0xFFFFu;
            high = (t >> 1) + 0x80u;
            low = (t >> 2) + 0xC0u;
        }
        palette[i] = static_cast<u16>(low | (high << 8));
    }
}

// func_800E61FC (set_actor_light)
// Set light level, ambient level and light direction on one scene actor, or on the first four
// when actor is negative.
void cam_set_actor_light(s32 actor,
                         s32 dir_x, s32 dir_y, s32 dir_z, s32 light, s32 ambient) {
    s32 first = actor;
    s32 end = actor + 1;
    if (first < 0) {
        first = 0;
        end = (nm::front_end_actor_mode() == 5 && native::scene_ext_state().fe_model_slots > 4)
            ? native::scene_ext_state().fe_model_slots : 4;
    }
    const u32 actors_base = static_cast<P<void>>(nm::scene_actors()).a;
    for (s32 i = first; i < end; ++i) {
        const u32 actor_addr = actors_base + static_cast<u32>(i) * nm::consts::RecordSize::kSceneActor;
        const auto act = nm::view::SceneActorView(actor_addr);
        act.light_310() = static_cast<u8>(light);
        act.light_311() = static_cast<u8>(ambient);
        act.light_dir_x() = static_cast<s16>(dir_x);
        act.light_dir_y() = static_cast<s16>(dir_y);
        act.light_dir_z() = static_cast<s16>(dir_z);
    }
}

// func_8011BC40 (place_effects_facing_camera)
// Billboard the effect particles: each live particle's matrix is rebuilt at its world position
// with the camera's angles and a scale from its fade level and life; dead ones are hidden.
void cam_place_effects_facing(void) {
    native::gameplay_scene_world_matrices(static_cast<s32>(kAddrEffectParticles));
    const auto cam_ang = nm::view::Vec3fView(nm::addr::menu_camera_angles_copy);
    const f32 cam_rx = cam_ang.x();
    const f32 cam_ry = cam_ang.y();
    const f32 cam_rz = cam_ang.z();

    u32 rec = kAddrEffectParticles;
    for (u32 i = 0; i < 32u; ++i) {
        const auto part = nm::view::EffectParticleView(rec);
        const s16 age = part.age();
        const u8 hidden = part.bone_hidden();
        if (age > 0) {
            part.bone_hidden() = static_cast<u8>(hidden & static_cast<u8>(~nm::consts::WrestlerFlags::Misc::kBoneHidden));
            const u32 mtx = rec + 0x5Cu;
            f32 out_x = 0.0f;
            f32 out_y = 0.0f;
            f32 out_z = 0.0f;
            native::math_mtx_transform_point_out(
                P<void>(mtx), 0.0f, 0.0f, 0.0f,
                out_x, out_y, out_z);
            const f32 fade = part.fade_level();
            const s16 life = part.life();
            const f32 scale = static_cast<f32>(
                static_cast<f64>(fade * 0.5f) * 0.00390625 * static_cast<f64>(life));
            native::math_gu_position_f(P<void>(mtx),
                cam_rx, cam_ry, cam_rz, scale,
                out_x, out_y, out_z);
        } else {
            part.bone_hidden() = static_cast<u8>(hidden | nm::consts::WrestlerFlags::Misc::kBoneHidden);
        }
        rec += kEffectParticleStride;
    }

    native::rom_place_effect_records(cam_rx, cam_ry, cam_rz);
}

// func_801469D0 (set_edit_camera_mode)
// Set the edit camera mode; mode 0 also resets the orbit (turn 90, distance 1500) and requests
// a history refill.
void cam_set_edit_mode(s32 mode) {
    nm::edit_camera_mode() = static_cast<s8>(mode);
    if (mode == 0) {
        nm::edit_camera_refill() = 1u;
        nm::edit_camera_turn() = 90.0f;
        nm::edit_camera_distance() = 1500.0f;
    }
}

// func_80146A14 (push_edit_camera)
// Push an eye/target sample into the three-entry edit camera history (filling all entries on the
// first sample after a reset) and restart the blend.
void cam_push_edit(f32 eye_x, f32 eye_y, f32 eye_z, f32 at_x, f32 at_y, f32 at_z) {
    if (nm::edit_camera_refill() != 0u) {
        for (u32 i = 0; i < 3u; ++i) {
            const u32 slot = nm::addr::edit_camera_history + i * 0x18u;
            const auto eye = nm::view::Vec3fView(slot);
            const auto at = nm::view::Vec3fView(slot + 0x0Cu);
            eye.x() = eye_x;
            eye.y() = eye_y;
            eye.z() = eye_z;
            at.x() = at_x;
            at.y() = at_y;
            at.z() = at_z;
        }
        nm::edit_camera_refill() = 0u;
    } else {
        const auto h0 = nm::ptr<u32>(nm::addr::edit_camera_history + 0x00u);
        const auto h1 = nm::ptr<u32>(nm::addr::edit_camera_history + 0x18u);
        const auto h2 = nm::ptr<u32>(nm::addr::edit_camera_history + 0x30u);
        for (s32 k = 0; k < 6; ++k) {
            h2[k] = h1[k];
        }
        for (s32 k = 0; k < 6; ++k) {
            h1[k] = h0[k];
        }
        const auto eye = nm::view::Vec3fView(nm::addr::edit_camera_history + 0x00u);
        const auto at = nm::view::Vec3fView(nm::addr::edit_camera_history + 0x0Cu);
        eye.x() = eye_x;
        eye.y() = eye_y;
        eye.z() = eye_z;
        at.x() = at_x;
        at.y() = at_y;
        at.z() = at_z;
    }
    nm::edit_camera_blend() = 0.0f;
}

// func_80146B50 (orbit_edit_camera)
// Orbit the edit camera: apply a turn (degrees, wrapped to 0..360) and zoom (distance clamped to
// 800..2000), then recompute the eye and look-at point into the newest history entry.
void cam_orbit_edit(f32 turn, f32 zoom) {
    f32 cur_turn = nm::edit_camera_turn() - turn;
    if (cur_turn > 360.0f) cur_turn -= 360.0f;
    if (cur_turn < 0.0f) cur_turn += 360.0f;
    nm::edit_camera_turn() = cur_turn;

    f32 dist = nm::edit_camera_distance() + zoom;
    if (dist < 800.0f) dist = 800.0f;
    if (dist > 2000.0f) dist = 2000.0f;
    nm::edit_camera_distance() = dist;

    constexpr f32 kDegToRad = 0.017453294f;
    const f32 scaled = dist * 0.17500001f;
    const f32 rad = cur_turn * kDegToRad;
    const f32 at_x = native::math_sinf(rad) * scaled;
    const f32 at_y = 180.0f;
    const f32 at_z = native_cosf(rad) * scaled;

    const f32 rad90 = (cur_turn + 90.0f) * kDegToRad;
    const f32 eye_x = at_x + native::math_sinf(rad90) * dist;
    const f32 eye_y = at_y + dist * 0.26000002f;
    const f32 eye_z = at_z + native_cosf(rad90) * dist;

    const auto eye = nm::view::Vec3fView(nm::addr::edit_camera_history + 0x00u);
    const auto at = nm::view::Vec3fView(nm::addr::edit_camera_history + 0x0Cu);
    eye.x() = eye_x;
    eye.y() = eye_y;
    eye.z() = eye_z;
    at.x() = at_x;
    at.y() = at_y;
    at.z() = at_z;
}

// func_80146B30 (update_edit_camera)
// Recompute the edit camera from its current turn and distance.
void cam_update_edit(void) {
    cam_orbit_edit(0.0f, 0.0f);
}

// func_80146E04 (default_edit_camera)
// Fill a camera record with the default edit shot: eye (0, 200, -1280), target (0, 200, -780).
void cam_default_edit(P<void> camera) {
    const auto eye = nm::view::Vec3fView(camera.a + 0x00u);
    const auto tgt = nm::view::Vec3fView(camera.a + 0x0Cu);
    eye.x() = 0.0f;
    eye.y() = 200.0f;
    eye.z() = -1280.0f;
    tgt.x() = 0.0f;
    tgt.y() = 200.0f;
    tgt.z() = -780.0f;
}

// func_80146E38 (get_edit_camera)
// Advance the edit camera blend by 0.05 (max 1) and copy the newest history entry to `camera`.
void cam_get_edit(s32 camera) {
    f32 blend = nm::edit_camera_blend() + 0.05f;
    if (blend > 1.0f) blend = 1.0f;
    nm::edit_camera_blend() = blend;

    const auto dst = nm::ptr<u32>(static_cast<u32>(camera));
    const auto src = nm::ptr<u32>(nm::addr::edit_camera_history);
    for (s32 k = 0; k < 6; ++k) {
        dst[k] = src[k];
    }
}

// func_80146D54 (set_editor_camera)
// Build the edit-mode view: default shot in mode 0, orbit shot in mode 1, rendered with a
// 33 degree lens, near 100 and far 4000.
void cam_set_editor(void) {
    s32 cam_words[6] = {};
    const u8 mode = static_cast<u8>(static_cast<s8>(nm::edit_camera_mode()));
    if (mode == 0u) {
        cam_words[0] = static_cast<s32>(f32_to_bits(0.0f));
        cam_words[1] = static_cast<s32>(f32_to_bits(200.0f));
        cam_words[2] = static_cast<s32>(f32_to_bits(-1280.0f));
        cam_words[3] = static_cast<s32>(f32_to_bits(0.0f));
        cam_words[4] = static_cast<s32>(f32_to_bits(200.0f));
        cam_words[5] = static_cast<s32>(f32_to_bits(-780.0f));
    } else if (mode == 1u) {
        f32 blend = nm::edit_camera_blend() + 0.05f;
        if (blend > 1.0f) blend = 1.0f;
        nm::edit_camera_blend() = blend;
        const auto src = nm::ptr<u32>(nm::addr::edit_camera_history);
        for (s32 k = 0; k < 6; ++k) {
            cam_words[k] = static_cast<s32>(src[k]);
        }
    }
    cam_set_projection_and_view(
        static_cast<s32>(nm::addr::edit_view_camera),
        static_cast<s32>(0x42040000u),
        static_cast<s32>(0x3FAAAAABu),
        static_cast<s32>(0x42C80000u),
        static_cast<s32>(0x457A0000u),
        static_cast<s32>(0x3F800000u),
        cam_words[0],
        cam_words[1],
        cam_words[2],
        cam_words[3],
        cam_words[4],
        cam_words[5]);
}

} // namespace native
