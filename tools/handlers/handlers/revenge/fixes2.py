"""The Revenge handler's 2026-11-14 fixes (revfix), for the never-ported Superstars (aki_import.py --all and --refresh):

  skipped(code)       Revenge records that are another man (skip.json: Jackreen and Sister Sherri are Sting in Revenge itself).
  photo(folder)       his select photo RENDERED from his model as his folder has it (tools\\romrender: decision A,
                      romrender 2026-11-18). Before: a crop of Revenge's own Costume Change screen (an emulator screenshot,
                      rig\\cc_all.py), and before that a scale of one of his model's pictures ("his face picture").
  own_slots(...)      the slots that still had the reference's move (The Rock's, Kane's for the big men) after the handler's
                      mapping -- port_rev_moveset keeps the reference's where its vote finds no move, and revlib.py leaves
                      strikes the reference's (a strike is one animation, the library holds pairs) -- given the move of the
                      slot's kind (the moves No Mercy's men hold there: revmoves.slot_pool) whose animation is, byte for byte,
                      one of his own Revenge animations: his Revenge move, which No Mercy has too. The Rock's Rock Punch (188)
                      and Rock Stomps (213 / 214) were what every one of them threw.
                      (stylefb, 2026-11-30: format 6) where no move of his fits, the move of the No Mercy man nearest his
                      style -- never a move specific to another wrestler (style_rank, specific); his taunts his own.
"""
import collections, json, math, os, struct, sys
from .. import DEV, RIG
HERE = os.path.dirname(os.path.abspath(__file__))

def skip_list():
    return {int(k, 16): v for k, v in json.load(open(os.path.join(HERE, "skip.json"), encoding="utf-8"))["codes"].items()}

def skipped(code):
    """the reason he gets no folder, or None"""
    v = skip_list().get(code)
    return None if v is None else "%s: Revenge shows %s" % (v["name"], v["shows"])

# ---- the photo ------------------------------------------------------------------------------------------------------------

def photo(folder):
    """(photo.bin bytes, how): his photo RENDERED from his model as his folder has it (tools\romrender, decision A,
    romrender 2026-11-18 -- was a crop of Revenge's Costume Change screen, rig\cc_all.py), or (None, why not)"""
    from ..aki import photo as PH
    return PH.photo_rendered(folder)

# ---- his own moves where the reference's were left -----------------------------------------------------------------------
_ctx = {}
def _context():
    if not _ctx:
        sys.path.insert(0, os.path.join(DEV, "mod", "gen"))
        sys.path.insert(0, os.path.dirname(os.path.dirname(HERE)))     # (tools\handlers: revlib.py)
        import revlib as RL
        RM, K = RL.RM, RL.K
        pool = RM.slot_pool(K.CAN)
        first = {}
        for s, ms in pool.items():
            for m in ms:
                if 0 <= m < len(RM.NM1) and RM.NM1[m] > 0: first[m] = RM.nmhash(RM.NM1[m] + 0x3322)
        derived = set()
        for e, n, st in RL.derived_table():
            for k in range(1, n + 1): derived.add(e + k)
        groups = {e: [e + k for k in range(1, n + 1)] for e, n, st in RL.derived_table()}
        _ctx.update(RL=RL, RM=RM, K=K, t=RL.tables(), pool=pool, first=first, pos=RM.slot_positions(RM.PAIRS),
                    derived=derived, groups=groups, ref={o: K.van_unpacked(o)[0] for o in (1, 4)})
    return _ctx

def _his(rev_file):
    """his Revenge list's animations: their content -> [(code, list place)]"""
    c = _context()
    RM, t = c["RM"], c["t"]
    rl = RM.revlist(rev_file)
    his = collections.defaultdict(list)
    for code in range(len(t) - 1):
        for q in range(t[code], t[code + 1]):
            if rl[q]: his[RM.revh.get(RM.ranim(rl[q]))].append((code, q))
    return his

