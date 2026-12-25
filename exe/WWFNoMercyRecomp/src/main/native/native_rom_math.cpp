// native_rom_math.cpp -- Clean native C++ core math, trig, 4x4 matrix (gu*),
// 3D vector/angle/geometry, rope distance, and RNG library (Batch 56: 55 functions).
// Direct C++ math with zero LiftFrame overhead.
//
// Layout of this file:
//   - private helpers that reproduce the console library's float sin/cos/atan bit for bit
//   - matrix builders (ortho, perspective, position, roll/pitch/heading) and writers for
//     float and 16.16 fixed-point matrices
//   - vector, distance and angle helpers used by ring/wrestler logic
//   - the two random number generators (general game RNG and per-match 0..999 pool)
// Game angles are 12-bit: 0x1000 units make a full circle, 0x800 is half a turn.

#include <cmath>
#include <cstdint>
#include <limits>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"

namespace {

// Constants for the sine polynomial and pi range reduction (pi is split into a high and
// low part so the reduction keeps full precision), plus unit conversion factors.
// kAngleToRad64 / kRadToAngle64 convert between radians and 12-bit game angles.
constexpr f64 kPiOver2 = 1.5707963267948966;
constexpr f64 kInvPi = 0.3183098861837907;
constexpr f64 kPiHi = 3.1415926218032837;
constexpr f64 kPiLo = 3.178650954705639e-08;
constexpr f64 kSinC1 = -0.16666659550427756;
constexpr f64 kSinC2 = 0.008333066246082155;
constexpr f64 kSinC3 = -0.0001980960290193795;
constexpr f64 kSinC4 = 2.605780637968037e-06;
constexpr f64 kDegToRad64 = 0.017453292222222222;
constexpr f32 kDegToRad32 = 0.017453292519943295f;
constexpr f64 kAngleToRad64 = 0.0015339807878856412;
constexpr f64 kRadToAngle64 = 651.8986469044033;

// Odd polynomial approximation of sin(r) for r already reduced to about +-pi/2.
inline f32 sin_poly(f64 r) {
    const f64 r2 = r * r;
    const f64 p = ((((kSinC4 * r2 + kSinC3) * r2 + kSinC2) * r2) + kSinC1);
    return static_cast<f32>(r + r * r2 * p);
}

// Single-precision sine matching the console library: tiny inputs are returned as-is,
// small ones go straight to the polynomial, larger ones are first reduced by the nearest
// multiple of pi (flipping sign for odd multiples). Huge values give 0, NaN gives NaN.
inline f32 n64_sinf(f32 angle) {
    const s32 exp_bits = (__builtin_bit_cast(s32, angle) >> 22) & 0x1FF;
    if (exp_bits < 0xFF) {
        if (exp_bits >= 0xE6) {
            return sin_poly(static_cast<f64>(angle));
        }
        return angle;
    }
    if (exp_bits < 0x136) {
        const f64 x = static_cast<f64>(angle);
        const f64 turns = x * kInvPi;
        const f64 rounded = (turns >= 0.0) ? (turns + 0.5) : (turns - 0.5);
        const s32 n = LIFT_TRUNC_W_D(rounded);
        const f64 nw = static_cast<f64>(n);
        const f64 reduced = (x - nw * kPiHi) - nw * kPiLo;
        const f32 res = sin_poly(reduced);
        return (n & 1) ? -res : res;
    }
    return (angle == angle) ? 0.0f : std::numeric_limits<f32>::quiet_NaN();
}

// Single-precision cosine matching the console library, computed as a sine shifted by
// half of pi. `out_v0` (optional) receives the odd/even flag the original routine left
// in the v0 register.
inline f32 n64_cosf(f32 angle, s32* out_v0 = nullptr) {
    const s32 bits = __builtin_bit_cast(s32, angle);
    const s32 exp_bits = (bits >> 22) & 0x1FF;
    if (exp_bits < 0x136) {
        const f32 mag = (angle > 0.0f) ? angle : -angle;
        const f64 x = static_cast<f64>(mag);
        const f64 turns_shifted = x * kInvPi + 0.5;
        const f64 rounded = (turns_shifted >= 0.0) ? (turns_shifted + 0.5) : (turns_shifted - 0.5);
        const s32 n = LIFT_TRUNC_W_D(rounded);
        const f64 n_half = static_cast<f64>(n) - 0.5;
        const f64 reduced = (x - n_half * kPiHi) - n_half * kPiLo;
        const f32 res = sin_poly(reduced);
        const s32 odd = n & 1;
        if (out_v0) *out_v0 = odd;
        return odd ? -res : res;
    }
    if (out_v0) *out_v0 = 0;
    return (angle == angle) ? 0.0f : std::numeric_limits<f32>::quiet_NaN();
}

// Arctangent via an 8-term continued fraction. Inputs outside [-1, 1] are inverted first
// and the result is corrected by +-pi/2.
inline f32 n64_atanf(f32 x) {
    s32 region = 0;
    f32 v = x;
    if (static_cast<f64>(v) > 1.0) {
        region = 1;
        v = 1.0f / v;
    }
    if (static_cast<f64>(v) < -1.0) {
        region = -1;
        v = 1.0f / v;
    }
    f32 acc = 0.0f;
    for (s32 k = 8; k > 0; --k) {
        const f32 kf = static_cast<f32>(k);
        acc = (kf * kf * v * v) / (2.0f * kf + 1.0f + acc);
    }
    const f32 core = v / (acc + 1.0f);
    if (region > 0) return static_cast<f32>(kPiOver2 - static_cast<f64>(core));
    if (region < 0) return static_cast<f32>(-kPiOver2 - static_cast<f64>(core));
    return core;
}

// Two-argument arctangent built on n64_atanf. Note the form: the result is pi/2 minus
// atan(x/y) for positive y, so (y, x) = (sideways, forward) gives 0 when pointing
// straight along +x and grows towards +y.
inline f32 n64_atan2f(f32 y, f32 x) {
    const f64 yd = static_cast<f64>(y);
    if (yd == 0.0) {
        return (static_cast<f64>(x) >= 0.0) ? 0.0f : 3.1415927f;
    }
    if (yd < 0.0) {
        return static_cast<f32>(-(static_cast<f64>(n64_atanf(x / y)) + kPiOver2));
    }
    return static_cast<f32>(kPiOver2 - static_cast<f64>(n64_atanf(x / y)));
}

// Converts an (x, z) direction into a 12-bit game angle; 0 points along +Z and a
// quarter turn (0x400) points along +X.
inline s32 n64_angle_of_vec(f32 x, f32 z) {
    return LIFT_TRUNC_W_D(static_cast<f64>(n64_atan2f(x, z)) * kRadToAngle64);
}

// Wraps an angle into the signed 12-bit range -0x800..0x7FF.
inline s32 n64_wrap_angle(s32 angle) {
    s32 w = angle & 0xFFF;
    if (w & 0x800) w |= ~0xFFF;
    return w;
}

// Writes a 4x4 float matrix to emulated RAM in row order.
inline void write_mtxf(u32 dst, const f32 m[4][4]) {
    for (u32 r = 0; r < 4; ++r) {
        for (u32 c = 0; c < 4; ++c) {
            nm::ref<f32>(dst + (r * 4u + c) * 4u) = m[r][c];
        }
    }
}

// Writes a 4x4 matrix in the console's fixed-point layout: 16.16 values split into a
// block of integer halves (first 0x20 bytes) followed by a block of fraction halves.
inline void write_mtx_fixed(u32 dst, const f32 m[4][4]) {
    for (u32 i = 0; i < 8; ++i) {
        const u32 r = i >> 1;
        const u32 c = (i & 1u) << 1;
        const s32 f0 = LIFT_TRUNC_W_S(m[r][c] * 65536.0f);
        const s32 f1 = LIFT_TRUNC_W_S(m[r][c + 1] * 65536.0f);
        const u32 hi = (static_cast<u32>(f0) & 0xFFFF0000u) | (static_cast<u32>(f1) >> 16);
        const u32 lo = (static_cast<u32>(f0) << 16) | (static_cast<u32>(f1) & 0xFFFFu);
        nm::ref<u32>(dst + i * 4u) = hi;
        nm::ref<u32>(dst + 0x20u + i * 4u) = lo;
    }
}

// Fills `m` with the identity matrix.
inline void fill_identity(f32 m[4][4]) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            m[r][c] = (r == c) ? 1.0f : 0.0f;
        }
    }
}

