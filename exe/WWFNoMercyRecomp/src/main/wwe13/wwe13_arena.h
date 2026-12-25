// [wwe13 2026-11-28] A WWE '13 (Wii) arena from the player's own disc, made into the arena's own pieces: its set and its crowd,
// which the game's own builders make the arena's nodes of while it plays (native/native_arena_build.cpp) and the native view draws
// at those nodes (decided 2026-11-28: Raw '98 first, then WrestleMania XV; docs/WWE13.md).
//
// What ships is the recipe (assets\wwe13\arenas.json: which stage of pac/bg/bg.pac, its scale, how its aisle is fitted onto No
// Mercy's walk, its barricade, the pictures drawn added or blended by name). This reads the disc's arena pack (EPAC > PACH > BPE),
// the stage's models (YOBJ, their rigid parts) and pictures (Nintendo TPL), and writes the "W13A" picture file that
// arcade_view.cpp draws -- the same bytes as the developer's tools/wwe13/arena_pack.py makes from the same disc (its test:
// test/wwe13_arena_test.cpp). Formats: docs/WWE13.md and tools/wwe13 (ypac.py, tpl.py, yobj.py).
#pragma once
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>
#include "wwe13_walk.h"

namespace wwe13_arena {

// The maker's own version, part of each arena's recipe hash (arcade_wwe13_media.cpp arena_hashes): a picture an older maker made
// is made again at the next start (when it is still exactly what was made). 2 (2026-11-29): the pictures the right way up --
// GX's t is 0 at a picture's first row, as the decoded rows and the native view's are; version 1 wrote 1 - t. 3 (2026-11-29): the
// file's version 3: each draw naming its piece (the set 0, the crowd 1): the arena's own set and crowd, built by the game's own
// builders in place of the based-on arena's; each point's normal and its material's colour, and the arena's light set (part
// 60100), which the native view lights each point by (GX's channel: per point). 5 (2026-11-30): the aisle's heights mapped in two
// pieces (up to the stage's height onto No Mercy's, the set above it moved up or down whole, not stretched) and its stage's deck
// fitted between the ramp's top and the walkable stage's back (Fit's w13_back / nm_back). 6 (2026-11-30): the arena's own walk, made
// from its own pieces (wwe13_walk; the recipe's "walk") into its arena.json -- with it, no "fit": the aisle stands where it is.
// 7 (wwe13crowd step 4, 2026-11-30): its stands (the recipe's "stands"): WWE '13's bowl crowd data, stands.w13d (wwe13_stands.cpp).
// 8 (wwe13crowd, 2026-11-30): the stands' cards tinted by the stage's own light (its light model, part 30000: stands.w13d v2).
// 9 (wwe13crowd, the ringside fans, 2026-11-30): the stands' ringside 3D audience (the stage's seat file, part 21100: stands.w13d v3).
// 10 (wwe13crowd, every piece, 2026-12-01): WWE '13's own rules for which parts are the stage's (its loader's 0 .. N-1) and where
// its barricade's skinned corners stand (stage_rules), every mesh layout read (skinned meshes in their bind pose; rigid meshes
// without colour or uv indices): Raw '98's four barricade corners, which were missing.
// 11 (wwe13crowd, the far crowd as cards, 2026-12-01): the recipe's "far_tier" -- WWE '13's painted far crowd not made, its
// places given to the card crowd as stand quads (make_picture's far rows into the stands file), the upper deck's slope keeping its
// surface with the stage's seat picture.
// 12 (wwe13crowd, the ring area, 2026-12-01): the recipe's "ring_fit" -- the ring area (inside the barricade's outer faces, near
// the floor) moved round No Mercy's ring: the barricade, its corners, the ringside mats and the timekeeper's area at WWE '13's
// true distance from No Mercy's ring.
// 13 (wwe13crowd, the stage's own light, 2026-12-01): the file's version 5 -- every point lit as WWE '13 lights a stage model in a
// match (light_rules; docs/WWE13.md "The stage's light, as WWE '13 sets it"): the point's own colour (no material colour, no x2),
// the stage light model's three lights (part 30000, nodes 44500..44502) fixed to the camera, each draw's ambient (node 44503's, or
// the light its part names, l(n)); the pictures decoded as GX's hardware decodes them (CMPR's 3/8 blend, its see-through texel
// keeping the blend's colour; 5 / 6 / 3-bit channels widened by repeating their bits).
// 14 (wwe13crowd step 9, the ring, 2026-12-01): WWE '13's ring art on No Mercy's ring (the recipe's "ring"; ring_rules, "the
// ring" in wwe13_arena.cpp; docs/WWE13.md "WWE '13's ring on No Mercy's"): its mat, aprons, post, pads and turnbuckle hardware as
// the pieces PIECE_RING_*, and the ropes' colours for No Mercy's own ropes (into arena.json).
// 15 (wwe13crowd step 12, the crowd's signs, 2026-12-02): with the stands, the signs file (wwe13_signs.cpp: WWE '13's sign
// pictures the ringside fans hold up, the recipe assets\wwe13\signs.json; arena.json "signs").
// 16 (wwe13crowd step 13, the Titantron's screens, 2026-12-02): the recipe's "screens" -- the stage's movie screens (WWE '13's
// movie parts, e.g. Raw '98's 803 / 808 "titantron_movie": other systems' parts, past the stage's models) made into the arena as
// draws of their own (no picture: their picture is the entrant's video; DRAW_MOVIE_SCREEN), one a place; and a match-only part
// ("g") lying on a screen marked its still picture (DRAW_SCREEN_STILL): in WWE '13 an event shows the movie in its place.
// 17 (wwe13crowd, 2026-12-03): YOBJ rigid-bone transforms for unskinned stage meshes (e.g. Raw '98's truss towers 73, pipe arch
// 80, stage beams 81, WM XV's 72 / 77 / 78) and per-material backface culling (DRAW_CULL_BACK, from YOBJ material +0xC bit 0 as
// WWE '13's renderer sets GX_CULL_BACK vs GX_CULL_NONE) so coplanar two-sided hanging banners (180..183) show their front face.
// 18 (wwe13crowd, 2026-12-04): curved barricade polyline extraction, WM XV true scale + stage prop walk, WWE '13 announce
// swivel chair model (chair.w13; pid 7 skipped from arena.w13), and generated Arena Select preview cards (preview.bin).
// 19 (wwe13crowd, 2026-12-04): gameplay X sign (+p[0]*scale) for walk triangles so asymmetric entrance-side equipment matches
// rendered positions, convexified stage prop polygons (no 20u concave notches on angled speakers/pylons), and WM XV x_max=920.
// 20 (wwe13crowd, 2026-12-05): sloped far-tier quad pairing requires coplanar normals (|dot|>0.998) and 2-top/2-bottom split
// so adjacent upper-deck sections never pair into malformed 1-top/3-bottom quads cascading spectators across the balcony/ribbon.
// 21 (wwe13crowd, 2026-12-05): texture-based announce chair skip (chair_00..02 instead of hardcoded pid 7), UK rope fallback
// (ar_rop01 for One Night Only '97), tolerant movie screen dedup & coplanar still-screen detection, and stands-gated far_tier.
// 22 (2026-12-10): distinct WWE '13 screen roles (Titantron 803, Header/Walltron 804, Minitron 806/807, LED Banner 809)
// with preserved YOBJ atlas UVs and per-role coplanar still-screen tagging.
// 23 (2026-12-11): full WWE '13 movie-part parity across all 39 arenas -- separate arena-stock wall (pid 801, MOV atlas)
// vs wrestler wall (pid 804, MVSW atlas), split Titantron (pid 808, v=0..0.687) vs full Titantron (pid 803/800), preserved
// exact YOBJ UVs on every screen role, and per-triangle static screen still tagging (eliminating curved/multi-panel Z-fighting).
// 24 (2026-12-18): solid low-Y video screen collision inclusion, stage-relative raised-prop walk height (y_lim=420,
// including WWE '12 pid 0), and unobstructed visual entrance-opening backstage door placement across all WWE '12 / '13 arenas.
constexpr int MAKER_VERSION = 26;
constexpr uint32_t PIECE_SET = 0, PIECE_CROWD = 1;     // (native/native_arena_build.cpp's numbers)
// (wwe13crowd step 9) the ring's pieces: the mat and the aprons (in the world, on the ring's mat and apron bones), and a corner's
// post, pads and turnbuckle hardware (in No Mercy's first corner's frame, on each corner's three bones: the game turns them)
constexpr uint32_t PIECE_RING_MAT = 2, PIECE_RING_APRON = 3, PIECE_RING_POST = 4, PIECE_RING_PAD = 5, PIECE_RING_LINK = 6;
// Per-corner ring pieces for multi-color AKI rings (Red/White/Blue/White corners): 7 + corner*3 + (0=post,1=pad,2=link) -> 7..18
constexpr uint32_t PIECE_RING_CORNER_BASE = 7;
// (wwe13crowd step 13) a draw's flags past the stage's own (part 50001's, 1..128): a movie screen -- its texture SCREEN_PICTURE
// (none of the file's: the native view gives it the entrant's video while the Titantron shows one, else doesn't draw it); and
// a screen's still picture -- a match-only part on a movie screen's place, drawn unless the screen shows a video; and
// DRAW_CULL_BACK (maker 17): single-sided material (YOBJ material +0xC bit 0 clear -> GX_CULL_BACK)
// DRAW_CROWD_FRAME_A / B: 2-frame AKI animated crowd toggle; DRAW_CMS_SHIFT / DRAW_CMT_SHIFT: N64 wrap/mirror/clamp (0..3)
constexpr uint32_t DRAW_MOVIE_SCREEN = 512, DRAW_SCREEN_STILL = 1024, DRAW_CULL_BACK = 2048;
constexpr uint32_t DRAW_CROWD_FRAME_A = 4096, DRAW_CROWD_FRAME_B = 8192;
constexpr uint32_t DRAW_CMS_SHIFT = 14, DRAW_CMT_SHIFT = 16;
// Per-screen role bits (18..20) for WWE '13 multi-screen stages (applied to both DRAW_MOVIE_SCREEN and coplanar DRAW_SCREEN_STILL).
constexpr uint32_t DRAW_SCREEN_ROLE_SHIFT = 18, DRAW_SCREEN_ROLE_MASK = 7u << DRAW_SCREEN_ROLE_SHIFT;
constexpr uint32_t SCREEN_ROLE_TITANTRON       = 0u; // pid 803 (or 800 fallback): full-frame main Titantron (v=0..1)
constexpr uint32_t SCREEN_ROLE_WALL_WRESTLER   = 1u; // pid 804: wrestler header/walltron 128x64 MVSW atlas
constexpr uint32_t SCREEN_ROLE_MINI_WRESTLER   = 2u; // pid 806: wrestler minitron (v=0.688..1.0 slice of 224x192 titantron.bik)
constexpr uint32_t SCREEN_ROLE_MINI_ARENA      = 3u; // pid 807: arena stock minitron (MOV 128x64 slice)
constexpr uint32_t SCREEN_ROLE_BANNER          = 4u; // pid 809: scrolling arena LED ribbon/banner 512x16 (MVSB / MVAB)
constexpr uint32_t SCREEN_ROLE_WALL_ARENA      = 5u; // pid 801: arena stock header/wall/apron 128x64 MOV atlas
constexpr uint32_t SCREEN_ROLE_TITANTRON_SPLIT = 6u; // pid 808: split main Titantron (v=0..0.687 of 224x192 titantron.bik)
constexpr uint32_t SCREEN_PICTURE = 0xFFFFFFFFu;

struct Fit {                 // WWE '13's aisle fitted onto No Mercy's walk (arena_pack.py NM_RAMP / W13_RAMP), No Mercy's units
    double w13_foot = 787, w13_top = 2124, w13_height = 150;
    double nm_foot = 1500, nm_top = 2300, nm_height = 160;
    double w13_back = 0, nm_back = 0;              // (the stage's entrance and the back of No Mercy's walkable stage: the deck
                                                   //  between the ramp's top and them fitted, behind them moved whole; 0: none)
    double aisle_min = 900, aisle_max = 4000;      // (a mesh is the aisle's when all its points' z lie here, WWE '13's units)
};
// (wwe13crowd 2026-12-01) WWE '13's own rules for a stage's pieces, read from its program (stage_rules): its stage loader
// (8013994C) makes a model of each part 0 .. models_end - 1 (the ring's, the Titantron's movie screens, the cross, the blood are
// other systems' parts); its barricade (80139E88) puts the skinned corner corner_first + i, and with it the part sign_first + i
// (a sign on that corner), at corners[i] (WWE '13's units, a translation; the table at 0x808302F0).
struct StageRules { bool known = false; uint32_t models_end = 0, corner_first = 0, sign_first = 0; std::vector<std::array<float, 3>> corners; };
bool stage_rules(const std::vector<uint8_t>& dol, StageRules& out, std::string& why);
// (wwe13crowd, the stage's own light, 2026-12-01) How WWE '13 lights a stage model in a match, read from its program (light_rules):
//  - 8070A8C4 (each frame, the stage's draw) gives the light set its three lights from the light block's slots 4..6 -- their
//    colours (+0x80 + 0x10 i, clamped to 0..1) and their directions (the columns +0xC0 / +0xD0 / +0xE0) -- and its ambient from slot
//    7 (+0xB0) x 255 (806E7E30); a slot k is the stage light model's node node_base + k (80741254: 44496 + k, part 30000).
//  - 806F28A0 (each stage model) loads them as GX lights: colour x scale (light other_light x scale_one, the others x scale_two),
//    clamped to clamp and truncated; position (x, flip y, flip z) x dist -- in the camera's space: the lights turn with the camera;
//    ambient x amb_mul, clamped and truncated. The model's channel: lit, its points' own colours the material, the ambient register.
//  - A part with l(n) (8013C430 -> 80138FCC) takes the light model's node n's colour x 255 as its ambient for its draw.
struct LightRules {
    bool known = false;
    uint32_t node_base = 0;                        // (slot k's light: node node_base + k)
    uint32_t first_slot = 0, count = 0, amb_slot = 0;
    uint32_t other_light = 0;                      // (the light scaled by scale_one)
    float scale_one = 0, scale_two = 0, clamp = 0, amb_mul = 0, amb_unit = 0, flip = 0, dist = 0;
};
bool light_rules(const std::vector<uint8_t>& dol, LightRules& out, std::string& why);
// (wwe13crowd step 9, the ring) How WWE '13 builds its ring, read from its program (ring_rules; tools/wwe13/ring.py has the
// whole story): the ring object's parts (8013F858: li r4, part) -- the ropes, the turnbuckle hardware, the pads, the mat, the
// post and the aprons of sides 0..3 -- and where its draws put them (800D1A44 the corners, 800D47F0 the aprons): the posts'
// table (0x80873400) and the corners' turns (0x80873440), a quarter turn (the post's turn a corner, added to the pad's), the pad's
// turn step x ((corner + 1) mod 4) + base, the ropes' corner points (+-rope_corner, rope_y - r rope_dy, +-rope_corner), the
// aprons' places (0x8082D3B0) and turn, and the bones the corner's draw places (the hardware's rope end and post end, the pad's).
struct RingRules {
    bool known = false;
    uint32_t rope = 0, link = 0, pad = 0, mat = 0, post = 0, ropes = 0;
    std::array<uint32_t, 4> aprons{};
    std::vector<std::array<float, 3>> posts;
    std::vector<float> turns;
    float turn = 0, pad_step = 0, pad_base = 0, rope_y = 0, rope_dy = 0, rope_corner = 0, apron_turn = 0;
    std::array<std::array<float, 3>, 4> apron_places{};
    uint32_t link_rope_bone = 0, link_post_bone = 0, pad_bone = 0;
};
bool ring_rules(const std::vector<uint8_t>& dol, RingRules& out, std::string& why);

// [wwe13crowd step 4, 2026-11-30] One decoded RGBA8 texture picture (used by stage_pictures, texlist_pictures,
// preview rendering, and native build-time era-accurate WWF logo reconstruction).
struct Picture { uint32_t w = 0, h = 0; std::vector<uint8_t> rgba; };
// Authentic WWF logos decoded natively at build time from the player's own WWF No Mercy base ROM
// (left empty in unit tests so default make_picture output remains byte-identical).
struct WwfLogos {
    Picture scratch;              // WWF Attitude Scratch emblem (RGBA8, native 250x156 un-downscaled crop from No Mercy 0x0077)
    float scratch_pixel_aspect = 2.0f / 3.0f; // horizontal pixel aspect (N64 480x240 -> 4:3 square pixels)
};

// One arena's recipe (its entry of assets\wwe13\arenas.json), with the rules read from the game's program.
struct Recipe {
    std::string stage;                             // "0030"
    StageRules rules;                              // (stage_rules: needed -- without them every model part is drawn where it is)
    LightRules light;                              // (light_rules: needed -- the arena isn't made without its light)
    double scale = 0.836;
    bool fit_aisle = true;
    Fit fit;
    std::vector<std::string> skip;                 // picture-name parts not drawn (how the rest is drawn: the stage's part 50001)
    std::vector<std::string> crowd;                // picture-name parts of the arena's crowd (its piece PIECE_CROWD; the rest its set)
    // (wwe13crowd step 13) the recipe's "screens": picture names of the stage's movie screens (WWE '13's movie parts: their
    // picture is the movie, not in the stage's pictures), looked for among the parts past the stage's models (rules needed)
    std::vector<std::string> screens;
    // Optional stage texture name replacing the stock arena minitron/header slice (v < 0.39 of MOV atlas) when no wrestler video plays.
    std::string mini_still;
    // (wwe13crowd step 7.2) the recipe's "far_tier": the picture-name parts of WWE '13's painted far crowd (the corner sections'
    // rows of 2D people, the upper deck's crowd photo), not made: their places go to the card crowd as stand quads (far_rows), a
    // sloped band of it keeping its surface with the stage's own seat picture (seat_picture, at the size the stage draws it)
    std::vector<std::string> far_tier;
    std::string seat_picture;
    // (wwe13crowd step 7.3) the recipe's "ring_fit": the ring area moved round No Mercy's smaller ring (ring_fit in
    // wwe13_arena.cpp; docs/WWE13.md "The ring area"), WWE '13's units but ring_nm (No Mercy's)
    struct RingFit { bool on = false; double ring_w13 = 335, ring_nm = 280, aisle = 200, outer_x = 730, outer_zp = 730, outer_zm = 970, height = 150; } ring;
    // (wwe13crowd step 9) the recipe's "ring": No Mercy's ring, where WWE '13's ring art is put (its mat's edge and height, its
    // posts, its ropes' corner and heights, No Mercy's units); with it (and ring_prog) the ring's pieces are made
    struct RingArt { bool on = false; double mat_edge = 280, mat_height = 90, post = 270, rope_corner = 230; std::array<double, 3> ropes{ { 140, 175, 210 } }; } ring_art;
    RingRules ring_prog;
    bool walk = false;                             // the arena's own walk (the recipe's "walk"): its pieces' triangles taken for it
    double walk_min = 700, walk_max = 4000;        // (the aisle's parts for it: all their points' z here, WWE '13's units)
    wwe13_walk::Params walk_p;
    WwfLogos wwf_logos;                            // optional ROM-sourced authentic WWF emblems for Attitude Era restoration
};
// The triangles the walk is made from, as the picture has them (No Mercy's world): the aisle's parts', crowd's, and vertical movie screens'.
struct WalkInput { std::vector<wwe13_walk::Tri> set, crowd, screens; };
// The ringside barricade's inner-face polyline extracted from the transformed YOBJ geometry (pid 2 + corners 190..193):
// each segment [ax, az, bx, bz] clockwise with the walkable side on the right of a->b; `back` is the index of the -z back wall.
struct Barricade { std::vector<std::array<int, 4>> segs; int back = -1; };

// bg: the disc's pac/bg/bg.pac, whole. out: the W13A file. False (with why) when the stage isn't there or nothing came out.
// walk (with the recipe's walk): the triangles for the arena's own walk.
// far_rows (with the recipe's far tier): the far crowd's places as stand quads, part 21201's text rows (x z height a corner,
// WWE '13's units / 10), for the stands (wwe13_stands::make_file).
// ring (with the recipe's ring): whether the ring's pieces were made (a stage whose ring can't be made -- no ring parts, a mat
// with no shape -- is made without them: No Mercy's ring art stays; why says why) and No Mercy's ropes' four points' colours
// (top, bottom, out, in): WWE '13's rope picture, lit.
using RopeColours = std::array<std::array<int, 3>, 4>;
// corners: each corner piece's centre (post, pads, hardware: the middle of its box, rounded; No Mercy's first corner's frame) --
// the point the game centres that corner bone's draw object on (as on No Mercy's own corner mesh's points), so its own
// in-view test sees the piece where it is.
struct RingMade { bool made = false; RopeColours ropes{}; std::array<std::array<int, 3>, 3> corners{}; std::string why; };
// Returns true iff `stage` is one of WWE '13's 22 Attitude Era stages (0028..0049, i.e. 0x1C..0x31 per main.dol 0x8013E7F8).
// Modern WWE '13 arenas (0000..0016) are strictly excluded so their WWE branding stays untouched.
inline bool is_attitude_era_stage(const std::string& stage) {
    if (stage.empty()) return false;
    char* end = nullptr;
    const unsigned long n = std::strtoul(stage.c_str(), &end, 10);
    return end && *end == '\0' && n >= 28ul && n <= 49ul;
}

bool make_picture(const std::vector<uint8_t>& bg, const Recipe& r, std::vector<uint8_t>& out, std::string& why,
                  size_t* triangles = nullptr, WalkInput* walk = nullptr, std::string* far_rows = nullptr, RingMade* ring = nullptr,
                  Barricade* barricade = nullptr);
// Extract WWE '13 announce swivel chair (Chair A of pid 7 from stage 0030, centered at (0,0,0) with bottom y=0,
// un-rotated to face +z, at scale 0.95) into a standalone W13A v5 file for native_announce.cpp / arcade_view.cpp.
bool make_chair(const std::vector<uint8_t>& bg, const LightRules& light, std::vector<uint8_t>& out, std::string& why, double scale = 0.95);
// Render a 128x96 RGBA Arena Select preview card (100x74 3x-supersampled overview shot of `w13a` in a 1px white border +
// 52x48 logo box at bottom-right matching ri_wmarenas.cpp) ready for 6-tile CI8 quantization into preview.bin.
bool render_preview(const std::vector<uint8_t>& bg, const std::string& stage, const std::vector<uint8_t>& w13a,
                    const std::string& logo_name, const RingMade* ring, std::vector<uint8_t>& rgba128x96, std::string& why);
// Standalone W13A v5 full-bleed RGBA8 software renderer at arbitrary resolution & supersampling factor
// (keeps MOVE_CAM/0x0010 stage draws so WWE '12 stages render completely alongside WWE '13 & AKI arenas).
bool render_w13a_shot_rgba(const std::vector<uint8_t>& w13a, int out_w, int out_h, int ss,
                           const RingMade* ring, const float eye[3], const float at[3],
                           bool draw_crowd, std::vector<uint8_t>& rgba_out, std::string& why);
// Standalone W13A v5 preview renderer for AKI N64 arenas (draws PIECE_CROWD frame A, supports per-corner pieces 7..18,
// N64 cms/cmt mirror/clamp, custom camera eye/at, and optional decoded RGBA logo picture).
bool render_w13a_preview(const std::vector<uint8_t>& w13a, const Picture* logo_pic, const RingMade* ring,
                         const float eye[3], const float at[3], bool draw_crowd, std::vector<uint8_t>& rgba128x96, std::string& why);

// The pieces, for the tests: BPE (Yuke's byte pairs) and the containers.
bool bpe_unpack(const uint8_t* d, size_t n, std::vector<uint8_t>& out);
// [wwe13crowd 2026-11-30] The containers, for the crowd (wwe13_crowd.cpp; ypac.py's epac / pach): every directory entry of the
// pack with this tag and name, in the pack's order (its offset and size), and a PACH's parts (raw: BPE still packed).
std::vector<std::pair<size_t, size_t>> pack_entries(const std::vector<uint8_t>& b, const std::string& tag, const std::string& name);
std::vector<std::pair<uint32_t, std::vector<uint8_t>>> pach_parts(const std::vector<uint8_t>& b);
// [wwe13crowd step 4, 2026-11-30] The stage's pictures by name (its texture lists, each name's first supported picture, decoded
// to RGBA8 as the arena's picture file has them): the crowd's audience bodies' pictures (aud3d_NN a / b / c, wwe13_stands.cpp).
bool stage_pictures(const std::vector<uint8_t>& bg, const std::string& stage, std::map<std::string, Picture>& out, std::string& why);
// [wwe13crowd step 12, 2026-12-02] A texture list's pictures by name (each name's first supported picture, decoded as above):
// the crowd's sign pictures (audience.pac, wwe13_signs.cpp). False: not a texture list.
bool texlist_pictures(const std::vector<uint8_t>& d, std::map<std::string, Picture>& out);
// [wwe13crowd step 12] A rigid model's first mesh as triangles (yobj.py read(): its points, each corner's point and uv): the
// crowd's sign board (the stage's part 40000). False: not a model, or its first mesh has no uvs.
struct RigidTri { int v[3]; double s[3], t[3]; };
bool rigid_triangles(const std::vector<uint8_t>& part, std::vector<std::array<float, 3>>& points, std::vector<RigidTri>& tris);

// Extract WWE '13 volumetric ground smoke texture ("Smoke0001") from pac/prtcls.pac into a W13F RGBA8 file.
bool make_smoke_fx(const std::vector<uint8_t>& prtcls, std::vector<uint8_t>& out, std::string& why);

// Extract authentic WWE '13 Hell in a Cell textures ("cage_ami", "cell_hone", "cell_pipe")
// from pac/bg/bg.pac -> STG/CELL into a W13C RGBA8 bundle.
bool make_cell_fx(const std::vector<uint8_t>& bg_pac, std::vector<uint8_t>& out, std::string& why);

}  // namespace wwe13_arena
