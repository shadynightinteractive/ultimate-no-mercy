"""Additive Move-Hack Compiler & ROM-Diff Move Extractor for Ultimate No Mercy.

Zero global mutation — every custom/hacked move is compiled into standalone
per-wrestler files:
  wrestlers/<Mod>/<Wrestler>/moves/movex.json
  wrestlers/<Mod>/<Wrestler>/moves/anims/<slug>_0.bin
  wrestlers/<Mod>/<Wrestler>/moves/anims/<slug>_1.bin
and wired ONLY into that wrestler's moves.json as "own:<slug>".

Supports:
  1. Toki Frame-Splice Move Hacks (D106B454 <anim_fid>, D106B456 <frame>,
     8106B460/8106B462 <rom_addr>) from .cht or Move Hacks.txt
  2. ROM-Hack Modified / Brand-New Animations (diffing mod ROM vs stock No Mercy ROM)
  3. Per-wrestler Master Move Mods & Move Replacements
"""
from __future__ import annotations

import bisect
import hashlib
import json
import os
import re
import struct
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Sequence, Tuple

from .nm_save import CheatEntry, _GS_PAIR_RE
from .rom_extractor import AkiRom


# Stock WWF No Mercy move & animation table file IDs (from ri_wmmoves.cpp)
NM_MOVE_NAMES = 0x69
NM_MOVE_RECS = 0x1EF   # 36 bytes per move record
NM_MOVE_TABLE = 0x1F0  # 10 x s16 per move_id (steps of 10)
NM_MOVE_RECIX = 0x1F1  # 10 x s16 record index per move_id
NM_ANIM_RECS = 0x2BF   # 36 bytes per animation (fid - NM_ANIM0)
NM_ANIM0 = 0x2DD9
NM_ANIM_N = 0x169B
KF_BYTES = 98          # 98 bytes per keyframe (1 keyframe every 2 frames)
GOES_ON_MASK = 0x1E00  # 0x1EF flags bits indicating a move chains into move+1 continuation


# WWF No Mercy USA v1.0 RDRAM table bases for .cht Move Hack patching:
_V10_ANIM_HDR_BASE = 0x80324FC0       # 0x2BE: 4 bytes per anim (fid - NM_ANIM0)
_V10_ANIM_HDR_END  = _V10_ANIM_HDR_BASE + NM_ANIM_N * 4
_V10_ANIM_REC_BASE = 0x8029A090       # 0x2BF: 36 bytes per anim (fid - NM_ANIM0)
_V10_ANIM_REC_END  = _V10_ANIM_REC_BASE + NM_ANIM_N * 36
_V10_P1_MX_RECS    = 0x800AB5C0       # P1 per-slot 0x1EF move records: 36 bytes per slot (0..291)
_V10_P1_MX_RECS_END = _V10_P1_MX_RECS + 292 * 36

# All 4 player animation-stream register bases in N64 RDRAM (stride 0xC0):
#   +0x00 = anim_fid, +0x02 = frame, +0x0C = rom_hi, +0x0E = rom_lo
_TOKI_STREAM_BASES = (0x06B454, 0x06B514, 0x06B5D4, 0x06B694)
_TOKI_STREAM_ANIM_SET = set(_TOKI_STREAM_BASES)
_TOKI_STREAM_BY_REG: Dict[int, Tuple[int, str]] = {}
for _si, _sb in enumerate(_TOKI_STREAM_BASES):
    _TOKI_STREAM_BY_REG[_sb] = (_si, "anim")
    _TOKI_STREAM_BY_REG[_sb + 2] = (_si, "frame")
    _TOKI_STREAM_BY_REG[_sb + 0x0C] = (_si, "hi")
    _TOKI_STREAM_BY_REG[_sb + 0x0E] = (_si, "lo")

# Running grapple slots (slot 104 front / 105 back) use 5 contiguous anims (lunge + 2 sides x 2).
_RUNNING_GRAPPLE_SLOTS = {104, 105}


@dataclass
class TokiSplice:
    frame: int
    rom_addr: int


@dataclass
class TokiMoveHack:
    name: str
    slug: str
    wrestler_hint: str
    roster_id_hint: int = 0
    base_anim_fid: int = 0
    splices: List[TokiSplice] = field(default_factory=list)
    partner_anim_fid: int = 0
    partner_splices: List[TokiSplice] = field(default_factory=list)
    splices_by_fid: Dict[int, List[TokiSplice]] = field(default_factory=dict)
    hdr_patches: Dict[int, Dict[int, int]] = field(default_factory=dict)       # fid -> {0..3: byte}
    rec_patches: Dict[int, Dict[int, int]] = field(default_factory=dict)       # fid -> {0..35: byte}
    slot_rec_patches: Dict[int, Dict[int, int]] = field(default_factory=dict)  # slot -> {0..35: byte}
    slot_move_overrides: List[Tuple[int, int]] = field(default_factory=list)   # (addr, move_id)


@dataclass
class BakedMove:
    slug: str
    display_name: str
    base_move_id: int        # No Mercy move_id for "on" in movex.json
    anim0: bytes             # Attacker .bin (also anims[0])
    anim1: bytes             # Defender/partner .bin (also anims[1])
    rec0: bytes              # 36-byte animation record 0 (also recs[0])
    rec1: bytes              # 36-byte animation record 1 (also recs[1])
    anims: Optional[List[bytes]] = None        # Optional 2..8 anims (e.g. 5 for running grapple, 3 for double-team)
    recs: Optional[List[bytes]] = None         # Matching 36-byte 0x2BF records
    then_anims: Optional[List[bytes]] = None   # Optional 4 or 8 continuation anims (holds)
    then_recs: Optional[List[bytes]] = None    # Matching continuation 0x2BF records
    parent_move_id: int = 0                    # Base multiple-of-10 move when wiring a MU_DERIVED sub-move
    sub_k: int = 0                             # Sub-move offset (+2 etc.) for MU_DERIVED wiring
    slot_rec_patches: Dict[int, Dict[int, int]] = field(default_factory=dict)  # Per-slot 0x1EF Damage Mods


def _slugify(s: str) -> str:
    s = re.sub(r"[^a-zA-Z0-9]+", "_", s.lower()).strip("_")
    return s[:48] or "custom_move"


