"""Exact Rice Video / GlideN64 CalculateRDRAMCRC implementation and PNG parser.

Verified against stock WWF No Mercy (USA) ROM + real Rice hi-res texture packs
(567 exact TEX_CRC hits + 409 exact PAL_CRC hits). Matches the native C++
implementation in exe/WWFNoMercyRecomp/src/main/arcade_rice_hires.cpp bit-for-bit.
"""
from __future__ import annotations

import hashlib
import os
import re
import struct
from typing import Dict, List, Optional, Tuple


# Standard Rice Video hi-res texture filename format:
#   <GameName>#<TEX_CRC:8hex>#<FMT:dec>#<SIZ:dec>[#<PAL_CRC:8hex>]_(all|rgb|a|ciByRGBA).png
_RICE_RE = re.compile(
    r"#([0-9A-Fa-f]{8})#(\d+)#(\d+)(?:#([0-9A-Fa-f]{8}))?_(all|rgb|a|ciByRGBA)\.png$",
    re.IGNORECASE,
)

# Jabo Direct3D8 1.7 hi-res texture filename format:
#   <32-char uppercase/lowercase MD5 hex>.png
_JABO_RE = re.compile(r"^([0-9A-Fa-f]{32})\.png$", re.IGNORECASE)


def parse_jabo_filename(filename: str) -> Optional[str]:
    """Parse a Jabo Direct3D8 1.7 32-hex MD5 PNG filename -> uppercase 32-hex string, or None."""
    base = os.path.basename(filename)
    m = _JABO_RE.match(base)
    return m.group(1).upper() if m else None


def is_hires_texture_filename(filename: str) -> bool:
    """Return True if filename is a recognized Rice/GlideN64 or Jabo 1.7 hi-res PNG."""
    return parse_rice_filename(filename) is not None or parse_jabo_filename(filename) is not None


def parse_rice_filename(filename: str) -> Optional[Tuple[int, int, int, Optional[int], str]]:
    """Parse a Rice Video PNG filename into (tex_crc, fmt, siz, pal_crc_or_None, kind)."""
    base = os.path.basename(filename)
    m = _RICE_RE.search(base)
    if not m:
        return None
    tex_crc = int(m.group(1), 16)
    fmt = int(m.group(2))
    siz = int(m.group(3))
    pal_crc = int(m.group(4), 16) if m.group(4) else None
    kind = m.group(5).lower()
    return tex_crc, fmt, siz, pal_crc, kind


def format_rice_filename(
    tex_crc: int,
    fmt: int,
    siz: int,
    pal_crc: Optional[int] = None,
    kind: str = "ciByRGBA",
    prefix: str = "WWF No Mercy",
) -> str:
    if pal_crc is not None:
        return f"{prefix}#{tex_crc:08X}#{fmt}#{siz}#{pal_crc:08X}_{kind}.png"
    return f"{prefix}#{tex_crc:08X}#{fmt}#{siz}_{kind}.png"


