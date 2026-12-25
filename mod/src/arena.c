// The arenas: the game's ten (venues 0-9), then the arcade's (gen/arenas.py ARENAS: WCW/nWo Revenge's Monday Nitro,
// Halloween Havoc, Bash at the Beach, WrestleMania 2000's RAW IS WAR ...) -- arena 10 + k is the arcade's k.
//
// Each arena is its own (mod/NOTES.md "Arenas restructured", 2026-11-01; project rule: each arena is its own separate
// arena). The game itself has ten ring venues (10 and up are its backstage scenes), so an arcade arena plays with the
// venue byte XARENA_BASE -- for the game's code paths only ("a ring venue"): everything the arena builders read per
// arena comes from the arena's own data, found through the globals below, which the patched builders read
// (gen/patches.py ARENA_LUIS / the stage set / the table / the collision):
// - arena_lists: the base of the arena's data block in the game's arena-data layout (0x80050000 + o: the ring, crowd,
//   truss, aprons, the per-venue entries, the ropes' colour). The game's arenas: 0x80050000, their own data, read in
//   place and never written. An arcade arena: its own block (xblock[k], filled once: arena_ring.c / arena_entrance.c),
//   every per-venue entry in it its own.
// - arena_close: the same for the entrances' close scene (its place 0x690 + 16 i, its tables 0x2280..): the arena's
//   block while its close-ups (scene index XARENA_BASE) are built, else the game's.
// - arena_set_mesh / _pal / _n / _z, arena_set_parts[ARENA_SET_MAX]: the stage set (the game's array 0x8007B8A0 had room
//   for 15), arena_set_built the parts made (what's freed).
// - arena_no_table: no announce table and no steps (the game's own no-table way: rules 0x100000 / the cage).
// - arena_zone_q, arena_floor_zones, arena_zone_fix[8]: the collision -- the arena's own walls (arena_ring.c), 0 / the
//   game's for the game's arenas and an arena with the table.
// They're set as an arena or a scene is built (func_8001B220's and func_8001B3E4's entry: arena_take / arena_scene,
// from arena_current()), and stay as they are until the next.
#if __has_include("modding.h")
#include "modding.h"
#define ARENA_HOOKS 1
#endif
#include "arcade.h"
#include "arena_files.h"
#include "arena_raw_files.h"
#include "arena_stage_files.h"
#include "arena_table_files.h"
#include "arena_walls_files.h"
#include "arena_ringstage_files.h"
// an arcade arena's own (arena_ring.c, arena_entrance.c)
#ifdef ARCADE_TEST
void arena_ring_fill(u8* b, int k);
void arena_entrance_fill(u8* b, int k);
int arena_ring_set(int k, u32* mesh, u32* pal);
int arena_ring_table(int k);
static void ringstage_told(int v, int arcade);   // (the exe's ring-and-stage area: below)
#endif
extern void arena_ring_share_fill(u32* ptrs);
extern void arena_entrance_share_fill(u32* ptrs);
_Static_assert(sizeof(XWalls) == 96, "XWalls size mismatch with native_arena_rt.cpp");

#define G_LISTS      0x80050000u   // the game's arena data (data/arenaport/NM_ARENAS.md)
#define G_SET_MESHES 0x800507FCu   // ptr [v]
#define G_SET_PALS   0x80050824u   // ptr [v]
#define G_SET_COUNT  0x8005084Cu   // s16 [v]
#define O_TRUSS_PAL  0x78Cu        // ptr [v]: the light truss and the two banners' palettes
#define ARENA_SET_MAX 64           // (the stage set's parts: the game's array had 15)
#define BLOCK_SIZE   0x2890u       // (0x80050000 .. 0x80052890: every offset the patched code reads)
#define F1500        0x44BB8000u   // 1500.0f: No Mercy's sets stand about the set's node moved 1500 along z
_Static_assert(XARENA_SET_MAX <= ARENA_SET_MAX, "gen/arenas.py SET_MAX: the arena's parts array");
_Static_assert(XRAW_SET_N <= ARENA_SET_MAX, "gen/arenas_raw.py: the arena's parts array");

