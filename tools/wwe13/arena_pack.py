"""Developer twin (wwe13) of the game's arena maker (src/main/wwe13/wwe13_arena.cpp, which makes the file at the first start
from the player's own disc): a WWE '13 (Wii) arena's own pieces -- its set and its crowd -- as the game's file has them, byte
for byte (src/main/wwe13/test/wwe13_arena_test.cpp checks it). The file is made from the developer's disc and never ships.

What it holds (little-endian), the arena's rigid parts (yobj.py) put into No Mercy's world:
  "W13A", u32 version 5, u32 textures, u32 points, u32 indices, u32 draws
  textures: u32 w, u32 h, then w x h RGBA8 (tpl.decode: as GX's hardware decodes them)
  points:   float x, y, z (No Mercy's world), float s, t (0..1 across the picture, GX's as they are: t 0 at its first row,
            the row tpl.decode puts first), u8 r, g, b, a (the point's own colour: its mesh's colour array, the GX channel's
            material colour), float nx, ny, nz (its normal, turned as the point)
  indices:  u32 each, three a triangle
  draws:    u32 texture, u32 first index, u32 index count, u32 flags (the part's own draw flags, its stage's part 50001:
            1 added "a", 2 blended "s" / "k", 4 no depth write "z", 8 "l(n)" (its own ambient), 16 in a match only by the move
            camera "w", 32 left out in heavy match types "x", 64 in a match only "g", 128 blended before the shadows "k"; 0 a
            solid part; wwe13crowd step 13: 512 a movie screen -- its texture 0xFFFFFFFF, none of the file's: its picture is the
            entrant's video -- and 1024 a screen's still picture, a "g" part on a movie screen's place), u32 piece (0 the set, 1 the crowd: a picture whose name has a CROWD part), u32 its ambient register
            (0x00RRGGBB: the stage light model's node 44503 colour, or for an l(n) part node n's -- x 255 x 2, clamped)
  lights:   u32 n (3), then n x (u32 colour register 0x00RRGGBB, float x, y, z its place in the camera's space, WWE '13's
            units), then float the scale (No Mercy's world units to one of WWE '13's)
The light is WWE '13's own for a stage model in a match (light_rules below; docs/WWE13.md "The stage's light, as WWE '13 sets
it"): GX's colour channel lit, the point's own colour its material, the ambient register its draw's, the three lights of the
stage light model (part 30000, nodes 44500..44502: colour x 510 / 255 / 510, clamped; each a direction (0, 1, 0) turned about
x by its node, placed at 1e6 along it in the camera's space -- so they turn with the camera). The native view lights each point
by them every update as GX does (per point, clamp diffuse, no attenuation). No x2 and no material colour: neither is WWE '13's.
No Mercy's world from WWE '13's: a half turn about z (WWE '13's y points down, and keeping x would mirror it) and a scale,
by default 0.836 -- WWE '13's ring base (+-335) on No Mercy's mat (+-280; data/arenaport RINGSIDE.md).

Which parts are the stage's models, and where its barricade's corners stand, are WWE '13's own rules, read from the player's
own sys/main.dol (stage_rules below; docs/WWE13.md "Every piece the stage draws"): the stage loader (8013994C..80139980) makes a
model of every part 0 .. N-1 the stage has (N from its loop's compare, 0xC7: the ring's parts 950.., the Titantron's movie
screens 803 / 808, the cross, the blood and the weapons' shadow are other systems' parts); its barricade (80139E88) puts the
skinned corner parts 190 + i, and with each the part 194 + i (a sign on that corner, where the stage has one), at the i-th place
of a table of four (x, y, z, 1) in its program (0x808302F0, read from the code at 80139EA8 / 80139EB0), a translation only.
Skinned parts (yobj.py) are drawn in their bind pose: the corners' bones only move when the barricade is hit (CStageBarricade).

usage: arena_pack.py <bg.pac> <stage id, e.g. 0030> <out.bin> [scale [nofit | w13_foot w13_top w13_height nm_foot nm_top nm_height
                     [w13_back nm_back]]] --dol <main.dol>     (the recipe's "scale" and "fit": w13_ramp, nm_ramp, stage_back;
                     Raw '98's: 0.95 nofit -- the defaults below are the maker's own)
       [--ringfit ...] [--far ...] [--ring mat_edge mat_height post rope_corner rope0 rope1 rope2 ropes_out.txt] [--screens name,name]
                     (--ring, wwe13crowd step 9: the recipe's "ring" -- WWE '13's ring art on No Mercy's ring, ring.py; its
                     pieces after the stage's draws, the ropes' four colours to ropes_out.txt, or "none" when the stage's ring
                     can't be made)
"""
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ring  # noqa: E402
import tpl  # noqa: E402
import yobj  # noqa: E402
import ypac  # noqa: E402

# No Mercy's own walk in its RAW IS WAR arena (measured from the QA state, 2026-11-28: the men's y along z): flat from the ring
# to z 1500, the ramp up to 160 at z 2300, the stage from there. WWE '13's aisle parts (the ramp, its fences, the stage set: a
# part that begins past the barricade, z >= 900 in WWE '13's units, and ends before the back stands) are fitted onto it: WWE '13's
# ramp (foot 787, top 2124 at 150, No Mercy's units) onto 1500..2300, everything behind the ramp's top moved back with it
# (or, with a stage back, the deck up to WWE '13's stage entrance onto the back of No Mercy's walkable stage, the set behind
# moved whole), and its heights up to the stage's onto the 160 stage, the set above moved whole. The rest (the ring area, the
# barricades, the floor, the stands, the roof) is as it is. (The maker's defaults; the recipe's own on the command line.)
NM_RAMP = [1500.0, 2300.0, 160.0]
W13_RAMP = [787.0, 2124.0, 150.0]
BACK = [0.0, 0.0]          # (WWE '13's stage entrance, No Mercy's walkable stage's back; 0: none)


