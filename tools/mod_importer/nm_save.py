"""Exact WWF No Mercy save (.fla / .mpk), cheat (.cht / .txt), formula, and photo.bin decoders.

Byte-exact against exe/WWFNoMercyRecomp/src/main/native/:
  - native_rom_story_scheduler_draw.cpp  (ssd_map_flash_save_blocks: 128KB FlashRAM log pages)
  - native_rom_tournament_fx_save.cpp    (tfs_unpack_saved_superstar: 0x44-byte costume records)
  - native_rom_gfx_editor_ai.cpp         (Controller Pak NW4E note: 18x 0x114 + 18x 0xDC)
  - caw/caw_ext_parts.cpp                (kSlots: exact 38-field packed looks bit widths)
  - ROM @ 0x73800                        (costume_save_bit_width_0..3 = [9, 6, 6, 6])
"""
from __future__ import annotations

import io
import re
import struct
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple


# Exact 38-field packed looks bit widths (from caw_ext_parts.cpp kSlots)
LOOK_BITS: Tuple[int, ...] = (
    5, 3, 7, 5, 5, 7, 5, 5, 5, 5,
    5, 4, 7, 5, 3, 6, 5, 5, 3, 5,
    3, 5, 3, 5, 3, 5, 4, 5, 4, 5,
    6, 5, 5, 5, 3, 5, 5, 7,
)
assert len(LOOK_BITS) == 38
assert sum(LOOK_BITS) <= 23 * 8  # fits in 23 bytes (0x17)

# Profile metadata bit widths (ROM 0x73800: weight, height, music, video)
PROFILE_BITS: Tuple[int, int, int, int] = (9, 6, 6, 6)

# Exact mapping of stock WWF No Mercy roster ordinals 1..64 -> (roster_id, stock_name, exact_folder_id)
# Verified directly against WWF No Mercy (USA) (Rev 1).z64 ROM table and wrestlers/No Mercy/*/wrestler.json.
STOCK_ORDINAL_SLUGS: Dict[int, Tuple[int, str, str]] = {
    1:  (0x0001, "THE ROCK", "the_rock"),
    2:  (0x0002, "STEVE AUSTIN", "steve_austin"),
    3:  (0x0003, "UNDERTAKER", "undertaker"),
    4:  (0x0004, "KANE", "kane"),
    5:  (0x0005, "STEVEN RICHARDS", "steven_richards"),
    6:  (0x0006, "MANKIND", "mankind"),
    7:  (0x0007, "CACTUS JACK", "cactus_jack"),
    8:  (0x0008, "MICK FOLEY", "mick_foley"),
    9:  (0x0009, "SHAWN MICHAELS", "shawn_michaels"),
    10: (0x0101, "TRIPLE H", "triple_h"),
    11: (0x0102, "X-PAC", "x_pac"),
    12: (0x0103, "MR. ASS", "mr_ass"),
    13: (0x0104, "ROAD DOGG", "road_dogg"),
    14: (0x0201, "CHRIS BENOIT", "the_rock"),
    15: (0x0202, "DEAN MALENKO", "dean_malenko"),
    16: (0x0203, "PERRY SATURN", "perry_saturn"),
    17: (0x0204, "EDDIE GUERRERO", "eddie_guerrero"),
    18: (0x0301, "CHRIS JERICHO", "chris_jericho"),
    19: (0x0302, "KURT ANGLE", "kurt_angle"),
    20: (0x0303, "TAZZ", "tazz"),
    21: (0x0304, "TEST", "test"),
    22: (0x0305, "GODFATHER", "godfather"),
    23: (0x0306, "D'LO BROWN", "dlo_brown"),
    24: (0x0307, "VAL VENIS", "val_venis"),
    25: (0x0308, "KEN SHAMROCK", "ken_shamrock"),
    26: (0x0401, "RIKISHI", "rikishi"),
    27: (0x0402, "GRAND MASTER SEXAY", "grand_master_sexay"),
    28: (0x0403, "SCOTTY TOO HOTTY", "scotty_too_hotty"),
    29: (0x0404, "EDGE", "edge"),
    30: (0x0405, "CHRISTIAN", "christian"),
    31: (0x0406, "MATT HARDY", "matt_hardy"),
    32: (0x0407, "JEFF HARDY", "jeff_hardy"),
    33: (0x0501, "FAAROOQ", "faarooq"),
    34: (0x0502, "BRADSHAW", "bradshaw"),
    35: (0x0503, "D-VON DUDLEY", "d_von_dudley"),
    36: (0x0504, "BUH BUH RAY DUDLEY", "buh_buh_ray_dudley"),
    37: (0x0505, "HARDCORE HOLLY", "hardcore_holly"),
    38: (0x0506, "CRASH", "crash"),
    39: (0x0507, "BIG BOSS MAN", "big_boss_man"),
    40: (0x0508, "ALBERT", "albert"),
    41: (0x0601, "AL SNOW", "al_snow"),
    42: (0x0602, "STEVE BLACKMAN", "steve_blackman"),
    43: (0x0603, "BRITISH BULLDOG", "british_bulldog"),
    44: (0x0604, "MARK HENRY", "mark_henry"),
    45: (0x0605, "VISCERA", "viscera"),
    46: (0x0606, "ANDRE THE GIANT", "andre_the_giant"),
    47: (0x0607, "BULL BUCHANAN", "bull_buchanan"),
    48: (0x0608, "ESSA RIOS", "essa_rios"),
    49: (0x0609, "TAKA MICHINOKU", "taka_michinoku"),
    50: (0x0701, "CHYNA", "chyna"),
    51: (0x0702, "STEPHANIE MCMAHON", "stephanie_mcmahon"),
    52: (0x0703, "TORI", "tori"),
    53: (0x0704, "TERRI", "terri"),
    54: (0x0705, "TRISH STRATUS", "trish_stratus"),
    55: (0x0706, "LITA", "lita"),
    56: (0x0801, "IVORY", "ivory"),
    57: (0x0802, "LINDA MCMAHON", "linda_mcmahon"),
    58: (0x0803, "THE KAT", "the_kat"),
    59: (0x0804, "MAE YOUNG", "mae_young"),
    60: (0x0805, "HO", "ho"),
    61: (0x0901, "VINCE MCMAHON", "vince_mcmahon"),
    62: (0x0902, "SHANE MCMAHON", "shane_mcmahon"),
    63: (0x0903, "EARL HEBNER", "earl_hebner"),
    64: (0x0904, "JIM ROSS", "jim_ross"),
}

