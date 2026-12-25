// native_targeting.cpp -- native 3D target indicator, Hold-Focus circular aim pad,
// and head-tracking look point integration.
#include "native_targeting.h"
#include "native_hiac.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <mutex>

#include "../arcade_view_shared.h"
#include "lift_mem.h"
#include "native_logic_rumble.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"

namespace rs {
f32 ground_here(f32 x, f32 z);
}

namespace native {

namespace {

constexpr int kMaxSlots = nm::consts::Slots::kMaxWideSlots;
static_assert(kMaxSlots <= kTargetingMaxSlots, "TargetingRenderState::slot_tint must cover kMaxWideSlots");
constexpr u16 kBtnDU    = 0x0800u;
constexpr u16 kBtnDD    = 0x0400u;
constexpr u16 kBtnDL    = 0x0200u;
constexpr u16 kBtnDR    = 0x0100u;
constexpr u16 kBtnDpad  = kBtnDU | kBtnDD | kBtnDL | kBtnDR;
constexpr u16 kBtnCR    = 0x0001u;

constexpr u32 kArrowDurationVI = 180u;  // 3.0s at 60Hz VI
constexpr u32 kArrowFadeVI     = 36u;   // 0.6s fade-out tail
constexpr u32 kArrowPopVI      = 24u;   // 0.4s drop-in bob & switch highlight
constexpr u32 kHoldThresholdVI = 10u;   // ~0.16s hold on C-Right enters Aim Pad mode
constexpr u32 kQuickMoveVI     = 4u;    // moving stick while holding C-Right enters faster

constexpr float kRingMatHeight  = 90.0f;
constexpr float kRingApronBound = 270.0f;
constexpr float kAimSpeed       = 7.2f;   // Round 9 Item 18: reduced from hypersensitive 12.0f + camera-scaled & smoothed
constexpr float kHoverRadiusXZ  = 62.0f;  // acquire radius
constexpr float kHoverKeepXZ    = 78.0f;  // gentle hysteresis keep radius (breaks immediately on firm push away)
constexpr float kHoverReleaseXZ = 84.0f;  // forgiving near-cursor commit radius on release
constexpr float kHoverMaxDeltaY = 105.0f;

constexpr float kPlayerColors[4][3] = {
    { 1.00f, 0.25f, 0.22f },  // P1: Red
    { 0.22f, 0.65f, 1.00f },  // P2: Blue
    { 1.00f, 0.84f, 0.22f },  // P3: Yellow/Gold
    { 0.25f, 0.88f, 0.42f },  // P4: Green
};

enum AimPhase : u8 {
    AIM_IDLE = 0,
    AIM_HOLDING,
    AIM_ACTIVE
};

struct PortTrack {
    s32 slot = -1;
    s32 last_target = -1;
    u32 switch_vi = 0u;
    // Hold-to-Aim state
    AimPhase aim_phase = AIM_IDLE;
    u8 prev_cr = 0u;
    u8 tap_pulse = 0u;
    u32 press_vi = 0u;
    s32 orig_target = -1;
    s32 hover_slot = -1;
    s32 last_hover_slot = -1;
    float pad_gx = 0.0f;
    float pad_gy = 0.0f;
    float pad_gz = 0.0f;
    float vel_gx = 0.0f;
    float vel_gz = 0.0f;
    float pad_moved_dist = 0.0f;
    u32 dpad_hold_frames = 0u;
    float lock_pulse = 0.0f;
    float aim_alpha = 0.0f;
    // Raw input captured in pad hook for per-frame pad motion (zero drift across poll rates)
    float move_sx = 0.0f;  // -1..+1 screen right
    float move_sy = 0.0f;  // -1..+1 screen up
    bool  move_is_dpad = false;
    // Head-anchored overhead triangle tracking (Round 9 Item 17: consistent clearance above actual head bone)
    s32 tri_slot = -1;
    float tri_wx = 0.0f;
    float tri_wy = 0.0f;
    float tri_wz = 0.0f;
};

std::mutex g_cfg_mtx;
TargetingSettings g_cfg{};

std::mutex g_render_mtx;
TargetingRenderState g_render_state{};

PortTrack g_ports[4]{};
float g_slot_tint_r[kMaxSlots]{};
float g_slot_tint_g[kMaxSlots]{};
float g_slot_tint_b[kMaxSlots]{};
float g_slot_tint_str[kMaxSlots]{};

inline nm::view::WrestlerView wr(int s) {
    return nm::view::WrestlerView(nm::addr::wrestler_records)[s];
}

inline u32 vi_now() {
    return static_cast<u32>(static_cast<s32>(nm::vi_count()));
}

inline int active_slot_cap() {
    const int n = static_cast<int>(static_cast<u8>(nm::hud_player_count()));
    if (n < 1 || n > kMaxSlots) return nm::consts::Slots::kStockSlotCount;
    // Always scan at least slots 0..3 so Singles/Tag run-ins in slots 2-3 are targetable immediately!
    return std::max(n, nm::consts::Slots::kStockSlotCount);
}

inline bool is_qa_enabled() {
    static const bool s_qa = (std::getenv("WCW_QA_STATE") != nullptr);
    return s_qa;
}

inline TargetingSettings effective_settings() {
    TargetingSettings s;
    {
        std::lock_guard<std::mutex> lk(g_cfg_mtx);
        s = g_cfg;
    }
    if (is_qa_enabled()) {
        if (const char* e = std::getenv("WCW_QA_TARGET_TRIANGLE"); e && e[0])
            s.triangle_mode = std::clamp(std::atoi(e), 0, 2);
        if (const char* e = std::getenv("WCW_QA_TARGET_SOLID"); e && e[0])
            s.triangle_solid = (std::atoi(e) != 0) ? 1 : 0;
        if (const char* e = std::getenv("WCW_QA_TARGET_SCOPE"); e && e[0])
            s.triangle_scope = std::clamp(std::atoi(e), 0, 3);
        if (const char* e = std::getenv("WCW_QA_TARGET_STYLE"); e && e[0])
            s.mp_style = std::clamp(std::atoi(e), 0, 3);
        if (const char* e = std::getenv("WCW_QA_TARGET_AIM_PAD"); e && e[0])
            s.aim_pad_on = (std::atoi(e) != 0) ? 1 : 0;
        if (const char* e = std::getenv("WCW_QA_TARGET_AIM_SCOPE"); e && e[0])
            s.aim_pad_scope = std::clamp(std::atoi(e), 0, 3);
    }
    return s;
}

inline int scope_min_wrestlers(int32_t scope) {
    switch (scope) {
    case 0: return 2;   // ALWAYS (1v1+)
    case 1: return 3;   // 3+
    case 2: return 6;   // 6+
    case 3: return 10;  // 10+
    default: return 3;
    }
}

inline bool slot_in_play_or_revenge(int s) {
    if (s < 0 || s >= active_slot_cap()) return false;
    const auto w = wr(s);
    if (static_cast<u16>(w.superstar()) == nm::consts::Slots::kEmptySuperstar) return false;
    // Allow focusing run-ins as soon as their model appears on the ramp (phase >= 13 in state 0xA3),
    // matching stock C-Right targeting while still hiding unspawned queued Rumble entrants!
    if (static_cast<s32>(w.state()) == static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn) &&
        static_cast<u8>(w.phase()) < 13u) return false;
    if ((static_cast<u8>(w.run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kReplacementQueued) != 0u) return false;
    if ((static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) != 0u) {
        return native::logic_rr_revenge_fighting(s) != 0;
    }
    return true;
}

inline bool valid_target(int me, int other) {
    if (other < 0 || other >= active_slot_cap() || other == me) return false;
    if (!slot_in_play_or_revenge(other)) return false;
    return true;
}

inline bool slot_lying(int s) {
    return (static_cast<u8>(wr(s).flags_8a_hi8()) & 0x40u) != 0u ||
           (static_cast<u16>(wr(s).flags_80()) & 8u) != 0u;
}

inline int human_slot_for_port(int port) {
    const int cap = active_slot_cap();
    const P<s32> ctls = nm::ptr<s32>(nm::addr::match_slot_controllers);
    for (int s = 0; s < cap; s++) {
        if (static_cast<s32>(ctls[s]) == port + 1 && slot_in_play_or_revenge(s)) {
            const u16 mf = static_cast<u16>(wr(s).match_flags());
            if ((mf & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) == 0u) {
                return s;
            }
        }
    }
    return -1;
}

inline bool match_is_live_playable() {
    if (static_cast<s32>(nm::front_end_mode()) != -2) return false;
    if (static_cast<u16>(nm::match_frames()) == 0xFFFFu) return false;
    if (static_cast<s16>(nm::match_paused()) != 0) return false;
    if (static_cast<s16>(nm::result_up()) != 0 || static_cast<s8>(nm::match_done()) != 0) return false;
    return true;
}

inline int count_active_match_wrestlers() {
    int count = 0;
    const int cap = active_slot_cap();
    for (int s = 0; s < cap; s++) {
        if (slot_in_play_or_revenge(s)) count++;
    }
    return count;
}

// Reads live world-space head bone (bone 5) and highest body bone Y from slot_bone_bounds
// (arcade_bones.cpp writes world game-space (gx, gy, gz) at +0x54..+0x5C per bone).
inline bool read_slot_head_and_top(int slot, float& out_gx, float& out_head_y, float& out_gz, float& out_top_y) {
    if (slot < 0 || slot >= kMaxSlots) return false;
    const u32 slot_base = nm::addr::slot_bone_bounds + static_cast<u32>(slot) * 0xB24u;
    const u32 b5 = slot_base + 5u * 0x7Cu;
    const float hx = *P<f32>(b5 + 0x54u);
    const float hy = *P<f32>(b5 + 0x58u);
    const float hz = *P<f32>(b5 + 0x5Cu);
    if (!std::isfinite(hx) || !std::isfinite(hy) || !std::isfinite(hz)) return false;
    if (std::fabs(hx) > 4000.0f || std::fabs(hy) > 4000.0f || std::fabs(hz) > 4000.0f) return false;
    if (hx == 0.0f && hy == 0.0f && hz == 0.0f) return false;
    float top_y = hy;
    for (u32 b = 1u; b <= 19u; ++b) {
        const float by = *P<f32>(slot_base + b * 0x7Cu + 0x58u);
        if (std::isfinite(by) && std::fabs(by) < 4000.0f && by > top_y) {
            top_y = by;
        }
    }
    out_gx = hx;
    out_head_y = hy;
    out_gz = hz;
    out_top_y = top_y;
    return true;
}

// Exact 3D surface height at game coordinates (gx, gz): ring canvas/apron (90.0), HIAC roof, or ringside floor/ramp.
inline float surface_height_at(float gx, float gz, float fallback_y, float hiac_roof_hint = 0.0f) {
    if (hiac_roof_hint > 200.0f) {
        return hiac_roof_hint;
    }
    if (static_cast<s32>(nm::match_area()) >= 10) {
        return fallback_y;
    }
    if (std::fabs(gx) <= kRingApronBound && std::fabs(gz) <= kRingApronBound) {
        return kRingMatHeight;
    }
    const float g = ::rs::ground_here(gx, gz);
    return (g > 0.0f && g < 350.0f) ? g : 0.0f;
}

// Projects game coordinates (gx, gy, gz) through nm::addr::camera_matrix into 4:3 NDC.
inline bool project_ndc(const float m[16], float gx, float gy, float gz, float* nx, float* ny, float* cw_out) {
    const float rx = -gx;
    const float cx = rx * m[0] + gy * m[4] + gz * m[8] + m[12];
    const float cy = rx * m[1] + gy * m[5] + gz * m[9] + m[13];
    const float cw = rx * m[3] + gy * m[7] + gz * m[11] + m[15];
    if (cw_out) *cw_out = cw;
    if (cw < 1.0f) return false;
    *nx = cx / cw;
    *ny = cy / cw;
    return true;
}

// Computes unit XZ vectors in game coordinates that move strictly screen-right and screen-up
// at (gx, gy, gz) using the exact 2x2 screen-space Jacobian of camera_matrix.
inline void camera_screen_xz_axes(const float m[16], float gx, float gy, float gz,
                                  float* r_gx, float* r_gz, float* u_gx, float* u_gz) {
    const float rx = -gx;
    const float cx = rx * m[0] + gy * m[4] + gz * m[8] + m[12];
    const float cy = rx * m[1] + gy * m[5] + gz * m[9] + m[13];
    const float cw = rx * m[3] + gy * m[7] + gz * m[11] + m[15];
    if (cw > 1.0f) {
        const float inv_w2 = 1.0f / (cw * cw);
        const float j00 = (-m[0] * cw - cx * (-m[3])) * inv_w2;
        const float j01 = ( m[8] * cw - cx *   m[11]) * inv_w2;
        const float j10 = (-m[1] * cw - cy * (-m[3])) * inv_w2;
        const float j11 = ( m[9] * cw - cy *   m[11]) * inv_w2;
        const float det = j00 * j11 - j01 * j10;
        if (std::fabs(det) > 1e-10f) {
            float rx_v =  j11 / det;
            float rz_v = -j10 / det;
            float ux_v = -j01 / det;
            float uz_v =  j00 / det;
            const float rl = std::sqrt(rx_v * rx_v + rz_v * rz_v);
            const float ul = std::sqrt(ux_v * ux_v + uz_v * uz_v);
            if (rl > 1e-6f && ul > 1e-6f) {
                *r_gx = rx_v / rl; *r_gz = rz_v / rl;
                *u_gx = ux_v / ul; *u_gz = uz_v / ul;
                return;
            }
        }
    }
    // Safe classic-camera fallback (+gx is screen-right, +gz is screen-up toward stage)
    *r_gx = 1.0f; *r_gz = 0.0f;
    *u_gx = 0.0f; *u_gz = 1.0f;
}

inline void slot_body_world_pos(int s, float& wx, float& wy, float& wz) {
    const auto w = wr(s);
    const float bx = static_cast<f32>(w.body_x());
    const float bz = static_cast<f32>(w.body_z());
    const float rx = static_cast<f32>(w.x());
    const float rz = static_cast<f32>(w.z());
    const bool valid_b = std::isfinite(bx) && std::isfinite(bz) &&
                         std::fabs(bx - rx) < 160.0f && std::fabs(bz - rz) < 160.0f &&
                         !(bx == 0.0f && bz == 0.0f && (rx != 0.0f || rz != 0.0f));
    wx = valid_b ? bx : rx;
    wz = valid_b ? bz : rz;
    wy = static_cast<f32>(w.y()) + native::hiac_pose_lift(w.addr());
}

inline int find_hovered_wrestler(int me, float gx, float gy, float gz, int prev_hover, float radius_override = 0.0f) {
    const int cap = active_slot_cap();
    int best = -1;
    const float acq_r = (radius_override > 0.0f) ? radius_override : kHoverRadiusXZ;
    float best_score = acq_r * acq_r;
    for (int s = 0; s < cap; s++) {
        if (!valid_target(me, s)) continue;
        float wx = 0.0f, wy = 0.0f, wz = 0.0f;
        slot_body_world_pos(s, wx, wy, wz);
        if (std::fabs(wy - gy) > kHoverMaxDeltaY) continue;
        const float dx = wx - gx;
        const float dz = wz - gz;
        const float d2 = dx * dx + dz * dz;
        const float limit = (radius_override <= 0.0f && s == prev_hover) ? kHoverKeepXZ : acq_r;
        if (d2 <= limit * limit) {
            // Slight preference for current hover to avoid flicker between crowded neighbors, without locking hard.
            const float sc = (s == prev_hover) ? (d2 * 0.85f) : d2;
            if (best < 0 || sc < best_score) {
                best_score = sc;
                best = s;
            }
        }
    }
    return best;
}

inline void reset_aim_pad(PortTrack& p, bool revert_target) {
    if (revert_target && p.slot >= 0 && p.orig_target >= 0 && valid_target(p.slot, p.orig_target)) {
        wr(p.slot).target_slot() = p.orig_target;
    }
    p.aim_phase = AIM_IDLE;
    p.hover_slot = -1;
    p.last_hover_slot = -1;
    p.vel_gx = 0.0f;
    p.vel_gz = 0.0f;
    p.pad_moved_dist = 0.0f;
    p.dpad_hold_frames = 0u;
    p.lock_pulse = 0.0f;
    p.aim_alpha = 0.0f;
    p.move_sx = 0.0f;
    p.move_sy = 0.0f;
    p.move_is_dpad = false;
}

inline void enter_aim_active(PortTrack& p, int me) {
    p.aim_phase = AIM_ACTIVE;
    const s32 cur_t = static_cast<s32>(wr(me).target_slot());
    p.orig_target = valid_target(me, cur_t) ? cur_t : -1;
    const int seed_slot = (p.orig_target >= 0) ? p.orig_target : me;
    float swx = 0.0f, swy = 0.0f, swz = 0.0f;
    slot_body_world_pos(seed_slot, swx, swy, swz);
    const float roof_hint = (native::hiac_pose_lift(wr(seed_slot).addr()) > 200.0f)
                                ? (static_cast<f32>(wr(seed_slot).y()) + native::hiac_pose_lift(wr(seed_slot).addr()))
                                : 0.0f;
    p.pad_gx = swx;
    p.pad_gz = swz;
    p.pad_gy = surface_height_at(p.pad_gx, p.pad_gz, swy, roof_hint);
    p.vel_gx = 0.0f;
    p.vel_gz = 0.0f;
    p.pad_moved_dist = 0.0f;
    p.dpad_hold_frames = 0u;
    p.hover_slot = find_hovered_wrestler(me, p.pad_gx, p.pad_gy, p.pad_gz, -1);
    p.last_hover_slot = p.hover_slot;
    p.lock_pulse = (p.hover_slot >= 0) ? 1.0f : 0.0f;
    p.aim_alpha = 1.0f;
    if (is_qa_enabled()) {
        float cam_m[16]{};
        const P<f32> cam = nm::ptr<f32>(nm::addr::camera_matrix);
        for (int i = 0; i < 16; i++) cam_m[i] = cam[i];
        float rgx = 0, rgz = 0, ugx = 0, ugz = 0;
        camera_screen_xz_axes(cam_m, p.pad_gx, p.pad_gy, p.pad_gz, &rgx, &rgz, &ugx, &ugz);
        float nx = 0, ny = 0, cw = 0;
        const bool vis = project_ndc(cam_m, p.pad_gx, p.pad_gy, p.pad_gz, &nx, &ny, &cw);
        std::fprintf(stderr, "[targeting] aim_start slot=%d orig=%d pos=(%.1f,%.1f,%.1f) hover=%d vis=%d ndc=(%.2f,%.2f,w=%.1f) right=(%.2f,%.2f) up=(%.2f,%.2f)\n",
                     me, p.orig_target, p.pad_gx, p.pad_gy, p.pad_gz, p.hover_slot,
                     vis ? 1 : 0, nx, ny, cw, rgx, rgz, ugx, ugz);
    }
}

}  // namespace

void targeting_player_rgb(int32_t port, float* r, float* g, float* b) {
    const int idx = std::clamp<int>(port, 0, 3);
    if (r) *r = kPlayerColors[idx][0];
    if (g) *g = kPlayerColors[idx][1];
    if (b) *b = kPlayerColors[idx][2];
}

void targeting_set_settings(const TargetingSettings& s) {
    std::lock_guard<std::mutex> lk(g_cfg_mtx);
    g_cfg = s;
}

void targeting_pad_hook(uint16_t ob[4], uint8_t ox[4], uint8_t oy[4], bool match_live, bool arc_controls) {
    native::hiac_pad_hook(ob, ox, oy);
    const TargetingSettings cfg = effective_settings();
    const bool playable = match_live && match_is_live_playable();
    const int active_n = playable ? count_active_match_wrestlers() : 0;
    const bool aim_allowed = playable && !arc_controls && cfg.aim_pad_on != 0 &&
                             active_n >= scope_min_wrestlers(cfg.aim_pad_scope);
    const u32 now = vi_now();

    for (int port = 0; port < 4; port++) {
        PortTrack& p = g_ports[port];
        const int me = playable ? human_slot_for_port(port) : -1;
        const bool cr_down = (ob[port] & kBtnCR) != 0u;
        const bool cr_edge = cr_down && (p.prev_cr == 0u);
        p.prev_cr = cr_down ? 1u : 0u;

        // Play out any short C-Right tap pulse emitted on quick release.
        if (p.tap_pulse > 0u) {
            if (playable && me >= 0) ob[port] |= kBtnCR;
            p.tap_pulse--;
        }

        if (!aim_allowed || me < 0) {
            if (p.aim_phase != AIM_IDLE) reset_aim_pad(p, false);
            continue;
        }

        const auto w = wr(me);
        const bool can_aim = static_cast<s32>(w.state()) <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning);
        if (!can_aim) {
            if (p.aim_phase != AIM_IDLE) {
                reset_aim_pad(p, p.aim_phase == AIM_ACTIVE);
            }
            continue;
        }

        // Compute normalized camera-space input from D-pad and analog stick (with smooth deadzone & response curve).
        float ix = 0.0f, iy = 0.0f;
        bool is_dpad = false;
        if (ob[port] & kBtnDR) { ix += 1.0f; is_dpad = true; }
        if (ob[port] & kBtnDL) { ix -= 1.0f; is_dpad = true; }
        if (ob[port] & kBtnDU) { iy += 1.0f; is_dpad = true; }
        if (ob[port] & kBtnDD) { iy -= 1.0f; is_dpad = true; }
        if (!is_dpad) {
            const float ax = static_cast<float>(static_cast<s8>(ox[port]));
            const float ay = static_cast<float>(static_cast<s8>(oy[port]));
            const float raw_mag = std::hypot(ax, ay);
            if (raw_mag > 16.0f) {
                const float norm = std::clamp((raw_mag - 16.0f) / 60.0f, 0.0f, 1.0f);
                const float curved = std::pow(norm, 1.65f);
                ix = (ax / raw_mag) * curved;
                iy = (ay / raw_mag) * curved;
            }
        }
        const float ilen = std::hypot(ix, iy);
        if (ilen > 1.0f) { ix /= ilen; iy /= ilen; }
        const bool has_dir = (ilen > 0.12f);

        if (p.aim_phase == AIM_IDLE) {
            if (cr_edge) {
                p.slot = me;
                p.aim_phase = AIM_HOLDING;
                p.press_vi = now;
                p.orig_target = static_cast<s32>(w.target_slot());
                ob[port] &= static_cast<u16>(~kBtnCR);
            }
        } else if (p.aim_phase == AIM_HOLDING) {
            if (!cr_down) {
                // Quick tap: fire normal C-Right target switch cleanly.
                p.aim_phase = AIM_IDLE;
                p.tap_pulse = 2u;
                ob[port] |= kBtnCR;
            } else {
                ob[port] &= static_cast<u16>(~kBtnCR);
                const u32 held_vi = now - p.press_vi;
                if (held_vi >= kHoldThresholdVI || (has_dir && held_vi >= kQuickMoveVI)) {
                    enter_aim_active(p, me);
                    p.move_sx = ix;
                    p.move_sy = iy;
                    p.move_is_dpad = is_dpad;
                    ob[port] &= static_cast<u16>(~kBtnDpad);
                    ox[port] = 0u;
                    oy[port] = 0u;
                }
            }
        } else if (p.aim_phase == AIM_ACTIVE) {
            if (!cr_down) {
                // Released: commit hovered wrestler; if empty and player moved cursor, check near-cursor fallback.
                int chosen = (p.hover_slot >= 0 && valid_target(me, p.hover_slot)) ? p.hover_slot : -1;
                if (chosen < 0 && p.pad_moved_dist > 28.0f) {
                    chosen = find_hovered_wrestler(me, p.pad_gx, p.pad_gy, p.pad_gz, -1, kHoverReleaseXZ);
                }
                if (chosen < 0 && p.orig_target >= 0 && valid_target(me, p.orig_target)) {
                    chosen = p.orig_target;
                }
                if (chosen >= 0) {
                    wr(me).target_slot() = chosen;
                    p.last_target = chosen;
                    p.switch_vi = (now - 1u) | 1u;
                }
                if (is_qa_enabled()) {
                    std::fprintf(stderr, "[targeting] aim_release slot=%d hover=%d orig=%d -> committed=%d\n",
                                 me, p.hover_slot, p.orig_target, chosen);
                }
                reset_aim_pad(p, false);
            } else {
                // Consume focus button & directional input so the wrestler stays planted while aiming.
                p.move_sx = ix;
                p.move_sy = iy;
                p.move_is_dpad = is_dpad;
                ob[port] &= static_cast<u16>(~(kBtnCR | kBtnDpad));
                ox[port] = 0u;
                oy[port] = 0u;
            }
        }
    }
}

