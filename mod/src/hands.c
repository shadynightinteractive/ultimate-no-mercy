// The hands: func_80016D2C, every frame, in C -- No Mercy's for its models, WrestleMania 2000's for its.
//
// A model's hands (parts 17 18 9 10, palm and fingers of each) are drawn in the pose its animation names
// (0x80076588[slot], 0-19): per hand piece a table gives the pose's mesh, and func_8000DEC4 copies that
// mesh's vertices into the piece and draws it with the model's own hand picture (func_80017190 keeps a
// copy of each). The meshes are the game's, loaded once (func_8001692C), shared by every model; pose 0
// of No Mercy's is the model's own hand. WrestleMania 2000 has its own meshes (bigger hands: its models'
// hand pictures are 64 x 32, No Mercy's 32 x 16), tables and hand kinds (its 80016F3C loads them,
// 800173AC every frame, 8001770C keeps the pictures): a model of it gets those (loaded from its files
// with No Mercy's own loaders, the first time one is made).
#include "arcade.h"
#include "gamefn.h"
#include "skel.h"
#include "wmport_files.h"

GAMEFN(void, func_8000DEC4, 0x8000DEC4u, (u32 state, u32 bone, u32 src, u32 dst));
GAMEFN(void, func_8000E014, 0x8000E014u, (u32 bone, u32 part, u32 joint));
GAMEFN(void, func_8000CAF8, 0x8000CAF8u, (u32 part, s32 tex, s32 pal, s32 at, s32 n, s32 shift, s32 z));
GAMEFN(void, func_8001089C, 0x8001089Cu, (u32 pool, u32 vertices, u32 commands));
GAMEFN(void, func_8000D514, 0x8000D514u, (u32 entry, u32 pool, s32 file));
GAMEFN(void, func_8000D688, 0x8000D688u, (u32 entry, s32 tex, s32 pal));
GAMEFN(void, func_8000DD30, 0x8000DD30u, (u32 holder));

#define BONES(slot) (SIXA_80091CC0 + (u32)(slot) * 0x1810u)
#define PARTS(slot) (SIXA_800A4050 + (u32)(slot) * 0x5B0u)
#define DESC(slot)  (SIXA_800A8980 + (u32)(slot) * 0x270u)
#define POSE(slot)  (SIXA_80076588 + (u32)(slot))            // s8: the hands' pose (the animation's)
#define SHOWN(slot) (SIXA_80076590 + (u32)(slot) * 4u)       // s8[4]: each piece's pose drawn (0xFF: none yet)
#define DRAW(slot)  (SIXA_800765A0 + (u32)(slot) * 0x90u)    // [4] x 0x24: each piece's vertex buffers, lists
#define PICS(slot)  (SIXA_800767E0 + (u32)(slot) * 0x50u)    // [4] x 0x14: each piece's picture (kept)
#define JOINTS(slot) (SIXA_80076BC0 + (u32)(slot) * 0x40u)   // [4] x 0x10: each piece's own mesh (skel.c)
#define KIND(slot)  (SIXA_80070D0A + (u32)(slot) * 2u)       // s16: the wrestler's hand kind
#define BONE(k) (BONES(slot) + (u32)(k) * 0xDCu)
#define PART(k) (PARTS(slot) + (u32)(k) * 0x34u)

// ---- WrestleMania 2000's: loaded the first time one of its models is ---------------------------------
// On PC, func_80016D2C (hands_frame) runs natively in exe/WWFNoMercyRecomp/src/main/native/native_hands.cpp.
// The static RDRAM buffers below and wmport_files.h's extras-patched tables stay here and are shared once
// via hands_share() so hdrfill.bin patches the exact same .nrm symbols with zero ROM data in C++ source.
#define AL __attribute__((aligned(8)))
static u32 wmh_pool[4] AL;                                  // (func_8001089C's: vertices, commands)
static u8 wmh_odd[2][11][16] AL, wmh_even[2][3][4][16] AL;  // the pose meshes (func_8000D514's entries)
static u8 wmh_pics[NM_SLOTS_CAP][4][0x14] AL;               // each slot's hand pictures (64 x 32)
static u8 wmh_special[4][0x14] AL;                          // pose 0x13's pictures

