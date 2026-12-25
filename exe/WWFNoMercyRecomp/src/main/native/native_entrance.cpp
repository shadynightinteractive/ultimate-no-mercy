// native_entrance.cpp -- the entrances, natively (wwe13crowd step 11, 2026-12-02): the step picker, and the close shots in the full
// arena.
//
// THE STEP PICKER. func_80109F88 (ovl_b, pick_entrance_step) picks each entrant's next sub-step -- the light, the wide shot, the
// full-screen video, the close shot, the walk -- and sets it up. Until this step the mod ran an edited copy of its MIPS
// (mod/gen/patches.py: the close shot's byte from the arena's own table, and its test of the video step through logic.c's
// entrance_video_step). It is a whole native override ("tier": "native", tools/lift/native_overrides.json): our own copy of its
// proved converted text (native_entrance_copies.inc, written by tools/lift/entrance_native_copies.py), changed only where the
// mod's edits changed it, and for the full-arena close shot below:
//   - the video step's test asks the game's func_8010C998 entry for the entering Superstar's video, as the game does. The mod
//     still answers that entry (its RECOMP_PATCH: media.c's media_video_select, which knows the videos past the game's and picks
//     the arena's Titantron screen's), so the video is picked either way; video_step_answer turns the answer into "none" with
//     FULL SCREEN TITANTRONS off, and the game goes straight on to the stage step and sets it up with its own code (the walk
//     paths with it: a valet on her own path beside and behind her man), as it does for a Superstar with no video. The option
//     is read from the mod's settings at the step (F2 writes them when it saves; an unsaved change is put back when F2 closes);
//   - the close shot's byte (0x80106518) from the arena's own table: arena.c's arena_close_tab, told with the arena's other
//     variables (native_arena_build.cpp), 0x801257B8 -- the game's -- for the game's own arenas. (No code reads that word.)
//
// THE CLOSE SHOTS IN THE FULL ARENA. The game shows each entrant's close shot (sub-step 3: he steps out, the camera on one of five
// shots, the sparks) in a separate close scene -- a small stage set, "scene venue + 10", built over the ring arena at the
// entrances' start (run_entrance_step step 1: switch_venue_scene(venue + 10)) and shown instead of the arena for the shot. Its
// data -- the entrant's paths (0x8012E038), the camera's five shots (ovl_b's camera moves 0x80124148, page 1 to 4..9) and the
// close scene's effect sets (0x80132CC0[venue + 10]) -- are in the close scene's own frame: the entrant starts at (0, -128) and
// walks toward -z, the camera in front of him, the deck at height 0. The arena's own stage is the same thing at its place (No
// Mercy's own data says so: the arena's stage set of effects goes into the close scene moved 2600 along z, its height dropped).
// Where the arena has a stage -- its ring-and-stage map (native_ringstage.cpp: every arena with a stage has one; the ring alone
// has none) -- the close shot is now played in the arena itself:
//   - entrances_begin (step 1): the close scene is not built. The close shot's frame is placed on the arena's stage: its pose
//     point (the entrant's path's second stop, (0, -512)) FRONT_IN behind the stage's front, at the arena's arrival line (x),
//     at the stage's height there (the map's ground). The close shot's data are made for that frame, as the arena's own: the
//     camera moves (our own copy of ovl_b's table, every move's place moved into the frame), the scene paths (our own copy,
//     moved), and the arena's effect table (our own copy, its close sets moved).
//   - the close shot (pick_entrance_step sub-step 3, to the next step picked): the arena stays shown and the close scene isn't
//     shown (close_shot_shown); the camera's table of moves (menu_camera_moves) is the frame's, so every move the close shot
//     starts -- its five shots, the stage phases' -- is placed on the stage; the game's is put back as the step ends;
//     the effect sets are the frame's (close_shot_effects -> entrance_effect_sets_full: the close sets at the stage, the stage's
//     own set where it stands); the scene paths read are the frame's (scene_path_point) until the next step; the men on them
//     are posed on the arena's ground (scene_actor_frame: the pose and the shadow lifted by the ground under him, as a man in a
//     match is -- native_ringstage.cpp; scene_look_point: the camera looks at him there).
//   - an entrance without a stage in the arena (the ring alone), or one that starts on a story's close stage, is the game's own,
//     close scene and all.
// The game's own camera code frames the arena; nothing is drawn over the arena and nothing of it is hidden.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <variant>
#include <vector>
#include "json/json.hpp"
#include "librecomp/game.hpp"
#include "native_direct_call.h"
#include "native_story_scene_slots.h"
#include "nm_globals.h"
#include "librecomp/helpers.hpp"
#include "librecomp/mods.hpp"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_show_opening.h"
#include "nm_views.h"

bool arcade_arenas_own_pieces(); // (arcade_arenas.cpp: the folder arena in play draws its own set and crowd)
bool arcade_arenas_no_stage();
bool arcade_arenas_entrance_start(float* x, float* z);
const nlohmann::json* arcade_arenas_walk_in_play();   // (arcade_arenas.cpp: ring-only arena without stage / close-up scene)
bool arcade_arenas_pyro_override(bool* has_offset, float offset_out[3],
                                 bool* has_z, float* z_out,
                                 bool* has_width, float* width_out,
                                 bool* has_height, float* height_out,
                                 float (*emitters_out)[3], int* emitters_count, int max_emitters);
