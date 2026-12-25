"""The game's functions the arcade changes a few instructions of (gen/asmpatch.py builds them)."""
import os as _os, sys as _sys; _sys.path.append(next(d for d in (_os.path.abspath(_os.path.join(_os.path.dirname(_os.path.abspath(__file__)), *[".."] * i)) for i in range(8)) if _os.path.exists(_os.path.join(d, "nmpaths.py"))))
from nmpaths import nmp
import re

# "ordinal < 0x41: a Superstar (not a Create-a-Wrestler slot)" -> also the new Superstars (102 and up):
# a Create-a-Wrestler slot or edit buffer is 0x41..0x65
def superstar(dst, src):
    return ["addiu $at, $%s, -0x41" % src, "sltiu $at, $at, 0x25", "xori $%s, $at, 1" % dst]

# (func_801144EC moved native: native_roster.cpp; func_8011DCC4 moved native: native_photos.cpp)
PATCHES = []

# Photos 100-127 (files.c): the game's code that names a photo's files, from the photo p (its Superstar
# Select "TEX" 0x45B3 + p) or 2p (its picture 0x4AAE + 2p, palette 0x4AAD + 2p), names the new files for
# them. "addiu rd, rs, base" -> the game's file, moved to the new ones when the photo is 100 or more.
PHOTO_EXT0 = 100
TEX_NEW, TLUT_NEW, CI4_NEW = 0x4C03, 0x4C1F, 0x4C20
# Photos 128-255 (2026-11-01, ports4: the tenth Revenge port's photo is 129): a second block of the arcade's files
# (files.c FILE_PHOTO2_*): TEX 0x7C00 + (p - 128), palette / picture 0x7C80 / 0x7C81 + 2 (p - 128). The photo is read
# unsigned (func_8000AB9C's lbu and its callers' srl, below), so p (or 2p) here is 0..255 (0..510).
PHOTO_EXT2 = 128
TEX_NEW2, TLUT_NEW2, CI4_NEW2 = 0x7C00, 0x7C80, 0x7C81
def photo_file(rd, rs, base, two_p, label):
    new = {0x45B3: TEX_NEW, 0x4AAD: TLUT_NEW, 0x4AAE: CI4_NEW}[base]
    new2 = {0x45B3: TEX_NEW2, 0x4AAD: TLUT_NEW2, 0x4AAE: CI4_NEW2}[base]
    k = 2 if two_p else 1
    lim, lim2 = k * PHOTO_EXT0, k * PHOTO_EXT2
    off, off2 = (new - k * PHOTO_EXT0) - base, (new2 - k * PHOTO_EXT2) - base
    # (rd = rs + base in the first branch's delay slot; past 100: + off in the second's; past 128 + (off2 - off) more)
    return ["sltiu $at, $%s, %d" % (rs, lim), "bnez $at, %s" % label, "addiu $%s, $%s, 0x%X" % (rd, rs, base),
            "sltiu $at, $%s, 0x%X" % (rd, base + lim2), "bnez $at, %s" % label, "addiu $%s, $%s, %d" % (rd, rd, off),
            "addiu $%s, $%s, %d" % (rd, rd, off2 - off), "%s:" % label]
def ph(addr, rd, rs, base, two_p=False):
    return {addr: photo_file(rd, rs, base, two_p, "L_%08X_new" % addr)}
def merge(*ds):
    out = {}
    for d in ds: out.update(d)
    return out
# (func_8011DCC4 moved native: exe/WWFNoMercyRecomp/src/main/native/native_photos.cpp)
# (func_80114FBC moved native: exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp)

# The game's files end at 0x4C02; the arcade's go on from 0x4C03 (files.c) up to FILES_END. The
# game's checks of a file ID against its count take the arcade's too.
FILES_END = 0x7FFF
# (func_800EC698 moved native: exe/WWFNoMercyRecomp/src/main/native/native_gameplay.cpp)
# (func_80001580 moved native: exe/WWFNoMercyRecomp/src/main/native/native_aki_mods.cpp)
# (func_800199CC, func_80019B38, func_80019C54, func_80019D88 and pal_group_guard moved native:
#  exe/WWFNoMercyRecomp/src/main/native/native_skel.cpp)
# (func_800DF2C8 and func_80110820 moved native: exe/WWFNoMercyRecomp/src/main/native/native_files.cpp)

# (auditfix 2026-12-03: func_800E28C0 / func_800E30D8 workaround patches removed; func_800EE594 slots_in_play_mask is now a
#  native override in exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp, so both converted and translated callers reach it.)

# ovl_d (the edit screens) keeps a photo of 100 or more out (as photo 0): photos go to 127 now.
def find(name): return next(p for p in PATCHES if p["func"] == name)
# (func_80114FBC moved native: exe/WWFNoMercyRecomp/src/main/native/native_teams.cpp)

