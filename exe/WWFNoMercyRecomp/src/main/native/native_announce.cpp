// native_announce.cpp -- Jim Ross and Jerry Lawler at the announce table, natively (wwe13crowd step 10 S5, 2026-12-01).
//
// No Mercy's own models of them (Superstar 0x904: costume 0 JR, costume 1 King), built outside the match's slots and seated
// behind the table in every match with one. Until this step they were the mod's (mod/src/announce.c), run by two hooks on the
// returns of the table's own functions and two MIPS edits of those functions (mod/gen/patches.py); now they are the exe's:
//
//   - func_8001DB4C (the table's set-up, with the arena) -> native::table_setup: the table's own set-up (our copy of its proved
//     converted text, native_arena_copies.inc: the table through the arena's base, the game's "no table" test -- rules 0x100000,
//     the cage -- true for an arena without one), then the announcers made anew for the scene (scene()).
//   - func_8001DF38 (the table, every frame) -> native::table_frame: the table's own frame (our copy, the same way), then theirs
//     (frame()): their pose, where they look, their draw order against the table, their chairs.
//
// The table: four pieces at 0x8007AC40 (0xDC each), state 0x8007D78C (0 standing, 1 breaking, 2 fading, 3 gone); none in a cage.
//
// Their models: the game builds a model only into a match slot's arrays (func_800140B4). A slot is borrowed for it -- every
// per-model array of it (ann_slot.h: six/spec.py MAIN, mod/gen/mkannsave.py) kept, the model loaded, its bones and parts copied out
// to the announcer's own (heap) and the pointers between them moved there, the slot's arrays put back. What the model has on the
// heap (meshes, pictures, its mesh pool) is then the announcer's, freed when the next scene's are made. Its shadow (a model of its
// own the load makes too) is freed straight away and its draw entries taken out of the frame's draw list. Their looks are unpacked
// to this function's own frame on the game's stack, as the game's own builder of a match's men does (func_8000AB9C).
//
// Their poses: No Mercy's (ann_poses.h, from its animations), turned into the bones' matrices the way func_80012BE0 does it for a
// wrestler, every frame; the root placed at the seat.
//
// Their chairs: two meshes of our own (ann_chair.h), served as files 0xFFF0 / 0xFFF1 (the mod's file loader asks: file()), drawn
// with the table's pictures (its dark top, its grey metal).
//
// What they read: the options the mod keeps (mod.toml: "announcers", and the QA ones as the mod's load_settings reads them), the
// commentary's speaker as the exe's own tick last found it (commentary/arcade_commentary.cpp), the arena's "no table" and table
// base as arena.c told them (native_arena_build.cpp), the table top's wall record in play (native_arena_walls.cpp).
//
// THE INTERFACE for the mod's features that are not native yet (each an exe export, declared in mod/src/arcade.h, made in
// mod/recomp/hooks_recomp.c's plat_announce_*; docs/WWE13.md "JR and King, the exe's"):
//   recomp_arcade_announce_frame()               logic.c's frame: the table top kept, a man on the table kept on it, hidden with it
//   recomp_arcade_announce_file(file, dest)      files.c's file loader: the chairs' meshes (size; written to dest when not 0)
//   recomp_arcade_announce_where(xyz)            story.c's story camera: their middle at the table (0: not built)
//   recomp_arcade_announce_owner(node)           tron.c / logic.c QA: whose a model node is
//   recomp_arcade_announce_free()                tron.c: on their feet without a table (drawn by the ring's side, as a Superstar)
//   recomp_arcade_announce_zbuf_wanted()         tron.c: their own depth buffer to be cleared this frame
//   recomp_arcade_announce_zdl_orig(dl)          tron.c's hard camera: the game's own list of one of their pieces
//   recomp_arcade_announce_qa(out)               logic.c QA: their bones, roots, draw flags, King's head pictures and body
//   recomp_arcade_announce_listed()              logic.c QA: the frame's draw-list entries that are theirs
//   recomp_arcade_announce_table_qa(out)         logic.c QA (qa_table): the table's walls moved, its top's corners, men kept
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <variant>
#include "librecomp/game.hpp"
#include "native_direct_call.h"
#include "native_hiac.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "librecomp/helpers.hpp"
#include "librecomp/mods.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "../wwe13/wwe13_cheer.h"

wwe13_cheer::Cheer* arcade_view_cheer();

bool arena_without_table();               // (native_arena_copies.cpp: arena.c's arena_no_table as it is now)
u32 arena_walls_in_play(int which);       // (native_arena_walls.cpp: the walls in play's word `which`)
int arcade_commentary_speaker();          // (commentary/arcade_commentary.cpp: who's talking, as the last tick found it)
char arcade_commentary_speaker_char();    // (commentary/arcade_commentary.cpp: 'J'/'K'/'C'/'T'/'B' or '\0')
int32_t arcade_choice_picked_native();
const char* arcade_choice_comm_tag_native(int32_t choice);
float arcade_arenas_table_dz();           // (arcade_arenas.cpp: -z shift when a folder arena expands the -z barricade)
bool arcade_view_has_ann_chair();         // (arcade_view.cpp: WWE '13 swivel chair model available on disk)
void arcade_view_set_crowd_focus(bool has_ring, float ring_x, float ring_z, bool has_stage, float stage_x, float stage_z, bool is_entrance);
void arcade_view_set_crowd_fighters(const float* xyz, int count);

// the game's functions they call

namespace native {
void table_setup_game(void);   // (native_arena_copies.inc: func_8001DB4C's own work)
void table_frame_game(void);   // (... func_8001DF38's)
uint32_t comm_resolve_booth_for_arena(int arena_choice, const char* arena_tag);
void roster_build_record_host(s32 id_arg, s32 c, u8 out_record[0x4E]);
}  // namespace native

#define NM_SIX 1
#include "ann_slot.h"
#include "ann_poses.h"
#include "ann_chair.h"

bool arcade_arenas_announcers_enabled();
void arcade_wrestlers_pool_budget_native(uint16_t id, int32_t costume, int32_t* out_pts, int32_t* out_cmds);

namespace ann {

// ---- the game's memory ------------------------------------------------------------------------------------------------------
// True when p is an address inside the game's RAM window.
bool game_ptr(u32 p) { return p >= nm::consts::Memory::kRdramMin && p < nm::consts::Memory::kReadableEnd; }

constexpr u32 ANN_ID = 0x904;
constexpr u32 COLE_ID = 0x903;
constexpr s32 COLE_COSTUME = 3;
constexpr u32 ANN_SLOT = 0;                       // the slot borrowed for the build
constexpr u32 kBoneStride = nm::consts::RecordSize::kBone;
constexpr u32 kPartStride = nm::consts::RecordSize::kModelPart;
constexpr u32 kBoneMtxOff = nm::consts::RecordSize::kBoneMatrixOffset;
constexpr u32 kBoneWorldMtxOff = 0x5Cu;
constexpr u32 BONES_SZ = 0x1810u, PARTS_SZ = 0x5B0u;
constexpr u32 SIX_BONES = nm::addr::model_slot_bones;            // the slots' bones (the six-man engine's place for 0x80091CC0)
constexpr u32 SIX_PARTS = nm::addr::model_slot_parts;            // ... their parts (0x800A4050)
constexpr u32 SIX_POOLS = nm::addr::model_slot_mesh_pools;            // ... their mesh pools (0x80070D20)
// Address of match slot k's bone block.
u32 BONES(u32 k) { return SIX_BONES + k * BONES_SZ; }
// Address of match slot k's part records.
u32 PARTS(u32 k) { return SIX_PARTS + k * PARTS_SZ; }
// Address of match slot k's mesh pool record.
u32 POOL(u32 k) { return SIX_POOLS + k * 0x10u; }
constexpr u32 TABLE = nm::addr::announce_table_bones;                // its pieces (bones), 4 x 0xDC
static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler,
              "WrestlerView stride must match RecordSize::kWrestler");
constexpr int SLOTS_CAP = nm::consts::Slots::kMaxWideSlots, SLOTS_MAX = nm::consts::Slots::kMaxEngineSlotCount;
// Typed view of wrestler record slot `sl`.
inline nm::view::WrestlerView wrestler_of(u32 sl) { return nm::view::WrestlerView(nm::addr::wrestler_records)[sl]; }
// Number of wrestlers in the match from the HUD player count (4 if that byte is out of range).
int slots() {
    const int n = static_cast<int>(static_cast<u8>(nm::hud_player_count()));
    return (n < 1 || n > SLOTS_CAP) ? nm::consts::Slots::kStockSlotCount : n;
}
// Number of wrestler slots to scan: the match's count, but never fewer than six.
int slot_span() { const int n = slots(); return n > SLOTS_MAX ? n : SLOTS_MAX; }   // (a loop over every man: six at least)
constexpr u32 ANN_SLOT_COUNT = sizeof(ann_slot_arrays) / sizeof(ann_slot_arrays[0]);

// ---- the options, as the mod reads them (mod/src/logic.c load_settings: mod.toml's) ------------------------------------------
// Reads one mod configuration value as an unsigned number (numbers truncated, booleans 0/1, anything else 0).
u32 option(const char* key) {
    const recomp::config::ConfigValueVariant v = recomp::mods::get_mod_config_value("nomercy_arcade", key);
    if (const uint32_t* u = std::get_if<uint32_t>(&v)) return *u;
    if (const double* d = std::get_if<double>(&v)) return (u32)(s32)*d;      // (as recomp_get_config_u32, the mod's plat_config)
    if (const bool* b = std::get_if<bool>(&v)) return *b ? 1u : 0u;
    return 0u;
}
struct Options {
    bool on = true;            // "announcers": JR and King at the table (F2 > JR & KING AT THE TABLE)
    int qa_stand = 0;          // QA qa_ann_stand: on their feet from the start (2: as with the table broken)
    bool qa_nan = false;       // QA qa_ann_nan: King's pose made not a number from 5 s into a match (the fallback tested)
    bool old_back_plane = false;   // QA qa_table 2: the table's back plane as it was (the bug)
    bool zbuf_on = true;       // QA qa_no_zbuf: their own depth buffer off
    bool read = false;
} opt;
// Loads the announcer options from the mod configuration. The QA-only switches are honoured
// only while qa_mode is set.
void options_read() {
    const u32 qa_on = option("qa_mode");
    opt.on = (option("announcers") != 0) && arcade_arenas_announcers_enabled();
    opt.qa_stand = qa_on ? (int)option("qa_ann_stand") : 0;
    opt.qa_nan = qa_on ? option("qa_ann_nan") != 0 : false;
    opt.old_back_plane = (qa_on == 1 ? (int)option("qa_table") : 0) == 2;
    opt.zbuf_on = !(qa_on && option("qa_no_zbuf"));
    opt.read = true;
}

