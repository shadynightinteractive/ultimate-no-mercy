"""Developer twin (wwe13crowd step 9) of the ring art the game's arena maker makes (src/main/wwe13/wwe13_arena.cpp, "the ring"):
WWE '13's own ring -- its mat, aprons, posts, turnbuckle pads and the turnbuckles' hardware -- put on No Mercy's ring, and the
ropes' colour for No Mercy's own ropes. arena_pack.py calls it; the bytes are the game's (test/wwe13_arena_test.cpp checks).

How WWE '13 builds its ring (read from its program, ring_rules below; docs/WWE13.md "The ring"): the stage's ring parts are
models the ring object makes (8013F858, CStage's ring set-up): part 950 the ropes (12: three a side), 952 the turnbuckles'
hardware (12: a corner's three ropes), 964 the pads (12), 953 the mat, 951 the post (drawn four times), 2710 / 2720 the aprons
(sides 0 and 2 / 1 and 3). They are placed each frame by its draws:
  - the mat (800D46xx) where its own bones put it: its top at 120 (WWE '13's y points down: -120), its edge +-311.9;
  - an apron (800D47F0) at the i-th place of a table of four (0x8082D3B0: (0, 0, -332), (-332, 0, 0), (0, 0, 332), (332, 0, 0))
    turned i quarter turns about y;
  - the post (800D1A44) turned c quarter turns for corner c, its mesh on its own bone (bone01: (-321, -111, -321) turned 45 degrees);
  - for corner c and rope r (800D1A44): the pad's bone at the rope's corner point, turned (pi/2) ((c + 1) mod 4) + pi + pi/2; the
    hardware's two bones turned the corner's turn (the table at 0x80873440: -45, 45, 135, -135 degrees), one at the rope's
    corner point, the other at the corner's post (the table at 0x80873400: (-+320, -120, -+320)) at the rope's height. The ropes'
    corner points at rest are (+-288, -154 - 42 r, +-288) (the rope object's constants, 800CFCxx).
A quarter turn about y here: x' = x cos a + z sin a, z' = -x sin a + z cos a (the posts' table and the corners' turns agree only
this way round).

How it is put on No Mercy's ring (No Mercy's ring stays: its size, ropes, collision and camera; the recipe's "ring" says where
its parts are): the mat and the aprons scaled to No Mercy's mat (its edge 280 for WWE '13's mat edge across, its height 90 for
WWE '13's 120 up); every corner part at the men's true scale (the arena's scale) at No Mercy's own places -- the post at No
Mercy's post (270), each pad and the hardware's rope end at No Mercy's rope corner (230) at No Mercy's rope heights (140, 175,
210), the hardware's other end at the post -- so a man on the turnbuckles, on the apron or against the pads lines up with them;
the post's height through the ring's height map (the floor, the mat and the three ropes' heights onto No Mercy's, above the top
rope at the true scale). The corner parts are made for No Mercy's first corner (its corner bones' frame: x < 0, z > 0; the
game's corner bones turn them to the other three), WWE '13's corner 2. No Mercy's world from WWE '13's: a half turn about z.

The ropes' colour (No Mercy's ropes are four points round, each its own colour: top, bottom, out, in): the rope picture's
colour where WWE '13's rope mesh has that side (its v, the picture's row, averaged along the rope), lit as WWE '13 lights the
ring (the stage's lights and ambient, fixed to the camera) for that side seen by a level camera outside the ring.
"""
import math
import struct
import sys
import os

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import body  # noqa: E402
import yobj  # noqa: E402

PIECE_MAT, PIECE_APRON, PIECE_POST, PIECE_PAD, PIECE_LINK = 2, 3, 4, 5, 6


def _dol_at(dol, a, n):
    offs = struct.unpack_from('>18I', dol, 0); addrs = struct.unpack_from('>18I', dol, 0x48); sizes = struct.unpack_from('>18I', dol, 0x90)
    for i in range(18):
        if sizes[i] and addrs[i] <= a and a + n <= addrs[i] + sizes[i]:
            return dol[offs[i] + a - addrs[i]:offs[i] + a - addrs[i] + n]
    raise ValueError("main.dol isn't WWE '13's program (its ring)")


def _imm(dol, a, top):
    w = struct.unpack('>I', _dol_at(dol, a, 4))[0]
    if w >> 16 != top:
        raise ValueError("main.dol isn't WWE '13's program (its ring: %08x at %08x)" % (w, a))
    return w & 0xFFFF


