"""Research decoder for the texture lists in WWE '13 (Wii) packs: a named list of Nintendo TPL files.

The list (part #9 of a wrestler pack, measured 2026-11-28): u32 count (LE), u32 0x100, u32 0, u32 0x10, then count x
(name[16], 'tpl\\0', u32 size, u32 offset, u32 0) -- each a standard TPL (magic 00 20 AF 30, big-endian), as documented
publicly (wiki.tockdom.com "TPL (File Format)"; Dolphin's TextureDecoder). Formats decoded here: I4, I8, IA4, IA8,
RGB565, RGB5A3, RGBA8, CMPR (as GX's hardware decodes them, 2026-12-01: channels widened by repeating their bits, CMPR's
in-between colours 5/8 + 3/8 and its see-through texel keeping the halfway colour -- the behaviour Dolphin's decoder documents);
paletted ones (C4/C8/C14X2) are reported, not decoded.

usage: tpl.py <list.bin> [outdir]   prints each texture's name, format and size; with outdir writes PNGs (needs Pillow)
"""
import os
import struct
import sys

FMT = {0: 'I4', 1: 'I8', 2: 'IA4', 3: 'IA8', 4: 'RGB565', 5: 'RGB5A3', 6: 'RGBA8', 8: 'C4', 9: 'C8', 10: 'C14X2', 14: 'CMPR'}
BLOCK = {0: (8, 8, 4), 1: (8, 4, 8), 2: (8, 4, 8), 3: (4, 4, 16), 4: (4, 4, 16), 5: (4, 4, 16), 6: (4, 4, 32),
         8: (8, 8, 4), 9: (8, 4, 8), 10: (4, 4, 16), 14: (8, 8, 4)}


def tex_list(b):
    n = struct.unpack_from('<I', b, 0)[0]
    for i in range(n):
        e = 16 + i * 32
        name = b[e:e + 16].split(b'\0')[0].decode('latin1')
        size, off = struct.unpack_from('<2I', b, e + 20)
        yield name, b[off:off + size]


def tpl_images(t):
    assert t[:4] == b'\x00\x20\xaf\x30', t[:4]
    n, table = struct.unpack_from('>2I', t, 4)
    for i in range(n):
        ih, ph = struct.unpack_from('>2I', t, table + 8 * i)
        h, w, fmt, data = struct.unpack_from('>2H2I', t, ih)
        yield w, h, fmt, data, ph


def w5(v): return (v << 3) | (v >> 2)          # (GX's hardware widens a channel by repeating its bits: Dolphin's Convert5To8)
def w6(v): return (v << 2) | (v >> 4)
def w3(v): return (v << 5) | (v << 2) | (v >> 1)


def rgb565(c):
    return w5((c >> 11) & 31), w6((c >> 5) & 63), w5(c & 31)


def decode(t, w, h, fmt, at):
    px = bytearray(w * h * 4)
    bw, bh, bpp = BLOCK[fmt]
    p = at

    def put(x, y, r, g, b_, a=255):
        if x < w and y < h:
            k = (y * w + x) * 4
            px[k:k + 4] = bytes((r, g, b_, a))
    if fmt == 14:
        for by in range(0, h, 8):
            for bx in range(0, w, 8):
                for sub in range(4):
                    c0, c1, bits = struct.unpack_from('>2HI', t, p); p += 8
                    a, b2 = rgb565(c0), rgb565(c1)
                    if c0 > c1:     # (GX's hardware: 5/8 + 3/8; with c0 <= c1 the see-through texel keeps the halfway colour)
                        pal = [a + (255,), b2 + (255,), tuple((b2[k] * 3 + a[k] * 5) >> 3 for k in range(3)) + (255,),
                               tuple((a[k] * 3 + b2[k] * 5) >> 3 for k in range(3)) + (255,)]
                    else:
                        half = tuple((a[k] + b2[k]) // 2 for k in range(3))
                        pal = [a + (255,), b2 + (255,), half + (255,), half + (0,)]
                    ox, oy = bx + (sub & 1) * 4, by + (sub >> 1) * 4
                    for j in range(16):
                        put(ox + (j & 3), oy + (j >> 2), *pal[(bits >> (30 - 2 * j)) & 3])
        return px
    if fmt == 6:
        for by in range(0, h, 4):
            for bx in range(0, w, 4):
                ar = t[p:p + 32]; gb = t[p + 32:p + 64]; p += 64
                for j in range(16):
                    put(bx + (j & 3), by + (j >> 2), ar[2 * j + 1], gb[2 * j], gb[2 * j + 1], ar[2 * j])
        return px
    for by in range(0, h, bh):
        for bx in range(0, w, bw):
            for j in range(bw * bh):
                x, y = bx + j % bw, by + j // bw
                if fmt == 0:
                    v = (t[p + j // 2] >> (4 if j % 2 == 0 else 0)) & 15; v *= 17; put(x, y, v, v, v)
                elif fmt == 1:
                    v = t[p + j]; put(x, y, v, v, v)
                elif fmt == 2:
                    v = t[p + j]; i = (v & 15) * 17; put(x, y, i, i, i, (v >> 4) * 17)
                elif fmt == 3:
                    a, i = t[p + 2 * j], t[p + 2 * j + 1]; put(x, y, i, i, i, a)
                elif fmt == 4:
                    put(x, y, *rgb565(struct.unpack_from('>H', t, p + 2 * j)[0]))
                elif fmt == 5:
                    c = struct.unpack_from('>H', t, p + 2 * j)[0]
                    if c & 0x8000:
                        put(x, y, w5((c >> 10) & 31), w5((c >> 5) & 31), w5(c & 31))
                    else:
                        put(x, y, ((c >> 8) & 15) * 17, ((c >> 4) & 15) * 17, (c & 15) * 17, w3((c >> 12) & 7))
            p += bw * bh * bpp // 8
    return px


if __name__ == '__main__':
    b = open(sys.argv[1], 'rb').read()
    out = sys.argv[2] if len(sys.argv) > 2 else None
    for name, t in tex_list(b):
        for k, (w, h, fmt, data, ph) in enumerate(tpl_images(t)):
            print(f'{name}[{k}]\t{w}x{h}\t{FMT.get(fmt, fmt)}\tpalette={"yes" if ph else "no"}')
            if out and fmt in (0, 1, 2, 3, 4, 5, 6, 14):
                from PIL import Image
                os.makedirs(out, exist_ok=True)
                Image.frombytes('RGBA', (w, h), bytes(decode(t, w, h, fmt, data))).save(os.path.join(out, f'{name}_{k}.png'))