// Builds an orthographic projection for the given box, then multiplies every element
// by `scale`.
inline void build_ortho(f32 m[4][4], f32 left, f32 right, f32 bottom, f32 top, f32 near_p, f32 far_p, f32 scale) {
    fill_identity(m);
    const f32 w = right - left;
    const f32 h = top - bottom;
    const f32 d = far_p - near_p;
    m[0][0] = 2.0f / w;
    m[1][1] = 2.0f / h;
    m[2][2] = -2.0f / d;
    m[3][0] = -(right + left) / w;
    m[3][1] = -(top + bottom) / h;
    m[3][2] = -(far_p + near_p) / d;
    m[3][3] = 1.0f;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            m[r][c] *= scale;
        }
    }
}

// Computes the 16-bit perspective normalisation factor derived from near + far
// (clamped to 0xFFFF for tiny ranges and never zero).
inline s16 compute_persp_norm(f32 near_p, f32 far_p) {
    const f64 sum = static_cast<f64>(near_p + far_p);
    if (sum <= 2.0) {
        return static_cast<s16>(0xFFFF);
    }
    const f64 val = 131072.0 / sum;
    constexpr f64 kTwoPow31 = 2147483648.0;
    const u32 iv = (val >= kTwoPow31)
                       ? (static_cast<u32>(LIFT_TRUNC_W_D(val - kTwoPow31)) | 0x80000000u)
                       : static_cast<u32>(LIFT_TRUNC_W_D(val));
    return ((iv & 0xFFFFu) == 0u) ? static_cast<s16>(1) : static_cast<s16>(iv);
}

// Builds a perspective projection (fovy in degrees), scaled by `scale`. If `persp_norm`
// is given it also receives the 16-bit perspective normalisation factor derived from
// near + far (clamped to 0xFFFF for tiny ranges and never zero).
inline void build_perspective(f32 m[4][4], P<s16> persp_norm, f32 fovy, f32 aspect, f32 near_p, f32 far_p, f32 scale) {
    fill_identity(m);
    const f32 half = static_cast<f32>(static_cast<f64>(fovy) * kDegToRad64) / 2.0f;
    const f32 cot = n64_cosf(half) / n64_sinf(half);
    const f32 nf = near_p - far_p;
    m[0][0] = cot / aspect;
    m[1][1] = cot;
    m[2][2] = (near_p + far_p) / nf;
    m[2][3] = -1.0f;
    m[3][2] = (2.0f * near_p * far_p) / nf;
    m[3][3] = 0.0f;
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            m[r][c] *= scale;
        }
    }
    if (persp_norm != NULL) {
        *persp_norm = compute_persp_norm(near_p, far_p);
    }
}

// Builds a model matrix: rotation from roll/pitch/heading (degrees) with a uniform
// `scale`, and (x, y, z) as the translation row.
inline void build_position(f32 m[4][4], f32 roll, f32 pitch, f32 heading, f32 scale, f32 x, f32 y, f32 z) {
    const f32 ar = roll * kDegToRad32;
    const f32 ap = pitch * kDegToRad32;
    const f32 ah = heading * kDegToRad32;
    const f32 sr = n64_sinf(ar), cr = n64_cosf(ar);
    const f32 sp = n64_sinf(ap), cp = n64_cosf(ap);
    const f32 sh = n64_sinf(ah), ch = n64_cosf(ah);
    const f32 sr_sp = sr * sp;
    const f32 cr_sp = cr * sp;

    m[0][0] = (cp * ch) * scale;
    m[0][1] = (cp * sh) * scale;
    m[0][2] = (-sp) * scale;
    m[0][3] = 0.0f;

    m[1][0] = ((sr_sp * ch) - (cr * sh)) * scale;
    m[1][1] = ((sr_sp * sh) + (cr * ch)) * scale;
    m[1][2] = (sr * cp) * scale;
    m[1][3] = 0.0f;

    m[2][0] = ((cr_sp * ch) + (sr * sh)) * scale;
    m[2][1] = ((cr_sp * sh) - (sr * ch)) * scale;
    m[2][2] = (cr * cp) * scale;
    m[2][3] = 0.0f;

    m[3][0] = x;
    m[3][1] = y;
    m[3][2] = z;
    m[3][3] = 1.0f;
}

// Builds a pure rotation matrix from roll, pitch and heading in degrees.
inline void build_rotate_rpy(f32 m[4][4], f32 roll, f32 pitch, f32 heading) {
    const f32 ar = roll * kDegToRad32;
    const f32 ap = pitch * kDegToRad32;
    const f32 ah = heading * kDegToRad32;
    const f32 sr = n64_sinf(ar), cr = n64_cosf(ar);
    const f32 sp = n64_sinf(ap), cp = n64_cosf(ap);
    const f32 sh = n64_sinf(ah), ch = n64_cosf(ah);
    const f32 sr_sp = sr * sp;
    const f32 cr_sp = cr * sp;

    fill_identity(m);
    m[0][0] = cp * ch;
    m[0][1] = cp * sh;
    m[0][2] = -sp;
    m[1][0] = (sr_sp * ch) - (cr * sh);
    m[1][1] = (sr_sp * sh) + (cr * ch);
    m[1][2] = sr * cp;
    m[2][0] = (cr_sp * ch) + (sr * sh);
    m[2][1] = (cr_sp * sh) - (sr * ch);
    m[2][2] = cr * cp;
}