// ---- read by the patched game functions (their names in gen/patches.py) -------------------------------------------
u32 arena_lists = G_LISTS, arena_close = G_LISTS;
u32 arena_set_mesh, arena_set_pal, arena_set_z = F1500;
s32 arena_set_n, arena_set_built, arena_no_table;
u32 arena_zone_q, arena_floor_zones;
// New feature (Ultimate No Mercy): the CPU's look ahead (func_8012D82C, a CPU walking to a spot: ai_plan_39_walk_to_spot)
// outside the ring -- the arena's own walls, every span of its four quadrants' lists (walls_take); 0: the game's own list
// (0x8014DA2C's row 0, 0x80147C44: its barricade 10..21 and apron). The game's has record 10 across the aisle at z 800, the old
// door to the stage area, and the old aisle's sides: on a stage that is one area with the ring, a CPU going up to his man past
// z 800 saw a wall there that isn't, turned aside 300 and back toward the ring, and came again -- shaking at the ramp's foot
// (the stages work, 2026-11-20).
#define LOOK_N 32
static u32 look_list[LOOK_N];
u32 arena_zone_look;
// (step 4b: the zone lists the code names by address, the table top's record, the table-break relink -- the arena's own)
u32 arena_zone_top = 0x80147E20u, arena_zone_t28 = 0x80147E28u, arena_zone_t30 = 0x80147E30u, arena_zone_aisle = 0x80147408u;
u32 arena_zone_plane = 0x80147B7Cu, arena_rec_top = 0x80147E38u;
u32 arena_brk_at = 0x80147214u, arena_brk_val = 0x80147218u, arena_brk_zone = 0x8014CACCu;
static u32 brk_dummy;
u32 arena_zone_fix[8] = { 0x80147BB4u, 0x80147BC4u, 0x80147BD4u, 0x80147BE4u, 0x80147BF4u, 0x80147C04u, 0x80147C14u, 0x80147C24u };
#ifdef ARCADE_TEST
static const u32 game_zone_fix[8] = { 0x80147BB4u, 0x80147BC4u, 0x80147BD4u, 0x80147BE4u, 0x80147BF4u, 0x80147C04u, 0x80147C14u, 0x80147C24u };
#endif
u8 arena_set_parts[ARENA_SET_MAX * 0x34] __attribute__((aligned(16)));
int arena_current(void);
#ifdef ARCADE_TEST
static u32 fist_part_field(u32 part, u32 first) {
    for (u32 o = 0; o < 0x34u; o += 4u) {
        u32 p = RD32(part + o);
        if (GAME_PTR(p) && !(p & 3u) && RD32(p) == first) return p;
    }
    return 0;
}
void arena_raw_anim(void) {
    static s8 was[2] = { -1, -1 };
    if (arena_current() != 0 || arena_set_mesh != (u32)xraw_set_mesh || (s32)arena_set_built <= XRAW_FIST_R) { was[0] = was[1] = -1; return; }
    u32 rate = RD8(0x80052828u), t = RD32(NM_VI_COUNT) / 2u;
    if (!rate) rate = 4;
    static const u32 lists[2] = { 0x800526FCu, 0x80052790u }, counts[2] = { 0x80052738u, 0x800527CCu };
    static const u16 base[2] = { 0xE44, 0xE4C }, idx[2] = { XRAW_FIST_L, XRAW_FIST_R };
    for (u32 s = 0; s < 2; s++) {
        u32 n = RD16(counts[s]), l = RD32(lists[s]);
        if (!n || n > 32 || !GAME_PTR(l)) continue;
        l = RD32(l);
        if (!GAME_PTR(l)) continue;
        u32 id = RD16(l + 2u * ((t / rate) % n));            // (the frame's palette file)
        if (id < base[s] || id >= (u32)base[s] + 8u) { id = RD32(l + 4u * ((t / rate) % n)); }
        if (id < base[s] || id >= (u32)base[s] + 8u) continue;
        s32 k = (s32)(id - base[s]) / 2 + (s ? 4 : 0);
        if (was[s] == (s8)k) continue;
        u32 part = (u32)arena_set_parts + 0x34u * idx[s];
        u32 tex = fist_part_field(part, 0x1F3F0010u), pal = fist_part_field(part, 0xFFFF0843u);
        if (!tex || !pal) continue;
        for (u32 b = 0; b < 1032u; b++) RD8(tex + b) = xraw_fist_tex[k][b];
        for (u32 b = 0; b < 32u; b++) RD8(pal + b) = xraw_fist_pal[k][b];
        was[s] = (s8)k;
    }
}
#else
extern void plat_arena_raw_anim(void);
void arena_raw_anim(void) { plat_arena_raw_anim(); }
#endif
u32 dbg_arena_builds;              // tests: arena builds taken (arena_take)
u32 arena_font_tab = 0x80045980u, arena_close_tab = 0x801257B8u, arena_table = G_LISTS;
u32 arena_fx_tab = 0x80132CC0u, arena_vs_ptrs = 0x801497FCu, arena_vs_a = 0x80149D68u, arena_vs_b = 0x80149E80u;
static u16 xfont10[XARENA_N][10]; static u8 xclose30[XARENA_N][30];
static u32 xvs_ptr10[XARENA_N][10]; static u8 xvs_own[XARENA_N][0x24] __attribute__((aligned(4)));
static u32 xvs_a70[XARENA_N][70], xvs_b70[XARENA_N][70];
int arena_current(void); int arena_count(void);
#ifdef ARCADE_TEST
static int xtabs_made;
static void arena_tabs(void) {
    if (!xtabs_made) {
        for (int k = 0; k < XARENA_N; k++) for (int v = 0; v < 10; v++) {
            xfont10[k][v] = xarena_font[k];
            for (int c = 0; c < 3; c++) xclose30[k][3 * v + c] = xarena_close_bytes[k][c];
            xvs_ptr10[k][v] = (u32)xvs_own[k];
            for (int r = 0; r < 7; r++) { xvs_a70[k][10 * r + v] = xvs_rows_a[r]; xvs_b70[k][10 * r + v] = xvs_rows_b[r]; }
        }
        for (int k = 0; k < XARENA_N; k++) for (int b = 0; b < 0x24; b++) xvs_own[k][b] = xvs_struct[b];
        xtabs_made = 1;
    }
    int a = arena_current();
    if (a >= 10 && a < arena_count()) {
        int k = a - 10;
        arena_font_tab = (u32)xfont10[k]; arena_close_tab = (u32)xclose30[k]; arena_fx_tab = (u32)xfx_tab[k];
        arena_vs_ptrs = (u32)xvs_ptr10[k]; arena_vs_a = (u32)xvs_a70[k]; arena_vs_b = (u32)xvs_b70[k];
    } else {
        arena_font_tab = 0x80045980u; arena_close_tab = 0x801257B8u; arena_fx_tab = 0x80132CC0u;
        arena_vs_ptrs = 0x801497FCu; arena_vs_a = 0x80149D68u; arena_vs_b = 0x80149E80u;
    }
}
#endif

static u8 xblock[XARENA_N][BLOCK_SIZE] __attribute__((aligned(16)));
#ifdef ARCADE_TEST
static u8 xblock_made[XARENA_N];
static u8* block(int k) {
    if (!xblock_made[k]) {
        arena_ring_fill(xblock[k], k);
        arena_entrance_fill(xblock[k], k);
        for (u32 v = 0; v < 10; v++) *(u32*)(xblock[k] + O_TRUSS_PAL + 4u * v) = (u32)xarena_truss_pal[k];
        xblock_made[k] = 1;
    }
    return xblock[k];
}
#endif

