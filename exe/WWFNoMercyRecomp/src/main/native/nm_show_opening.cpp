// nm_show_opening.cpp -- Authentic WWF WrestleMania 2000 Show Opening Sequence in native C++.
//
// Ports WM2000's exact Career/PPV Broadcast Show Opening (OVL 0 0x800FC0C0 / 0x800FC5BC,
// OVL 2 0x80168A90 camera dive & swoop, 5-group timed stage/runway/truss/ringpost pyro barrage,
// dark-arena flash lighting -> house-lights-up reveal, and WM2000 show theme tracks) natively
// into WWF No Mercy's scene overlay (ovl_b) without mutating any ROM tables.
#include "nm_show_opening.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <mutex>
#include <string>

#include "../arcade_hd_overlay.h"
#include "../career_ui_canvas.h"
#include "lifted_overrides.h"
#include "native_direct_call.h"
#include "native_rom_direct.h"
#include "nm_constants.h"
#include "nm_globals.h"
#include "nm_views.h"

namespace rs {
bool entrance_stage(f32* x, f32* front);
bool walkable_x_span(f32 z, f32* out_min_x, f32* out_max_x);
f32 ground_here(f32 x, f32 z);
}
namespace arcade_view {
bool arena_screen_box(float min_xyz[3], float max_xyz[3]);
}
bool arcade_arenas_own_pieces();
bool arcade_arenas_classic_wwe13_active();
bool arcade_arenas_pyro_override(bool* has_offset, float offset_out[3],
                                 bool* has_z, float* z_out,
                                 bool* has_width, float* width_out,
                                 bool* has_height, float* height_out,
                                 float (*emitters_out)[3], int* emitters_count, int max_emitters);

// Host helpers
uint32_t arcade_packs_native_block(uint32_t bytes);
bool arcade_media_play_show_theme_native(const char* theme_key);
void arcade_media_stop_show_theme_native(double fade_seconds);
const char* arcade_choice_comm_tag_native(int32_t choice);
int arcade_key_down_native(int scancode);

namespace native {
void arena_scene_entry(s32 arg0);
void scene_show_arena(s32 shown);
void close_scene_show(s32 shown);
} // namespace native

namespace {

constexpr u32 kCamBlockBytes = 0x800u;
constexpr u32 kFxBlockBytes  = 0x800u;
constexpr s32 kShowFromPage  = 900;
constexpr s32 kShowToPage    = 901;

// WM2000 Show Opening runs on 60 Hz ticks (front_end_frame_ticks = 2 per 30 Hz frame).
constexpr s32 kOpeningDurationTicks = 780; // ~13.0s: 0..256 rafter dive, 100..360 pyro barrage, 360..744 lights up + wide arena orbit, 744..780 fade
constexpr s32 kSkipEarliestTick     = 36;  // ~0.6s grace before Start/A skip
constexpr s32 kLightsUpTick         = 360; // house lights smoothly ease up right on the grand finale blast
constexpr s32 kFadeOutStartTick     = 744; // smooth fade out at the end of the sweeping arena orbit

constexpr uint32_t kColCrimson   = 0xB81822F2u;
constexpr uint32_t kColGold      = 0xE8B949FFu;
constexpr uint32_t kColWhite     = 0xF5F7FCFFu;
constexpr uint32_t kColSilver    = 0xC6D0E2FFu;
constexpr uint32_t kColDarkTop   = 0x0C101AE4u;
constexpr uint32_t kColDarkBot   = 0x070910F0u;

struct PyroCue {
    s32 tick;       // WM2000 60 Hz tick (100..320 every 20 ticks)
    u8  group_mask; // bit g (0..4) -> trigger pyro group g
};

// Exact WM2000 OVL 0 table 0x80108358 (RAW is WAR / Sunday Night HeAT / Nitro): 3x 4-beat stage/truss/runway chase + grand finale!
constexpr PyroCue kTvPyroCues[] = {
    { 100, 0x10 }, // grp 4: overhead truss waterfall
    { 124, 0x03 }, // grp 0 + 1: inner stage mortars + wide outer blasts
    { 148, 0x04 }, // grp 2: mid-stage bursts
    { 172, 0x08 }, // grp 3: 6 runway jets
    { 196, 0x10 },
    { 220, 0x03 },
    { 244, 0x04 },
    { 268, 0x08 },
    { 292, 0x10 },
    { 316, 0x03 },
    { 338, 0x04 },
    { 360, 0x1F }, // grand TV finale: all stage & runway groups!
};

// Exact WM2000 OVL 0 table 0x80108374 (PPVs): 2x 6-beat crescendo w/ diagonal ringposts + ALL-5-GROUPS blasts!
constexpr PyroCue kPpvPyroCues[] = {
    { 100, 0x08 }, // grp 3: diagonal ringposts A (+X/+Z, -X/-Z)
    { 124, 0x02 }, // grp 1: outer stage mortars
    { 148, 0x10 }, // grp 4: diagonal ringposts B (+X/-Z, -X/+Z)
    { 172, 0x04 }, // grp 2: inner stage fountains
    { 196, 0x01 }, // grp 0: main stage blasts
    { 220, 0x1F }, // ALL 5 GROUPS SIMULTANEOUSLY (WM2000 0xF8)
    { 244, 0x08 },
    { 268, 0x02 },
    { 292, 0x10 },
    { 316, 0x04 },
    { 338, 0x01 },
    { 360, 0x1F }, // ALL 5 GROUPS GRAND FINALE (WM2000 0xF8)
};

struct ShowOpeningState {
    std::mutex mu;
    bool armed = false;
    bool active = false;
    bool fading_out = false;
    bool custom_audio_playing = false;
    native::ShowOpeningSpec spec;

    s32 tick = 0;            // 60 Hz elapsed ticks
    s32 prev_tick = -1;      // last tick processed for cue edge detection
    s32 lights_up_started = 0;
    u32 saved_cam_moves = 0;