// Advances the general game RNG. With s4 = seed * 4 the new seed is
// ((s4 + 2) * (s4 + 3)) >> 2; the new seed is also the returned value.
inline u32 step_game_random() {
    const s32 s4 = static_cast<s32>(static_cast<u32>(nm::game_random())) * 4;
    const u32 next = static_cast<u32>((s4 + 2) * (s4 + 3)) >> 2;
    nm::game_random() = next;
    return next;
}

// Advances the per-match linear congruential generator (multiplier 0x5D588B65, odd
// increment chosen at match seed time) and returns a value in 0..999. Draws whose low
// 20 bits divided by 1000 land at 1000 or above are thrown away and redrawn.
inline u32 step_lcg_below_1000() {
    const s32 inc = nm::match_random_increment();
    u32 q;
    do {
        const s32 st = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::match_random_state())) * 0x5D588B65u + static_cast<u32>(inc));
        nm::match_random_state() = st;
        q = static_cast<u32>(st & 0xFFFFF) / 1000u;
    } while (static_cast<s32>(q) >= 1000);
    return q;
}

// Turns a 12-bit angle towards `target` by at most `step`, taking the shorter way round
// and snapping to the target instead of overshooting. Result is masked to 0..0xFFF.
inline s32 step_turn_toward_12bit(s32 angle, s32 target, s32 step) {
    s32 cur = angle;
    if (cur != target) {
        if (((cur - target) & 0x800) == 0) {
            cur -= step;
            if (((cur - target) & 0x800) != 0) cur = target;
        } else {
            cur += step;
            if (((cur - target) & 0x800) == 0) cur = target;
        }
    }
    return cur & 0xFFF;
}

}  // namespace

namespace native {

// ---- Scalar math & trig ----

// Arctangent of `x` in radians (console-accurate).
f32 math_atanf(f32 x) { return n64_atanf(x); }

// Two-argument arctangent in radians (console-accurate, see n64_atan2f).
f32 math_atan2f(f32 y, f32 x) {
    return n64_atan2f(y, x);
}

// Absolute value of a float.
f32 math_fabsf(f32 value) { return (static_cast<f64>(value) < 0.0) ? -value : value; }

// Square root of a float.
f32 math_sqrtf(f32 value) { return sqrtf(value); }

// Sine of an angle in radians (console-accurate).
f32 math_sinf(f32 angle) { return n64_sinf(angle); }

// Cosine of an angle in radians (console-accurate). Also leaves the quadrant parity
// flag in the v0 register, as the original routine did.
f32 math_cosf(f32 angle) {
    s32 v0 = 0;
    return n64_cosf(angle, &v0);
}

// Absolute value of an integer.
s32 math_iabs(s32 value) { return (value < 0) ? -value : value; }

// Wraps an angle in degrees into the range (-180, 180].
f32 math_wrap_degrees(f32 degrees) {
    f32 v = degrees;
    f64 d = static_cast<f64>(v);
    if (d >= 0.0) {
        while (d > 180.0) {
            v = static_cast<f32>(d - 360.0);
            d = static_cast<f64>(v);
        }
    } else {
        while (d <= -180.0) {
            v = static_cast<f32>(d + 360.0);
            d = static_cast<f64>(v);
        }
    }
    return v;
}

// Signed shortest turn in degrees from `from_angle` to `to_angle`.
f32 math_angle_from_to(f32 from_angle, f32 to_angle) {
    return math_wrap_degrees(to_angle - from_angle);
}

// ---- 4x4 Float & Fixed-Point Matrices (gu*) ----

// Writes the identity matrix to a float matrix in emulated RAM.
void math_mtx_identity(P<void> matrix) {
    f32 m[4][4];
    fill_identity(m);
    write_mtxf(matrix.a, m);
}

// Builds a float scale matrix. x/y/z are raw float bit patterns passed as integers and
// are stored directly on the diagonal.
void math_mtx_scale(P<void> matrix, s32 x, s32 y, s32 z) {
    const auto m = nm::view::MtxFView(matrix);
    for (u32 i = 0; i < 16u; ++i) nm::ref<u32>(matrix.a + i * 4u) = 0u;
    m.at<u32>(nm::field::MtxF::m00) = static_cast<u32>(x);
    m.at<u32>(nm::field::MtxF::m11) = static_cast<u32>(y);
    m.at<u32>(nm::field::MtxF::m22) = static_cast<u32>(z);
    m.at<u32>(nm::field::MtxF::m33) = 0x3F800000u;
}

// Builds a float translation matrix (identity plus x/y/z in the last row). x/y/z are
// raw float bit patterns.
void math_mtx_translate(P<void> matrix, s32 x, s32 y, s32 z) {
    const auto m = nm::view::MtxFView(matrix);
    for (u32 i = 0; i < 16u; ++i) nm::ref<u32>(matrix.a + i * 4u) = 0u;
    m.at<u32>(nm::field::MtxF::m00) = 0x3F800000u;
    m.at<u32>(nm::field::MtxF::m11) = 0x3F800000u;
    m.at<u32>(nm::field::MtxF::m22) = 0x3F800000u;
    m.at<u32>(nm::field::MtxF::m30) = static_cast<u32>(x);
    m.at<u32>(nm::field::MtxF::m31) = static_cast<u32>(y);
    m.at<u32>(nm::field::MtxF::m32) = static_cast<u32>(z);
    m.at<u32>(nm::field::MtxF::m33) = 0x3F800000u;
}

// Overwrites only the translation row of an existing float matrix.
void math_mtx_set_translation(P<void> matrix, s32 x, s32 y, s32 z) {
    const auto m = nm::view::MtxFView(matrix);
    m.at<u32>(nm::field::MtxF::m30) = static_cast<u32>(x);
    m.at<u32>(nm::field::MtxF::m31) = static_cast<u32>(y);
    m.at<u32>(nm::field::MtxF::m32) = static_cast<u32>(z);
}

// Converts a float matrix to the console's 16.16 fixed-point matrix layout.
void math_mtx_f2l(P<void> float_matrix, P<void> fixed_matrix) {
    const u32 src = float_matrix.a;
    const u32 dst = fixed_matrix.a;
    for (u32 i = 0; i < 8; ++i) {
        const s32 f0 = LIFT_TRUNC_W_S(static_cast<f32>(nm::ref<f32>(src + i * 8u)) * 65536.0f);
        const s32 f1 = LIFT_TRUNC_W_S(static_cast<f32>(nm::ref<f32>(src + i * 8u + 4u)) * 65536.0f);
        nm::ref<u32>(dst + i * 4u) = (static_cast<u32>(f0) & 0xFFFF0000u) | (static_cast<u32>(f1) >> 16);
        nm::ref<u32>(dst + 0x20u + i * 4u) = (static_cast<u32>(f0) << 16) | (static_cast<u32>(f1) & 0xFFFFu);
    }
}

// Multiplies two float matrices: result = a * b. The inputs are copied first, so
// `result` may alias either of them.
void math_mtx_cat_f(P<void> a, s32 b, P<void> result) {
    f32 ma[4][4], mb[4][4], mc[4][4];
    const u32 pa = a.a;
    const u32 pb = static_cast<u32>(b);
    for (u32 r = 0; r < 4; ++r) {
        for (u32 c = 0; c < 4; ++c) {
            ma[r][c] = nm::ref<f32>(pa + (r * 4u + c) * 4u);
            mb[r][c] = nm::ref<f32>(pb + (r * 4u + c) * 4u);
        }
    }
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            mc[r][c] = (ma[r][0] * mb[0][c]) + (ma[r][1] * mb[1][c]) +
                       (ma[r][2] * mb[2][c]) + (ma[r][3] * mb[3][c]);
        }
    }
    write_mtxf(result.a, mc);
}