// ---- the arena chosen: the exe's (wwe13crowd step 10 S4, 2026-12-01) ---------------------------------------------------------
// Which arena the next match plays in -- the arena numbers (0-9 the game's ten, 10 + k the arcade's k, then the arenas from folders:
// exe src/main/arcade_arenas.cpp), which of them can be played, the one picked, the one in play, a folder arena's own files -- is
// the exe's (src/main/arcade_arenas.cpp "the arena choice"). This file and every other reader in the mod ask it through the one
// interface below (docs/WWE13.md "The arena choice"), and keep no copy of it: arena_current() is the arena in play (0-9 the game's,
// its venue byte; 10.. the arcade's, or what a folder arena plays as), arena_picked() the one chosen (-1 none), arena_choose(a)
// the one for the next match (the ARENA page, QA, the attract demo, a story: logic.c). Their readers: logic.c (QA, the attract
// demo, a story's arena, QA's state), commentary.c, roster.c, tron.c (the arena in play), files.c (arena_file: a folder arena's
// files), this file (the ARENA page, the build's data below).
#ifdef ARENA_HOOKS
RECOMP_IMPORT("*", s32 recomp_arcade_choice_count(void));
RECOMP_IMPORT("*", s32 recomp_arcade_choice_there(s32 a));
RECOMP_IMPORT("*", s32 recomp_arcade_choice_random(u32 r));
RECOMP_IMPORT("*", s32 recomp_arcade_choice_venue(s32 a));
RECOMP_IMPORT("*", s32 recomp_arcade_choice_plays_as(s32 a));
RECOMP_IMPORT("*", s32 recomp_arcade_choice_label(s32 a));
RECOMP_IMPORT("*", s32 recomp_arcade_choice_game(s32 a));
RECOMP_IMPORT("*", s32 recomp_arcade_choice_preview(s32 a));
RECOMP_IMPORT("*", void recomp_arcade_choice_choose(s32 a));
RECOMP_IMPORT("*", s32 recomp_arcade_choice_picked(void));
RECOMP_IMPORT("*", s32 recomp_arcade_choice_current(void));
RECOMP_IMPORT("*", u32 recomp_arcade_choice_file(u32 file, u32 dest));
RECOMP_IMPORT("*", void recomp_arcade_choice_frame(void));
int arena_count(void) { return recomp_arcade_choice_count(); }
int arena_random(u32 r) { return recomp_arcade_choice_random(r); }       // (any arena that can be played)
int arena_venue(int a) { return recomp_arcade_choice_venue(a); }          // (the game's venue byte arena a plays with)
int arena_picked(void) { return recomp_arcade_choice_picked(); }
int arena_current(void) { return recomp_arcade_choice_current(); }
u32 arena_file(u32 file, u32 dest) { return recomp_arcade_choice_file(file, dest); }
#ifdef ARCADE_TEST
static int arena_there(int a) { return recomp_arcade_choice_there(a); }
static int arena_plays_as(int a) { return recomp_arcade_choice_plays_as(a); }
static int arena_own_label(int a) { return recomp_arcade_choice_label(a); }
static int arena_game(int a) { return recomp_arcade_choice_game(a); }
static int arena_own_preview(int a) { return recomp_arcade_choice_preview(a); }
static void choice_frame(void) { recomp_arcade_choice_frame(); }
static void choice_choose(int a) { recomp_arcade_choice_choose(a); }
#endif
#else
int arena_count(void) { return 10; }
static int arena_there(int a) { return a >= 0 && a < 10; }
int arena_random(u32 r) { return (int)(r % 10u); }
int arena_venue(int a) { return a >= 0 && a < 10 ? a : 0; }
static int arena_plays_as(int a) { return a; }
static int arena_own_label(int a) { (void)a; return 0; }
static int arena_game(int a) { (void)a; return 0; }
static int arena_own_preview(int a) { (void)a; return 0; }
int arena_picked(void) { return -1; }
int arena_current(void) { return (int)RD8(NM_VENUE); }
u32 arena_file(u32 file, u32 dest) { (void)file; (void)dest; return 0; }
static void choice_frame(void) {}
static void choice_choose(int a) { (void)a; }
#endif
#define FOLDER_LABEL_FILE0   0x7000u                  // (the exe's file numbers for the folder arenas' labels: 0x7000 + i)
#define CAT_LABEL_FILE0      0x70E9u                  // (the exe's file numbers for game-category labels: 0x70E9 + cat)
#define ARENA_CATS_MAX       8
#define FOLDER_PREVIEW_FILE0 0x7100u                  // (the exe's file numbers for the folder arenas' previews: 0x7100 + 6*i + 0..5)
// the arena for the next match (the venue written by whoever chose: arena_venue(a)) -- and the tables by the venue byte the
// arena's own from now (arena_tabs: the build's data, this file's until it is the exe's)
#ifdef ARCADE_TEST
void arena_choose(int a) {
    choice_choose(a);
    arena_tabs();
}
#else
extern void plat_arena_choose(int a);
void arena_choose(int a) { plat_arena_choose(a); }
#endif

#ifdef XSTAGE5_CLOSE_N
static u8 gclose5[BLOCK_SIZE] __attribute__((aligned(16)));
#endif
#ifdef ARCADE_TEST
static void walls_told(void);
static void build_told(void);
// the arena's own walls in (gen/arenas_walls.py: every arena's, the game's ten and the arcade's) -- the table's side of
// the barricade linked back as it is with the table and its top's floor zone put back (a break in the last match
// relinked / cleared them: func_8012DCC0 case 2, arena_brk_*)
static void walls_take(int a) {
    if (a < 0 || a >= XWALLS_N) return;
    const XWalls* w = xwalls[a];
    arena_zone_q = (u32)w->zq; arena_floor_zones = w->fz;
    for (int i = 0; i < 8; i++) arena_zone_fix[i] = w->fix[i];
    arena_zone_top = w->top; arena_zone_t28 = w->t28; arena_zone_t30 = w->t30; arena_zone_aisle = w->aisle;
    arena_zone_plane = w->plane; arena_rec_top = w->rec_top;
    *(u32*)w->brk_at = w->linked;
    if (w->brk_zone) *(u32*)w->brk_zone = w->brk_span;
    arena_brk_at = w->brk_at; arena_brk_val = w->brk_val; arena_brk_zone = w->brk_zone ? w->brk_zone : (u32)&brk_dummy;
    // New feature (Ultimate No Mercy): the CPU's look ahead, the same walls (arena_zone_look above): each span once
    u32 n = 0;
    for (int q = 0; q < 4; q++)
        for (const u32* l = (const u32*)w->zq[q]; *l && n < LOOK_N - 1; l++) {
            u32 k = 0;
            while (k < n && look_list[k] != *l) k++;
            if (k == n) look_list[n++] = *l;
        }
    look_list[n] = 0;
    arena_zone_look = n ? (u32)look_list : 0;
    walls_told();
}
// the ring arena of venue v about to be built (func_8001B220 -> 8001B548, or the ring made again in place at the
// entrances' end: func_8001B3E4 -> 8001C62C / 8001B548): its data
static void arena_take(int v) {
    int a = arena_current(), k = a >= 10 && v == XARENA_BASE ? a - 10 : -1;
    dbg_arena_builds++;
    build_told();                               // (the exe: where the stage set's variables and the lists' base are, once)
    ringstage_told(v, a >= 10 ? a - 10 : -1);   // (each arena's ring and stage one area: the exe's, native_ringstage.cpp)
    if (k >= 0 && k < XARENA_N) {
        arena_lists = (u32)block(k); arena_table = (u32)xtable_block[10 + k];
        u32 m = 0, p = 0;
        arena_set_n = arena_ring_set(k, &m, &p); arena_set_mesh = m; arena_set_pal = p;
        arena_set_z = 0;                          // (Revenge's pieces where Revenge has them: the node not moved)
        arena_no_table = !arena_ring_table(k);
        walls_take(10 + k);
        return;
    }
    arena_lists = G_LISTS;
    arena_table = v >= 0 && v < 10 ? (u32)xtable_block[v] : G_LISTS;
    arena_set_z = F1500; arena_no_table = 0;
    if (v >= 0 && v < 10) walls_take(v);
    else {                                            // (venue 30, the ring alone: the game's own zones)
        arena_zone_q = 0; arena_floor_zones = 0; arena_zone_look = 0;
        for (int i = 0; i < 8; i++) arena_zone_fix[i] = game_zone_fix[i];
        arena_zone_top = 0x80147E20u; arena_zone_t28 = 0x80147E28u; arena_zone_t30 = 0x80147E30u; arena_zone_aisle = 0x80147408u;
        arena_zone_plane = 0x80147B7Cu; arena_rec_top = 0x80147E38u;
        arena_brk_at = 0x80147214u; arena_brk_val = 0x80147218u; arena_brk_zone = 0x8014CACCu;
        walls_told();
    }
    // its stage set: the mod's for RAW IS WAR and No Mercy's other arenas (their close sets at the old sets' place:
    // gen/arenas_raw.py, gen/arenas_stages.py), else the game's own entry (read, as the game does)
    if (v == 0) { arena_set_mesh = (u32)xraw_set_mesh; arena_set_pal = (u32)xraw_set_pal; arena_set_n = XRAW_SET_N; }
    else if (v > 0 && v < XSTAGE_N && xstage_mesh[v]) {
        arena_set_mesh = (u32)xstage_mesh[v]; arena_set_pal = (u32)xstage_pal[v]; arena_set_n = xstage_n[v];
    } else {
        u32 vv = (u32)(v & 0xFF);
        arena_set_mesh = RD32(G_SET_MESHES + 4u * vv); arena_set_pal = RD32(G_SET_PALS + 4u * vv); arena_set_n = RDS16(G_SET_COUNT + 2u * vv);
    }
}
#define O_CLOSE_EXTRA     0x2354u   // ptr[]: the extra list's meshes; 0x2390 ptr[] palettes; 0x23CC s16[] count
#define O_CLOSE_EXTRA_PAL 0x2390u
#define O_CLOSE_EXTRA_N   0x23CCu
#define O_CLOSE_EXTRA_OFF 0x23ECu   // float[3] per scene (12 bytes)
static const struct { u16 o; u8 size; } close_entries[] = {   // (every table the close scene's code reads by index)
    { 0x2280, 4 }, { 0x22BC, 4 }, { 0x22F8, 4 }, { 0x2334, 2 }, { 0x2354, 4 }, { 0x2390, 4 }, { 0x23CC, 2 },
    { 0x24A0, 4 }, { 0x24DC, 4 }, { 0x2518, 2 }, { 0x2538, 4 }, { 0x2574, 4 }, { 0x25B0, 2 }, { 0x2684, 4 },
    { 0x26C0, 4 }, { 0x26FC, 4 }, { 0x2738, 2 }, { 0x2758, 4 }, { 0x2790, 4 }, { 0x27CC, 2 }, { 0x27EC, 4 }, { 0x2828, 1 } };