    u32 cam_block = 0;
    u32 fx_block = 0;
    std::filesystem::path banner_path;
};

ShowOpeningState& st() {
    static ShowOpeningState g;
    return g;
}

std::atomic<bool> g_show_opening_active{ false };

s16 clamp16(f32 v) {
    return static_cast<s16>(std::lround(std::clamp(v, -32768.0f, 32767.0f)));
}

// Writes one (s16 val, s16 time) camera spline channel terminated by (0, 0x7FFF) into RDRAM.
struct CamKey { s16 val; s16 time; };
u32 write_cam_track(u32& at, const CamKey* keys, size_t count) {
    const u32 start = at;
    for (size_t i = 0; i < count; i++) {
        nm::ref<s16>(at)     = keys[i].val;
        nm::ref<s16>(at + 2) = keys[i].time;
        at += 4u;
    }
    nm::ref<s16>(at)     = 0;
    nm::ref<s16>(at + 2) = 0x7FFF;
    at += 4u;
    return start;
}

// Builds WM2000's exact Move [2] 2->3 Show Opening Camera Dive & Swoop (OVL 2 0x80168A90)
// inside our own native RDRAM block (zero ROM table mutation).
u32 ensure_show_camera_table(ShowOpeningState& s) {
    if (s.cam_block) return s.cam_block;
    s.cam_block = arcade_packs_native_block(kCamBlockBytes);
    if (!s.cam_block) return 0;

    // Header: 1 move entry (8 bytes) + null terminator (8 bytes), then 6 channel pointers (24 bytes), then spline tracks.
    const u32 moves_at = s.cam_block;
    const u32 paths_at = moves_at + 16u;
    u32 at = paths_at + 24u;

    // Exact WM2000 OVL 2 0x80168A90 keyframes (high rafters -> stage dive -> ring climb -> high orbit):
    static constexpr CamKey kX[] = {
        { 1420, 0 }, { 1420, 2 }, { 0, 254 }, { 0, 256 },
        { 0, 638 }, { 0, 640 }, { -920, 768 }, { -1300, 896 }, { -920, 1024 }
    };
    static constexpr CamKey kY[] = {
        { 1424, 0 }, { 1424, 2 }, { 500, 254 }, { 731, 384 },
        { 1816, 510 }, { 1816, 512 }, { 1816, 1022 }, { 1816, 1024 }
    };
    static constexpr CamKey kZ[] = {
        { -359, 0 }, { -359, 2 }, { 247, 254 }, { -416, 384 },
        { -1300, 510 }, { -1300, 512 }, { -1300, 638 }, { -1300, 640 },
        { -920, 768 }, { 0, 896 }, { 920, 1024 }
    };
    static constexpr CamKey kRX[] = {
        { 19, 0 }, { 19, 2 }, { 8, 254 }, { 20, 384 },
        { 30, 510 }, { 30, 512 }, { 45, 768 }, { 45, 1024 }
    };
    static constexpr CamKey kRY[] = {
        { -32, 0 }, { -32, 2 }, { 0, 254 }, { 0, 256 },
        { 0, 638 }, { 0, 640 }, { 45, 768 }, { 90, 896 }, { 135, 1024 }
    };
    static constexpr CamKey kRZ[] = {
        { 0, 0 }, { 0, 1024 }
    };

    nm::ref<u32>(paths_at + 0u)  = write_cam_track(at, kX,  std::size(kX));
    nm::ref<u32>(paths_at + 4u)  = write_cam_track(at, kY,  std::size(kY));
    nm::ref<u32>(paths_at + 8u)  = write_cam_track(at, kZ,  std::size(kZ));
    nm::ref<u32>(paths_at + 12u) = write_cam_track(at, kRX, std::size(kRX));
    nm::ref<u32>(paths_at + 16u) = write_cam_track(at, kRY, std::size(kRY));
    nm::ref<u32>(paths_at + 20u) = write_cam_track(at, kRZ, std::size(kRZ));

    // Move entry 0: { paths_ptr, (s16)from_page, (s16)to_page }
    nm::ref<u32>(moves_at + 0u) = paths_at;
    nm::ref<s16>(moves_at + 4u) = static_cast<s16>(kShowFromPage);
    nm::ref<s16>(moves_at + 6u) = static_cast<s16>(kShowToPage);
    // Sentinel entry 1
    nm::ref<u32>(moves_at + 8u)  = 0u;
    nm::ref<u32>(moves_at + 12u) = 0u;
    return s.cam_block;
}

// Builds WM2000's 5-group 3D pyro emitter layout dynamically placed onto the current arena's stage & ringposts
// (works cleanly on WWE '13 HD, WM2000, No Mercy, Revenge, VPW2, and ring-only arenas) and loads them into
// No Mercy's native effect record pool.
void build_and_load_show_pyro(ShowOpeningState& s, bool is_ppv) {
    if (!s.fx_block) s.fx_block = arcade_packs_native_block(kFxBlockBytes);
    if (!s.fx_block) return;

    f32 sx = 0.0f, front = 0.0f;
    const bool has_stage = rs::entrance_stage(&sx, &front);
    const f32 sz = has_stage ? (front + 96.0f) : 680.0f;
    const f32 sy = has_stage ? std::max(rs::ground_here(sx, sz), 100.0f) : 110.0f;

    // Measure this arena's REAL walkable stage half-width & center from its walk map so stage pyro
    // never extends past the stage deck onto crowd seating (works cleanly for wide WWE '13 stages and
    // narrower Revenge / WCW Nitro / WM2000 / No Mercy / VPW2 stages alike).
    f32 stage_cx = sx;
    f32 stage_hw = 320.0f;
    {
        f32 smin = 0.0f, smax = 0.0f;
        if (has_stage && rs::walkable_x_span(sz, &smin, &smax)) {
            stage_cx = 0.5f * (smin + smax);
            stage_hw = std::clamp(0.5f * (smax - smin), 95.0f, 360.0f);
        }
    }

    // Helper: query real walkable ramp/aisle center & safe inner-edge half-width at any runway Z so
    // runway spark jets stay cleanly inside the guardrails and NEVER fire on top of crowd fans!
    auto ramp_span_at = [&](f32 rz, f32& out_cx, f32& out_hw, f32& out_y) {
        out_cx = stage_cx;
        out_hw = std::min(stage_hw * 0.62f, 195.0f);
        f32 rmin = 0.0f, rmax = 0.0f;
        if (has_stage && rs::walkable_x_span(rz, &rmin, &rmax)) {
            out_cx = 0.5f * (rmin + rmax);
            // Inset 12 units from the outermost walkable cell center so jets hug the ramp edge inside the crowd railing.
            out_hw = std::clamp(0.5f * (rmax - rmin) - 12.0f, 52.0f, 200.0f);
        }
        out_y = has_stage ? std::max(rs::ground_here(out_cx, rz), 20.0f) : 90.0f;
    };

    // Resolve the active arena's primary Titantron screen 3D box (both WWE '13/'12/folder W13A screens
    // and stock No Mercy ROM venues 0..9) so show-opening pyro NEVER spawns on top of a Titantron screen.
    float scr_min[3] = { 0.0f, 0.0f, 0.0f };
    float scr_max[3] = { 0.0f, 0.0f, 0.0f };
    bool has_screen = false;
    if (arcade_arenas_own_pieces()) {
        has_screen = arcade_view::arena_screen_box(scr_min, scr_max);
    }
    if (!has_screen) {
        struct StockTron { s16 venue, cx, cy, cz, hw, hh; };
        static constexpr StockTron kStockTrons[] = {
            { 0,    0,  710, 2695, 580, 260 }, // RAW IS WAR
            { 1,    0,  508, 2656, 512, 228 }, // NO MERCY
            { 2, -990,  450, 2434, 250, 150 }, // SMACKDOWN!
            { 3,    0, 1240, 2652, 360, 240 }, // KING OF THE RING
            { 7,  776,  200, 2380, 248, 140 }, // WRESTLEMANIA
            { 8,    0,  620, 2716, 300, 180 }, // BACKLASH
        };
        const int cur_v = static_cast<int>(static_cast<u8>(nm::venue()));
        for (const auto& st_tron : kStockTrons) {
            if (st_tron.venue == cur_v) {
                scr_min[0] = float(st_tron.cx - st_tron.hw);
                scr_max[0] = float(st_tron.cx + st_tron.hw);
                scr_min[1] = float(st_tron.cy - st_tron.hh);
                scr_max[1] = float(st_tron.cy + st_tron.hh);
                scr_min[2] = scr_max[2] = float(st_tron.cz);
                has_screen = true;
                break;
            }
        }
    }

    // Optional arena.json["pyro"] stage depth / width overrides
    bool pyro_has_off = false, pyro_has_z = false, pyro_has_w = false, pyro_has_h = false;
    float pyro_off[3] = { 0.0f, 0.0f, 0.0f };
    float pyro_z_ovr = 0.0f, pyro_w_ovr = 0.0f, pyro_h_ovr = 0.0f;
    float pyro_emitters_unused[4][3]{};
    int pyro_emitters_n = 0;
    const bool has_pyro_ovr = arcade_arenas_pyro_override(
        &pyro_has_off, pyro_off, &pyro_has_z, &pyro_z_ovr,
        &pyro_has_w, &pyro_w_ovr, &pyro_has_h, &pyro_h_ovr,
        pyro_emitters_unused, &pyro_emitters_n, 4);
    f32 pyro_sz = sz;
    f32 pyro_sy = sy;
    if (has_pyro_ovr) {
        if (pyro_has_z) pyro_sz = pyro_z_ovr;
        if (pyro_has_w && pyro_w_ovr > 80.0f) stage_hw = std::clamp(0.5f * pyro_w_ovr, 95.0f, 420.0f);
        if (pyro_has_h) pyro_sy = std::max(pyro_h_ovr, 40.0f);
        if (pyro_has_off) {
            stage_cx += pyro_off[0];
            pyro_sy  += pyro_off[1];
            pyro_sz  += pyro_off[2];
        }
    }
    if (has_screen && pyro_sz > scr_min[2] - 160.0f) {
        pyro_sz = std::max(front + 40.0f, scr_min[2] - 180.0f);
    }

    // Helper: ensure any stage or overhead truss emitter (including the full vertical apex of rising
    // aerial mortars such as sprite 4, which detonate ~480 units above their spawn point!) clears the
    // Titantron screen from the show-opening camera's line of sight (dive eye around (0, 560, 180)
    // looking toward +Z). Emitters that would start or detonate on the Titantron are either shifted
    // cleanly onto the left/right stage wings/trusses flanking the screen, or (for inner entrance
    // portal emitters) converted to low stage-deck fountains (sprite 10) that stay below the screen.
    auto clear_titantron = [&](f32& ex, f32& ey, f32& ez, u8& sprite, bool is_overhead, f32 extra_flank = 0.0f) {
        if (!has_screen) return;
        constexpr f32 kCamY = 560.0f;
        constexpr f32 kCamZ = 180.0f;
        const f32 scr_z = 0.5f * (scr_min[2] + scr_max[2]);
        if (scr_z <= kCamZ + 100.0f || ez <= kCamZ + 100.0f) return;
        const f32 t = std::clamp((scr_z - kCamZ) / (ez - kCamZ), 0.75f, 1.80f);
        // Check both spawn height and (for rising aerial mortars sprite 4 & 10) burst apex height!
        const bool is_aerial_mortar = (sprite == 4u || sprite == 10u);
        const f32 apex_y = is_aerial_mortar ? (ey + 480.0f) : (sprite == 9u) ? (ey + 160.0f) : ey;
        const f32 proj_x = ex * t;
        const f32 proj_y0 = kCamY + (ey - kCamY) * t;
        const f32 proj_y1 = kCamY + (apex_y - kCamY) * t;
        const f32 py_lo = std::min(proj_y0, proj_y1);
        const f32 py_hi = std::max(proj_y0, proj_y1);
        const f32 y_lo  = std::min(ey, apex_y);
        const f32 y_hi  = std::max(ey, apex_y);
        constexpr f32 kPadX = 64.0f;
        constexpr f32 kPadY = 56.0f;
        const bool hits_proj = (proj_x >= scr_min[0] - kPadX && proj_x <= scr_max[0] + kPadX &&
                                py_hi >= scr_min[1] - kPadY && py_lo <= scr_max[1] + kPadY);
        const bool hits_aabb = (ex >= scr_min[0] - kPadX && ex <= scr_max[0] + kPadX &&
                                y_hi >= scr_min[1] - kPadY && y_lo <= scr_max[1] + kPadY);
        if (!hits_proj && !hits_aabb) return;

        const f32 scr_cx = 0.5f * (scr_min[0] + scr_max[0]);
        const bool go_right = (ex >= scr_cx);

        if (is_overhead) {
            const f32 side_edge = go_right ? (scr_max[0] + 105.0f + extra_flank)
                                           : (scr_min[0] - 105.0f - extra_flank);
            const f32 flank_x = side_edge / t;
            if (std::fabs(flank_x - stage_cx) <= 760.0f) {
                ex = flank_x;
                ey = std::clamp(pyro_sy + 440.0f, pyro_sy + 360.0f, std::max(pyro_sy + 440.0f, scr_max[1] - 140.0f));
            } else {
                const f32 below_y = std::min(scr_min[1] - 75.0f, kCamY + (scr_min[1] - 75.0f - kCamY) / t);
                ey = std::clamp(below_y, pyro_sy + 20.0f, pyro_sy + 90.0f);
                ex = stage_cx + (go_right ? 1.0f : -1.0f) * std::max(stage_hw * 0.72f, 340.0f);
                if (sprite == 7u) sprite = 6u; // low vertical spark jet stays cleanly below the Titantron
            }
        } else if (is_aerial_mortar) {
            // Rising aerial mortar (sprite 4 / 10) whose +480 burst apex would explode on top of the Titantron:
            //   - Inner entrance-portal / inner-ramp pair: swap to a crisp low vertical spark jet (sprite 6,
            //     height ~200) so it erupts cleanly at stage-portal level well below the Titantron.
            //   - Outer stage-wing pair: shift cleanly outside the Titantron edges onto the stage flanks
            //     so the massive aerial bursts frame the left & right sides of the Titantron!
            const bool is_inner_portal = (std::fabs(ex - stage_cx) < stage_hw * 0.48f);
            const f32 side_edge = go_right ? (scr_max[0] + 150.0f + extra_flank)
                                           : (scr_min[0] - 150.0f - extra_flank);
            const f32 flank_x = side_edge / t;
            if (!is_inner_portal && std::fabs(flank_x - stage_cx) <= 820.0f) {
                ex = flank_x;
                ey = pyro_sy + 50.0f;
            } else {
                sprite = 6u; // crisp low vertical flame/spark jet (stays cleanly below the Titantron)
                ey = pyro_sy + 20.0f;
            }
            if (ez > scr_min[2] - 180.0f) {
                ez = std::max(front + 30.0f, scr_min[2] - 180.0f);
            }
        } else {
            // Stage-floor mortar/streak: clamp safely below screen bottom onto stage deck height.
            const f32 max_deck_y = std::min(scr_min[1] - 60.0f, kCamY + (scr_min[1] - 60.0f - kCamY) / t);
            if (max_deck_y >= pyro_sy + 20.0f) {
                ey = std::min(ey, max_deck_y);
            } else {
                ey = pyro_sy + 24.0f;
            }
            if (ez > scr_min[2] - 180.0f) {
                ez = std::max(front + 30.0f, scr_min[2] - 180.0f);
            }
        }
    };

    std::fprintf(stderr, "[show_open] pyro geometry: has_stage=%d sz=%.1f stage_cx=%.1f stage_hw=%.1f has_screen=%d scr_x=[%.0f,%.0f] scr_y=[%.0f,%.0f] scr_z=%.0f\n",
                 int(has_stage), pyro_sz, stage_cx, stage_hw, int(has_screen),
                 scr_min[0], scr_max[0], scr_min[1], scr_max[1], 0.5f * (scr_min[2] + scr_max[2]));

    struct Emitter { f32 x, y, z; u8 sprite; u8 group; u8 param; };
    Emitter list[20];
    int n = 0;
    auto add = [&](f32 x, f32 y, f32 z, u8 sprite, u8 group, u8 param = 0u, bool check_screen = false, bool is_overhead = false) {
        if (check_screen) clear_titantron(x, y, z, sprite, is_overhead);
        if (n < 20) list[n++] = { x, y, z, sprite, group, param };
    };

    if (!is_ppv) {
        // WM2000 Scene 8 (RAW is WAR / Sunday Night HeAT / WCW Nitro): 14 stage, truss & runway emitters!
        // Group 0 (sprite 4: inner stage mortar blasts)
        const f32 g0_dx = stage_hw * 0.36f;
        add(stage_cx - g0_dx, pyro_sy + 55.0f,  pyro_sz + 15.0f,  4u, 0u, 0u, true, false);
        add(stage_cx + g0_dx, pyro_sy + 55.0f,  pyro_sz + 15.0f,  4u, 0u, 0u, true, false);
        // Group 1 (sprite 9: symmetric outward-shooting outer stage pyro streaks cleanly inside the stage deck!)
        const f32 g1_dx = stage_hw * 0.72f;
        add(stage_cx - g1_dx, pyro_sy + 85.0f,  pyro_sz + 5.0f,   9u, 1u, 0u, true, false); // shoots left-up over stage
        add(stage_cx + g1_dx, pyro_sy + 85.0f,  pyro_sz + 5.0f,   9u, 1u, 1u, true, false); // shoots right-up over stage
        // Group 2 (sprite 4: mid-stage bursts)
        const f32 g2_dx = stage_hw * 0.58f;
        add(stage_cx - g2_dx, pyro_sy + 55.0f,  pyro_sz + 0.0f,   4u, 2u, 0u, true, false);
        add(stage_cx + g2_dx, pyro_sy + 55.0f,  pyro_sz + 0.0f,   4u, 2u, 0u, true, false);
        // Group 3 (sprite 6: 6 runway spark jets lining the real walkable aisle/ramp edges!)
        const f32 rz_offs[3] = { -110.0f, -240.0f, -370.0f };
        for (int r = 0; r < 3; r++) {
            const f32 rz = sz + rz_offs[r];
            f32 rcx = 0.0f, rhw = 0.0f, ry = 0.0f;
            ramp_span_at(rz, rcx, rhw, ry);
            add(rcx - rhw, ry + 20.0f, rz, 6u, 3u);
            add(rcx + rhw, ry + 20.0f, rz, 6u, 3u);
        }
        // Group 4 (sprite 7: overhead stage-truss spark waterfall, cleanly flanking any Titantron!)
        const f32 g4_dx = stage_hw * 0.38f;
        add(stage_cx - g4_dx, pyro_sy + 500.0f, pyro_sz + 25.0f,  7u, 4u, 0u, true, true);
        add(stage_cx + g4_dx, pyro_sy + 500.0f, pyro_sz + 25.0f,  7u, 4u, 0u, true, true);
    } else {
        // WM2000 Scenes 9..12 (PPVs): 16 stage mortars/fountains + all 4 ringposts!
        // Group 0 (sprite 4: main stage explosions)
        add(stage_cx - stage_hw * 0.32f, pyro_sy + 55.0f,  pyro_sz + 15.0f,  4u, 0u, 0u, true, false);
        add(stage_cx + stage_hw * 0.32f, pyro_sy + 55.0f,  pyro_sz + 15.0f,  4u, 0u, 0u, true, false);
        add(stage_cx - stage_hw * 0.60f, pyro_sy + 75.0f,  pyro_sz + 20.0f,  4u, 0u, 0u, true, false);
        add(stage_cx + stage_hw * 0.60f, pyro_sy + 75.0f,  pyro_sz + 20.0f,  4u, 0u, 0u, true, false);
        // Group 1 (sprite 9: symmetric outward-shooting outer stage pyro streaks cleanly inside the stage deck!)
        add(stage_cx - stage_hw * 0.74f, pyro_sy + 85.0f,  pyro_sz + 5.0f,   9u, 1u, 0u, true, false); // shoots left-up
        add(stage_cx + stage_hw * 0.74f, pyro_sy + 85.0f,  pyro_sz + 5.0f,   9u, 1u, 1u, true, false); // shoots right-up
        add(stage_cx - stage_hw * 0.62f, pyro_sy + 150.0f, pyro_sz + 15.0f,  9u, 1u, 0u, true, false); // upper left-up
        add(stage_cx + stage_hw * 0.62f, pyro_sy + 150.0f, pyro_sz + 15.0f,  9u, 1u, 1u, true, false); // upper right-up
        // Group 2 (sprite 10: inner ramp spark fountains + overhead cascade cleanly flanking any Titantron!)
        f32 rcx = 0.0f, rhw = 0.0f, ry = 0.0f;
        ramp_span_at(sz - 140.0f, rcx, rhw, ry);
        add(rcx - rhw, ry + 28.0f, sz - 140.0f, 10u, 2u, 0u, true, false);
        add(rcx + rhw, ry + 28.0f, sz - 140.0f, 10u, 2u, 0u, true, false);
        add(stage_cx - stage_hw * 0.38f, pyro_sy + 480.0f, pyro_sz + 20.0f,  7u,  2u, 0u, true, true);
        add(stage_cx + stage_hw * 0.38f, pyro_sy + 480.0f, pyro_sz + 20.0f,  7u,  2u, 0u, true, true);
        // Group 3 (sprite 3: diagonal ringpost flames A)
        add(+265.0f, 220.0f, +265.0f, 3u, 3u);
        add(-265.0f, 220.0f, -265.0f, 3u, 3u);
        // Group 4 (sprite 6: diagonal ringpost spark fountains B)
        add(+265.0f, 220.0f, -265.0f, 6u, 4u);
        add(-265.0f, 220.0f, +265.0f, 6u, 4u);
    }

    // Layout inside s.fx_block:
    //   +0x00: set_pair { u32 burst_list_ptr, u32 def_table_ptr } (8 bytes)
    //   +0x08: def_table[1] { u32 defs_ptr }                      (4 bytes, +4 pad)
    //   +0x10: burst_list[n + 1] (each 8 bytes: s16 x, s16 y, s16 z, s16 end_flag)
    //   +0x10 + (n+1)*8: defs[n] (each 4 bytes: u8 sprite, u8 group, u8 flags=0x20, u8 0)
    const u32 pair_at   = s.fx_block;
    const u32 deftab_at = pair_at + 8u;
    const u32 burst_at  = pair_at + 16u;
    const u32 defs_at   = burst_at + static_cast<u32>((n + 1) * 8);

    nm::ref<u32>(pair_at + 0u)   = burst_at;
    nm::ref<u32>(pair_at + 4u)   = deftab_at;
    nm::ref<u32>(deftab_at + 0u) = defs_at;

    for (int i = 0; i < n; i++) {
        const u32 b = burst_at + static_cast<u32>(i * 8);
        nm::ref<s16>(b + 0u) = clamp16(list[i].x);
        nm::ref<s16>(b + 2u) = clamp16(list[i].y);
        nm::ref<s16>(b + 4u) = clamp16(list[i].z);
        nm::ref<s16>(b + 6u) = 0;

        const u32 d = defs_at + static_cast<u32>(i * 4);
        nm::ref<u8>(d + 0u) = list[i].sprite;
        nm::ref<u8>(d + 1u) = list[i].group;
        nm::ref<u8>(d + 2u) = 0x20u; // group-triggered dormant until tfs_trigger_effect_group(group)!
        nm::ref<u8>(d + 3u) = list[i].param;
    }
    // End sentinel burst entry (end_flag = 1)
    const u32 end_b = burst_at + static_cast<u32>(n * 8);
    nm::ref<s16>(end_b + 0u) = 0;
    nm::ref<s16>(end_b + 2u) = 0;
    nm::ref<s16>(end_b + 4u) = 0;
    nm::ref<s16>(end_b + 6u) = 1;

    // Load into No Mercy's native 32-record effect pool (exact same protocol as entrance_effect_sets_full).
    native::eng_reset_effect_particles();
    nm::scene_effects_state() = 0;
    nm::effect_highest_flag7_group() = 0;
    nm::effect_group_set() = 1;
    nm::effect_colour_mode() = 0;
    nm::effect_record_count() = 0;
    nm::effect_group() = 0;

    s32 record = static_cast<s32>(nm::addr::superstar_select_step);
    record += native::ovl_add_effect_records_from_set(
        P<void>(pair_at), P<P<u8>>(static_cast<u32>(record)), 0, 0) * 0xF4;

    s32 record_count = nm::effect_record_count();
    if (record_count < 0x20) {
        u32 unused_addr = static_cast<u32>(record);
        do {
            const nm::view::EffectRecordView unused_rec(unused_addr);
            const u8 flags = unused_rec.bone_hidden_u();
            record_count += 1;
            unused_rec.bone_next() = P<void>(0u);
            unused_rec.bone_hidden_u() = static_cast<u8>(flags | 0x80u);
            unused_addr += 0xF4u;
        } while (record_count < 0x20);
    }
    if (nm::effects_flag() != 0) {
        native::core_prewarm_effect_particles();
    }
}

void finish_opening_handoff(ShowOpeningState& s) {
    if (s.custom_audio_playing) {
        arcade_media_stop_show_theme_native(0.45);
        s.custom_audio_playing = false;
    } else {
        native::media_play_song(0, 10, 0x50);
    }
    native::eng_reset_effect_particles();
    nm::scene_effects_state() = -1;
    nm::effect_group() = -1;

    // Restore No Mercy's original scene camera table before Wrestler 1's entrance begins!
    if (s.saved_cam_moves) {
        nm::menu_camera_moves() = P<s32>(s.saved_cam_moves);
        s.saved_cam_moves = 0;
    }
    const auto dirs = nm::ptr<s32>(nm::addr::menu_camera_path_directions);
    for (s32 i = 0; i < 6; ++i) dirs[i] = 0;
    native::cam_reset_shot_memory();
    native::cam_ease_light_colour(0x80, 0x80, 0x80, 0xFF);
    nm::screen_fade() = -0xFF;

    const bool to_cutscene = s.spec.handoff_to_cutscene;
    s.active = false;
    g_show_opening_active.store(false, std::memory_order_release);
    s.fading_out = false;
    s.tick = 0;
    s.prev_tick = -1;

    if (to_cutscene) {
        // Seamless hand-off straight into the show's opening promo/cutscene (gla_play_scene_script seq 0x29).
        nm::front_end_sequence() = 0x29;
        nm::save_screen_kind() = 0;
        nm::front_end_timer() = 0;
    } else {
        // Seamless hand-off straight into Wrestler 1's entrance in the already-loaded arena!
        native::brc_reset_entrance_sequence();
    }
}

} // namespace