// ---- the announcers ---------------------------------------------------------------------------------------------------------
struct Announcer {
    u32 bones, parts;          // heap: 28 x 0xDC, 28 x 0x34
    u32 pool[4];               // the mesh pool (func_8001089C's record)
    f32 base[16];              // the model's own scale matrix (0x80069F38 of its slot)
    u8 cls;                    // its body class (0x8006A268)
    u8 hidden[28];             // the bones the model doesn't draw
    f32 r0[28];                // their draw objects' depth bias (+0x24) as the model has it
    u32 chair_bones, chair_parts;   // heap: his chair, 2 pieces (seat and back, legs)
    u32 pics[2];               // (QA) his head's (part 20's) picture and palette, as the load made them (+0x20, +0x24)
    f32 good[20][16];          // his bones' last local matrices that were numbers (a pose that isn't: these instead)
    int have_good;
};
// their costume records' looks (+0x31) and size (No Mercy's roster: ordinal 64, costumes 0 / 1). Only the first ANN_LOOKS_N bytes
// are the looks (what func_8000BAD8 copies to a match record's +0xFC); the rest is the record's +0x48.. (weight, height, music,
// video) and must NOT go into a match record: +0xFC + 0x1D runs 5 bytes into the next record (slot 1's height, size and weight
// became a super heavyweight's, 2026-10-31)
constexpr u32 ANN_LOOKS_N = 0x17;
static_assert(0xFC + ANN_LOOKS_N <= 0x114, "the looks stay inside match record 0");
const u8 ann_looks[2][0x1D] = {
    { 0x06, 0x41, 0x00, 0x74, 0x00, 0x28, 0x00, 0x64, 0x36, 0xAA, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x40, 0x09, 0x00, 0x00, 0x00, 0x33, 0x01, 0xF5, 0x24, 0x13, 0x00, 0x00 },
    { 0x05, 0x30, 0x00, 0xA8, 0x00, 0x00, 0x00, 0x44, 0x36, 0x9A, 0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80, 0x06, 0x00, 0x00, 0x00, 0x32, 0x01, 0xF5, 0x25, 0x13, 0x00, 0x00 },
};
const u8 ann_scale[2] = { 0x00, 0x6A };   // (func_8000A9A8 of the records' heights)
u8 g_cole_looks[ANN_LOOKS_N]{};
u8 g_cole_scale = 0x00u;
bool g_cole_cached = false;
char ann_seat_char[2] = { '\0', '\0' };   // 'J', 'K', 'C', or '\0' for empty seat
Announcer ann[2];

bool ensure_cole_looks() {
    if (g_cole_cached) return true;
    const bool had_app = game_ptr(static_cast<u32>(nm::appearance_file()));
    if (!had_app) native::menu_load_roster_files();
    if (game_ptr(static_cast<u32>(nm::appearance_file()))) {
        u8 rec[0x4E]{};
        native::roster_build_record_host(static_cast<s32>(COLE_ID), COLE_COSTUME, rec);
        for (u32 i = 0; i < ANN_LOOKS_N; i++) g_cole_looks[i] = rec[0x31u + i];
        g_cole_scale = static_cast<u8>(native::core_size_code_scale(rec[0x4Au]));
        g_cole_cached = true;
    }
    if (!had_app) native::menu_free_roster_files();
    return g_cole_cached;
}

int ann_built, ann_no_table, ann_broken, ann_frames;
f32 ann_stand[2];                  // 0 seated .. 1 standing
f32 ann_dodge[2];                  // how far each has stepped aside (along the table)
int ann_dodge_t[2];
s32 ann_flinch[2];                 // frames into a flinch (0: none)
f32 ann_talk_w[2], ann_flinch_w[2], ann_look[2];
s32 ann_talk_t[2], ann_talk_side[2], ann_cool[2];
u32 rnd_state = 0x1234567u;
// Small linear-congruential random number in 0..n-1, used for the idle talk timing.
u32 rnd(u32 n) { rnd_state = rnd_state * 1103515245u + 12345u; return (rnd_state >> 16) % n; }
u32 dbg_builds, dbg_fail, dbg_frames, dbg_draw[2], dbg_zwraps, dbg_top_at, dbg_kept;
f32 dbg_eye[3];
// JR's x, King's x, their z, yaw (up to the table, their chairs clear of the barricade, z -690: 2026-10-27, they sat on its line at
// -692, the chairs half in it, their arms out to the table)
const f32 SEAT[4] = { -55.0f, 55.0f, -637.0f, 0.0f };
int ann_free;                      // (on their feet without a table: drawn by the ring's side, as a Superstar: the mod's tron.c)
constexpr f32 ANN_TABLE_BACK = -612.0f;   // the table's back edge (moved up: -687 + ANN_TABLE_UP): a camera behind it, behind the table

// (QA: the frame's draw-list entries that are the announcers' -- an entry's +4 is its bone, in an announcer's own block)
u32 listed() {
    u32 n = 0;
    const s16 c = nm::draw_list_count();
    const P<u32> draw_list = nm::ptr<u32>(nm::addr::frame_draw_list);
    for (s16 i = 0; i < c && i < 8192; i++) {
        const u32 d = draw_list[i];
        if (!game_ptr(d)) continue;
        const u32 bone = static_cast<u32>(static_cast<s32>(nm::view::DrawObjectView(d).word_4()));
        for (int k = 0; k < 2; k++)
            if (ann[k].bones && bone >= ann[k].bones && bone < ann[k].bones + BONES_SZ) n++;
    }
    return n;
}

// Byte-by-byte copy inside game memory.
void copy(u32 d, u32 s, u32 n) {
    for (u32 i = 0; i < n; i++) nm::ref<u8>(d + i) = static_cast<u8>(nm::ref<u8>(s + i));
}
// Address of entry k of the relocated per-slot array whose stock (original) address is given; 0 if unknown.
u32 arr_at(u32 stock, u32 k) {
    for (u32 i = 0; i < ANN_SLOT_COUNT; i++)
        if (ann_slot_arrays[i].stock == stock) return ann_slot_arrays[i].at + k * ann_slot_arrays[i].size;
    return 0;
}

// ---- the game's functions they use ------------------------------------------------------------------------------------------
// Allocates from the game's heap; returns the block address (0 on failure).
u32 heap_alloc(u32 size) { return native::mem_heap_alloc(size).a; }
// Returns a block to the game's heap.
void heap_free(u32 p) { native::mem_heap_free(p); }

// ---- the depth test between them ------------------------------------------------------------------------------------------
// The game draws no depth buffer at all: every piece of everyone in the order of its distance (its centre's). Close up from the
// side, a piece of the far one came after a piece of the near one -- JR's arm through King's chest (2026-10-28). So the two of them
// draw with a depth buffer of their own (the frame's size, cleared where the frame's scene starts: the mod's tron.c, which asks
// zbuf_wanted()): each piece's list copied with its render mode's depth compare and update on (the piece's own E2 render mode) and
// the RSP's depth on, called, then its render mode as it was. Nothing else writes or tests depth.
constexpr u32 ANN_ZDL = 0x806F0000u;      // the pieces' lists (expansion RAM, empty in a match: 0x806D0000..0x8077FFFF)
constexpr u32 ANN_ZDL_SLOT = 0x140u;      // (40 commands each)
constexpr u32 ANN_ZDL_CMDS = 32u;
u32 zdl_orig[2][28];
// Given the address of one of the depth-wrapped lists, returns the game's original display list
// for that piece; any other address is returned unchanged.
u32 zdl_original(u32 dl) {                // (the hard camera's picture: their lists as the game has them)
    if (dl < ANN_ZDL || dl >= ANN_ZDL + 56u * ANN_ZDL_SLOT) return dl;
    const u32 k = (dl - ANN_ZDL) / ANN_ZDL_SLOT;
    return zdl_orig[k / 28u][k % 28u] ? zdl_orig[k / 28u][k % 28u] : dl;
}
// True when the announcers exist and their private depth buffer is enabled.
bool zbuf_wanted() { return ann_built && opt.zbuf_on; }
// Gives bone b of announcer `who` a wrapped copy of its display list (draw object d, list at
// +0x34) that turns depth compare/update on around the triangle branch. With the depth buffer
// switched off the original list is put back instead.
void zwrap(int who, u32 b, u32 d) {
    const u32 w = ANN_ZDL + ((u32)who * 28u + b) * ANN_ZDL_SLOT;
    const nm::view::DrawObjectView dobj(d);
    const u32 dl = static_cast<u32>(static_cast<s32>(dobj.pool()));
    if (!opt.zbuf_on) { if (dl == w && zdl_orig[who][b]) dobj.pool() = static_cast<s32>(zdl_orig[who][b]); return; }
    if (dl == w) return;                                             // (made already, the game's list unchanged)
    if (!game_ptr(dl)) return;
    // the piece's own list: its state (render mode, combiner, texture), then a branch to its triangles
    const nm::view::GfxView src_dl(dl);
    const nm::view::GfxView out_dl(w);
    u32 n = 0, rm = 0, out_idx = 0;
    for (; n < ANN_ZDL_CMDS; n++) {
        u32 w0 = src_dl[n].w0_u(), w1 = src_dl[n].w1_u();
        const u32 op = w0 >> 24;
        if (op == 0xDFu) break;
        if (op == 0xE2u && w0 == 0xE200001Cu) { rm = w1; w1 |= 0x30u; }      // (Z_CMP | Z_UPD)
        if (op == nm::consts::Gbi::kOpDE && ((w0 >> 16) & 0xFFu) == 1u) {    // its branch: called, then put back
            out_dl[out_idx].w0_u() = 0xD9FFFFFFu; out_dl[out_idx].w1_u() = 0x00000001u; out_idx++;    // G_ZBUFFER
            out_dl[out_idx].w0_u() = 0xDE000000u; out_dl[out_idx].w1_u() = w1; out_idx++;
            out_dl[out_idx].w0_u() = 0xD9FFFFFEu; out_dl[out_idx].w1_u() = 0u; out_idx++;
            if (rm) { out_dl[out_idx].w0_u() = 0xE200001Cu; out_dl[out_idx].w1_u() = rm; out_idx++; }
            out_dl[out_idx].w0_u() = 0xDF000000u; out_dl[out_idx].w1_u() = 0u;
            zdl_orig[who][b] = dl;
            dobj.pool() = static_cast<s32>(w);
            dbg_zwraps++;
            return;
        }
        if (op == nm::consts::Gbi::kOpDE || op == 0x01u || op == nm::consts::Gbi::kOpMtx || op == 0xDCu || op == 0xFDu) {
            if (op != nm::consts::Gbi::kOpDE && op != 0xFDu) return;                      // (not the shape looked for: left as it is)
        }
        out_dl[out_idx].w0_u() = w0; out_dl[out_idx].w1_u() = w1; out_idx++;
    }
}

// ---- the models -------------------------------------------------------------------------------------------------------------
// what the model has on the heap (func_8000D3F8 without its draw object: that one is the last scene's)
void free_part(u32 part) {
    const nm::view::ModelPartView p(part);
    if (!static_cast<u8>(p.loaded())) return;
    p.loaded() = 0u;
    if (static_cast<u32>(static_cast<s32>(p.block()))) { heap_free(static_cast<u32>(static_cast<s32>(p.block()))); }
    else {
        if (static_cast<u32>(static_cast<s32>(p.points())) && !static_cast<u32>(static_cast<s32>(p.pool())))
            heap_free(static_cast<u32>(static_cast<s32>(p.points())));
        if (static_cast<u32>(static_cast<s32>(p.commands())) && !static_cast<u32>(static_cast<s32>(p.pool())))
            heap_free(static_cast<u32>(static_cast<s32>(p.commands())));
        if (static_cast<u32>(static_cast<s32>(p.triangle_commands())) && !static_cast<u32>(static_cast<s32>(p.pool())))
            heap_free(static_cast<u32>(static_cast<s32>(p.triangle_commands())));
    }
    p.block() = 0; p.points() = 0; p.commands() = 0; p.triangle_commands() = 0;
    if (static_cast<u32>(static_cast<s32>(p.picture()))) heap_free(static_cast<u32>(static_cast<s32>(p.picture())));
    if (static_cast<u32>(static_cast<s32>(p.palette()))) heap_free(static_cast<u32>(static_cast<s32>(p.palette())));
    p.picture() = 0; p.palette() = 0;
}
// Frees an announcer's chair: each piece's draw object and part data, then the bone and part blocks.
void free_chair(Announcer* a) {
    if (!a->chair_bones) return;
    for (u32 j = 0; j < 2; j++) {
        const nm::view::BoneView b(a->chair_bones + j * kBoneStride);
        if (static_cast<u32>(static_cast<s32>(b.display_list()))) heap_free(static_cast<u32>(static_cast<s32>(b.display_list())));
        free_part(a->chair_parts + j * kPartStride);
    }
    heap_free(a->chair_bones); heap_free(a->chair_parts);
    a->chair_bones = a->chair_parts = 0;
}
// Frees everything an announcer owns on the heap: chair, per-bone draw objects and parts,
// the mesh pool buffers, and the bone/part blocks themselves.
void teardown(Announcer* a) {
    free_chair(a);
    if (!a->bones) return;
    for (u32 b = 0; b < 28; b++) {
        const nm::view::BoneView bone(a->bones + b * kBoneStride);
        if (static_cast<u32>(static_cast<s32>(bone.display_list()))) heap_free(static_cast<u32>(static_cast<s32>(bone.display_list())));
        free_part(a->parts + b * kPartStride);
    }
    if (a->pool[0]) heap_free(a->pool[0]);
    if (a->pool[2]) heap_free(a->pool[2]);
    heap_free(a->bones);
    heap_free(a->parts);
    a->bones = a->parts = 0;
    a->pool[0] = a->pool[1] = a->pool[2] = a->pool[3] = 0;
    a->have_good = 0;
}