extern void plat_hands_share(u32 ptrs);
static u32 hands_share_ptrs[13] AL;
static int hands_shared;
void hands_share(void) {
    if (hands_shared) return;
    hands_shared = 1;
    hands_share_ptrs[0]  = (u32)wmh_odd_files;
    hands_share_ptrs[1]  = (u32)wmh_even_files;
    hands_share_ptrs[2]  = (u32)wmh_pic_files;
    hands_share_ptrs[3]  = (u32)wmh_special_files;
    hands_share_ptrs[4]  = (u32)wmh_decal_files;
    hands_share_ptrs[5]  = (u32)wmh_pose;
    hands_share_ptrs[6]  = (u32)wmh_pool;
    hands_share_ptrs[7]  = (u32)wmh_odd;
    hands_share_ptrs[8]  = (u32)wmh_even;
    hands_share_ptrs[9]  = (u32)wmh_pics;
    hands_share_ptrs[10] = (u32)wmh_special;
    hands_share_ptrs[11] = (u32)&arcade_extras_in;
    hands_share_ptrs[12] = plat_config("qa_hands", 0);
    plat_hands_share((u32)hands_share_ptrs);
}

#ifdef ARCADE_TEST
static u32 wmh_ready;
static u8 wmh_pics_ready[NM_SLOTS_CAP];                     // ... loaded for that slot (wm_pics_load)
static u8 wmh_pics_tint[NM_SLOTS_CAP];                      // *0x80047EB2 tint mode baked into wmh_pics[slot]'s DL
static u8 wmh_special_ready, wmh_special_tint;              // ... loaded, and tint mode baked into wmh_special's DL
// WM2000's tables. Which pose mesh each hand piece takes in each of the 20 poses is WrestleMania 2000's own table
// (its RAM 0x80041CD0..0x80041D20, ROM 0x428D0): wmport_files.h's wmh_pose[piece][pose], made from the player's
// WrestleMania 2000 ROM (the importer: ri_wmport; the developer's gen/wmport.py) -- not written here (handsrom 2026-11-25,
// project rule: our source holds none of a game's data). Without that ROM it is zero and never read (wm_hands_there).
static const s8 wm_side[4] = { 1, 1, 0, 0 }, wm_bone[4] = { 0x11, 0x12, 9, 10 }, wm_last[4] = { 3, 10, 3, 10 };

// One slot's four hand pictures, loaded the first time that slot needs them. (2026-11-15, gameplayfix: they used to be
// loaded only for the slots the first match with such a model had -- six at least -- so a later Royal Rumble with more in
// the ring at once put one in slot 6 or past it, whose pictures were never loaded: wm_keep copied its hand palette to
// address 0 and the game crashed -- crash reports 2026-11-15 00:20 and 12:00 (20 and 10 in the ring; slots 8 and 6 held
// Revenge imports with WrestleMania 2000's hands, SKEL_WM_REV without SKEL_WM_NMHANDS).)
// Current combiner tint mode (*0x80047EB2): 1 in Front-End / menus (2-cycle ENV/PRIM tint), 0 in matches (1-cycle opaque).
// Rebuilding wmh_pics / wmh_special whenever this flips prevents Front-End 2-cycle DLs from surviving into matches and
// strobing at 30 Hz against the stale second copy of the double-buffered color-tint table (0x80062B68 / 0x80062B88).
static u8 cur_tint_mode(void) { return (u8)(RD16(0x80047EB2u) != 0); }

static void wm_pics_load(u32 slot) {
    if (slot >= NM_SLOTS_CAP) return;
    u8 tint = cur_tint_mode();
    if (wmh_pics_ready[slot]) {
        if (wmh_pics_tint[slot] == tint) return;
        for (u32 i = 0; i < 4; i++) func_8000DD30((u32)wmh_pics[slot][i]);
        wmh_pics_ready[slot] = 0;
    }
    wmh_pics_ready[slot] = 1;
    wmh_pics_tint[slot] = tint;
    for (u32 i = 0; i < 4; i++) func_8000D688((u32)wmh_pics[slot][i], wmh_pic_files[i][0], wmh_pic_files[i][1]);
}

static void wm_special_sync(void) {
    u8 tint = cur_tint_mode();
    if (wmh_special_ready) {
        if (wmh_special_tint == tint) return;
        for (u32 i = 0; i < 4; i++) func_8000DD30((u32)wmh_special[i]);
        wmh_special_ready = 0;
    }
    wmh_special_ready = 1;
    wmh_special_tint = tint;
    for (u32 i = 0; i < 4; i++) func_8000D688((u32)wmh_special[i], wmh_special_files[i][0], wmh_special_files[i][1]);
}

