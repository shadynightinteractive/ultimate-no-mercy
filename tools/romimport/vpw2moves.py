"""vpw2moves.py (2026-12-03): Virtual Pro Wrestling 2 (Japan, NA2J, 98 wrestlers) movesets and move library
(content\\movelib_vpw2.bin, tag "vpw2:"). C++ twin: exe/WWFNoMercyRecomp/src/romimport/ri_wtmoves.cpp (vpw2_moves).

    python vpw2moves.py <out folder> [sid,sid,...]
        -> <out>\\movelib_vpw2.bin, <out>\\<sid>\\moves.json, <out>\\<sid>\\moveset.json, <out>\\report.txt

Pure ROM-only (VPW2 + No Mercy):
  - VPW2's own 0x80006608 (50 abilities) + 0x8000632C (292 move slots) on base_image + MOVE_TABLES_INIT (0x800FDD2C).
  - Slot map to No Mercy: WM2000-family 86/90/94/98 -> 86/88/90/92 (skipping 87..102), 248/250 (lower ground specials) ->
    157/158, skipping VPW2-only 65/171/284; all other slots 1-to-1. Shoot-style (ab[0]==2) omitted slots fill from the
    style-nearest No Mercy wrestler (wtmoves.Style).
  - Exact 10-step animation twins (91.0% of VPW2's 6,291 animations match No Mercy past byte 0!) play No Mercy's own moves
    directly; all remaining moves go into movelib_vpw2.bin ("vpw2:<move>@<on>") with strict continuation, carry, pose-fit,
    and double-team 3rd-role (NMLIBX01) rules, plus VPW2 record overrides ("records") learned from the matched moves."""
import collections, hashlib, json, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from roms import Roms, SRC
import vpw2models as VM, wtmoves as WM, movelib_wt as ML
sys.path.insert(0, os.path.join(SRC, "tools", "handlers"))
from handlers.vpw2 import game as VG

VPW2_ANIM0, VPW2_ANIM_END, VPW2_ANIM_BASE = 0x1A90, 0x3323, 0x2056
VPW2_ANIM_RECS, VPW2_MOVE_RECS, VPW2_REC_BYTES = 0x34B, 0x277, 32
VPW2_MV_TO_ANIM, VPW2_MV_TO_REC = 0x278, 0x279
VPW2_UNPACK_AB, VPW2_UNPACK_MV = 0x80006608, 0x8000632C
VPW2_LAYOUT_PTR = 0x8003D924

NM_ANIM0, NM_ANIM_N, NM_ANIM_RECS, NM_MOVE_RECS = 0x2DD9, 0x169B, 0x2BF, 0x1EF
GOES_ON = 0x1E00
HOLD_FIT = 8000
FRAME_AT = (15, 16, 18, 20, 22, 24, 26, 28, 30, 32)
SOUND_AT = (20, 22, 24, 26, 28, 30)

# VPW2 -> No Mercy slot map (WM2000-family running counters 86/90/94/98 -> 86/88/90/92, plus lower ground specials 248/250 -> 157/158)
VPW2_SLOT = {86: 86, 90: 88, 94: 90, 98: 92, 248: 157, 250: 158}
VPW2_SLOT_INV = {86: 86, 88: 90, 90: 94, 92: 98, 157: 248, 158: 250}
VPW2_SKIP = set(range(86, 103)) - {86, 90, 94, 98} | {65, 171, 284}

AMAP = ((39, 35), (40, 36), (42, 37), (43, 38), (44, 39), (45, 40), (46, 41),
        (47, 42), (49, 44), (50, 45), (51, 46), (52, 47), (53, 48), (54, 49))

BUF_M, BUF_P, BUF_S, BUF_A = 0x80780000, 0x80780200, 0x80781000, 0x80783000


def derived_table(rom):
    start = b"".join(struct.pack(">hhh", e, -4, 2) for e in (5, 10, 15))
    at = rom.find(start)
    if at < 0:
        raise SystemExit("vpw2moves: derived entries table not found")
    out = {}
    while True:
        e, to, st = struct.unpack_from(">hhh", rom, at)
        if e == -1:
            return out
        n = max(1, -to) if to <= 0 else -to
        if n > 0:
            out[e] = [(e + k, k, st) for k in range(1, n + 1)]
        at += 6