// func_800140B4 (a slot's model loaded) without its shadow model and with the hat left on: in a match the game takes the headgear
// off (0x80091CB4: desc +0x254 & 0x80, skel.c leaves the hat out); JR keeps his. `looks` is 0x68 bytes of game memory, zeroed (a
// byte the unpack never writes -- 0x02 -- is then 0, as it always was for them).
void load_model(u32 k, s32 id, s32 costume, u32 looks) {
    nm::ref<u16>(arr_at(nm::addr::announce_slot_id_a, k)) = static_cast<u16>(id);
    nm::ref<u16>(arr_at(nm::addr::announce_slot_id_b, k)) = static_cast<u16>(id);
    nm::ref<u8>(arr_at(nm::addr::announce_slot_costume_byte, k)) = static_cast<u8>(costume);
    for (u32 b = 0; b < 28; b++) {
        native::misc_set_up_bone(static_cast<s32>(BONES(k) + b * kBoneStride), static_cast<s32>(PARTS(k) + b * kPartStride), (s32)4, 0u, 0u, 0u);
        native::eng_give_bone_draw_object(P<void>(BONES(k) + b * kBoneStride), (s32)0);
    }
    int32_t pool_pts = 900;
    int32_t pool_cmds = 0x514;
    arcade_wrestlers_pool_budget_native(static_cast<uint16_t>(id & 0xFFFF), static_cast<int32_t>(costume), &pool_pts, &pool_cmds);
    native::qcs_allocate_mesh_pool(P<void>(POOL(k)), static_cast<s32>(pool_pts), static_cast<s32>(pool_cmds));
    nm::ref<u16>(arr_at(nm::addr::announce_slot_costume_word, k)) = static_cast<u16>(costume);
    for (u32 i = 0; i < 0x68u; i += 4) nm::ref<u32>(looks + i) = 0u;
    const u32 packed = static_cast<u32>(native::core_superstar_packed_looks(id, costume));
    native::parts_unpack(packed, looks);
    nm::hats_off() = 0;
    nm::model_build_area_change() = static_cast<s8>(static_cast<s32>(nm::match_area_changed()) != 0);
    const s32 size = (s32)(s16)static_cast<s32>(native::core_superstar_size(id, costume));
    native::gwm_build_model_from_looks((s32)k, looks, size);
    nm::hats_off() = 1;
    const u32 h = arr_at(nm::addr::announce_table_handle_table, k);
    for (u32 i = 0; i < 2; i++) {
        if (static_cast<u32>(nm::ref<u32>(h + i * 4u))) {
            heap_free(static_cast<u32>(nm::ref<u32>(h + i * 4u)));
            nm::ref<u32>(h + i * 4u) = 0u;
        }
    }
    native::skel_textures(P<void>(arr_at(nm::addr::announce_table_skel_table, k)), (s32)k, (s32)0);
    native::skel_textures(P<void>(arr_at(nm::addr::announce_table_skel_table, k)), (s32)k, (s32)1);
    nm::ref<u8>(arr_at(nm::addr::announce_slot_active_flag, k)) = 1u;
}

// ---- their chairs -----------------------------------------------------------------------------------------------------------
constexpr u32 ANN_FILE_CHAIR = 0xFFF0u;
constexpr u32 G_EX_ANN_CHAIR = 0x64000101u;
// Serves the two built-in chair meshes as files 0xFFF0 (top) and 0xFFF1 (legs). Copies the
// data to dest when it is nonzero and returns the size; 0 for any other file number.
u32 file(u32 f, u32 dest) {
    const u8* m; u32 n;
    if (f == ANN_FILE_CHAIR) { m = ann_chair_top; n = sizeof(ann_chair_top); }
    else if (f == ANN_FILE_CHAIR + 1) { m = ann_chair_legs; n = sizeof(ann_chair_legs); }
    else return 0;
    if (dest) for (u32 i = 0; i < n; i++) nm::ref<u8>(dest + i) = m[i];
    return n;
}
// Builds an announcer's chair on the heap. When the swivel-chair model is available it makes a
// single bone whose list is one extended draw command; otherwise two bones using the built-in
// meshes and the table's pictures. Returns 1 on success, 0 if the heap is out of room.
int build_chair(Announcer* a) {
    const u32 bones = heap_alloc(2u * kBoneStride), parts = heap_alloc(2u * kPartStride);
    if (!bones || !parts) { if (bones) heap_free(bones); if (parts) heap_free(parts); return 0; }
    for (u32 q = 0; q < 2u * kBoneStride; q += 4u) nm::ref<u32>(bones + q) = 0u;
    for (u32 q = 0; q < 2u * kPartStride; q += 4u) nm::ref<u32>(parts + q) = 0u;
    // Swivel chair available: one bone with a tiny display list holding the extended chair command.
    if (arcade_view_has_ann_chair()) {
        const nm::view::BoneView b(bones);
        const nm::view::ModelPartView p(parts);
        native::misc_set_up_bone(b.addr(), static_cast<s32>(p.addr()), (s32)0, 0u, 0u, 0u);
        const u32 point = heap_alloc(16u), list = heap_alloc(16u);
        if (!point || !list) {
            if (point) heap_free(point);
            if (list) heap_free(list);
            heap_free(bones); heap_free(parts);
            return 0;
        }
        for (u32 k = 0; k < 16u; k += 4u) nm::ref<u32>(point + k) = 0u;
        nm::view::VertexView(point).y() = static_cast<s16>(50);                  // center (0, 50, 0)
        const nm::view::GfxView glist(list);
        glist[0].w0_u() = G_EX_ANN_CHAIR; glist[0].w1_u() = 0u;
        glist[1].w0_u() = 0xDF000000u; glist[1].w1_u() = 0u;
        p.pool() = 0;
        p.loaded() = 1u; p.point_count() = 1;
        p.points() = static_cast<s32>(point); p.commands() = static_cast<s32>(list);
        b.vertices() = static_cast<s32>(point);
        native::eng_give_bone_draw_object(b.addr(), (s32)1);
        const nm::view::DrawObjectView d(b.draw_object());
        if (d) {
            d.flags() = 1;
            d.centre_x() = 0.0f; d.centre_y() = 50.0f; d.centre_z() = 0.0f;
            d.point_count() = 1; d.first_point() = 0;
            d.mesh() = static_cast<s32>(point); d.pool() = static_cast<s32>(list);
            native::qcs_add_to_draw_list_once(b.addr());
        }
        a->chair_bones = bones; a->chair_parts = parts;
        return 1;
    }
    // Fallback: two pieces (seat/back and legs) from the built-in mesh files.
    for (u32 j = 0; j < 2; j++) {
        const u32 b = bones + j * kBoneStride, p = parts + j * kPartStride;
        native::misc_set_up_bone(b, static_cast<s32>(p), (s32)0, 0u, 0u, 0u);
        native::brc_set_up_bone_part(b, P<void>(p), 0u, (s32)(ANN_FILE_CHAIR + j), 0u, 0u, 0u);
        native::misc_set_part_picture(static_cast<s32>(p), (s32)(j ? 0x7B4 : 0x7B6), (s32)(j ? 0x7B3 : 0x7B5));
    }
    a->chair_bones = bones; a->chair_parts = parts;
    return 1;
}

// If pointer p lies inside [from, from+size) return it rebased onto `to`; otherwise unchanged.
u32 moved(u32 p, u32 from, u32 size, u32 to) { return (p >= from && p < from + size) ? p - from + to : p; }

// the heap's free bytes (func_800007D4's free list: {next, size in 16s}, from *0x800435F0)
u32 heap_free_bytes() {
    const u32 p0 = static_cast<P<void>>(nm::heap_free_list()).a;
    u32 p = p0, tot = 0;
    for (int i = 0; p && i < 4096; i++) {
        const nm::view::FreeBlockView fb(p);
        tot += static_cast<u32>(static_cast<s32>(fb.units())) * 16u;
        p = static_cast<P<void>>(fb.next()).a;
        if (p == p0) break;
    }
    return tot;
}
constexpr u32 ANN_HEAP_NEED = 0x60000u;      // a model's pieces with room to spare (the match's own come first)