def _s16(v): return v - 0x10000 if v & 0x8000 else v


def ring_rules(dol):
    """WWE '13's ring, read from its program: each number the immediate of the instruction that uses it (the rest of the
    instruction checked) or the constant / table it loads."""
    r2 = (_imm(dol, 0x8000428C, 0x3C40) << 16) | _imm(dol, 0x80004290, 0x6042)

    def sda(a, top):
        return struct.unpack('>f', _dol_at(dol, (r2 + _s16(_imm(dol, a, top))) & 0xFFFFFFFF, 4))[0]

    def table(hi_at, hi_top, lo_at, lo_top):
        return ((_imm(dol, hi_at, hi_top) << 16) + _s16(_imm(dol, lo_at, lo_top))) & 0xFFFFFFFF
    R = {'rope': _imm(dol, 0x8013F8E4, 0x3880), 'link': _imm(dol, 0x8013FA14, 0x3880), 'pad': _imm(dol, 0x8013FB44, 0x3880),
         'mat': _imm(dol, 0x8013FCCC, 0x3880), 'post': _imm(dol, 0x8013FD10, 0x3880)}       # li r4, part (8013F858)
    aprons = [None] * 4
    for part_at, side_at in ((0x8013FD9C, 0x8013FDD4), (0x8013FDE4, 0x8013FE1C), (0x8013FE2C, 0x8013FE64), (0x8013FE74, 0x8013FEAC)):
        s = _imm(dol, side_at, 0x3880)                                                       # li r4, side (801404D4: +0xB0 + 4 side)
        if s >= 4 or aprons[s] is not None:
            raise ValueError("main.dol isn't WWE '13's program (its aprons)")
        aprons[s] = _imm(dol, part_at, 0x3880)
    R['aprons'] = aprons
    n, ropes = _imm(dol, 0x800D1D38, 0x2C16), _imm(dol, 0x800D1D28, 0x2C15)                 # cmpwi r22, 4 / cmpwi r21, 3
    posts = table(0x800D1A94, 0x3FC0, 0x800D1AA4, 0x3BDE)                                    # lis r30 / addi r30, r30
    pstride = _imm(dol, 0x800D1D40, 0x3A73)                                                  # addi r19, r19, 0x10
    turns = table(0x800D1A90, 0x3FA0, 0x800D1A9C, 0x3BBD)                                    # lis r29 / addi r29, r29
    tstride = _imm(dol, 0x800D1D34, 0x3A52)                                                  # addi r18, r18, 4
    if n != 4 or ropes != 3:
        raise ValueError("main.dol isn't WWE '13's program (its corners)")
    R['posts'] = [struct.unpack('>3f', _dol_at(dol, posts + pstride * i, 12)) for i in range(n)]
    R['turns'] = [struct.unpack('>f', _dol_at(dol, turns + tstride * i, 4))[0] for i in range(n)]
    R['ropes'] = ropes
    R['turn'] = sda(0x800D1AA0, 0xC3E2)                                                      # lfs f31: a quarter turn
    R['pad_step'] = sda(0x800D1D90, 0xC022); R['pad_base'] = sda(0x800D1D98, 0xC002)       # 800D1D7C: step x i + base
    R['rope_y'] = sda(0x800CFCD4, 0xC022); R['rope_dy'] = sda(0x800CFCCC, 0xC022)          # -154, 42: rope r's y = y - r dy
    R['rope_corner'] = sda(0x800CFCDC, 0xC022)                                               # 288
    at = table(0x800D4820, 0x3C80, 0x800D4828, 0x3884)                                       # lis r4 / addi r4, r4: the aprons' places
    words = _imm(dol, 0x800D4824, 0x3800)                                                    # li r0, 8: word pairs copied
    if words != 8:
        raise ValueError("main.dol isn't WWE '13's program (its aprons' places)")
    R['apron_places'] = [struct.unpack('>3f', _dol_at(dol, at + 16 * i, 12)) for i in range(4)]
    R['apron_turn'] = sda(0x800D48E4, 0xC3E2)
    # the bones the corner's draw sets (addi r3, r3, 0x40 x bone: the model's local matrices): the hardware's rope end and post
    # end, the pad's
    R['link_rope_bone'] = _imm(dol, 0x800D1C48, 0x3863) // 0x40
    R['link_post_bone'] = _imm(dol, 0x800D1BFC, 0x3863) // 0x40
    R['pad_bone'] = _imm(dol, 0x800D1CE4, 0x3863) // 0x40
    return R