#ifdef XSTAGE5_CLOSE_N
static int gclose5_made;
static u32 game_close_block(int v) {
    if (v != 5) return 0;
    u8* b = gclose5; const u32 i = 5;
    if (!gclose5_made) {
        for (u32 e = 0; e < sizeof close_entries / sizeof close_entries[0]; e++) {
            u32 o = close_entries[e].o + close_entries[e].size * i;
            for (u32 c = 0; c < close_entries[e].size; c++) b[o + c] = RD8(G_LISTS + o + c);
        }
        for (u32 c = 0; c < 16; c++) b[0x690u + 16u * i + c] = RD8(G_LISTS + 0x690u + 16u * i + c);   // (its place)
        *(u32*)(b + O_CLOSE_EXTRA + 4u * i) = (u32)xstage5_close_mesh;
        *(u32*)(b + O_CLOSE_EXTRA_PAL + 4u * i) = (u32)xstage5_close_pal;
        *(s16*)(b + O_CLOSE_EXTRA_N + 2u * i) = XSTAGE5_CLOSE_N;
        for (u32 c = 0; c < 3; c++) *(float*)(b + O_CLOSE_EXTRA_OFF + 12u * i + 4u * c) = 0.0f;
        gclose5_made = 1;
    }
    return (u32)b;
}
#else
static u32 game_close_block(int v) { (void)v; return 0; }
#endif
static void arena_scene(int s) {
    int a = arena_current(), k = a >= 10 && s - 10 == XARENA_BASE ? a - 10 : -1;
    u32 g = a < 10 && s - 10 == a && RD8(NM_VENUE) == (u8)a ? game_close_block(a) : 0;
    arena_close = k >= 0 && k < XARENA_N ? (u32)block(k) : g ? g : G_LISTS;
}
void arena_on_build(s32 venue) {   // func_8001B220's entry (the arena's build: the venue, or a scene >= 10)
    s16 v = (s16)venue;
    if (v >= 10 && v != 30) arena_scene(v); else arena_take(v);
}
void arena_on_scene(s32 scene) {   // func_8001B3E4's entry (the entrances: the close scene, then the ring again)
    s16 s = (s16)scene;
    if (s >= 10) arena_scene(s); else arena_take(s);
}
#endif
#ifndef ARENA_HOOKS
static const u32 walls_vars_plain[13] = {
    (u32)&arena_zone_q, (u32)&arena_zone_look, (u32)&arena_zone_top, (u32)&arena_zone_t28, (u32)&arena_zone_t30,
    (u32)&arena_zone_aisle, (u32)&arena_zone_plane, (u32)&arena_rec_top, (u32)&arena_brk_val, (u32)&arena_brk_at,
    (u32)&arena_brk_zone, (u32)&arena_floor_zones, (u32)arena_zone_fix };
#endif
#ifdef ARENA_HOOKS
RECOMP_IMPORT("*", void recomp_arcade_arena_walls(u32 table));
static const u32 walls_vars[14] = {
    (u32)&arena_zone_q, (u32)&arena_zone_look, (u32)&arena_zone_top, (u32)&arena_zone_t28, (u32)&arena_zone_t30,
    (u32)&arena_zone_aisle, (u32)&arena_zone_plane, (u32)&arena_rec_top, (u32)&arena_brk_val, (u32)&arena_brk_at,
    (u32)&arena_brk_zone, (u32)&arena_floor_zones, (u32)arena_zone_fix, 14u };
#ifdef ARCADE_TEST
static void walls_told(void) { recomp_arcade_arena_walls((u32)walls_vars); }
#endif
RECOMP_IMPORT("*", void recomp_arcade_arena_build(u32 table));
static const u32 build_vars[19] = {
    (u32)&arena_lists, (u32)&arena_set_mesh, (u32)&arena_set_pal, (u32)&arena_set_n, (u32)&arena_set_z, (u32)&arena_set_built,
    (u32)arena_set_parts, (u32)&arena_close, (u32)&arena_table, (u32)&arena_no_table, (u32)&arena_font_tab, (u32)&arena_fx_tab,
    (u32)&arena_vs_ptrs, (u32)&arena_vs_a, (u32)&arena_vs_b, (u32)&arena_close_tab,
#ifdef ARCADE_TEST
    (u32)&arena_on_build, (u32)&arena_on_scene,
#else
    0u, 0u,
#endif
    19u };