void targeting_frame() {
    const TargetingSettings cfg = effective_settings();
    const bool playable = match_is_live_playable();
    const u32 now = vi_now();
    const int active_n = playable ? count_active_match_wrestlers() : 0;

    TargetingRenderState out{};
    out.match_active = playable;
    out.time_sec = static_cast<float>(now) / 60.0f;

    if (!playable) {
        for (int port = 0; port < 4; port++) {
            g_ports[port].slot = -1;
            g_ports[port].last_target = -1;
            g_ports[port].switch_vi = 0u;
            reset_aim_pad(g_ports[port], false);
        }
        for (int s = 0; s < kMaxSlots; s++) g_slot_tint_str[s] = 0.0f;
        std::lock_guard<std::mutex> lk(g_render_mtx);
        g_render_state = out;
        return;
    }

    // Read live camera matrix once for pad steering and frustum clamping.
    float cam_m[16]{};
    const P<f32> cam = nm::ptr<f32>(nm::addr::camera_matrix);
    for (int i = 0; i < 16; i++) cam_m[i] = cam[i];

    const int sh_idx = std::clamp(arcade_view::pic_shape.load(std::memory_order_relaxed), 0, 5);
    const float shape = arcade_view::SHAPES[sh_idx];
    const float max_ndc_x = std::max(1.0f, shape / (4.0f / 3.0f)) * 0.90f;
    const float max_ndc_y = 0.86f;

    // Count active humans and update each port's target tracker + Aim Pad motion.
    int humans = 0;
    for (int port = 0; port < 4; port++) {
        PortTrack& p = g_ports[port];
        const int me = human_slot_for_port(port);
        if (me >= 0) humans++;
        if (me != p.slot) {
            p.slot = me;
            p.last_target = (me >= 0) ? static_cast<s32>(wr(me).target_slot()) : -1;
            p.switch_vi = (me >= 0 && cfg.triangle_mode == 1) ? ((now - 1u) | 1u) : 0u;
            reset_aim_pad(p, false);
        }
        if (me < 0) continue;

        const s32 cur_t = static_cast<s32>(wr(me).target_slot());
        if (cur_t != p.last_target) {
            p.last_target = cur_t;
            if (valid_target(me, cur_t)) {
                p.switch_vi = (now - 1u) | 1u;
            }
        }

        // Advance active Aim Pad position, smoothed velocity, gentle magnetic snap, and hovered wrestler.
        if (p.aim_phase == AIM_ACTIVE) {
            if (static_cast<s32>(wr(me).state()) > static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) {
                reset_aim_pad(p, true);
            } else {
                float r_gx = 1.0f, r_gz = 0.0f, u_gx = 0.0f, u_gz = 1.0f;
                camera_screen_xz_axes(cam_m, p.pad_gx, p.pad_gy, p.pad_gz, &r_gx, &r_gz, &u_gx, &u_gz);
                float cur_nx = 0.0f, cur_ny = 0.0f, cur_cw = 780.0f;
                const bool cur_vis = project_ndc(cam_m, p.pad_gx, p.pad_gy, p.pad_gz, &cur_nx, &cur_ny, &cur_cw);

                const float in_mag = std::hypot(p.move_sx, p.move_sy);
                if (p.move_is_dpad && in_mag > 0.05f) {
                    p.dpad_hold_frames = std::min<u32>(10u, p.dpad_hold_frames + 1u);
                } else {
                    p.dpad_hold_frames = 0u;
                }
                // Gentle D-pad ramp-in (42% -> 100% over 8 frames) so short taps nudge cleanly without overshoot.
                const float dpad_scale = p.move_is_dpad ? (0.42f + 0.58f * (float(p.dpad_hold_frames) / 10.0f)) : 1.0f;
                // Camera-distance scaled world speed so screen-space cursor feel is consistent near and far.
                const float dist_scale = std::clamp(cur_cw / 780.0f, 0.72f, 1.38f);
                const float eff_speed = kAimSpeed * dist_scale * dpad_scale;

                // Determine if player is firmly pushing AWAY from currently hovered wrestler (easy release, never sticky!).
                float want_vx = (r_gx * p.move_sx + u_gx * p.move_sy) * eff_speed;
                float want_vz = (r_gz * p.move_sx + u_gz * p.move_sy) * eff_speed;
                bool escaping_hover = false;
                if (p.hover_slot >= 0 && valid_target(me, p.hover_slot)) {
                    float hwx = 0.0f, hwy = 0.0f, hwz = 0.0f;
                    slot_body_world_pos(p.hover_slot, hwx, hwy, hwz);
                    const float to_x = hwx - p.pad_gx;
                    const float to_z = hwz - p.pad_gz;
                    const float to_len = std::hypot(to_x, to_z);
                    const float wv_len = std::hypot(want_vx, want_vz);
                    if (in_mag > 0.45f && to_len > 6.0f && wv_len > 0.1f) {
                        const float dot = (want_vx * to_x + want_vz * to_z) / (wv_len * to_len);
                        if (dot < -0.20f) escaping_hover = true;
                    }
                    if (!escaping_hover) {
                        // Gentle slowdown near target + soft magnetic center pull only when stick is neutral/light.
                        want_vx *= 0.62f;
                        want_vz *= 0.62f;
                        if (in_mag < 0.30f && to_len > 1.5f) {
                            want_vx += to_x * 0.22f;
                            want_vz += to_z * 0.22f;
                        }
                    }
                }

                // Smooth acceleration and crisp deceleration (eliminates jerky raw step motion).
                const float vel_alpha = (in_mag > 0.05f) ? 0.32f : 0.44f;
                p.vel_gx += (want_vx - p.vel_gx) * vel_alpha;
                p.vel_gz += (want_vz - p.vel_gz) * vel_alpha;
                if (in_mag <= 0.05f && std::hypot(p.vel_gx, p.vel_gz) < 0.15f) {
                    p.vel_gx = 0.0f;
                    p.vel_gz = 0.0f;
                }

                const bool is_backstage = (static_cast<s32>(nm::match_area()) >= 10);
                const float me_lift = native::hiac_pose_lift(wr(me).addr());
                const float roof_hint = (me_lift > 200.0f) ? (static_cast<f32>(wr(me).y()) + me_lift) : 0.0f;
                auto clamp_playable = [&](float& x, float& z) {
                    if (is_backstage) return;
                    const bool in_aisle = (z > 500.0f && std::fabs(x) <= 210.0f);
                    if (in_aisle) {
                        x = std::clamp(x, -210.0f, 210.0f);
                        z = std::clamp(z, -520.0f, 1120.0f);
                    } else {
                        const float lim_x = native::hiac_is_active() ? 640.0f : 510.0f;
                        const float lim_z = native::hiac_is_active() ? 700.0f : 520.0f;
                        x = std::clamp(x, -lim_x, lim_x);
                        z = std::clamp(z, -lim_z, lim_z);
                    }
                };

                const float prev_gx = p.pad_gx, prev_gz = p.pad_gz;
                float cand_x = p.pad_gx + p.vel_gx;
                float cand_z = p.pad_gz + p.vel_gz;
                clamp_playable(cand_x, cand_z);
                const float cand_y = surface_height_at(cand_x, cand_z, static_cast<f32>(wr(me).y()), roof_hint);

                float new_nx = 0.0f, new_ny = 0.0f, new_cw = 1.0f;
                const bool new_vis = project_ndc(cam_m, cand_x, cand_y, cand_z, &new_nx, &new_ny, &new_cw);

                const bool ok_new = new_vis && new_cw >= 40.0f &&
                                    std::fabs(new_nx) <= max_ndc_x && std::fabs(new_ny) <= max_ndc_y;
                const bool moves_inward = cur_vis && new_vis && new_cw >= 40.0f &&
                                          (new_nx * new_nx + new_ny * new_ny) < (cur_nx * cur_nx + cur_ny * cur_ny);

                if (ok_new || moves_inward || !cur_vis) {
                    p.pad_gx = cand_x;
                    p.pad_gz = cand_z;
                } else {
                    // Slide smoothly along viewport edges.
                    const float proj_r = p.vel_gx * r_gx + p.vel_gz * r_gz;
                    float rx_cand_x = p.pad_gx + r_gx * proj_r;
                    float rx_cand_z = p.pad_gz + r_gz * proj_r;
                    clamp_playable(rx_cand_x, rx_cand_z);
                    const float rx_cand_y = surface_height_at(rx_cand_x, rx_cand_z, p.pad_gy, roof_hint);
                    float tx_nx = 0.0f, tx_ny = 0.0f, tx_cw = 1.0f;
                    if (project_ndc(cam_m, rx_cand_x, rx_cand_y, rx_cand_z, &tx_nx, &tx_ny, &tx_cw) &&
                        tx_cw >= 40.0f && std::fabs(tx_nx) <= max_ndc_x && std::fabs(tx_ny) <= max_ndc_y) {
                        p.pad_gx = rx_cand_x;
                        p.pad_gz = rx_cand_z;
                    }
                    const float proj_u = p.vel_gx * u_gx + p.vel_gz * u_gz;
                    float uy_cand_x = p.pad_gx + u_gx * proj_u;
                    float uy_cand_z = p.pad_gz + u_gz * proj_u;
                    clamp_playable(uy_cand_x, uy_cand_z);
                    const float uy_cand_y = surface_height_at(uy_cand_x, uy_cand_z, p.pad_gy, roof_hint);
                    float ty_nx = 0.0f, ty_ny = 0.0f, ty_cw = 1.0f;
                    if (project_ndc(cam_m, uy_cand_x, uy_cand_y, uy_cand_z, &ty_nx, &ty_ny, &ty_cw) &&
                        ty_cw >= 40.0f && std::fabs(ty_nx) <= max_ndc_x && std::fabs(ty_ny) <= max_ndc_y) {
                        p.pad_gx = uy_cand_x;
                        p.pad_gz = uy_cand_z;
                    }
                }
                p.pad_moved_dist += std::hypot(p.pad_gx - prev_gx, p.pad_gz - prev_gz);

                const float want_y = surface_height_at(p.pad_gx, p.pad_gz, static_cast<f32>(wr(me).y()), roof_hint);
                p.pad_gy += (want_y - p.pad_gy) * 0.35f;
                if (std::fabs(want_y - p.pad_gy) < 0.25f) p.pad_gy = want_y;

                const int prev_h = escaping_hover ? -1 : p.hover_slot;
                p.hover_slot = find_hovered_wrestler(me, p.pad_gx, p.pad_gy, p.pad_gz, prev_h);
                if (p.hover_slot != p.last_hover_slot) {
                    p.last_hover_slot = p.hover_slot;
                    if (p.hover_slot >= 0) {
                        p.switch_vi = (now - 1u) | 1u; // crisp preview pop when snapping onto a new wrestler!
                    }
                }
                const float want_pulse = (p.hover_slot >= 0) ? 1.0f : 0.0f;
                p.lock_pulse += (want_pulse - p.lock_pulse) * 0.28f;
            }
        }
    }
    out.human_count = humans;

    // Build 3D Triangle render items (head-anchored & compact, plus live lock-on preview while aiming!).
    const bool tri_in_scope = (cfg.triangle_mode != 0) && (active_n >= scope_min_wrestlers(cfg.triangle_scope));
    const float base_alpha = (cfg.triangle_solid != 0) ? 0.94f : 0.48f;
    for (int port = 0; port < 4; port++) {
        PortTrack& p = g_ports[port];
        if (p.slot < 0) {
            p.tri_slot = -1;
            continue;
        }
        // During AIM_ACTIVE, show a live overhead lock-on preview over p.hover_slot for crisp selection feedback!
        const bool aim_preview = (p.aim_phase == AIM_ACTIVE);
        if (!aim_preview && !tri_in_scope) {
            p.tri_slot = -1;
            continue;
        }
        const s32 tgt = aim_preview ? p.hover_slot : static_cast<s32>(wr(p.slot).target_slot());
        if (!valid_target(p.slot, tgt)) {
            p.tri_slot = -1;
            continue;
        }

        float alpha = aim_preview ? 0.96f : base_alpha;
        float pop = 0.0f;
        if (p.switch_vi != 0u) {
            const u32 age = now - p.switch_vi;
            if (age < kArrowPopVI) {
                pop = 1.0f - static_cast<float>(age) / static_cast<float>(kArrowPopVI);
            }
            if (!aim_preview && cfg.triangle_mode == 1) {
                if (age > kArrowDurationVI) continue;
                if (age > kArrowDurationVI - kArrowFadeVI) {
                    const float fade = static_cast<float>(kArrowDurationVI - age) / static_cast<float>(kArrowFadeVI);
                    alpha *= std::clamp(fade, 0.0f, 1.0f);
                }
            }
        } else if (!aim_preview && cfg.triangle_mode == 1) {
            continue;
        }
        if (alpha <= 0.01f) continue;

        const auto wt = wr(tgt);
        // Round 9 Item 17: Anchor a consistent distance above each wrestler's ACTUAL head bone
        // (bone 5 in slot_bone_bounds) rather than a fixed floor offset, with deadbanded smooth
        // vertical tracking so short/tall/crouched/downed wrestlers all have clean, non-jittery clearance!
        const float root_rx = -static_cast<float>(wt.x());
        const float root_rz =  static_cast<float>(wt.z());
        const float hiac_lift = native::hiac_pose_lift(wt.addr());
        float raw_x = root_rx;
        float raw_z = root_rz;
        float want_y = 0.0f;
        float hgx = 0.0f, hgy = 0.0f, hgz = 0.0f, top_y = 0.0f;
        if (read_slot_head_and_top(tgt, hgx, hgy, hgz, top_y)) {
            raw_x = -hgx * 0.72f + root_rx * 0.28f;
            raw_z =  hgz * 0.72f + root_rz * 0.28f;
            float skull_top = std::max(hgy + 18.0f, top_y + 10.0f);
            if (hiac_lift > 1.0f && skull_top < static_cast<float>(wt.y()) + hiac_lift + 15.0f) {
                skull_top += hiac_lift;
            }
            want_y = skull_top + 16.0f;
        } else {
            const float surf_y = surface_height_at(static_cast<float>(wt.x()), root_rz, static_cast<float>(wt.y()));
            const float base_y = (hiac_lift > 1.0f) ? (static_cast<float>(wt.y()) + hiac_lift)
                                                    : std::max(static_cast<float>(wt.y()), surf_y);
            want_y = base_y + (slot_lying(tgt) ? 46.0f : 142.0f);
        }

        if (p.tri_slot != tgt) {
            p.tri_slot = tgt;
            p.tri_wx = raw_x;
            p.tri_wy = want_y;
            p.tri_wz = raw_z;
        } else {
            p.tri_wx += (raw_x - p.tri_wx) * 0.36f;
            p.tri_wz += (raw_z - p.tri_wz) * 0.36f;
            const float dy = want_y - p.tri_wy;
            if (std::fabs(dy) > 2.5f) {
                // Faster upward response (never clips head on jump/rise), gentler downward glide.
                p.tri_wy += dy * ((dy > 0.0f) ? 0.28f : 0.16f);
            }
        }

        TargetingTriangleRender& tr = out.triangles[port];
        tr.active = true;
        tr.port = port;
        tr.owner_slot = p.slot;
        tr.target_slot = tgt;
        tr.fallback_x = p.tri_wx;
        tr.fallback_y = p.tri_wy;
        tr.fallback_z = p.tri_wz;
        tr.alpha = std::clamp(alpha + pop * 0.16f, 0.0f, 0.98f);
        tr.pop = pop;
        tr.style = cfg.mp_style;
        tr.show_pnum = (humans >= 2) && (cfg.mp_style == 0 || cfg.mp_style == 3);
    }

    // Compute side-by-side split indices when 2+ human players lock onto the same target slot.
    for (int port = 0; port < 4; port++) {
        if (!out.triangles[port].active) continue;
        int idx = 0, total = 0;
        const int t = out.triangles[port].target_slot;
        for (int other = 0; other < 4; other++) {
            if (!out.triangles[other].active || out.triangles[other].target_slot != t) continue;
            if (other < port) idx++;
            total++;
        }
        out.triangles[port].shared_idx = idx;
        out.triangles[port].shared_total = total;
    }

    // Build Aim Pad render items & update subtle per-slot wrestler tinting.
    bool slot_hovered[kMaxSlots]{};
    for (int port = 0; port < 4; port++) {
        const PortTrack& p = g_ports[port];
        if (p.aim_phase != AIM_ACTIVE) continue;
        TargetingAimPadRender& pr = out.pads[port];
        pr.active = true;
        pr.port = port;
        pr.owner_slot = p.slot;
        pr.hover_slot = p.hover_slot;
        pr.wx = -p.pad_gx;
        pr.wy = p.pad_gy;
        pr.wz = p.pad_gz;
        pr.radius = 35.0f - p.lock_pulse * 4.0f;
        pr.lock_pulse = p.lock_pulse;
        pr.alpha = (cfg.triangle_solid != 0) ? 0.88f : 0.62f;
        pr.show_pnum = (humans >= 2);

        if (p.hover_slot >= 0 && p.hover_slot < kMaxSlots) {
            slot_hovered[p.hover_slot] = true;
            float r = 1.0f, g = 0.25f, b = 0.22f;
            targeting_player_rgb(port, &r, &g, &b);
            g_slot_tint_r[p.hover_slot] = r;
            g_slot_tint_g[p.hover_slot] = g;
            g_slot_tint_b[p.hover_slot] = b;
            g_slot_tint_str[p.hover_slot] += (0.30f - g_slot_tint_str[p.hover_slot]) * 0.32f;
        }
    }

    for (int s = 0; s < kMaxSlots; s++) {
        if (!slot_hovered[s]) {
            g_slot_tint_str[s] *= 0.72f;
            if (g_slot_tint_str[s] < 0.005f) g_slot_tint_str[s] = 0.0f;
        }
        out.slot_tint[s].r = g_slot_tint_r[s];
        out.slot_tint[s].g = g_slot_tint_g[s];
        out.slot_tint[s].b = g_slot_tint_b[s];
        out.slot_tint[s].strength = g_slot_tint_str[s];
    }

    std::lock_guard<std::mutex> lk(g_render_mtx);
    g_render_state = out;
}

bool targeting_head_aim_point(int32_t slot, float* out_gx, float* out_gy, float* out_gz) {
    if (slot < 0 || slot >= kMaxSlots) return false;
    for (int port = 0; port < 4; port++) {
        const PortTrack& p = g_ports[port];
        if (p.aim_phase == AIM_ACTIVE && p.slot == slot) {
            if (out_gx) *out_gx = p.pad_gx;
            if (out_gy) *out_gy = p.pad_gy + 58.0f;  // chest/head height above the ground pad
            if (out_gz) *out_gz = p.pad_gz;
            return true;
        }
    }
    return false;
}

void targeting_get_render_state(TargetingRenderState* out) {
    if (!out) return;
    std::lock_guard<std::mutex> lk(g_render_mtx);
    *out = g_render_state;
}

}  // namespace native
