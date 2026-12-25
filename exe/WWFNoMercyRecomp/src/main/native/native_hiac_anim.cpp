// native_hiac_anim.cpp -- Pure native C++ 19-bone AKI keyframe generator for Hell in a Cell
// climbing transitions (AttachWall, MountRoof, DismountRoof, DetachWall).
//
// Builds standard WWF No Mercy 98-byte big-endian AKI animation streams on demand using
// analytic 2-bone limb IK over the game's 19-bone skeleton (matching arcade_bones.cpp
// rotation/FK math) and exact stock endpoint poses (0x31C9 StandIdle, 0x3207 ClimbUp,
// 0x3208 ClimbDown) for 0.00u / 0.00deg pop-free handoffs and zero wall/roof clipping.

#include "native_hiac_anim.h"
#include "native_hiac.h"

#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_constants.h"
#include "nm_globals.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace native {

namespace {

constexpr u32 kKfBytes = 98u;
constexpr u32 kMountKf    = 38u; // 75 frames @ 30 Hz = 2.50s (matches WWE '13 real mount speed)
constexpr u32 kDismountKf = 34u; // 67 frames @ 30 Hz = 2.23s (matches WWE '13 real dismount speed)
constexpr u32 kAttachKf   = 10u; // 17 frames @ 30 Hz (carrier 0x321B; active kf 0..8, kf 9 tail)
constexpr u32 kDetachKf   = 10u; // 17 frames @ 30 Hz (carrier 0x321C; active kf 0..8, kf 9 tail)
constexpr u32 kCrashKf    = 23u; // 45 frames @ 30 Hz = 1.50s (carrier 0x32CA; active kf 0..21, kf 22 tail)
constexpr u32 kOmg4Kf         = 53u; // 104 frames @ 30 Hz = 3.47s (Round 8 Item #6: authentic NM pacing!)
constexpr u32 kRoofDropStdKf  = 46u; // 90 frames @ 30 Hz = 3.00s (carrier 0x32CD; WWE '13 01672 exact video match!)
constexpr u32 kRoofDropHangKf = 46u; // 90 frames @ 30 Hz = 3.00s (carrier 0x32CE; WWE '13 01672 exact video match!)
constexpr u32 kRoofCrashSoloKf = 51u; // 100 frames @ 30 Hz = 3.33s (carrier 0x32CF; 24f NM gravity plunge)
constexpr u32 kRoofCrash2Kf    = 66u; // 130 frames @ 30 Hz = 4.33s (carriers 0x32D0/0x32D1; 24f/22f NM drops)
constexpr u32 kThrowOff6Kf     = 61u; // 120 frames @ 30 Hz = 4.00s (carriers 0x32D2/0x32D3; 28f NM plummet)

constexpr u32 kMountSize         = 4u + kMountKf        * kKfBytes; // 3728
constexpr u32 kDismountSize      = 4u + kDismountKf     * kKfBytes; // 3336
constexpr u32 kAttachSize        = 4u + kAttachKf       * kKfBytes; //  984
constexpr u32 kDetachSize        = 4u + kDetachKf       * kKfBytes; //  984
constexpr u32 kCrashSize         = 4u + kCrashKf        * kKfBytes; // 2258
constexpr u32 kOmg4Size          = 4u + kOmg4Kf         * kKfBytes; // 3238
constexpr u32 kRoofDropStdSize   = 4u + kRoofDropStdKf  * kKfBytes; // 5884
constexpr u32 kRoofDropHangSize  = 4u + kRoofDropHangKf * kKfBytes; // 5688
constexpr u32 kRoofCrashSoloSize = 4u + kRoofCrashSoloKf * kKfBytes; // 5002
constexpr u32 kRoofCrash2Size    = 4u + kRoofCrash2Kf   * kKfBytes; // 6472
constexpr u32 kThrowOff6Size     = 4u + kThrowOff6Kf    * kKfBytes; // 5982

// Keep ALL synthetic HIAC ROM bases strictly below 0x7E000000u (ANIM_ROM in native_movex.cpp)!
constexpr u32 kThrowOff6AtkRom   = 0x7DF20000u;
constexpr u32 kThrowOff6VicRom   = 0x7DF30000u;
constexpr u32 kMountRom          = 0x7DF40000u;
constexpr u32 kDismountRom       = 0x7DF50000u;
constexpr u32 kAttachRom         = 0x7DF60000u;
constexpr u32 kDetachRom         = 0x7DF70000u;
constexpr u32 kCrashRom          = 0x7DF80000u;
constexpr u32 kOmg4AtkRom        = 0x7DF90000u;
constexpr u32 kOmg4VicRom        = 0x7DFA0000u;
constexpr u32 kRoofDropStdRom    = 0x7DFB0000u;
constexpr u32 kRoofDropHangRom   = 0x7DFC0000u;
constexpr u32 kRoofCrashSoloRom  = 0x7DFD0000u;
constexpr u32 kRoofCrash2AtkRom  = 0x7DFE0000u;
constexpr u32 kRoofCrash2VicRom  = 0x7DFF0000u;

constexpr float kPi = 3.14159265358979323846f;
constexpr float kDegToRad = kPi / 180.0f;
constexpr float kRadToDeg = 180.0f / kPi;

HiacAnimKind g_slot_kind[nm::consts::Slots::kMaxWideSlots] = {};
u8 g_mount_buf[kMountSize] = {};
u8 g_dismount_buf[kDismountSize] = {};
u8 g_attach_buf[kAttachSize] = {};
u8 g_detach_buf[kDetachSize] = {};
u8 g_crash_buf[kCrashSize] = {};
u8 g_omg4_atk_buf[kOmg4Size] = {};
u8 g_omg4_vic_buf[kOmg4Size] = {};
u8 g_roof_drop_std_buf[kRoofDropStdSize] = {};
u8 g_roof_drop_hang_buf[kRoofDropHangSize] = {};
u8 g_roof_crash_solo_buf[kRoofCrashSoloSize] = {};
u8 g_roof_crash2_atk_buf[kRoofCrash2Size] = {};
u8 g_roof_crash2_vic_buf[kRoofCrash2Size] = {};
u8 g_throw_off6_atk_buf[kThrowOff6Size] = {};
u8 g_throw_off6_vic_buf[kThrowOff6Size] = {};
bool g_built = false;

struct V3 { float x, y, z; };
struct M3 { float m[3][3]; };
struct Q4 { float x, y, z, w; };

struct AkiPose {
    V3 rot[20]; // degrees [0..360) for bones 1..19
    V3 pos[20]; // character-local position for root bones (1, 2, 3, 7, 12, 14, 19)
};

inline V3 v_add(V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V3 v_sub(V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline V3 v_mul(V3 a, float s) { return { a.x * s, a.y * s, a.z * s }; }
inline float v_dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 v_cross(V3 a, V3 b) {
    return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x };
}
inline float v_len(V3 a) { return std::sqrt(v_dot(a, a)); }
inline V3 v_norm(V3 a) {
    const float l = v_len(a);
    return (l > 1e-6f) ? v_mul(a, 1.0f / l) : V3{ 0.0f, 1.0f, 0.0f };
}
inline V3 v_lerp(V3 a, V3 b, float t) {
    return { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t };
}
inline float smoothstep(float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
inline float wrap360(float deg) {
    float r = std::fmod(deg, 360.0f);
    return (r < 0.0f) ? (r + 360.0f) : r;
}
inline float lerp_angle_deg(float a, float b, float t) {
    const float d = std::fmod(b - a + 540.0f, 360.0f) - 180.0f;
    return a + d * t;
}

// Exact match to arcade_bones.cpp rotation(ax, ay, az).
M3 aki_rot_mat(V3 deg) {
    const float rx = deg.x * kDegToRad, ry = deg.y * kDegToRad, rz = deg.z * kDegToRad;
    const float sx = std::sin(rx), cx = std::cos(rx);
    const float sy = std::sin(ry), cy = std::cos(ry);
    const float sz = std::sin(rz), cz = std::cos(rz);
    const float czsy = cz * sy, szsy = sz * sy;
    M3 o{};
    o.m[0][0] =  cz * cy; o.m[0][1] = sz * cx + czsy * sx; o.m[0][2] = sz * sx - czsy * cx;
    o.m[1][0] = -sz * cy; o.m[1][1] = cz * cx - szsy * sx; o.m[1][2] = cz * sx + szsy * cx;
    o.m[2][0] =  sy;      o.m[2][1] = -cy * sx;            o.m[2][2] = cy * cx;
    return o;
}

V3 mat_to_aki_euler(const M3& M) {
    const float sy = std::clamp(M.m[2][0], -1.0f, 1.0f);
    const float ry = std::asin(sy);
    const float cy = std::cos(ry);
    float rx = 0.0f, rz = 0.0f;
    if (std::fabs(cy) > 1e-4f) {
        rx = std::atan2(-M.m[2][1], M.m[2][2]);
        rz = std::atan2(-M.m[1][0], M.m[0][0]);
    } else {
        rx = std::atan2(M.m[1][2], M.m[1][1]);
        rz = 0.0f;
    }
    return { wrap360(rx * kRadToDeg), wrap360(ry * kRadToDeg), wrap360(rz * kRadToDeg) };
}

Q4 mat_to_quat(const M3& M) {
    const float tr = M.m[0][0] + M.m[1][1] + M.m[2][2];
    if (tr > 0.0f) {
        const float s = std::sqrt(tr + 1.0f) * 2.0f;
        return { (M.m[2][1] - M.m[1][2]) / s, (M.m[0][2] - M.m[2][0]) / s, (M.m[1][0] - M.m[0][1]) / s, 0.25f * s };
    }
    if (M.m[0][0] > M.m[1][1] && M.m[0][0] > M.m[2][2]) {
        const float s = std::sqrt(1.0f + M.m[0][0] - M.m[1][1] - M.m[2][2]) * 2.0f;
        return { 0.25f * s, (M.m[0][1] + M.m[1][0]) / s, (M.m[0][2] + M.m[2][0]) / s, (M.m[2][1] - M.m[1][2]) / s };
    }
    if (M.m[1][1] > M.m[2][2]) {
        const float s = std::sqrt(1.0f + M.m[1][1] - M.m[0][0] - M.m[2][2]) * 2.0f;
        return { (M.m[0][1] + M.m[1][0]) / s, 0.25f * s, (M.m[1][2] + M.m[2][1]) / s, (M.m[0][2] - M.m[2][0]) / s };
    }
    const float s = std::sqrt(1.0f + M.m[2][2] - M.m[0][0] - M.m[1][1]) * 2.0f;
    return { (M.m[0][2] + M.m[2][0]) / s, (M.m[1][2] + M.m[2][1]) / s, 0.25f * s, (M.m[1][0] - M.m[0][1]) / s };
}

M3 quat_to_mat(Q4 q) {
    M3 o{};
    o.m[0][0] = 1.0f - 2.0f * (q.y * q.y + q.z * q.z);
    o.m[0][1] = 2.0f * (q.x * q.y - q.z * q.w);
    o.m[0][2] = 2.0f * (q.x * q.z + q.y * q.w);
    o.m[1][0] = 2.0f * (q.x * q.y + q.z * q.w);
    o.m[1][1] = 1.0f - 2.0f * (q.x * q.x + q.z * q.z);
    o.m[1][2] = 2.0f * (q.y * q.z - q.x * q.w);
    o.m[2][0] = 2.0f * (q.x * q.z - q.y * q.w);
    o.m[2][1] = 2.0f * (q.y * q.z + q.x * q.w);
    o.m[2][2] = 1.0f - 2.0f * (q.x * q.x + q.y * q.y);
    return o;
}

Q4 q_slerp(Q4 a, Q4 b, float t) {
    float dot = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    if (dot < 0.0f) { b = { -b.x, -b.y, -b.z, -b.w }; dot = -dot; }
    if (dot > 0.9995f) {
        Q4 r{ a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), a.z + t * (b.z - a.z), a.w + t * (b.w - a.w) };
        const float n = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
        return (n > 1e-6f) ? Q4{ r.x / n, r.y / n, r.z / n, r.w / n } : Q4{ 0, 0, 0, 1 };
    }
    const float th = std::acos(std::clamp(dot, -1.0f, 1.0f));
    const float st = std::sin(th);
    const float w0 = std::sin((1.0f - t) * th) / st;
    const float w1 = std::sin(t * th) / st;
    return { a.x * w0 + b.x * w1, a.y * w0 + b.y * w1, a.z * w0 + b.z * w1, a.w * w0 + b.w * w1 };
}

M3 mat_from_yz(V3 y_dir, V3 z_hint) {
    const V3 y = v_norm(y_dir);
    V3 x = v_cross(y, z_hint);
    if (v_len(x) < 1e-4f) {
        x = v_cross(y, (std::fabs(y.x) < 0.9f) ? V3{ 1, 0, 0 } : V3{ 0, 0, 1 });
    }
    x = v_norm(x);
    const V3 z = v_norm(v_cross(x, y));
    M3 M{};
    M.m[0][0] = x.x; M.m[0][1] = x.y; M.m[0][2] = x.z;
    M.m[1][0] = y.x; M.m[1][1] = y.y; M.m[1][2] = y.z;
    M.m[2][0] = z.x; M.m[2][1] = z.y; M.m[2][2] = z.z;
    return M;
}

void solve_2bone_ik(V3 A, V3 C, float L1, float L2, V3 pole, V3& out_B, V3& out_C) {
    const V3 d = v_sub(C, A);
    float dist = v_len(d);
    const float min_d = std::fabs(L1 - L2) + 2.0f;
    const float max_d = L1 + L2 - 0.5f;
    V3 dir_ac;
    if (dist < 1e-4f) {
        dir_ac = { 0.0f, -1.0f, 0.0f };
        dist = min_d;
    } else {
        dir_ac = v_mul(d, 1.0f / dist);
        dist = std::clamp(dist, min_d, max_d);
    }
    const float a = (L1 * L1 + dist * dist - L2 * L2) / (2.0f * dist);
    const float h = std::sqrt(std::max(0.0f, L1 * L1 - a * a));
    V3 p_perp = v_sub(pole, v_mul(dir_ac, v_dot(pole, dir_ac)));
    if (v_len(p_perp) < 1e-4f) p_perp = v_cross(dir_ac, { 1.0f, 0.0f, 0.0f });
    p_perp = v_norm(p_perp);
    out_B = v_add(v_add(A, v_mul(dir_ac, a)), v_mul(p_perp, h));
    out_C = v_add(A, v_mul(dir_ac, dist));
}

struct IkCtrl {
    int kf;
    V3 pelvis;
    V3 pelv_rot;   // { pitch_deg, yaw_deg, roll_deg }
    V3 waist_rot;  // { pitch_deg, yaw_deg, roll_deg }
    V3 chest_rot;  // { pitch_deg, yaw_deg, roll_deg }
    V3 head_rot;   // { pitch_deg, yaw_deg, roll_deg }
    V3 l_hand, r_hand;
    V3 l_foot, r_foot;
    V3 l_kp, r_kp;
    V3 l_ep, r_ep;
    float l_foot_yaw = 0.0f; // horizontal boot yaw deg (0 = -Z wall, -90 = +X right, +90 = -X left)
    float r_foot_yaw = 0.0f;
};

M3 mul_m3(const M3& A, const M3& B) {
    M3 C{};
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c)
            C.m[r][c] = A.m[r][0] * B.m[0][c] + A.m[r][1] * B.m[1][c] + A.m[r][2] * B.m[2][c];
    return C;
}

// Singularity-free torso orientation in AKI local frame (facing -Z, local +X = (-1,0,0), +Y = (0,1,0), +Z = (0,0,-1)).
// Positive pitch leans forward toward -Z; positive yaw turns torso toward right (+X); positive roll tilts right shoulder down.
M3 torso_orient(float pitch_deg, float yaw_deg, float roll_deg) {
    const float rp = pitch_deg * kDegToRad;
    const float ry = yaw_deg   * kDegToRad;
    const float rr = roll_deg  * kDegToRad;
    const float sp = std::sin(rp), cp = std::cos(rp);
    const float sy = std::sin(ry), cy = std::cos(ry);
    const float sr = std::sin(rr), cr = std::cos(rr);

    // Base forward-pitched basis (guaranteed right-handed, det=+1, X=(-1,0,0) for all pitch):
    M3 P{};
    P.m[0][0] = -1.0f; P.m[0][1] =  0.0f; P.m[0][2] =  0.0f;
    P.m[1][0] =  0.0f; P.m[1][1] =   cp;  P.m[1][2] =  -sp;
    P.m[2][0] =  0.0f; P.m[2][1] =  -sp;  P.m[2][2] =  -cp;

    // Local-frame yaw around Y, roll around Z (row-vector convention: L * P):
    M3 Y{};
    Y.m[0][0] =  cy;  Y.m[0][1] = 0.0f; Y.m[0][2] = -sy;
    Y.m[1][0] = 0.0f; Y.m[1][1] = 1.0f; Y.m[1][2] = 0.0f;
    Y.m[2][0] =  sy;  Y.m[2][1] = 0.0f; Y.m[2][2] =  cy;

    M3 R{};
    R.m[0][0] =  cr;  R.m[0][1] =  sr;  R.m[0][2] = 0.0f;
    R.m[1][0] = -sr;  R.m[1][1] =  cr;  R.m[1][2] = 0.0f;
    R.m[2][0] = 0.0f; R.m[2][1] = 0.0f; R.m[2][2] = 1.0f;

    return mul_m3(mul_m3(R, Y), P);
}

AkiPose eval_ik_pose_mats(const IkCtrl& c, const M3& M_pelv, const M3& M_mid, const M3& M_torso, const M3& M_head) {
    const M3 M_neck  = quat_to_mat(q_slerp(mat_to_quat(M_torso), mat_to_quat(M_head), 0.5f));

    const V3 px_pelv{ M_pelv.m[0][0],  M_pelv.m[0][1],  M_pelv.m[0][2]  };
    const V3 py_pelv{ M_pelv.m[1][0],  M_pelv.m[1][1],  M_pelv.m[1][2]  };
    const V3 py_mid { M_mid.m[1][0],   M_mid.m[1][1],   M_mid.m[1][2]   };
    const V3 px_tor { M_torso.m[0][0], M_torso.m[0][1], M_torso.m[0][2] };
    const V3 py_tor { M_torso.m[1][0], M_torso.m[1][1], M_torso.m[1][2] };

    const V3 p_pelv  = c.pelvis;
    const V3 p_mid   = v_add(p_pelv, v_mul(py_pelv, 15.5f));
    const V3 p_chest = v_add(p_mid,  v_mul(py_mid,  15.5f));

    // Lateral hip sockets sit cleanly on the exact pelvis lateral axis (+-10.2u) with zero glute shove.
    const V3 p_lhip = v_add(p_pelv, v_mul(px_pelv,  10.2f));
    const V3 p_rhip = v_add(p_pelv, v_mul(px_pelv, -10.2f));
    const V3 p_lsh  = v_add(v_add(p_chest, v_mul(px_tor,  20.5f)), v_mul(py_tor,  21.0f));
    const V3 p_rsh  = v_add(v_add(p_chest, v_mul(px_tor, -20.5f)), v_mul(py_tor,  21.0f));

    V3 lknee, lfoot_e, rknee, rfoot_e, lelb, lhand_e, relb, rhand_e;
    solve_2bone_ik(p_lhip, c.l_foot, 37.0f, 43.0f, c.l_kp, lknee, lfoot_e);
    solve_2bone_ik(p_rhip, c.r_foot, 37.0f, 43.0f, c.r_kp, rknee, rfoot_e);
    solve_2bone_ik(p_lsh,  c.l_hand, 27.0f, 22.0f, c.l_ep, lelb,  lhand_e);
    solve_2bone_ik(p_rsh,  c.r_hand, 27.0f, 22.0f, c.r_ep, relb,  rhand_e);

    // Singularity-free limb bend-plane Z hint: true knee/elbow bisector blended gently with pole when straight.
    auto bend_dir = [](V3 A, V3 B, V3 C, V3 fallback) -> V3 {
        const V3 bis = v_add(v_norm(v_sub(B, A)), v_norm(v_sub(B, C)));
        return (v_len(bis) > 0.15f) ? v_norm(bis) : v_norm(fallback);
    };
    const V3 lk_z = bend_dir(p_lhip, lknee, lfoot_e, c.l_kp);
    const V3 rk_z = bend_dir(p_rhip, rknee, rfoot_e, c.r_kp);
    const V3 le_z = v_mul(bend_dir(p_lsh, lelb, lhand_e, c.l_ep), -1.0f);
    const V3 re_z = v_mul(bend_dir(p_rsh, relb, rhand_e, c.r_ep), -1.0f);

    M3 mats[20]{};
    mats[1]  = M_pelv;
    mats[2]  = M_mid;
    mats[3]  = M_torso;
    mats[4]  = M_neck;
    mats[5]  = M_head;
    mats[7]  = mat_from_yz(v_sub(p_lhip, lknee),   lk_z);
    mats[6]  = mat_from_yz(v_sub(lknee,  lfoot_e), lk_z);
    mats[8]  = torso_orient(0.0f, c.l_foot_yaw, 0.0f);
    mats[14] = mat_from_yz(v_sub(p_rhip, rknee),   rk_z);
    mats[13] = mat_from_yz(v_sub(rknee,  rfoot_e), rk_z);
    mats[15] = torso_orient(0.0f, c.r_foot_yaw, 0.0f);
    mats[12] = mat_from_yz(v_sub(p_lsh, lelb),     le_z);
    mats[11] = mat_from_yz(v_sub(lelb,  lhand_e),  le_z);
    mats[9]  = mats[11];
    mats[10] = mats[11];
    mats[19] = mat_from_yz(v_sub(p_rsh, relb),     re_z);
    mats[16] = mat_from_yz(v_sub(relb,  rhand_e),  re_z);
    mats[17] = mats[16];
    mats[18] = mats[16];

    AkiPose out{};
    for (int b = 1; b <= 19; ++b) out.rot[b] = mat_to_aki_euler(mats[b]);
    out.pos[1]  = p_pelv;
    out.pos[2]  = p_mid;
    out.pos[3]  = p_chest;
    out.pos[7]  = p_lhip;
    out.pos[14] = p_rhip;
    out.pos[12] = p_lsh;
    out.pos[19] = p_rsh;
    return out;
}

AkiPose eval_ik_pose(const IkCtrl& c) {
    return eval_ik_pose_mats(
        c,
        torso_orient(c.pelv_rot.x,  c.pelv_rot.y,  c.pelv_rot.z),
        torso_orient(c.waist_rot.x, c.waist_rot.y, c.waist_rot.z),
        torso_orient(c.chest_rot.x, c.chest_rot.y, c.chest_rot.z),
        torso_orient(c.head_rot.x,  c.head_rot.y,  c.head_rot.z));
}

AkiPose blend_poses(const AkiPose& a, const AkiPose& b, float t) {
    AkiPose out{};
    for (int i = 1; i <= 19; ++i) {
        const Q4 qa = mat_to_quat(aki_rot_mat(a.rot[i]));
        const Q4 qb = mat_to_quat(aki_rot_mat(b.rot[i]));
        out.rot[i] = mat_to_aki_euler(quat_to_mat(q_slerp(qa, qb, t)));
        out.pos[i] = v_lerp(a.pos[i], b.pos[i], t);
    }
    return out;
}

AkiPose shift_pose(const AkiPose& src, V3 d) {
    AkiPose out = src;
    for (int b : { 1, 2, 3, 7, 12, 14, 19 }) out.pos[b] = v_add(src.pos[b], d);
    return out;
}

// Rotates a stock AKI pose around local Y by `dth_rad` (matching a facing delta of +df ticks in
// hiac_local_to_world_xz: lx' = cos*lx - sin*lz, lz' = sin*lx + cos*lz) and places its pelvis at
// `target_pelvis`. Used so synthetic knockdown animations end 0.00u/0.00deg identical to 0x324D!
AkiPose rotate_pose_y_and_place(const AkiPose& src, float dth_rad, V3 target_pelvis) {
    const float c = std::cos(dth_rad);
    const float s = std::sin(dth_rad);
    M3 Ry{};
    Ry.m[0][0] =  c;   Ry.m[0][1] = 0.0f; Ry.m[0][2] = s;
    Ry.m[1][0] = 0.0f; Ry.m[1][1] = 1.0f; Ry.m[1][2] = 0.0f;
    Ry.m[2][0] = -s;   Ry.m[2][1] = 0.0f; Ry.m[2][2] = c;

    AkiPose out{};
    for (int b = 1; b <= 19; ++b) {
        out.rot[b] = mat_to_aki_euler(mul_m3(aki_rot_mat(src.rot[b]), Ry));
    }
    for (int b : { 1, 2, 3, 7, 12, 14, 19 }) {
        const V3 rel = v_sub(src.pos[b], src.pos[1]);
        out.pos[b] = {
            target_pelvis.x + c * rel.x - s * rel.z,
            target_pelvis.y + rel.y,
            target_pelvis.z + s * rel.x + c * rel.z
        };
    }
    return out;
}

bool decode_stock_kf0(u32 file_id, AkiPose& out) {
    u8 raw[256] = {};
    const nm::FileInfo fi = native::files_read_host(file_id, raw, sizeof(raw));
    if (fi.size < 102) return false;
    u32 p = 4u;
    V3 last{ 0, 0, 0 };
    constexpr float ka = 360.0f / 1024.0f;
    for (int i = 1; i <= 19; ++i) {
        if (p + 4u > sizeof(raw)) return false;
        const u32 w = (u32(raw[p]) << 24) | (u32(raw[p + 1]) << 16) | (u32(raw[p + 2]) << 8) | u32(raw[p + 3]);
        p += 4u;
        out.rot[i] = { float(w & 0x3FFu) * ka, float((w >> 10) & 0x3FFu) * ka, float((w >> 20) & 0x3FFu) * ka };
        if (w & 0x80000000u) {
            if (w & 0x40000000u) {
                if (p + 3u > sizeof(raw)) return false;
                const u32 c0 = raw[p], c1 = raw[p + 1], c2 = raw[p + 2];
                p += 3u;
                const int dx = (c0 & 0x80u) ? -int(c0 & 0x7Fu) : int(c0 & 0x7Fu);
                const int dy = (c1 & 0x80u) ? -int(c1 & 0x7Fu) : int(c1 & 0x7Fu);
                const int dz = (c2 & 0x80u) ? -int(c2 & 0x7Fu) : int(c2 & 0x7Fu);
                out.pos[i] = { last.x + float(dx) * 0.5f, last.y + float(dy) * 0.5f, last.z + float(dz) * 0.5f };
            } else {
                if (p + 4u > sizeof(raw)) return false;
                const u32 v = (u32(raw[p]) << 24) | (u32(raw[p + 1]) << 16) | (u32(raw[p + 2]) << 8) | u32(raw[p + 3]);
                p += 4u;
                const u32 ax = v, ay = v >> 11, az = v >> 22;
                const int x = (ax & 0x400u) ? -int(ax & 0x3FFu) : int(ax & 0x3FFu);
                const int y = (ay & 0x400u) ? -int(ay & 0x3FFu) : int(ay & 0x3FFu);
                const int z = (az & 0x200u) ? -int(az & 0x1FFu) : int(az & 0x1FFu);
                out.pos[i] = { float(x), float(y), float(z) };
                last = out.pos[i];
            }
        }
    }
    return true;
}

inline u32 enc_angle(float deg) {
    const float w = wrap360(deg);
    return static_cast<u32>(std::lround(w * (1024.0f / 360.0f))) & 0x3FFu;
}

void encode_kf98(const AkiPose& pose, u8* dst) {
    u32 p = 0u;
    V3 last{ 0, 0, 0 };
    for (int i = 1; i <= 19; ++i) {
        u32 w = enc_angle(pose.rot[i].x) | (enc_angle(pose.rot[i].y) << 10) | (enc_angle(pose.rot[i].z) << 20);
        const bool is_root_abs = (i == 1);
        const bool is_root_del = (i == 2 || i == 3 || i == 7 || i == 12 || i == 14 || i == 19);
        if (is_root_abs) w |= 0x80000000u;
        else if (is_root_del) w |= 0xC0000000u;
        dst[p++] = static_cast<u8>((w >> 24) & 0xFFu);
        dst[p++] = static_cast<u8>((w >> 16) & 0xFFu);
        dst[p++] = static_cast<u8>((w >>  8) & 0xFFu);
        dst[p++] = static_cast<u8>( w        & 0xFFu);
        if (is_root_abs) {
            const int ix = std::clamp(int(std::lround(pose.pos[1].x)), -1023, 1023);
            const int iy = std::clamp(int(std::lround(pose.pos[1].y)), -1023, 1023);
            const int iz = std::clamp(int(std::lround(pose.pos[1].z)),  -511,  511);
            const u32 xe = (ix < 0) ? (0x400u | (u32(-ix) & 0x3FFu)) : (u32(ix) & 0x3FFu);
            const u32 ye = (iy < 0) ? (0x400u | (u32(-iy) & 0x3FFu)) : (u32(iy) & 0x3FFu);
            const u32 ze = (iz < 0) ? (0x200u | (u32(-iz) & 0x1FFu)) : (u32(iz) & 0x1FFu);
            const u32 v = xe | (ye << 11) | (ze << 22);
            dst[p++] = static_cast<u8>((v >> 24) & 0xFFu);
            dst[p++] = static_cast<u8>((v >> 16) & 0xFFu);
            dst[p++] = static_cast<u8>((v >>  8) & 0xFFu);
            dst[p++] = static_cast<u8>( v        & 0xFFu);
            last = { float(ix), float(iy), float(iz) };
        } else if (is_root_del) {
            const int dx = std::clamp(int(std::lround((pose.pos[i].x - last.x) * 2.0f)), -127, 127);
            const int dy = std::clamp(int(std::lround((pose.pos[i].y - last.y) * 2.0f)), -127, 127);
            const int dz = std::clamp(int(std::lround((pose.pos[i].z - last.z) * 2.0f)), -127, 127);
            dst[p++] = static_cast<u8>((dx < 0) ? (0x80u | (u32(-dx) & 0x7Fu)) : (u32(dx) & 0x7Fu));
            dst[p++] = static_cast<u8>((dy < 0) ? (0x80u | (u32(-dy) & 0x7Fu)) : (u32(dy) & 0x7Fu));
            dst[p++] = static_cast<u8>((dz < 0) ? (0x80u | (u32(-dz) & 0x7Fu)) : (u32(dz) & 0x7Fu));
        }
    }
}

inline float short_angle_diff(float a, float b) {
    float d = std::fmod(b - a + 540.0f, 360.0f) - 180.0f;
    return d;
}

// Both (rx, ry, rz) and (rx+180, 180-ry, rz+180) generate the bit-identical aki_rot_mat().
// Pick whichever dual lies closest to the previous keyframe so AKI's odd-frame Euler blend never spins 180 deg!
V3 pick_nearest_aki_euler(V3 prev, V3 cur) {
    const V3 alt{ wrap360(cur.x + 180.0f), wrap360(180.0f - cur.y), wrap360(cur.z + 180.0f) };
    const float dx1 = short_angle_diff(prev.x, cur.x), dy1 = short_angle_diff(prev.y, cur.y), dz1 = short_angle_diff(prev.z, cur.z);
    const float dx2 = short_angle_diff(prev.x, alt.x), dy2 = short_angle_diff(prev.y, alt.y), dz2 = short_angle_diff(prev.z, alt.z);
    const float d1 = dx1 * dx1 + dy1 * dy1 + dz1 * dz1;
    const float d2 = dx2 * dx2 + dy2 * dy2 + dz2 * dz2;
    return (d2 < d1) ? alt : cur;
}

// QA10 Item 7: Guarantee ALL 19 solved skeleton joints (including shoulders, chest, head, elbows, knees,
// hands, and feet) stay strictly above `floor_y` with physically realistic mesh radii so grounded roof-crash
// victims NEVER sink or clip into the ring mat on ANY keyframe (including exact impact frame!).
void clamp_pose_above_floor(AkiPose& pose, const IkCtrl& c, const M3& M_pelv, const M3& M_mid, const M3& M_torso, float floor_y) {
    const V3 px_pelv{ M_pelv.m[0][0],  M_pelv.m[0][1],  M_pelv.m[0][2]  };
    const V3 py_pelv{ M_pelv.m[1][0],  M_pelv.m[1][1],  M_pelv.m[1][2]  };
    const V3 py_mid { M_mid.m[1][0],   M_mid.m[1][1],   M_mid.m[1][2]   };
    const V3 px_tor { M_torso.m[0][0], M_torso.m[0][1], M_torso.m[0][2] };
    const V3 py_tor { M_torso.m[1][0], M_torso.m[1][1], M_torso.m[1][2] };

    const V3 p_pelv  = pose.pos[1];
    const V3 p_mid   = pose.pos[2];
    const V3 p_chest = pose.pos[3];
    const V3 p_head  = v_add(p_chest, v_mul(py_tor, 36.0f));
    const V3 p_lhip  = pose.pos[7];
    const V3 p_rhip  = pose.pos[14];
    const V3 p_lsh   = pose.pos[12];
    const V3 p_rsh   = pose.pos[19];

    V3 lknee, lfoot_e, rknee, rfoot_e, lelb, lhand_e, relb, rhand_e;
    solve_2bone_ik(p_lhip, c.l_foot, 37.0f, 43.0f, c.l_kp, lknee, lfoot_e);
    solve_2bone_ik(p_rhip, c.r_foot, 37.0f, 43.0f, c.r_kp, rknee, rfoot_e);
    solve_2bone_ik(p_lsh,  c.l_hand, 27.0f, 22.0f, c.l_ep, lelb,  lhand_e);
    solve_2bone_ik(p_rsh,  c.r_hand, 27.0f, 22.0f, c.r_ep, relb,  rhand_e);

    float lift = 0.0f;
    // Account for modest wrestler height scaling (1.04x) and AKI's true low-poly mesh contact radii
    // (matching stock 0x324D supine / 0x324E prone contact heights) so crashed wrestlers rest dead flush
    // ON the ring canvas (-290.0 -> world +90.0) without clipping OR hovering off the mat!
    const float pelv_y = p_pelv.y;
    auto req = [&](float y, float rad) {
        const float scaled_y = pelv_y + (y - pelv_y) * 1.04f;
        const float pen = (floor_y + rad) - std::min(y, scaled_y);
        if (pen > lift) lift = pen;
    };
    req(p_pelv.y,   9.0f);
    req(p_mid.y,    9.0f);
    req(p_chest.y,  9.5f);
    req(p_head.y,   8.5f);
    req(p_lhip.y,   7.5f);
    req(p_rhip.y,   7.5f);
    req(p_lsh.y,    7.5f);
    req(p_rsh.y,    7.5f);
    req(lknee.y,    6.0f);
    req(rknee.y,    6.0f);
    req(lelb.y,     6.0f);
    req(relb.y,     6.0f);
    req(lfoot_e.y,  6.5f);
    req(rfoot_e.y,  6.5f);
    req(lhand_e.y,  5.0f);
    req(rhand_e.y,  5.0f);
    if (lift > 0.01f) {
        for (int b : { 1, 2, 3, 7, 12, 14, 19 }) pose.pos[b].y += lift;
    }
}

void seat_ctrl_on_floor(IkCtrl& c, const M3& M_pelv, const M3& M_mid, const M3& M_torso, float floor_y, float weight) {
    if (weight <= 0.0f) return;
    const V3 px_pelv{ M_pelv.m[0][0],  M_pelv.m[0][1],  M_pelv.m[0][2]  };
    const V3 py_pelv{ M_pelv.m[1][0],  M_pelv.m[1][1],  M_pelv.m[1][2]  };
    const V3 py_mid { M_mid.m[1][0],   M_mid.m[1][1],   M_mid.m[1][2]   };
    const V3 px_tor { M_torso.m[0][0], M_torso.m[0][1], M_torso.m[0][2] };
    const V3 py_tor { M_torso.m[1][0], M_torso.m[1][1], M_torso.m[1][2] };

    const V3 p_pelv  = c.pelvis;
    const V3 p_mid   = v_add(p_pelv, v_mul(py_pelv, 15.5f));
    const V3 p_chest = v_add(p_mid,  v_mul(py_mid,  15.5f));
    const V3 p_head  = v_add(p_chest, v_mul(py_tor, 36.0f));
    const V3 p_lhip  = v_add(p_pelv, v_mul(px_pelv,  10.2f));
    const V3 p_rhip  = v_add(p_pelv, v_mul(px_pelv, -10.2f));
    const V3 p_lsh   = v_add(v_add(p_chest, v_mul(px_tor,  20.5f)), v_mul(py_tor, 21.0f));
    const V3 p_rsh   = v_add(v_add(p_chest, v_mul(px_tor, -20.5f)), v_mul(py_tor, 21.0f));

    float min_surf = p_pelv.y - 9.0f;
    min_surf = std::min(min_surf, p_mid.y   - 9.0f);
    min_surf = std::min(min_surf, p_chest.y - 9.5f);
    min_surf = std::min(min_surf, p_head.y  - 8.5f);
    min_surf = std::min(min_surf, p_lhip.y  - 7.5f);
    min_surf = std::min(min_surf, p_rhip.y  - 7.5f);
    min_surf = std::min(min_surf, p_lsh.y   - 7.5f);
    min_surf = std::min(min_surf, p_rsh.y   - 7.5f);

    if (min_surf > floor_y + 0.5f) {
        const float drop = (min_surf - floor_y) * weight;
        c.pelvis.y -= drop;
        c.l_hand.y = std::max(floor_y + 5.0f, c.l_hand.y - drop);
        c.r_hand.y = std::max(floor_y + 5.0f, c.r_hand.y - drop);
        c.l_foot.y = std::max(floor_y + 7.0f, c.l_foot.y - drop);
        c.r_foot.y = std::max(floor_y + 7.0f, c.r_foot.y - drop);
    }
}

void build_track(u8* dst_buf, u32 n_kf, u16 hdr_frames, u32 last_active_kf,
                 const IkCtrl* ctrls, size_t n_ctrls,
                 const AkiPose& start_stock, const AkiPose& end_stock,
                 bool blend_ends = true, u32 tail_blend_kf = 0u,
                 float floor_clamp_y = -1e9f, u32 floor_clamp_from_kf = 9999u,
                 u32 seat_grounded_from_kf = 9999u, u32 lead_blend_kf = 0u) {
    dst_buf[0] = 0x04u;
    dst_buf[1] = 0x00u;
    dst_buf[2] = static_cast<u8>((hdr_frames >> 8) & 0xFFu);
    dst_buf[3] = static_cast<u8>(hdr_frames & 0xFFu);

    AkiPose prev_pose{};
    for (u32 kf = 0; kf < n_kf; ++kf) {
        AkiPose pose{};
        if (kf == 0u) {
            pose = start_stock;
        } else if (kf >= last_active_kf) {
            pose = end_stock;
        } else {
            IkCtrl interp = ctrls[0];
            M3 M_pelv  = torso_orient(interp.pelv_rot.x,  interp.pelv_rot.y,  interp.pelv_rot.z);
            M3 M_mid   = torso_orient(interp.waist_rot.x, interp.waist_rot.y, interp.waist_rot.z);
            M3 M_torso = torso_orient(interp.chest_rot.x, interp.chest_rot.y, interp.chest_rot.z);
            M3 M_head  = torso_orient(interp.head_rot.x,  interp.head_rot.y,  interp.head_rot.z);
            auto slerp_torso = [](V3 ea, V3 eb, float t) -> M3 {
                const M3 ma = torso_orient(ea.x, ea.y, ea.z);
                const M3 mb = torso_orient(eb.x, eb.y, eb.z);
                return quat_to_mat(q_slerp(mat_to_quat(ma), mat_to_quat(mb), t));
            };
            for (size_t k = 0; k + 1 < n_ctrls; ++k) {
                if (int(kf) >= ctrls[k].kf && int(kf) <= ctrls[k + 1].kf) {
                    const float span = float(ctrls[k + 1].kf - ctrls[k].kf);
                    const float u = (span > 0.0f) ? std::clamp(float(int(kf) - ctrls[k].kf) / span, 0.0f, 1.0f) : 0.0f;
                    const auto& a = ctrls[k];
                    const auto& b = ctrls[k + 1];
                    interp.pelvis     = v_lerp(a.pelvis, b.pelvis, u);
                    // True 3D quaternion SLERP on pelvis/waist/chest/head orientations so crossing +-180 deg
                    // or gimbal zones NEVER flips heads or folds torsos upside down on intermediate keyframes!
                    M_pelv  = slerp_torso(a.pelv_rot,  b.pelv_rot,  u);
                    M_mid   = slerp_torso(a.waist_rot, b.waist_rot, u);
                    M_torso = slerp_torso(a.chest_rot, b.chest_rot, u);
                    M_head  = slerp_torso(a.head_rot,  b.head_rot,  u);
                    interp.l_hand     = v_lerp(a.l_hand, b.l_hand, u);
                    interp.r_hand     = v_lerp(a.r_hand, b.r_hand, u);
                    interp.l_foot     = v_lerp(a.l_foot, b.l_foot, u);
                    interp.r_foot     = v_lerp(a.r_foot, b.r_foot, u);
                    interp.l_kp       = v_lerp(a.l_kp,   b.l_kp,   u);
                    interp.r_kp       = v_lerp(a.r_kp,   b.r_kp,   u);
                    interp.l_ep       = v_lerp(a.l_ep,   b.l_ep,   u);
                    interp.r_ep       = v_lerp(a.r_ep,   b.r_ep,   u);
                    interp.l_foot_yaw = lerp_angle_deg(a.l_foot_yaw, b.l_foot_yaw, u);
                    interp.r_foot_yaw = lerp_angle_deg(a.r_foot_yaw, b.r_foot_yaw, u);
                    break;
                }
            }
            if (kf >= seat_grounded_from_kf && floor_clamp_y > -1e8f) {
                const float sw = (kf == seat_grounded_from_kf) ? 0.5f : 1.0f;
                seat_ctrl_on_floor(interp, M_pelv, M_mid, M_torso, floor_clamp_y, sw);
            }
            pose = eval_ik_pose_mats(interp, M_pelv, M_mid, M_torso, M_head);
            if (kf >= floor_clamp_from_kf && floor_clamp_y > -1e8f) {
                clamp_pose_above_floor(pose, interp, M_pelv, M_mid, M_torso, floor_clamp_y);
            }
            if (lead_blend_kf > 0u && kf < lead_blend_kf) {
                const float bt = smoothstep(float(kf) / float(lead_blend_kf));
                pose = blend_poses(start_stock, pose, bt);
            }
            if (blend_ends && kf == 1u) pose = blend_poses(start_stock, pose, 0.55f);
            if (blend_ends && kf + 1u == last_active_kf) pose = blend_poses(pose, end_stock, 0.55f);
            if (tail_blend_kf > 0u && kf + tail_blend_kf > last_active_kf) {
                const float bt = smoothstep(float(kf - (last_active_kf - tail_blend_kf)) / float(tail_blend_kf));
                pose = blend_poses(pose, end_stock, bt);
                if (kf >= floor_clamp_from_kf && floor_clamp_y > -1e8f) {
                    float min_b = 1e9f;
                    for (int b : { 1, 2, 3, 7, 12, 14, 19 }) min_b = std::min(min_b, pose.pos[b].y);
                    const float pen = (floor_clamp_y + 7.5f) - min_b;
                    if (pen > 0.01f) {
                        for (int b : { 1, 2, 3, 7, 12, 14, 19 }) pose.pos[b].y += pen;
                    }
                }
            }
        }
        if (kf > 0u) {
            for (int b = 1; b <= 19; ++b) {
                pose.rot[b] = pick_nearest_aki_euler(prev_pose.rot[b], pose.rot[b]);
            }
        }
        prev_pose = pose;
        encode_kf98(pose, dst_buf + 4u + kf * kKfBytes);
    }
}

bool ensure_all_built() {
    if (g_built) return true;
    AkiPose p_stand{}, p_climb_u{}, p_climb_d{}, p_supine{};
    if (!decode_stock_kf0(0x31C9u, p_stand) ||
        !decode_stock_kf0(0x3207u, p_climb_u) ||
        !decode_stock_kf0(0x3208u, p_climb_d)) {
        return false;
    }
    const bool has_supine = decode_stock_kf0(0x324Du, p_supine);
    AkiPose p_prone{};
    const bool has_prone  = decode_stock_kf0(0x324Eu, p_prone);

    constexpr V3 kDefLE   { -0.60f, -0.75f,  0.60f }, kDefRE   {  0.60f, -0.75f,  0.60f };
    constexpr V3 kNarrowLK{ -0.20f,  0.05f, -1.00f }, kNarrowRK{  0.20f,  0.05f, -1.00f };

    // 1. HIAC Mount Roof (38 kf = 75 frames @ 30 Hz = 2.50s; fixed anchor root=+-385, lift_y=380 -> roof Y_local=90).
    //    Pure native C++ 19-bone AKI synthesis aligned to the true outer cell wall plane (Z=0 -> 0 wall/rail/roof clips)
    //    with exact per-segment pelvis/waist/chest/head 3D arch & rotation, exact boot yaw turns, and even velocity spacing;
    //    endpoints lock 0.00u/0.00deg to stock 0x3207 -> 0x31C9 (Z=-45).
    static constexpr IkCtrl kMountCtrls[] = {
        // kf   pelvis              pelv_rot(p,y,r)      waist_rot(p,y,r)     chest_rot(p,y,r)     head_rot(p,y,r)      l_hand               r_hand               l_foot               r_foot                l_kp                 r_kp                 l_ep                 r_ep                 lfy     rfy
        {  0, {  1.0,  4.0, 33.0}, {  4.0,  0.0,  0.0}, {  4.0,  0.0,  0.0}, {  4.0,  0.0,  0.0}, {-10.0,  0.0,  0.0}, {-30.0, 58.0,  8.0}, { 20.0, 90.0,  9.0}, {-23.0,-40.0, 20.0}, { 17.0,-78.0, 19.0}, {-0.20, 0.05,-1.00}, { 0.20, 0.05,-1.00}, {-0.60,-0.75, 0.60}, { 0.60,-0.75, 0.60},    0.0,   -8.0 },
        {  2, { 11.7, 16.4, 53.2}, {-16.8, 18.8,  6.0}, { -0.1, 16.9,  4.9}, { 15.2, 16.7,  3.0}, {  5.0, 11.3,  6.8}, {-32.4, 81.3, 15.5}, { 28.0, 72.0, 16.5}, {-10.3,-32.5, 23.4}, { 34.3,-27.6, 15.0}, {-0.60, 0.54,-0.58}, { 0.25, 0.65,-0.72}, {-0.71,-0.37, 0.60}, { 0.50,-0.65, 0.57},    0.9,  -13.7 },
        {  4, { 10.1, 25.1, 57.6}, {-23.0, 17.3, 14.7}, { -4.5, 17.3, 12.5}, { 12.6, 18.6,  8.5}, {  7.9, 14.1,  9.4}, {-26.2, 91.9, 20.9}, { 31.9, 66.0, 16.5}, {-11.6,  9.9, 28.1}, { 34.9,-26.4, 15.0}, {-0.55, 0.81,-0.21}, { 0.19, 0.67,-0.72}, {-0.75,-0.31, 0.58}, { 0.39,-0.86, 0.32},    0.6,  -19.6 },
        {  6, {  8.2, 31.5, 56.4}, {-26.2, 17.4, 18.2}, { -6.0, 18.0, 14.6}, { 12.9, 19.4,  8.5}, { 13.4, 16.3,  6.1}, {-26.3, 95.5, 19.9}, { 35.8, 73.2, 17.1}, {-12.1, 29.6, 18.9}, { 35.4,-25.0, 15.0}, {-0.53, 0.84, 0.06}, { 0.14, 0.62,-0.77}, {-0.76,-0.31, 0.57}, { 0.52,-0.82, 0.24},   10.4,  -30.8 },
        {  8, {  8.5, 39.8, 47.7}, {-25.5, 17.1, 13.7}, { -3.8, 15.6,  9.4}, { 16.5, 14.9,  2.8}, { 22.0, 12.2, -2.7}, {-27.5, 93.8,  9.1}, { 35.7, 85.3, 14.5}, {-12.7, 34.6, 17.7}, { 35.9,-21.7, 15.0}, {-0.59, 0.81, 0.05}, { 0.21, 0.49,-0.85}, {-0.75,-0.39, 0.53}, { 0.71,-0.67, 0.21},   10.6,  -38.5 },
        { 10, {  8.2, 59.0, 38.2}, {-18.7, 20.0,  6.0}, {  4.2, 14.7,  0.3}, { 25.5, 10.1, -6.9}, { 32.6,  4.9,-13.0}, {-26.0, 93.1,  3.9}, { 23.6,101.0, -6.9}, {-13.3, 38.9, 16.1}, { 34.6,-10.9, 15.6}, {-0.69, 0.69,-0.23}, { 0.28, 0.31,-0.91}, {-0.63,-0.47, 0.62}, { 0.87,-0.47, 0.14},    5.9,  -41.0 },
        { 12, {  2.7, 81.7, 40.4}, {  4.8, 18.2,  1.5}, { 28.4, 10.4, -4.1}, { 50.3,  3.5,-10.7}, { 50.9, -6.3,-13.7}, {-24.8, 95.9,  5.0}, { 14.0,101.0,-16.0}, {-13.7, 40.3, 14.5}, { 26.5, 10.4, 21.7}, {-0.71, 0.47,-0.53}, { 0.13, 0.23,-0.96}, {-0.56,-0.22, 0.80}, { 0.93,-0.29, 0.24},   -0.4,  -40.6 },
        { 14, { -2.3,101.7, 43.4}, { 24.9, 13.2, -1.1}, { 48.6,  6.5, -4.8}, { 71.5,  0.2,-10.0}, { 67.4,-12.7,-12.2}, {-26.8, 98.4, 10.9}, { 10.6,101.0, -9.2}, {-14.4, 41.1, 14.5}, { 15.0, 34.3, 30.5}, {-0.72, 0.33,-0.61}, { 0.23, 0.17,-0.96}, {-0.63, 0.12, 0.77}, { 0.89,-0.12, 0.44},    8.6,  -50.0 },
        { 16, { -7.6,118.3, 29.5}, { 36.8,  2.7, -9.7}, { 59.4, -0.7, -8.1}, { 82.5, -4.0, -8.5}, { 76.1,-17.6,-11.7}, {-30.9,106.1,  4.0}, {  7.3,101.5,-13.4}, {-14.6, 43.1, 14.0}, {  7.4, 62.8, 38.1}, {-0.44, 0.20,-0.88}, { 0.53,-0.11,-0.84}, {-0.72, 0.24, 0.65}, { 0.85, 0.14, 0.50},    6.0,  -62.0 },
        { 18, {-11.6,127.2, 21.5}, { 47.1,-12.0,-16.3}, { 70.3,-10.9, -8.1}, { 93.8, -9.7, -2.7}, { 86.1,-24.5, -7.4}, {-34.0,108.8,  1.3}, { 11.2,101.5,-10.1}, {-15.0, 44.2, 16.2}, { 11.2, 89.0, 29.1}, { 0.17, 0.09,-0.98}, { 0.63, 0.04,-0.77}, {-0.83, 0.31, 0.46}, { 0.81, 0.42, 0.42},    4.0,  -60.0 },
        { 20, {-10.8,127.7, 18.3}, { 44.5,-19.7,-18.9}, { 68.5,-13.3, -7.1}, { 91.6, -8.1,  0.7}, { 82.4,-23.8, -4.6}, {-37.2,111.5, -2.1}, { 11.8,101.5,-15.9}, {-17.0, 44.2, 27.3}, { 20.9,103.0,  3.1}, {-0.19,-0.12,-0.97}, { 0.37, 0.63,-0.68}, {-0.83, 0.39, 0.39}, { 0.90, 0.33, 0.30},   12.0,  -49.3 },
        { 22, { -7.9,126.8,  9.4}, { 41.3,-17.9,-21.3}, { 64.6,-18.3,-10.3}, { 88.8,-17.7, -1.4}, { 76.7,-23.2, -7.8}, {-35.4,103.0, -8.6}, { 15.6,108.4,-18.3}, { -9.2, 52.2, 39.1}, { 23.8,105.1, -9.3}, {-0.00,-0.39,-0.92}, { 0.37, 0.72,-0.59}, {-0.86, 0.37, 0.36}, { 0.83, 0.48, 0.27},   28.0,  -39.2 },
        { 24, { -0.3,141.3,  0.9}, { 55.3,  1.1,-24.5}, { 78.3, -2.6,-20.8}, {101.1, -7.7,-15.8}, { 84.8,-14.3,-21.8}, {-44.2,114.3, -5.6}, {  0.3,102.2,-43.8}, {  2.0, 77.7, 35.6}, { 26.0,105.8,-11.5}, {-0.59,-0.45,-0.67}, { 0.31, 0.34,-0.89}, {-0.54, 0.68, 0.50}, { 0.99, 0.06, 0.10},   45.0,  -27.9 },
        { 25, {  3.2,152.0, -2.7}, { 64.5, 10.2,-25.8}, { 88.0,  4.2,-25.5}, {110.2, -3.5,-22.0}, { 92.5, -9.8,-27.2}, {-45.4,121.0, -9.0}, { -3.2,105.0,-44.2}, { -3.0, 94.0, 19.5}, { 26.9,106.5,-12.1}, {-0.76,-0.16,-0.63}, { 0.16, 0.14,-0.98}, {-0.50, 0.66, 0.56}, { 0.98,-0.05,-0.06},   52.0,  -23.4 },
        { 26, {  5.4,159.0, -5.0}, { 71.0, 17.3,-24.1}, { 94.7, 10.1,-27.2}, {116.3,  0.6,-25.6}, { 98.5, -6.2,-29.7}, {-46.6,125.9,-13.0}, { -5.3,107.2,-44.0}, {-10.2,103.4,  2.0}, { 27.7,107.0,-12.6}, {-0.82, 0.07,-0.56}, { 0.04, 0.06,-1.00}, {-0.48, 0.65, 0.59}, { 0.98,-0.11,-0.13},   55.0,  -10.5 },
        { 28, {  3.3,156.7, -4.3}, { 61.8, 21.4,-10.2}, { 87.7, 16.1,-16.9}, {110.7,  8.4,-18.0}, { 95.5, -3.0,-20.3}, {-44.4,120.8,-44.5}, {  6.5,110.8,-51.2}, {-24.3,105.4,-20.2}, { 27.4,107.3,-14.0}, {-0.17, 0.38,-0.91}, {-0.04, 0.12,-0.99}, {-0.73, 0.31, 0.61}, { 1.00, 0.00,-0.07},   31.0,  -13.6 },
        { 30, { -4.7,160.1, -5.2}, { 61.5,  7.0, -6.5}, { 83.0,  3.7, -7.1}, {104.8,  1.1, -5.0}, { 88.3,-10.9, -9.5}, {-41.7,120.6,-47.6}, { 19.9,115.6,-59.0}, {-27.0,104.0,-23.0}, { 26.3,107.3,-15.8}, {-0.22, 0.36,-0.91}, {-0.03, 0.16,-0.99}, {-0.86, 0.29, 0.41}, { 0.96, 0.24, 0.12},   21.9,  -36.7 },
        { 32, { -7.2,165.5, -7.2}, { 45.3,  6.3, -7.8}, { 61.8,  2.5, -7.8}, { 81.1,  0.5, -6.4}, { 59.0, -7.4,-10.5}, {-47.7,142.8,-39.7}, { 14.4,141.5,-59.2}, {-28.1,104.0,-22.7}, { 25.3,109.3,-15.5}, {-0.39, 0.31,-0.87}, {-0.02, 0.11,-0.99}, {-0.78, 0.38, 0.50}, { 0.77, 0.09, 0.63},   22.9,  -50.7 },
        { 34, { -6.0,174.6,-21.0}, { 29.0,  7.2, -6.0}, { 41.7,  4.2, -5.9}, { 58.8,  2.3, -5.8}, { 32.6, -2.6, -8.2}, {-45.0,167.7,-54.0}, { 18.0,169.9,-64.0}, {-27.0,104.0,-28.0}, { 20.0,113.0,-27.0}, {-0.41, 0.14,-0.90}, { 0.09, 0.12,-0.99}, {-0.58, 0.22, 0.78}, { 0.76, 0.07, 0.65},   24.6,  -41.8 },
        { 35, { -3.5,177.8,-33.0}, { 15.3,  6.1, -2.4}, { 24.1,  3.9, -1.9}, { 39.1,  2.6, -2.6}, {  8.6, -0.5, -3.5}, {-38.0,184.0,-68.0}, { 27.0,186.0,-66.0}, {-23.0,104.0,-48.0}, { 21.0,106.0,-28.0}, {-0.39,-0.01,-0.92}, { 0.15, 0.18,-0.97}, {-0.36,-0.10, 0.93}, { 0.57, 0.00, 0.82},   15.0,  -12.5 },
        { 37, {  0.0,180.0,-45.0}, {  4.0,  0.0,  0.0}, {  4.0,  0.0,  0.0}, {  4.0,  0.0,  0.0}, {  0.0,  0.0,  0.0}, {-29.0,194.0,-83.0}, { 36.0,193.0,-66.0}, {-17.0,104.0,-73.0}, { 25.0,104.0,-20.0}, {-0.20, 0.05,-1.00}, { 0.20, 0.05,-1.00}, {-0.60,-0.75, 0.60}, { 0.60,-0.75, 0.60},    0.0,    0.0 },
    };
    build_track(g_mount_buf, kMountKf, 75u, kMountKf - 1u,
                kMountCtrls, sizeof(kMountCtrls) / sizeof(kMountCtrls[0]),
                p_climb_u, shift_pose(p_stand, { 0.0f, 90.0f, -45.0f }));

    // 2. HIAC Dismount Roof to Wall (34 kf = 67 frames @ 30 Hz = 2.23s; fixed anchor root=+-385, lift_y=380).
    //    Pure native C++ 19-bone AKI synthesis aligned to the true outer cell wall plane (Z=0 -> 0 wall/rail/roof clips)
    //    with exact per-segment 3D spine arch & rotation, exact boot yaw turns, and authentic lower-body wall turn;
    //    endpoints lock 0.00u/0.00deg to stock 0x31C9 (Z=-45) -> 0x3208.
    static constexpr IkCtrl kDismountCtrls[] = {
        // kf   pelvis              pelv_rot(p,y,r)      waist_rot(p,y,r)     chest_rot(p,y,r)     head_rot(p,y,r)      l_hand               r_hand               l_foot               r_foot                l_kp                 r_kp                 l_ep                 r_ep                 lfy     rfy
        {  0, {  0.0,180.0,-45.0}, {  4.0,  0.0,  0.0}, {  4.0,  0.0,  0.0}, {  4.0,  0.0,  0.0}, {  0.0,  0.0,  0.0}, {-29.0,194.0,-83.0}, { 36.0,193.0,-66.0}, {-17.0,104.0,-73.0}, { 25.0,104.0,-20.0}, {-0.20, 0.05,-1.00}, { 0.20, 0.05,-1.00}, {-0.60,-0.75, 0.60}, { 0.60,-0.75, 0.60},    0.0,    0.0 },
        {  2, {  3.2,177.2,-22.0}, { 22.0,-22.0, 14.0}, { 29.0,-18.0, 17.0}, { 35.0,-14.0, 18.0}, { 28.0,-16.0, 14.0}, {-12.0,180.0,-62.0}, { 44.0,179.0,-32.0}, { -5.0,105.8,-48.0}, { 22.0,105.8,-10.0}, { 0.45, 0.15,-0.88}, { 0.55, 0.12,-0.83}, {-0.82, 0.10, 0.15}, { 0.45, 0.10, 0.88},  -45.0,  -40.0 },
        {  4, {  5.8,173.9,  0.3}, { 42.4,-37.3, 26.9}, { 54.5,-29.0, 32.3}, { 63.4,-22.6, 32.9}, { 54.7,-27.7, 24.7}, {  0.6,163.6,-43.4}, { 52.0,165.9, -4.0}, {  6.8,107.6,-27.7}, { 19.4,107.3, -2.5}, { 0.79, 0.27,-0.55}, { 0.81, 0.16,-0.57}, {-0.94, 0.32, 0.15}, { 0.36, 0.32, 0.88},  -66.0,  -51.4 },
        {  6, {  9.1,167.6, 10.1}, { 52.9,-18.2, 19.9}, { 67.5, -9.0, 23.6}, { 79.5, -1.8, 22.8}, { 66.6, -9.1, 17.5}, { -6.1,143.7,-38.4}, { 48.5,138.4,-23.2}, { -2.3,110.3,  4.4}, { 20.8,108.3, -2.1}, { 0.50,-0.00,-0.87}, { 0.74, 0.21,-0.64}, {-0.86, 0.39, 0.35}, { 0.61, 0.09, 0.79},  -62.0,  -47.2 },
        {  8, { 16.0,156.9, 15.0}, { 54.7, -8.5,  0.7}, { 74.9, -3.3,  4.7}, { 92.1,  0.9,  4.5}, { 72.4, -4.3, -0.0}, { -9.3,122.2,-28.0}, { 37.3,118.8,-37.7}, {  5.2, 89.4, 20.9}, { 25.5,108.3,  1.5}, { 0.18,-0.10,-0.98}, { 0.61, 0.21,-0.76}, {-0.78, 0.28, 0.56}, { 0.79,-0.06, 0.62},  -42.0,  -31.2 },
        { 10, { 15.3,144.2, 18.2}, { 51.4, -3.9,-21.1}, { 73.0, -3.8,-16.9}, { 90.2, -3.8,-16.0}, { 66.6, -6.8,-22.9}, {-15.2,107.6, -6.5}, { 15.6,106.0,-38.9}, { 16.1, 67.0, 14.6}, { 31.2,109.7,  5.5}, {-0.31, 0.03,-0.95}, { 0.35, 0.29,-0.89}, {-0.69, 0.23, 0.69}, { 0.97,-0.04, 0.25},  -16.0,  -20.2 },
        { 12, {  8.9,139.2, 19.2}, { 47.4,-19.8,-29.7}, { 70.3,-19.8,-18.9}, { 86.2,-18.5,-14.6}, { 58.9,-24.0,-29.7}, {-16.6,101.4, -1.6}, { 18.7,104.3,-39.2}, { 22.5, 58.3, 14.0}, { 39.2,114.6, 10.6}, {-0.18, 0.08,-0.98}, { 0.37, 0.44,-0.82}, {-0.85, 0.12, 0.51}, { 0.96, 0.17, 0.23},   -8.0,  -42.0 },
        { 14, {  2.8,136.7, 19.4}, { 51.7,-25.9,-26.3}, { 75.0,-22.7,-13.6}, { 88.3,-19.4,-10.6}, { 63.5,-27.9,-26.4}, {-23.1,103.2,  1.6}, { 16.6,101.5,-32.1}, { 23.0, 55.9, 14.0}, { 42.6,111.7, 23.6}, { 0.02, 0.10,-0.99}, { 0.45, 0.30,-0.84}, {-0.92, 0.18, 0.34}, { 0.91, 0.20, 0.36},  -15.4,  -62.0 },
        { 16, { -1.6,129.1, 20.3}, { 55.1,-18.8,-19.3}, { 76.3,-12.4,-10.4}, { 86.5, -7.9,-11.4}, { 66.4,-18.1,-22.6}, {-28.8,105.4,  3.0}, { 12.0,101.0,-29.8}, { 15.2, 48.0, 18.8}, { 37.9, 88.3, 39.2}, {-0.12,-0.01,-0.99}, { 0.61, 0.05,-0.79}, {-0.85, 0.32, 0.41}, { 0.87, 0.21, 0.44},  -17.4,  -66.0 },
        { 18, { -1.3,115.2, 27.4}, { 38.2,-11.2,-16.0}, { 57.6, -5.4,-10.3}, { 71.5, -1.5, -9.8}, { 58.5, -5.3,-14.8}, {-30.9,104.6,  2.8}, { 15.2,102.2,-10.5}, {  5.1, 33.6, 21.0}, { 29.5, 54.4, 29.2}, {-0.09, 0.07,-0.99}, { 0.58, 0.16,-0.80}, {-0.74, 0.31, 0.59}, { 0.72, 0.33, 0.61},  -23.7,  -46.5 },
        { 20, {  0.4, 89.3, 38.2}, { 12.0, -5.2,-10.3}, { 30.3,  4.2, -7.1}, { 48.2,  9.3, -6.0}, { 40.5,  8.3, -7.6}, {-30.1, 98.6,  9.3}, { 22.0, 96.9,  7.6}, { -1.4, 12.9, 18.7}, { 22.5, 32.9, 14.5}, {-0.12, 0.23,-0.96}, { 0.43, 0.44,-0.79}, {-0.47, 0.04, 0.88}, { 0.77, 0.33, 0.55},  -22.0,  -26.3 },
        { 22, {  1.8, 53.0, 46.6}, { -6.5, -3.6, -4.6}, { 10.0,  8.6, -2.2}, { 31.8, 16.3, -0.3}, { 29.0, 19.4, -0.8}, {-33.3, 91.5,  9.6}, { 22.2, 93.2,  4.0}, { -5.2,-12.3, 14.5}, { 19.4, 23.8, 14.5}, {-0.19, 0.44,-0.88}, { 0.51, 0.71,-0.48}, {-0.59,-0.41, 0.70}, { 0.76,-0.34, 0.55},    3.5,  -22.2 },
        { 24, { -2.3, 24.1, 51.6}, {-19.6, -8.1, -0.4}, { -4.8,  4.9,  3.0}, { 18.4, 16.4,  7.2}, { 18.4, 24.8,  6.7}, {-31.9, 90.8, 11.2}, { 19.8, 93.1, 11.2}, { -7.4,-28.5, 14.5}, { 19.1,  3.3, 25.9}, {-0.19, 0.55,-0.81}, { 0.52, 0.77,-0.38}, {-0.84,-0.45, 0.31}, { 0.70,-0.70,-0.16},    4.3,  -24.9 },
        { 26, {-10.7, 12.0, 53.0}, {-18.4,-22.9,  1.2}, { -4.8, -7.5,  7.9}, { 13.4,  5.1, 15.7}, { 10.8, 15.4, 15.1}, {-30.6, 86.9, 14.0}, { 21.4, 89.6, 10.6}, { -8.6,-32.5, 15.0}, { 14.7,-28.8, 41.6}, {-0.25, 0.55,-0.80}, { 0.78, 0.47,-0.42}, {-0.86,-0.51, 0.09}, { 0.79,-0.59,-0.17},   -4.5,  -24.9 },
        { 28, {-14.8,  8.0, 52.6}, {-16.5,-33.6,  3.1}, { -4.0,-16.5, 11.7}, { 10.2, -3.0, 20.6}, {  5.6,  8.4, 19.2}, {-27.7, 90.9, 11.0}, { 25.4, 89.8, 11.0}, { -9.8,-33.7, 16.8}, {  4.3,-49.8, 55.4}, {-0.30, 0.55,-0.78}, { 0.92, 0.18,-0.34}, {-0.85,-0.53,-0.06}, { 0.91,-0.42,-0.01},   -9.9,  -49.6 },
        { 30, { -9.0,  6.5, 44.5}, { -7.0,-18.0,  2.0}, { -1.0, -8.5,  6.5}, {  7.5, -1.5, 10.0}, {  0.5,  4.0,  9.0}, {-28.0, 78.0, 11.5}, { 22.5, 89.5, 10.5}, {-15.0,-35.5, 19.0}, { 10.5,-62.0, 38.0}, {-0.52, 0.28,-0.81}, { 0.65, 0.14,-0.75}, {-0.75,-0.62, 0.25}, { 0.78,-0.58, 0.24},   -8.0,  -35.0 },
        { 32, { -2.5,  4.8, 36.8}, {  0.5, -6.0,  0.6}, {  2.0, -2.5,  2.0}, {  5.0, -0.5,  3.0}, { -6.5,  1.0,  2.5}, {-28.0, 62.0, 10.0}, { 21.2, 89.0,  9.5}, {-20.0,-37.2, 19.8}, { 15.5,-73.0, 25.0}, {-0.45, 0.14,-0.88}, { 0.35, 0.08,-0.93}, {-0.64,-0.72, 0.52}, { 0.64,-0.72, 0.52},   -3.0,  -12.0 },
        { 33, {  1.0,  4.0, 33.0}, {  4.0,  0.0,  0.0}, {  4.0,  0.0,  0.0}, {  4.0,  0.0,  0.0}, {-10.0,  0.0,  0.0}, {-28.0, 54.0,  6.0}, { 21.0, 89.0,  8.0}, {-22.0,-38.0, 20.0}, { 17.0,-78.0, 20.0}, {-0.20, 0.05,-1.00}, { 0.20, 0.05,-1.00}, {-0.60,-0.75, 0.60}, { 0.60,-0.75, 0.60},    0.0,    0.0 },
    };
    build_track(g_dismount_buf, kDismountKf, 67u, kDismountKf - 1u,
                kDismountCtrls, sizeof(kDismountCtrls) / sizeof(kDismountCtrls[0]),
                shift_pose(p_stand, { 0.0f, 90.0f, -45.0f }), p_climb_d);

    // 3. HIAC Attach Wall (10 kf, active kf 0..8 -> 17 frames @ 30 Hz; fixed anchor root=+-385, lift_y=92)
    //    Exact 0x31C9 at ringside (0, -2, +53 -> world Y=90, Z=438) -> athletic knee dip & reach -> grab mesh -> exact 0x3207!
    static constexpr IkCtrl kAttachCtrls[] = {
        { 0, { 0,  -2, 53}, {  4, 0, 0}, {  4, 0, 0}, {  4, 0, 0}, {  0, 0, 0}, {-29, 12, 15}, {36, 11, 32}, {-17, -78, 25}, {25, -78, 78}, kNarrowLK, kNarrowRK, kDefLE, kDefRE },
        { 3, { 0, -14, 44}, { 10, 0, 0}, { 14, 0, 0}, { 16, 0, 0}, {-15, 0, 0}, {-24, 26, 15}, {24, 44, 14}, {-18, -78, 36}, {20, -78, 46}, kNarrowLK, kNarrowRK, kDefLE, kDefRE },
        { 5, { 0,  -2, 36}, {  6, 0, 0}, {  8, 0, 0}, { 10, 0, 0}, {-12, 0, 0}, {-26, 48,  8}, {22, 78,  8}, {-22, -52, 22}, {18, -78, 28}, kNarrowLK, kNarrowRK, kDefLE, kDefRE },
        { 8, { 1,   4, 33}, {  4, 0, 0}, {  4, 0, 0}, {  4, 0, 0}, {-10, 0, 0}, {-30, 58,  8}, {20, 90,  9}, {-23, -40, 20}, {17, -78, 19}, kNarrowLK, kNarrowRK, kDefLE, kDefRE },
    };
    build_track(g_attach_buf, kAttachKf, 17u, 8u,
                kAttachCtrls, sizeof(kAttachCtrls) / sizeof(kAttachCtrls[0]),
                shift_pose(p_stand, { 0.0f, -92.0f, 53.0f }), p_climb_u);

    // 4. HIAC Detach Wall (10 kf, active kf 0..8 -> 17 frames @ 30 Hz; fixed anchor root=+-385, lift_y=92)
    //    Exact 0x3208 on outer wall -> step cleanly down to floor -> cushioned knee bend -> exact 0x31C9 at (0, -2, +59 -> world 444)!
    static constexpr IkCtrl kDetachCtrls[] = {
        { 0, { 1,   4, 33}, {  4, 0, 0}, {  4, 0, 0}, {  4, 0, 0}, {-10, 0, 0}, {-28, 54,  6}, {21, 89,  8}, {-22, -38, 20}, {17, -78, 20}, kNarrowLK, kNarrowRK, kDefLE, kDefRE },
        { 3, { 0,  -4, 40}, {  8, 0, 0}, { 10, 0, 0}, { 12, 0, 0}, {  5, 0, 0}, {-26, 38, 13}, {22, 56, 15}, {-20, -66, 28}, {18, -78, 36}, kNarrowLK, kNarrowRK, kDefLE, kDefRE },
        { 5, { 0, -14, 52}, { 12, 0, 0}, { 16, 0, 0}, { 18, 0, 0}, {  8, 0, 0}, {-26, 16, 26}, {26, 18, 34}, {-18, -78, 40}, {22, -78, 62}, kNarrowLK, kNarrowRK, kDefLE, kDefRE },
        { 8, { 0,  -2, 59}, {  4, 0, 0}, {  4, 0, 0}, {  4, 0, 0}, {  0, 0, 0}, {-29, 12, 21}, {36, 11, 38}, {-17, -78, 31}, {25, -78, 84}, kNarrowLK, kNarrowRK, kDefLE, kDefRE },
    };
    build_track(g_detach_buf, kDetachKf, 17u, 8u,
                kDetachCtrls, sizeof(kDetachCtrls) / sizeof(kDetachCtrls[0]),
                p_climb_d, shift_pose(p_stand, { 0.0f, -92.0f, 59.0f }));

    // 5. HIAC Crash Through Cell Wall / Door (23 kf = 45 frames @ 30 Hz = 1.50s; anchor on wall plane Z=0, floor Y=0).
    //    Victim leans back groggy at Z=-22 (inside Cell, facing inward -Z), takes a strong strike that blasts
    //    shoulders & spine straight backward THROUGH the Z=0 steel mesh/door into airborne tumble (Z=+10..+88),
    //    crashes hard onto the outside floor (Y=18, Z=+116), rebounds, and settles supine at Z=+126!
    static constexpr IkCtrl kCrashThroughCtrls[] = {
        // kf   pelvis              pelv_rot(p,y,r)      waist_rot(p,y,r)     chest_rot(p,y,r)     head_rot(p,y,r)      l_hand               r_hand               l_foot               r_foot                l_kp                 r_kp                 l_ep                 r_ep                 lfy     rfy
        {  0, {  0.0, 82.0,-22.0}, { -8.0,  0.0,  0.0}, {-10.0,  0.0,  0.0}, {-12.0,  0.0,  0.0}, { 16.0,  0.0,  0.0}, {-32.0, 74.0,-24.0}, { 32.0, 74.0,-24.0}, {-18.0, 12.0,-32.0}, { 18.0, 12.0,-26.0}, {-0.20, 0.05,-1.00}, { 0.20, 0.05,-1.00}, {-0.75,-0.55, 0.35}, { 0.75,-0.55, 0.35},    0.0,    0.0 },
        {  2, {  0.0, 84.0, -8.0}, {-24.0,  6.0,  4.0}, {-30.0,  8.0,  5.0}, {-38.0, 10.0,  6.0}, {-48.0, 12.0,  4.0}, {-48.0,104.0, -6.0}, { 46.0,108.0, -2.0}, {-16.0, 16.0,-24.0}, { 18.0, 14.0,-18.0}, {-0.22, 0.25,-0.94}, { 0.22, 0.25,-0.94}, {-0.85,-0.15, 0.50}, { 0.85,-0.15, 0.50},    0.0,    0.0 },
        {  4, {  2.0, 82.0, 12.0}, {-44.0,  8.0,  6.0}, {-52.0, 10.0,  7.0}, {-60.0, 10.0,  6.0}, {-66.0, 12.0,  4.0}, {-54.0,118.0, 16.0}, { 52.0,122.0, 22.0}, {-18.0, 28.0,-16.0}, { 20.0, 22.0, -8.0}, {-0.25, 0.45,-0.86}, { 0.25, 0.45,-0.86}, {-0.85, 0.10, 0.52}, { 0.85, 0.10, 0.52},    0.0,    0.0 },
        {  7, {  3.0, 74.0, 40.0}, {-64.0,  6.0,  5.0}, {-70.0,  6.0,  5.0}, {-76.0,  6.0,  4.0}, {-72.0,  8.0,  2.0}, {-52.0, 96.0, 46.0}, { 52.0,100.0, 52.0}, {-22.0, 48.0,  2.0}, { 24.0, 40.0,  8.0}, {-0.25, 0.65,-0.72}, { 0.25, 0.65,-0.72}, {-0.80, 0.25, 0.54}, { 0.80, 0.25, 0.54},    0.0,    0.0 },
        { 10, {  2.0, 56.0, 70.0}, {-80.0,  4.0,  3.0}, {-82.0,  4.0,  3.0}, {-84.0,  4.0,  2.0}, {-68.0,  4.0,  0.0}, {-48.0, 62.0, 78.0}, { 50.0, 66.0, 84.0}, {-24.0, 62.0, 24.0}, { 24.0, 56.0, 30.0}, {-0.22, 0.80,-0.56}, { 0.22, 0.80,-0.56}, {-0.75, 0.35, 0.56}, { 0.75, 0.35, 0.56},    0.0,    0.0 },
        { 13, {  1.0, 30.0, 98.0}, {-88.0,  2.0,  2.0}, {-88.0,  2.0,  2.0}, {-86.0,  2.0,  1.0}, {-62.0,  2.0,  0.0}, {-48.0, 28.0,114.0}, { 50.0, 30.0,118.0}, {-22.0, 72.0, 44.0}, { 24.0, 66.0, 50.0}, {-0.20, 0.90,-0.38}, { 0.20, 0.90,-0.38}, {-0.70, 0.40, 0.58}, { 0.70, 0.40, 0.58},    0.0,    0.0 },
        { 15, {  0.0, 18.0,114.0}, {-90.0,  0.0,  0.0}, {-89.0,  0.0,  0.0}, {-86.0,  0.0,  0.0}, {-56.0,  0.0,  0.0}, {-54.0, 18.0,136.0}, { 54.0, 18.0,138.0}, {-20.0, 64.0, 58.0}, { 22.0, 58.0, 62.0}, {-0.20, 0.92,-0.34}, { 0.20, 0.92,-0.34}, {-0.70, 0.45, 0.55}, { 0.70, 0.45, 0.55},    0.0,    0.0 },
        { 17, {  0.0, 27.0,120.0}, {-86.0,  0.0,  0.0}, {-86.0,  0.0,  0.0}, {-84.0,  0.0,  0.0}, {-60.0,  0.0,  0.0}, {-50.0, 26.0,144.0}, { 50.0, 26.0,144.0}, {-20.0, 46.0, 56.0}, { 22.0, 40.0, 60.0}, {-0.20, 0.88,-0.42}, { 0.20, 0.88,-0.42}, {-0.70, 0.45, 0.55}, { 0.70, 0.45, 0.55},    0.0,    0.0 },
        { 19, {  0.0, 18.0,124.0}, {-90.0,  0.0,  0.0}, {-90.0,  0.0,  0.0}, {-88.0,  0.0,  0.0}, {-74.0,  0.0,  0.0}, {-48.0, 14.0,148.0}, { 48.0, 14.0,148.0}, {-18.0, 16.0, 54.0}, { 20.0, 16.0, 56.0}, {-0.20, 0.95,-0.25}, { 0.20, 0.95,-0.25}, {-0.70, 0.45, 0.55}, { 0.70, 0.45, 0.55},    0.0,    0.0 },
        { 21, {  0.0, 18.0,126.0}, {-90.0,  0.0,  0.0}, {-90.0,  0.0,  0.0}, {-88.0,  0.0,  0.0}, {-78.0,  0.0,  0.0}, {-46.0, 14.0,150.0}, { 46.0, 14.0,150.0}, {-18.0, 14.0, 52.0}, { 20.0, 14.0, 54.0}, {-0.20, 0.95,-0.25}, { 0.20, 0.95,-0.25}, {-0.70, 0.45, 0.55}, { 0.70, 0.45, 0.55},    0.0,    0.0 },
    };
    const AkiPose crash_start = eval_ik_pose(kCrashThroughCtrls[0]);
    const AkiPose crash_end   = eval_ik_pose(kCrashThroughCtrls[sizeof(kCrashThroughCtrls) / sizeof(kCrashThroughCtrls[0]) - 1]);
    build_track(g_crash_buf, kCrashKf, 45u, kCrashKf - 2u,
                kCrashThroughCtrls, sizeof(kCrashThroughCtrls) / sizeof(kCrashThroughCtrls[0]),
                crash_start, crash_end);

    // 6 & 7. HIAC OMG! Cell Wall Break #4 (33 kf = 64 frames @ 30 Hz = 2.13s; anchor on wall plane Z=0, floor Y=0).
    //        Pure native C++ 19-bone AKI synthesis of the paired 2-man Running Powerslam Through the Cell Wall:
    //        Attacker scoops wall-groggy Victim onto shoulders (f0..16), backs up (f16..28), sprints straight
    //        through the Z=0 steel wall panel at exact impact frame f35, powerslams Victim onto the outside
    //        ringside floor at f44, and rolls up to standing outside (f63) while Victim stays supine.
    static constexpr IkCtrl kOmg4AtkCtrls[] = {
        {  0, { -7.2, 86.3,-108.8}, {170.7, -6.4,-177.4}, {166.3, -1.4,-177.9}, {158.8,  1.1,-174.2}, {-169.2,  8.6,-178.1}, { 16.7,109.2,-64.0}, {-40.7, 90.1,-90.4}, {  6.5, 11.0,-123.0}, {-38.2, 15.8,-90.0}, { 0.34,-0.15, 0.93}, {-0.11, 0.27, 0.96}, { 0.56,-0.48,-0.67}, {-0.37, 0.01,-0.93}, -165.3,  154.7 },
        {  1, {  6.6, 86.7,-99.6}, {165.1, 10.3,-175.7}, {158.8, 13.2,-170.2}, {154.6, 13.2,-152.6}, {178.9, 28.0,-164.3}, { 26.9,144.1,-31.2}, {-13.5, 89.3,-74.7}, {  8.1, 13.3,-120.8}, { -9.0, 13.7,-79.9}, { 0.14,-0.31, 0.94}, {-0.63, 0.26, 0.73}, { 0.86,-0.37,-0.36}, {-0.25,-0.35,-0.90}, -177.4,  156.3 },
        {  2, { 12.4, 80.2,-88.7}, {160.4,  6.6,-163.2}, {154.5,  2.2,-154.0}, {145.4,-12.1,-133.1}, {161.7, 20.1,-146.3}, {  8.2,156.5,-22.9}, { -5.5, 83.4,-53.4}, { 32.1, 20.7,-75.4}, { -6.9, 12.8,-78.1}, {-0.05, 0.17, 0.98}, {-0.65, 0.23, 0.72}, { 0.92, 0.06,-0.39}, {-0.12,-0.61,-0.79}, -169.2,  150.8 },
        {  3, { 20.2, 65.8,-72.7}, {160.4,  5.0,-156.6}, {163.9,-14.2,-142.0}, {169.6,-26.9,-113.6}, {164.9, 24.0,-139.8}, {  4.9,151.3,-35.3}, {-10.0, 69.9,-23.1}, { 43.7, 11.1,-41.5}, { -4.8, 11.9,-76.2}, {-0.32, 0.36, 0.88}, {-0.62, 0.17, 0.76}, { 0.73, 0.11,-0.68}, { 0.31,-0.77,-0.55},  168.5,  136.3 },
        {  4, { 26.2, 62.8,-63.9}, {165.7, 18.9,-160.5}, {170.5, -4.9,-141.9}, {-179.6,-16.0,-112.5}, {174.5, 36.1,-135.4}, {  9.4,130.9,-23.6}, {-20.7, 74.7, -7.9}, { 42.9, 11.7,-40.8}, { -4.4, 11.6,-76.2}, {-0.33, 0.28, 0.90}, {-0.60, 0.12, 0.79}, { 0.84, 0.37,-0.41}, { 0.77,-0.63,-0.08},  163.6,  129.6 },
        {  5, { 27.5, 68.1,-63.7}, {168.2, 26.3,-161.0}, {170.7,  8.1,-148.4}, {175.1, -2.6,-129.0}, {-159.9, 43.4,-156.9}, { 22.5,126.6,-17.6}, {-27.8, 91.8,-21.2}, { 42.9, 11.8,-40.8}, { -4.1, 11.3,-76.2}, {-0.26, 0.25, 0.93}, {-0.52, 0.10, 0.85}, { 0.95, 0.07,-0.31}, { 0.61,-0.79, 0.04},  171.9,  131.3 },
        {  6, { 23.8, 75.1,-62.6}, {177.4, 33.5,-173.4}, {175.9, 21.2,-164.9}, {175.5, 13.2,-153.0}, {-133.9, 33.2,174.4}, { 27.6,115.5,-15.3}, {-27.0,119.9,-34.4}, { 42.9, 12.0,-40.8}, { -3.7, 11.0,-76.2}, {-0.40, 0.16, 0.90}, {-0.67, 0.11, 0.73}, { 0.94,-0.26,-0.21}, { 0.27,-0.96, 0.12},  169.2,  130.0 },
        {  7, { 16.3, 84.5,-65.8}, {-175.3, 36.7,179.6}, {-176.6, 30.6,-177.2}, {-178.0, 26.7,-172.3}, {-125.4, 20.0,161.3}, { 20.8,130.9,-17.9}, {-31.4,147.4,-48.7}, { 42.4, 12.4,-40.8}, { -3.7, 10.9,-76.2}, {-0.53, 0.09, 0.84}, {-0.76, 0.08, 0.64}, { 0.73,-0.68,-0.08}, {-0.33,-0.95,-0.00},  164.4,  127.2 },
        {  8, { 14.5, 90.2,-70.4}, {-174.9, 28.1,177.9}, {-173.3, 27.8,174.3}, {-172.0, 27.4,170.8}, {-128.0, 12.8,153.9}, { 13.7,124.4,-34.1}, {-23.5,167.7,-52.5}, { 40.4, 19.2,-70.3}, { -3.7, 10.8,-76.2}, {-0.02,-0.08, 1.00}, {-0.55, 0.05, 0.83}, { 0.74,-0.67, 0.02}, {-0.73,-0.66,-0.19}, -172.4,  135.3 },
        {  9, { 19.6, 88.0,-76.4}, {-175.3, 19.8,173.9}, {-173.7, 22.5,170.6}, {-172.1, 24.1,168.2}, {-132.1, 15.3,154.5}, { 28.1,144.3,-42.7}, {-17.6,169.2,-63.6}, { 42.4, 12.5,-90.5}, { -5.1, 11.9,-76.2}, {-0.06,-0.24, 0.97}, {-0.72, 0.17, 0.67}, { 0.38,-0.90, 0.22}, {-0.69,-0.71,-0.13},  175.6,  137.7 },
        { 10, { 19.4, 87.0,-81.6}, {-174.1, 24.7,172.9}, {-172.1, 30.6,169.3}, {-170.1, 34.1,167.6}, {-146.8,  9.2,160.6}, { 26.3,168.4,-50.1}, {-21.7,167.6,-87.9}, { 42.9, 11.6,-91.2}, { -4.1, 19.5,-104.7}, { 0.02,-0.18, 0.98}, {-0.35,-0.18, 0.92}, { 0.31,-0.55, 0.78}, {-0.59,-0.79,-0.15},  176.1,  134.7 },
        { 11, { 16.1, 84.4,-90.5}, {-177.0, 20.6,170.6}, {-174.3, 29.7,166.9}, {-172.0, 35.2,166.1}, {-147.4, 12.9,159.3}, { 21.6,171.8,-54.4}, {-16.6,164.9,-81.4}, { 42.9, 11.6,-91.2}, { -3.0, 12.6,-116.6}, {-0.17,-0.10, 0.98}, {-0.42,-0.22, 0.88}, { 0.58,-0.27, 0.77}, {-0.71,-0.68,-0.16},  179.2,  160.1 },
        { 12, { 13.1, 87.0,-99.9}, {175.9,  9.1,173.5}, {178.0, 21.7,170.4}, {179.6, 29.4,171.2}, {-151.1, 12.5,166.0}, { 16.3,165.5,-61.8}, {-22.0,157.1,-76.6}, { 40.4, 11.2,-91.2}, { -4.4, 11.5,-117.5}, { 0.06, 0.11, 0.99}, {-0.42,-0.15, 0.90}, { 0.63,-0.27, 0.72}, {-0.69,-0.64,-0.34}, -175.0,  166.8 },
        { 13, { 13.6, 87.7,-100.0}, {173.8,  3.3,175.6}, {174.9, 14.9,172.9}, {175.4, 21.8,175.2}, {-151.4,  6.4,161.1}, { 20.8,161.8,-61.7}, {-19.4,149.2,-66.9}, { 38.7, 15.1,-100.6}, { -4.8, 11.3,-117.5}, { 0.24, 0.03, 0.97}, {-0.26,-0.18, 0.95}, { 0.60,-0.47, 0.65}, {-0.76,-0.51,-0.39}, -171.6,  170.4 },
        { 14, { 17.3, 86.1,-92.0}, {169.6,  5.7,176.5}, {170.0, 16.1,174.0}, {169.9, 22.2,177.5}, {-153.8,  5.7,150.6}, { 25.0,156.1,-47.5}, {-14.2,145.6,-53.4}, { 28.8, 15.5,-104.9}, { -4.1, 11.5,-117.5}, { 0.44,-0.17, 0.88}, {-0.26,-0.27, 0.93}, { 0.60,-0.54, 0.59}, {-0.78,-0.51,-0.36}, -173.7,  168.7 },
        { 15, { 18.2, 84.8,-78.2}, {166.2,  9.9,178.1}, {165.9, 20.1,175.7}, {165.2, 26.0,-179.5}, {-154.9, 12.6,150.3}, { 20.7,153.3,-29.6}, {-13.4,142.6,-36.7}, { 27.6, 13.1,-107.1}, { -5.1, 23.9,-101.9}, { 0.27,-0.39, 0.88}, {-0.34,-0.25, 0.91}, { 0.58,-0.52, 0.63}, {-0.78,-0.53,-0.34}, -168.9,  118.3 },
        { 16, { 15.3, 84.6,-58.2}, {157.8, -4.3,172.7}, {158.0,  5.6,170.3}, {157.6, 11.4,175.9}, {-164.5, -1.1,158.7}, { 31.6,145.9, -2.1}, {-10.6,135.3, -3.7}, { 27.6, 15.6,-102.1}, { -9.4, 14.5,-45.1}, { 0.15,-0.52, 0.84}, {-0.29, 0.21, 0.93}, { 0.73,-0.55, 0.40}, {-0.73,-0.58,-0.37}, -154.2,  170.7 },
        { 17, { 13.8, 81.5,-30.8}, {163.5,  3.9,173.3}, {162.9, 11.5,171.1}, {163.3, 16.0,174.2}, {-161.4, -0.1,159.6}, { 28.0,148.1, 20.2}, {-10.1,140.1, 18.8}, { 28.8, 25.9,-54.5}, { -7.6, 11.9,-40.5}, { 0.25,-0.38, 0.89}, {-0.33,-0.07, 0.94}, { 0.69,-0.50, 0.52}, {-0.78,-0.56,-0.27},  176.0,  170.9 },
        { 18, { 14.5, 82.3, -1.8}, {161.1, 10.9,177.0}, {159.4, 16.2,175.1}, {160.2, 19.3,175.6}, {-166.2,  1.8,163.8}, { 19.6,141.8, 52.7}, {-17.2,140.0, 47.2}, { 31.7, 12.3,  0.3}, { -7.3, 14.5,-36.8}, { 0.22, 0.03, 0.98}, {-0.36,-0.36, 0.86}, { 0.59,-0.60, 0.54}, {-0.85,-0.18,-0.50}, -172.5,  169.8 },
        { 19, { 15.6, 83.0, 12.4}, {164.9,-12.9,178.5}, {162.6, -9.9,175.9}, {163.8, -8.2,174.3}, {167.2,-26.0,170.3}, { 36.6,143.9, 57.5}, {-11.2,131.3, 61.0}, { 31.3, 12.3,  0.3}, { -1.2, 25.7,-21.2}, { 0.49,-0.08, 0.87}, {-0.12,-0.52, 0.85}, { 0.80,-0.58, 0.14}, {-0.81,-0.24,-0.53}, -156.5, -166.6 },
        { 20, {  6.6, 92.5, 20.4}, {134.2,-10.9,160.0}, {131.8, -9.2,157.6}, {133.3, -9.4,153.6}, {150.6,-31.4,165.8}, { 67.0, 97.7, 69.9}, {  1.9,110.6, 91.5}, { 31.7, 14.6,  3.9}, {-19.0, 62.8,  6.3}, { 0.30,-0.09, 0.95}, {-0.22,-0.41, 0.89}, { 0.58,-0.03,-0.81}, {-0.92, 0.24,-0.32}, -154.5, -164.5 },
        { 21, { -7.1, 82.8, 37.2}, {101.8, -5.3,133.8}, { 98.4, -4.1,131.6}, { 92.4,  1.8,131.2}, {109.9,-34.7,128.1}, { 64.1, 40.2, 72.0}, { 11.1, 47.1,105.8}, {  6.1, 29.0,-11.9}, {-52.8, 66.5, 37.5}, { 0.23,-0.58, 0.78}, { 0.14,-0.64, 0.75}, { 0.58, 0.06,-0.81}, {-0.84, 0.47, 0.28}, -155.4, -155.4 },
        { 22, {-20.7, 52.9, 69.9}, { 75.2,-20.5,117.8}, { 70.0,-18.9,114.2}, { 60.3, -3.4,116.7}, { 58.8,-11.0,110.0}, { 62.2, 18.6, 75.5}, { 16.8, 19.2,113.3}, {-29.1, 23.6, -1.8}, {-64.5, 19.1, 67.7}, { 0.67,-0.71, 0.24}, { 0.52,-0.80, 0.31}, { 0.40, 0.38,-0.83}, {-0.53, 0.36, 0.77}, -110.4, -110.4 },
        { 23, {-33.0, 54.3, 91.8}, { 69.2,-30.5,110.4}, { 65.7,-27.4,106.9}, { 58.0, -9.7,109.1}, { 49.1,-19.1, 99.5}, { 56.9, 43.7, 83.7}, { 17.1, 20.2,122.5}, {-39.8, 24.9, 24.1}, {-69.5, 28.3, 70.5}, { 0.94,-0.34, 0.04}, { 0.50,-0.86, 0.04}, { 0.04, 0.59,-0.80}, {-0.53,-0.19, 0.83},  -65.4,  -65.4 },
        { 24, {-39.7, 56.0,101.6}, { 55.8,-32.8,100.1}, { 55.1,-28.7, 98.0}, { 50.5, -8.7,101.3}, { 41.1,-41.8, 88.5}, { 45.1, 61.9, 85.4}, { 17.7, 17.4,124.5}, {-43.5, 31.2, 40.7}, {-76.2, 28.3, 98.9}, { 0.87, 0.38,-0.32}, { 0.55,-0.81,-0.20}, {-0.21, 0.67,-0.71}, {-0.25,-0.26, 0.93},  -26.8,  -48.9 },
        { 25, {-43.2, 54.8,108.6}, { 55.2,-45.3, 92.4}, { 47.5,-40.5, 85.7}, { 44.9,-19.8, 92.6}, { 33.5,-59.0, 71.0}, {  5.5, 91.2, 74.7}, { 14.8, 24.6,131.5}, {-46.4, 13.9, 60.2}, {-71.6, 18.9,116.3}, { 0.83, 0.32,-0.46}, { 0.72,-0.69,-0.07}, {-0.95, 0.30,-0.08}, {-0.49,-0.32, 0.81},  -35.2,  -60.5 },
        { 26, {-53.4, 49.5,107.1}, { 38.9,-54.5, 64.8}, { 36.3,-48.1, 61.2}, { 45.0,-27.2, 75.2}, { 48.6,-73.8, 71.6}, {-41.9, 75.9, 59.4}, { 13.7, 34.8,131.1}, {-53.6, 12.7, 54.1}, {-69.5, 19.1,114.1}, { 0.70, 0.53,-0.47}, { 0.80,-0.60, 0.06}, {-0.85, 0.49, 0.17}, {-0.53,-0.31, 0.79},  -39.9,  -61.0 },
        { 27, {-56.7, 45.1, 96.7}, { 25.6,-54.1, 34.2}, { 29.9,-48.6, 36.0}, { 42.8,-36.4, 47.9}, { 37.9,-73.1, 42.7}, {-32.4, 88.1, 42.8}, { -9.9, 49.6,131.1}, {-60.9, 11.4, 47.9}, {-67.3, 19.3,111.8}, { 0.53, 0.64,-0.56}, { 0.83,-0.55, 0.08}, {-0.95, 0.22,-0.24}, {-0.39, 0.41, 0.82},  -41.7,  -56.8 },
        { 28, {-64.0, 60.3, 85.4}, { 14.7,-59.2, 16.1}, { 22.8,-54.7, 21.5}, { 34.2,-49.4, 28.2}, { 66.4,-80.6, 63.6}, {-45.9, 95.2, 34.1}, {-22.7, 79.0,128.7}, {-60.5, 12.0, 47.9}, {-80.9, 18.5,110.8}, { 0.60, 0.48,-0.64}, { 0.88,-0.47, 0.02}, {-0.93,-0.31,-0.21}, {-0.88, 0.08, 0.47},  -36.8,  -60.0 },
        { 29, {-72.7, 79.7, 79.2}, { 50.4,-71.4, 55.3}, { 53.7,-65.0, 57.0}, { 61.0,-55.6, 61.7}, {101.6,-70.3,101.5}, {-67.0, 89.3, 44.0}, {-41.6, 82.8,112.0}, {-61.7, 12.3, 45.0}, {-84.9, 16.8,110.8}, { 0.71, 0.34,-0.61}, { 0.97,-0.24,-0.05}, {-0.82, 0.40,-0.40}, {-0.65, 0.20, 0.73},  -49.5, -118.3 },
        { 30, {-75.7, 86.7, 75.5}, {122.4,-74.9,124.0}, {106.3,-70.1,107.3}, { 97.2,-59.4, 98.1}, {123.7,-65.5,122.8}, {-68.2, 95.7, 43.3}, {-43.8, 97.6,106.2}, {-49.3, 15.6, 58.7}, {-89.0, 15.2,110.8}, { 0.94, 0.33,-0.01}, { 0.99,-0.12, 0.12}, {-0.62, 0.46,-0.64}, {-0.85,-0.14, 0.50},  -92.2, -112.2 },
        { 31, {-76.0, 84.8, 72.4}, {151.4,-69.4,151.6}, {133.6,-67.0,133.7}, {115.6,-57.3,117.4}, {155.8,-70.4,154.9}, {-54.4, 91.5, 41.8}, {-50.2, 93.5,109.7}, {-50.5, 11.2, 60.9}, {-91.9, 16.5,100.8}, { 0.95, 0.29, 0.08}, { 0.90,-0.05, 0.43}, {-0.71, 0.25,-0.66}, {-0.95,-0.18, 0.27},  -97.8, -141.6 },
        { 32, {-75.3, 84.3, 72.7}, {157.9,-66.3,158.9}, {141.1,-64.6,142.3}, {120.9,-55.6,124.7}, {173.2,-70.8,173.2}, {-44.4, 94.0, 46.9}, {-53.4, 95.9,113.7}, {-50.5, 11.2, 60.5}, {-91.9, 13.8, 96.6}, { 0.95, 0.27, 0.14}, { 0.83,-0.04, 0.56}, {-0.72, 0.06,-0.69}, {-0.97,-0.24, 0.09}, -101.4, -138.6 },
    };
    static constexpr IkCtrl kOmg4VicCtrls[] = {
        {  0, {-20.5, 84.7,-18.8}, {  7.8,  4.7, -0.6}, { 14.9,  5.3,  0.2}, { 29.0,  5.3, -0.6}, { -5.2, -1.3, -5.3}, {-54.2, 90.0,-28.8}, { 13.0, 88.7,-31.2}, {-46.4, 11.1, -9.1}, {  3.6, 11.1,-37.2}, {-0.44,-0.02,-0.90}, { 0.15, 0.25,-0.96}, {-0.11, 0.10, 0.99}, { 0.30, 0.18, 0.94},   30.7,  -11.6 },
        {  1, {-25.2, 87.0,-16.3}, {  3.2,  5.6, -1.5}, { 10.1,  2.2,  3.1}, { 22.3,  1.7,  5.6}, { -3.0, -4.6, -6.1}, {-75.5,106.1,-42.2}, { 11.7, 91.3,-28.1}, {-46.4, 11.1, -9.1}, { -3.2, 13.6,-29.9}, {-0.28,-0.04,-0.96}, {-0.11, 0.15,-0.98}, {-0.22,-0.15, 0.96}, { 0.07, 0.02, 1.00},   22.1,  -14.3 },
        {  2, {-33.7, 91.1, -8.3}, {  3.3,  7.5,  2.0}, { 10.8,  0.8, 10.1}, { 21.5,  0.2, 15.4}, {  0.6,-10.4, -5.3}, {-69.0,144.1,-63.8}, {  6.0, 91.3,-19.6}, {-47.2, 11.9, -9.1}, {-22.3, 13.6, -8.0}, {-0.46, 0.04,-0.89}, {-0.27,-0.02,-0.96}, {-0.71,-0.41, 0.57}, {-0.17,-0.03, 0.99},   18.3,   -2.7 },
        {  3, {-41.7, 91.3, -5.4}, {  8.8, 16.2,  4.5}, { 17.8,  5.0, 15.0}, { 28.0,  2.2, 22.0}, {  5.6,-12.0, -8.9}, {-45.6,160.7,-73.3}, {  2.3, 86.7,-27.7}, {-55.0, 17.6, -2.1}, {-24.6, 13.6, -6.6}, {-0.48, 0.01,-0.88}, {-0.36,-0.05,-0.93}, {-0.94,-0.33,-0.01}, {-0.32,-0.14, 0.94},   23.5,   -0.1 },
        {  4, {-45.6, 86.9,-12.8}, {  6.8, 13.7, 12.1}, { 20.8, -3.7, 26.5}, { 33.9, -8.7, 37.3}, {  2.4,-19.1, 10.1}, {-11.2,128.5,-76.8}, {  8.5, 80.0,-37.4}, {-58.9, 12.7, 13.2}, {-45.5, 15.3,-18.2}, {-0.51,-0.24,-0.83}, { 0.18, 0.02,-0.98}, {-0.89,-0.12,-0.45}, {-0.50,-0.35, 0.79},   20.0,  -21.7 },
        {  5, {-43.8, 92.8,-31.5}, { -6.8,-15.4, 38.5}, { 21.1,-23.2, 61.6}, { 38.0,-18.5, 75.4}, { -7.1,-38.6, 48.0}, { 14.7,126.4,-68.1}, { 15.2, 73.6,-34.3}, {-88.7, 49.5,-49.5}, {-61.3, 15.3,-28.4}, {-0.12, 0.39,-0.91}, { 0.19,-0.09,-0.98}, {-0.77, 0.47,-0.43}, {-0.78,-0.41, 0.47},   47.3,   -3.1 },
        {  6, {-30.7,124.9,-55.7}, {  2.8,-48.0, 69.7}, { 31.0,-34.0, 95.2}, { 40.1,-20.0,102.7}, { 16.4,-60.5, 83.1}, { 27.4,139.1,-75.3}, { 25.8, 91.4,-43.5}, {-63.6,137.1,-99.6}, {-75.4, 69.8,-48.8}, { 0.68, 0.55,-0.48}, { 0.47,-0.55,-0.69}, {-0.74, 0.63,-0.26}, {-0.82,-0.54, 0.21},   23.3,  -48.0 },
        {  7, {-18.7,157.9,-71.8}, { 55.2,-52.4,137.5}, { 47.3,-30.0,141.6}, { 39.5,-16.2,143.2}, { 60.2,-44.2,147.4}, { 38.8,157.5,-73.4}, { -1.1, 98.3,-53.1}, {-36.2,175.6,-124.6}, {-63.0,173.9,-110.0}, { 0.80,-0.43,-0.42}, {-0.05,-0.87,-0.49}, {-0.24, 0.97, 0.09}, {-0.99,-0.08, 0.07},    6.8,  -66.2 },
        {  8, { -0.5,176.4,-80.6}, { 76.9,-35.2,174.5}, { 55.8,-25.7,-174.7}, { 40.5,-24.8,-170.4}, { 64.3,-21.6,-170.2}, { 52.1,165.7,-45.6}, {-34.3,123.2,-77.3}, { -1.7,191.1,-133.0}, { -4.3,219.2,-117.3}, { 0.44,-0.87,-0.22}, {-0.56,-0.46,-0.69}, {-0.15, 0.84, 0.52}, {-0.80, 0.60, 0.02},    4.8,  -10.5 },
        {  9, { 10.4,178.4,-86.9}, { 66.5,-25.5,-173.9}, { 46.7,-29.6,-158.6}, { 36.1,-37.2,-149.9}, { 53.5,-17.7,-155.1}, { 55.3,138.9,-33.9}, {-36.2,125.4,-106.3}, { 33.5,186.2,-145.5}, { 23.4,222.5,-126.0}, {-0.14,-0.98,-0.10}, {-0.44,-0.40,-0.80}, {-0.05, 0.99,-0.11}, {-0.73, 0.68, 0.12},  -11.4,  -26.8 },
        { 10, {  8.3,174.0,-93.0}, { 59.4,-20.0,-165.2}, { 38.8,-32.0,-158.0}, { 30.5,-42.5,-148.8}, { 48.1,-19.1,-156.4}, { 34.6, 97.3,-50.3}, { -4.2,124.7,-112.3}, { 39.8,186.2,-155.2}, { 29.0,212.4,-146.4}, {-0.22,-0.95,-0.22}, {-0.31,-0.64,-0.71}, { 0.46, 0.67, 0.59}, {-0.49, 0.78,-0.39},   -6.0,  -30.5 },
        { 11, {  5.3,169.9,-93.2}, { 57.8,-23.8,-170.9}, { 29.2,-29.2,-178.2}, { 15.5,-34.8,-172.5}, { 38.1,-22.6,-170.3}, { 47.6, 93.5,-84.7}, {  6.4,120.5,-107.7}, { 37.4,187.4,-153.1}, { 27.0,190.2,-155.2}, {-0.13,-0.95,-0.27}, {-0.19,-0.87,-0.45}, { 0.76, 0.48, 0.44}, {-0.54, 0.77,-0.33},   -2.8,  -28.3 },
        { 12, {  2.5,170.6,-91.2}, { 59.9,-22.3,-172.7}, { 28.6,-23.0,175.7}, { 13.6,-25.6,-179.3}, { 33.4,-22.3,-172.3}, { 44.3,102.9,-88.6}, {  4.6,119.9,-104.1}, { 35.1,188.6,-151.0}, { 25.0,168.0,-163.9}, {-0.10,-0.96,-0.27}, {-0.42,-0.89,-0.20}, { 0.79, 0.39, 0.47}, {-0.69, 0.61,-0.38},   -7.1,  -23.8 },
        { 13, { -2.2,169.8,-85.5}, { 54.1,-21.6,-179.8}, { 22.3,-17.0,171.1}, {  6.4,-17.6,175.6}, { 27.5,-16.0,177.9}, { 40.7,112.1,-89.1}, {  1.0,119.9,-102.7}, { 23.3,187.8,-152.4}, {  3.0,166.3,-162.5}, {-0.02,-0.98,-0.21}, {-0.02,-1.00,-0.00}, { 0.79, 0.26, 0.56}, {-0.82, 0.49,-0.30},   -9.5,  -20.7 },
        { 14, { -4.3,166.8,-75.9}, { 53.9,-26.1,173.6}, { 21.1,-16.9,164.3}, {  4.2,-15.0,167.4}, { 27.5,-14.5,165.8}, { 44.3,113.7,-81.9}, {  2.5,117.7,-93.2}, { 18.6,160.0,-152.4}, { -9.4,185.6,-152.3}, { 0.39,-0.90, 0.20}, { 0.15,-0.95,-0.29}, { 0.83, 0.20, 0.52}, {-0.90, 0.37,-0.24},  -25.8,  -12.7 },
        { 15, {  0.1,166.2,-61.7}, { 57.4,-24.8,174.7}, { 23.2,-15.6,166.9}, {  5.3,-13.8,168.5}, { 23.3,-14.6,164.8}, { 45.1,113.3,-68.7}, {  3.4,116.6,-78.2}, { 20.2,157.6,-139.9}, {-12.2,194.0,-123.1}, { 0.36,-0.91, 0.19}, { 0.21,-0.86,-0.47}, { 0.87, 0.19, 0.46}, {-0.90, 0.38,-0.20},  -10.2,   -2.9 },
        { 16, {  1.3,164.5,-37.2}, { 54.1,-23.4,177.5}, { 18.1,-15.3,170.8}, { -0.9,-14.0,170.7}, { 11.9,-15.6,165.2}, { 41.9,112.9,-50.9}, {  0.7,117.1,-59.2}, { 20.2,175.6,-112.1}, { -0.9,161.3,-118.8}, { 0.18,-0.98,-0.07}, { 0.13,-0.99, 0.01}, { 0.90, 0.11, 0.43}, {-0.90, 0.42,-0.14},   -6.8,  -13.9 },
        { 17, { -3.2,161.5, -6.4}, { 50.7,-27.4,173.5}, { 13.6,-15.6,166.3}, { -6.2,-12.1,164.6}, {  0.9,-15.7,156.8}, { 39.2,116.9,-24.9}, { -1.6,115.7,-31.4}, { 13.9,179.6,-80.1}, { -7.7,178.9,-83.8}, { 0.17,-0.97,-0.16}, {-0.19,-0.94,-0.29}, { 0.91, 0.19, 0.37}, {-0.95, 0.32,-0.07},  -13.4,   -8.1 },
        { 18, { -0.7,159.2, 34.0}, { 45.0,-28.1,171.4}, { 13.5,-16.4,162.5}, {  3.5,-12.2,159.9}, {  4.8,-16.1,149.8}, { 42.9,110.7, 17.0}, {  1.9,108.8,  3.3}, {  8.4,189.5,-35.5}, {-25.7,199.0,-18.2}, { 0.29,-0.90,-0.32}, { 0.24,-0.69,-0.69}, { 0.90, 0.33, 0.27}, {-0.92, 0.40,-0.00},    1.6,   11.4 },
        { 19, {  3.1,159.1, 53.9}, { 16.5, -1.8,169.8}, { -8.8,  6.1,171.0}, {-12.1,  8.4,169.3}, { 18.3,  7.6,153.0}, { 26.5,108.4, 10.7}, { -8.9,116.9, 19.5}, {  3.7,219.7, 29.9}, {-17.8,225.0, 59.0}, {-0.10,-0.39,-0.91}, {-0.38, 0.01,-0.92}, { 0.99,-0.09,-0.08}, {-0.45, 0.74, 0.50},   47.4,   54.1 },
        { 20, { 13.5,134.4, 86.8}, { -8.5,  2.8,169.7}, {-36.0, 10.6,175.1}, {-44.4, 12.4,176.0}, {-32.1, -4.6,174.7}, { 26.4,108.2, 21.4}, {-14.1,116.9, 45.3}, { 21.8,209.9, 78.6}, { -5.4,204.1, 92.5}, {-0.36,-0.11,-0.93}, {-0.31, 0.04,-0.95}, { 0.92,-0.13,-0.37}, {-0.50, 0.03, 0.86},   41.5,   39.0 },
        { 21, { 26.1, 69.1,114.2}, {-32.8, -1.1,179.1}, {-62.8,  1.7,-176.6}, {-76.1,  1.1,-175.9}, {-65.9,-14.3,-173.1}, { 49.9, 72.3, 37.2}, {-13.9, 72.5, 96.4}, { 37.4,147.7,124.5}, { 14.9,143.6,140.6}, {-0.10, 0.13,-0.99}, {-0.19, 0.33,-0.93}, { 0.87,-0.43,-0.23}, {-0.49,-0.74, 0.46},   13.3,   -6.6 },
        { 22, { 33.8, 16.1,124.2}, {-83.9,  3.6,-164.3}, {-103.2, -4.8,-160.3}, {-116.3,-14.4,-160.1}, {-100.0,-38.4,-156.6}, { 74.3, 53.9, 54.2}, {-14.3, 10.5,123.7}, { 60.9, 38.9,184.3}, { 37.5, 31.2,198.8}, {-0.23, 0.93,-0.27}, {-0.18, 0.97,-0.17}, { 0.34,-0.78,-0.53}, {-0.59,-0.66,-0.46},   30.5,   30.5 },
        { 23, { 35.2, 15.7,130.1}, {-88.8, -4.2,-164.7}, {-104.0,-10.4,-164.3}, {-118.6,-16.8,-166.3}, {-113.8, -9.4,-178.5}, { 80.0, 39.5, 67.1}, { -9.0, 13.9,122.5}, { 75.0, 23.3,199.7}, { 44.8, 25.3,207.6}, {-0.06, 0.99,-0.09}, {-0.03, 0.99,-0.11}, { 0.21,-0.98, 0.01}, {-0.44,-0.75,-0.50},  -14.5,  -14.5 },
        { 24, { 33.2, 12.9,128.8}, {-94.8, -3.0,-156.3}, {-114.2, -9.4,-161.5}, {-129.7,-12.5,-165.3}, {-88.8,-13.8,-168.2}, { 76.5, 42.5, 63.9}, {-12.0, 12.0,123.7}, { 89.1, 32.3,185.7}, { 55.5, 30.4,204.7}, {-0.27, 0.96,-0.10}, {-0.26, 0.96,-0.12}, { 0.07,-0.98,-0.20}, {-0.33,-0.74,-0.58},  -59.5,  -59.5 },
        { 25, { 34.1, 15.3,128.1}, {-84.7, -9.4,-150.1}, {-102.8,-14.7,-168.6}, {-118.8,-13.6,-175.4}, {-82.9,-36.2,-161.9}, { 78.1, 33.3, 88.1}, {-16.1, 22.3,123.4}, { 95.4, 52.0,169.0}, { 63.4, 21.2,204.7}, {-0.21, 0.85,-0.48}, { 0.17, 0.97,-0.14}, { 0.11,-0.99, 0.10}, {-0.35,-0.86,-0.38}, -113.4, -134.1 },
        { 26, { 38.8, 17.7,124.3}, {-75.0,-21.3,-148.9}, {-95.3,-24.2,-174.8}, {-111.5,-19.6,174.8}, {-82.6,-55.6,-167.4}, { 88.1, 25.9, 96.3}, {-13.4, 35.0,112.0}, {101.6, 53.6,152.3}, { 63.4, 36.3,194.5}, {-0.01, 0.63,-0.77}, { 0.23, 0.92,-0.31}, {-0.30,-0.70, 0.64}, {-0.46,-0.86,-0.25},  -68.3, -139.5 },
        { 27, { 44.0, 19.5,120.0}, {-65.3,-38.3,-145.8}, {-94.4,-38.1,-177.2}, {-111.6,-30.0,167.4}, {-81.3,-63.3,-168.2}, { 85.5, 21.4, 98.9}, { -2.0, 45.0,103.9}, {111.0, 25.8,155.1}, { 68.5, 58.9,175.5}, { 0.36, 0.54,-0.76}, { 0.37, 0.68,-0.64}, {-0.60,-0.46, 0.65}, {-0.65,-0.71,-0.26},  -96.6, -145.1 },
        { 28, { 48.4, 19.9,118.9}, {-45.7,-47.6,-133.6}, {-78.7,-47.8,-168.3}, {-99.2,-39.9,170.2}, {-57.4,-63.6,-153.6}, { 82.6,  9.8,106.4}, {  9.3, 45.2,106.1}, {100.1, 18.4,174.6}, { 61.7, 53.9,174.1}, { 0.72, 0.31,-0.62}, { 0.71, 0.52,-0.48}, {-0.67,-0.51, 0.54}, {-0.81,-0.58,-0.10}, -111.1, -161.4 },
        { 29, { 51.0, 19.3,119.7}, {-57.0,-32.5,-136.9}, {-77.2,-29.3,-155.2}, {-95.4,-25.0,-172.2}, {-69.8,-43.6,-153.4}, { 82.0, 19.5,101.6}, { 11.4, 30.5,120.1}, { 92.2, 14.3,178.8}, { 56.6, 33.3,180.6}, { 0.61, 0.70,-0.36}, { 0.64, 0.74,-0.22}, {-0.24,-0.89, 0.40}, {-0.68,-0.74, 0.00}, -124.7, -167.6 },
        { 30, { 49.3, 17.7,121.9}, {-72.2,-13.2,-147.5}, {-86.5, -5.9,-156.7}, {-102.8, -1.6,-167.2}, {-85.2,-20.3,-158.6}, { 76.9, 32.2,105.0}, { 12.2, 12.0,123.7}, { 91.4, 14.3,179.7}, { 51.6, 12.8,187.2}, { 0.29, 0.94,-0.16}, { 0.35, 0.93, 0.07}, { 0.24,-0.96, 0.15}, {-0.36,-0.93,-0.10}, -140.0, -166.0 },
        { 31, { 49.3, 17.7,121.9}, {-70.9,-15.5,-147.2}, {-85.4, -8.1,-157.0}, {-101.6, -3.7,-168.2}, {-84.1,-22.5,-158.9}, { 77.6, 30.8,105.0}, { 12.0, 13.5,123.5}, { 90.7, 14.3,180.6}, { 51.6, 12.8,187.2}, { 0.34, 0.92,-0.18}, { 0.37, 0.93, 0.07}, { 0.20,-0.97, 0.17}, {-0.39,-0.92,-0.08}, -138.5, -166.7 },
        { 32, { 49.3, 17.7,121.9}, {-71.5,-14.4,-147.4}, {-85.9, -7.0,-156.9}, {-102.2, -2.6,-167.7}, {-84.7,-21.4,-158.8}, { 77.3, 31.5,105.0}, { 12.1, 12.7,123.6}, { 90.3, 14.3,181.1}, { 51.6, 12.8,187.2}, { 0.34, 0.92,-0.18}, { 0.36, 0.93, 0.07}, { 0.22,-0.96, 0.16}, {-0.37,-0.92,-0.09}, -139.1, -166.3 },
    };
    // Round 8 Item #6: Re-time Cell Break OMG #4 from 33 kf / 64f (2.13s, ~1.6x too fast) to
    // 53 kf / 104f (3.47s @ 30 Hz) matching normal WWF No Mercy move & WWE '13 OMG! pacing.
    constexpr size_t kOmg4SrcN = sizeof(kOmg4AtkCtrls) / sizeof(kOmg4AtkCtrls[0]);
    IkCtrl omg4_atk_paced[kOmg4SrcN];
    IkCtrl omg4_vic_paced[kOmg4SrcN];
    for (size_t i = 0; i < kOmg4SrcN; ++i) {
        omg4_atk_paced[i] = kOmg4AtkCtrls[i];
        omg4_vic_paced[i] = kOmg4VicCtrls[i];
        const int skf = static_cast<int>(std::lround(static_cast<float>(kOmg4AtkCtrls[i].kf) * (static_cast<float>(kOmg4Kf - 1u) / 32.0f)));
        omg4_atk_paced[i].kf = skf;
        omg4_vic_paced[i].kf = skf;
    }
    build_track(g_omg4_atk_buf, kOmg4Kf, 104u, kOmg4Kf - 1u,
                omg4_atk_paced, kOmg4SrcN,
                eval_ik_pose(kOmg4AtkCtrls[0]), eval_ik_pose(kOmg4AtkCtrls[kOmg4SrcN - 1u]), false);
    build_track(g_omg4_vic_buf, kOmg4Kf, 104u, kOmg4Kf - 1u,
                omg4_vic_paced, kOmg4SrcN,
                eval_ik_pose(kOmg4VicCtrls[0]), eval_ik_pose(kOmg4VicCtrls[kOmg4SrcN - 1u]), false);

    // 8..14. Pure native C++ 19-bone AKI synthesis of all 4 HIAC Roof Drops (01697, 01695, 01673, 01674 2-man)
    //        and Throw Off Cell #6 (60355 2-man Strike/Boot Off), calibrated to exact Roof (+90) -> Ring (-290)
    //        and Roof (+90) -> Outside Floor (-380) heights with anchor lift_y = roof_y - 90!
#include "native_hiac_anim_roof_tables.inl"
    // Authentic WWE '12/'13 01672 Voluntary Roof-Hole Climb-Down & Ring Drop (90 frames / 46 keyframes @ 30 Hz = 3.0s):
    //   * Exact match to WWE '13 gameplay: kneel on solid rim -> hands on beam -> rotate facing rim -> lower legs into hole
    //     -> brief clean two-hand hang -> release & drop straight down feet-first -> knee-bend landing & stand-up!
    //   * In AKI's 19-bone skeleton, l_foot / r_foot are ANKLE joints (~12u above boot soles, matching p_stand);
    //     shift kf >= 37 (touchdown through stand-up) +12u (with +6u smooth lead-in at kf=36) so ankles sit at exact
    //     -278.0 and boot soles plant flush on the -290.0 ring canvas with zero mat-clipping and zero downward glitch!
    constexpr size_t kVolDropN = sizeof(kRoofDropVoluntaryCtrls) / sizeof(kRoofDropVoluntaryCtrls[0]);
    IkCtrl vol_ctrls[kVolDropN];
    for (size_t i = 0; i < kVolDropN; ++i) {
        vol_ctrls[i] = kRoofDropVoluntaryCtrls[i];
        const float dy = (vol_ctrls[i].kf >= 37) ? 12.0f : (vol_ctrls[i].kf == 36 ? 6.0f : 0.0f);
        if (dy > 0.0f) {
            vol_ctrls[i].pelvis.y += dy;
            vol_ctrls[i].l_hand.y += dy;
            vol_ctrls[i].r_hand.y += dy;
            vol_ctrls[i].l_foot.y += dy;
            vol_ctrls[i].r_foot.y += dy;
        }
    }
    // Start from exact stock 0x31C9 standing pose on the roof deck (Y_local=+90, Z=+28.6) with a smooth
    // 3-keyframe lead-in so frame 0 has 0.00u upward clip/pop before smoothly entering the WWE '13 01672 climb-down!
    const AkiPose vol_start_pose = shift_pose(p_stand, { 0.0f, 90.0f, 28.6f });
    const AkiPose vol_end_pose = rotate_pose_y_and_place(
        p_stand, kPi, { 30.3f, -290.0f + p_stand.pos[1].y, -72.6f });
    build_track(g_roof_drop_std_buf, kRoofDropStdKf, 90u, kRoofDropStdKf - 1u,
                vol_ctrls, kVolDropN,
                vol_start_pose, vol_end_pose, false, 6u, -1e9f, 9999u, 9999u, 3u);
    build_track(g_roof_drop_hang_buf, kRoofDropHangKf, 90u, kRoofDropHangKf - 1u,
                vol_ctrls, kVolDropN,
                vol_start_pose, vol_end_pose, false, 6u, -1e9f, 9999u, 9999u, 3u);

    // Seat grounded roof-crash victims directly onto the TRUE ring mat surface (Y_local = -290.0 -> world +90.0)
    // after the brief impact bounce settles, clamp all 19 joints against mat penetration with true AKI mesh radii,
    // and smoothly blend into stock 0x324E prone height (-290 + p_prone.pos[1].y) so crashed wrestlers lie dead flush
    // on the ring canvas with zero floating and zero clipping!
    const float prone_mat_py = has_prone ? (-290.0f + p_prone.pos[1].y) : -278.0f;
    constexpr size_t kSoloN = sizeof(kRoofCrashSoloCtrls) / sizeof(kRoofCrashSoloCtrls[0]);
    const AkiPose roof_solo_end = has_prone
        ? rotate_pose_y_and_place(p_prone, -1396.0f * (kPi / 2048.0f), { -35.1f, prone_mat_py, -54.3f })
        : eval_ik_pose(kRoofCrashSoloCtrls[kSoloN - 1u]);
    build_track(g_roof_crash_solo_buf, kRoofCrashSoloKf, 100u, kRoofCrashSoloKf - 1u,
                kRoofCrashSoloCtrls, kSoloN,
                eval_ik_pose(kRoofCrashSoloCtrls[0]), roof_solo_end, false, has_prone ? 6u : 0u, -290.0f, 0u, 12u);

    build_track(g_roof_crash2_atk_buf, kRoofCrash2Kf, 130u, kRoofCrash2Kf - 1u,
                kRoofCrash2AtkCtrls, sizeof(kRoofCrash2AtkCtrls) / sizeof(kRoofCrash2AtkCtrls[0]),
                eval_ik_pose(kRoofCrash2AtkCtrls[0]), eval_ik_pose(kRoofCrash2AtkCtrls[kRoofCrash2Kf - 1u]), false, 0u, -290.0f, 0u);

    constexpr size_t kVic2N = sizeof(kRoofCrash2VicCtrls) / sizeof(kRoofCrash2VicCtrls[0]);
    const AkiPose roof_vic2_end = has_prone
        ? rotate_pose_y_and_place(p_prone, -1396.0f * (kPi / 2048.0f), { -45.5f, prone_mat_py, -54.3f })
        : eval_ik_pose(kRoofCrash2VicCtrls[kVic2N - 1u]);
    build_track(g_roof_crash2_vic_buf, kRoofCrash2Kf, 130u, kRoofCrash2Kf - 1u,
                kRoofCrash2VicCtrls, kVic2N,
                eval_ik_pose(kRoofCrash2VicCtrls[0]), roof_vic2_end, false, has_prone ? 6u : 0u, -290.0f, 0u, 14u);
    build_track(g_throw_off6_atk_buf, kThrowOff6Kf, 120u, kThrowOff6Kf - 1u,
                kThrowOff6AtkCtrls, sizeof(kThrowOff6AtkCtrls) / sizeof(kThrowOff6AtkCtrls[0]),
                eval_ik_pose(kThrowOff6AtkCtrls[0]), eval_ik_pose(kThrowOff6AtkCtrls[kThrowOff6Kf - 1u]), false);
    // Smoothly settle kThrowOff6Vic's motionless post-landing rest frames (kf 56..60) directly into
    // stock 0x324D supine idle rotated to the exact landed head->feet yaw (df = -1149 ticks = -100.99 deg)
    // and exact landed pelvis (-4.4, -362.0, 191.1) so handoff into enter_hiac_knockdown has 0.00u/0.00deg shift!
    const AkiPose throw6_vic_end = has_supine
        ? rotate_pose_y_and_place(p_supine, -1149.0f * (kPi / 2048.0f), { -4.4f, -362.0f, 191.1f })
        : eval_ik_pose(kThrowOff6VicCtrls[kThrowOff6Kf - 1u]);
    build_track(g_throw_off6_vic_buf, kThrowOff6Kf, 120u, kThrowOff6Kf - 1u,
                kThrowOff6VicCtrls, sizeof(kThrowOff6VicCtrls) / sizeof(kThrowOff6VicCtrls[0]),
                eval_ik_pose(kThrowOff6VicCtrls[0]), throw6_vic_end, false, has_supine ? 5u : 0u);

    g_built = true;
    std::fprintf(stderr, "[hiac] Synthesized 14 native 19-bone AKI HIAC animations (pure C++, 0 external assets)\n");
    return true;
}

}  // namespace

