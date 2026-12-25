"""One model part made of two (worldtour, 2026-12-01): a part that rides another rigidly, merged into it -- mesh and picture.

World Tour draws each sole as a part of its own (its parts 21 / 22), linked as the only child of its foot (8 / 15) with an
identity local matrix and never posed (STATE_worldtour.md: its 0x8000A5C4 poses bones 1-19 only), so a sole's points are
points in its foot's own space. No Mercy's skeleton has no part for a sole, and a No Mercy part has one picture: the sole goes
INTO its foot -- one mesh, one picture -- the way Revenge's own feet carry their soles.

The mesh (the game's format: convert_mesh_points / load_mesh, tools/romrender/rr_model.py mesh): the foot's header, points and
triangles, then the sole's points written in the foot's scale and offsets (exactly: a point that can't be is an error) and
the sole's triangles with their indices moved past the foot's points. The sole's points come after the foot's vertex groups,
so they are drawn with the part's own bone, the foot's: as World Tour draws them.

The picture: the foot's and the sole's, each 32 wide, side by side in one 64-wide CI4 picture (64 x 64 CI4 is 2 KB of texels,
as No Mercy's own largest; the palette has the texture memory's other half). The foot keeps its texture coordinates (it must
lie in an even 32-texel block, so 64-wide wrapping still finds it); the sole's move to the odd block beside it. One CI4 picture
has one 16-colour palette, and the two pictures' colours are more (up to 31, none shared), so the 16 are chosen by a palette
reduction over both pictures' texels (the owner's decision, 12-01: the slight colour loss accepted):
  - every texel's colour (RGBA5551) counted over both pictures;
  - Ward's agglomerative clustering: each distinct colour a cluster, then the two clusters whose merge adds the least squared
    error (w1 w2 / (w1 + w2) x the squared distance of their means) merged, until 16 are left -- only clusters of the same
    alpha bit merge. Means in eighths of a 5-bit step, rounded half up; costs compared exactly as integer fractions; a tie
    takes the first pair in order (clusters ordered by their smallest colour);
  - each cluster's colour: its texel-weighted mean, rounded half up to 5 bits a channel;
  - each original colour then takes the nearest of the 16 (squared distance in 5-bit steps, same alpha bit; a tie the lower
    index) -- the usual last step of a palette reduction.
All integers: the C++ twin (ri_akimodel.cpp merge_rigid_part) gets the same bytes.

    merge_mesh(a, b, b_ds=0)                   -> bytes (b's texture s moved by b_ds texels)
    joint_picture(tex_a, pal_a, tex_b, pal_b)  -> (picture, palette, colours before)
    merge(a_mesh, a_tex, a_pal, b_mesh, b_tex, b_pal) -> (mesh, picture, palette)
"""
import struct

COLOURS = 16
BLOCK = 32          # each picture's width (texels): the foot in an even block, the sole in the odd one beside it


class MergeError(Exception):
    pass


def _s8(v): return v - 256 if v > 127 else v


def _mesh_parts(m):
    if len(m) < 8 or m[0] & 0x80: raise MergeError("not a mesh with texture coordinates and normals of its own")
    nv, nt = m[1] & 0x7F, m[2]
    if len(m) < 8 + 8 * nv + 3 * nt: raise MergeError("a mesh shorter than its counts")
    return nv, nt


def _s_range(m):
    nv, _ = _mesh_parts(m)
    hu = m[7] & 0xF0
    s = [m[8 + 8 * i + 3] + hu for i in range(nv)]
    return min(s), max(s)


def merge_mesh(a, b, b_ds=0):
    """mesh b's points and triangles after mesh a's, in a's scale, offsets and texture-coordinate high bits; b's texture s
    moved by b_ds texels"""
    nva, nta = _mesh_parts(a); nvb, ntb = _mesh_parts(b)
    if (a[1] & 0x80) != (b[1] & 0x80): raise MergeError("the meshes' point-count flags differ")
    if b[3]: raise MergeError("the riding mesh has vertex groups of its own")
    if nva + nvb > 127 or nta + ntb > 127: raise MergeError("more than 127 points or triangles")
    sa, sb = (a[0] & 0x7F) + 1, (b[0] & 0x7F) + 1
    offa = [_s8(a[4 + q]) * 16 for q in range(3)]
    offb = [_s8(b[4 + q]) * 16 for q in range(3)]
    hua, hva = a[7] & 0xF0, (a[7] << 4) & 0xF0
    hub, hvb = b[7] & 0xF0, (b[7] << 4) & 0xF0
    out = bytearray(a[:8])
    out[1] = (a[1] & 0x80) | (nva + nvb)
    out[2] = nta + ntb
    out += a[8:8 + 8 * nva]
    for i in range(nvb):
        p = b[8 + 8 * i:16 + 8 * i]
        q = bytearray(8)
        for k in range(3):
            v = (_s8(p[k]) + offb[k]) * sb
            if v % sa: raise MergeError("a point the merged mesh's scale can't hold")
            c = v // sa - offa[k]
            if not -128 <= c <= 127: raise MergeError("a point outside the merged mesh's offsets")
            q[k] = c & 0xFF
        s = p[3] + hub + b_ds - hua; t = p[4] + hvb - hva
        if not (0 <= s <= 255 and 0 <= t <= 255): raise MergeError("texture coordinates the merged mesh can't hold")
        q[3], q[4] = s, t
        q[5:8] = p[5:8]
        out += q
    o = 8 + 8 * nva
    out += a[o:o + 3 * nta]
    o = 8 + 8 * nvb
    for x in b[o:o + 3 * ntb]:
        out.append((x & 0x80) | ((x & 0x7F) + nva))
    if len(out) & 1: out.append(0)             # (the games' mesh files are an even length)
    return bytes(out)