def _bones(d):
    """A YOBJ's objects: [(t, r, parent)]."""
    y = d.find(b'YOBJ'); B = y + 8
    nb, at = struct.unpack_from('>2I', d, B + 8)
    out = []
    for i in range(nb):
        b = B + at + 80 * i
        f = struct.unpack_from('>7f', d, b + 16)
        out.append((f[0:3], f[4:7], struct.unpack_from('>i', d, b + 48)[0]))
    return out


def _bone_place(bones, i):
    """A bone's bind place (its parents' places added): the ring's bones turn only about y and only the post's has a turn."""
    p = [0.0, 0.0, 0.0]
    while i >= 0:
        t, r, parent = bones[i]
        if r[0] != 0.0 or r[2] != 0.0 or (r[1] != 0.0 and parent >= 0 and any(bones[parent][1])):
            raise ValueError('a ring bone turns other than about y: not ported')
        for c in range(3):
            p[c] += t[c]
        i = parent
    return p


def _turn(a, x, z):
    c, s = math.cos(a), math.sin(a)
    return x * c + z * s, -x * s + z * c


def _vmap(h, K):
    """The ring's height map (WWE '13's height above the floor -> No Mercy's): K = [(w, nm)] knots from the floor up, the true
    scale (K's last entry's slope 'above') past the top."""
    if h <= K[0][0]:
        return K[0][1] + (h - K[0][0]) * (K[1][1] - K[0][1]) / (K[1][0] - K[0][0])
    for (w0, n0), (w1, n1) in zip(K, K[1:]):
        if h <= w1:
            return n0 + (h - w0) * (n1 - n0) / (w1 - w0)
    return K[-1][1] + (h - K[-1][0]) * K.above


class _Knots(list):
    above = 1.0