void arena_rt_share(void);
#ifdef ARCADE_TEST
static void build_told(void) { static int told; if (!told) { recomp_arcade_arena_build((u32)build_vars); told = 1; } }
void arena_build_share(void) { build_told(); }
#else
void arena_build_share(void) { arena_rt_share(); }
#endif
RECOMP_IMPORT("*", u32 recomp_arcade_arena_wall(s32 which));
u32 arena_wall_in_play(int which) { return recomp_arcade_arena_wall(which); }
RECOMP_IMPORT("*", u32 recomp_arcade_ringstage_take(u32 maps, s32 venue, s32 arcade));
RECOMP_IMPORT("*", void recomp_arcade_ringstage_ai(void));
RECOMP_IMPORT("*", void recomp_arcade_ringstage_ai_post(void));
RECOMP_IMPORT("*", float recomp_arcade_ringstage_ground_at(float x, float z));
RECOMP_IMPORT("*", s32 recomp_arcade_ringstage_front(void));
RECOMP_IMPORT("*", void recomp_arcade_ringstage_qa(u32 q, s32 mode));
static s16 arrive_spots[84] __attribute__((aligned(4)));   // (the arena's arrival spots: the exe makes them, func_80115000's edit reads them)
static const u32 ringstage_maps[5] = { (u32)xrs_arenas, XRS_N, XARENA_BASE, XARENA_N, (u32)arrive_spots };
u32 arena_arrive = 0x8014638Cu;                 // (func_80115000's edit: the arrival spots, the arena's or the game's)
#ifdef ARCADE_TEST
static void ringstage_told(int v, int arcade) { arena_arrive = recomp_arcade_ringstage_take((u32)ringstage_maps, v, arcade); }
#endif
void ringstage_ai(void) { recomp_arcade_ringstage_ai(); }
void ringstage_ai_post(void) { recomp_arcade_ringstage_ai_post(); }
float ringstage_ground_at(float x, float z) { return recomp_arcade_ringstage_ground_at(x, z); }
int ringstage_front(void) { return recomp_arcade_ringstage_front(); }
void ringstage_qa(u32 q, int mode) { recomp_arcade_ringstage_qa(q, mode); }
#else
u32 arena_wall_in_play(int which) { return which >= 0 && which < 13 ? RD32(walls_vars_plain[which]) : 0; }
u32 arena_arrive = 0x8014638Cu;
static void ringstage_told(int v, int arcade) { (void)v; (void)arcade; }
void ringstage_ai(void) {}
void ringstage_ai_post(void) {}
float ringstage_ground_at(float x, float z) { (void)x; (void)z; return 0.0f; }
int ringstage_front(void) { return 2305; }
void ringstage_qa(u32 q, int mode) { (void)q; (void)mode; }
static void walls_told(void) {}
static void build_told(void) {}
void arena_build_share(void) {}
#endif
// (func_8001B220 arena_on_build and func_8001B3E4 arena_on_scene hooks moved native: native_arena_copies.cpp)

// ---- the Versus ARENA page (menu screen 5, ovl_c; data/arenaport/ARENA_PAGE.md) past ten rows -------------------------
// Its ten rows are a window on the list (the arenas the game shows -- its unlocked ones, packed by func_8012D614 --
// then ours): row s is list[top + s], labelled 0x6500 + s, its label picture and photo the ovl_c tables' entry s (only
// func_80124698 reads them: written while the page is up, the game's own back when it's left). Down on the bottom
// row / up on the top one move the window while there's more that way (pg_links). The game
// takes a row as label & 0xF into NM_SEL_ARENA (A: then the page's memory 0x80158156; Start: on to the venue byte
// through func_80135EE8): the same frame that row is made the arena's venue in all of them, and the arena chosen.
#define PG_LABEL_FILES   0x80148044u   // u16[10]: a row's label picture by label & 0xFF
#define PG_PREVIEW_FILES 0x80148058u   // u16[10][6]: the photo's six tiles by the cursor row's label & 0xF
#define PG_BACKDROP      0x80148E08u   // u16: the VS / loading backdrop's first file, venue XARENA_BASE's (0x80148DE0[13 + 7])
#define PG_CURSOR        0x8015897Cu   // s16
#define PG_DEFS          0x8014C10Cu   // the rows' definitions (0x16 each: up link +6, down +7)
#define PG_ROWS          0x8015898Cu   // u32: the rows (0x88 each: +0x4A flags, +0x60 label)
#define PG_MEMORY        0x80158156u   // s8: the page's remembered choice
#define PG_MENU_SOUND    0x8015B9E0u   // s32: menu SFX (0x402 confirm, 0x403 back)
#define NM_SEL_ARENA     0x800A946Fu
#define NM_VENUE_COPY    0x800BD5A0u
#define PG_ROWS_N        10
static const u16 game_preview0[10] = { 0x4641, 0x4665, 0x463B, 0x466B, 0x4635, 0x464D, 0x4659, 0x4647, 0x4653, 0x465F };
#define GAME_LABEL0      0x462Bu
#define GAME_BACKDROP_WM 0x47A5u       // (0x468D + 0x28 x 7)

