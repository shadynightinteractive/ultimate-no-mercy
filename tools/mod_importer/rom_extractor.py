"""Universal AKI N64 ROM file-table auto-detector, LZSS decompressor, and ROM-hack extractor.

Works across ALL AKI N64 engines and ROM hacks without hardcoded ROM hashes:
  - WWF No Mercy (USA v1.0 / Rev 1) & No Mercy ROM hacks (Ch64, etc.)
  - No Mercy Plus V3 64MB ROM hacks (ECW Born to be Wired, NMPlus V3, etc.)
  - WWF WrestleMania 2000 & WM2000 ROM hacks (WCW Saturday Night SK, WWF WarZone Badd Blood)
  - WCW/nWo Revenge, Virtual Pro Wrestling 2, WCW vs nWo World Tour, Virtual Pro Wrestling 64
"""
from __future__ import annotations

import hashlib
import os
import re
import struct
import zipfile
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple


# Known official unmodified base ROM SHA-1 prefixes / game titles handled by ri_roms.cpp.
# Mods placed in roms/ or mods/ will NOT match these official unmodified ROM hashes.
KNOWN_OFFICIAL_GAME_IDS = {
    # (rom_sha1) -> human label; populated dynamically + known No-Intro hashes
    "91653c4855495c21f5c6368953143783b5d694f3": "WWF No Mercy (USA) (Rev 1)",
    "5429b8b4238d325b5c0c982617e5b68a0c2d5d1a": "WWF No Mercy (USA)",
    "a1a60717a7a690517a7a3e657a7e0a8037b01e84": "WWF No Mercy (Europe)",
    "f6c1d3c9f9e7a2b4372d97661f1e9c28a567d463": "WWF WrestleMania 2000 (USA)",
    "5a8b099f982c0e32ef9b060d2a20e889b9d3b83a": "WCW/nWo Revenge (USA)",
    "a52f37d8e6f8c096c0c7e62c7be8aa67d8e1a862": "Virtual Pro Wrestling 2 (Japan)",
    "6e7f1b4c2d5f94a441f8c28c19e0f25874f3b4a0": "WCW vs. nWo - World Tour (USA)",
    "0c76db286958e9b59796b1f82f4c2f92c8832c22": "Virtual Pro Wrestling 64 (Japan)",
}

# Exact filename patterns for official stock ROMs (also checked via ROM header CRC1/CRC2!)
# Official No-Intro N64 header CRC1/CRC2 pairs (bytes 0x10..0x18 in .z64), verified on real ROMs:
OFFICIAL_N64_HEADER_CRCS = {
    # WWF No Mercy USA Rev 1 / USA v1.0 / Europe
    (0x6C80F13B, 0x427EDEAA): "WWF No Mercy (USA) (Rev 1)",
    (0x4E4B0640, 0x1B49BCFB): "WWF No Mercy (USA)",
    (0x521B97A1, 0x05638B5A): "WWF No Mercy (USA) (Rev 1 alt)",
    (0x633568D9, 0x8F8A73A9): "WWF No Mercy (USA) (alt)",
    (0xF5B58B10, 0x8F71605F): "WWF No Mercy (Europe)",
    (0xC02A6687, 0x09C1B09F): "WWF No Mercy (Europe) (Rev 1)",
    # WWF WrestleMania 2000 USA / Europe / Japan
    (0x90A59003, 0x31089864): "WWF WrestleMania 2000 (USA)",
    (0x6199252E, 0x6280B1C9): "WWF WrestleMania 2000 (USA alt)",
    (0x3B9F039B, 0x2B95F2AC): "WWF WrestleMania 2000 (Europe)",
    (0xB808F043, 0xA8F73B07): "WWF WrestleMania 2000 (Japan)",
    # WCW/nWo Revenge USA / Europe
    (0xDEE596AB, 0xAF3B7AE7): "WCW/nWo Revenge (USA)",
    (0xB97C07D4, 0xA6F76D7E): "WCW/nWo Revenge (Europe)",
    # Virtual Pro Wrestling 2 Japan
    (0xCD094235, 0x88074B62): "Virtual Pro Wrestling 2 (Japan)",
    (0x952325F7, 0x019D377E): "Virtual Pro Wrestling 2 (Japan alt)",
    # WCW vs nWo World Tour USA / Rev 1 / Europe
    (0x2C3E19BD, 0x5113EE5E): "WCW vs. nWo - World Tour (USA)",
    (0x7056A13C, 0x2F0D35C7): "WCW vs. nWo - World Tour (USA) (Rev 1)",
    (0x1115C16A, 0xC8F7F26F): "WCW vs. nWo - World Tour (USA alt)",
    (0xE0C67306, 0xC61032E8): "WCW vs. nWo - World Tour (Europe)",
    # Virtual Pro Wrestling 64 Japan
    (0x045C08C4, 0x4AFD798B): "Virtual Pro Wrestling 64 (Japan)",
    (0xF78738E6, 0x9C2D35B4): "Virtual Pro Wrestling 64 (Japan alt)",
}


def normalize_n64_rom(raw: bytes) -> bytes:
    """Convert .v64 (byte-swapped) or .n64 (little-endian) ROM bytes to big-endian .z64."""
    if len(raw) < 0x40:
        return raw
    magic = raw[:4]
    if magic == b"\x80\x37\x12\x40":
        return raw
    if magic == b"\x37\x80\x40\x12":
        # .v64 byte-swapped pairs
        out = bytearray(len(raw))
        out[0::2] = raw[1::2]
        out[1::2] = raw[0::2]
        return bytes(out)
    if magic == b"\x40\x12\x37\x80":
        # .n64 word-swapped
        out = bytearray(len(raw))
        for i in range(0, len(raw) - 3, 4):
            out[i] = raw[i + 3]
            out[i + 1] = raw[i + 2]
            out[i + 2] = raw[i + 1]
            out[i + 3] = raw[i]
        return bytes(out)
    return raw


def is_official_base_rom(raw: bytes) -> Optional[str]:
    """Return official game name if raw N64 ROM bytes are an unmodified stock AKI ROM, else None."""
    if len(raw) < 0x40:
        return None
    z64 = normalize_n64_rom(raw[:0x40])
    if z64[:4] != b"\x80\x37\x12\x40":
        return None
    crc1, crc2 = struct.unpack(">II", z64[0x10:0x18])
    if (crc1, crc2) in OFFICIAL_N64_HEADER_CRCS:
        return OFFICIAL_N64_HEADER_CRCS[(crc1, crc2)]
    # Fallback: check title + exact stock CRC? No — ROM hacks often keep the header title
    # ("WWF WrestleMania 2000", "WWF No Mercy") while changing the ROM CRC1/CRC2!
    # So matching CRC1/CRC2 distinguishes stock ROMs from ROM hacks accurately.
    return None