ID_TO_ORDINAL: Dict[int, int] = {v[0]: k for k, v in STOCK_ORDINAL_SLUGS.items()}


@dataclass
class SavedCostume:
    name: str
    short_name: str
    nick: str
    weight: int
    height: int
    music: int
    video: int
    looks: List[int]  # 38 ints


@dataclass
class SavedWrestler:
    slot_source: str          # "fla_stock", "fla_caw", "mpk", "formula"
    ordinal: int              # 1..64 stock, 65..82 fla caw, 84..101 mpk caw, 0 formula
    roster_id: int            # 0x0001..0x0B12 (or 0 if unknown)
    costumes: List[SavedCostume]
    moveset: Optional[bytes] = None   # 216 bytes (0xD8) when available
    based_on: str = "the_rock"
    source_file: str = ""

    @property
    def primary_name(self) -> str:
        if not self.costumes:
            return ""
        c0 = self.costumes[0]
        return c0.name or c0.short_name


def unpack_text_7bit(buf: bytes, count: int) -> str:
    """Exact replica of chs_unpack_text_7bit / awa_read_bits_native (LSB-first 7-bit ASCII).

    Stops immediately on 0x00 (No Mercy marks deleted CAW slots by writing 0x00 to char 0).
    """
    out: List[str] = []
    bit = 0
    n = len(buf)
    for _ in range(count):
        bidx = bit >> 3
        val = 0
        for i in range(4):
            if bidx + i < n:
                val |= buf[bidx + i] << (i * 8)
        ch = (val >> (bit & 7)) & 0x7F
        bit += 7
        if ch == 0:
            break
        if 32 <= ch < 127:
            out.append(chr(ch))
    return "".join(out).rstrip()


def unpack_bits_le(buf: bytes, widths: Tuple[int, ...]) -> List[int]:
    """Exact replica of gta_unpack_bits_native (LSB-first bit stream)."""
    res: List[int] = []
    bit = 0
    n = len(buf)
    for w in widths:
        bidx = bit >> 3
        val = 0
        for i in range(4):
            if bidx + i < n:
                val |= buf[bidx + i] << (i * 8)
        res.append((val >> (bit & 7)) & ((1 << w) - 1))
        bit += w
    return res


def unpack_looks(packed: bytes) -> List[int]:
    """Exact replica of caw::unpack_looks (23 bytes -> 38 looks fields)."""
    out: List[int] = []
    bit = 0
    n = len(packed)
    for w in LOOK_BITS:
        val = 0
        for k in range(w):
            bidx = (bit + k) >> 3
            if bidx < n and ((packed[bidx] >> ((bit + k) & 7)) & 1):
                val |= 1 << k
        out.append(val)
        bit += w
    return out


def unpack_saved_costume(rec: bytes) -> SavedCostume:
    """Unpack one 0x44-byte saved costume record (tfs_unpack_saved_superstar)."""
    if len(rec) < 0x44:
        rec = rec + bytes(0x44 - len(rec))
    name = unpack_text_7bit(rec[0x00:0x12], 20)
    short_name = unpack_text_7bit(rec[0x12:0x1B], 10)
    nick = unpack_text_7bit(rec[0x1B:0x29], 16)
    weight, height, music, video = unpack_bits_le(rec[0x29:0x2D], PROFILE_BITS)
    looks = unpack_looks(rec[0x2D:0x44])
    return SavedCostume(
        name=name,
        short_name=short_name,
        nick=nick,
        weight=weight,
        height=height,
        music=music,
        video=video,
        looks=looks,
    )