# ---- (stylefb, 2026-11-30: format 6) where no move of his fits the slot ----------------------------------------------------
# The rule for each of an imported man's slots that still has the reference's move (The Rock's, Kane's, Stephanie
# McMahon's): (1) his own Revenge move at that place of his list; (2) else another move of his own, only if it fits the slot
# -- No Mercy's roster holds that move at that slot (its home), or, for a move no roster man holds anywhere, its start is
# within START_FITS of a roster move there; a standing strike keeps the neighbouring-strike borrow (no test: pose_slot);
# (3) else the move the No Mercy man nearest his style holds there (style_rank), never one specific to another wrestler
# (specific); (4) a taunt (224-235) is his own Revenge taunt from any place of his list where No Mercy plays it at that slot
# (or nowhere: its home test, no start test) -- never another wrestler's -- and a
# taunt slot no taunt of his can fill takes the taunt most of the No Mercy men of his group hold there (common: slot 225's
# walk, GENERIC 01, for the men). A slot none of his group's men can fill with a move not specific takes the game's generic
# move there (generic: the created-wrestler default's in a special slot, else the commonest of the slot's kind) -- never the
# reference's specific move (the managers' Rock Bottom and People's Elbow, the valets' Stephanie Slap).
TAUNTS = range(224, 236)
START_FITS = 8000          # (gen/revanims.py rev_block's bound: the same pose scores under it, another 10000 and more)
def start_dist(a, b):
    """No Mercy moves a and b: both men's first keys apart (rev_block's metric: the sum of the key bytes' differences)"""
    c = _context()
    RM, RA = c["RM"], c["RL"].RA
    k0 = lambda f: RA.nm_file(f)[4:4 + 0x62]
    d = lambda x, y: sum(abs(p - q) for p, q in zip(x, y))
    fa, fb = RM.NM1[a] + 0x3322, RM.NM1[b] + 0x3322
    return d(k0(fa), k0(fb)) + d(k0(fa + 1), k0(fb + 1))

def pose_slot(m):
    """whether No Mercy's move m starts from a grapple or a ground position -- the slots the fit test is for: its record
    names no hit part (bytes 0x0D-0x0F all 1: a grapple, hold, counter, ground grapple), or it is a strike at a man on the
    mat (byte 0x18 set: the stomps and drops 0xFE, the dives at a lying man 0xF6). A standing strike is not: two standing
    strikes' first keys are 7000-12000 apart, so the metric can't tell a neighbouring strike from a wrong one"""
    RA = _context()["RL"].RA
    ri = struct.unpack_from(">h", RA.nm_file(RA.NM_MRECIX), 2 * m)[0]
    r = RA.nm_file(RA.NM_MREC)[36 * ri:36 * ri + 36]
    return r[0x0D:0x10] == bytes((1, 1, 1)) or r[0x18] != 0

def style_group(code, woman):
    """whom he is compared with: a woman with No Mercy's women (its roster's ID groups 0x07 / 0x08); a Revenge manager or
    valet (Revenge's own groups 8 / 9: model codes 0x8xx / 0x9xx -- game.wrestler_class) with No Mercy's men who don't
    wrestle (ID group 0x09: Vince and Shane McMahon, Earl Hebner, Jim Ross); a wrestler with No Mercy's other men"""
    return "woman" if woman else ("staff" if code >> 8 in (8, 9) else "man")