#ifdef ARENA_HOOKS
extern void plat_arena_rt_share(u32 ptrs);
static u32 arena_rt_share_ptrs[114] __attribute__((aligned(8)));
static int arena_rt_shared;
void arena_rt_share(void) {
    if (arena_rt_shared) return;
    arena_rt_shared = 1;
    arena_rt_share_ptrs[0]  = (u32)&arena_lists;
    arena_rt_share_ptrs[1]  = (u32)&arena_close;
    arena_rt_share_ptrs[2]  = (u32)&arena_set_mesh;
    arena_rt_share_ptrs[3]  = (u32)&arena_set_pal;
    arena_rt_share_ptrs[4]  = (u32)&arena_set_z;
    arena_rt_share_ptrs[5]  = (u32)&arena_set_n;
    arena_rt_share_ptrs[6]  = (u32)&arena_set_built;
    arena_rt_share_ptrs[7]  = (u32)&arena_no_table;
    arena_rt_share_ptrs[8]  = (u32)arena_set_parts;
    arena_rt_share_ptrs[9]  = (u32)&arena_zone_q;
    arena_rt_share_ptrs[10] = (u32)&arena_floor_zones;
    arena_rt_share_ptrs[11] = (u32)&arena_zone_look;
    arena_rt_share_ptrs[12] = (u32)look_list;
    arena_rt_share_ptrs[13] = (u32)&arena_zone_top;
    arena_rt_share_ptrs[14] = (u32)&arena_zone_t28;
    arena_rt_share_ptrs[15] = (u32)&arena_zone_t30;
    arena_rt_share_ptrs[16] = (u32)&arena_zone_aisle;
    arena_rt_share_ptrs[17] = (u32)&arena_zone_plane;
    arena_rt_share_ptrs[18] = (u32)&arena_rec_top;
    arena_rt_share_ptrs[19] = (u32)&arena_brk_at;
    arena_rt_share_ptrs[20] = (u32)&arena_brk_val;
    arena_rt_share_ptrs[21] = (u32)&arena_brk_zone;
    arena_rt_share_ptrs[22] = (u32)&brk_dummy;
    arena_rt_share_ptrs[23] = (u32)arena_zone_fix;
    arena_rt_share_ptrs[24] = (u32)&dbg_arena_builds;
    arena_rt_share_ptrs[25] = (u32)&arena_font_tab;
    arena_rt_share_ptrs[26] = (u32)&arena_close_tab;
    arena_rt_share_ptrs[27] = (u32)&arena_table;
    arena_rt_share_ptrs[28] = (u32)&arena_fx_tab;
    arena_rt_share_ptrs[29] = (u32)&arena_vs_ptrs;
    arena_rt_share_ptrs[30] = (u32)&arena_vs_a;
    arena_rt_share_ptrs[31] = (u32)&arena_vs_b;
    arena_rt_share_ptrs[32] = (u32)&arena_arrive;
    arena_rt_share_ptrs[33] = (u32)walls_vars;
    arena_rt_share_ptrs[34] = (u32)build_vars;
    arena_rt_share_ptrs[35] = (u32)ringstage_maps;
    arena_rt_share_ptrs[36] = (u32)xfont10;
    arena_rt_share_ptrs[37] = (u32)xclose30;
    arena_rt_share_ptrs[38] = (u32)xvs_ptr10;
    arena_rt_share_ptrs[39] = (u32)xvs_own;
    arena_rt_share_ptrs[40] = (u32)xvs_a70;
    arena_rt_share_ptrs[41] = (u32)xvs_b70;
    arena_rt_share_ptrs[42] = (u32)xblock;
#ifdef XSTAGE5_CLOSE_N
    arena_rt_share_ptrs[43] = (u32)gclose5;
#else
    arena_rt_share_ptrs[43] = 0u;
#endif
    arena_rt_share_ptrs[44] = XARENA_N;
    arena_rt_share_ptrs[45] = XARENA_BASE;
    arena_rt_share_ptrs[46] = (u32)xarena_page_order;
    arena_rt_share_ptrs[47] = (u32)xarena_truss_pal;
    arena_rt_share_ptrs[48] = (u32)xarena_label_file;
    arena_rt_share_ptrs[49] = (u32)xarena_preview_file;
    arena_rt_share_ptrs[50] = (u32)xarena_backdrop_file;
    arena_rt_share_ptrs[51] = (u32)xraw_set_mesh;
    arena_rt_share_ptrs[52] = (u32)xraw_set_pal;
    arena_rt_share_ptrs[53] = XRAW_SET_N;
    arena_rt_share_ptrs[54] = XRAW_FIST_L;
    arena_rt_share_ptrs[55] = XRAW_FIST_R;
    arena_rt_share_ptrs[56] = (u32)xraw_fist_tex;
    arena_rt_share_ptrs[57] = (u32)xraw_fist_pal;
    arena_rt_share_ptrs[58] = XSTAGE_N;
    arena_rt_share_ptrs[59] = (u32)xstage_mesh;
    arena_rt_share_ptrs[60] = (u32)xstage_pal;
    arena_rt_share_ptrs[61] = (u32)xstage_n;
#ifdef XSTAGE5_CLOSE_N
    arena_rt_share_ptrs[62] = (u32)xstage5_close_mesh;
    arena_rt_share_ptrs[63] = (u32)xstage5_close_pal;
    arena_rt_share_ptrs[64] = XSTAGE5_CLOSE_N;
#else
    arena_rt_share_ptrs[62] = 0u;
    arena_rt_share_ptrs[63] = 0u;
    arena_rt_share_ptrs[64] = 0u;
#endif
    arena_rt_share_ptrs[65] = (u32)xarena_font;
    arena_rt_share_ptrs[66] = (u32)xarena_close_bytes;
    arena_rt_share_ptrs[67] = (u32)xtable_block;
    arena_rt_share_ptrs[68] = (u32)xfx_tab;
    arena_rt_share_ptrs[69] = (u32)xvs_struct;
    arena_rt_share_ptrs[70] = (u32)xvs_rows_a;
    arena_rt_share_ptrs[71] = (u32)xvs_rows_b;
    arena_rt_share_ptrs[72] = XWALLS_N;
    arena_rt_share_ptrs[73] = (u32)xwalls;
    arena_ring_share_fill(arena_rt_share_ptrs);
    arena_entrance_share_fill(arena_rt_share_ptrs);
    arena_rt_share_ptrs[113] = (u32)game_preview0;
    plat_arena_rt_share((u32)arena_rt_share_ptrs);
}
#else
void arena_rt_share(void) {}
#endif

#ifdef ARCADE_TEST
// Two-level ARENA page: level 0 = Game Select top menu, level 1 = arenas belonging to the selected game.
static u8 pg_all[256]; static int pg_all_n;
static u8 pg_cats[ARENA_CATS_MAX], pg_cat_preview[ARENA_CATS_MAX]; static int pg_cat_n, pg_cat_cur;
static u8 pg_list[256]; static int pg_n, pg_top, pg_in, pg_cur_prev;
static int pg_level, pg_cat;         // 0 = game picker, 1 = arenas in pg_cat
static int pg_confirm = -1;          // the row A / Start / R was pressed on (pad hook) -> the arena, this frame
static int pg_memory = -1;           // the arena last chosen on the page (venue 7 alone can't tell ours from WrestleMania)
static int pg_enter_pending, pg_back_pending, pg_keep_arena;
static u16 pg_held[4];

int arena_page_in_sub(void) { return pg_in && pg_level == 1 && pg_cat_n > 1; }
int arena_page_at_arenas(void) { return pg_in && pg_level == 1; }