// Transforms a point by a float matrix (column layout: basis vectors in rows 0..2,
// translation in row 3) and writes all three coordinates.
void math_mtx_transform_point(P<void> matrix, f32 x, f32 y, f32 z, P<f32> out_x, P<f32> out_y, P<f32> out_z) {
    const auto m = nm::view::MtxFView(matrix);
    nm::state::write_f32_point_coord(out_x.a, (m.m00() * x) + (m.m10() * y) + (m.m20() * z) + m.m30());
    nm::state::write_f32_point_coord(out_y.a, (m.m01() * x) + (m.m11() * y) + (m.m21() * z) + m.m31());
    nm::state::write_f32_point_coord(out_z.a, (m.m02() * x) + (m.m12() * y) + (m.m22() * z) + m.m32());
}

// Transforms a point by a matrix stored the other way round (each output coordinate
// uses one row of four consecutive floats, translation as the 4th element).
void math_mtx_transform_point_rows(P<void> matrix, f32 x, f32 y, f32 z, P<f32> out_x, P<f32> out_y, P<f32> out_z) {
    const auto m = nm::view::MtxFView(matrix);
    nm::state::write_f32_point_coord(out_x.a, (m.m00() * x) + (m.m01() * y) + (m.m02() * z) + m.m03());
    nm::state::write_f32_point_coord(out_y.a, (m.m10() * x) + (m.m11() * y) + (m.m12() * z) + m.m13());
    nm::state::write_f32_point_coord(out_z.a, (m.m20() * x) + (m.m21() * y) + (m.m22() * z) + m.m23());
}

// Same as math_mtx_transform_point but only produces the X and Z coordinates.
void math_mtx_transform_point_xz(P<void> matrix, f32 x, f32 y, f32 z, P<f32> out_x, P<f32> out_z) {
    const auto m = nm::view::MtxFView(matrix);
    nm::state::write_f32_point_coord(out_x.a, (m.m00() * x) + (m.m10() * y) + (m.m20() * z) + m.m30());
    nm::state::write_f32_point_coord(out_z.a, (m.m02() * x) + (m.m12() * y) + (m.m22() * z) + m.m32());
}

// Builds the game's simplified perspective matrix from fovy (degrees, converted with
// the game's own degrees-to-radians constant), aspect and the near/far planes. Uses
// tan(fovy / 2) rather than the usual cotangent form.
void math_mtx_perspective_simple(s32 matrix, f32 fovy, f32 aspect, f32 near_p, f32 far_p) {
    f32 m[4][4];
    fill_identity(m);
    const f32 ang = fovy * nm::degrees_to_radians() * 0.5f;
    const f32 cot = n64_sinf(ang) / n64_cosf(ang);
    const f32 df = static_cast<f32>(1.0 / (2.0 * static_cast<f64>(near_p) * static_cast<f64>(far_p)));
    m[0][0] = cot * aspect;
    m[1][1] = cot;
    m[2][2] = 0.0f;
    m[2][3] = (near_p - far_p) * df;
    m[3][2] = -1.0f;
    m[3][3] = (near_p + far_p) * df;
    write_mtxf(static_cast<u32>(matrix), m);
}

// Orthographic projection written as a float matrix.
void math_gu_ortho_f(s32 float_matrix, f32 left, f32 right, f32 bottom, f32 top, f32 near_p, f32 far_p, f32 scale) {
    f32 m[4][4];
    build_ortho(m, left, right, bottom, top, near_p, far_p, scale);
    write_mtxf(static_cast<u32>(float_matrix), m);
}

// Orthographic projection written as a fixed-point matrix.
void math_gu_ortho(s32 fixed_matrix, f32 left, f32 right, f32 bottom, f32 top, f32 near_p, f32 far_p, f32 scale) {
    f32 m[4][4];
    build_ortho(m, left, right, bottom, top, near_p, far_p, scale);
    write_mtx_fixed(static_cast<u32>(fixed_matrix), m);
}

// Perspective projection written as a float matrix; also fills `perspective_normal`.
void math_gu_perspective_f(s32 float_matrix, P<s16> perspective_normal, f32 fovy, f32 aspect, f32 near_p, f32 far_p, f32 scale) {
    f32 m[4][4];
    build_perspective(m, perspective_normal, fovy, aspect, near_p, far_p, scale);
    write_mtxf(static_cast<u32>(float_matrix), m);
}

// Perspective projection written as a fixed-point matrix; also fills `perspective_normal`.
void math_gu_perspective(s32 fixed_matrix, P<s16> perspective_normal, f32 fovy, f32 aspect, f32 near_p, f32 far_p, f32 scale) {
    f32 m[4][4];
    build_perspective(m, perspective_normal, fovy, aspect, near_p, far_p, scale);
    write_mtx_fixed(static_cast<u32>(fixed_matrix), m);
}

// Rotation + uniform scale + translation written as a float matrix.
void math_gu_position_f(P<void> float_matrix, f32 roll, f32 pitch, f32 heading, f32 scale, f32 x, f32 y, f32 z) {
    f32 m[4][4];
    build_position(m, roll, pitch, heading, scale, x, y, z);
    write_mtxf(float_matrix.a, m);
}