// Builds one announcer's model (JR = 0x904/0, King = 0x904/1, Cole = 0x903/3) by borrowing match slot 0: saves the
// slot's arrays, loads the model there, copies bones and parts to the announcer's own heap blocks
// and re-points every reference, trims the draw list, then restores the slot. Returns 1 on
// success, 0 when the heap is too low or an allocation fails.
int build(Announcer* a, u32 sup_id, s32 costume, const u8* packed_looks, u8 scale_byte) {
    const u32 k = ANN_SLOT;
    u32 tot = 0;
    if (heap_free_bytes() < ANN_HEAP_NEED) { dbg_fail++; return 0; }
    for (u32 i = 0; i < ANN_SLOT_COUNT; i++) tot += ann_slot_arrays[i].size;
    const u32 looks_off = (tot + 7u) & ~7u;
    const u32 save = heap_alloc(looks_off + 0x68u);
    const u32 looks = save ? (save + looks_off) : 0u;
    const u32 bones = heap_alloc(BONES_SZ), parts = heap_alloc(PARTS_SZ);
    if (!save || !bones || !parts) {
        if (save) heap_free(save);
        if (bones) heap_free(bones);
        if (parts) heap_free(parts);
        dbg_fail++;
        return 0;
    }
    // Save every per-slot array of the borrowed slot (and its native MatchInfo record).
    const nm::native_data::MatchInfo match_info_keep = nm::state::tier2().match_info[k];
    u32 o = 0;
    for (u32 i = 0; i < ANN_SLOT_COUNT; i++) {
        const u32 at = ann_slot_arrays[i].at + k * ann_slot_arrays[i].size;
        copy(save + o, at, ann_slot_arrays[i].size); o += ann_slot_arrays[i].size;
    }
    // what the load frees or reuses: the slot's mesh pool, its two scratch buffers
    const nm::view::MeshPoolView pool_v(POOL(k));
    pool_v.points() = 0; pool_v.commands() = 0;
    const u32 handles = arr_at(nm::addr::announce_table_handle_table, k);
    nm::ref<u32>(handles) = 0u; nm::ref<u32>(handles + 4u) = 0u;
    const s16 n0 = nm::draw_list_count();
    // the match's records (func_8000A690 finds a Superstar's by ID and costume): the first one, his for now
    u8 rec_keep[0x114];
    for (u32 i = 0; i < 0x114u; i++) rec_keep[i] = nm::ref<u8>(nm::addr::entrant_match_records + i);
    const u16 id_keep = nm::entrant_ids();
    const u8 c_keep = nm::entrant_costumes();
    nm::entrant_ids() = static_cast<u16>(sup_id); nm::entrant_costumes() = static_cast<u8>(costume);
    for (u32 i = 0; i < ANN_LOOKS_N; i++) nm::ref<u8>(nm::addr::entrant_record_packed_looks + i) = packed_looks[i];   // (+0xFC..+0x112: record 0)
    nm::entrant_record_size() = scale_byte;

    load_model(k, static_cast<s32>(sup_id), costume, looks);

    for (u32 i = 0; i < 0x114u; i++) nm::ref<u8>(nm::addr::entrant_match_records + i) = rec_keep[i];
    nm::entrant_ids() = id_keep; nm::entrant_costumes() = c_keep;

    // the bones and parts, moved to the announcer's own
    const u32 slot_bones = BONES(k), slot_parts = PARTS(k);
    copy(bones, slot_bones, BONES_SZ);
    copy(parts, slot_parts, PARTS_SZ);
    for (u32 b = 0; b < 28; b++) {
        const nm::view::BoneView bone(bones + b * kBoneStride);
        bone.parent() = P<void>(moved(static_cast<P<void>>(bone.parent()).a, slot_bones, BONES_SZ, bones));
        bone.child() = P<void>(moved(static_cast<P<void>>(bone.child()).a, slot_bones, BONES_SZ, bones));
        bone.next() = P<void>(moved(static_cast<P<void>>(bone.next()).a, slot_bones, BONES_SZ, bones));
        for (u32 d = static_cast<P<void>>(bone.draw_object()).a, n = 0; d && n < 8; d = nm::view::DrawObjectView(d).next_u(), n++) {
            const nm::view::DrawObjectView dobj(d);
            dobj.word_4() = static_cast<s32>(moved(static_cast<u32>(static_cast<s32>(dobj.word_4())), slot_bones, BONES_SZ, bones));
        }
        a->hidden[b] = (b >= 25 && static_cast<P<void>>(bone.parent()).a && static_cast<u32>(static_cast<s32>(bone.vertices())))
                           ? 0
                           : static_cast<u8>(static_cast<u8>(bone.hidden()) & nm::consts::WrestlerFlags::Misc::kBoneHidden);   // (a hat shown)
        const nm::view::DrawObjectView head_dobj(bone.draw_object());
        a->r0[b] = head_dobj ? static_cast<f32>(head_dobj.depth_bias()) : 0.0f;
    }
    // the parts' joining pieces (the chin to the neck, the chest to the waist...: +0x28 / +0x2C, drawn on the bone's own) point at
    // the slot's bones as well
    for (u32 b = 0; b < 28; b++) {
        const nm::view::ModelPartView part(parts + b * kPartStride);
        const u32 joins[2] = {
            static_cast<u32>(static_cast<s32>(part.group_a())),
            static_cast<u32>(static_cast<s32>(part.group_b())),
        };
        for (u32 ji = 0; ji < 2; ji++)
            for (u32 d = joins[ji], n = 0; game_ptr(d) && n < 8; d = nm::view::DrawObjectView(d).next_u(), n++) {
                const nm::view::DrawObjectView dobj(d);
                dobj.word_4() = static_cast<s32>(moved(static_cast<u32>(static_cast<s32>(dobj.word_4())), slot_bones, BONES_SZ, bones));
            }
    }
    // the neck piece (4): drawn over the chin as a white patch on these two (the head and chest meet without it)
    a->hidden[4] = nm::consts::WrestlerFlags::Misc::kBoneHidden;
    nm::view::BoneView(bones + 4u * kBoneStride).hidden() = nm::consts::WrestlerFlags::Misc::kBoneHidden;
    for (u32 i = 0; i < 4; i++) a->pool[i] = nm::ref<u32>(POOL(k) + i * 4u);
    const nm::view::ModelPartView head_part(parts + 20u * kPartStride);
    a->pics[0] = static_cast<u32>(static_cast<s32>(head_part.picture()));   // (the head's picture, palette)
    a->pics[1] = static_cast<u32>(static_cast<s32>(head_part.palette()));
    const u32 st = arr_at(nm::addr::announce_slot_state, k);
    for (u32 i = 0; i < 16; i++) a->base[i] = nm::ref<f32>(st + 0x18u + i * 4u);
    a->cls = nm::ref<u8>(arr_at(nm::addr::announce_slot_class, k));
    // the frame's draw list: the load's entries kept only for the announcer's bones (the shadow's out)
    const s16 n = nm::draw_list_count();
    const P<u32> draw_list = nm::ptr<u32>(nm::addr::frame_draw_list);
    s16 w = n0;
    for (s16 i = n0; i < n; i++) {
        const u32 d = draw_list[i];
        const u32 bone = static_cast<u32>(static_cast<s32>(nm::view::DrawObjectView(d).word_4()));
        if (bone >= bones && bone < bones + BONES_SZ) draw_list[w++] = d;
    }
    nm::draw_list_count() = w;
    // the slot as it was
    nm::state::tier2().match_info[k] = match_info_keep;
    o = 0;
    for (u32 i = 0; i < ANN_SLOT_COUNT; i++) {
        const u32 at = ann_slot_arrays[i].at + k * ann_slot_arrays[i].size;
        copy(at, save + o, ann_slot_arrays[i].size); o += ann_slot_arrays[i].size;
    }
    heap_free(save);
    a->bones = bones; a->parts = parts;
    return 1;
}

// ---- the table, moved up toward the ring (ANN_TABLE_UP) so they sit at it -----------------------------------------------------
// (each arena's own table data and walls have the 75 built in: mod gen/arenas.py write_tables, gen/arenas_walls.py)
constexpr int ANN_TABLE_UP = 75;
// Up on the table, kept on it (every frame of a match with the table standing). The game's climb puts a Superstar on the table's
// top where he climbs: from its side by JR and King that was behind the wall over the top in front of them, from its side at the
// front just past the walls at its sides -- outside the walls that keep a man up there on the table, and up at its height he walked
// off it and through everything (players may climb on from the sides, just not onto JR / King or where it glitched). Climbing up,
// standing, walking or running up there (states 111, 1, 2, 3, 27: not a move -- a dive off it goes on its way) he's kept inside
// those walls: x within +-105, z -592 .. -463.
constexpr f32 TOP_X = 105.0f;
constexpr f32 TOP_Z0 = (-690.0f + (f32)ANN_TABLE_UP + 15.0f + 8.0f);
constexpr f32 TOP_Z1 = (-530.0f + (f32)ANN_TABLE_UP - 8.0f);
u8 walls_done;
// Not a number, or infinite: told by its bits. (Every float that comes in from outside is checked.)
bool fbad(f32 f) { return (std::bit_cast<u32>(f) & 0x7F800000u) == 0x7F800000u; }
// Shifts a wrestler's X and Z: the root position, its copy at +0x120, and all 18 body points
// (through WrestlerView::body_pt so both Tier-2 native state and RDRAM stay synchronized).
void wr_put(nm::view::WrestlerView w, f32 x, f32 z) {
    const f32 dx = x - static_cast<f32>(w.x());
    const f32 dz = z - static_cast<f32>(w.z());
    w.x() = x; w.z() = z;
    w.body_x() = static_cast<f32>(w.body_x()) + dx;
    w.body_z() = static_cast<f32>(w.body_z()) + dz;
    for (u32 idx = 3u; idx <= 54u; idx += 3u) {
        w.body_pt(idx + 0u) = static_cast<f32>(w.body_pt(idx + 0u)) + dx;
        w.body_pt(idx + 2u) = static_cast<f32>(w.body_pt(idx + 2u)) + dz;
    }
}
// Keeps a wrestler who is elevated on top of either announce table (y >= 80) from passing
// backwards over JR & King into the audience. Never interferes with floor-to-table climbs
// (states 111/155 while y < 80) or leaps/hops off the tables (states 110/154).
void table_guard() {
    if (ann_no_table || opt.old_back_plane || !walls_done || static_cast<u16>(nm::match_frames()) == 0xFFFFu) return;
    if (static_cast<s32>(nm::front_end_mode()) != -2 && static_cast<s32>(nm::front_end_mode()) != -6) return;
    const bool t1_intact = static_cast<u8>(static_cast<s8>(nm::break_table_state())) == 0u;
    const bool t2_intact = native::table2_is_intact();
    if (!t1_intact && !t2_intact) return;
    const f32 dz = arcade_arenas_table_dz();
    const f32 min_z = TOP_Z0 + dz;
    const f32 max_z = TOP_Z1 + dz;
    for (u32 sl = 0; sl < (u32)slot_span(); sl++) {
        const nm::view::WrestlerView w = wrestler_of(sl);
        if (static_cast<s16>(w.superstar_s()) == -1) continue;
        const f32 x = w.x(), y = w.y(), z = w.z();
        if (fbad(x) || fbad(y) || fbad(z)) continue;
        const f32 split_x = native::hiac_table_split_x();
        const bool on_t2 = (x >= split_x);
        if (on_t2 && !t2_intact) continue;
        if (!on_t2 && !t1_intact) continue;
        const f32 cx = static_cast<f32>(on_t2 ? native::hiac_table2_col_x() : nm::consts::AnnounceTables::kTable1ColX);
        const f32 min_x = cx - TOP_X;
        const f32 max_x = cx + TOP_X;
        const bool on_table_area = (static_cast<u16>(w.area_bits()) & 0x40u) != 0u;
        const u32 st = static_cast<u32>(static_cast<s32>(w.state())) & 0xFFFFu;
        // Standing, walking, or running on top of the table (never climbs 111/155 or leaps 110/154).
        const bool on_top_loco =
            (st == static_cast<u32>(nm::consts::WrestlerStateId::kIdle) ||
             st == 2u ||
             st == static_cast<u32>(nm::consts::WrestlerStateId::kRunning) ||
             st == 27u);
        const bool elevated = (y >= 75.0f && y <= 115.0f);
        if (on_table_area) {
            if (!elevated) {
                // Still on the floor starting a climb (111/155) — let stock climb animation run untouched,
                // only preventing back-wall overshoot behind the tables into the audience.
                if (z < min_z) { wr_put(w, x, min_z); dbg_kept++; }
                continue;
            }
            f32 nx = x;
            f32 nz = z < min_z ? min_z : z;
            if (on_top_loco) {
                if (nx > max_x) nx = max_x;
                else if (nx < min_x) nx = min_x;
                if (nz > max_z) nz = max_z;
            }
            if (nx != x || nz != z) { wr_put(w, nx, nz); dbg_kept++; }
            continue;
        }
        // Fallback if elevated on a table top without area_bits 0x40 set yet.
        if (!on_top_loco || !elevated) continue;
        if (x > max_x + 80.0f || x < min_x - 80.0f || z > -400.0f + dz) continue;
        const f32 nx = x > max_x ? max_x : x < min_x ? min_x : x;
        const f32 nz = z < min_z ? min_z : z > max_z ? max_z : z;
        if (nx != x || nz != z) { wr_put(w, nx, nz); dbg_kept++; }
    }
}
// before the table is made (every frame): the table top's wall record in play, once a match with the table has started
constexpr int WALL_REC_TOP = 7;   // (native_arena_walls.cpp WALL_REC_TOP)
void table_move() {
    if (arena_without_table()) { walls_done = 0; return; }   // (an arena without the table: nothing of the table's)
    if (static_cast<s32>(nm::front_end_mode()) != -2 && static_cast<s32>(nm::front_end_mode()) != -6) { walls_done = 0; return; }
    if (!walls_done) { dbg_top_at = arena_walls_in_play(WALL_REC_TOP); walls_done = 1; }
}