# ---- the picture -------------------------------------------------------------------------------------------------------------
def _rgb(c): return ((c >> 11) & 31, (c >> 6) & 31, (c >> 1) & 31)


def _texels(tex, pal):
    """a CI4 picture's texels as RGBA5551 colours, row by row"""
    w, h = tex[0] + 1, tex[1] + 1
    out = []
    for i in range(w * h):
        b = tex[8 + (i >> 1)]
        k = b >> 4 if not i & 1 else b & 15
        out.append(struct.unpack_from(">H", pal, 2 * k)[0] if 2 * k + 2 <= len(pal) else 0)
    return out


def reduce_colours(counts, n=COLOURS):
    """{RGBA5551: texel count} -> (palette [n or fewer RGBA5551], {colour: palette index})"""
    cols = sorted(counts)
    if len(cols) <= n:
        return cols, {c: i for i, c in enumerate(cols)}
    # cluster: [alpha, w, sum r, sum g, sum b]
    cl = [[c & 1, counts[c]] + [v * counts[c] for v in _rgb(c)] for c in cols]
    mean8 = lambda x: [(16 * s + x[1]) // (2 * x[1]) for s in x[2:5]]          # (eighths of a 5-bit step, rounded half up)
    while len(cl) > n:
        best = None
        means = [mean8(x) for x in cl]
        for i in range(len(cl)):
            for j in range(i + 1, len(cl)):
                if cl[i][0] != cl[j][0]: continue
                wi, wj = cl[i][1], cl[j][1]
                d2 = sum((p - q) * (p - q) for p, q in zip(means[i], means[j]))
                num, den = wi * wj * d2, wi + wj
                if best is None or num * best[1] < best[0] * den: best = (num, den, i, j)
        if best is None: raise MergeError("more colours of each alpha than the palette holds")
        _, _, i, j = best
        cl[i] = [cl[i][0], cl[i][1] + cl[j][1]] + [cl[i][2 + k] + cl[j][2 + k] for k in range(3)]
        del cl[j]
    pal = []
    for x in cl:
        r, g, b = [(2 * s + x[1]) // (2 * x[1]) for s in x[2:5]]
        pal.append(min(r, 31) << 11 | min(g, 31) << 6 | min(b, 31) << 1 | x[0])
    index = {}
    for c in cols:
        rgb = _rgb(c)
        best = None
        for k, p in enumerate(pal):
            if (p & 1) != (c & 1): continue
            d = sum((u - v) * (u - v) for u, v in zip(rgb, _rgb(p)))
            if best is None or d < best[0]: best = (d, k)
        index[c] = best[1]
    return pal, index


def joint_picture(tex_a, pal_a, tex_b, pal_b):
    """two 32-wide CI4 pictures of the same height -> one 64-wide CI4 picture (a on the left, b on the right), its 16-colour
    palette (0x20 bytes) and how many colours the two had"""
    for t in (tex_a, tex_b):
        if t[2] != 0 or t[0] + 1 != BLOCK or t[6] != 5: raise MergeError("not a 32-wide CI4 picture")
    if tex_a[1] != tex_b[1] or tex_a[7] != tex_b[7]: raise MergeError("pictures of different heights")
    h = tex_a[1] + 1
    ta, tb = _texels(tex_a, pal_a), _texels(tex_b, pal_b)
    counts = {}
    for c in ta + tb: counts[c] = counts.get(c, 0) + 1
    pal, index = reduce_colours(counts)
    pal = pal + [0] * (COLOURS - len(pal))
    w = 2 * BLOCK
    head = bytearray(tex_a[:8])
    head[0] = w - 1; head[3] = COLOURS; head[6] = 6
    px = bytearray(w * h // 2)
    for y in range(h):
        for x in range(w):
            c = ta[y * BLOCK + x] if x < BLOCK else tb[y * BLOCK + x - BLOCK]
            i = y * w + x
            px[i >> 1] |= index[c] << 4 if not i & 1 else index[c]
    return bytes(head) + bytes(px), struct.pack(">%dH" % COLOURS, *pal), len(counts)


def merge(a_mesh, a_tex, a_pal, b_mesh, b_tex, b_pal):
    """part b (riding part a rigidly) merged into part a -> (mesh, picture, palette)"""
    a0, a1 = _s_range(a_mesh); b0, b1 = _s_range(b_mesh)
    blk = a0 // BLOCK
    if blk % 2 or a1 >= (blk + 1) * BLOCK or b1 >= (b0 // BLOCK + 1) * BLOCK:
        raise MergeError("texture coordinates outside one 32-texel block")
    ds = (blk + 1) * BLOCK - (b0 // BLOCK) * BLOCK
    tex, pal, _ = joint_picture(a_tex, a_pal, b_tex, b_pal)
    return merge_mesh(a_mesh, b_mesh, ds), tex, pal
