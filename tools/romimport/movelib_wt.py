"""movelib_wt.py (worldtour, 2026-12-01): World Tour's animations as No Mercy plays them, and the library file of World Tour's
moves (content\\movelib_worldtour.bin: movelib_rev.py's layout, NMMOVLIB 1). The C++ twin: exe src\\romimport\\ri_movelib.cpp
(WtAnimConv, movelib_bytes).

    python movelib_wt.py --measure      the rules' agreement on the twins (tools\\handlers\\handlers\\worldtour\\moves.json)

What it reads: the World Tour and No Mercy ROMs (roms.py, by fingerprint) and our rules, handlers\\worldtour\\moves.json
(addresses and rules, no game bytes). Its rules are movelib_rev.py's for Revenge, measured again on World Tour's twins (the
World Tour animations whose bytes past byte 0 equal a No Mercy animation's):
  - a twin IS the No Mercy animation: its bytes and its 36-byte record (of several No Mercy files, the one ending at the
    same level, then agreeing most with World Tour's own record, then the lowest number);
  - any other is World Tour's file with byte 0's end-pose kind made No Mercy's (the class by the twins' kind map, the kind
    by the nearest last key pose of that class), its 36-byte record made from World Tour's 32-byte one (file 0x26A, record i
    for animation 0xB55 + i: No Mercy's record without its bytes 13-19 -- records.json): bytes 0-12 kept or value-mapped as
    the twins agree best, bytes 13-19 No Mercy's do-nothing values (moves.json nm_only_bytes, each with its reader), the 8
    events with their sounds mapped by the twins (World Tour's second sound kind dropped, ropes kept), no hand pose.
The maps are learned from the two ROMs every time (nothing measured is shipped but the rules and their figures)."""
import collections, hashlib, json, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from roms import Roms, SRC

DATA = os.path.join(SRC, "tools", "handlers", "handlers", "worldtour", "moves.json")
KEY = 0x62                 # (an animation: its 4-byte header, then its key poses, 0x62 bytes each)
DUMMY_BIT = 0x80000000     # (RC-2: synthetic 102B 1-keyframe dummy copied from keyframe 0 of file (f & ~DUMMY_BIT))

def num(v): return int(v, 16) if isinstance(v, str) else v
def most(c):
    """Counter.most_common(1)[0][0]: the largest count, the first inserted among equals"""
    return c.most_common(1)[0][0]
def pose_class(k):
    """movelib_rev.py pose_class: L lying (20-47), G go-behind (6), R rising (4), C the corner (7, 8, 10), S standing, X a link pose (48 up)"""
    return "X" if k >= 48 else "L" if 20 <= k <= 47 else "G" if k == 6 else "R" if k == 4 else "C" if k in (7, 8, 10) else "S"
def last_key(d):
    n = (len(d) - 4) // KEY
    return d[4 + KEY * (n - 1):4 + KEY * n] if n > 0 else None
def key_dist(a, b): return sum(abs(x - y) for x, y in zip(a, b))

def data(game="worldtour"):
    p = os.path.join(SRC, "tools", "handlers", "handlers", game, "moves.json")
    return json.load(open(p, encoding="utf-8"))