def aisle_z(z):
    a0, a1 = W13_RAMP[0], W13_RAMP[1]
    b0, b1 = NM_RAMP[0], NM_RAMP[1]
    if z <= a0:
        return z + (b0 - a0)
    if z <= a1:
        return b0 + (z - a0) * (b1 - b0) / (a1 - a0)
    a2, b2 = BACK
    if a2 > a1 and b2 > b1:
        if z <= a2:
            return b1 + (z - a1) * (b2 - b1) / (a2 - a1)
        return z + (b2 - a2)
    return z + (b1 - a1)


def aisle_y(y):
    h, g = W13_RAMP[2], NM_RAMP[2]
    return y * g / h if y <= h else y + (g - h)


# The stage's part 50001: each part's draw flags, one line a part ("67 a z l(44600) n p"; the file's own legend: s blended,
# a added, k blended before the shadows, z no depth write, l(n) the light it takes, w in a match only by the move camera,
# x left out in heavy match types, g in a match only, ...). A part it doesn't list is solid, unlit. The ring's centre cross
# and the blood decal (the ring's and the match's own) and the weapons' shadow (kyouki_shd) aren't the arena's: not drawn.
SKIP = ('cross', 'blood', 'kyouki')
CROWD = ('audi',)
ADDED, BLENDED, NO_Z, LIT, MOVE_CAM, HEAVY_OFF, GAME_ONLY, BEFORE_SHADOWS = 1, 2, 4, 8, 16, 32, 64, 128
EVENTS_ONLY = 256     # ("e": shown in events only -- never in a match: not made into the arena)
# (wwe13crowd step 13) a movie screen's draw (no picture of the file's: SCREEN_PICTURE) and a screen's still picture
# (maker 17) CULL_BACK: single-sided material (YOBJ material +0xC bit 0 clear -> GX_CULL_BACK)
MOVIE_SCREEN, SCREEN_STILL, CULL_BACK, SCREEN_PICTURE = 512, 1024, 2048, 0xFFFFFFFF
SCREENS = ()          # (--screens: the recipe's "screens", picture names of the stage's movie screens)


def part_flags(text):
    """{part: flags} from part 50001's text."""
    out = {}
    for line in text.decode('latin1').split('\n'):
        w = line.replace('\t', ' ').split()
        if not w or not w[0].isdigit():
            continue
        f = 0
        for t in w[1:]:
            k = t.split('(')[0]
            if k == 'a': f |= ADDED
            elif k == 's': f |= BLENDED
            elif k == 'k': f |= BLENDED | BEFORE_SHADOWS
            elif k == 'z': f |= NO_Z
            elif k == 'l': f |= LIT
            elif k in ('w', 'wh'): f |= MOVE_CAM
            elif k == 'x': f |= HEAVY_OFF
            elif k == 'g': f |= GAME_ONLY
            elif k == 'e': f |= EVENTS_ONLY
        out[int(w[0])] = f
    return out


def rank(f):
    # (solid, then the blended (k's before the others: before the shadows), then the added)
    return 3 if f & ADDED else 1 if f & BEFORE_SHADOWS else 2 if f & BLENDED else 0


def f32(v):
    return struct.unpack('<f', struct.pack('<f', v))[0]


def yobj_bones(d):
    """YOBJ bone array: [(t, r, parent), ...]."""
    y = d.find(b'YOBJ')
    if y < 0:
        return []
    B = y + 8
    nb, at = struct.unpack_from('>2I', d, B + 8)
    out = []
    for i in range(nb):
        b = B + at + 80 * i
        t = struct.unpack_from('>3f', d, b + 16)
        r = struct.unpack_from('>3f', d, b + 32)
        parent = struct.unpack_from('>i', d, b + 48)[0]
        out.append((t, r, parent))
    return out


def mat_mul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(4)) for j in range(4)] for i in range(4)]


def bone_local(t, r):
    sx, cx = math.sin(r[0]), math.cos(r[0])
    sy, cy = math.sin(r[1]), math.cos(r[1])
    sz, cz = math.sin(r[2]), math.cos(r[2])
    return [
        [cz * cy, sz * cy, -sy, 0.0],
        [cz * sy * sx - sz * cx, sz * sy * sx + cz * cx, sx * cy, 0.0],
        [cz * sy * cx + sz * sx, sz * sy * cx - cz * sx, cx * cy, 0.0],
        [float(t[0]), float(t[1]), float(t[2]), 1.0],
    ]


def apply_rigid_bones(d, meshes):
    """Transform unskinned rigid meshes by their chained YOBJ bone world matrix (maker 17)."""
    try:
        bones = yobj_bones(d)
    except struct.error:
        return
    if not bones:
        return
    n = len(bones)
    world = [None] * n
    state = [0] * n
    is_id = [True] * n

    def build(i):
        if state[i] == 2:
            return
        if state[i] == 1:
            world[i] = [[1.0 if r == c else 0.0 for c in range(4)] for r in range(4)]
            is_id[i] = True
            return
        state[i] = 1
        t, r, p = bones[i]
        local_nz = any(v != 0.0 for v in t) or any(v != 0.0 for v in r)
        M = bone_local(t, r)
        ident = not local_nz
        if 0 <= p < n and p != i:
            build(p)
            if not is_id[p]:
                M = mat_mul(M, world[p])
                ident = False
        world[i] = M
        is_id[i] = ident
        state[i] = 2

    for i in range(n):
        build(i)
    for m in meshes:
        if m.skinned or m.bone >= n or is_id[m.bone]:
            continue
        M = world[m.bone]
        m.pos = [
            (f32(p[0] * M[0][0] + p[1] * M[1][0] + p[2] * M[2][0] + M[3][0]),
             f32(p[0] * M[0][1] + p[1] * M[1][1] + p[2] * M[2][1] + M[3][1]),
             f32(p[0] * M[0][2] + p[1] * M[1][2] + p[2] * M[2][2] + M[3][2]))
            for p in m.pos
        ]
        m.nrm = [
            (f32(nm[0] * M[0][0] + nm[1] * M[1][0] + nm[2] * M[2][0]),
             f32(nm[0] * M[0][1] + nm[1] * M[1][1] + nm[2] * M[2][1]),
             f32(nm[0] * M[0][2] + nm[1] * M[1][2] + nm[2] * M[2][2]))
            for nm in m.nrm
        ]


