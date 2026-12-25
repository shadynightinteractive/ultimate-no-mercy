// native_arena_build.cpp -- the arena's stage set and crowd, built natively (wwe13, 2026-11-29).
//
// The ring arena's build (func_8001B548; made again in place at the entrances' end, func_8001C62C) makes the ring -- its mat,
// aprons, floor, the barricade, the corners -- and the stage set (func_8001D8EC; made again in place at the entrances' end,
// func_8001DA6C) and the crowd (func_8001CD34: the light truss, the stands, the far crowd, the four near rows; made again in
// place, func_8001D4D4). These four ran as the mod's MIPS edits of them (mod/gen/patches.py: the set from mod/src/arena.c's
// lists, its own parts array and z; the crowd's lists through arena.c's lists base); now they are the exe's:
//   - func_8001D8EC and 8001DA6C are whole native overrides ("tier": "native"): our own copies of their converted text,
//     changed where the patches had them read arena.c's set (its lists, count, z, parts array; the count built written back
//     for the set's freeing, func_8001DA24, which stays the mod's). Proved play-identical by lockstep parity.
//   - func_8001B548, 8001C62C, 8001CD34 and 8001D4D4 are their proved originals ("tier": "original", the originals tier), their lists read
//     through lift_bases.arena_lists (tools/lift/table_bases.py; proof 1 identical machine code, proof 2 200,000 tests),
//     the base set here from arena.c's own arena_lists before each call.
// arena.c tells the exe where those variables are, once (recomp_arcade_arena_build); the arena chosen is still arena.c's.
//
// An arena with its own set and crowd -- a folder arena whose "picture" is a pieces file the native view draws (the arenas the
// game makes from the player's own WWE '13 disc: content\wwe13_arenas, src/main/wwe13) -- is built from its own data on the
// game's own structures: the same nodes, in the same tree, with the same draw order -- the ring's barricade too (the arena's
// barricade is its set's: native_arena_build_ring.inc, the ring's two functions' proved texts changed only at that group's loads;
// the mat, aprons, floor, corners and ropes stay the ring's until WWE '13's skinned ring parts are decoded) -- each hanging a
// display list of the arena's own (made in the game's heap, as the game's builder makes its own, so the game's own freeing frees it) that names one of the
// arena's pieces (G_EX_ARENA_PIECE: the native view draws that piece of the arena's file there, with the node's matrix, in the
// same scene). No Mercy's set and crowd are not part of such an arena: they are never loaded, so nothing of them is drawn.
// Its part records are empty but for one point at the node (the game centres a node's draw object on its points), kept in the
// node's list's heap block, so the game's own freeing of the set (func_8001DA24, the count built 0) and of the crowd
// (func_8001D354) frees the lists and, with them, the points. The barricade's bones are set up as set_up_bone_part sets up the
// game's, their one-point records freed by the game's free_part_meshes.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <tuple>
#include <vector>
#include "librecomp/game.hpp"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_globals.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "lift_bases.h"

bool arcade_arenas_own_pieces();                            // (arcade_arenas.cpp: the folder arena in play draws its own set and crowd)
bool arcade_arenas_stock_shell_active();                    // (arcade_arenas.cpp: stock No Mercy ring arena enhanced with WWE '13 stadium bowl, rounded barricade & 3D crowd)
bool arcade_arenas_classic_wwe13_active();                  // (arcade_arenas.cpp: WWE '13 arena using classic No Mercy floor, square barricade, 2D crowd & stands)
bool arcade_arenas_own_ring(uint8_t ropes[4][3]);            // ([wwe13crowd step 9] arcade_arenas.cpp: ... and its own ring art)
bool arcade_arenas_ring_corner(int k, int16_t centre[3]);    // ([wwe13crowd step 9] ... and its corner piece k's centre)
bool arcade_arenas_ring_per_corner();                        // (4-color per-corner pieces 7..18 for AKI N64 arenas)
int arcade_arenas_in_play_index();                           // (arcade_arenas.cpp: active folder arena index, or -1)
int arcade_arenas_in_play_game_venue();                      // (arcade_arenas.cpp: 0..9 for stock-based folder arenas, else -1)
bool arcade_arenas_in_play_overrides(std::vector<std::tuple<uint32_t, uint16_t, bool>>& out);
bool arcade_arenas_in_play_bone_overrides(std::vector<std::tuple<uint32_t, uint16_t, bool>>& out);
bool arcade_arenas_in_play_stage_set(std::vector<uint16_t>& meshes, std::vector<uint16_t>& pals);
bool arcade_arenas_in_play_has_rom_files();
namespace arcade_rice { bool arena_has_hires(int arena_idx); }
void arcade_view_stands_built();                             // ([wwe13crowd step 4] arcade_view.cpp: the arena's stands loaded)
namespace native { void crowd_men_from_slots(bool stage_load); }   // ([wwe13crowd step 12] native_crowd.cpp: the match slots' men, for the signs)
namespace native { nm::FileInfo files_info_native(u32 file_arg); }   // (native_files.cpp: file size lookup)
extern "C" void func_8000161C(uint8_t* rdram, recomp_context* ctx);   // add_to_draw_list_once
extern "C" void func_80021B10(uint8_t* rdram, recomp_context* ctx);   // bend_side_ropes

// The native view's command for one of the arena's own pieces (src/main/arcade_view.cpp): w0, then w1 the piece's number.
// (0x64 is the extended commands' opcode, as RT64's G_EX_DRAWBATCH 0x64000034 the full-detail men's; 0x100 is ours.)
constexpr uint32_t G_EX_ARENA_PIECE = 0x64000100u;
// The pieces an arena's file names (src/main/wwe13/wwe13_arena.cpp writes each draw's): its set, its crowd; NONE draws nothing.
// ([wwe13crowd step 9] wwe13_arena.h's PIECE_RING_*) its ring's mat and aprons (in the world), a corner's post, pads and turnbuckle
// hardware (in No Mercy's first corner's frame: each corner's bones turn them).
enum : uint32_t { PIECE_SET = 0, PIECE_CROWD = 1, PIECE_RING_MAT = 2, PIECE_RING_APRON = 3, PIECE_RING_POST = 4, PIECE_RING_PAD = 5,
                  PIECE_RING_LINK = 6, PIECE_RING_CORNER_BASE = 7, PIECE_NONE = 0xFFFFFFFFu };

