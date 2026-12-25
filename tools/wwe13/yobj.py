"""Research reader for WWE '13 (Wii) YOBJ models (a part of a stage or a wrestler pack, after its 0x18-byte DUMY wrapper).

Developer research only (tools/wwe13). Layout as measured 2026-11-28 on the USA disc (docs/WWE13.md), big-endian, every
offset from the word after the YOBJ size (file offset 0x20 in a DUMY part):
  header  u32 version<<16 | mesh count, u32 meshes (0x40), u32 objects n, off, u32 materials n, off, u32 textures n, off,
          ..., u32 GCTC list off, ...
  mesh    (0x40 bytes) u16 positions, u16 0, u16 6, u16 groups, u32 flags, u32 positions (float xyz), u32 normals, u32 0,
          u32 groups, u16 normals, u16 0, u32 colours (RGBA8), u32 uvs (s16 u, v / 1024), u16 colours, u16 uvs, 4 floats
  group   u16 (material << 8 | ...), u16 strips, u32 strips off; each strip u32 n, then n x (u16 position, u16 colour, u16 uv)
  material (20 bytes) 3 colours, u16 stages, u32 stage off -> stage +0x18: u32 off -> a TEV block, +0x12: u16 texture
  texture name 16 bytes ("ar_fence.tga")
The mesh's u16 at +4 is its layout (measured 2026-12-01 on every stage of the disc): bit 0x200 a skinned mesh, bit 0x4 a
colour index in each strip entry, bit 0x2 a uv index. A rigid mesh (0x6, 0x2, 0x0): float points, each strip entry u16 point
[, u16 colour] [, u16 uv]. A skinned mesh (0x203 the audience bodies, 0x207 the barricade's corners; body.py has the layout):
+6 u8 runs, +7 u8 groups, +8 u8 uv fraction bits, +0xC the vertices (s16 x, y, z >> +0x2C's fraction bits, s16 normal 4.12 stored z, x, y:
the bind pose in the part's own world), +0x14 the runs, +0x18 the groups (u16 material << 8 | n, u16 strips, u32 off), +0x20
the colours (RGBA8), +0x24 the uvs (u16 / 2^fraction), +0x28 u16 colours, +0x2A u16 uvs. read() gives a skinned mesh in its
bind pose (its bones at rest: every skin matrix the identity), as WWE '13 draws a stage's skinned part that no motion moves.

usage: yobj.py <part.bin>       print the meshes, groups and texture names
"""
import struct
import sys


def u32(d, p): return struct.unpack_from('>I', d, p)[0]
def u16(d, p): return struct.unpack_from('>H', d, p)[0]


class Mesh:
    def __init__(self):
        self.pos = []; self.col = []; self.uv = []; self.tris = []    # tris: (texture, (p, c, t) x 3)
        self.nrm = []; self.tri_mat = []; self.mat_col = []           # (a normal per point; each triangle's material; the materials' colours)
        self.mat_flags = []                                           # (each material's u16 at +0xC: bit 0 set = two-sided GX_CULL_NONE)
        self.skinned = False                                          # (a skinned mesh, in its bind pose)
        self.bone = 0                                                 # (a rigid mesh's bone, its u16 at +2: its points are in its frame)


def read(d):
    """A DUMY part (or a bare YOBJ) -> (meshes, texture names)."""
    y = d.find(b'YOBJ')
    if y < 0:
        raise ValueError('no YOBJ')
    B = y + 8
    nmesh = u32(d, B) & 0xFFFF
    mesh_at = u32(d, B + 4)
    nmat, mat_at = u32(d, B + 16), u32(d, B + 20)
    ntex, tex_at = u32(d, B + 24), u32(d, B + 28)
    texnames = [d[B + tex_at + 16 * i:B + tex_at + 16 * i + 16].split(b'\0')[0].decode('latin1') for i in range(ntex)]
    mat_tex = []
    mat_col = []
    mat_flags = []
    for k in range(nmat):
        m = B + mat_at + 20 * k
        mat_flags.append(u16(d, m + 12))
        stage = u32(d, m + 16)
        tev = u32(d, B + stage + 0x18) if stage else 0
        tex = u16(d, B + tev + 0x12) if tev else 0xFFFF
        mat_tex.append(tex if tex < ntex else None)
        mat_col.append(tuple(d[m:m + 4]))
    meshes = []
    for i in range(nmesh):
        h = B + mesh_at + 0x40 * i
        kind = u16(d, h + 4)
        if kind & 0x200:
            meshes.append(read_skinned(d, B, h, kind, mat_tex, mat_col, mat_flags))
            continue
        npos, ngroups = u16(d, h), u16(d, h + 6)
        step = 2 + (2 if kind & 4 else 0) + (2 if kind & 2 else 0)     # (a strip entry: point [, colour] [, uv])
        pos_at, groups_at = u32(d, h + 12), u32(d, h + 24)
        col_at, uv_at, ncol, nuv = u32(d, h + 32), u32(d, h + 36), u16(d, h + 40), u16(d, h + 42)
        m = Mesh()
        m.mat_col = mat_col
        m.mat_flags = mat_flags
        m.bone = u16(d, h + 2)
        nrm_at = u32(d, h + 16)
        if nrm_at:
            m.nrm = [struct.unpack_from('>3f', d, B + nrm_at + 12 * k) for k in range(npos)]
        m.pos = [struct.unpack_from('>3f', d, B + pos_at + 12 * k) for k in range(npos)]
        m.col = [tuple(d[B + col_at + 4 * k:B + col_at + 4 * k + 4]) for k in range(ncol)]
        m.uv = [(u / 1024.0, v / 1024.0) for u, v in (struct.unpack_from('>2h', d, B + uv_at + 4 * k) for k in range(nuv))]
        for g in range(ngroups):
            a, nstrips, at = u16(d, B + groups_at + 8 * g), u16(d, B + groups_at + 8 * g + 2), u32(d, B + groups_at + 8 * g + 4)
            mat = a >> 8
            p = B + at
            for _ in range(nstrips):
                n = u32(d, p)
                v = [entry(d, p + 4 + step * k, kind) for k in range(n)]
                p += 4 + step * n
                for k in range(n - 2):
                    t = (v[k], v[k + 1], v[k + 2]) if k % 2 == 0 else (v[k + 1], v[k], v[k + 2])
                    if t[0][0] != t[1][0] and t[1][0] != t[2][0] and t[0][0] != t[2][0]:
                        m.tris.append((mat_tex[mat] if mat < len(mat_tex) else None, t))
                        m.tri_mat.append(mat if mat < len(mat_tex) else None)
        meshes.append(m)
    return meshes, texnames


