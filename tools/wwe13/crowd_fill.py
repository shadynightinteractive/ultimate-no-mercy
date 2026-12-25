"""Developer twin of src/main/wwe13/wwe13_crowd.cpp: WWE '13's (Wii) bowl audience grid -- its stand quads filled with
seated members as the game's own loader fills them (main.dol 801034C8), written as the "W13C" crowd file the game makes
at first start from the player's own disc. The game's C++ must write the same bytes (test/wwe13_crowd_test.cpp).

Nothing of the disc is in this file: the stand quads come from the disc's arena pack (pac/bg/bg.pac, the stage's parts
21201/21203/21205), and every number the loader uses -- spacings, thresholds, the 256-byte jitter table, the atan table,
the float constants -- is read from the disc's own sys/main.dol at the addresses named below (docs/WWE13.md).

The arithmetic is the Wii CPU's (Gekko), as the loader runs it: single-precision operations, fused multiply-adds
(fmadds: the exact a*c+b rounded to double, then to single, as Dolphin computes it), the hardware's reciprocal square
root estimate (frsqrte, its measured table) followed by the game's one Newton step, the paired-single quantise to u16
(truncation) in the game's atan. So the members come out bit for bit as WWE '13 makes them.

usage: crowd_fill.py <bg.pac> <main.dol> <stage> <level 0/1/2> <jitter start> <shuffle start> <out.w13c>
                     [--check <the exe's .w13c>] [--wii <WWE '13's member array, dumped from an emulator>]
  jitter / shuffle start: WWE '13's two running byte counters (0x808EAE81, 0x808EAE80) when the stage loads (the recipe's).
  exit 0: the same as each file given.
"""
import struct
import sys
from fractions import Fraction
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ypac  # noqa: E402