// Rotation + uniform scale + translation written as a fixed-point matrix.
void math_gu_position(s32 fixed_matrix, f32 roll, f32 pitch, f32 heading, f32 scale, f32 x, f32 y, f32 z) {
    f32 m[4][4];
    build_position(m, roll, pitch, heading, scale, x, y, z);
    write_mtx_fixed(static_cast<u32>(fixed_matrix), m);
}

// Roll/pitch/heading rotation written as a float matrix. Also leaves
// sin(roll) * sin(heading) in the f12 register like the original code did.
void math_gu_rotate_rpy_f(s32 float_matrix, f32 roll, f32 pitch, f32 heading) {
    f32 m[4][4];
    build_rotate_rpy(m, roll, pitch, heading);
    write_mtxf(static_cast<u32>(float_matrix), m);
}

// Roll/pitch/heading rotation written as a fixed-point matrix.
void math_gu_rotate_rpy(s32 fixed_matrix, f32 roll, f32 pitch, f32 heading) {
    f32 m[4][4];
    build_rotate_rpy(m, roll, pitch, heading);
    write_mtx_fixed(static_cast<u32>(fixed_matrix), m);
}

// ---- 3D Vector, Angle & Ring Geometry ----

// Normalises the vector (x, y, z) in place to unit length.
void math_gu_normalize(P<f32> x, P<f32> y, P<f32> z) {
    const f32 vx = *x, vy = *y, vz = *z;
    const f32 inv = 1.0f / sqrtf((vz * vz) + ((vx * vx) + (vy * vy)));
    *x = vx * inv;
    *y = vy * inv;
    *z = vz * inv;
}

// Distance from a point to one side of the ring ropes, which sit 230 units from the
// centre: side 0 = +Z, 1 = +X, 2 = -Z, 3 = -X. Any other side returns 230.
f32 math_distance_to_rope_side(s32 side, P<void> point) {
    f32 px, py, pz;
    nm::state::read_vec3f(point.a, px, py, pz);
    (void)py;
    switch (side) {
        case 0: return static_cast<f32>(230.0 - static_cast<f64>(pz));
        case 1: return static_cast<f32>(230.0 - static_cast<f64>(px));
        case 2: return static_cast<f32>(static_cast<f64>(pz) + 230.0);
        case 3: return static_cast<f32>(static_cast<f64>(px) + 230.0);
        default: return 230.0f;
    }
}

// Turns a 12-bit angle towards `target` by at most `step` (see step_turn_toward_12bit).
s32 math_turn_angle_toward_by(s32 angle, s32 target, s32 step) {
    return step_turn_toward_12bit(angle, target, step);
}

// Same turning rule, used for the spinning menu angles.
s32 math_turn_menu_angle_toward(s32 angle, s32 target, s32 step) {
    return step_turn_toward_12bit(angle, target, step);
}

// Wraps an angle into the signed 12-bit range -0x800..0x7FF.
s32 math_wrap_angle(s32 angle) { return n64_wrap_angle(angle); }

// Adds two game angles and wraps the result into the signed 12-bit range.
s32 math_add_angles(s32 angle, s32 delta) {
    return static_cast<s32>(n64_wrap_angle(angle + delta));
}

// Converts a 12-bit game angle to radians.
f32 math_angle_to_radians(s32 angle) {
    return static_cast<f32>(static_cast<f64>(angle) * kAngleToRad64);
}

// Converts radians to a 12-bit game angle (truncating).
s32 math_radians_to_angle(f32 radians) {
    return LIFT_TRUNC_W_D(static_cast<f64>(radians) * kRadToAngle64);
}

// Returns which of four 90-degree sectors (0..3) an angle falls in. The sectors are
// centred on the axes, so sector 0 covers -45..+45 degrees.
s32 math_angle_quadrant(s32 angle) { return ((angle + 0x1200) / 1024) & 3; }

// Returns which of eight 45-degree sectors (0..7) an angle falls in, centred on the
// eight compass directions.
s32 math_angle_octant(s32 angle) { return ((angle + 0x1100) / 512) & 7; }

// Signed shortest difference a - b between two game angles (result within half a turn).
s32 math_angle_difference(s32 a, s32 b) {
    s32 diff = a - b;
    const s32 mag = (diff < 0) ? -diff : diff;
    if (mag >= 0x801) {
        diff += (diff >= 0) ? -0x1000 : 0x1000;
    }
    return diff;
}

// Turns `*angle` towards `target` by `step`. Returns 1 and snaps to the target when it
// is closer than one step, otherwise applies the step and returns 0.
s32 math_turn_angle_toward(P<s32> angle, s32 target, s32 step) {
    const s32 cur = nm::state::read_s32_angle(angle.a);
    const s32 diff = math_angle_difference(target, cur);
    const s32 mag = (diff < 0) ? -diff : diff;
    if (mag < step) {
        nm::state::write_s32_angle(angle.a, target);
        return 1;
    }
    const s32 delta = (diff < 0) ? -step : step;
    nm::state::write_s32_angle(angle.a, n64_wrap_angle(cur + delta));
    return 0;
}

// Rotates `offset` around the vertical axis by `angle` and adds it to `origin` (a null
// origin counts as zero). Only the X and Z of `out` are written.
void math_rotate_offset_xz(P<void> origin, P<void> offset, s32 angle, P<void> out) {
    f32 ox = 0.0f, oy = 0.0f, oz = 0.0f;
    if (origin != NULL) {
        nm::state::read_vec3f(origin.a, ox, oy, oz);
    }
    const f32 rad = math_angle_to_radians(angle);
    const f32 ca = n64_cosf(rad);
    const f32 sa = n64_sinf(rad);
    f32 dx, dy, dz;
    nm::state::read_vec3f(offset.a, dx, dy, dz);
    (void)oy;
    (void)dy;
    nm::state::write_vec2_xz(out.a, ox + (dx * ca + dz * sa), oz + (dz * ca - dx * sa));
}

// out = end_point - start_point.
void math_vec3_sub(P<void> start_point, P<void> end_point, P<void> out) {
    f32 sx, sy, sz, ex, ey, ez;
    nm::state::read_vec3f(start_point.a, sx, sy, sz);
    nm::state::read_vec3f(end_point.a, ex, ey, ez);
    nm::state::write_vec3f(out.a, ex - sx, ey - sy, ez - sz);
}

// Length of a 3D vector.
f32 math_vec3_length(P<void> v) {
    f32 x, y, z;
    nm::state::read_vec3f(v.a, x, y, z);
    const f32 len2 = (x * x) + (y * y) + (z * z);
    return sqrtf(len2);
}

// Length of the flat (x, z) vector.
f32 math_length_xz(f32 x, f32 z) {
    return sqrtf((x * x) + (z * z));
}