bool arcade_media_has_pre_entrance(int wrestler_id);
bool arcade_media_start_pre_entrance(int wrestler_id);
void arcade_media_stop_pre_entrance();
bool arcade_media_pre_entrance_active();
bool arcade_media_pre_entrance_finished();
u32 arena_close_tab_now();       // (native_arena_build.cpp: arena.c's arena_close_tab as it is now, 0 before it told)
u32 arena_fx_tab_now();          // (native_arena_build.cpp: the arena's entrance effect sets' table as it is now, 0 before it told)
uint32_t arcade_packs_native_block(uint32_t bytes);   // (arcade_packs.cpp: game memory of the exe's own)
namespace rs {                   // (native_ringstage.cpp: the arena's ring-and-stage map)
bool entrance_stage(f32* x, f32* front);
bool entrance_stage_bounds(f32* x, f32* front, f32* arrive_z);
bool walkable_x_span(f32 z, f32* out_min_x, f32* out_max_x);
f32 ground_here(f32 x, f32 z);
}
#include "native_fullent_plan.h"
namespace fullent {              // (native_entrances.cpp: Full Continuous Entrances)
bool enabled();
bool ramp_lift_active();
bool skip_ring_walk_steps();
bool skip_to_in_ring_intro();
bool skip_no_stage_substep(s32 sub);
bool skip_tag_odd_entrant(s32 entrant);
bool tag_partner_together(s32 entrant);
void on_entrances_begin();
void on_entrances_end();
void on_step_picked(s32 step, s32 sub, s32 entrant);
bool run_step_pre(s32 step);
void run_step_post(s32 step);
s32 step_ramp_nameplate(s32 entering_entrant);
}
namespace native { void entrance_effect_sets_full(s32 arg0, s32 arg1, s32 arg2); }