def _style():
    """No Mercy's roster (ordinals 1-64 with a moveset: 63 men) as the style measure reads it, and the population's weights"""
    c = _context()
    if "style" in c: return c["style"]
    K, G, first = c["K"], c["RL"].G, c["first"]
    roster = [o for o in range(1, 65) if K.van_sets[o]]
    sl = {o: [tuple(x) for x in K.van_unpacked(o)[0]] for o in roster}
    nds = [s for s in range(292) if s not in c["derived"]]
    feat = [s for s in nds if s not in TAUNTS]
    rec = {}
    for o in roster:
        p = K.EV.r32(0x80047124 + 16 * o)
        g, w = K.EV.r16(p) >> 8, K.EV.r16(p + 8)
        lbs = {503: 220, 502: 400}.get(w, w + 100)              # (the roster record's weight: lbs - 100, two codes)
        rec[o] = ("woman" if g in (7, 8) else "staff" if g == 9 else "man", band_of(lbs))
    holders = collections.defaultdict(set)                       # (a move -> the roster men who hold it, any slot)
    at = collections.defaultdict(set)                            # (a slot -> the moves the roster holds there)
    for o in roster:
        for s in nds:
            m = sl[o][s][0]
            if m not in (0, 0xFFFF): holders[m].add(o); at[s].add(m)
    has = {o: set(sl[o][s][0] for s in feat) - {0, 0xFFFF} for o in roster}
    U = set().union(*has.values())
    # the population: No Mercy's roster and the men this import makes (Revenge's roster less the built-in ports and
    # skip.json's records, one per string ID) -- an import has a move when its first animation is one of his, byte for byte
    fx = G.fixes()
    ported = {int(x["revenge"]["code"], 16) for x in fx.values()}
    files, seen = [], set()
    for e in G.roster():
        sid = G.slug(e["name"])
        if e["code"] in ported or sid in fx or sid in seen or skipped(e["code"]) or not e["moveset_file"]: continue
        seen.add(sid); files.append(e["moveset_file"])
    def feats(f):
        hk = set(h for h in _his(f) if h is not None)
        return set(m for m in U if first.get(m) is not None and first[m] in hk)
    df = collections.Counter(m for v in has.values() for m in v)
    for f in files: df.update(feats(f))
    n = len(roster) + len(files)
    # integer weights (both importers alike): W = round(1000 ln(n / df)); a move's part is W squared
    W2 = {m: int(math.floor(1000 * math.log(n / df[m]) + 0.5)) ** 2 for m in U}
    # the special slots: those more than half the roster's movesets mark special (the slot's first flag) -- 70 / 72, the front
    # special every man has (Mankind's Mandible Claw there unmarked), and 279 / 280
    special = set(s for s in nds if 2 * sum(1 for o in roster if sl[o][s][1]) > len(roster))
    # No Mercy's created-wrestler default moveset: the Create-a-Wrestler slots, ordinals 65-82 (roster IDs 0xA01-0xA12, mod
    # src/roster.c), all 18 the game's one moveset there (the table at 0x80047E94, its moveset file 652) -- a new wrestler's
    # moves, nobody's own; and each slot's value lists (the game's packing layout, list 0 -- the empty list 155 slots have --
    # left out): a slot's kind is every slot sharing one of its lists (movex.c movex_qa_same_place's "same place")
    caw = [o for o in range(65, 83) if K.van_sets[o]]
    lists = {x: set(cs) - {0} for x, cs in K.LAYOUT}
    c["style"] = dict(roster=roster, sl=sl, rec=rec, holders=holders, at=at, has=has, W2=W2, feats=feats, special=special,
                      B={o: sum(W2[m] for m in has[o]) for o in roster},
                      caw={x: collections.Counter(K.van_unpacked(o)[0][x][0] for o in caw) for x in nds},
                      kind={x: sorted(y for y in lists if lists[y] & lists[x]) for x in lists})
    return c["style"]

def style_rank(rev_file, group, band):
    """the No Mercy men of his group, nearest his style first: the weighted cosine of their move sets (only A^2 / B ranks:
    A his and the man's shared moves' weights, B the man's), then a man of his weight band, then the lower ordinal"""
    st = _style()
    mine = st["feats"](rev_file)
    cs = [(sum(st["W2"][m] for m in mine & st["has"][o]), st["B"][o], st["rec"][o][1] == band, o)
          for o in st["roster"] if st["rec"][o][0] == group]
    import functools
    def cmp(x, y):
        a, b = x[0] * x[0] * y[1], y[0] * y[0] * x[1]
        if a != b: return -1 if a > b else 1
        if x[2] != y[2]: return -1 if x[2] else 1
        return -1 if x[3] < y[3] else 1
    return [x[3] for x in sorted(cs, key=functools.cmp_to_key(cmp))]

def specific(o, s, m):
    """whether roster man o's move m at slot s is specific to him: a move only one No Mercy man has (anywhere in his moveset:
    the Walls of Jericho, the Rock Bottom, the People's Elbow, the Stone Cold Stunner, the Last Ride ...), or one his moveset
    marks his special at that slot (the slot's first flag: the Pedigree, the Tombstone, the Twist of Fate ...), or any move in
    a special slot (70 / 72 / 279 / 280: Mankind's, Cactus Jack's and Mick Foley's Mandible Claw)"""
    st = _style()
    return len(st["holders"][m]) <= 1 or st["sl"][o][s][1] != 0 or s in st["special"]