// Flat ground distance between two points (ignores height).
f32 math_distance_xz(s32 a, s32 b) {
    f32 ax, ay, az, bx, by, bz;
    nm::state::read_vec3f(static_cast<u32>(a), ax, ay, az);
    nm::state::read_vec3f(static_cast<u32>(b), bx, by, bz);
    (void)ay;
    (void)by;
    const f32 dx = bx - ax;
    const f32 dz = bz - az;
    return sqrtf((dx * dx) + (dz * dz));
}

// 12-bit game angle of the direction (x, z).
s32 math_angle_of_vector(f32 x, f32 z) {
    return static_cast<s32>(n64_angle_of_vec(x, z));
}

// 12-bit game angle from point `a` towards point `b` on the ground plane.
s32 math_angle_to(s32 a, s32 b) {
    f32 ax, ay, az, bx, by, bz;
    nm::state::read_vec3f(static_cast<u32>(a), ax, ay, az);
    nm::state::read_vec3f(static_cast<u32>(b), bx, by, bz);
    (void)ay;
    (void)by;
    const f32 dx = bx - ax;
    const f32 dz = bz - az;
    return static_cast<s32>(n64_angle_of_vec(dx, dz));
}

// Builds a flat vector of the given length pointing along a game angle (Y is zeroed).
void math_vector_from_angle(s32 angle, f32 length, P<void> out) {
    const f32 rad = math_angle_to_radians(angle);
    nm::state::write_vec3f(out.a, length * n64_sinf(rad), 0.0f, length * n64_cosf(rad));
}

// Measures the offset between two points. Returns the ground (XZ) distance. If `out` is
// given it receives nine floats: dx, dy, dz, the lengths in the YZ / XZ / XY planes and
// the matching angles; the XZ angle bits are also left in the v1 register.
f32 math_measure_between_points(s32 from, s32 to, P<f32> out) {
    f32 fx, fy, fz, tx, ty, tz;
    nm::state::read_vec3f(static_cast<u32>(from), fx, fy, fz);
    nm::state::read_vec3f(static_cast<u32>(to), tx, ty, tz);
    const f32 dx = tx - fx;
    const f32 dy = ty - fy;
    const f32 dz = tz - fz;
    const f32 lyz = sqrtf(dy * dy + dz * dz);
    const f32 lxz = sqrtf(dx * dx + dz * dz);
    const f32 lxy = sqrtf(dx * dx + dy * dy);
    const f32 azy = static_cast<f32>(n64_angle_of_vec(dz, dy));
    const f32 axz = static_cast<f32>(n64_angle_of_vec(dx, dz));
    const f32 axy = static_cast<f32>(n64_angle_of_vec(dx, dy));

    if (out != NULL) {
        const u32 po = out.a;
        nm::ref<f32>(po + 0x00u) = dx;
        nm::ref<f32>(po + 0x04u) = dy;
        nm::ref<f32>(po + 0x08u) = dz;
        nm::ref<f32>(po + 0x0Cu) = lyz;
        nm::ref<f32>(po + 0x10u) = lxz;
        nm::ref<f32>(po + 0x14u) = lxy;
        nm::ref<f32>(po + 0x18u) = azy;
        nm::ref<f32>(po + 0x1Cu) = axz;
        nm::ref<f32>(po + 0x20u) = axy;
        nm::state::on_rdram_write_range(po, 0x24u);
    }
    return lxz;
}

// Returns the 90-degree sector (0..3) that a vector's ground direction falls in.
s32 math_quadrant_of_vector(P<void> v) {
    f32 vx, vy, vz;
    nm::state::read_vec3f(v.a, vx, vy, vz);
    (void)vy;
    const s32 ang = n64_angle_of_vec(vx, vz);
    return ((ang + 0x1200) / 1024) & 3;
}

// Converts a 16-bit integer vertex position to a float vector. Returns `out`.
s32 math_short_vec_to_float(P<void> src, s32 out) {
    const auto sv = nm::view::VertexView(src);
    nm::state::write_vec3f(static_cast<u32>(out),
        static_cast<f32>(static_cast<s16>(sv.x())),
        static_cast<f32>(static_cast<s16>(sv.y())),
        static_cast<f32>(static_cast<s16>(sv.z())));
    return out;
}

// Normalises a float vector in place.
void math_vec3_normalize_native(nm::Vec3f& v) {
    const f32 len = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
    v.x /= len;
    v.y /= len;
    v.z /= len;
}

// Normalises a float vector in place.
void math_vec3_normalize(s32 v) {
    nm::Vec3f vec = math_read_vec3(static_cast<u32>(v));
    math_vec3_normalize_native(vec);
    math_write_vec3(static_cast<u32>(v), vec);
}

// out = a + b. Returns `out`.
s32 math_vec3_add(P<void> a, P<void> b, s32 out) {
    f32 ax, ay, az, bx, by, bz;
    nm::state::read_vec3f(a.a, ax, ay, az);
    nm::state::read_vec3f(b.a, bx, by, bz);
    nm::state::write_vec3f(static_cast<u32>(out), ax + bx, ay + by, az + bz);
    return out;
}

// out = v * scale. Returns `out`.
s32 math_vec3_scale(P<void> v, f32 scale, s32 out) {
    f32 vx, vy, vz;
    nm::state::read_vec3f(v.a, vx, vy, vz);
    nm::state::write_vec3f(static_cast<u32>(out), vx * scale, vy * scale, vz * scale);
    return out;
}

// out = a x b (cross product).
void math_vec3_cross(P<void> a, P<void> b, P<void> out) {
    f32 ax, ay, az, bx, by, bz;
    nm::state::read_vec3f(a.a, ax, ay, az);
    nm::state::read_vec3f(b.a, bx, by, bz);
    nm::state::write_vec3f(out.a, (ay * bz) - (az * by), (az * bx) - (ax * bz), (ax * by) - (ay * bx));
}

// Dot product of two vectors.
f32 math_vec3_dot(P<void> a, P<void> b) {
    f32 ax, ay, az, bx, by, bz;
    nm::state::read_vec3f(a.a, ax, ay, az);
    nm::state::read_vec3f(b.a, bx, by, bz);
    return (ax * bx) + (ay * by) + (az * bz);
}

// Cosine of the angle between two vectors (dot product of their unit vectors).
f32 math_vec3_cos_between(P<void> a, P<void> b) {
    f32 ax, ay, az, bx, by, bz;
    nm::state::read_vec3f(a.a, ax, ay, az);
    nm::state::read_vec3f(b.a, bx, by, bz);
    const f32 la = sqrtf(ax * ax + ay * ay + az * az);
    const f32 lb = sqrtf(bx * bx + by * by + bz * bz);
    ax /= la; ay /= la; az /= la;
    bx /= lb; by /= lb; bz /= lb;
    return (ax * bx) + (ay * by) + (az * bz);
}