static u16 arena_label_file(int a) {
    const int base = arena_plays_as(a);
    u16 label = base < 10 ? (u16)(GAME_LABEL0 + base) : xarena_label_file[base - 10];
    if (a >= 10 + XARENA_N && arena_own_label(a)) label = (u16)(FOLDER_LABEL_FILE0 + (u32)(a - (10 + XARENA_N)));
    return label;
}
static u16 arena_preview_file(int a) {
    const int base = arena_plays_as(a);
    u16 prev = base < 10 ? game_preview0[base] : xarena_preview_file[base - 10];
    if (a >= 10 + XARENA_N && arena_own_preview(a)) prev = (u16)(FOLDER_PREVIEW_FILE0 + 6u * (u32)(a - (10 + XARENA_N)));
    return prev;
}

// Row up/down links in PG_DEFS: exact wrap when pg_n <= PG_ROWS_N, window scroll when pg_n > PG_ROWS_N, stock restore on exit.
static void pg_links(int ours) {
    for (int r = 0; r < PG_ROWS_N; r++) {
        RD8(PG_DEFS + 0x16u * (u32)r + 6u) = (u8)((r + PG_ROWS_N - 1) % PG_ROWS_N);
        RD8(PG_DEFS + 0x16u * (u32)r + 7u) = (u8)((r + 1) % PG_ROWS_N);
    }
    if (!ours || pg_n <= 0) return;
    if (pg_n <= PG_ROWS_N) {
        int last = pg_n - 1;
        RD8(PG_DEFS + 6u) = (u8)last;
        RD8(PG_DEFS + 0x16u * (u32)last + 7u) = 0;
    } else {
        RD8(PG_DEFS + 6u) = (u8)(pg_top > 0 ? 0 : PG_ROWS_N - 1);
        RD8(PG_DEFS + 0x16u * (PG_ROWS_N - 1) + 7u) = (u8)(pg_top + PG_ROWS_N < pg_n ? PG_ROWS_N - 1 : 0);
    }
}
static void pg_tables(int ours) {
    for (int s = 0; s < PG_ROWS_N; s++) {
        u16 label, prev;
        if (ours && pg_top + s < pg_n) {
            if (pg_level == 0) {
                int c = pg_list[pg_top + s];
                label = (u16)(CAT_LABEL_FILE0 + (u32)c);
                prev = arena_preview_file(pg_cat_preview[pg_top + s]);
            } else {
                int a = pg_list[pg_top + s];
                label = arena_label_file(a);
                prev = arena_preview_file(a);
            }
        } else {
            label = (u16)(GAME_LABEL0 + s);
            prev = game_preview0[s];
        }
        RD16(PG_LABEL_FILES + 2u * s) = label;
        for (u32 k = 0; k < 6; k++) RD16(PG_PREVIEW_FILES + 12u * s + 2u * k) = (u16)(prev + k);
    }
}
static void pg_fade_in(u32 rows) {
    for (u32 s = 0; s < PG_ROWS_N; s++) RD8(rows + 0x88u * s + 0x56u) = 0;
}
static void pg_apply_rows(u32 rows, int at) {
    if (pg_n <= 0) return;
    if (at < 0 || at >= pg_n) at = 0;
    pg_top = at >= PG_ROWS_N ? at - (PG_ROWS_N - 1) : 0;
    for (u32 s = 0; s < PG_ROWS_N; s++) {
        u32 row = rows + 0x88u * s;
        if ((int)s < pg_n) { RD16(row + 0x60) = (u16)(0x6500u + s); RD16(row + 0x4A) &= 0xFFF0u; }
        else RD16(row + 0x4A) |= 1u;
    }
    RDS16(PG_CURSOR) = (s16)(at - pg_top);
    pg_cur_prev = at - pg_top;
    pg_links(1);
    pg_tables(1);
}
static void pg_show_cats(u32 rows, int at) {
    pg_level = 0;
    pg_n = pg_cat_n;
    for (int i = 0; i < pg_cat_n; i++) pg_list[i] = pg_cats[i];
    pg_apply_rows(rows, at);
}
static void pg_show_arenas(u32 rows, int cat) {
    pg_level = 1;
    pg_cat = cat;
    pg_n = 0;
    for (int i = 0; i < pg_all_n && pg_n < (int)sizeof pg_list; i++) {
        if (arena_game(pg_all[i]) == cat) pg_list[pg_n++] = pg_all[i];
    }
    int want = pg_memory >= 0 ? pg_memory : RDS8(PG_MEMORY) >= 0 ? RDS8(PG_MEMORY) : RD8(NM_SEL_ARENA);
    int at = 0;
    for (int i = 0; i < pg_n; i++) if (pg_list[i] == want) { at = i; break; }
    pg_apply_rows(rows, at);
}