def common(s, men):
    """the move most of these roster men hold at slot s, of the slot's list and specific to none of them (ties: the lower)"""
    st, pool = _style(), _context()["pool"]
    n = collections.Counter(st["sl"][o][s][0] for o in men if st["sl"][o][s][0] not in (0, 0xFFFF)
                            and st["sl"][o][s][0] in pool.get(s, ()) and not specific(o, s, st["sl"][o][s][0]))
    return min(n, key=lambda m: (-n[m], m)) if n else None

def generic(s):
    """(stylefb, 2026-11-30) a slot no man of his group can fill with a move not specific: the game's generic move there --
    in a special slot (70 / 72 / 279 / 280) the created-wrestler default's move (the Create-a-Wrestler slots' moveset: 70 /
    72 the Figure 4 Combo Pin); else the move most often held in the slot's kind (every slot sharing a value list with it)
    across No Mercy's roster, specific to none of its holders there and of the slot's list. Ties: the move held more often,
    then the lower move number. None: no such move"""
    st, pool = _style(), _context()["pool"]
    if s in st["special"]:
        n = {m: k for m, k in st["caw"].get(s, {}).items() if m not in (0, 0xFFFF) and m in pool.get(s, ())}
        if n: return min(n, key=lambda m: (-n[m], m))
    n = collections.Counter(st["sl"][o][x][0] for o in st["roster"] for x in st["kind"].get(s, ())
                            if st["sl"][o][x][0] not in (0, 0xFFFF) and st["sl"][o][x][0] in pool.get(s, ())
                            and not specific(o, x, st["sl"][o][x][0]))
    return min(n, key=lambda m: (-n[m], m)) if n else None