// Rebuilds the announcers for a new scene: reads the options, frees the previous pair, resets
// their animation state, works out whether this match has no table, then builds both models
// and their chairs unless the arena has no table or the option is off.
void scene() {
    options_read();
    teardown(&ann[0]); teardown(&ann[1]);
    for (int i = 0; i < 2; i++) for (u32 b = 0; b < 28; b++) zdl_orig[i][b] = 0u;
    ann_built = 0; ann_broken = 0; ann_frames = 0;
    ann_stand[0] = ann_stand[1] = 0.0f; ann_dodge[0] = ann_dodge[1] = 0.0f; ann_dodge_t[0] = ann_dodge_t[1] = 0;
    for (int i = 0; i < 2; i++) { ann_flinch[i] = 0; ann_flinch_w[i] = ann_talk_w[i] = ann_look[i] = 0.0f; ann_talk_t[i] = -(s32)(60 + rnd(200)); ann_cool[i] = 0; }
    ann_no_table = (static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kRule100000) ||
                   (static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage);
    ann_seat_char[0] = '\0'; ann_seat_char[1] = '\0';
    if (arena_without_table()) return;          // (an arena without the announce table: no announcers)
    if (!opt.on) return;

    // Resolve this arena's active commentary booth and pick the matching booth models:
    //   - WCW announcers (Tony/Bobby) or None: no announcer models at the desk.
    //   - JR + King (including JR + King + Cole): Seat 0 = JR, Seat 1 = King.
    //   - JR + Cole (no King): Seat 0 = JR, Seat 1 = Michael Cole (replaces King).
    //   - Cole + King (no JR): Seat 0 = Michael Cole (replaces JR), Seat 1 = King.
    //   - Single announcer alone: build only that announcer in their seat.
    constexpr uint32_t kJr = 1u << 0, kKing = 1u << 1, kCole = 1u << 2, kWcw = (1u << 3) | (1u << 4);
    const int picked = static_cast<int>(arcade_choice_picked_native());
    const int arena_cur = (picked >= 0) ? picked : static_cast<int>(static_cast<u8>(nm::match_venue()));
    const char* atag = arcade_choice_comm_tag_native(arena_cur);
    const uint32_t bmask = native::comm_resolve_booth_for_arena(arena_cur, atag);
    if (bmask == 0u || (bmask & kWcw) != 0u) return;

    const bool has_jr   = (bmask & kJr) != 0u;
    const bool has_king = (bmask & kKing) != 0u;
    const bool has_cole = (bmask & kCole) != 0u;
    // 0 = empty, 1 = JR, 2 = King, 3 = Michael Cole
    int seat_who[2] = { 0, 0 };
    if (has_jr && has_king) {
        seat_who[0] = 1; seat_who[1] = 2;
    } else if (has_jr && has_cole) {
        seat_who[0] = 1; seat_who[1] = 3;
    } else if (has_cole && has_king) {
        seat_who[0] = 3; seat_who[1] = 2;
    } else if (has_jr) {
        seat_who[0] = 1;
    } else if (has_cole) {
        seat_who[0] = 3;
    } else if (has_king) {
        seat_who[1] = 2;
    }
    auto build_seat = [&](int idx, int who) -> bool {
        if (who == 0) return true;
        if (who == 1) {
            if (!build(&ann[idx], ANN_ID, 0, ann_looks[0], ann_scale[0])) return false;
            ann_seat_char[idx] = 'J';
        } else if (who == 2) {
            if (!build(&ann[idx], ANN_ID, 1, ann_looks[1], ann_scale[1])) return false;
            ann_seat_char[idx] = 'K';
        } else if (who == 3) {
            if (!ensure_cole_looks() || !build(&ann[idx], COLE_ID, COLE_COSTUME, g_cole_looks, g_cole_scale)) return false;
            ann_seat_char[idx] = 'C';
        }
        build_chair(&ann[idx]);
        return true;
    };
    if (!build_seat(0, seat_who[0])) return;
    if (!build_seat(1, seat_who[1])) { teardown(&ann[0]); ann_seat_char[0] = '\0'; return; }
    if (!ann[0].bones && !ann[1].bones) return;
    ann_built = 1;
    dbg_builds++;
}

// ---- poses ------------------------------------------------------------------------------------------------------------------
// Wraps an angle in degrees into -180..180; bad or huge values become 0.
f32 wrapf(f32 a) {
    if (fbad(a) || a > 1.0e6f || a < -1.0e6f) return 0.0f;
    for (int n = 0; a > 180.0f && n < 8000; n++) a -= 360.0f;
    for (int n = 0; a < -180.0f && n < 8000; n++) a += 360.0f;
    return a;
}
// Sine of an angle given in degrees: wraps the angle, folds it into -90..90, then evaluates a polynomial.
f32 sin_d(f32 deg) {                      // sine of degrees (range-reduced, odd polynomial)
    f32 x = wrapf(deg);
    if (x > 90.0f) x = 180.0f - x; else if (x < -90.0f) x = -180.0f - x;
    x *= 0.017453292f;
    const f32 x2 = x * x;
    return x * (1.0f - x2 / 6.0f * (1.0f - x2 / 20.0f * (1.0f - x2 / 42.0f * (1.0f - x2 / 72.0f))));
}
// Cosine of an angle in degrees.
f32 cos_d(f32 deg) { return sin_d(deg + 90.0f); }
// Builds a 4x4 rotation matrix from three Euler angles in degrees (no translation).
void mtx_rot(f32* m, f32 rx, f32 ry, f32 rz) {     // func_80010E50
    const f32 s1 = sin_d(rx), c2 = cos_d(rx), s3 = sin_d(ry), c4 = cos_d(ry), s5 = sin_d(rz), c6 = cos_d(rz);
    m[0] = c6 * c4; m[1] = s5 * c2 + c6 * s3 * s1; m[2] = s5 * s1 - c6 * s3 * c2; m[3] = 0;
    m[4] = -s5 * c4; m[5] = c6 * c2 - s5 * s3 * s1; m[6] = c6 * s1 + s5 * s3 * c2; m[7] = 0;
    m[8] = s3; m[9] = -c4 * s1; m[10] = c4 * c2; m[11] = 0;
    m[12] = m[13] = m[14] = 0; m[15] = 1;
}
// 4x4 matrix product; out may alias either input.
void mtx_mul(const f32* a, const f32* b, f32* out) {  // out = a x b (row vectors)
    f32 t[16];
    for (int i = 0; i < 4; i++) for (int j = 0; j < 4; j++) {
        f32 s = 0; for (int q = 0; q < 4; q++) s += a[i * 4 + q] * b[q * 4 + j];
        t[i * 4 + j] = s;
    }
    for (int i = 0; i < 16; i++) out[i] = t[i];
}
// Sets m to the identity matrix.
void mtx_id(f32* m) { for (int i = 0; i < 16; i++) m[i] = (i % 5 == 0) ? 1.0f : 0.0f; }
// Writes a 4x4 float matrix into game memory.
void mtx_store(u32 at, const f32* m) { for (u32 i = 0; i < 16; i++) nm::ref<f32>(at + 4u * i) = m[i]; }

AnnPose cur;   // the pose being drawn
// Blends two poses: rotations along the shortest arc, positions and lift linearly.
void blend(const AnnPose* a, const AnnPose* b, f32 t, AnnPose* out) {
    if (fbad(t)) t = 0.0f;
    for (int k = 0; k < 20; k++) for (int c = 0; c < 3; c++) {
        out->r[k][c] = a->r[k][c] + wrapf(b->r[k][c] - a->r[k][c]) * t;
        out->p[k][c] = a->p[k][c] + (b->p[k][c] - a->p[k][c]) * t;
    }
    out->lift = a->lift + (b->lift - a->lift) * t;
}

// the bones' local matrices for a pose (func_80012BE0's way), the root at x, y, z turned yaw
void pose_bones(Announcer* a, const AnnPose* p, f32 x, f32 y, f32 z, f32 yaw) {
    static f32 M[20][16];
    for (u32 i = 1; i < 20; i++) {
        const s32 b = static_cast<s8>(nm::ref<s8>(nm::addr::announce_bone_order + i));
        const s32 par = static_cast<s8>(nm::ref<s8>(nm::addr::announce_bone_parent + static_cast<u32>(b)));
        const f32 ox = static_cast<f32>(static_cast<s8>(nm::ref<s8>(nm::addr::announce_head_offset_x + static_cast<u32>(b) * 2u)));
        const f32 oy = static_cast<f32>(static_cast<s8>(nm::ref<s8>(nm::addr::announce_head_offset_y + static_cast<u32>(b) * 2u)));
        f32* m = M[b];
        mtx_rot(m, p->r[b][0], p->r[b][1], p->r[b][2]);
        if (par) {
            const f32 dx = ox - static_cast<f32>(static_cast<s8>(nm::ref<s8>(nm::addr::announce_head_offset_x + static_cast<u32>(par) * 2u)));
            const f32 dy = oy - static_cast<f32>(static_cast<s8>(nm::ref<s8>(nm::addr::announce_head_offset_y + static_cast<u32>(par) * 2u)));
            const f32* q = M[par];
            m[12] = q[0] * dx + q[4] * dy + q[12];
            m[13] = q[1] * dx + q[5] * dy + q[13];
            m[14] = q[2] * dx + q[6] * dy + q[14];
        } else { m[12] = p->p[b][0]; m[13] = p->p[b][1]; m[14] = p->p[b][2]; }
        f32 t[16];
        const s32 f = static_cast<s8>(nm::ref<s8>(nm::addr::announce_bone_part_flag + static_cast<u32>(b)));
        if (f == -1) { mtx_id(t); t[12] = -ox; t[13] = -oy; }
        else {
            const u32 c = (u32)a->cls * 4u;
            mtx_id(t);
            t[0] = nm::ref<f32>(nm::addr::announce_head_scale_x + c);
            t[5] = nm::ref<f32>(nm::addr::announce_head_scale_y + c);
            t[10] = nm::ref<f32>(nm::addr::announce_head_scale_z + c);
            t[12] = static_cast<f32>(nm::ref<f32>(static_cast<u32>(nm::ref<u32>(nm::addr::announce_bone_offset_x_ptrs + static_cast<u32>(f) * 4u)) + c)) - ox;
            t[13] = static_cast<f32>(nm::ref<f32>(nm::addr::announce_bone_offset_y + c)) - oy;
            t[14] = nm::ref<f32>(nm::addr::announce_bone_offset_z + c);
        }
        f32 out[16];
        mtx_mul(t, m, out);
        mtx_store(a->bones + static_cast<u32>(b) * kBoneStride + kBoneMtxOff, out);
    }
    f32 r[16];
    const f32 s = sin_d(yaw), c = cos_d(yaw);                   // func_80010FD4
    mtx_id(r); r[0] = c; r[2] = -s; r[8] = s; r[10] = c;
    r[12] = x; r[13] = y + p->lift * a->base[5]; r[14] = z;
    f32 out[16];
    mtx_mul(a->base, r, out);
    mtx_store(a->bones + kBoneMtxOff, out);
    // (their world matrices: pose_kept, once the pose is known to be numbers)
}