void hands_wm_load(void) {
    if (wmh_ready) { wm_special_sync(); return; }
    wmh_ready = 1;
    for (u32 i = 0; i < 4; i++) wmh_pool[i] = 0;              // (func_8001089C frees what one had)
    func_8001089C((u32)wmh_pool, 0x778, 0x3A0);
    for (u32 s = 0; s < 2; s++)
        for (u32 p = 0; p < 11; p++) func_8000D514((u32)wmh_odd[s][p], (u32)wmh_pool, wmh_odd_files[s][p]);
    for (u32 s = 0; s < 2; s++)
        for (u32 t = 0; t < 3; t++)
            for (u32 p = 0; p < 4; p++) func_8000D514((u32)wmh_even[s][t][p], (u32)wmh_pool, wmh_even_files[s][t][p]);
    // (the slots of the match now, in the order they always were; a slot past them gets its own when it needs them)
    for (u32 slot = 0; slot < (u32)nm_slot_span(); slot++) wm_pics_load(slot);
    wm_special_sync();
}

// func_80017190(slot) for a WM2000 model (its 8001770C): its hand pictures kept, the pose drawn none yet.
// (The model is loaded on the loader's thread; the hands' files are loaded and its pictures kept on the
// match's, the next frame: hands_frame.)
static u8 wmh_keep[NM_SLOTS_CAP], wmh_kept[NM_SLOTS_CAP];
static u32 qh_src[NM_SLOTS_CAP][4];          // (QA, handblink: the pose mesh hands_wm last drew each piece with)
void hands_wm_keep(s32 slot) { if (slot >= 0 && slot < NM_SLOTS_CAP) { wmh_keep[slot] = 1; wmh_kept[slot] = 0; } }
void hands_wm_reset(s32 slot) {
    if (slot < 0 || slot >= NM_SLOTS_CAP) return;
    wmh_keep[slot] = 0;
    wmh_kept[slot] = 0;
    for (u32 i = 0; i < 4; i++) qh_src[slot][i] = 0;
}
static int wm_keep(s32 slot) {
    if (!RD32(0x800484ECu)) return 0;
    wm_pics_load((u32)slot);
    // (a picture with nowhere to keep it -- the loader out of room -- leaves the hands as they are, never a copy to 0)
    for (u32 i = 0; i < 4; i++) {
        u32 pic = (u32)wmh_pics[slot][i];
        if (!GAME_PTR(RD32(pic + 0xC)) || !GAME_PTR(RD32(pic + 0x10))) return 0;
    }
    for (u32 i = 0; i < 4; i++) {
        s32 k = RDS8(0x800484E0u + i);
        u32 pic = (u32)wmh_pics[slot][i];
        func_80036710(RD32(PART(k) + 0x20), RD32(pic + 0xC), RD32(pic + 4));
        func_80036710(RD32(PART(k) + 0x24), RD32(pic + 0x10), 0x200);
        RD8(POSE(slot)) = 0;
        RD8(SHOWN(slot) + i) = 0xFF;
    }
    return 1;
}

static u8 qh_did[NM_SLOTS_CAP];              // (QA: hands_wm posed the slot this frame)
static u32 qh_unposed[NM_SLOTS_CAP], qh_stale[NM_SLOTS_CAP];   // (QA: frames a kept WM2000-hands slot was not posed; frames an
                                             //  NM-hands slot showed another pose mesh than its pose names)
static void hands_wm(s32 slot) {
    u32 desc = DESC(slot);
    if (RD32(desc + SKEL_WM_FLAGS) & 4) return;
    s32 pose = RDS8(POSE(slot));
    if (pose == 0x13) wm_special_sync();
    s32 kind = RDS8(desc + SKEL_WM_HANDS);
    for (u32 i = 0; i < 4; i++) {
        u32 shown = SHOWN(slot) + i;
        if (RDS8(shown) == wm_last[i]) continue;
        s32 v = (pose >= 0 && pose < 20) ? wmh_pose[i][pose] : 0;
        if (v == RDS8(shown)) continue;
        RD8(shown) = (u8)v;
        u32 src = (i & 1) ? (u32)wmh_odd[wm_side[i]][v] : (u32)wmh_even[wm_side[i]][kind][v];
        // pose 0x13 is Mr. Socko on the left hand (pieces 0, 1: bones 0x11, 0x12); keep the right hand's own picture
        u32 dst = (pose == 0x13 && i < 2) ? (u32)wmh_special[i] : (u32)wmh_pics[slot][i];
        func_8000DEC4(DRAW(slot) + i * 0x24u, BONE(wm_bone[i]), src, dst);
        qh_src[slot][i] = src;                                   // (QA: qa_hands_check, below)
        qh_did[slot] = 1;
    }
    if (pose == 0x13) func_8000CAF8(PART(16), wmh_decal_files[0], wmh_decal_files[1], 0xE0, 0x20, 0, 0);
}