def own_slots(slots, rev_file, ref_ord, fmt=6, style=None):
    """slots: his moves.json slots (move or library ID, three flags). Each slot whose move is still the reference's -> the
    move of the slot's kind whose first animation is one of his Revenge list's, byte for byte (the voted place's code first,
    then a code's own first animation, then the lowest move). A continuation entry the game derives (e + 1 ..) is left, and
    so is a slot whose continuations name library moves made from its move. -> (new slots, [(slot, old, new, his code)],
    [slots left the reference's: no such move of his], [(slot, old, new, how)] the format-6 picks: "style" / "common")
    fmt: the importer's format (aki_import --format): 6 and later the stylefb rule above, with style = (style_group, his
    weight band: band_of); before 6 a move of his from any place of his list, nothing more"""
    c = _context()
    RM, t, pool, first, pos = c["RM"], c["t"], c["pool"], c["first"], c["pos"]
    # (2026-11-15, womenfix: any reference -- a woman's is Stephanie McMahon, ordinal 51 -- not only The Rock's and Kane's)
    if ref_ord not in c["ref"]: c["ref"][ref_ord] = c["K"].van_unpacked(ref_ord)[0]
    ref = c["ref"][ref_ord]
    his = _his(rev_file)
    st = _style() if fmt >= 6 else None
    rank = None
    out = [list(s) for s in slots]
    changed, left, picks = [], [], []
    rev_recs = RM.file(rev_file + 1)
    def _is_rev_combo(code):
        return 0 <= code and 24 * code < len(rev_recs) and rev_recs[24 * code] == 0x1F
    def _played_on(val):
        if isinstance(val, int): return val
        if isinstance(val, str) and "@" in val:
            return int(val.split("@")[1].split("/")[0])
        return None
    for s in range(len(out)):
        m0 = out[s][0]
        if isinstance(m0, str) or m0 in (0, 0xFFFF) or m0 != ref[s][0] or s in c["derived"]: continue
        if any(isinstance(out[d][0], str) for d in c["groups"].get(s, ())): continue
        # (the fit test: a grapple or ground slot's; a taunt's -- its home only: a taunt has no man to fit, but a turnbuckle
        #  taunt copied to a standing slot climbs a turnbuckle that isn't there, as Elizabeth's 11240 in 227 would)
        test = fmt >= 6 and (s in TAUNTS or pose_slot(m0))
        cand = []
        for m in sorted(pool.get(s, ())):
            h = first.get(m)
            for code, q in his.get(h, ()) if h else ():
                if fmt >= 8 and 5 <= s <= 64 and _is_rev_combo(code): continue
                own = s in pos and pos[s][0] == q
                # (stylefb) another place's move of his only when it fits the slot: its home is the slot (No Mercy's roster
                # holds it there); a move the roster holds elsewhere only doesn't fit; one it holds nowhere by its start.
                # Konnan's face-down head camel clutch (his code 198, No Mercy's 11670, at home in 238) had gone into his
                # face-up head slot 236 (the game's lists let 236 hold the face-down moves too): he turned the man over.
                if not own and test and m not in st["at"][s]:
                    if st["holders"].get(m): continue
                    if s not in TAUNTS and min((start_dist(m, x) for x in sorted(st["at"][s])), default=START_FITS) >= START_FITS: continue
                cand.append((0 if own else 1, 0 if q == t[code] else 1, m, code))
        fg_dedup = fmt >= 9 and 5 <= s <= 60 and (s % 5) == 0
        used_fg = set()
        if fg_dedup:
            for j in range(5, 61, 5):
                if j == s: continue
                if j > s and not isinstance(out[j][0], str) and out[j][0] == ref[j][0]: continue
                jm = _played_on(out[j][0])
                if jm not in (None, 0, 0xFFFF): used_fg.add(jm)
        if cand:
            if fg_dedup:
                fresh_cand = [x for x in cand if x[2] not in used_fg]
                if any(x[2] == m0 for x in fresh_cand): continue
                if fresh_cand:
                    fresh_cand.sort()
                    m = fresh_cand[0][2]
                    if m != m0:
                        out[s][0] = m
                        changed.append((s, m0, m, fresh_cand[0][3]))
                    continue
            else:
                if any(x[2] == m0 for x in cand): continue      # (the reference's move is his own too: his Revenge animation)
                cand.sort()
                m = cand[0][2]
                if m != m0:
                    out[s][0] = m
                    changed.append((s, m0, m, cand[0][3]))
                continue
        left.append(s)
        if fmt < 6: continue
        group, band = style
        m, how = None, None
        if s not in TAUNTS:                 # (3) the nearest man's, of his group, specific to none
            if rank is None: rank = style_rank(rev_file, group, band)
            for o in rank:
                v = st["sl"][o][s][0]
                if v not in (0, 0xFFFF) and v in pool.get(s, ()) and not specific(o, s, v):
                    if fg_dedup and v in used_fg: continue
                    m, how = v, "style"; break
            if m is None and fg_dedup:
                for o in rank:
                    for alt_s in (45, 55, 60, 50, 25, 30, 35, 40):
                        v = st["sl"][o][alt_s][0]
                        if v not in (0, 0xFFFF) and v not in used_fg and v in pool.get(s, ()) and not specific(o, alt_s, v):
                            m, how = v, "style"; break
                    if m is not None: break
        else:                               # (4) a taunt no taunt of his fits: the one most of his group's men hold there
            m = common(s, [o for o in st["roster"] if st["rec"][o][0] == group])
            if m is not None: how = "common"
        if m is None and s not in TAUNTS:   # (none of his group's men holds one fit and not specific: the game's generic)
            m = generic(s)
            if m is not None: how = "generic"
        if m is None or m == m0: continue
        out[s][0] = m
        picks.append((s, m0, m, how))
    # (RC-10) slot 246: when Revenge's code 198 is SUB and the fallback picked a non-SUB move (e.g. 12060 PIN), use a SUB move of pool[246]
    if not isinstance(out[246][0], str) and 246 in pos:
        j246 = pos[246][0]
        c246 = max((i for i in range(239) if t[i] <= j246), default=-1)
        if c246 >= 0 and j246 == t[c246] and _rev_kind(rev_file, c246) == 2 and _nm_kind(out[246][0]) != 2:
            for cand in sorted(pool.get(246, ())):
                if _nm_kind(cand) == 2:
                    out[246][0] = cand
                    break
    return out, changed, left, picks