# ---- the Wii CPU's arithmetic ---------------------------------------------------------------------------------------
def f32(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


def fma32(a, c, b):          # fmadds: a*c + b, exact, rounded to double, then to single (as Dolphin)
    return f32(float(Fraction(a) * Fraction(c) + Fraction(b)))


def force25(x):              # the C operand of a single-precision multiply: its mantissa rounded to 25 bits (Gekko)
    i = struct.unpack('<Q', struct.pack('<d', x))[0]
    i = (i & 0xFFFFFFFFF8000000) + (i & 0x8000000)
    return struct.unpack('<d', struct.pack('<Q', i & 0xFFFFFFFFFFFFFFFF))[0]


def fmuls(a, c):
    return f32(a * force25(c))


# frsqrte: the hardware's estimate (Gekko; as measured on hardware and described by Dolphin's ApproximateReciprocal-
# SquareRoot): a base and a step per 1/16 of the mantissa range, two ranges by the exponent's low bit
_RSQ = [(0x1a7e800, -0x568), (0x17cb800, -0x4f3), (0x1552800, -0x48d), (0x130c000, -0x435),
        (0x10f2000, -0x3e7), (0x0eff000, -0x3a2), (0x0d2e000, -0x365), (0x0b7c000, -0x32e),
        (0x09e5000, -0x2fc), (0x0867000, -0x2d0), (0x06ff000, -0x2a8), (0x05ab800, -0x283),
        (0x046a000, -0x261), (0x0339800, -0x243), (0x0218800, -0x226), (0x0105800, -0x20b),
        (0x3ffa000, -0x7a4), (0x3c29000, -0x700), (0x38aa000, -0x670), (0x3572000, -0x5f2),
        (0x3279000, -0x584), (0x2fb7000, -0x524), (0x2d26000, -0x4cc), (0x2ac0000, -0x47e),
        (0x2881000, -0x43a), (0x2665000, -0x3fa), (0x2468000, -0x3c2), (0x2287000, -0x38e),
        (0x20c1000, -0x35e), (0x1f12000, -0x332), (0x1d79000, -0x30a), (0x1bf4000, -0x2e6)]


def frsqrte(v):              # (positive normal numbers only: the loader never asks for others)
    i = struct.unpack('<Q', struct.pack('<d', v))[0]
    man = i & ((1 << 52) - 1)
    exp = i & (0x7FF << 52)
    lsb = exp & (1 << 52)
    exp = ((0x3FF << 52) - ((exp - (0x3FE << 52)) // 2)) & (0x7FF << 52)
    k = (lsb | man) >> 37
    base, dec = _RSQ[k // 2048]
    return struct.unpack('<d', struct.pack('<Q', exp | ((base + dec * (k % 2048)) << 26)))[0]


# ---- main.dol: the loader's numbers, read from the disc's own file -------------------------------------------------
class Dol:
    def __init__(self, data):
        self.d = data
        self.secs = [(a, o, s) for o, a, s in zip(struct.unpack_from('>18I', data, 0), struct.unpack_from('>18I', data, 0x48),
                                                   struct.unpack_from('>18I', data, 0x90)) if s]

    def at(self, a, n):
        for base, off, size in self.secs:
            if base <= a and a + n <= base + size:
                return self.d[off + a - base: off + a - base + n]
        raise ValueError('main.dol has no %08x' % a)

    def f(self, a):
        return struct.unpack('>f', self.at(a, 4))[0]

    def li(self, a):         # the immediate of "li rD, imm" (addi rD, 0, imm) at a
        w = struct.unpack('>I', self.at(a, 4))[0]
        if w >> 26 != 14 or (w >> 16) & 31:
            raise ValueError('%08x is not li' % a)
        return struct.unpack('>h', struct.pack('>H', w & 0xFFFF))[0]


class K:
    """The loader's numbers (addresses: main.dol of WWE '13 USA, SWWE01 -- checked by its SHA-1 in arenas.json)."""
    def __init__(self, dol):
        f = dol.f
        self.jitter = dol.at(0x80862E30, 256)      # the 256-byte table both counters read (80103DA8, 80017F88)
        self.atan = [struct.unpack('>2f', dol.at(0x808D7668 + 8 * i, 8)) for i in range(33)]   # (80778950)
        s = [f(0x808E5AB0 + 4 * i) for i in range(27)]   # sdata: spacings and thresholds (801034C8, 80105FD8)
        self.sp0 = (s[0], s[1])                        # the default along-row / between-row spacing (x10 by 8000BD04)
        self.sp_add = (s[3], s[4])                     # added at level > 0
        self.L0 = s[5:14]                              # level 0: zA, (sd, sw), yA, (sd, sw), yB, (sd, sw)
        self.L1 = s[14:26]                             # level > 0
        self.ten = f(0x808EB32C)                       # 8000BD04's unit (10)
        self.quad_unit = f(0x808EC7FC)                 # the quads' corners x10
        self.one = f(0x808EC7D8); self.half = f(0x808EC7E8)
        self.j_mul = f(0x808EC800); self.j_sub = f(0x808EC804); self.stagger = f(0x808EC808)
        self.quarter = f(0x808ECA04)                   # 80118B2C's centre
        self.twopi = f(0x808EB40C); self.ang_unit = f(0x808EB414)   # 800167D8: (a + 2pi) * 4096/2pi
        self.turn256 = f(0x808F2918)                   # 806CE088: atan's 1/256 turns to radians
        self.at32 = f(0x808F364C); self.at64 = f(0x808F3650); self.at128 = f(0x808F365C)
        self.rs_half = f(0x808F3638); self.rs_three = f(0x808F363C)   # 807786E0 (sqrt's estimate step)
        self.nz_half = f(0x808EB2D0); self.nz_three = f(0x808EB2D8)   # 80008678 (normalise)
        self.ln_half = f(0x808EB4B8); self.ln_three = f(0x808EB4BC)   # 80022F70 (length)
        self.pct = f(0x808EC7D4); self.c255 = f(0x808EC7D0)          # 801024C4: 0.01, 255
        # 80102648: the shade's near/far distance and its near/far percentages, immediates of the code
        self.shade = (dol.li(0x8010264C), dol.li(0x80102650), dol.li(0x80102654), dol.li(0x80102658))
        # (step 4) 80104C60's facing: 806CC880's quarter turn off the angle, 8000F3BC's wrap (pi, 2 pi, -pi)
        self.face_q = f(0x808F28F0); self.wrap_pi = f(0x808EB30C); self.wrap_2pi = f(0x808EB310); self.wrap_npi = f(0x808EB314)


# ---- the game's helpers --------------------------------------------------------------------------------------------
def rsq_step(x, e, half, three):   # one Newton step on the estimate: e' = (3 - e*e*x) * (e * 0.5)
    e2 = fmuls(e, e)
    h = fmuls(e, half)
    t = f32(-(float(Fraction(e2) * Fraction(x) - Fraction(three))))   # fnmsubs
    return fmuls(t, h)


def sqrt_g(k, x):                  # 806CE0FC: 1 as is, nothing for x <= 0, else x * (807786E0's 1/sqrt)
    if x == k.one:
        return x
    if not x > 0:
        return 0.0
    return fmuls(x, rsq_step(x, frsqrte(x), k.rs_half, k.rs_three))


def dist(k, a, b):                 # 806CC7B4
    dy = f32(a[1] - b[1]); dx = f32(a[0] - b[0]); dz = f32(a[2] - b[2])
    s = fma32(dz, dz, fma32(dx, dx, fmuls(dy, dy)))
    return sqrt_g(k, s)


def sub(a, b): return [f32(a[0] - b[0]), f32(a[1] - b[1]), f32(a[2] - b[2])]
def add(a, b): return [f32(a[0] + b[0]), f32(a[1] + b[1]), f32(a[2] + b[2])]
def scale(a, s): return [fmuls(a[0], s), fmuls(a[1], s), fmuls(a[2], s)]


def normalise(k, v):               # 80008678
    x, y, z = v
    if not fma32(z, z, fma32(x, x, fmuls(y, y))) > 0:
        return [0.0, 0.0, 0.0]
    s2 = f32(fma32(z, z, fmuls(x, x)) + fmuls(y, y))
    e = rsq_step(s2, frsqrte(s2), k.nz_half, k.nz_three)
    return [fmuls(x, e), fmuls(y, e), fmuls(z, e)]


def length(k, v):                  # 80022F70
    x, y, z = v
    s = f32(fma32(z, z, fmuls(x, x)) + fmuls(y, y))
    if s == 0:
        return s
    return fmuls(s, rsq_step(s, frsqrte(s), k.ln_half, k.ln_three))


def atan2_256(k, y, x):            # 80778950: atan2 in 1/256 turns, by its 33-entry table
    if x == 0 and y == 0:
        return 0.0
    if x >= 0:
        if y >= 0:
            sub_, n, d, base = (False, y, x, 0.0) if x >= y else (True, x, y, k.at64)
        else:
            y = -y
            sub_, n, d, base = (True, y, x, 0.0) if x >= y else (False, x, y, -k.at64)
    else:
        x = -x
        if y >= 0:
            sub_, n, d, base = (True, y, x, k.at128) if x >= y else (False, x, y, k.at64)
        else:
            y = -y
            sub_, n, d, base = (False, y, x, -k.at128) if x >= y else (True, x, y, -k.at64)
    t = fmuls(f32(n / d), k.at32)
    i = min(65535, max(0, int(t)))                  # psq_st as u16 (GQR3): truncated
    fr = f32(t - float(i))
    a, b = k.atan[i]
    v = f32(a + fmuls(fr, b))
    return f32(base - v) if sub_ else f32(base + v)


def i2f(i): return f32(float(i))
def trunc(x): return int(x)


# ---- the stand quads (21201 + 2L): text, 12 numbers a row, ';' a comment line ---------------------------------------
def quad_rows(text):
    rows = []
    for line in text.decode('cp932').replace('\r', '').split('\n'):
        t = line.split(';')[0].split()
        if len(t) == 12:
            rows.append([f32(float(x)) for x in t])
        elif t:
            raise ValueError('a quad row of %d numbers' % len(t))
    return rows


def fill(k, rows, level, jit0=0):
    """801034C8, up to the group split. Returns (members [(x, y, z, word)], sections [(cx, cy, cz, radius)], jitter end)."""
    jc = jit0
    sw0 = fmuls(k.ten, k.sp0[0]); sd0 = fmuls(k.ten, k.sp0[1])
    sw1 = f32(sw0 + fmuls(k.ten, k.sp_add[0])); sd1 = f32(sd0 + fmuls(k.ten, k.sp_add[1]))
    T = lambda v: fmuls(k.ten, v)
    members, sections = [], []
    for q in rows:
        c = [[q[3 * i], f32(-q[3 * i + 2]), q[3 * i + 1]] for i in range(4)]     # (x, -height, z)
        c = [scale(p, k.quad_unit) for p in c]
        sec = len(sections)
        # 80118B2C: the section's centre and its reach (to the first corner)
        s = add(add(add(c[0], c[1]), c[2]), c[3])
        ctr = [fmuls(s[0], k.quarter), fmuls(s[1], k.quarter), fmuls(s[2], k.quarter)]
        sections.append((ctr[0], ctr[1], ctr[2], dist(k, ctr, c[0])))
        # the row's facing: 806CC938 atan2(-(dz), dx) -> radians -> 800167D8's 4096ths
        dz = f32(c[1][2] - c[0][2]); dx = f32(c[1][0] - c[0][0])
        a = fmuls(atan2_256(k, -dz, dx), k.turn256)
        yaw = trunc(fmuls(f32(k.twopi + a), k.ang_unit)) & 0xFFF
        word = ((yaw << 19) & 0xFF000000) | (min(sec, 255) << 8)     # (the far crowd's quads past 255 share 255)
        z2, y2 = c[2][2], c[2][1]
        if level == 0:
            L = k.L0; sw, sd = sw0, sd0
            if not z2 >= T(L[0]):
                sd, sw = T(L[1]), T(L[2])
                if not y2 >= T(L[3]): sd, sw = T(L[4]), T(L[5])
            elif not y2 >= T(L[6]):
                sd, sw = T(L[7]), T(L[8])
        else:
            L = k.L1; sw, sd = sw1, sd1
            if not z2 >= T(L[0]):
                sd, sw = T(L[1]), T(L[2])
                if not y2 >= T(L[3]): sd, sw = T(L[4]), T(L[5])
            else:
                if not y2 >= T(L[6]): sd, sw = T(L[7]), T(L[8])
                if not y2 >= T(L[9]): sd, sw = T(L[10]), T(L[11])
        col = scale(normalise(k, sub(c[1], c[0])), sw)
        row = scale(normalise(k, sub(c[2], c[0])), sd)
        top = trunc(f32(k.one + f32(dist(k, c[0], c[1]) / sw)))
        rows_n = trunc(f32(k.one + f32(dist(k, c[0], c[2]) / sd)))
        bot = trunc(f32(k.one + f32(dist(k, c[2], c[3]) / sw)))
        for r in range(rows_n):
            p = list(c[0])
            for _ in range(r):
                p = add(p, row)
            a1 = f32(fmuls(i2f(top), i2f(rows_n - r)) / i2f(rows_n))
            a2 = f32(fmuls(i2f(bot), i2f(r)) / i2f(rows_n))
            n = trunc(f32(k.half + f32(a1 + a2)))
            for _ in range(n):
                m = list(p)
                p = add(p, col)
                R = k.jitter[jc & 0xFF]; jc += 1
                j = f32(float(Fraction(k.j_mul) * Fraction(i2f(R)) - Fraction(k.j_sub)))   # fmsubs
                m = add(m, scale(col, j))
                if r & 1:
                    m = add(m, scale(col, k.stagger))
                members.append((m[0], m[1], m[2], word))
    return members, sections, jc & 0xFF


def shade(k, m):                   # 80102648 -> 801024C4 (a stage of type 0x14 instead gives full white: not these arenas)
    near, far, pn, pf = k.shade
    lo, hi = i2f(near), i2f(far)
    vn = trunc(fmuls(k.c255, fmuls(k.pct, i2f(pn))))
    vf = trunc(fmuls(k.c255, fmuls(k.pct, i2f(pf))))
    d = length(k, m[:3])
    if d < lo: d = lo
    elif d > hi: d = hi
    t = f32(-(float(Fraction(f32(d - lo)) * Fraction(f32(k.one / f32(hi - lo))) - Fraction(k.one))))
    return vf + trunc(fmuls(t, i2f(vn - vf)))


GROUPS = 18                        # (801034C8: 0x12 groups of up to 0x1180 / 16 = 280)


def split(k, members):
    per = len(members) // GROUPS
    g = [[None] * per for _ in range(GROUPS)]
    for i in range(per):
        for j in range(GROUPS):
            m = members[i * GROUPS + j]
            g[j][i] = (m[0], m[1], m[2], m[3] | (shade(k, m) & 0xFF))
    return g


def shuffle(k, g, r0=0):           # 801034C8's tail: per index, 18 swaps between two groups by 80017F88
    rc = r0
    for i in range(len(g[0])):
        for _ in range(GROUPS):
            a = k.jitter[rc & 0xFF] % GROUPS; rc += 1
            b = k.jitter[rc & 0xFF] % GROUPS; rc += 1
            g[a][i], g[b][i] = g[b][i], g[a][i]
    return rc & 0xFF


def face(k, g, cursor, p):
    """(step 4) 80104C60's facing step: the groups [cursor, cursor + 6) (to the last) turned to face the point p (WWE '13's
    units: the camera's place); each member not culled gets its angle to p as its facing byte. Returns the next cursor."""
    first = cursor; last = first + 6
    if last > GROUPS:
        cursor = 0; last = GROUPS
    else:
        cursor = last
    for gi in range(first, min(last, len(g))):
        for i, m in enumerate(g[gi]):
            if m[3] & 0x80000000:
                continue
            v = facing(k, m, p)
            g[gi][i] = (m[0], m[1], m[2], ((v << 19) & 0xFF000000) | (m[3] & 0x00FFFFFF))
    return cursor


def facing(k, m, p):
    """(ringside) One member's facing toward p: 806CC880 -> 80797B40 -> 800167D8, the angle in 4096ths of a turn."""
    dz = f32(p[2] - m[2]); dx = f32(p[0] - m[0])                 # 806CC880
    a = fmuls(atan2_256(k, f32(-dz), dx), k.turn256)            # 806CE084
    a = f32(k.face_q + a)
    if a > k.wrap_pi: a = f32(a - k.wrap_2pi)                   # 8000F3BC
    elif a < k.wrap_npi: a = f32(a + k.wrap_2pi)
    return trunc(fmuls(f32(k.twopi + a), k.ang_unit)) & 0xFFF    # 800167D8


def write(path, level, g, sections, total, jit0, rand0):
    with open(path, 'wb') as f:
        f.write(b'W13C' + struct.pack('<8I', 1, level, GROUPS, len(g[0]), len(sections), total, jit0, rand0))
        for s in sections:
            f.write(struct.pack('<4f', *s))
        for grp in g:
            for m in grp:
                f.write(struct.pack('<3fI', *m))


def stand_quads(bg, sid, level):
    """The stage's part 21201 + 2L, nested in its PACHes (the last one found), as the loader's file getter has it."""
    text = None
    for tag, name, off, size in ypac.epac(bg):
        if tag == 'STG' and name == sid:
            for i, raw in ypac.pach(bg[off:off + size]):
                d = ypac.maybe_unpack(raw)[0]
                if d[:4] == b'PACH':
                    for j, r2 in ypac.pach(d):
                        if j == 21201 + 2 * level:
                            text = ypac.maybe_unpack(r2)[0]
    return text


def wii_groups(path):
    """WWE '13's own member array, as dumped from an emulator's memory (big-endian: 18 groups 0x1180 apart, the counts at
    0x13B00): the developer's proof material, never shipped."""
    d = open(path, 'rb').read()
    per = struct.unpack_from('>I', d, 0x13B00)[0]
    return [[struct.unpack_from('>3fI', d, g * 0x1180 + 16 * i) for i in range(per)] for g in range(GROUPS)]


def main():
    a = sys.argv[1:]
    opts = {}
    for o in ('--check', '--wii'):
        if o in a:
            i = a.index(o)
            opts[o] = a[i + 1]
            del a[i:i + 2]
    if len(a) != 7:
        raise SystemExit(__doc__)
    bg, dolp, sid, level, jit0, rand0, out = a[0], a[1], a[2], int(a[3]), int(a[4]), int(a[5]), a[6]
    text = stand_quads(open(bg, 'rb').read(), sid, level)
    if text is None:
        raise SystemExit('stage %s has no part %d' % (sid, 21201 + 2 * level))
    k = K(Dol(open(dolp, 'rb').read()))
    members, sections, _ = fill(k, quad_rows(text), level, jit0)
    g = split(k, members)
    shuffle(k, g, rand0)
    write(out, level, g, sections, len(members), jit0, rand0)
    print('%s level %d: %d members, %d sections, %d groups of %d' % (sid, level, len(members), len(sections), GROUPS, len(g[0])))
    bad = 0
    if '--check' in opts:
        same = open(out, 'rb').read() == open(opts['--check'], 'rb').read()
        print('exe %s: %s' % (opts['--check'], 'THE SAME, byte for byte' if same else 'NOT THE SAME'))
        bad |= not same
    if '--wii' in opts:
        w = wii_groups(opts['--wii'])
        n = sum(len(x) for x in g)
        if [len(x) for x in w] != [len(x) for x in g]:
            print("WWE '13: %d per group, this %d: NOT THE SAME" % (len(w[0]), len(g[0])))
            bad = 1
        else:
            exact = sum(1 for x, y in zip(w, g) for p, q in zip(x, y) if struct.pack('>3fI', *p) == struct.pack('>3fI', *q))
            # (bit 31 is the frame's cull and bits 24-30 a member's facing, which the game turns toward the action a few
            #  groups a frame once the match runs: a dump taken after that differs there only)
            grid = sum(1 for x, y in zip(w, g) for p, q in zip(x, y) if p[:3] == q[:3] and (p[3] & 0xFFFFFF) == (q[3] & 0xFFFFFF))
            print("WWE '13's own array: %d of %d members byte for byte the same; %d the same but for the facing / cull byte" % (exact, n, grid))
            bad |= grid != n
    sys.exit(1 if bad else 0)


if __name__ == '__main__':
    main()