def calc_rdram_crc(
    data: bytes,
    width: int,
    height: int,
    siz: int,
    pitch_bytes: Optional[int] = None,
) -> int:
    """Exact Rice Video CalculateRDRAMCRC (mupen64plus-video-rice FrameBuffer.cpp).

    Parameters:
      data        - raw N64 big-endian texture or palette bytes
      width       - texel width (for palettes: maxCI + 1)
      height      - texel height (for palettes: 1)
      siz         - N64 G_IM_SIZ_* (0=4b, 1=8b, 2=16b, 3=32b)
      pitch_bytes - row stride in bytes (defaults to ((width << siz) + 1) // 2)
    """
    bpl = ((width << siz) + 1) >> 1
    if pitch_bytes is None or pitch_bytes <= 0:
        pitch_bytes = bpl
    if bpl < 4 or height <= 0:
        return 0

    crc = 0
    row_off = 0
    n = len(data)
    for y in range(height - 1, -1, -1):
        esi = 0
        for x in range(bpl - 4, -1, -4):
            off = row_off + x
            # Reproduces x86 RiceVideo's `mov esi, [eax + ebx]` on 32-bit byte-swapped N64 RDRAM
            # (`rdram[o] = be[o ^ 3]`): identical to big-endian u32 when `off % 4 == 0`, and
            # bit-exact on unaligned reads when `bpl % 4 == 2` (even maxCI palettes).
            b0 = data[off ^ 3] if (off ^ 3) < n else 0
            b1 = data[(off + 1) ^ 3] if ((off + 1) ^ 3) < n else 0
            b2 = data[(off + 2) ^ 3] if ((off + 2) ^ 3) < n else 0
            b3 = data[(off + 3) ^ 3] if ((off + 3) ^ 3) < n else 0
            w = b0 | (b1 << 8) | (b2 << 16) | (b3 << 24)
            esi = (w ^ x) & 0xFFFFFFFF
            crc = (((crc << 4) | (crc >> 28)) + esi) & 0xFFFFFFFF
        esi = (esi ^ y) & 0xFFFFFFFF
        crc = (crc + esi) & 0xFFFFFFFF
        row_off += pitch_bytes
    return crc