# ---- a slam the game would make a struggle (2026-11-14, revfix) -----------------------------------------------------------
# Revenge's body slam is, animation for animation, No Mercy's 960 -- but No Mercy's 960 is the slam a wrestler struggles
# through on a man too big for him (it goes on to 961, the struggle, and its later steps 966 / 968 have no animation), so a
# strong grapple slot given 960 made every slam a struggle (a play-test report on the ports, 2026-10-30: every strong grapple looked a
# struggle; gen/mkroster.py REV_OVERRIDE swapped the 24 ports' to the Back Body Flip by hand). For every Revenge man now: his
# own Revenge slam -- its animation pair in the built-in Revenge library -- played on a strong grapple that ends as Revenge's
# does, No Mercy's Back Body Flip (16250: no struggle, its counter and block at 16252 / 16254), the carrier the ports' fix
# chose. The library ID is found by the pair's content in content\movelib_revenge.bin (the one the 0.82 game reads).
STRUGGLE = range(960, 970)
CARRIER = 16250
_lib = {}
def library_ids(path=None):
    """{(attacker bytes, defender bytes): library ID} for the library's pair moves without a hold -- each animation's bytes
    after the first (2026-11-20, revmoves2: the library's first byte is the No Mercy twin's where it has one -- movelib_rev.py
    xref -- so a pair is found by the rest, which both games' files share; the same IDs as by all the bytes: 581 of 581)"""
    if _lib: return _lib
    p = path or os.environ.get("REV_MOVELIB") or os.path.join(DEV, "mod", "build", "movelib_revenge.bin")
    b = open(p, "rb").read()
    u32 = lambda a: struct.unpack_from("<I", b, a)[0]
    assert b[:8] == b"NMMOVLIB" and u32(8) == 1, p
    n, na, sbytes = u32(12), u32(16), u32(24)
    mv, an = 32, 32 + 16 * n
    st = an + 44 * na; da = st + sbytes
    anim = lambda k: b[da + u32(an + 44 * k): da + u32(an + 44 * k) + u32(an + 44 * k + 4)]
    for i in range(n):
        at = mv + 16 * i
        name, pair, block = u32(at), u32(at + 8), u32(at + 12)
        if pair == 0xFFFFFFFF or block != 0xFFFFFFFF: continue
        e = b.index(b"\0", st + name)
        _lib.setdefault((anim(pair)[1:], anim(pair + 1)[1:]), b[st + name:e].decode())
    return _lib

def _rev_kind(rev_file, c):
    RA = _context()["RL"].RA
    recs = open(RA.REV % (rev_file + 1), "rb").read()
    if c < 0 or 24 * c + 20 > len(recs): return 0
    fl = struct.unpack_from(">I", recs, 24 * c + 16)[0] >> 8
    if fl & 0x0400: return 5
    if fl & 0x0200: return 4
    if fl & 0x0080: return 1
    if fl & 0x0100: return 2 if (fl & 0x0020) else 3
    return 0

def _nm_kind(m):
    RA = _context()["RL"].RA
    ix = RA.nm_file(RA.NM_MRECIX)
    rec = RA.nm_file(RA.NM_MREC)
    if m < 0 or 2 * m + 2 > len(ix): return 0
    ri = struct.unpack_from(">h", ix, 2 * m)[0]
    if ri < 0: return 0
    f = struct.unpack_from(">I", rec, 36 * ri + 0x20)[0]
    if f & 0x1000: return 5
    if f & 0x0800: return 4
    if f & 0x0200: return 1
    if f & 0x0400:
        ri1 = struct.unpack_from(">h", ix, 2 * (m + 1))[0] if 2 * (m + 1) + 2 <= len(ix) else -1
        return 2 if (ri1 >= 0 and (struct.unpack_from(">I", rec, 36 * ri1 + 0x20)[0] & 0x0080)) else 3
    return 0

