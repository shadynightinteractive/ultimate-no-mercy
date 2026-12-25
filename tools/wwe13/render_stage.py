"""Developer research: a picture of a WWE '13 (Wii) arena from the player's own disc, drawn in software from its models
(yobj.py) and pictures (tpl.py). Nothing of it goes into the game; it shows what an arena is, to check which set it is.

usage: render_stage.py <bg.pac> <stage id, e.g. 0029> <out.png> [view]
  view: "stage" (default: from the hard camera's side of the ring, looking at the entrance set), "set" (close to
        the entrance set, from one side), "top" (from above)
Needs numpy and Pillow. The rigid parts only (yobj.py): the ring's ropes and posts (skinned) are left out.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))     # (tpl, yobj, ypac beside it; python -I leaves it out)

import numpy as np
from PIL import Image

import tpl
import yobj
import ypac


def stage_parts(bg, sid):
    b = open(bg, 'rb').read()
    for tag, name, off, size in ypac.epac(b):
        if tag == 'STG' and name == sid:
            return [(i, ypac.maybe_unpack(raw)[0]) for i, raw in ypac.pach(b[off:off + size])]
    raise SystemExit('no stage ' + sid)


def textures_of(parts):
    tex = {}
    for _, d in parts:
        if ypac.kind_of(d) != 'TEXLIST':
            continue
        for name, t in tpl.tex_list(d):
            for w, h, f, at, _ in tpl.tpl_images(t):
                if f in (0, 1, 2, 3, 4, 5, 6, 14) and name not in tex:
                    tex[name] = np.frombuffer(bytes(tpl.decode(t, w, h, f, at)), np.uint8).reshape(h, w, 4)
                break
    return tex


def look_at(eye, target, up=(0, 1, 0)):
    f = np.array(target, float) - eye; f /= np.linalg.norm(f)
    s = np.cross(f, up); s /= np.linalg.norm(s)
    u = np.cross(s, f)
    return np.array([s, u, -f]), np.array(eye, float)


def draw(parts, tex, W, H, view):
    tris = []
    for i, d in parts:
        if ypac.kind_of(d) != 'DUMY>YOBJ':
            continue
        try:
            meshes, names = yobj.read(d)
        except Exception:
            continue
        for m in meshes:
            for t, vs in m.tris:
                tname = names[t].split('.')[0] if t is not None and t < len(names) else ''
                # (glows, beams, flares and shadows are blended in the game: drawn solid here they would hide the set)
                if any(k in tname.lower() for k in ('glow', 'flare', 'beam', 'shad', 'shdw', 'light', 'lig0', 'ar_tenh')):
                    continue
                img = tex.get(tname)
                try:
                    tris.append(([m.pos[v[0]] for v in vs], [m.uv[v[2]] if v[2] < len(m.uv) else (0, 0) for v in vs],
                                 [m.col[v[1]] if v[1] < len(m.col) else (255, 255, 255, 255) for v in vs], img))
                except IndexError:
                    pass
    if view == 'top':
        R, eye = look_at((0, -30000, 1), (0, 0, 0), (0, 0, 1)); fov = 40
    elif view == 'set':     # (close to the entrance set, a little to one side)
        R, eye = look_at((-1800, -900, 600), (0, -1300, 3600), (0, -1, 0)); fov = 60
    else:   # (WWE '13's y is down: the camera above the ring's far side, looking past the ring at the set)
        R, eye = look_at((0, -1500, -6500), (0, -900, 3500), (0, -1, 0)); fov = 70
    focal = (W / 2) / math.tan(math.radians(fov / 2))
    color = np.zeros((H, W, 3), np.float32); color[:] = (20, 20, 28)
    depth = np.full((H, W), np.inf, np.float32)
    for P, UV, C, img in tris:
        p = (np.array(P, float) - eye) @ R.T
        if np.any(p[:, 2] > -10):
            continue
        z = -p[:, 2]
        sx = W / 2 + focal * p[:, 0] / z; sy = H / 2 - focal * p[:, 1] / z
        x0, x1 = int(max(0, math.floor(sx.min()))), int(min(W - 1, math.ceil(sx.max())))
        y0, y1 = int(max(0, math.floor(sy.min()))), int(min(H - 1, math.ceil(sy.max())))
        if x0 > x1 or y0 > y1 or (x1 - x0) * (y1 - y0) > W * H:
            continue
        xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        d = (sx[1] - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (sy[1] - sy[0])
        if abs(d) < 1e-9:
            continue
        w1 = ((xs - sx[0]) * (sy[2] - sy[0]) - (sx[2] - sx[0]) * (ys - sy[0])) / d
        w2 = ((sx[1] - sx[0]) * (ys - sy[0]) - (xs - sx[0]) * (sy[1] - sy[0])) / d
        w0 = 1 - w1 - w2
        inside = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
        if not inside.any():
            continue
        iz = w0 / z[0] + w1 / z[1] + w2 / z[2]
        zz = 1 / np.where(inside, iz, 1)
        sub = depth[y0:y1 + 1, x0:x1 + 1]
        win = inside & (zz < sub)
        if not win.any():
            continue
        col = np.array(C, float)[:, :3]
        shade = (w0[..., None] * col[0] / z[0] + w1[..., None] * col[1] / z[1] + w2[..., None] * col[2] / z[2]) * zz[..., None] / 255.0
        if img is not None:
            uv = np.array(UV, float)
            u = (w0 * uv[0, 0] / z[0] + w1 * uv[1, 0] / z[1] + w2 * uv[2, 0] / z[2]) * zz
            v = (w0 * uv[0, 1] / z[0] + w1 * uv[1, 1] / z[1] + w2 * uv[2, 1] / z[2]) * zz
            th, tw = img.shape[:2]
            tx = np.mod((u * tw).astype(np.int64), tw); ty = np.mod((v * th).astype(np.int64), th)   # (GX's t: 0 at the first row)
            texel = img[ty, tx]
            win &= texel[..., 3] > 40
            rgb = texel[..., :3] * shade
        else:
            rgb = 200 * shade
        sub[win] = zz[win]
        color[y0:y1 + 1, x0:x1 + 1][win] = rgb[win]
    return Image.fromarray(np.clip(color, 0, 255).astype(np.uint8)), len(tris)


if __name__ == '__main__':
    parts = stage_parts(sys.argv[1], sys.argv[2])
    im, n = draw(parts, textures_of(parts), 960, 540, sys.argv[4] if len(sys.argv) > 4 else 'stage')
    im.save(sys.argv[3])
    print('%d triangles drawn into %s' % (n, sys.argv[3]))