class StockMoveIndex:
    """Fast lookup index over stock WWF No Mercy ROM animation & move tables."""

    def __init__(self, stock_nm: AkiRom):
        self.rom = stock_nm
        self.anim_recs = stock_nm.file(NM_ANIM_RECS)
        self.nm1_raw = stock_nm.file(NM_MOVE_TABLE)
        self.nm1: List[int] = list(
            struct.unpack(f">{len(self.nm1_raw) // 2}h", self.nm1_raw)
        ) if self.nm1_raw else []
        self.f1ef = stock_nm.file(NM_MOVE_RECS)
        f1f1_raw = stock_nm.file(NM_MOVE_RECIX)
        self.f1f1: List[int] = list(
            struct.unpack(f">{len(f1f1_raw) // 2}h", f1f1_raw)
        ) if f1f1_raw else []

        # Map anim_fid -> exact (m_base, sub_k) and exact move_id (m_base + sub_k).
        # NOTE: 0x1F0 stores SIGNED s16 offsets from 0x3322; negative offsets (0x2DD9..0x3321)
        # cover strikes, spears, shining wizards, etc. — never filter with `val > 0`!
        self.anim_to_exact: Dict[int, Tuple[int, int]] = {}
        self.anim_to_move: Dict[int, int] = {}
        for m in range(0, len(self.nm1) - 9, 10):
            for k in range(10):
                val = self.nm1[m + k]
                if val != 0:
                    af = val + 0x3322
                    if NM_ANIM0 <= af < NM_ANIM0 + NM_ANIM_N:
                        if af not in self.anim_to_exact:
                            self.anim_to_exact[af] = (m, k)
                            self.anim_to_move[af] = m + k

        # Sorted list of (rom_start, fid) for all animation files (for O(log N) Toki ROM addr lookup)
        offs: List[Tuple[int, int]] = []
        for fid in range(NM_ANIM0, min(NM_ANIM0 + NM_ANIM_N, stock_nm.count)):
            s0, s1, comp = stock_nm.raw_span(fid)
            if s1 > s0 and not comp:
                offs.append((s0, fid))
        offs.sort()
        self._anim_offs = offs
        # Detect Rev 1 vs v1.0 ROM animation table offset (v1.0 animations sit +0x60 higher than Rev 1)
        s0_first, _, _ = stock_nm.raw_span(NM_ANIM0)
        self._is_rev1_rom = (s0_first == 0x0067310E)
        self._is_v10_rom = (s0_first == 0x0067316E)

        # Parse No Mercy's ROM moveset slot layout (LAYOUT/VALS/CAN) and MU_DERIVED table so any baked
        # custom move (including MU_DERIVED sub-moves and running grapples) wires cleanly.
        self.move_to_slots: Dict[int, List[int]] = {}
        self.layout: List[Tuple[int, List[int]]] = []
        self.widths: List[int] = []
        self.vals: List[List[int]] = []
        self.derived_map: Dict[Tuple[int, int], int] = {}  # (parent_slot, step_total) -> derived_slot
        self._init_slot_layout()
        self._init_derived_table()

    def _init_derived_table(self) -> None:
        """Read MU_DERIVED (0x8014DD34 in ovl_e) from the stock No Mercy ROM."""
        rom = self.rom.rom
        # Rev 1 ovl_e ROM offset = 0x00144BE0 + (0x8014DD34 - 0x800D9960) = 0x001B8FB4;
        # v1.0 shifted slightly — locate exact signature (slot 5, to -4, step 2; slot 10, to -4, step 2).
        sig = struct.pack(">hhhhhh", 5, -4, 2, 10, -4, 2)
        off = 0x001B8FB4
        if rom[off : off + 12] != sig:
            found = rom.find(sig, 0x00180000, 0x001E0000)
            if found < 0:
                return
            off = found
        i = 0
        while i < 80 and off + (i + 1) * 6 <= len(rom):
            e, to, step = struct.unpack_from(">hhh", rom, off + i * 6)
            if e == -1:
                break
            if to > 0:
                self.derived_map[(e, step)] = to
            else:
                for j in range(-to):
                    self.derived_map[(e, step * (j + 1))] = e + 1 + j
            i += 1

    def derived_slot_for(self, parent_slot: int, sub_k: int) -> Optional[int]:
        return self.derived_map.get((parent_slot, sub_k))

    def move_fid0(self, move_id: int) -> int:
        if 0 <= move_id < len(self.nm1):
            v = self.nm1[move_id]
            if v != 0:
                af = v + 0x3322
                if NM_ANIM0 <= af < NM_ANIM0 + NM_ANIM_N:
                    return af
        return 0

    def move_flags(self, move_id: int) -> int:
        if 0 <= move_id < len(self.f1f1):
            r = self.f1f1[move_id]
            if r >= 0 and (r + 1) * 36 <= len(self.f1ef):
                return struct.unpack_from(">I", self.f1ef, r * 36 + 32)[0]
        return 0

    def _init_slot_layout(self) -> None:
        rom = self.rom.rom
        if len(rom) < 0x58000:
            return
        def _va_off(va: int) -> int:
            return va - 0x80000400 + 0x1000
        def _r32(va: int) -> int:
            o = _va_off(va)
            return struct.unpack(">I", rom[o : o + 4])[0] if 0 <= o <= len(rom) - 4 else 0
        def _r16(va: int) -> int:
            o = _va_off(va)
            return struct.unpack(">H", rom[o : o + 2])[0] if 0 <= o <= len(rom) - 2 else 0
        def _s16(va: int) -> int:
            o = _va_off(va)
            return struct.unpack(">h", rom[o : o + 2])[0] if 0 <= o <= len(rom) - 2 else -1

        # Rev 1: 0x800442DC/0x800442E4/0x80045500; v1.0 shifted +0xA0
        for delta in (0, 0xA0):
            lay = _r32(0x800442DC + delta)
            if not (0x80000400 <= lay <= 0x80056000):
                continue
            layout: List[Tuple[int, List[int]]] = []
            p = lay
            while len(layout) < 300:
                slot = _s16(p)
                if slot < 0 or slot >= 292:
                    break
                cs = [_s16(p + 2 + 2 * i) for i in range(4)]
                if any(c < 0 or c > 256 for c in cs):
                    layout.clear()
                    break
                layout.append((slot, cs))
                p += 10
            if len(layout) < 100:
                continue
            ncat = max(c for _, cs in layout for c in cs) + 1
            widths: List[int] = []
            vals: List[List[int]] = []
            ok = True
            for c in range(ncat):
                w = _s16(0x800442E4 + delta + 2 * c)
                t = _r32(0x80045500 + delta + 4 * c)
                if not (0 <= w <= 12) or not (0x80000400 <= t <= 0x80056000):
                    ok = False
                    break
                widths.append(w)
                vals.append([_r16(t + 2 * k) for k in range(1 << w)])
            if not ok:
                continue
            self.layout = layout
            self.widths = widths
            self.vals = vals
            for slot, cs in layout:
                for c in cs:
                    for v in vals[c]:
                        if v not in (0, 0xFFFF):
                            lst = self.move_to_slots.setdefault(v, [])
                            if slot not in lst:
                                lst.append(slot)
            return

    def unpack_moveset_slots(self, moves_buf: bytes) -> Optional[List[List]]:
        """Unpack a 184-byte stock WWF No Mercy moveset into 292 [move_or_None, f2, f3, f4] entries."""
        if not self.layout or not moves_buf:
            return None
        slots: List[List] = [[None, 0, 0, 0] for _ in range(292)]
        pos = 0
        n_buf = len(moves_buf)
        for sl, cs in self.layout:
            w = max(self.widths[c] for c in cs)
            n_bits = w + 5
            v = 0
            for _ in range(n_bits):
                b = moves_buf[pos >> 3] if (pos >> 3) < n_buf else 0
                v = (v << 1) | ((b >> (7 - (pos & 7))) & 1)
                pos += 1
            f4 = (v >> (w + 4)) & 1
            f3 = (v >> (w + 3)) & 1
            f2 = (v >> (w + 2)) & 1
            sel = (v >> w) & 3
            idx = v & ((1 << w) - 1)
            cat = cs[sel]
            arr = self.vals[cat]
            m = arr[idx] if idx < len(arr) else 0
            if m == 0xFFFF:
                m = 0
            slots[sl] = [m, f2, f3, f4]
        return slots

    def legal_slots_for_move(self, move_id: int) -> List[int]:
        slots = self.move_to_slots.get(move_id)
        if slots:
            return list(slots)
        # Also try base multiple of 10 in case move_id has a sub-index offset
        base10 = move_id - (move_id % 10)
        if base10 in self.move_to_slots:
            return list(self.move_to_slots[base10])
        return []

    def record_for_anim(self, fid: int) -> bytes:
        idx = fid - NM_ANIM0
        if 0 <= idx < NM_ANIM_N and (idx + 1) * 36 <= len(self.anim_recs):
            return self.anim_recs[idx * 36 : (idx + 1) * 36]
        return bytes(36)

    def move_id_for_anim(self, fid: int) -> int:
        if fid in self.anim_to_move:
            return self.anim_to_move[fid]
        if (fid - 1) in self.anim_to_move:
            return self.anim_to_move[fid - 1]
        if (fid + 1) in self.anim_to_move:
            return self.anim_to_move[fid + 1]
        return 100  # safe fallback

    def resolve_toki_rom_addr(self, rom_addr: int) -> Optional[Tuple[int, int]]:
        """Resolve a Toki 8106B460/8106B462 ROM address -> (donor_anim_fid, keyframe_index).

        Exact v1.0 (+0x60) vs Rev 1 ROM offset resolution: every No Mercy animation file starts
        with a 4-byte header followed by 98-byte keyframes, so a valid pointer satisfies
        `(delta - 4) % 98 == 0` in its native ROM revision. Trying the exact revision shift
        eliminates the +1 keyframe rounding error caused by Rev 1 vs v1.0's 96-byte shift.
        """
        if not self._anim_offs:
            return None

        def _probe(addr: int) -> Optional[Tuple[int, int, int]]:
            idx = bisect.bisect_right(self._anim_offs, (addr, 999999)) - 1
            if idx < 0:
                return None
            s0, fid = self._anim_offs[idx]
            data = self.rom.raw_bytes(fid)
            if len(data) < 4 + KF_BYTES:
                return None
            n_kf = (len(data) - 4) // KF_BYTES
            delta = addr - s0
            if delta < 4 or delta > len(data) + 64:
                return None
            rem = (delta - 4) % KF_BYTES
            rem = min(rem, KF_BYTES - rem)
            k = max(0, min(n_kf - 1, round((delta - 4) / KF_BYTES)))
            return fid, k, rem

        # Project64 Toki cheats are almost always authored for USA v1.0 (anim offsets +0x60 vs Rev 1).
        shifts = (-0x60, 0) if self._is_rev1_rom else ((0, 0x60) if self._is_v10_rom else (0, -0x60, 0x60))
        best: Optional[Tuple[int, int, int]] = None
        for sh in shifts:
            hit = _probe(rom_addr + sh)
            if hit is None:
                continue
            if hit[2] == 0:
                return hit[0], hit[1]
            if best is None or hit[2] < best[2]:
                best = hit
        if best is not None:
            return best[0], best[1]
        return None


_TOKI_SKIP_SEGS = {
    "moves", "move hacks", "move hack", "code", "tokis", "toki's", "toki mods", "toki",
    "misc", "miscellaneous", "damage mods", "damage", "distance", "left/right", "left-right",
    "raw", "smackdown!", "smackdown", "ecw", "wcw", "wwf", "all players",
    "p1-p2", "p2-p1", "p3-p4", "p4-p3", "p1", "p2", "p3", "p4",
    "player 1", "player 2", "player 3", "player 4",
    "part 1", "part 2", "part 3", "part 4",
}