class Vpw2Anims:
    """VPW2 animation files -> (bytes, 36-byte record) as No Mercy plays them (WM2000 Anims rules + ringfall end-level match)."""
    def __init__(self, NF, VF):
        self.NF, self.VF = NF, VF
        self.nrec = NF(NM_ANIM_RECS)
        self.vrec = VF(VPW2_ANIM_RECS)
        self.nm_of, self.tail_of, self.same_motion = {}, {}, {}
        nm_by, nm_tail = {}, {}
        all_by, all_tail = collections.defaultdict(list), collections.defaultdict(list)
        for g in range(NM_ANIM0, NM_ANIM0 + NM_ANIM_N):
            d = NF(g)
            if d is None: continue
            h = hashlib.md5(d).hexdigest()
            nm_by.setdefault(h, g)
            all_by[h].append(g)
            if len(d) > 8:
                t = d[1:]
                nm_tail.setdefault(t, g)
                all_tail[t].append(g)
        for f in range(VPW2_ANIM0, VPW2_ANIM_END):
            b = VF(f)
            if b is None or len(b) <= 8: continue
            h = hashlib.md5(b).hexdigest()
            if h in nm_by:
                self.nm_of[f] = nm_by[h]
                self.same_motion[f] = all_by[h]
            elif b[1:] in nm_tail:
                self.tail_of[f] = nm_tail[b[1:]]
                self.same_motion[f] = all_tail[b[1:]]
        # Learn record byte map, sound map, and byte-0 map from exact twins (sorted f order)
        m = [collections.defaultdict(collections.Counter) for _ in range(36)]
        sm = collections.defaultdict(collections.Counter)
        bz = collections.defaultdict(collections.Counter)
        for f in sorted(self.nm_of):
            g = self.nm_of[f]
            vr, nr = self.va_rec(f), self.na_rec(g)
            for k in range(36): m[k][vr[k]][nr[k]] += 1
            for a in SOUND_AT:
                if nr[a] and nr[a] == vr[a]: sm[vr[a + 1]][nr[a + 1]] += 1
            bz[VF(f)[0]][NF(g)[0]] += 1
        self.conv = [{v: c.most_common(1)[0][0] for v, c in mk.items()} for mk in m]
        self.snd = {v: c.most_common(1)[0][0] for v, c in sm.items()}
        self.b0 = {v: c.most_common(1)[0][0] for v, c in bz.items()}
        self.cache = {}

    def ok(self, f):
        if not (VPW2_ANIM0 <= f < VPW2_ANIM_END): return False
        b = self.VF(f)
        return b is not None and len(b) > 8

    def va_rec(self, f):
        o = 36 * (f - VPW2_ANIM0)
        return self.vrec[o:o + 36]

    def na_rec(self, g):
        o = 36 * (g - NM_ANIM0)
        return self.nrec[o:o + 36]

    def twin_of(self, f):
        return self.nm_of.get(f, self.tail_of.get(f))

    def __call__(self, f):
        if f not in self.cache:
            g0 = self.twin_of(f)
            g = None
            if g0 is not None:
                vr = self.va_rec(f)
                src_nz = any(vr)
                cands = self.same_motion.get(f) or [g0]
                best = None
                for h in cands:
                    nr = self.na_rec(h)
                    if src_nz and not any(nr): continue
                    s = ((nr[0] & 15) == (vr[0] & 15), (nr[1] & 0x80) == (vr[1] & 0x80), sum(a == b for a, b in zip(nr, vr)))
                    if best is None or s > best[0]: best = (s, h)
                if best is not None: g = best[1]
            if g is not None:
                self.cache[f] = (self.NF(g), self.na_rec(g))
            else:
                d = bytearray(self.VF(f))
                d[0] = self.b0.get(d[0], d[0])
                # Never leave an end-pose kind in No Mercy's link-pose range (>= 48)
                if (d[0] >> 2) >= 48:
                    d[0] = d[0] & 3
                vr = self.va_rec(f)
                rec = bytearray(self.conv[k].get(vr[k], vr[k]) for k in range(36))
                for k in FRAME_AT: rec[k] = vr[k]
                for a in SOUND_AT: rec[a + 1] = self.snd.get(vr[a + 1], vr[a + 1])
                self.cache[f] = (bytes(d), bytes(rec))
        return self.cache[f]