namespace {

// arena.c's build_vars[]: the address of each variable (B_SET_PARTS: the parts array itself), in this order, then the count.
// ([wwe13crowd step 10] and what the arena's other functions read, native now too -- native_arena_copies.cpp: the close scene's
// lists base, the table's, "no table", the nameplate font's, the entrance effect sets' and the VS screen's tables)
// ([wwe13crowd step 11] and the close shot's bytes, arena_close_tab: native_entrance.cpp's copy of the entrance's step picker)
enum { B_LISTS, B_SET_MESH, B_SET_PAL, B_SET_N, B_SET_Z, B_SET_BUILT, B_SET_PARTS, B_CLOSE, B_TABLE, B_NO_TABLE, B_FONT, B_FX,
       B_VS_PIECES, B_VS_A, B_VS_B, B_CLOSE_TAB, B_ON_BUILD, B_ON_SCENE, B_COUNT };
u32 vars = 0;
const bool qa = std::getenv("WCW_QA_STATE") != nullptr;
// Returns the N64 RDRAM address stored at index `k` of the arena build variable table, or 0 if unregistered.
u32 at(int k) { return vars ? static_cast<u32>(nm::ref<u32>(vars + 4u * static_cast<u32>(k))) : 0u; }
// Reads the 32-bit value of arena build variable `k` from RDRAM, or returns 0 when unavailable.
u32 var(int k) { const u32 a = at(k); return a ? static_cast<u32>(nm::ref<u32>(a)) : 0u; }
unsigned calls[6];                                          // (QA: set built, set made again, crowd built, crowd made again)

// The game's own crowd structure (func_8001CD34): its seven nodes under the root 0x80077ED0, in this order, each with its parts
// array, its list's word, its count of parts (what func_8001D354 frees), its draw order and its height. The four near rows have
// two lists each (the frames func_8001D21C swaps every few frames), at their pair's words.
constexpr u32 CROWD_ROOT = nm::addr::arena_screen_root_bone;
struct CrowdNode { u32 node, parts, list, count; float order; u32 y; };
constexpr CrowdNode CROWD[7] = {
    { nm::addr::arena_screen_bone_0, nm::addr::arena_screen_mesh_0, nm::addr::arena_screen_verts_0, 0xFu, 20000.0f, 0u },          // the stands
    { nm::addr::arena_screen_bone_1, nm::addr::arena_screen_mesh_1, nm::addr::arena_screen_verts_1, 4u, 40000.0f, 0u },           // the far crowd (counted by the venue: at most 4)
    { nm::addr::arena_screen_bone_2, nm::addr::arena_screen_mesh_2, nm::addr::arena_screen_verts_2, 5u, 500.0f, 0x43A50000u },     // the light truss and its two banners, 330 up
    { nm::addr::arena_screen_bone_4, nm::addr::arena_screen_mesh_4, nm::addr::arena_screen_pairs_1, 3u, 2500.0f, 0u },             // near rows: 2 x 3 parts (0x9C apart)
    { nm::addr::arena_screen_bone_5, nm::addr::arena_screen_mesh_5, nm::addr::arena_screen_pairs_2, 9u, 2000.0f, 0u },             //   2 x 9 (0x1D4 apart)
    { nm::addr::arena_screen_bone_6, nm::addr::arena_screen_mesh_6, nm::addr::arena_screen_pairs_3, 0x16u, 1500.0f, 0u },          //   2 x 22 (0x478 apart)
    { nm::addr::arena_screen_bone_7, nm::addr::arena_screen_mesh_7, nm::addr::arena_screen_pairs_4, 0x16u, 500.0f, 0u } };         //   2 x 22
constexpr u32 PAIR_STEP[7] = { 0, 0, 0, 0x9Cu, 0x1D4u, 0x478u, 0x478u };
// which of the arena's pieces each node draws (the stands' node the crowd; the others nothing: the arena's crowd is one piece)
constexpr uint32_t CROWD_PIECE[7] = { PIECE_CROWD, PIECE_NONE, PIECE_NONE, PIECE_NONE, PIECE_NONE, PIECE_NONE, PIECE_NONE };

// Nothing a display list names may be in the exe's own blocks (arcade_packs_native_block, 0x88000000 up): the frame's list
// names a node's points and list as physical addresses (func_800028B4, arcade_scene.cpp: osVirtualToPhysical), and theirs,
// 0x08000000 up, read as a segment's (0x0F: segment 15) -- what the view then walked was other memory, drawn as a list (the
// white screen blocks of builds W2 to W3b, when the barricade bones' list was such a block). The nodes' points and lists are
// in the game's heap, as the game's own builders make theirs (load_model_parts, load_mesh), and freed by its own freeing.

// A list of the arena's own naming piece `piece`, in the game's heap (heap_alloc, as load_model_parts makes the game's lists),
// with the node's one point after it (+16: an N64 vertex, all 0, at the node's place, for the game's centring of a node's draw
// object on its points), so the game's freeing of the list (free_model_parts) frees the point too.
constexpr u32 LIST_POINT = 16u;
// Allocates a display list in the game heap emitting `G_EX_ARENA_PIECE` for `piece` (or an empty end list
// for `PIECE_NONE`), followed by a zeroed 16-byte N64 vertex used to anchor the scene node's draw object.
u32 own_list(uint32_t piece) {
    const u32 l = static_cast<u32>(static_cast<s32>(native::mem_heap_alloc(static_cast<s32>(LIST_POINT + nm::consts::RecordSize::kVertex)).a));
    if (!l) return 0;
    const nm::view::GfxView cmds(l);
    if (piece == PIECE_NONE) {
        cmds[0].w0_u() = 0xDF000000u; cmds[0].w1_u() = 0u;
        cmds[1].w0_u() = 0xDF000000u; cmds[1].w1_u() = 0u;
    } else {
        cmds[0].w0_u() = G_EX_ARENA_PIECE; cmds[0].w1_u() = piece;
        cmds[1].w0_u() = 0xDF000000u; cmds[1].w1_u() = 0u;
    }
    for (u32 k = 0; k < nm::consts::RecordSize::kVertex; k += 4u) nm::ref<u32>(l + LIST_POINT + k) = 0u;
    return l;
}
// An own parts array: `count` empty records (what the game's freeing leaves alone), the first with the one point of `list`
// (none without a list: then no points).
void own_parts(u32 parts, u32 count, u32 list) {
    for (u32 k = 0; k < count * nm::consts::RecordSize::kModelPart; k += 4u) nm::ref<u32>(parts + k) = 0u;
    if (!list) return;
    const nm::view::ModelPartView first_part(parts);
    first_part.point_count() = 1;                       // (+2 its point count)
    first_part.points() = static_cast<s32>(list + LIST_POINT);    // (+0x14 its points)
}

// The ring's groups the arena has of its own (native_arena_build_ring.inc): `count` empty records, no list of the game's (the
// returned list names no piece: the ring's art is the arena's set piece).
s32 own_group(u32 parts, u32 count) { const u32 l = own_list(PIECE_NONE); own_parts(parts, count, l); return (s32)l; }
// ([wwe13crowd step 9] the ring's art) The ring's mat or aprons group, the arena's own: `count` empty records and a list naming its
// ring piece `piece` (load_model_parts' list's place: the group's bone draws it with its own matrix, so it moves with the ring).
s32 own_group_piece(u32 parts, u32 count, u32 piece) { const u32 l = own_list(piece); own_parts(parts, count, l); return (s32)l; }

// A barricade bone of the ring's own path (bone `bone`, its part record `part`, the next bone `next`), set up as the game's own
// set_up_bone_part (func_8000C58C) sets up its barricade's, with no pool -- all but the mesh file it loads (load_mesh): the
// arena's barricade is its set's, so nothing of No Mercy's is read. The record is the one load_mesh leaves for a mesh of one
// point and no triangles: loaded, the point from the heap (alloc_pool_points with no pool, as load_mesh takes it), no command
// lists -- so the bone has no list to draw (its draw object's list word stays the bone's, none: update_arena's per-frame
// switch of the draw object between kinds 1 and 0 finds nothing else), and the game's own freeing (free_part_meshes: the ring
// made again, the venue freed) frees the point. The ring built first sets the bone and clears the record (set_up_bone), the
// ring made again frees it (free_part_meshes): the game's text does that before each of these.
void own_part(u32 bone, u32 part, u32 next, u32 list, const int16_t* centre = nullptr);
// Sets up a ring barricade bone and its one-point dummy part record with no command list for own-pieces arenas.
void own_bone_part(u32 bone, u32 part, u32 next) { own_part(bone, part, next, 0u); }
// ([wwe13crowd step 9] the ring's art) A corner bone of the ring's own path (No Mercy's post, pads or straps of a corner): set up
// as own_bone_part, its part's command list (+0x18, load_mesh's place for a mesh's commands, which set_up_bone_part gives the
// bone's draw object at +0x34) a list naming the arena's corner piece `piece` -- drawn with the bone's own matrix (the corner's
// turn), shown and hidden with the bone as the game's own corner part is -- and its one point at the piece's centre (the arena's
// "corners"): the game centres the bone's draw object on its points (centre_bone_draw_objects) and draws it only when that centre
// is in view (draw_node_in_view), as it does No Mercy's own corner mesh. The game's freeing (free_part_meshes: no pool) frees the
// list with the point.
int corner_build_idx = 0;
// Sets up a ring corner bone (post, pads, or turnbuckle hardware) with a custom arena piece display list
// anchored at that corner piece's centre so frustum culling and bone rotation match stock corner meshes.
void own_corner_part(u32 bone, u32 part, u32 next, u32 piece) {
    int16_t c[3] = { 0, 0, 0 };
    const u32 k = piece - PIECE_RING_POST;
    const u32 corner = u32((corner_build_idx / 3) & 3);
    corner_build_idx++;
    (void)arcade_arenas_ring_corner(int(k), c);
    const u32 draw_piece = arcade_arenas_ring_per_corner() ? (PIECE_RING_CORNER_BASE + corner * 3u + k) : piece;
    own_part(bone, part, next, own_list(draw_piece), c);
}
// Initializes a synthetic one-vertex mesh part record and binds it to `bone`'s draw object with optional
// display list `list` and vertex centre, linking `bone` into the scene draw list and sibling chain.
void own_part(u32 bone, u32 part, u32 next, u32 list, const int16_t* centre) {
    const nm::view::ModelPartView part_view(part);
    const nm::view::BoneView bone_view(bone);
    part_view.pool() = 0;                                                           // (+0x30 its pool: none)
    // load_mesh's part, for one point and no triangles
    const u32 point = static_cast<u32>(native::eng_alloc_pool_points(0, 1));   // alloc_pool_points(no pool, 1): heap_alloc(16)
    if (point) {
        for (u32 k = 0; k < nm::consts::RecordSize::kVertex; k += 4u) nm::ref<u32>(point + k) = 0u; // (the point: at the node, all 0,
        if (centre) {
            const nm::view::VertexView vtx(point);
            vtx.x() = centre[0];
            vtx.y() = centre[1];
            vtx.z() = centre[2];                                                    //  or a corner piece's centre)
        }
    }
    part_view.flag_6() = 0u;                                                        // (+6 the header's flag bit: none)
    part_view.loaded() = 1u;                                                        // (+0 loaded)
    part_view.point_count() = point ? static_cast<s8>(1) : static_cast<s8>(0);      // (+2 its point count)
    part_view.triangle_count() = 0;                                                 // (+1 its triangle count)
    part_view.first_group_size() = 0; part_view.second_group_size() = 0;            // (+4 / +5 its group sizes)
    part_view.points() = static_cast<s32>(point);                                   // (+0x14 its points; +0x18 / +0x1C no commands,
    part_view.commands() = static_cast<s32>(list); part_view.triangle_commands() = 0; //  or +0x18 the corner piece's list)
    // set_up_bone_part's own steps
    bone_view.part_flag_6() = static_cast<u8>(part_view.flag_6());                  // (bone +0x1A: the part's +6)
    bone_view.vertices() = static_cast<s32>(part_view.points());                    // (bone +0xC: its vertices)
    native::eng_give_bone_draw_object(static_cast<s32>(bone), static_cast<s32>(static_cast<s8>(part_view.point_count()))); // give_bone_draw_object
    const nm::view::DrawObjectView draw_obj(bone_view.draw_object());
    draw_obj.flags() = 1;                                                           // (+0 its kind: 1, drawn from its mesh)
    draw_obj.mesh() = static_cast<s32>(part_view.points());                         // (+0x30 its mesh)
    draw_obj.point_count() = static_cast<s16>(static_cast<s8>(part_view.point_count())); // (+0x2C its point count)
    draw_obj.first_point() = static_cast<s16>(static_cast<s8>(part_view.first_point())); // (+0x2E its first point)
    // (+0x34 the part's commands when it has some, else its triangle commands when it has some: a corner piece's list, or neither)
    if (list) draw_obj.pool() = static_cast<s32>(list);
    native::qcs_add_to_draw_list_once(static_cast<s32>(bone));                      // add_to_draw_list_once
    bone_view.parent() = P<void>(0u); bone_view.child() = P<void>(0u); bone_view.next() = P<void>(next); // (its parent, child, next)
}

// Updates `lift_bases.arena_lists` from the active arena's lists base variable, defaulting to stock 0x80050000.
void lists_base() { const u32 b = var(B_LISTS); lift_bases.arena_lists = b ? b : 0x80050000u; }

// RAII guard applying scoped per-arena .cht table overrides (0x80050000..0x80053FFF) strictly during
// this custom arena's ring/stage/crowd build, restoring stock bytes immediately afterward.
struct ScopedArenaOverrides {
    std::vector<std::tuple<uint32_t, uint16_t, bool>> saved;
    ScopedArenaOverrides() {
        std::vector<std::tuple<uint32_t, uint16_t, bool>> ovr;
        if (!arcade_arenas_in_play_overrides(ovr)) return;
        saved.reserve(ovr.size());
        for (const auto& [addr, val, is_byte] : ovr) {
            if (is_byte) {
                saved.emplace_back(addr, static_cast<uint16_t>(nm::ref<u8>(addr)), true);
                nm::ref<u8>(addr) = static_cast<u8>(val);
            } else {
                saved.emplace_back(addr, nm::ref<u16>(addr), false);
                nm::ref<u16>(addr) = val;
            }
        }
    }
    ~ScopedArenaOverrides() {
        for (auto it = saved.rbegin(); it != saved.rend(); ++it) {
            const auto& [addr, orig, is_byte] = *it;
            if (is_byte) nm::ref<u8>(addr) = static_cast<u8>(orig);
            else nm::ref<u16>(addr) = orig;
        }
    }
};

// Sanitizes mod-overridden stock stage mesh entries: if a mod .cht mistyped a non-mesh
// (e.g. a 32-byte CI4 palette like 0x0403/0x0405) into a stage mesh slot, temporarily
// zero it so gcf_load_model_parts cannot read out of bounds (restored by ScopedArenaOverrides).
void sanitize_mod_stage_meshes(u32 set_mesh, s32 n, ScopedArenaOverrides& arena_ovr) {
    for (s32 k = 0; k < n; k++) {
        const u32 addr = set_mesh + 2u * static_cast<u32>(k);
        const u16 fid = nm::ref<u16>(addr);
        if (fid == 0u) continue;
        const nm::FileInfo fi = native::files_info_native(fid);
        if (fi.size < 40) {
            arena_ovr.saved.emplace_back(addr, fid, false);
            nm::ref<u16>(addr) = 0u;
        }
    }
}
}  // namespace
// ([wwe13crowd step 10] native_arena_copies.cpp) arena.c's variable k as it is now (0 before arena.c has told where they are),
// and where it is (B_SET_PARTS: the parts array)
u32 arena_mod_value(int k) { return var(k); }
// Returns the RDRAM address of arena variable `k` from the registered arena build table.
u32 arena_mod_address(int k) { return at(k); }
// ([wwe13crowd step 11] native_entrance.cpp) arena.c's arena_close_tab as it is now: the close shot's bytes, 3 a venue
u32 arena_close_tab_now() { return var(B_CLOSE_TAB); }
// ([wwe13crowd step 11] native_entrance.cpp) arena.c's arena_fx_tab as it is now: the entrance effect sets, 8 bytes a set
u32 arena_fx_tab_now() { return var(B_FX); }
// Refreshes `lift_bases.arena_lists` for callers outside this translation unit before arena list lookups.
void arena_lists_base() { lists_base(); }
namespace {

// Increments diagnostic build counters and logs the first three occurrences of each arena build stage when QA logging is enabled.
void note(int which, bool own) {
    calls[which]++;
    if (qa && calls[which] <= 3u) {
        static const char* const what[6] = { "the stage set built", "the stage set made again", "the crowd built", "the crowd made again",
                                             "the ring built", "the ring made again" };
        std::fprintf(stderr, "[arena build] %s (%u): %s, lists %08X\n", what[which], calls[which], own ? "the arena's own pieces" : "the arena's lists",
                     lift_bases.arena_lists);
    }
}

// The arena's own crowd on the game's structure: each node's parts and list(s), then the tree as func_8001CD34 hangs it.
void own_crowd(void) {
    for (int n = 0; n < 7; n++) {
        const CrowdNode& c = CROWD[n];
        const u32 lists = n >= 3 ? 2u : 1u;
        for (u32 f = 0; f < lists; f++) {
            const uint32_t piece = (n == 1 && arcade_arenas_stock_shell_active()) ? PIECE_SET : CROWD_PIECE[n];
            const u32 l = own_list(piece);
            own_parts(c.parts + f * PAIR_STEP[n], c.count, l);
            nm::ref<u32>(c.list + 4u * f) = l;
        }
    }
    native::eng_init_bone(static_cast<s32>(CROWD_ROOT), 0, 0, 0, 0);
    nm::view::BoneView(CROWD_ROOT).child() = P<void>(CROWD[0].node);
    for (int n = 0; n < 7; n++) {
        const CrowdNode& c = CROWD[n];
        const nm::view::BoneView node_bone(c.node);
        native::eng_init_bone(P<void>(static_cast<s32>(c.node)), 0, 0, static_cast<s32>(c.y), 0);
        native::core_attach_part_mesh_to_bone(P<void>(static_cast<s32>(c.node)), static_cast<s32>(c.parts), static_cast<s32>(static_cast<u32>(nm::ref<u32>(c.list))), 0);
        native::qcs_add_to_draw_list_once(P<void>(static_cast<s32>(c.node)));
        nm::view::DrawObjectView(node_bone.draw_object()).depth_bias() = c.order;
        node_bone.next() = P<void>(n < 6 ? CROWD[n + 1].node : 0u);
        node_bone.parent() = P<void>(CROWD_ROOT);
    }
    native::gameplay_scene_world_matrices(static_cast<s32>(CROWD_ROOT));
}

// ([wwe13crowd step 9] the ring's art) A ring side's rope points, as build_rope_vertices (func_80021980; its original's text, the
// proved original in candidates_orig.json) makes them -- seven places along (0x4A apart from -0xE0), three ropes, four points round
// each (top, bottom, out, in: their heights and depths are bend_side_ropes'), each place's s jittered by the game's own rand as the
// game jitters it (the same draws, in the same order), t from the game's rope table (0x80052850: No Mercy's ropes) -- with the
// colours of the arena's own ring (its arena.json "ring": WWE '13's rope picture, lit) in place of the venue's colour set.
void own_rope_vertices(u32 bone, const uint8_t col[4][3]) {
    const nm::view::VertexView verts(static_cast<u32>(static_cast<s32>(nm::view::BoneView(bone).vertices()))); // (the side's vertex block, 7 x 3 x 4 points)
    u32 idx = 0;
    for (s32 n = 0; n < 7; n++) {
        const s32 along = n * 0x4A - 0xE0;
        for (s32 rope = 0; rope < 3; rope++)
            for (u32 k = 0; k < 4u; k++, idx++) {
                const nm::view::VertexView v = verts[idx];
                v.x() = static_cast<s16>(along);                                 // (+0 x: along the side)
                const s32 r = native::math_next_random();
                const s32 j = r - (((r < 0 ? r + 7 : r) >> 3) * 8);               // (r mod 8, the game's way)
                v.s() = static_cast<s16>((along + (j + 0xE0)) << 5);              // (+8 s)
                v.t() = static_cast<s16>(static_cast<s32>(static_cast<s8>(nm::ref<s8>(nm::addr::arena_rope_uv_table + k))) << 5); // (+0xA t)
                v.r() = col[k][0]; v.g() = col[k][1]; v.b() = col[k][2];
                v.a_() = 0xFFu;
            }
    }
}

}  // namespace