def dol_at(dol, a, n):
    offs = struct.unpack_from('>18I', dol, 0); addrs = struct.unpack_from('>18I', dol, 0x48); sizes = struct.unpack_from('>18I', dol, 0x90)
    for i in range(18):
        if sizes[i] and addrs[i] <= a and a + n <= addrs[i] + sizes[i]:
            return dol[offs[i] + a - addrs[i]:offs[i] + a - addrs[i] + n]
    raise ValueError("main.dol isn't WWE '13's program")


def imm(dol, a, top):
    """The low 16 bits of the instruction at a, whose top 16 bits must be top (its opcode and registers): the program's own number."""
    w = struct.unpack('>I', dol_at(dol, a, 4))[0]
    if w >> 16 != top:
        raise ValueError("main.dol isn't WWE '13's program (%08x at %08x)" % (w, a))
    return w & 0xFFFF


def stage_rules(dol):
    """WWE '13's stage loader and barricade, read from its program: (the first part that isn't the stage's model, the corners'
    first part, their signs' first part, [(x, y, z)] the corners' places)."""
    end = imm(dol, 0x8013997C, 0x281E)                               # cmplwi r30, N: the loader's parts 0 .. N-1
    base = imm(dol, 0x80139B90, 0x9363)                              # stw r27, base(r3): the stage's model array
    first = (imm(dol, 0x80139EC0, 0x835C) - base) // 4               # lwz r26, model[190 + i]
    extra = (imm(dol, 0x80139EC4, 0x833C) - base) // 4               # lwz r25, model[194 + i]
    hi, lo = imm(dol, 0x80139EA8, 0x3FA0), imm(dol, 0x80139EB0, 0x3BBD)   # lis r29 / addi r29, r29: the table
    table = ((hi << 16) + (lo - 0x10000 if lo & 0x8000 else lo)) & 0xFFFFFFFF
    n, stride = imm(dol, 0x80139F04, 0x2C1B), imm(dol, 0x80139F08, 0x3BFF)   # cmpwi r27, 4 / addi r31, r31, 0x10
    places = [struct.unpack('>3f', dol_at(dol, table + stride * i, 12)) for i in range(n)]
    return end, first, extra, places


def light_rules(dol):
    """How WWE '13 lights a stage model in a match, read from its program (wwe13_arena.cpp light_rules; docs/WWE13.md "The
    stage's light, as WWE '13 sets it"): a dict of its numbers."""
    def s16(v): return v - 0x10000 if v & 0x8000 else v
    r2 = (imm(dol, 0x8000428C, 0x3C40) << 16) | imm(dol, 0x80004290, 0x6042)       # lis r2 / ori r2, r2: the SDA2 base

    def sda(a, top):                                                                  # lfs fN, d(r2): its constant
        return struct.unpack('>f', dol_at(dol, (r2 + s16(imm(dol, a, top))) & 0xFFFFFFFF, 4))[0]
    L = {'node_base': (s16(imm(dol, 0x80741284, 0x3FBE)) << 16) + s16(imm(dol, 0x8074128C, 0x3BBD))}
    col0, amb = imm(dol, 0x8070A980, 0xC023), imm(dol, 0x8070AA14, 0xC003)           # lfs f1, 0x80(r3) / lfs f0, 0xB0(r3)
    L['count'] = imm(dol, 0x8070A9FC, 0x2C1B)                                         # cmpwi r27, 3
    d = (imm(dol, 0x8070A928, 0xC3A4), imm(dol, 0x8070A944, 0xC3A5), imm(dol, 0x8070A95C, 0xC3A5))
    L['other_light'] = imm(dol, 0x806F2A94, 0x2819)                                   # cmplwi r25, 1
    L['scale_one'] = sda(0x806F2AC0, 0xC022); L['scale_two'] = sda(0x806F2AC8, 0xC022)
    L['clamp'] = sda(0x806F29CC, 0xC3E2); L['flip'] = sda(0x806F299C, 0xC382); L['dist'] = sda(0x806F29AC, 0xC3A2)
    L['amb_mul'] = sda(0x806F2D78, 0xC022); L['amb_unit'] = sda(0x806E7E30, 0xC002)
    if col0 < 0x40 or (col0 - 0x40) % 0x10 or amb < 0x40 or (amb - 0x40) % 0x10 or d != (0xC0, 0xD0, 0xE0) or not 0 < L['count'] <= 3:
        raise ValueError("main.dol isn't WWE '13's program (its stage light)")
    L['first_slot'], L['amb_slot'] = (col0 - 0x40) // 0x10, (amb - 0x40) // 0x10
    return L


