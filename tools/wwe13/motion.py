"""Developer twin of src/main/wwe13/wwe13_motion.cpp: WWE '13's (Wii) crowd motions -- the bank /MOT/M3DA of the disc's
m2.pac -- read as the game reads them, written as the canonical JSON both sides make (test/wwe13_motion_test.cpp makes the
exe's; this compares).

The bank ("YMKs", little-endian), as measured on the USA disc (S3XE78), 2026-11-30:
  0x00  'YMKs', u16 1, ...
  0x10  256 bytes (not read by the audience's decoder)
  0x114 the table, 16 bytes a motion: u8 a, u8 sub, u16 id, u32 data offset, u32 frames, u32 (a stamp); it ends with the
        entry of id 0x7FFF; the motions' data follows it.
A motion: bytes under 0x60 skip that many block indexes; 0x60 + n is a block of n bytes (0x60 then a length byte: the
same, longer); block i is played at frame 2i (80736260). A block: an optional prefix (first byte under 0x20: that many + 2
bytes, skipped by the audience, 8073DB08), then commands (8073E034, the audience's mode 1):
  0x80 | n       every slot (mask 0x1FFFFF), with the root's place;      header 1 byte
  0x40 | n, m0, m1, m2  the slots in m (21 bits), n = (m2 & 0xC0) | (c & 0x3F), the root if m2 & 0x20;   header 4 bytes
  0x20 | slot, n one slot;                                                header 2 bytes
the move takes (n + 1) x 2 frames. Then a little-endian bit stream (8073DFF0) from the header's end: the root (three
signed values of the root width; x 0.02 at 12 bits, else x 0.01), then each slot in the mask by its type (808D5610;
for the audience slots 15 and 19 are 0x0E, 8073AE48), R = the turn width:
  0x0E  x (w_x bits) << (15 - w_x) - 0x4000, y (w_y - 1 bits) << (16 - w_y) - 0x4000, each kept as its high byte: (0, x, y)
  0x0A  (0, x as 0x0E's, 0);   3  (R bits, R - 1 bits, 0);   6  (0, R - 2 bits - 0x2000, R - 2 bits - 0x2000)
  2     (0, R - 1 bits - 0x8000, 0);   4  (0, 0, R bits);   else  (R bits) x 3        (each << (16 - R), as 16 bits)
The command ends at the next whole byte. Widths (8073D9B4, the audience): root 12, turn 12, w_y 8, w_x 7.

usage: motion.py <m2.pac> <main.dol> <out.json> [--check <the exe's .json>]      exit 0: the same
       motion.py <m2.pac> <main.dol> <out.json> --play <body 0> ... <body 5> [--check <the exe's .json>]
         the playback: each body (a DUMY part of 20000..20005) plays every sixth motion of the bank once through, each
         from frame 0; per motion an FNV-1a 64 of every update's local, world and skin matrices (float bits) and the
         last update's skin matrices (test/wwe13_motion_test.cpp --play makes the exe's)
"""
import json
import struct
import sys

sys.path.insert(0, __import__('os').path.dirname(__file__))
import ypac  # noqa: E402

SLOTS = 25


def dol_at(dol, a, n):
    offs = struct.unpack_from('>18I', dol, 0); addrs = struct.unpack_from('>18I', dol, 0x48); sizes = struct.unpack_from('>18I', dol, 0x90)
    for i in range(18):
        if sizes[i] and addrs[i] <= a and a + n <= addrs[i] + sizes[i]:
            return dol[offs[i] + a - addrs[i]:offs[i] + a - addrs[i] + n]
    raise ValueError('main.dol has no motion tables (not WWE \'13 USA?)')


def li(dol, a):
    w = struct.unpack('>I', dol_at(dol, a, 4))[0]
    if w >> 26 != 14 or (w >> 16) & 31:
        raise ValueError('main.dol isn\'t the expected program')
    v = w & 0xFFFF
    return v - 0x10000 if v & 0x8000 else v


def audience_format(dol):
    t = dol_at(dol, 0x808D5610, SLOTS)
    w = [li(dol, 0x8073D9E4), li(dol, 0x8073D9E8), li(dol, 0x8073D9EC)]
    types = [0x0E if j in (15, 19) else t[j] for j in range(SLOTS)]
    return {'types': types, 'root': w[0], 'rot': w[0], 'y': w[1], 'x': w[2]}