# (func_801118E0, func_8000AB9C, func_80119CB8, func_80119A60, func_80114CBC, func_8011A250, func_80122660,
#  func_80122C40 moved native to native_roster.cpp; func_80110B30, func_8012BBB0, func_80123588, func_80109954
#  moved native to native_photos.cpp; func_80114FBC moved native to native_teams.cpp)
# (func_8011DCC4 moved native: exe/WWFNoMercyRecomp/src/main/native/native_photos.cpp)

# (func_80018A3C and func_8001858C moved native: exe/WWFNoMercyRecomp/src/main/native/native_parts.cpp)

# (func_80004EE8 moved native: exe/WWFNoMercyRecomp/src/main/native/native_gameplay.cpp;
#  func_8010A9E8 moved native: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp)

# (func_80017C64 moved native: exe/WWFNoMercyRecomp/src/main/native/native_media.cpp)

# The Superstar Select's pages, as many as roster.c has (roster_pages_tab, roster_pages_n of them: the game's
# twelve and WCW's, or select_pages.json's, up to 32 -- request, 2026-10-30). The game's table (0x800A9990,
# 12 x 0x38: 9 x {ID, ordinal}, the count at +0x24, the name at +0x26) has the game's data right after it, so the
# table is moved: every reach into it from the select screens (ovl_c) and the page editor (ovl_d) is pointed at
# roster_pages_tab, and the select screens' twelves read roster_pages_n (L / R, the next shown, the page list, Random,
# the Superstars' list). (The page editor's own loops and its save copy stay at the game's twelve: its pages.)
# The page list (func_801378B8) keeps a page in five bits (+0x60 & 0x1F) and lists them at 0x8015B8A0 (two
# bytes each; 128 there, used four players x 16 elsewhere): 32 pages at most.
PG = "roster_pages_tab"
PGN = "roster_pages_n"
def pg_n(r):
    """$r = roster_pages_n"""
    return ["lui $%s, %%hi(%s)" % (r, PGN), "lw $%s, %%lo(%s)($%s)" % (r, PGN, r)]
def pg_lt(dst, src):
    """slti $dst, $src, 12 -> $dst = $src < roster_pages_n ($at)"""
    return pg_n("at") + ["slt $%s, $%s, $at" % (dst, src)]
def pg_base(r, field=0):
    """addiu $r, $r, -0x6670 (+field) after lui $r, 0x800B: the table (its field) itself"""
    return ["lui $%s, %%hi(%s+%d)" % (r, PG, field), "addiu $%s, $%s, %%lo(%s+%d)" % (r, r, PG, field)]
def pg_count(dst, base):
    """lhu $dst, -0x664C($base), $base = 0x800B0000 + page * 0x38: that page's count"""
    s = dst if base == "at" else "at"          # (0x800B0000 in: the load's own register when $at is the base)
    return ["lui $%s, 0x800B" % s, "subu $at, $%s, $%s" % (base, s),          # (the page's place in the table)
            "lui $%s, %%hi(%s+0x24)" % (dst, PG), "addu $%s, $%s, $at" % (dst, dst),
            "lhu $%s, %%lo(%s+0x24)($%s)" % (dst, PG, dst)]
# (12 pure roster_pages_tab relocation functions -- func_8010A458, func_8010C650, func_8011929C, func_80119658,
#  func_8011F4AC, func_80120D98_ovl_c, func_801213A0, func_801221C4, func_8012D2EC, func_80136244, func_801371EC,
#  func_80137318 -- now run their proved originals natively via lift_bases.roster_pages_tab; func_8010958C,
#  func_80110FD0_ovl_c, func_801378B8, func_80120A74, func_8013C5B0, func_8013486C, func_8010BF54, func_8010B66C,
#  func_801214C8 moved native to native_roster.cpp.)
# (func_80111158 moved native: exe/WWFNoMercyRecomp/src/main/native/native_menu_loop.cpp)
# (func_8010A9E8 Random moved native: exe/WWFNoMercyRecomp/src/main/native/native_roster.cpp)

# Costume variants (src/variants.c): Type arrows (func_80111158) and Random (func_8010A9E8) are both native.

# ---- Each arena its own (src/arena.c; mod/NOTES.md "Arenas restructured", 2026-11-01) ------------------------------------
# The arena builders read their lists, per-venue entries, close scene and rope colours through `lui rX, 0x8005` + an
# offset (the game's arena data, 0x80050040..0x80052890). Each such lui becomes the arena's own base: arena_lists (the
# ring, crowd, truss, aprons, ropes) or arena_close (the entrances' close scene) -- 0x80050000 for the game's arenas (their
# own data, read in place), the arcade arena's own block for one of ours -- the offsets after it as they were. (Found
# with xref.py / luis.py over the six-man engine's code: every one of these luis addresses only arena data; the table /
# steps lists, 0x80050098 / 0x80050338.. -- the shared props -- and 0x80052850 are left the game's.)
# (wwe13crowd step 10, 2026-12-01: the rest of this file's arena edits are gone -- the functions run natively in the exe:
#  the crowd freed, the ropes' points, the close scene's build / frame / build again / pieces back / freeing / showing, the stage
#  set freed, the announce table's again / back / break, the nameplate font, the entrance effect sets and the VS
#  screen: exe src/main/native/native_arena_copies.cpp, tools/lift/native_overrides.json. They read arena.c's variables as
#  these edits did. What stays here: the arena's build entries, func_8001B220 / 8001B3E4, which arena.c still hooks to take the
#  arena chosen (notes PLAN_step11 11e), and ovl_b's close-shot byte with the media's video step in the same function.
#  (wwe13crowd step 10 S5: the announce table's set-up and per-frame work, func_8001DB4C / 8001DF38 -- the "no table" test or-ed
#  with arena_no_table, their lists the arena's own table block, arena_table -- are native too, with JR and King, whose returns
#  the mod's announce.c hooked: exe src/main/native/native_announce.cpp.))
# (func_8001B220 and func_8001B3E4 moved native: exe/WWFNoMercyRecomp/src/main/native/native_arena_copies.cpp)

