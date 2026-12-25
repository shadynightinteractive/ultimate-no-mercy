#!/usr/bin/env python3
"""Generate an embedded 8-bit antialiased ASCII font atlas header from assets/InterVariable.ttf
for the backend-agnostic Career Mode Hub UI (D3D12 + Vulkan)."""
import os
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TTF = os.path.join(ROOT, "exe", "WWFNoMercyRecomp", "assets", "InterVariable.ttf")
OUT_H = os.path.join(ROOT, "exe", "WWFNoMercyRecomp", "src", "main", "career_font_atlas.h")

W, H = 512, 256
FONT_PX = 28
PAD = 3

def main():
    font = ImageFont.truetype(TTF, FONT_PX)
    try:
        font.set_variation_by_name("SemiBold")
    except Exception:
        try:
            font.set_variation_by_axes([600, 14])
        except Exception:
            pass

    img = Image.new("L", (W, H), 0)
    draw = ImageDraw.Draw(img)

    ascent, descent = font.getmetrics()
    line_h = ascent + descent

    glyphs = []
    cx, cy = PAD, PAD
    row_h = 0

    for cp in range(32, 127):
        ch = chr(cp)
        adv = font.getlength(ch)
        bbox = draw.textbbox((0, 0), ch, font=font)
        gw = max(0, bbox[2] - bbox[0])
        gh = max(0, bbox[3] - bbox[1])
        if gw > 0 and gh > 0:
            if cx + gw + PAD > W:
                cx = PAD
                cy += row_h + PAD
                row_h = 0
            assert cy + gh + PAD <= H, f"Atlas overflow at {cp} ({ch!r})"
            draw.text((cx - bbox[0], cy - bbox[1]), ch, font=font, fill=255)
            glyphs.append((cp, cx, cy, gw, gh, bbox[0], bbox[1], adv))
            cx += gw + PAD
            if gh > row_h:
                row_h = gh
        else:
            glyphs.append((cp, 0, 0, 0, 0, 0, 0, adv))

    raw = img.tobytes()
    with open(OUT_H, "w", encoding="utf-8", newline="\n") as f:
        f.write("// Auto-generated from assets/InterVariable.ttf by tools/gen_career_font.py\n")
        f.write("#pragma once\n#include <cstdint>\n\n")
        f.write("namespace career_font {\n\n")
        f.write(f"constexpr int kAtlasW = {W};\n")
        f.write(f"constexpr int kAtlasH = {H};\n")
        f.write(f"constexpr float kFontPx = {float(FONT_PX):.1f}f;\n")
        f.write(f"constexpr float kLineH = {float(line_h):.1f}f;\n")
        f.write(f"constexpr float kAscent = {float(ascent):.1f}f;\n")
        f.write("struct Glyph { uint16_t x, y, w, h; int16_t ox, oy; float adv; };\n\n")
        f.write("inline constexpr Glyph kGlyphs[95] = {\n")
        for cp, x, y, gw, gh, ox, oy, adv in glyphs:
            f.write(f"    {{ {x}, {y}, {gw}, {gh}, {ox}, {oy}, {adv:.2f}f }}, // '{chr(cp) if cp != 92 else 'BSLASH'}' ({cp})\n")
        f.write("};\n\n")
        # RLE-compress alpha bytes: pairs of (count, value) where count in 1..255
        rle = bytearray()
        i = 0
        n = len(raw)
        while i < n:
            v = raw[i]
            run = 1
            while i + run < n and raw[i + run] == v and run < 255:
                run += 1
            rle.append(run)
            rle.append(v)
            i += run
        f.write(f"inline constexpr uint32_t kAtlasRleSize = {len(rle)}u;\n")
        f.write("inline constexpr uint8_t kAtlasRle[] = {\n")
        for off in range(0, len(rle), 24):
            chunk = ", ".join(str(b) for b in rle[off:off+24])
            f.write(f"    {chunk},\n")
        f.write("};\n\n")
        f.write("} // namespace career_font\n")
    print(f"Generated {OUT_H}: {W}x{H}, line_h={line_h}, RLE={len(rle)} bytes (raw={n})")

if __name__ == "__main__":
    main()