// A pose that came out not a number (seen in the Royal Rumble, 2026-10-27: every bone of both of them, every frame from then on --
// JR and King one on the other in the middle of the ring, frozen, the game slowing down): their last good one instead, so they stay
// where they are. The first time, what went into it is kept at ANN_DIAG for a glitch report's RAM ('ADIA').
constexpr u32 ANN_DIAG = nm::addr::announce_diag_state;
int diag_done;
// True if any of the 16 floats of the matrix at `at` is NaN or infinite.
bool mtx_bad_at(u32 at) { for (u32 i = 0; i < 16; i++) if (fbad(nm::ref<f32>(at + 4u * i))) return true; return false; }
// Stores one float in word k of the diagnostic block.
void diag_f(u32 k, f32 v) { nm::ref<f32>(ANN_DIAG + 4u * k) = v; }
// Validates the freshly posed bone matrices of announcer i. Good matrices are remembered and
// turned into world matrices; a bad pose is replaced by the last good one (or the model is
// hidden if there is none yet), with a one-time diagnostic record written.
void pose_kept(Announcer* a, int i) {
    if (opt.qa_nan && i == 1 && static_cast<u16>(nm::match_frames()) != 0xFFFFu && static_cast<u16>(nm::match_frames()) > 150u) {
        nm::view::BoneView(a->bones).x() = std::bit_cast<f32>(0x7FC00000u);
        nm::view::BoneView(a->bones + kBoneStride).x() = std::bit_cast<f32>(0x7FC00000u);
    }
    bool bad = false;
    for (u32 b = 0; b < 20 && !bad; b++) bad = mtx_bad_at(a->bones + b * kBoneStride + kBoneMtxOff);
    if (!bad) {
        for (u32 b = 0; b < 20; b++) for (u32 k = 0; k < 16; k++) a->good[b][k] = nm::ref<f32>(a->bones + b * kBoneStride + kBoneMtxOff + 4u * k);
        a->have_good = 1;
        native::gameplay_scene_world_matrices(static_cast<s32>(a->bones));
        return;
    }
    if (!diag_done) {
        diag_done = 1;
        nm::ref<u32>(ANN_DIAG) = 0x41444941u;   // 'ADIA'
        nm::ref<u32>(ANN_DIAG + 4u) = static_cast<u32>(static_cast<s32>(nm::vi_count()));
        nm::ref<u32>(ANN_DIAG + 8u) = static_cast<u32>(i);
        diag_f(3, SEAT[3]); diag_f(4, sin_d(SEAT[3])); diag_f(5, cos_d(SEAT[3]));
        diag_f(6, sin_d(30.0f)); diag_f(7, 30.0f * 0.017453292f);
        diag_f(8, ann_stand[i]); diag_f(9, ann_look[i]); diag_f(10, ann_talk_w[i]); diag_f(11, ann_flinch_w[i]);
        diag_f(12, cur.r[1][0]); diag_f(13, cur.p[0][1]); diag_f(14, a->base[0]); diag_f(15, a->base[5]);
        diag_f(16, nm::view::BoneView(a->bones).x());
        diag_f(17, nm::view::BoneView(a->bones + kBoneStride).x());
        for (u32 k = 0; k < 6; k++) diag_f(18 + k, nm::ref<f32>(nm::addr::announce_head_scale_x + 4u * k));
        // (words 24..26, 28: where the mod's own data was, to read it in the RAM dump -- the exe's isn't in game memory: 0)
        nm::ref<u32>(ANN_DIAG + 24u * 4u) = 0u; nm::ref<u32>(ANN_DIAG + 25u * 4u) = 0u; nm::ref<u32>(ANN_DIAG + 26u * 4u) = 0u;
        nm::ref<u32>(ANN_DIAG + 27u * 4u) = a->cls; nm::ref<u32>(ANN_DIAG + 28u * 4u) = 0u;
    }
    nm::ref<u32>(ANN_DIAG + 0x80u) = static_cast<u32>(nm::ref<u32>(ANN_DIAG + 0x80u)) + 1u;   // (how many times since; past the diagnosis's 29 words)
    if (a->have_good)
        for (u32 b = 0; b < 20; b++) for (u32 k = 0; k < 16; k++) nm::ref<f32>(a->bones + b * kBoneStride + kBoneMtxOff + 4u * k) = a->good[b][k];
    else    // (none yet: hidden, not drawn wrong, till there is one)
        for (u32 b = 0; b < 28; b++) nm::view::BoneView(a->bones + b * kBoneStride).hidden() = nm::consts::WrestlerFlags::Misc::kBoneHidden;
    if (a->have_good) native::gameplay_scene_world_matrices(static_cast<s32>(a->bones));
}

// ---- every frame (after the table's) ------------------------------------------------------------------------------------------
// What they do: sit (a hand up now and then as they talk), heads turned to the action; a Superstar close by (on the floor at the
// table) or the table going: a flinch; the table broken (or none, in a cage): on their feet, the same. Drawn as the table is (its
// group, sorted by depth): from the ring's side their legs under the table are sorted behind it (the table drawn over them) and
// their forearms before it (on it); from behind them, as they are. Right in front of the camera (it behind their backs, close): not
// drawn.
f32 atan2_d(f32 y, f32 x) {     // degrees
    if (fbad(x) || fbad(y)) return 0.0f;
    const f32 ax = x < 0 ? -x : x, ay = y < 0 ? -y : y;
    if (ax < 1e-6f && ay < 1e-6f) return 0.0f;
    const f32 t = ax > ay ? ay / ax : ax / ay, t2 = t * t;
    f32 r = t * (57.2958f - t2 * (18.65f - t2 * 5.55f));   // atan(t) degrees, |t| <= 1
    if (ay > ax) r = 90.0f - r;
    if (x < 0) r = 180.0f - r;
    return y < 0 ? -r : r;
}
// Moves *v toward `to` by at most `step`, ignoring bad targets and resetting a bad value to 0.
void ramp(f32* v, f32 to, f32 step) {
    if (fbad(*v)) *v = 0.0f;
    if (fbad(to)) return;
    if (*v < to) { *v += step; if (*v > to) *v = to; } else if (*v > to) { *v -= step; if (*v < to) *v = to; }
}
AnnPose tmp1, tmp2;
// (a bone's place is its joint: the hips' for most of the body, so it says little about where its piece is)
// True for the leg bones (drawn under the table when seated).
bool leg_bone(u32 b) { return b == 6 || b == 7 || b == 8 || b == 13 || b == 14 || b == 15; }
// True for the forearm/hand bones (which rest on the table when seated).
bool fore_bone(u32 b) { return b == 9 || b == 10 || b == 11 || b == 16 || b == 17 || b == 18; }