// every frame: menus_on -- ovl_c is in (the title's signature); on_page -- the ARENA page up and set up
void arena_page_frame(int menus_on, int on_page) {
    if (!menus_on) { pg_in = 0; pg_enter_pending = 0; pg_back_pending = 0; pg_keep_arena = 0; return; }
    // the VS / loading screens' backdrop: ours while one of ours is chosen (they show venue XARENA_BASE's)
    const int picked = arena_picked();
    RD16(PG_BACKDROP) = picked >= 10 && arena_plays_as(picked) >= 10 ? xarena_backdrop_file[arena_plays_as(picked) - 10] : GAME_BACKDROP_WM;
    if (pg_confirm >= 0) {                        // (the game took the row as an arena this frame: it's the venue)
        int s = pg_confirm; pg_confirm = -1;      // (A leaves the page that frame: whatever page is up now)
        if (pg_level == 1 && pg_top + s < pg_n) {
            int a = pg_list[pg_top + s];
            u8 v = (u8)arena_venue(a);
            RD8(NM_SEL_ARENA) = v; RDS8(PG_MEMORY) = (s8)v;
            if (RD8(NM_VENUE) == (u8)s) RD8(NM_VENUE) = v;
            if (RD8(NM_VENUE_COPY) == (u8)s) RD8(NM_VENUE_COPY) = v;
            arena_choose(a); pg_memory = a;
        }
    }
    if (pg_keep_arena) {                          // (tabbed away from game picker or backed with L: preserve actual arena)
        pg_keep_arena = 0;
        int a = pg_memory >= 0 ? pg_memory : 0;
        u8 v = (u8)arena_venue(a);
        RD8(NM_SEL_ARENA) = v; RDS8(PG_MEMORY) = (s8)v;
        if (pg_memory >= 0) arena_choose(a);
    }
    if (!on_page) {
        if (pg_in) { pg_tables(0); pg_links(0); pg_in = 0; pg_level = 0; pg_enter_pending = 0; pg_back_pending = 0; }
        return;
    }
    u32 rows = RD32(PG_ROWS);
    if (!GAME_PTR(rows)) return;
    if (!pg_in) {
        // Collect all unlocked stock arenas + built-in extras + folder arenas
        pg_all_n = 0;
        for (u32 r = 0; r < PG_ROWS_N; r++) {
            u32 row = rows + 0x88u * r;
            if (!(RD16(row + 0x4A) & 1) && (RD16(row + 0x60) & 0xFF00u) == 0x6500u) pg_all[pg_all_n++] = (u8)(RD16(row + 0x60) & 0xF);
        }
        for (int k = 0; k < XARENA_N && pg_all_n < (int)sizeof pg_all; k++) if (arena_there(10 + xarena_page_order[k])) pg_all[pg_all_n++] = (u8)(10 + xarena_page_order[k]);
        for (int a = 10 + XARENA_N; a < arena_count() && pg_all_n < (int)sizeof pg_all; a++) pg_all[pg_all_n++] = (u8)a;
        // Build active game categories in order (only games with >= 1 available arena)
        pg_cat_n = 0;
        for (int c = 0; c < ARENA_CATS_MAX; c++) {
            for (int i = 0; i < pg_all_n; i++) {
                if (arena_game(pg_all[i]) == c) {
                    pg_cats[pg_cat_n] = (u8)c;
                    pg_cat_preview[pg_cat_n] = pg_all[i];
                    pg_cat_n++;
                    break;
                }
            }
        }
        // Position cursor on the game containing the last-chosen arena
        int want = pg_memory >= 0 ? pg_memory : RDS8(PG_MEMORY) >= 0 ? RDS8(PG_MEMORY) : RD8(NM_SEL_ARENA);
        int want_cat = arena_game(want);
        pg_cat_cur = 0;
        for (int i = 0; i < pg_cat_n; i++) if (pg_cats[i] == want_cat) { pg_cat_cur = i; break; }
        pg_enter_pending = 0; pg_back_pending = 0; pg_keep_arena = 0;
        for (int i = 0; i < 4; i++) pg_held[i] = 0xFFFFu;   // ignore buttons still held from the screen transition into ARENA
        if (pg_cat_n > 1) pg_show_cats(rows, pg_cat_cur);
        else pg_show_arenas(rows, pg_cat_n > 0 ? pg_cats[0] : 0);
        pg_in = 1;
        return;
    }
    // Level transitions triggered by arena_page_pad
    if (pg_enter_pending) {
        pg_enter_pending = 0;
        if (pg_level == 0) {
            int idx = pg_top + RDS16(PG_CURSOR);
            if (idx >= 0 && idx < pg_cat_n) {
                pg_cat_cur = idx;
                pg_show_arenas(rows, pg_cats[idx]);
                pg_fade_in(rows);
                RD32(PG_MENU_SOUND) = 0x402u;
                return;
            }
        }
    }
    if (pg_back_pending) {
        pg_back_pending = 0;
        if (pg_level == 1 && pg_cat_n > 1) {
            pg_show_cats(rows, pg_cat_cur);
            pg_fade_in(rows);
            RD32(PG_MENU_SOUND) = 0x403u;
            return;
        }
    }
    // Window scrolling for the active list (level 0 or level 1)
    int cur = RDS16(PG_CURSOR);
    u16 pr = RD16(NM_PRESSED);
    if (pg_n > PG_ROWS_N) {
        if (pg_cur_prev == PG_ROWS_N - 1 && cur == 0) pg_top = 0;                       // (wrapped down)
        else if (pg_cur_prev == 0 && cur == PG_ROWS_N - 1) pg_top = pg_n - PG_ROWS_N;   // (wrapped up)
        // (on the edge row already: the press that brought the cursor there isn't a scroll too)
        else if (cur == PG_ROWS_N - 1 && pg_cur_prev == cur && (pr & BTN_DD) && pg_top + PG_ROWS_N < pg_n) pg_top++;
        else if (cur == 0 && pg_cur_prev == cur && (pr & BTN_DU) && pg_top > 0) pg_top--;
    }
    pg_links(1);
    pg_cur_prev = cur;
    pg_tables(1);
}

// the pad hook on the ARENA page: level 0 A/Start enters game; level 1 B goes back to game picker, A/Start/R confirms arena
void arena_page_pad(u16* ob, u16* oe, int ports) {
    if (!pg_in) return;
    for (int i = 0; i < ports && i < 4; i++) {
        pg_held[i] &= ob[i];
        ob[i] &= (u16)~pg_held[i];
        oe[i] &= (u16)~pg_held[i];
    }
    u16 pr = 0;
    for (int i = 0; i < ports && i < 4; i++) pr |= oe[i];
    if (pg_level == 0) {
        if (pr & (BTN_A | BTN_START)) {
            pg_enter_pending = 1;
            for (int i = 0; i < ports && i < 4; i++) {
                pg_held[i] |= (u16)(ob[i] & (BTN_A | BTN_START));
                ob[i] &= (u16)~(BTN_A | BTN_START);
                oe[i] &= (u16)~(BTN_A | BTN_START);
            }
            RD16(NM_PRESSED) &= (u16)~(BTN_A | BTN_START);
        } else if (pr & (BTN_L | BTN_R)) {
            pg_keep_arena = 1;
        }
    } else {
        if ((pr & BTN_B) && pg_cat_n > 1) {
            pg_back_pending = 1;
            for (int i = 0; i < ports && i < 4; i++) {
                pg_held[i] |= (u16)(ob[i] & BTN_B);
                ob[i] &= (u16)~BTN_B;
                oe[i] &= (u16)~BTN_B;
            }
            RD16(NM_PRESSED) &= (u16)~BTN_B;
        } else if (pr & (BTN_A | BTN_START | BTN_R)) {
            pg_confirm = RDS16(PG_CURSOR);
        } else if (pr & BTN_L) {
            pg_keep_arena = 1;
        }
    }
}

void arena_frame(void) {
    // (back in the menus or at the title after the match it was chosen for: the next one's chosen again)
    build_told();                               // (wwe13crowd step 10: the exe reads the tables below from the first frame)
    choice_frame();                             // (the exe's choice: cleared back in the menus after its match)
    arena_tabs();
}
#else
extern void plat_arena_frame(void);
extern void plat_arena_page_frame(int menus_on, int on_page);
extern void plat_arena_page_pad(u16* ob, u16* oe, int ports);
extern int plat_arena_page_in_sub(void);
extern int plat_arena_page_at_arenas(void);
void arena_frame(void) { arena_rt_share(); plat_arena_frame(); }
void arena_page_frame(int menus_on, int on_page) { plat_arena_page_frame(menus_on, on_page); }
void arena_page_pad(u16* ob, u16* oe, int ports) { plat_arena_page_pad(ob, oe, ports); }
int arena_page_in_sub(void) { return plat_arena_page_in_sub(); }
int arena_page_at_arenas(void) { return plat_arena_page_at_arenas(); }
#endif
