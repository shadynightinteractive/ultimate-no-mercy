// native_wt_intro.cpp -- Authentic zero-cut live-match WCW vs. nWo: World Tour / VPW64 match-start intro.
//
// For all arenas with match_start == "in_ring_taunt" (arcade_arenas_match_start() == 1: all 4 World Tour arenas
// and all 8 Virtual Pro Wrestling 64 arenas), No Mercy's separate entrance screen (screen == 42) is skipped
// completely so the match enters run_match() directly with zero reload and zero fade-to-black cut.
//
// While run_match() is in its native pre-bell wait state (match_stage == 1, pre_bell_countdown > 0):
//   - All wrestlers are ALREADY spawned live in the ring in state 0 (wrestler_state_0_inactive), standing calmly
//     with zero AI, zero fighting, zero match clock tick, and pure crowd ambience (no BGM until bell).
//   - Holding pre_bell_countdown at 10 (after countdown 30 shows models and 28 triggers the fade-in) lets us run
//     the exact World Tour / VPW64 zero-cut camera & taunt choreography LIVE on the real match camera:
//       1. Phase 1 (WideEstablish, 31f): Fade in directly onto the exact live match view (CAM_FINAL).
//       2. Phase 2 (Sequential Spotlights in World Tour order: Singles P2->P1, Tag Team B->Team A, 3/4-Way N-1..0):
//            - Beat 2a (Approach, 31f): Smoothly zoom/glide from current camera to Camera 0x21 (R=295, eye_y=wy+155).
//            - Beat 2b (Taunt, >=72f until anim ends): Trigger wrestler's true stationary in-ring standing taunt
//              via superstar_move_query(sid, 0x82..0x85) + start_animation(rec, anim, 2) while smoothly zooming in
//              and orbiting +-30 deg to Camera 0x22 (low-angle hero close-up: R=235, eye_y=wy+68, at_y=wy+46).
//            - Beat 2c (Pullback, 16f): Return cleanly to idle stance and ease back out to Camera 0x21, then
//              smoothly glide across the ring straight to the next wrestler (ZERO hard camera cuts!).
//       3. Phase 3 (ReturnToMatch, 22f): Smoothly ease straight back to the exact live match camera (CAM_FINAL),
//          restore HUD panels, and release pre_bell_countdown = 0 so the next frame fires the bell, "FIGHT!",
//          HUD slide-in, match BGM, and gameplay with ZERO cut and ZERO teleport.
//   - Skip controls (exact World Tour 0x800E5AE8): A/B skips current wrestler; START skips straight to Phase 3.

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "librecomp/helpers.hpp"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "lifted_overrides.h"

int arcade_arenas_match_start();