# (The announce table and the steps -- the game leaves them out when the match's rules have 0x100000 or it's the cage; an arena
#  without them, arena_no_table, the same way; their lists the arena's own table block, arena_table: every function of theirs
#  is native since wwe13crowd step 10 -- 8001E488, 8001B0B8, 8001B08C in exe native_arena_copies.cpp, and the set-up and
#  per-frame work, 8001DB4C / 8001DF38, with JR and King in exe native_announce.cpp, S5.)

# The collision (the match overlay ovl_e): an arena's own walls -- native since 2026-11-29 (wwe13 step 3): the ring's row (0)
# of the zone table 0x8014D290 (func_8012CB8C, 8012D58C), the CPU's look ahead's row 0 of 0x8014DA2C (8012D82C), the floor
# zones' row 0 of 0x8014DA6C (8012DDD8), func_80140FD4's eight zone lists and step 4b's zone lists below. Those functions run
# their proved originals or our own native copies of them (tools/lift/native_overrides.json; lifted_origtier.inc), and the
# exe takes the arena's walls in play natively: src/main/native/native_arena_walls.cpp.

# ---- Step 4 (mod/NOTES.md "Arenas restructured"): what the game reads by the venue byte outside the arena data -- the
# nameplate font's, step 5's entrance effect sets and VS screen (native since wwe13crowd step 10, above), and ovl_b's close-shot
# byte and the video step's test in the entrance's step picker, func_80109F88 (native since wwe13crowd step 11: exe
# src/main/native/native_entrance.cpp, its own copy of the function, reading arena.c's arena_close_tab and the FULL SCREEN
# TITANTRONS option itself).

# ---- Step 4b: each arena's own walls (gen/arenas_walls.py, arena.c) -- the zone lists the code names by address: the
# table's top (0x80147E20: 8012CB8C / 8012D58C / 8012D82C), the table's planes (0x80147E28 / 0x80147E30: 8011B5B0,
# 8011E748, 8011EBC0, 8011FDE8), the aisle's (0x80147408: 800EB0DC), the far plane's (0x80147B7C: 800EB334, 8011FDE8),
# the table top's record (0x80147E38: 80139D80); the table broken (8012DCC0 case 2: the arena's own relink).
# (Native since 2026-11-29, wwe13 step 3: these functions run their proved originals with those addresses read through
#  lift_bases -- tools/lift/native_overrides.json "bases" and "release_originals" -- set by the exe from arena.c's values:
#  src/main/native/native_arena_walls.cpp.)

# ---- The ring and its stage one area (data/ringstage/RINGSTAGE.md): native since wwe13crowd step 10 S3 (2026-12-01) -- the
# lift of a man's pose and the replay's (func_8012F9CC, 8013140C), the count-out (801166B8), the shadows and the camera
# (80014494, 800E1E60), the door (80110D7C), the CPU's back-to-the-ring (800F6154), a weapon's height
# (80142B28, 80141508) are our own copies in the exe, and the way back from backstage an override of rw_800EDCF4 (the six-man
# tail of func_800EDCF4): exe src/main/native/native_ringstage.cpp, tools/lift/native_overrides.json.
# Two of the functions it changes are hooked by the mod's own features (recomp/hooks_recomp.c), and a native override can't
# share a function with a hook, so their edits stay here until those features are native -- each only a call into the exe:
#   func_800F03F0 (the CPU's step; hooked: the Royal Rumble's CPU eliminations, Survivor Series' teams_cpu_pre / dodge, any32's
#     match_slots_cpu, apronaudit): his way worked out once his own and his man's places are taken, his controller walked
#     along it once his plan ran -- arena.c ringstage_ai / ringstage_ai_post -> recomp_arcade_ringstage_ai / _ai_post;
#   func_80115000 (arrival in an area; hooked: the Rumble's match set-up): the arrival spots the arena's -- arena.c
#     arena_arrive, the place recomp_arcade_ringstage_take hands back.
# (func_80115000 and func_800F03F0 moved native: exe/WWFNoMercyRecomp/src/main/native/native_ringstage.cpp)

# (func_80116CDC moved native: exe/WWFNoMercyRecomp/src/main/native/native_story.cpp)