class Conv:
    """1997-engine (World Tour / VPW64) animation file f -> (bytes, 36-byte record) as No Mercy plays it"""
    def __init__(self, NM, WT, D=None, game="worldtour"):
        D = D or data(game)
        self.NM, self.WT = NM, WT
        gkey = game if game in D else ("worldtour" if "worldtour" in D else "vpw64")
        w, n, r = D[gkey], D["nomercy"], D["rules"]
        self.W0, self.WRB = num(w["anim_first"]), w["anim_record_bytes"]
        self.WR = WT(num(w["anim_records_file"]))
        self.N0, self.NN = num(n["anim_first"]), num(n["anim_count"])
        self.NR = NM(num(n["anim_records_file"]))
        self.MAP_BYTES, self.NEUTRAL = r["record_bytes"]["map"], {int(k): v for k, v in r["nm_only_bytes"]["values"].items()}
        self.HAND = r["hand_pose"]["event"]
        # the twins: World Tour file -> its No Mercy file
        T = {}
        for g in range(self.N0, self.N0 + self.NN):
            d = NM(g)
            if d is not None and len(d) > 8: T.setdefault(d[1:], []).append(g)
        self.T = T
        X = {}
        for f in self.files():
            d = WT(f)
            if d is None or len(d) <= 8 or d[1:] not in T: continue
            wr = self.wrec(f)
            src_nz = any(wr)
            best = None
            for g in T[d[1:]]:
                nr = self.nrec(g)
                if src_nz and not any(nr): continue
                s = ((nr[0] & 15) == (wr[0] & 15), (nr[1] & 0x80) == (wr[1] & 0x80), self.agree(wr, nr))
                if best is None or s > best[0]: best = (s, g)
            if best is not None: X[f] = best[1]
        self.X = X
        # the maps, learned on the twins in file order
        kind = collections.defaultdict(collections.Counter)
        hi = collections.defaultdict(collections.Counter)
        m = {k: collections.defaultdict(collections.Counter) for k in self.MAP_BYTES}
        snd = collections.defaultdict(collections.Counter)
        for f in sorted(X):
            g = X[f]; wr, nr = self.wrec(f), self.nrec(g)
            kind[WT(f)[0] >> 2][NM(g)[0] >> 2] += 1
            hi[wr[0] >> 4][nr[0] >> 4] += 1
            for k in self.MAP_BYTES: m[k][wr[k]][nr[k]] += 1
            for a, b in self.sound_pairs(wr, nr): snd[a][b] += 1
        self.KIND = {k: most(c) for k, c in kind.items()}
        self.HI = {k: most(c) for k, c in hi.items()}
        self.BMAP = {k: {v: most(c) for v, c in mk.items()} for k, mk in m.items()}
        self.SND = {k: most(c) for k, c in snd.items()}
        self.counts = dict(kind=kind, hi=hi, m=m, snd=snd)
        self.cands = []
        for g in range(self.N0, self.N0 + self.NN):
            d = NM(g)
            kk = last_key(d) if d is not None else None
            if kk is not None: self.cands.append((g, d[0] >> 2, pose_class(d[0] >> 2), kk))
    def files(self): return range(self.W0, self.W0 + len(self.WR) // self.WRB)
    def wrec(self, f): return self.WR[self.WRB * (f - self.W0):self.WRB * (f - self.W0) + self.WRB]
    def nrec(self, g): return self.NR[36 * (g - self.N0):36 * (g - self.N0) + 36]
    @staticmethod
    def agree(wr, nr):
        """aligned bytes equal: 0-12, and World Tour's 16-31 against No Mercy's 20-35"""
        return sum(wr[k] == nr[k] for k in range(13)) + sum(wr[k] == nr[k + 4] for k in range(16, 32))
    @staticmethod
    def sound_pairs(wr, nr):
        """(World Tour sound, No Mercy sound) at each frame where each record has exactly one sound"""
        ws = [(wr[a], wr[a + 1]) for a in range(16, 32, 2) if wr[a + 1] and wr[a + 1] < 0xBE]
        ns = [(nr[a], nr[a + 1]) for a in range(20, 36, 2) if nr[a + 1] and nr[a + 1] < 0xAA]
        out = []
        for fr in sorted(set(x for x, _ in ws)):
            a = [c for x, c in ws if x == fr]; b = [c for x, c in ns if x == fr]
            if len(a) == 1 and len(b) == 1: out.append((a[0], b[0]))
        return out
    def nearest(self, kk, cls=None, skip=None):
        """the kind of the No Mercy animation whose last key is nearest kk, of class cls (None: any but the link poses)"""
        best = None
        for g, k, c, ck in self.cands:
            if (c != cls if cls else c in ("X", "G")) or (skip and g in skip): continue
            s = key_dist(ck, kk)
            if best is None or s < best[0]: best = (s, k)
        return None if best is None else best[1]
    def header0(self, d, KIND=None, skip=None):
        KIND = self.KIND if KIND is None else KIND
        k = d[0] >> 2
        kk = last_key(d)
        if k in KIND:
            km = KIND[k]
            nk = self.nearest(kk, pose_class(km), skip) if kk is not None else None
            return (km if nk is None else nk) << 2 | d[0] & 3
        if kk is None: raise KeyError("World Tour's end-pose kind %d is in no twin and the file has no key pose" % k)
        return self.nearest(kk, None, skip) << 2 | d[0] & 3
    def record(self, f):
        wr = self.wrec(f)
        out = bytearray(36)
        out[0] = self.HI.get(wr[0] >> 4, wr[0] >> 4) << 4 | wr[0] & 15
        for k in range(1, 13): out[k] = self.BMAP[k].get(wr[k], wr[k]) if k in self.BMAP else wr[k]
        for k, v in self.NEUTRAL.items(): out[k] = v
        for i in range(8):
            fr, c = wr[16 + 2 * i], wr[17 + 2 * i]
            if c == 0: nc = 0
            elif c < 0xBE: nc = self.SND.get(c, 0)
            elif c < 0xC8: nc = 0
            else: nc = c
            out[20 + 2 * i], out[21 + 2 * i] = (fr, nc) if nc or c == 0 else (0, 0)
        if self.HAND and out[34:36] == b"\0\0": out[34], out[35] = self.HAND
        return bytes(out)
    def __call__(self, f):
        if f & DUMMY_BIT:
            base_b, _ = self(f & ~DUMMY_BIT)
            db = b"\x04\x00\x00\x01" + (base_b[4:4 + KEY] if len(base_b) >= 4 + KEY else bytes(KEY))
            dr = bytearray(36)
            dr[8] = dr[10] = dr[17] = 0xFF
            return db, bytes(dr)
        if f in self.X:
            g = self.X[f]
            return self.NM(g), self.nrec(g)
        d = bytearray(self.WT(f))
        d[0] = self.header0(d)
        return bytes(d), self.record(f)

def library_bytes(rows, conv):
    """the library file: rows [{id, base, ground, fa, fd, cont: 8 files (a hold's block) or 4 (a carry's: the walk's loop
    pair and the drop's) or None, fx: files}] in order -> NMMOVLIB 1 bytes (movelib_rev.py build's layout: one copy of each
    animation, a pair two in a row, a block in a row, a row's further roles after every other animation, named in the
    "NMLIBX01" extension; a block that isn't 8 long named with its length in the "NMLIBX02" extension after it -- the exe's
    arcade_wrestlers.cpp move_library_read)"""
    content, anim_ix, anims = {}, {}, []
    def anim(f):
        if f not in content: content[f] = conv(f)
        return content[f]
    def anim_of(c):
        if c not in anim_ix: anim_ix[c] = len(anims); anims.append(c)
        return anim_ix[c]
    placed = []
    for x in rows:
        pa, pd = anim(x["fa"]), anim(x["fd"])
        pair_ix = anim_of(pa); anim_of(pd)
        if anim_ix[pd] != pair_ix + 1: pair_ix = len(anims); anims += [pa, pd]
        block_ix = 0xFFFFFFFF
        if x.get("cont"):
            bk = [anim(f) for f in x["cont"]]
            ix = [anim_ix.get(a) for a in bk]
            if all(i is not None for i in ix) and ix == list(range(ix[0], ix[0] + len(bk))): block_ix = ix[0]
            else: block_ix = len(anims); anims += bk
        placed.append((x, pair_ix, block_ix))
    more = []
    for i, (x, p, b) in enumerate(placed):
        if not x.get("fx"): continue
        more.append((i, len(anims), len(x["fx"])))
        anims += [anim(f) for f in x["fx"]]
    strings, dat, mv, an = bytearray(), bytearray(), bytearray(), bytearray()
    for x, p, b in placed:
        off = len(strings); strings += x["id"].encode() + b"\0"
        mv += struct.pack("<IHHII", off, x["base"], x.get("ground", 0), p, b)
    for b, rec in anims:
        an += struct.pack("<II", len(dat), len(b)) + rec
        dat += b + bytes(-len(b) % 8)
    stamp = int(hashlib.md5(bytes(mv) + bytes(strings)).hexdigest()[:8], 16)
    ext = (b"NMLIBX01" + struct.pack("<I", len(more)) + b"".join(struct.pack("<III", *m) for m in more)) if more else b""
    short = [(i, len(x["cont"])) for i, (x, p, b) in enumerate(placed) if x.get("cont") and len(x["cont"]) != 8]
    if short: ext += b"NMLIBX02" + struct.pack("<I", len(short)) + b"".join(struct.pack("<II", *m) for m in short)
    return b"NMMOVLIB" + struct.pack("<IIIIII", 1, len(placed), len(anims), stamp, len(strings), len(dat)) + mv + an + strings + dat + ext

# ---- the rules' figures (developer: moves.json "measured") -------------------------------------------------------------------
def measure(game="worldtour"):
    R = Roms()
    NM, WT = R.files("nomercy"), R.files(game)
    C = Conv(NM, WT, game=game)
    P = sorted(C.X.items()); n = len(P)
    pct = lambda a, b: "%d of %d (%.1f%%)" % (a, b, 100.0 * a / b) if b else "0 of 0"
    def loo(counter, key, want):
        c = counter[key].copy(); c[want] -= 1; c = +c
        return most(c) if c else None
    print("twins:", n, "World Tour animations")
    # end pose kind
    cls_ok = near_ok = 0
    for f, g in P:
        d = WT(f); want = NM(g)[0] >> 2
        km = loo(C.counts["kind"], d[0] >> 2, want)
        cls_ok += km is not None and pose_class(km) == pose_class(want)
        K2 = dict(C.KIND)
        if km is None: K2.pop(d[0] >> 2, None)
        else: K2[d[0] >> 2] = km
        near_ok += (C.header0(bytearray(d), K2, skip=set(C.T[d[1:]])) >> 2) == want
    print("end pose class by the kind map (held out):", pct(cls_ok, n))
    print("end pose kind, nearest last key of that class (held out, every No Mercy file of the motion left out):", pct(near_ok, n))
    print("turn bits kept:", pct(sum(WT(f)[0] & 3 == NM(g)[0] & 3 for f, g in P), n))
    print("record byte 0 end level kept:", pct(sum(C.wrec(f)[0] & 15 == C.nrec(g)[0] & 15 for f, g in P), n))
    print("record byte 0 high half mapped (held out):", pct(sum(loo(C.counts["hi"], C.wrec(f)[0] >> 4, C.nrec(g)[0] >> 4) == C.nrec(g)[0] >> 4 for f, g in P), n),
          "kept:", pct(sum(C.wrec(f)[0] >> 4 == C.nrec(g)[0] >> 4 for f, g in P), n))
    for k in range(1, 13):
        keep = sum(C.wrec(f)[k] == C.nrec(g)[k] for f, g in P)
        mm = collections.defaultdict(collections.Counter)
        for f, g in P: mm[C.wrec(f)[k]][C.nrec(g)[k]] += 1
        mp = 0
        for f, g in P:
            p = loo(mm, C.wrec(f)[k], C.nrec(g)[k]); mp += (C.wrec(f)[k] if p is None else p) == C.nrec(g)[k]
        print("record byte %2d: kept %s, mapped (held out) %s -> %s" % (k, pct(keep, n), pct(mp, n), "map" if k in C.MAP_BYTES else "keep"))
    # events
    pairs = [(f, a, b) for f, g in P for a, b in C.sound_pairs(C.wrec(f), C.nrec(g))]
    print("sounds: same-frame pairs", len(pairs), "mapped (held out):", pct(sum(loo(C.counts["snd"], a, b) == b for f, a, b in pairs), len(pairs)),
          "same number:", pct(sum(a == b for f, a, b in pairs), len(pairs)))
    second = [(f, fr) for f, g in P for a in range(16, 32, 2) for fr, c in [(C.wrec(f)[a], C.wrec(f)[a + 1])] if 0xBE <= c < 0xC8]
    none = sum(not any(C.nrec(g)[b] == fr and C.nrec(g)[b + 1] and not 0xB0 <= C.nrec(g)[b + 1] <= 0xC7 for b in range(20, 36, 2))
               for f, fr in second for g in [C.X[f]])
    print("second sound kind (0xBE-0xC7): No Mercy has no event at that frame:", pct(none, len(second)))
    rope = [(f, fr, c) for f, g in P for a in range(16, 32, 2) for fr, c in [(C.wrec(f)[a], C.wrec(f)[a + 1])] if c >= 0xC8]
    print("rope events: the same code at the same frame:", pct(sum(any(C.nrec(C.X[f])[b] == fr and C.nrec(C.X[f])[b + 1] == c for b in range(20, 36, 2)) for f, fr, c in rope), len(rope)))
    others = [f for f in C.files() if f not in C.X and WT(f) is not None and len(WT(f)) > 8]
    ev = collections.Counter()
    for f in others:
        wr = C.wrec(f)
        for a in range(16, 32, 2):
            c = wr[a + 1]
            if not c: continue
            ev["sound mapped" if c < 0xBE and c in C.SND else "sound with no twin: dropped" if c < 0xBE else "second kind: dropped" if c < 0xC8 else "rope kept"] += 1
    print("the other animations' events:", dict(ev), "of", len(others), "animations")
    print("unseen kinds (nearest of any class but link poses):", sorted(set(WT(f)[0] >> 2 for f in others) - set(C.KIND)))
    # hand pose
    hp = sum(C.nrec(g)[34:36] == b"\x01\xb0" for f, g in P)
    print("hand pose: twins with (frame 1, 0xB0) in the 8th pair:", pct(hp, n), "(a rule needs 95%: none applied)")

if __name__ == "__main__":
    if "--measure" in sys.argv:
        g = sys.argv[sys.argv.index("--game") + 1] if "--game" in sys.argv else "worldtour"
        measure(g)