// Per-frame update for crowd focus (runs in EVERY arena, even without an announce table)
// and both announcers: reacts to the table state, finds the action and camera eye, advances
// standing/flinch/talk/look timers, blends and applies the pose, and positions the chairs.
void frame() {
    // Update crowd focus unconditionally during matches so the audience turns toward the ring,
    // ramp, and stage in every arena (even cage/no-table arenas where ann_built is false).
    if (static_cast<u16>(nm::match_frames()) != 0xFFFFu) {
        f32 rx = 0.0f, rz = 0.0f; int rn = 0;
        f32 sx = 0.0f, sz = 0.0f; int sn_cnt = 0;
        f32 fighter_xyz[24]{}; int fighter_n = 0;
        for (u32 sl = 0; sl < (u32)slot_span(); sl++) {
            const nm::view::WrestlerView w = wrestler_of(sl);
            if (static_cast<s16>(w.superstar_s()) == -1) continue;
            const f32 x = -static_cast<f32>(w.x()), y = w.y(), z = w.z();
            if (fbad(x) || fbad(y) || fbad(z) || x > 3000.0f || x < -3000.0f || z > 3000.0f || z < -3000.0f) continue;
            const u16 mf = static_cast<u16>(w.match_flags());
            const u8 cf = static_cast<u8>(w.control_flags());
            const bool is_elim = (mf & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) != 0u;
            const bool is_mgr = (cf & nm::consts::WrestlerFlags::ControlFlags::kManager) != 0u;
            const bool in_play = (cf & nm::consts::WrestlerFlags::ControlFlags::kInPlay) != 0u;
            const bool is_runin = (static_cast<u8>(w.run_in_bits()) != 0u);
            if (!is_elim && (in_play || is_runin)) {
                if (fighter_n < 8) {
                    fighter_xyz[fighter_n * 3 + 0] = x;
                    fighter_xyz[fighter_n * 3 + 1] = y;
                    fighter_xyz[fighter_n * 3 + 2] = z;
                    fighter_n++;
                }
                if (!is_mgr && in_play) {
                    // Render-world X (-w.x(), matching native_entrances.cpp) and Z: route ramp/stage (z >= 340) AND
                    // in-crowd brawlers (|x| >= 635 or z <= -865) to unscaled focus so surrounding fans stand and track 360°.
                    if (z >= 340.0f || x >= 635.0f || x <= -635.0f || z <= -865.0f) { sx += x; sz += z; sn_cnt++; }
                    else { rx += x; rz += z; rn++; }
                }
            }
        }
        arcade_view_set_crowd_fighters(fighter_xyz, fighter_n);
        if (rn > 0 || sn_cnt > 0) {
            arcade_view_set_crowd_focus(
                rn > 0, rn > 0 ? rx / (f32)rn : 0.0f, rn > 0 ? rz / (f32)rn : 0.0f,
                sn_cnt > 0, sn_cnt > 0 ? sx / (f32)sn_cnt : 0.0f, sn_cnt > 0 ? sz / (f32)sn_cnt : 0.0f,
                false);
        }
    }
    if (!ann_built) return;
    ann_frames++;
    dbg_frames++;
    const u8 st = static_cast<u8>(static_cast<s8>(nm::break_table_state()));
    const int was_broken = ann_broken;
    if (!ann_no_table && st == 1) ann_broken = 1;                  // (broken: it goes through 1, its pieces flying)
    if (ann_broken && !was_broken) {
        if (wwe13_cheer::Cheer* c = arcade_view_cheer()) c->table_break();
    }
    const int hide = !ann_no_table && st >= 2 && !ann_broken;     // (the entrances: no table, no them)
    const int standing = ann_no_table || ann_broken || opt.qa_stand;
    // the action: where the Superstars are (on screen: x mirrored), who's on the floor by the table
    f32 tx = 0, tz = 0; int n = 0;
    f32 wx[SLOTS_CAP], wz[SLOTS_CAP], wy[SLOTS_CAP]; int wn = 0;
    if (static_cast<u16>(nm::match_frames()) != 0xFFFFu)
        for (u32 sl = 0; sl < (u32)slot_span(); sl++) {
            const nm::view::WrestlerView w = wrestler_of(sl);
            if (static_cast<s16>(w.superstar_s()) == -1) continue;
            const f32 x = -static_cast<f32>(w.x()), y = w.y(), z = w.z();
            if (fbad(x) || fbad(y) || fbad(z) || x > 3000.0f || x < -3000.0f || z > 3000.0f || z < -3000.0f) continue;
            wx[wn] = x; wy[wn] = y; wz[wn] = z; wn++;
            tx += x; tz += z; n++;
        }
    if (n) { tx /= (f32)n; tz /= (f32)n; } else { tx = 0; tz = 0; }
    // the camera's eye (where its matrix -- the game's, or the free camera's -- sends x, y and w to 0) and the table's pieces' places
    // in the draw order
    f32 eye[3];
    {
        const P<f32> cam = nm::ptr<f32>(nm::addr::camera_matrix);
        f32 A[3][3], c[3];
        const int col[3] = { 0, 1, 3 };
        for (int r = 0; r < 3; r++) {
            for (int q = 0; q < 3; q++) A[r][q] = cam[q * 4 + col[r]];
            c[r] = -static_cast<f32>(cam[12 + col[r]]);
        }
        const f32 det = A[0][0] * (A[1][1] * A[2][2] - A[1][2] * A[2][1]) - A[0][1] * (A[1][0] * A[2][2] - A[1][2] * A[2][0]) + A[0][2] * (A[1][0] * A[2][1] - A[1][1] * A[2][0]);
        if (fbad(det) || (det > -1e-12f && det < 1e-12f)) { eye[0] = 0; eye[1] = 300; eye[2] = -600; }
        else for (int q = 0; q < 3; q++) {
            f32 M2[3][3];
            for (int r = 0; r < 3; r++) for (int t = 0; t < 3; t++) M2[r][t] = t == q ? c[r] : A[r][t];
            eye[q] = (M2[0][0] * (M2[1][1] * M2[2][2] - M2[1][2] * M2[2][1]) - M2[0][1] * (M2[1][0] * M2[2][2] - M2[1][2] * M2[2][0]) + M2[0][2] * (M2[1][0] * M2[2][1] - M2[1][1] * M2[2][0])) / det;
        }
        if (fbad(eye[0]) || fbad(eye[1]) || fbad(eye[2])) { eye[0] = 0; eye[1] = 300; eye[2] = -600; }
    }
    f32 tkmax = 0.0f, tkmin = 0.0f;
    for (u32 k = 0; k < 4; k++) {
        const nm::view::DrawObjectView dobj(nm::view::BoneView(TABLE + k * kBoneStride).draw_object());
        if (!dobj) continue;
        const f32 key = dobj.depth_f();
        if (fbad(key)) continue;
        if (k == 0 || key > tkmax) tkmax = key;
        if (k == 0 || key < tkmin) tkmin = key;
    }
    dbg_eye[0] = eye[0]; dbg_eye[1] = eye[1]; dbg_eye[2] = eye[2];
    const int speaker = arcade_commentary_speaker();
    const char speaker_ch = arcade_commentary_speaker_char();
    const f32 table_dz = arcade_arenas_table_dz();
    for (int i = 0; i < 2; i++) {
        Announcer* a = &ann[i];
        if (!a->bones) continue;
        const f32 ax = SEAT[i] + nm::consts::AnnounceTables::kTable1RenderX, az = SEAT[2] + table_dz;
        // on their feet
        if (standing) ramp(&ann_stand[i], 1.0f, 0.06f);
        // a flinch: someone on the floor close by, the table going
        int close_by = 0;   // (not "near": a Windows header macro)
        for (int k = 0; k < wn; k++) {
            const f32 dx = wx[k] - ax, dz = wz[k] - az;
            if (wy[k] < 60.0f && dx < 95.0f && dx > -95.0f && dz < 200.0f && dz > -90.0f) close_by = 1;   // (at the table, by him)
        }
        if (ann_cool[i] > 0) ann_cool[i]--;
        if (((close_by && ann_cool[i] == 0) || (ann_broken && !was_broken)) && ann_flinch[i] == 0) { ann_flinch[i] = 1; ann_cool[i] = 70; }
        if (ann_flinch[i]) { ann_flinch[i]++; if (ann_flinch[i] > 34) ann_flinch[i] = 0; }
        ramp(&ann_flinch_w[i], ann_flinch[i] && ann_flinch[i] < 24 ? 1.0f : 0.0f, ann_flinch[i] ? 0.2f : 0.08f);
        // talking: a hand up now and then; while one of them has a line on (the commentary), match by seated speaker!
        int spk = -1;
        if (speaker_ch != '\0') {
            if (ann_seat_char[0] == speaker_ch) spk = 0;
            else if (ann_seat_char[1] == speaker_ch) spk = 1;
        } else if (speaker >= 2) {
            spk = speaker - 2;
        }
        if (spk == i && ann_talk_t[i] < 12) { if (ann_talk_t[i] <= 0) ann_talk_side[i] = (s32)rnd(2); ann_talk_t[i] = 12; }
        if (spk >= 0 && spk != i && ann_talk_t[i] > 12) ann_talk_t[i] = 12;
        if (ann_talk_t[i] > 0) ann_talk_t[i]--;
        else if (ann_talk_t[i] == 0) ann_talk_t[i] = -(s32)(150 + rnd(300));     // quiet for a while
        if (ann_talk_t[i] < 0 && ++ann_talk_t[i] == 0) { ann_talk_t[i] = (s32)(60 + rnd(70)); ann_talk_side[i] = (s32)rnd(2); }
        ramp(&ann_talk_w[i], ann_talk_t[i] > 8 ? 1.0f : 0.0f, 0.07f);
        // looking at the action (or, talking, at the other one now and then)
        f32 look = atan2_d(tx - ax, tz - az);
        if (!n) look = 0;
        if (ann_talk_t[i] > 0 && ann_talk_side[i]) look = i ? -55.0f : 55.0f;
        if (look > 55.0f) look = 55.0f; else if (look < -55.0f) look = -55.0f;
        ramp(&ann_look[i], look, 3.0f);
        // the pose
        const f32 sw = ann_stand[i];
        blend(&ANN_POSE_SIT, &ANN_POSE_STAND, sw, &cur);
        if (ann_talk_w[i] > 0.0f) {
            blend(ann_talk_side[i] ? &ANN_POSE_SIT_TALK2 : &ANN_POSE_SIT_TALK, ann_talk_side[i] ? &ANN_POSE_STAND_TALK2 : &ANN_POSE_STAND_TALK, sw, &tmp1);
            blend(&cur, &tmp1, ann_talk_w[i], &cur);
        }
        const f32 lw = ann_look[i] < 0 ? -ann_look[i] / 55.0f : ann_look[i] / 55.0f;
        blend(ann_look[i] < 0 ? &ANN_POSE_SIT_LOOK_L : &ANN_POSE_SIT_LOOK_R, ann_look[i] < 0 ? &ANN_POSE_STAND_LOOK_L : &ANN_POSE_STAND_LOOK_R, sw, &tmp1);
        blend(&ANN_POSE_SIT, &ANN_POSE_STAND, sw, &tmp2);
        blend(&tmp2, &tmp1, lw, &tmp2);
        for (int b = 4; b <= 5; b++) for (int c = 0; c < 3; c++) cur.r[b][c] = tmp2.r[b][c];
        if (ann_flinch_w[i] > 0.0f) {
            blend(&ANN_POSE_SIT_FLINCH, &ANN_POSE_STAND_FLINCH, sw, &tmp1);
            blend(&cur, &tmp1, ann_flinch_w[i], &cur);
        }
        pose_bones(a, &cur, ax, 0.0f, az + 26.0f * sw, SEAT[3]);   // (up: a step in front of the chair)
        pose_kept(a, i);
        // drawn: as the table (group 0, the camera's distance sorting it, no depth test between them): each piece of them drawn
        // before the table or after it, by where the camera is
        u8 flag = 0;
        const nm::view::MtxFView head_world(a->bones + 5u * kBoneStride + kBoneWorldMtxOff);
        const f32 hx = static_cast<f32>(head_world.m30()) - eye[0], hy = static_cast<f32>(head_world.m31()) - eye[1], hz = static_cast<f32>(head_world.m32()) - eye[2];
        if (hide) flag = nm::consts::WrestlerFlags::Misc::kBoneHidden;
        else if (hx * hx + hy * hy + hz * hz < 45.0f * 45.0f) flag = nm::consts::WrestlerFlags::Misc::kBoneHidden;     // (the camera inside his head)
        dbg_draw[i] = flag;
        const int table_in = !ann_no_table && st == 0 && tkmax > 0.0f && opt.qa_stand != 2;   // (QA 2: as with it broken)
        const int seated = table_in && sw < 0.5f;
        const u8 tgroup = static_cast<u8>(static_cast<u8>(nm::view::BoneView(TABLE).hidden()) & 0x7Fu);
        const f32 ey = eye[1], ez = eye[2];
        // the camera behind them (their backs to it): they're the nearest of everything there -- drawn after the props (the ring,
        // the table) and with the Superstars (group 4); with the table in the see-through group (5, drawn after the Superstars), in
        // that one, after it
        const int cam_behind = ez < ANN_TABLE_BACK + table_dz;
        const u8 near_group = (table_in && tgroup == 5) ? 5 : 4;
        // no table (broken; a cage): on their feet by the barricade, as a Superstar outside the ring there is drawn -- the group of
        // the ring's side they're by (0x80084620: in front of the ring, 5, if that side faces the camera; else among it, sorted, 0)
        const u8 free_group = static_cast<u8>(static_cast<s32>(nm::ptr<s32>(nm::addr::ring_side_faces_camera_table)[(ax + az < 0 ? 2 : 0) | (ax - az < 0 ? 1 : 0)]));
        ann_free = !table_in;
        // Each piece before the table or after it -- moved there all together, his pieces on one side by one amount: their own
        // order (by the camera's distance: no depth test between them) kept.
        u8 bef[28]; f32 k0s[28];
        f32 kmin_b = 1e30f, kmax_a = -1e30f;
        for (u32 b = 0; b < 28; b++) {
            const nm::view::BoneView bone(a->bones + b * kBoneStride);
            const nm::view::DrawObjectView d(bone.draw_object());
            bef[b] = 2;
            if (!d || !table_in) continue;
            int before;    // drawn before the table (it over him where they cross)
            if (cam_behind) before = 0;                                                     // in front of it
            else if (!seated) before = 1;                                                   // on his feet behind it
            else if (fore_bone(b)) before = !(ey > 92.0f);                                  // on it
            else if (leg_bone(b)) before = 1;                                               // under it
            else before = 1;                                                                // behind it
            f32 k0 = static_cast<f32>(d.depth_f()) - static_cast<f32>(d.depth_bias()) * 1024.0f;   // his place in the order without his bias
            if (fbad(k0)) k0 = 0.0f;
            k0 += a->r0[b] * 1024.0f;                            // (with his model's own bias: his parts' order)
            bef[b] = (u8)before; k0s[b] = k0;
            if (before && k0 < kmin_b) kmin_b = k0;
            if (!before && k0 > kmax_a) kmax_a = k0;
        }
        const f32 shift_b = kmin_b < tkmax + 2048.0f ? (tkmax + 2048.0f - kmin_b) / 1024.0f : 0.0f;   // (all of them past the table)
        const f32 shift_a = kmax_a > tkmin - 2048.0f ? (tkmin - 2048.0f - kmax_a) / 1024.0f : 0.0f;
        f32 far_k = tkmax + 2048.0f, near_k = tkmin - 2048.0f;   // (his furthest and nearest, for his chair)
        for (u32 b = 0; b < 28; b++) {
            const nm::view::BoneView bone(a->bones + b * kBoneStride);
            const nm::view::DrawObjectView d(bone.draw_object());
            if (!d) continue;
            if (!a->hidden[b]) bone.hidden() = flag;
            f32 r = a->r0[b];
            if (bef[b] != 2) {
                r = a->r0[b] + (bef[b] ? shift_b : shift_a);
                if (r > 900.0f) r = 900.0f; else if (r < -900.0f) r = -900.0f;
                const f32 k = k0s[b] - a->r0[b] * 1024.0f + r * 1024.0f;
                if (k > far_k) far_k = k;
                if (k < near_k) near_k = k;
            }
            if (flag == 0 && !a->hidden[b]) {
                if (!table_in) bone.hidden() = free_group;
                else if (cam_behind) bone.hidden() = near_group;
            }
            d.depth_bias() = r;
            zwrap(i, b, d.addr());
        }
        // his chair: where he sits (none without a table: a cage)
        if (a->chair_bones) {
            const f32 cs = cos_d(SEAT[3]), sn = sin_d(SEAT[3]);
            const u8 cflag = ann_no_table ? nm::consts::WrestlerFlags::Misc::kBoneHidden : flag;
            for (u32 j = 0; j < 2; j++) {
                const nm::view::BoneView b(a->chair_bones + j * kBoneStride);
                const nm::view::DrawObjectView d(b.draw_object());
                f32 m[16];
                mtx_id(m); m[0] = cs; m[2] = -sn; m[8] = sn; m[10] = cs; m[12] = ax; m[14] = az;
                bool mbad = false;
                for (int q = 0; q < 16; q++) if (fbad(m[q])) mbad = true;
                if (mbad) { mtx_id(m); m[12] = ax; m[14] = az; }   // (a turn not a number: square to the ring)
                mtx_store(b.addr() + kBoneMtxOff, m);
                native::gameplay_scene_world_matrices(static_cast<s32>(b.addr()));
                if (!d) continue;
                b.hidden() = cflag;
                f32 r = 0.0f;
                if (!ann_no_table && st == 0 && tkmax > 0.0f) {
                    // behind it, as they are -- and a step past him: from the front the chair is behind him, drawn before his
                    // furthest piece; from behind, between him and the camera, after his nearest
                    const int before = !cam_behind;
                    const f32 k0 = static_cast<f32>(d.depth_f()) - static_cast<f32>(d.depth_bias()) * 1024.0f;
                    // (just past him -- no more: a step of the table's size put the chair before the barricade behind it)
                    if (before && k0 < far_k + 32.0f) r = (far_k + 32.0f - k0) / 1024.0f;
                    else if (!before && k0 > near_k - 32.0f) r = (near_k - 32.0f - k0) / 1024.0f;
                    if (r > 900.0f) r = 900.0f; else if (r < -900.0f) r = -900.0f;
                }
                if (cam_behind && cflag == 0) b.hidden() = near_group;
                d.depth_bias() = r;
            }
        }
    }
}

// Every frame (the frame's start): scenes that hide the table without its every-frame function (the entrances' stage shots) hide
// them too
void watch() {
    if (!ann_built || ann_no_table || ann_broken || !(static_cast<u8>(nm::view::BoneView(TABLE).hidden()) & nm::consts::WrestlerFlags::Misc::kBoneHidden)) return;
    for (int i = 0; i < 2; i++) {
        if (!ann[i].bones) continue;
        for (u32 b = 0; b < 28; b++) {
            const nm::view::BoneView bone(ann[i].bones + b * kBoneStride);
            if (static_cast<P<void>>(bone.draw_object()).a) bone.hidden() = nm::consts::WrestlerFlags::Misc::kBoneHidden;
        }
    }
    for (int i = 0; i < 2; i++)
        if (ann[i].chair_bones) for (u32 j = 0; j < 2; j++) nm::view::BoneView(ann[i].chair_bones + j * kBoneStride).hidden() = nm::consts::WrestlerFlags::Misc::kBoneHidden;
}

