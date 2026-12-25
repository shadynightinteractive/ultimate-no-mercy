#!/usr/bin/env python3
"""wtkinds_check.py (worldtour, 2026-12-02): every World Tour library move in the men's folders against the No Mercy move it is
played "@" -- offline, from the folders, the library and the No Mercy ROM. The game's logic for a library move (what follows it:
a hold, a submission, a pin, or nothing; its kind and damage) is the "@" move's, the animations World Tour's, so the two must
agree. Each slot "worldtour:<pair>@<m>" is checked for:

  slot kind      m is one of the moves the slot's own lists can hold (a strike slot a strike, a taunt slot a taunt, a special
                 slot a special ...: No Mercy's moveset tables), or a variant the game derives from the slot's head move;
  continuation   m goes on (record word +0x20 & 0x1E00: a hold / submission / pin follows) exactly when the World Tour move
                 does: with its own hold block (the library's continuation), whose loop starts where m's continuation starts
                 (both men's first keys, within gen/revanims.py's HOLD_FIT), or when the pair ends where m's own
                 continuation starts; a move that ends is never played on a move that goes on, and the reverse;
  roles          a pair with further roles (a double team, a dive's landings) is played on a move with as many animations;
  carry          (12-02) World Tour's own slot record says how its move goes on, and the "@" move must go on the same way:
                 a carry (World Tour record & 0x3000: the lift, the walk to the ropes -- or with 0x2000 a corner -- and the
                 drop there, overlay B 0x800C83F4) is played with its block's 4 files (the walk's loop pair, the drop's) on a
                 No Mercy carry of the same kind (record & 0x1800: start_move_turnaround's states 89 / 90; 0x1000 a corner,
                 aim_move_carry) whose continuation starts where the walk's loop does; a hold (8 files) never on a carry; a
                 move that ends never on a carry (No Mercy's walk and drop would follow it).
Not judged, reported (stage links): a World Tour slot record's next slot (+0x38F: after the move World Tour plays that slot's
move, overlay B 0x800A7300) against the "@" move's way on (No Mercy record +4: the moveset entry it goes on to) -- counted
by agreement; which No Mercy entry a World Tour slot goes on to is not established for the link targets, so these are
counts for research, not failures.

    python wtkinds_check.py <roms folder> <folders: the World Tour collection> <movelib_worldtour.bin>

Exit 1 when any slot fails; a line per failure (man, slot, ID, m, the rule)."""
import collections, glob, json, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
from roms import Roms
import wtmoves as WM

def library(path):
    """{ID: (attacker bytes, defender bytes, block loop pair or None, further roles count, block length)} from an NMMOVLIB
    file (a block 8 long unless the "NMLIBX02" extension says otherwise)"""
    b = open(path, "rb").read()
    u32 = lambda a: struct.unpack_from("<I", b, a)[0]
    assert b[:8] == b"NMMOVLIB" and u32(8) == 1, path
    n, na, sb, db = u32(12), u32(16), u32(24), u32(28)
    mv, an = 32, 32 + 16 * n
    st = an + 44 * na; da = st + sb
    anim = lambda k: b[da + u32(an + 44 * k):da + u32(an + 44 * k) + u32(an + 44 * k + 4)]
    more, blen = {}, {}
    x = da + db
    if b[x:x + 8] == b"NMLIBX01":
        for j in range(u32(x + 8)):
            row, a0, c = struct.unpack_from("<III", b, x + 12 + 12 * j)
            more[row] = c
        x += 12 + 12 * u32(x + 8)
    if b[x:x + 8] == b"NMLIBX02":
        for j in range(u32(x + 8)):
            row, c = struct.unpack_from("<II", b, x + 12 + 8 * j)
            blen[row] = c
    out = {}
    for i in range(n):
        at = mv + 16 * i
        e = b.index(b"\0", st + u32(at))
        pair, block = u32(at + 8), u32(at + 12)
        out[b[st + u32(at):e].decode()] = (anim(pair), anim(pair + 1),
                                           (anim(block), anim(block + 1)) if block != 0xFFFFFFFF else None, more.get(i, 0),
                                           blen.get(i, 8) if block != 0xFFFFFFFF else 0)
    return out