#include "native_arena_build_ring.inc"

// Validates and records the RDRAM address of the arena build variable pointer table published at startup.
void arena_build_told_impl(uint8_t* rdram, uint32_t table) {
    if (!lift_rdram) lift_rdram = rdram;
    const u32 word_count = nm::ref<u32>(table + 4u * B_COUNT);
    if (word_count != B_COUNT + 1u) {
        std::fprintf(stderr, "[arena build] arena.c's table at %08X says %u words, not %d: ignored\n", table, word_count, B_COUNT + 1);
        return;
    }
    vars = table;
    if (qa) std::fprintf(stderr, "[arena build] told: lists %08X, set %08X / %08X / %08X, z %08X, built %08X, parts %08X, close %08X, "
                         "table %08X, no table %08X, font %08X, effects %08X, VS %08X / %08X / %08X, close shot %08X\n", at(B_LISTS),
                         at(B_SET_MESH), at(B_SET_PAL), at(B_SET_N), at(B_SET_Z), at(B_SET_BUILT), at(B_SET_PARTS), at(B_CLOSE),
                         at(B_TABLE), at(B_NO_TABLE), at(B_FONT), at(B_FX), at(B_VS_PIECES), at(B_VS_A), at(B_VS_B), at(B_CLOSE_TAB));
}