def no_struggle(slots, rev_file):
    """slots -> (new slots, [(slot, old, new)]): each strong grapple slot (a base of the game's derived groups) holding a
    960-969 struggle slam -- as a number, or a library ID played on it -- gets his own Revenge pair at the slot's place in
    his list, on the carrier; its derived entries left to the game (they had none of their own)."""
    c = _context()
    RL, RM, t, pos = c["RL"], c["RM"], c["t"], c["pos"]
    rl = RM.revlist(rev_file)
    AN = c.setdefault("AN", RL.Anims())
    lib = library_ids()
    out = [list(s) for s in slots]
    changed = []
    for s, kids in c["groups"].items():
        v = out[s][0]
        on = int(v.split("@")[1].split("/")[0]) if isinstance(v, str) and "@" in v else v
        if not isinstance(on, int) or on not in STRUGGLE or s not in pos: continue
        if any(isinstance(out[d][0], str) for d in kids): continue
        j = pos[s][0]
        # (RC-8) Only swap 960->16250 when the Revenge move AND its derived variants are END!
        code = max((i for i in range(239) if t[i] <= j), default=-1)
        if code >= 0 and j == t[code]:
            if _rev_kind(rev_file, code) != 0 or any(_rev_kind(rev_file, code + k) != 0 for k in range(1, len(kids) + 1) if code + k < 239):
                continue
        if not (rl[j] and rl[j + 1]): continue
        fa, fd = RM.ranim(rl[j]), RM.ranim(rl[j + 1])
        if not (AN.ok(fa) and AN.ok(fd)): continue
        mid = lib.get((AN.get(fa)[0][1:], AN.get(fd)[0][1:]))
        if not mid: continue
        out[s][0] = "%s@%d" % (mid, CARRIER)
        changed.append((s, v, out[s][0]))
    return out, changed

# ---- No Mercy's weight class for him (2026-11-15, revfix -- the standing rule: imports keep their source game's
# looks, moves, sizes and themes, but the universal mechanics are always No Mercy's) -------------------------------------
# A moveset's abilities 2-4 are No Mercy's weight class: how the engine has him lift, struggle and resist (a play test saw it on
# Bret, 2026-10-30: a light class made every strong grapple on a heavier man a long struggle). The handler gave every
# never-ported man his reference's -- The Rock's or Kane's, a heavyweight's (1, 1, 0) -- whatever he weighs: Juventud
# Guerrera at 165 lbs and the women as heavyweights. No Mercy's own men by weight (stock folders' movesets): every one
# under 231 lbs is class 0, almost all (0, 2, 2) (Taka, Scotty, X-Pac, Jeff Hardy, Benoit, Guerrero ...); 231 .. 399 class 1,
# mostly (1, 1, 0); the 400 lbs men (Mark Henry, Rikishi, Viscera) and the biggest (Kane, Undertaker) (1, 0, 0); the women
# (0, 1, 2) (Ivory, Trish, Terri, Stephanie, Tori ...). Andre the Giant's (2, 0, 0) is one man's, not a band. So his class
# is the band his own Revenge weight falls in, as No Mercy would give a man of it (a woman's: body type 15).
def nm_weight_class(lbs, woman=False):
    if woman: return [0, 1, 2]
    if lbs is None: return None                 # (no weight of his own: his base's, whose class he keeps)
    if lbs < 231: return [0, 2, 2]
    if lbs >= 400: return [1, 0, 0]
    return [1, 1, 0]

def repack_class(moveset_hex, cls):
    """his packed moveset with abilities 2-4 = cls (the moves' bytes as they are; checked by the game's own unpacking)
    -> (hex, the old abilities 2-4)"""
    import mkroster as K
    b = bytes.fromhex(moveset_hex)
    slots, ab = K.unpack(K.EV, K.VAN_UNPACK, b[:0xB8], b[0xB8:])
    old = list(ab[2:5])
    ab = list(ab); ab[2:5] = cls
    params = K.pack([tuple(s) for s in slots], ab)[0xB8:]
    nb = b[:0xB8] + params
    s2, ab2 = K.unpack(K.EV, K.VAN_UNPACK, nb[:0xB8], nb[0xB8:])
    assert list(ab2) == ab, (ab2, ab)
    return nb.hex(), old

# ---- his abilities (2026-11-15, revfix -- rule: what Revenge defines, from Revenge; the rest No Mercy's neutral values
# for his weight band, never his reference's) ------------------------------------------------------------------------------
# The handler gave every never-ported man his reference's whole ability block (The Rock's or Kane's): six men stood as Kane
# (ability 1 = 3, the big men's stance), every one had The Rock's or Kane's own style values. Revenge's own block is a
# 64-byte file per man (his moveset file, the first of its three: f), laid out otherwise than No Mercy's 55 abilities and
# not mapped yet -- so for now each ability is No Mercy's neutral value for his band (nm_band_abilities.json: the value most
# of No Mercy's own men of that band have), his weight class the band's (nm_weight_class, the same table), his allies his own.
def band_of(lbs, woman=False):
    if woman: return "woman"
    if lbs is None: return "heavy"          # (no weight on his Revenge record -- a manager: the game gives him his base's,
                                            #  The Rock's 275 lbs, a heavyweight's)
    return "light" if lbs < 231 else ("super" if lbs >= 400 else "heavy")