namespace ent {
namespace {

const bool qa = std::getenv("WCW_QA_STATE") != nullptr;

// the mod's option, as the mod keeps it (mod.toml "titantron", F2 > FULL SCREEN TITANTRONS: a Bool, off by default)
bool setting(const char* key) {
    const recomp::config::ConfigValueVariant v = recomp::mods::get_mod_config_value("nomercy_arcade", key);
    if (const bool* b = std::get_if<bool>(&v)) return *b;
    if (const uint32_t* u = std::get_if<uint32_t>(&v)) return *u != 0;
    if (const double* d = std::get_if<double>(&v)) return *d != 0.0;
    return false;
}

static_assert(nm::view::SceneActorView::kStride == nm::consts::RecordSize::kSceneActor,
              "SceneActorView stride must match RecordSize::kSceneActor");

// Rounds and clamps floating-point coordinate `v` to the signed 16-bit range [-32768, 32767].
s16 clamp16(f32 v) { return (s16)std::lround(v < -32768.0f ? -32768.0f : v > 32767.0f ? 32767.0f : v); }

// ---- the game's own table sizes ------------------------------------------------------------------------------------------------
constexpr u32 PATHS_N = 10u;                  // (the scene path table's paths: its next words are other data)
constexpr u32 FX_SETS = 30u;                  // (venue, close scene venue + 10, the stage's own venue + 20)
constexpr u32 SCENE_PLACE_STRIDE = 0x10u;     // ScenePlace[8] (0..3 actors, 4..7 walk targets; f32 x, y, z, s32 facing)

// ---- the close shot's frame on the arena's stage ------------------------------------------------------------------------------
constexpr f32 CLOSE_POSE_Z = -512.0f;         // the entrant's path's second stop in the close scene (paths 0 / 3: (0, -512))
constexpr f32 FRONT_IN = 96.0f;               // ... placed this far behind the stage's front
struct Frame {
    bool stage = false;                       // this entrance sequence's close shots are the arena's
    bool on = false;                          // the close shot is on (its paths and the men's lift are the frame's)
    f32 tx = 0.0f, ty = 0.0f, tz = 0.0f;      // the close scene's (0, 0, 0) in the arena
    f32 pose_z = 0.0f;                        // effective stage pose Z in world coordinates
    f32 max_spawn_z = 0.0f;                   // upper Z clamp so spawn/camera never clips behind stage wall (e.g. SmackDown oval)
    u32 game_moves = 0;                       // the camera's table before ours
} fr;
bool story_place6_pending = false;            // story place 6 (10..19) remapped to 0..9, awaiting arena build in build_pending_scene_stage
s32 story_raw_stage = -1;                     // original 10..19 stage for fallback if venue has no stage
uint16_t story_pending_slots = 0;             // scene_places[0..7] + ext slots 8..15 written before the arena finished building

// our own copies, in game memory of the exe's own (made once, filled at each entrance sequence)
constexpr u32 CAM_BYTES = 0x10000u, PATH_BYTES = 0x400u, FX_BYTES = 0x2400u;
u32 cam_block = 0, path_block = 0, fx_block = 0;
u32 cam_table = 0, path_table = 0, fx_table_at = 0;
unsigned moved_moves = 0, moved_sets = 0;

// a camera path (s16 value, s16 time; ended by a time of 0x7FFF) copied, its values moved by `by`
u32 copy_path(u32 src, u32& at, u32 end, f32 by, f32 max_val = 0.0f) {
    const u32 out = at;
    for (u32 k = 0; k < 64u && at + 4u <= end; k++) {
        const s16 v = nm::ref<s16>(src + 4u * k);
        const s16 t = nm::ref<s16>(src + 4u * k + 2u);
        f32 shifted = static_cast<f32>(v) + by;
        if (t != 0x7FFF && max_val > 0.0f && shifted > max_val) shifted = max_val;
        nm::ref<s16>(at) = (t == 0x7FFF) ? v : clamp16(shifted);
        nm::ref<s16>(at + 2u) = t;
        at += 4u;
        if (t == 0x7FFF) break;
    }
    return out;
}
// The close shot's camera table: the game's table of moves (ovl_b's) with every move's place -- its x, y and z paths -- moved
// into the frame (the three angles are the game's). It is the camera's table while the close shot is on: every move the close
// shot starts (its five shots, the stage phases' 4 -> 0xD / 0x28, ...) is the close scene's, so in the frame.
std::vector<std::pair<u32, u32>> copied;   // (a path's copy, by the game's path: paths are shared between moves)
// Copies the scene camera move table starting at `game` into `cam_block`, translating every X/Y/Z position track
// into the full-arena stage frame (`fr.tx`, `fr.ty`, `fr.tz`) while preserving rotation tracks and path sharing.
void make_camera_table(u32 game) {
    if (!cam_block) cam_block = arcade_packs_native_block(CAM_BYTES);
    u32 n = 0;
    while (n < 1024u && static_cast<u32>(nm::view::U32PairView::from(game + 8u * n).first()) != 0u) n++;
    cam_table = cam_block;
    u32 at = cam_block + 8u * (n + 1u);
    const u32 end = cam_block + CAM_BYTES;
    copied.clear();
    moved_moves = 0;
    // Camera X is negated relative to SceneActor X (Camera X = -Actor X in No Mercy's coordinate space).
    const f32 by[3] = { -fr.tx, fr.ty, fr.tz };
    const bool cap_stage_rig = arcade_arenas_own_pieces();
    for (u32 i = 0; i <= n; i++) {
        const auto src_entry = nm::view::U32PairView::from(game + 8u * i);
        const u32 paths = src_entry.first();
        const u32 pages = src_entry.second();
        u32 mine = paths;
        if (i < n && at + 24u <= end) {
            mine = at; at += 24u;
            for (u32 k = 0; k < 6u; k++) {
                const u32 p = nm::ref<u32>(paths + 4u * k);
                u32 q = p;
                if (k < 3u) {
                    const u32 key = p ^ (k << 30);
                    q = 0;
                    for (const auto& c : copied) if (c.first == key) { q = c.second; break; }
                    if (!q) {
                        f32 axis_cap = 0.0f;
                        if (k == 2u && fr.max_spawn_z > 0.0f) axis_cap = fr.max_spawn_z - 10.0f;
                        else if (k == 1u && cap_stage_rig)    axis_cap = fr.ty + 340.0f; // keep stock Moves 15/16 below WWE '12/'13 trusses
                        q = copy_path(p, at, end, by[k], axis_cap);
                        copied.push_back({ key, q });
                    }
                }
                nm::ref<u32>(mine + 4u * k) = q;
            }
            moved_moves++;
        }
        const auto dst_entry = nm::view::U32PairView::from(cam_table + 8u * i);
        dst_entry.first() = mine;
        dst_entry.second() = pages;
    }
    if (qa) std::fprintf(stderr, "[entrance] the close shot's camera table: %u moves, %u paths, %u bytes\n", n, (unsigned)copied.size(), at - cam_block);
}
// Clones the entrance scene waypoint table into `path_block` and translates each waypoint's X and Z coordinates
// into the full-arena stage frame so close-shot walks align with the arena stage deck.
void make_paths() {
    if (!path_block) path_block = arcade_packs_native_block(PATH_BYTES);
    path_table = path_block;                       // PATHS_N pointers, then the points
    const u32 points = path_block + 4u * 16u;
    const u32 span = (nm::addr::scene_path_pointers - nm::addr::entrance_path_points_table) + 0x100u;
    for (u32 o = 0; o < span; o += 8u) {
        const u32 src = nm::addr::entrance_path_points_table + o, dst = points + o;
        for (u32 b = 0; b < 8u; b += 4u) {
            nm::ref<u32>(dst + b) = static_cast<u32>(nm::ref<u32>(src + b));
        }
        if (src < nm::addr::scene_path_pointers) {  // (a point of the paths: x and z moved into the frame)
            const f32 px = static_cast<f32>(static_cast<s16>(nm::ref<s16>(src))) + fr.tx;
            f32 pz = static_cast<f32>(static_cast<s16>(nm::ref<s16>(src + 2u))) + fr.tz;
            if (fr.max_spawn_z > 0.0f && pz > fr.max_spawn_z) pz = fr.max_spawn_z;
            nm::ref<s16>(dst) = clamp16(px);
            nm::ref<s16>(dst + 2u) = clamp16(pz);
        }
    }
    for (u32 p = 0; p < PATHS_N; p++) {
        const u32 g = nm::ref<u32>(nm::addr::scene_path_pointers + 4u * p);
        nm::ref<u32>(path_table + 4u * p) =
            (g >= nm::addr::entrance_path_points_table && g < nm::addr::entrance_path_points_table + span)
                ? points + (g - nm::addr::entrance_path_points_table)
                : g;
    }
}
// Clones the entrance pyro/lighting effect table into `fx_block`:
//   - Close-scene effect sets (10..19) shift into the full-arena stage frame (fr.tx, fr.ty, fr.tz).
//   - Stage pyro sets (20..29) align to the active arena's actual stage/ramp geometry (for custom / WWE '13 / '12 / VPW2
//     arenas, or when arena.json["pyro"] specifies explicit emitters/offset/z/width/height) so pyro never fires midair,
//     underground, or in the crowd, while preserving stock No Mercy coordinates untouched on stock venues.
void make_fx() {
    if (!fx_block) fx_block = arcade_packs_native_block(FX_BYTES);
    const u32 tab = arena_fx_tab_now() ? arena_fx_tab_now() : nm::addr::arena_effect_sets;
    fx_table_at = fx_block;
    u32 at = fx_block + 8u * FX_SETS;
    const u32 end = fx_block + FX_BYTES;
    moved_sets = 0;

    bool pyro_has_off = false, pyro_has_z = false, pyro_has_w = false, pyro_has_h = false;
    float pyro_off[3] = { 0.0f, 0.0f, 0.0f };
    float pyro_z_ovr = 0.0f, pyro_w_ovr = 0.0f, pyro_h_ovr = 0.0f;
    float pyro_emitters[32][3]{};
    int pyro_emitters_n = 0;
    const bool has_pyro_ovr = arcade_arenas_pyro_override(
        &pyro_has_off, pyro_off, &pyro_has_z, &pyro_z_ovr,
        &pyro_has_w, &pyro_w_ovr, &pyro_has_h, &pyro_h_ovr,
        pyro_emitters, &pyro_emitters_n, 32);

    f32 st_x = 0.0f, st_front = 0.0f;
    const bool has_stage = rs::entrance_stage(&st_x, &st_front);
    const bool remap_stage_pyro = has_stage && (arcade_arenas_own_pieces() || has_pyro_ovr);
    f32 stage_pyro_z = st_front + FRONT_IN;
    if (const nlohmann::json* wj = arcade_arenas_walk_in_play();
        wj && wj->contains("arrive") && (*wj)["arrive"].is_array() && (*wj)["arrive"].size() >= 2) {
        const f32 az = (*wj)["arrive"][1].get<f32>();
        if (az > st_front && az < stage_pyro_z + 240.0f) stage_pyro_z = std::min(stage_pyro_z + 60.0f, az);
    }
    if (pyro_has_z) stage_pyro_z = pyro_z_ovr;
    f32 span_min = st_x - 360.0f, span_max = st_x + 360.0f;
    if (has_stage && rs::walkable_x_span(stage_pyro_z, &span_min, &span_max)) {
        // Allow outer pyro fixtures slightly past the walkable deck edge (stage pods / side trusses)
        // without pushing them into the audience stands.
        span_min -= 70.0f;
        span_max += 70.0f;
    }
    if (pyro_has_w && pyro_w_ovr > 40.0f) {
        span_min = st_x - 0.5f * pyro_w_ovr;
        span_max = st_x + 0.5f * pyro_w_ovr;
    }
    const f32 stage_half_w = std::max(120.0f, 0.5f * (span_max - span_min));
    const f32 stage_cx = 0.5f * (span_min + span_max);

    for (u32 s = 0; s < FX_SETS; s++) {
        const auto src_set = nm::view::U32PairView::from(tab + 8u * s);
        const u32 places = src_set.first();
        const u32 scripts = src_set.second();
        u32 mine = places;
        // Close scene sets (10..19): shift places into the full-arena stage frame.
        if (s >= 10u && s < 20u && places && static_cast<u16>(nm::view::Vec3sView::from(places).s3()) == 0u) {
            u32 n = 1;
            while (n < 32u && static_cast<u16>(nm::view::Vec3sView::from(places + 8u * n).s3()) == 0u) n++;
            if (at + 8u * (n + 1u) <= end) {
                mine = at;
                for (u32 k = 0; k <= n; k++) {
                    const u32 src = places + 8u * k, dst = at + 8u * k;
                    for (u32 b = 0; b < 8u; b += 4u) {
                        nm::ref<u32>(dst + b) = static_cast<u32>(nm::ref<u32>(src + b));
                    }
                    if (k < n) {
                        const auto src_v = nm::view::Vec3sView::from(src);
                        const auto dst_v = nm::view::Vec3sView::from(dst);
                        dst_v.x() = clamp16(static_cast<f32>(static_cast<s16>(src_v.x())) + fr.tx);
                        dst_v.y() = clamp16(static_cast<f32>(static_cast<s16>(src_v.y())) + fr.ty);
                        dst_v.z() = clamp16(static_cast<f32>(static_cast<s16>(src_v.z())) + fr.tz);
                    }
                }
                at += 8u * (n + 1u);
                moved_sets++;
            }
        }
        // Stage pyro sets (20..29): remap onto the active non-stock arena's stage/fixture bounds.
        else if (s >= 20u && s < 30u && remap_stage_pyro && places &&
                 static_cast<u16>(nm::view::Vec3sView::from(places).s3()) == 0u) {
            u32 n = 1;
            while (n < 32u && static_cast<u16>(nm::view::Vec3sView::from(places + 8u * n).s3()) == 0u) n++;
            if (at + 8u * (n + 1u) <= end) {
                // Measure stock set bounds so left/right symmetry, relative depth, and overhead height are preserved.
                f32 min_y = 1e9f, sum_z = 0.0f, max_abs_x = 0.0f;
                for (u32 k = 0; k < n; k++) {
                    const auto sv = nm::view::Vec3sView::from(places + 8u * k);
                    const f32 ox = static_cast<f32>(static_cast<s16>(sv.x()));
                    const f32 oy = static_cast<f32>(static_cast<s16>(sv.y()));
                    const f32 oz = static_cast<f32>(static_cast<s16>(sv.z()));
                    if (oy < min_y) min_y = oy;
                    sum_z += oz;
                    if (std::fabs(ox) > max_abs_x) max_abs_x = std::fabs(ox);
                }
                const f32 mid_z = sum_z / static_cast<f32>(n);
                const f32 x_scale = (max_abs_x > stage_half_w && max_abs_x > 1.0f) ? (stage_half_w / max_abs_x) : 1.0f;

                mine = at;
                for (u32 k = 0; k <= n; k++) {
                    const u32 src = places + 8u * k, dst = at + 8u * k;
                    for (u32 b = 0; b < 8u; b += 4u) {
                        nm::ref<u32>(dst + b) = static_cast<u32>(nm::ref<u32>(src + b));
                    }
                    if (k < n) {
                        const auto src_v = nm::view::Vec3sView::from(src);
                        const auto dst_v = nm::view::Vec3sView::from(dst);
                        if (pyro_emitters_n > 0) {
                            const int ei = static_cast<int>(k) % pyro_emitters_n;
                            dst_v.x() = clamp16(pyro_emitters[ei][0]);
                            dst_v.y() = clamp16(pyro_emitters[ei][1]);
                            dst_v.z() = clamp16(pyro_emitters[ei][2]);
                        } else {
                            const f32 ox = static_cast<f32>(static_cast<s16>(src_v.x()));
                            const f32 oy = static_cast<f32>(static_cast<s16>(src_v.y()));
                            const f32 oz = static_cast<f32>(static_cast<s16>(src_v.z()));
                            const f32 rel_h = std::clamp(oy - min_y, 0.0f, 480.0f);
                            const f32 rel_z = std::clamp(oz - mid_z, -160.0f, 160.0f);
                            f32 px = stage_cx + ox * x_scale;
                            f32 pz = stage_pyro_z + rel_z;
                            f32 py = (pyro_has_h ? pyro_h_ovr : rs::ground_here(px, pz)) + rel_h;
                            if (pyro_has_off) {
                                px += pyro_off[0];
                                py += pyro_off[1];
                                pz += pyro_off[2];
                            }
                            dst_v.x() = clamp16(px);
                            dst_v.y() = clamp16(py);
                            dst_v.z() = clamp16(pz);
                        }
                    }
                }
                at += 8u * (n + 1u);
                moved_sets++;
            }
        }
        const auto dst_set = nm::view::U32PairView::from(fx_table_at + 8u * s);
        dst_set.first() = mine;
        dst_set.second() = scripts;
    }
}

}  // namespace

// The video step's test: the list func_8010C998 picked for the entering Superstar's video, or none (0) with FULL SCREEN
// TITANTRONS off -- the video stays picked for the arena's Titantron screen, it is just not played full screen.
s32 video_step_answer(s32 list) { return setting("titantron") ? list : 0; }

// The close shot's byte for venue v: the arena's own table (3 bytes a venue), the game's for its own arenas.
s32 close_byte(s32 v) {
    const u32 tab = arena_close_tab_now();
    return static_cast<s32>(static_cast<u8>(nm::ref<u8>((tab ? tab : nm::addr::arena_close_scene_table) + 3u * static_cast<u32>(v))));
}

// run_entrance_step step 1: the entrances begin -- the close scene built (the game's own: venue + 10) where the arena has no stage
// for them, or the close shot's frame placed on the arena's stage and its data made.
void entrances_begin(s32 venue) {
    fullent::on_entrances_begin();
    story_place6_pending = false;
    story_raw_stage = -1;
    story_pending_slots = 0;
    fr = Frame();
    f32 ax = 0.0f, front = 0.0f, arrive_z = 0.0f;
    const bool from_ring = static_cast<s16>(nm::camera_area()) < nm::consts::Area::kFirstBackstageArea;     // (a story's entrance on its close stage stays the game's)
    if (from_ring && arcade_arenas_no_stage()) {
        // Ring-only arena (World Tour / VPW64 / VPW2 ring-only): never build WWF's close-up stage (venue + 0xA);
        // keep the ring arena built and visible for in-ring taunt or ringside-walk match starts.
        native::scene_show_arena(1);
        if (qa) std::fprintf(stderr, "[entrance] begin: venue %d, ring-only arena (no close scene)\n", venue);
        return;
    }
    if (!from_ring || !rs::entrance_stage_bounds(&ax, &front, &arrive_z)) {
        native::arena_scene_entry(venue + nm::consts::Area::kRingToBackstageDelta);
        if (qa) std::fprintf(stderr, "[entrance] begin: venue %d, the close scene (%s)\n", venue, from_ring ? "no stage" : "a story's stage");
        return;
    }
    fr.stage = true;
    f32 pose_z = front + FRONT_IN;
    // Clamp / align stage emergence against real stage doorway bounds (both stock venues 0..9 and folder arenas):
    // - Stock SmackDown! (venue 2) has ra.front=2410, ra.az=2770 (door=2830, oval shell wall=2870), so raw
    //   spawn (front+480=2890) sat 20u BEHIND the solid oval wall! Keep pose_z on the flat stage deck (front+64)
    //   and clamp path point 0 & camera Z strictly inside max_spawn_z (arrive_z) so wrestlers emerge in front of the wall.
    // - Deep flat-aisle stock stages (No Mercy, KOTR, SummerSlam, Survivor Series, Backlash, Armageddon) have
    //   arrive_z - (front+480) = 234..700u; pull pose_z back so wrestlers emerge directly from the real stage doorway.
    const nlohmann::json* wj = arcade_arenas_walk_in_play();
    if (wj && wj->contains("arrive") && (*wj)["arrive"].is_array() && (*wj)["arrive"].size() >= 2) {
        const f32 j_az = (*wj)["arrive"][1].get<f32>();
        if (arrive_z <= 0.0f || j_az < arrive_z) arrive_z = j_az;
    }
    if (arrive_z > front) {
        const f32 raw_spawn_z = pose_z - CLOSE_POSE_Z - 128.0f;  // pose_z + 384
        if (wj) {
            // Folder arena / hanamichi clamp: never pull pose_z off the front of a raised stage deck onto the ramp!
            const f32 max_pose_z = arrive_z + CLOSE_POSE_Z + 152.0f;
            if (pose_z > max_pose_z) pose_z = std::max(front + 48.0f, max_pose_z);
            fr.max_spawn_z = arrive_z + 24.0f;
        } else if (raw_spawn_z > arrive_z) {
            // Shallow raised deck (e.g. Stock SmackDown! venue 2: keep pose on flat Y=180 deck, clamp spawn <= arrive_z)
            pose_z = front + 64.0f;
            fr.max_spawn_z = arrive_z;
        } else if (arrive_z - raw_spawn_z > 160.0f) {
            // Deep flat-aisle stage (Stock No Mercy, KOTR, SummerSlam, Survivor Series, Backlash, Armageddon):
            // pull pose back so spawn sits ~20u in front of arrive_z (right through the real stage opening).
            pose_z = std::max(front + FRONT_IN, arrive_z - 404.0f);
            fr.max_spawn_z = arrive_z;
        } else {
            fr.max_spawn_z = arrive_z;
        }
    }
    fr.pose_z = pose_z;
    fr.tx = ax; fr.tz = pose_z - CLOSE_POSE_Z; fr.ty = rs::ground_here(ax, pose_z);
    const u32 cur_moves = static_cast<u32>(nm::menu_camera_moves());
    fr.game_moves = (cam_table && cur_moves == cam_table) ? nm::addr::scene_camera_moves : cur_moves;
    make_camera_table(fr.game_moves);
    make_paths();
    make_fx();
    if (qa) std::fprintf(stderr, "[entrance] begin: venue %d, the full arena: the stage's front %.0f, the frame at (%.0f, %.0f, %.0f); "
                         "%u camera moves and %u effect sets moved into it\n", venue, front, fr.tx, fr.ty, fr.tz, moved_moves, moved_sets);
}
// run_entrance_step step 0x1F (before the game's switch_venue_scene(venue)): the game's camera table back
void entrances_end(void) {
    arcade_media_stop_pre_entrance();
    native::show_opening_clear();
    fullent::on_entrances_end();
    if (fr.stage && static_cast<u32>(nm::menu_camera_moves()) == cam_table) {
        nm::menu_camera_moves() = P<s32>(fr.game_moves);
    }
    if (qa && fr.stage) std::fprintf(stderr, "[entrance] end: the game's camera table back\n");
    fr = Frame();
}
// each step picked: the close shot's frame ends with its step
void frame_off() {
    arcade_media_stop_pre_entrance();
    if (qa && fr.on) std::fprintf(stderr, "[entrance] close shot over: the close shots used 0x%02X\n",
                                  static_cast<unsigned>(static_cast<u32>(static_cast<s32>(nm::used_camera_shots()))));
    if (fr.on && static_cast<u32>(nm::menu_camera_moves()) == cam_table) {
        nm::menu_camera_moves() = P<s32>(fr.game_moves);   // (the game's camera table again)
    }
    fr.on = false;
}
// Wide stage shot effect sets (sub-step 1): routes through ent::fx_table() when full-arena stage frame is active
// so remapped stage pyro sets (20..29) align to WWE '13 / '12 / VPW2 / custom stages!
void stage_shot_effects(s32 venue, s32 style, s32 effect) {
    if (!fr.stage) {
        native::entrance_effect_sets(venue, style, effect);
        return;
    }
    native::entrance_effect_sets_full(venue, style, effect);
}
// the close shot's effect sets (the game: set_up_entrance_effects(venue + 10, ..), the close scene's sets)
void close_shot_effects(s32 venue, s32 style, s32 effect) {
    if (!fr.stage) {
        native::entrance_effect_sets(venue + nm::consts::Area::kRingToBackstageDelta, style, effect);
        return;
    }
    native::entrance_effect_sets_full(venue + nm::consts::Area::kRingToBackstageDelta, style, effect);
}
// Returns the relocated entrance effect-sets table address for the full-arena frame, or stock `arena_effect_sets` if unbuilt.
u32 fx_table() { return fx_table_at ? fx_table_at : nm::addr::arena_effect_sets; }
// the close shot shown: the arena, its frame on (the game: the arena hidden, the close scene shown)
void close_shot_shown(void) {
    if (arcade_arenas_no_stage()) {
        native::scene_show_arena(1);
        return;
    }
    if (!fr.stage) {
        native::scene_show_arena(0);
        native::close_scene_show(1);
        return;
    }
    fr.on = true;
    nm::menu_camera_moves() = P<s32>(cam_table);   // (the close shot's camera table while it is on)
    native::scene_show_arena(1);
    native::close_scene_show(0);
    if (qa) std::fprintf(stderr, "[entrance] close shot in the arena: entrant %d\n", static_cast<int>(static_cast<s32>(nm::entering_entrant())));
}
// Entrance surface height under a wrestler's stance: takes the max across the local footprint
// so uphill boots/toes never clip into sloped stages or ramps (and returns exact height on flat decks/floor).
static f32 entrance_surface_y(f32 x, f32 z) {
    const f32 gc  = rs::ground_here(x, z);
    const f32 gp  = rs::ground_here(x, z + 26.0f);
    const f32 gm  = rs::ground_here(x, z - 26.0f);
    const f32 gx1 = rs::ground_here(x + 16.0f, z);
    const f32 gx2 = rs::ground_here(x - 16.0f, z);
    f32 g = gc;
    if (gp  > g) g = gp;
    if (gm  > g) g = gm;
    if (gx1 > g) g = gx1;
    if (gx2 > g) g = gx2;
    if (g > gc + 1.5f) g += 1.5f;  // sloped ramp sole clearance against 40u grid quantization
    return g;
}

// the ground under a scene actor's place (x +0, z +8) while the close shot's frame OR full-entrance ramp walk is on
f32 lift_of_place(u32 place) {
    const auto pos = nm::view::PlacementView::from(place);
    const f32 x = pos.x(), y = pos.y(), z = pos.z();
    // Never double-lift wrestlers already standing inside the ring or on the elevated +Z apron at mat height
    if (y >= 60.0f && std::fabs(x) < 280.0f && std::fabs(z) < 305.0f) return 0.0f;
    if (fr.on) return entrance_surface_y(x, z);
    if (fullent::ramp_lift_active()) {
        // Keep elevated hanamichi entrants (e.g. VPW2 Dome Road, Y=90 all the way to Z=280 apron) lifted smoothly
        // onto the +Z apron instead of snapping down to Y=0 when crossing |z| < 295.
        const bool on_hanamichi = (std::fabs(x) < 155.0f && z >= 235.0f && rs::ground_here(0.0f, 340.0f) >= 60.0f);
        if (std::fabs(x) >= 295.0f || std::fabs(z) >= 295.0f || on_hanamichi) {
            const f32 g = entrance_surface_y(x, z);
            if (g > y) return g - y;
        }
    }
    return 0.0f;
}
// a scene actor's pose (func_80012130 at his place): lifted by the ground under him, his place's height given back as it came
void pose(s32 model, s32 anim, s32 frame, s32 place, s32 b301) {
    const auto pos = nm::view::PlacementView::from(static_cast<u32>(place));
    const f32 lift = lift_of_place(pos.addr());
    if (lift != 0.0f) pos.y() = static_cast<f32>(pos.y()) + lift;
    native::bones_anim_drive(model, anim, frame, place, 0, b301, 0, 0);
    if (lift != 0.0f) pos.y() = static_cast<f32>(pos.y()) - lift;
}
// his shadow's heights (func_80014494's two, as float bits): on the ground he's lifted by
s32 shadow_y(s32 record, s32 bits) {
    const auto actor = nm::view::SceneActorView::from(static_cast<u32>(record));
    const f32 lift = lift_of_place(actor.field_ptr<f32>(nm::field::SceneActor::x).a);
    if (lift == 0.0f) return bits;
    f32 y; std::memcpy(&y, &bits, 4); y += lift;
    s32 out; std::memcpy(&out, &y, 4); return out;
}
// a scene path's point while the close shot's frame is on: the frame's copy
bool path_in_frame(s32 path, u32* table) {
    if (!fr.on || !path_table || (u32)(path & 0xFF) >= PATHS_N) return false;
    *table = path_table;
    return true;
}

// ---- story scenes (place 6 / start_scene_entrance) in the full arena -----------------------------------------------------------
// Returns true when an entrance or Story Mode stage scene is currently mapped onto the full arena's stage frame.
bool in_full_arena_frame() { return fr.stage || fr.on; }
f32 stage_pose_z() { return fr.stage ? fr.pose_z : 0.0f; }
bool stage_frame_origin(f32* tx, f32* ty, f32* tz, f32* pose_z) {
    if (!fr.stage && !fr.on) return false;
    if (tx) *tx = fr.tx;
    if (ty) *ty = fr.ty;
    if (tz) *tz = fr.tz;
    if (pose_z) *pose_z = fr.pose_z;
    return true;
}

// Tears down the full-arena stage frame, clears pending Story Mode place-6 state, and restores the stock camera move table.
void story_stage_off() {
    story_place6_pending = false;
    story_raw_stage = -1;
    story_pending_slots = 0;
    if ((fr.stage || fr.on) && cam_table && static_cast<u32>(nm::menu_camera_moves()) == cam_table) {
        nm::menu_camera_moves() = P<s32>(fr.game_moves ? fr.game_moves : nm::addr::scene_camera_moves);
    }
    fr = Frame();
}

// Marks a remapped Story Mode place-6 stage (`raw_stage` in 10..19) as awaiting arena build completion before frame activation.
void story_stage_defer(s32 raw_stage) {
    story_place6_pending = true;
    story_raw_stage = raw_stage;
    story_pending_slots = 0;
}

// Returns true if a Story Mode place-6 stage is waiting for the full arena to finish building.
bool story_stage_is_pending() { return story_place6_pending; }

// Translates scene actor or walk-target slot `slot`'s X and Z coordinates into the active full-arena stage frame.
// Slots 0..3: actors 0..3 current place (RDRAM); 4..7: actors 0..3 target (RDRAM);
// Slots 8..11: actors 4..7 current place (SceneExtSlot); 12..15: actors 4..7 target (SceneExtSlot).
static void shift_scene_slot(s32 slot, bool shift_deoverlap) {
    if (slot < 0 || slot >= 16) return;
    if (slot < 8) {
        const auto place = nm::view::ScenePlaceView::from(nm::addr::scene_places + static_cast<u32>(slot) * SCENE_PLACE_STRIDE);
        place.x() = static_cast<f32>(place.x()) + fr.tx;
        place.z() = static_cast<f32>(place.z()) + fr.tz;
        if (shift_deoverlap && slot < 4) {
            auto& dov = native::scene_ext_state().deoverlap[slot];
            if (dov.active) { dov.place.x += fr.tx; dov.place.z += fr.tz; }
        }
    } else if (slot < 12) {
        auto p = native::scene_place_get(slot - 4);
        p.x += fr.tx; p.z += fr.tz;
        native::scene_place_set(slot - 4, p);
        if (shift_deoverlap) {
            auto& dov = native::scene_ext_state().deoverlap[slot - 4];
            if (dov.active) { dov.place.x += fr.tx; dov.place.z += fr.tz; }
        }
    } else {
        auto p = native::scene_target_get(slot - 8);
        p.x += fr.tx; p.z += fr.tz;
        native::scene_target_set(slot - 8, p);
    }
    if (shift_deoverlap) {
        const s32 actor_idx = (slot < 4) ? slot : ((slot >= 8 && slot < 12) ? (slot - 4) : -1);
        if (actor_idx >= 0) {
            native::scene_actor_phase_set(actor_idx, 0);
            const u32 actors_base = static_cast<u32>(nm::ref<u32>(nm::addr::scene_actors));
            if (actors_base >= 0x80000000u && actors_base < 0x84000000u) {
                const auto pl = native::scene_place_get(actor_idx);
                const auto act = nm::view::SceneActorView(actors_base + static_cast<u32>(actor_idx) * 0x318u);
                act.x() = pl.x; act.y() = pl.y; act.z() = pl.z; act.facing() = pl.facing;
            }
        }
    }
}

// Activates the full-arena stage frame for Story Mode place-6 scenes, relocating cameras, paths, effects, and any deferred actor slots.
// On ring-only arenas (no entrance stage), anchors the frame at the arena's entrance aisle instead of falling back to stock WrestleMania's close-up set.
bool story_stage_activate() {
    f32 ax = 0.0f, front = 0.0f;
    const bool no_stage = arcade_arenas_no_stage();
    const bool has_stage = !no_stage && rs::entrance_stage(&ax, &front);
    if (!has_stage && !no_stage) return false;
    fr = Frame();
    fr.stage = true;
    fr.on = true;
    if (has_stage) {
        const f32 pose_z = front + FRONT_IN;
        fr.tx = ax; fr.tz = pose_z - CLOSE_POSE_Z; fr.ty = rs::ground_here(ax, pose_z);
    } else {
        f32 ex = 0.0f, ez = 440.0f;
        (void)arcade_arenas_entrance_start(&ex, &ez);
        // Mark 33 (stage spot 1) sits at (0, 0, -600); align it directly to the ring-only aisle start (ex, ez).
        fr.tx = ex; fr.tz = ez - (-600.0f); fr.ty = rs::ground_here(ex, ez);
    }
    const u32 cur_moves = static_cast<u32>(nm::menu_camera_moves());
    fr.game_moves = (!cur_moves || (cam_table && cur_moves == cam_table)) ? nm::addr::scene_camera_moves : cur_moves;
    make_camera_table(fr.game_moves);
    make_paths();
    make_fx();
    nm::menu_camera_moves() = P<s32>(cam_table);
    for (s32 s = 0; s < 16; s++) {
        if (story_pending_slots & (1u << s)) shift_scene_slot(s, /*shift_deoverlap=*/true);
    }
    story_pending_slots = 0;
    // Force ama_frame_scene_shot to re-apply the current shot using the shifted stage camera table
    // (otherwise the first shot stays latched at the unshifted stock origin before the arena finished building).
    nm::camera_shot_memory() = -1;
    nm::scene_shot() = nm::scene_shot() & ~0x100;
    if (qa) std::fprintf(stderr, "[entrance] story place 6 in the full arena: frame at (%.0f, %.0f, %.0f)\n", fr.tx, fr.ty, fr.tz);
    return true;
}

// Completes a deferred Story Mode place-6 stage transition once the arena is built, falling back to the stock close scene if the venue lacks a stage.
bool story_stage_finish_pending(void) {
    const s32 raw = story_raw_stage;
    story_place6_pending = false;
    story_raw_stage = -1;
    if (story_stage_activate()) return true;
    story_pending_slots = 0;
    if (raw >= nm::consts::Area::kFirstBackstageArea && raw < 20) {
        nm::scene_stage() = static_cast<s16>(raw);
        nm::built_stage() = static_cast<s16>(raw);
        native::arena_scene_entry(raw);
        native::close_scene_show(1);
    }
    return false;
}

// Adjusts scene slot `slot` after `put_scene_slot_on_mark`, shifting immediately when the stage frame is live or queuing it while deferred.
void on_slot_mark(s32 slot) {
    if (slot < 0 || slot >= 16) return;
    if (fr.on) shift_scene_slot(slot, /*shift_deoverlap=*/false);
    else if (story_place6_pending) story_pending_slots |= uint16_t(1u << slot);
}

// Switches the Story Mode scene stage, remapping close-up stage scenes (10..19) onto the corresponding full arena (0..9)
// while delegating ring, backstage, and attract-mode scenes to WWF No Mercy's stock `orig_set_scene_stage`.
s32 set_stage(s32 scene) {
    const s32 fe_seq = nm::front_end_sequence();
    const s32 raw_stage = static_cast<s32>(static_cast<u8>(nm::ref<u8>(nm::addr::scene_stage_by_scene + static_cast<u32>(scene))));
    story_stage_off();
    if (fe_seq == 0 || raw_stage < nm::consts::Area::kFirstBackstageArea || raw_stage >= 20) {
        return native::orig_set_scene_stage(scene);
    }
    native::orig_show_arena(0);
    native::close_scene_show(0);
    const s32 stage = raw_stage - nm::consts::Area::kRingToBackstageDelta;
    nm::scene_stage() = static_cast<s16>(stage);
    const s16 built = nm::built_stage();
    const s32 cage_now = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage);
    const s16 built_cage = nm::built_stage_cage();
    if ((built != stage) || (cage_now != static_cast<s32>(built_cage))) {
        nm::built_stage() = static_cast<s16>(stage);
        nm::built_stage_cage() = 0;
        native::entrance_effect_sets(-1, 0, 0);
        nm::intro_set() = 0x3FF;
        nm::stage_pending() = 1;
        story_stage_defer(raw_stage);
    } else if (!story_stage_activate()) {
        return native::orig_set_scene_stage(scene);
    }
    return 0;
}

}  // namespace ent

