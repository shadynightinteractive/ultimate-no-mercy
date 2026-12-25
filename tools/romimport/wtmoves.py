"""wtmoves.py (worldtour, 2026-12-01): every World Tour man's moveset as his folder has it (moves.json, wrestler.json
"moveset"), and the library of World Tour's moves they name (content\\movelib_worldtour.bin). The C++ twin: exe
src\\romimport\\ri_wtmoves.cpp.

    python wtmoves.py <out folder> [sid,sid,...]
        -> <out>\\movelib_worldtour.bin, <out>\\<sid>\\moves.json, <out>\\<sid>\\moveset.json ({"moveset", "abilities",
           "counts"}), <out>\\report.txt

Only the ROMs (World Tour, No Mercy) and our data: handlers\\worldtour\\moves.json (addresses, rules), nm_slots.json (each No
Mercy slot's World Tour place), handlers\\revenge\\nm_band_abilities.json (No Mercy's neutral abilities by weight band), and
loadmaps\\van_sel.json (No Mercy's RAM image at its select screen, made from the ROM: its moveset code and tables).

A No Mercy slot, the Revenge handler's rules (fixes2.py own_slots, format 6 -- the style fallback) on World Tour's data:
  (1) his own World Tour move at the slot's place (nm_slots.json): a pair -> the library move "worldtour:<attacker>_<defender>"
      (its hold's 8 files when his slot record goes on to one, its further roles when the place's run has them), played on
      "@<No Mercy move>": the No Mercy move of the slot's lists whose two animations are the pair's twins where one exists
      (the coordinator's rule, 12-01), else the move rule (3) gives the slot -- on a derived entry (a grapple's variant e + k)
      the move the game derives there from entry e's (revlib.py man_steps); a single animation (a strike, a taunt) -> the No Mercy move of the
      slot's lists whose first animation is his, byte for byte;
  (2) else another move of his own that fits the slot: a No Mercy move of the slot's lists whose first animation is one of
      his, byte for byte -- in a grapple, ground or taunt slot only where No Mercy's roster holds it at that slot, or (a
      move no roster man holds) whose start is within 8,000 of a roster move there (fixes2.py's fit test);
  (3) else the move the No Mercy man nearest his style holds there, never one specific to one man (fixes2.py style_rank /
      specific: his style = the roster moves whose animation is one of his); a taunt slot: the taunt most of No Mercy's
      men of his group hold there; none: the game's generic move there.
A strong grapple slot (a base of the game's derived groups) played on No Mercy's 960-969, the slam a man struggles through,
plays his own pair at the slot's place on the Back Body Flip (16250) -- Revenge's rule (fixes2.py no_struggle) -- and its
variants then on the moves the game derives from it (16252, 16254). Each slot's flags are those of the No Mercy man nearest his style; his abilities No Mercy's neutral ones for his weight
band (nm_band_abilities.json); his moveset packed by No Mercy's own code (a slot the packing can't say takes that man's).
A move goes on as it does in World Tour (Revenge's rule, then 12-02 the carries): his hold (its 8-file block) only on a No Mercy
move whose continuation is a hold starting where his loop starts; his carry (slot record & 0x3000: the lift, the walk to the
ropes or a corner, the drop -- its block's 4 files) only on a No Mercy carry of the same kind (record & 0x1800); a move that ends
on a move that ends.
No man ships with only fallback moves: the run stops if one has no move of his own."""
import collections, json, math, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from roms import Roms, SRC
import images, make_data, movelib_wt as ML
sys.path.insert(0, os.path.join(SRC, "rig", "harness"))
from mipsemu import Emu
sys.path.insert(0, os.path.join(SRC, "tools", "handlers"))
from handlers.worldtour import game as WG

WTD = os.path.join(SRC, "tools", "handlers", "handlers", "worldtour")
BANDS = os.path.join(SRC, "tools", "handlers", "handlers", "revenge", "nm_band_abilities.json")
VAN_SEL = os.path.join(HERE, "loadmaps", "van_sel.json")
BUF_M, BUF_P, BUF_S, BUF_A = 0x80780000, 0x80780100, 0x80781000, 0x80782000
VAN_UNPACK, VAN_PACK = 0x80005EFC, 0x80005EC0
START_FITS = 8000                     # (gen/revanims.py rev_block's bound: fixes2.py)
NM_LADY_STANCE = 4                    # (fixes2.py: an imported woman stands as No Mercy's non-wrestling women)
STRUGGLE = range(960, 970)            # (fixes2.py no_struggle: No Mercy's slam a man struggles through, and its later steps)
CARRIER = 16250                       # (fixes2.py no_struggle: No Mercy's Back Body Flip, a slam that ends)
SLAM_ABOUT = ("; %d strong grapple slots that had No Mercy's 960, the slam a man struggles through, play his own %s "
              "pair there on the Back Body Flip (16250), a slam that ends, and their variants on its own (16252, 16254) -- "
              "Revenge's rule (fixes2.no_struggle)")
GOES_ON = 0x1E00                      # (a move record's word +0x20 & 0x1E00: the move goes on to a continuation entry -- a hold,
                                      #  a submission, a pin; mod NOTES.md, gen/revanims.py nm_flags)
HOLD_FIT = 8000                       # (gen/revanims.py hold_end's bound: a pair ends where a continuation begins)
WT_CARRY, WT_CORNER = 0x3000, 0x2000  # (World Tour's slot record flags, +0x398: & 0x3000 a carry)
NM_ROPE, NM_CORNER = 0x800, 0x1000    # (No Mercy's move record +0x20: & 0x1800 a carry)
CARRY_FILES = 4                       # (a carry's block: the loop's pair and the drop's)
MK_END, MK_PIN, MK_SUB, MK_HOLD, MK_CARRY_ROPE, MK_CARRY_CORNER = 0, 1, 2, 3, 4, 5
def carry_kind(fl):
    """a No Mercy move record's carry (its +0x20 flags): NM_CORNER, NM_ROPE, or 0 (aim_move_carry: 0x1000 a corner)"""
    return NM_CORNER if fl & NM_CORNER else NM_ROPE if fl & NM_ROPE else 0