// Unit normal of triangle a-b-c, computed as (b - a) x (c - b) and normalised.
void math_triangle_normal(s32 a, s32 b, s32 c, s32 out) {
    f32 ax, ay, az, bx, by, bz, cx, cy, cz;
    nm::state::read_vec3f(static_cast<u32>(a), ax, ay, az);
    nm::state::read_vec3f(static_cast<u32>(b), bx, by, bz);
    nm::state::read_vec3f(static_cast<u32>(c), cx, cy, cz);
    const f32 abx = bx - ax;
    const f32 aby = by - ay;
    const f32 abz = bz - az;
    const f32 bcx = cx - bx;
    const f32 bcy = cy - by;
    const f32 bcz = cz - bz;
    const f32 nx = (aby * bcz) - (abz * bcy);
    const f32 ny = (abz * bcx) - (abx * bcz);
    const f32 nz = (abx * bcy) - (aby * bcx);
    const f32 len = sqrtf(nx * nx + ny * ny + nz * nz);
    nm::state::write_vec3f(static_cast<u32>(out), nx / len, ny / len, nz / len);
}

// ---- RNG Engine ----

// Advances the general game RNG and returns the new value.
s32 math_next_random(void) {
    const u32 next = step_game_random();
    return static_cast<s32>(next);
}

// Draws a value in 0..999 straight from the per-match generator.
u32 math_lcg_below_1000(void) { return step_lcg_below_1000(); }

// Seeds the per-match generator from the general RNG: takes a state, burns `skip`
// extra draws, picks an odd increment, then pre-fills a pool of 32 values in 0..999.
void math_seed_match_random(s32 skip) {
    nm::match_random_state() = static_cast<s32>(step_game_random());
    for (s32 i = 0; i < skip; ++i) {
        (void)step_game_random();
    }
    nm::match_random_increment() = static_cast<s32>(step_game_random() | 1u);
    for (u32 j = 0; j < 32u; ++j) {
        nm::ref<s16>(nm::addr::match_random_pool + j * 2u) = static_cast<s16>(step_lcg_below_1000());
    }
}

// Returns a match random number in 0..999. A pool slot is chosen with the general RNG,
// its value is handed out, and the slot is refilled from the per-match generator.
s32 math_random_0_to_999(void) {
    const u32 idx = step_game_random() & 0x1Fu;
    const u32 slot = nm::addr::match_random_pool + idx * 2u;
    const s32 picked = static_cast<s16>(nm::ref<s16>(slot));
    nm::ref<s16>(slot) = static_cast<s16>(step_lcg_below_1000());
    return picked;
}

// ---- Native C++ Vector/Matrix Helpers (no RDRAM LiftFrame scratch) ----

nm::Vec3f math_read_vec3(u32 addr) {
    nm::Vec3f v{};
    nm::state::read_vec3f(addr, v.x, v.y, v.z);
    return v;
}

void math_write_vec3(u32 addr, const nm::Vec3f& v) {
    nm::state::write_vec3f(addr, v.x, v.y, v.z);
}

void math_gu_perspective_f_native(s32 float_matrix, s16* perspective_normal, f32 fovy, f32 aspect, f32 near_p, f32 far_p, f32 scale) {
    f32 m[4][4];
    build_perspective(m, P<s16>(0), fovy, aspect, near_p, far_p, scale);
    if (perspective_normal != nullptr) {
        *perspective_normal = compute_persp_norm(near_p, far_p);
    }
    write_mtxf(static_cast<u32>(float_matrix), m);
}

void math_gu_position_f_native(f32 m[4][4], f32 roll, f32 pitch, f32 heading, f32 scale, f32 x, f32 y, f32 z) {
    build_position(m, roll, pitch, heading, scale, x, y, z);
}

void math_gu_rotate_rpy_f_native(f32 m[4][4], f32 roll, f32 pitch, f32 heading) {
    build_rotate_rpy(m, roll, pitch, heading);
}

void math_mtx_cat_f_native(const f32 a[4][4], const f32 b[4][4], f32 result[4][4]) {
    f32 mc[4][4];
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            mc[r][c] = (a[r][0] * b[0][c]) + (a[r][1] * b[1][c]) +
                       (a[r][2] * b[2][c]) + (a[r][3] * b[3][c]);
        }
    }
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            result[r][c] = mc[r][c];
        }
    }
}

void math_mtx_transform_point_native(const f32 m[4][4], f32 x, f32 y, f32 z, f32& out_x, f32& out_y, f32& out_z) {
    out_x = (m[0][0] * x) + (m[1][0] * y) + (m[2][0] * z) + m[3][0];
    out_y = (m[0][1] * x) + (m[1][1] * y) + (m[2][1] * z) + m[3][1];
    out_z = (m[0][2] * x) + (m[1][2] * y) + (m[2][2] * z) + m[3][2];
}

void math_mtx_transform_point_out(P<void> matrix, f32 x, f32 y, f32 z, f32& out_x, f32& out_y, f32& out_z) {
    const auto m = nm::view::MtxFView(matrix);
    out_x = (m.m00() * x) + (m.m10() * y) + (m.m20() * z) + m.m30();
    out_y = (m.m01() * x) + (m.m11() * y) + (m.m21() * z) + m.m31();
    out_z = (m.m02() * x) + (m.m12() * y) + (m.m22() * z) + m.m32();
}

void math_rotate_offset_xz_native(const nm::Vec3f* origin, const nm::Vec3f& offset, s32 angle, nm::Vec3f& out) {
    const f32 ox = origin ? origin->x : 0.0f;
    const f32 oz = origin ? origin->z : 0.0f;
    const f32 rad = math_angle_to_radians(angle);
    const f32 ca = n64_cosf(rad);
    const f32 sa = n64_sinf(rad);
    out.x = ox + (offset.x * ca + offset.z * sa);
    out.z = oz + (offset.z * ca - offset.x * sa);
}

f32 math_measure_between_points_native(const nm::Vec3f& from, const nm::Vec3f& to, f32 out[9]) {
    const f32 dx = to.x - from.x;
    const f32 dy = to.y - from.y;
    const f32 dz = to.z - from.z;
    const f32 lyz = sqrtf(dy * dy + dz * dz);
    const f32 lxz = sqrtf(dx * dx + dz * dz);
    const f32 lxy = sqrtf(dx * dx + dy * dy);
    const f32 azy = static_cast<f32>(n64_angle_of_vec(dz, dy));
    const f32 axz = static_cast<f32>(n64_angle_of_vec(dx, dz));
    const f32 axy = static_cast<f32>(n64_angle_of_vec(dx, dy));
    if (out != nullptr) {
        out[0] = dx;
        out[1] = dy;
        out[2] = dz;
        out[3] = lyz;
        out[4] = lxz;
        out[5] = lxy;
        out[6] = azy;
        out[7] = axz;
        out[8] = axy;
    }
    return lxz;
}