def bank_from_pac(pac):
    for tag, name, off, size in ypac.epac(pac):
        if tag == 'MOT' and name == 'M3DA':
            return pac[off:off + size]
    raise ValueError('m2.pac has no MOT/M3DA')


def read_bank(b):
    if b[:4] != b'YMKs':
        raise ValueError('not a YMKs motion bank')
    out = []
    o = 0x114
    while o + 16 <= len(b):
        a, sub, mid, off, frames = struct.unpack_from('<BBHII', b, o)
        o += 16
        if mid == 0x7FFF:
            return out, o
        out.append({'a': a, 'sub': sub, 'id': mid, 'off': off, 'frames': frames})
    raise ValueError("the bank's table has no end")


def bits(s, pos, n):
    q = pos >> 3
    w = (s[q] if q < len(s) else 0) | (s[q + 1] if q + 1 < len(s) else 0) << 8 | (s[q + 2] if q + 2 < len(s) else 0) << 16
    return (w >> (pos & 7)) & ((1 << n) - 1), pos + n


def angle(v, shift, minus):
    return ((v << shift) - minus) & 0xFFFF


def decode(b, data_at, e, f):
    keys = []
    cmds = []
    p = data_at + e['off']
    idx = 0
    R = f['rot']
    while idx <= e['frames']:
        c = b[p]
        if c < 0x60:
            idx += c; p += 1
            continue
        n = c - 0x60
        if c == 0x60:
            p += 1; n = b[p]
        s = b[p + 1:p + 1 + n]
        if s and s[0] < 0x20:            # the block's command list (s[0] + 1 bytes), walked by the bank's length table
            q = s[1:s[0] + 2]; c = 0     # (+0x10, 807334E8); the crowd acts on 7 (a play counted) and 1 n (play on from n)
            while c < len(q):
                L = b[0x10 + q[c]]
                if L <= 0:
                    break
                if q[c] == 7:
                    cmds.append([idx, 7, 0])
                elif q[c] == 1:
                    cmds.append([idx, 1, q[c + 1] if c + 1 < len(q) else 0])
                c += L
            s = s[s[0] + 2:]
        at = 0
        while at + 1 < len(s):
            cmd = s[at]
            if cmd & 0x80:
                hb, mask, cnt, root = 8, 0x1FFFFF, (cmd & 0x7F) + 1, True
            elif cmd & 0x40:
                b3 = s[at + 3]
                hb, mask, cnt, root = 32, s[at + 1] | s[at + 2] << 8 | (b3 & 0x1F) << 16, ((b3 & 0xC0) | (cmd & 0x3F)) + 1, bool(b3 >> 5 & 1)
            elif cmd & 0x20:
                hb, mask, cnt, root = 16, 1 << (cmd & 0x1F), s[at + 1] + 1, False
            else:
                raise ValueError('motion %d/%d: command %d isn\'t the audience\'s' % (e['id'], e['sub'], cmd))
            q = s[at:]
            pos = hb
            k = {'index': idx, 'frames': cnt * 2, 'mask': mask, 'slots': []}
            if root:
                half = (1 << f['root']) // 2 - 1
                r = []
                for _ in range(3):
                    v, pos = bits(q, pos, f['root'])
                    r.append(v - (1 << f['root']) if v > half else v)
                k['root'] = r
            for j in range(SLOTS):
                if not mask >> j & 1:
                    continue
                t = f['types'][j]
                if t == 0x0E:
                    v, pos = bits(q, pos, f['x']); x = angle(v, 15 - f['x'], 0x4000)
                    v, pos = bits(q, pos, f['y'] - 1); y = angle(v, 16 - f['y'], 0x4000)
                    a = [0, x & 0xFF00, y & 0xFF00]
                elif t == 0x0A:
                    v, pos = bits(q, pos, f['x']); a = [0, angle(v, 15 - f['x'], 0x4000) & 0xFF00, 0]
                elif t == 3:
                    v, pos = bits(q, pos, R); x = angle(v, 16 - R, 0)
                    v, pos = bits(q, pos, R - 1); a = [x, angle(v, 16 - R, 0), 0]
                elif t == 6:
                    v, pos = bits(q, pos, R - 2); y = angle(v, 16 - R, 0x2000)
                    v, pos = bits(q, pos, R - 2); a = [0, y, angle(v, 16 - R, 0x2000)]
                elif t == 2:
                    v, pos = bits(q, pos, R - 1); a = [0, angle(v, 16 - R, 0x8000), 0]
                elif t == 4:
                    v, pos = bits(q, pos, R); a = [0, 0, angle(v, 16 - R, 0)]
                else:
                    a = []
                    for _ in range(3):
                        v, pos = bits(q, pos, R); a.append(angle(v, 16 - R, 0))
                k['slots'].append([j, a])
            at += (pos + 7) // 8
            keys.append(k)
        p += n + 1
        idx += 1
    return {'id': e['id'], 'sub': e['sub'], 'a': e['a'], 'frames': e['frames'], 'keys': keys, 'cmds': cmds}



