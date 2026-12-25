#pragma once
// [xplat 2026-11-12] What the display-list reader (arcade_view.cpp) and a picture backend (arcade_view_d3d12.cpp, arcade_view_vulkan.cpp,
// arcade_view_none.cpp) share: the frame the reader builds, and the few file-level variables the two halves have always talked through
// (before the split they were `static` in one file; now they are defined in arcade_view.cpp and declared here). Nothing was renamed.
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <vector>

namespace arcade_view {

// Short names for the structs below.
typedef uint32_t u32; typedef uint8_t u8;
struct V { float x, y, z, px, py, pz, s, t; u8 r, g, b, a; u32 xf; float nx = 0.0f, ny = 0.0f, nz = 0.0f; };   // (x y z: the point as the object has it this update; px py pz: last update's. xf: which matrix; nx ny nz: optional normal for Enhanced mode)
// Per-seat GPU instance data for 3D instanced crowd fans (48 bytes; vertex slot 1 on D3D12, set 0 binding 3 on Vulkan).
struct CrowdInst {
    float x, y, z, yaw;             // WWE '13 arena seat position + facing yaw (radians)
    float sxz, sy, foot_y, k_s;     // per-seat width/height jitter, sole Y anchor, WWE '13 -> No Mercy world scale
    u32 tint_rgba;                  // arena/entrance light tint RGB + recolor enable (A: 0 or 255)
    u32 shirt_rgba;                 // per-seat shader recolor RGB for region 1 (plain upper)
    u32 hair_rgba;                  // per-seat shader recolor RGB for region 2 (hair)
    u32 pants_rgba;                 // per-seat shader recolor RGB for region 3 (plain lower)
};
static_assert(sizeof(CrowdInst) == 48, "CrowdInst must be 48 bytes");
struct DrawCB { float uv[4]; float vp[4]; float prim[4]; float env[4]; int comb[16]; float zx[4]; float mat[4]; };    // (vp: clip to the target, as its viewport has it. comb: the combiner's two cycles. zx: alpha clip & see-through pull. mat: Enhanced mode {kind, roughness, metallic, emissive})
struct Draw { int tex; u32 start, count; u8 zmode; u8 cull; bool point; u8 cms, cmt; u8 target; float sc[4]; DrawCB cb; u32 rm_l = 0, rm_h = 0, geom = 0; u8 add = 0; u32 inst_start = 0, inst_count = 0; };     // (inst_count > 0: GPU-instanced 3D crowd draw reading CrowdInst[inst_start .. inst_start + inst_count))
struct NewTex { int id; u32 w, h; std::vector<u8> rgba; bool mips = true; };     // (mips: its smaller versions made and sampled; false: one level, as GX samples a
                                                                                  //  texture whose max LOD is 0 -- a WWE '13 arena's pictures)
// A matrix taken apart so it can be blended: a turn, a stretch, a place. (A straight line between two matrices would shrink whatever's turning)
struct Dec { float q[4]; float s[6]; float t[3]; float sign; };
// (kind 0: direct, no world matrix. kind 1: a decomposed world matrix blended a->b, then target's camera.
//  kind 2: static decomposed world matrix (direct clip + b world). kind 3: direct clip + direct_w affine world matrix
//  when take_apart failed on shear/flatness so Enhanced lighting never loses world-space coordinates.
//  key: what it belongs to (0: nothing known); why: how its world matrix came out: 0 taken apart, 1 not affine, 2 flat, 3 unchanged
//  on the screen, 4 no camera to take it from)
struct Xf { Dec a, b; float direct[16]; float direct_w[16]; u8 target; u8 kind; uint64_t key = 0; u8 why = 0; };
// A camera as a frame carries it: whether one was found (valid), whether it is moving, and its matrices.
// Then the frame itself: one game update as the reader hands it to the backend -- its matrices, cameras, points,
// indices and draws, the textures new with it (fresh) and those no longer used (dead).
// Optional per-arena Enhanced-mode lighting overrides (from arenas/<folder>/lighting.json
// or arena.json["lighting"]). Defaults produce balanced broadcast stadium lighting.
struct ArenaLighting {
    float key_dir[3]     = { 0.32f, 0.85f, 0.41f };
    float key_color[3]   = { 0.95f, 0.92f, 0.88f };
    float fill_color[3]  = { 0.45f, 0.50f, 0.62f };
    float haze_color[3]  = { 0.004f, 0.005f, 0.009f };
    float haze_strength  = 0.04f;
    float spot_inner     = 1.10f;
    float spot_outer     = 0.84f;
    float bloom_thresh   = 1.22f;
    float bloom_strength = 0.30f;
    float exposure       = 1.12f;
    float saturation     = 1.06f;
    float shadow_dark    = 0.42f;
    float shadow_soft    = 3.20f;
    float stage_accent[3]= { 0.85f, 0.28f, 0.22f };
    float bounce_strength= 0.26f;
};
// Optional per-wrestler Enhanced-mode material overrides (from wrestlers/<folder>/materials.json).
struct WrestlerMaterial {
    float roughness = 0.48f;
    float metallic  = 0.08f;
    float rim       = 1.00f;
    float emissive  = 0.00f;
};
struct Cam { bool valid = false, moving = false; Dec va{}, vb{}; float pa[16] = {}, pb[16] = {}, vp[16] = {}; };
struct Frame { std::vector<Xf> xf; Cam cam[2]; bool snap = false; std::vector<V> v; std::vector<u32> idx; std::vector<CrowdInst> crowd_insts; std::vector<Draw> draws; std::vector<NewTex> fresh; std::vector<int> dead; bool in_match = false; bool is_backstage = false; bool uses_screen = false; std::vector<u32> video; int swaps = -1;
               float eye[3] = { 0.0f, 320.0f, -680.0f }; float ent_light[3] = { 1.0f, 1.0f, 1.0f }; bool has_eye = false; int last_3d_draw = -1; ArenaLighting lighting{};
               float tron_bounce[4] = { 0.0f, 0.0f, 0.0f, 0.0f }; float tron_pos[3] = { 0.0f, 320.0f, 720.0f }; float sweat_level = 0.0f;
               uint64_t serial = 0, vi = 0, vi_prev = 0, vi_hand = 0, t_begin = 0, t_begin_prev = 0, t_hand = 0; double w_vi = 0, w_vi_prev = 0;
               uint32_t loads_keyed = 0, loads_matched = 0, verts_unmatched = 0, loads_plain = 0, verts_plain = 0; uint32_t scene = 0; };     // ([visual 2026-11-19] the trace: points loaded with an owner, how many found last update's to blend from; and without one)   // (video: the Titantron's picture as it is in memory, when no camera pass draws it)
// ([visual 2026-11-19] serial: the updates handed over, counted. vi: the game's retraces when this update was begun, vi_prev the last
//  one's, vi_hand when it was handed over; t_begin, t_begin_prev, t_hand: the same moments on arcade::platform::ticks(). w_vi, w_vi_prev:
//  when the retraces vi and vi_prev came, on clock_ms's clock -- the game's own even beat, 1/60 s each, whatever its thread was doing)
double clock_ms(uint64_t ticks);            // (arcade::platform::ticks() in ms, from a fixed start)
// ---- [visual 2026-11-19] Smooth Motion's clock (WCW_NATIVE_PACE; the backends) --------------------------------------------------
// A picture shows the game as it was a fixed while ago (lag): the update in hand blended by where that moment falls between the
// retraces its last update and it were begun at, and the next update taken when that moment has passed the one in hand. Before,
// the blend ran from when the picture's thread happened to find each update -- once a picture, so up to a picture late, and later
// still behind a slow picture -- and each update's arrival restarted it: a man walking moved in uneven steps.
struct Pace {
    double lag = -1.0;          // (ms: how far behind the clock the pictures show the game; -1 none yet)
    double shown = -1e300;      // (the game's moment last shown: it never goes back)
    bool due(const Frame& cur, bool have, const Frame& next, double now) const;    // (the next update to be taken now)
    void took(const Frame& f, double refresh_ms, double now);                      // (it was: the lag kept to what its hand-over needed)
    float k(const Frame& f, double now);                                           // (the blend for a picture made at now)
};

constexpr int HD_MEN = 16;     // (the full-detail men: the wrestler folders' own (no2k15: none built in now). The descriptor keeps the number in 4 bits. Each has six pictures, so texture numbers below HD_MEN x 6 are theirs: man x 6 + which)
extern int mode_;                                                          // (WCW_NATIVE_VIEW: 3 = the game's own renderer)
extern std::atomic<void*> target_hwnd;                                     // (exact native HWND from create_window, avoids EnumWindows race)
extern std::atomic<uint32_t> screen_hz;                                    // (the screen's rate, kept by the backend's thread)
extern std::atomic<int> pic_window, pic_shape, pic_smooth, pic_limit, pic_crt, pic_hdr, pic_graphics;     // (the operator menu's PICTURE page; pic_graphics: 0 Classic, 1 Enhanced)
extern const float SHAPES[6];
// [qa12x 2026-11-17] The tests' "draw only what's captured" (WCW_QA_DRAW_EVERY=<game seconds>, qa.ps1 -DrawShots): one picture
// for each that many seconds of the game's own pictures and no others. 0: off, every frame drawn as always (players never set it).
// (a frame's "swaps": the game's pictures made when it was handed over, 30 a second of its clock: the shot's name)
double qa_draw_every();
inline int env_int(const char* k, int fallback) { const char* e = getenv(k); return e && e[0] ? atoi(e) : fallback; }
extern std::mutex mtx_;                                                    // (guards the hand-over:)
extern Frame ready_; extern bool have_ready_;                              // (the finished frame, waiting for the backend to take it)
inline void mul4(const float* a, const float* b, float* o) { for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) { float s = 0; for (int k = 0; k < 4; k++) s += a[r * 4 + k] * b[k * 4 + c]; o[r * 4 + c] = s; } }       // (matrix maths the backend uses to blend each picture: inline, as it was inlined in the one file)
// The matrix between a and b at blend k, put back together into o (16 floats).
void put_together(const Dec& a, const Dec& b, float k, float* o);
int world_depth_on();
extern std::atomic<uint64_t> depth_draws_[4];                              // (the [view] log line's counters)
extern std::atomic<uint64_t> see_pulled_, see_kept_;                     // [selbg 2026-11-20] (see-through draws pulled / not: the camera's projection or another)
extern std::atomic<uint64_t> cuts_, xf_world_, xf_direct_, xf_matched_, cam_lost_, read_ns_, read_n_;
extern std::atomic<float> worst_key_, worst_move_, worst_turn_;

