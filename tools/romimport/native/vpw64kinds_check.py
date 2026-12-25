#!/usr/bin/env python3
"""vpw64kinds_check.py (2026-12-03): every Virtual Pro Wrestling 64 library move in the 99 wrestlers' folders against the No Mercy
move it is played "@" -- offline, from the folders, movelib_vpw64.bin and the No Mercy ROM. Exact same rules as wtkinds_check.py
(slot kind, continuation, roles, carry).

    python vpw64kinds_check.py <roms folder> <folders: VPW64 collection> <movelib_vpw64.bin>

Exit 1 when any slot fails."""
import collections, glob, json, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(HERE)), "handlers"))
from roms import Roms
import wtmoves as WM
from handlers.vpw64 import game as VG
from wtkinds_check import library


def main():
    roms, folders, lib = sys.argv[1], sys.argv[2], sys.argv[3]
    R = Roms(roms)
    N = WM.NoMercy(R)
    L = library(lib)
    VP = WM.WorldTour(R, WM.ML.data("vpw64"), game="vpw64")
    roster = {e["sid"]: e for e in VG.roster(R.rom("vpw64"))}
    nm_slots = {int(k): v for k, v in json.load(open(os.path.join(WM.WTD, "nm_slots.json")))["slots"].items()}
    wt_to_nm = collections.defaultdict(set)
    for k, v in nm_slots.items():
        if v[1] == 0: wt_to_nm[v[0]].add(k)
    def way_on(m):
        ri = struct.unpack_from(">h", N.N(0x1F1), 2 * m)[0] if 0 <= m and 2 * m + 2 <= len(N.N(0x1F1)) else -1
        return struct.unpack_from(">h", N.N(0x1EF), 36 * ri + 4)[0] if ri >= 0 else 0
    links = collections.Counter()
    dist = lambda a, b: sum(abs(x - y) for x, y in zip(a, b))
    heads = {}
    for e, n, st in N.derived:
        for k in range(1, n + 1): heads[e + k] = (e, k, st)
    bad, n_ok, kinds = [], 0, {}
    ent_ok = 0
    for f in sorted(glob.glob(os.path.join(folders, "*", "moves.json"))):
        sid = os.path.basename(os.path.dirname(f))
        slots = json.load(open(f))["slots"]
        e224, e225, e226 = slots[224][0], slots[225][0], slots[226][0]
        if not isinstance(e224, int) or e224 not in N.stage_taunt_set:
            bad.append("%s slot 224 %r: stage taunt not in file 0x68 list 114 (excluding 0/12990)" % (sid, e224))
        elif not isinstance(e225, int) or e225 not in N.walk_set:
            bad.append("%s slot 225 %r: entrance walk not in file 0x68 list 122 (excluding 0)" % (sid, e225))
        elif not isinstance(e226, int) or e226 not in N.ring_taunt_set:
            bad.append("%s slot 226 %r: ring entrance taunt not in file 0x68 lists 115+73" % (sid, e226))
        else:
            ent_ok += 1
        man = VP.man(roster[sid]) if sid in roster else None
        played = lambda v: int(v.split("@")[1]) if isinstance(v, str) and "@" in v else v
        for s, x in enumerate(slots):
            v = x[0]
            if not isinstance(v, str) or not v.startswith("vpw64:"): continue
            idd, m = v.split("@")[0], int(v.split("@")[1])
            A, D, B, more, blen = L[idd]
            why = []
            wt_carry, wt_link = None, 0
            if man and s in nm_slots:
                w, off = nm_slots[s][0], nm_slots[s][1]
                _, Lw, recs = man
                j = VP.t[w] + off
                if off == 0 and Lw[j] and Lw[j + 1] and (A[1:], D[1:]) == (VP.F(Lw[j] + VP.lb)[1:], VP.F(Lw[j + 1] + VP.lb)[1:]):
                    fl = struct.unpack_from(">I", recs, 24 * w + 16)[0] >> 8
                    wt_carry = (WM.NM_CORNER if fl & VP.carry_corner else WM.NM_ROPE) if fl & VP.carry_mask else 0
                    wt_link = struct.unpack_from(">I", recs, 24 * w + 12)[0] & 0xFF
            if s in heads:
                e, k, st = heads[s]
                if played(slots[e][0]) + st * k != m: why.append("variant: not what the game derives from its head (%s)" % slots[e][0])
            elif m not in N.pool.get(s, ()): why.append("slot kind: %d isn't one of the slot's moves" % m)
            goes = bool(N.flags(m) & WM.GOES_ON)
            nm_carry = WM.carry_kind(N.flags(m)) if goes else 0
            nk = N.move_keys(m + 1) if goes else None
            ka, kd = WM.keys(A), WM.keys(D)
            cname = {WM.NM_ROPE: "a carry to the ropes", WM.NM_CORNER: "a carry to a corner", 0: "no carry"}
            if wt_carry and (B is None or blen != WM.CARRY_FILES):
                why.append("carry: VPW64 carries him (%s), the library plays no walk and drop" % cname[wt_carry])
            if wt_carry is not None and B is not None and (wt_carry != 0) != (blen == WM.CARRY_FILES):
                why.append("carry: a block of %d where VPW64's record says %s" % (blen, cname[wt_carry]))
            if B is not None:
                kb = (WM.keys(B[0]), WM.keys(B[1]))
                carry = blen == WM.CARRY_FILES
                if not goes: why.append("continuation: his %s, but %d ends" % ("carry" if carry else "hold block", m))
                elif not nk or dist(kb[0][0], nk[0][0]) + dist(kb[1][0], nk[1][0]) >= WM.HOLD_FIT:
                    why.append("continuation: his %s's loop doesn't start where %d's continuation does" % ("walk" if carry else "hold", m))
                if goes and carry and wt_carry and nm_carry and nm_carry != wt_carry:
                    why.append("carry: his is %s, %d's is %s" % (cname.get(wt_carry, "?"), m, cname[nm_carry]))
                if goes and carry and not nm_carry: why.append("carry: his walk and drop on %d, which isn't a carry" % m)
                if goes and not carry and nm_carry: why.append("continuation: his hold on %d, %s" % (m, cname[nm_carry]))
                kind = ("carry " + ("corner" if nm_carry == WM.NM_CORNER else "ropes")) if carry else "hold"
            elif goes:
                if nm_carry: why.append("continuation: his move ends, %d is %s" % (m, cname[nm_carry]))
                if not nk or dist(ka[-1], nk[0][0]) + dist(kd[-1], nk[1][0]) >= WM.HOLD_FIT:
                    why.append("continuation: his move ends, %d goes on (flags %04X)" % (m, N.flags(m) & WM.GOES_ON))
                kind = "into %d's continuation" % m
            else: kind = "ends"
            kk = kind if kind.startswith("carry") else kind.split(" ")[0]
            kinds[kk] = kinds.get(kk, 0) + 1
            if wt_carry is not None and s not in heads:
                wo = way_on(m)
                if wt_link == 0 and wo != 0:
                    why.append("stage link: VPW64 ends, %d chains into entry %d" % (m, wo))
                links[("VPW64 goes on" if wt_link else "VPW64 ends") + ", " + (
                    ("No Mercy goes on" + (" (an entry the link's slot feeds)" if wo in wt_to_nm.get(wt_link, ()) else ""))
                    if wo else "No Mercy ends")] += 1
            if more:
                nm_roles = 2
                while 0 <= m < len(N.NM1) and N.NM1[m] > 0 and N.N(N.NM1[m] + 0x3322 + nm_roles) is not None and nm_roles < 2 + more: nm_roles += 1
                if nm_roles != 2 + more: why.append("roles: %d animations, %d has %d" % (2 + more, m, nm_roles))
            if why: bad.append("%s slot %d %s@%d: %s" % (sid, s, idd, m, "; ".join(why)))
            else: n_ok += 1
    print("vpw64 kinds: %d library slots right (%s), %d/%d entrances valid, %d wrong" % (
        n_ok, ", ".join("%s %d" % kv for kv in sorted(kinds.items())), ent_ok, len(glob.glob(os.path.join(folders, "*", "moves.json"))), len(bad)))
    for l in bad[:60]: print("   ", l)
    print("stage links (not judged), head slots: %s" % ", ".join("%s %d" % kv for kv in sorted(links.items())))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