# ---------------------------------------------------------------------------------------------------------------------
# Playback (CMotionData mode 1 + CMotionHokan, 8073C5CC / 8073B8AC): the keys played into each slot's turn and the root's
# place, frame by frame, then each bone's local matrix (the model's array +0x9C), its world (+0xA0) and skin (+0xA4).
# The Wii's single-precision arithmetic is kept: every value is a float32, products of two floats are exact in a double,
# and a fused multiply-add (fmadds, ps_madds) is the double a * c + b rounded to a float. Matrices are 4x4 row-vector
# (translation in the last row), 16 floats.

def f32(x):
    return struct.unpack('<f', struct.pack('<f', x))[0]


def fma(a, c, b):          # fmadds / ps_madds: a * c + b
    return f32(a * c + b)


PI, PI2, NPI = f32(3.14159265358979), f32(6.28318530717959), f32(-3.14159265358979)


def play_tables(dol):
    """What the playback reads from main.dol: the sin/cos series (806CCE6C's 0x80864FE0), the slots' base turns (808D5630,
    set per slot at 8073A9A8), the slots' names (808D5780) and the turn unit (80073508, r2 - 0x7B04)."""
    co = struct.unpack('>12f', dol_at(dol, 0x80864FE0, 48))
    base = [struct.unpack('>3f', dol_at(dol, 0x808D5630 + 16 * j, 12)) for j in range(21)]
    names = []
    for j in range(21):
        p = struct.unpack('>I', dol_at(dol, 0x808D5780 + 4 * j, 4))[0]
        s = dol_at(dol, p, 16)
        names.append(s[:s.index(b'\0')].decode())
    unit = struct.unpack('>f', dol_at(dol, 0x808F32A0 - 0x7B04, 4))[0]
    tab = struct.unpack('>1024f', dol_at(dol, 0x8086B3A8, 4096))          # 80778710: 256 x (sin, cos, d sin, d cos)
    atn = struct.unpack('>66f', dol_at(dol, 0x808D7668, 264))             # 80778950: 33 x (atan, d atan)
    k = struct.unpack('>2f', dol_at(dol, 0x808F32A0 - 0x988, 8))          # 806CE098 / 806CE0E0: 2pi / 256, 256 / 2pi
    if names[0] != 'root' or abs(unit - 9.58738e-05) > 1e-9 or abs(k[1] - 40.7437) > 1e-4:
        raise ValueError('main.dol isn\'t the expected program')
    return {'sin': co[0::2], 'cos': co[1::2], 'base': base, 'names': names, 'unit': unit, 'tab': tab, 'atan': atn,
            'to_rad': k[0], 'to_idx': k[1]}


def sincos(T, x):          # 806CCE6C: the paired series, sin = x + sum a_k x^(2k+3), cos = 1 + sum b_k x^(2k+2)
    x2 = f32(x * x)
    ts, tc, s, c = x, 1.0, x, 1.0
    for k in range(6):
        ts = f32(ts * x2); tc = f32(tc * x2)
        s = fma(ts, T['sin'][k], s); c = fma(tc, T['cos'][k], c)
    return s, c


def wrap1(x):              # 8000AFE0 / 8000F3BC: one turn off when past +-pi
    if x > PI: return f32(x - PI2)
    if x < NPI: return f32(x + PI2)
    return x