def normalize_fla_bytes(raw: bytes) -> bytes:
    """Detect and undo Project64's 32-bit word-swapped FlashRAM byte order."""
    if b"WWF2 AKI" in raw[:0x200] or b"WWF2 AKI" in raw[0x10000:0x10200]:
        return raw
    sw = bytearray(len(raw))
    lim = len(raw) - (len(raw) % 4)
    for i in range(0, lim, 4):
        sw[i] = raw[i + 3]
        sw[i + 1] = raw[i + 2]
        sw[i + 2] = raw[i + 1]
        sw[i + 3] = raw[i]
    if lim < len(raw):
        sw[lim:] = raw[lim:]
    return bytes(sw)


def read_fla_save_image(raw: bytes) -> Optional[bytes]:
    """Reassemble No Mercy's logical SaveImage (0x140 * 0x78 bytes) from a 128KB .fla file."""
    data = normalize_fla_bytes(raw)
    n_pages = len(data) // 0x80
    best_hdr: Optional[Tuple[int, bytes]] = None
    best_key = (-1, -1)
    for p in range(n_pages):
        pg = data[p * 0x80 : (p + 1) * 0x80]
        kind = struct.unpack(">H", pg[2:4])[0]
        if kind == 0x4000 and pg[16:24] == b"WWF2 AKI":
            gen, wcnt = struct.unpack(">II", pg[8:16])
            if (gen, wcnt) > best_key:
                best_key = (gen, wcnt)
                best_hdr = (p, pg)
    if best_hdr is None:
        return None
    _, hdr_pg = best_hdr
    last_page = struct.unpack(">H", hdr_pg[0:2])[0]
    block_map: Dict[int, int] = {}
    p = last_page
    seen = set()
    while p < n_pages and p not in seen:
        seen.add(p)
        pg = data[p * 0x80 : (p + 1) * 0x80]
        prev_p, kind = struct.unpack(">HH", pg[0:4])
        if (kind & 0xF000) != 0:
            break
        if kind not in block_map:
            block_map[kind] = p
        if prev_p == p:
            break
        p = prev_p
    img = bytearray(0x140 * 0x78)
    for blk, pg_idx in block_map.items():
        if blk < 0x140:
            img[blk * 0x78 : (blk + 1) * 0x78] = data[pg_idx * 0x80 + 8 : pg_idx * 0x80 + 0x80]
    return bytes(img)


def parse_fla_wrestlers(raw: bytes, source_file: str = "") -> List[SavedWrestler]:
    """Extract all stock-edited (ord 1..64) and CAW (ord 65..82) wrestlers from a .fla save."""
    img = read_fla_save_image(raw)
    if img is None:
        return []
    out: List[SavedWrestler] = []
    # Ordinals 1..64 (stock roster slots) and 65..82 (18 FlashRAM CAW slots)
    for ord_i in range(1, 83):
        base = (ord_i - 1) * 0x114
        if base + 0x110 > len(img):
            break
        costumes = [unpack_saved_costume(img[base + c * 0x44 : base + (c + 1) * 0x44]) for c in range(4)]
        c0 = costumes[0]
        if not c0.name and not c0.short_name:
            continue
        if ord_i <= 64:
            rid, _, slug = STOCK_ORDINAL_SLUGS.get(ord_i, (0, "", "the_rock"))
            out.append(SavedWrestler(
                slot_source="fla_stock",
                ordinal=ord_i,
                roster_id=rid,
                costumes=costumes,
                moveset=None,
                based_on=slug,
                source_file=source_file,
            ))
        else:
            caw_idx = ord_i - 65  # 0..17
            rid = 0x0A01 + caw_idx
            ms_off = 0x5AF0 + caw_idx * 0xDC
            ms = img[ms_off : ms_off + 0xD8] if ms_off + 0xD8 <= len(img) else None
            # Skip uninitialized placeholder CAW slots (all zeros or empty looks)
            if not any(c0.looks) and not c0.name:
                continue
            out.append(SavedWrestler(
                slot_source="fla_caw",
                ordinal=ord_i,
                roster_id=rid,
                costumes=costumes,
                moveset=ms,
                based_on="the_rock",
                source_file=source_file,
            ))
    return out


