"""Developer twin of src/main/wwe13/wwe13_body.cpp: a WWE '13 (Wii) skinned body -- the crowd's 3D audience people (a stage's
parts 20000-20005, their lower-detail copies 20040-20045; the same family as the ring art's skinned parts) -- read from its
YOBJ, written as the canonical JSON both sides make (test/wwe13_body_test.cpp makes the exe's; this compares).

The layout (big-endian, offsets from the YOBJ's base: the word after its size; as the game's loader relocates them):
  YOBJ header   u32 version << 16 | meshes, u32 meshes off, u32 bones n, off, u32 materials n, off, u32 textures n, off, ...
  bone (80)     name[16], float t[3], float 1, float r[3] (radians), u32 0, s32 parent (-1: none), float length (to its
                child), u32 0, 0, float bound sphere[4]
  mesh (0x40)   u16 vertices, u16 0, u16 type (0x0203: a skinned mesh), u8 records, u8 groups, u8 uv fraction bits, u8 0,
                u16, u32 vertices off, u32 0, u32 records off, u32 groups off, u16 position bytes / 16, u16, u32 0,
                u32 uvs off, u32 uv count, u8 position fraction bits, 3 x u8, float sphere[4]
  vertex (12)   s16 position[3] (the bind pose, in the body's world: >> position fraction), s16 normal[3] (4.12)
  record (0x14) u16 bone[3] (0xFFFF: none), u16 bones, u32 vertices, u32 weights off, u32 (its low byte: unused vertices
                after the run) -- the vertices in order, each record the next run; a run of two or three bones has
                u16 weight[2] (4.12) a vertex at the weights offset: the second and third bones' shares, the first the rest
  group (8)     u16 material << 8 | n, u16 strips, u32 strips off; a strip u32 n, n x (u16 vertex, u16 uv)
  uv (4)        u16 u, v (>> uv fraction bits)

usage: body.py <part.bin> <out.json> [--check <the exe's .json>] [--skin <mats.bin> <posed.json> <the exe's posed.json>]
       exit 0: the same. mats.bin: the skin matrices as WWE '13 holds them (bones x 16 big-endian floats).
"""
import json
import struct
import sys


def u32(d, p): return struct.unpack_from('>I', d, p)[0]
def u16(d, p): return struct.unpack_from('>H', d, p)[0]


