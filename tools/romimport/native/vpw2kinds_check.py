#!/usr/bin/env python3
"""vpw2kinds_check.py (2026-12-03): every Virtual Pro Wrestling 2 library move in the 98 wrestlers' folders against the No Mercy
move it is played "@" -- offline, from the folders, movelib_vpw2.bin and the No Mercy ROM. Exact same rules as wtkinds_check.py
and vpw64kinds_check.py (slot kind, variant derivation, continuation, carry, roles).

    python vpw2kinds_check.py <roms folder> <folders: VPW2 collection or moves dir> <movelib_vpw2.bin>

Exit 1 when any slot fails."""
import glob, json, os, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
from roms import Roms
import wtmoves as WM
from wtkinds_check import library


def main():
    roms, folders, lib = sys.argv[1], sys.argv[2], sys.argv[3]
    R = Roms(roms)
    N = WM.NoMercy(R)
    L = library(lib)
    dist = lambda a, b: sum(abs(x - y) for x, y in zip(a, b))
    heads = {}
    for e, n, st in N.derived:
        for k in range(1, n + 1):
            heads[e + k] = (e, k, st)
    bad, n_ok, kinds = [], 0, {}
    ent_ok = 0
    for f in sorted(glob.glob(os.path.join(folders, "*", "moves.json"))):
        sid = os.path.basename(os.path.dirname(f))
        slots = json.load(open(f, encoding="utf-8"))["slots"]
        e224, e225, e226 = slots[224][0], slots[225][0], slots[226][0]
        if not isinstance(e224, int) or e224 not in N.stage_taunt_set:
            bad.append("%s slot 224 %r: stage taunt not in file 0x68 list 114 (excluding 0/12990)" % (sid, e224))
        elif not isinstance(e225, int) or e225 not in N.walk_set:
            bad.append("%s slot 225 %r: entrance walk not in file 0x68 list 122 (excluding 0)" % (sid, e225))
        elif not isinstance(e226, int) or e226 not in N.ring_taunt_set:
            bad.append("%s slot 226 %r: ring entrance taunt not in file 0x68 lists 115+73" % (sid, e226))
        else:
            ent_ok += 1
        played = lambda v: int(v.split("@")[1]) if isinstance(v, str) and "@" in v else v
        for s, x in enumerate(slots):
            v = x[0]
            if not isinstance(v, str) or not v.startswith("vpw2:"):
                continue
            idd, m = v.split("@")[0], int(v.split("@")[1])
            if idd not in L:
                bad.append("%s slot %d %s@%d: ID not in movelib_vpw2.bin" % (sid, s, idd, m))
                continue
            A, D, B, more, blen = L[idd]
            why = []
            if s in heads:
                e, k, st = heads[s]
                if played(slots[e][0]) + st * k != m:
                    why.append("variant: not what the game derives from its head (%s)" % slots[e][0])
            elif m not in N.pool.get(s, ()):
                why.append("slot kind: %d isn't one of the slot's moves" % m)
            goes = bool(N.flags(m) & WM.GOES_ON)
            nm_carry = WM.carry_kind(N.flags(m)) if goes else 0
            nk = N.move_keys(m + 1) if goes else None
            ka, kd = WM.keys(A), WM.keys(D)
            cname = {WM.NM_ROPE: "a carry to the ropes", WM.NM_CORNER: "a carry to a corner", 0: "no carry"}
            if B is not None:
                kb = (WM.keys(B[0]), WM.keys(B[1]))
                carry = blen == WM.CARRY_FILES
                if not goes:
                    why.append("continuation: his %s, but %d ends" % ("carry" if carry else "hold block", m))
                elif not nk or dist(kb[0][0], nk[0][0]) + dist(kb[1][0], nk[1][0]) >= WM.HOLD_FIT:
                    why.append("continuation: his %s's loop doesn't start where %d's continuation does" % (
                        "walk" if carry else "hold", m))
                if goes and carry and not nm_carry:
                    why.append("carry: his walk and drop on %d, which isn't a carry" % m)
                if goes and not carry and nm_carry:
                    why.append("continuation: his hold on %d, %s" % (m, cname[nm_carry]))
                kind = ("carry " + ("corner" if nm_carry == WM.NM_CORNER else "ropes")) if carry else "hold"
            elif goes:
                if nm_carry:
                    why.append("continuation: his move ends, %d is %s" % (m, cname[nm_carry]))
                if not nk or dist(ka[-1], nk[0][0]) + dist(kd[-1], nk[1][0]) >= WM.HOLD_FIT:
                    why.append("continuation: his move ends, %d goes on (flags %04X)" % (m, N.flags(m) & WM.GOES_ON))
                kind = "into %d's continuation" % m
            else:
                kind = "ends"
            kk = kind if kind.startswith("carry") else kind.split(" ")[0]
            kinds[kk] = kinds.get(kk, 0) + 1
            if more:
                nm_roles = 2
                while 0 <= m < len(N.NM1) and N.NM1[m] > 0 and N.N(N.NM1[m] + 0x3322 + nm_roles) is not None and nm_roles < 2 + more:
                    nm_roles += 1
                if nm_roles != 2 + more:
                    why.append("roles: %d animations, %d has %d" % (2 + more, m, nm_roles))
            if why:
                bad.append("%s slot %d %s@%d: %s" % (sid, s, idd, m, "; ".join(why)))
            else:
                n_ok += 1
    print("vpw2 kinds: %d library slots right (%s), %d/%d entrances valid, %d wrong" % (
        n_ok, ", ".join("%s %d" % kv for kv in sorted(kinds.items())), ent_ok, len(glob.glob(os.path.join(folders, "*", "moves.json"))), len(bad)))
    for l in bad[:60]:
        print("   ", l)
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
