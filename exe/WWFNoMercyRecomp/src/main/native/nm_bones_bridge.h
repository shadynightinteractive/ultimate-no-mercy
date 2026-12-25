// nm_bones_bridge.h -- Centralized guest RDRAM address table for the native
// skeletal animation and bone-matrix engine in arcade_bones.cpp.
//
// Inventory source: docs/RDRAM_BOUNDARY_ADDRESSES.md Section 3.3.
//
// Every constant below is a pure uint32_t KSEG0 guest address with zero runtime
// overhead and no dependency on lifted-code globals. Where an exact symbol exists
// in src/main/native/nm_globals.h (nm::addr::*), it is cited in the inline comment
// for compile-time cross-checking in native_struct_checks.cpp.
//
// Categories:
//   * 2 KSEG0 address translation bounds (Mem::at / twin comparison window)
//   * 33 read-only ROM math & libm trig constants (f32 / f64)
//   * 12 read-only skeleton & key-interpolation rodata tables
//   * 6 runtime bone & per-slot animation buffers (including the 5 six_layout.h
//     relocated per-slot arrays)
#pragma once

#include <cstdint>

namespace nm::host::bones_addr {

// =============================================================================
// KSEG0 address translation bounds (2)
// =============================================================================

constexpr std::uint32_t kseg0_base = 0x80000000u;     // KSEG0 RDRAM byte-0 base (nm::consts::Memory::kRdramBase)
constexpr std::uint32_t rdram_low_end = 0x80800000u;  // End of the 8 MB low-RDRAM copy window (nm::consts::Memory::kRdramWatchEnd)

// =============================================================================
// Read-only ROM math & libm trig constants (33)
// =============================================================================

// Angle conversion & Euler rotation (f32)
constexpr std::uint32_t degrees_to_radians = 0x80047EC0u;      // nm::addr::degrees_to_radians (f32, pi / 180.0f; rotation, rot_y)
constexpr std::uint32_t rpy_degrees_to_radians = 0x80053790u;  // nm::addr::f32_pi_over_180_2 (f32, pi / 180.0f; rot_rpy)

// Angle wrapping in wrap_angle (f64)
constexpr std::uint32_t wrap_angle_pos_limit = 0x80055BA0u;  // nm::addr::f64_180 (f64, +180.0 upper bound)
constexpr std::uint32_t wrap_angle_pos_turn = 0x80055BA8u;   // nm::addr::f64_360 (f64, 360.0 positive-range step)
constexpr std::uint32_t wrap_angle_neg_limit = 0x80055BB0u;  // nm::addr::f64_minus_180 (f64, -180.0 lower bound)
constexpr std::uint32_t wrap_angle_neg_turn = 0x80055BB8u;   // nm::addr::f64_360_2 (f64, 360.0 negative-range step)

// Animation driver & key-interpolation limits (f64; unnamed in nm_globals.h)
constexpr std::uint32_t drive_yaw_unit_scale = 0x80055BD8u;        // +0x10 after nm::addr::f64_1_3 (f64, yaw-unit scale in drive)
constexpr std::uint32_t drive_p5_bone_angle_offset = 0x80055BE0u;  // +0x18 after nm::addr::f64_1_3 (f64, bone-5 angle offset in drive)
constexpr std::uint32_t settle_keys_wrap_limit = 0x80055BE8u;      // +0x20 after nm::addr::f64_1_3 (f64, angle wrap limit in settle_keys)
constexpr std::uint32_t blend_keys_wrap_limit = 0x80055BF0u;       // +0x28 after nm::addr::f64_1_3 (f64, angle wrap limit in blend_keys)

// Packed animation key decoding in decode_key (f64)
constexpr std::uint32_t key_angle_scale = 0x80055BF8u;      // nm::addr::f64_0p3515625 (f64, 360.0 / 1024.0 packed 10-bit angle scale)
constexpr std::uint32_t key_delta_pos_scale = 0x80055C00u;  // nm::addr::f64_0p5 (f64, 0.5 half-unit delta-position scale)

// N64 libm cosine constants in n64_cos (f64 / f32)
constexpr std::uint32_t cos_poly_c1 = 0x800562F8u;        // nm::addr::f64_minus_0p16666659550427756 (f64, cosine polynomial coeff c1)
constexpr std::uint32_t cos_poly_c2 = 0x80056300u;        // nm::addr::f64_0p008333066246082155 (f64, cosine polynomial coeff c2)
constexpr std::uint32_t cos_poly_c3 = 0x80056308u;        // nm::addr::f64_minus_0p0001980960290193795 (f64, cosine polynomial coeff c3)
constexpr std::uint32_t cos_poly_c4 = 0x80056310u;        // nm::addr::f64_2p605780637968037_e_minus_06 (f64, cosine polynomial coeff c4)
constexpr std::uint32_t cos_inv_pi = 0x80056318u;         // nm::addr::f64_0p3183098861837907 (f64, 1/pi reduction constant)
constexpr std::uint32_t cos_pi_hi = 0x80056320u;          // nm::addr::f64_3p1415926218032837 (f64, pi high part)
constexpr std::uint32_t cos_pi_lo = 0x80056328u;          // nm::addr::f64_3p178650954705639_e_minus_08 (f64, pi low part)
constexpr std::uint32_t cos_overflow_zero = 0x80056330u;  // nm::addr::f32_0 (f32, 0.0f overflow fallback)
constexpr std::uint32_t cos_round_half = 0x80056338u;     // nm::addr::f64_0p5_12 (f64, 0.5 rounding bias)
constexpr std::uint32_t cos_quadrant_half = 0x80056340u;  // nm::addr::f64_0p5_13 (f64, 0.5 quadrant offset)

// N64 libm sine constants in n64_sin (f64 / f32)
constexpr std::uint32_t sin_poly_s1 = 0x800563B8u;         // nm::addr::f64_minus_0p16666659550427756_2 (f64, sine polynomial coeff s1)
constexpr std::uint32_t sin_poly_s2 = 0x800563C0u;         // nm::addr::f64_0p008333066246082155_2 (f64, sine polynomial coeff s2)
constexpr std::uint32_t sin_poly_s3 = 0x800563C8u;         // nm::addr::f64_minus_0p0001980960290193795_2 (f64, sine polynomial coeff s3)
constexpr std::uint32_t sin_poly_s4 = 0x800563D0u;         // nm::addr::f64_2p605780637968037_e_minus_06_2 (f64, sine polynomial coeff s4)
constexpr std::uint32_t sin_inv_pi = 0x800563D8u;          // nm::addr::f64_0p3183098861837907_2 (f64, 1/pi reduction constant)
constexpr std::uint32_t sin_pi_hi = 0x800563E0u;           // nm::addr::f64_3p1415926218032837_2 (f64, pi high part)
constexpr std::uint32_t sin_pi_lo = 0x800563E8u;           // nm::addr::f64_3p178650954705639_e_minus_08_2 (f64, pi low part)
constexpr std::uint32_t sin_overflow_zero = 0x800563F0u;   // nm::addr::f32_0_2 (f32, 0.0f overflow fallback)
constexpr std::uint32_t sin_round_pos_half = 0x800563F8u;  // nm::addr::f64_0p5_14 (f64, +0.5 rounding bias)
constexpr std::uint32_t sin_round_neg_half = 0x80056400u;  // nm::addr::f64_0p5_15 (f64, -0.5 rounding bias)

// Shared N64 libm NaN fallback (f32)
constexpr std::uint32_t libm_quiet_nan_f32 = 0x80056470u;  // nm::addr::libm_quiet_nan_f32 (f32, quiet NaN result for n64_sin / n64_cos)

// =============================================================================
// Read-only skeleton & key-interpolation rodata tables (12)
// =============================================================================

constexpr std::uint32_t bone_offsets_xy = 0x80047ED0u;          // nm::addr::announce_head_offset_x (s8[20][2], skeleton bone XY offsets)
constexpr std::uint32_t bone_order = 0x80047EF8u;               // nm::addr::announce_bone_order (s8[20], skeleton traversal order)
constexpr std::uint32_t bone_parent = 0x80047F0Cu;              // nm::addr::announce_bone_parent (s8[20], skeleton parent bone indices)
constexpr std::uint32_t bone_part_flag = 0x80047F40u;           // nm::addr::announce_bone_part_flag (s8[20], bone part-scale flag / -1)
constexpr std::uint32_t body_class_scale_x = 0x80047F54u;       // nm::addr::announce_head_scale_x (f32[5], body-class X scale)
constexpr std::uint32_t body_class_scale_y = 0x80047F68u;       // nm::addr::announce_head_scale_y (f32[5], body-class Y scale)
constexpr std::uint32_t body_class_scale_z = 0x80047F7Cu;       // nm::addr::announce_head_scale_z (f32[5], body-class Z scale)
constexpr std::uint32_t body_class_offset_y = 0x80047FB8u;      // nm::addr::announce_bone_offset_y (f32[5], body-class Y offset)
constexpr std::uint32_t body_class_offset_z = 0x80047FCCu;      // nm::addr::announce_bone_offset_z (f32[5], body-class Z offset)
constexpr std::uint32_t body_class_offset_x_ptrs = 0x80047FE0u; // nm::addr::announce_bone_offset_x_ptrs (u32[], pointers to body-class X offset tables)
constexpr std::uint32_t settle_key_weights = 0x80047FF8u;       // +0x4 after nm::addr::anim_headers_need_load (f32[5], settle-key weights)
constexpr std::uint32_t blend_key_shares = 0x8004800Cu;         // +0x18 after nm::addr::anim_headers_need_load (f32[3], blend-key shares)

// =============================================================================
// Runtime bone & per-slot animation buffers (6)
// =============================================================================

constexpr std::uint32_t bone_key_last_pos = 0x80069F10u;      // nm::addr::bone_key_last_x (f32[3], last decoded bone-key position)
constexpr std::uint32_t anim_stream_state = 0x804B0000u;      // SIX_80069F20 (+0x1 = nm::addr::anim_stream_init_flags, +0x2 = nm::addr::anim_stream_buffer_index; 0xC0/slot)
constexpr std::uint32_t model_slot_body_class = 0x804B1A00u;  // SIX_8006A268 / nm::addr::model_slot_body_class (s8, 0x1/slot)
constexpr std::uint32_t model_slot_hand_pose = 0x804DC5C0u;   // SIX_80076588 / nm::addr::model_slot_hand_pose (s8, 0x1/slot)
constexpr std::uint32_t model_slot_bones = 0x804EBDC0u;       // SIX_80091CC0 / nm::addr::model_slot_bones (render nodes, 0x1810/slot, 0xDC/bone)
constexpr std::uint32_t slot_bone_bounds = 0x805254A0u;       // SIX_800A1130 / nm::addr::slot_bone_bounds (animation bone records, 0xB24/slot, 124/bone)

}  // namespace nm::host::bones_addr

// Placement bridge for pure-native SceneActor (and future pure-native Wrestler) positions
// passed by guest address into arcade_bones_drive. Returns true when `pos` resolved in
// host-native state (no RDRAM read/write needed).
bool nm_bones_read_native_place(std::uint32_t pos, float out_xyz[3], std::uint32_t* out_yaw);
bool nm_bones_write_native_place(std::uint32_t pos, const float xyz[3]);