// Whether WrestleMania 2000's hands are in this copy of the mod (2026-11-19, nmplus). Their meshes and pictures are its files
// in the wmport pack, named by wmport_files.h's tables -- an extras hole, filled only when the first start built the extras
// from the player's WrestleMania 2000 ROM. Without them, a model with those hands (a WrestleMania 2000 or Revenge import's
// folder model: no SKEL_WM_NMHANDS) keeps the hands it was modelled with, unposed: the tables would name file 0, and the
// game's answer to a file that isn't there is to stop for good (files.c files_info) -- the Superstar Select froze the moment
// AKI Man (a Revenge import) was under the cursor, with Revenge + WM2000 + Redux and no No Mercy Plus (no extras at all).
// (The tables are read through a volatile: the compiler knows the build's values and would fold the test away.)
static int wm_hands_there(void) {
    return arcade_extras_has(EXTRAS_WM2000) && *(volatile const u16*)&wmh_odd_files[0][0] != 0 &&
           *(volatile const u16*)&wmh_pic_files[0][0] != 0;
}
// A Revenge model made without WrestleMania 2000 (2026-11-19, c2hands; decision: Revenge uses its own hands when WM2000 is
// missing): its hands' pictures are Revenge's own -- the palms as Revenge draws them, not turned round for WM2000's meshes,
// the fingers Revenge's own picture, not WM2000's in his colours (the importer: ri_revimport rev_build_model, ri_wmport
// rev_port_desc) -- so it is drawn with its own hand meshes as modelled, never WM2000's pose meshes, even when a WrestleMania
// 2000 ROM is added later (an imported folder is made once).
static int own_hands(u32 desc) {
    return (RD32(desc + SKEL_WM_FLAGS) & (SKEL_WM_REV | SKEL_WM_OWNHANDS)) == (SKEL_WM_REV | SKEL_WM_OWNHANDS);
}