namespace wt_intro {
namespace {

static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler);
static_assert(nm::view::Vec3fView::kStride == nm::consts::RecordSize::kVec3f);

// ---- N64 button masks (exact World Tour 0x800E5AE8 skip controls) ----
constexpr u16 BTN_A     = 0x8000u;
constexpr u16 BTN_B     = 0x4000u;
constexpr u16 BTN_START = 0x1000u;

constexpr f32 kTwoPi    = 6.283185307f;
constexpr f32 kOrbitRad = 0.523598776f;  // 30 degrees (World Tour Camera 0x22 orbit)

// ---- World Tour timing constants (at 30 Hz match frames) ----
constexpr s32 kWideFrames     = 64;   // ~0.7s fade-in + ~1.1s crisp wide match view establishing hold
constexpr s32 kApproachFrames = 30;   // 1.00s smooth zoom/glide to Camera 0x21
constexpr s32 kTauntMinFrames = 56;   // 1.87s minimum hero close-up showcase (waits longer if taunt still playing)
constexpr s32 kTauntMaxFrames = 110;  // 3.67s hard cap so long/looping animations never stall
constexpr s32 kPullbackFrames = 20;   // 0.67s smooth pullback toward wide view before gliding to next wrestler
constexpr s32 kReturnFrames   = 24;   // 0.80s smooth ease back to exact live match view

struct Vec3 {
    f32 x = 0.0f;
    f32 y = 0.0f;
    f32 z = 0.0f;
};

enum class Phase : u8 {
    Idle = 0,
    WideEstablish,
    Approach,
    Taunt,
    Pullback,
    ReturnToMatch,
    Done,
};

struct State {
    Phase phase            = Phase::Idle;
    s32   ticks            = 0;      // ticks in current phase
    s32   total_ticks      = 0;      // ticks since intro started (guards skip buttons on first few frames)
    s32   order[8]         = {};
    s32   order_n          = 0;
    s32   order_idx        = 0;
    f32   orbit_sign       = 1.0f;   // +1 or -1 for unobstructed +-30 deg orbit
    f32   approach_nudge   = 0.0f;   // small yaw nudge on Beat 2a if another wrestler blocks straight line
    u16   saved_idle_anim  = 0u;
    u16   taunt_anim       = 0u;
    bool  taunt_playing    = false;
    bool  taunt_done       = false;
    bool  started_in_ring  = false;  // clamp stray taunt root motion inside ropes if wrestler began in-ring
    s16   saved_hud        = 1;
    bool  hud_hidden       = false;
    u16   prev_buttons     = 0u;
    u16   last_mf          = 0xFFFFu;  // detect MATCH_FRAMES wrap/reset on rematches & subsequent matches
    Vec3  cur_eye{};
    Vec3  cur_at{};
    bool  cam_init         = false;
};

State g{};
const bool g_qa = std::getenv("WCW_QA_STATE") != nullptr;

// Typed view of the wrestler record for a match slot.
inline nm::view::WrestlerView man_rec(s32 slot) { return nm::view::WrestlerView(nm::addr::wrestler_records)[slot]; }

// Number of active match slots from the HUD player count; falls back to 4 when the byte is outside 1..32.
inline int active_slot_cap() {
    const int n = static_cast<int>(static_cast<u8>(nm::hud_player_count()));
    return (n < 1 || n > nm::consts::Slots::kMaxWideSlots) ? nm::consts::Slots::kStockSlotCount : n;
}

// Reads the eye position of the final match camera.
inline Vec3 read_cam_eye() {
    const auto& final_cam = nm::state::tier1().camera_mode.final_cam;
    return { final_cam[0], final_cam[1], final_cam[2] };
}

// Reads the look-at point of the final match camera.
inline Vec3 read_cam_at() {
    const auto& final_cam = nm::state::tier1().camera_mode.final_cam;
    return { final_cam[3], final_cam[4], final_cam[5] };
}

// Overwrites the final match camera with the given eye and look-at point.
inline void write_cam(const Vec3& eye, const Vec3& at) {
    auto& final_cam = nm::state::tier1().camera_mode.final_cam;
    final_cam[0] = eye.x;
    final_cam[1] = eye.y;
    final_cam[2] = eye.z;
    final_cam[3] = at.x;
    final_cam[4] = at.y;
    final_cam[5] = at.z;
}

// Moves cur a fraction alpha of the way toward tgt (per-frame exponential smoothing step).
inline Vec3 ease_vec(const Vec3& cur, const Vec3& tgt, f32 alpha) {
    return {
        cur.x + (tgt.x - cur.x) * alpha,
        cur.y + (tgt.y - cur.y) * alpha,
        cur.z + (tgt.z - cur.z) * alpha,
    };
}

// Linear interpolation from a to b with t clamped to 0..1.
inline Vec3 lerp_vec(const Vec3& a, const Vec3& b, f32 t) {
    const f32 c = std::clamp(t, 0.0f, 1.0f);
    return { a.x + (b.x - a.x) * c, a.y + (b.y - a.y) * c, a.z + (b.z - a.z) * c };
}

// Minimum 2D distance from point (px, pz) to segment (ax, az) -> (bx, bz).
f32 point_to_seg_dist(f32 px, f32 pz, f32 ax, f32 az, f32 bx, f32 bz) {
    const f32 vx = bx - ax, vz = bz - az;
    const f32 len_sq = vx * vx + vz * vz;
    f32 t = 0.0f;
    if (len_sq > 1e-4f) {
        t = std::clamp(((px - ax) * vx + (pz - az) * vz) / len_sq, 0.0f, 1.0f);
    }
    const f32 dx = ax + t * vx - px;
    const f32 dz = az + t * vz - pz;
    return std::sqrt(dx * dx + dz * dz);
}

// Minimum clearance from all OTHER spotlighted wrestlers to the camera sightline (rx,rz) -> (ex,ez) in render/CAM_FINAL space.
// Verified live in D3D12: CAM_FINAL uses render_x = -W_X, render_y = +W_Y, render_z = +W_Z.
f32 sightline_clearance(s32 self_slot, f32 rx, f32 rz, f32 ex, f32 ez) {
    f32 best = 1e6f;
    for (s32 i = 0; i < g.order_n; i++) {
        const s32 s = g.order[i];
        if (s == self_slot) continue;
        const nm::view::WrestlerView r = man_rec(s);
        const f32 ox = -static_cast<f32>(r.x());
        const f32 oz =  static_cast<f32>(r.z());
        const f32 d = point_to_seg_dist(ox, oz, rx, rz, ex, ez);
        if (d < best) best = d;
    }
    return best;
}

// Pick the clearest +-30 deg orbit direction (and a mild Beat-2a nudge if another wrestler stands straight ahead).
// In render/CAM_FINAL space: pos = (-W_X, W_Y, +W_Z), forward = (-sin(ang), +cos(ang)).
void choose_clear_angles(s32 slot) {
    const nm::view::WrestlerView r = man_rec(slot);
    const f32 rx = -static_cast<f32>(r.x());
    const f32 rz =  static_cast<f32>(r.z());
    const s32 fac = static_cast<s32>(r.facing()) & 0xFFF;
    const f32 base_ang = (f32)fac * (kTwoPi / 4096.0f);

    const f32 a_pos = base_ang + kOrbitRad;
    const f32 a_neg = base_ang - kOrbitRad;
    const f32 epx = rx - 230.0f * std::sin(a_pos), epz = rz + 230.0f * std::cos(a_pos);
    const f32 enx = rx - 230.0f * std::sin(a_neg), enz = rz + 230.0f * std::cos(a_neg);
    const f32 c_pos = sightline_clearance(slot, rx, rz, epx, epz);
    const f32 c_neg = sightline_clearance(slot, rx, rz, enx, enz);

    // Prefer unobstructed sightline; if both are well clear, prefer the side facing hard-cam (-Z) for clean framing.
    if (c_pos < 85.0f && c_neg >= c_pos + 15.0f) {
        g.orbit_sign = -1.0f;
    } else if (c_neg < 85.0f && c_pos >= c_neg + 15.0f) {
        g.orbit_sign = 1.0f;
    } else {
        g.orbit_sign = (epz <= enz) ? 1.0f : -1.0f;
    }

    // Check straight-ahead Camera 0x21 sightline (Beat 2a): nudge slightly toward orbit_sign if blocked.
    const f32 s_ex = rx - 295.0f * std::sin(base_ang);
    const f32 s_ez = rz + 295.0f * std::cos(base_ang);
    const f32 c_mid = sightline_clearance(slot, rx, rz, s_ex, s_ez);
    g.approach_nudge = (c_mid < 70.0f) ? (g.orbit_sign * 0.32f) : 0.0f;
}

// Compute World Tour Camera 0x21 (Approach/Pullback) or Camera 0x22 (Hero Taunt Close-Up) for wrestler `slot`.
// Verified live in D3D12: CAM_FINAL uses render_x = -W_X, render_y = +W_Y, render_z = +W_Z,
// and W_FACING (0..4095) has render forward = (-sin(ang), +cos(ang)) directly in front of the wrestler's face!
void eval_wrestler_cam(s32 slot, bool closeup, Vec3& out_eye, Vec3& out_at) {
    const nm::view::WrestlerView r = man_rec(slot);
    const f32 rx = -static_cast<f32>(r.x());
    const f32 ry =  std::max(static_cast<f32>(r.y()), 90.0f);
    const f32 rz =  static_cast<f32>(r.z());
    const s32 fac = static_cast<s32>(r.facing()) & 0xFFF;
    const f32 base_ang = (f32)fac * (kTwoPi / 4096.0f);

    if (!closeup) {
        // World Tour Camera 0x21: R = 305, eye_y = ry + 150 (240), target_y = ry + 96 (186)
        const f32 a = base_ang + g.approach_nudge;
        out_eye = { rx - 305.0f * std::sin(a), ry + 150.0f, rz + 305.0f * std::cos(a) };
        out_at  = { rx, ry + 96.0f, rz };
    } else {
        // World Tour Camera 0x22: low-angle hero close-up + 30-deg 3/4 orbit (R = 265, eye_y = ry + 92, at_y = ry + 108)
        // Gives full 16:9 headroom for tall raised-arm taunts (Austin, Rock, Hogan) with zero top-of-head clipping.
        const f32 a = base_ang + g.orbit_sign * kOrbitRad;
        out_eye = { rx - 265.0f * std::sin(a), ry + 92.0f, rz + 265.0f * std::cos(a) };
        out_at  = { rx, ry + 108.0f, rz };
    }
}

// Query a wrestler's true stationary in-ring standing taunt from their ALREADY-UNPACKED match moveset
// (move slots 0xE3..0xE6 = Special Standing Taunt & Standing Taunts 1..3), using No Mercy's exact live-match
// taunt lookup sequence (func_800EC698 -> func_80130878). Works for all stock & imported wrestlers!
u16 pick_standing_taunt(s32 slot) {
    const nm::view::WrestlerView r = man_rec(slot);
    if (static_cast<u16>(r.superstar()) == nm::consts::Slots::kEmptySuperstar) return 0u;
    for (s32 move_slot : { 0xE3, 0xE4, 0xE5, 0xE6 }) {
        native::gameplay_wrestler_set_move(static_cast<s32>(r.addr()), slot, move_slot);
        const u16 anim = (u16)(native::movex_anim(static_cast<s32>(r.addr()), 0) & 0xFFFF);
        if (anim >= 0x2DD9u && anim <= 0x4C02u && anim != 0x2DDEu) {
            return anim;
        }
    }
    return 0u;
}

// If a taunt is still playing for the spotlighted wrestler, restarts the idle animation saved
// before the taunt and marks the taunt finished.
void restore_idle_if_playing(void) {
    if (!g.taunt_playing || g.order_idx < 0 || g.order_idx >= g.order_n) return;
    const nm::view::WrestlerView r = man_rec(g.order[g.order_idx]);
    if (g.saved_idle_anim != 0u) {
        native::ama_start_animation(static_cast<s32>(r.addr()), static_cast<u32>((s32)g.saved_idle_anim), 0);
    }
    g.taunt_playing = false;
    g.taunt_done    = true;
}

// Puts back the HUD panel enable value saved at intro start, if the intro hid the panels.
void restore_hud() {
    if (g.hud_hidden) {
        nm::hud_panels_enabled() = g.saved_hud;
        g.hud_hidden = false;
    }
}

// Restores the HUD and returns all intro state to its defaults (Phase::Idle).
void reset_state() {
    restore_hud();
    g = State{};
}

// Read combined current buttons across all 4 N64 controllers (0x80063350, 6 bytes per pad).
u16 read_all_pad_buttons() {
    u16 bits = 0u;
    for (u32 c = 0u; c < 4u; c++) {
        bits |= static_cast<u16>(nm::view::OSContPadView(nm::addr::controller_read_pads + 6u * c).button());
    }
    return bits;
}

// Build exact World Tour / VPW64 spotlight order from active spawned pre-bell competitors.
// Singles: [1, 0]; Tag 2v2: [2, 3, 0, 1]; Handicap 2v1: [2, 0, 1]; 3/4-Way: [N-1..0].
void build_spotlight_order() {
    s32 found[8] = {};
    s32 n = 0;
    const int cap = active_slot_cap();
    for (int s = 0; s < cap && n < 8; s++) {
        const nm::view::WrestlerView r = man_rec(s);
        if (static_cast<u16>(r.superstar()) == nm::consts::Slots::kEmptySuperstar) continue;
        if (static_cast<u16>(r.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) continue;
        if (static_cast<s32>(r.state()) != 0) continue;
        if (!(static_cast<u8>(r.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kInPlay)) continue;  // skip Guest Referee
        found[n++] = s;
    }
    // Fallback if bit 0x10 wasn't set on a custom/special setup
    if (n == 0) {
        for (int s = 0; s < cap && n < 8; s++) {
            const nm::view::WrestlerView r = man_rec(s);
            if (static_cast<u16>(r.superstar()) != nm::consts::Slots::kEmptySuperstar &&
                !(static_cast<u16>(r.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) &&
                static_cast<s32>(r.state()) == 0) {
                found[n++] = s;
            }
        }
    }

    const bool is_tag = (static_cast<u32>(static_cast<s32>(nm::match_type())) & nm::consts::MatchType::kLayout4Picks) != 0u;
    g.order_n = n;
    if (n == 1) {
        g.order[0] = found[0];
    } else if (n == 2) {
        g.order[0] = found[1];
        g.order[1] = found[0];
    } else if (n == 3) {
        const u8 t0 = static_cast<u8>(man_rec(found[0]).control_flags()) & 3u;
        const u8 t1 = static_cast<u8>(man_rec(found[1]).control_flags()) & 3u;
        if (is_tag || t0 == t1) {
            // Handicap 2v1: solo opponent first, then Team A (#1 -> #2)
            g.order[0] = found[2];
            g.order[1] = found[0];
            g.order[2] = found[1];
        } else {
            g.order[0] = found[2];
            g.order[1] = found[1];
            g.order[2] = found[0];
        }
    } else if (n == 4 && is_tag) {
        // Tag Team 2v2: Team B (#1 -> #2) then Team A (#1 -> #2)
        g.order[0] = found[2];
        g.order[1] = found[3];
        g.order[2] = found[0];
        g.order[3] = found[1];
    } else {
        for (s32 i = 0; i < n; i++) {
            g.order[i] = found[n - 1 - i];
        }
    }
}

// Starts Beat 2a for spotlight entry idx: resets the taunt bookkeeping, picks orbit/nudge
// angles with a clear sightline, and notes whether the wrestler began inside the ring.
void begin_approach(s32 idx) {
    g.order_idx      = idx;
    g.phase          = Phase::Approach;
    g.ticks          = 0;
    g.taunt_playing  = false;
    g.taunt_done     = false;
    g.taunt_anim     = 0u;
    g.saved_idle_anim = 0u;
    choose_clear_angles(g.order[idx]);

    const nm::view::WrestlerView r = man_rec(g.order[idx]);
    const f32 wx = r.x();
    const f32 wz = r.z();
    g.started_in_ring = (std::fabs(wx) < 230.0f && std::fabs(wz) < 230.0f);

    if (g_qa) {
        std::fprintf(stderr,
            "[wt_intro] approach idx=%d/%d slot=%d sid=0x%04X pos=(%.0f,%.0f,%.0f) fac=0x%03X orbit=%+.0f\n",
            idx + 1, g.order_n, g.order[idx], static_cast<unsigned>(static_cast<u16>(r.superstar())),
            wx, static_cast<f32>(r.y()), wz, static_cast<unsigned>(static_cast<s32>(r.facing()) & 0xFFF),
            g.orbit_sign * 30.0f);
    }
}

// Starts Beat 2b: remembers the wrestler's current animation, looks up a standing taunt and
// plays it. With no usable taunt the beat is marked done so only the minimum hold applies.
void begin_taunt(void) {
    const s32 slot = g.order[g.order_idx];
    const nm::view::WrestlerView r = man_rec(slot);
    g.phase           = Phase::Taunt;
    g.ticks           = 0;
    g.saved_idle_anim = static_cast<u16>(static_cast<s16>(r.anim_file()));
    g.taunt_anim      = pick_standing_taunt(slot);
    g.taunt_playing   = false;
    g.taunt_done      = false;

    if (g.taunt_anim != 0u) {
        native::ama_start_animation(static_cast<s32>(r.addr()), static_cast<u32>((s32)g.taunt_anim), 3);
        g.taunt_playing = true;
    } else {
        g.taunt_done = true;
    }

    if (g_qa) {
        std::fprintf(stderr, "[wt_intro] taunt slot=%d sid=0x%04X idle=0x%04X taunt=0x%04X\n",
                     slot, static_cast<unsigned>(static_cast<u16>(r.superstar())),
                     (unsigned)g.saved_idle_anim, (unsigned)g.taunt_anim);
    }
}

// Starts Beat 2c: returns the wrestler to idle and begins the camera pullback.
void begin_pullback(void) {
    restore_idle_if_playing();
    g.phase = Phase::Pullback;
    g.ticks = 0;
}

// Starts Phase 3: returns the wrestler to idle and begins easing back to the live match camera.
void begin_return_to_match(void) {
    restore_idle_if_playing();
    g.phase = Phase::ReturnToMatch;
    g.ticks = 0;
    if (g_qa) {
        std::fprintf(stderr, "[wt_intro] returning smoothly to match view\n");
    }
}

}  // namespace

// Reset intro state cleanly whenever a new ring/match is built (called from rs::take() and on new-match detection).
void reset() {
    reset_state();
}

// Called once per match frame from rs::camera_step_framed right after func_800E2344 writes CAM_FINAL
// and right before ringstage_match_frame passes CAM_FINAL to func_8000E4BC.
void step(s32 paused_arg) {
    // Reset cleanly whenever outside a match or leaving an in_ring_taunt arena.
    // Normal player/CPU matches run with NM_MODE == -2; QA bench singles/tag runs (qa_mode == 1) use -6.
    const u16 mf = nm::match_frames();
    const s32 mode = nm::front_end_mode();
    const bool valid_mode = (mode == -2) || (g_qa && mode == -6);
    if (mf == 0xFFFFu || !valid_mode || arcade_arenas_match_start() != 1) {
        if (g.phase != Phase::Idle) reset_state();
        return;
    }

    const s32 stage = static_cast<s32>(nm::match_phase_counter());
    const s32 area  = nm::match_area();
    const u8  start_flags = nm::match_start_flags();
    const s32 cd = nm::ref<s32>(nm::addr::match_phase_timer);

    // Detect a brand-new match or rematch even when rs::camera_step never ran during menus between matches:
    //   1. MATCH_FRAMES restarted (mf < last_mf), OR
    //   2. Fresh pre-bell countdown (stage == 1, cd >= 27, not an area-change reload) while phase was Done.
    const bool fresh_match = (g.last_mf != 0xFFFFu && mf < g.last_mf) ||
                             (g.phase == Phase::Done &&
                              stage == static_cast<s32>(nm::consts::MatchPhase::kCountdownAndReveal) &&
                              cd >= 27 && area < nm::consts::Area::kFirstBackstageArea &&
                              (start_flags & nm::consts::MatchWords::kStartAgain) == 0u);
    if (fresh_match) {
        reset_state();
    }
    g.last_mf = mf;

    // Stage 0 (init) arms a fresh intro for the new match; stage >= 2 means match already live.
    if (stage == static_cast<s32>(nm::consts::MatchPhase::kPreMatchInit)) {
        if (g.phase != Phase::Idle) reset_state();
        return;
    }
    if (stage != static_cast<s32>(nm::consts::MatchPhase::kCountdownAndReveal) ||
        area >= nm::consts::Area::kFirstBackstageArea ||
        (start_flags & nm::consts::MatchWords::kStartAgain) != 0u) {
        if (g.phase != Phase::Idle && g.phase != Phase::Done) {
            restore_idle_if_playing();
            restore_hud();
        }
        g.phase = Phase::Done;
        return;
    }

    if (g.phase == Phase::Done) {
        return;
    }

    // Live match view computed by func_800E2344 for this frame.
    const Vec3 match_eye = read_cam_eye();
    const Vec3 match_at  = read_cam_at();

    // Start the intro on the first frame of match_stage == 1 (once models are spawned).
    if (g.phase == Phase::Idle) {
        build_spotlight_order();
        if (g.order_n <= 0) {
            g.phase = Phase::Done;
            return;
        }
        g.phase        = Phase::WideEstablish;
        g.ticks        = 0;
        g.total_ticks  = 0;
        g.cur_eye      = match_eye;
        g.cur_at       = match_at;
        g.cam_init     = true;
        g.prev_buttons = read_all_pad_buttons();
        g.saved_hud    = nm::hud_panels_enabled();
        g.hud_hidden   = true;
        nm::hud_panels_enabled() = 0;

        if (g_qa) {
            std::fprintf(stderr,
                "[wt_intro] start: %d wrestlers, match_cam eye=(%.0f,%.0f,%.0f) at=(%.0f,%.0f,%.0f)\n",
                g.order_n, match_eye.x, match_eye.y, match_eye.z, match_at.x, match_at.y, match_at.z);
        }
    }

    // Keep corner HUD panels hidden cleanly until the bell rings.
    if (g.hud_hidden) {
        nm::hud_panels_enabled() = 0;
    }

    // Hold pre_bell_countdown at 10 once it passes 10 (letting countdown 30 show models and 28 fade in!).
    if (cd <= 10) {
        nm::ref<s32>(nm::addr::match_phase_timer) = 10;
    }

    // If paused, hold camera steady without advancing intro timers.
    if ((paused_arg & 0xFFFF) != 0) {
        write_cam(g.cur_eye, g.cur_at);
        return;
    }

    // Check skip buttons (rising edge after initial 8-frame debounce).
    const u16 btns = read_all_pad_buttons();
    const u16 pressed = (u16)(btns & ~g.prev_buttons);
    g.prev_buttons = btns;

    if (g.total_ticks >= 8) {
        if ((pressed & BTN_START) && g.phase != Phase::ReturnToMatch) {
            begin_return_to_match();
        } else if ((pressed & (BTN_A | BTN_B)) && (g.phase == Phase::Approach || g.phase == Phase::Taunt)) {
            begin_pullback();
        }
    }

    // Softly keep a strutting/taunting in-ring wrestler inside the ropes before the bell.
    if (g.taunt_playing && g.started_in_ring && g.order_idx >= 0 && g.order_idx < g.order_n) {
        const nm::view::WrestlerView r = man_rec(g.order[g.order_idx]);
        const f32 wx = r.x();
        const f32 wz = r.z();
        if (std::fabs(wx) > 205.0f) r.x() = std::clamp(wx, -205.0f, 205.0f);
        if (std::fabs(wz) > 205.0f) r.z() = std::clamp(wz, -205.0f, 205.0f);
    }

    g.ticks++;
    g.total_ticks++;

    switch (g.phase) {
        case Phase::WideEstablish: {
            // Phase 1: Hold exact live match view while screen fades in from black.
            g.cur_eye = ease_vec(g.cur_eye, match_eye, 0.20f);
            g.cur_at  = ease_vec(g.cur_at,  match_at,  0.20f);
            write_cam(g.cur_eye, g.cur_at);
            if (g.ticks >= kWideFrames) {
                begin_approach(0);
            }
            break;
        }

        case Phase::Approach: {
            // Beat 2a: Smooth zoom/glide to World Tour Camera 0x21 facing current wrestler (ZERO cut!).
            Vec3 want_eye{}, want_at{};
            eval_wrestler_cam(g.order[g.order_idx], false, want_eye, want_at);
            g.cur_eye = ease_vec(g.cur_eye, want_eye, 0.11f);
            g.cur_at  = ease_vec(g.cur_at,  want_at,  0.13f);
            write_cam(g.cur_eye, g.cur_at);
            if (g.ticks >= kApproachFrames) {
                begin_taunt();
            }
            break;
        }

        case Phase::Taunt: {
            // Beat 2b: Hero low-angle close-up + 30-deg 3/4 orbit (Camera 0x22) while standing taunt plays!
            const s32 slot = g.order[g.order_idx];
            const nm::view::WrestlerView r = man_rec(slot);
            if (g.taunt_playing && !g.taunt_done && g.ticks >= 12) {
                const s16 left = r.anim_frames_left();
                const u16 cur_anim = static_cast<u16>(static_cast<s16>(r.anim_file()));
                if (left <= 2 || cur_anim != g.taunt_anim) {
                    restore_idle_if_playing();
                }
            }

            Vec3 want_eye{}, want_at{};
            eval_wrestler_cam(slot, true, want_eye, want_at);
            g.cur_eye = ease_vec(g.cur_eye, want_eye, 0.10f);
            g.cur_at  = ease_vec(g.cur_at,  want_at,  0.12f);
            write_cam(g.cur_eye, g.cur_at);

            if ((g.taunt_done && g.ticks >= kTauntMinFrames) || g.ticks >= kTauntMaxFrames) {
                begin_pullback();
            }
            break;
        }

        case Phase::Pullback: {
            // Beat 2c: Pull camera visibly back toward the hard-cam / wide ring view so the transition to the
            // next wrestler swings cleanly across the open ring instead of crossing straight over the ring mat!
            Vec3 c21_eye{}, c21_at{};
            eval_wrestler_cam(g.order[g.order_idx], false, c21_eye, c21_at);
            const Vec3 pull_eye = lerp_vec(c21_eye, match_eye, 0.52f);
            const Vec3 pull_at  = lerp_vec(c21_at,  match_at,  0.45f);
            g.cur_eye = ease_vec(g.cur_eye, pull_eye, 0.14f);
            g.cur_at  = ease_vec(g.cur_at,  pull_at,  0.16f);
            write_cam(g.cur_eye, g.cur_at);

            if (g.ticks >= kPullbackFrames) {
                if (g.order_idx + 1 < g.order_n) {
                    begin_approach(g.order_idx + 1);
                } else {
                    begin_return_to_match();
                }
            }
            break;
        }

        case Phase::ReturnToMatch: {
            // Phase 3: Smoothly ease straight back into exact live match view, converging seamlessly on final frames!
            g.cur_eye = ease_vec(g.cur_eye, match_eye, 0.16f);
            g.cur_at  = ease_vec(g.cur_at,  match_at,  0.18f);
            if (g.ticks > kReturnFrames - 6) {
                const f32 blend = (f32)(g.ticks - (kReturnFrames - 6)) / 6.0f;
                g.cur_eye = lerp_vec(g.cur_eye, match_eye, blend);
                g.cur_at  = lerp_vec(g.cur_at,  match_at,  blend);
            }
            write_cam(g.cur_eye, g.cur_at);

            if (g.ticks >= kReturnFrames) {
                write_cam(match_eye, match_at);
                restore_hud();
                nm::ref<s32>(nm::addr::match_phase_timer) = 0;  // next frame: bell + "FIGHT!" + BGM + unlock!
                g.phase = Phase::Done;
                if (g_qa) {
                    std::fprintf(stderr, "[wt_intro] done -> releasing bell & FIGHT! (%d frames total)\n",
                                 g.total_ticks);
                }
            }
            break;
        }

        default:
            break;
    }
}

}  // namespace wt_intro