namespace native {

void show_opening_arm(const ShowOpeningSpec& spec) {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    s.spec = spec;
    s.armed = true;
}

void show_opening_clear() {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    s.armed = false;
    if (s.active) {
        if (s.custom_audio_playing) {
            arcade_media_stop_show_theme_native(0.2);
            s.custom_audio_playing = false;
        }
        s.active = false;
        g_show_opening_active.store(false, std::memory_order_release);
    }
}

static bool is_wcw_show_or_arena(int32_t arena_choice, const std::string& show_name) {
    if (arena_choice >= 0) {
        if (const char* tag = ::arcade_choice_comm_tag_native(arena_choice)) {
            if (std::strcmp(tag, "@wcw") == 0) return true;
        }
    }
    std::string lo = show_name;
    for (char& ch : lo) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return lo.find("wcw") != std::string::npos || lo.find("nitro") != std::string::npos ||
           lo.find("thunder") != std::string::npos || lo.find("starrcade") != std::string::npos ||
           lo.find("havoc") != std::string::npos || lo.find("bash at the beach") != std::string::npos ||
           lo.find("souled out") != std::string::npos || lo.find("superbrawl") != std::string::npos ||
           lo.find("fall brawl") != std::string::npos || lo.find("spring stampede") != std::string::npos ||
           lo.find("uncensored") != std::string::npos || lo.find("slamboree") != std::string::npos ||
           lo.find("great american bash") != std::string::npos || lo.find("road wild") != std::string::npos ||
           lo.find("hog wild") != std::string::npos || lo.find("mayhem") != std::string::npos ||
           lo.find("world war 3") != std::string::npos || lo.find("clash of the champions") != std::string::npos;
}

bool show_opening_is_active() {
    return g_show_opening_active.load(std::memory_order_acquire);
}

bool show_opening_try_begin(int venue) {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    if (!s.armed) return false;
    s.armed = false;

    const u32 cam_tab = ensure_show_camera_table(s);
    if (!cam_tab) return false;

    // When running ahead of a show-opening promo (from gla_play_scene_script seq 0x29), build the
    // show's 3D ring arena first so camera, stage geometry, and pyro emitters all target the live arena.
    if (s.spec.handoff_to_cutscene) {
        native::arena_scene_entry(venue);
        nm::built_stage() = static_cast<u8>(venue);
        nm::scene_stage() = static_cast<u8>(venue);
        nm::stage_pending() = 0;
        nm::intro_set() = 0;
    }

    // Ensure full 3D arena is visible and all actors stay hidden off-stage during the broadcast open!
    native::scene_show_arena(1);
    native::close_scene_show(0);
    nm::actor_mode_3() = -4;
    nm::actor_mode_2() = -4;
    nm::actor_mode_1() = -4;
    nm::actor_modes()  = -4;
    nm::actor_mode()   = -4;
    native::ovl_set_entrance_cast(0xF8);

    // Save current camera move table & launch WM2000's exact 2->3 rafter-to-stage camera dive!
    s.saved_cam_moves = static_cast<P<s32>>(nm::menu_camera_moves()).a;
    nm::menu_camera_moves() = P<s32>(cam_tab);
    const auto dirs = nm::ptr<s32>(nm::addr::menu_camera_path_directions);
    for (s32 i = 0; i < 6; ++i) dirs[i] = 0;
    native::cam_start_menu_move(kShowFromPage, kShowToPage);

    // Build & load WM2000's 5-group 3D pyro emitter set onto this arena's stage & ringposts!
    build_and_load_show_pyro(s, s.spec.is_ppv);

    // Dim arena house lights to dark (16, 16, 16) just like WM2000 OVL 0 0x800FC4BC!
    native::cam_ease_light_colour(16, 16, 16, 0xFF);
    nm::screen_fade() = -0xFF;

    // QA10 Item 14: All WCW-branded show intros in Career Mode & Custom Story Mode MUST use the
    // Monday Nitro theme, never falling through to WWF RAW IS WAR (0x29)!
    const int32_t resolve_choice = (s.spec.arena_choice >= 0) ? s.spec.arena_choice : static_cast<int32_t>(venue);
    if (is_wcw_show_or_arena(resolve_choice, s.spec.show_name)) {
        if (s.spec.theme_key.empty() || s.spec.theme_key == "raw" || s.spec.theme_key == "ppv" ||
            s.spec.theme_key == "wcw" || s.spec.theme_key == "wcw_ppv") {
            s.spec.theme_key = "nitro";
        }
    }

    // Play show opening theme:
    //   1. User custom override / era-authentic WWE '13 stereo (Royal Rumble "No Chance in Hell", WCW Nitro) /
    //      WM2000 ROM (Sunday Night HeAT) / Revenge ROM (WCW Nitro fallback) via arcade_media_play_show_theme_native().
    //   2. Built-in native WWF No Mercy ROM song: 0x29 = authentic Attitude Era RAW IS WAR ("Thorn in Your Eye"),
    //      0x22 = "No Chance in Hell" (Royal Rumble fallback if WWE '13 & WM2000 are absent).
    // QA-20: Silence any lingering N64 menu/BGM audio FIRST (before starting the host show theme)
    // so tron_music_stop / music_off can never tear down wwe13_nitro.ogg / wm2000_heat.wav!
    native::media_play_song(0, 2, 0x50);
    native::orig_stop_music(2);
    s.custom_audio_playing = arcade_media_play_show_theme_native(s.spec.theme_key.c_str());
    if (!s.custom_audio_playing) {
        // Reset fade counter so media_play_song starts No Mercy's built-in song immediately on frame 1!
        nm::ref<s16>(nm::addr::bgm_fade_counter) = -1;
        nm::ref<u16>(nm::addr::bgm_current_song) = 0xFFFFu;
        const s32 nm_song = (s.spec.theme_key == "rumble") ? 0x22 : 0x29;
        native::media_play_song(nm_song, 2, 0x50);
    }
    native::crowd_cue(0);

    s.active = true;
    g_show_opening_active.store(true, std::memory_order_release);
    s.fading_out = false;
    s.tick = 0;
    s.prev_tick = -1;
    s.lights_up_started = 0;

    // Resolve authentic per-arena TV show-opening LIVE! lower-third banner once (zero per-frame I/O).
    const int32_t choice = (s.spec.arena_choice >= 0) ? s.spec.arena_choice : static_cast<int32_t>(venue);
    s.banner_path = arcade_choice_hd_show_banner_path(choice);

    // Refresh microsecond clock right after heavy arena/crowd/pyro loading so frame 1's dt is ~2 ticks (not 100+ ticks!),
    // preventing both cam_step_menu() and show_opening_tick() from skipping the beginning of the rafter dive!
    native::rom_read_microsecond_clock_native();
    nm::front_end_frame_ticks() = 2;

    std::fprintf(stderr, "[show_open] started WM2000 broadcast open: '%s' (%s, venue %d, choice %d, theme '%s', wav=%d, banner=%d)\n",
                 s.spec.show_name.c_str(), s.spec.is_ppv ? "PPV" : "TV", venue, choice,
                 s.spec.theme_key.c_str(), int(s.custom_audio_playing),
                 int(!s.banner_path.empty()));
    return true;
}

void show_opening_tick() {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    if (!s.active) {
        native::brc_reset_entrance_sequence();
        return;
    }

    // Keep actors off-stage while broadcast open runs.
    nm::actor_mode_3() = -4;
    nm::actor_mode_2() = -4;
    nm::actor_mode_1() = -4;
    nm::actor_modes()  = -4;
    nm::actor_mode()   = -4;

    const s32 dt = std::clamp<s32>(nm::front_end_frame_ticks(), 1, 4);
    const s32 prev = s.prev_tick;
    const s32 cur  = s.tick;
    s.prev_tick = cur;
    s.tick += dt;

    // Allow player to skip cleanly with Start (0x1000) or A (0x8000) after 0.6s grace.
    if (!s.fading_out && cur >= kSkipEarliestTick) {
        const u16 pad = static_cast<u16>(nm::pad_pressed());
        if ((pad & 0x9000u) != 0u || arcade_key_down_native(40 /*Return*/) != 0) {
            s.fading_out = true;
            if (s.custom_audio_playing) arcade_media_stop_show_theme_native(0.35);
        }
    }

    if (s.fading_out || cur >= kFadeOutStartTick) {
        if (!s.fading_out && s.custom_audio_playing) {
            arcade_media_stop_show_theme_native(0.45);
        }
        s.fading_out = true;
        if (!s.custom_audio_playing) {
            native::media_play_song(0, 14, 0x50);
        }
        if (native::chs_step_fade_toward(-0xFF, 0x18) == 0 || cur >= kOpeningDurationTicks + 30) {
            finish_opening_handoff(s);
        }
        return;
    }

    // Drive No Mercy's per-frame media_play_song state machine so built-in RAW IS WAR (0x29) / Rumble (0x22)
    // starts immediately once prior menu music finishes stopping (media_play_song is a no-op once playing).
    if (!s.custom_audio_playing) {
        const s32 nm_song = (s.spec.theme_key == "rumble") ? 0x22 : 0x29;
        native::media_play_song(nm_song, 2, 0x50);
    }

    // Smooth fade-in from black at the start of the broadcast!
    if (nm::screen_fade() < 0) {
        (void)native::chs_step_fade_toward(0, 0x10);
    }

    // Check WM2000's exact timed pyro barrage cues (100..320 every 20 ticks).
    // Note: No Mercy's native effect sprites (kinds 3, 4, 6, 9, 10) already call cam_add_light_colour()
    // internally when they burst, so we do NOT double-add huge light pulses here (which would blow out
    // stock No Mercy / WM2000 arenas past 0x80 into whiteout!).
    const PyroCue* cues = s.spec.is_ppv ? kPpvPyroCues : kTvPyroCues;
    const size_t n_cues = s.spec.is_ppv ? std::size(kPpvPyroCues) : std::size(kTvPyroCues);
    for (size_t i = 0; i < n_cues; i++) {
        if (cues[i].tick > prev && cues[i].tick <= cur) {
            const u8 mask = cues[i].group_mask;
            for (int g = 0; g < 5; g++) {
                if (mask & (1u << g)) {
                    native::tfs_trigger_effect_group(g);
                }
            }
        }
    }

    // Clamp native sprite light-colour bursts so multi-group PPV pyro (e.g. ALL-5-GROUPS finale +
    // Kane ringpost flames) creates crisp fiery arena flashes without pegging channels at 255 whiteout
    // or monochrome red haze on stock No Mercy / WM2000 arenas!
    {
        const auto ch = nm::ptr<u16>(nm::addr::light_colour_red);
        const u16 max_peak = (cur < kLightsUpTick) ? 136u : 148u;
        for (s32 i = 0; i < 3; ++i) {
            if (ch[i] > max_peak) ch[i] = max_peak;
        }
        // Keep fiery red flashes warm amber-orange rather than solid monochrome crimson wash.
        if (ch[0] > ch[1] + 44u) ch[1] = static_cast<u16>(ch[0] - 44u);
        if (ch[0] > ch[2] + 68u) ch[2] = static_cast<u16>(ch[0] - 68u);
    }

    // WM2000 Lighting Choreography:
    //   ticks 0..319: hold moody dark arena (18, 18, 18) with fast decay (step=12) between pyro flashes!
    //   ticks 320+:   decay any over-0x80 finale flash quickly, while easing dark house lights UP at WM2000's exact step=2!
    if (cur < kLightsUpTick) {
        native::cam_ease_light_colour(18, 18, 18, 12);
    } else {
        if (!s.lights_up_started) {
            s.lights_up_started = 1;
            native::crowd_cue(0);
        }
        const auto ch = nm::ptr<u16>(nm::addr::light_colour_red);
        for (s32 i = 0; i < 3; ++i) {
            if (ch[i] > 0x80u) {
                ch[i] = (ch[i] > 0x8Cu) ? static_cast<u16>(ch[i] - 12u) : 0x80u;
            }
        }
        native::cam_ease_light_colour(0x80, 0x80, 0x80, 2);
    }
}

void show_opening_draw_overlay(career_ui::Canvas& c) {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    if (!s.active) return;

    const s32 t = s.tick;

    // Authentic TV Show-Opening "LIVE!" Lower-Third Banner (bottom-left, ticks 140..700).
    if (t < 140 || t > 700) return;

    float alpha = 1.0f;
    if (t < 180)      alpha = float(t - 140) / 40.0f;
    else if (t > 655) alpha = float(700 - t) / 45.0f;
    alpha = std::clamp(alpha, 0.0f, 1.0f);
    if (alpha <= 0.02f) return;

    auto with_a = [&](uint32_t col, float mul = 1.0f) -> uint32_t {
        const uint32_t orig_a = col & 0xFFu;
        const uint32_t na = static_cast<uint32_t>(std::clamp(float(orig_a) * alpha * mul, 0.0f, 255.0f));
        return (col & 0xFFFFFF00u) | na;
    };

    const float inv = 1.0f - alpha;
    const float slide = (inv * inv * inv) * 48.0f; // smooth cubic ease-out slide-in

    if (!s.banner_path.empty()) {
        // Exact 768x160 (4.8:1) authentic Attitude Era / WM2000 / No Mercy / WCW broadcast lower-third!
        const float bx = 56.0f - slide;
        const float by = 540.0f;
        const float bw = 596.0f;
        const float bh = 124.0f;
        c.image(s.banner_path, bx, by, bw, bh, alpha, false, false);

        // Season date / PPV event line cleanly centered inside the lower subtitle strip (y=114..156 of 160).
        const uint32_t sub_col = s.spec.is_ppv ? kColGold : kColWhite;
        c.text(s.spec.subtitle, bx + bw * 0.5f, by + 95.0f, 15.0f, with_a(sub_col), 1, bw - 128.0f, true);
    } else {
        // Clean programmatic fallback if no arena graphics exist on disk yet.
        const float bx = 64.0f - slide;
        const float by = 548.0f;
        const float bw = 620.0f;
        const float bh = 104.0f;

        c.grad_rect(bx, by, bw, bh, with_a(kColDarkTop), with_a(kColDarkBot));
        c.fill_rect(bx, by, 10.0f, bh, with_a(s.spec.is_ppv ? kColGold : kColCrimson));
        c.fill_rect(bx, by, bw, 3.0f, with_a(kColGold));
        c.fill_rect(bx, by + bh - 3.0f, bw, 3.0f, with_a(s.spec.is_ppv ? kColGold : kColCrimson));

        const std::string tag = s.spec.is_ppv ? "WWF PAY-PER-VIEW  //  LIVE" : "WWF ATTITUDE ERA  //  LIVE TONIGHT";
        c.text(tag, bx + 26.0f, by + 12.0f, 13.0f, with_a(kColGold), 0, bw - 44.0f);
        c.text(s.spec.show_name, bx + 26.0f, by + 32.0f, 34.0f, with_a(kColWhite), 0, bw - 44.0f);
        c.text(s.spec.subtitle, bx + 26.0f, by + 74.0f, 15.0f, with_a(kColSilver), 0, bw - 44.0f);
    }

    // Subtle bottom-right skip hint (no copyright bug during the show opening).
    c.text("[START / A] SKIP INTRO", 1232.0f, 678.0f, 13.0f, with_a(0xD8E0F0B8u), 2);
}

} // namespace native