def light_model(m):
    """The stage's light model (part 30000): {node name: (rgb or None, x turn or None)} -- its colour track (kind 1, id
    0x72F8C451) and its turn track (kind 33, id 0x5CF4BFA7: list 0 a turn about x, 0x80000000 a half turn; list 1 never set)."""
    be = lambda o: struct.unpack_from('>I', m, o)[0]
    d, mot = be(8), be(12)
    n = struct.unpack_from('>H', m, d + 2)[0]
    out = {}
    for i in range(n):
        nd = d + 0x28 * (1 + i)
        name = m[nd + 4:nd + 0x24].split(b'\0')[0].decode('latin1')
        y = mot + be(d + 0x28 * (n + 1) + 0x28 * i + 0x24)
        if m[y:y + 4] != b'YANM':
            continue
        rgb = turn = None
        t = y + 0x10
        for _ in range(struct.unpack_from('>H', m, y + 10)[0]):
            size, kind, tid = be(t) & 0xFFFFFF, m[t], be(t + 4)

            def keys(lst):
                ko, kc = y + 8 + be(t + 8 + 8 * lst), be(t + 12 + 8 * lst)
                return [be(ko + 8 * q) for q in range(kc)]
            if kind == 1 and tid == 0x72F8C451 and size == 0x20:
                if any(keys(0)):
                    raise ValueError('light %s changes its colour: not ported' % name)
                rgb = struct.unpack_from('>3f', m, t + 0x14)
            elif kind == 33 and tid == 0x5CF4BFA7 and size == 0x28:
                a, b = keys(0), keys(1)
                if any(x != a[0] for x in a):
                    raise ValueError('light %s turns: not ported' % name)
                if any(b):
                    raise ValueError('light %s has a second turn: not ported' % name)
                turn = (a[0] - (1 << 32) if a and a[0] & 0x80000000 else a[0]) if a else 0
            if not size:
                break
            t += size
        out[name] = (rgb, turn)
    return out


def amb_of(L, rgb):
    """The ambient register WWE '13 makes of a colour: x amb_unit (806E7E30), x amb_mul, clamped, truncated (806F28A0)."""
    v = 0
    for c in range(3):
        u = f32(f32(f32(rgb[c]) * L['amb_unit']) * L['amb_mul'])
        v |= (255 if u >= L['clamp'] else int(u)) << (16 - 8 * c)
    return v


def part_lights(text):
    """{part: n} of part 50001's l(n)."""
    out = {}
    for line in text.decode('latin1').split(chr(10)):
        w = line.split()
        if not w or not w[0].isdigit():
            continue
        for t in w[1:]:
            if len(t) >= 3 and t[:2] == 'l(':
                n, q = 0, 2
                while q < len(t) and t[q].isdigit():
                    n = n * 10 + int(t[q]); q += 1
                out[int(w[0])] = n
                break
    return out


# The stage's far crowd -- WWE '13's lowest tier, its painted people (the recipe's "far_tier": pictures by name: the corner
# sections' rows of 2D people fleet_2d_audi, the upper deck's crowd photo st_sheat02) -- is not made: its places are given to
# the card crowd as more stand quads (far rows: the stands' file takes them after the stage's own, wwe13_stands.cpp), and a
# sloped band of it (the upper deck) keeps its surface with the stage's own seat picture (the recipe's "seat_picture", at the
# size the stage draws it: seat_density). A deliberate difference from WWE '13 (docs/WWE13.md "The far crowd as cards").
FAR = ()
SEAT_PICTURE = ''


def vertical(p):
    """A standing triangle (a row of 2D people on its step) rather than a sloped one: its normal more level than not."""
    a = [p[1][k] - p[0][k] for k in range(3)]
    b = [p[2][k] - p[0][k] for k in range(3)]
    n = (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
    return abs(n[1]) * 2.0 < math.sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2])


def _unit_normal(p):
    a = [p[1][k] - p[0][k] for k in range(3)]
    b = [p[2][k] - p[0][k] for k in range(3)]
    n = (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
    l = math.sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2])
    return (n[0] / l, n[1] / l, n[2] / l) if l > 1e-12 else (0.0, 0.0, 0.0)


def far_quads(far):
    """The far triangles paired into quads (two triangles sharing an edge, both standing or both sloped; in their order, each
    with the first later one that fits), each (vertical, points (3 or 4), the triangles' indices)."""
    used = [False] * len(far)
    out = []
    for i, (tri, _, _) in enumerate(far):
        if used[i]:
            continue
        used[i] = True
        pa = [tuple(c[0]) for c in tri]
        va = vertical(pa)
        na = (0.0, 0.0, 0.0) if va else _unit_normal(pa)
        pts, mine = list(pa), [i]
        for j in range(i + 1, len(far)):
            if used[j]:
                continue
            pb = [tuple(c[0]) for c in far[j][0]]
            if len(set(q for q in pb if q in pa)) == 2 and vertical(pb) == va:
                extras = [q for q in pb if q not in pa]
                if not extras:
                    continue
                extra = extras[0]
                if not va:
                    nb = _unit_normal(pb)
                    if abs(na[0] * nb[0] + na[1] * nb[1] + na[2] * nb[2]) <= 0.998:
                        continue
                    ys = sorted([pa[0][1], pa[1][1], pa[2][1], extra[1]])
                    gap = ys[2] - ys[1]
                    if gap <= 1.0 or (ys[1] - ys[0]) >= 0.5 * gap or (ys[3] - ys[2]) >= 0.5 * gap:
                        continue
                used[j] = True
                pts.append(extra)
                mine.append(j)
                break
        out.append((va, pts, mine))
    return out