def wrap2(x):              # 806CCDA0 / 806CCF38 / 806CD000: the same, then clamped to +-pi
    if x > PI:
        x = f32(x - PI2)
        return NPI if x < NPI else x
    if x < NPI:
        x = f32(PI2 + x)
        return PI if x > PI else x
    return x


def rot(T, axis, a):       # 806CCDA0 (x), 806CCF38 (y), 806CD000 (z)
    s, c = sincos(T, wrap2(a))
    if axis == 0: return [1.0, 0.0, 0.0, 0.0, 0.0, c, s, 0.0, 0.0, f32(-s), c, 0.0, 0.0, 0.0, 0.0, 1.0]
    if axis == 1: return [c, 0.0, f32(-s), 0.0, 0.0, 1.0, 0.0, 0.0, s, 0.0, c, 0.0, 0.0, 0.0, 0.0, 1.0]
    return [c, s, 0.0, 0.0, f32(-s), c, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0]


def euler_xyz(sx, cx, sy, cy, sz, cz):     # 806CD2E0 / 806CD638: Rx Ry Rz from the three sin/cos pairs
    return [f32(cz * cy), f32(sz * cy), f32(-sy), 0.0,
            fma(f32(cz * sy), sx, f32(-sz * cx)), fma(f32(sz * sy), sx, f32(cz * cx)), f32(sx * cy), 0.0,
            fma(f32(cz * sy), cx, f32(sz * sx)), fma(f32(sz * sy), cx, f32(-cz * sx)), f32(cx * cy), 0.0,
            0.0, 0.0, 0.0, 1.0]


def xyz(T, v):             # 806CD21C
    p = [sincos(T, wrap1(v[k])) for k in range(3)]
    return euler_xyz(p[0][0], p[0][1], p[1][0], p[1][1], p[2][0], p[2][1])


def mul(b, a):             # 800477EC: b . a (each row of b weights the rows of a: a multiply, then three fused adds)
    o = []
    for i in range(4):
        for j in range(4):
            r = f32(b[4 * i] * a[j])
            for k in range(1, 4):
                r = fma(b[4 * i + k], a[4 * k + j], r)
            o.append(r)
    return o


def vmul(v, m):            # 8001B568: the row vector v (4) . m
    return [fma(v[3], m[12 + j], fma(v[2], m[8 + j], fma(v[1], m[4 + j], f32(v[0] * m[j])))) for j in range(4)]