// ---- QA (handblink 2026-11-28; a play-test report: Revenge hands still blinked sometimes, with Nash in a Survivor Series match): each
// hand piece of every slot checked after the hands are posed, each frame -- off unless qa_hands. A piece is BAD on a frame when
// its bone has no draw object, or that object names no points, no vertices or no display list; and for a piece hands_wm
// posed with a pose mesh, when its object is not over the piece's current buffer and list (the triple buffer's +2), the list
// is not "picture, then the pose mesh's commands", or the buffer no longer holds the pose mesh's points. The first 40 bad
// pieces are said in the log; every 1800 frames a line a slot: its man, origin, kept, each piece's bad frames, the frames it
// was posed, the pose changes.
static int qa_hands = -1;
static u32 qh_frame, qh_said, qh_bad[NM_SLOTS_CAP][4], qh_posed[NM_SLOTS_CAP], qh_changes[NM_SLOTS_CAP];
static s8 qh_last_pose[NM_SLOTS_CAP];
void removal_s(const char* s); void removal_num(s32 v); void removal_say(void);   // (the game's log: roster.c)
static void qh_why(s32 slot, u32 i, const char* why, u32 a, u32 b) {
    if (qh_said >= 40) return;
    qh_said++;
    removal_s("hands QA: BAD frame "); removal_num((s32)qh_frame); removal_s(" slot "); removal_num(slot);
    removal_s(" man "); removal_num(RDS32(NM_SLOT_WRESTLER + 4u * (u32)slot)); removal_s(" piece "); removal_num((s32)i);
    removal_s(" "); removal_s(why); removal_s(" "); removal_num((s32)a); removal_s(" "); removal_num((s32)b);
    removal_s(" pose "); removal_num(RDS8(POSE(slot))); removal_s(" shown "); removal_num(RDS8(SHOWN(slot) + i));
    removal_say();
}
static void qa_hands_check(void) {
    if (qa_hands < 0) qa_hands = (int)plat_config("qa_hands", 0);
    if (!qa_hands) return;
    qh_frame++;
    int span = nm_slot_span(); if (span > NM_SLOTS_CAP) span = NM_SLOTS_CAP;
    for (s32 slot = 0; slot < span; slot++) {
        if (RDS32(NM_SLOT_WRESTLER + 4u * (u32)slot) <= 0) continue;
        u32 desc = DESC(slot);
        int wm = skel_origin(desc) == SKEL_WM && !(RD32(desc + SKEL_WM_FLAGS) & SKEL_WM_NMHANDS);
        s8 pose = RDS8(POSE(slot));
        if (pose != qh_last_pose[slot]) { qh_changes[slot]++; qh_last_pose[slot] = pose; }
        if (!wm || wmh_kept[slot]) qh_posed[slot]++;
        if (wm && wmh_kept[slot] && !qh_did[slot]) qh_unposed[slot]++;
        qh_did[slot] = 0;
        if (!wm && !(RD8(desc + 0x254) & 8)) {
            for (u32 i = 0; i < 4; i++) { s32 v = RDS8(RD32(0x800484CCu + i * 4) + (u32)pose); if (v != RDS8(SHOWN(slot) + i)) { qh_stale[slot]++; break; } }
        }
        for (u32 i = 0; i < 4; i++) {
            s32 k = wm ? wm_bone[i] : RDS8(0x800484E0u + i);
            u32 node = BONE(k), it = RD32(node + 0x14u);
            const char* why = 0; u32 a = 0, b = 0;
            if (!GAME_PTR(it)) { why = "no-draw-object"; a = it; }
            else if (RD32(it) & 0x80u) { why = "hidden"; a = RD32(it); }          // (the draw object's +0 bit 0x80: drawn hidden)
            else if (RDS16(it + 0x2Cu) <= 0) { why = "no-points"; a = (u32)RDS16(it + 0x2Cu); }
            else if (!GAME_PTR(RD32(it + 0x30u))) { why = "no-vertices"; a = RD32(it + 0x30u); }
            else if (!GAME_PTR(RD32(it + 0x34u))) { why = "no-list"; a = RD32(it + 0x34u); }
            else if (wm && wmh_kept[slot] && qh_src[slot][i]) {
                u32 d = DRAW(slot) + i * 0x24u, n = (u32)RDS16(d + 2u);
                u32 buf = n < 3 ? RD32(d + 8u + 4u * n) : 0, lst = n < 3 ? RD32(d + 0x18u + 4u * n) : 0, src = qh_src[slot][i];
                u32 pts = RD32(src + 4u), cnt = RD8(src + 2u);
                if (RD32(it + 0x30u) != buf || RD32(it + 0x34u) != lst) { why = "not-current-buffer"; a = RD32(it + 0x30u); b = buf; }
                else if (RD32(lst) != 0xDE000000u || RD32(lst + 8u) != 0xDE000000u || RD32(lst + 12u) != RD32(src + 8u) - 0x80000000u) {
                    why = "list-changed"; a = RD32(lst + 12u); b = RD32(src + 8u); }
                else if (cnt && GAME_PTR(pts) && (RD32(buf) != RD32(pts) || RD32(buf + (cnt - 1u) * 16u) != RD32(pts + (cnt - 1u) * 16u))) {
                    why = "points-changed"; a = RD32(buf); b = RD32(pts); }
            }
            if (why) { qh_bad[slot][i]++; qh_why(slot, i, why, a, b); }
        }
    }
    if (qh_frame % 1800u == 0) {
        for (s32 slot = 0; slot < span; slot++) {
            if (RDS32(NM_SLOT_WRESTLER + 4u * (u32)slot) <= 0) continue;
            u32 desc = DESC(slot);
            removal_s("hands QA: frame "); removal_num((s32)qh_frame); removal_s(" slot "); removal_num(slot);
            removal_s(" man "); removal_num(RDS32(NM_SLOT_WRESTLER + 4u * (u32)slot));
            removal_s(" wm "); removal_num(skel_origin(desc) == SKEL_WM); removal_s(" flags "); removal_num((s32)(RD32(desc + SKEL_WM_FLAGS) >> 24));
            removal_s(" kept "); removal_num(wmh_kept[slot]); removal_s(" bad ");
            for (u32 i = 0; i < 4; i++) { removal_num((s32)qh_bad[slot][i]); removal_s(i < 3 ? "/" : ""); }
            removal_s(" posed "); removal_num((s32)qh_posed[slot]); removal_s(" pose-changes "); removal_num((s32)qh_changes[slot]);
            removal_s(" unposed "); removal_num((s32)qh_unposed[slot]); removal_s(" stale "); removal_num((s32)qh_stale[slot]);
            removal_say();
        }
    }
}