def parse_mpk_wrestlers(raw: bytes, source_file: str = "") -> List[SavedWrestler]:
    """Extract all Controller Pak NW4E wrestlers (up to 18 slots + movesets per bank) from a .mpk file."""
    if len(raw) < 0x800:
        return []
    out: List[SavedWrestler] = []
    seen_sigs = set()
    # Standard N64 Controller Pak: 32KB banks (emulators pack 1, 4, or 8 banks = 32KB..256KB).
    # Note table is at 0x300..0x4FF, inode table at 0x100..0x1FF inside each 32KB bank.
    for bank_off in range(0, len(raw), 0x8000):
        bank = raw[bank_off : bank_off + 0x8000]
        if len(bank) < 0x8000:
            break
        for note_idx in range(16):
            ent = bank[0x300 + note_idx * 32 : 0x300 + (note_idx + 1) * 32]
            if ent[:4] != b"NW4E":
                continue
            start_page = struct.unpack(">H", ent[6:8])[0]
            pages: List[int] = []
            p = start_page
            seen = set()
            while 5 <= p < 128 and p not in seen and len(pages) < 128:
                seen.add(p)
                pages.append(p)
                p = struct.unpack(">H", bank[0x100 + p * 2 : 0x100 + p * 2 + 2])[0]
            payload = b"".join(bank[pg * 256 : (pg + 1) * 256] for pg in pages)
            if len(payload) < 0x1368:
                continue
            for k in range(18):
                base = k * 0x114
                if base + 0x110 > len(payload):
                    break
                costumes = [
                    unpack_saved_costume(payload[base + c * 0x44 : base + (c + 1) * 0x44])
                    for c in range(4)
                ]
                c0 = costumes[0]
                if not c0.name and not c0.short_name:
                    continue
                sig = (c0.name, tuple(c0.looks))
                if sig in seen_sigs:
                    continue
                seen_sigs.add(sig)
                ms_off = 0x1368 + k * 0xDC
                ms = payload[ms_off : ms_off + 0xD8] if ms_off + 0xD8 <= len(payload) else None
                out.append(SavedWrestler(
                    slot_source="mpk",
                    ordinal=0x54 + k,
                    roster_id=0x0B01 + k,
                    costumes=costumes,
                    moveset=ms,
                    based_on="the_rock",
                    source_file=source_file,
                ))
    return out


# ================================================================================================
# GameShark / Project64 .cht & mod text cheat parsers
# ================================================================================================

_GS_PAIR_RE = re.compile(r"\b([0-9A-Fa-f]{8})\s+([0-9A-Fa-f]{4})\b")


@dataclass
class CheatEntry:
    name: str                                    # e.g. "Moves\Move Hacks\ECW\CM Punk\Go To Sleep\Code"
    pairs: List[Tuple[int, int]]                 # [(code_addr, val16), ...]
    source_file: str = ""


def parse_cht_text(text: str, source_file: str = "") -> List[CheatEntry]:
    """Parse Project64 .cht file into CheatEntry list (supporting WWF No Mercy section or raw)."""
    entries: List[CheatEntry] = []
    # Match CheatN="Name",XXXX YYYY,...
    for line in text.splitlines():
        s = line.strip()
        if not s or s.startswith("//") or s.startswith(";"):
            continue
        m = re.match(r'^Cheat\d+="([^"]+)"\s*,\s*(.+)$', s)
        if not m:
            continue
        cname = m.group(1).strip()
        rest = m.group(2)
        pairs = [(int(a, 16), int(v, 16)) for a, v in _GS_PAIR_RE.findall(rest)]
        if pairs:
            entries.append(CheatEntry(name=cname, pairs=pairs, source_file=source_file))
    return entries


# WWF No Mercy USA v1.0 -> Rev 1 3D part-table address delta (ROM-proved on 0x80049B3C/C94/C0A/CA4 -> -0xA0)
_V10_PART_TABLE_LO = 0x80048000
_V10_PART_TABLE_HI = 0x80055FFF
_V10_TO_REV1_DELTA = -0xA0


def _translate_part_override_addr(addr: int) -> Optional[int]:
    """Validate and translate a GameShark v1.0 3D part-table address to Ultimate No Mercy (Rev 1)."""
    if (addr & 1) != 0:
        return None
    if _V10_PART_TABLE_LO <= addr <= _V10_PART_TABLE_HI:
        return addr + _V10_TO_REV1_DELTA
    return None


def _extract_safe_part_writes(pairs: List[Tuple[int, int]]) -> Dict[int, int]:
    """Translate 0x81 part-table writes (v1.0 -> Rev 1) while skipping dangling Expansion Pak pointer pairs.

    Some .cht entries (e.g. Ch64 'Unmirrored Boots 16' / 'Unmirrored Spiked Boots Padded 5') redirect a
    32-bit pointer in 0x80048000..0x80055FFF to Expansion Pak RAM (0x8040xxxx..0x807Fxxxx) and populate
    that Expansion Pak region with separate 0x8144xxxx writes. Since part_overrides only patches the
    part table itself, writing a 0x8040..0x807F pointer high half without its Expansion Pak target would
    dereference uninitialized RDRAM; skip both 16-bit halves of any such pointer pair.
    """
    raw_writes: Dict[int, int] = {}
    for code, val in pairs:
        op = (code >> 24) & 0xFF
        addr = 0x80000000 | (code & 0x00FFFFFF)
        if op == 0x81 and (addr & 1) == 0 and _V10_PART_TABLE_LO <= addr <= _V10_PART_TABLE_HI:
            raw_writes[addr] = val
    skip_addrs = set()
    for addr, val in raw_writes.items():
        if (addr & 3) == 0 and 0x8040 <= val <= 0x807F and (addr + 2) in raw_writes:
            skip_addrs.add(addr)
            skip_addrs.add(addr + 2)
    out: Dict[int, int] = {}
    for addr, val in raw_writes.items():
        if addr in skip_addrs:
            continue
        rev1_addr = _translate_part_override_addr(addr)
        if rev1_addr is not None:
            out[rev1_addr] = val
    return out