f32 math_distance_xz_native(const nm::Vec3f& a, const nm::Vec3f& b) {
    const f32 dx = b.x - a.x;
    const f32 dz = b.z - a.z;
    return sqrtf((dx * dx) + (dz * dz));
}

nm::Vec3f math_vec3_sub_native(const nm::Vec3f& start_point, const nm::Vec3f& end_point) {
    return {end_point.x - start_point.x, end_point.y - start_point.y, end_point.z - start_point.z};
}

void math_gu_normalize_native(f32& x, f32& y, f32& z) {
    const f32 vx = x, vy = y, vz = z;
    const f32 inv = 1.0f / sqrtf((vz * vz) + ((vx * vx) + (vy * vy)));
    x = vx * inv;
    y = vy * inv;
    z = vz * inv;
}

s32 math_angle_to_native(const nm::Vec3f& a, const nm::Vec3f& b) {
    return static_cast<s32>(n64_angle_of_vec(b.x - a.x, b.z - a.z));
}

s32 math_quadrant_of_vector_native(const nm::Vec3f& v) {
    const s32 ang = n64_angle_of_vec(v.x, v.z);
    return ((ang + 0x1200) / 1024) & 3;
}

nm::Vec3f math_short_vec_to_float_native(P<void> src) {
    const auto sv = nm::view::VertexView(src);
    return {
        static_cast<f32>(static_cast<s16>(sv.x())),
        static_cast<f32>(static_cast<s16>(sv.y())),
        static_cast<f32>(static_cast<s16>(sv.z())),
    };
}

f32 math_vec3_dot_native(const nm::Vec3f& a, const nm::Vec3f& b) {
    return (a.x * b.x) + (a.y * b.y) + (a.z * b.z);
}

nm::Vec3f math_vector_from_angle_native(s32 angle, f32 length) {
    const f32 rad = math_angle_to_radians(angle);
    return {length * n64_sinf(rad), 0.0f, length * n64_cosf(rad)};
}

nm::Vec3f math_vec3_add_native(const nm::Vec3f& a, const nm::Vec3f& b) {
    return {a.x + b.x, a.y + b.y, a.z + b.z};
}

f32 math_vec3_cos_between_native(const nm::Vec3f& a, const nm::Vec3f& b) {
    f32 ax = a.x, ay = a.y, az = a.z;
    f32 bx = b.x, by = b.y, bz = b.z;
    const f32 la = sqrtf(ax * ax + ay * ay + az * az);
    const f32 lb = sqrtf(bx * bx + by * by + bz * bz);
    ax /= la; ay /= la; az /= la;
    bx /= lb; by /= lb; bz /= lb;
    return (ax * bx) + (ay * by) + (az * bz);
}

nm::Vec3f math_vec3_scale_native(const nm::Vec3f& v, f32 scale) {
    return {v.x * scale, v.y * scale, v.z * scale};
}

void math_mtx_identity_native(f32 m[4][4]) {
    fill_identity(m);
}

void math_mtx_scale_native(f32 m[4][4], f32 x, f32 y, f32 z) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            m[r][c] = 0.0f;
        }
    }
    m[0][0] = x;
    m[1][1] = y;
    m[2][2] = z;
    m[3][3] = 1.0f;
}

void math_mtx_f2l_native(const f32 m[4][4], P<void> fixed_matrix) {
    write_mtx_fixed(fixed_matrix.a, m);
}

f32 math_vec3_length_native(const nm::Vec3f& v) {
    return sqrtf((v.x * v.x) + (v.y * v.y) + (v.z * v.z));
}

nm::Vec3f math_vec3_cross_native(const nm::Vec3f& a, const nm::Vec3f& b) {
    return {(a.y * b.z) - (a.z * b.y), (a.z * b.x) - (a.x * b.z), (a.x * b.y) - (a.y * b.x)};
}

void math_mtx_read_f(u32 addr, f32 out[4][4]) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            out[r][c] = *P<f32>(addr + static_cast<u32>(((r * 4) + c) * 4));
        }
    }
}

void math_mtx_write_f(u32 addr, const f32 m[4][4]) {
    for (int r = 0; r < 4; ++r) {
        for (int c = 0; c < 4; ++c) {
            *P<f32>(addr + static_cast<u32>(((r * 4) + c) * 4)) = m[r][c];
        }
    }
}

}  // namespace native

extern "C" {
void wcw_interp_invalidate_local_matrix(uint32_t destAddr);
void wcw_interp_process_multiply(uint32_t destAddr, uint32_t opBAddr, uint32_t srcAddr, const float* aMatrix16, const float* bMatrix16);
}

namespace native {

void math_mtx_mul_f_to_rdram(const f32 a[4][4], u32 b_rdram, u32 dst_rdram) {
    f32 b[4][4];
    math_mtx_read_f(b_rdram, b);
    if (b_rdram == 0x80062BA8u) {
        ::wcw_interp_process_multiply(dst_rdram, b_rdram, 0u, &a[0][0], &b[0][0]);
    } else {
        ::wcw_interp_invalidate_local_matrix(dst_rdram);
    }
    f32 out[4][4];
    math_mtx_cat_f_native(a, b, out);
    math_mtx_write_f(dst_rdram, out);
}

f32 math_ellipse_radius_toward_native(nm::BodyExtent& ellipse, const nm::Vec3f& point) {
    if (static_cast<f64>(ellipse.x) == 0.0) {
        ellipse.x = 0.1f;
    }
    if (static_cast<f64>(ellipse.z) == 0.0) {
        ellipse.z = 0.1f;
    }
    const nm::Vec3f rel_offset = math_vec3_sub_native(ellipse.center, point);
    const s32 ang = math_angle_difference(0, ellipse.angle);
    nm::Vec3f local_pos{0.0f, 0.0f, 0.0f};
    math_rotate_offset_xz_native(nullptr, rel_offset, ang, local_pos);
    const f32 rx = local_pos.x;
    if (static_cast<f64>(rx) == 0.0) {
        return ellipse.z;
    }
    const f32 rz = local_pos.z;
    if (static_cast<f64>(rz) != 0.0) {
        const f32 slope = rz / rx;
        const f32 a = ellipse.x;
        const f32 a2 = a * a;
        const f32 b = ellipse.z;
        const f32 b2 = b * b;
        const f32 x2 = b2 / ((b2 / a2) + (slope * slope));
        return math_sqrtf(static_cast<f32>(x2 + static_cast<f32>((1.0 - static_cast<f64>(x2 / a2)) * static_cast<f64>(b2))));
    }
    return ellipse.x;
}

}  // namespace native