void hiac_anim_set_slot(s32 slot, HiacAnimKind kind) {
    if (slot >= 0 && slot < nm::consts::Slots::kMaxWideSlots) {
        g_slot_kind[slot] = kind;
    }
}

HiacAnimKind hiac_anim_slot_kind(s32 slot) {
    if (slot < 0 || slot >= nm::consts::Slots::kMaxWideSlots) return HiacAnimKind::kNone;
    if (hiac_replay_active()) {
        return static_cast<HiacAnimKind>(hiac_replay_anim_kind_raw(slot));
    }
    return g_slot_kind[slot];
}

bool hiac_anim_matches_carrier(HiacAnimKind kind, u32 file_id) {
    switch (kind) {
    case HiacAnimKind::kMountRoof:        return file_id == kHiacCarrierMountRoof;
    case HiacAnimKind::kDismountRoof:     return file_id == kHiacCarrierDismountRoof;
    case HiacAnimKind::kAttachWall:       return file_id == kHiacCarrierAttachWall;
    case HiacAnimKind::kDetachWall:       return file_id == kHiacCarrierDetachWall;
    case HiacAnimKind::kCrashThroughWall: return file_id == kHiacCarrierCrashThrough;
    case HiacAnimKind::kCellBreakOmg4Atk: return file_id == kHiacCarrierOmg4Atk;
    case HiacAnimKind::kCellBreakOmg4Vic: return file_id == kHiacCarrierOmg4Vic;
    case HiacAnimKind::kRoofDropStand:    return file_id == kHiacCarrierRoofDropStand;
    case HiacAnimKind::kRoofDropHang:     return file_id == kHiacCarrierRoofDropHang;
    case HiacAnimKind::kRoofCrashSolo:    return file_id == kHiacCarrierRoofCrashSolo;
    case HiacAnimKind::kRoofCrash2Atk:    return file_id == kHiacCarrierRoofCrash2Atk;
    case HiacAnimKind::kRoofCrash2Vic:    return file_id == kHiacCarrierRoofCrash2Vic;
    case HiacAnimKind::kThrowOff6Atk:     return file_id == kHiacCarrierThrowOff6Atk;
    case HiacAnimKind::kThrowOff6Vic:     return file_id == kHiacCarrierThrowOff6Vic;
    default:                              return false;
    }
}