#include "native_entrance_copies.inc"

namespace native {

// func_8010EF5C (path_point): the address of point `point` of scene path `path` -- the close shot's frame's own copy while it is on
s32 scene_path_point(s32 path, s32 point) {
    u32 table = 0;
    if (ent::path_in_frame(path, &table)) {
        return static_cast<s32>(static_cast<u32>(nm::ref<u32>(table + 4u * static_cast<u32>(path & 0xFF))) + static_cast<u32>(point) * 8u);
    }
    return native::orig_path_point(path, point);
}

// func_8010DC70 (set_scene_stage): remap story place 6 (10..19) onto the full arena's stage (0..9) while leaving backstage
// rooms (20..24), ring scenes (0..9), blank (255), and attract/intro (front_end_sequence == 0) untouched.
s32 scene_set_stage(s32 scene) {
    return ent::set_stage(scene);
}

// func_8001E7A4 (show_arena): when build_pending_scene_stage finishes building a remapped story place 6 arena (0..9) and
// turns it on, activate the full-arena stage frame (or fall back to the close scene if the venue has no stage).
void scene_show_arena(s32 shown) {
    if (shown != 0 && ent::story_stage_is_pending()) {
        if (!ent::story_stage_finish_pending()) return;
    }
    native::orig_show_arena(shown);
}

// func_8010CE9C (put_scene_slot_on_mark): shift scene_places[slot] (x, z) by (+fr.tx, +fr.tz) while in the full-arena stage
// frame (leaving y = 0 so scene_actor_frame / scene_look_point lift by rs::ground_here).
void scene_put_slot_on_mark(s32 slot, s32 mark) {
    if (slot >= 0 && slot < 8) {
        native::orig_put_scene_slot_on_mark(slot, mark);
    } else if (slot >= 8 && slot < 12) {
        native::scene_put_actor_on_mark(slot - 4, mark, false);
    } else if (slot >= 12 && slot < 16) {
        native::scene_put_actor_on_mark(slot - 8, mark, true);
    }
    ent::on_slot_mark(slot);
}

// func_801178A0 (reset_scene_state): restore CAMERA_MOVES and clear the full-arena stage frame cleanly on story exit.
void scene_reset_state(void) {
    ent::story_stage_off();
    native::orig_reset_scene_state();
}

}  // namespace native