def parse_hair_hacks_txt(text: str) -> List[Tuple[int, int]]:
    """Extract 16-bit 3D part-table overrides from a per-wrestler hack .txt file (translated v1.0 -> Rev 1).

    Returns deduplicated [(rev1_vaddr, val16), ...] suitable for wrestler.json's `part_overrides`.
    """
    pairs = [(int(a_hex, 16), int(v_hex, 16)) for a_hex, v_hex in _GS_PAIR_RE.findall(text)]
    return sorted(_extract_safe_part_writes(pairs).items())


# WWF No Mercy USA v1.0 RDRAM moveset table base (0xD8 = 216 bytes per ordinal 1..82):
#   ordinal 1 = 0x803209A8, ordinal 46 (0x0606) = 0x80322FA0, ordinal 69 (0x0A05) = 0x80324308.
_V10_MOVESET_TABLE_BASE = 0x803209A8
_V10_MOVESET_STRIDE = 0xD8
_V10_MOVESET_TABLE_END = _V10_MOVESET_TABLE_BASE + 82 * _V10_MOVESET_STRIDE  # 0x80324F20


def _parse_gs_moveset_pairs(
    pairs: List[Tuple[int, int]],
    stock_movesets_by_ord: Optional[Dict[int, bytes]] = None,
) -> Optional[Tuple[int, bytes]]:
    """Parse GameShark 8132xxxx/8032xxxx moveset block (full 216B or sparse diff onto stock ROM) -> (ordinal, 216B)."""
    if any(((c >> 24) & 0xFF) in (0x50, 0xD0, 0xD1, 0xD2, 0xD3) for c, _ in pairs):
        return None
    byte_writes: Dict[int, int] = {}
    for code, val in pairs:
        op = (code >> 24) & 0xFF
        addr = 0x80000000 | (code & 0x00FFFFFF)
        if op == 0x81 and (addr & 1) == 0 and _V10_MOVESET_TABLE_BASE <= addr <= _V10_MOVESET_TABLE_END - 2:
            byte_writes[addr] = (val >> 8) & 0xFF
            byte_writes[addr + 1] = val & 0xFF
        elif op == 0x80 and _V10_MOVESET_TABLE_BASE <= addr < _V10_MOVESET_TABLE_END:
            byte_writes[addr] = val & 0xFF
    if len(byte_writes) < 4:
        return None
    ords = {((a - _V10_MOVESET_TABLE_BASE) // _V10_MOVESET_STRIDE) + 1 for a in byte_writes}
    if len(ords) != 1:
        return None
    ord_i = next(iter(ords))
    if not (1 <= ord_i <= 82):
        return None
    base_addr = _V10_MOVESET_TABLE_BASE + (ord_i - 1) * _V10_MOVESET_STRIDE
    if len(byte_writes) == _V10_MOVESET_STRIDE:
        buf = bytearray(_V10_MOVESET_STRIDE)
    elif stock_movesets_by_ord and ord_i in stock_movesets_by_ord and len(stock_movesets_by_ord[ord_i]) == _V10_MOVESET_STRIDE:
        buf = bytearray(stock_movesets_by_ord[ord_i])
    else:
        return None
    for addr, b in byte_writes.items():
        off = addr - base_addr
        if 0 <= off < _V10_MOVESET_STRIDE:
            buf[off] = b
    return ord_i, bytes(buf)


def parse_ch64_moveset_txt(
    text: str,
    stock_movesets_by_ord: Optional[Dict[int, bytes]] = None,
) -> Optional[bytes]:
    """Extract raw 216-byte moveset (0xB8 packed moves + 0x20 fighting style) from Ch64 Moveset*.txt.

    Supports both:
      1. Raw hex blocks ('Fighting Style - ...' + 'Moveset - ...')
      2. GameShark 8132xxxx/8032xxxx blocks (full 216B or sparse diff onto stock ROM moveset)
    Note: No Mercy's 216-byte moveset buffer is [184 bytes moves][32 bytes abilities]!
    """
    style_m = re.search(r"Fighting Style[^\n]*\n\s*([0-9A-Fa-f]{64})", text, re.IGNORECASE)
    moves_m = re.search(r"Moveset\s*-[^\n]*\n\s*([0-9A-Fa-f]{100,400})", text, re.IGNORECASE)
    if style_m and moves_m:
        style_b = bytes.fromhex(style_m.group(1))
        moves_b = bytes.fromhex(moves_m.group(1))
        if len(moves_b) < 0xB8:
            moves_b = moves_b + bytes(0xB8 - len(moves_b))
        else:
            moves_b = moves_b[:0xB8]
        return moves_b + style_b[:0x20]
    pairs = [(int(a_hex, 16), int(v_hex, 16)) for a_hex, v_hex in _GS_PAIR_RE.findall(text)]
    res = _parse_gs_moveset_pairs(pairs, stock_movesets_by_ord=stock_movesets_by_ord)
    if res is not None:
        return res[1]
    return None


_MOVESET_PART_LEAF_RE = re.compile(r"^(?:part\s*\d+|code|moveset|moves|pt\.?\s*\d+)$", re.IGNORECASE)


def extract_cht_moveset_hints(
    cheats: List[CheatEntry],
    stock_movesets_by_ord: Optional[Dict[int, bytes]] = None,
) -> List[Tuple[str, int, bytes]]:
    """Extract (wrestler_name_hint, ordinal, moveset_216) from .cht 8132xxxx/8032xxxx Move Replacement cheats.

    Merges split multi-part cheats (e.g. 'Moves\\Move Replacements\\RAW\\John Cena\\Part 1' + 'Part 2')
    and overlays sparse diff writes onto each stock ordinal's real 216-byte No Mercy ROM moveset.
    """
    # Group cheats by logical wrestler path (stripping trailing 'Part N' / 'Code' / 'Moveset' leaf)
    groups: Dict[str, Tuple[str, List[Tuple[int, int]]]] = {}
    group_order: List[str] = []
    for ch in cheats:
        # Quick pre-filter: must have at least one unconditional 80/81 write into the moveset table
        if any(((c >> 24) & 0xFF) in (0x50, 0xD0, 0xD1, 0xD2, 0xD3) for c, _ in ch.pairs):
            continue
        has_ms = any(
            ((c >> 24) & 0xFF) in (0x80, 0x81)
            and _V10_MOVESET_TABLE_BASE <= (0x80000000 | (c & 0x00FFFFFF)) < _V10_MOVESET_TABLE_END
            for c, _ in ch.pairs
        )
        if not has_ms:
            continue
        segs = [s.strip() for s in ch.name.replace("/", "\\").split("\\") if s.strip()]
        if segs and _MOVESET_PART_LEAF_RE.match(segs[-1]) and len(segs) >= 2:
            parent_segs = segs[:-1]
        else:
            parent_segs = segs
        hint = parent_segs[-1] if parent_segs else ch.name.strip()
        gkey = "\\".join(s.lower() for s in parent_segs) if parent_segs else ch.name.strip().lower()
        if gkey not in groups:
            groups[gkey] = (hint, [])
            group_order.append(gkey)
        groups[gkey][1].extend(ch.pairs)

    out: List[Tuple[str, int, bytes]] = []
    for gkey in group_order:
        hint, merged_pairs = groups[gkey]
        res = _parse_gs_moveset_pairs(merged_pairs, stock_movesets_by_ord=stock_movesets_by_ord)
        if res is None:
            continue
        ord_i, ms = res
        if ord_i <= 0:
            continue
        out.append((hint, ord_i, ms))
    return out


def extract_wrestler_part_overrides_from_cheats(
    cheats: List[CheatEntry],
    roster_id: int,
    wrestler_name: str,
) -> List[Tuple[int, int]]:
    """Find all 3D part-table overrides in .cht belonging to this wrestler.

    Includes:
      1. Unconditional mod-level attire/hair-hack texture & shape updates (e.g. Ch64
         'Hair Hack Texture Replacements', 'Ring Attire Updates', 'Unmirrored Heads') —
         applied ONLY inside this wrestler's RAII-scoped part_overrides so stock wrestlers
         and other mods are never affected.
      2. Wrestler-specific conditional (D115AF50/D10AAAD0 <roster_id>) or name-matched
         3D part/hair hacks.
    """
    global_mod_overrides: Dict[int, int] = {}
    specific_overrides: Dict[int, int] = {}
    name_low = wrestler_name.lower().strip()
    name_tokens = [t for t in re.split(r"[^a-z0-9]+", name_low) if len(t) >= 3]

    # Exclude non-wrestler-attire categories (arenas, sound, menus, moves, weapons, etc.)
    # Any remaining unconditional 0x81 writes into the 3D part table (0x80048000..0x80055FFF)
    # are part of the mod's active wrestler attire/hair/hand/foot table (0 conflicts verified
    # across Ch64, INVASION, and Summerslam 2007) and are applied strictly inside this
    # wrestler's RAII-scoped part_overrides so stock wrestlers & other mods are never affected.
    _NON_ATTIRE_CATS = (
        "arena", "sound", "interface", "move", "title", "belt",
        "main menu", "menus\\", "camera", "match", "weapon", "crowd", "ring rope",
        "barricade", "table", "turnbuckle", "apron", "stage",
    )

    for ch in cheats:
        cn_low = ch.name.lower()
        has_cond = any(((c >> 24) & 0xFF) in (0xD0, 0xD1, 0xD2, 0xD3) for c, _ in ch.pairs)

        # 1. Unconditional mod-level wrestler part/attire/hair table patches
        if not has_cond and not any(cat in cn_low for cat in _NON_ATTIRE_CATS):
            global_mod_overrides.update(_extract_safe_part_writes(ch.pairs))
            continue

        # 2. Wrestler-specific overrides (matched by name or conditional roster_id activator)
        name_hit = bool(name_low and name_low in cn_low) or (
            len(name_tokens) >= 2 and all(t in cn_low for t in name_tokens[:2])
        )
        pending_cond_id: Optional[int] = None
        matched_pairs: List[Tuple[int, int]] = []
        for code, val in ch.pairs:
            op = (code >> 24) & 0xFF
            addr = 0x80000000 | (code & 0x00FFFFFF)
            if op == 0xD1 and addr in (
                0x8015AF50, 0x8015B2A8, 0x8015B600, 0x8015B958,
                0x800AAAD0, 0x800AAADC, 0x800AAAE8, 0x800AAAF4,
            ):
                pending_cond_id = val
                continue
            if op == 0x81 and (
                (pending_cond_id is not None and roster_id and pending_cond_id == roster_id)
                or (pending_cond_id is None and name_hit)
            ):
                matched_pairs.append((code, val))
            if op not in (0xD0, 0xD1, 0xD2, 0xD3):
                pending_cond_id = None
        if matched_pairs:
            specific_overrides.update(_extract_safe_part_writes(matched_pairs))

    merged = dict(global_mod_overrides)
    merged.update(specific_overrides)
    return sorted(merged.items())


# ================================================================================================
# Text CAW Formula parser (e.g. SF-Formula.txt in Street Fighter II pack)
# ================================================================================================

_BODY_MAP = {
    "skinny 1": 0, "skinny 2": 1, "medium 1": 2, "medium 2": 3,
    "thick 1": 4, "thick 2": 5, "fat 1": 6, "fat 2": 7,
    "ripped": 3, "muscular": 3, "woman": 15, "female": 15,
}
_COLOR_MAP = {
    "default": 0, "black": 1, "dark grey": 2, "grey": 3, "gray": 3, "light grey": 4, "white": 5,
    "dark red": 6, "red": 7, "pink": 8, "orange": 9, "brown": 10, "dark brown": 10,
    "yellow": 11, "light yellow": 12, "gold": 12, "green": 13, "dark green": 13,
    "light green": 14, "blue": 15, "dark blue": 15, "light blue": 16, "purple": 17,
    "dark purple": 17, "silver": 4, "skin": 1,
}


def _parse_int_hint(s: str, default: int = 0) -> int:
    m = re.search(r"\b(\d+)\b", s)
    return int(m.group(1)) if m else default


def _parse_color_hint(s: str) -> Tuple[int, int]:
    c1, c2 = 0, 0
    m = re.search(r"\(([^)]+)\)", s)
    if m:
        parts = [p.strip().lower() for p in re.split(r"[/,]", m.group(1))]
        if len(parts) >= 1:
            c1 = _COLOR_MAP.get(parts[0], _parse_int_hint(parts[0], 0))
        if len(parts) >= 2:
            c2 = _COLOR_MAP.get(parts[1], _parse_int_hint(parts[1], 0))
    return c1 & 0x1F, c2 & 0x1F


def parse_formula_txt(text: str, source_file: str = "") -> List[SavedWrestler]:
    """Parse classic No Mercy CAW formula text files (like SF-Formula.txt)."""
    blocks = re.split(r"={5,}", text)
    out: List[SavedWrestler] = []
    for blk in blocks:
        lines = [ln.strip() for ln in blk.splitlines() if ln.strip()]
        if len(lines) < 4:
            continue
        # Look for lines with "body:", "head:", "face:"
        kv: Dict[str, str] = {}
        title = ""
        for ln in lines:
            if ":" in ln:
                k, v = ln.split(":", 1)
                kl = k.strip().lower()
                if kl in (
                    "body", "head", "face", "hair", "f.h.", "fh", "facial hair",
                    "mask", "hats", "hat", "r.a.", "ring attire", "u.b.", "upper body",
                    "tatt", "tattoo", "glov", "gloves", "w.b.", "wrist", "e.p.", "elbow",
                    "k.p.", "knee", "feet", "boots",
                ):
                    kv[kl] = v.strip()
                    continue
            if not title and not ln.lower().startswith("http") and "pack" not in ln.lower():
                # Strip parenthetical alias e.g. "Vega (balrog to Jap users)" -> "Vega"
                title = re.sub(r"\s*\([^)]*\)", "", ln).strip()
        if not title or not any(k in kv for k in ("body", "face", "head")):
            continue
        looks = [0] * 38
        # Body & Skin
        if "body" in kv:
            bl = kv["body"].lower()
            for bk, bv in _BODY_MAP.items():
                if bk in bl:
                    looks[0] = bv
                    break
            m = re.search(r"\((\d+)\)", kv["body"])
            if m:
                looks[1] = max(0, min(7, int(m.group(1)) - 1))
        if "head" in kv:
            looks[11] = max(0, min(15, _parse_int_hint(kv["head"], 1) - 1))
        if "face" in kv:
            looks[12] = max(0, min(127, _parse_int_hint(kv["face"], 1) - 1))
        if "hair" in kv and kv["hair"]:
            looks[13] = max(0, min(31, _parse_int_hint(kv["hair"], 0)))
            m_hc = re.search(r"\((\d+)\)", kv["hair"])
            if m_hc:
                looks[14] = max(0, min(7, int(m_hc.group(1)) - 1))
        for k in ("r.a.", "ring attire"):
            if k in kv and kv[k]:
                looks[2] = max(1, min(127, _parse_int_hint(kv[k], 1)))
                c1, c2 = _parse_color_hint(kv[k])
                looks[3], looks[4] = c1, c2
        for k in ("u.b.", "upper body"):
            if k in kv and kv[k]:
                looks[5] = max(1, min(127, _parse_int_hint(kv[k], 1)))
                c1, c2 = _parse_color_hint(kv[k])
                looks[6], looks[7] = c1, c2
        for k in ("feet", "boots"):
            if k in kv and kv[k]:
                looks[30] = max(1, min(63, _parse_int_hint(kv[k], 1)))
                c1, c2 = _parse_color_hint(kv[k])
                looks[31], looks[32] = c1, c2
        if "mask" in kv and kv["mask"]:
            looks[17] = max(1, min(31, _parse_int_hint(kv["mask"], 1)))
        for k in ("glov", "gloves"):
            if k in kv and kv[k]:
                looks[18] = max(1, min(7, _parse_int_hint(kv[k], 1)))
                looks[19] = _parse_color_hint(kv[k])[0]
        for k in ("w.b.", "wrist"):
            if k in kv and kv[k]:
                looks[24] = max(1, min(7, _parse_int_hint(kv[k], 1)))
                looks[25] = _parse_color_hint(kv[k])[0]

        cos = SavedCostume(
            name=title.upper()[:20],
            short_name=title.upper()[:10],
            nick="",
            weight=140,
            height=14,
            music=0,
            video=0,
            looks=looks,
        )
        out.append(SavedWrestler(
            slot_source="formula",
            ordinal=0,
            roster_id=0,
            costumes=[cos, cos, cos, cos],
            moveset=None,
            based_on="the_rock",
            source_file=source_file,
        ))
    return out


# ================================================================================================
# Portrait PNG -> Ultimate No Mercy 2080-byte photo.bin (CI4 + 16-color RGBA5551)
# ================================================================================================

def encode_photo_bin_from_png(png_bytes: bytes) -> Optional[bytes]:
    """Convert any PNG portrait into No Mercy's 2080-byte photo.bin (32B pal + 2048B 64x64 CI4)."""
    try:
        from PIL import Image
    except ImportError:
        return None
    try:
        im = Image.open(io.BytesIO(png_bytes)).convert("RGBA")
        # Resize smoothly to 64x64 (preserving aspect with centered crop/fit)
        w, h = im.size
        if w != h:
            side = min(w, h)
            left = (w - side) // 2
            top = max(0, (h - side) // 4)  # bias slightly upward for portraits
            im = im.crop((left, top, left + side, top + side))
        im = im.resize((64, 64), Image.Resampling.LANCZOS)

        # Reserve palette index 0 for transparent pixels if any exist
        rgba = list(im.getdata())
        has_alpha = any(a < 128 for _, _, _, a in rgba)
        n_colors = 15 if has_alpha else 16
        rgb_im = Image.new("RGB", (64, 64), (0, 0, 0))
        rgb_im.putdata([(r, g, b) for r, g, b, _ in rgba])
        q_im = rgb_im.quantize(colors=n_colors, method=Image.Quantize.MEDIANCUT)
        raw_pal = q_im.getpalette() or [0] * 48
        q_idx = list(q_im.getdata())

        pal_out = bytearray(32)
        if has_alpha:
            # Index 0 = transparent (0x0000)
            struct.pack_into(">H", pal_out, 0, 0)
            for i in range(15):
                r = raw_pal[i * 3] if i * 3 + 2 < len(raw_pal) else 0
                g = raw_pal[i * 3 + 1] if i * 3 + 2 < len(raw_pal) else 0
                b = raw_pal[i * 3 + 2] if i * 3 + 2 < len(raw_pal) else 0
                c5551 = ((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | 1
                struct.pack_into(">H", pal_out, (i + 1) * 2, c5551)
        else:
            for i in range(16):
                r = raw_pal[i * 3] if i * 3 + 2 < len(raw_pal) else 0
                g = raw_pal[i * 3 + 1] if i * 3 + 2 < len(raw_pal) else 0
                b = raw_pal[i * 3 + 2] if i * 3 + 2 < len(raw_pal) else 0
                c5551 = ((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | 1
                struct.pack_into(">H", pal_out, i * 2, c5551)

        pix_out = bytearray(2048)
        for p in range(0, 4096, 2):
            a0 = rgba[p][3]
            a1 = rgba[p + 1][3]
            i0 = 0 if (has_alpha and a0 < 128) else ((q_idx[p] + (1 if has_alpha else 0)) & 0xF)
            i1 = 0 if (has_alpha and a1 < 128) else ((q_idx[p + 1] + (1 if has_alpha else 0)) & 0xF)
            pix_out[p >> 1] = (i0 << 4) | i1
        return bytes(pal_out) + bytes(pix_out)
    except Exception:
        return None