def parse_toki_cheats(entries: List[CheatEntry]) -> List[TokiMoveHack]:
    """Group Project64 .cht Move Hack entries (including sibling Toki/Header/Record/Damage cheats)
    into complete TokiMoveHack descriptors across all 4 player streams."""
    by_move: Dict[str, TokiMoveHack] = {}

    for ch in entries:
        parts = [p.strip() for p in re.split(r"[\\/]", ch.name) if p.strip()]
        low_parts = [p.lower() for p in parts]
        in_move_hacks = any(
            p in ("move hacks", "move hack", "toki 1 edits", "toki 1 effects", "toki 1", "toki")
            or "toki 1" in p
            for p in low_parts
        )

        has_toki_code = any((c & 0x00FFFFFF) in _TOKI_STREAM_BY_REG for c, _ in ch.pairs)
        has_anim_meta = any(
            ((c >> 24) & 0xFF) in (0x80, 0x81)
            and (
                _V10_ANIM_HDR_BASE <= (0x80000000 | (c & 0x00FFFFFF)) < _V10_ANIM_HDR_END
                or _V10_ANIM_REC_BASE <= (0x80000000 | (c & 0x00FFFFFF)) < _V10_ANIM_REC_END
                or _V10_P1_MX_RECS <= (0x80000000 | (c & 0x00FFFFFF)) < _V10_P1_MX_RECS_END
            )
            for c, _ in ch.pairs
        )
        if not has_toki_code and not (in_move_hacks and has_anim_meta):
            continue

        # Infer wrestler & move name from cheat path:
        # e.g. "Moves\Move Hacks\RAW\John Cena\F-U\P1-P2" -> wrestler="John Cena", move="F-U"
        # e.g. "Moves\Move Hacks\ECW\CM Punk\Go To Sleep\Damage Mods" -> wrestler="CM Punk", move="Go To Sleep"
        clean_parts = [p for p in parts if p.lower() not in _TOKI_SKIP_SEGS]
        if len(clean_parts) >= 2:
            wrestler_hint = clean_parts[0]
            move_name = clean_parts[1]
        elif len(clean_parts) == 1:
            wrestler_hint = ""
            move_name = clean_parts[0]
        else:
            wrestler_hint = ""
            move_name = ch.name

        key = f"{wrestler_hint.lower()}::{move_name.lower()}"
        hack = by_move.get(key)
        if hack is None:
            hack = TokiMoveHack(
                name=move_name,
                slug=_slugify(move_name),
                wrestler_hint=wrestler_hint,
            )
            by_move[key] = hack

        # Track all 4 player streams independently + carry forward last HI per (stream, anim_fid)
        # so LO-only writes (8106B462 reusing prior 8106B460 HI bank) are never dropped!
        cur_anim = [0, 0, 0, 0]
        cur_frame = [-1, -1, -1, -1]
        last_hi: Dict[Tuple[int, int], int] = {}
        # (stream_idx, anim_fid, frame) -> [hi, lo]
        splice_map: Dict[Tuple[int, int, int], List[Optional[int]]] = {}
        seen_splices_for_fid: Dict[int, set] = {
            af: {(s.frame, s.rom_addr) for s in sps}
            for af, sps in hack.splices_by_fid.items()
        }

        for code, val in ch.pairs:
            op = (code >> 24) & 0xFF
            lo24 = code & 0x00FFFFFF
            vaddr = 0x80000000 | lo24

            if op == 0xD1 and lo24 in (0x15AF50, 0x15B2A8, 0x15B600, 0x15B958):
                if hack.roster_id_hint == 0:
                    hack.roster_id_hint = val
                continue

            reg_info = _TOKI_STREAM_BY_REG.get(lo24)
            if reg_info is not None:
                si, kind = reg_info
                if op == 0xD1 and kind == "anim":
                    cur_anim[si] = val
                elif op == 0xD1 and kind == "frame":
                    cur_frame[si] = val
                elif op == 0x81 and kind == "hi" and cur_anim[si] >= NM_ANIM0 and cur_frame[si] >= 0:
                    last_hi[(si, cur_anim[si])] = val
                    splice_map.setdefault((si, cur_anim[si], cur_frame[si]), [None, None])[0] = val
                elif op == 0x81 and kind == "lo" and cur_anim[si] >= NM_ANIM0 and cur_frame[si] >= 0:
                    slot_hl = splice_map.setdefault((si, cur_anim[si], cur_frame[si]), [None, None])
                    slot_hl[1] = val
                    if slot_hl[0] is None and (si, cur_anim[si]) in last_hi:
                        slot_hl[0] = last_hi[(si, cur_anim[si])]
                continue

            # Parse 0x2BE anim header patches (0x80324FC0..0x8032AA2B), 4 bytes per anim
            if op in (0x80, 0x81) and _V10_ANIM_HDR_BASE <= vaddr < _V10_ANIM_HDR_END:
                delta = vaddr - _V10_ANIM_HDR_BASE
                fid = NM_ANIM0 + (delta // 4)
                off = delta % 4
                hp = hack.hdr_patches.setdefault(fid, {})
                if op == 0x81 and off <= 2:
                    hp[off] = (val >> 8) & 0xFF
                    hp[off + 1] = val & 0xFF
                elif op == 0x80:
                    hp[off] = val & 0xFF
                continue

            # Parse 0x2BF anim record patches (0x8029A090..0x802CCE63), 36 bytes per anim
            if op in (0x80, 0x81) and _V10_ANIM_REC_BASE <= vaddr < _V10_ANIM_REC_END:
                delta = vaddr - _V10_ANIM_REC_BASE
                fid = NM_ANIM0 + (delta // 36)
                off = delta % 36
                rp = hack.rec_patches.setdefault(fid, {})
                if op == 0x81 and off <= 34:
                    rp[off] = (val >> 8) & 0xFF
                    rp[off + 1] = val & 0xFF
                elif op == 0x80:
                    rp[off] = val & 0xFF
                continue

            # Parse P1 per-slot 0x1EF Damage Mod patches (0x800AB5C0..0x800ADEFF), 36 bytes per slot
            if op in (0x80, 0x81) and _V10_P1_MX_RECS <= vaddr < _V10_P1_MX_RECS_END:
                delta = vaddr - _V10_P1_MX_RECS
                sl_i = delta // 36
                off = delta % 36
                if 0 <= sl_i < 292:
                    sp_rec = hack.slot_rec_patches.setdefault(sl_i, {})
                    if op == 0x81 and off <= 34:
                        sp_rec[off] = (val >> 8) & 0xFF
                        sp_rec[off + 1] = val & 0xFF
                    elif op == 0x80:
                        sp_rec[off] = val & 0xFF

        # Collect complete (hi, lo) splices per anim_fid (deduplicated across P1-P2 / P2-P1 / P3-P4)
        for (_si, af, fr), (hi, lo) in sorted(splice_map.items()):
            if hi is not None and lo is not None:
                rom_addr = (hi << 16) | lo
                seen_set = seen_splices_for_fid.setdefault(af, set())
                if (fr, rom_addr) not in seen_set:
                    seen_set.add((fr, rom_addr))
                    hack.splices_by_fid.setdefault(af, []).append(TokiSplice(frame=fr, rom_addr=rom_addr))

    # Finalize legacy base_anim_fid/splices/partner_anim_fid fields for scanner deduplication
    out_hacks: List[TokiMoveHack] = []
    for h in by_move.values():
        fids = sorted(h.splices_by_fid.keys())
        if not fids:
            # Also allow pure header/record-patched move hacks if they name an anim fid
            fids = sorted(set(h.hdr_patches.keys()) | set(h.rec_patches.keys()))
        if not fids:
            continue
        h.base_anim_fid = fids[0]
        h.splices = list(h.splices_by_fid.get(fids[0], []))
        if len(fids) >= 2:
            h.partner_anim_fid = fids[1]
            h.partner_splices = list(h.splices_by_fid.get(fids[1], []))
        out_hacks.append(h)
    return out_hacks


def parse_toki_txt(text: str, wrestler_hint: str = "") -> List[TokiMoveHack]:
    """Parse standalone Move Hacks.txt files (like SF2 Move Hacks.txt or Ch64 Move Hacks.txt)."""
    blocks = re.split(r"={5,}", text)
    entries: List[CheatEntry] = []
    for i, blk in enumerate(blocks):
        pairs = [(int(a, 16), int(v, 16)) for a, v in _GS_PAIR_RE.findall(blk)]
        if not pairs:
            continue
        title = ""
        for ln in blk.splitlines():
            s = ln.strip()
            if not s or _GS_PAIR_RE.search(s) or s.lower().startswith("credit"):
                continue
            if "move hacks" in s.lower():
                continue
            # Take first descriptive line as move title
            title = re.sub(r"\s*\([^)]*\)", "", s).strip()
            break
        if not title:
            title = f"Custom Move {i + 1}"
        # If no wrestler_hint given, look for known character hints in block text (e.g. "Ken/Ryu")
        inferred = wrestler_hint
        if not inferred:
            low_b = blk.lower()
            for tok in ("ryu", "ken", "guile", "chun", "zangief", "vega", "sagat", "akuma", "bison", "blanka", "dhalsim", "balrog"):
                if tok in low_b:
                    inferred = tok
                    break
        wh = re.sub(r"[\\/]+", "_", inferred).strip("_")
        cname = f"Move Hacks\\{wh}\\{title}\\Code" if wh else f"Move Hacks\\{title}\\Code"
        entries.append(CheatEntry(name=cname, pairs=pairs))
    return parse_toki_cheats(entries)


def _splice_anim_bytes(
    idx: StockMoveIndex,
    base_fid: int,
    splices: List[TokiSplice],
    hdr_patch: Optional[Dict[int, int]] = None,
) -> Optional[bytes]:
    """Compile a base No Mercy ROM animation + 0x2BE header patches + sorted Toki splices into one .bin.

    Accounts for N64's double-buffered animation stream pre-load (wrs_start_slot_animation loads
    kf 0 and kf 1 before frame 0 renders, so a Toki write at frame F replaces keyframe
    `dst_kf = 2 + ((F + 1) // 2)`) and expands the keyframe buffer when 0x2BE extends frame count.
    """
    base_data = idx.rom.raw_bytes(base_fid)
    if len(base_data) < 4 + KF_BYTES:
        return None
    hdr = bytearray(base_data[:4])
    if hdr_patch:
        for off, b in hdr_patch.items():
            if 0 <= off < 4:
                hdr[off] = b & 0xFF

    n_kf = (len(base_data) - 4) // KF_BYTES
    kfs = [base_data[4 + i * KF_BYTES : 4 + (i + 1) * KF_BYTES] for i in range(n_kf)]

    # Expand keyframe buffer if 0x2BE header patch extends the animation's frame count
    new_frames = struct.unpack_from(">H", hdr, 2)[0]
    need_kf = max(n_kf, (new_frames // 2) + 3) if new_frames > 0 else n_kf
    if need_kf > len(kfs):
        pad_kf = kfs[-1]
        kfs.extend([pad_kf] * (need_kf - len(kfs)))
        n_kf = len(kfs)

    if splices:
        ordered = sorted(splices, key=lambda s: s.frame)
        # Deduplicate same-frame splices (keep last)
        dedup: List[TokiSplice] = []
        for sp in ordered:
            if dedup and dedup[-1].frame == sp.frame:
                dedup[-1] = sp
            else:
                dedup.append(sp)

        for si, sp in enumerate(dedup):
            resolved = idx.resolve_toki_rom_addr(sp.rom_addr)
            if resolved is None:
                continue
            donor_fid, donor_kf0 = resolved
            donor_data = idx.rom.raw_bytes(donor_fid)
            donor_n_kf = (len(donor_data) - 4) // KF_BYTES
            dst_start = max(0, min(n_kf - 1, 2 + ((sp.frame + 1) // 2)))
            dst_end = (
                max(dst_start, min(n_kf, 2 + ((dedup[si + 1].frame + 1) // 2)))
                if si + 1 < len(dedup)
                else n_kf
            )
            for dk in range(dst_end - dst_start):
                sk = donor_kf0 + dk
                if sk >= donor_n_kf:
                    break
                kfs[dst_start + dk] = donor_data[4 + sk * KF_BYTES : 4 + (sk + 1) * KF_BYTES]

    return bytes(hdr) + b"".join(kfs)


def _patched_record(idx: StockMoveIndex, fid: int, rec_patches: Dict[int, Dict[int, int]]) -> bytes:
    rec = bytearray(idx.record_for_anim(fid))
    rp = rec_patches.get(fid)
    if rp:
        for off, b in rp.items():
            if 0 <= off < 36:
                rec[off] = b & 0xFF
    return bytes(rec)


def _resolve_hack_canonical_move(
    idx: StockMoveIndex,
    hack: TokiMoveHack,
) -> Tuple[int, int, int, int]:
    """Identify canonical (m_base, sub_k, af0, anim_count) for a TokiMoveHack without ever swapping
    attacker and victim animations.

    Returns (m_base, sub_k, af0, anim_count):
      - Standard moves: sub_k=0, af0=attacker fid, anim_count=2 (or 3 for double-teams)
      - Running grapples (slots 104/105): sub_k=0, af0=lunge fid, anim_count=5 (lunge + 2 sides x 2)
      - MU_DERIVED sub-moves (e.g. catch slam m+2): sub_k=2, af0=sub-move attacker fid, anim_count=2
    """
    spliced = sorted(hack.splices_by_fid.keys())
    touched = sorted(set(hack.splices_by_fid.keys()) | set(hack.hdr_patches.keys()) | set(hack.rec_patches.keys()))
    if not touched:
        af = hack.base_anim_fid
        return idx.move_id_for_anim(af), 0, af, 2
    # Prefer fids that actually have Toki splices over auxiliary header/record-only fids
    primary_pool = spliced if spliced else touched

    # 1. Exact primary (sub_k == 0) attacker entry in 0x1F0
    for f in primary_pool:
        ex = idx.anim_to_exact.get(f)
        if ex is not None and ex[1] == 0:
            m_base = ex[0]
            af0 = f
            # Running grapple (slots 104/105 -> 5 contiguous anims)
            if set(idx.legal_slots_for_move(m_base)) & _RUNNING_GRAPPLE_SLOTS:
                return m_base, 0, af0, 5
            # Hold move with GOES_ON_MASK: grab is always 2 anims; af0+2..+9 belong to "then" continuation!
            if idx.move_flags(m_base) & GOES_ON_MASK:
                return m_base, 0, af0, 2
            # Multi-anim move (e.g. double-team victim at af0+2)
            max_rel = max((t - af0) for t in primary_pool if 0 <= (t - af0) < 8)
            count = max(2, max_rel + 1) if max_rel >= 2 else 2
            return m_base, 0, af0, count

    # 2. Exact sub-move (sub_k > 0) attacker entry in 0x1F0 (MUST run before victim `f-1` fallback
    #    so e.g. Batista Spinebuster 0x3A83 = 3490+2 isn't misread as victim of unrelated 0x3A82!)
    for f in primary_pool:
        ex = idx.anim_to_exact.get(f)
        if ex is not None and ex[1] > 0:
            m_base, sub_k = ex
            af_base = idx.move_fid0(m_base)
            # Running grapple (e.g. Throwback 3710 -> af_base=0x4181 lunge, 3712 -> 0x4182 = af_base+1!)
            if af_base >= NM_ANIM0 and (set(idx.legal_slots_for_move(m_base)) & _RUNNING_GRAPPLE_SLOTS):
                return m_base, 0, af_base, 5
            # Hold continuation (e.g. Anaconda Vice 11630 grab + 11631 hold loop 0x3DB9..0x3DC0)
            if sub_k == 1 and (idx.move_flags(m_base) & GOES_ON_MASK) and af_base >= NM_ANIM0:
                return m_base, 0, af_base, 2
            # MU_DERIVED sub-move (e.g. Island Drop 3182 = 3180+2, Spinebuster 3492 = 3490+2)
            return m_base, sub_k, f, 2

    # 3. Victim-first / victim-only fallback: f - 1 is attacker in 0x1F0
    #    (fixes swapped Batista Bomb 0x378E, Orton Backbreaker 0x3885, Christian Reverse Backbreaker 0x3891!)
    for f in primary_pool:
        ex = idx.anim_to_exact.get(f - 1)
        if ex is not None:
            m_base, sub_k = ex
            af0 = f - 1
            af_base = idx.move_fid0(m_base)
            if af_base >= NM_ANIM0 and (set(idx.legal_slots_for_move(m_base)) & _RUNNING_GRAPPLE_SLOTS):
                return m_base, 0, af_base, 5
            if sub_k == 1 and (idx.move_flags(m_base) & GOES_ON_MASK) and af_base >= NM_ANIM0:
                return m_base, 0, af_base, 2
            return m_base, sub_k, af0, 2

    # 4. Check if touched fids fall inside a hold continuation range (cfid..cfid+7) or running-grapple range (af0..af0+4)
    for f in primary_pool:
        for back in range(1, 8):
            ex = idx.anim_to_exact.get(f - back)
            if ex is not None:
                m_base, sub_k = ex
                af_base = idx.move_fid0(m_base)
                if sub_k == 1 and (idx.move_flags(m_base) & GOES_ON_MASK) and af_base >= NM_ANIM0:
                    return m_base, 0, af_base, 2
                if sub_k == 0 and af_base >= NM_ANIM0:
                    if set(idx.legal_slots_for_move(m_base)) & _RUNNING_GRAPPLE_SLOTS:
                        return m_base, 0, af_base, 5
                    if idx.move_flags(m_base) & GOES_ON_MASK:
                        return m_base, 0, af_base, 2
                    return m_base, 0, af_base, min(8, max(2, back + 1))

    af = primary_pool[0]
    return idx.move_id_for_anim(af), 0, af, 2


def bake_toki_move(idx: StockMoveIndex, hack: TokiMoveHack) -> Optional[BakedMove]:
    """Compile a TokiMoveHack into a complete BakedMove with exact headers, records, splices,
    multi-anim support (running grapples / double teams), hold continuations, and Damage Mods."""
    m_base, sub_k, af0, anim_count = _resolve_hack_canonical_move(idx, hack)
    base_move_id = m_base + sub_k

    def _compile_fid(fid: int) -> Optional[Tuple[bytes, bytes]]:
        sps = hack.splices_by_fid.get(fid, [])
        hp = hack.hdr_patches.get(fid)
        blob = _splice_anim_bytes(idx, fid, sps, hdr_patch=hp)
        if blob is None:
            return None
        return blob, _patched_record(idx, fid, hack.rec_patches)

    compiled_anims: List[bytes] = []
    compiled_recs: List[bytes] = []
    for k in range(anim_count):
        res = _compile_fid(af0 + k)
        if res is None:
            if k == 0:
                return None
            # Safe fallback to anim0 if an anim slot is missing
            compiled_anims.append(compiled_anims[0])
            compiled_recs.append(compiled_recs[0])
        else:
            compiled_anims.append(res[0])
            compiled_recs.append(res[1])

    # Compile hold continuation ("then") 8-anim run when base move chains into m_base + 1 (GOES_ON_MASK)
    then_anims: Optional[List[bytes]] = None
    then_recs: Optional[List[bytes]] = None
    if sub_k == 0 and (idx.move_flags(m_base) & GOES_ON_MASK):
        cfid = idx.move_fid0(m_base + 1)
        if cfid >= NM_ANIM0:
            # Only emit "then" if the hack actually modifies at least one continuation anim (or base hold)
            ta: List[bytes] = []
            tr: List[bytes] = []
            ok_then = True
            for k in range(8):
                cres = _compile_fid(cfid + k)
                if cres is None:
                    ok_then = False
                    break
                ta.append(cres[0])
                tr.append(cres[1])
            if ok_then:
                then_anims, then_recs = ta, tr

    return BakedMove(
        slug=hack.slug,
        display_name=hack.name,
        base_move_id=base_move_id,
        anim0=compiled_anims[0],
        anim1=compiled_anims[1],
        rec0=compiled_recs[0],
        rec1=compiled_recs[1],
        anims=compiled_anims,
        recs=compiled_recs,
        then_anims=then_anims,
        then_recs=then_recs,
        parent_move_id=m_base if sub_k > 0 else 0,
        sub_k=sub_k,
        slot_rec_patches={k: dict(v) for k, v in hack.slot_rec_patches.items()},
    )


def _write_baked_entry(moves_dir: str, slug: str, bm: BakedMove) -> dict:
    """Write all anim .bin files for one BakedMove and return its movex.json entry dict."""
    anims_list = bm.anims if (bm.anims and len(bm.anims) >= 2) else [bm.anim0, bm.anim1]
    recs_list = bm.recs if (bm.recs and len(bm.recs) == len(anims_list)) else [bm.rec0, bm.rec1]
    anim_files: List[str] = []
    for k, blob in enumerate(anims_list):
        fk = f"anims/{slug}_{k}.bin"
        with open(os.path.join(moves_dir, fk), "wb") as fp:
            fp.write(blob)
        anim_files.append(fk)
    entry: dict = {
        "about": f"Baked custom move '{bm.display_name}' (isolated to this wrestler; stock moves untouched)",
        "on": bm.base_move_id,
        "anims": anim_files,
        "records": [r.hex() for r in recs_list],
    }
    if bm.then_anims and bm.then_recs and len(bm.then_anims) in (4, 8):
        tf_list: List[str] = []
        for k, tb in enumerate(bm.then_anims):
            tf = f"anims/{slug}_then_{k}.bin"
            with open(os.path.join(moves_dir, tf), "wb") as fp:
                fp.write(tb)
            tf_list.append(tf)
        entry["then"] = {
            "anims": tf_list,
            "records": [tr.hex() for tr in bm.then_recs],
        }
    return entry


def _wire_baked_move_into_slots(
    slots: List[List],
    slug: str,
    bm: BakedMove,
    base_moveset_slots: Optional[List[List]],
    move_idx: Optional[StockMoveIndex],
    claimed_slots: set,
) -> bool:
    """Wire a BakedMove into slots[0..291], supporting exact equipped slot matches, MU_DERIVED
    sub-moves (e.g. Irish Whip Catch slam at slot 87), and legal slot fallback."""
    placed = False
    ref_slots = base_moveset_slots if (base_moveset_slots is not None and len(base_moveset_slots) == 292) else slots

    # 1. MU_DERIVED sub-move (e.g. Island Drop 3182 = 3180+2 on derived slot 87, keeping slot 86 = 3180 lunge!)
    if bm.sub_k > 0 and bm.parent_move_id > 0 and move_idx is not None:
        for i, sl in enumerate(ref_slots):
            if isinstance(sl[0], int) and sl[0] == bm.parent_move_id:
                d_slot = move_idx.derived_slot_for(i, bm.sub_k)
                if d_slot is not None and 0 <= d_slot < 292:
                    slots[d_slot] = [f"own:{slug}", sl[1], sl[2], sl[3]]
                    claimed_slots.add(d_slot)
                    placed = True
        if not placed:
            for p_slot in move_idx.legal_slots_for_move(bm.parent_move_id):
                d_slot = move_idx.derived_slot_for(p_slot, bm.sub_k)
                if d_slot is not None and 0 <= d_slot < 292 and d_slot not in claimed_slots:
                    slots[d_slot] = [f"own:{slug}", 0, 0, 0]
                    claimed_slots.add(d_slot)
                    placed = True
                    break
        return placed

    # 2. Exact match in equipped base_moveset_slots (preserving f2/f3/f4 special/finisher flags!)
    if base_moveset_slots is not None and len(base_moveset_slots) == 292:
        for i, sl in enumerate(base_moveset_slots):
            if isinstance(sl[0], int) and sl[0] == bm.base_move_id:
                slots[i] = [f"own:{slug}", sl[1], sl[2], sl[3]]
                claimed_slots.add(i)
                placed = True
    else:
        for i, sl in enumerate(slots):
            if isinstance(sl[0], int) and sl[0] == bm.base_move_id:
                slots[i] = [f"own:{slug}", sl[1], sl[2], sl[3]]
                claimed_slots.add(i)
                placed = True

    # 3. Fallback: first unclaimed legal slot from No Mercy's ROM LAYOUT/VALS table
    if not placed and move_idx is not None:
        for slot in move_idx.legal_slots_for_move(bm.base_move_id):
            if 0 <= slot < 292 and slot not in claimed_slots:
                slots[slot] = [f"own:{slug}", 0, 0, 0]
                claimed_slots.add(slot)
                placed = True
                break
    return placed


def write_wrestler_own_moves(
    wrestler_dir: str,
    baked_moves: List[BakedMove],
    base_moveset_slots: Optional[List[List]] = None,
    move_idx: Optional[StockMoveIndex] = None,
) -> int:
    """Write moves/anims/*.bin, moves/movex.json, and moves.json into wrestler_dir.

    Uses null (SLOT_KEEP) for all untouched slots so the wrestler's packed moveset stays
    100% intact while every baked Toki custom move is wired into its exact legal/derived slot(s),
    along with any per-slot 0x1EF Damage Mod record edits.
    Strictly additive and scoped to this wrestler folder only.
    Returns number of moves written.
    """
    if not baked_moves:
        return 0
    moves_dir = os.path.join(wrestler_dir, "moves")
    anims_dir = os.path.join(moves_dir, "anims")
    os.makedirs(anims_dir, exist_ok=True)

    movex_obj: Dict[str, dict] = {}
    wired_entries: List[Tuple[str, BakedMove]] = []
    used_slugs = set()
    merged_records: Dict[str, Dict[str, int]] = {}
    for bm in baked_moves:
        slug = bm.slug
        n = 2
        while slug in used_slugs:
            slug = f"{bm.slug}_{n}"
            n += 1
        used_slugs.add(slug)

        movex_obj[slug] = _write_baked_entry(moves_dir, slug, bm)
        wired_entries.append((slug, bm))
        for sl_i, patch in bm.slot_rec_patches.items():
            dst = merged_records.setdefault(str(sl_i), {})
            for boff, bval in patch.items():
                dst[str(boff)] = int(bval)

    with open(os.path.join(moves_dir, "movex.json"), "w", encoding="utf-8") as fp:
        json.dump({"moves": movex_obj}, fp, indent=2)

    new_slots = [[None, 0, 0, 0] for _ in range(292)]
    claimed_slots = set()
    wired_count = 0
    for slug, bm in wired_entries:
        if _wire_baked_move_into_slots(new_slots, slug, bm, base_moveset_slots, move_idx, claimed_slots):
            wired_count += 1

    if wired_count > 0 or merged_records:
        mj: dict = {
            "about": "Custom wrestler moveset wiring baked own:<move> entries (null slots keep packed moveset; stock moves untouched)",
            "slots": new_slots,
        }
        if merged_records:
            mj["records"] = merged_records
        with open(os.path.join(wrestler_dir, "moves.json"), "w", encoding="utf-8") as fp:
            json.dump(mj, fp, indent=2)

    return len(movex_obj)


# ================================================================================================
# Universal No Mercy / NMPlus V3 ROM-Hack Moveset & Custom-Animation Porter
# ================================================================================================

@dataclass
class RomMoveTables:
    """Parsed move/animation layout & data tables for a No Mercy or NMPlus V3 ROM."""
    ar: AkiRom
    delta: int
    layout: List[Tuple[int, List[int]]]   # 157 x (slot, [c0, c1, c2, c3])
    widths: List[int]                     # ncat index bit-widths
    vals: List[List[int]]                 # ncat x (1 << width) move IDs
    slot_legal_moves: Dict[int, List[int]]
    f69: bytes
    f1f0_raw: bytes
    f1f1_raw: bytes
    f1ef: bytes
    f2bf: bytes
    f1f0: Tuple[int, ...]                 # s16[]
    f1f1: Tuple[int, ...]                 # s16[]
    total_bits: int

    def anim_bytes(self, fid: int) -> bytes:
        # AKI animation files are streamed uncompressed via DMA (anim_stream); NEVER LZSS-decompress!
        if fid < NM_ANIM0 or fid >= self.ar.count:
            return b""
        return self.ar.raw_bytes(fid)

    def anim_rec(self, fid: int) -> bytes:
        idx = fid - NM_ANIM0
        if idx >= 0 and (idx + 1) * 36 <= len(self.f2bf):
            return self.f2bf[idx * 36 : (idx + 1) * 36]
        return bytes(36)

    def move_rec(self, move_id: int) -> bytes:
        if 0 <= move_id < len(self.f1f1):
            r = self.f1f1[move_id]
            if r >= 0 and (r + 1) * 36 <= len(self.f1ef):
                return self.f1ef[r * 36 : (r + 1) * 36]
        return b""

    def move_flags(self, move_id: int) -> int:
        rec = self.move_rec(move_id)
        return struct.unpack_from(">I", rec, 32)[0] if len(rec) == 36 else 0

    def move_fid0(self, move_id: int) -> int:
        if 0 <= move_id < len(self.f1f0):
            v = self.f1f0[move_id]
            if v != 0:
                return v + 0x3322
        return 0


def _va_to_rom_off(va: int) -> Optional[int]:
    """Translate No Mercy / NMPlus V3 KSEG0 virtual address to ROM file offset."""
    if 0x80000400 <= va < 0x801C0000:
        return va - 0x80000400 + 0x1000
    # NMPlus V3 extended code/data segment (loaded at 0x80400FF0 from ROM 0x1BD1D0)
    if 0x80400FF0 <= va < 0x80600000:
        return va - 0x80400FF0 + 0x1BD1D0
    return None


def read_nm_move_tables(ar: AkiRom) -> Optional[RomMoveTables]:
    """Auto-detect and read LAYOUT/WIDTHS/VALS and move/anim tables from any NM / NMPlus V3 ROM."""
    rom = ar.rom
    n_rom = len(rom)

    def _r32(va: int) -> int:
        o = _va_to_rom_off(va)
        return struct.unpack_from(">I", rom, o)[0] if o is not None and o + 4 <= n_rom else 0

    def _r16(va: int) -> int:
        o = _va_to_rom_off(va)
        return struct.unpack_from(">H", rom, o)[0] if o is not None and o + 2 <= n_rom else 0

    def _s16(va: int) -> int:
        o = _va_to_rom_off(va)
        return struct.unpack_from(">h", rom, o)[0] if o is not None and o + 2 <= n_rom else -1

    for delta in (0, 0xA0):
        lay = _r32(0x800442DC + delta)
        if _va_to_rom_off(lay) is None:
            continue
        layout: List[Tuple[int, List[int]]] = []
        p = lay
        while len(layout) < 300:
            slot = _s16(p)
            if slot < 0 or slot >= 292:
                break
            cs = [_s16(p + 2 + 2 * i) for i in range(4)]
            if any(c < 0 or c > 256 for c in cs):
                layout.clear()
                break
            layout.append((slot, cs))
            p += 10
        if len(layout) < 100:
            continue
        ncat = max(c for _, cs in layout for c in cs) + 1
        widths: List[int] = []
        vals: List[List[int]] = []
        ok = True
        for c in range(ncat):
            w = _s16(0x800442E4 + delta + 2 * c)
            t = _r32(0x80045500 + delta + 4 * c)
            if not (0 <= w <= 12) or _va_to_rom_off(t) is None:
                ok = False
                break
            widths.append(w)
            vals.append([_r16(t + 2 * k) for k in range(1 << w)])
        if not ok:
            continue

        slot_legal: Dict[int, List[int]] = {}
        for sl, cs in layout:
            seen = set()
            lst: List[int] = []
            for c in cs:
                for v in vals[c]:
                    if v not in (0, 0xFFFF) and v not in seen:
                        seen.add(v)
                        lst.append(v)
            slot_legal[sl] = lst

        f69 = ar.file(NM_MOVE_NAMES)
        f1f0_raw = ar.file(NM_MOVE_TABLE)
        f1f1_raw = ar.file(NM_MOVE_RECIX)
        f1ef = ar.file(NM_MOVE_RECS)
        f2bf = ar.file(NM_ANIM_RECS)
        f1f0 = struct.unpack(f">{len(f1f0_raw) // 2}h", f1f0_raw) if f1f0_raw else ()
        f1f1 = struct.unpack(f">{len(f1f1_raw) // 2}h", f1f1_raw) if f1f1_raw else ()
        total_bits = sum(max(widths[c] for c in cs) + 5 for _, cs in layout)
        return RomMoveTables(
            ar=ar,
            delta=delta,
            layout=layout,
            widths=widths,
            vals=vals,
            slot_legal_moves=slot_legal,
            f69=f69,
            f1f0_raw=f1f0_raw,
            f1f1_raw=f1f1_raw,
            f1ef=f1ef,
            f2bf=f2bf,
            f1f0=f1f0,
            f1f1=f1f1,
            total_bits=total_bits,
        )
    return None


def _is_valid_anim_blob(data: bytes) -> bool:
    if len(data) < 4 + KF_BYTES:
        return False
    _, nfr = struct.unpack_from(">HH", data, 0)
    if nfr == 0 or nfr > 1200:
        return False
    return len(data) >= 4 + max(1, nfr // 2) * KF_BYTES


@dataclass
class PortedCustomMove:
    slug: str
    on_move_id: int
    anim0: bytes
    anim1: bytes
    rec0: bytes
    rec1: bytes
    then_anims: Optional[List[bytes]] = None
    then_recs: Optional[List[bytes]] = None


@dataclass
class PortedRomMoveset:
    packed_216: bytes                         # Valid Stock NM 184B moves + 32B abilities
    slots: List[List]                         # 292 x [int_or_own_str, f2, f3, f4]
    records: Dict[str, Dict[str, int]]        # {"<slot>": {"<b>": val}, "c<slot>": {...}}
    custom_moves: Dict[str, PortedCustomMove] # slug -> PortedCustomMove
    stock_matched: int = 0
    custom_count: int = 0
    needs_moves_json: bool = False


class RomMovesetPorter:
    """Universal moveset & custom-animation porter from any No Mercy / NMPlus V3 ROM hack to Stock NM."""

    def __init__(
        self,
        mod_rom: AkiRom,
        stock_rom: AkiRom,
        extra_rec_patches: Optional[Dict[int, Dict[int, int]]] = None,
    ):
        self.mod_rom = mod_rom
        self.stock_rom = stock_rom
        self.mod_tbl = read_nm_move_tables(mod_rom)
        self.stock_tbl = read_nm_move_tables(stock_rom)
        if self.mod_tbl is None or self.stock_tbl is None:
            raise ValueError("Could not locate No Mercy move layout tables in ROM")

        # Apply optional Toki-1 global 0x2BF animation-record patches onto this mod's in-memory
        # f2bf copy so any modified move timing/damage bakes into per-wrestler moves/movex.json.
        if extra_rec_patches and self.mod_tbl.f2bf:
            buf = bytearray(self.mod_tbl.f2bf)
            n_buf = len(buf)
            for fid, byte_map in extra_rec_patches.items():
                idx = fid - NM_ANIM0
                base_off = idx * 36
                if idx < 0 or base_off + 36 > n_buf:
                    continue
                for off, val in byte_map.items():
                    if 0 <= off < 36:
                        buf[base_off + off] = int(val) & 0xFF
            self.mod_tbl.f2bf = bytes(buf)

        self.layout_differs = (
            self.mod_tbl.total_bits != self.stock_tbl.total_bits
            or self.mod_tbl.widths != self.stock_tbl.widths
            or self.mod_tbl.vals != self.stock_tbl.vals
            or self.mod_tbl.f1f0_raw != self.stock_tbl.f1f0_raw
        )

        # 1. Exact stock triple map: (0x69[20B], 0x1F0[20B], 0x1F1[20B]) -> stock_move_id (multiple of 10)
        st = self.stock_tbl
        self._stock_triples: Dict[Tuple[bytes, bytes, bytes], int] = {}
        n_st_blk = min(len(st.f69), len(st.f1f0_raw), len(st.f1f1_raw)) // 20
        for i in range(n_st_blk):
            key = (
                st.f69[20 * i : 20 * i + 20],
                st.f1f0_raw[20 * i : 20 * i + 20],
                st.f1f1_raw[20 * i : 20 * i + 20],
            )
            if key not in self._stock_triples:
                self._stock_triples[key] = i * 10

        # 2. Stock animation content hash -> list of stock move_ids (for detecting unchanged stock anims
        #    that were merely renumbered or had 0x69/0x1F1 tweaked in NMPlus V3!)
        self._anim_sig_cache_stock: Dict[int, bytes] = {}
        self._anim_sig_cache_mod: Dict[int, bytes] = {}
        self._stock_by_anim_sig: Dict[Tuple[bytes, bytes], List[int]] = {}
        self._all_stock_moves: List[int] = []
        seen_st = set()
        for lst in st.slot_legal_moves.values():
            for m in lst:
                if m not in seen_st and 0 < m < len(st.f1f0):
                    seen_st.add(m)
                    self._all_stock_moves.append(m)
                    fid0 = st.move_fid0(m)
                    if fid0 >= NM_ANIM0:
                        sig = (self._anim_sig(st, fid0, True), self._anim_sig(st, fid0 + 1, True))
                        self._stock_by_anim_sig.setdefault(sig, []).append(m)

        # Cache of (mod_fid -> bool) whether mod_rom anim & 0x2BF match stock_rom at st_fid
        self._anim_same_cache: Dict[Tuple[int, int], bool] = {}

    def _anim_sig(self, tbl: RomMoveTables, fid: int, is_stock: bool) -> bytes:
        cache = self._anim_sig_cache_stock if is_stock else self._anim_sig_cache_mod
        s = cache.get(fid)
        if s is not None:
            return s
        b = tbl.anim_bytes(fid)
        r = tbl.anim_rec(fid)
        h = hashlib.sha1(b + r).digest() if b else b""
        cache[fid] = h
        return h

    def _anims_identical(self, mod_fid: int, st_fid: int, count: int = 2) -> bool:
        mt, st = self.mod_tbl, self.stock_tbl
        for k in range(count):
            key = (mod_fid + k, st_fid + k)
            same = self._anim_same_cache.get(key)
            if same is None:
                same = (
                    mt.anim_bytes(mod_fid + k) == st.anim_bytes(st_fid + k)
                    and mt.anim_rec(mod_fid + k) == st.anim_rec(st_fid + k)
                )
                self._anim_same_cache[key] = same
            if not same:
                return False
        return True

    def _pick_stock_base(self, slot: int, mod_rec: bytes, mod_goes_on: int) -> int:
        """Choose the best legal Stock No Mercy base move ID ('on') for a custom move in `slot`."""
        st = self.stock_tbl
        mod_flags = struct.unpack_from(">I", mod_rec, 32)[0] if len(mod_rec) == 36 else 0
        want_cont = bool(mod_goes_on)
        legal = st.slot_legal_moves.get(slot, [])
        legal_set = set(legal)

        def _score_pool(pool: Sequence[int]) -> Tuple[int, int]:
            best_m = 0
            best_sc = -10**9
            for cand in pool:
                if cand in (0, 0xFFFF) or cand >= len(st.f1f0):
                    continue
                crec = st.move_rec(cand)
                if len(crec) != 36:
                    continue
                cflags = struct.unpack_from(">I", crec, 32)[0]
                c_cont = bool(cflags & GOES_ON_MASK)
                if c_cont != want_cont:
                    continue
                # If continuation required, verify cand+1 has a valid record
                if want_cont and len(st.move_rec(cand + 1)) != 36:
                    continue
                sc = 0
                if (cflags & GOES_ON_MASK) == mod_goes_on:
                    sc += 1000
                if cand in legal_set:
                    sc += 200
                if bool(cflags & 0x0020) == bool(mod_flags & 0x0020):
                    sc += 60
                if bool(cflags & 0x0008) == bool(mod_flags & 0x0008):
                    sc += 60
                if len(mod_rec) == 36:
                    if crec[:4] == mod_rec[:4]:
                        sc += 50
                    sc += 4 * sum(1 for a, b in zip(crec, mod_rec) if a == b)
                    sc += 2 * bin(~(cflags ^ mod_flags) & 0xFFFFFFFF).count("1")
                if sc > best_sc:
                    best_sc = sc
                    best_m = cand
            return best_m, best_sc

        m, _ = _score_pool(legal)
        if m:
            return m
        m, _ = _score_pool(self._all_stock_moves)
        if m:
            return m
        return legal[0] if legal else 60

    @staticmethod
    def _record_diffs(mod_rec: bytes, st_rec: bytes, f4_special: Optional[int] = None) -> Dict[str, int]:
        """Compute byte-level diffs between mod 36B 0x1EF record and stock 36B 0x1EF record."""
        if len(mod_rec) != 36 or len(st_rec) != 36:
            return {}
        diffs: Dict[str, int] = {}
        for b in range(36):
            mv = mod_rec[b]
            sv = st_rec[b]
            if b == 34 and f4_special is not None:
                # Byte 34 bit 7 is 0x8000 (special move flag), controlled by f4 in mu_match_build_native!
                mv = (mv & 0x7F) | (0x80 if f4_special else 0x00)
                sv_eff = (sv & 0x7F) | (0x80 if f4_special else 0x00)
                if mv != sv_eff:
                    diffs[str(b)] = mv
            elif mv != sv:
                diffs[str(b)] = mv
        return diffs

    def _unpack_with_table(self, buf: bytes, tbl: RomMoveTables) -> Dict[int, Tuple[int, int, int, int]]:
        pos = 0
        n_buf = len(buf)
        out: Dict[int, Tuple[int, int, int, int]] = {}
        for sl, cs in tbl.layout:
            w = max(tbl.widths[c] for c in cs)
            n_bits = w + 5
            v = 0
            for _ in range(n_bits):
                b = buf[pos >> 3] if (pos >> 3) < n_buf else 0
                v = (v << 1) | ((b >> (7 - (pos & 7))) & 1)
                pos += 1
            f4 = (v >> (w + 4)) & 1
            f3 = (v >> (w + 3)) & 1
            f2 = (v >> (w + 2)) & 1
            sel = (v >> w) & 3
            idx = v & ((1 << w) - 1)
            arr = tbl.vals[cs[sel]]
            m = arr[idx] if idx < len(arr) else 0
            if m == 0xFFFF:
                m = 0
            out[sl] = (m, f2, f3, f4)
        return out

    def _pack_stock_moveset(self, slot_stock_moves: Dict[int, Tuple[int, int, int, int]], abil_32: bytes) -> bytes:
        st = self.stock_tbl
        bits = 0
        nb = 0
        out = bytearray()
        for sl, cs in st.layout:
            m, f2, f3, f4 = slot_stock_moves.get(sl, (0, 0, 0, 0))
            w = max(st.widths[c] for c in cs)
            chosen_sel = 0
            chosen_idx = 0
            found = False
            for sel, c in enumerate(cs):
                arr = st.vals[c]
                try:
                    idx = arr.index(m)
                    chosen_sel = sel
                    chosen_idx = idx
                    found = True
                    break
                except ValueError:
                    pass
            if not found:
                chosen_sel = 0
                chosen_idx = 0
            val = (f4 << (w + 4)) | (f3 << (w + 3)) | (f2 << (w + 2)) | (chosen_sel << w) | chosen_idx
            bits = (bits << (w + 5)) | val
            nb += w + 5
            while nb >= 8:
                nb -= 8
                out.append((bits >> nb) & 0xFF)
                bits &= (1 << nb) - 1
        if nb > 0:
            out.append((bits << (8 - nb)) & 0xFF)
        mv184 = bytes(out[:0xB8]).ljust(0xB8, b"\x00")
        ab32 = bytearray((abil_32[:0x20] if abil_32 else b"").ljust(0x20, b"\x00"))
        # Byte 0 top 3 bits = walk_row (1=Slow, 2=Normal, 3=Fast); 0 is invalid in No Mercy.
        if (ab32[0] >> 5) not in (1, 2, 3):
            ab32[0] = (ab32[0] & 0x1F) | (2 << 5)
        return mv184 + bytes(ab32)

    def port_moveset_bytes(
        self,
        raw_moves: bytes,
        raw_abil: bytes,
        use_stock_layout: bool = False,
    ) -> PortedRomMoveset:
        """Port one wrestler's ROM moveset + abilities cleanly into Stock No Mercy format."""
        mt, st = self.mod_tbl, self.stock_tbl
        src_tbl = st if use_stock_layout else mt
        unpacked = self._unpack_with_table(raw_moves, src_tbl)

        slots_292: List[List] = [[None, 0, 0, 0] for _ in range(292)]
        stock_packed_map: Dict[int, Tuple[int, int, int, int]] = {}
        records: Dict[str, Dict[str, int]] = {}
        custom_moves: Dict[str, PortedCustomMove] = {}
        # Reuse the same slug within a wrestler when multiple slots share identical (mod_m, on_m)
        own_cache: Dict[Tuple[int, int], str] = {}
        stock_matched = 0
        custom_count = 0
        needs_moves_json = self.layout_differs

        for sl, _ in st.layout:
            mod_m, f2, f3, f4 = unpacked.get(sl, (0, 0, 0, 0))
            if mod_m == 0 or mod_m == 0xFFFF or mod_m >= len(mt.f1f0):
                slots_292[sl] = [0, f2, f3, f4]
                stock_packed_map[sl] = (0, f2, f3, f4)
                continue

            v0 = mt.f1f0[mod_m]
            r0 = mt.f1f1[mod_m] if mod_m < len(mt.f1f1) else 0
            if v0 == 0 and r0 == 0:
                # Non-move metadata slot (e.g. NMPlus V3 extended style/entry sub-IDs)
                slots_292[sl] = [0, f2, f3, f4]
                stock_packed_map[sl] = (0, f2, f3, f4)
                continue

            mod_fid0 = v0 + 0x3322
            mod_rec = mt.move_rec(mod_m)
            mod_flags = struct.unpack_from(">I", mod_rec, 32)[0] if len(mod_rec) == 36 else 0
            mod_goes_on = mod_flags & GOES_ON_MASK

            # 1. Try exact Stock No Mercy triple match (0x69, 0x1F0, 0x1F1)
            base = mod_m - (mod_m % 10)
            sub = mod_m % 10
            bi = base // 10
            st_m: Optional[int] = None
            if 20 * bi + 20 <= min(len(mt.f69), len(mt.f1f0_raw), len(mt.f1f1_raw)):
                tkey = (
                    mt.f69[20 * bi : 20 * bi + 20],
                    mt.f1f0_raw[20 * bi : 20 * bi + 20],
                    mt.f1f1_raw[20 * bi : 20 * bi + 20],
                )
                m0 = self._stock_triples.get(tkey)
                if m0 is not None:
                    st_m = m0 + sub

            # 2. If triple matched, verify anim bytes & 0x2BF (and continuation anims if GOES_ON)
            #    were NOT modified in-place (e.g. Challenge 64's 315 modified animations!).
            if st_m is not None and 0 < st_m < len(st.f1f0):
                st_fid0 = st.move_fid0(st_m)
                same_anim = (st_fid0 >= NM_ANIM0) and self._anims_identical(mod_fid0, st_fid0, 2)
                if same_anim and mod_goes_on:
                    mod_cfid = mt.move_fid0(mod_m + 1)
                    st_cfid = st.move_fid0(st_m + 1)
                    if mod_cfid >= NM_ANIM0 and st_cfid >= NM_ANIM0:
                        same_anim = self._anims_identical(mod_cfid, st_cfid, 8)
                if same_anim:
                    slots_292[sl] = [st_m, f2, f3, f4]
                    stock_packed_map[sl] = (st_m, f2, f3, f4)
                    st_rec = st.move_rec(st_m)
                    rd = self._record_diffs(mod_rec, st_rec, f4_special=f4)
                    if rd:
                        records[str(sl)] = rd
                        needs_moves_json = True
                    if mod_goes_on:
                        crd = self._record_diffs(mt.move_rec(mod_m + 1), st.move_rec(st_m + 1))
                        if crd:
                            records[f"c{sl}"] = crd
                            needs_moves_json = True
                    stock_matched += 1
                    continue

            # 3. Also check if this move's raw anims & 0x2BF match an unchanged stock move verbatim
            #    (common when NMPlus V3 renumbered or changed a move's 0x69 name/0x1F1 index only).
            if st_m is None and mod_fid0 >= NM_ANIM0:
                sig = (self._anim_sig(mt, mod_fid0, False), self._anim_sig(mt, mod_fid0 + 1, False))
                cands = self._stock_by_anim_sig.get(sig)
                if cands:
                    legal_set = set(st.slot_legal_moves.get(sl, []))
                    chosen_st = None
                    for cand in cands:
                        cflags = st.move_flags(cand)
                        if bool(cflags & GOES_ON_MASK) != bool(mod_goes_on):
                            continue
                        if mod_goes_on:
                            mc = mt.move_fid0(mod_m + 1)
                            sc = st.move_fid0(cand + 1)
                            if not (mc >= NM_ANIM0 and sc >= NM_ANIM0 and self._anims_identical(mc, sc, 8)):
                                continue
                        if cand in legal_set:
                            chosen_st = cand
                            break
                        if chosen_st is None:
                            chosen_st = cand
                    if chosen_st is not None:
                        slots_292[sl] = [chosen_st, f2, f3, f4]
                        stock_packed_map[sl] = (chosen_st, f2, f3, f4)
                        rd = self._record_diffs(mod_rec, st.move_rec(chosen_st), f4_special=f4)
                        if rd:
                            records[str(sl)] = rd
                            needs_moves_json = True
                        if mod_goes_on:
                            crd = self._record_diffs(mt.move_rec(mod_m + 1), st.move_rec(chosen_st + 1))
                            if crd:
                                records[f"c{sl}"] = crd
                                needs_moves_json = True
                        stock_matched += 1
                        continue

            # 4. Brand-new or modified custom ROM animation -> extract into own:<slug>!
            anim0 = mt.anim_bytes(mod_fid0)
            if not _is_valid_anim_blob(anim0):
                # Graceful safe fallback if a ROM hack references an invalid/stub anim file
                fb = st_m if (st_m is not None and 0 < st_m < len(st.f1f0)) else self._pick_stock_base(sl, mod_rec, 0)
                slots_292[sl] = [fb, f2, f3, f4]
                stock_packed_map[sl] = (fb, f2, f3, f4)
                continue

            rec0 = mt.anim_rec(mod_fid0)
            anim1 = mt.anim_bytes(mod_fid0 + 1)
            if _is_valid_anim_blob(anim1):
                rec1 = mt.anim_rec(mod_fid0 + 1)
            else:
                anim1 = anim0
                rec1 = rec0

            # Extract continuation ("then") 8-file or 4-file set when GOES_ON is set
            then_anims: Optional[List[bytes]] = None
            then_recs: Optional[List[bytes]] = None
            eff_goes_on = mod_goes_on
            if eff_goes_on:
                cfid = mt.move_fid0(mod_m + 1)
                if cfid >= NM_ANIM0:
                    a8 = [mt.anim_bytes(cfid + k) for k in range(8)]
                    r8 = [mt.anim_rec(cfid + k) for k in range(8)]
                    if all(_is_valid_anim_blob(x) for x in a8):
                        then_anims, then_recs = a8, r8
                    elif all(_is_valid_anim_blob(x) for x in a8[:4]):
                        then_anims, then_recs = a8[:4], r8[:4]
                    else:
                        eff_goes_on = 0
                else:
                    eff_goes_on = 0

            # Pick Stock No Mercy base move ("on"): exact st_m if modified in-place, else best legal match
            if (
                st_m is not None
                and 0 < st_m < len(st.f1f0)
                and bool(st.move_flags(st_m) & GOES_ON_MASK) == bool(eff_goes_on)
            ):
                on_m = st_m
            else:
                on_m = self._pick_stock_base(sl, mod_rec, eff_goes_on)

            cache_key = (mod_m, on_m)
            slug = own_cache.get(cache_key)
            if slug is None:
                base_slug = f"m_{mod_m}"
                slug = base_slug
                n_s = 2
                while slug in custom_moves:
                    slug = f"{base_slug}_{n_s}"
                    n_s += 1
                own_cache[cache_key] = slug
                custom_moves[slug] = PortedCustomMove(
                    slug=slug,
                    on_move_id=on_m,
                    anim0=anim0,
                    anim1=anim1,
                    rec0=rec0,
                    rec1=rec1,
                    then_anims=then_anims,
                    then_recs=then_recs,
                )

            slots_292[sl] = [f"own:{slug}", f2, f3, f4]
            stock_packed_map[sl] = (on_m, f2, f3, f4)
            needs_moves_json = True
            custom_count += 1

            # Emit 36B 0x1EF record diffs (and clear 0x1E00 if eff_goes_on was cleared)
            eff_mod_rec = bytearray(mod_rec) if len(mod_rec) == 36 else bytearray()
            if len(eff_mod_rec) == 36 and mod_goes_on and not eff_goes_on:
                fl_val = struct.unpack_from(">I", eff_mod_rec, 32)[0] & ~GOES_ON_MASK
                struct.pack_into(">I", eff_mod_rec, 32, fl_val)
            rd = self._record_diffs(bytes(eff_mod_rec), st.move_rec(on_m), f4_special=f4)
            if rd:
                records[str(sl)] = rd
            if eff_goes_on:
                crd = self._record_diffs(mt.move_rec(mod_m + 1), st.move_rec(on_m + 1))
                if crd:
                    records[f"c{sl}"] = crd

        packed_216 = self._pack_stock_moveset(stock_packed_map, raw_abil)
        return PortedRomMoveset(
            packed_216=packed_216,
            slots=slots_292,
            records=records,
            custom_moves=custom_moves,
            stock_matched=stock_matched,
            custom_count=custom_count,
            needs_moves_json=needs_moves_json,
        )


def write_ported_rom_moveset(
    wrestler_dir: str,
    ported: PortedRomMoveset,
    extra_toki_moves: Optional[List[BakedMove]] = None,
    move_idx: Optional[StockMoveIndex] = None,
) -> int:
    """Write moves.json, moves/movex.json, and moves/anims/*.bin for a ROM-ported wrestler.

    Optionally merges any extra Toki baked moves on top without clobbering ROM-ported moves.
    Returns number of custom moves written to movex.json.
    """
    movex_obj: Dict[str, dict] = {}
    moves_dir = os.path.join(wrestler_dir, "moves")
    anims_dir = os.path.join(moves_dir, "anims")

    if ported.custom_moves or extra_toki_moves:
        os.makedirs(anims_dir, exist_ok=True)

    used_slugs = set()
    for slug, cm in ported.custom_moves.items():
        used_slugs.add(slug)
        f0 = f"anims/{slug}_0.bin"
        f1 = f"anims/{slug}_1.bin"
        with open(os.path.join(moves_dir, f0), "wb") as fp:
            fp.write(cm.anim0)
        with open(os.path.join(moves_dir, f1), "wb") as fp:
            fp.write(cm.anim1)
        entry: dict = {
            "on": cm.on_move_id,
            "anims": [f0, f1],
            "records": [cm.rec0.hex(), cm.rec1.hex()],
        }
        if cm.then_anims and cm.then_recs and len(cm.then_anims) in (4, 8):
            tf_list: List[str] = []
            for k, tb in enumerate(cm.then_anims):
                tf = f"anims/{slug}_then_{k}.bin"
                with open(os.path.join(moves_dir, tf), "wb") as fp:
                    fp.write(tb)
                tf_list.append(tf)
            entry["then"] = {
                "anims": tf_list,
                "records": [tr.hex() for tr in cm.then_recs],
            }
        movex_obj[slug] = entry

    slots_out = [list(sl) for sl in ported.slots]
    records_out: Dict[str, Dict[str, int]] = {k: dict(v) for k, v in (ported.records or {}).items()}
    claimed_slots = set()
    if extra_toki_moves:
        for bm in extra_toki_moves:
            slug = bm.slug
            n = 2
            while slug in used_slugs:
                slug = f"{bm.slug}_{n}"
                n += 1
            used_slugs.add(slug)
            movex_obj[slug] = _write_baked_entry(moves_dir, slug, bm)
            _wire_baked_move_into_slots(slots_out, slug, bm, None, move_idx, claimed_slots)
            for sl_i, patch in bm.slot_rec_patches.items():
                dst = records_out.setdefault(str(sl_i), {})
                for boff, bval in patch.items():
                    dst[str(boff)] = int(bval)

    if movex_obj:
        with open(os.path.join(moves_dir, "movex.json"), "w", encoding="utf-8") as fp:
            json.dump({"moves": movex_obj}, fp, indent=2)

    if ported.needs_moves_json or movex_obj or records_out:
        mj: dict = {
            "about": "Ported from ROM hack by Ultimate No Mercy Mod Importer (isolated to this wrestler; stock moves untouched).",
            "slots": slots_out,
        }
        if records_out:
            mj["records"] = records_out
        with open(os.path.join(wrestler_dir, "moves.json"), "w", encoding="utf-8") as fp:
            json.dump(mj, fp, indent=2)

    return len(movex_obj)