def entry(d, at, kind):
    """A strip entry -> (point, colour, uv); a missing colour or uv is 0xFFFF (none: no such index)."""
    k = 0
    pt = u16(d, at); k += 2
    col = 0xFFFF
    if kind & 4:
        col = u16(d, at + k); k += 2
    uv = u16(d, at + k) if kind & 2 else 0xFFFF
    return (pt, col, uv)


def read_skinned(d, B, h, kind, mat_tex, mat_col, mat_flags):
    """A skinned mesh in its bind pose (the points as the part's own world has them, every bone at rest)."""
    m = Mesh()
    m.mat_col = mat_col
    m.mat_flags = mat_flags
    nv, nrec, ngrp, uvf, pf = u16(d, h), d[h + 6], d[h + 7], d[h + 8], d[h + 44]
    v_at, rec_at, grp_at, col_at, uv_at = u32(d, h + 12), u32(d, h + 20), u32(d, h + 24), u32(d, h + 32), u32(d, h + 36)
    ncol, nuv = u16(d, h + 40), u16(d, h + 42)
    for k in range(nv):
        e = B + v_at + 12 * k
        p = struct.unpack_from('>6h', d, e)
        m.pos.append(tuple(p[c] / float(1 << pf) for c in range(3)))
        # (the normal's three s16 are z, x, y: measured 2026-12-01 against the faces round each vertex on every skinned part of
        #  Raw '98 -- the ropes, the mat, the aprons, the hardware, the barricade's corners, the audience bodies -- 0.97-1.00 agreement,
        #  against about 0 read as x, y, z)
        m.nrm.append((p[4] / 4096.0, p[5] / 4096.0, p[3] / 4096.0))
    used = 0                                   # (the vertices the runs cover; a run's unused slots after it)
    for r in range(nrec):
        e = B + rec_at + 0x14 * r
        used += u32(d, e + 8) + d[e + 19]
    m.col = [tuple(d[B + col_at + 4 * k:B + col_at + 4 * k + 4]) for k in range(ncol)] if col_at else []
    m.uv = [(u / float(1 << uvf), v / float(1 << uvf)) for u, v in (struct.unpack_from('>2H', d, B + uv_at + 4 * k) for k in range(nuv))]
    step = 2 + (2 if kind & 4 else 0) + (2 if kind & 2 else 0)
    for g in range(ngrp):
        a, nstrips, at = u16(d, B + grp_at + 8 * g), u16(d, B + grp_at + 8 * g + 2), u32(d, B + grp_at + 8 * g + 4)
        mat = a >> 8
        p = B + at
        for _ in range(nstrips):
            n = u32(d, p)
            v = [entry(d, p + 4 + step * k, kind) for k in range(n)]
            p += 4 + step * n
            for k in range(n - 2):
                t = (v[k], v[k + 1], v[k + 2]) if k % 2 == 0 else (v[k + 1], v[k], v[k + 2])
                if t[0][0] != t[1][0] and t[1][0] != t[2][0] and t[0][0] != t[2][0]:
                    m.tris.append((mat_tex[mat] if mat < len(mat_tex) else None, t))
                    m.tri_mat.append(mat if mat < len(mat_tex) else None)
    m.skinned = True
    return m


if __name__ == '__main__':
    meshes, tex = read(open(sys.argv[1], 'rb').read())
    print('textures', tex)
    for i, m in enumerate(meshes):
        print('mesh %d: %d points, %d colours, %d uvs, %d triangles' % (i, len(m.pos), len(m.col), len(m.uv), len(m.tris)))
