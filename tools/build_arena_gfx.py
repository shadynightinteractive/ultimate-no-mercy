"""Build authentic full-HD arena graphics for all 79 arenas in Ultimate No Mercy:
  - preview_hd.png     (512x384 RGBA8): Crisp 2x-SSAA 3D arena select previews + sharp show logos
  - backdrop_hd.png    (1280x720 RGB):  Full-color widescreen VS screen backdrops (MatchHD.pac / 3D W13A / ROM)
  - nameplate_bar.png  (768x128 RGBA8): Real ETEX / WM2000 / native-HD metallic broadcast nameplate bars
  - nameplate_logo.png (256x256 RGBA8): Real 256x256 MatchHD.pac / native ROM show & mat logos
  - Plus N64 CI8 nameplate.bin & CI4 backdrop.bin fallbacks when F2 HD ARENA OVERLAYS is OFF.
"""
import json
import math
import os
import struct
import subprocess
import sys
import tempfile
import zipfile
import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageEnhance, ImageFilter

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(SCRIPT_DIR, "wwe13"))
import ypac
import tpl


# ---- Low-level ROM & TPL decoders -------------------------------------------
def aki_lzss(src, n):
    out = bytearray(n)
    ring = bytearray(0x1000)
    r, i, o, flags = 0xFEE, 4, 0, 0
    sn = len(src)
    while o < n and i < sn:
        if not (flags & 0x100):
            flags = src[i] | 0xFF00
            i += 1
        if flags & 1:
            c = src[i]
            i += 1
            out[o] = c
            o += 1
            ring[r] = c
            r = (r + 1) & 0xFFF
        else:
            if i + 1 >= sn:
                break
            lo, hi = src[i], src[i + 1]
            i += 2
            pos = lo | ((hi & 0xF0) << 4)
            cnt = (hi & 0x0F) + 3
            for _ in range(cnt):
                if o >= n:
                    break
                c = ring[pos]
                pos = (pos + 1) & 0xFFF
                out[o] = c
                o += 1
                ring[r] = c
                r = (r + 1) & 0xFFF
        flags >>= 1
    return bytes(out)


def read_rom_bytes(path):
    if path.lower().endswith(".zip"):
        with zipfile.ZipFile(path, "r") as zf:
            for name in zf.namelist():
                if name.lower().endswith((".z64", ".n64", ".v64")):
                    data = zf.read(name)
                    if data[:4] == b"\x37\x80\x40\x12":
                        b = bytearray(data)
                        b[0::2], b[1::2] = data[1::2], data[0::2]
                        return bytes(b)
                    return data
    return open(path, "rb").read()


def read_aki_file(rom, tbl_off, data_off, fid):
    e0, e1 = struct.unpack_from(">II", rom, tbl_off + (fid - 1) * 4)
    off0, packed = e0 & ~1, e0 & 1
    off1 = e1 & ~1
    raw = rom[data_off + off0 : data_off + off1]
    if packed:
        un = struct.unpack_from(">I", raw, 0)[0]
        return aki_lzss(raw, un)
    return raw


def rgba5551_to_rgba(v):
    r = ((v >> 11) & 31) * 255 // 31
    g = ((v >> 6) & 31) * 255 // 31
    b = ((v >> 1) & 31) * 255 // 31
    a = 255 if (v & 1) else 0
    return (r, g, b, a)