// func_80016D2C()
void hands_frame(void) {
    if (!RD32(0x800484ECu)) return;
    for (s32 slot = 0; slot < NM_SLOTS_CAP; slot++) {
        if (!wmh_keep[slot]) continue;
        wmh_keep[slot] = 0;
        if (skel_origin(DESC(slot)) != SKEL_WM || (RD32(DESC(slot) + SKEL_WM_FLAGS) & SKEL_WM_NMHANDS)) continue;
        if (own_hands(DESC(slot)) || !wm_hands_there()) { wmh_kept[slot] = 0; continue; }   // (his own hands, as modelled: above)
        hands_wm_load();
        wmh_kept[slot] = (u8)wm_keep(slot);
    }
    // (handblink 2026-11-28, a play-test report: Revenge hands still blinked sometimes, with Nash in a Survivor Series
    //  match: the hands are posed for every slot of the match. This loop went to 4, the stock game's count -- the keep loop
    //  above goes to every slot -- so a man in slot 4 or past it (a Survivor Series' men past two a side, a Lumberjack's
    //  lumberjacks, a Rumble's ring past four, a six-man's 5th and 6th) was never posed: a WrestleMania 2000-handed Revenge
    //  port there kept his own hand meshes under the WrestleMania 2000 pictures wm_keep had put on them, a No Mercy man his
    //  model's own hand whatever his animation's pose. The arrays it uses (the pose, the shown poses, the draw buffers, the
    //  kept pictures, the own meshes) are the six-man engine's, 32 slots each.)
    int span = nm_slot_span(); if (span > NM_SLOTS_CAP) span = NM_SLOTS_CAP;
    if (qa_hands < 0) qa_hands = (int)plat_config("qa_hands", 0);
    if (qa_hands == 2) span = 4;                                    // (QA: the old four, for the before)
    for (s32 slot = 0; slot < span; slot++) {
        if (slot >= 4 && RDS16(SIXA_80159990 + 0x358u * (u32)slot + 0xA0u) == -1) continue;   // (past the four: a man there -- his
                                                                    //  match record's Superstar; the four as ever)
        u32 desc = DESC(slot);
        int nmh = 0;   // a WM2000 / Revenge model with No Mercy's hands: drawn as No Mercy's (their normal kind)
        if (skel_origin(desc) == SKEL_WM) {
            if (!(RD32(desc + SKEL_WM_FLAGS) & SKEL_WM_NMHANDS)) {
                if (wmh_kept[slot]) {
                    if (wmh_pics_ready[slot] && wmh_pics_tint[slot] != cur_tint_mode())
                        wmh_kept[slot] = (u8)wm_keep(slot);
                    if (wmh_kept[slot]) hands_wm(slot);
                }
                continue;
            }
            nmh = 1;
        }
        if (RD8(desc + 0x254) & 8) continue;
        s32 pose = RDS8(POSE(slot));
        for (u32 i = 0; i < 4; i++) {
            u32 shown = SHOWN(slot) + i;
            s32 v = RDS8(RD32(0x800484CCu + i * 4) + (u32)pose);
            if (v == RDS8(shown)) continue;
            RD8(shown) = (u8)v;
            s32 k = RDS8(0x800484E0u + i);
            if (!v) {
                func_8000E014(BONE(k), PART(k), JOINTS(slot) + i * 0x10u);
                continue;
            }
            s32 side = RDS8(0x800484DCu + i);
            u32 src;
            if (i & 1) src = 0x80076A50u + (u32)(side * 0xB0) + (u32)(v * 0x10);
            else src = 0x800768D0u + (u32)(side * 0xA0) + (u32)(v * 0x50) + (u32)((nmh ? 0 : RDS8(0x80048470u + RDS16(KIND(slot)))) * 0x10);
            func_8000DEC4(DRAW(slot) + i * 0x24u, BONE(k), src, PICS(slot) + i * 0x14u);
        }
        if (pose != 0x13 || nmh) continue;
        s32 kind = RDS16(SIXA_80076264 + (u32)slot * 2u);
        if (kind != 6 && kind != 8) continue;
        func_8000CAF8(PART(16), 7, 6, 0xC0, 0x20, 0, 0);
        func_8000CAF8(PART(17), 9, 8, 0xC0, 0x20, 0, 0);
        func_8000CAF8(PART(18), 9, 8, 0xC0, 0x20, 0, 0);
        RD8(desc + 0x254) |= 8;
    }
    qa_hands_check();
}
#endif