u8 hiac_anim_frame_count(HiacAnimKind kind, u32 file_id) {
    if (kind == HiacAnimKind::kMountRoof        && file_id == kHiacCarrierMountRoof)     return 75u;
    if (kind == HiacAnimKind::kDismountRoof     && file_id == kHiacCarrierDismountRoof)  return 67u;
    if (kind == HiacAnimKind::kCrashThroughWall && file_id == kHiacCarrierCrashThrough)  return 45u;
    if (kind == HiacAnimKind::kCellBreakOmg4Atk && file_id == kHiacCarrierOmg4Atk)       return 104u;
    if (kind == HiacAnimKind::kCellBreakOmg4Vic && file_id == kHiacCarrierOmg4Vic)       return 104u;
    if (kind == HiacAnimKind::kRoofDropStand    && file_id == kHiacCarrierRoofDropStand) return 90u;
    if (kind == HiacAnimKind::kRoofDropHang     && file_id == kHiacCarrierRoofDropHang)  return 90u;
    if (kind == HiacAnimKind::kRoofCrashSolo    && file_id == kHiacCarrierRoofCrashSolo) return 100u;
    if (kind == HiacAnimKind::kRoofCrash2Atk    && file_id == kHiacCarrierRoofCrash2Atk) return 130u;
    if (kind == HiacAnimKind::kRoofCrash2Vic    && file_id == kHiacCarrierRoofCrash2Vic) return 130u;
    if (kind == HiacAnimKind::kThrowOff6Atk     && file_id == kHiacCarrierThrowOff6Atk)  return 120u;
    if (kind == HiacAnimKind::kThrowOff6Vic     && file_id == kHiacCarrierThrowOff6Vic)  return 120u;
    return 0u;
}