def rgba_to_5551(r, g, b, a):
    if a < 128:
        return 0
    return ((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | 1


def decode_tex0(raw):
    assert raw[:4] == b"TEX\x00"
    w, h, fmt, ncl = struct.unpack_from(">HHHH", raw, 4)
    pal = [rgba5551_to_rgba(struct.unpack_from(">H", raw, 16 + 2 * k)[0]) for k in range(ncl)]
    im = Image.new("RGBA", (w, h))
    px = im.load()
    pix = raw[16 + 2 * ncl :]
    for y in range(h):
        for x in range(w):
            if ncl <= 16:
                b = pix[(y * w + x) // 2]
                ix = (b >> 4) if (x & 1) == 0 else (b & 15)
            else:
                ix = pix[y * w + x]
            px[x, y] = pal[ix] if ix < len(pal) else (0, 0, 0, 0)
    return im


def decode_aki_raw_pic(pal_bytes, tex_bytes):
    w, h, ci8 = tex_bytes[0] + 1, tex_bytes[1] + 1, tex_bytes[2] == 1
    ncl = len(pal_bytes) // 2
    pal = [rgba5551_to_rgba(struct.unpack_from(">H", pal_bytes, 2 * k)[0]) for k in range(ncl)]
    im = Image.new("RGBA", (w, h))
    px = im.load()
    pix = tex_bytes[8:]
    for y in range(h):
        for x in range(w):
            idx = y * w + x
            ix = pix[idx] if ci8 else ((pix[idx >> 1] >> 4) if (idx & 1) == 0 else (pix[idx >> 1] & 15))
            px[x, y] = pal[ix] if ix < len(pal) else (0, 0, 0, 0)
    return im


def decode_preview_tiles_bytes(raw6):
    assert len(raw6) == 6 * 2576
    im = Image.new("RGBA", (128, 96))
    for k in range(6):
        tile = decode_tex0(raw6[k * 2576 : (k + 1) * 2576])
        im.paste(tile, (64 * (k // 3), 32 * (k % 3)))
    return im


def decode_preview_bin(path):
    return decode_preview_tiles_bytes(open(path, "rb").read())


def decode_rom_backdrop(rom, tbl_off, data_off, fid0):
    """Decode No Mercy's 40-tile 320x240 CI4 backdrop (fid0 = 32B TLUT + 960B CI4, fid0+1..39 = 960B CI4)."""
    t0 = read_aki_file(rom, tbl_off, data_off, fid0)
    pal = [rgba5551_to_rgba(struct.unpack_from(">H", t0, 2 * k)[0])[:3] for k in range(16)]
    im = Image.new("RGB", (320, 240))
    px = im.load()
    for t in range(40):
        raw = t0[32:] if t == 0 else read_aki_file(rom, tbl_off, data_off, fid0 + t)
        x0, y0 = (t % 5) * 64, (t // 5) * 30
        for y in range(30):
            row = y * 32
            for x in range(0, 64, 2):
                b = raw[row + (x >> 1)]
                px[x0 + x, y0 + y] = pal[(b >> 4) & 15]
                px[x0 + x + 1, y0 + y] = pal[b & 15]
    return im


def decode_tpl_any(t, w, h, fmt, at, ph):
    if fmt not in (8, 9):
        return tpl.decode(t, w, h, fmt, at)
    n_ent, _unp, _pad, pfmt, pat = struct.unpack_from(">HBBII", t, ph)
    pal = []
    for i in range(n_ent):
        v = struct.unpack_from(">H", t, pat + 2 * i)[0]
        if pfmt == 0:
            pal.append((v & 0xFF, v & 0xFF, v & 0xFF, v >> 8))
        elif pfmt == 1:
            r, g, b = tpl.rgb565(v)
            pal.append((r, g, b, 255))
        elif pfmt == 2:
            if v & 0x8000:
                pal.append((tpl.w5((v >> 10) & 31), tpl.w5((v >> 5) & 31), tpl.w5(v & 31), 255))
            else:
                a = ((v >> 12) & 7) * 255 // 7
                pal.append((((v >> 8) & 15) * 17, ((v >> 4) & 15) * 17, (v & 15) * 17, a))
    px = bytearray(w * h * 4)
    bw, bh, _ = tpl.BLOCK[fmt]
    p = at
    for by in range(0, h, bh):
        for bx in range(0, w, bw):
            for j in range(bw * bh):
                x, y = bx + j % bw, by + j // bw
                ix = ((t[p + j // 2] >> (4 if j % 2 == 0 else 0)) & 15) if fmt == 8 else t[p + j]
                if x < w and y < h and ix < len(pal):
                    k = (y * w + x) * 4
                    px[k : k + 4] = bytes(pal[ix])
            p += (bw * bh) // (2 if fmt == 8 else 1)
    return bytes(px)


# ---- Encoders (CI8 TEX\0 and CI4 40-tile VS backdrop fallbacks) -------------
def encode_ci8_tex64x32(im):
    im = im.convert("RGBA").resize((64, 32), Image.LANCZOS)
    opaque_rgb = Image.new("RGB", (64, 32), (0, 0, 0))
    opx = opaque_rgb.load()
    src = im.load()
    alpha_mask = [[src[x, y][3] >= 96 for x in range(64)] for y in range(32)]
    for y in range(32):
        for x in range(64):
            r, g, b, a = src[x, y]
            opx[x, y] = (r, g, b) if a >= 96 else (0, 0, 0)
    q = opaque_rgb.quantize(colors=255, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.NONE)
    qpal = q.getpalette() or []
    pal_u16 = [0] * 256
    pal_u16[0] = 0x0000
    for k in range(min(255, len(qpal) // 3)):
        r, g, b = qpal[3 * k], qpal[3 * k + 1], qpal[3 * k + 2]
        pal_u16[k + 1] = rgba_to_5551(r, g, b, 255)
    qpx = q.load()
    pix = bytearray(64 * 32)
    for y in range(32):
        for x in range(64):
            pix[y * 64 + x] = (qpx[x, y] + 1) if alpha_mask[y][x] else 0
    out = bytearray(16 + 512 + 2048)
    struct.pack_into(">4sHHHHI", out, 0, b"TEX\x00", 64, 32, 0x0802, 256, 0)
    for k in range(256):
        struct.pack_into(">H", out, 16 + 2 * k, pal_u16[k])
    out[528:] = pix
    return bytes(out)


def encode_nameplate_bin(bar_im, logo_im):
    bar = bar_im.convert("RGBA").resize((128, 32), Image.LANCZOS)
    logo = logo_im.convert("RGBA").resize((64, 64), Image.LANCZOS)
    return (
        encode_ci8_tex64x32(bar.crop((0, 0, 64, 32)))
        + encode_ci8_tex64x32(bar.crop((64, 0, 128, 32)))
        + encode_ci8_tex64x32(logo.crop((0, 0, 64, 32)))
        + encode_ci8_tex64x32(logo.crop((0, 32, 64, 64)))
    )


def encode_backdrop_bin(im_320x240):
    rgb = im_320x240.convert("RGB").resize((320, 240), Image.LANCZOS)
    q = rgb.quantize(colors=16, method=Image.Quantize.MEDIANCUT, dither=Image.Dither.FLOYDSTEINBERG)
    qpal = q.getpalette() or []
    out = bytearray(32 + 40 * 960)
    for k in range(min(16, len(qpal) // 3)):
        r, g, b = qpal[3 * k], qpal[3 * k + 1], qpal[3 * k + 2]
        struct.pack_into(">H", out, 2 * k, rgba_to_5551(r, g, b, 255))
    qpx = q.load()
    for t in range(40):
        x0, y0 = (t % 5) * 64, (t // 5) * 30
        base = 32 + t * 960
        for y in range(30):
            row = base + y * 32
            for x in range(0, 64, 2):
                out[row + (x >> 1)] = ((qpx[x0 + x, y0 + y] & 15) << 4) | (qpx[x0 + x + 1, y0 + y] & 15)
    return bytes(out)


# ---- Graphic compositors (Native Full-HD RGBA8) -----------------------------
def trim_alpha(im, thresh=24):
    im = im.convert("RGBA")
    alpha = im.split()[3]
    mask = alpha.point(lambda p: 255 if p >= thresh else 0)
    bbox = mask.getbbox()
    return im.crop(bbox) if bbox else im


def fit_logo_badge(logo_im, size=256, pad=12):
    lg = trim_alpha(logo_im)
    w, h = lg.size
    if w == 0 or h == 0:
        return Image.new("RGBA", (size, size), (0, 0, 0, 0))
    scale = min((size - 2 * pad) / w, (size - 2 * pad) / h)
    nw, nh = max(1, int(round(w * scale))), max(1, int(round(h * scale)))
    lg = lg.resize((nw, nh), Image.LANCZOS)
    canvas = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    ox, oy = (size - nw) // 2, (size - nh) // 2
    # Smooth soft drop shadow so show logos pop crisply over any bar or backdrop
    shadow = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    sil = Image.new("RGBA", (nw, nh), (0, 0, 0, 0))
    sil.putalpha(lg.split()[3].point(lambda p: int(p * 0.80)))
    shadow.alpha_composite(sil, (ox, min(size - nh, oy + max(2, size // 64))))
    shadow = shadow.filter(ImageFilter.GaussianBlur(radius=max(1.5, size / 72.0)))
    canvas.alpha_composite(shadow)
    canvas.alpha_composite(lg, (ox, oy))
    return canvas


def dominant_accent(im, default=(180, 35, 35)):
    im = im.convert("RGBA").resize((32, 32), Image.BILINEAR)
    best = None
    best_score = -1.0
    for r, g, b, a in im.getdata():
        if a < 128:
            continue
        mx, mn = max(r, g, b), min(r, g, b)
        sat = (mx - mn) / 255.0
        lum = (r + g + b) / (3.0 * 255.0)
        score = sat * (0.4 + 0.6 * lum)
        if 0.18 < lum < 0.92 and score > best_score:
            best_score = score
            best = (r, g, b)
    if best and best_score > 0.18:
        return best
    return default


def make_styled_bar(accent_rgb, accent2_rgb=None, width=768, height=128):
    """Render a native full-HD broadcast nameplate bar directly at 768x128 RGBA8 (zero low-res upscaling)."""
    r, g, b = [float(c) for c in accent_rgb]
    if accent2_rgb:
        r2, g2, b2 = [float(c) for c in accent2_rgb]
    else:
        r2, g2, b2 = min(255.0, r * 1.28 + 38.0), min(255.0, g * 1.28 + 38.0), min(255.0, b * 1.28 + 38.0)

    yy, xx = np.mgrid[0:height, 0:width].astype(np.float32)
    nx = xx / float(width - 1)
    ny = yy / float(height - 1)

    pad_y = max(4, height // 16)
    pad_x = max(6, width // 128)
    inside = (yy >= pad_y) & (yy < height - pad_y) & (xx >= pad_x) & (xx < width - pad_x)
    ny_in = np.clip((yy - pad_y) / float(height - 2 * pad_y - 1), 0.0, 1.0)

    # Smooth metallic dark interior with edge accent glow + subtle horizontal broadcast sheen + hairline scanlines
    edge_glow = np.maximum(0.0, 1.0 - np.minimum(nx, 1.0 - nx) * 3.4) ** 1.4
    v_grad = 0.36 + 0.64 * (1.0 - np.abs(ny_in - 0.42) * 1.35)
    sheen = np.exp(-((nx - 0.28 - 0.14 * ny_in) / 0.14) ** 2) * 0.24
    scan = np.where((yy.astype(np.int32) % 4) < 2, 1.0, 0.94)
    k = (0.14 + 0.36 * edge_glow + sheen) * v_grad * scan

    cr = np.clip(r * k + 12.0 * v_grad + 35.0 * sheen, 8.0, 255.0)
    cg = np.clip(g * k + 12.0 * v_grad + 35.0 * sheen, 8.0, 255.0)
    cb = np.clip(b * k + 15.0 * v_grad + 40.0 * sheen, 10.0, 255.0)
    ca = np.where(inside, 236.0, 0.0)

    # Crisp double-bevel chrome/accent top, bottom, and side rails
    outer_b = 4
    inner_b = 3
    top_outer = (yy >= pad_y) & (yy < pad_y + outer_b) & inside
    top_inner = (yy >= pad_y + outer_b) & (yy < pad_y + outer_b + inner_b) & inside
    bot_outer = (yy >= height - pad_y - outer_b) & (yy < height - pad_y) & inside
    bot_inner = (yy >= height - pad_y - outer_b - inner_b) & (yy < height - pad_y - outer_b) & inside
    side_rail = ((xx >= pad_x) & (xx < pad_x + 6) | (xx >= width - pad_x - 6) & (xx < width - pad_x)) & inside

    rail_hi = 0.85 + 0.15 * np.sin(nx * math.pi)
    for mask, mul in ((top_outer, 1.02), (bot_outer, 0.92), (top_inner, 0.58), (bot_inner, 0.55), (side_rail, 0.82)):
        cr = np.where(mask, np.clip(r2 * mul * rail_hi, 0, 255), cr)
        cg = np.where(mask, np.clip(g2 * mul * rail_hi, 0, 255), cg)
        cb = np.where(mask, np.clip(b2 * mul * rail_hi, 0, 255), cb)
        ca = np.where(mask, 255.0, ca)

    arr = np.stack([cr, cg, cb, ca], axis=-1).astype(np.uint8)
    return Image.fromarray(arr, mode="RGBA")


def strip_border_bg(im):
    im = im.convert("RGBA")
    w, h = im.size
    px = im.load()
    corners = [px[0, 0], px[w - 1, 0], px[0, h - 1], px[w - 1, h - 1]]
    if all(c[3] < 32 for c in corners):
        return im
    ref = corners[0]
    same = sum(1 for c in corners if abs(c[0] - ref[0]) + abs(c[1] - ref[1]) + abs(c[2] - ref[2]) < 36 and c[3] > 200)
    if same < 3:
        return im
    out = im.copy()
    opx = out.load()
    visited = set()
    stack = [(0, 0), (w - 1, 0), (0, h - 1), (w - 1, h - 1)]
    while stack:
        x, y = stack.pop()
        if (x, y) in visited or x < 0 or y < 0 or x >= w or y >= h:
            continue
        visited.add((x, y))
        c = opx[x, y]
        if abs(c[0] - ref[0]) + abs(c[1] - ref[1]) + abs(c[2] - ref[2]) < 42:
            opx[x, y] = (0, 0, 0, 0)
            stack.extend(((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)))
    return out


def make_hd_vs_backdrop(base_im, logo_im, accent_rgb, bw=False, out_size=(1280, 720), is_matchhd=False):
    """Build a crisp native full-HD VS screen backdrop directly at out_size using NumPy (zero 320x240 upscaling!)."""
    ow, oh = out_size
    sw, sh = base_im.size
    # Only apply corner patch if source is a legacy 128x96 preview.bin with stamped logo
    if sw == 128 and sh == 96:
        clean = base_im.convert("RGB").copy()
        cpx = clean.load()
        for y in range(41, 96):
            for x in range(67, 128):
                mx = max(0, min(66, 133 - x))
                r0, g0, b0 = cpx[mx, y]
                cpx[x, y] = (int(r0 * 0.72), int(g0 * 0.72), int(b0 * 0.72))
        crop = clean.crop((4, 4, 120, 88))
    else:
        crop = base_im.convert("RGB")

    # Center aspect-preserving cover crop so backgrounds never look stretched
    src_ar = crop.size[0] / max(1, crop.size[1])
    dst_ar = ow / max(1, oh)
    if src_ar > dst_ar * 1.05:
        keep_w = int(round(crop.size[1] * dst_ar))
        x0 = (crop.size[0] - keep_w) // 2
        crop = crop.crop((x0, 0, x0 + keep_w, crop.size[1]))
    elif dst_ar > src_ar * 1.15 and not is_matchhd:
        keep_h = int(round(crop.size[0] / dst_ar))
        y0 = max(0, (crop.size[1] - keep_h) // 2)
        crop = crop.crop((0, y0, crop.size[0], min(crop.size[1], y0 + keep_h)))

    bg = crop.resize((ow, oh), Image.LANCZOS)
    if sw < ow // 2:
        bg = bg.filter(ImageFilter.GaussianBlur(radius=1.1))
    bg = ImageEnhance.Contrast(bg).enhance(1.18 if is_matchhd else 1.28)

    arr = np.asarray(bg, dtype=np.float32)
    yy, xx = np.mgrid[0:oh, 0:ow].astype(np.float32)
    nx = (xx - ow * 0.5) / (ow * 0.5)
    ny = (yy - oh * 0.48) / (oh * 0.5)

    ar, ag, ab = (195.0, 195.0, 195.0) if bw else tuple(float(c) for c in accent_rgb)
    mx = max(ar, ag, ab, 1.0)
    tr, tg, tb = ar * 230.0 / mx, ag * 230.0 / mx, ab * 230.0 / mx

    lum = np.clip((0.30 * arr[:, :, 0] + 0.59 * arr[:, :, 1] + 0.11 * arr[:, :, 2]) / 255.0, 0.0, 1.0)
    vig = np.clip(1.0 - 0.52 * (nx * nx) - 0.28 * (ny * ny), 0.24, 1.0)
    # Subtle fine broadcast scanlines at native resolution (never thick 3x-upscaled bars)
    scan = np.where((yy.astype(np.int32) % 4) < 2, 1.0, 0.96)
    beam = np.maximum(0.0, 1.0 - np.abs(nx) * 2.1) * np.maximum(0.0, 1.0 - np.abs(ny + 0.22) * 1.4)

    if bw:
        g_l = np.clip((lum - 0.06) * 1.18, 0.0, 1.0) * 235.0
        dr = g_l * vig * scan + 28.0 * beam
        dg = dr
        db = dr
    elif is_matchhd:
        # Preserve authentic MatchHD.pac colors with moody vignette & center highlight
        tint_w = 0.22
        dr = (tr * lum * tint_w + arr[:, :, 0] * (1.0 - tint_w)) * vig * scan + tr * 0.14 * beam
        dg = (tg * lum * tint_w + arr[:, :, 1] * (1.0 - tint_w)) * vig * scan + tg * 0.14 * beam
        db = (tb * lum * tint_w + arr[:, :, 2] * (1.0 - tint_w)) * vig * scan + tb * 0.14 * beam
    else:
        lum_g = np.clip((lum - 0.08) * 1.22, 0.0, 1.0)
        dr = (tr * lum_g * 0.45 + arr[:, :, 0] * 0.55) * vig * scan + tr * 0.16 * beam
        dg = (tg * lum_g * 0.45 + arr[:, :, 1] * 0.55) * vig * scan + tg * 0.16 * beam
        db = (tb * lum_g * 0.45 + arr[:, :, 2] * 0.55) * vig * scan + tb * 0.16 * beam

    out_rgb = np.clip(np.stack([dr, dg, db], axis=-1), 0, 255).astype(np.uint8)
    out = Image.fromarray(out_rgb, mode="RGB").convert("RGBA")

    if logo_im is not None:
        lg = trim_alpha(logo_im)
        lw, lh = lg.size
        if lw > 4 and lh > 4:
            max_w = ow * (148.0 / 320.0) * (0.76 if ow / oh > 1.5 else 1.0)
            max_h = oh * (86.0 / 240.0)
            scale = min(max_w / lw, max_h / lh)
            nw, nh = max(1, int(round(lw * scale))), max(1, int(round(lh * scale)))
            lg = lg.resize((nw, nh), Image.LANCZOS)
            if bw:
                la = lg.split()[3]
                lg = lg.convert("L").convert("RGBA")
                lg.putalpha(la)
            cx = (ow - nw) // 2
            cy = int(oh * (22.0 / 240.0)) + (int(max_h) - nh) // 2
            glow = Image.new("RGBA", (ow, oh), (0, 0, 0, 0))
            sil = Image.new("RGBA", (nw, nh), (0, 0, 0, 255))
            sil.putalpha(lg.split()[3])
            glow.alpha_composite(sil, (cx, cy + max(2, oh // 180)))
            glow = glow.filter(ImageFilter.GaussianBlur(radius=max(3.0, ow / 110.0)))
            out.alpha_composite(glow)
            out.alpha_composite(lg, (cx, cy))
    return out.convert("RGB")


def make_hd_preview(arena_im, logo_im, accent_rgb, bw=False, out_size=(512, 384)):
    """Build a crisp 512x384 RGBA8 Arena Select preview card (No Mercy layout, 4x resolution, zero CI8 tile seams)."""
    ow, oh = out_size
    img = arena_im.convert("RGB").resize((ow, oh), Image.LANCZOS)
    if bw:
        img = img.convert("L").convert("RGB")
    img = ImageEnhance.Contrast(img).enhance(1.08)
    img = ImageEnhance.Color(img).enhance(1.06 if not bw else 0.0)

    # Subtle dark vignette at bottom-right so the show logo badge reads cleanly
    arr = np.asarray(img, dtype=np.float32)
    yy, xx = np.mgrid[0:oh, 0:ow].astype(np.float32)
    nx, ny = xx / float(ow), yy / float(oh)
    br_shade = 1.0 - 0.36 * np.clip((nx - 0.45) / 0.55, 0.0, 1.0) * np.clip((ny - 0.40) / 0.60, 0.0, 1.0)
    arr *= br_shade[:, :, None]
    out = Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode="RGB").convert("RGBA")

    # Crisp broadcast bezel border
    d = ImageDraw.Draw(out)
    r, g, b = (170, 170, 175) if bw else accent_rgb
    d.rectangle((0, 0, ow - 1, oh - 1), outline=(14, 16, 22, 255), width=4)
    d.rectangle((4, 4, ow - 5, oh - 5), outline=(min(255, int(r * 0.85 + 40)), min(255, int(g * 0.85 + 40)), min(255, int(b * 0.85 + 40)), 220), width=2)

    if logo_im is not None:
        lg = trim_alpha(logo_im)
        lw, lh = lg.size
        if lw > 4 and lh > 4:
            max_w, max_h = int(ow * 0.44), int(oh * 0.44)
            scale = min(max_w / lw, max_h / lh)
            nw, nh = max(1, int(round(lw * scale))), max(1, int(round(lh * scale)))
            lg = lg.resize((nw, nh), Image.LANCZOS)
            if bw:
                la = lg.split()[3]
                lg = lg.convert("L").convert("RGBA")
                lg.putalpha(la)
            px = ow - nw - 14
            py = oh - nh - 12
            shadow = Image.new("RGBA", (ow, oh), (0, 0, 0, 0))
            sil = Image.new("RGBA", (nw, nh), (0, 0, 0, 240))
            sil.putalpha(lg.split()[3])
            shadow.alpha_composite(sil, (px, py + 3))
            shadow = shadow.filter(ImageFilter.GaussianBlur(radius=4.0))
            out.alpha_composite(shadow)
            out.alpha_composite(lg, (px, py))
    return out


def extract_match_hd_logos(match_pac):
    """Extract per-stage HD logos (MLYE/MB* -> logo) from MatchHD.pac (e.g. MB28 RAW IS WAR, MB34 SUMMERSLAM)."""
    logos = {}
    if not os.path.isfile(match_pac):
        return logos
    data = open(match_pac, "rb").read()
    for g, name, off, sz in ypac.epac(data):
        if g == "MLYE" and name.startswith("MB") and len(name) == 4 and name[2:].isdigit():
            raw, _ = ypac.maybe_unpack(data[off : off + sz])
            if raw[:4] != b"PACH":
                continue
            for pid, pd in ypac.pach(raw):
                if pid != 7001:
                    continue
                dec, _ = ypac.maybe_unpack(pd)
                cnt = struct.unpack_from("<I", dec, 0)[0]
                if not (0 < cnt < 64):
                    continue
                for i in range(cnt):
                    base = 16 + i * 32
                    if base + 32 > len(dec):
                        break
                    nm = dec[base : base + 16].split(b"\x00", 1)[0].decode("ascii", "ignore").lower()
                    esz, eoff = struct.unpack_from("<II", dec, base + 20)
                    if nm == "logo" and eoff + 4 <= len(dec) and dec[eoff : eoff + 4] == b"\x00\x20\xaf\x30":
                        sub = dec[eoff : eoff + esz]
                        imgs = list(tpl.tpl_images(sub))
                        if imgs:
                            w, h, fmt, at, ph = imgs[0]
                            rgba = decode_tpl_any(sub, w, h, fmt, at, ph)
                            logos[name] = Image.frombytes("RGBA", (w, h), rgba)
    return logos


def decode_wwf_scratch_hd(nm_rom, tbl_off, data_off):
    """Decode the crisp WWF Attitude Scratch Logo from WWF No Mercy ROM 0x0077 (matching load_wwf_logos)."""
    raw = read_aki_file(nm_rom, tbl_off, data_off, 0x0077)
    im = decode_tex0(raw)
    arr = np.asarray(im)
    cx0, cy0, cw, ch = 130, 23, 250, 156
    sub = arr[cy0 : cy0 + ch, cx0 : cx0 + cw]
    r = sub[:, :, 0].astype(np.float32)
    g = sub[:, :, 1].astype(np.float32)
    b = sub[:, :, 2].astype(np.float32)
    mx = np.maximum(np.maximum(r, g), b)
    xs = np.arange(cw)[None, :] + cx0
    is_red = (r > g + 20.0) & (r > b + 15.0) & (xs < 324)
    is_white = (mx > 0.0) & ~(r > g + 20.0)

    cr = np.where(is_white, 255.0, 0.0)
    cg = np.where(is_white, 255.0, 0.0)
    cb = np.where(is_white, 255.0, 0.0)
    ca = np.where(is_white, np.clip((mx / 255.0) ** 1.35, 0.0, 1.0), 0.0)
    red_mask = np.where(is_red, np.clip((r / 175.0) ** 0.72, 0.0, 1.0), 0.0)

    # Gently close 1px gaps in the crimson underline while keeping white W stems cleanly on top.
    pad_rm = np.pad(red_mask, 1, mode="edge")
    nb_stack = np.stack([
        pad_rm[dy : dy + ch, dx : dx + cw]
        for dy in range(3) for dx in range(3)
    ], axis=0)
    nb_max = nb_stack.max(axis=0)
    nb_avg = nb_stack.mean(axis=0)
    a_thick = np.clip(np.maximum(red_mask, 0.55 * nb_max + 0.35 * nb_avg - 0.12), 0.0, 1.0)
    apply_red = (a_thick > 0.05) & (ca < 0.35)
    ra = a_thick * (1.0 - ca)
    tot = ca + ra
    safe_tot = np.where(tot > 0.001, tot, 1.0)
    cr = np.where(apply_red, (cr * ca + 215.0 * ra) / safe_tot, cr)
    cg = np.where(apply_red, (cg * ca + 16.0 * ra) / safe_tot, cg)
    cb = np.where(apply_red, (cb * ca + 28.0 * ra) / safe_tot, cb)
    ca = np.where(apply_red, np.clip(tot, 0.0, 1.0), ca)

    out = np.zeros((ch, cw, 4), dtype=np.uint8)
    out[:, :, 0] = np.clip(np.rint(cr), 0, 255).astype(np.uint8)
    out[:, :, 1] = np.clip(np.rint(cg), 0, 255).astype(np.uint8)
    out[:, :, 2] = np.clip(np.rint(cb), 0, 255).astype(np.uint8)
    out[:, :, 3] = np.clip(np.rint(ca * 255.0), 0, 255).astype(np.uint8)
    # Apply 2:3 pixel aspect correction (480x240 non-square -> true aspect) and trim alpha.
    res = Image.fromarray(out, "RGBA")
    res = res.resize((int(round(cw * (2.0 / 3.0))), ch), Image.LANCZOS)
    return trim_alpha(res, thresh=20)


def _nm_outline_shadow(im, outline_px=3, outline_rgba=(0, 0, 0, 235), shadow_dy=4, shadow_blur=4.0, shadow_alpha=0.82):
    pad = max(outline_px + 2, int(math.ceil(shadow_blur * 2.5)) + abs(shadow_dy) + 4)
    w, h = im.size
    canvas = Image.new("RGBA", (w + 2 * pad, h + 2 * pad), (0, 0, 0, 0))
    a = im.split()[3]
    if shadow_alpha > 0:
        sh = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
        sil = Image.new("RGBA", (w, h), (0, 0, 0, 255))
        sil.putalpha(a.point(lambda p: int(p * shadow_alpha)))
        sh.alpha_composite(sil, (pad, pad + shadow_dy))
        if shadow_blur > 0:
            sh = sh.filter(ImageFilter.GaussianBlur(radius=shadow_blur))
        canvas.alpha_composite(sh)
    if outline_px > 0:
        dil = a
        for _ in range(outline_px):
            dil = dil.filter(ImageFilter.MaxFilter(3))
        out_layer = Image.new("RGBA", (w, h), outline_rgba[:3] + (0,))
        out_layer.putalpha(dil.point(lambda p: int(p * (outline_rgba[3] / 255.0))))
        canvas.alpha_composite(out_layer, (pad, pad))
    canvas.alpha_composite(im, (pad, pad))
    return trim_alpha(canvas, thresh=4)


def _nm_glow(im, color=(95, 175, 255), blur=5.5, strength=0.75):
    pad = int(math.ceil(blur * 3.0)) + 4
    w, h = im.size
    canvas = Image.new("RGBA", (w + 2 * pad, h + 2 * pad), (0, 0, 0, 0))
    gl = Image.new("RGBA", (w, h), color + (0,))
    gl.putalpha(im.split()[3].point(lambda p: int(p * strength)))
    gcan = Image.new("RGBA", canvas.size, (0, 0, 0, 0))
    gcan.alpha_composite(gl, (pad, pad))
    gcan = gcan.filter(ImageFilter.GaussianBlur(radius=blur))
    canvas.alpha_composite(gcan)
    canvas.alpha_composite(im, (pad, pad))
    return trim_alpha(canvas, thresh=4)


def _nm_strip_top(im, frac_y):
    arr = np.asarray(im.convert("RGBA")).copy()
    arr[: int(round(arr.shape[0] * frac_y)), :, 3] = 0
    return trim_alpha(Image.fromarray(arr, "RGBA"), thresh=16)


def build_stock_nm_preview_hd(v, stage_rgb, nm_rom, tbl_off, data_off, wwf_hd, match_logos, unil_logos):
    """Build a 512x384 RGBA8 Stock WWF No Mercy arena select thumbnail matching the original N64 ROM
    framing (silver-bevel inset frame with transparent outer margin so the show logo pops over the
    bottom-right border), updated 3D stage shot, HD WWE '13 logos where available, and WWF Scratch logo."""
    ow, oh = 512, 384
    out = Image.new("RGBA", (ow, oh), (0, 0, 0, 0))
    fx0, fy0, fx1, fy1 = 4, 4, 476, 360
    bw = 8

    sh = Image.new("RGBA", (ow, oh), (0, 0, 0, 0))
    ImageDraw.Draw(sh).rectangle((fx0 + 3, fy0 + 3, fx1 + 4, fy1 + 4), fill=(0, 0, 0, 145))
    out.alpha_composite(sh.filter(ImageFilter.GaussianBlur(radius=3.0)))

    ix0, iy0, ix1, iy1 = fx0 + bw, fy0 + bw, fx1 - bw, fy1 - bw
    st = ImageEnhance.Color(ImageEnhance.Contrast(stage_rgb.convert("RGB")).enhance(1.06)).enhance(1.06)
    st = st.resize((ix1 - ix0, iy1 - iy0), Image.LANCZOS).convert("RGBA")

    frame = Image.new("RGBA", (ow, oh), (0, 0, 0, 0))
    dr = ImageDraw.Draw(frame)
    dr.rectangle((fx0 - 1, fy0 - 1, fx1, fy1), fill=(26, 28, 32, 240))
    dr.rectangle((fx0, fy0, fx1 - 1, fy1 - 1), fill=(208, 212, 220, 255))
    dr.line([(fx0, fy0), (fx1 - 1, fy0)], fill=(238, 242, 248, 255), width=2)
    dr.line([(fx0, fy0), (fx0, fy1 - 1)], fill=(232, 236, 244, 255), width=2)
    dr.line([(fx0 + 1, fy1 - 2), (fx1 - 1, fy1 - 2)], fill=(158, 162, 172, 255), width=2)
    dr.line([(fx1 - 2, fy0 + 1), (fx1 - 2, fy1 - 1)], fill=(158, 162, 172, 255), width=2)
    dr.rectangle((fx0 + 4, fy0 + 4, fx1 - 5, fy1 - 5), fill=(72, 76, 84, 255))
    dr.rectangle((fx0 + 6, fy0 + 6, fx1 - 7, fy1 - 7), fill=(36, 38, 44, 255))
    frame.paste(st, (ix0, iy0))
    out.alpha_composite(frame)

    def scaled_wwf(h, outline_px=2):
        w = max(1, int(round(wwf_hd.width * h / wwf_hd.height)))
        return _nm_outline_shadow(
            wwf_hd.resize((w, h), Image.LANCZOS),
            outline_px=outline_px, outline_rgba=(0, 0, 0, 245), shadow_dy=2, shadow_blur=2.5,
        )

    if v == 0:
        src = match_logos.get("MB28") or unil_logos.get("0030")
        lg = _nm_outline_shadow(trim_alpha(src, thresh=16).resize((196, 184), Image.LANCZOS), outline_px=2, outline_rgba=(0, 0, 0, 245))
        rm, bm = 6, 4
    elif v == 1:
        vs = decode_rom_backdrop(nm_rom, tbl_off, data_off, 0x468D + 40 * 1)
        crop = vs.crop((58, 38, 264, 178)).convert("RGBA")
        arr = np.asarray(crop).copy()
        r, g, b = arr[:, :, 0].astype(np.int32), arr[:, :, 1].astype(np.int32), arr[:, :, 2].astype(np.int32)
        bg = (np.maximum(np.maximum(r, g), b) < 22) & (r < 20)
        rom_wwf = np.zeros(bg.shape, dtype=bool)
        rom_wwf[:58, :106] = True
        is_w = (r > 130) & (g > 130) & (b > 130)
        rom_wwf &= ~((np.arange(bg.shape[1])[None, :] >= 84) & (np.arange(bg.shape[0])[:, None] >= 32) & is_w)
        arr[bg | rom_wwf, 3] = 0
        nm_b = trim_alpha(Image.fromarray(arr, "RGBA"), thresh=16)
        tw = 286
        th = max(1, int(round(nm_b.height * tw / nm_b.width)))
        nm_b = ImageEnhance.Contrast(nm_b.resize((tw, th), Image.LANCZOS)).enhance(1.12)
        can = Image.new("RGBA", (tw + 20, th + 48), (0, 0, 0, 0))
        can.alpha_composite(nm_b, (10, 36))
        can.alpha_composite(scaled_wwf(74), (42, 6))
        lg = _nm_outline_shadow(trim_alpha(can, thresh=8), outline_px=0)
        rm, bm = 8, 4
    elif v == 2:
        sd = trim_alpha(unil_logos["0029"], thresh=16)
        tw = 232
        sd = _nm_outline_shadow(sd.resize((tw, max(1, int(round(sd.height * tw / sd.width)))), Image.LANCZOS), outline_px=2, outline_rgba=(0, 0, 0, 240), shadow_dy=3, shadow_blur=3.5)
        ws = scaled_wwf(74)
        can = Image.new("RGBA", (sd.width + 16, sd.height + 52), (0, 0, 0, 0))
        can.alpha_composite(sd, (0, 44))
        can.alpha_composite(ws, (sd.width - ws.width - 28, 0))
        lg = trim_alpha(can, thresh=6)
        rm, bm = 6, 4
    elif v == 3:
        kotr = trim_alpha(decode_tex0(read_aki_file(nm_rom, tbl_off, data_off, 0x467D)), thresh=16)
        tw = 304
        kotr = _nm_outline_shadow(kotr.resize((tw, max(1, int(round(kotr.height * tw / kotr.width)))), Image.LANCZOS), outline_px=3, outline_rgba=(10, 12, 18, 250))
        ws = scaled_wwf(66)
        can = Image.new("RGBA", (kotr.width + 16, kotr.height + 68), (0, 0, 0, 0))
        can.alpha_composite(kotr, (8, 60))
        can.alpha_composite(ws, ((can.width - ws.width) // 2 + 2, 0))
        lg = trim_alpha(can, thresh=6)
        rm, bm = 10, 8
    elif v == 4:
        ss = _nm_strip_top(match_logos.get("MB34") or unil_logos.get("0034"), 0.36)
        tw = 324
        ss = _nm_outline_shadow(ss.resize((tw, max(1, int(round(ss.height * tw / ss.width * 1.12)))), Image.LANCZOS), outline_px=3, outline_rgba=(0, 0, 0, 250))
        ws = scaled_wwf(72)
        can = Image.new("RGBA", (ss.width + 16, ss.height + 80), (0, 0, 0, 0))
        can.alpha_composite(ss, (8, 72))
        can.alpha_composite(ws, ((can.width - ws.width) // 2 + 4, 0))
        lg = trim_alpha(can, thresh=6)
        rm, bm = 8, 6
    elif v == 5:
        S = 4
        hw, hh = 196 * S, 174 * S
        hx = Image.new("RGBA", (hw, hh), (0, 0, 0, 0))
        hdr = ImageDraw.Draw(hx)
        cx, cy = hw / 2.0, hh / 2.0
        hpts = lambda rx, ry: [(cx + rx * math.cos(math.radians(60 * k)), cy + ry * math.sin(math.radians(60 * k))) for k in range(6)]
        hdr.polygon(hpts(92 * S, 82 * S), fill=(12, 12, 14, 255))
        hdr.polygon(hpts(87 * S, 77 * S), fill=(210, 214, 222, 255))
        hdr.polygon(hpts(81 * S, 71 * S), fill=(108, 112, 122, 255))
        hdr.polygon(hpts(76 * S, 66 * S), fill=(16, 16, 20, 255))
        hdr.ellipse((cx - 56 * S, cy - 56 * S, cx + 56 * S, cy + 56 * S), fill=(195, 22, 24, 255))
        hdr.ellipse((cx - 46 * S, cy - 46 * S, cx + 46 * S, cy + 46 * S), fill=(162, 16, 18, 255))
        hdr.rectangle((cx - 10 * S, cy - 32 * S, cx + 12 * S, cy + 32 * S), fill=(16, 14, 16, 255))
        hdr.polygon([(cx - 26 * S, cy - 12 * S), (cx + 2 * S, cy - 34 * S), (cx + 2 * S, cy - 10 * S)], fill=(16, 14, 16, 255))
        hx = hx.resize((hw // S, hh // S), Image.LANCZOS)
        ss_txt = trim_alpha(decode_tex0(read_aki_file(nm_rom, tbl_off, data_off, 0x4630)), thresh=24)
        w_surv = _nm_outline_shadow(trim_alpha(ss_txt.crop((0, 0, 67, ss_txt.height)), thresh=24).resize((224, 34), Image.LANCZOS), outline_px=3, outline_rgba=(0, 0, 0, 250), shadow_dy=2, shadow_blur=2.0)
        w_ser = _nm_outline_shadow(trim_alpha(ss_txt.crop((69, 0, 113, ss_txt.height)), thresh=24).resize((152, 28), Image.LANCZOS), outline_px=3, outline_rgba=(0, 0, 0, 250), shadow_dy=2, shadow_blur=2.0)
        can = Image.new("RGBA", (278, 198), (0, 0, 0, 0))
        can.alpha_composite(hx, (66, 16))
        can.alpha_composite(scaled_wwf(66), (16, 18))
        can.alpha_composite(w_surv, (40, 88))
        can.alpha_composite(w_ser, (96, 120))
        lg = _nm_outline_shadow(trim_alpha(can, thresh=6), outline_px=0)
        rm, bm = 6, 4
    elif v == 6:
        rr_raw = decode_tex0(read_aki_file(nm_rom, tbl_off, data_off, 0x4682))
        arr = np.asarray(rr_raw.crop((19, 17, 111, 27)).convert("RGBA")).copy()
        keep_asc = np.zeros(arr.shape[1], dtype=bool)
        keep_asc[32:39] = True
        keep_asc[67:82] = True
        arr[:2, ~keep_asc, 3] = 0
        r, g, b = arr[:, :, 0].astype(np.int32), arr[:, :, 1].astype(np.int32), arr[:, :, 2].astype(np.int32)
        arr[(arr[:, :, 3] < 64) | ((r < 85) & (g < 32) & (b < 38)), 3] = 0
        rr_t = ImageEnhance.Color(ImageEnhance.Contrast(trim_alpha(Image.fromarray(arr, "RGBA"), thresh=16)).enhance(1.22)).enhance(1.30)
        tw = 276
        rr_t = rr_t.resize((tw, max(1, int(round(rr_t.height * tw / rr_t.width * 1.48)))), Image.LANCZOS)
        rr_t = _nm_outline_shadow(rr_t, outline_px=2, outline_rgba=(245, 245, 245, 235), shadow_dy=0, shadow_blur=0.0, shadow_alpha=0.0)
        rr_t = _nm_outline_shadow(rr_t, outline_px=3, outline_rgba=(0, 0, 0, 250))
        ws = scaled_wwf(66)
        can = Image.new("RGBA", (rr_t.width + 16, rr_t.height + 64), (0, 0, 0, 0))
        can.alpha_composite(rr_t, (8, 58))
        can.alpha_composite(ws, ((can.width - ws.width) // 2 + 2, 0))
        lg = trim_alpha(can, thresh=6)
        rm, bm = 10, 6
    elif v == 7:
        wm_raw = trim_alpha(decode_tex0(read_aki_file(nm_rom, tbl_off, data_off, 0x4632)), thresh=24)
        restle = trim_alpha(wm_raw.crop((17, 0, 111, wm_raw.height)), thresh=24)
        rw = 258
        rh = max(1, int(round(restle.height * rw / restle.width * 1.18)))
        restle = restle.resize((rw, rh), Image.LANCZOS)
        rarr = np.asarray(restle).copy()
        for y in range(rh):
            shade = 0.84 + 0.16 * math.cos((y / max(1, rh - 1) - 0.35) * math.pi)
            rarr[y, :, :3] = np.clip(rarr[y, :, :3].astype(np.float32) * shade, 0, 255).astype(np.uint8)
        restle = _nm_outline_shadow(Image.fromarray(rarr, "RGBA"), outline_px=3, outline_rgba=(0, 0, 0, 250), shadow_dy=3, shadow_blur=3.5)
        ws = scaled_wwf(98, outline_px=3)
        can = Image.new("RGBA", (ws.width + restle.width - 14, max(ws.height, restle.height) + 12), (0, 0, 0, 0))
        can.alpha_composite(restle, (ws.width - 20, int(ws.height * 0.42)))
        can.alpha_composite(ws, (0, 0))
        lg = trim_alpha(can, thresh=6)
        rm, bm = 12, 8
    elif v == 8:
        bl = _nm_strip_top(unil_logos["0806"], 0.46)
        tw = 304
        bl = _nm_outline_shadow(bl.resize((tw, max(1, int(round(bl.height * tw / bl.width * 1.32)))), Image.LANCZOS), outline_px=2, outline_rgba=(8, 18, 42, 240), shadow_dy=3, shadow_blur=3.5)
        bl = _nm_glow(bl, color=(95, 175, 255), blur=5.5, strength=0.75)
        ws = scaled_wwf(70)
        can = Image.new("RGBA", (bl.width + 16, bl.height + 72), (0, 0, 0, 0))
        can.alpha_composite(bl, (8, 66))
        can.alpha_composite(ws, ((can.width - ws.width) // 2 + 4, 0))
        lg = trim_alpha(can, thresh=6)
        rm, bm = 10, 6
    else:
        ar = _nm_strip_top(unil_logos["0807"], 0.46)
        tw = 316
        ar = _nm_outline_shadow(ar.resize((tw, max(1, int(round(ar.height * tw / ar.width * 1.24)))), Image.LANCZOS), outline_px=3, outline_rgba=(0, 0, 0, 250))
        ws = scaled_wwf(72)
        can = Image.new("RGBA", (ar.width + 16, ar.height + 76), (0, 0, 0, 0))
        can.alpha_composite(ar, (8, 70))
        can.alpha_composite(ws, ((can.width - ws.width) // 2 + 4, 0))
        lg = trim_alpha(can, thresh=6)
        rm, bm = 8, 6

    px = max(4, ow - lg.width - rm)
    py = max(4, oh - lg.height - bm)
    out.alpha_composite(lg, (px, py))
    return out


# ---- WWE '13 PAC extractors (MatchHD.pac + evtgdhd.pac + menuHD.pac) --------
def extract_match_hd(match_pac):
    """Extract 512x256 VS matchup backdrops (MLYE/MB*) from MatchHD.pac (skipping font atlases MENU/M*F)."""
    mlye_bgs = {}
    if not os.path.isfile(match_pac):
        return mlye_bgs
    data = open(match_pac, "rb").read()
    for g, name, off, sz in ypac.epac(data):
        if g == "MLYE" and name.startswith("MB") and len(name) == 4 and name[2:].isdigit():
            stage = "00" + name[2:]
            raw, _ = ypac.maybe_unpack(data[off : off + sz])
            if raw[:4] != b"PACH":
                continue
            for pid, pd in ypac.pach(raw):
                if pid != 7001:
                    continue
                dec, _ = ypac.maybe_unpack(pd)
                cnt = struct.unpack_from("<I", dec, 0)[0]
                if not (0 < cnt < 64):
                    continue
                tex_map = {}
                for i in range(cnt):
                    base = 16 + i * 32
                    if base + 32 > len(dec):
                        break
                    nm = dec[base : base + 16].split(b"\x00", 1)[0].decode("ascii", "ignore").lower()
                    esz, eoff = struct.unpack_from("<II", dec, base + 20)
                    if eoff + 4 <= len(dec) and dec[eoff : eoff + 4] == b"\x00\x20\xaf\x30":
                        sub = dec[eoff : eoff + esz]
                        imgs = list(tpl.tpl_images(sub))
                        if imgs:
                            w, h, fmt, at, ph = imgs[0]
                            rgba = decode_tpl_any(sub, w, h, fmt, at, ph)
                            tex_map[nm] = Image.frombytes("RGBA", (w, h), rgba)
                # Prefer wide 512x256 "bg", else stitched matchup_bg01 (L) + matchup_bg02 (R), else largest bright bg
                bg_im = None
                if "bg" in tex_map and tex_map["bg"].size[0] >= 512 and tex_map["bg"].size[1] >= 256:
                    cand = tex_map["bg"].convert("RGB")
                    if np.asarray(cand).mean() >= 28.0:
                        bg_im = cand
                if bg_im is None and "matchup_bg01" in tex_map and "matchup_bg02" in tex_map:
                    l_im = tex_map["matchup_bg01"].convert("RGB")
                    r_im = tex_map["matchup_bg02"].convert("RGB")
                    st = Image.new("RGB", (l_im.size[0] + r_im.size[0], max(l_im.size[1], r_im.size[1])))
                    st.paste(l_im, (0, 0))
                    st.paste(r_im, (l_im.size[0], 0))
                    if np.asarray(st).mean() >= 28.0:
                        bg_im = st
                if bg_im is None:
                    cands = [(im.size[0] * im.size[1], im) for nm, im in tex_map.items() if "bg" in nm and im.size[0] >= 128]
                    if cands:
                        cands.sort(key=lambda x: x[0], reverse=True)
                        cand = cands[0][1].convert("RGB")
                        if np.asarray(cand).mean() >= 28.0:
                            bg_im = cand
                if bg_im is not None:
                    mlye_bgs[stage] = bg_im
    return mlye_bgs


def extract_etex_and_unil(evt_pac, menu_pac):
    etex_bars = {}
    etex_logos = {}
    unil_logos = {}

    def walk_pach(raw, path_ids, out_imgs):
        raw, _ = ypac.maybe_unpack(raw)
        if raw[:4] == b"PACH":
            for pid, pdata in ypac.pach(raw):
                walk_pach(pdata, path_ids + (pid,), out_imgs)
        elif raw[:4] == b"\x00\x20\xaf\x30":
            for idx, (w, h, fmt, at, ph) in enumerate(tpl.tpl_images(raw)):
                rgba = decode_tpl_any(raw, w, h, fmt, at, ph)
                out_imgs.append((path_ids, idx, Image.frombytes("RGBA", (w, h), rgba)))

    mdata = open(menu_pac, "rb").read()
    for g, name, off, sz in ypac.epac(mdata):
        if g == "UNIL" and name.startswith("P") and len(name) == 4 and name[1:].isdigit():
            stage = "0" + name[1:]
            imgs = []
            walk_pach(mdata[off : off + sz], (), imgs)
            if imgs:
                unil_logos[stage] = imgs[0][2]

    edata = open(evt_pac, "rb").read()
    for g, name, off, sz in ypac.epac(edata):
        if g == "ETEX" and len(name) == 4 and name.isdigit() and int(name) < 100:
            imgs = []
            walk_pach(edata[off : off + sz], (), imgs)
            best_bar = None
            best_bar_score = -1.0
            for path_ids, idx, im in imgs:
                if not path_ids:
                    continue
                top_pid = path_ids[0]
                if top_pid not in (0, 10):
                    continue
                w, h = im.size
                if path_ids == (0, 0) and name not in etex_logos:
                    etex_logos[name] = im
                aspect = w / max(1, h)
                if w >= 256 and h >= 32 and aspect >= 3.0:
                    trimmed = trim_alpha(im)
                    tw, th = trimmed.size
                    if tw >= 180 and th >= 20:
                        pri = 2.0 if top_pid == 0 else (1.5 if top_pid == 10 else 1.0)
                        score = tw * pri + (120 if path_ids in ((0, 1), (10, 0), (10, 1)) else 0) + (80 if th >= 40 else 0)
                        if score > best_bar_score:
                            best_bar_score = score
                            best_bar = trimmed
            if best_bar is not None:
                etex_bars[name] = best_bar
    return etex_bars, etex_logos, unil_logos


def extract_w13_show_open(evt_pac):
    """Extract WWE '13 ETEX sub 10 (authentic show-opening LIVE! lower-third layers)
    and sub 20/0 (authentic TV broadcast copyright bug) for every stage."""
    s10_map = {}
    s20_map = {}
    if not os.path.isfile(evt_pac):
        return s10_map, s20_map

    def walk_pach(raw, path_ids, out_imgs):
        raw, _ = ypac.maybe_unpack(raw)
        if raw[:4] == b"PACH":
            for pid, pdata in ypac.pach(raw):
                walk_pach(pdata, path_ids + (pid,), out_imgs)
        elif raw[:4] == b"\x00\x20\xaf\x30":
            for idx, (w, h, fmt, at, ph) in enumerate(tpl.tpl_images(raw)):
                rgba = decode_tpl_any(raw, w, h, fmt, at, ph)
                out_imgs.append((path_ids, idx, Image.frombytes("RGBA", (w, h), rgba)))

    edata = open(evt_pac, "rb").read()
    for g, name, off, sz in ypac.epac(edata):
        if g == "ETEX" and len(name) == 4 and name.isdigit() and int(name) < 100:
            imgs = []
            walk_pach(edata[off : off + sz], (), imgs)
            d10 = {}
            for pids, _idx, im in imgs:
                if len(pids) >= 2 and pids[0] == 10:
                    d10[pids[1]] = im
                elif len(pids) >= 2 and pids[0] == 20 and pids[1] == 0:
                    s20_map[name] = im
            if d10:
                s10_map[name] = d10
    return s10_map, s20_map


def _load_broadcast_font(size, bold=True):
    cands = (
        ["C:/Windows/Fonts/arialbd.ttf", "C:/Windows/Fonts/impact.ttf", "C:/Windows/Fonts/segoeuib.ttf"]
        if bold else
        ["C:/Windows/Fonts/arial.ttf", "C:/Windows/Fonts/segoeui.ttf"]
    )
    for p in cands:
        if os.path.isfile(p):
            try:
                from PIL import ImageFont
                return ImageFont.truetype(p, size)
            except Exception:
                pass
    from PIL import ImageFont
    return ImageFont.load_default()


def _paste_fit(dst, src, box, pad=4, align_x="center"):
    """Alpha-composite trimmed `src` into `box = (x0, y0, x1, y1)` preserving aspect ratio."""
    if src is None:
        return
    tr = trim_alpha(src.convert("RGBA"))
    if tr.width < 2 or tr.height < 2:
        return
    x0, y0, x1, y1 = box
    bw = max(4, (x1 - x0) - 2 * pad)
    bh = max(4, (y1 - y0) - 2 * pad)
    sc = min(bw / tr.width, bh / tr.height)
    nw = max(1, int(round(tr.width * sc)))
    nh = max(1, int(round(tr.height * sc)))
    im = tr.resize((nw, nh), Image.LANCZOS)
    if align_x == "left":
        px = x0 + pad
    elif align_x == "right":
        px = x1 - pad - nw
    else:
        px = x0 + (x1 - x0 - nw) // 2
    py = y0 + (y1 - y0 - nh) // 2
    dst.alpha_composite(im, (px, py))


def _make_subtitle_strip(width, height, accent_rgb):
    """Sleek dark steel lower-third subtitle bar matching broadcast graphics (for Year/Week text)."""
    r, g, b = accent_rgb
    arr = np.zeros((height, width, 4), dtype=np.uint8)
    for y in range(height):
        t = y / max(1, height - 1)
        arr[y, :, 0] = int(12 + 8 * (1.0 - t) + r * 0.04)
        arr[y, :, 1] = int(14 + 8 * (1.0 - t) + g * 0.04)
        arr[y, :, 2] = int(20 + 10 * (1.0 - t) + b * 0.05)
        arr[y, :, 3] = 228
    # Metallic top highlight & accent bottom edge
    arr[0:2, :, 0] = min(255, int(130 + r * 0.35))
    arr[0:2, :, 1] = min(255, int(135 + g * 0.35))
    arr[0:2, :, 2] = min(255, int(145 + b * 0.35))
    arr[0:2, :, 3] = 245
    arr[height - 3 :, :, 0] = r
    arr[height - 3 :, :, 1] = g
    arr[height - 3 :, :, 2] = b
    arr[height - 3 :, :, 3] = 250
    arr[:, 0:4, 0] = r
    arr[:, 0:4, 1] = g
    arr[:, 0:4, 2] = b
    arr[:, 0:4, 3] = 250
    arr[:, width - 4 :, 0] = r
    arr[:, width - 4 :, 1] = g
    arr[:, width - 4 :, 2] = b
    arr[:, width - 4 :, 3] = 250
    return Image.fromarray(arr, mode="RGBA")


def _assemble_letters(s10, order):
    """Assemble individual letter textures (L, I, V, E, !) into a single clean 'LIVE!' strip."""
    parts = [trim_alpha(s10[k].convert("RGBA")) for k in order if k in s10]
    if not parts:
        return None
    h = max(p.height for p in parts)
    gap = max(4, h // 5)
    w = sum(p.width for p in parts) + gap * (len(parts) - 1)
    out = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    cx = 0
    for p in parts:
        out.alpha_composite(p, (cx, (h - p.height) // 2))
        cx += p.width + gap
    return out


def _draw_live_badge(dst, box, accent_rgb, text="LIVE!"):
    """Draw a crisp authentic Attitude Era broadcast LIVE! tag inside `box` when a ROM has none."""
    x0, y0, x1, y1 = box
    d = ImageDraw.Draw(dst)
    font = _load_broadcast_font(int((y1 - y0) * 0.72), bold=True)
    bbox = d.textbbox((0, 0), text, font=font)
    tw, th = bbox[2] - bbox[0], bbox[3] - bbox[1]
    tx = x0 + (x1 - x0 - tw) // 2 - bbox[0]
    ty = y0 + (y1 - y0 - th) // 2 - bbox[1]
    # Crisp shadow + pure white broadcast lettering
    d.text((tx + 2, ty + 2), text, font=font, fill=(0, 0, 0, 220))
    d.text((tx, ty), text, font=font, fill=(248, 250, 255, 255))


def build_w13_show_open_banner(stage, s10, fallback_bar, fallback_logo, accent):
    """Compose a crisp 768x160 RGBA8 authentic WWE '13 TV show-opening lower-third from ETEX sub 10."""
    W, H = 768, 160
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    sub_strip = _make_subtitle_strip(W - 12, 44, accent)

    # Exact Attitude Era stage-specific authentic layouts (verified visually from evtgdhd.pac):
    if stage == "0030" and 0 in s10 and 1 in s10:
        # RAW IS WAR '98: iconic silver steel-truss LIVE! plate (10,1) + metallic red RAW (10,0) + lower truss bar (10,2)!
        top_plate = process_w13_bar(s10[1], accent, darken=1.0, width=W, height=112)
        canvas.alpha_composite(top_plate, (0, 0))
        _paste_fit(canvas, s10[0], (68, 14, 345, 98), pad=4, align_x="center")
        if 2 in s10:
            bot_plate = process_w13_bar(s10[2], accent, darken=1.0, width=W, height=48)
            canvas.alpha_composite(bot_plate, (0, 112))
        else:
            canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage == "0035" and 0 in s10 and 1 in s10:
        # Royal Rumble '98: steel LIVE! plate (10,1) + Rumble logo (10,0)
        top_plate = process_w13_bar(s10[1], accent, darken=1.0, width=W, height=112)
        canvas.alpha_composite(top_plate, (0, 0))
        _paste_fit(canvas, s10[0], (22, 6, 210, 106), pad=2, align_x="center")
        canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage == "0036" and 1 in s10 and 3 in s10:
        # WrestleMania XIV: gold-bordered plate (10,3) + WM XIV logo (10,1) + LIVE!
        top_plate = process_w13_bar(s10[3], accent, darken=1.0, width=W, height=112)
        canvas.alpha_composite(top_plate, (0, 0))
        _paste_fit(canvas, s10[1], (26, 6, 360, 106), pad=4, align_x="left")
        _draw_live_badge(canvas, (520, 20, 736, 94), accent, "LIVE!")
        canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage == "0037" and 0 in s10 and 1 in s10 and 2 in s10:
        # Over The Edge '98: blood-red chrome bar (10,2) + logo (10,1) + LIVE (10,0) + chrome subtitle bar (10,3)
        top_plate = process_w13_bar(s10[2], accent, darken=1.0, width=W, height=112)
        canvas.alpha_composite(top_plate, (0, 0))
        _paste_fit(canvas, s10[1], (28, 8, 300, 104), pad=4, align_x="left")
        _paste_fit(canvas, s10[0], (470, 24, 725, 88), pad=4, align_x="right")
        if 3 in s10:
            bot_plate = process_w13_bar(s10[3], accent, darken=1.0, width=W, height=48)
            canvas.alpha_composite(bot_plate, (0, 112))
        else:
            canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage == "0038" and 0 in s10 and 1 in s10 and 3 in s10:
        # King of the Ring '98: torn black/chrome bar (10,3) + KOTR logo (10,1) + L I V E ! (10,0)
        top_plate = process_w13_bar(s10[3], accent, darken=1.0, width=W, height=112)
        canvas.alpha_composite(top_plate, (0, 0))
        _paste_fit(canvas, s10[1], (24, 6, 360, 106), pad=4, align_x="left")
        _paste_fit(canvas, s10[0], (430, 24, 734, 88), pad=4, align_x="right")
        canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage == "0039" and 4 in s10 and 6 in s10:
        # SummerSlam '98: fiery red/gold pill bar (10,6) + SS SUMMERSLAM (10,4) + L I V E ! (3,2,7,1,0)
        top_plate = process_w13_bar(s10[6], accent, darken=0.92, width=W, height=112)
        canvas.alpha_composite(top_plate, (0, 0))
        _paste_fit(canvas, s10[4], (24, 4, 370, 108), pad=2, align_x="left")
        live_im = _assemble_letters(s10, (3, 2, 7, 1, 0))
        if live_im:
            _paste_fit(canvas, live_im, (475, 28, 725, 84), pad=4, align_x="right")
        canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage == "0040" and 0 in s10 and 1 in s10 and 2 in s10:
        # Judgment Day '98: chrome gothic bar (10,2) + logo (10,1) + Live! (10,0)
        top_plate = process_w13_bar(s10[2], accent, darken=1.0, width=W, height=112)
        canvas.alpha_composite(top_plate, (0, 0))
        _paste_fit(canvas, s10[1], (24, 6, 360, 106), pad=4, align_x="left")
        _paste_fit(canvas, s10[0], (490, 20, 730, 92), pad=4, align_x="right")
        canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage == "0041" and 4 in s10:
        # Survivor Series '98: dark steel bar + Deadly Game skull (10,6) + flaming SURVIVOR SERIES (10,4) + L I V E !
        canvas.alpha_composite(fallback_bar.resize((W, 112), Image.LANCZOS), (0, 0))
        if 6 in s10:
            _paste_fit(canvas, s10[6], (16, 4, 128, 108), pad=2, align_x="center")
        _paste_fit(canvas, s10[4], (130, 4, 420, 108), pad=4, align_x="left")
        live_im = _assemble_letters(s10, (3, 2, 7, 1, 0))
        if live_im:
            _paste_fit(canvas, live_im, (490, 26, 736, 86), pad=4, align_x="right")
        canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage == "0042" and 4 in s10 and 5 in s10:
        # Unforgiven '98: angled gold-edged bar (10,5) + UNFORGIVEN (10,4) + LIVE! + lower angled bar (10,6)
        top_plate = process_w13_bar(s10[5], accent, darken=1.0, width=W, height=112)
        canvas.alpha_composite(top_plate, (0, 0))
        _paste_fit(canvas, s10[4], (26, 12, 410, 100), pad=4, align_x="left")
        live_im = _assemble_letters(s10, (3, 2, 7, 1, 0))
        if live_im:
            _paste_fit(canvas, live_im, (490, 28, 720, 84), pad=4, align_x="right")
        if 6 in s10:
            bot_plate = process_w13_bar(s10[6], accent, darken=1.0, width=W, height=48)
            canvas.alpha_composite(bot_plate, (0, 112))
        else:
            canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage == "0043" and 1 in s10 and 2 in s10 and 3 in s10:
        # Breakdown '98: hazard stripes bar (10,3) + diamond BREAKDOWN (10,2) + diamond LIVE! (10,1)
        top_plate = process_w13_bar(s10[3], accent, darken=0.85, width=W, height=112)
        canvas.alpha_composite(top_plate, (0, 0))
        _paste_fit(canvas, s10[2], (34, 4, 240, 108), pad=2, align_x="center")
        _paste_fit(canvas, s10[1], (520, 4, 720, 108), pad=2, align_x="center")
        canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage in ("0048", "0049") and 0 in s10 and 1 in s10:
        # Sunday Night HeAT / Halftime Heat: use rotated fiery flame bar (10,2) instead of fallback_bar
        # (because fallback_bar can pick sub 20's copyright text!), then seat glowing HeAT (10,1) + LiVE! (10,0)!
        if 2 in s10:
            flame_h = trim_alpha(s10[2].convert("RGBA")).rotate(90, expand=True)
            top_plate = process_w13_bar(flame_h, (240, 120, 20), darken=0.62, width=W, height=112)
        else:
            top_plate = make_styled_bar((230, 105, 18), (255, 195, 55), width=W, height=112)
        canvas.alpha_composite(top_plate, (0, 0))
        _paste_fit(canvas, s10[1], (20, 2, 360, 110), pad=2, align_x="left")
        _paste_fit(canvas, s10[0], (470, 18, 738, 94), pad=4, align_x="right")
        canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage == "0029" and 0 in s10 and 1 in s10 and 3 in s10:
        # SmackDown! '99: blue grid bar (10,2) + SMACK (10,3) + DOWN (10,1) + ! (10,0) + LIVE!
        top_plate = process_w13_bar(s10[2], accent, darken=0.85, width=W, height=112) if 2 in s10 else fallback_bar.resize((W, 112), Image.LANCZOS)
        canvas.alpha_composite(top_plate, (0, 0))
        _paste_fit(canvas, s10[3], (26, 8, 290, 74), pad=2, align_x="left")
        _paste_fit(canvas, s10[1], (26, 72, 290, 104), pad=2, align_x="left")
        _paste_fit(canvas, s10[0], (294, 8, 344, 104), pad=2, align_x="left")
        _draw_live_badge(canvas, (510, 20, 738, 94), accent, "LIVE!")
        canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage in ("0044", "0045", "0046", "0033", "0034") and 0 in s10 and 1 in s10:
        # Rock Bottom '98, Royal Rumble '99, St. Valentine's Massacre '99, One Night Only '97, SummerSlam '97:
        # sub (10,1) is logo, sub (10,0) is authentic LIVE! graphic!
        canvas.alpha_composite(fallback_bar.resize((W, 112), Image.LANCZOS), (0, 0))
        _paste_fit(canvas, s10[1], (24, 4, 370, 108), pad=4, align_x="left")
        _paste_fit(canvas, s10[0], (470, 16, 738, 96), pad=4, align_x="right")
        canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage == "0032" and 1 in s10 and 2 in s10:
        # Survivor Series '97: logo (10,2) + red LIVE! (10,1)
        canvas.alpha_composite(fallback_bar.resize((W, 112), Image.LANCZOS), (0, 0))
        _paste_fit(canvas, s10[2], (24, 4, 360, 108), pad=4, align_x="left")
        _paste_fit(canvas, s10[1], (470, 16, 738, 96), pad=4, align_x="right")
        canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage == "0031" and 3 in s10 and 4 in s10:
        # Badd Blood '97: logo (10,4) + LIVE! (10,3)
        canvas.alpha_composite(fallback_bar.resize((W, 112), Image.LANCZOS), (0, 0))
        _paste_fit(canvas, s10[4], (24, 4, 340, 108), pad=4, align_x="left")
        _paste_fit(canvas, s10[3], (470, 22, 736, 90), pad=4, align_x="right")
        canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage == "0047" and 0 in s10:
        # WrestleMania XV: UNIL/fallback WM XV logo + LIVE! (10,0)
        canvas.alpha_composite(fallback_bar.resize((W, 112), Image.LANCZOS), (0, 0))
        _paste_fit(canvas, fallback_logo or s10.get(1), (24, 4, 380, 108), pad=4, align_x="left")
        _paste_fit(canvas, s10[0], (490, 24, 734, 88), pad=4, align_x="right")
        canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    if stage == "0028" and 3 in s10:
        # RAW IS WAR '97: RAW logo (10,3) + steel bar + LIVE!
        canvas.alpha_composite(fallback_bar.resize((W, 112), Image.LANCZOS), (0, 0))
        _paste_fit(canvas, s10[3], (28, 6, 360, 106), pad=4, align_x="left")
        _draw_live_badge(canvas, (510, 20, 738, 94), accent, "LIVE!")
        canvas.alpha_composite(sub_strip, (6, 114))
        return canvas

    # Generic modern WWE '13 stage fallback: authentic ETEX bar + logo + LIVE!
    return build_rom_show_open_banner(fallback_bar, fallback_logo, accent)


def build_w13_show_open_bug(bug_im, fallback_logo, accent):
    """Fit WWE '13's authentic ETEX sub 20/0 TV broadcast copyright bug into a crisp 320x80 RGBA8."""
    W, H = 320, 80
    out = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    if bug_im is not None:
        tr = trim_alpha(bug_im.convert("RGBA"))
        if tr.width >= 32 and tr.height >= 12:
            _paste_fit(out, tr, (0, 0, W, H), pad=2, align_x="right")
            return out
    return build_rom_show_open_bug(fallback_logo, None, "1999", accent)


def build_rom_show_open_banner(bar_im, logo_im, accent, live_text="LIVE!"):
    """Build a crisp 768x160 RGBA8 authentic broadcast show-opening lower-third from N64 ROM graphics
    (WM2000, No Mercy, Revenge, World Tour, VPW64, VPW2) — zero WWE '13 dependency."""
    W, H = 768, 160
    canvas = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    top_bar = bar_im.convert("RGBA").resize((W, 112), Image.LANCZOS) if bar_im else make_styled_bar(accent, width=W, height=112)
    canvas.alpha_composite(top_bar, (0, 0))
    if logo_im is not None:
        _paste_fit(canvas, logo_im, (24, 4, 410, 108), pad=4, align_x="left")
    _draw_live_badge(canvas, (516, 20, 740, 94), accent, live_text)
    canvas.alpha_composite(_make_subtitle_strip(W - 12, 44, accent), (6, 114))
    return canvas


def build_rom_show_open_bug(logo_im, fed_logo_im, year_text, accent):
    """Build an authentic 320x80 RGBA8 Attitude Era TV broadcast corner bug from N64 ROM logos
    (WM2000 / No Mercy / Revenge / AKI) for players without WWE '13."""
    W, H = 320, 80
    out = _make_subtitle_strip(W, H, accent)
    # Show logo on left
    if logo_im is not None:
        _paste_fit(out, logo_im, (8, 6, 146, H - 6), pad=2, align_x="center")
    # Center authentic broadcast copyright text
    d = ImageDraw.Draw(out)
    f_top = _load_broadcast_font(15, bold=True)
    f_bot = _load_broadcast_font(17, bold=True)
    cx = 152 if logo_im is not None else 18
    d.text((cx + 1, 20), "COPYRIGHT", font=f_top, fill=(0, 0, 0, 220))
    d.text((cx, 19), "COPYRIGHT", font=f_top, fill=(225, 232, 244, 245))
    d.text((cx + 1, 41), str(year_text), font=f_bot, fill=(0, 0, 0, 220))
    d.text((cx, 40), str(year_text), font=f_bot, fill=(246, 210, 92, 255))
    # Authentic ROM federation emblem on right (e.g. No Mercy WWF Scratch Logo 0x4685 or Revenge WCW 0x0118)
    if fed_logo_im is not None:
        _paste_fit(out, fed_logo_im, (254, 8, W - 8, H - 8), pad=2, align_x="center")
    return out


def process_w13_bar(bar_im, accent_rgb, darken=1.0, width=768, height=128):
    """Fit a real WWE '13 / WM2000 nameplate bar cleanly at native HD RGBA8 with readable dark center."""
    b = trim_alpha(bar_im).convert("RGBA").resize((width, height), Image.LANCZOS)
    if darken < 0.99:
        rgb_d = ImageEnhance.Brightness(b.convert("RGB")).enhance(darken)
        b = Image.merge("RGBA", (*rgb_d.split(), b.split()[3]))
    arr = np.asarray(b)
    alpha = arr[:, :, 3]
    backing = np.zeros_like(arr)
    r, g, bl = accent_rgb
    fill_col = np.array([int(r * 0.08), int(g * 0.08), int(bl * 0.10), 215], dtype=np.uint8)
    for y in range(height):
        xs = np.where(alpha[y] >= 64)[0]
        if xs.size >= 2:
            backing[y, xs[0] : xs[-1] + 1] = fill_col
    out = Image.fromarray(backing, mode="RGBA")
    out.alpha_composite(b)
    return out


def render_w13a_3d(renderer_exe, w13_path, w, h, eye, at, rope_rgb, ss=2):
    with tempfile.NamedTemporaryFile(suffix=".png", delete=False) as tf:
        tmp = tf.name
    try:
        cmd = [
            renderer_exe, "--render-w13a", w13_path, tmp, str(w), str(h),
            str(eye[0]), str(eye[1]), str(eye[2]),
            str(at[0]), str(at[1]), str(at[2]),
            str(rope_rgb[0]), str(rope_rgb[1]), str(rope_rgb[2]),
            str(ss), "1",
        ]
        res = subprocess.run(cmd, capture_output=True)
        if res.returncode != 0 or not os.path.isfile(tmp):
            return None
        return Image.open(tmp).convert("RGB").copy()
    finally:
        if os.path.exists(tmp):
            os.remove(tmp)


def extract_aki97_mat_logo(rom, tbl_off, data_off, ov1_rom, ov1_vram, ring_pals_ptrs_vram, v, bw=False):
    """Extract clean native 64x64 ring mat logo directly from World Tour / VPW64 ROM (ring_p[3] + ring_p[4])."""
    def ov1(vram):
        return ov1_rom + (vram - ov1_vram)
    rp_vram = struct.unpack_from(">I", rom, ov1(ring_pals_ptrs_vram) + 4 * v)[0]
    if not rp_vram:
        return None
    p3, p4 = struct.unpack_from(">HH", rom, ov1(rp_vram) + 6)
    l_im = decode_aki_raw_pic(read_aki_file(rom, tbl_off, data_off, p3), read_aki_file(rom, tbl_off, data_off, p3 + 1))
    r_im = decode_aki_raw_pic(read_aki_file(rom, tbl_off, data_off, p4), read_aki_file(rom, tbl_off, data_off, p4 + 1))
    comb = Image.new("RGBA", (l_im.size[0] + r_im.size[0], max(l_im.size[1], r_im.size[1])), (0, 0, 0, 0))
    comb.paste(l_im, (0, 0))
    comb.paste(r_im, (l_im.size[0], 0))
    if bw:
        la = comb.split()[3]
        comb = comb.convert("L").convert("RGBA")
        comb.putalpha(la)
    return strip_border_bg(comb)


def main():
    show_open_only = ("--show-open-only" in sys.argv)
    wwe12_only = ("--wwe12-only" in sys.argv)
    stock_stages_dir = None
    root = os.environ.get("UNM_GAME_ROOT", os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))
    scratch = os.environ.get("UNM_GFX_SCRATCH", os.path.join(root, "scratch"))
    for arg in sys.argv[1:]:
        if arg.startswith("--stock-stages="):
            stock_stages_dir = arg.split("=", 1)[1]
        elif arg.startswith("--root="):
            root = arg.split("=", 1)[1]
        elif arg.startswith("--scratch="):
            scratch = arg.split("=", 1)[1]
    w13_gfx_dir = os.path.join(scratch, "w13_gfx")
    w12_gfx_dir = os.path.join(scratch, "w12_gfx")
    renderer_exe = os.path.join(root, "Ultimate No Mercy.exe")
    evt_pac = os.path.join(w13_gfx_dir, "evtgdhd.pac")
    menu_pac = os.path.join(w13_gfx_dir, "menuHD.pac")
    match_pac = os.path.join(w13_gfx_dir, "MatchHD.pac")
    roms = os.path.join(root, "roms")

    preview_cards = []
    preview_nameplates = []
    preview_backdrops = []
    preview_show_open = []

    if wwe12_only:
        print("Building WWE '12 (21 arenas) HD previews, VS backdrops, nameplates & show-open overlays...")
        w12_match = os.path.join(w12_gfx_dir, "MatchHD.pac")
        w12_evt = os.path.join(w12_gfx_dir, "evtgdhd.pac")
        w12_menu = os.path.join(w12_gfx_dir, "menuHD.pac")
        mlye_bgs = extract_match_hd(w12_match)
        etex_bars, etex_logos, unil_logos = extract_etex_and_unil(w12_evt, w12_menu)
        w12_s10, w12_s20 = extract_w13_show_open(w12_evt)
        rev_rom = read_rom_bytes(os.path.join(roms, "WCW-nWo Revenge (USA).z64"))
        wcw_fed_logo = decode_tex0(read_aki_file(rev_rom, 0xCE2752, 0xDAC50, 0x0118))

        w12_meta = json.load(open(os.path.join(root, "assets", "wwe12", "arenas.json")))["arenas"]
        w12_ok = 0
        for item in w12_meta:
            folder = item["folder"]
            stage = item["stage"]
            era = item.get("era", "modern")
            adir = os.path.join(root, "content", "wwe12_arenas", folder)
            if not os.path.isdir(adir):
                continue
            logo = unil_logos.get(stage) or etex_logos.get(stage)
            accent = dominant_accent(logo) if logo else (180, 40, 40)

            if stage in etex_bars:
                bar = process_w13_bar(etex_bars[stage], accent, width=768, height=128)
            else:
                bar = make_styled_bar(accent, width=768, height=128)
            badge_hd = fit_logo_badge(logo, 256, 12) if logo else Image.new("RGBA", (256, 256), (0, 0, 0, 0))

            bar.save(os.path.join(adir, "nameplate_bar.png"))
            badge_hd.save(os.path.join(adir, "nameplate_logo.png"))
            open(os.path.join(adir, "nameplate.bin"), "wb").write(encode_nameplate_bin(bar, badge_hd))

            so_banner = build_rom_show_open_banner(bar, logo, accent, "LIVE!")
            if stage in w12_s20:
                so_bug = build_w13_show_open_bug(w12_s20[stage], logo, accent)
            elif era == "wcw":
                so_bug = build_rom_show_open_bug(logo, wcw_fed_logo, "1998", accent)
            else:
                so_bug = build_rom_show_open_bug(logo, None, "2011", accent)
            so_banner.save(os.path.join(adir, "show_open_banner.png"))
            so_bug.save(os.path.join(adir, "show_open_bug.png"))

            # Render crisp 512x384 & 640x360 2x-SSAA 3D arena shots directly from arena.w13
            w13_p = os.path.join(adir, "arena.w13")
            aj = json.load(open(os.path.join(adir, "arena.json")))
            ring_info = aj.get("ring", {})
            ropes_arr = ring_info.get("ropes") if isinstance(ring_info, dict) else aj.get("ropes")
            rope_rgb = ropes_arr[0] if isinstance(ropes_arr, list) and ropes_arr else [180, 32, 36]
            shot3d = render_w13a_3d(renderer_exe, w13_p, 512, 384, (-660, 430, -940), (40, 220, 850), rope_rgb, ss=2)
            shot3d_wide = render_w13a_3d(renderer_exe, w13_p, 640, 360, (-660, 430, -940), (40, 220, 850), rope_rgb, ss=2)
            if shot3d is None:
                shot3d = decode_preview_bin(os.path.join(adir, "preview.bin"))
            prev_hd = make_hd_preview(shot3d, logo, accent, bw=False, out_size=(512, 384))
            prev_hd.save(os.path.join(adir, "preview_hd.png"))

            mlye_bg = mlye_bgs.get(stage)
            vs_src = mlye_bg if mlye_bg is not None else (shot3d_wide if shot3d_wide is not None else shot3d)
            vs_bg_hd = make_hd_vs_backdrop(vs_src, logo, accent, bw=False, out_size=(1280, 720), is_matchhd=(mlye_bg is not None))
            vs_bg_hd.save(os.path.join(adir, "backdrop_hd.png"))
            open(os.path.join(adir, "backdrop.bin"), "wb").write(encode_backdrop_bin(vs_bg_hd.resize((320, 240), Image.LANCZOS)))

            preview_cards.append((f"W12:{folder[:18]}", prev_hd))
            preview_backdrops.append((f"W12:{folder[:18]}", vs_bg_hd))
            preview_nameplates.append((f"W12:{folder[:18]}", bar, badge_hd))
            preview_show_open.append((f"W12:{folder[:18]}", so_banner, so_bug))
            w12_ok += 1

        print(f"Built WWE '12 HD broadcast graphics for {w12_ok} arenas!")
        outd = os.path.join(scratch, "qa_w12_gfx_sheets")
        os.makedirs(outd, exist_ok=True)
        cols, cw, ch = 4, 320, 240
        rows = (len(preview_cards) + cols - 1) // cols
        psheet = Image.new("RGB", (cols * cw, rows * ch), (14, 16, 22))
        pd = ImageDraw.Draw(psheet)
        for i, (tag, im) in enumerate(preview_cards):
            x0, y0 = (i % cols) * cw, (i // cols) * ch
            psheet.paste(im.resize((cw, ch), Image.LANCZOS).convert("RGB"), (x0, y0))
            pd.rectangle((x0, y0, x0 + 210, y0 + 18), fill=(0, 0, 0))
            pd.text((x0 + 5, y0 + 3), tag, fill=(140, 235, 255))
        psheet.save(os.path.join(outd, "qa_w12_previews.png"))

        cw2, ch2 = 320, 180
        rows2 = (len(preview_backdrops) + cols - 1) // cols
        vsheet = Image.new("RGB", (cols * cw2, rows2 * ch2), (14, 16, 22))
        vd = ImageDraw.Draw(vsheet)
        for i, (tag, im) in enumerate(preview_backdrops):
            x0, y0 = (i % cols) * cw2, (i // cols) * ch2
            vsheet.paste(im.resize((cw2, ch2), Image.LANCZOS).convert("RGB"), (x0, y0))
            vd.rectangle((x0, y0, x0 + 210, y0 + 18), fill=(0, 0, 0))
            vd.text((x0 + 5, y0 + 3), tag, fill=(255, 230, 120))
        vsheet.save(os.path.join(outd, "qa_w12_backdrops.png"))

        cols_s, cw_s, ch_s = 2, 660, 128
        rows_s = (len(preview_show_open) + cols_s - 1) // cols_s
        sosheet = Image.new("RGBA", (cols_s * cw_s, rows_s * ch_s), (16, 18, 26, 255))
        sd = ImageDraw.Draw(sosheet)
        for i, (tag, ban, bug) in enumerate(preview_show_open):
            x0, y0 = (i % cols_s) * cw_s + 8, (i // cols_s) * ch_s + 20
            sosheet.alpha_composite(ban.resize((440, 92), Image.LANCZOS), (x0, y0))
            sosheet.alpha_composite(bug.resize((184, 46), Image.LANCZOS), (x0 + 452, y0 + 24))
            sd.text((x0, y0 - 15), tag, fill=(245, 220, 120, 255))
        sosheet.convert("RGB").save(os.path.join(outd, "qa_w12_show_open.png"))
        print("Saved WWE '12 QA sheets to", outd)
        return

    # Pre-load No Mercy ROM (for authentic WWF Scratch Logo 0x4685 & stock_0..9 native bars/logos)
    nm_rom = read_rom_bytes(os.path.join(roms, "WWF No Mercy (USA) (Rev 1).z64"))
    NM_TBL, NM_DATA = 0x16C31D8, 0x1BD150
    wwf_scratch_logo = decode_tex0(read_aki_file(nm_rom, NM_TBL, NM_DATA, 0x4685))

    # =========================================================================
    # 1. WWE '13 (39 arenas)
    # =========================================================================
    print("Extracting WWE '13 MatchHD.pac VS backdrops + ETEX bars/LIVE!/copyright + UNIL show logos...")
    mlye_bgs = {} if show_open_only else extract_match_hd(match_pac)
    etex_bars, etex_logos, unil_logos = extract_etex_and_unil(evt_pac, menu_pac)
    w13_s10, w13_s20 = extract_w13_show_open(evt_pac)
    print(f"  ETEX: {len(etex_bars)} bars, {len(w13_s10)} sub10 LIVE! sets, {len(w13_s20)} sub20 copyright bugs | UNIL: {len(unil_logos)} logos")

    w13_meta = json.load(open(os.path.join(root, "assets", "wwe13", "arenas.json")))["arenas"]
    w13_ok = 0
    for item in w13_meta:
        folder = item["folder"]
        stage = item["stage"]
        adir = os.path.join(root, "content", "wwe13_arenas", folder)
        if not os.path.isdir(adir):
            continue
        logo = unil_logos.get(stage) or etex_logos.get(stage)
        accent = dominant_accent(logo) if logo else (180, 40, 40)

        if stage in etex_bars:
            bar = process_w13_bar(etex_bars[stage], accent, width=768, height=128)
        else:
            bar = make_styled_bar(accent, width=768, height=128)
        badge_hd = fit_logo_badge(logo, 256, 12) if logo else Image.new("RGBA", (256, 256), (0, 0, 0, 0))

        # Authentic WWE '13 TV Show-Opening LIVE! lower-third (ETEX sub 10) + TV copyright bug (ETEX sub 20)
        so_banner = build_w13_show_open_banner(stage, w13_s10.get(stage, {}), bar, logo, accent)
        so_bug = build_w13_show_open_bug(w13_s20.get(stage), logo, accent)
        so_banner.save(os.path.join(adir, "show_open_banner.png"))
        so_bug.save(os.path.join(adir, "show_open_bug.png"))

        if int(stage) in (28, 29, 30, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47, 49):
            preview_show_open.append((f"W13:{folder[:18]}", so_banner, so_bug))

        if not show_open_only:
            bar.save(os.path.join(adir, "nameplate_bar.png"))
            badge_hd.save(os.path.join(adir, "nameplate_logo.png"))
            open(os.path.join(adir, "nameplate.bin"), "wb").write(encode_nameplate_bin(bar, badge_hd))

            # Render crisp 512x384 2x-SSAA 3D arena preview directly from arena.w13 (with crowd + screens!)
            w13_p = os.path.join(adir, "arena.w13")
            aj = json.load(open(os.path.join(adir, "arena.json")))
            rope_rgb = aj.get("ropes", [[180, 32, 36]])[0] if isinstance(aj.get("ropes"), list) and aj["ropes"] else [180, 32, 36]
            shot3d = render_w13a_3d(renderer_exe, w13_p, 512, 384, (-660, 430, -940), (40, 220, 850), rope_rgb, ss=2)
            if shot3d is None:
                shot3d = decode_preview_bin(os.path.join(adir, "preview.bin"))
            prev_hd = make_hd_preview(shot3d, logo, accent, bw=False, out_size=(512, 384))
            prev_hd.save(os.path.join(adir, "preview_hd.png"))

            # VS backdrop: REAL MatchHD.pac MLYE background when available, else crisp 3D render -> native 1280x720!
            mlye_bg = mlye_bgs.get(stage)
            vs_src = mlye_bg if mlye_bg is not None else shot3d
            vs_bg_hd = make_hd_vs_backdrop(vs_src, logo, accent, bw=False, out_size=(1280, 720), is_matchhd=(mlye_bg is not None))
            vs_bg_hd.save(os.path.join(adir, "backdrop_hd.png"))
            vs_bg_sd = vs_bg_hd.resize((320, 240), Image.LANCZOS)
            open(os.path.join(adir, "backdrop.bin"), "wb").write(encode_backdrop_bin(vs_bg_sd))

            if stage in ("0000", "0001", "0005", "0012", "0030", "0035", "0042", "0044"):
                preview_cards.append((f"W13:{folder[:16]}", prev_hd))
                preview_backdrops.append((f"W13:{folder[:16]}", vs_bg_hd))
                preview_nameplates.append((f"W13:{folder[:16]}", bar, badge_hd))
        w13_ok += 1
    print(f"Built WWE '13 HD broadcast graphics for {w13_ok} arenas!")

    # =========================================================================
    # 2. Built-in Added Arenas 10..22 (6 WCW/nWo Revenge + 7 WM2000)
    # =========================================================================
    rev_rom = read_rom_bytes(os.path.join(roms, "WCW-nWo Revenge (USA).z64"))
    wm_rom = read_rom_bytes(os.path.join(roms, "WWF_WrestleMania_2000.zip"))
    REV_TBL, REV_DATA = 0xCE2752, 0xDAC50
    WM_TBL, WM_DATA = 0x11778BE, 0x144AA0
    wcw_fed_logo = decode_tex0(read_aki_file(rev_rom, REV_TBL, REV_DATA, 0x0118))

    # WM2000's 7 authentic 128x64 transparent UI show logos (0x0085..0x0092, two 64x64 halves each):
    # vid: 0=RAW, 1=HEAT, 2=RUMBLE, 3=KOTR, 4=SURVIVOR, 5=WM, 6=SUMMERSLAM
    wm_ui_logo_pair = {0: 0x0085, 1: 0x0091, 2: 0x0087, 3: 0x0089, 4: 0x008B, 5: 0x008D, 6: 0x008F}

    wmport = None
    wmport_prev_offs = []
    if not show_open_only:
        wmport = open(os.path.join(root, "content", "wmport.bin"), "rb").read()
        sig = b"TEX\x00\x00\x40\x00\x20\x08\x02\x01\x00"
        pidx = 0
        while True:
            hit = wmport.find(sig, pidx)
            if hit < 0:
                break
            wmport_prev_offs.append(hit)
            pidx = hit + 2576
        assert len(wmport_prev_offs) == 78, f"Expected 78 preview tiles in wmport.bin, got {len(wmport_prev_offs)}"

    added_defs = [
        (0, "rev", 0, "MONDAY NITRO",     0x36B, (210, 165, 40)),
        (1, "rev", 4, "HALLOWEEN HAVOC",  0x3AA, (220, 105, 25)),
        (2, "rev", 3, "BASH AT THE BEACH",0x3C4, (35, 175, 195)),
        (3, "wm",  0, "RAW WM2000",       (0x0151, 0x0152), (200, 30, 30)),
        (4, "rev", 1, "SOULED OUT",       0x35A, (190, 190, 200)),
        (5, "rev", 2, "SUPERBRAWL",       0x38B, (45, 110, 220)),
        (6, "rev", 5, "STARRCADE",        0x3D8, (195, 45, 50)),
        (7, "wm",  1, "HEAT WM2000",      (0x0153, None),   (230, 110, 20)),
        (8, "wm",  2, "RUMBLE WM2000",    (0x0155, 0x0154), (45, 100, 215)),
        (9, "wm",  3, "KOTR WM2000",      (0x0157, 0x0156), (175, 145, 40)),
        (10,"wm",  4, "SURVIVOR WM2000",  (0x0159, 0x0158), (190, 45, 45)),
        (11,"wm",  5, "WM XV WM2000",     (0x015B, 0x015C), (55, 145, 220)),
        (12,"wm",  6, "SUMMERSLAM WM2000",(None,   0x015D), (215, 155, 35)),
    ]
    wm_stage_logos = {0: 0x65F, 1: 0x669, 2: 0x67F, 3: 0x673, 4: 0x6AD, 5: 0x6C1, 6: 0x68B}

    for idx, kind, vid, label, fspec, accent in added_defs:
        odir = os.path.join(root, "content", "arena_gfx", f"added_{idx}")
        os.makedirs(odir, exist_ok=True)

        if kind == "rev":
            pal_b = read_aki_file(rev_rom, REV_TBL, REV_DATA, fspec)
            tex_b = read_aki_file(rev_rom, REV_TBL, REV_DATA, fspec + 1)
            logo = strip_border_bg(decode_aki_raw_pic(pal_b, tex_b))
            bar = make_styled_bar(accent, width=768, height=128)
            badge_hd = fit_logo_badge(logo, 256, 12)
            so_banner = build_rom_show_open_banner(bar, logo, accent, "LIVE!")
            so_bug = build_rom_show_open_bug(logo, wcw_fed_logo, "1998", accent)
        else:
            bar_fid, logo_fid = fspec
            if bar_fid == 0x015B and logo_fid == 0x015C:
                left_im = decode_tex0(read_aki_file(wm_rom, WM_TBL, WM_DATA, 0x015B))
                right_im = decode_tex0(read_aki_file(wm_rom, WM_TBL, WM_DATA, 0x015C))
                comb = Image.new("RGBA", (128, 64), (0, 0, 0, 0))
                comb.alpha_composite(left_im, (0, 0))
                comb.alpha_composite(right_im, (64, 0))
                bar = process_w13_bar(comb, accent, darken=0.65, width=768, height=128)
                lpal = read_aki_file(wm_rom, WM_TBL, WM_DATA, wm_stage_logos[vid])
                ltex = read_aki_file(wm_rom, WM_TBL, WM_DATA, wm_stage_logos[vid] + 1)
                logo = strip_border_bg(decode_aki_raw_pic(lpal, ltex))
                badge_hd = fit_logo_badge(logo, 256, 14)
            elif bar_fid == 0x0153:
                bar = make_styled_bar(accent, (255, 190, 50), width=768, height=128)
                lpal = read_aki_file(wm_rom, WM_TBL, WM_DATA, wm_stage_logos[vid])
                ltex = read_aki_file(wm_rom, WM_TBL, WM_DATA, wm_stage_logos[vid] + 1)
                logo = strip_border_bg(decode_aki_raw_pic(lpal, ltex))
                badge_hd = fit_logo_badge(logo, 256, 14)
            else:
                bar_im = decode_tex0(read_aki_file(wm_rom, WM_TBL, WM_DATA, bar_fid)) if bar_fid else None
                logo = decode_tex0(read_aki_file(wm_rom, WM_TBL, WM_DATA, logo_fid)) if logo_fid else None
                dk = 0.55 if bar_fid in (0x0155, 0x0157) else (0.72 if bar_fid == 0x0151 else 0.85)
                bar = process_w13_bar(bar_im, accent, darken=dk, width=768, height=128) if bar_im else make_styled_bar(accent, width=768, height=128)
                badge_hd = fit_logo_badge(logo, 256, 12) if logo else Image.new("RGBA", (256, 256), (0, 0, 0, 0))

            # Authentic WM2000 128x64 transparent ROM show logo (0x0085..0x0092) for players without WWE '13!
            f0 = wm_ui_logo_pair[vid]
            wl = decode_tex0(read_aki_file(wm_rom, WM_TBL, WM_DATA, f0))
            wr = decode_tex0(read_aki_file(wm_rom, WM_TBL, WM_DATA, f0 + 1))
            wm_show_logo = Image.new("RGBA", (wl.width + wr.width, max(wl.height, wr.height)), (0, 0, 0, 0))
            wm_show_logo.alpha_composite(wl, (0, 0))
            wm_show_logo.alpha_composite(wr, (wl.width, 0))
            so_bar = bar
            if vid == 5:  # WM XV bar contains faint text — darken cleanly so logo + LIVE! pop
                so_bar = Image.merge("RGBA", (*ImageEnhance.Brightness(bar.convert("RGB")).enhance(0.45).split(), bar.split()[3]))
            so_banner = build_rom_show_open_banner(so_bar, wm_show_logo, accent, "LIVE!")
            so_bug = build_rom_show_open_bug(wm_show_logo, wwf_scratch_logo, "1999", accent)

        so_banner.save(os.path.join(odir, "show_open_banner.png"))
        so_bug.save(os.path.join(odir, "show_open_bug.png"))
        if kind == "wm" or idx in (0, 1, 6):
            preview_show_open.append((f"{kind.upper()}:{label[:16]}", so_banner, so_bug))

        if not show_open_only:
            raw6 = b"".join(wmport[wmport_prev_offs[idx * 6 + k] : wmport_prev_offs[idx * 6 + k] + 2576] for k in range(6))
            orig_prev = decode_preview_tiles_bytes(raw6)
            bar.save(os.path.join(odir, "nameplate_bar.png"))
            badge_hd.save(os.path.join(odir, "nameplate_logo.png"))
            open(os.path.join(odir, "nameplate.bin"), "wb").write(encode_nameplate_bin(bar, badge_hd))

            vs_bg_hd = make_hd_vs_backdrop(orig_prev, logo, accent, bw=False, out_size=(1280, 720))
            vs_bg_hd.save(os.path.join(odir, "backdrop_hd.png"))
            clean_prev = orig_prev.convert("RGB").copy()
            cpx = clean_prev.load()
            for yy_p in range(41, 96):
                for xx_p in range(67, 128):
                    mx = max(0, min(66, 133 - xx_p))
                    r0, g0, b0 = cpx[mx, yy_p]
                    cpx[xx_p, yy_p] = (int(r0 * 0.68), int(g0 * 0.68), int(b0 * 0.68))
            prev_hd = make_hd_preview(clean_prev.crop((4, 4, 120, 88)), logo, accent, bw=False, out_size=(512, 384))
            prev_hd.save(os.path.join(odir, "preview_hd.png"))

            if idx in (0, 1, 3, 6, 11, 12):
                preview_cards.append((f"{kind.upper()}:{label[:14]}", prev_hd))
                preview_backdrops.append((f"{kind.upper()}:{label[:14]}", vs_bg_hd))
                preview_nameplates.append((f"{kind.upper()}:{label[:14]}", bar, badge_hd))
    print("Built Revenge (6) + WM2000 (7) authentic ROM broadcast show-opening graphics!")

    # =========================================================================
    # 3. Stock WWF No Mercy Arenas (10: stock_0..9)
    #    Exact venue order (matches kBuiltinNames[0..9] & 0x80125530 table):
    #      0=RAW, 1=NO MERCY, 2=SMACKDOWN, 3=KOTR, 4=SUMMERSLAM,
    #      5=SURVIVOR, 6=ROYAL RUMBLE, 7=WM2000, 8=BACKLASH, 9=ARMAGEDDON
    # =========================================================================
    game_preview0 = [0x4641, 0x4665, 0x463B, 0x466B, 0x4635, 0x464D, 0x4659, 0x4647, 0x4653, 0x465F]
    stock_stage_keys = ["RAW", "NO_MERCY", "SMACKDOWN", "KOTR", "SUMMERSLAM", "SURVIVOR", "RUMBLE", "WM2000", "BACKLASH", "ARMAGEDDON"]
    wwf_scratch_hd = decode_wwf_scratch_hd(nm_rom, NM_TBL, NM_DATA)
    match_hd_logos = extract_match_hd_logos(match_pac)
    # Exact No Mercy ROM nameplate (logo_fid, bar_fid, name, accent) for venue 0..9:
    stock_nm_specs = [
        (0x4673, 0x4674, "RAW IS WAR",     (205, 35, 35)),
        (0x4678, 0x4679, "NO MERCY",       (140, 130, 125)),
        (0x467A, 0x467B, "SMACKDOWN!",     (40, 115, 220)),
        (0x467D, 0x467C, "KOTR",           (185, 150, 45)),
        (0x467E, 0x467F, "SUMMERSLAM",     (215, 155, 35)),
        (0x4680, 0x4681, "SURVIVOR",       (195, 45, 45)),
        (0x4682, 0x4683, "ROYAL RUMBLE",   (185, 38, 52)),
        (0x4685, 0x4684, "WRESTLEMANIA",   (185, 195, 210)),
        (0x4688, 0x4689, "BACKLASH",       (40, 175, 225)),
        (0x468B, 0x468C, "ARMAGEDDON",     (205, 42, 32)),
    ]
    for v, (logo_fid, bar_fid, sname, accent) in enumerate(stock_nm_specs):
        odir = os.path.join(root, "content", "arena_gfx", f"stock_{v}")
        os.makedirs(odir, exist_ok=True)
        nm_logo = decode_tex0(read_aki_file(nm_rom, NM_TBL, NM_DATA, logo_fid))
        nm_bar_raw = decode_tex0(read_aki_file(nm_rom, NM_TBL, NM_DATA, bar_fid))
        if bar_fid == 0x4674:
            # RAW's 64x64 truss makes crisp end-caps flanking a dark Attitude steel horizontal frame!
            tr = trim_alpha(nm_bar_raw).convert("RGBA")
            nm_bar = make_styled_bar(accent, (185, 192, 205), width=768, height=128)
            cap = tr.resize((92, 124), Image.LANCZOS)
            nm_bar.alpha_composite(cap, (2, 2))
            nm_bar.alpha_composite(cap.transpose(Image.FLIP_LEFT_RIGHT), (768 - 94, 2))
        else:
            dk = 0.50 if bar_fid == 0x467F else (0.78 if bar_fid in (0x4683, 0x4681) else 0.92)
            nm_bar = process_w13_bar(nm_bar_raw, accent, darken=dk, width=768, height=128)

        nm_badge = fit_logo_badge(nm_logo, 256, 12)
        nm_bar.save(os.path.join(odir, "nameplate_bar.png"))
        nm_badge.save(os.path.join(odir, "nameplate_logo.png"))

        so_banner = build_rom_show_open_banner(nm_bar, nm_logo, accent, "LIVE!")
        if bar_fid == 0x4674:
            # Shift RAW logo & LIVE! cleanly inside the steel truss end-caps!
            so_banner = Image.new("RGBA", (768, 160), (0, 0, 0, 0))
            so_banner.alpha_composite(nm_bar.resize((768, 112), Image.LANCZOS), (0, 0))
            _paste_fit(so_banner, nm_logo, (104, 8, 360, 104), pad=4, align_x="left")
            _draw_live_badge(so_banner, (470, 20, 668, 94), accent, "LIVE!")
            so_banner.alpha_composite(_make_subtitle_strip(756, 44, accent), (6, 114))
        so_bug = build_rom_show_open_bug(nm_logo, wwf_scratch_logo, "2000", accent)
        so_banner.save(os.path.join(odir, "show_open_banner.png"))
        so_bug.save(os.path.join(odir, "show_open_bug.png"))
        preview_show_open.append((f"NM:{sname[:16]}", so_banner, so_bug))

        if not show_open_only:
            bd_sd = decode_rom_backdrop(nm_rom, NM_TBL, NM_DATA, 0x468D + 40 * v)
            bd_hd = make_hd_vs_backdrop(bd_sd, None, accent, bw=False, out_size=(1280, 720), is_matchhd=True)
            bd_hd.save(os.path.join(odir, "backdrop_hd.png"))
            stage_shot = None
            if stock_stages_dir:
                cand = os.path.join(stock_stages_dir, f"stock_{v}_{stock_stage_keys[v]}.png")
                if os.path.isfile(cand):
                    stage_shot = Image.open(cand).convert("RGB")
            if stage_shot is not None:
                pr_hd = build_stock_nm_preview_hd(v, stage_shot, nm_rom, NM_TBL, NM_DATA, wwf_scratch_hd, match_hd_logos, unil_logos)
            else:
                raw6 = b"".join(read_aki_file(nm_rom, NM_TBL, NM_DATA, game_preview0[v] + k) for k in range(6))
                pr_sd = decode_preview_tiles_bytes(raw6)
                pr_hd = make_hd_preview(pr_sd, None, accent, bw=False, out_size=(512, 384))
            pr_hd.save(os.path.join(odir, "preview_hd.png"))
            if v in (0, 1, 7):
                preview_cards.append((f"NM:{sname}", pr_hd))
                preview_backdrops.append((f"NM:{sname}", bd_hd))
    print("Built Stock WWF No Mercy (10) authentic ROM broadcast show-opening graphics + nameplates!")

    # =========================================================================
    # 4. Classic AKI Arenas (5 VPW 2 + 8 VPW 64 + 4 World Tour)
    # =========================================================================
    aki_root = os.path.join(root, "content", "aki_arenas")
    vpw2_rom = read_rom_bytes(os.path.join(roms, "Virtual Pro Wrestling 2 - Oudou Keishou (Japan).z64"))
    vpw64_rom = read_rom_bytes(os.path.join(roms, "Virtual Pro Wrestling 64 (Japan).z64"))
    wt_rom = read_rom_bytes(os.path.join(roms, "WCW vs. nWo - World Tour (USA).z64"))
    VPW2_TBL, VPW2_DATA = 0x1310F40, 0x152DF0
    budokan_flag = decode_aki_raw_pic(
        read_aki_file(vpw2_rom, VPW2_TBL, VPW2_DATA, 0x69B),
        read_aki_file(vpw2_rom, VPW2_TBL, VPW2_DATA, 0x69C),
    )

    # Exact v-index maps for native ROM mat logos & VPW2 3D venue detail emblems
    v64_v = {
        "vpw64_01_nsw": 0, "vpw64_02_ewf": 1, "vpw64_03_wou": 2, "vpw64_04_daw": 3,
        "vpw64_05_ilw": 4, "vpw64_06_wcw": 5, "vpw64_07_nwo": 6, "vpw64_08_shirokuro": 8,
    }
    wt_v = {"wt_01_wcw": 0, "wt_02_nwo": 1, "wt_03_doa": 2, "wt_04_iu": 3}
    vpw2_inset_cams = {
        "vpw2_02_tokyo_dome":      ((-320, 240, -520), (   0, 420,  600)),
        "vpw2_03_aki_hall":        ((-360, 240, -460), ( 180, 310,  420)),
        "vpw2_04_outdoor_stadium": ((-380, 220, -520), (-120, 520,  560)),
        "vpw2_05_dome_road":       ((-140, 260,  480), (   0, 210, 1680)),
    }
    aki_accents = {
        "vpw2_01_budokan":        (205, 45, 50),
        "vpw2_02_tokyo_dome":     (50, 125, 220),
        "vpw2_03_aki_hall":       (195, 145, 45),
        "vpw2_04_outdoor_stadium":(45, 165, 115),
        "vpw2_05_dome_road":      (165, 65, 195),
        "vpw64_01_nsw":           (195, 45, 45),
        "vpw64_02_ewf":           (45, 115, 210),
        "vpw64_03_wou":           (185, 145, 40),
        "vpw64_04_daw":           (155, 55, 175),
        "vpw64_05_ilw":           (45, 165, 145),
        "vpw64_06_wcw":           (50, 120, 215),
        "vpw64_07_nwo":           (195, 195, 205),
        "vpw64_08_shirokuro":     (175, 175, 175),
        "wt_01_wcw":              (50, 120, 215),
        "wt_02_nwo":              (195, 195, 205),
        "wt_03_doa":              (195, 55, 45),
        "wt_04_iu":               (45, 165, 145),
    }

    aki_ok = 0
    for folder in sorted(os.listdir(aki_root)):
        adir = os.path.join(aki_root, folder)
        w13_p = os.path.join(adir, "arena.w13")
        if not os.path.isdir(adir) or not os.path.isfile(w13_p):
            continue
        bw = (folder == "vpw64_08_shirokuro")
        accent = aki_accents.get(folder, (65, 130, 210))
        aj = json.load(open(os.path.join(adir, "arena.json")))
        rope_rgb = aj.get("ropes", [[100, 100, 100]])[0] if isinstance(aj.get("ropes"), list) and aj["ropes"] else [100, 100, 100]

        # Exact camera matching arcade_aki_arenas.cpp
        if folder == "vpw2_05_dome_road":
            eye, at = (-340, 440, -640), (10, 145, 480)
        elif folder.startswith("vpw2_"):
            eye, at = (-620, 410, -760), (20, 160, 120)
        else:
            eye, at = (-580, 390, -680), (20, 130, 80)

        shot3d_prev = None
        shot3d_wide = None
        if not show_open_only:
            shot3d_prev = render_w13a_3d(renderer_exe, w13_p, 512, 384, eye, at, rope_rgb, ss=2)
            shot3d_wide = render_w13a_3d(renderer_exe, w13_p, 640, 360, eye, at, rope_rgb, ss=2)

        # Clean native logo (ZERO 52x48 preview.bin cropping!)
        if folder == "vpw2_01_budokan":
            logo = budokan_flag
        elif folder in vpw2_inset_cams:
            existing_logo_p = os.path.join(adir, "nameplate_logo.png")
            if show_open_only and os.path.isfile(existing_logo_p):
                logo = Image.open(existing_logo_p).convert("RGBA")
            else:
                ieye, iat = vpw2_inset_cams[folder]
                ins = render_w13a_3d(renderer_exe, w13_p, 256, 256, ieye, iat, rope_rgb, ss=2)
                logo = ins.convert("RGBA")
                d = ImageDraw.Draw(logo)
                d.rectangle((0, 0, 255, 255), outline=(240, 242, 248, 255), width=6)
                d.rectangle((6, 6, 249, 249), outline=(20, 22, 28, 255), width=3)
        elif folder in v64_v:
            logo = extract_aki97_mat_logo(vpw64_rom, 0xC7B578, 0x4AD00, 0xF6D170, 0x80088000, 0x800E8740, v64_v[folder], bw=bw)
        elif folder in wt_v:
            logo = extract_aki97_mat_logo(wt_rom, 0x7C1A78, 0x39490, 0xA69570, 0x80090000, 0x800E6348, wt_v[folder], bw=False)
        else:
            logo = None

        bar = make_styled_bar(accent, width=768, height=128)
        badge_hd = fit_logo_badge(logo, 256, 14) if logo else Image.new("RGBA", (256, 256), (0, 0, 0, 0))
        so_banner = build_rom_show_open_banner(bar, logo, accent, "LIVE!")
        so_bug = build_rom_show_open_bug(logo, None, "2000" if folder.startswith("vpw2") else "1997", accent)
        so_banner.save(os.path.join(adir, "show_open_banner.png"))
        so_bug.save(os.path.join(adir, "show_open_bug.png"))

        if not show_open_only:
            bar.save(os.path.join(adir, "nameplate_bar.png"))
            badge_hd.save(os.path.join(adir, "nameplate_logo.png"))
            open(os.path.join(adir, "nameplate.bin"), "wb").write(encode_nameplate_bin(bar, badge_hd))

            prev_hd = make_hd_preview(shot3d_prev, logo, accent, bw=bw, out_size=(512, 384))
            prev_hd.save(os.path.join(adir, "preview_hd.png"))

            # For VPW2 non-Budokan venues, omit pasting a miniature 3D inset box on top of the full-screen 3D venue VS backdrop
            vs_logo = logo if (folder not in vpw2_inset_cams) else None
            vs_bg_hd = make_hd_vs_backdrop(shot3d_wide, vs_logo, accent, bw=bw, out_size=(1280, 720))
            vs_bg_hd.save(os.path.join(adir, "backdrop_hd.png"))
            open(os.path.join(adir, "backdrop.bin"), "wb").write(encode_backdrop_bin(vs_bg_hd.resize((320, 240), Image.LANCZOS)))

            if folder in ("vpw2_01_budokan", "vpw2_02_tokyo_dome", "vpw2_05_dome_road", "vpw64_01_nsw", "vpw64_08_shirokuro", "wt_01_wcw"):
                preview_cards.append((f"AKI:{folder[:16]}", prev_hd))
                preview_backdrops.append((f"AKI:{folder[:16]}", vs_bg_hd))
                preview_nameplates.append((f"AKI:{folder[:16]}", bar, badge_hd))
        aki_ok += 1
    print(f"Built Classic AKI HD broadcast graphics for {aki_ok} arenas!")

    # =========================================================================
    # 5. Write visual QA contact sheets!
    # =========================================================================
    outd = os.path.join(scratch, "qa_gfx_sheets_v2")
    os.makedirs(outd, exist_ok=True)

    # Show-Opening Broadcast Graphics QA Sheet (Banner + Copyright Bug side-by-side!)
    if preview_show_open:
        cols_s, cw_s, ch_s = 2, 660, 128
        rows_s = (len(preview_show_open) + cols_s - 1) // cols_s
        sosheet = Image.new("RGBA", (cols_s * cw_s, rows_s * ch_s), (16, 18, 26, 255))
        sd = ImageDraw.Draw(sosheet)
        for i, (tag, ban, bug) in enumerate(preview_show_open):
            x0, y0 = (i % cols_s) * cw_s + 8, (i // cols_s) * ch_s + 20
            sosheet.alpha_composite(ban.resize((440, 92), Image.LANCZOS), (x0, y0))
            sosheet.alpha_composite(bug.resize((184, 46), Image.LANCZOS), (x0 + 452, y0 + 24))
            sd.text((x0, y0 - 15), tag, fill=(245, 220, 120, 255))
        sosheet.convert("RGB").save(os.path.join(outd, "qa_show_open_broadcast.png"))
        print(f"Saved Show-Opening Broadcast QA sheet ({len(preview_show_open)} arenas) -> {os.path.join(outd, 'qa_show_open_broadcast.png')}")

    if show_open_only:
        return

    # Sheet 1: HD Arena Select Previews (512x384 -> 4-col grid)
    cols, cw, ch = 4, 320, 240
    rows = (len(preview_cards) + cols - 1) // cols
    psheet = Image.new("RGB", (cols * cw, rows * ch), (14, 16, 22))
    pd = ImageDraw.Draw(psheet)
    for i, (tag, im) in enumerate(preview_cards):
        x0, y0 = (i % cols) * cw, (i // cols) * ch
        psheet.paste(im.resize((cw, ch), Image.LANCZOS).convert("RGB"), (x0, y0))
        pd.rectangle((x0, y0, x0 + 185, y0 + 18), fill=(0, 0, 0))
        pd.text((x0 + 5, y0 + 3), tag, fill=(140, 235, 255))
    psheet.save(os.path.join(outd, "qa_previews_hd_v2.png"))

    # Sheet 2: HD VS Backdrops (1280x720 -> 4-col 320x180 grid)
    cw2, ch2 = 320, 180
    rows2 = (len(preview_backdrops) + cols - 1) // cols
    vsheet = Image.new("RGB", (cols * cw2, rows2 * ch2), (14, 16, 22))
    vd = ImageDraw.Draw(vsheet)
    for i, (tag, im) in enumerate(preview_backdrops):
        x0, y0 = (i % cols) * cw2, (i // cols) * ch2
        vsheet.paste(im.resize((cw2, ch2), Image.LANCZOS).convert("RGB"), (x0, y0))
        vd.rectangle((x0, y0, x0 + 185, y0 + 18), fill=(0, 0, 0))
        vd.text((x0 + 5, y0 + 3), tag, fill=(255, 230, 120))
    vsheet.save(os.path.join(outd, "qa_backdrops_hd_v2.png"))

    # Sheet 3: HD Nameplates (exact in-game bar + 1:1 logo badge!)
    cw3, ch3 = 340, 88
    rows3 = (len(preview_nameplates) + cols - 1) // cols
    nsheet = Image.new("RGBA", (cols * cw3, rows3 * ch3), (20, 22, 30, 255))
    nd = ImageDraw.Draw(nsheet)
    for i, (tag, bar, badge) in enumerate(preview_nameplates):
        x0, y0 = (i % cols) * cw3 + 10, (i // cols) * ch3 + 20
        nsheet.alpha_composite(bar.resize((310, 52), Image.LANCZOS), (x0, y0 + 6))
        nsheet.alpha_composite(badge.resize((60, 60), Image.LANCZOS), (x0 + 6, y0))
        nd.text((x0 + 78, y0 + 23), "STONE COLD", fill=(255, 255, 255, 255))
        nd.text((x0, y0 - 15), tag, fill=(180, 220, 255, 255))
    nsheet.save(os.path.join(outd, "qa_nameplates_hd_v2.png"))
    print("Saved HD QA contact sheets to", outd)


if __name__ == "__main__":
    main()