def corners_of(va, pts):
    """A far quad's stand quad (WWE '13's c0 c1 the first row's edge, c2 c3 the last's), or None (too small to seat anyone).
    A sloped one: its back (the higher) edge to its front edge; a triangle: its level edge to its apex. A standing one: one row
    along its foot, the last row's edge one unit toward the ring."""
    if va:
        lo = sorted(range(len(pts)), key=lambda k: -pts[k][1])[:2]
        b0, b1 = list(pts[lo[0]]), list(pts[lo[1]])
        y = max(b0[1], b1[1])
        b0[1] = b1[1] = y
        a = [pts[1][k] - pts[0][k] for k in range(3)]
        b = [pts[2][k] - pts[0][k] for k in range(3)]
        nx, nz = a[1] * b[2] - a[2] * b[1], a[0] * b[1] - a[1] * b[0]
        ln = math.sqrt(nx * nx + nz * nz)
        if ln == 0:
            return None
        nx, nz = nx / ln, nz / ln
        mx, mz = (b0[0] + b1[0]) / 2.0, (b0[2] + b1[2]) / 2.0
        if nx * -mx + nz * -mz < 0:
            nx, nz = -nx, -nz
        c = [b0, b1, [f32(b0[0] + nx), y, f32(b0[2] + nz)], [f32(b1[0] + nx), y, f32(b1[2] + nz)]]
    else:
        o = sorted(range(len(pts)), key=lambda k: pts[k][1])
        if len(pts) == 4:
            c0, c1 = pts[o[0]], pts[o[1]]
            f0, f1 = pts[o[2]], pts[o[3]]
            d0 = d1 = 0.0
            for k in range(3):
                d0 += (f0[k] - c0[k]) * (f0[k] - c0[k])
                d1 += (f1[k] - c0[k]) * (f1[k] - c0[k])
            c = [list(c0), list(c1), list(f0), list(f1)] if d0 <= d1 else [list(c0), list(c1), list(f1), list(f0)]
        else:
            y0, y1, y2 = (pts[o[k]][1] for k in range(3))
            if y1 - y0 <= y2 - y1:
                c = [list(pts[o[0]]), list(pts[o[1]]), list(pts[o[2]]), list(pts[o[2]])]
            else:
                c = [list(pts[o[1]]), list(pts[o[2]]), list(pts[o[0]]), list(pts[o[0]])]
    if (c[1][0] - c[0][0]) * (c[1][0] - c[0][0]) + (c[1][2] - c[0][2]) * (c[1][2] - c[0][2]) < 1.0:
        return None
    if (c[1][0] - c[0][0]) * (c[2][2] - c[0][2]) - (c[1][2] - c[0][2]) * (c[2][0] - c[0][0]) > 0:
        c = [c[1], c[0], c[3], c[2]]                     # (WWE '13's quads' turn: the first row's edge clockwise seen from above)
    return c


def row_text(c):
    """A stand quad as the stage's part 21201 has it: x z height, a corner (WWE '13's units / 10; height up)."""
    return '  '.join('%.9g %.9g %.9g' % (p[0] / 10.0, p[2] / 10.0, -p[1] / 10.0) for p in c) + chr(10)


def seat_density(samples):
    """The stage's seat picture's size in the world: the mean length of one uv unit along u and along v over the triangles
    it is drawn on (each triangle's points P and uvs U: dP/du, dP/dv)."""
    su = sv = 0.0
    n = 0
    for P, U in samples:
        e1 = [P[1][k] - P[0][k] for k in range(3)]
        e2 = [P[2][k] - P[0][k] for k in range(3)]
        du1, dv1 = U[1][0] - U[0][0], U[1][1] - U[0][1]
        du2, dv2 = U[2][0] - U[0][0], U[2][1] - U[0][1]
        det = du1 * dv2 - du2 * dv1
        if det == 0:
            continue
        pu = [(e1[k] * dv2 - e2[k] * dv1) / det for k in range(3)]
        pv = [(e2[k] * du1 - e1[k] * du2) / det for k in range(3)]
        su += math.sqrt(pu[0] * pu[0] + pu[1] * pu[1] + pu[2] * pu[2])
        sv += math.sqrt(pv[0] * pv[0] + pv[1] * pv[1] + pv[2] * pv[2])
        n += 1
    return (su / n, sv / n) if n else None


def seat_uv(c, p, dens):
    """A sloped far point's uv in the seat picture: along the row (c0 to c1, level) and down the slope (toward c2), at the
    stage's own size."""
    rx, rz = c[1][0] - c[0][0], c[1][2] - c[0][2]
    rl = math.sqrt(rx * rx + rz * rz)
    rx, rz = rx / rl, rz / rl
    d = [c[2][k] - c[0][k] for k in range(3)]
    a = d[0] * rx + d[2] * rz
    d = [d[0] - a * rx, d[1], d[2] - a * rz]
    dl = math.sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2])
    w = [p[k] - c[0][k] for k in range(3)]
    u = (w[0] * rx + w[2] * rz) / dens[0]
    v = ((w[0] * d[0] + w[1] * d[1] + w[2] * d[2]) / dl) / dens[1] if dl else 0.0
    return (u, v)


# The ring area fitted to No Mercy's ring (the recipe's "ring_fit"; docs/WWE13.md "The ring area"): No Mercy's ring is smaller
# than WWE '13's at the men's true scale, so the floor between it and WWE '13's barricade was wider than WWE '13's own. Every
# point of the ring area -- inside the barricade's outer faces (x, +z, -z) and no higher than "height" above the floor -- is
# moved, each axis apart (WWE '13's units): up to the aisle's half width as it is; from there to WWE '13's ring edge squeezed
# onto No Mercy's ring edge (ring_nm / scale: under No Mercy's ring, unseen); from the ring edge to the barricade's outer face
# moved in whole by the difference -- the barricade, the ringside mats, the timekeeper's chairs and table keep their true
# size and their true distance from No Mercy's ring. Outside the box nothing moves (the floor between stretches).
RING_FIT = None          # (ring_w13, ring_nm / scale, aisle, outer_x, outer_z_plus, outer_z_minus, height)