def band_abilities(lbs, woman, allies):
    """the 55 abilities a man of this band gets (his allies, 31-34, put in)"""
    b = band_of(lbs, woman)
    if b is None: return None
    ab = list(json.load(open(os.path.join(HERE, "nm_band_abilities.json")))["bands"][b]["abilities"])
    if b == "woman": ab[1] = NM_LADY_STANCE     # (2026-11-16, womenfix2: Revenge's women are valets -- see below)
    ab[31:35] = (list(allies) + [0, 0, 0, 0])[:4]
    return ab
# (2026-11-16, womenfix2) Ability 1 is the standing pose, and the Superstar Select and the match play its stance animation:
# load_actor_moveset (0x800E7C18) makes it the actor's flags (0 -> | 8, 1 -> 0x21, 2 -> 0x11, 3 -> 0x81, 4 -> 0x201) and
# actor_animation_file (0x800E609C) the file (0x2DD9 the fighting stance; 4: 0x2DDF, "the ladies who don't wrestle").
# The woman band's value (the most of No Mercy's ten women's) was a 5-5 tie between 0 (Lita, Ivory, Mae Young, Chyna, Tori)
# and 4 (Stephanie, Trish, Terri, Linda, The Kat), which fell to 0: Elizabeth and Kimberly stood in the men's fighting
# crouch, fists up, knees bent -- the deformed-looking body (short heavy legs, wide torso, fists at chest height). Revenge's
# women (group 9) are its valets -- they don't wrestle -- so they stand as No Mercy's non-wrestling women do.
NM_LADY_STANCE = 4
def repack_abilities(moveset_hex, ab):
    """his packed moveset with these abilities (the moves' bytes as they are; checked by the game's own unpacking) -> (hex, old)"""
    import mkroster as K
    b = bytes.fromhex(moveset_hex)
    slots, old = K.unpack(K.EV, K.VAN_UNPACK, b[:0xB8], b[0xB8:])
    nb = b[:0xB8] + K.pack([tuple(s) for s in slots], list(ab))[0xB8:]
    s2, ab2 = K.unpack(K.EV, K.VAN_UNPACK, nb[:0xB8], nb[0xB8:])
    assert list(ab2) == list(ab) and [tuple(x) for x in s2] == [tuple(x) for x in slots], "the packing changes his abilities"
    return nb.hex(), list(old)

# ---- his winning taunt (2026-11-15, revfix) -------------------------------------------------------------------------------
# Slot 235 is where the winner stands (ovl_e func_800E67F0's phase 4: mid-ring). Several Revenge men's win pose is a
# turnbuckle taunt -- a move No Mercy's men have only in slot 232, the top-turnbuckle taunt -- and played mid-ring he climbs
# an invisible corner (a play-test report on Mr. Perfect, 2026-10-31: the ports had it swapped by hand). For every man now: a 235
# move No Mercy keeps only in 232 gives way to his own standing taunt, his slot 228's (else 229's, 230's).
def win_pose(slots):
    """-> (slots, (old, new) or None)"""
    c = _context()
    RM = c["RM"]
    if "taunt_slots" not in c:
        where = collections.defaultdict(set)
        for o in RM.NM:
            for s in range(224, 236):
                m = RM.NM[o][1][s][0]
                if m not in (0, 0xFFFF): where[m].add(s)
        c["taunt_slots"] = where
    out = [list(s) for s in slots]
    v = out[235][0]
    m = int(v.split("@")[1].split("/")[0]) if isinstance(v, str) and "@" in v else v
    if not isinstance(m, int) or c["taunt_slots"].get(m) != {232}: return out, None
    for s in (228, 229, 230):
        if out[s][0] not in (0, 0xFFFF):
            out[235][0] = out[s][0]
            return out, (v, out[s][0])
    return out, None