u32 hiac_anim_ensure_rom(HiacAnimKind kind, u32* out_size) {
    if (!ensure_all_built()) return 0u;
    switch (kind) {
    case HiacAnimKind::kMountRoof:
        if (out_size) *out_size = kMountSize;
        return kMountRom;
    case HiacAnimKind::kDismountRoof:
        if (out_size) *out_size = kDismountSize;
        return kDismountRom;
    case HiacAnimKind::kAttachWall:
        if (out_size) *out_size = kAttachSize;
        return kAttachRom;
    case HiacAnimKind::kDetachWall:
        if (out_size) *out_size = kDetachSize;
        return kDetachRom;
    case HiacAnimKind::kCrashThroughWall:
        if (out_size) *out_size = kCrashSize;
        return kCrashRom;
    case HiacAnimKind::kCellBreakOmg4Atk:
        if (out_size) *out_size = kOmg4Size;
        return kOmg4AtkRom;
    case HiacAnimKind::kCellBreakOmg4Vic:
        if (out_size) *out_size = kOmg4Size;
        return kOmg4VicRom;
    case HiacAnimKind::kRoofDropStand:
        if (out_size) *out_size = kRoofDropStdSize;
        return kRoofDropStdRom;
    case HiacAnimKind::kRoofDropHang:
        if (out_size) *out_size = kRoofDropHangSize;
        return kRoofDropHangRom;
    case HiacAnimKind::kRoofCrashSolo:
        if (out_size) *out_size = kRoofCrashSoloSize;
        return kRoofCrashSoloRom;
    case HiacAnimKind::kRoofCrash2Atk:
        if (out_size) *out_size = kRoofCrash2Size;
        return kRoofCrash2AtkRom;
    case HiacAnimKind::kRoofCrash2Vic:
        if (out_size) *out_size = kRoofCrash2Size;
        return kRoofCrash2VicRom;
    case HiacAnimKind::kThrowOff6Atk:
        if (out_size) *out_size = kThrowOff6Size;
        return kThrowOff6AtkRom;
    case HiacAnimKind::kThrowOff6Vic:
        if (out_size) *out_size = kThrowOff6Size;
        return kThrowOff6VicRom;
    default:
        return 0u;
    }
}