def read(d):
    """A DUMY part (or a bare YOBJ) holding one skinned body -> its canonical dict."""
    y = d.find(b'YOBJ')
    if y < 0:
        raise ValueError('no YOBJ')
    B = y + 8
    hdr = struct.unpack_from('>8I', d, B)
    nmesh, mesh_at = hdr[0] & 0xFFFF, hdr[1]
    nbone, bone_at, nmat, mat_at, ntex, tex_at = hdr[2], hdr[3], hdr[4], hdr[5], hdr[6], hdr[7]
    bones = []
    for i in range(nbone):
        b = B + bone_at + 80 * i
        f = struct.unpack_from('>16f', d, b + 16)
        bones.append({'name': d[b:b + 16].split(b'\0')[0].decode('latin1'), 't': list(f[0:3]), 'r': list(f[4:7]),
                      'parent': struct.unpack_from('>i', d, b + 16 + 32)[0], 'length': f[9], 'sphere': list(f[12:16])})
    textures = [d[B + tex_at + 16 * i:B + tex_at + 16 * i + 16].split(b'\0')[0].decode('latin1') for i in range(ntex)]
    materials = [list(d[B + mat_at + 20 * k:B + mat_at + 20 * k + 4]) for k in range(nmat)]
    meshes = []
    for mi in range(nmesh):
        h = B + mesh_at + 0x40 * mi
        nv, typ, nrec, ngrp, uvfrac = u16(d, h), u16(d, h + 4), d[h + 6], d[h + 7], d[h + 8]
        if typ != 0x0203:
            raise ValueError('mesh %d is type %04x, not a skinned body' % (mi, typ))
        v_at, rec_at, grp_at, uv_at, nuv, pfrac = u32(d, h + 12), u32(d, h + 20), u32(d, h + 24), u32(d, h + 36), u32(d, h + 40), d[h + 44]
        verts = []
        for k in range(nv):
            v = struct.unpack_from('>6h', d, B + v_at + 12 * k)
            verts.append({'p': [c / float(1 << pfrac) for c in v[:3]], 'n': [c / 4096.0 for c in v[3:]], 'bones': [], 'w': []})
        at = 0
        for r in range(nrec):
            e = B + rec_at + 0x14 * r
            b3 = [u16(d, e + 2 * j) for j in range(3)]
            nb, cnt, w_at, pad = u16(d, e + 6), u32(d, e + 8), u32(d, e + 12), d[e + 19]
            if not 1 <= nb <= 3 or at + cnt + pad > nv:
                raise ValueError('mesh %d record %d: %d bones, %d vertices' % (mi, r, nb, cnt))
            for k in range(cnt):
                if nb == 1:
                    ws = [1.0]
                else:
                    w1, w2 = struct.unpack_from('>2H', d, B + w_at + 4 * k)
                    ws = [1.0 - w1 / 4096.0 - (w2 / 4096.0 if nb == 3 else 0.0), w1 / 4096.0] + ([w2 / 4096.0] if nb == 3 else [])
                verts[at + k]['bones'] = b3[:nb]
                verts[at + k]['w'] = ws
            at += cnt + pad
        uvs = [[u / float(1 << uvfrac), v / float(1 << uvfrac)] for u, v in (struct.unpack_from('>2H', d, B + uv_at + 4 * k) for k in range(nuv))]
        tris = []
        for g in range(ngrp):
            a, nstrips, s_at = u16(d, B + grp_at + 8 * g), u16(d, B + grp_at + 8 * g + 2), u32(d, B + grp_at + 8 * g + 4)
            p = B + s_at
            for _ in range(nstrips):
                n = u32(d, p)
                v = [list(struct.unpack_from('>2H', d, p + 4 + 4 * k)) for k in range(n)]
                p += 4 + 4 * n
                for k in range(n - 2):
                    t = (v[k], v[k + 1], v[k + 2]) if k % 2 == 0 else (v[k + 1], v[k], v[k + 2])
                    if t[0][0] != t[1][0] and t[1][0] != t[2][0] and t[0][0] != t[2][0]:
                        if max(x[0] for x in t) >= at or max(x[1] for x in t) >= nuv or not all(verts[x[0]]['bones'] for x in t):
                            raise ValueError('mesh %d: a strip past its vertices or uvs' % mi)
                        tris.append({'material': a >> 8, 'v': [list(x) for x in t]})
        meshes.append({'vertices': verts, 'uvs': uvs, 'triangles': tris,
                       'sphere': list(struct.unpack_from('>4f', d, h + 0x30))})
    return {'version': hdr[0] >> 16, 'bones': bones, 'textures': textures, 'materials': materials, 'meshes': meshes}


def skin(mesh, mats):
    """wwe13_body::skin: each used vertex's bind position (a row vector) times its bones' skin matrices (16 floats, row
    vectors, translation last: WWE '13's model array +0xA4), weighted by its shares; unused slots (0, 0, 0)."""
    out = []
    for v in mesh['vertices']:
        q = [0.0, 0.0, 0.0]
        for b, w in zip(v['bones'], v['w']):
            if b >= len(mats):
                continue
            M = mats[b]
            p = v['p']
            for c in range(3):
                q[c] += w * (p[0] * M[c] + p[1] * M[4 + c] + p[2] * M[8 + c] + M[12 + c])
        out.append(q)
    return out


def main():
    a = sys.argv[1:]
    chk = None
    if '--check' in a:
        i = a.index('--check')
        chk = a[i + 1]
        del a[i:i + 2]
    sk = None
    if '--skin' in a:
        i = a.index('--skin')
        sk = a[i + 1:i + 4]          # mats.bin, posed.json out, the exe's posed.json
        del a[i:i + 4]
    body = read(open(a[0], 'rb').read())
    json.dump(body, open(a[1], 'w'))
    m = body['meshes'][0]
    print('%d bones, %d vertices (%d unused), %d uvs, %d triangles, texture %s' % (
        len(body['bones']), len(m['vertices']), sum(1 for v in m['vertices'] if not v['bones']), len(m['uvs']), len(m['triangles']),
        body['textures']))
    if sk:
        raw = open(sk[0], 'rb').read()
        mats = [list(struct.unpack_from('>16f', raw, 64 * j)) for j in range(len(raw) // 64)]
        posed = skin(m, mats)
        json.dump(posed, open(sk[1], 'w'))
        same = posed == json.load(open(sk[2]))
        print('posed by %s: exe %s: %s' % (sk[0], sk[2], 'THE SAME, number for number' if same else 'NOT THE SAME'))
        if not same:
            sys.exit(1)
    if chk:
        same = json.loads(json.dumps(body)) == json.load(open(chk))
        print('exe %s: %s' % (chk, 'THE SAME, number for number' if same else 'NOT THE SAME'))
        sys.exit(0 if same else 1)


if __name__ == '__main__':
    main()