def ring_fit(p):
    R, r, A, ox, ozp, ozm, H = RING_FIT
    x, y, z = p
    if not (abs(x) <= ox and -ozm <= z <= ozp and -y <= H):
        return p

    def f(v):
        a = abs(v)
        if a <= A:
            return v
        b = A + (a - A) * (r - A) / (R - A) if a <= R else a - (R - r)
        return b if v > 0 else -b
    return (f32(f(x)), y, f32(f(z)))


RING = None              # (--ring: the recipe's "ring", No Mercy's ring for WWE '13's ring art (ring.py); with it the ring's pieces)


def main():
    global FAR, SEAT_PICTURE, RING_FIT, RING, SCREENS
    dol = None
    if '--screens' in sys.argv:                    # --screens titantron_movie,...: the recipe's "screens" (wwe13crowd step 13)
        k = sys.argv.index('--screens')
        SCREENS = tuple(x for x in sys.argv[k + 1].split(',') if x)
        del sys.argv[k:k + 2]
    ring_out = None
    if '--ring' in sys.argv:                       # --ring mat_edge mat_height post rope_corner rope0 rope1 rope2 ropes_out.txt
        k = sys.argv.index('--ring')
        v = [float(x) for x in sys.argv[k + 1:k + 8]]
        RING = {'mat': v[0:2], 'post': v[2], 'rope_corner': v[3], 'ropes': v[4:7]}
        ring_out = sys.argv[k + 8]
        del sys.argv[k:k + 9]
    if '--dol' in sys.argv:
        k = sys.argv.index('--dol')
        dol = open(sys.argv[k + 1], 'rb').read()
        del sys.argv[k:k + 2]
    if '--ringfit' in sys.argv:                    # --ringfit ring_w13 ring_nm aisle outer_x outer_z_plus outer_z_minus height (scale after)
        k = sys.argv.index('--ringfit')
        RING_FIT = [float(v) for v in sys.argv[k + 1:k + 8]]
        del sys.argv[k:k + 8]
    far_out = None
    if '--far' in sys.argv:                        # --far audi,sheat fleet_sh2 rows.txt: the recipe's far_tier
        k = sys.argv.index('--far')
        FAR = tuple(x for x in sys.argv[k + 1].split(',') if x)
        SEAT_PICTURE = sys.argv[k + 2]
        far_out = sys.argv[k + 3]
        del sys.argv[k:k + 4]
    rules = stage_rules(dol) if dol else None
    if not dol:
        raise SystemExit('--dol is needed: the stage light is read from the program')
    LR = light_rules(dol)
    bg, sid, out = sys.argv[1], sys.argv[2], sys.argv[3]
    scale = float(sys.argv[4]) if len(sys.argv) > 4 else 0.836
    if RING_FIT:
        RING_FIT[1] = RING_FIT[1] / scale          # (No Mercy's ring edge in WWE '13's units)
    fit = not (len(sys.argv) > 5 and sys.argv[5] == 'nofit')      # (nofit: a recipe with its own walk -- the aisle where it stands)
    if len(sys.argv) > 5 and fit:
        f = [float(v) for v in sys.argv[5:]]
        W13_RAMP[:], NM_RAMP[:] = f[0:3], f[3:6]
        if len(f) >= 8:
            BACK[:] = f[6:8]
    b = open(bg, 'rb').read()
    parts = None
    for tag, name, off, size in ypac.epac(b):
        if tag == 'STG' and name == sid:
            parts = [(i, ypac.maybe_unpack(raw)[0]) for i, raw in ypac.pach(b[off:off + size])]
    flag_text = b''.join(d for i, d in (parts or []) if i == 50001)
    flags = part_flags(flag_text)
    if parts is None:
        raise SystemExit('no stage ' + sid)
    # the stage's light, as WWE '13 sets it for a stage model in a match (wwe13_arena.cpp make_picture; light_rules)
    lm = [d for i, d in parts if i == 30000]
    if not lm:
        raise SystemExit('stage %s has no light model (part 30000)' % sid)
    nodes = light_model(lm[-1])
    lcol, lpos = [], []
    for i in range(LR['count']):
        nm = str(LR['node_base'] + LR['first_slot'] + i)
        if nm not in nodes or nodes[nm][0] is None or nodes[nm][1] is None:
            raise SystemExit("stage %s's light model has no light %s" % (sid, nm))
        rgb, ax = nodes[nm]
        sc = LR['scale_one'] if i == LR['other_light'] else LR['scale_two']
        v = 0
        for c in range(3):
            u = f32(f32(min(1.0, max(0.0, rgb[c]))) * sc)
            v |= (255 if u >= LR['clamp'] else int(u)) << (16 - 8 * c)
        lcol.append(v)
        a = ax * math.pi / 2147483648.0
        dv = (0.0, f32(math.cos(a)), f32(math.sin(a)))
        lpos.append((f32(dv[0] * LR['dist']), f32(f32(LR['flip'] * dv[1]) * LR['dist']), f32(f32(LR['flip'] * dv[2]) * LR['dist'])))
    an = str(LR['node_base'] + LR['amb_slot'])
    if an not in nodes or nodes[an][0] is None:
        raise SystemExit("stage %s's light model has no ambient %s" % (sid, an))
    stage_amb = amb_of(LR, [min(1.0, max(0.0, f32(x))) for x in nodes[an][0]])
    plights = part_lights(flag_text)
    part_amb, slots = {}, []
    for pid, d in parts:
        if ypac.kind_of(d) != 'DUMY>YOBJ' or (rules and pid >= rules[0]):
            continue
        n = plights.get(pid, 0)
        if not n or str(n) not in nodes or nodes[str(n)][0] is None:
            continue
        if n not in slots:
            if len(slots) >= 20:
                raise SystemExit('stage %s names more than 20 lights' % sid)
            slots.append(n)
        part_amb[pid] = amb_of(LR, nodes[str(n)][0])
    pics = {}
    for _, d in parts:
        if ypac.kind_of(d) == 'TEXLIST':
            for name, t in tpl.tex_list(d):
                for w, h, f, at, _ in tpl.tpl_images(t):
                    if f in (0, 1, 2, 3, 4, 5, 6, 14) and name not in pics:
                        pics[name] = (w, h, bytes(tpl.decode(t, w, h, f, at)))
                    break
    tex_index, tex_list = {}, []
    by_tex = {}
    far, seats = [], []                    # (the far crowd's triangles and their part's flags; the seat picture's (P, U)s)
    have = {pid for pid, d in parts}
    # (wwe13crowd step 13) the stage's movie screens (wwe13_arena.cpp make_picture: the same rules)
    screens = []
    if SCREENS and rules:
        for pid, d in parts:
            if ypac.kind_of(d) != 'DUMY>YOBJ' or pid < rules[0]:
                continue
            try:
                meshes, names = yobj.read(d)
            except Exception:
                continue
            apply_rigid_bones(d, meshes)
            for m in meshes:
                mine = []
                for t, vs in m.tris:
                    tname = names[t].split('.')[0] if t is not None and t < len(names) else ''
                    if tname and any(k in tname.lower() for k in SCREENS):
                        mine.append(vs)
                if not mine:
                    continue
                u0 = v0 = 1e30
                u1 = v1 = -1e30
                ok = True
                pts = []
                for vs in mine:
                    for v in vs:
                        if v[0] >= len(m.pos) or v[2] >= len(m.uv):
                            ok = False
                            break
                        u, w = m.uv[v[2]]
                        u0, u1, v0, v1 = min(u0, u), max(u1, u), min(v0, w), max(v1, w)
                        if m.pos[v[0]] not in pts:
                            pts.append(m.pos[v[0]])
                    if not ok:
                        break
                if not ok or not (u1 > u0) or not (v1 > v0) or len(pts) < 3:
                    continue
                if any(sorted(s['pts']) == sorted(pts) for s in screens):
                    continue
                lo = [min(p[c] for p in pts) for c in range(3)]
                hi = [max(p[c] for p in pts) for c in range(3)]
                a, b, c = (m.pos[mine[0][k][0]] for k in range(3))
                e1 = [b[i] - a[i] for i in range(3)]
                e2 = [c[i] - a[i] for i in range(3)]
                n = [e1[1] * e2[2] - e1[2] * e2[1], e1[2] * e2[0] - e1[0] * e2[2], e1[0] * e2[1] - e1[1] * e2[0]]
                ln = math.sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2])
                if not ln > 0:
                    continue
                n = [x / ln for x in n]
                pos = [ring_fit(p) for p in m.pos] if RING_FIT else list(m.pos)
                zs = [p[2] for p in pos]
                aisle = fit and min(zs) >= 900 and max(zs) <= 4000
                tris = []
                for vs in mine:
                    tris.append([(pos[v[0]], ((m.uv[v[2]][0] - u0) / (u1 - u0), (m.uv[v[2]][1] - v0) / (v1 - v0)),
                                  m.col[v[1]] if v[1] < len(m.col) else (255, 255, 255, 255), aisle,
                                  m.nrm[v[0]] if v[0] < len(m.nrm) else (0.0, -1.0, 0.0)) for v in vs])
                screens.append({'pts': pts, 'lo': lo, 'hi': hi, 'n': n, 'p0': a, 'tris': tris})

    def on_screen(pos):
        if not pos:
            return False
        for s in screens:
            ok = True
            for p in pos:
                dist = (p[0] - s['p0'][0]) * s['n'][0] + (p[1] - s['p0'][1]) * s['n'][1] + (p[2] - s['p0'][2]) * s['n'][2]
                if abs(dist) > 1.0 or any(p[c] < s['lo'][c] - 1.0 or p[c] > s['hi'][c] + 1.0 for c in range(3)):
                    ok = False
                    break
            if ok:
                return True
        return False
    for pid, d in parts:
        if ypac.kind_of(d) != 'DUMY>YOBJ':
            continue
        if pid == 7:
            continue                           # (static announce chairs: replaced by live WWE '13 chairs in native_announce.cpp)
        place = None
        if rules:
            end, first, extra, places = rules
            if pid >= end:
                continue                       # (not one of the stage's models: another system's part)
            for i, at in enumerate(places):
                if pid == first + i or (pid == extra + i and first + i in have):
                    place = at
        try:
            meshes, names = yobj.read(d)
        except Exception:
            continue
        apply_rigid_bones(d, meshes)
        for m in meshes:
            still = SCREEN_STILL if (flags.get(pid, 0) & GAME_ONLY) and on_screen(m.pos) else 0     # [step 13]
            if place:
                m.pos = [tuple(f32(p[c] + place[c]) for c in range(3)) for p in m.pos]
            if RING_FIT:
                m.pos = [ring_fit(p) for p in m.pos]
            zs = [p[2] for p in m.pos] or [0]
            aisle = fit and min(zs) >= 900 and max(zs) <= 4000
            for (t, vs), mat in zip(m.tris, m.tri_mat):
                tname = names[t].split('.')[0] if t is not None and t < len(names) else ''
                if not tname or tname not in pics or any(k in tname.lower() for k in SKIP):
                    continue
                if any(k in tname.lower() for k in FAR):
                    pf = flags.get(pid, 0)
                    if pf & EVENTS_ONLY:
                        continue
                    cull = 0 if (mat is not None and mat < len(m.mat_flags) and (m.mat_flags[mat] & 1)) else CULL_BACK
                    try:
                        tri = [(m.pos[v[0]], m.uv[v[2]], m.col[v[1]] if v[1] < len(m.col) else (255, 255, 255, 255), aisle,
                                m.nrm[v[0]] if v[0] < len(m.nrm) else (0.0, -1.0, 0.0)) for v in vs]
                    except IndexError:
                        continue
                    far.append((tri, pf | cull, part_amb.get(pid, stage_amb)))
                    continue
                if tname not in tex_index:
                    tex_index[tname] = len(tex_list); tex_list.append(tname)
                pf = flags.get(pid, 0)
                if pf & EVENTS_ONLY:
                    continue
                cull = 0 if (mat is not None and mat < len(m.mat_flags) and (m.mat_flags[mat] & 1)) else CULL_BACK
                try:
                    tri = [(m.pos[v[0]], m.uv[v[2]], m.col[v[1]] if v[1] < len(m.col) else (255, 255, 255, 255), aisle,
                            m.nrm[v[0]] if v[0] < len(m.nrm) else (0.0, -1.0, 0.0)) for v in vs]
                except IndexError:
                    continue
                by_tex.setdefault((tex_index[tname], pf | still | cull, part_amb.get(pid, stage_amb)), []).append(tri)
                if SEAT_PICTURE and tname == SEAT_PICTURE:
                    seats.append(([c[0] for c in tri], [c[1] for c in tri]))
    rows = []
    if far:
        dens = seat_density(seats)
        for va, pts, mine in far_quads(far):
            c = corners_of(va, pts)
            if c is None:
                continue
            rows.append(row_text(c))
            if va or not dens or SEAT_PICTURE not in pics:
                continue
            if SEAT_PICTURE not in tex_index:
                tex_index[SEAT_PICTURE] = len(tex_list)
                tex_list.append(SEAT_PICTURE)
            for i in mine:
                tri, pf, am = far[i]
                by_tex.setdefault((tex_index[SEAT_PICTURE], pf, am), []).append(
                    [(q[0], seat_uv(c, q[0], dens), q[2], q[3], q[4]) for q in tri])
    if far_out:
        open(far_out, 'w', newline='').write(''.join(rows))
    points, idx, draws = [], [], []
    for ti, pf, am in sorted(by_tex, key=lambda k: (rank(k[1]), k[0], k[1], k[2])):   # (a picture's triangles by their part's flags, ambient)
        first = len(idx)
        for tri in by_tex[(ti, pf, am)]:
            for (x, y, z), (u, v), c, aisle, n in tri:
                idx.append(len(points))
                X, Y, Z = -x * scale, -y * scale, z * scale
                if aisle:
                    Y = aisle_y(Y)
                    Z = aisle_z(Z)
                cc = [c[k] if k < len(c) else 255 for k in range(4)]
                points.append((X, Y, Z, u, v, tuple(cc), (-n[0], -n[1], n[2])))     # (the point's own colour: GX's material, lit in the view)
        draws.append((ti, first, len(idx) - first, pf, 1 if any(k in tex_list[ti].lower() for k in CROWD) else 0, am))
    # (wwe13crowd step 13) the movie screens: a draw each, after the stage's, no picture of the file's, the set's
    for s in screens:
        first = len(idx)
        for tri in s['tris']:
            for (x, y, z), (u, v), c, aisle, n in tri:
                idx.append(len(points))
                X, Y, Z = -x * scale, -y * scale, z * scale
                if aisle:
                    Y = aisle_y(Y)
                    Z = aisle_z(Z)
                cc = [c[k] if k < len(c) else 255 for k in range(4)]
                points.append((X, Y, Z, u, v, tuple(cc), (-n[0], -n[1], n[2])))
        draws.append((SCREEN_PICTURE, first, len(idx) - first, MOVIE_SCREEN, 0, stage_amb))
    # (wwe13crowd step 9) WWE '13's ring art on No Mercy's ring (ring.py): its pieces after the stage's, lit as the stage, solid
    if RING:
        try:                                   # (a stage whose ring can't be made is made without it: No Mercy's ring art stays)
            pieces, ropes, centres = ring.make({pid: d for pid, d in parts}, pics, ring.ring_rules(dol), RING, scale, stage_amb, lcol, lpos)
        except (ValueError, ZeroDivisionError, IndexError, KeyError, struct.error) as e:
            pieces, ropes, centres = [], None, None
            ring_why = str(e)
        for piece, name, tris in pieces:
            if name not in tex_index:
                tex_index[name] = len(tex_list); tex_list.append(name)
            first = len(idx)
            for tri in tris:
                for x, y, z, u, v, c, n in tri:
                    idx.append(len(points))
                    points.append((x, y, z, u, v, c, n))
            draws.append((tex_index[name], first, len(idx) - first, 0, piece, stage_amb))
        open(ring_out, 'w', newline='').write(''.join('%d %d %d' % c + chr(10) for c in ropes + centres) if ropes else 'none' + chr(10))
    with open(out, 'wb') as f:
        f.write(b'W13A' + struct.pack('<5I', 5, len(tex_list), len(points), len(idx), len(draws)))
        for name in tex_list:
            w, h, px = pics[name]
            f.write(struct.pack('<2I', w, h) + px)
        for x, y, z, s_, t, c, n in points:
            f.write(struct.pack('<5f4B3f', x, y, z, s_, t, *c, *n))
        f.write(struct.pack('<%dI' % len(idx), *idx))
        for d in draws:
            f.write(struct.pack('<6I', *d))
        f.write(struct.pack('<I', LR['count']))
        for v, pos in zip(lcol, lpos):
            f.write(struct.pack('<I3f', v, *pos))
        f.write(struct.pack('<f', scale))
    print('%s: %d pictures, %d triangles, %d draws -> %s' % (sid, len(tex_list), len(idx) // 3, len(draws), out))


if __name__ == '__main__':
    main()