bool hiac_anim_read_chunk(u32 rom, u32 dst_buf, u32 len) {
    if (!g_built) return false;
    auto copy_from = [&](u32 base_rom, const u8* src, u32 size) -> bool {
        if (rom < base_rom || rom >= base_rom + size) return false;
        const u32 off = rom - base_rom;
        const u32 avail = size - off;
        const u32 n = (len < avail) ? len : avail;
        for (u32 i = 0; i < n; ++i) nm::ref<u8>(dst_buf + i) = src[off + i];
        return true;
    };
    if (copy_from(kMountRom,         g_mount_buf,           kMountSize))        return true;
    if (copy_from(kDismountRom,      g_dismount_buf,        kDismountSize))     return true;
    if (copy_from(kAttachRom,        g_attach_buf,          kAttachSize))       return true;
    if (copy_from(kDetachRom,        g_detach_buf,          kDetachSize))       return true;
    if (copy_from(kCrashRom,         g_crash_buf,           kCrashSize))        return true;
    if (copy_from(kOmg4AtkRom,       g_omg4_atk_buf,        kOmg4Size))         return true;
    if (copy_from(kOmg4VicRom,       g_omg4_vic_buf,        kOmg4Size))         return true;
    if (copy_from(kRoofDropStdRom,   g_roof_drop_std_buf,   kRoofDropStdSize))  return true;
    if (copy_from(kRoofDropHangRom,  g_roof_drop_hang_buf,  kRoofDropHangSize)) return true;
    if (copy_from(kRoofCrashSoloRom, g_roof_crash_solo_buf, kRoofCrashSoloSize)) return true;
    if (copy_from(kRoofCrash2AtkRom, g_roof_crash2_atk_buf, kRoofCrash2Size))    return true;
    if (copy_from(kRoofCrash2VicRom, g_roof_crash2_vic_buf, kRoofCrash2Size))    return true;
    if (copy_from(kThrowOff6AtkRom,  g_throw_off6_atk_buf,  kThrowOff6Size))    return true;
    if (copy_from(kThrowOff6VicRom,  g_throw_off6_vic_buf,  kThrowOff6Size))    return true;
    return false;
}

}  // namespace native