def aki_lzss_decompress(src: bytes) -> bytes:
    """Exact AKI N64 LZSS decompressor (used by all AKI games: WT, VPW64, Revenge, WM2K, VPW2, NM)."""
    if len(src) < 4:
        return b""
    out_len = struct.unpack_from(">I", src, 0)[0]
    if out_len == 0 or out_len > 8 * 1024 * 1024:
        return b""
    out = bytearray(out_len)
    ring = bytearray(4096)
    r = 0xFEE
    sp = 4
    dp = 0
    n = len(src)
    flags = 0
    while dp < out_len and sp < n:
        flags >>= 1
        if (flags & 0x100) == 0:
            flags = src[sp] | 0xFF00
            sp += 1
            if sp >= n:
                break
        if flags & 1:
            b = src[sp]
            sp += 1
            out[dp] = b
            dp += 1
            ring[r] = b
            r = (r + 1) & 0xFFF
        else:
            if sp + 1 >= n:
                break
            b1 = src[sp]
            b2 = src[sp + 1]
            sp += 2
            pos = b1 | ((b2 & 0xF0) << 4)
            length = (b2 & 0x0F) + 3
            for _ in range(length):
                if dp >= out_len:
                    break
                b = ring[pos]
                pos = (pos + 1) & 0xFFF
                out[dp] = b
                dp += 1
                ring[r] = b
                r = (r + 1) & 0xFFF
    return bytes(out[:dp])


# Known AKI engine bases (exact from tools/handlers/handlers/aki/romtable.py)
_AKI_ENGINES: List[Tuple[int, int, str]] = [
    (0x005CD1B0, 20000, "nmplus_v3"),  # No Mercy Plus V3 64MB (ECW BTBW, NM+ V3)
    (0x001BD150, 15000, "nomercy"),    # WWF No Mercy (USA Rev 1)
    (0x001BD1B0, 15000, "nomercy"),    # WWF No Mercy (USA v1.0 / Ch64)
    (0x00144AA0, 9000,  "wm2000"),     # WWF WrestleMania 2000 / Badd Blood / WCW Sat Night SK
    (0x00152DF0, 11000, "vpw2"),       # Virtual Pro Wrestling 2
    (0x000DAC50, 6000,  "revenge"),    # WCW/nWo Revenge
    (0x0004AD00, 8000,  "vpw64"),      # Virtual Pro Wrestling 64
    (0x00039490, 4000,  "worldtour"),  # WCW vs nWo World Tour
]