def make(parts, pics, R, NM, scale, amb, lcol, lpos):
    """parts: {id: the part's bytes}; pics: {name: (w, h, rgba)}; NM: the recipe's "ring" (No Mercy's ring); scale: the arena's.
    -> ([(piece, picture, [triangle: 3 x (x, y, z, s, t, (r, g, b, a), (nx, ny, nz))])], [4 x (r, g, b)] the ropes' colours,
        [3 x (x, y, z)] the corner pieces' centres: the middle of each one's box, rounded -- the point the game centres the corner
        bone's draw object on, as it centres one on No Mercy's own corner mesh's points, so it is drawn when its corner is in view).
    No Mercy's world: x, y up, z."""
    need = [R['mat'], R['post'], R['pad'], R['link'], R['rope']] + R['aprons']
    for p in need:
        if p not in parts:
            raise ValueError('the stage has no ring part %d' % p)
    out = []                                         # (piece, picture) -> triangles, in first-made order

    def put(piece, name, tri):
        for o in out:
            if o[0] == piece and o[1] == name:
                o[2].append(tri)
                return
        out.append((piece, name, [tri]))

    def tex_of(names, t):
        return names[t].split('.')[0] if t is not None and t < len(names) else ''

    WHITE = (255, 255, 255, 255)                     # (the ring's channel takes its material from a register: white)
    # the mat: its top's height and its edge, from its own mesh (the points its triangles use)
    ms, names = yobj.read(parts[R['mat']])
    used = [q for m in ms for t, vs in m.tris for q in (m.pos[v[0]] for v in vs)]
    mat_w = max(max(abs(q[0]), abs(q[2])) for q in used)
    mat_h = -min(q[1] for q in used)
    kxz = NM['mat'][0] / mat_w
    ky = NM['mat'][1] / mat_h
    K = _Knots([(0.0, 0.0), (mat_h, NM['mat'][1])] + [(-(R['rope_y'] - r * R['rope_dy']), NM['ropes'][r]) for r in range(R['ropes'])])
    K.above = scale

    def flat(x, y, z, n):                            # (the mat and the aprons: x / z by kxz, y by ky; the normal by the inverse)
        X, Y, Z = -x * kxz, -y * ky, z * kxz
        nx, ny, nz = -n[0] / kxz, -n[1] / ky, n[2] / kxz
        L = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
        return (X, Y, Z), (nx / L, ny / L, nz / L)

    def tri_of(m, vs, place):
        tri = []
        for p, c, u in vs:
            (X, Y, Z), n = place(p)
            tri.append((X, Y, Z, m.uv[u][0], m.uv[u][1], WHITE, n))
        return tri
    for m in ms:
        for t, vs in m.tris:
            nm = tex_of(names, t)
            if nm in pics:
                put(PIECE_MAT, nm, tri_of(m, vs, lambda p, m=m: flat(m.pos[p][0], m.pos[p][1], m.pos[p][2], m.nrm[p])))
    # the aprons: side i's part at its place, turned i quarter turns
    for i in range(4):
        ms, names = yobj.read(parts[R['aprons'][i]])
        a = R['apron_turn'] * i
        P = R['apron_places'][i]

        def place(p, m=None, a=a, P=P):
            x, z = _turn(a, m.pos[p][0], m.pos[p][2])
            nx, nz = _turn(a, m.nrm[p][0], m.nrm[p][2])
            return flat(x + P[0], m.pos[p][1] + P[1], z + P[2], (nx, m.nrm[p][1], nz))
        for m in ms:
            for t, vs in m.tris:
                nm = tex_of(names, t)
                if nm in pics:
                    put(PIECE_APRON, nm, tri_of(m, vs, lambda p, m=m, place=place: place(p, m)))
    # the corner: WWE '13's corner 2 (+x, +z), No Mercy's first (x < 0, z > 0)
    c = 2
    post_nm, rope_nm = NM['post'], NM['rope_corner']
    # the post: on its bone (the mesh's u16 +2), turned c quarter turns; its centre onto No Mercy's post
    d = parts[R['post']]
    ms, names = yobj.read(d)
    bones = _bones(d)
    pa = R['turn'] * c
    for m in ms:
        if m.bone >= len(bones):
            raise ValueError("the post's mesh has no bone")
        bt, br, _ = bones[m.bone]
        bp = _bone_place(bones, m.bone)
        cx, cz = _turn(pa, bp[0], bp[2])

        def place(p, m=m, br=br, bp=bp, cx=cx, cz=cz):
            q, n = m.pos[p], m.nrm[p]
            x, z = _turn(br[1], q[0], q[2])
            x, z = _turn(pa, x + bp[0], z + bp[2])
            nx, nz = _turn(br[1], n[0], n[2])
            nx, nz = _turn(pa, nx, nz)
            ox, oz = (x - cx) * scale, (z - cz) * scale
            X = (post_nm if cx > 0 else -post_nm) + ox
            Z = (post_nm if cz > 0 else -post_nm) + oz
            h = -(q[1] + bp[1])
            Y = _vmap(h, K)
            e = 0.5
            sy = (_vmap(h + e, K) - _vmap(h - e, K)) / (2 * e)             # (the map's slope there: the normal's y by its inverse)
            NX, NY, NZ = -nx / scale, -n[1] / sy, nz / scale
            L = math.sqrt(NX * NX + NY * NY + NZ * NZ) or 1.0
            return (-X, Y, Z), (NX / L, NY / L, NZ / L)
        for t, vs in m.tris:
            nm = tex_of(names, t)
            if nm in pics:
                put(PIECE_POST, nm, tri_of(m, vs, place))
    sx = 1.0 if R['posts'][c][0] > 0 else -1.0
    sz = 1.0 if R['posts'][c][2] > 0 else -1.0
    # the pads: each on its bone at the rope's corner point, turned
    ms, names = yobj.read(parts[R['pad']])
    if any(m.bone != R['pad_bone'] for m in ms):
        raise ValueError("the pad's mesh isn't on the bone the ring places")
    a = R['pad_step'] * ((c + 1) % 4) + R['pad_base'] + R['turn']
    for r in range(R['ropes']):
        P = (sx * rope_nm, -NM['ropes'][r], sz * rope_nm)
        for m in ms:
            def place(p, m=m, P=P):
                q, n = m.pos[p], m.nrm[p]
                x, z = _turn(a, q[0] * scale, q[2] * scale)
                nx, nz = _turn(a, n[0], n[2])
                return (-(x + P[0]), -(q[1] * scale + P[1]), z + P[2]), (-nx, -n[1], nz)
            for t, vs in m.tris:
                nm = tex_of(names, t)
                if nm in pics:
                    put(PIECE_PAD, nm, tri_of(m, vs, place))
    # the hardware: its bones' shares, each bone turned the corner's turn at its place (the rope's end at the rope corner, the
    # other at the post); its bind places (its bones' own)
    d = parts[R['link']]
    ms, names = yobj.read(d)
    bd = body.read(d)
    bones = _bones(d)
    a = R['turns'][c]
    ends = {k: _bone_place(bones, k) for k in range(len(bones))}
    near, far = R['link_rope_bone'], R['link_post_bone']
    for r in range(R['ropes']):
        y = -NM['ropes'][r]
        for mi, m in enumerate(ms):
            verts = bd['meshes'][mi]['vertices']
            if any(b not in (near, far) for v in verts for b in v['bones']):
                raise ValueError("the turnbuckles' hardware has a bone the ring doesn't place")

            def place(p, m=m, verts=verts, near=near, far=far, y=y):
                q, n = m.pos[p], m.nrm[p]
                X = Y = Z = 0.0
                for b, w in zip(verts[p]['bones'], verts[p]['w']):
                    bp = ends[b]
                    x, z = _turn(a, (q[0] - bp[0]) * scale, (q[2] - bp[2]) * scale)
                    Px = sx * (rope_nm if b == near else post_nm)
                    Pz = sz * (rope_nm if b == near else post_nm)
                    X += w * (x + Px)
                    Y += w * ((q[1] - bp[1]) * scale + y)
                    Z += w * (z + Pz)
                nx, nz = _turn(a, n[0], n[2])
                return (-X, -Y, Z), (-nx, -n[1], nz)
            for t, vs in m.tris:
                nm = tex_of(names, t)
                if nm in pics:
                    put(PIECE_LINK, nm, tri_of(m, vs, place))
    # the ropes' colour: No Mercy's rope points (top, bottom, out, in) from WWE '13's rope picture and light
    ms, names = yobj.read(parts[R['rope']])
    rows = {}                                        # (side -> the v's of its points)
    pic = None
    for m in ms:
        for t, vs in m.tris:
            nm = tex_of(names, t)
            if nm not in pics:
                continue
            pic = pic or nm
            for p, cc, u in vs:
                q = m.pos[p]
                side = 0 if q[1] < -1.0 else 1 if q[1] > 1.0 else 2
                rows.setdefault(side, []).append(m.uv[u][1])
    if pic is None or set(rows) != {0, 1, 2}:
        raise ValueError("the rope part's picture or shape isn't a rope's")
    w, h, px = pics[pic]

    def row_colour(v):                               # (the picture's row at v, bilinear, wrapped; averaged along the rope)
        yy = v * h - 0.5
        y0 = math.floor(yy)
        f = yy - y0
        out_c = []
        for ch in range(3):
            s0 = sum(px[4 * (((y0 % h) * w) + x) + ch] for x in range(w))
            s1 = sum(px[4 * ((((y0 + 1) % h) * w) + x) + ch] for x in range(w))
            out_c.append((s0 * (1.0 - f) + s1 * f) / w)
        return out_c
    side_v = {s: sum(vv) / len(vv) for s, vv in rows.items()}
    looks = [(side_v[0], (0.0, 1.0, 0.0)), (side_v[1], (0.0, -1.0, 0.0)), (side_v[2], (0.0, 0.0, 1.0)), (side_v[2], (0.0, 0.0, -1.0))]
    ropes = []
    for v, N in looks:
        cc = row_colour(v)
        lit = [(amb >> (16 - 8 * ch)) & 0xFF for ch in range(3)]
        for col, P in zip(lcol, lpos):
            L = math.sqrt(P[0] * P[0] + P[1] * P[1] + P[2] * P[2])
            dd = (N[0] * P[0] + N[1] * P[1] + N[2] * P[2]) / L
            if dd <= 0:
                continue
            for ch in range(3):
                lit[ch] += int(dd * ((col >> (16 - 8 * ch)) & 0xFF) + 0.5)
        ropes.append(tuple((int(cc[ch] + 0.5) * (min(255, lit[ch]) + (min(255, lit[ch]) >> 7))) >> 8 for ch in range(3)))
    centres = []
    for piece in (PIECE_POST, PIECE_PAD, PIECE_LINK):
        pts = [q for o in out if o[0] == piece for tri in o[2] for q in tri]
        if not pts:
            raise ValueError('a corner piece came out empty')
        centres.append(tuple(int(math.floor((min(q[c] for q in pts) + max(q[c] for q in pts)) / 2.0 + 0.5)) for c in range(3)))
    return out, ropes, centres