// ---- [visual 2026-11-19] the picture trace: measuring what the pictures show, one after another --------------------------------
// WCW_VIEW_TRACE=<file>: a CSV row for each picture drawn -- when, which update and how far between it and the last, the Titantron's
// picture, the shadows' parts and how many of their samples passed the depth test -- and with WCW_VIEW_TRACE_XF=1 each man's and
// shadow's part's place on the screen. Unset (players): nothing is written and nothing is worked out for it.
FILE* trace_out();
double trace_ms(uint64_t ticks);            // (arcade::platform::ticks() since the trace began, in ms)
// WCW_VIEW_TRACE_XF=1: the parts' places on the screen are traced too.
bool trace_xf();
int trace_class(uint64_t key);              // (1: a matrix with an owner the trace follows -- a fixed quarter of them, by the owner's address -- else 0)
bool trace_shadow(const Draw& d);           // (a shadow's draw: see-through, the game's dark shadow colour)
bool trace_shot_wanted();                   // (a picture where the Titantron came out black: kept, WCW_VIEW_TRACE_SHOTS of them)
bool qa_shot_screen_wanted();               // [menus 2026-11-29] (a test's shots only on the menu screens WCW_QA_SHOT_SCREENS lists: "7,2"; unset, every one)
// ---- [visual 2026-11-19] the playtest fixes, each with its old way kept to compare against (WCW_NATIVE_<name>=0) ----------------------
int tron_keep_on();     // the Titantron's live picture kept over an update that brought no camera pass (old: cleared to black)
int pace_on();          // Smooth Motion's blend timed by when the game made each update (old: by when the picture's thread found it)

// Direct in-process QA screenshot handoff (zero file-polling lag; works on both D3D12 and Vulkan).
std::string take_requested_shot();
void finish_requested_shot();

} // namespace arcade_view

// Free-function entry points callable from native C++ QA drivers without pulling in arcade_view_shared.h.
void arcade_view_request_shot(const std::string& path);
bool arcade_view_shot_pending();