def transpose(m):          # 8008DC80
    return [m[4 * (j % 4) + j // 4] for j in range(16)]


def tsin(T, x):            # 806CE0DC -> 80778710: the library's table sine (256 steps a turn, linear between)
    v = f32(T['to_idx'] * x)
    a = abs(v)
    while a > 65536.0:
        a = f32(a - 65536.0)
    i = int(a)
    e = 4 * (i & 0xFF)
    r = f32(T['tab'][e] + f32(f32(a - float(i)) * T['tab'][e + 2]))
    return -r if v < 0.0 else r


def tcos(T, x):            # 806CE0EC -> 80778780
    a = abs(f32(T['to_idx'] * x))
    while a > 65536.0:
        a = f32(a - 65536.0)
    i = int(a)
    e = 4 * (i & 0xFF)
    return f32(T['tab'][e + 1] + f32(f32(a - float(i)) * T['tab'][e + 3]))


def tatan2(T, y, x):       # 806CE084 -> 80778950: the library's table atan2 (in 256ths of a turn), then to radians
    if x == 0.0 and y == 0.0:
        return 0.0
    if x >= 0.0:
        if y >= 0.0:
            n, d, base, sub = (y, x, 0.0, False) if x >= y else (x, y, 64.0, True)
        else:
            n, d, base, sub = (f32(-y), x, 0.0, True) if x >= -y else (x, f32(-y), -64.0, False)
    else:
        if y >= 0.0:
            n, d, base, sub = (y, f32(-x), 128.0, True) if -x >= y else (f32(-x), y, 64.0, False)
        else:
            n, d, base, sub = (f32(-y), f32(-x), -128.0, False) if -x >= -y else (f32(-x), f32(-y), -64.0, True)
    v = f32(f32(n / d) * 32.0)
    i = int(v)
    t = f32(T['atan'][2 * i] + f32(f32(v - float(i)) * T['atan'][2 * i + 1]))
    return f32(T['to_rad'] * f32(base - t if sub else base + t))


def target_matrix(T, a):   # 806CD56C: a full-turn slot's key, Rx Ry Rz of its three angles (0..65535 a turn), by the
    s = []                 # table sine / cosine (806CC724 / 806CC76C) of pi x angle / 32768
    for k in range(3):
        x = f32(f32(PI * a[k]) / 32768.0)
        s += [tsin(T, x), tcos(T, x)]
    return euler_xyz(*s)


def inverse(m):            # 806CCBA8: the inverse of a 3x4 matrix by its cofactors (None when its determinant is 0); the
    o = [0.0] * 16         # Wii's own sequence of float operations, register for register
    f8 = m[4]
    f2 = m[9]
    f9 = m[1]
    f0 = f32(f8 * f2)
    f29 = m[2]
    f6 = m[5]
    f7 = f32(f9 * f8)
    f11 = m[0]
    f4 = m[8]
    f1 = f32(f11 * f6)
    f24 = m[10]
    f0 = f32(f29 * f0)
    f10 = m[6]
    f3 = f32(f4 * f9)
    f27 = 0.0
    f0 = f32(f24 * f1 + f0)
    f5 = f32(f29 * f6)
    f1 = f32(f11 * f10)
    f0 = f32(f10 * f3 + f0)
    f0 = f32(-(f4 * f5 - f0))
    f0 = f32(-(f24 * f7 - f0))
    f12 = f32(-(f2 * f1 - f0))
    if f27 == f12:
        return None
    f26 = 1.0
    f25 = f32(f10 * f2)
    f28 = f32(f29 * f4)
    o[3] = f27
    f12 = f32(f26 / f12)
    f30 = m[13]
    o[7] = f27
    f31 = m[12]
    f13 = m[14]
    f0 = f32(f29 * f2)
    o[11] = f27
    f1 = f32(f10 * f4)
    o[15] = f26
    f29 = f32(f29 * f8)
    f27 = f32(-(f9 * f24 - f0))
    f26 = f32(-(f8 * f24 - f1))
    f25 = f32(f6 * f24 - f25)
    f9 = f32(f9 * f10 - f5)
    f5 = f32(-(f11 * f10 - f29))
    f1 = f32(f12 * f25)
    f10 = f32(f12 * f9)
    f9 = f32(f12 * f5)
    o[0] = f1
    f0 = f32(f12 * f26)
    f28 = f32(f11 * f24 - f28)
    o[2] = f10
    f5 = f32(f6 * f4)
    f4 = f32(-(f11 * f2 - f3))
    o[4] = f0
    f27 = f32(f12 * f27)
    f29 = f32(f12 * f28)
    o[6] = f9
    f3 = f32(f11 * f6 - f7)
    f2 = f32(f8 * f2 - f5)
    o[1] = f27
    f6 = f32(f12 * f4)
    f5 = f32(f12 * f3)
    o[5] = f29
    f7 = f32(f12 * f2)
    f1 = -f1
    o[9] = f6
    f0 = f32(f0 * f30)
    f3 = -f27
    o[8] = f7
    f2 = f32(f29 * f30)
    f4 = f32(f1 * f31 - f0)
    o[10] = f5
    f1 = -f10
    f0 = f32(f9 * f30)
    f2 = f32(f3 * f31 - f2)
    f3 = f32(-(f7 * f13 - f4))
    f0 = f32(f1 * f31 - f0)
    f1 = f32(-(f6 * f13 - f2))
    o[12] = f3
    f0 = f32(-(f5 * f13 - f0))
    o[13] = f1
    o[14] = f0
    return o


def bind(T, bones):
    """806F9E8C: each bone's bind local (806CD9DC: Rx Ry Rz of its turn, its place in the last row), its bind world (local .
    the parent's world) and that world's inverse (the model's +0xAC, which the skin matrices start from)."""
    local, world, inv = [], [], []
    for b in bones:
        r = [f32(x) for x in b['r']]
        m = xyz(T, r + [0.0])[:12] + [f32(b['t'][0]), f32(b['t'][1]), f32(b['t'][2]), 1.0]
        local.append(m)
        world.append(m if b['parent'] < 0 else mul(m, world[b['parent']]))
        inv.append(inverse(world[-1]))
    return local, world, inv


def world_skin(bones, local, inv):
    """8073A090 -> the model's update: world = local . the parent's world (the root's parent: the body's own place, none
    for the crowd's bodies), skin = inverse bind . world (806F0FBC)."""
    world = []
    for i, b in enumerate(bones):
        world.append(local[i] if b['parent'] < 0 else mul(local[i], world[b['parent']]))
    return world, [mul(inv[i], world[i]) for i in range(len(bones))]


class Slot:
    """One record of the motion skeleton (0x180 bytes in WWE '13; the offsets are its)."""
    def __init__(self, typ):
        self.type = typ
        self.cur = [0.0, 0.0, 0.0, 1.0]       # +0x00 the turn now (a full-turn slot: its blend parameter)
        self.rcur = [0.0, 0.0, 0.0, 1.0]      # +0x10 the place now (the root's and any slot moved with it)
        self.el = 0.0; self.el2 = 0.0         # +0x20 / +0x24 frames played of the turn / of the place
        self.tgt = [0.0, 0.0, 0.0, 1.0]       # +0x30 the key's turn (a full-turn slot: the blend from start to key)
        self.rtgt = [0.0, 0.0, 0.0, 1.0]      # +0x40 the key's place
        self.fr = 0.0; self.fr2 = 0.0         # +0x50 / +0x54 the frames the turn / the place takes
        self.start = [0.0, 0.0, 0.0, 1.0]     # +0x90 the turn the key starts from
        self.rstart = [0.0, 0.0, 0.0, 1.0]    # +0xA0 the place the key starts from
        self.mcur = IDENT[:]                  # +0xB0 a full-turn slot's matrix now
        self.mtgt = IDENT[:]                  # +0xF0 a full-turn slot's key matrix


IDENT = [1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0]


def key_turn(T, s, a, frames):
    """8073CBB8 + 8073CE20: a key's turn for one slot (a: three angles, 65536 a turn)."""
    s.tgt = [0.0, 0.0, 0.0, 1.0]
    s.el = 0.0; s.fr = float(frames)
    if s.type == 7:
        m90 = s.mcur[:]
        s.mtgt = target_matrix(T, a)
        mt = transpose(s.mtgt)
        u = vmul(vmul([1.0, 0.0, 0.0, 0.0], m90), mt)
        q = vmul(vmul([0.0, 0.0, -1.0, 0.0], m90), mt)
        e = f32(-0.0001)
        if u[1] >= e and u[2] >= e and u[1] <= -e and u[2] <= -e:
            p0 = 0.0; p1 = PI if u[0] < 0.0 else 0.0
        else:
            p0 = tatan2(T, u[1], f32(-u[2]))
            m = rot(T, 0, -p0); u = vmul(u, m); q = vmul(q, m)
            p1 = tatan2(T, f32(-u[2]), u[0])
            q = vmul(q, rot(T, 1, -p1))
        p2 = wrap1(f32(p0 + tatan2(T, q[1], f32(-q[2]))))
        s.tgt = [p0, p1, p2, 1.0]
        return
    for k in range(3):
        if not s.type >> k & 1:
            continue
        v = a[k] - 65536 if a[k] >= 32768 else a[k]
        s.tgt[k] = f32(v * T['unit'])
        s.start[k] = s.cur[k]
        if s.start[k] < s.tgt[k]:
            if f32(s.tgt[k] - s.start[k]) > PI: s.start[k] = f32(s.start[k] + PI2)
        elif f32(s.start[k] - s.tgt[k]) > PI:
            s.start[k] = f32(s.start[k] - PI2)


def key_place(s, raw):
    """8073DBD0 + 8073DF6C (the root's place of a key: raw x 0.02, x 10, 800165AC)."""
    s.rstart = s.rcur[:3] + [1.0]
    s.el2 = 0.0
    s.rtgt = [f32(f32(v * f32(0.02)) * f32(10.0)) for v in raw] + [1.0]


def blend_full(T, s, w):   # 8073B2E0: a full-turn slot, the key's matrix turned back by w of the way to the start
    if w < f32(0.01):
        w = f32(0.011)
    s.cur = [s.tgt[0], f32(w * s.tgt[1]), f32(w * s.tgt[2] - s.tgt[0]), s.cur[3]]
    m = rot(T, 0, wrap1(s.cur[0]))
    m = mul(rot(T, 1, wrap1(s.cur[1])), m)
    m = mul(rot(T, 0, wrap1(s.cur[2])), m)
    s.mcur = mul(m, s.mtgt)
    return s.mcur


def lerp_axis(s, k, w):    # cur = key - w x (key - start), fused (fnmsubs)
    s.cur[k] = f32(-(w * f32(s.tgt[k] - s.start[k]) - s.tgt[k]))


def blend_turn(T, s, w):   # 8073B494
    snap = w < f32(0.01)
    if snap:
        s.cur = s.tgt[:]
    t = s.type
    if t in (2, 0x0A, 4):
        k = 1 if t != 4 else 2
        if not snap: lerp_axis(s, k, w)
        s.cur[k] = wrap1(s.cur[k])
        return rot(T, k, s.cur[k])
    if t in (6, 0x0E):
        if not snap: lerp_axis(s, 1, w); lerp_axis(s, 2, w)
        s.cur[1] = wrap1(s.cur[1]); s.cur[2] = wrap1(s.cur[2])
        return mul(rot(T, 1, wrap1(s.cur[1])), rot(T, 2, wrap1(s.cur[2])))      # 806CD364: Ry . Rz
    if t == 3:
        if not snap: lerp_axis(s, 0, w); lerp_axis(s, 1, w)
        return xyz(T, s.cur)
    if not snap:           # 806CC958: start x w + key x (1 - w), all four
        v = f32(1.0 - w)
        s.cur = [fma(s.start[k], w, f32(s.tgt[k] * v)) for k in range(4)]
    return xyz(T, s.cur)


class Player:
    """One audience body's motion state (CMotionData + CMotionHokan) and its model's local matrices."""
    def __init__(self, T, types, bones):
        self.T = T
        self.bones = bones
        names = [b['name'] for b in bones]
        self.slots = [Slot(types[j]) for j in range(21)]
        self.bone = [names.index(n) if n in names else -1 for n in T['names']]   # slot -> the body's bone by name (8001CDC0)
        self.base = [xyz(T, list(T['base'][j]) + [0.0]) if self.bone[j] >= 0 else IDENT[:] for j in range(21)]   # 8073A9A8
        self.local, _, self.inv = bind(T, bones)
        self.frame = 0.0; self.speed = 1.0; self.snap = 0; self.snap_count = 0
        self.motion = None
        self.plays = 0                         # the plays counted by the motions' command 7 (the chooser reads them)

    def play(self, motion, frame=0.0):
        self.motion = motion; self.frame = frame
        self.blocks = {}
        for k in motion['keys']:
            self.blocks.setdefault(k['index'], []).append(k)
        self.cmds = {}
        for i, c, a in motion.get('cmds', []):
            self.cmds.setdefault(i, []).append((c, a))

    def step_keys(self, step):
        """8073C5CC (the audience: one call an update): an odd frame steps one; an even frame plays block frame / 2."""
        fi = int(self.frame)
        if fi & 1:
            self.frame = f32(self.frame + 1.0)
            return 0
        idx = fi >> 1
        if idx >= self.motion['frames']:
            return -1
        self.frame = fma(self.speed, step, self.frame)
        for _ in range(8):
            jump = None
            for c, a in self.cmds.get(idx, []):      # the block's commands first (807334E8)
                if c == 7:
                    self.plays += 1                  # 80735E58: the body's play count (+0x160)
                else:
                    jump = a                         # 807348C8: frame 2n (8073A574), the block played at once (8073C714)
                    break
            if jump is None or jump > self.motion['frames']:
                break
            idx = jump
            self.frame = fma(self.speed, step, float(2 * jump))
        for k in self.blocks.get(idx, []):
            if 'root' in k:
                key_place(self.slots[0], k['root']); self.slots[0].fr2 = float(k['frames'])
            for j, a in k['slots']:
                if j < 21:
                    key_turn(self.T, self.slots[j], a, k['frames'])
        return 1

    def step_pose(self, step):
        """8073B8AC: each slot's turn and place played on by step, then the model's local matrices."""
        if self.snap_count > 0:
            self.snap_count -= 1; self.snap = 1
        tmp = [None] * 21
        for j, s in enumerate(self.slots):
            if self.bone[j] < 0:
                continue
            s.el = fma(self.speed, step, s.el)
            t = 0.0 if s.fr == 0.0 else f32(s.el / s.fr)
            if t > 1.0: t = 1.0
            if s.fr == 1.0 and t < 1.0: t = 0.0
            if self.snap: t = 1.0
            w = f32(1.0 - t)
            tmp[j] = blend_full(self.T, s, w) if s.type == 7 else blend_turn(self.T, s, w)
            if j == 0 or s.fr2 != 0.0:
                if self.snap:                     # (8073BB10: the audience's Hokan +0x714 is set)
                    s.el2 = 0.0
                s.el2 = fma(self.speed, step, s.el2)
                e = 0.0 if (s.fr2 == 1.0 and s.el2 < 1.0) else s.el2
                if s.el2 >= s.fr2:
                    s.rcur = s.rtgt[:]
                elif s.el2 < s.fr2:
                    u = f32(e / s.fr2); v = f32(1.0 - u)
                    s.rcur = [fma(s.rtgt[k], u, f32(s.rstart[k] * v)) for k in range(4)]
                if self.snap:
                    s.rcur = s.rtgt[:]; s.rstart = s.rtgt[:]
        self.snap = 0
        for j, s in enumerate(self.slots):
            b = self.bone[j]
            if b < 0:
                continue
            m = mul(tmp[j], self.base[j])
            row3 = self.local[b][12:16]
            if j == 0 or s.fr2 != 0.0:
                row3 = s.rcur[:3] + [1.0]
            self.local[b] = m[:12] + row3

    def update(self, step=2.0):
        """One WWE '13 update (30 a second; step 2): the keys, then the pose. Past its last block the motion starts again
        from frame 0 in the same update. Returns 1 when it started again."""
        r = self.step_keys(step)
        if r == -1:
            self.frame = 0.0
            self.step_keys(step)
        self.step_pose(step)
        return 1 if r == -1 else 0




def fnv(h, fs):
    for b in struct.pack('<%df' % len(fs), *fs):
        h = ((h ^ b) * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def play_run(motions, T, types, bodies):
    out = []
    for i, bones in enumerate(bodies):
        P = Player(T, types, bones)
        for mi in range(i, len(motions), 6):
            m = motions[mi]
            P.play(m, 0.0)
            h = 0xCBF29CE484222325
            n = 0
            while True:
                n += 1
                again = P.update()
                world, sk = world_skin(P.bones, P.local, P.inv)
                for arr in (P.local, world, sk):
                    for x in arr:
                        h = fnv(h, x)
                if again or n > m['frames'] + 2:
                    break
            out.append({'body': i, 'id': m['id'], 'sub': m['sub'], 'updates': n, 'fnv': '%016x' % h, 'skin': sk})
    return out


def main():
    a = sys.argv[1:]
    chk = None
    if '--check' in a:
        i = a.index('--check')
        chk = a[i + 1]
        del a[i:i + 2]
    bodies = None
    if '--play' in a:
        i = a.index('--play')
        import body as bodymod
        bodies = [bodymod.read(open(x, 'rb').read())['bones'] for x in a[i + 1:i + 7]]
        del a[i:i + 7]
    bank = bank_from_pac(open(a[0], 'rb').read())
    dol = open(a[1], 'rb').read()
    f = audience_format(dol)
    ents, data_at = read_bank(bank)
    out = [decode(bank, data_at, e, f) for e in ents]
    if bodies:
        out = play_run(out, play_tables(dol), f['types'], bodies)
        print('%d motions played, %d updates' % (len(out), sum(r['updates'] for r in out)))
    else:
        print('%d motions, %d keys' % (len(out), sum(len(m['keys']) for m in out)))
    json.dump(out, open(a[2], 'w'))
    if chk:
        same = json.loads(json.dumps(out)) == json.load(open(chk))
        print('exe %s: %s' % (chk, 'THE SAME, number for number' if same else 'NOT THE SAME'))
        sys.exit(0 if same else 1)


if __name__ == '__main__':
    main()