def main():
    roms, folders, lib = sys.argv[1], sys.argv[2], sys.argv[3]
    R = Roms(roms)
    N = WM.NoMercy(R)
    L = library(lib)
    # World Tour's own data: each man's list and slot records, and each No Mercy slot's World Tour place
    WT = WM.WorldTour(R, WM.ML.data())
    roster = {e["sid"]: e for e in WM.WG.roster(R.rom("worldtour"))}
    nm_slots = {int(k): v for k, v in json.load(open(os.path.join(WM.WTD, "nm_slots.json")))["slots"].items()}
    wt_to_nm = collections.defaultdict(set)
    for k, v in nm_slots.items():
        if v[1] == 0: wt_to_nm[v[0]].add(k)
    def way_on(m):
        """No Mercy move m's record +4: the moveset entry it goes on to when it ends (0: none)"""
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
        # Entrance slots (file 0x68 lists 114, 122, 115+73): plain valid ints only
        e224, e225, e226 = slots[224][0], slots[225][0], slots[226][0]
        if not isinstance(e224, int) or e224 not in N.stage_taunt_set:
            bad.append("%s slot 224 %r: stage taunt not in file 0x68 list 114 (excluding 0/12990)" % (sid, e224))
        elif not isinstance(e225, int) or e225 not in N.walk_set:
            bad.append("%s slot 225 %r: entrance walk not in file 0x68 list 122 (excluding 0)" % (sid, e225))
        elif not isinstance(e226, int) or e226 not in N.ring_taunt_set:
            bad.append("%s slot 226 %r: ring entrance taunt not in file 0x68 lists 115+73" % (sid, e226))
        else:
            ent_ok += 1
        man = WT.man(roster[sid]) if sid in roster else None
        played = lambda v: int(v.split("@")[1]) if isinstance(v, str) and "@" in v else v
        for s, x in enumerate(slots):
            v = x[0]
            if not isinstance(v, str) or not v.startswith("worldtour:"): continue
            idd, m = v.split("@")[0], int(v.split("@")[1])
            A, D, B, more, blen = L[idd]
            why = []
            # World Tour's own way on for the pair at the slot's place: a carry (its record & WT_CARRY) or not; its next slot
            wt_carry, wt_link = None, 0
            if man and s in nm_slots:
                w, off = nm_slots[s][0], nm_slots[s][1]
                _, Lw, recs = man
                j = WT.t[w] + off
                if off == 0 and Lw[j] and Lw[j + 1] and (A[1:], D[1:]) == (WT.F(Lw[j] + WT.lb)[1:], WT.F(Lw[j + 1] + WT.lb)[1:]):
                    fl = struct.unpack_from(">I", recs, 24 * w + 16)[0] >> 8
                    wt_carry = (WM.NM_CORNER if fl & WM.WT_CORNER else WM.NM_ROPE) if fl & WM.WT_CARRY else 0
                    wt_link = struct.unpack_from(">I", recs, 24 * w + 12)[0] & 0xFF
            # slot kind
            if s in heads:
                e, k, st = heads[s]
                if played(slots[e][0]) + st * k != m: why.append("variant: not what the game derives from its head (%s)" % slots[e][0])
            elif m not in N.pool.get(s, ()): why.append("slot kind: %d isn't one of the slot's moves" % m)
            # continuation
            goes = bool(N.flags(m) & WM.GOES_ON)
            nm_carry = WM.carry_kind(N.flags(m)) if goes else 0
            nk = N.move_keys(m + 1) if goes else None
            ka, kd = WM.keys(A), WM.keys(D)
            cname = {WM.NM_ROPE: "a carry to the ropes", WM.NM_CORNER: "a carry to a corner", 0: "no carry"}
            if wt_carry and (B is None or blen != WM.CARRY_FILES):
                why.append("carry: World Tour carries him (%s), the library plays no walk and drop" % cname[wt_carry])
            if wt_carry is not None and B is not None and (wt_carry != 0) != (blen == WM.CARRY_FILES):
                why.append("carry: a block of %d where World Tour's record says %s" % (blen, cname[wt_carry]))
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
                    why.append("stage link: World Tour ends, %d chains into entry %d" % (m, wo))
                links[("World Tour goes on" if wt_link else "World Tour ends") + ", " + (
                    ("No Mercy goes on" + (" (an entry the link's slot feeds)" if wo in wt_to_nm.get(wt_link, ()) else ""))
                    if wo else "No Mercy ends")] += 1
            # roles
            if more:
                nm_roles = 2
                while 0 <= m < len(N.NM1) and N.NM1[m] > 0 and N.N(N.NM1[m] + 0x3322 + nm_roles) is not None and nm_roles < 2 + more: nm_roles += 1
                if nm_roles != 2 + more: why.append("roles: %d animations, %d has %d" % (2 + more, m, nm_roles))
            if why: bad.append("%s slot %d %s@%d: %s" % (sid, s, idd, m, "; ".join(why)))
            else: n_ok += 1
    print("worldtour kinds: %d library slots right (%s), %d/%d entrances valid, %d wrong" % (
        n_ok, ", ".join("%s %d" % kv for kv in sorted(kinds.items())), ent_ok, len(glob.glob(os.path.join(folders, "*", "moves.json"))), len(bad)))
    for l in bad[:60]: print("   ", l)
    print("stage links (not judged; World Tour's next slot +0x38F against the \"@\" move's way on, record +4), head slots: %s"
          % ", ".join("%s %d" % kv for kv in sorted(links.items())))
    sys.exit(1 if bad else 0)

if __name__ == "__main__":
    main()