def calc_ci4_crcs(pix_bytes: bytes, pal_bytes: bytes, width: int, height: int) -> Tuple[int, int]:
    """Compute (tex_crc, pal_crc) for a 4-bit color-indexed (CI4) texture + RGBA5551 palette."""
    tex_crc = calc_rdram_crc(pix_bytes, width, height, 0)
    max_ci = 0
    for b in pix_bytes[: ((width * height) + 1) // 2]:
        hi = b >> 4
        lo = b & 0xF
        if hi > max_ci:
            max_ci = hi
        if lo > max_ci:
            max_ci = lo
    pal_crc = calc_rdram_crc(pal_bytes, max_ci + 1, 1, 2)
    return tex_crc, pal_crc


def calc_ci8_crcs(pix_bytes: bytes, pal_bytes: bytes, width: int, height: int) -> Tuple[int, int]:
    """Compute (tex_crc, pal_crc) for an 8-bit color-indexed (CI8) texture + RGBA5551 palette."""
    tex_crc = calc_rdram_crc(pix_bytes, width, height, 1)
    max_ci = max(pix_bytes[: width * height]) if pix_bytes else 0
    pal_crc = calc_rdram_crc(pal_bytes, max_ci + 1, 1, 2)
    return tex_crc, pal_crc


def calc_photo_bin_crcs(photo_bin: bytes) -> Tuple[int, int]:
    """Compute Rice (tex_crc, pal_crc) for an Ultimate No Mercy 2080-byte photo.bin
    (32-byte RGBA5551 palette + 2048-byte 64x64 CI4 pixel data)."""
    if len(photo_bin) < 2080:
        return 0, 0
    return calc_ci4_crcs(photo_bin[32:2080], photo_bin[0:32], 64, 64)


def _pal_rgba5551_to_d3d1555_le(pal_bytes: bytes, count: int) -> List[bytes]:
    """Convert N64 big-endian RGBA5551 TLUT entries to Jabo Direct3D8 D3DFMT_A1R5G5B5 LE."""
    out: List[bytes] = []
    n = len(pal_bytes)
    for i in range(count):
        if i * 2 + 2 <= n:
            v = struct.unpack_from(">H", pal_bytes, i * 2)[0]
            d = ((v & 1) << 15) | ((v >> 1) & 0x7FFF)
            out.append(struct.pack("<H", d))
        else:
            out.append(b"\x00\x00")
    return out


def calc_jabo_md5_ci4(pix_bytes: bytes, pal_bytes: bytes, width: int, height: int) -> str:
    """Compute exact Jabo Direct3D8 1.7 MD5 hex (uppercase) for a CI4 texture with RGBA5551 TLUT."""
    p16 = _pal_rgba5551_to_d3d1555_le(pal_bytes, 16)
    nbytes = (width * height) // 2
    buf = bytearray(width * height * 2)
    idx = 0
    for b in pix_bytes[:nbytes]:
        buf[idx : idx + 2] = p16[b >> 4]
        idx += 2
        buf[idx : idx + 2] = p16[b & 15]
        idx += 2
    return hashlib.md5(buf).hexdigest().upper()


def calc_jabo_md5_ci8(pix_bytes: bytes, pal_bytes: bytes, width: int, height: int) -> str:
    """Compute exact Jabo Direct3D8 1.7 MD5 hex (uppercase) for a CI8 texture with RGBA5551 TLUT."""
    p16 = _pal_rgba5551_to_d3d1555_le(pal_bytes, 256)
    npx = width * height
    buf = bytearray(npx * 2)
    for i, b in enumerate(pix_bytes[:npx]):
        buf[i * 2 : i * 2 + 2] = p16[b]
    return hashlib.md5(buf).hexdigest().upper()


def calc_photo_bin_jabo_md5(photo_bin: bytes) -> str:
    """Compute exact Jabo Direct3D8 1.7 MD5 hex for a 2080-byte photo.bin (32B pal + 64x64 CI4)."""
    if len(photo_bin) < 2080:
        return ""
    return calc_jabo_md5_ci4(photo_bin[32:2080], photo_bin[0:32], 64, 64)


# Stock WWF No Mercy arena display names & slugs (venue indices 0..10)
STOCK_ARENAS: List[Tuple[int, str, str]] = [
    (0, "raw_is_war", "RAW is WAR"),
    (1, "smackdown", "SmackDown!"),
    (2, "sunday_night_heat", "Sunday Night Heat"),
    (3, "royal_rumble", "Royal Rumble"),
    (4, "wrestlemania", "WrestleMania"),
    (5, "king_of_the_ring", "King of the Ring"),
    (6, "summerslam", "SummerSlam"),
    (7, "survivor_series", "Survivor Series"),
    (8, "armageddon", "Armageddon"),
    (9, "backlash", "Backlash"),
    (10, "judgment_day", "Judgment Day"),
]


def guess_arena_base_from_name(name: str) -> str:
    """Best-effort stock No Mercy base arena slug from a mod arena folder name.

    When ROM texture CRC index is available, detect_arena_base_from_crcs() takes
    precedence so the venue geometry (stage, tron, ramp) matches the mod's textures.
    """
    low = name.lower()
    if any(k in low for k in ("smackdown", "nitro", "thunder", "ecw", "hardcore", "heat")):
        if "smackdown" in low:
            return "smackdown"
        if "heat" in low:
            return "sunday_night_heat"
    if "royal rumble" in low or "rumble" in low:
        return "royal_rumble"
    if "wrestlemania" in low or "wm" in low:
        return "wrestlemania"
    if "king of the ring" in low or "kotr" in low:
        return "king_of_the_ring"
    if "summerslam" in low:
        return "summerslam"
    if "survivor" in low:
        return "survivor_series"
    if "armageddon" in low:
        return "armageddon"
    if "backlash" in low:
        return "backlash"
    if "judgment" in low or "judgement" in low:
        return "judgment_day"
    return "raw_is_war"


_NM_ARENA_SIG_CACHE: Dict[str, Tuple[Dict[str, int], Dict[Tuple[int, int], int], Dict[int, int]]] = {}


def build_nm_arena_sig_maps(
    rom_path: str,
) -> Tuple[Dict[str, int], Dict[Tuple[int, int], int], Dict[int, int]]:
    """Build unique stock WWF No Mercy venue (0..9) texture signature maps from a stock No Mercy ROM.

    Returns (by_jabo_md5 -> venue, by_rice_tex_pal -> venue, by_rice_tex -> venue).
    Reads No Mercy's 10-venue arena table (0x8005035C in Rev 1 / 0x800503FC in v1.0) and indexes
    every palette+texture pair unique to a single stock venue so any Rice or Jabo mod arena folder
    automatically detects which stock venue (0..9) it replaces.
    """
    if not rom_path or not os.path.isfile(rom_path):
        return {}, {}, {}
    key = os.path.abspath(rom_path).lower()
    cached = _NM_ARENA_SIG_CACHE.get(key)
    if cached is not None:
        return cached
    try:
        from .rom_extractor import AkiRom
        ar = AkiRom(rom_path)
    except Exception:
        return {}, {}, {}

    raw = ar.rom
    tbl_rom = None
    for vram_base in (0x8005035C, 0x800503FC):
        off = vram_base - 0x7FFFF400
        if 0 <= off and off + 10 * 0x54 <= len(raw):
            first_fid = struct.unpack_from(">H", raw, off)[0]
            if first_fid == 0x07F5:
                tbl_rom = off
                break
    if tbl_rom is None:
        return {}, {}, {}

    fid_venues: Dict[int, set] = {}
    for v in range(10):
        vals = struct.unpack_from(">42H", raw, tbl_rom + v * 0x54)
        for x in vals:
            if 0x0500 <= x <= 0x0F50:
                fid_venues.setdefault(int(x), set()).add(v)

    by_jabo: Dict[str, int] = {}
    by_both: Dict[Tuple[int, int], int] = {}
    by_tex: Dict[int, int] = {}
    for fid, vs in fid_venues.items():
        if len(vs) != 1:
            continue
        v = next(iter(vs))
        b0 = ar.file(fid)
        b1 = ar.file(fid + 1)
        if not b0 or not b1 or len(b0) not in (32, 512) or len(b1) < 16:
            continue
        w, h, ci8 = b1[0] + 1, b1[1] + 1, b1[2] == 1
        if w <= 0 or h <= 0 or w > 256 or h > 256:
            continue
        if ci8 and len(b0) == 512 and len(b1) >= 8 + w * h:
            px = b1[8 : 8 + w * h]
            jmd5 = calc_jabo_md5_ci8(px, b0, w, h)
            if jmd5:
                by_jabo[jmd5] = v
            tc, pc = calc_ci8_crcs(px, b0, w, h)
            if tc:
                by_both[(tc, pc)] = v
                by_tex.setdefault(tc, v)
        elif (not ci8) and len(b0) == 32 and len(b1) >= 8 + (w * h) // 2:
            px = b1[8 : 8 + (w * h) // 2]
            jmd5 = calc_jabo_md5_ci4(px, b0, w, h)
            if jmd5:
                by_jabo[jmd5] = v
            tc, pc = calc_ci4_crcs(px, b0, w, h)
            if tc:
                by_both[(tc, pc)] = v
                by_tex.setdefault(tc, v)

    res = (by_jabo, by_both, by_tex)
    _NM_ARENA_SIG_CACHE[key] = res
    return res


def build_nm_arena_crc_map(rom_path: str) -> Dict[int, str]:
    """Build a TEX_CRC -> stock arena slug map from a stock No Mercy ROM."""
    _, _, by_tex = build_nm_arena_sig_maps(rom_path)
    idx_to_slug = {
        0: "raw_is_war", 1: "smackdown", 2: "sunday_night_heat",
        3: "king_of_the_ring", 4: "summerslam", 5: "survivor_series",
        6: "royal_rumble", 7: "wrestlemania", 8: "backlash", 9: "armageddon",
    }
    return {tc: idx_to_slug[v] for tc, v in by_tex.items() if v in idx_to_slug}


def calc_rdram_crc_at(
    data: bytes,
    base_off: int,
    width: int,
    height: int,
    siz: int,
    pitch_bytes: int,
) -> int:
    """Exact Rice Video CalculateRDRAMCRC starting at an arbitrary (possibly unaligned) RDRAM offset."""
    bpl = ((width << siz) + 1) >> 1
    if bpl < 4 or height <= 0:
        return 0
    crc = 0
    row_off = base_off
    n = len(data)
    for y in range(height - 1, -1, -1):
        esi = 0
        for x in range(bpl - 4, -1, -4):
            off = row_off + x
            b0 = data[off ^ 3] if (off ^ 3) < n else 0
            b1 = data[(off + 1) ^ 3] if ((off + 1) ^ 3) < n else 0
            b2 = data[(off + 2) ^ 3] if ((off + 2) ^ 3) < n else 0
            b3 = data[(off + 3) ^ 3] if ((off + 3) ^ 3) < n else 0
            w = b0 | (b1 << 8) | (b2 << 16) | (b3 << 24)
            esi = (w ^ x) & 0xFFFFFFFF
            crc = (((crc << 4) | (crc >> 28)) + esi) & 0xFFFFFFFF
        esi = (esi ^ y) & 0xFFFFFFFF
        crc = (crc + esi) & 0xFFFFFFFF
        row_off += pitch_bytes
    return crc


def build_nm_title_logo_tile_map(rom_path: str) -> Dict[int, List[Tuple[int, int, int, int, int, int]]]:
    """Compute exact Rice Video TEX_CRC -> list of (uls, ult, tw, th, x_nom, y_nom) rects for
    stock WWF No Mercy's 0x458A Start Screen title logo (5x10 grid from htm_draw_title_logo_row)."""
    if not rom_path or not os.path.isfile(rom_path):
        return {}
    try:
        from .rom_extractor import AkiRom
        ar = AkiRom(rom_path)
        tex = ar.file(0x458A)
        if not tex or len(tex) < 16 + 512 + 320 * 240 or tex[:4] != b"TEX\x00":
            return {}
        px = tex[16 + 512:]
    except Exception:
        return {}

    crc_map: Dict[int, List[Tuple[int, int, int, int, int, int]]] = {}
    for i in range(1, 11):
        row_y = i * 24
        ult = max(0, row_y - 25)
        lrt = min(239, row_y + 1)
        th = lrt - ult + 1
        for k in range(5):
            uls = max(0, k * 64 - 1)
            lrs = min(319, k * 64 + 65)
            tw = lrs - uls + 1
            crc = calc_rdram_crc_at(px, ult * 320 + uls, tw, th, 1, 320)
            crc_map.setdefault(crc, []).append((uls, ult, tw, th, k * 64, (i - 1) * 24))
    return crc_map


def build_nm_title_logo_jabo_map(rom_path: str) -> Dict[str, List[Tuple[int, int, int, int, int, int]]]:
    """Compute exact Jabo Direct3D8 1.7 MD5 -> list of (uls, ult, tw, th, x_nom, y_nom) rects for
    stock WWF No Mercy's 0x458A Start Screen title logo (5x10 grid from htm_draw_title_logo_row)."""
    if not rom_path or not os.path.isfile(rom_path):
        return {}
    try:
        from .rom_extractor import AkiRom
        ar = AkiRom(rom_path)
        tex = ar.file(0x458A)
        if not tex or len(tex) < 16 + 512 + 320 * 240 or tex[:4] != b"TEX\x00":
            return {}
        pal = tex[16 : 16 + 512]
        px = tex[16 + 512 :]
    except Exception:
        return {}

    p16 = _pal_rgba5551_to_d3d1555_le(pal, 256)
    md5_map: Dict[str, List[Tuple[int, int, int, int, int, int]]] = {}
    for i in range(1, 11):
        row_y = i * 24
        ult = max(0, row_y - 25)
        lrt = min(239, row_y + 1)
        th = lrt - ult + 1
        for k in range(5):
            uls = max(0, k * 64 - 1)
            lrs = min(319, k * 64 + 65)
            tw = lrs - uls + 1
            tb = bytearray(tw * th * 2)
            idx = 0
            for y in range(ult, lrt + 1):
                row_base = y * 320
                for x in range(uls, lrs + 1):
                    tb[idx : idx + 2] = p16[px[row_base + x]]
                    idx += 2
            hsh = hashlib.md5(tb).hexdigest().upper()
            md5_map.setdefault(hsh, []).append((uls, ult, tw, th, k * 64, (i - 1) * 24))
    return md5_map