// Announcers' middle (their roots, as qa() reads them) -> 1, or 0 (not built)
int where(f32* xyz) {
    if (!ann_built || (!ann[0].bones && !ann[1].bones)) return 0;
    const u32 b0 = ann[0].bones ? ann[0].bones : ann[1].bones;
    const u32 b1 = ann[1].bones ? ann[1].bones : ann[0].bones;
    const P<f32> r0(b0 + kBoneWorldMtxOff + 48u), r1(b1 + kBoneWorldMtxOff + 48u);
    for (s32 k = 0; k < 3; k++) {
        const f32 a = r0[k], b = r1[k];
        if (!(a == a) || !(b == b) || a < -1e5f || a > 1e5f || b < -1e5f || b > 1e5f) return 0;
        xyz[k] = 0.5f * (a + b);
    }
    return 1;
}

// QA: whose a model node is -- 1 / 2 JR's / King's (their bones), 3 / 4 their chairs, 0x10 + k a match slot's bones, 0x20 the
// table's pieces; 0 anything else (props, the ring, ...)
u32 owner(u32 node) {
    if (!node) return 0;
    for (int i = 0; i < 2; i++) {
        if (ann[i].bones && node >= ann[i].bones && node < ann[i].bones + BONES_SZ) return (u32)(1 + i);
        if (ann[i].chair_bones && node >= ann[i].chair_bones && node < ann[i].chair_bones + 2u * kBoneStride) return (u32)(3 + i);
    }
    for (u32 k = 0; k < (u32)slot_span(); k++) if (node >= BONES(k) && node < BONES(k) + BONES_SZ) return 0x10u + k;
    if (node >= TABLE && node < TABLE + 4u * kBoneStride) return 0x20;
    return 0;
}

// QA (the mod's QA state, 0x807F3000 + 0x1C4..): what JR and King are each frame -- their bones (heap; 0: not built), where their
// roots are in the world (their bone 0's matrix, its last row)
void qa(u32 out) {
    for (u32 i = 0; i < 2; i++) {
        const u32 b = ann[i].bones, q = out + i * 16u;
        nm::ref<u32>(q) = b;
        if (b) {
            nm::ref<u32>(q + 4u) = static_cast<u32>(nm::ref<u32>(b + kBoneWorldMtxOff + 48u));
            nm::ref<u32>(q + 8u) = static_cast<u32>(nm::ref<u32>(b + kBoneWorldMtxOff + 52u));
            nm::ref<u32>(q + 12u) = static_cast<u32>(nm::ref<u32>(b + kBoneWorldMtxOff + 56u));
        } else {
            nm::ref<u32>(q + 4u) = 0u; nm::ref<u32>(q + 8u) = 0u; nm::ref<u32>(q + 12u) = 0u;
        }
    }
    // (+0x28: the camera's eye z; +0x2C: their draw flags, JR's | King's << 8 -- 0x80: not drawn; 0xFFFF: not built)
    nm::ref<u32>(out + 0x28u) = ann_built ? std::bit_cast<u32>(dbg_eye[2]) : 0u;
    nm::ref<u32>(out + 0x2Cu) = ann_built ? (dbg_draw[0] & 0xFFu) | (dbg_draw[1] & 0xFFu) << 8 : 0xFFFFu;
    // (+0x30..: King's head pictures -- where, and a checksum of their first 1 KB: one that changes was written over)
    for (u32 i = 0; i < 2; i++) {
        const u32 p = ann_built ? ann[1].pics[i] : 0u;
        u32 sum = 0;
        if (p >= nm::consts::Memory::kRdramMin && p < nm::consts::Memory::kReadableEnd)
            for (u32 w = 0; w < 256; w++) sum = sum * 31u + static_cast<u32>(nm::ref<u32>(p + w * 4u));
        nm::ref<u32>(out + 0x30u + i * 8u) = p; nm::ref<u32>(out + 0x34u + i * 8u) = sum;
    }
    // (+0x40..: where King's body is drawn: his hips' (bone 1) and head's (bone 5) world places -- his root says where he should be;
    // these, where his body went)
    for (u32 k = 0; k < 2; k++) {
        const u32 b = ann_built && ann[1].bones ? ann[1].bones + (k ? 5u : 1u) * kBoneStride : 0u, q = out + 0x40u + k * 12u;
        // (a bone's matrix sits at its joint -- most at the hips; +0x8C.. is where its piece is in the world)
        if (b) {
            nm::ref<u32>(q) = static_cast<u32>(nm::ref<u32>(b + 0x8Cu));
            nm::ref<u32>(q + 4u) = static_cast<u32>(nm::ref<u32>(b + 0x90u));
            nm::ref<u32>(q + 8u) = static_cast<u32>(nm::ref<u32>(b + 0x94u));
        } else {
            nm::ref<u32>(q) = 0u; nm::ref<u32>(q + 4u) = 0u; nm::ref<u32>(q + 8u) = 0u;
        }
    }
}
// QA (qa_table, state.csv bs_tries / bs_grabs / bs_step): the table's walls moved (none since each arena's own walls have the move
// built in: 0), its top's corners' z (first | third << 16, as u16), the men kept on its top
void table_qa(u32 out) {
    const nm::view::WallRecordView t(dbg_top_at);
    nm::ref<u32>(out) = 0u;
    nm::ref<u32>(out + 4u) = t ? (u32)(u16)static_cast<s16>(t.at<s16>(4)) | (u32)(u16)static_cast<s16>(t.at<s16>(16)) << 16 : 0u;
    nm::ref<u32>(out + 8u) = dbg_kept;
}

// ---- the interface's exports ------------------------------------------------------------------------------------------------
// Export: per-frame hook work for the mod (options on first use, table wall record, table-top guard, hide watch).
void announce_frame_export(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx; if (!lift_rdram) lift_rdram = rdram;
    if (!opt.read) options_read();
    table_move();
    table_guard();
    watch();
}
// Export: chair mesh file lookup; returns the size and optionally copies the data.
void announce_file_export(uint8_t* rdram, recomp_context* ctx) {
    if (!lift_rdram) lift_rdram = rdram;
    _return<u32>(ctx, file(_arg<0, u32>(rdram, ctx), _arg<1, u32>(rdram, ctx)));
}
// Export: writes the announcers' midpoint to the caller's buffer; returns 0 if they are not built.
void announce_where_export(uint8_t* rdram, recomp_context* ctx) {
    if (!lift_rdram) lift_rdram = rdram;
    const u32 out = _arg<0, u32>(rdram, ctx);
    f32 xyz[3];
    const int r = where(xyz);
    if (r) for (u32 k = 0; k < 3; k++) nm::ref<f32>(out + 4u * k) = xyz[k];
    _return<s32>(ctx, r);
}
// Export: identifies which model a node belongs to.
void announce_owner_export(uint8_t* rdram, recomp_context* ctx) { if (!lift_rdram) lift_rdram = rdram; _return<u32>(ctx, owner(_arg<0, u32>(rdram, ctx))); }
// Export: nonzero while the announcers stand without a table.
void announce_free_export(uint8_t* rdram, recomp_context* ctx) { (void)rdram; _return<s32>(ctx, ann_free); }
// Export: whether their private depth buffer needs clearing this frame.
void announce_zbuf_wanted_export(uint8_t* rdram, recomp_context* ctx) { (void)rdram; _return<s32>(ctx, zbuf_wanted() ? 1 : 0); }
// Export: maps a wrapped display list back to the game's own list.
void announce_zdl_orig_export(uint8_t* rdram, recomp_context* ctx) { _return<u32>(ctx, zdl_original(_arg<0, u32>(rdram, ctx))); }
// Export: fills the QA record describing both announcers.
void announce_qa_export(uint8_t* rdram, recomp_context* ctx) { if (!lift_rdram) lift_rdram = rdram; qa(_arg<0, u32>(rdram, ctx)); }
// Export: number of this frame's draw-list entries that belong to the announcers.
void announce_listed_export(uint8_t* rdram, recomp_context* ctx) { if (!lift_rdram) lift_rdram = rdram; _return<u32>(ctx, listed()); }
// Export: fills the QA record for the table.
void announce_table_qa_export(uint8_t* rdram, recomp_context* ctx) { if (!lift_rdram) lift_rdram = rdram; table_qa(_arg<0, u32>(rdram, ctx)); }

}  // namespace ann

namespace native {

// func_8001DB4C: the table's set-up, then JR and King made anew for the scene (the last scene's freed)
void table_setup(void) {
    table_setup_game();
    ann::scene();
}
// func_8001DF38: the table every frame, then JR and King
void table_frame(void) {
    table_frame_game();
    ann::frame();
}

}  // namespace native

// Native entry for the chair mesh file lookup.
u32 arcade_announce_file_native(uint8_t* rdram, u32 file, u32 dest) {
    if (!lift_rdram) lift_rdram = rdram;
    return ann::file(file, dest);
}

// Native entry: midpoint between the two announcers (0 if they are not built).
int arcade_announce_where_native(float xyz[3]) {
    return ann::where(xyz);
}

// Native entry: which model a node belongs to.
u32 arcade_announce_owner_native(u32 node) { return ann::owner(node); }
// Native entry: nonzero while the announcers stand without a table.
s32 arcade_announce_free_native() { return ann::ann_free; }
// Native entry: whether their private depth buffer is wanted this frame.
s32 arcade_announce_zbuf_wanted_native() { return ann::zbuf_wanted() ? 1 : 0; }
// Native entry: the game's original list for a wrapped one.
u32 arcade_announce_zdl_orig_native(u32 dl) { return ann::zdl_original(dl); }
// Native entry for the per-frame hook work (same steps as the frame export).
void arcade_announce_frame_native() {
    if (!ann::opt.read) ann::options_read();
    ann::table_move();
    ann::table_guard();
    ann::watch();
}
// Native entry: count of draw-list entries that are the announcers'.
u32 arcade_announce_listed_native() { return ann::listed(); }
// Native entry: fills the announcer QA record.
void arcade_announce_qa_native(u32 out) { ann::qa(out); }
namespace native {
void announce_cache_cole_looks(const u8 looks[0x17], u8 scale) {
    for (u32 i = 0; i < ann::ANN_LOOKS_N; i++) ann::g_cole_looks[i] = looks[i];
    ann::g_cole_scale = scale;
    ann::g_cole_cached = true;
}
}  // namespace native

// Native entry: fills the table QA record.
void arcade_announce_table_qa_native(u32 out) { ann::table_qa(out); }

// Registers all announcer exports with the overlay export table.
void native_announce_register_exports() {
    using namespace ann;   // (each registered by its plain name: tools/lift/system_reads.py reads what an export reads from its body)
    recomp::overlays::register_base_export("recomp_arcade_announce_frame", announce_frame_export);
    recomp::overlays::register_base_export("recomp_arcade_announce_file", announce_file_export);
    recomp::overlays::register_base_export("recomp_arcade_announce_where", announce_where_export);
    recomp::overlays::register_base_export("recomp_arcade_announce_owner", announce_owner_export);
    recomp::overlays::register_base_export("recomp_arcade_announce_free", announce_free_export);
    recomp::overlays::register_base_export("recomp_arcade_announce_zbuf_wanted", announce_zbuf_wanted_export);
    recomp::overlays::register_base_export("recomp_arcade_announce_zdl_orig", announce_zdl_orig_export);
    recomp::overlays::register_base_export("recomp_arcade_announce_qa", announce_qa_export);
    recomp::overlays::register_base_export("recomp_arcade_announce_listed", announce_listed_export);
    recomp::overlays::register_base_export("recomp_arcade_announce_table_qa", announce_table_qa_export);
}