def detect_aki_file_table(rom: bytes) -> Optional[Tuple[int, int, int, str]]:
    """Auto-detect AKI ROM file table (table_off, entry_count, data_base, engine_key) in <0.3s.

    Works on ANY AKI ROM or ROM hack (even shifted/expanded 64MB hacks like ECW Born to be Wired).
    """
    n = len(rom)
    if n < 0x400000:
        return None
    # Lookahead avoids skipping past leading 0x00000000 padding right before entry[0]=0x00000001
    pat = re.compile(rb"(?=\x00\x00\x00[\x00\x01]\x00[\x00-\x0F])")
    best: Optional[Tuple[int, int]] = None  # (count, table_off)

    for m in pat.finditer(rom):
        off = m.start()
        if off & 1:
            continue
        if off + 4 * 64 > n:
            continue
        # Verify entry[1] is non-zero and first 32 entries are monotonically non-decreasing
        v1 = struct.unpack_from(">I", rom, off + 4)[0] & 0xFFFFFFFE
        if v1 == 0 or v1 > 0x400000:
            continue
        prev = v1
        ok = True
        for i in range(2, 32):
            v = struct.unpack_from(">I", rom, off + i * 4)[0]
            a = v & 0xFFFFFFFE
            if a < prev or a > n:
                ok = False
                break
            prev = a
        if not ok or prev < 0x100:
            continue
        # Walk full table length (note: sentinel or padding may repeat last offset once, stop on drop or > n)
        cnt = 32
        max_cnt = min(50000, (n - off) // 4)
        while cnt < max_cnt:
            v = struct.unpack_from(">I", rom, off + cnt * 4)[0]
            a = v & 0xFFFFFFFE
            if a < prev or a > n:
                break
            prev = a
            cnt += 1
        if cnt >= 2500 and (best is None or cnt > best[0]):
            best = (cnt, off)

    if best is None:
        return None
    count, table_off = best

    hdr_title = rom[0x20:0x34].decode("latin1", "replace").strip()
    hdr_id = rom[0x3B:0x3F].decode("latin1", "replace")

    last_off = struct.unpack_from(">I", rom, table_off + (count - 1) * 4)[0] & 0xFFFFFFFE
    inferred_base = table_off - last_off

    engine = "nomercy"
    data_base = inferred_base
    # Pick closest known engine base (within 0x10000 tolerance — catches Rev 1 0x1BD150 vs v1.0 0x1BD1B0!)
    best_eng = None
    best_dist = 0x100000
    for kb, min_c, eng in _AKI_ENGINES:
        dist = abs(inferred_base - kb)
        if dist < best_dist and dist <= 0x10000:
            best_dist = dist
            best_eng = (kb, eng)
    if best_eng is not None:
        data_base, engine = best_eng
    else:
        if count >= 25000 or hdr_id == "NEDE" or len(rom) >= 0x3800000:
            engine = "nmplus_v3"
            data_base = 0x005CD1B0 if abs(inferred_base - 0x005CD1B0) < 0x200000 else inferred_base
        elif count >= 15000 or "NO MERCY" in hdr_title.upper() or hdr_id.startswith("NW4"):
            engine = "nomercy"
            data_base = 0x001BD150 if abs(inferred_base - 0x001BD150) < 0x10000 else inferred_base
        elif "WRESTLEMANIA" in hdr_title.upper() or hdr_id.startswith("NWX") or 9500 <= count <= 12000:
            engine = "wm2000"
            data_base = 0x00144AA0 if abs(inferred_base - 0x00144AA0) < 0x10000 else inferred_base
        elif 11000 <= count < 15000:
            engine = "vpw2"
        elif 6500 <= count < 9500:
            engine = "revenge"
        else:
            engine = "worldtour"

    return table_off, count, data_base, engine


class AkiRom:
    """Universal AKI N64 ROM reader with lazy file decompression and header metadata."""

    def __init__(self, path_or_bytes, label: str = ""):
        if isinstance(path_or_bytes, (bytes, bytearray)):
            self.path = label
            raw = bytes(path_or_bytes)
        else:
            self.path = str(path_or_bytes)
            if self.path.lower().endswith(".zip"):
                with zipfile.ZipFile(self.path) as zf:
                    rom_names = [
                        n for n in zf.namelist()
                        if n.lower().endswith((".z64", ".n64", ".v64"))
                    ]
                    if not rom_names:
                        raise ValueError(f"No N64 ROM found inside {self.path}")
                    raw = zf.read(rom_names[0])
            else:
                with open(self.path, "rb") as f:
                    raw = f.read()

        self.rom = normalize_n64_rom(raw)
        self.title = self.rom[0x20:0x34].decode("latin1", "replace").strip("\x00 ")
        self.game_id = self.rom[0x3B:0x3F].decode("latin1", "replace")
        self.crc1, self.crc2 = struct.unpack(">II", self.rom[0x10:0x18])
        det = detect_aki_file_table(self.rom)
        if det is None:
            raise ValueError(f"Not a recognized AKI N64 ROM: {self.path or self.title}")
        self.table_off, self.count, self.base, self.engine = det
        # Parse offset table once
        self._entries = struct.unpack_from(f">{self.count}I", self.rom, self.table_off)
        self._cache: Dict[int, bytes] = {}

    def raw_span(self, fid: int) -> Tuple[int, int, bool]:
        """Return (rom_start, rom_end, is_compressed) for 1-based file ID fid (matching romtable.py)."""
        if fid < 1 or fid >= self.count:
            return 0, 0, False
        e0 = self._entries[fid - 1]
        e1 = self._entries[fid]
        comp = bool(e0 & 1)
        s0 = self.base + (e0 & 0xFFFFFFFE)
        s1 = self.base + (e1 & 0xFFFFFFFE)
        if s1 < s0 or s1 > len(self.rom):
            return s0, s0, comp
        return s0, s1, comp

    def file(self, fid: int) -> bytes:
        if fid in self._cache:
            return self._cache[fid]
        s0, s1, comp = self.raw_span(fid)
        if s1 <= s0:
            return b""
        raw = self.rom[s0:s1]
        if comp:
            dn = struct.unpack_from(">I", raw, 0)[0] if len(raw) >= 4 else 0
            data = raw if dn > 0x400000 else aki_lzss_decompress(raw)
        else:
            data = raw
        self._cache[fid] = data
        return data

    def raw_bytes(self, fid: int) -> bytes:
        s0, s1, _ = self.raw_span(fid)
        return self.rom[s0:s1] if s1 > s0 else b""

    def main_slice(self, vaddr: int, length: int) -> bytes:
        off = vaddr - 0x80000400 + 0x1000
        if off < 0 or off + length > len(self.rom):
            return b""
        return self.rom[off : off + length]


# ================================================================================================
# Roster & Arena readers for No Mercy / NMPlus V3 / WM2000 ROM Hacks
# ================================================================================================

@dataclass
class RomWrestler:
    ordinal: int
    roster_id: int
    name: str
    short_name: str
    nick: str
    weight: int
    height: int
    music: int
    video: int
    looks: List[List[int]]             # 4 x 38 (for NM/NM+) or empty for WM2K
    moves_file: int
    abilities_file: int
    moveset: Optional[bytes] = None    # 216 bytes for NM/NM+
    photo_bin: Optional[bytes] = None  # 2080 bytes CI4
    modified_vs_stock: bool = True
    based_on: str = "the_rock"
    engine: str = "nomercy"
    wm2k_looks: List[bytes] = field(default_factory=list)


# Exact APP_TO_LOOKS mapping from tools/handlers/handlers/nomercy/game.py
_LOOK_OFFSETS = [
    0x00, 0x01, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0F, 0x12,
    0x13, 0x15, 0x18, 0x1B, 0x1E, 0x1F, 0x21, 0x22, 0x24, 0x25, 0x27, 0x28, 0x2A, 0x2B,
    0x2D, 0x2E, 0x30, 0x31, 0x32, 0x33, 0x36, 0x37, 0x39, 0x3C,
]
_APP_TO_LOOKS = {
    0x00: 0x00, 0x01: 0x01, 0x02: 0x03, 0x03: 0x04, 0x04: 0x05, 0x05: 0x06, 0x06: 0x07,
    0x07: 0x08, 0x08: 0x09, 0x09: 0x0A, 0x0A: 0x0B, 0x1C: 0x0C, 0x1D: 0x0F, 0x1E: 0x12,
    0x1F: 0x13, 0x20: 0x15, 0x21: 0x18, 0x22: 0x1B, 0x0C: 0x1E, 0x0D: 0x1F, 0x11: 0x21,
    0x12: 0x22, 0x13: 0x24, 0x14: 0x25, 0x0F: 0x27, 0x10: 0x28, 0x15: 0x2A, 0x16: 0x2B,
    0x17: 0x2D, 0x18: 0x2E, 0x19: 0x30, 0x1A: 0x31, 0x1B: 0x32, 0x0E: 0x33, 0x23: 0x36,
    0x24: 0x37, 0x0B: 0x39, 0x25: 0x3C,
}
_LOOKS_TO_APP = {v: k for k, v in _APP_TO_LOOKS.items()}


def _nm_looks_of_app(app: bytes) -> List[int]:
    if len(app) < 0x26:
        return [0] * 38
    return [app[_LOOKS_TO_APP[o]] for o in _LOOK_OFFSETS]


def _read_nm_names(names_blob: bytes, entry: int) -> Tuple[str, str, str]:
    out = []
    for k in range(3):
        pos = 2 * (entry + k)
        if pos + 2 > len(names_blob):
            out.append("")
            continue
        o = struct.unpack_from(">H", names_blob, pos)[0]
        if o >= len(names_blob):
            out.append("")
            continue
        end = names_blob.find(b"\x00", o)
        if end < 0:
            end = min(len(names_blob), o + 32)
        s = names_blob[o:end].decode("latin1", "replace").strip()
        # Strip AKI formatting control chars if any
        s = "".join(ch for ch in s if 32 <= ord(ch) < 127).strip()
        out.append(s)
    return out[0], out[1], out[2]


def _find_nm_roster_table_vaddr(ar: AkiRom) -> Optional[Tuple[int, int]]:
    """Locate No Mercy or NMPlus V3 roster table in main segment.

    Returns (table_rom_offset, mode) where mode==0 is stock pointer-table (4x u32 ptrs/ord)
    and mode==1 is inline 0x14-byte costume structs (4x 0x14 bytes/ord).
    """
    rom = ar.rom
    # 1. Stock No Mercy ROSTER_TABLE at VRAM 0x80047124 -> ROM 0x47D24 (Rev 1) or near 0x47C94 (v1.0)
    # Check pointer table pattern: 4 consecutive valid 0x800xxxxx pointers stepping by 0x14
    for vaddr in (0x80047124, 0x80047094, 0x800471B4):
        off = vaddr - 0x80000400 + 0x1000
        if off + 32 <= len(rom):
            p0, p1, p2, p3 = struct.unpack_from(">IIII", rom, off + 16)  # ordinal 1
            if 0x80000400 <= p0 < 0x80500000 and p1 == p0 + 0x14 and p2 == p1 + 0x14 and p3 == p2 + 0x14:
                return off, 0
    # 2. Scan main segment (0x1000..0x80000) for pointer table stepping by 0x14
    for off in range(0x30000, min(len(rom) - 64, 0x90000), 4):
        p0, p1, p2, p3 = struct.unpack_from(">IIII", rom, off)
        if 0x80000400 <= p0 < 0x80600000 and p1 == p0 + 0x14 and p2 == p1 + 0x14 and p3 == p2 + 0x14:
            # Verify next ordinal also steps by 0x14
            q0, q1 = struct.unpack_from(">II", rom, off + 16)
            if 0x80000400 <= q0 < 0x80600000 and q1 == q0 + 0x14:
                return off - 16, 0  # back up to ordinal 0
    # 3. NMPlus V3 inline costume structs (id=0x0001, ord=0x0001 at start of struct!)
    # Search for 0001 0001 ?? ?? ?? 00 ?? ?? (4 times with stride 0x14)
    for m in re.finditer(rb"\x00\x01\x00\x01", rom[: min(len(rom), 0x600000)]):
        off = m.start()
        if off + 0xA0 > len(rom):
            continue
        # Check costume 1..3 share id=0x0001, ord=0x0001 and next ord has ord=0x0002
        if (
            rom[off + 0x14 : off + 0x18] == b"\x00\x01\x00\x01"
            and rom[off + 0x28 : off + 0x2C] == b"\x00\x01\x00\x01"
            and rom[off + 0x3C : off + 0x40] == b"\x00\x01\x00\x01"
            and struct.unpack_from(">H", rom, off + 0x52)[0] == 2
        ):
            return off - 0x50, 1
    return None


def extract_nm_rom_wrestlers(
    ar: AkiRom,
    stock_ar: Optional[AkiRom] = None,
) -> List[RomWrestler]:
    """Extract all wrestlers from a No Mercy or No Mercy Plus V3 ROM hack."""
    from .nm_save import STOCK_ORDINAL_SLUGS

    app_blob = ar.file(1)
    names_blob = ar.file(2)
    stock_names_blob = stock_ar.file(2) if stock_ar else b""
    stock_app_blob = stock_ar.file(1) if stock_ar else b""

    tbl = _find_nm_roster_table_vaddr(ar)
    if tbl is None:
        return []
    tbl_off, mode = tbl

    # Auto-detect portrait (32B pal, 2056B pic) run: stock No Mercy is 0x4AAD, NMPlus V3 shifts (e.g. 0x4CB8)
    photo_pal0 = 0x4AAD
    if not (photo_pal0 + 3 < ar.count and len(ar.file(photo_pal0)) == 32 and len(ar.file(photo_pal0 + 1)) == 2056):
        best_run = (0, 0)
        fid = 0x4800
        lim = min(ar.count - 2, 0x6000)
        while fid < lim:
            if len(ar.file(fid)) == 32 and len(ar.file(fid + 1)) == 2056:
                start = fid
                while fid + 1 < lim and len(ar.file(fid)) == 32 and len(ar.file(fid + 1)) == 2056:
                    fid += 2
                cnt = (fid - start) // 2
                if cnt > best_run[0]:
                    best_run = (cnt, start)
            else:
                fid += 1
        if best_run[0] >= 10:
            photo_pal0 = best_run[1]
    photo_pic0 = photo_pal0 + 1
    out: List[RomWrestler] = []
    max_ord = 110 if ar.engine == "nmplus_v3" else 68

    for ord_i in range(1, max_ord):
        cs_structs = []
        valid = True
        for c in range(4):
            if mode == 0:
                ptr_off = tbl_off + 16 * ord_i + 4 * c
                if ptr_off + 4 > len(ar.rom):
                    valid = False
                    break
                ptr = struct.unpack_from(">I", ar.rom, ptr_off)[0]
                if ptr < 0x80000400 or ptr > 0x80600000:
                    valid = False
                    break
                soff = ptr - 0x80000400 + 0x1000
            else:
                soff = tbl_off + 0x50 * ord_i + 0x14 * c
            if soff < 0 or soff + 0x14 > len(ar.rom):
                valid = False
                break
            fields = struct.unpack_from(">HHBBBBHHHHHH", ar.rom, soff)
            if fields[0] == 0 and fields[1] == 0:
                valid = False
                break
            cs_structs.append(fields)

        if not valid or len(cs_structs) < 4:
            if ord_i > 64:
                break
            continue

        c0 = cs_structs[0]
        rid, _ord, music, video, height, _sp6, weight, moves_f, abil_f, app_idx, name_idx, _sp12 = c0
        # Stop on sentinel/garbage entries past stock roster
        if ord_i > 64 and (_ord != ord_i or rid == 0 or rid > 0x2000):
            break

        name, short_name, nick = _read_nm_names(names_blob, name_idx)
        if not name and not short_name:
            continue

        looks_4 = []
        for s in cs_structs:
            ai = s[9]
            app_entry = app_blob[0x26 * ai : 0x26 * ai + 0x26] if 0x26 * (ai + 1) <= len(app_blob) else bytes(0x26)
            looks_4.append(_nm_looks_of_app(app_entry))

        # Moveset (184B moves + 32B abilities = 216B)
        mv = ar.file(moves_f)[:0xB8]
        ab = ar.file(abil_f)[:0x20]
        moveset = (mv.ljust(0xB8, b"\x00") + ab.ljust(0x20, b"\x00")) if (mv or ab) else None

        # Photo (from looks[0][37] = photo index; note photo 0 IS valid in NMPlus V3!)
        photo_bin = None
        p_idx = looks_4[0][37] if looks_4 and len(looks_4[0]) == 38 else -1
        if p_idx >= 0 and photo_pic0 + 2 * p_idx < ar.count:
            pal = ar.file(photo_pal0 + 2 * p_idx)
            pic = ar.file(photo_pic0 + 2 * p_idx)
            if len(pal) >= 32 and len(pic) >= 2056:
                photo_bin = pal[:32] + pic[8:2056]

        # Check whether this wrestler actually differs from stock No Mercy
        modified = True
        _, stock_nm, slug = STOCK_ORDINAL_SLUGS.get(ord_i, (0, "", "the_rock"))
        if stock_ar is not None and ord_i <= 64 and stock_names_blob:
            st_name, _, _ = _read_nm_names(stock_names_blob, name_idx)
            st_app = stock_app_blob[0x26 * app_idx : 0x26 * app_idx + 0x26]
            cur_app = app_blob[0x26 * app_idx : 0x26 * app_idx + 0x26]
            st_mv = stock_ar.file(moves_f)[:0xB8] if moves_f < stock_ar.count else b""
            if name == st_name and cur_app == st_app and mv == st_mv:
                modified = False

        out.append(RomWrestler(
            ordinal=ord_i,
            roster_id=rid,
            name=name,
            short_name=short_name or name[:10],
            nick=nick,
            weight=weight,
            height=height,
            music=music,
            video=video,
            looks=looks_4,
            moves_file=moves_f,
            abilities_file=abil_f,
            moveset=moveset,
            photo_bin=photo_bin,
            modified_vs_stock=modified,
            based_on=slug,
            engine=ar.engine,
        ))
    return out


def _wm_split_names(raw: str) -> Tuple[str, str]:
    """Exact replica of ri_wmroster.cpp wm_names()."""
    full = re.sub(r"\{[^}]*\}", "", raw).replace("<", "").replace(">", "").strip()
    parts = [a or b for a, b in re.findall(r"\{([^}]*)\}|<([^>]*)>", raw)]
    short = "".join(parts).strip() or full
    full = " ".join("".join(c if 32 <= ord(c) < 127 else " " for c in full).split())
    short = " ".join("".join(c if 32 <= ord(c) < 127 else " " for c in short).split())
    return full, short


def extract_wm2k_rom_wrestlers(
    ar: AkiRom,
    stock_wm_ar: Optional[AkiRom] = None,
) -> List[RomWrestler]:
    """Extract all wrestlers from a WM2000 ROM hack (byte-exact with ri_wmroster.cpp)."""
    rom = ar.rom
    roster_off = 0x800411B0 - 0x80000400 + 0x1000  # 0x41DB0
    if roster_off + 0x4C * 4 > len(rom):
        return []

    def _read_rec(buf: bytes, idx: int) -> Optional[Tuple[str, str, int, int, int, int, int, int, int, int, List[bytes]]]:
        ptr = struct.unpack_from(">I", buf, roster_off + idx * 4)[0]
        if not (0x80000400 <= ptr < 0x80144AA0):
            return None
        soff = ptr - 0x80000400 + 0x1000
        if soff + 0x24 > len(buf):
            return None
        p_name = struct.unpack_from(">I", buf, soff)[0]
        if not (0x80000400 <= p_name < 0x80144AA0):
            return None
        noff = p_name - 0x80000400 + 0x1000
        end = buf.find(b"\x00", noff, min(len(buf), noff + 64))
        if end <= noff:
            return None
        raw_name = buf[noff:end].decode("latin1", "replace")
        full, short = _wm_split_names(raw_name)
        rid, ord_v, height, weight, moves_f, abil_f = struct.unpack_from(">HHHHHH", buf, soff + 4)
        music, video = buf[soff + 16], buf[soff + 17]
        wm_looks: List[bytes] = []
        for c in range(4):
            lp = struct.unpack_from(">I", buf, soff + 0x14 + 4 * c)[0]
            if 0x80000400 <= lp < 0x80144AA0:
                lo = lp - 0x80000400 + 0x1000
                wm_looks.append(buf[lo : lo + 0x24])
            else:
                wm_looks.append(bytes(0x24))
        return full, short, rid, ord_v, height, weight, moves_f, abil_f, music, video, wm_looks

    out: List[RomWrestler] = []
    for idx in range(1, 0x4B):
        rec = _read_rec(rom, idx)
        if rec is None:
            continue
        full, short, rid, ord_v, height, weight, moves_f, abil_f, music, video, wm_looks = rec
        up = full.upper().strip()
        if not up or up.startswith("ORIGINAL ") or up in ("EMPTY", "DUMMY"):
            continue
        # Skip blank WM2000 CAW edit slots (0x0C01..0x0C10) that have no moveset file assigned.
        if rid >= 0x0C01 and moves_f == 0:
            continue
        modified = True
        if stock_wm_ar is not None:
            st = _read_rec(stock_wm_ar.rom, idx)
            if st is not None and st[0] == full and st[10] == wm_looks and st[6] == moves_f:
                modified = False
        out.append(RomWrestler(
            ordinal=idx,
            roster_id=rid,
            name=full,
            short_name=short[:10],
            nick="",
            weight=weight,
            height=height,
            music=music,
            video=video,
            looks=[],
            moves_file=moves_f,
            abilities_file=abil_f,
            moveset=None,
            photo_bin=None,
            modified_vs_stock=modified,
            based_on="the_rock",
            engine="wm2000",
            wm2k_looks=wm_looks,
        ))
    return out


# ================================================================================================
# Universal No Mercy / No Mercy Plus V3 ROM-hack arena extractor
# ================================================================================================

# Stock No Mercy Rev 1 per-venue ring apron palette table addresses (8 x u16 per venue, 0x800507D4[v]).
_NM_REV1_APRON_ADDRS = [
    0x80050360, 0x800503B4, 0x80050400, 0x80050454, 0x800504B0,
    0x8005050C, 0x80050558, 0x800505A4, 0x800505E8, 0x8005063C,
]
# Stock No Mercy venue -> AKI string table (file 0x0002) index mapping.
_NM_VENUE_STR_IDX = [330, 336, 333, 339, 342, 345, 348, 351, 354, 357]
_NM_STOCK_VENUE_NAMES = [
    "RAW IS WAR", "SMACKDOWN", "SUNDAY NIGHT HEAT", "KING OF THE RING",
    "SUMMERSLAM", "SURVIVOR SERIES", "ROYAL RUMBLE", "WRESTLEMANIA",
    "BACKLASH", "ARMAGEDDON",
]

# Reserved 15-bit virtual ID range for scoped per-arena extended ROM-hack files (native_files.cpp).
ARENA_EXT_FILE0 = 0x7D80
ARENA_EXT_FILE_END = 0x7F80


@dataclass
class RomArena:
    venue: int
    name: str
    based_on: int
    stage_meshes: List[int] = field(default_factory=list)
    stage_pals: List[int] = field(default_factory=list)
    part_overrides: List[Tuple[int, int, bool]] = field(default_factory=list)
    ext_files: Dict[int, bytes] = field(default_factory=dict)
    preview_tex_pairs: List[Tuple[bytes, bytes]] = field(default_factory=list)


def _read_aki_strtab(blob: bytes) -> List[str]:
    if len(blob) < 4:
        return []
    first_off = struct.unpack_from(">H", blob, 0)[0]
    if first_off < 2 or first_off >= len(blob):
        return []
    n = first_off // 2
    out: List[str] = []
    for i in range(n):
        off = struct.unpack_from(">H", blob, 2 * i)[0]
        if off >= len(blob):
            out.append("")
            continue
        end = blob.find(b"\x00", off)
        if end < 0:
            end = len(blob)
        out.append(blob[off:end].decode("latin1", "replace").strip())
    return out


def _find_nm_arena_block(rom: bytes) -> Optional[Tuple[int, int]]:
    """Locate No Mercy's arena data block (0x80050000..0x80052900) via the rope UV signature 10 1F 10 1F.
    Returns (rom_block_off, n64_va_base) where n64_va_base is 0x80050000 (Rev 1) or 0x800500A0 (v1.0/NMPlus)."""
    # Rope UV table sits at +0x2850 from arena block base (Rev 1: 0x50C00+0x2850=0x53450, v1.0: 0x50CA0+0x2850=0x534F0).
    sig = b"\x10\x1f\x10\x1f"
    pos = rom.find(sig, 0x52000, min(len(rom), 0x56000))
    while pos != -1:
        blk = pos - 0x2850
        if blk >= 0x40000 and blk + 0x2900 <= len(rom):
            # Confirm nearby rope color entries look plausible (0..8)
            rbytes = rom[pos + 4 : pos + 14]
            if all(b <= 8 for b in rbytes):
                # Rev 1 puts 0x80050000 at 0x50C00; v1.0 / NMPlus V3 puts 0x800500A0 at 0x50CA0
                va0 = 0x800500A0 if blk >= 0x50C80 else 0x80050000
                return blk, va0
        pos = rom.find(sig, pos + 1, min(len(rom), 0x56000))
    return None


def extract_nm_rom_arenas(
    ar: AkiRom,
    stock_nm: Optional[AkiRom] = None,
    mod_label: str = "",
) -> List[RomArena]:
    """Universally extract custom arenas from No Mercy & No Mercy Plus V3 ROM hacks."""
    if ar.engine not in ("nomercy", "nmplus_v3"):
        return []
    rom = ar.rom
    det = _find_nm_arena_block(rom)
    if det is None:
        return []
    blk_off, va0 = det
    e_blk = rom[blk_off : blk_off + 0x2900]

    # Stock reference block (Rev 1 or v1.0)
    s_blk = b""
    s_va0 = 0x80050000
    if stock_nm is not None:
        sdet = _find_nm_arena_block(stock_nm.rom)
        if sdet is not None:
            s_blk = stock_nm.rom[sdet[0] : sdet[0] + 0x2900]
            s_va0 = sdet[1]

    # Detect NMPlus V3 expansion segment (0x80400FF0 -> ROM 0x1BD1D0)
    exp_rom_off = 0x1BD1D0
    exp_va0 = 0x80400FF0
    has_exp = (ar.engine == "nmplus_v3") and (len(rom) > exp_rom_off + 0x80000)

    def va_to_rom(va: int) -> Optional[int]:
        if va0 <= va < va0 + 0x2900:
            return blk_off + (va - va0)
        if has_exp and exp_va0 <= va < exp_va0 + 0xA0000:
            off = exp_rom_off + (va - exp_va0)
            if off < len(rom):
                return off
        return None

    def read_u16_rom(off: int) -> int:
        return struct.unpack_from(">H", rom, off)[0] if 0 <= off <= len(rom) - 2 else 0

    def read_u16_list_va(va: int, n: int) -> List[int]:
        off = va_to_rom(va)
        if off is None or off + 2 * n > len(rom):
            return []
        return list(struct.unpack_from(f">{n}H", rom, off))

    # Locate optional NMPlus V3 named arena tables dynamically by ASCII marker
    nmplus_stands_off: Optional[int] = None
    nmplus_stands_count: int = 0
    nmplus_aprons_off: Optional[int] = None
    if has_exp:
        scan_win = rom[exp_rom_off : exp_rom_off + 0x8000]
        p_sh = scan_win.find(b"ARENA SHAPES")
        if p_sh >= 0:
            # Table starts at next 16-byte boundary after marker, ends at "END ARENA SHAPES"
            st_rel = (p_sh + 16) & ~0xF
            nmplus_stands_off = exp_rom_off + st_rel
            p_sh_end = scan_win.find(b"END ARENA SHAPES", st_rel)
            if p_sh_end > st_rel:
                nmplus_stands_count = (p_sh_end - st_rel) // 0x60
            else:
                nmplus_stands_count = 8
        p_ap = scan_win.find(b"RING APRON TEXTU")
        if p_ap >= 0:
            # 16-byte marker + optional zero padding -> entries, stride 0x20
            cand = exp_rom_off + ((p_ap + 16) & ~0xF)
            while cand + 16 <= len(rom) and rom[cand : cand + 16] == b"\x00" * 16:
                cand += 16
            nmplus_aprons_off = cand

    # Read venue names from ROM's AKI string table (file 0x0002)
    strtab = _read_aki_strtab(ar.file(2))
    raw_names: List[str] = []
    for v in range(10):
        idx = _NM_VENUE_STR_IDX[v]
        nm = strtab[idx] if idx < len(strtab) else ""
        nm = nm.strip() if nm else _NM_STOCK_VENUE_NAMES[v]
        raw_names.append(nm)

    # Helper to test if a ROM file differs from stock No Mercy
    def file_modified(fid: int) -> bool:
        if fid == 0:
            return False
        if fid >= 0x1000:
            return len(ar.file(fid)) > 0
        if stock_nm is None:
            return True
        return ar.file(fid) != stock_nm.file(fid)

    # Helper to detect blank/dummy placeholder meshes (all-zero vertex coords, e.g. NMPlus V3 0x5405)
    def is_blank_mesh(fid: int) -> bool:
        if fid == 0:
            return True
        b = ar.file(fid)
        if len(b) < 40:
            return True
        if len(b) <= 64 and b[8:-6].count(0) >= len(b) - 16:
            return True
        return False

    # First pass: inspect all 10 venues to identify genuinely built custom venues
    built_venues: List[dict] = []
    for v in range(10):
        set_m_va = struct.unpack_from(">I", e_blk, 0x7FC + 4 * v)[0]
        set_p_va = struct.unpack_from(">I", e_blk, 0x824 + 4 * v)[0]
        set_cnt = struct.unpack_from(">H", e_blk, 0x84C + 2 * v)[0]
        if set_cnt > 64:
            set_cnt = 15
        stage_m = read_u16_list_va(set_m_va, set_cnt) if set_cnt > 0 else []
        stage_p = read_u16_list_va(set_p_va, set_cnt) if set_cnt > 0 else []

        # Stands (15 meshes + 15 palettes)
        if nmplus_stands_off is not None and v < nmplus_stands_count and nmplus_stands_off + (v + 1) * 0x60 <= len(rom):
            st_off = nmplus_stands_off + v * 0x60
            stands_m = list(struct.unpack_from(">15H", rom, st_off))
            stands_p = list(struct.unpack_from(">15H", rom, st_off + 0x30))
        elif nmplus_stands_off is not None:
            # Beyond END ARENA SHAPES in NMPlus V3: stock stands (unmodified)
            stands_m = list(struct.unpack_from(">15H", s_blk, 0x0F8)) if s_blk else []
            stands_p = list(struct.unpack_from(">15H", s_blk, 0x118)) if s_blk else []
        else:
            stands_m = list(struct.unpack_from(">15H", e_blk, 0x0F8))
            stands_p = list(struct.unpack_from(">15H", e_blk, 0x118))

        # Ring aprons (8 palettes)
        if nmplus_aprons_off is not None and nmplus_aprons_off + (v + 1) * 0x20 <= len(rom):
            apron_p = list(struct.unpack_from(">8H", rom, nmplus_aprons_off + v * 0x20))
        else:
            ap_va = struct.unpack_from(">I", e_blk, 0x7D4 + 4 * v)[0]
            apron_p = read_u16_list_va(ap_va, 8)

        # Evaluate whether this venue is genuinely custom vs unbuilt placeholder / unmodified stock
        real_stage_m = [m for m in stage_m if not is_blank_mesh(m)]
        stage_has_custom = len(real_stage_m) >= 3 and (
            any(file_modified(m) for m in real_stage_m) or
            any(file_modified(p) for m, p in zip(stage_m, stage_p) if not is_blank_mesh(m))
        )
        stock_stands_m = list(struct.unpack_from(">15H", s_blk, 0x0F8)) if s_blk else []
        stock_stands_p = list(struct.unpack_from(">15H", s_blk, 0x118)) if s_blk else []
        stands_has_custom = (
            (stands_m != stock_stands_m and any(m >= 0x1000 or file_modified(m) for m in stands_m)) or
            (stands_p != stock_stands_p and any(p >= 0x1000 or file_modified(p) for p in stands_p if p != 0x5403))
        )

        # Skip unbuilt placeholder venues (like NMPlus V3 v=3..9 with <=2 real stage meshes & stock stands)
        if not stage_has_custom and not stands_has_custom:
            continue

        # Also check if stock stage was completely unmodified (plain No Mercy ROM hack with only 1-2 edited venues)
        if s_blk and not stands_has_custom:
            sm_va = struct.unpack_from(">I", s_blk, 0x7FC + 4 * v)[0]
            sp_va = struct.unpack_from(">I", s_blk, 0x824 + 4 * v)[0]
            scnt = struct.unpack_from(">H", s_blk, 0x84C + 2 * v)[0]
            s_sm = list(struct.unpack_from(f">{scnt}H", s_blk, sm_va - s_va0)) if (s_va0 <= sm_va < s_va0 + 0x2800) else []
            s_sp = list(struct.unpack_from(f">{scnt}H", s_blk, sp_va - s_va0)) if (s_va0 <= sp_va < s_va0 + 0x2800) else []
            if stage_m == s_sm and stage_p == s_sp and not any(file_modified(m) for m in stage_m) and not any(file_modified(p) for p in stage_p):
                continue

        built_venues.append({
            "venue": v,
            "stage_m": stage_m,
            "stage_p": stage_p,
            "stands_m": stands_m,
            "stands_p": stands_p,
            "apron_p": apron_p,
        })

    if not built_venues:
        return []

    # Check if multiple built venues share the same string-table name (common in beta ROM hacks)
    name_counts: Dict[str, int] = {}
    for bv in built_venues:
        nm = raw_names[bv["venue"]].upper()
        name_counts[nm] = name_counts.get(nm, 0) + 1

    # Detect clean mod prefix (e.g., "ECW" from "ECW Born to be Wired...")
    mod_prefix = ""
    if mod_label:
        tok = re.split(r"[\s_\-]+", mod_label.strip())[0]
        if 2 <= len(tok) <= 8:
            mod_prefix = tok.upper()
    has_elks_marker = has_exp and (b"ELKS LODGE" in rom[exp_rom_off : exp_rom_off + 0x90000])

    out: List[RomArena] = []
    for idx_in_built, bv in enumerate(built_venues):
        v = bv["venue"]
        nm = raw_names[v]
        if name_counts.get(nm.upper(), 0) > 1:
            # Disambiguate duplicate generic names cleanly
            if v == 0 and mod_prefix:
                nm = f"{mod_prefix} Arena"
            elif v == 2 and has_elks_marker:
                nm = "Elks Lodge"
            else:
                nm = f"{nm.title()} {v + 1}"
        else:
            # Keep crisp casing
            if nm.isupper() and len(nm) > 5:
                nm = nm.title()

        # Per-arena extended file ID remapper into dedicated 0x7D80..0x7F7F range
        next_ext = ARENA_EXT_FILE0
        mesh_map: Dict[int, int] = {}
        pal_map: Dict[int, int] = {}
        ext_files: Dict[int, bytes] = {}

        def remap_mesh(fid: int) -> int:
            nonlocal next_ext
            if fid < 0x1000:
                return fid
            if fid in mesh_map:
                return mesh_map[fid]
            b = ar.file(fid)
            if len(b) < 40 or next_ext >= ARENA_EXT_FILE_END:
                return 0
            nid = next_ext
            next_ext += 1
            mesh_map[fid] = nid
            ext_files[nid] = b
            return nid

        def remap_pal(fid: int) -> int:
            nonlocal next_ext
            if fid == 0:
                return 0
            if fid < 0x1000:
                return fid
            if fid in pal_map:
                return pal_map[fid]
            pb = ar.file(fid)
            tb = ar.file(fid + 1)
            # Valid AKI palette is 32 bytes (CI4) or 512 bytes (CI8), followed by pixel file fid+1
            if len(pb) not in (32, 512) or len(tb) < 16 or next_ext + 1 >= ARENA_EXT_FILE_END:
                return 0
            nid = next_ext
            next_ext += 2
            pal_map[fid] = nid
            ext_files[nid] = pb
            ext_files[nid + 1] = tb
            return nid

        # Remap stage set (skip blank placeholder meshes paired with bad palettes)
        remapped_sm: List[int] = []
        remapped_sp: List[int] = []
        for m, p in zip(bv["stage_m"], bv["stage_p"]):
            if m == 0:
                remapped_sm.append(0)
                remapped_sp.append(0)
                continue
            rm = remap_mesh(m)
            rp = remap_pal(p)
            if rm == 0 or (p != 0 and rp == 0):
                # Skip mistyped non-palette (e.g. blank mesh 0x5405 placed in a palette slot)
                remapped_sm.append(0)
                remapped_sp.append(0)
            else:
                remapped_sm.append(rm)
                remapped_sp.append(rp)

        part_ovrs: List[Tuple[int, int, bool]] = []

        # 1. Stands meshes (0x800500F8..0x80050114) & palettes (0x80050118..0x80050134)
        for k in range(min(15, len(bv["stands_m"]))):
            rm = remap_mesh(bv["stands_m"][k])
            rp = remap_pal(bv["stands_p"][k]) if k < len(bv["stands_p"]) else 0
            if rm != 0 and rp != 0:
                part_ovrs.append((0x800500F8 + 2 * k, rm, False))
                part_ovrs.append((0x80050118 + 2 * k, rp, False))
            else:
                part_ovrs.append((0x800500F8 + 2 * k, 0, False))

        # 2. Far crowd meshes (0x80050138..0x8005013E), palettes (0x80050140..0x80050146) & count (0x800501B0+v)
        if s_blk:
            fc_m = list(struct.unpack_from(">4H", e_blk, 0x138))
            fc_p = list(struct.unpack_from(">4H", e_blk, 0x140))
            st_fc_m = list(struct.unpack_from(">4H", s_blk, 0x138))
            st_fc_p = list(struct.unpack_from(">4H", s_blk, 0x140))
            if fc_m != st_fc_m or fc_p != st_fc_p:
                for k in range(4):
                    rm = remap_mesh(fc_m[k])
                    rp = remap_pal(fc_p[k])
                    if rm != 0 and rp != 0:
                        part_ovrs.append((0x80050138 + 2 * k, rm, False))
                        part_ovrs.append((0x80050140 + 2 * k, rp, False))
            fc_cnt = e_blk[0x1B0 + v]
            if fc_cnt != s_blk[0x1B0 + v] and fc_cnt <= 4:
                part_ovrs.append((0x800501B0 + v, fc_cnt, True))

            # 3. Near crowd row 0 & row 1 meshes if modified
            for off in (0x1BC, 0x1BE, 0x1C0, 0x1DC, 0x1DE, 0x1E0, 0x1E2, 0x1E4, 0x1E6, 0x1E8, 0x1EA, 0x1EC):
                ev = struct.unpack_from(">H", e_blk, off)[0]
                sv = struct.unpack_from(">H", s_blk, off)[0]
                if ev != sv:
                    rm = remap_mesh(ev)
                    part_ovrs.append((0x80050000 + off, rm, False))

            # 4. Light truss meshes (0x800507C4..0x800507D2) if modified
            for k in range(8):
                off = 0x7C4 + 2 * k
                ev = struct.unpack_from(">H", e_blk, off)[0]
                sv = struct.unpack_from(">H", s_blk, off)[0]
                if ev != sv:
                    rm = remap_mesh(ev) if ev != 0 else 0
                    part_ovrs.append((0x80050000 + off, rm, False))

            # 5. Announce table palette (0x800500F4) if modified
            ev_t = struct.unpack_from(">H", e_blk, 0x0F4)[0]
            sv_t = struct.unpack_from(">H", s_blk, 0x0F4)[0]
            if ev_t != sv_t:
                rp = remap_pal(ev_t)
                if rp:
                    part_ovrs.append((0x800500F4, rp, False))

            # 6. Per-venue ring apron palettes (written to stock Rev 1 apron table for venue v)
            ap_base = _NM_REV1_APRON_ADDRS[v]
            for k in range(min(8, len(bv["apron_p"]))):
                rp = remap_pal(bv["apron_p"][k])
                if rp:
                    part_ovrs.append((ap_base + 2 * k, rp, False))

            # 7. Per-venue ring rope color index (0x80052854 + v)
            rope_v = e_blk[0x2854 + v]
            if rope_v != s_blk[0x2854 + v] and rope_v <= 8:
                part_ovrs.append((0x80052854 + v, rope_v, True))

        # Collect 2-3 representative (pal, pix) texture pairs for preview.png generation
        prev_pairs: List[Tuple[bytes, bytes]] = []
        seen_p = set()
        for p in list(bv["apron_p"][:2]) + list(bv["stage_p"]) + list(bv["stands_p"][:4]):
            if p == 0 or p in seen_p or p == 0x5403:
                continue
            seen_p.add(p)
            pb, tb = ar.file(p), ar.file(p + 1)
            if len(pb) == 32 and len(tb) >= 64:
                prev_pairs.append((pb, tb))
                if len(prev_pairs) >= 4:
                    break

        out.append(RomArena(
            venue=v,
            name=nm,
            based_on=v,
            stage_meshes=remapped_sm,
            stage_pals=remapped_sp,
            part_overrides=part_ovrs,
            ext_files=ext_files,
            preview_tex_pairs=prev_pairs,
        ))

    return out