KEY = 0x62                            # (an animation's key: 0x62 bytes, after its 4-byte header)
ENDS_ABOUT = ("; %d slots played on another No Mercy move of the slot's lists so the move ends as his %s move does: his "
              "hold on a move whose continuation starts where his hold's loop starts, a move that ends on the move that ends "
              "nearest it by pose -- Revenge's rule (mod NOTES.md: a made-over move's continuation and its ending stand-in)")
MAN, WOMAN, STAFF = "man", "woman", "staff"
def keys(d): return [d[4 + KEY * i:4 + KEY * (i + 1)] for i in range((len(d) - 4) // KEY)]
num = ML.num

def is_taunt(s): return 224 <= s < 236
def band_of(lbs, woman):
    if woman: return "woman"
    if lbs is None: return "heavy"
    return "light" if lbs < 231 else ("super" if lbs >= 400 else "heavy")

class NoMercy:
    """No Mercy at its select screen (ROM-only image): its moveset code, slot lists, roster movesets, move animations"""
    def __init__(self, R):
        self.N = R.files("nomercy"); nrom = R.rom("nomercy")
        img = bytearray(images.build(json.load(open(VAN_SEL)), R))
        make_data.EXTRA["van_sel"](img, R)                              # (its movesets and records: ri_images make_image)
        struct.pack_into(">II", img, 0x5EFC, 0x27BDFFE0, 0xAFB00010)     # (as ri_revmoves: the rig's hook out of the unpack)
        self.E = E = Emu(bytes(img))
        sx = lambda v: v - 0x10000 if v & 0x8000 else v
        layout, p = [], E.r32(0x800442DC)
        while sx(E.r16(p)) != -1:
            layout.append((sx(E.r16(p)), [sx(E.r16(p + 2 + 2 * i)) for i in range(4)])); p += 10
        ncat = max(c for _, cs in layout for c in cs) + 1
        vals = []
        for c in range(ncat):
            w = sx(E.r16(0x800442E4 + 2 * c)); tb = E.r32(0x80045500 + 4 * c)
            vals.append([E.r16(tb + 2 * k) for k in range(1 << w)])
        self.CAN, self.lists = {}, {}
        for s, cs in layout:
            self.CAN[s] = set(v for c in cs for v in vals[c])
            self.lists[s] = set(c for c in cs if c != 0)
        vm = E.r32(0x80047E94)
        self.sets = [None if o == 14 else E.rbytes(vm + o * 0xD8, 0xD8) for o in range(84)]
        self.cache = {}
        f1 = self.N(0x1F0)
        self.NM1 = [struct.unpack_from(">h", f1, o)[0] for o in range(0, len(f1) - 1, 2)]
        self.pool = {}
        for s in range(292):
            if s in self.CAN: p_ = set(v for v in self.CAN[s] if v not in (0, 0xFFFF))
            else: p_ = set(self.unpacked(o)[0][s][0] for o in range(84) if self.sets[o]) - {0, 0xFFFF}
            self.pool[s] = p_
        at = nrom.find(b"".join(struct.pack(">hhh", e, -4, 2) for e in (5, 10, 15)))
        self.derived = []
        while True:
            e, to, st = struct.unpack_from(">hhh", nrom, at)
            if e == -1: break
            if to <= 0: self.derived.append((e, max(1, -to), st))
            at += 6
        self.derived_entries = set(e + k for e, n, st in self.derived for k in range(1, n + 1))
        self.derived_parent = {}
        for e, n, st in self.derived:
            for k in range(1, n + 1):
                self.derived_parent[e + k] = (e, k, st)
        self._all_by_kind = None
        self.taunt_slots = collections.defaultdict(set)
        for o in range(84):
            if not self.sets[o]: continue
            for k in range(224, 236):
                m = self.unpacked(o)[0][k][0]
                if m not in (0, 0xFFFF): self.taunt_slots[m].add(k)
        # Exact file 0x68 move lists for entrance slots (read dynamically from ROM; avoids van_sel power-of-2 table overruns)
        l114_nz = [m for m in self.f68_list(114) if m not in (0, 0xFFFF)]
        self.stage_taunts = l114_nz[1:]          # skip 12990 (NONE) -> 13000..13660
        self.stage_taunt_set = set(self.stage_taunts)
        self.stage_by_body = {}
        for m in self.stage_taunts:
            b = self.move_bodies(m)
            if b and b[0] is not None: self.stage_by_body.setdefault(b[0], m)
        self.walks = [m for m in self.f68_list(122) if m not in (0, 0xFFFF)]
        self.walk_set = set(self.walks)
        self.walk_man = self.walks[0]
        self.walk_woman = self.walks[-1]
        self.ring_taunts = sorted(set(m for m in self.f68_list(115) + self.f68_list(73) if m not in (0, 0xFFFF)))
        self.ring_taunt_set = set(self.ring_taunts)
        self.ring_by_body = {}
        for m in self.ring_taunts:
            b = self.move_bodies(m)
            if b and b[0] is not None: self.ring_by_body.setdefault(b[0], m)
    def f68_list(self, idx):
        f = self.N(0x68)
        n = struct.unpack_from(">H", f, 0)[0]
        if idx < 0 or idx >= n: return []
        off, cnt = struct.unpack_from(">HH", f, 2 + 4 * idx)
        hdr = 2 + 4 * n
        return [struct.unpack_from(">H", f, hdr + 2 * (off + k))[0] for k in range(cnt)]
    def unpack(self, packed):
        E = self.E
        E.wbytes(BUF_M, packed[:0xB8]); E.wbytes(BUF_P, packed[0xB8:0xD8])
        E.wbytes(BUF_S, bytes(0x800)); E.wbytes(BUF_A, bytes(0x80))
        E.call(VAN_UNPACK, [BUF_M, BUF_S, BUF_P, BUF_A])
        slots = [(E.r16(BUF_S + 6 * i), E.r8(BUF_S + 6 * i + 2), E.r8(BUF_S + 6 * i + 3), E.r8(BUF_S + 6 * i + 4)) for i in range(292)]
        ab = [struct.unpack(">h", E.rbytes(BUF_A + 2 * i, 2))[0] for i in range(55)]
        return slots, ab
    def pack(self, slots, ab):
        E = self.E
        E.wbytes(BUF_S, bytes(0x800)); E.wbytes(BUF_A, bytes(0x80)); E.wbytes(BUF_M, bytes(0xB8)); E.wbytes(BUF_P, bytes(0x20))
        for i, (m, f2, f3, f4) in enumerate(slots):
            E.w16(BUF_S + 6 * i, m); E.w8(BUF_S + 6 * i + 2, f2); E.w8(BUF_S + 6 * i + 3, f3); E.w8(BUF_S + 6 * i + 4, f4)
        for i, a in enumerate(ab): E.w16(BUF_A + 2 * i, a & 0xFFFF)
        E.call(VAN_PACK, [BUF_S, BUF_M, BUF_A, BUF_P])
        return E.rbytes(BUF_M, 0xB8) + E.rbytes(BUF_P, 0x20)
    def unpacked(self, o):
        if o not in self.cache: self.cache[o] = self.unpack(self.sets[o])
        return self.cache[o]
    def body(self, f):
        d = self.N(f)
        return d[1:] if d is not None and len(d) > 8 else None
    def move_bodies(self, m):
        """move m's attacker and defender animations past byte 0, or None"""
        if not 0 <= m < len(self.NM1) or self.NM1[m] <= 0: return None
        return self.body(self.NM1[m] + 0x3322), self.body(self.NM1[m] + 0x3323)
    def has_record(self, m): return 0 <= m and 2 * m + 2 <= len(self.N(0x1F1))
    def flags(self, m):
        """move m's record word +0x20 (& GOES_ON: it goes on to a continuation entry); 0 for no record"""
        if not self.has_record(m): return 0
        ri = struct.unpack_from(">h", self.N(0x1F1), 2 * m)[0]
        return struct.unpack_from(">I", self.N(0x1EF), 36 * ri + 0x20)[0] if ri >= 0 else 0
    def stage_link(self, m):
        """move m's record +4 (s16: the moveset entry it chains into when it ends; 0 for none)"""
        if not self.has_record(m): return 0
        ri = struct.unpack_from(">h", self.N(0x1F1), 2 * m)[0]
        return struct.unpack_from(">h", self.N(0x1EF), 36 * ri + 4)[0] if ri >= 0 else 0
    def nm_kind(self, m):
        """exact 6-way MoveKind of No Mercy move m"""
        fl = self.flags(m)
        if fl & 0x1000: return MK_CARRY_CORNER
        if fl & 0x0800: return MK_CARRY_ROPE
        if fl & 0x0200: return MK_PIN
        if fl & 0x0400: return MK_SUB if (self.flags(m + 1) & 0x0080) else MK_HOLD
        return MK_END
    def nm_rope_break(self, m):
        return bool((self.flags(m) & 0x0400) and (self.flags(m + 1) & 0x0100))
    def all_by_kind(self, k):
        if self._all_by_kind is None:
            abk = {i: [] for i in range(6)}
            for m in range(len(self.NM1)):
                if self.NM1[m] <= 0 or not self.has_record(m): continue
                mk = self.nm_kind(m)
                if mk == MK_END:
                    if self.stage_link(m) == 0 and self.move_keys(m): abk[MK_END].append(m)
                else:
                    if self.move_keys(m + 1): abk[mk].append(m)
            self._all_by_kind = abk
        return self._all_by_kind[k]
    def move_keys(self, m):
        """move m's attacker and defender animations' keys, or None"""
        if not 0 <= m < len(self.NM1) or self.NM1[m] <= 0: return None
        a, d = self.N(self.NM1[m] + 0x3322), self.N(self.NM1[m] + 0x3323)
        return (keys(a), keys(d)) if a is not None and d is not None and len(a) > 4 + KEY and len(d) > 4 + KEY else None
    def pose_slot(self, m):
        ri = struct.unpack_from(">h", self.N(0x1F1), 2 * m)[0]
        r = self.N(0x1EF)[36 * ri:36 * ri + 36]
        return (r[0x0D] == 1 and r[0x0E] == 1 and r[0x0F] == 1) or r[0x18] != 0
    def start_dist(self, a, b):
        k0 = lambda f: self.N(f)[4:4 + 0x62]
        fa, fb = self.NM1[a] + 0x3322, self.NM1[b] + 0x3322
        return ML.key_dist(k0(fa), k0(fb)) + ML.key_dist(k0(fa + 1), k0(fb + 1))

class Style:
    """fixes2.py's style measure over No Mercy's roster (ordinals 1-64) and this import's men"""
    def __init__(self, N, feats_of_men):
        self.N = N
        E = N.E
        self.roster = [o for o in range(1, 65) if N.sets[o]]
        self.rec, self.holders, self.at_slot, self.has, self.U = {}, collections.defaultdict(set), collections.defaultdict(set), collections.defaultdict(set), set()
        for o in self.roster:
            p = E.r32(0x80047124 + 16 * o)
            g, w = E.r16(p) >> 8, E.r16(p + 8)
            lbs = 220 if w == 503 else 400 if w == 502 else w + 100
            self.rec[o] = (WOMAN if g in (7, 8) else STAFF if g == 9 else MAN, band_of(lbs, False))
            sl = N.unpacked(o)[0]
            for s in range(292):
                if s in N.derived_entries: continue
                m = sl[s][0]
                if m in (0, 0xFFFF): continue
                self.holders[m].add(o); self.at_slot[s].add(m)
                if not is_taunt(s): self.has[o].add(m); self.U.add(m)
        self.first = {}
        for m in self.U:
            b = N.move_bodies(m)
            if b and b[0] is not None: self.first[m] = b[0]
        df = collections.Counter()
        for o in self.roster:
            for m in self.has[o]: df[m] += 1
        for feats in feats_of_men:
            for m in feats: df[m] += 1
        n = len(self.roster) + len(feats_of_men)
        self.W2 = {m: int(math.floor(1000.0 * math.log(n / df[m]) + 0.5)) ** 2 for m in self.U}
        self.B = {o: sum(self.W2[m] for m in self.has[o]) for o in self.roster}
        self.special = set(s for s in range(292) if s not in N.derived_entries
                           and 2 * sum(N.unpacked(o)[0][s][1] != 0 for o in self.roster) > len(self.roster))
        self.caw = collections.defaultdict(collections.Counter)
        for o in range(65, 83):
            if N.sets[o]:
                sl = N.unpacked(o)[0]
                for s in range(292):
                    if s not in N.derived_entries: self.caw[s][sl[s][0]] += 1
    def feats(self, bodies):
        return set(m for m in self.U if self.first.get(m) in bodies)
    def rank(self, feats, group, band):
        import functools
        cs = []
        for o in self.roster:
            if self.rec[o][0] != group: continue
            A = sum(self.W2[m] for m in feats if m in self.has[o])
            cs.append((A, self.B[o], self.rec[o][1] == band, o))
        def cmp(x, y):
            a, b = x[0] * x[0] * y[1], y[0] * y[0] * x[1]
            if a != b: return -1 if a > b else 1
            if x[2] != y[2]: return -1 if x[2] else 1
            return -1 if x[3] < y[3] else 1
        return [c[3] for c in sorted(cs, key=functools.cmp_to_key(cmp))]
    def specific(self, o, s, m):
        h = self.holders.get(m)
        return not h or len(h) <= 1 or self.N.unpacked(o)[0][s][1] != 0 or s in self.special
    def common(self, s, men):
        n = collections.Counter()
        for o in men:
            m = self.N.unpacked(o)[0][s][0]
            if m in (0, 0xFFFF) or m not in self.N.pool[s] or self.specific(o, s, m): continue
            n[m] += 1
        best, bn = None, 0
        for m in sorted(n):
            if n[m] > bn: best, bn = m, n[m]
        return best
    def generic(self, s):
        N = self.N
        def best_of(n):
            b, bn = None, 0
            for m in sorted(n):
                if n[m] > bn: b, bn = m, n[m]
            return b
        if s in self.special:
            n = {m: k for m, k in self.caw[s].items() if m not in (0, 0xFFFF) and m in N.pool[s]}
            if n: return best_of(n)
        if s not in N.lists: return None
        n = collections.Counter()
        for x, lx in N.lists.items():
            if not (lx & N.lists[s]): continue
            for o in self.roster:
                m = N.unpacked(o)[0][x][0]
                if m in (0, 0xFFFF) or m not in N.pool[s] or self.specific(o, x, m): continue
                n[m] += 1
        return best_of(n) if n else None

class WorldTour:
    """1997-engine (World Tour / VPW64) men's movesets: base file, slot records, list"""
    def __init__(self, R, D, game="worldtour"):
        self.F = R.files(game); rom = R.rom(game)
        w = D[game]; self.w = w
        ovl = num(w["overlay_b_rom"]) - num(w["overlay_b_ram"])
        o32 = lambda a: struct.unpack_from(">I", rom, ovl + a)[0]
        o16 = lambda a: struct.unpack_from(">H", rom, ovl + a)[0]
        self.base = lambda group, row: o16(o32(num(w["moveset_table"]) + 4 * group) + 2 * (row - 1))
        n = w["slots"]
        t = [struct.unpack_from(">h", rom, ovl + num(w["code_to_list"]) + 2 * i)[0] for i in range(n)]
        self.t = t + [w["list_entries"]]
        self.lb, self.hb = num(w["list_base"]), w["hold_block_slot"]
        self.carry_mask = num(w.get("carry_mask", WT_CARRY))
        self.carry_corner = num(w.get("carry_corner", WT_CORNER))
        if game == "vpw64":
            self.m_pin, self.m_hold, self.m_sub, self.m_rb, self.m_cr, self.m_cc = 0x0100, 0x0200, 0x0040, 0x0080, 0x0400, 0x0800
        else:
            self.m_pin, self.m_hold, self.m_sub, self.m_rb, self.m_cr, self.m_cc = 0x0400, 0x0800, 0x0100, 0x0200, 0x1000, 0x2000
    def src_kind(self, fl):
        if fl & self.m_cc: return MK_CARRY_CORNER
        if fl & self.m_cr: return MK_CARRY_ROPE
        if fl & self.m_pin: return MK_PIN
        if fl & self.m_hold: return MK_SUB if (fl & self.m_sub) else MK_HOLD
        return MK_END
    def src_rb(self, fl): return bool((fl & self.m_hold) and (fl & self.m_rb))
    def run(self, w): return self.t[w + 1] - self.t[w]
    def man(self, e):
        f = self.base(e["group"], e["row"])
        L = struct.unpack(">%dH" % self.w["list_entries"], self.F(f + self.w["list_file_offset"])[:2 * self.w["list_entries"]])
        recs = self.F(f + self.w["records_file_offset"])
        return f, L, recs

def build(R=None, only=None, game="worldtour"):
    R = R or Roms()
    if R.files(game) is None or R.files("nomercy") is None: return None
    title = "Virtual Pro Wrestling 64" if game == "vpw64" else "World Tour"
    D = ML.data(game)
    N = NoMercy(R)
    WT = WorldTour(R, D, game=game)
    conv = ML.Conv(N.N, WT.F, D, game=game)
    nm_slots = {int(k): v for k, v in json.load(open(os.path.join(WTD, "nm_slots.json")))["slots"].items()}
    bands = json.load(open(BANDS))["bands"]
    if game == "vpw64":
        from handlers.vpw64 import game as VG
        roster = VG.roster(R.rom("vpw64"))
    else:
        roster = WG.roster(R.rom("worldtour"))
    # every man's list, his animations' bodies (World Tour file: its bytes past byte 0)
    wtf = lambda v: v + WT.lb
    men = []
    for e in roster:
        f, L, recs = WT.man(e)
        bodies = set()
        for v in L:
            d = WT.F(wtf(v)) if v else None
            if d is not None and len(d) > 8: bodies.add(d[1:])
        men.append((e, f, L, recs, bodies))
    # (the style measure's population: No Mercy's roster and all World Tour's men)
    st0 = Style(N, [])
    st = Style(N, [st0.feats(b) for _, _, _, _, b in men])
    twin_move = {}                          # (pair bodies -> No Mercy moves with those two animations, in move order)
    for m in range(len(N.NM1)):
        b = N.move_bodies(m)
        if b and b[0] is not None and b[1] is not None: twin_move.setdefault(b, []).append(m)
    rows, row_of, out = [], {}, {}
    for e, f, L, recs, bodies in men:
        if only and e["sid"] not in only: continue
        woman = e["woman"]
        group = WOMAN if woman else MAN
        lbs = e["weight"] + 100 if e["weight"] is not None else None
        band = band_of(lbs, woman)
        feats = st.feats(bodies)
        rank = st.rank(feats, group, band)
        if not rank: raise SystemExit("wtmoves: no No Mercy man of %s's group" % e["sid"])
        top = N.unpacked(rank[0])[0]
        def fallback(s, want_kind=None):
            """(3): the nearest man's move at s, specific to none; a taunt: his group's commonest; else the game's generic"""
            if want_kind is not None and not is_taunt(s):
                for o in rank:
                    v = N.unpacked(o)[0][s][0]
                    if v not in (0, 0xFFFF) and v in N.pool[s] and N.nm_kind(v) == want_kind and not st.specific(o, s, v):
                        return v, "style"
                for m in sorted(N.pool.get(s, ())):
                    if N.nm_kind(m) == want_kind: return m, "generic"
            if not is_taunt(s):
                for o in rank:
                    v = N.unpacked(o)[0][s][0]
                    if v not in (0, 0xFFFF) and v in N.pool[s] and not st.specific(o, s, v): return v, "style"
            else:
                v = st.common(s, [o for o in st.roster if st.rec[o][0] == group])
                if v is not None: return v, "common"
            if not is_taunt(s):
                v = st.generic(s)
                if v is not None: return v, "generic"
            return None, None
        def slot_want_kind(s):
            if s not in nm_slots: return None
            w = nm_slots[s][0]
            fl = struct.unpack_from(">I", recs, 24 * w + 16)[0] >> 8
            k = WT.src_kind(fl)
            return k if k != MK_END else None
        def own_pair(s):
            """his 1997-engine pair at s's place: (fa, fd, cont, fx, kind, rope_break) or None"""
            if s not in nm_slots: return None
            w, off = nm_slots[s][0], nm_slots[s][1]
            j, n = WT.t[w] + off, WT.run(w)
            if n < 2 or off + 2 > n or not L[j] or not L[j + 1]: return None
            fx = [wtf(v) for v in L[j + 2:WT.t[w] + n]] if off == 0 else []
            if any(v == WT.lb for v in fx): return None           # (a role the place has no animation for: not his move)
            h = struct.unpack_from(">I", recs, 24 * w + 8)[0] >> 26
            fl = struct.unpack_from(">I", recs, 24 * w + 16)[0] >> 8
            kind = WT.src_kind(fl)
            rb = WT.src_rb(fl)
            cont = None
            if kind != MK_END:                                     # (RC-1: read block 0 too, never `if h`)
                hs = WT.hb + h
                if hs < WT.w["slots"] and WT.run(hs) == 8:
                    if kind in (MK_CARRY_ROPE, MK_CARRY_CORNER):
                        if all(L[WT.t[hs] + k] for k in range(CARRY_FILES)):
                            cont = [wtf(L[WT.t[hs] + k]) for k in range(CARRY_FILES)]
                    elif kind in (MK_PIN, MK_SUB):
                        if all(L[WT.t[hs] + k] for k in range(8)):
                            cont = [wtf(L[WT.t[hs] + k]) for k in range(8)]
                    elif kind == MK_HOLD:                          # (RC-2: accept 4/6/8-file non-sub hold blocks, 102B dummy for NULLs)
                        if all(L[WT.t[hs] + k] for k in range(4)):
                            cont = [wtf(L[WT.t[hs] + k]) if L[WT.t[hs] + k] else (ML.DUMMY_BIT | wtf(L[WT.t[hs] + (k & 1)]))
                                    for k in range(8)]
                if cont is None:
                    kind, rb = MK_END, False
            return wtf(L[j]), wtf(L[j + 1]), cont, fx, kind, rb
        def own_single(s):
            """his single World Tour animation at s's place: the No Mercy move of the slot's lists whose first animation is it"""
            if s not in nm_slots: return None
            w, off = nm_slots[s][0], nm_slots[s][1]
            if WT.run(w) != 1 or not L[WT.t[w] + off]: return None
            d = WT.F(wtf(L[WT.t[w] + off]))
            if d is None or len(d) <= 8: return None
            cands = N.ring_taunts if s == 226 else sorted(N.pool[s])
            for m in cands:
                b = N.move_bodies(m)
                if b and b[0] == d[1:]: return m
            return None
        def own_other(s, m0):
            """(2): a move of the slot's lists whose first animation is one of his, that fits the slot"""
            if not is_taunt(s) and not N.has_record(m0): return None   # (a slot of a special move code: no fit test, none)
            test = is_taunt(s) or N.pose_slot(m0)
            cands = N.ring_taunts if s == 226 else sorted(N.pool[s])
            for m in cands:
                b = N.move_bodies(m)
                if not b or b[0] not in bodies: continue
                if test and m not in st.at_slot[s]:
                    if st.holders.get(m): continue
                    if not is_taunt(s) and min([N.start_dist(m, x) for x in sorted(st.at_slot[s]) if N.move_bodies(x)] or [START_FITS]) >= START_FITS: continue
                return m
            return None
        # the heads (the packed moveset's own slots)
        slots = [list(x) for x in top]
        why = {}
        ids = {}
        for s in range(292):
            if s in N.derived_entries: continue
            if s == 224: continue               # resolved after main taunt slots (228, 227, 229, 230, 226)
            if s == 225:                        # entrance walk: valid file 0x68 list-122 plain walk (never a library move)
                slots[225][0] = N.walk_woman if woman else N.walk_man
                why[225] = "common"
                continue
            m0 = top[s][0]
            if s == 226:                        # ring entrance taunt: strictly file 0x68 lists 115 + 73 (never a library move)
                m = own_single(226)
                if m is not None: slots[226][0] = m; why[226] = "own"; continue
                if m0 not in (0, 0xFFFF):
                    m = own_other(226, m0)
                    if m is not None: slots[226][0] = m; why[226] = "own (another place)"; continue
                v = st.common(226, [o for o in st.roster if st.rec[o][0] == group])
                if v not in N.ring_taunt_set:
                    v = next((N.unpacked(o)[0][226][0] for o in rank if N.unpacked(o)[0][226][0] in N.ring_taunt_set), N.ring_taunts[0])
                slots[226][0] = v; why[226] = "common"
                continue
            p = own_pair(s)
            if p:
                cand = twin_move.get((WT.F(p[0])[1:], WT.F(p[1])[1:]), [])
                at = next((m for m in cand if m in N.pool[s] and N.nm_kind(m) == p[4]), None)
                if at is None: at = next((m for m in cand if m in N.pool[s]), None)
                if at is None: at, _ = fallback(s, p[4])
                if at is not None:
                    ids[s] = (p, at, 0); why[s] = "own"
                    if at in N.pool[s]: slots[s][0] = at
                    else:
                        v, _ = fallback(s, p[4])
                        if v is not None: slots[s][0] = v
                    continue
            m = own_single(s)
            if m is not None: slots[s][0] = m; why[s] = "own"; continue
            if m0 in (0, 0xFFFF): why[s] = "empty"; continue
            m = own_other(s, m0)
            if m is not None: slots[s][0] = m; why[s] = "own (another place)"; continue
            v, how = fallback(s, slot_want_kind(s))
            if v is not None: slots[s][0] = v; why[s] = how
            else: why[s] = "nearest man's"
        # Slot 224 (Stage Taunt): perform main taunt on stage via a valid file 0x68 list-114 move (13000..13660, never 12990 NONE)
        stage_m, stage_why = None, None
        for ts in (228, 227, 229, 230, 226):
            ts_own = why.get(ts, "").startswith("own")
            if ts not in ids and slots[ts][0] in N.stage_taunt_set:
                stage_m, stage_why = slots[ts][0], ("own" if ts_own else "common")
                break
            if ts in ids:
                d_att = WT.F(ids[ts][0][0])
                b_att = d_att[1:] if d_att is not None and len(d_att) > 8 else None
            else:
                mb = N.move_bodies(slots[ts][0])
                b_att = mb[0] if mb else None
            if b_att is not None and b_att in N.stage_by_body:
                stage_m, stage_why = N.stage_by_body[b_att], ("own" if ts_own else "common")
                break
        if stage_m is None and 224 in nm_slots:
            w224, off224 = nm_slots[224][0], nm_slots[224][1]
            if WT.run(w224) == 1 and L[WT.t[w224] + off224]:
                d224 = WT.F(wtf(L[WT.t[w224] + off224]))
                if d224 is not None and len(d224) > 8 and d224[1:] in N.stage_by_body:
                    stage_m, stage_why = N.stage_by_body[d224[1:]], "own"
        if stage_m is None:
            for o in rank:
                v = N.unpacked(o)[0][224][0]
                if v in N.stage_taunt_set and not st.specific(o, 224, v):
                    stage_m, stage_why = v, "style"
                    break
        if stage_m is None:
            n224 = collections.Counter()
            for o in st.roster:
                if st.rec[o][0] != group: continue
                v = N.unpacked(o)[0][224][0]
                if v in N.stage_taunt_set and not st.specific(o, 224, v): n224[v] += 1
            best_m, best_n = None, 0
            for m_ in sorted(n224):
                if n224[m_] > best_n: best_m, best_n = m_, n224[m_]
            stage_m = best_m if best_m is not None else N.stage_taunts[0]
            stage_why = "common"
        slots[224][0] = stage_m
        why[224] = stage_why
        ab = list(bands[band]["abilities"])
        if band == "woman": ab[1] = NM_LADY_STANCE
        for k in range(31, 35): ab[k] = 0
        # packed (revenge game.py pack_plain: a slot the lists or the packing can't say takes the nearest man's entry)
        fixed = [tuple(s) if (i not in N.CAN or s[0] in N.CAN[i]) else (top[i][0],) + tuple(s[1:]) for i, s in enumerate(slots)]
        for _ in range(4):
            packed = N.pack(fixed, ab)
            back, bab = N.unpack(packed)
            bad = [i for i in range(292) if tuple(back[i]) != tuple(fixed[i])]
            if not bad: break
            for i in bad: fixed[i] = tuple(top[i])
        final = [list(x) for x in back]
        # the derived entries (a grapple's variants e + k, made by the game from entry e's move: + step x k)
        for e_, n_, st_ in N.derived:
            for k in range(1, n_ + 1):
                s = e_ + k
                p = own_pair(s)
                if not p or final[e_][0] in (0, 0xFFFF): continue
                at = final[e_][0] + st_ * k
                if not (0 <= at < len(N.NM1) and N.NM1[at] > 0): at = -1
                ids[s] = (p, at, 0); why[s] = "own"
        groups = {e_: (n_, st_) for e_, n_, st_ in N.derived}
        slams = []
        for s, (n_, st_) in groups.items():
            on = ids[s][1] if s in ids else final[s][0]
            if on not in STRUGGLE: continue
            p = own_pair(s)
            if not p or p[4] != MK_END: continue
            ids[s] = (p, CARRIER, 0); why[s] = "own"; slams.append(s)
            for k in range(1, n_ + 1):
                d = s + k
                if d not in ids: continue
                at = CARRIER + st_ * k
                ids[d] = (ids[d][0], at if (0 <= at < len(N.NM1) and N.NM1[at] > 0) else -1, 0)
        # Exact 6-way MoveKind carrier resolution (RC-3 / RC-10 / RT-1 / RT-3): never conflate PIN/SUB/HOLD/CARRY,
        # never drop p.cont due to replaced-continuation pose distance, and use global carriers (/in_place on heads)
        # when a slot's pool lacks a carrier of the exact kind.
        kc = {}
        def pk(f):
            if f not in kc: kc[f] = keys(conv(f)[0])
            return kc[f]
        def cscore(m, B, kind, rb):
            if N.nm_kind(m) != kind: return None
            nk = N.move_keys(m + 1)
            if not nk: return None
            rb_pen = 1 if (kind in (MK_SUB, MK_HOLD) and N.nm_rope_break(m) != rb) else 0
            return (rb_pen, ML.key_dist(B[0][0], nk[0][0]) + ML.key_dist(B[1][0], nk[1][0]), m)
        def slot_cands(s):
            if s not in N.derived_entries:
                return sorted(N.pool.get(s, ()))
            par = N.derived_parent.get(s)
            if not par: return []
            e_, k_, st_ = par
            return sorted({b + st_ * k_ for b in N.pool.get(e_, ())
                           if 0 <= b + st_ * k_ < len(N.NM1) and N.NM1[b + st_ * k_] > 0 and N.has_record(b + st_ * k_)})
        def ending(s, p, at):
            A, D = pk(p[0]), pk(p[1])
            kind, rb = p[4], p[5]
            is_head = s not in N.derived_entries
            cands = slot_cands(s)
            if kind != MK_END and p[2]:
                B = (pk(p[2][0]), pk(p[2][1]))
                if at >= 0 and (not is_head or at in N.pool.get(s, ())):
                    sc0 = cscore(at, B, kind, rb)
                    if sc0 is not None and sc0[0] == 0: return p, at, 0
                best = None
                for m in cands:
                    sc = cscore(m, B, kind, rb)
                    if sc is not None and (best is None or sc < best): best = sc
                if best is not None: return p, best[2], 0
                tw = twin_of(p)
                if tw:
                    best = None
                    for m in tw:
                        sc = cscore(m, B, kind, rb)
                        if sc is not None and (best is None or sc < best): best = sc
                    if best is not None:
                        return (p, final[s][0], best[2]) if is_head else (p, best[2], 0)
                best = None
                for m in N.all_by_kind(kind):
                    sc = cscore(m, B, kind, rb)
                    if sc is None: continue
                    mk = N.move_keys(m)
                    mdist = (ML.key_dist(A[0], mk[0][0]) + ML.key_dist(D[0], mk[1][0])) if mk else 0
                    sc2 = (sc[0], sc[1] + mdist, sc[2])
                    if best is None or sc2 < best: best = sc2
                if best is not None:
                    return (p, final[s][0], best[2]) if is_head else (p, best[2], 0)
                return None
            wt_link = 0
            if s in nm_slots and nm_slots[s][1] == 0:
                wt_link = struct.unpack_from(">I", recs, 24 * nm_slots[s][0] + 12)[0] & 0xFF
            bad_kind = at < 0 or not (0 <= at < len(N.NM1) and N.NM1[at] > 0) or N.nm_kind(at) != MK_END
            bad_link = wt_link == 0 and at >= 0 and N.stage_link(at) != 0
            if bad_kind or bad_link:
                def end_best(ms):
                    best = None
                    for m in ms:
                        if N.nm_kind(m) != MK_END or (wt_link == 0 and N.stage_link(m) != 0): continue
                        mk = N.move_keys(m)
                        if not mk: continue
                        d = (ML.key_dist(A[0], mk[0][0]) + ML.key_dist(D[0], mk[1][0]) + ML.key_dist(A[-1], mk[0][-1])
                             + ML.key_dist(D[-1], mk[1][-1]))
                        if best is None or (d, m) < best: best = (d, m)
                    return best
                b = end_best(cands)
                if b is not None: return p, b[1], 0
                b = end_best(N.all_by_kind(MK_END))
                if b is not None:
                    return (p, final[s][0], b[1]) if is_head else (p, b[1], 0)
                return None
            return p, at, 0
        changed_at, endings = {}, 0
        for s in sorted(ids):
            if s in N.derived_entries: continue
            p, at, _ip = ids[s]
            r = ending(s, p, at)
            if r is None: del ids[s]; why.pop(s, None); changed_at[s] = None; endings += 1; continue
            if r[1] != at or r[2] != 0 or r[0] != p: changed_at[s] = r[1]; endings += 1
            ids[s] = r
        for e_, n_, st_ in N.derived:
            for k in range(1, n_ + 1):
                d = e_ + k
                if d not in ids: continue
                p, at, _ip = ids[d]
                if e_ in changed_at:
                    at = changed_at[e_] + st_ * k if changed_at[e_] is not None else -1
                    if not (0 <= at < len(N.NM1) and N.NM1[at] > 0): at = -1
                r = ending(d, p, at)
                if r is None: del ids[d]; why.pop(d, None); continue
                ids[d] = r
        txt = [None] * 292
        recs_out = {}
        for s, (p, at, ip) in sorted(ids.items()):
            eff = ip if ip else at
            key = p[:2] + (tuple(p[2]) if p[2] else None, tuple(p[3]))
            if key not in row_of:
                base_id = "%s:%04x_%04x" % (game, p[0], p[1])
                k = sum(1 for r in rows if r["fa"] == p[0] and r["fd"] == p[1])
                rid = base_id if k == 0 else "%s~%d" % (base_id, k + 1)
                row_of[key] = len(rows)
                rows.append(dict(id=rid, base=eff, ground=0, fa=p[0], fd=p[1], cont=p[2], fx=p[3]))
            txt[s] = ("%s@%d/%d" % (rows[row_of[key]]["id"], at, ip)) if ip else ("%s@%d" % (rows[row_of[key]]["id"], at))
            if p[4] in (MK_SUB, MK_HOLD) and N.nm_rope_break(eff) != p[5]:
                f1 = N.flags(eff + 1)
                b22 = (f1 >> 8) & 0xFF
                b22 = (b22 | 1) if p[5] else (b22 & ~1)
                recs_out["c%d" % s] = {"34": b22}
        # (fixes2.py win_pose: a turnbuckle-only taunt in the winning slot 235 -> his standing taunt)
        win = None
        if txt[235] is None and N.taunt_slots.get(final[235][0]) == {232}:
            for s in (228, 229, 230):
                if txt[s] is not None or final[s][0] not in (0, 0xFFFF):
                    win = (final[235][0], txt[s] or final[s][0]); final[235][0] = final[s][0]; txt[235] = txt[s]; break
        cnt = collections.Counter(why.values())
        own = sum(v for k, v in cnt.items() if k.startswith("own"))
        if own == 0: raise SystemExit("wtmoves: %s has no move of his own" % e["sid"])
        about = ("his moveset, slot by slot, from %s's (tools\\romimport\\wtmoves.py): [move, flag, flag, flag] per slot "
                 "0-291 -- %d slots play his own %s move (%d of them the library's \"%s:<attacker file>_<defender "
                 "file>@<the No Mercy move it is played on>\"), %d where no move of his fits have the move of the No Mercy man "
                 "nearest his style there, %d taunt slots the taunt most of No Mercy's men of his group hold there, %d the "
                 "game's generic move -- never a move only one No Mercy man has, nor a man's special; flags those of the No "
                 "Mercy man nearest his style (ordinal %d); abilities No Mercy's neutral ones for the %s band (handlers\\revenge\\"
                 "nm_band_abilities.json)") % (title, own, title, len(ids), game, cnt["style"], cnt["common"], cnt["generic"], rank[0], band)
        if slams: about += SLAM_ABOUT % (len(slams), title)
        if endings: about += ENDS_ABOUT % (endings, title)
        if win: about += "; winning taunt (slot 235) %s, a turnbuckle taunt, made his standing taunt %s" % win
        mj = dict(about=about, slots=[[txt[s] if txt[s] else final[s][0]] + final[s][1:] for s in range(292)], abilities=bab)
        if recs_out: mj["records"] = recs_out
        out[e["sid"]] = dict(moves_json=json.dumps(mj), moveset=packed.hex(), abilities=bab, nearest=rank[0],
                             counts=dict(own=own, library=len(ids), style=cnt["style"], common=cnt["common"], generic=cnt["generic"],
                                         empty=cnt["empty"], nearest=cnt["nearest man's"]))
    lib = ML.library_bytes(rows, conv)
    return lib, rows, out

if __name__ == "__main__":
    import hashlib
    args = sys.argv[1:]
    game = "worldtour"
    if "--game" in args:
        gi = args.index("--game")
        game = args[gi + 1]
        args = args[:gi] + args[gi + 2:]
    outd = args[0]
    only = set(args[1].split(",")) if len(args) > 1 else None
    r = build(only=only, game=game)
    if r is None: sys.exit("no %s ROM (or no No Mercy ROM): nothing made" % game)
    lib, rows, men = r
    os.makedirs(outd, exist_ok=True)
    open(os.path.join(outd, "movelib_%s.bin" % game), "wb").write(lib)
    rep = []
    for sid, m in men.items():
        d = os.path.join(outd, sid); os.makedirs(d, exist_ok=True)
        open(os.path.join(d, "moves.json"), "w", encoding="utf-8", newline="\n").write(m["moves_json"])
        open(os.path.join(d, "moveset.json"), "w", encoding="utf-8", newline="\n").write(json.dumps(dict(moveset=m["moveset"], abilities=m["abilities"], counts=m["counts"]), indent=1))
        c = m["counts"]
        rep.append("%-26s own %3d (library %3d)  fallback: style %3d, taunt %2d, generic %2d  empty %3d  nearest man %d" % (
            sid, c["own"], c["library"], c["style"], c["common"], c["generic"], c["empty"], m["nearest"]))
    rep.append("library: %d moves, %d bytes, md5 %s" % (len(rows), len(lib), hashlib.md5(lib).hexdigest()))
    open(os.path.join(outd, "report.txt"), "w", newline="\n").write("\n".join(rep) + "\n")
    print("\n".join(rep))
