"""The census of No Mercy's crowd cues (wwe13crowd step 5, research R2, 2026-11-30): which of the game's animations fire each of
its 20 crowd cues, read from the player's own ROM. Nothing of the ROM is kept.

How the game fires them: every animation (files 0x2DD9 on) has a 36-byte record in file 0x2BF; bytes 20/22 (the defender's) and
24/26/28/30 (the attacker's) are (frame, sound) pairs (mod/gen/revanims.py). run_animation_frame_events (func_80013860) plays
a sound event at its frame through play_wrestler_sound (func_80017780) with 0x100 added; play_wrestler_sound sends 0x145-0x158
to play_crowd_cue (func_80017568) as cue 0x45-0x58, which plays crowd_cue_sounds[cue] (the s16 table 0x80048238; -1: none).
Besides the animations: the entrance scene plays cue 0x4F, and cue 0 (reset_entrance_sequence, set_up_after_match_screen) only
keeps the ambient loop going. The near fall is NOT a cue: run_pin_count and the partner's save play sound 0x49 straight
(play_wrestler_sound under 0x100: the sound table, never play_crowd_cue) beside their HUD message (show_hud_message_801448E4,
func_800E14C8) -- so the crowd takes the near fall from that message (native/native_crowd.cpp).

usage: nm_cues.py [<No Mercy ROM>]
"""
import collections
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DEV = os.path.normpath(os.path.join(HERE, '..', '..'))
RECS, REC0 = 0x2BF, 0x2DD9
PAIRS = ((20, 'defender'), (22, 'defender'), (24, 'attacker'), (26, 'attacker'), (28, 'attacker'), (30, 'attacker'))
CUE_SOUNDS = 0x80048238


def census(rom=None):
    sys.path.insert(0, os.path.join(DEV, 'tools', 'handlers'))
    sys.path.insert(0, DEV)
    from handlers.nomercy import game as G
    nm = G.NoMercy(rom or os.path.join(DEV, 'roms', 'WWF No Mercy (USA) (Rev 1).z64'))
    R = nm.files(RECS)
    table = struct.unpack('>96h', nm.main(CUE_SOUNDS, 0xC0))
    by = collections.defaultdict(collections.Counter)
    files = collections.defaultdict(list)
    with_cue = 0
    per_anim = collections.Counter()
    for k in range(len(R) // 36):
        r = R[36 * k:36 * k + 36]
        n = 0
        for at, side in PAIRS:
            s = r[at + 1]
            if 0x45 <= s <= 0x58 and r[at]:
                by[s][side] += 1
                files[s].append(REC0 + k)
                n += 1
        with_cue += n > 0
        per_anim[n] += 1
    return len(R) // 36, table, by, files, with_cue, per_anim


if __name__ == '__main__':
    n, table, by, files, with_cue, per_anim = census(sys.argv[1] if len(sys.argv) > 1 else None)
    print('%d animations, %d with a crowd cue (%s by cues an animation)' % (n, with_cue, ', '.join('%d: %d' % kv for kv in sorted(per_anim.items()))))
    print('cue   sound  animations  attacker  defender  first files')
    for cue in range(0x45, 0x59):
        c = by.get(cue, {})
        tot = sum(c.values())
        print('0x%02X  %5s  %10d  %8d  %8d  %s' % (cue, table[cue] if table[cue] >= 0 else 'none', tot, c.get('attacker', 0),
                                                 c.get('defender', 0), ' '.join('0x%04X' % f for f in files.get(cue, [])[:4])))