// Recomp overlay export entry point receiving the arena build variable table address from `a0`.
void arena_build_export(uint8_t* rdram, recomp_context* ctx) {
    arena_build_told_impl(rdram, _arg<0, uint32_t>(rdram, ctx));
}

namespace native {

// func_8001D8EC, the stage set built: our own copy of its converted text (tools/lift candidates_orig.json, its original proved),
// changed where the mod's patch read arena.c's set -- its parts array, lists, count and z, the count built written back -- and,
// for an arena with its own pieces, its own set: no parts loaded, the arena's set piece the node's list, the node at no place
// (the pieces are in the world's own terms).
void stage_set_build(void) {
    ScopedArenaOverrides arena_ovr;
    const bool own = arcade_arenas_own_pieces();
    note(0, own);
    const u32 parts = own ? (u32)nm::addr::stage_set_parts_default : at(B_SET_PARTS);     // (own: the game's own array, its first record the point)
    s32 n;
    u32 z;

    if (own) {
        const u32 l = own_list(PIECE_SET);
        own_parts(parts, 1, l);
        nm::ref<s32>(nm::addr::stage_set_parts_count) = static_cast<s32>(l);
        n = 0; z = 0;
    } else {
        const int ar_idx = arcade_arenas_in_play_index();
        const int gv = arcade_arenas_in_play_game_venue();
        std::vector<uint16_t> custom_sm, custom_sp;
        const bool has_custom_stage = arcade_arenas_in_play_stage_set(custom_sm, custom_sp);
        const bool mod_stock_stage = (ar_idx >= 0) && (gv >= 0 && gv < 10) &&
            (has_custom_stage || arcade_rice::arena_has_hires(ar_idx) ||
             !arena_ovr.saved.empty() || arcade_arenas_in_play_has_rom_files());
        u32 set_mesh = var(B_SET_MESH);
        u32 set_pal = var(B_SET_PAL);
        u32 tmp_stage_buf = 0u;
        if (has_custom_stage) {
            n = static_cast<s32>(std::min<size_t>(custom_sm.size(), 64u));
            tmp_stage_buf = static_cast<u32>(static_cast<s32>(native::mem_heap_alloc(4 * n).a));
            if (tmp_stage_buf) {
                set_mesh = tmp_stage_buf;
                set_pal = tmp_stage_buf + 2u * static_cast<u32>(n);
                for (s32 k = 0; k < n; k++) {
                    nm::ref<u16>(set_mesh + 2u * static_cast<u32>(k)) = custom_sm[static_cast<size_t>(k)];
                    nm::ref<u16>(set_pal + 2u * static_cast<u32>(k)) = custom_sp[static_cast<size_t>(k)];
                }
                sanitize_mod_stage_meshes(set_mesh, n, arena_ovr);
            } else {
                n = 0;
            }
            z = 0x44BB8000u; // 1500.0f: stock No Mercy stage set Z
        } else if (mod_stock_stage) {
            // Read stock N64 stage set tables (0x800507FC / 0x80050824 / 0x8005084C) so .cht
            // ScopedArenaOverrides and Rice stage texture CRCs apply instead of mod xstage_mesh[].
            const u32 vv = static_cast<u32>(gv);
            set_mesh = nm::ref<u32>(0x800507FCu + 4u * vv);
            set_pal = nm::ref<u32>(0x80050824u + 4u * vv);
            n = static_cast<s32>(nm::ref<s16>(0x8005084Cu + 2u * vv));
            if (n < 0) n = 0;
            if (n > 64) n = 64;
            sanitize_mod_stage_meshes(set_mesh, n, arena_ovr);
            z = 0x44BB8000u; // 1500.0f: stock No Mercy stage set Z
        } else {
            n = static_cast<s32>(var(B_SET_N));
            z = var(B_SET_Z);
        }
        nm::ref<s32>(nm::addr::stage_set_parts_count) = static_cast<s32>(native::gcf_load_model_parts(
            static_cast<s32>(parts), P<s16>(static_cast<s32>(set_mesh)), P<u16>(static_cast<s32>(set_pal)), n).a);
        if (tmp_stage_buf) {
            // Undo any temporary sanitize_mod_stage_meshes entries that pointed into tmp_stage_buf before freeing it.
            arena_ovr.saved.erase(
                std::remove_if(arena_ovr.saved.begin(), arena_ovr.saved.end(),
                               [&](const auto& e) { const u32 a = std::get<0>(e); return a >= tmp_stage_buf && a < tmp_stage_buf + 4u * static_cast<u32>(n); }),
                arena_ovr.saved.end());
            native::mem_heap_free(P<void>(tmp_stage_buf));
        }
    }
    if (at(B_SET_BUILT)) nm::ref<u32>(at(B_SET_BUILT)) = static_cast<u32>(n); // (the count built: the set's freeing, func_8001DA24, reads it)
    const nm::view::BoneView root_bone(nm::addr::stage_set_root_bone);
    const nm::view::BoneView child_bone(nm::addr::stage_set_child_bone);
    native::eng_init_bone(nm::addr::stage_set_root_bone, 0, 0, 0, 0);
    root_bone.child() = P<void>(nm::addr::stage_set_child_bone);
    native::eng_init_bone(nm::addr::stage_set_child_bone, 0, 0, 0, static_cast<s32>(z));
    native::core_attach_part_mesh_to_bone(nm::addr::stage_set_child_bone, static_cast<s32>(parts), static_cast<s32>(nm::ref<s32>(nm::addr::stage_set_parts_count)), 0);
    native::qcs_add_to_draw_list_once(P<void>(nm::addr::stage_set_child_bone));
    nm::view::DrawObjectView(child_bone.draw_object()).depth_bias() = 10000.0f;
    child_bone.next() = P<void>(0u);
    child_bone.parent() = P<void>(nm::addr::stage_set_root_bone);
    native::gameplay_scene_world_matrices(nm::addr::stage_set_root_bone);
}

// func_8001DA6C, the stage set made again in place (the ring made again at the entrances' end): our own copy of its converted
// text, changed as stage_set_build: the parts the count built says freed from arena.c's array, its set loaded again into it
// (the venue argument the original took the lists by is arena.c's set already), or the arena's own set piece again.
void stage_set_rebuild(s32 arg0) {
    ScopedArenaOverrides arena_ovr;
    const bool own = arcade_arenas_own_pieces();
    note(1, own);
    s32 parts_list;
    s32 n;
    (void)arg0;

    const u32 built_parts = at(B_SET_PARTS);
    const u32 built_n = at(B_SET_BUILT) ? static_cast<u32>(nm::ref<u32>(at(B_SET_BUILT))) : 0u;
    // (the set built last: an own one's parts are the game's array's first record, nothing to free in it but the list)
    native::chs_free_model_parts(static_cast<s32>(built_parts), static_cast<s32>(nm::ref<s32>(nm::addr::stage_set_parts_count)), static_cast<s32>(built_n));
    const u32 parts = own ? static_cast<u32>(nm::addr::stage_set_parts_default) : built_parts;
    if (own) {
        parts_list = static_cast<s32>(own_list(PIECE_SET));
        own_parts(parts, 1, static_cast<u32>(parts_list));
        n = 0;
    } else {
        const int ar_idx = arcade_arenas_in_play_index();
        const int gv = arcade_arenas_in_play_game_venue();
        std::vector<uint16_t> custom_sm, custom_sp;
        const bool has_custom_stage = arcade_arenas_in_play_stage_set(custom_sm, custom_sp);
        const bool mod_stock_stage = (ar_idx >= 0) && (gv >= 0 && gv < 10) &&
            (has_custom_stage || arcade_rice::arena_has_hires(ar_idx) ||
             !arena_ovr.saved.empty() || arcade_arenas_in_play_has_rom_files());
        u32 set_mesh = var(B_SET_MESH);
        u32 set_pal = var(B_SET_PAL);
        u32 tmp_stage_buf = 0u;
        if (has_custom_stage) {
            n = static_cast<s32>(std::min<size_t>(custom_sm.size(), 64u));
            tmp_stage_buf = static_cast<u32>(static_cast<s32>(native::mem_heap_alloc(4 * n).a));
            if (tmp_stage_buf) {
                set_mesh = tmp_stage_buf;
                set_pal = tmp_stage_buf + 2u * static_cast<u32>(n);
                for (s32 k = 0; k < n; k++) {
                    nm::ref<u16>(set_mesh + 2u * static_cast<u32>(k)) = custom_sm[static_cast<size_t>(k)];
                    nm::ref<u16>(set_pal + 2u * static_cast<u32>(k)) = custom_sp[static_cast<size_t>(k)];
                }
                sanitize_mod_stage_meshes(set_mesh, n, arena_ovr);
            } else {
                n = 0;
            }
        } else if (mod_stock_stage) {
            const u32 vv = static_cast<u32>(gv);
            set_mesh = nm::ref<u32>(0x800507FCu + 4u * vv);
            set_pal = nm::ref<u32>(0x80050824u + 4u * vv);
            n = static_cast<s32>(nm::ref<s16>(0x8005084Cu + 2u * vv));
            if (n < 0) n = 0;
            if (n > 64) n = 64;
            sanitize_mod_stage_meshes(set_mesh, n, arena_ovr);
        } else {
            n = static_cast<s32>(var(B_SET_N));
        }
        parts_list = nm_arg<s32>(native::gcf_load_model_parts(
            static_cast<s32>(parts), P<s16>(static_cast<s32>(set_mesh)), P<u16>(static_cast<s32>(set_pal)), n));
        if (tmp_stage_buf) {
            arena_ovr.saved.erase(
                std::remove_if(arena_ovr.saved.begin(), arena_ovr.saved.end(),
                               [&](const auto& e) { const u32 a = std::get<0>(e); return a >= tmp_stage_buf && a < tmp_stage_buf + 4u * static_cast<u32>(n); }),
                arena_ovr.saved.end());
            native::mem_heap_free(P<void>(tmp_stage_buf));
        }
    }
    if (at(B_SET_BUILT)) nm::ref<u32>(at(B_SET_BUILT)) = static_cast<u32>(n);
    nm::ref<s32>(nm::addr::stage_set_parts_count) = parts_list;
    native::core_attach_part_mesh_to_bone(nm::addr::stage_set_child_bone, static_cast<s32>(parts), parts_list, 0);
    const nm::view::BoneView child_bone(nm::addr::stage_set_child_bone);
    nm::view::DrawObjectView(child_bone.draw_object()).depth_bias() = 8000.0f;
    child_bone.next() = P<void>(0u);
    child_bone.parent() = P<void>(nm::addr::stage_set_root_bone);
    native::gameplay_scene_world_matrices(nm::addr::stage_set_root_bone);
}

// Applies post-build ring bone transform overrides (e.g. Ring Post Size & Positioning / Ringposts Reach Floor)
// strictly to this custom arena's live ring bones, then refreshes world matrices.
void apply_arena_bone_overrides() {
    std::vector<std::tuple<uint32_t, uint16_t, bool>> bovr;
    if (!arcade_arenas_in_play_bone_overrides(bovr)) return;
    for (const auto& [addr, val, is_byte] : bovr) {
        if (is_byte) nm::ref<u8>(addr) = static_cast<u8>(val);
        else nm::ref<u16>(addr) = val;
    }
    native::gameplay_scene_world_matrices(static_cast<s32>(nm::addr::arena_ring_mesh_slots));
}

// func_8001B548, the ring arena built (the ring, then the crowd, the set, the table): its proved original with the lists through
// the arena's base; or, for an arena with its own pieces, the ring's own path (its barricade its own).
void ring_build(s32 arg0) {
    ScopedArenaOverrides arena_ovr;
    lists_base();
    // Preserve exact stock No Mercy ring, ringside floor, barricade & ramp when Full 3D Crowd is enabled on stock arenas.
    const bool own = arcade_arenas_own_pieces();
    note(4, own);
    if (own) { corner_build_idx = 0; ring_build_own(arg0); return; }
    native::orig_func_8001B548(arg0);
    apply_arena_bone_overrides();
}

// func_8001C62C, the ring made again in place (the entrances' end): the same.
void ring_rebuild(u32 arg0) {
    ScopedArenaOverrides arena_ovr;
    lists_base();
    const bool own = arcade_arenas_own_pieces();
    note(5, own);
    if (own) { corner_build_idx = 0; ring_rebuild_own(arg0); return; }
    native::orig_func_8001C62C(arg0);
    apply_arena_bone_overrides();
}

// ([wwe13crowd step 9] the ring's art) func_80021F38, a ring side's ropes built (set_up_ring_ropes, each side; build_venue): its
// proved original for every arena but one with its own ring art; for that one our own copy of its converted text, changed only
// where it makes the side's rope points: own_rope_vertices (the arena's rope colours) in place of build_rope_vertices. The ropes
// stay No Mercy's -- the same bones, points, lists, bends, pushes and holds -- in WWE '13's rope colour.
void ring_side_ropes(s32 arg0, s32 arg1) {
    ScopedArenaOverrides arena_ovr;
    uint8_t col[4][3];
    if (!arcade_arenas_own_ring(col)) { native::orig_build_ring_side_ropes(arg0, arg1); return; }
    f32 center_x_f;
    s32 bone_setup_ret;
    s32 rope_link_ret;
    s32 render_modes_buf;
    s32 mesh_base;
    s32 mesh_offset;
    s32 segment_center_x;
    s32 segment_idx;
    P<P<void>> rope_obj_slot;
    P<void> side_bone;
    P<void> draw_obj;

    side_bone = (arg0 * static_cast<s32>(nm::consts::RecordSize::kBone)) + nm::addr::ring_rope_side_bones;
    const nm::view::BoneView side_bone_view(side_bone);
    side_bone_view.vertices() = static_cast<s32>(native::mem_heap_alloc(0x540).a);
    render_modes_buf = static_cast<s32>(native::mem_heap_alloc(0xC0).a);
    side_bone_view.display_list() = render_modes_buf;
    native::gea_write_rope_render_modes(render_modes_buf);
    segment_idx = 0;
    rope_obj_slot = nm::ptr<P<void>>(static_cast<u32>(arg0 * 0x28) + nm::addr::ring_side_rope_objects);
    segment_center_x = -0xBB;
    mesh_offset = 0;
    do {
        side_bone_view.draw_object() = P<void>(0u);
        native::eng_give_bone_draw_object(static_cast<s32>(side_bone), 0);
        native::qcs_add_to_draw_list_once(P<void>(side_bone));
        draw_obj = static_cast<P<void>>(side_bone_view.draw_object());
        center_x_f = static_cast<f32>(segment_center_x);
        const nm::view::DrawObjectView draw_obj_view(draw_obj);
        draw_obj_view.flags() = 1;
        draw_obj_view.point_count() = 0x18;
        draw_obj_view.first_point() = 0;
        mesh_base = side_bone_view.vertices();
        segment_center_x += 0x4A;
        segment_idx += 1;
        draw_obj_view.centre_x() = center_x_f;
        draw_obj_view.centre_y() = 200.0f;
        draw_obj_view.mesh() = static_cast<s32>(mesh_base + mesh_offset);
        *rope_obj_slot = draw_obj;
        rope_obj_slot += 4;
        mesh_offset += 0xC0;
    } while (segment_idx < 6);
    own_rope_vertices(static_cast<u32>(static_cast<s32>(side_bone)), col); // (was: build_rope_vertices(the side's bone, arg1))
    native::gea_bend_side_ropes(side_bone_view.vertices(), arg0);
    (void)bone_setup_ret; (void)rope_link_ret; (void)arg1;
}

// func_8001CD34, the crowd built: its proved original with the lists through the arena's base; or the arena's own crowd.
void arena_crowd_build(void) {
    ScopedArenaOverrides arena_ovr;
    lists_base();
    const bool classic_w13 = arcade_arenas_classic_wwe13_active();
    const bool own = (arcade_arenas_own_pieces() && !classic_w13) || arcade_arenas_stock_shell_active();
    note(2, own);
    if (own) { own_crowd(); crowd_men_from_slots(true); arcade_view_stands_built(); return; }     // (the stage's load: a new match's signs)
    // Classic AKI crowd on WWE '12/'13 arenas: use RAW (venue 0) wide-stage N64 crowd layout rather than
    // cramped Backlash (based_on=8, front_z=1470) stands so N64 stands don't cut into wide modern stages.
    const s16 saved_venue = nm::venue();
    if (classic_w13 && saved_venue != 0) nm::venue() = 0;
    native::orig_func_8001CD34();
    if (classic_w13) nm::venue() = saved_venue;
}

// func_8001D4D4, the crowd made again in place: its proved original with the lists through the arena's base; or the arena's
// own crowd again (its lists freed as the game's freeing does, then made as at its build).
void arena_crowd_rebuild(s32 arg0) {
    ScopedArenaOverrides arena_ovr;
    lists_base();
    const bool classic_w13 = arcade_arenas_classic_wwe13_active();
    const bool own = (arcade_arenas_own_pieces() && !classic_w13) || arcade_arenas_stock_shell_active();
    note(3, own);
    if (!own) {
        const s16 saved_venue = nm::venue();
        if (classic_w13 && saved_venue != 0) nm::venue() = 0;
        native::orig_func_8001D4D4(arg0);
        if (classic_w13) nm::venue() = saved_venue;
        return;
    }
    for (int n = 0; n < 7; n++) {
        const u32 lists = n >= 3 ? 2u : 1u;
        for (u32 f = 0; f < lists; f++) {
            native::chs_free_model_parts(static_cast<s32>(CROWD[n].parts + f * PAIR_STEP[n]), static_cast<s32>(static_cast<u32>(nm::ref<u32>(CROWD[n].list + 4u * f))), static_cast<s32>(CROWD[n].count));
            nm::ref<u32>(CROWD[n].list + 4u * f) = 0u;
        }
    }
    own_crowd();
    crowd_men_from_slots(false);                                       // (the same match: its signs kept)
    arcade_view_stands_built();
}

// func_8001ED20, draw_arena_light_flares: keep stock light flares intact on stock arenas (including Full 3D Crowd) and Classic WWE '13 mode.
void arena_light_flares_draw(void) {
    const bool suppress = (arcade_arenas_own_pieces() && !arcade_arenas_classic_wwe13_active());
    if (nm::arena_light_flares_built() == 0 || suppress) return;
    native::orig_draw_arena_light_flares();
}

}  // namespace native

// Native C++ wrapper registering the arena build variable table pointer directly using `lift_rdram`.
void native_arena_build_told(u32 table) {
    arena_build_told_impl(lift_rdram, table);
}

// Registers the `recomp_arcade_arena_build` base export so overlays can publish the arena variable table.
void native_arena_build_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_arena_build", arena_build_export);
}