def build(R=None, only=None):
    R = R or Roms()
    if R.rom("vpw2") is None or R.rom("nomercy") is None:
        return None
    vrom = R.rom("vpw2"); VF = R.files("vpw2")
    nrom = R.rom("nomercy"); NF = R.files("nomercy")
    N = WM.NoMercy(R)
    AN = Vpw2Anims(NF, VF)

    V1 = struct.unpack(">%dh" % (len(VF(VPW2_MV_TO_ANIM)) // 2), VF(VPW2_MV_TO_ANIM))
    V2 = struct.unpack(">%dh" % (len(VF(VPW2_MV_TO_REC)) // 2), VF(VPW2_MV_TO_REC))
    VREC = VF(VPW2_MOVE_RECS)
    NM1 = N.NM1
    NM2 = struct.unpack(">%dh" % (len(NF(0x1F1)) // 2), NF(0x1F1))
    NREC = NF(NM_MOVE_RECS)

    def v_rec(m):
        r = V2[m] if 0 <= m < len(V2) else 0
        return VREC[VPW2_REC_BYTES * r:VPW2_REC_BYTES * r + VPW2_REC_BYTES] if r > 0 else None

    def nm_rec(m):
        r = NM2[m] if 0 <= m < len(NM2) else 0
        return NREC[36 * r:36 * r + 36] if r > 0 else None

    def v_flags(m):
        r = v_rec(m)
        return struct.unpack_from(">I", r, 0x1C)[0] if r else 0

    def v_kind(b):
        f = v_flags(b)
        if f & 0x1000: return WM.MK_CARRY_CORNER
        if f & 0x0800: return WM.MK_CARRY_ROPE
        if f & 0x0200: return WM.MK_PIN
        if f & 0x0400:
            return WM.MK_SUB if (b + 1 < len(V1) and v_rec(b + 1) and (v_flags(b + 1) & 0x0080)) else WM.MK_HOLD
        return WM.MK_END

    def v_rb(b):
        return bool(b + 1 < len(V1) and v_rec(b + 1) and (v_flags(b + 1) & 0x0100))

    def v_shape(b):
        k0 = v_kind(b)
        g1 = bool(k0 != WM.MK_END and b + 1 < len(V1) and V1[b + 1] > 0 and (v_flags(b + 1) & GOES_ON))
        return (k0, g1)

    def nm_shape(m):
        k0 = N.nm_kind(m)
        return (k0, bool(k0 != WM.MK_END and (N.flags(m + 1) & GOES_ON)))

    # 10-step twin index: VPW2 anim value -> No Mercy anim value (exact or tail twin)
    nm_index10 = collections.defaultdict(list)
    for m in range(0, len(NM1) - 9, 10):
        nm_index10[tuple(NM1[m:m + 10])].append(m)

    nm_anim_cache = {}
    def v_nm_anim(v):
        if v <= 0: return v
        if v not in nm_anim_cache:
            g = AN.twin_of(v + VPW2_ANIM_BASE)
            nm_anim_cache[v] = (g - 0x3322) if g is not None else None
        return nm_anim_cache[v]

    def nm_move(m):
        base = m - m % 10
        t = []
        any_nz = False
        for i in range(base, min(base + 10, len(V1))):
            x = v_nm_anim(V1[i])
            if x is None: return []
            if x > 0: any_nz = True
            t.append(x)
        if not any_nz or len(t) != 10: return []
        return [x + m % 10 for x in nm_index10.get(tuple(t), ())]

    def same_steps(b, v):
        vb = v - v % 10
        n = 0
        for k in range(10):
            if b + k >= len(V1) or vb + k < 0 or vb + k >= len(NM1): break
            x, y = v_nm_anim(V1[b + k]), NM1[vb + k]
            if x is not None and x == y and x > 0: n += 1
        return n

    # Learn record_map (bytes 0..0x11) from matched moves (identical to wmlib.py / ri_wmmoves.cpp)
    P_rec = []
    for b in range(0, len(V1) - 9, 10):
        c = nm_move(b)
        if not c: continue
        for k in range(10):
            if V1[b + k] > 0 and v_rec(b + k) and nm_rec(c[0] + k):
                P_rec.append((b + k, c[0] + k))
    recmap = []
    for k in range(0x12):
        eq = sum(1 for a, b_ in P_rec if v_rec(a)[k] == nm_rec(b_)[k])
        if eq >= 0.99 * len(P_rec):
            recmap.append((k, None))
            continue
        by = collections.defaultdict(collections.Counter)
        for a, b_ in P_rec:
            by[v_rec(a)[k]][nm_rec(b_)[k]] += 1
        t = {}
        for val, cnt in by.items():
            tot = sum(cnt.values())
            top_v, top_n = cnt.most_common(1)[0]
            if tot >= 4 and top_n >= 0.9 * tot:
                t[val] = top_v
        recmap.append((k, t))

    def rec_diff(vm, nm_m):
        a, b_ = v_rec(vm), nm_rec(nm_m)
        if not a or not b_: return {}
        out_r = {}
        for k, t in recmap:
            if t is None: val = a[k]
            elif a[k] in t: val = t[a[k]]
            else: continue
            if val != b_[k]: out_r[str(k)] = val
        return out_r

    # Init VPW2 moveset unpacker (MOVE_TABLES_INIT once) + read active slot sets for layout[0..2]
    E = VM.emu(VM.base_image(vrom), VF, VM.INIT_HEAP0)
    E.call(VM.MOVE_TABLES_INIT, [], max_steps=50_000_000)
    sx16 = lambda v: v - 0x10000 if v & 0x8000 else v
    lay_slots = {}
    for li in range(3):
        p = E.r32(VPW2_LAYOUT_PTR + 4 * li)
        ss = set()
        while sx16(E.r16(p)) != -1:
            s0 = sx16(E.r16(p))
            if s0 not in VPW2_SKIP:
                ss.add(VPW2_SLOT.get(s0, s0))
            p += 10
        lay_slots[li] = ss

    # Unpack all 98 VPW2 wrestlers
    roster = VG.roster(vrom, VF)
    men = []
    for e in roster:
        E.wbytes(BUF_M, VF(e["moves_file"]))
        E.wbytes(BUF_P, VF(e["abilities_file"]))
        E.wbytes(BUF_S, bytes(0x800))
        E.wbytes(BUF_A, bytes(0x100))
        E.call(VPW2_UNPACK_AB, [BUF_P, BUF_A], max_steps=1_000_000)
        E.call(VPW2_UNPACK_MV, [BUF_M, BUF_S, BUF_A], max_steps=1_000_000)
        wslots = [(E.r16(BUF_S + 6 * i), E.r8(BUF_S + 6 * i + 2), E.r8(BUF_S + 6 * i + 3), E.r8(BUF_S + 6 * i + 4))
                  for i in range(292)]
        wab = [sx16(E.r16(BUF_A + 2 * j)) for j in range(50)]
        bodies = set()
        for m, *_ in wslots:
            if m not in (0, 0xFFFF) and m < len(V1) and V1[m] > 0:
                d = VF(V1[m] + VPW2_ANIM_BASE)
                if d is not None and len(d) > 8: bodies.add(d[1:])
        men.append((e, wslots, wab, bodies))

    # Style measure over No Mercy's 64-man roster + VPW2's 98 men
    st0 = WM.Style(N, [])
    st = WM.Style(N, [st0.feats(b) for _, _, _, b in men])

    nm_steps = derived_table(nrom)
    vp_steps = derived_table(vrom)

    # Library management (deduplicated by converted content key, deterministic insertion order)
    lib_rows, by_key, of_base = [], {}, {}
    kc = {}
    def pk(f):
        if f not in kc: kc[f] = WM.keys(AN(f)[0])
        return kc[f]

    def cfit(m, B, kind):
        if N.nm_kind(m) != kind: return None
        nk = N.move_keys(m + 1)
        if not nk: return None
        return ML.key_dist(B[0][0], nk[0][0]) + ML.key_dist(B[1][0], nk[1][0])

    def rb_patch_byte(on, want_rb):
        f1 = N.flags(on + 1)
        b22 = (f1 >> 8) & 0xFF
        return (b22 | 0x01) if want_rb else (b22 & ~0x01)

    def lib_move(b):
        if b in of_base: return of_base[b]
        v0 = V1[b] if 0 <= b < len(V1) else 0
        fa = v0 + VPW2_ANIM_BASE
        if v0 <= 0 or not (AN.ok(fa) and AN.ok(fa + 1)):
            of_base[b] = None
            return None
        k0, go1 = v_shape(b)
        rb = v_rb(b) if k0 in (WM.MK_SUB, WM.MK_HOLD) else False
        cont = None
        if k0 != WM.MK_END and b + 1 < len(V1) and V1[b + 1] > 0:
            f1 = V1[b + 1] + VPW2_ANIM_BASE
            n_need = WM.CARRY_FILES if k0 in (WM.MK_CARRY_ROPE, WM.MK_CARRY_CORNER) else 8
            if all(AN.ok(f1 + k) for k in range(n_need)):
                cont = [f1 + k for k in range(n_need)]
        key = (AN(fa), AN(fa + 1)) + (tuple(AN(c) for c in cont) if cont else ())
        if key in by_key:
            of_base[b] = by_key[key]
            return by_key[key]
        row = dict(id="vpw2:%d" % b, b=b, fa=fa, fd=fa + 1, cont=cont, fx=[],
                   sh0=k0 if cont else WM.MK_END, sh1=go1 if cont else False,
                   rb=rb if cont else False, use=collections.Counter(), base=0, ground=0)
        lib_rows.append(row)
        by_key[key] = row
        of_base[b] = row
        return row

    def nm_plays(x, v):
        if not (0 <= v < len(NM1) and NM1[v] > 0): return False
        f = NM1[v] + 0x3322
        if AN.twin_of(x["fa"]) != f or AN.twin_of(x["fd"]) != f + 1: return False
        if not x["cont"]: return True
        g = NM1[v + 1] + 0x3322 if (v + 1 < len(NM1) and NM1[v + 1] > 0) else None
        return g is not None and all(AN.twin_of(c) == g + k for k, c in enumerate(x["cont"]))

    def n_can_moves(i):
        return len([x for x in N.CAN[i] if x not in (0, 0xFFFF)]) if i in N.CAN else 0

    def fits_pool(i, v):
        return v in N.pool.get(i, ())

    out = {}
    for e, wslots, wab, bodies in men:
        if only and e["sid"] not in only: continue
        lbs = e["weight"] + 100 if e["weight"] is not None else None
        band = WM.band_of(lbs, False)
        feats = st.feats(bodies)
        rank = st.rank(feats, WM.MAN, band)
        if not rank: raise SystemExit("vpw2moves: no No Mercy man for %s" % e["sid"])
        top, rab = N.unpacked(rank[0])
        active_lay = lay_slots.get(wab[0], lay_slots[0])

        def fallback(s):
            if not WM.is_taunt(s):
                for o in rank:
                    v = N.unpacked(o)[0][s][0]
                    if v not in (0, 0xFFFF) and v in N.pool[s] and not st.specific(o, s, v):
                        return v, "style"
            else:
                v = st.common(s, [o for o in st.roster if st.rec[o][0] == WM.MAN])
                if v is not None: return v, "common"
            if not WM.is_taunt(s):
                v = st.generic(s)
                if v is not None: return v, "generic"
            return top[s][0], "nearest"

        # Map VPW2 unpacked slots into No Mercy slot indices
        vp_at = {}
        for i0, sl in enumerate(wslots):
            if i0 in VPW2_SKIP: continue
            vp_at[VPW2_SLOT.get(i0, i0)] = sl

        slots = [list(x) for x in top]
        txt = [None] * 292
        recs_out = {}
        cont_recs = {}
        why = {}

        for i in range(292):
            if i in N.derived_entries: continue
            if i == 224: continue               # resolved after main taunt slots (228, 227, 229, 230, 226)
            if i == 225:                        # entrance walk: valid file 0x68 list-122 plain walk (never library / bypass)
                slots[225][0] = N.walk_man
                why[225] = "common"
                continue
            if i == 226:                        # ring entrance taunt: strictly file 0x68 lists 115 + 73 (never library / bypass)
                picked = None
                if 226 in active_lay and 226 in vp_at and vp_at[226][0] not in (0, 0xFFFF):
                    vm226 = vp_at[226][0]
                    c226 = [x for x in nm_move(vm226) if x in N.ring_taunt_set]
                    if c226:
                        picked = c226[0]
                    elif 0 <= vm226 < len(V1) and V1[vm226] > 0:
                        d226 = VF(V1[vm226] + VPW2_ANIM_BASE)
                        if d226 is not None and len(d226) > 8 and d226[1:] in N.ring_by_body:
                            picked = N.ring_by_body[d226[1:]]
                if picked is not None:
                    slots[226][0] = picked
                    why[226] = "twin"
                else:
                    v = st.common(226, [o for o in st.roster if st.rec[o][0] == WM.MAN])
                    if v not in N.ring_taunt_set:
                        v = next((N.unpacked(o)[0][226][0] for o in rank if N.unpacked(o)[0][226][0] in N.ring_taunt_set), N.ring_taunts[0])
                    slots[226][0] = v
                    why[226] = "common"
                continue
            if n_can_moves(i) == 1:
                why[i] = "engine"
                continue
            if i not in active_lay or i not in vp_at:
                v, how = fallback(i)
                slots[i][0] = v
                why[i] = how
                continue
            m, f2, f3, f4 = vp_at[i]
            if m in (0, 0xFFFF):
                if m == 0xFFFF and i in N.CAN and 0xFFFF not in N.CAN[i]:
                    m = 0
                if i in N.CAN and m in N.CAN[i]:
                    slots[i] = [m, f2, f3, f4]
                    why[i] = "empty"
                else:
                    v, how = fallback(i)
                    slots[i][0] = v
                    why[i] = how
                continue

            # 1. Exact No Mercy 10-step twin (RC-11: enforce exact 6-way MoveKind)
            b = m - m % 10
            cands = nm_move(m)
            picked = None
            sh_v = v_shape(b)
            rb_v = v_rb(b) if sh_v[0] in (WM.MK_SUB, WM.MK_HOLD) else False
            in_pool = [x for x in cands if fits_pool(i, x) and nm_shape(x) == sh_v]
            if in_pool:
                in_pool.sort(key=lambda x: (
                    0 if (i in N.CAN and x in N.CAN[i]) else 1,
                    0 if (sh_v[0] not in (WM.MK_SUB, WM.MK_HOLD) or N.nm_rope_break(x) == rb_v) else 1,
                    x,
                ))
                picked = in_pool[0]
            elif cands and v_rec(m):
                vr = v_rec(m)
                for x in cands:
                    nr = nm_rec(x)
                    if nr and nr[3] == vr[3] and nm_shape(x) == sh_v:
                        picked = x
                        break
            if picked is not None:
                slots[i] = [picked, f2, f3, f4]
                why[i] = "twin"
                rd = rec_diff(m, picked)
                if rd: recs_out[i] = rd
                if sh_v[0] in (WM.MK_SUB, WM.MK_HOLD) and N.nm_rope_break(picked) != rb_v:
                    cont_recs[i] = {"34": rb_patch_byte(picked, rb_v)}
                continue

            # 2. Library move ("vpw2:<b>@<on>" or "@<base>/<on>" via RT-1 if pool lacks exact MoveKind)
            x = lib_move(b) if m % 10 == 0 else None
            if x is not None:
                want = (x["sh0"], x["sh1"])
                B = (pk(x["cont"][0]), pk(x["cont"][1])) if x["cont"] else None
                A, D = pk(x["fa"]), pk(x["fd"])
                def pick_from(cands_iter):
                    best_ = None
                    for cand in cands_iter:
                        if not (0 <= cand < len(NM1) and NM1[cand] > 0 and nm_rec(cand)): continue
                        if nm_shape(cand) != want: continue
                        if B is not None:
                            cd = cfit(cand, B, want[0])
                            if cd is None: continue
                            pose_pen = cd
                        else:
                            mk = N.move_keys(cand)
                            if not mk: continue
                            pose_pen = (ML.key_dist(A[0], mk[0][0]) + ML.key_dist(D[0], mk[1][0]) +
                                        ML.key_dist(A[-1], mk[0][-1]) + ML.key_dist(D[-1], mk[1][-1]))
                        rb_pen = 1 if (want[0] in (WM.MK_SUB, WM.MK_HOLD) and N.nm_rope_break(cand) != x["rb"]) else 0
                        sc = (same_steps(b, cand), -rb_pen, 1 if (i in N.CAN and cand in N.CAN[i]) else 0, -pose_pen, -cand)
                        if best_ is None or sc > best_[0]:
                            best_ = (sc, cand)
                    return best_[1] if best_ is not None else None
                on = pick_from(sorted(N.pool.get(i, ())))
                used_global = False
                if on is None and want[0] != WM.MK_END:
                    on = pick_from(N.all_by_kind(want[0]))
                    used_global = on is not None
                if on is not None:
                    if used_global:
                        base_m = top[i][0]
                        if i in N.CAN and base_m not in N.CAN[i]:
                            base_m = next((c_ for c_ in sorted(N.CAN[i]) if c_ not in (0, 0xFFFF)), base_m)
                        slots[i] = [base_m, f2, f3, f4]
                        txt[i] = "%s@%d/%d" % (x["id"], base_m, on)
                        x["use"][on] += 1
                        why[i] = "library"
                    else:
                        slots[i] = [on, f2, f3, f4]
                        if nm_plays(x, on):
                            why[i] = "twin"
                        else:
                            txt[i] = "%s@%d" % (x["id"], on)
                            x["use"][on] += 1
                            why[i] = "library"
                    rd = rec_diff(m, on)
                    if rd: recs_out[i] = rd
                    if want[0] in (WM.MK_SUB, WM.MK_HOLD) and N.nm_rope_break(on) != x["rb"]:
                        cont_recs[i] = {"34": rb_patch_byte(on, x["rb"])}
                    continue

            # 3. Style fallback
            v, how = fallback(i)
            slots[i][0] = v
            why[i] = how

        # Slot 224 (Stage Taunt): perform main taunt on stage via a valid file 0x68 list-114 move (13000..13660, never 12990 NONE)
        stage_m, stage_why = None, None
        for ts in (228, 227, 229, 230, 226):
            ts_own = why.get(ts) in ("twin", "library")
            if txt[ts] is None and slots[ts][0] in N.stage_taunt_set:
                stage_m, stage_why = slots[ts][0], ("twin" if ts_own else "common")
                break
            b_att = None
            if txt[ts] is not None:
                vb = int(txt[ts].split(":")[1].split("@")[0])
                if 0 <= vb < len(V1) and V1[vb] > 0:
                    d_att = VF(V1[vb] + VPW2_ANIM_BASE)
                    if d_att is not None and len(d_att) > 8: b_att = d_att[1:]
            else:
                mb = N.move_bodies(slots[ts][0])
                if mb: b_att = mb[0]
            if b_att is not None and b_att in N.stage_by_body:
                stage_m, stage_why = N.stage_by_body[b_att], ("twin" if ts_own else "common")
                break
        if stage_m is None and 224 in active_lay and 224 in vp_at and vp_at[224][0] not in (0, 0xFFFF):
            vm224 = vp_at[224][0]
            c224 = [x for x in nm_move(vm224) if x in N.stage_taunt_set]
            if c224:
                stage_m, stage_why = c224[0], "twin"
            elif 0 <= vm224 < len(V1) and V1[vm224] > 0:
                d224 = VF(V1[vm224] + VPW2_ANIM_BASE)
                if d224 is not None and len(d224) > 8 and d224[1:] in N.stage_by_body:
                    stage_m, stage_why = N.stage_by_body[d224[1:]], "twin"
        if stage_m is None:
            for o in rank:
                v = N.unpacked(o)[0][224][0]
                if v in N.stage_taunt_set and not st.specific(o, 224, v):
                    stage_m, stage_why = v, "style"
                    break
        if stage_m is None:
            n224 = collections.Counter()
            for o in st.roster:
                if st.rec[o][0] != WM.MAN: continue
                v = N.unpacked(o)[0][224][0]
                if v in N.stage_taunt_set and not st.specific(o, 224, v): n224[v] += 1
            best_m, best_n = None, 0
            for m_ in sorted(n224):
                if n224[m_] > best_n: best_m, best_n = m_, n224[m_]
            stage_m = best_m if best_m is not None else N.stage_taunts[0]
            stage_why = "common"
        slots[224][0] = stage_m
        why[224] = stage_why

        # Abilities: WM2000/VPW2 50 -> No Mercy 55, keeping VPW2's stance (ab[1]) and checking round-trip
        ab = list(rab)
        for j in range(31): ab[j] = wab[j]
        ab[18] = 3; ab[19] = 0
        for j in range(31, 39): ab[j] = 0
        for dst, src in AMAP: ab[dst] = wab[src]
        ab[41] = 0; ab[48] = 0
        ab[0] = rab[0]; ab[2] = rab[2]  # keep ab[1] = wab[1] (VPW2's own stance!)

        # Pack moveset + round-trip check abilities & slots (revenge/wt pack_plain)
        fixed = [tuple(s) if (i not in N.CAN or s[0] in N.CAN[i]) else (top[i][0],) + tuple(s[1:]) for i, s in enumerate(slots)]
        for _ in range(4):
            packed = N.pack(fixed, ab)
            back, bab = N.unpack(packed)
            bad_s = [i for i in range(292) if tuple(back[i]) != tuple(fixed[i])]
            bad_a = [j for j in range(55) if bab[j] != ab[j]]
            if not bad_s and not bad_a: break
            for i in bad_s: fixed[i] = tuple(top[i])
            for j in bad_a: ab[j] = rab[j]
        final = [list(x) for x in back]
        # Keep placed head moves in moves.json (slots[i]) while packed hex has `packed`
        for i in range(292):
            if i not in N.derived_entries:
                final[i] = list(slots[i])

        # Derived entries (grapple variants e + k): RC-12 exact MoveKind carrier lookup (pool step -> global via RT-1)
        for e_head, steps in nm_steps.items():
            if e_head not in active_lay or e_head not in vp_at: continue
            m = vp_at[e_head][0]
            v = final[e_head][0]
            if m in (0, 0xFFFF) or v in (0, 0xFFFF): continue
            wsteps = {k: st_ for _, k, st_ in vp_steps.get(VPW2_SLOT_INV.get(e_head, e_head), ())}
            for d, k, st_ in steps:
                if k not in wsteps: continue
                nv = v + st_ * k
                wv = m + wsteps[k] * k
                if not (0 <= wv < len(V1) and V1[wv] > 0): continue
                x = lib_move(wv)
                if x is None: continue
                want = (x["sh0"], x["sh1"])
                B = (pk(x["cont"][0]), pk(x["cont"][1])) if x["cont"] else None
                A, D = pk(x["fa"]), pk(x["fd"])
                nv_ok = (0 <= nv < len(NM1) and NM1[nv] > 0 and nm_rec(nv) is not None and
                         nm_shape(nv) == want and (B is None or cfit(nv, B, want[0]) is not None))
                on = nv if nv_ok else None
                if on is None:
                    best_d = None
                    for b_cand in sorted(N.pool.get(e_head, ())):
                        s_cand = b_cand + st_ * k
                        if not (0 <= s_cand < len(NM1) and NM1[s_cand] > 0 and nm_rec(s_cand)): continue
                        if nm_shape(s_cand) != want: continue
                        if B is not None:
                            cd = cfit(s_cand, B, want[0])
                            if cd is None: continue
                            pose_pen = cd
                        else:
                            mk = N.move_keys(s_cand)
                            if not mk: continue
                            pose_pen = (ML.key_dist(A[0], mk[0][0]) + ML.key_dist(D[0], mk[1][0]) +
                                        ML.key_dist(A[-1], mk[0][-1]) + ML.key_dist(D[-1], mk[1][-1]))
                        rb_pen = 1 if (want[0] in (WM.MK_SUB, WM.MK_HOLD) and N.nm_rope_break(s_cand) != x["rb"]) else 0
                        sc = (same_steps(m - m % 10, b_cand), -rb_pen, 1 if (e_head in N.CAN and b_cand in N.CAN[e_head]) else 0, -pose_pen, -s_cand)
                        if best_d is None or sc > best_d[0]:
                            best_d = (sc, s_cand)
                    if best_d is not None:
                        on = best_d[1]
                if on is None and want[0] != WM.MK_END:
                    best_g = None
                    for s_cand in N.all_by_kind(want[0]):
                        if not (0 <= s_cand < len(NM1) and NM1[s_cand] > 0 and nm_rec(s_cand)): continue
                        if nm_shape(s_cand) != want: continue
                        cd = cfit(s_cand, B, want[0])
                        if cd is None: continue
                        rb_pen = 1 if (want[0] in (WM.MK_SUB, WM.MK_HOLD) and N.nm_rope_break(s_cand) != x["rb"]) else 0
                        sc = (-rb_pen, -cd, -s_cand)
                        if best_g is None or sc > best_g[0]:
                            best_g = (sc, s_cand)
                    if best_g is not None:
                        on = best_g[1]
                if on is None: continue
                final[d][0] = on
                if on != nv or not nm_plays(x, on):
                    txt[d] = "%s@%d" % (x["id"], on)
                    x["use"][on] += 1
                    why[d] = "library"
                rd = rec_diff(wv, on)
                if rd: recs_out[d] = rd
                if want[0] in (WM.MK_SUB, WM.MK_HOLD) and N.nm_rope_break(on) != x["rb"]:
                    cont_recs[d] = {"34": rb_patch_byte(on, x["rb"])}

        # Winning taunt (slot 235): a turnbuckle-only taunt -> his standing taunt (fixes2.py win_pose)
        win = None
        w_m = int(txt[235].split("@")[1]) if txt[235] else final[235][0]
        if N.taunt_slots.get(w_m) == {232}:
            for s in (228, 229, 230):
                if txt[s] is not None or final[s][0] not in (0, 0xFFFF):
                    win = (txt[235] or final[235][0], txt[s] or final[s][0])
                    final[235][0] = final[s][0]; txt[235] = txt[s]
                    break

        cnt = collections.Counter(why.values())
        own = cnt["twin"] + cnt["library"]
        if own == 0:
            raise SystemExit("vpw2moves: %s has no move of his own" % e["sid"])
        about = ("his moveset, slot by slot, from Virtual Pro Wrestling 2's (tools\\romimport\\vpw2moves.py): "
                 "[move, flag, flag, flag] per slot 0-291 -- %d slots play his own Virtual Pro Wrestling 2 move "
                 "(%d exact No Mercy twins, %d in movelib_vpw2.bin as \"vpw2:<move>@<No Mercy move>\"), "
                 "%d style fallbacks, %d taunt fallbacks, %d generic; nearest No Mercy style ordinal %d; "
                 "\"records\": Virtual Pro Wrestling 2's own record values where they differ") % (
            own, cnt["twin"], cnt["library"], cnt["style"], cnt["common"], cnt["generic"], rank[0])
        if win:
            about += "; winning taunt (slot 235) %s, a turnbuckle taunt, made his standing taunt %s" % win
        mj = dict(about=about, slots=[[txt[s] if txt[s] else final[s][0]] + final[s][1:] for s in range(292)], abilities=bab)
        if recs_out or cont_recs:
            ro = {str(k): recs_out[k] for k in sorted(recs_out)}
            for k in sorted(cont_recs):
                ro["c%d" % k] = cont_recs[k]
            mj["records"] = ro
        out[e["sid"]] = dict(
            moves_json=json.dumps(mj),
            moveset=packed.hex(),
            abilities=bab,
            nearest=rank[0],
            counts=dict(own=own, twin=cnt["twin"], library=cnt["library"],
                        style=cnt["style"], common=cnt["common"], generic=cnt["generic"],
                        empty=cnt["empty"], engine=cnt["engine"], nearest=cnt["nearest"]),
        )

    # Finalize library rows: keep only rows actually used, assign base = most common @on, add double-team 3rd role (NMLIBX01)
    used_rows = [x for x in lib_rows if x["use"]]
    for x in used_rows:
        x["base"] = x["use"].most_common(1)[0][0]
        dt = any(x["base"] in N.CAN.get(s, ()) for s in (163, 164, 165))
        if dt and AN.ok(x["fa"] + 2):
            # Only add 3rd role when the base No Mercy move also has a 3rd role animation
            nm_b = x["base"]
            if 0 <= nm_b < len(NM1) and NM1[nm_b] > 0 and NF(NM1[nm_b] + 0x3322 + 2) is not None:
                x["fx"] = [x["fa"] + 2]

    lib = ML.library_bytes(used_rows, AN)
    return lib, used_rows, out


if __name__ == "__main__":
    args = sys.argv[1:]
    outd = args[0]
    only = set(args[1].split(",")) if len(args) > 1 else None
    r = build(only=only)
    if r is None: sys.exit("no vpw2 ROM (or no No Mercy ROM): nothing made")
    lib, rows, men = r
    os.makedirs(outd, exist_ok=True)
    open(os.path.join(outd, "movelib_vpw2.bin"), "wb").write(lib)
    rep = []
    for sid, m in men.items():
        d = os.path.join(outd, sid); os.makedirs(d, exist_ok=True)
        open(os.path.join(d, "moves.json"), "w", encoding="utf-8", newline="\n").write(m["moves_json"])
        open(os.path.join(d, "moveset.json"), "w", encoding="utf-8", newline="\n").write(
            json.dumps(dict(moveset=m["moveset"], abilities=m["abilities"], counts=m["counts"]), indent=1))
        c = m["counts"]
        rep.append("%-26s own %3d (twin %3d, lib %3d)  fallback: style %3d, taunt %2d, gen %2d  empty %3d  nearest %2d" % (
            sid, c["own"], c["twin"], c["library"], c["style"], c["common"], c["generic"], c["empty"], m["nearest"]))
    rep.append("library: %d moves, %d bytes, md5 %s" % (len(rows), len(lib), hashlib.md5(lib).hexdigest()))
    open(os.path.join(outd, "report.txt"), "w", newline="\n").write("\n".join(rep) + "\n")
    print("\n".join(rep[-10:]))
