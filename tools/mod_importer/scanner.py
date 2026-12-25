"""Unified Mod Scanner for Ultimate No Mercy.

Scans mods/ AND roms/ (ignoring official unmodified base AKI ROMs) and inspects
any .zip archive, extracted mod folder, or standalone N64 ROM hack (.z64/.n64/.v64)
into a single player-facing ModManifest containing WrestlerItem and ArenaItem lists.
"""
from __future__ import annotations

import difflib
import hashlib
import os
import re
import zipfile
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple

from .move_baker import TokiMoveHack, parse_toki_cheats, parse_toki_txt
from .nm_save import (
    CheatEntry,
    SavedWrestler,
    STOCK_ORDINAL_SLUGS,
    extract_cht_moveset_hints,
    extract_wrestler_part_overrides_from_cheats,
    parse_ch64_moveset_txt,
    parse_cht_text,
    parse_fla_wrestlers,
    parse_formula_txt,
    parse_hair_hacks_txt,
    parse_mpk_wrestlers,
)
from .rice_crc import (
    build_nm_arena_sig_maps,
    calc_photo_bin_crcs,
    calc_photo_bin_jabo_md5,
    guess_arena_base_from_name,
    is_hires_texture_filename,
    parse_jabo_filename,
    parse_rice_filename,
)
from .rom_extractor import (
    AkiRom,
    RomArena,
    RomWrestler,
    extract_nm_rom_arenas,
    extract_nm_rom_wrestlers,
    extract_wm2k_rom_wrestlers,
    is_official_base_rom,
)


def slugify(s: str) -> str:
    s = re.sub(r"[^a-zA-Z0-9]+", "_", s.lower()).strip("_")
    return s[:48] or "item"


def _norm_name(s: str) -> str:
    # Strip trailing _XXXX hex IDs, numeric prefixes like "01 - ", and punctuation
    s = re.sub(r"_[0-9A-Fa-f]{4}$", "", s)
    s = re.sub(r"^\d+\s*[-_.]+\s*", "", s)
    return re.sub(r"[^a-z0-9]+", "", s.lower())


def _deleet_norms(s: str) -> List[str]:
    """Generate normalized matching keys, normalizing leetspeak/typographic save names (e.g. Ch64)."""
    base = _norm_name(s)
    if not base:
        return []
    out: List[str] = [base]
    # Replace lowercase 'l' inside an otherwise uppercase word (e.g. "H1LLBILLY JlM" -> "H1LLBILLY JIM")
    s_fix = re.sub(r"(?<=[A-Z0-9])l(?=[A-Z0-9])", "I", s)
    s_fix = re.sub(r"\bTTHE\b", "THE", s_fix, flags=re.IGNORECASE)
    n1 = _norm_name(s_fix)
    if n1 and n1 not in out:
        out.append(n1)
    # Standard leetspeak substitutions (3 can be either 'e' or 'b' in Ch64: 3ROTHER LOVE vs G3ORGE STEELE)
    tr_e = str.maketrans({"1": "i", "0": "o", "4": "a", "5": "s", "7": "t", "3": "e"})
    tr_b = str.maketrans({"1": "i", "0": "o", "4": "a", "5": "s", "7": "t", "3": "b"})
    for cand in (n1.translate(tr_e), n1.translate(tr_b)):
        if cand and cand not in out:
            out.append(cand)
    # Also strip leading "the" (e.g. "thewarlord" -> "warlord", "thegenius" -> "genius")
    for k in list(out):
        if k.startswith("the") and len(k) > 5:
            nk = k[3:]
            if nk not in out:
                out.append(nk)
    return out


# Well-known wrestling / mod gimmick aliases (normalized keys in the same set refer to the same slot)
_WRESTLER_ALIAS_GROUPS: Tuple[Tuple[str, ...], ...] = (
    ("stonecold", "steveaustin", "stonecoldsteveaustin"),
    ("jackie", "jacqueline"),
    ("kaientai", "takamichinoku", "funaki"),
    ("kronik", "brianclark", "brianadams"),
    ("johnmorrison", "johnnynitro"),
    ("britishbulldog", "daveyboysmith"),
    ("jyd", "junkyarddog"),
    ("rvd", "robvandam"),
    ("hbk", "shawnmichaels"),
    ("hhh", "tripleh"),
    ("irs", "irwinrschyster"),
    ("mollyholly", "mightymolly"),
    ("giantmachine", "andrethegiant"),
    ("bryandanielson", "danielbryan"),
    ("buddymatthews", "buddymurphy", "buddymhurphy"),
    ("daxharwood", "dashwilder", "dash"),
    ("cashwheeler", "scottdawson", "cash"),
    ("bigbill", "wmorrissey", "bigcass"),
    ("malakaiblack", "aleisterblack"),
    ("miro", "rusev"),
    ("jonmoxley", "deanambrose"),
    ("swervestrickland", "isaiahscott"),
    ("mercedesmone", "sashabanks"),
    ("adamcopeland", "cope", "edge"),
)
_WRESTLER_ALIAS_MAP: Dict[str, Tuple[str, ...]] = {}
for _grp in _WRESTLER_ALIAS_GROUPS:
    for _k in _grp:
        _WRESTLER_ALIAS_MAP[_k] = _grp


def _name_tokens(s: str) -> List[str]:
    s = re.sub(r"_[0-9A-Fa-f]{4}$", "", s)
    s = re.sub(r"^\d+\s*[-_.\s]+\s*", "", s)
    return [t for t in re.split(r"[^a-z0-9]+", s.lower()) if t]


def _token_prefix_match(a_raw: str, b_raw: str) -> bool:
    """Universal multi-word token-swap & prefix matcher (e.g. 'Daniel Bryan' <-> 'Bryan Danielson').

    Never matches two multi-word names that share only one token (e.g. 'Keith Lee' vs 'Bryan Keith').
    """
    ta = _name_tokens(a_raw)
    tb = _name_tokens(b_raw)
    if len(ta) < 2 or len(tb) < 2:
        return False
    shorter, longer = (ta, tb) if len(ta) <= len(tb) else (tb, ta)
    used = set()
    for x in shorter:
        hit = -1
        for j, y in enumerate(longer):
            if j in used:
                continue
            if x == y or (min(len(x), len(y)) >= 4 and (x.startswith(y) or y.startswith(x))):
                hit = j
                break
        if hit < 0:
            return False
        used.add(hit)
    return True


def _initial_match(a_raw: str, b_raw: str) -> bool:
    """Match abbreviated first-initial names like 'T. Hawk' <-> 'Thunder Hawk'."""
    ta = [t for t in re.split(r"[^a-z0-9]+", re.sub(r"_[0-9A-Fa-f]{4}$", "", a_raw).lower()) if t]
    tb = [t for t in re.split(r"[^a-z0-9]+", re.sub(r"_[0-9A-Fa-f]{4}$", "", b_raw).lower()) if t]
    if len(ta) < 2 or len(ta) != len(tb):
        return False
    if ta[-1] != tb[-1] or len(ta[-1]) < 3:
        return False
    for x, y in zip(ta[:-1], tb[:-1]):
        if x == y:
            continue
        if len(x) == 1 and y.startswith(x):
            continue
        if len(y) == 1 and x.startswith(y):
            continue
        return False
    return True


def _is_corrupted_save_name(s: str) -> bool:
    """Detect intentional leetspeak / Rice-hash-dodging / corrupted save slot names (e.g. Ch64)."""
    if not s:
        return True
    if s[0].isspace() or s.startswith('"') or "/" in s:
        return True
    if "TTHE" in s.upper() or "THEGIANT" in s.upper():
        return True
    if re.search(r"[A-Z0-9]l[A-Z0-9]", s):
        return True
    # Digit embedded directly inside an alphabetic word (e.g. 3ROTHER, J1MMY, P4UL, Th3, G3ORGE)
    if re.search(r"(?:[A-Za-z][0-9][A-Za-z]|[0-9][A-Za-z]{2,})", s):
        return True
    return False


def _focus_saved_costume(
    sw: SavedWrestler,
    matched_c: int,
    separate_folder_norms: Optional[set] = None,
) -> SavedWrestler:
    """Return a SavedWrestler with the matched identity's costume(s) placed first (costume 0).

    Also strips alternate costumes that belong to a DIFFERENT wrestler who has their own dedicated
    Rice folder in the mod (e.g. Ken/Ryu/Guile/Sagat, Deuce/Domino, Stacy/Ivory/Torrie/Jazz),
    while keeping shared team/multi-gimmick costumes when no separate folder exists (e.g. Kai En Tai, KroniK).
    """
    if not sw.costumes or matched_c < 0 or matched_c >= len(sw.costumes):
        return sw
    target_norm = _norm_name(sw.costumes[matched_c].name or sw.costumes[matched_c].short_name)
    target_norms = set(_deleet_norms(sw.costumes[matched_c].name or sw.costumes[matched_c].short_name))
    aliases = set(_WRESTLER_ALIAS_MAP.get(target_norm, ()))
    if matched_c == 0:
        if not separate_folder_norms:
            return sw
        # Keep c0 plus any alternate costume that does NOT belong to another dedicated wrestler folder
        kept = [sw.costumes[0]]
        dropped_any = False
        for cos in sw.costumes[1:]:
            cn_set = set(_deleet_norms(cos.name or cos.short_name))
            cn0 = _norm_name(cos.name or cos.short_name)
            if (cn_set & target_norms) or (cn0 in aliases) or not (cn_set & separate_folder_norms):
                kept.append(cos)
            else:
                dropped_any = True
        if not dropped_any:
            return sw
        ordered = list(kept)
        while len(ordered) < 4:
            ordered.append(kept[len(ordered) % len(kept)])
        return SavedWrestler(
            slot_source=sw.slot_source,
            ordinal=sw.ordinal,
            roster_id=sw.roster_id,
            costumes=ordered[:4],
            moveset=sw.moveset,
            based_on=sw.based_on,
            source_file=sw.source_file,
        )
    same = [c for c in sw.costumes if _norm_name(c.name or c.short_name) == target_norm]
    if not same:
        same = [sw.costumes[matched_c]]
    extras = [
        c for c in sw.costumes
        if c not in same and _norm_name(c.name or c.short_name) in aliases
    ]
    ordered = list(same) + extras
    while len(ordered) < 4:
        ordered.append(same[len(ordered) % len(same)])
    return SavedWrestler(
        slot_source=sw.slot_source,
        ordinal=sw.ordinal,
        roster_id=sw.roster_id,
        costumes=ordered[:4],
        moveset=sw.moveset,
        based_on=sw.based_on,
        source_file=sw.source_file,
    )


def _pretty_mod_name(path: str) -> str:
    base = os.path.basename(path.rstrip("\\/"))
    for ext in (".zip", ".z64", ".n64", ".v64"):
        if base.lower().endswith(ext):
            base = base[: -len(ext)]
            break
    # Clean common release suffixes slightly while keeping recognizable name
    base = re.sub(r"^\d{4}\.\d{2}\.\d{2}\s+", "", base).strip()
    return base or "Custom Mod"


def compute_mod_fingerprint(path: str) -> str:
    """Fast (<1ms) fingerprint of a mod file or folder for startup change detection."""
    ap = os.path.abspath(path)
    if os.path.isfile(ap):
        st = os.stat(ap)
        return f"file:{os.path.basename(ap)}:{st.st_size}:{int(st.st_mtime)}"
    if os.path.isdir(ap):
        # Count top-level entries + directory mtime for fast check
        st = os.stat(ap)
        try:
            ents = sorted(os.listdir(ap))
        except OSError:
            ents = []
        h = hashlib.sha1(("|".join(ents)).encode("utf-8", "replace")).hexdigest()[:12]
        return f"dir:{os.path.basename(ap)}:{len(ents)}:{int(st.st_mtime)}:{h}"
    return f"missing:{os.path.basename(ap)}"


@dataclass
class WrestlerItem:
    key: str                          # unique key within this mod
    name: str                         # display name
    short_name: str
    roster_id: int = 0
    ordinal: int = 0
    brand_group: str = ""             # e.g. "ECW", "RAW", "Smackdown", "Legends", "ROM"
    attire_count: int = 4
    hires_png_count: int = 0
    move_hack_count: int = 0
    part_override_count: int = 0
    has_portrait: bool = False
    has_theme: bool = False
    modified_vs_stock: bool = True
    # Internal extraction payloads (paths inside zip or on disk)
    saved: Optional[SavedWrestler] = None
    rom_wrestler: Optional[RomWrestler] = None
    hires_files: List[str] = field(default_factory=list)
    portrait_file: str = ""
    portrait_files: List[str] = field(default_factory=list)
    theme_file: str = ""
    part_overrides: List[Tuple[int, int]] = field(default_factory=list)
    moveset_override: Optional[bytes] = None
    toki_hacks: List[TokiMoveHack] = field(default_factory=list)
    extra_mpk_files: List[str] = field(default_factory=list)
    scale_x: float = 1.0
    scale_z: float = 1.0
    stance_anim: int = 0


@dataclass
class ArenaItem:
    key: str
    name: str
    based_on: str = "raw_is_war"
    hires_png_count: int = 0
    has_preview: bool = False
    hires_files: List[str] = field(default_factory=list)
    preview_file: str = ""
    part_overrides: List[Tuple[int, int, bool]] = field(default_factory=list)
    bone_overrides: List[Tuple[int, int, bool]] = field(default_factory=list)
    per_rope_colors: bool = False
    rom_arena: Optional[RomArena] = None


@dataclass
class ModManifest:
    mod_id: str                       # stable slug e.g. "wwe_summerslam_2007_by_the_juice"
    display_name: str
    source_path: str
    fingerprint: str
    kind: str                         # "save_hires", "hybrid_rom_hires", "rom_hack"
    engine: str                       # "nomercy", "nmplus_v3", "wm2000", etc.
    category: str = "texture_pack"    # "texture_pack" by default for texture/hybrid mods; "rom_hack" for standalone ROMs
    is_zip: bool = False
    embedded_rom_member: str = ""     # zip member path if ROM is inside zip
    wrestlers: List[WrestlerItem] = field(default_factory=list)
    arenas: List[ArenaItem] = field(default_factory=list)
    mod_all_arena_hires: List[str] = field(default_factory=list)
    weapon_pngs: List[str] = field(default_factory=list)
    belt_pngs: List[str] = field(default_factory=list)
    global_rec_patches: Dict[int, Dict[int, int]] = field(default_factory=dict)
    notes: List[str] = field(default_factory=list)

    def to_summary_dict(self) -> dict:
        return {
            "mod_id": self.mod_id,
            "display_name": self.display_name,
            "source_path": self.source_path,
            "fingerprint": self.fingerprint,
            "kind": self.kind,
            "engine": self.engine,
            "wrestler_count": len(self.wrestlers),
            "modified_wrestler_count": sum(1 for w in self.wrestlers if w.modified_vs_stock),
            "arena_count": len(self.arenas),
            "wrestlers": [
                {
                    "key": w.key,
                    "name": w.name,
                    "brand_group": w.brand_group,
                    "attires": w.attire_count,
                    "hires": w.hires_png_count,
                    "move_hacks": w.move_hack_count,
                    "part_overrides": w.part_override_count,
                    "has_portrait": w.has_portrait,
                    "has_theme": w.has_theme,
                    "modified": w.modified_vs_stock,
                }
                for w in self.wrestlers
            ],
            "arenas": [
                {
                    "key": a.key,
                    "name": a.name,
                    "based_on": a.based_on,
                    "hires": a.hires_png_count,
                    "has_preview": a.has_preview,
                }
                for a in self.arenas
            ],
        }


# ================================================================================================
# Virtual filesystem abstraction over ZipFile or extracted directory
# ================================================================================================

class _ModSource:
    def __init__(self, path: str):
        self.path = os.path.abspath(path)
        self.is_zip = os.path.isfile(self.path) and self.path.lower().endswith(".zip")
        self._zf: Optional[zipfile.ZipFile] = zipfile.ZipFile(self.path, "r") if self.is_zip else None
        self._files: Optional[List[str]] = None

    def close(self):
        if self._zf is not None:
            self._zf.close()
            self._zf = None

    def __enter__(self):
        return self

    def __exit__(self, *args):
        self.close()

    def list_files(self) -> List[str]:
        if self._files is not None:
            return self._files
        if self._zf is not None:
            self._files = [n for n in self._zf.namelist() if not n.endswith("/")]
        else:
            res: List[str] = []
            for root, _, files in os.walk(self.path):
                for fn in files:
                    rel = os.path.relpath(os.path.join(root, fn), self.path).replace("\\", "/")
                    res.append(rel)
            self._files = res
        return self._files

    def read(self, member: str) -> bytes:
        if self._zf is not None:
            return self._zf.read(member)
        with open(os.path.join(self.path, member.replace("/", os.sep)), "rb") as f:
            return f.read()


# ================================================================================================
# Fast candidate discovery in BOTH mods/ and roms/
# ================================================================================================

def find_stock_rom(game_dir: str, engine: str = "nomercy") -> Optional[str]:
    """Locate the player's official base WWF No Mercy or WM2000 ROM in roms/."""
    roms_dir = os.path.join(game_dir, "roms")
    if not os.path.isdir(roms_dir):
        return None
    want = "no mercy" if engine == "nomercy" else "wrestlemania 2000"
    for fn in sorted(os.listdir(roms_dir)):
        low = fn.lower()
        if not low.endswith((".z64", ".n64", ".v64")):
            continue
        fp = os.path.join(roms_dir, fn)
        try:
            with open(fp, "rb") as f:
                hdr = f.read(0x40)
            off_name = is_official_base_rom(hdr)
            if off_name and want in off_name.lower():
                return fp
        except OSError:
            continue
    return None


def discover_mod_paths(game_dir: str) -> List[str]:
    """Find all mod archives, mod folders, and non-official ROM hacks in mods/ AND roms/."""
    found: List[str] = []
    seen_real = set()
    for sub in ("mods", "roms"):
        d = os.path.join(game_dir, sub)
        if not os.path.isdir(d):
            continue
        for fn in sorted(os.listdir(d)):
            if fn.startswith(".") or fn.startswith("_"):
                continue
            fp = os.path.join(d, fn)
            rp = os.path.realpath(fp).lower()
            if rp in seen_real:
                continue
            low = fn.lower()
            if os.path.isfile(fp):
                if low.endswith(".zip"):
                    # Check if zip contains ONLY an official base ROM (skip if so!)
                    if _zip_is_official_base_rom_only(fp):
                        continue
                    seen_real.add(rp)
                    found.append(fp)
                elif low.endswith((".z64", ".n64", ".v64")):
                    try:
                        with open(fp, "rb") as f:
                            hdr = f.read(0x40)
                        if is_official_base_rom(hdr) is not None:
                            continue  # official unmodified ROM -> handled by stock ROM importer
                    except OSError:
                        continue
                    seen_real.add(rp)
                    found.append(fp)
            elif os.path.isdir(fp):
                # Only treat subdirectories in mods/ (or roms/ subdirs containing mod assets)
                if sub == "mods" or _dir_looks_like_mod(fp):
                    seen_real.add(rp)
                    found.append(fp)
    return found


def _zip_is_official_base_rom_only(zip_path: str) -> bool:
    try:
        with zipfile.ZipFile(zip_path, "r") as zf:
            files = [n for n in zf.namelist() if not n.endswith("/")]
            if len(files) != 1:
                return False
            if not files[0].lower().endswith((".z64", ".n64", ".v64")):
                return False
            with zf.open(files[0], "r") as f:
                hdr = f.read(0x40)
            return is_official_base_rom(hdr) is not None
    except Exception:
        return False


def _dir_looks_like_mod(dir_path: str) -> bool:
    try:
        for _, _, files in os.walk(dir_path):
            for fn in files:
                if fn.lower().endswith((".fla", ".mpk", ".cht", ".png", ".z64", ".n64", ".v64")):
                    return True
    except OSError:
        pass
    return False


# ================================================================================================
# Main unified scanner: scan_mod()
# ================================================================================================

_ARENA_DIR_NAMES = {"arenas", "arena", "arena's", "rings", "stages", "venues"}
_ARENA_PREVIEW_DIR_NAMES = {"arena select pictures", "select pictures", "arena select"}
_SHARED_ARENA_SUBS = {
    "crowd", "universal", "universial", "announcer tables", "back stage", "backstage", "casket",
    "guard rails", "miscellaneous", "misc", "common", "shared", "steel cage",
    "ring ropes", "tables", "tb pads", "weapons", "ringside", "ringside area",
}
_SKIP_ARENA_SUBS = {
    "menu", "menus", "belts", "titles", "fonts", "hud",
}
_WRESTLER_DIR_NAMES = {
    "wwf superstars", "wrestlers", "roster", "superstars", "divas", "staff", "characters", "fighters",
}
_WRESTLER_SKIP_SUBS = {
    "misc", "miscellaneous", "arena names", "kotr", "rumble", "royal rumble",
    "survival", "nameplates", "hud", "menus", "menu", "info", "select",
}
_WRESTLER_LEAF_SUB_RE = re.compile(
    r"^(?:"
    r"c[0-3]|"
    r"[1-4]|"
    r"(?:attires?|costumes?|gear|alt|face|faces|head|heads|hair|body|base|jacket|coat|entrance|ring|mask|shirt|tights|cape|accessories|extra|extras|new|old|update|updated|blood)(?:\s*[0-9a-z&#+-]*)?|"
    r"attire\s*&\s*base|"
    r"alt\s+.+|"
    r"entrance\s+.+|"
    r"face\s+alt(?:\s*\d*)?"
    r")$",
    re.IGNORECASE,
)
_PORTRAIT_DIR_NAMES = {"portraits", "portrait", "select", "renders"}
_SKIP_TOP_DIRS = {
    "arenas", "arena", "arena's", "rings", "stages", "venues", "menus", "menu", "hud", "ui", "interface",
    "misc", "belts", "titles", "weapons", "weapon's", "props", "crowd", "new crowd", "new_crowd", "fonts", "font",
    "save", "saves", "config", "plugin", "plugins", "docs", "readme", "music", "championship mode", "in game",
    "matchuptext", "textures-save", "screenshots", "logs", "new rom",
    "audio", "sounds", "screens", "loading", "intro", "titantrons", "titantron", "videos",
    "portraits", "portrait", "select", "blood", "referee", "effects",
}


_STOCK_PORTRAIT_CRC_CACHE: Dict[str, Tuple[Dict[Tuple[int, int], int], Dict[int, int], Dict[str, int], Dict[int, int]]] = {}


def _stock_nm_portrait_maps(
    stock_nm_path: Optional[str],
) -> Tuple[Dict[Tuple[int, int], int], Dict[int, int], Dict[str, int], Dict[int, int]]:
    """Return (by_tex_pal_crc -> photo_idx, by_tex_crc -> photo_idx, by_jabo_md5 -> photo_idx, stock_rid -> photo_idx)."""
    if not stock_nm_path or not os.path.isfile(stock_nm_path):
        return {}, {}, {}, {}
    key = os.path.abspath(stock_nm_path).lower()
    cached = _STOCK_PORTRAIT_CRC_CACHE.get(key)
    if cached is not None:
        return cached
    by_both: Dict[Tuple[int, int], int] = {}
    by_tex: Dict[int, int] = {}
    by_jabo: Dict[str, int] = {}
    rid_to_pidx: Dict[int, int] = {}
    try:
        ar = AkiRom(stock_nm_path)
        for idx in range(130):
            pal = ar.file(0x4AAD + idx * 2)
            pic = ar.file(0x4AAE + idx * 2)
            if not pal or not pic or len(pal) < 32 or len(pic) < 2056:
                break
            pbin = pal[:32] + pic[8:2056]
            tc, pc = calc_photo_bin_crcs(pbin)
            by_both[(tc, pc)] = idx
            by_tex.setdefault(tc, idx)
            jmd5 = calc_photo_bin_jabo_md5(pbin)
            if jmd5:
                by_jabo.setdefault(jmd5, idx)
        for rw in extract_nm_rom_wrestlers(ar, None):
            if rw.roster_id and rw.looks and len(rw.looks[0]) >= 38:
                rid_to_pidx[rw.roster_id] = int(rw.looks[0][37])
    except Exception:
        pass
    res = (by_both, by_tex, by_jabo, rid_to_pidx)
    _STOCK_PORTRAIT_CRC_CACHE[key] = res
    return res


def _classify_png_folders(files: List[str]) -> Tuple[
    Dict[str, List[str]],       # wrestler_folder_key -> [member_paths]
    Dict[str, Tuple[str, List[str]]],  # arena_key -> (arena_display_name, [member_paths])
    Dict[str, str],             # norm_name -> portrait member_path
    Dict[str, str],             # wrestler_folder_key -> brand_group
    List[str],                  # shared_arena_pngs (merged into every real arena)
    Dict[str, List[str]],       # arena_previews: norm_arena_name -> [preview png member_paths]
    Dict[str, List[str]],       # portraits_multi: owner_key -> [all portrait member_paths]
    List[str],                  # weapon_pngs
    List[str],                  # belt_pngs
]:
    """Organize all PNGs in a mod into per-wrestler hires, per-arena hires, portraits, shared arena hires, arena previews, weapons, and belts."""
    wrestler_pngs: Dict[str, List[str]] = {}
    wrestler_brands: Dict[str, str] = {}
    arena_pngs: Dict[str, Tuple[str, List[str]]] = {}
    shared_arena_pngs: List[str] = []
    arena_previews: Dict[str, List[str]] = {}
    portraits: Dict[str, str] = {}
    portraits_multi: Dict[str, List[str]] = {}
    weapon_pngs: List[str] = []
    belt_pngs: List[str] = []

    _WRESTLER_OWNER_CHILD_RE = re.compile(
        r"^(?:codes\s*\+\s*memory\s*pak|blood|misc|miscellaneous|attire.*|costume.*|c[0-3]|19[789]\d.*|20[012]\d.*|face.*|head.*|body|base|entrance.*|ring.*)$",
        re.IGNORECASE,
    )
    _WEAPON_DIR_NAMES = {"weapons", "weapon's", "weapon"}
    _BELT_DIR_NAMES = {"championship belts", "belts", "titles"}

    # Pre-count direct hi-res PNGs per directory under known wrestler roots AND detect direct
    # wrestler-root folders (e.g. Ch64 'WWF Superstars/Hulk_Hogan_0001/Attire 1/...') so deeply
    # nested attire/era subfolders merge cleanly into the owning wrestler instead of being split.
    ws_direct_pngs: Dict[Tuple[str, ...], int] = {}
    ws_owner_roots: set = set()
    for m in files:
        parts = [p for p in m.split("/") if p]
        if len(parts) < 3:
            continue
        low_parts = [p.lower() for p in parts]
        ws_idx = next((i for i, lp in enumerate(low_parts[:-1]) if lp in _WRESTLER_DIR_NAMES), -1)
        if ws_idx >= 0 and ws_idx + 1 < len(parts) - 1:
            sub0 = parts[ws_idx + 1]
            owner_key = tuple(low_parts[: ws_idx + 2])
            if re.search(r"_[0-9A-Fa-f]{4}$", sub0):
                ws_owner_roots.add(owner_key)
            elif ws_idx + 2 < len(parts) - 1 and _WRESTLER_OWNER_CHILD_RE.match(parts[ws_idx + 2].strip()):
                ws_owner_roots.add(owner_key)
            if m.lower().endswith(".png") and is_hires_texture_filename(parts[-1]):
                if not any(lp in _ARENA_DIR_NAMES or lp in _ARENA_PREVIEW_DIR_NAMES or lp in _PORTRAIT_DIR_NAMES for lp in low_parts[:-1]):
                    dkey = tuple(low_parts[: len(parts) - 1])
                    ws_direct_pngs[dkey] = ws_direct_pngs.get(dkey, 0) + 1

    for m in files:
        if not m.lower().endswith(".png"):
            continue
        parts = [p for p in m.split("/") if p]
        if not parts:
            continue
        low_parts = [p.lower() for p in parts]
        fname = parts[-1]
        rice_info = parse_rice_filename(fname)
        jabo_md5 = parse_jabo_filename(fname) if rice_info is None else None
        is_hires = (rice_info is not None) or (jabo_md5 is not None)

        # Index any CI4 Rice PNG or Jabo MD5 PNG globally as a low-priority portrait candidate
        if rice_info is not None:
            r_tc, r_fmt, r_siz, r_pc = rice_info[:4]
            if r_fmt == 2 and r_siz == 0:
                portraits.setdefault(f"rice_any:{r_tc:08x}:{r_pc:08x}", m)
                portraits.setdefault(f"rice_any_tex:{r_tc:08x}", m)
        elif jabo_md5 is not None:
            portraits.setdefault(f"jabo_any:{jabo_md5}", m)

        # 0. Check Arena Select / Arena Select Pictures preview folders (under Arenas/ or Interface/)
        aprev_idx = next((i for i, lp in enumerate(low_parts[:-1]) if lp in _ARENA_PREVIEW_DIR_NAMES), -1)
        if aprev_idx >= 0:
            if aprev_idx + 1 < len(parts) - 1:
                an_prev = _norm_name(parts[aprev_idx + 1])
                if an_prev:
                    arena_previews.setdefault(an_prev, []).append(m)
            continue

        # 1. Check Arenas subtree first
        arena_idx = next((i for i, lp in enumerate(low_parts[:-1]) if lp in _ARENA_DIR_NAMES), -1)
        if arena_idx >= 0:
            if arena_idx + 1 < len(parts) - 1:
                aname = parts[arena_idx + 1]
            else:
                aname = "Mod Arena"
            aname_low = re.sub(r"^[\s\-_]+", "", aname.lower()).strip()
            if aname_low in _SKIP_ARENA_SUBS:
                continue
            if aname_low in _SHARED_ARENA_SUBS:
                if is_hires:
                    shared_arena_pngs.append(m)
                continue
            akey = slugify(aname)
            pretty = re.sub(r"^\d+\s*[-_.\s]+\s*", "", aname).strip() or aname
            if pretty.islower():
                pretty = pretty.title()
            arena_pngs.setdefault(akey, (pretty, []))[1].append(m)
            continue

        # 2. Check Portraits folder (standalone portrait PNGs or Rice/Jabo-named portrait PNGs)
        port_idx = next((i for i, lp in enumerate(low_parts[:-1]) if lp in _PORTRAIT_DIR_NAMES), -1)
        if port_idx >= 0:
            ws_idx = next((i for i, lp in enumerate(low_parts[:-1]) if lp in _WRESTLER_DIR_NAMES), -1)
            if ws_idx >= 0 and ws_idx + 1 < port_idx:
                owner = parts[ws_idx + 1]
                portraits.setdefault(_norm_name(owner), m)
                portraits_multi.setdefault(owner, []).append(m)
                portraits_multi.setdefault(_norm_name(owner), []).append(m)
                hm = re.search(r"_([0-9A-Fa-f]{4})$", owner)
                if hm:
                    id_k = f"id:{int(hm.group(1), 16):04x}"
                    portraits.setdefault(id_k, m)
                    portraits_multi.setdefault(id_k, []).append(m)
            else:
                # Could be Portraits/<Brand>/<Wrestler>/WWF No Mercy#...png or Portraits/<Wrestler>.png
                sub_p = parts[port_idx + 1 : -1]
                if sub_p:
                    # Prefer deepest folder name (usually wrestler name)
                    pn_k = _norm_name(sub_p[-1])
                    portraits.setdefault(pn_k, m)
                    portraits_multi.setdefault(pn_k, []).append(m)
                stem = os.path.splitext(fname)[0]
                if not is_hires:
                    sn_k = _norm_name(stem)
                    portraits.setdefault(sn_k, m)
                    portraits_multi.setdefault(sn_k, []).append(m)
            if rice_info is not None:
                r_tc, r_fmt, r_siz, r_pc = rice_info[:4]
                if r_fmt == 2 and r_siz == 0:
                    portraits.setdefault(f"rice:{r_tc:08x}:{r_pc:08x}", m)
                    portraits.setdefault(f"rice_tex:{r_tc:08x}", m)
            elif jabo_md5 is not None:
                portraits.setdefault(f"jabo:{jabo_md5}", m)
            continue

        # 2b. Check Weapons and Championship Belts folders (additive non-destructive extraction)
        if any(lp in _WEAPON_DIR_NAMES for lp in low_parts[:-1]):
            if is_hires or low_parts[-1].endswith(".png"):
                weapon_pngs.append(m)
            continue
        if any(lp in _BELT_DIR_NAMES for lp in low_parts[:-1]):
            if is_hires or low_parts[-1].endswith(".png"):
                belt_pngs.append(m)
            continue

        if not is_hires:
            continue

        # 3. Wrestler Rice/Jabo PNGs under a known wrestlers/roster root
        ws_idx = next((i for i, lp in enumerate(low_parts[:-1]) if lp in _WRESTLER_DIR_NAMES), -1)
        if ws_idx >= 0:
            sub = parts[ws_idx + 1 : -1]
            if not sub:
                continue
            # If sub[0] is already an explicit wrestler root (e.g. Ch64 'Hulk_Hogan_0001' or a folder
            # containing 'Codes + Memory Pak', 'Blood', 'Attire*', era dirs), lock w_idx = 0 so nested
            # attire subfolders never split into separate bogus wrestlers or get dropped!
            owner0_key = tuple(low_parts[: ws_idx + 2])
            if owner0_key in ws_owner_roots and sub[0].strip().lower() not in _WRESTLER_SKIP_SUBS:
                w_idx = 0
            else:
                # Prefer the shallowest ancestor directory under ws_idx that directly holds >= 3 hi-res PNGs
                # (so arbitrary attire/variant subfolders like 'black and white', 'Claudio Castagnoli', 'FTR2',
                # 'alt afce', 'Blood' merge into the owning wrestler, while 0-2 PNG stable/brand containers
                # like 'AEW Roster/', 'FTR/', 'DEATH RIDER/' are skipped cleanly).
                w_idx = -1
                for k in range(len(sub)):
                    seg_low = sub[k].strip().lower()
                    if seg_low in _WRESTLER_SKIP_SUBS:
                        continue
                    dkey = tuple(low_parts[: ws_idx + 1 + k + 1])
                    if ws_direct_pngs.get(dkey, 0) >= 3:
                        w_idx = k
                        break
                if w_idx < 0:
                    # Fallback for wrestler folders with 0-2 direct PNGs whose textures live inside attire subdirs
                    w_idx = len(sub) - 1
                    while w_idx > 0 and _WRESTLER_LEAF_SUB_RE.match(sub[w_idx].strip()):
                        w_idx -= 1
            wdir = sub[w_idx]
            brand = sub[0] if w_idx >= 1 else ""
            w_sub = [p.lower() for p in sub[w_idx + 1 :]]
            # Skip non-model UI/HUD/nameplate subfolders (e.g. Ch64 Misc/Arena Names/, KotR/, Rumble/)
            if any(seg in _WRESTLER_SKIP_SUBS for seg in w_sub) or wdir.lower() in _WRESTLER_SKIP_SUBS:
                continue
            wrestler_pngs.setdefault(wdir, []).append(m)
            if brand and wdir not in wrestler_brands:
                wrestler_brands[wdir] = brand
            continue

        # 4. Flat top-level character folders (e.g. Street Fighter II: "Ken/...", "Chun-Li/...", "Ryu/...")
        # Find the folder directly below hires_texture/WWF No Mercy/ or textures-load/WWF No Mercy/
        ht_idx = next((i for i, lp in enumerate(low_parts[:-1]) if lp == "wwf no mercy"), -1)
        base_idx = ht_idx + 1 if ht_idx >= 0 else 0
        if base_idx < len(parts) - 1:
            cand = parts[base_idx]
            if cand.lower() not in _SKIP_TOP_DIRS:
                wrestler_pngs.setdefault(cand, []).append(m)

    return wrestler_pngs, arena_pngs, portraits, wrestler_brands, shared_arena_pngs, arena_previews, portraits_multi, weapon_pngs, belt_pngs


def scan_mod(
    path: str,
    stock_nm_path: Optional[str] = None,
    stock_wm_path: Optional[str] = None,
) -> ModManifest:
    """Scan any mod (.zip, extracted folder, or standalone N64 ROM) into a unified ModManifest."""
    ap = os.path.abspath(path)
    display_name = _pretty_mod_name(ap)
    mod_id = slugify(display_name)
    fp = compute_mod_fingerprint(ap)

    # Case A: Standalone N64 ROM file (.z64 / .n64 / .v64)
    if os.path.isfile(ap) and ap.lower().endswith((".z64", ".n64", ".v64")):
        return _scan_standalone_rom(ap, mod_id, display_name, fp, stock_nm_path, stock_wm_path)

    # Case B: Zip archive or extracted directory
    with _ModSource(ap) as src:
        files = src.list_files()
        rom_members = [f for f in files if f.lower().endswith((".z64", ".n64", ".v64"))]
        fla_members = [f for f in files if f.lower().endswith(".fla")]
        mpk_members = [f for f in files if f.lower().endswith(".mpk")]
        cht_members = [f for f in files if f.lower().endswith(".cht")]
        txt_members = [f for f in files if f.lower().endswith(".txt")]
        png_count = sum(1 for f in files if f.lower().endswith(".png"))

        # Sub-case B1: Zip containing ONLY a ROM hack (e.g. ECW Born to be Wired.zip)
        if rom_members and not fla_members and not mpk_members and png_count < 10:
            rom_bytes = src.read(rom_members[0])
            man = _scan_rom_bytes(
                rom_bytes, ap, mod_id, display_name, fp, stock_nm_path, stock_wm_path,
                is_zip=src.is_zip, embedded_rom_member=rom_members[0],
            )
            return man

        # Sub-case B2: Save + Rice Hi-Res Pack OR Hybrid ROM + Save + Rice Pack (e.g. Ch64)
        kind = "hybrid_rom_hires" if rom_members else "save_hires"
        manifest = ModManifest(
            mod_id=mod_id,
            display_name=display_name,
            source_path=ap,
            fingerprint=fp,
            kind=kind,
            engine="nomercy",
            is_zip=src.is_zip,
            embedded_rom_member=rom_members[0] if rom_members else "",
        )

        # 1. Classify PNG folders (wrestlers, arenas, portraits, shared arena assets, arena select previews, weapons, belts)
        (
            wrestler_pngs, arena_pngs, portraits, wrestler_brands,
            shared_arena_pngs, arena_previews, portraits_multi, weapon_pngs, belt_pngs,
        ) = _classify_png_folders(files)
        manifest.weapon_pngs = weapon_pngs
        manifest.belt_pngs = belt_pngs

        # Resolve Rice-CRC & Jabo-MD5 portraits against stock No Mercy portrait table
        stock_by_both, stock_by_tex, stock_by_jabo, stock_rid_to_pidx = _stock_nm_portrait_maps(stock_nm_path)
        photo_idx_to_file: Dict[int, str] = {}
        if stock_by_both:
            for (tc, pc), pidx in stock_by_both.items():
                hit = (
                    portraits.get(f"rice:{tc:08x}:{pc:08x}", "")
                    or portraits.get(f"rice_any:{tc:08x}:{pc:08x}", "")
                    or portraits.get(f"rice_tex:{tc:08x}", "")
                )
                if hit:
                    photo_idx_to_file[pidx] = hit
        if stock_by_tex:
            for tc, pidx in stock_by_tex.items():
                if pidx not in photo_idx_to_file:
                    hit = portraits.get(f"rice_tex:{tc:08x}", "") or portraits.get(f"rice_any_tex:{tc:08x}", "")
                    if hit:
                        photo_idx_to_file[pidx] = hit
        if stock_by_jabo:
            for jmd5, pidx in stock_by_jabo.items():
                if pidx not in photo_idx_to_file:
                    hit = portraits.get(f"jabo:{jmd5}", "") or portraits.get(f"jabo_any:{jmd5}", "")
                    if hit:
                        photo_idx_to_file[pidx] = hit

        def _portrait_by_photo_idx(sw_i: Optional[SavedWrestler], rw_i: Optional[RomWrestler], rid_i: int) -> str:
            if not photo_idx_to_file:
                return ""
            pidx = -1
            if sw_i and sw_i.costumes and len(sw_i.costumes[0].looks) >= 38:
                pidx = int(sw_i.costumes[0].looks[37])
            elif rw_i and rw_i.looks and len(rw_i.looks[0]) >= 38:
                pidx = int(rw_i.looks[0][37])
            elif rid_i in stock_rid_to_pidx:
                pidx = stock_rid_to_pidx[rid_i]
            return photo_idx_to_file.get(pidx, "") if pidx >= 0 else ""

        # 2. Parse .fla saves, .mpk saves, .cht cheats, formula .txt files, and per-wrestler Ch64 files
        saved_wrestlers: List[SavedWrestler] = []
        for fm in fla_members:
            try:
                saved_wrestlers.extend(parse_fla_wrestlers(src.read(fm), source_file=fm))
            except Exception:
                pass

        # Distinguish global .mpk (e.g. Save/WWF No Mercy.mpk) vs per-wrestler Ch64 .mpk inside wrestler folder
        per_wrestler_mpks: Dict[str, List[str]] = {}
        for mm in mpk_members:
            low_m = mm.lower()
            if "codes + memory pak" in low_m or "wwf superstars/" in low_m:
                # Attach to owning wrestler folder
                parts = mm.split("/")
                ws_i = next((i for i, p in enumerate(parts) if p.lower() in _WRESTLER_DIR_NAMES), -1)
                if ws_i >= 0 and ws_i + 1 < len(parts):
                    per_wrestler_mpks.setdefault(parts[ws_i + 1], []).append(mm)
                continue
            try:
                saved_wrestlers.extend(parse_mpk_wrestlers(src.read(mm), source_file=mm))
            except Exception:
                pass

        # Load stock No Mercy ROM 216-byte movesets (ordinals 1..64) once so sparse .cht moveset diffs
        # (8132xxxx / 8032xxxx Move Replacements) overlay cleanly onto each base ordinal's real moveset.
        stock_movesets_by_ord: Dict[int, bytes] = {}
        if stock_nm_path and os.path.isfile(stock_nm_path):
            try:
                _stock_nm_rom = AkiRom(stock_nm_path)
                for _srw in extract_nm_rom_wrestlers(_stock_nm_rom):
                    if _srw.ordinal and _srw.moveset and len(_srw.moveset) == 216:
                        stock_movesets_by_ord[_srw.ordinal] = _srw.moveset
            except Exception:
                pass

        # Parse .cht cheats
        all_cheats: List[CheatEntry] = []
        for cm in cht_members:
            try:
                all_cheats.extend(parse_cht_text(src.read(cm).decode("utf-8", "replace"), source_file=cm))
            except Exception:
                pass
        all_toki: List[TokiMoveHack] = parse_toki_cheats(all_cheats)
        cht_moveset_by_norm: Dict[str, Tuple[int, bytes]] = {}
        cht_moveset_by_ord: Dict[int, Tuple[str, bytes]] = {}
        for hint_name, ord_i, ms_b in extract_cht_moveset_hints(all_cheats, stock_movesets_by_ord=stock_movesets_by_ord):
            for hk in _deleet_norms(hint_name):
                cht_moveset_by_norm.setdefault(hk, (ord_i, ms_b))
            if ord_i > 0:
                cht_moveset_by_ord.setdefault(ord_i, (hint_name, ms_b))

        # Parse per-wrestler Ch64 Hair/Hat/Beard/Mask/Attire Hacks.txt, Move Hacks.txt, Moveset*.txt & formula .txt
        per_wrestler_hair: Dict[str, List[Tuple[int, int]]] = {}
        per_wrestler_moveset: Dict[str, bytes] = {}
        per_wrestler_toki: Dict[str, List[TokiMoveHack]] = {}
        formula_wrestlers: List[SavedWrestler] = []

        _PART_HACK_TXT_HINTS = (
            "hair hack", "hat hack", "mask hack", "beard hack",
            "hair + mask", "hair + beard", "attire code", "attire hack",
            "wrestler specific attire", "entrance attire", "part hack",
        )

        for tm in txt_members:
            low_t = tm.lower()
            base_t = os.path.basename(low_t)
            parts = tm.split("/")
            ws_i = next((i for i, p in enumerate(parts) if p.lower() in _WRESTLER_DIR_NAMES), -1)
            owner = parts[ws_i + 1] if (ws_i >= 0 and ws_i + 1 < len(parts) - 1) else ""

            if owner and any(h in base_t for h in _PART_HACK_TXT_HINTS):
                try:
                    ovs = parse_hair_hacks_txt(src.read(tm).decode("utf-8", "replace"))
                    if ovs:
                        per_wrestler_hair.setdefault(owner, []).extend(ovs)
                except Exception:
                    pass
            elif base_t.startswith("moveset") and "attire specific" not in base_t and owner:
                try:
                    ms = parse_ch64_moveset_txt(
                        src.read(tm).decode("utf-8", "replace"),
                        stock_movesets_by_ord=stock_movesets_by_ord,
                    )
                    if ms and owner not in per_wrestler_moveset:
                        per_wrestler_moveset[owner] = ms
                except Exception:
                    pass
            elif "move hack" in base_t or "moves hack" in base_t:
                try:
                    tks = parse_toki_txt(src.read(tm).decode("utf-8", "replace"), wrestler_hint=owner)
                    if owner:
                        per_wrestler_toki.setdefault(owner, []).extend(tks)
                    else:
                        all_toki.extend(tks)
                except Exception:
                    pass
            elif "formula" in base_t:
                try:
                    formula_wrestlers.extend(parse_formula_txt(src.read(tm).decode("utf-8", "replace"), source_file=tm))
                except Exception:
                    pass

        # 3. Also inspect embedded ROM (for hybrid mods like Ch64) for any additional roster metadata
        rom_by_id: Dict[int, RomWrestler] = {}
        if rom_members:
            try:
                stock_nm = AkiRom(stock_nm_path) if stock_nm_path and os.path.isfile(stock_nm_path) else None
                ar = AkiRom(src.read(rom_members[0]), label=rom_members[0])
                manifest.engine = ar.engine
                for rw in extract_nm_rom_wrestlers(ar, stock_nm):
                    rom_by_id[rw.roster_id] = rw
            except Exception as exc:
                manifest.notes.append(f"Embedded ROM scan note: {exc}")

        # 4. Build unified wrestler list by merging saved wrestlers, formula wrestlers, and Rice PNG folders!
        # Index saved wrestlers by roster_id, ordinal, AND all 4 costumes (with leetspeak normalization!)
        saved_by_id: Dict[int, SavedWrestler] = {}
        saved_by_ord: Dict[int, SavedWrestler] = {}
        saved_by_norm: Dict[str, Tuple[SavedWrestler, int]] = {}
        all_saved_pool: List[SavedWrestler] = saved_wrestlers + formula_wrestlers
        # First pass: index primary costume (c == 0) so primary identities always win over secondary
        for sw in all_saved_pool:
            if sw.roster_id and sw.roster_id not in saved_by_id:
                saved_by_id[sw.roster_id] = sw
            if sw.ordinal and sw.ordinal not in saved_by_ord:
                saved_by_ord[sw.ordinal] = sw
            if sw.costumes:
                c0 = sw.costumes[0]
                for raw_nm in (c0.name, c0.short_name):
                    for k in _deleet_norms(raw_nm):
                        if k and k not in saved_by_norm:
                            saved_by_norm[k] = (sw, 0)
        # Second pass: index alternate costumes (c == 1..3) for multi-identity slots
        # (e.g. Deuce/Domino, Shad/JTG, Stacy/Ivory/Torrie/Jazz, Earl Hebner/Nick Patrick/Teddy Long/Charles Robinson)
        for sw in all_saved_pool:
            for c_idx in range(1, len(sw.costumes)):
                cos = sw.costumes[c_idx]
                for raw_nm in (cos.name, cos.short_name):
                    for k in _deleet_norms(raw_nm):
                        if k and k not in saved_by_norm:
                            saved_by_norm[k] = (sw, c_idx)

        used_saved_ids = set()
        used_saved_ords = set()
        used_saved_norms = set()
        wrestlers: List[WrestlerItem] = []

        # Helper to match Toki move hacks to a wrestler
        def _match_toki(rid: int, wname: str, folder_name: str) -> List[TokiMoveHack]:
            out_t: List[TokiMoveHack] = []
            if folder_name in per_wrestler_toki:
                out_t.extend(per_wrestler_toki[folder_name])
            wn = _norm_name(wname)
            fn = _norm_name(folder_name)
            for tk in all_toki:
                if rid and tk.roster_id_hint == rid:
                    out_t.append(tk)
                    continue
                th = _norm_name(tk.wrestler_hint)
                if th and (th == wn or th == fn or (len(th) >= 3 and (th in wn or wn in th or th in fn))):
                    out_t.append(tk)
            # Deduplicate by (slug, base_anim_fid)
            seen_tk = set()
            dedup = []
            for tk in out_t:
                k = (tk.slug, tk.base_anim_fid)
                if k not in seen_tk:
                    seen_tk.add(k)
                    dedup.append(tk)
            return dedup

        # Precompute all normalized names of Rice wrestler folders so multi-identity slots
        # (e.g. Ken/Ryu/Guile/Sagat, Deuce/Domino, Stacy/Ivory/Torrie/Jazz) split cleanly on c0 too.
        all_folder_norms = set()
        for _wd in wrestler_pngs:
            _clean_wd = re.sub(r"_[0-9A-Fa-f]{4}$", "", _wd).replace("_", " ").strip()
            all_folder_norms.update(_deleet_norms(_clean_wd or _wd))

        # First pass: every Rice hires wrestler folder (highest confidence — has custom HD textures!)
        for wdir, pngs in sorted(wrestler_pngs.items()):
            hm = re.search(r"_([0-9A-Fa-f]{4})$", wdir)
            dir_rid = int(hm.group(1), 16) if hm else 0
            clean_dir_name = re.sub(r"_[0-9A-Fa-f]{4}$", "", wdir).replace("_", " ").strip()
            nn = _norm_name(wdir)
            nn_variants = _deleet_norms(clean_dir_name or wdir)

            sw: Optional[SavedWrestler] = None
            matched_c = 0
            matched_via_slot = False
            cht_ms_override: Optional[bytes] = None

            # For hybrid packs (e.g. Ch64) that ship a per-wrestler .mpk inside Codes + Memory Pak/,
            # check it first when the global .fla slot holds a different wrestler sharing that slot ID!
            mpks = per_wrestler_mpks.get(wdir, [])
            if mpks:
                for mm in mpks:
                    try:
                        mpk_ws = parse_mpk_wrestlers(src.read(mm), source_file=mm)
                        for cand in mpk_ws:
                            c_norms = set(_deleet_norms(cand.primary_name))
                            if c_norms & set(nn_variants) or any(
                                len(v) >= 4 and (v in cn or cn in v)
                                for v in nn_variants for cn in c_norms
                            ):
                                sw = cand
                                matched_via_slot = True
                                break
                        if sw is None and mpk_ws:
                            fla_cand = saved_by_id.get(dir_rid) if dir_rid else None
                            fla_norms = set(_deleet_norms(fla_cand.primary_name)) if fla_cand else set()
                            if fla_cand is None or not (fla_norms & set(nn_variants)):
                                sw = mpk_ws[0]
                                matched_via_slot = True
                    except Exception:
                        pass
                    if sw is not None:
                        break

            # Match by exact / de-leeted name across all 4 costumes (c0 preferred over c1..c3)
            if sw is None:
                for v in nn_variants:
                    if v in saved_by_norm:
                        sw, matched_c = saved_by_norm[v]
                        if matched_c == 0:
                            matched_via_slot = True
                        break

            # Match by explicit folder roster ID (e.g. Ch64 *_0603, *_0A05)
            if sw is None and dir_rid and dir_rid in saved_by_id:
                sw = saved_by_id[dir_rid]
                matched_c = 0
                matched_via_slot = True

            # Match via wrestling/mod alias table (e.g. Stone Cold <-> Steve Austin, Jackie <-> Jacqueline,
            # Kai En Tai <-> Taka Michinoku, KroniK <-> Brian Clark, Davey Boy Smith <-> British Bulldog)
            if sw is None:
                for v in nn_variants:
                    for alias_k in _WRESTLER_ALIAS_MAP.get(v, ()):
                        if alias_k in saved_by_norm:
                            sw, matched_c = saved_by_norm[alias_k]
                            if matched_c == 0:
                                matched_via_slot = True
                            break
                    if sw is not None:
                        break

            # Match via .cht 8132xxxx Move Replacements ordinal mapping (e.g. INVASION Big Show -> ord 46)
            if sw is None:
                for v in nn_variants:
                    if v in cht_moveset_by_norm:
                        ord_i, ms_b = cht_moveset_by_norm[v]
                        if ord_i in saved_by_ord:
                            sw = saved_by_ord[ord_i]
                            matched_c = 0
                            matched_via_slot = True
                            cht_ms_override = ms_b
                            break

            # Match via abbreviated initials (e.g. 'T. Hawk' <-> 'Thunder Hawk') or token-swap/prefix
            # (e.g. 'Daniel Bryan' <-> 'Bryan Danielson')
            if sw is None:
                for cand in all_saved_pool:
                    for c_idx, cos in enumerate(cand.costumes):
                        if cos.name and (
                            _initial_match(clean_dir_name or wdir, cos.name)
                            or _token_prefix_match(clean_dir_name or wdir, cos.name)
                        ):
                            sw = cand
                            matched_c = c_idx
                            if c_idx == 0:
                                matched_via_slot = True
                            break
                    if sw is not None:
                        break

            # Partial single-word token match (e.g. 'Ken' -> 'KEN MASTERS', 'Claudio' -> 'CLAUDIO CASTAGNOLI',
            # 'cash' -> 'Cash Wheeler'). Guarded so a 2-word folder ('Keith Lee') never false-matches a
            # different 2-word save ('Bryan Keith') via a 1-word short_name ('KEITH')!
            if sw is None:
                f_toks = _name_tokens(clean_dir_name or wdir)
                for kn, (cand, c_idx) in saved_by_norm.items():
                    if len(nn) >= 3 and (nn in kn or kn in nn):
                        c_raw = cand.costumes[c_idx].name if c_idx < len(cand.costumes) else cand.primary_name
                        c_toks = _name_tokens(c_raw or "")
                        if len(f_toks) >= 2 and len(c_toks) >= 2:
                            if not _token_prefix_match(clean_dir_name or wdir, c_raw or ""):
                                continue
                        elif len(f_toks) == 1 and c_toks:
                            if not any(t == f_toks[0] or (len(f_toks[0]) >= 4 and t.startswith(f_toks[0])) for t in c_toks):
                                continue
                        elif len(c_toks) == 1 and f_toks:
                            if not any(t == c_toks[0] or (len(c_toks[0]) >= 4 and t.startswith(c_toks[0])) for t in f_toks):
                                continue
                        sw, matched_c = cand, c_idx
                        if c_idx == 0:
                            matched_via_slot = True
                        break
            if sw is None and len(nn) >= 5:
                f_toks = _name_tokens(clean_dir_name or wdir)
                best_ratio = 0.0
                best_hit: Optional[Tuple[SavedWrestler, int]] = None
                for kn, hit in saved_by_norm.items():
                    if len(kn) >= 5:
                        cand, c_idx = hit
                        c_raw = cand.costumes[c_idx].name if c_idx < len(cand.costumes) else cand.primary_name
                        c_toks = _name_tokens(c_raw or "")
                        min_r = 0.78 if (
                            len(nn) >= 6 and len(kn) >= 6 and nn[0] == kn[0]
                            and len(f_toks) == len(c_toks) and len(f_toks) >= 2
                        ) else 0.84
                        r = difflib.SequenceMatcher(None, nn, kn).ratio()
                        if r >= min_r and r > best_ratio:
                            best_ratio = r
                            best_hit = hit
                if best_hit is not None:
                    sw, matched_c = best_hit
                    if matched_c == 0:
                        matched_via_slot = True

            # Focus identity-specific costumes (splitting multi-identity slots cleanly on both c0 and c1..3)
            orig_sw = sw
            if sw is not None:
                sw = _focus_saved_costume(sw, matched_c, all_folder_norms)

            rw = rom_by_id.get(dir_rid) if dir_rid else (rom_by_id.get(sw.roster_id) if sw else None)

            # Never emit broken Rock-clone placeholders for texture-only update-pack folders with no
            # save, formula, or ROM character record anywhere in the mod!
            if sw is None and rw is None:
                manifest.notes.append(
                    f"Skipped texture-only folder '{wdir}' ({len(pngs)} PNGs; no save/formula/ROM character data in mod)"
                )
                continue

            # Track consumed slots/names so Pass 2 never emits ghost no-hires duplicates!
            if dir_rid:
                used_saved_ids.add(dir_rid)
            if orig_sw is not None:
                c0_norm = _norm_name(orig_sw.primary_name)
                matched_norm = _norm_name(sw.primary_name) if sw else ""
                same_person_as_c0 = (
                    matched_via_slot
                    or matched_c == 0
                    or c0_norm == matched_norm
                    or c0_norm in _WRESTLER_ALIAS_MAP.get(matched_norm, ())
                )
                if same_person_as_c0:
                    if orig_sw.roster_id:
                        used_saved_ids.add(orig_sw.roster_id)
                    if orig_sw.ordinal:
                        used_saved_ords.add(orig_sw.ordinal)
                    for k in _deleet_norms(orig_sw.primary_name):
                        used_saved_norms.add(k)
                if sw is not None:
                    for k in _deleet_norms(sw.primary_name):
                        used_saved_norms.add(k)
            for k in nn_variants:
                used_saved_norms.add(k)

            rid = dir_rid or (sw.roster_id if sw else (rw.roster_id if rw else 0))
            disp = clean_dir_name or (sw.primary_name if sw else (rw.name if rw else wdir))
            short = (sw.costumes[0].short_name if (sw and sw.costumes and sw.costumes[0].short_name) else disp[:10])

            # Portrait lookup (named folder -> roster ID -> exact stock portrait Rice CRC via looks[37])
            pfile = (
                portraits.get(f"id:{rid:04x}", "")
                or portraits.get(nn, "")
                or portraits.get(_norm_name(disp), "")
                or _portrait_by_photo_idx(sw, rw, rid)
            )
            pfiles = list(dict.fromkeys(
                portraits_multi.get(wdir, [])
                or portraits_multi.get(f"id:{rid:04x}", [])
                or portraits_multi.get(nn, [])
                or portraits_multi.get(_norm_name(disp), [])
                or ([pfile] if pfile else [])
            ))

            # Part overrides from per-wrestler hack .txt files + .cht
            povs = list(per_wrestler_hair.get(wdir, []))
            cht_ovs = extract_wrestler_part_overrides_from_cheats(all_cheats, rid, disp)
            if cht_ovs:
                merged = dict(povs)
                merged.update(cht_ovs)
                povs = sorted(merged.items())

            tokis = _match_toki(rid, disp, wdir)
            ms_ov = per_wrestler_moveset.get(wdir) or cht_ms_override
            if ms_ov is None:
                for v in nn_variants:
                    if v in cht_moveset_by_norm:
                        ms_ov = cht_moveset_by_norm[v][1]
                        break
                    for alias_k in _WRESTLER_ALIAS_MAP.get(v, ()):
                        if alias_k in cht_moveset_by_norm:
                            ms_ov = cht_moveset_by_norm[alias_k][1]
                            break
                    if ms_ov is not None:
                        break
            if ms_ov is None and sw is not None and matched_c == 0 and sw.ordinal in cht_moveset_by_ord:
                # Primary slot identity matches the .cht moveset ordinal (e.g. 'HHH' vs 'Triple H')
                ms_ov = cht_moveset_by_ord[sw.ordinal][1]
            mpks = per_wrestler_mpks.get(wdir, [])

            # Count distinct attire folders inside this wrestler's PNGs
            att_dirs = {os.path.dirname(p) for p in pngs}
            att_cnt = max(4, min(16, len(att_dirs))) if att_dirs else 4

            wrestlers.append(WrestlerItem(
                key=slugify(f"{disp}_{rid:04x}" if (rid and matched_c == 0) else disp),
                name=disp,
                short_name=short,
                roster_id=rid,
                ordinal=sw.ordinal if sw else (rw.ordinal if rw else 0),
                brand_group=wrestler_brands.get(wdir, "Superstars"),
                attire_count=att_cnt,
                hires_png_count=len(pngs),
                move_hack_count=len(tokis),
                part_override_count=len(povs),
                has_portrait=bool(pfile) or bool(rw and rw.photo_bin),
                has_theme=False,
                modified_vs_stock=True,
                saved=sw,
                rom_wrestler=rw,
                hires_files=pngs,
                portrait_file=pfile,
                portrait_files=pfiles,
                part_overrides=povs,
                moveset_override=ms_ov,
                toki_hacks=tokis,
                extra_mpk_files=mpks,
            ))

        # Second pass: saved wrestlers (.fla / .mpk / formula) that didn't have a dedicated PNG subfolder
        for sw in all_saved_pool:
            raw_pn = (sw.primary_name or "").strip()
            if not raw_pn or raw_pn.upper().startswith("CUSTOM") or not re.search(r"[A-Za-z0-9]", raw_pn):
                continue
            nn = _norm_name(raw_pn)
            sw_norms = _deleet_norms(raw_pn)
            # Expand with aliases so e.g. 'GIANT MACHINE' (alias of 'ANDRE THE GIANT') isn't duplicated
            sw_alias_norms = set(sw_norms)
            for k in sw_norms:
                sw_alias_norms.update(_WRESTLER_ALIAS_MAP.get(k, ()))
            if (
                (sw.roster_id and sw.roster_id in used_saved_ids)
                or (sw.ordinal and sw.ordinal in used_saved_ords)
                or any(k in used_saved_norms for k in sw_alias_norms)
            ):
                continue
            # Also check initial/typo equivalence against already-emitted wrestlers (e.g. 'Thunder Hawk' vs 'T.Hawk', 'Dahlsim' vs 'Dhalsim')
            if any(
                _initial_match(raw_pn, existing.name)
                or (len(nn) >= 5 and len(_norm_name(existing.name)) >= 5
                    and difflib.SequenceMatcher(None, nn, _norm_name(existing.name)).ratio() >= 0.84)
                for existing in wrestlers
            ):
                continue
            for k in sw_norms:
                used_saved_norms.add(k)
            if sw.roster_id:
                used_saved_ids.add(sw.roster_id)
            if sw.ordinal:
                used_saved_ords.add(sw.ordinal)

            # Detect whether a stock slot in .fla was actually changed vs stock No Mercy
            modified = True
            if sw.slot_source == "fla_stock" and sw.ordinal in STOCK_ORDINAL_SLUGS:
                _, stock_nm_name, _ = STOCK_ORDINAL_SLUGS[sw.ordinal]
                if _norm_name(sw.primary_name) == _norm_name(stock_nm_name):
                    modified = False

            rw = rom_by_id.get(sw.roster_id) if sw.roster_id else None
            pfile = (
                portraits.get(f"id:{sw.roster_id:04x}", "")
                or portraits.get(nn, "")
                or _portrait_by_photo_idx(sw, rw, sw.roster_id)
            )
            pfiles = list(dict.fromkeys(
                portraits_multi.get(f"id:{sw.roster_id:04x}", [])
                or portraits_multi.get(nn, [])
                or ([pfile] if pfile else [])
            ))
            povs = extract_wrestler_part_overrides_from_cheats(all_cheats, sw.roster_id, sw.primary_name)
            tokis = _match_toki(sw.roster_id, sw.primary_name, sw.primary_name)
            ms_ov_p2: Optional[bytes] = None
            for k in sw_alias_norms:
                if k in cht_moveset_by_norm:
                    ms_ov_p2 = cht_moveset_by_norm[k][1]
                    break
            if ms_ov_p2 is None and sw.ordinal in cht_moveset_by_ord:
                ms_ov_p2 = cht_moveset_by_ord[sw.ordinal][1]

            wrestlers.append(WrestlerItem(
                key=slugify(f"{sw.primary_name}_{sw.roster_id:04x}" if sw.roster_id else sw.primary_name),
                name=sw.primary_name.title() if sw.primary_name.isupper() else sw.primary_name,
                short_name=sw.costumes[0].short_name if sw.costumes else sw.primary_name[:10],
                roster_id=sw.roster_id,
                ordinal=sw.ordinal,
                brand_group="CAW" if sw.slot_source in ("fla_caw", "mpk", "formula") else "Roster",
                attire_count=4,
                hires_png_count=0,
                move_hack_count=len(tokis),
                part_override_count=len(povs),
                has_portrait=bool(pfile) or bool(rw and rw.photo_bin),
                has_theme=False,
                modified_vs_stock=modified or bool(tokis) or bool(povs) or bool(pfile) or bool(ms_ov_p2),
                saved=sw,
                rom_wrestler=rw,
                portrait_file=pfile,
                portrait_files=pfiles,
                part_overrides=povs,
                moveset_override=ms_ov_p2,
                toki_hacks=tokis,
            ))

        # 5. Build unified Arena list (detect exact stock base arena 0..9, scoped .cht table overrides & ring bone overrides!)
        cht_arena_base: Dict[str, int] = {}
        cht_arena_ovrs: Dict[str, Dict[Tuple[int, bool], int]] = {}
        cht_arena_pretty: Dict[str, str] = {}
        cht_arena_num_key: Dict[int, str] = {}
        cht_global_arena_ovrs: Dict[Tuple[int, bool], int] = {}
        cht_venue_arena_ovrs: Dict[int, Dict[Tuple[int, bool], int]] = {}
        cht_global_bone_ovrs: Dict[Tuple[int, bool], int] = {}
        cht_global_per_rope_colors = False
        cht_venue_per_rope_colors: set = set()
        for ch in all_cheats:
            cn_low = ch.name.lower()
            if "arena" not in cn_low:
                continue
            if any(skip in cn_low for skip in ("steel cage", "apron textures", "table", "smackdown mall", "commentar", "name plate", "arena select", "arena view")):
                continue
            # Detect universal 3-color ring rope MIPS ASM hack patching build_rope_vertices (v1.0 0x80021C80 / Rev 1 0x80021BE0)
            rope_asm_hit = any(
                ((c >> 24) & 0xFF) == 0x81 and 0x80021B80 <= (0x80000000 | (c & 0x00FFFFFF)) <= 0x80021CE0
                for c, _ in ch.pairs
            )
            if rope_asm_hit:
                v_conds = {
                    int(v) for c, v in ch.pairs
                    if ((c >> 24) & 0xFF) in (0xD0, 0xD1)
                    and (0x80000000 | (c & 0x00FFFFFF)) in (0x800A2621, 0x800AA99F)
                    and 0 <= v <= 9
                }
                if v_conds:
                    cht_venue_per_rope_colors.update(v_conds)
                else:
                    cht_global_per_rope_colors = True
            has_cond = any(((c >> 24) & 0xFF) in (0xD0, 0xD1, 0xD2, 0xD3) for c, _ in ch.pairs)
            # Extract arena table writes (0x80050000..0x80053FFF, v1.0 -> Rev 1 -0xA0)
            # and ring bone transform writes (0x80079AE0..0x8007B05F, v1.0 -> Rev 1 -0x1530).
            ovrs: List[Tuple[int, int, bool]] = []
            bone_ovrs: List[Tuple[int, int, bool]] = []
            venue_ovrs: Dict[int, List[Tuple[int, int, bool]]] = {}
            uncond_ovrs: List[Tuple[int, int, bool]] = []
            distinct_venues = set()
            base_idx: Optional[int] = None
            cur_venue: Optional[int] = None
            skip_next_non_arena_cond = False
            for code, val in ch.pairs:
                op = (code >> 24) & 0xFF
                addr = 0x80000000 | (code & 0x00FFFFFF)
                if op in (0xD0, 0xD1, 0xD2, 0xD3):
                    if op in (0xD0, 0xD1) and addr in (0x800A2621, 0x800AA99F) and 0 <= val <= 9:
                        cur_venue = int(val)
                        base_idx = int(val)
                        distinct_venues.add(int(val))
                        skip_next_non_arena_cond = False
                    elif (
                        (op in (0xD0, 0xD1) and addr == 0x8015A5D1 and val == 0x0015)
                        or (op in (0xD0, 0xD1) and addr == 0x800AA9A0 and val == 0x0000)
                        or (op in (0xD2, 0xD3) and addr == 0x800993F1)
                    ):
                        # Benign in-match / non-backstage arena guards (preserve cur_venue if stacked)
                        skip_next_non_arena_cond = False
                    else:
                        skip_next_non_arena_cond = True
                    continue
                if skip_next_non_arena_cond:
                    skip_next_non_arena_cond = False
                    continue
                if op == 0x81 and 0x80050000 <= addr <= 0x80053FFF and (addr & 1) == 0:
                    rec = (addr - 0xA0, val & 0xFFFF, False)
                    ovrs.append(rec)
                    if cur_venue is not None:
                        venue_ovrs.setdefault(cur_venue, []).append(rec)
                    elif 0x800503FC <= addr <= 0x80050743:
                        # Direct per-venue arena table slot (0x800503FC + v * 0x54)
                        tv = (addr - 0x800503FC) // 0x54
                        if 0 <= tv <= 9:
                            venue_ovrs.setdefault(int(tv), []).append(rec)
                            distinct_venues.add(int(tv))
                        else:
                            uncond_ovrs.append(rec)
                    else:
                        uncond_ovrs.append(rec)
                elif op == 0x80 and 0x80050000 <= addr <= 0x80053FFF:
                    rec = (addr - 0xA0, val & 0xFF, True)
                    ovrs.append(rec)
                    if cur_venue is not None:
                        venue_ovrs.setdefault(cur_venue, []).append(rec)
                    else:
                        uncond_ovrs.append(rec)
                elif op == 0x81 and 0x80079AE0 <= addr <= 0x8007B05F and (addr & 1) == 0:
                    bone_ovrs.append((addr - 0x1530, val & 0xFFFF, False))
                elif op == 0x80 and 0x80079AE0 <= addr <= 0x8007B05F:
                    bone_ovrs.append((addr - 0x1530, val & 0xFF, True))
            # Capture ring/barricade bone transform cheats (Ring Post Size, Squarebarricades, etc.)
            if bone_ovrs and any(g in cn_low for g in ("ring post", "ringpost", "posts meet", "corner items", "barricade")):
                for b_addr, b_val, is_b in bone_ovrs:
                    cht_global_bone_ovrs[(b_addr, is_b)] = b_val
            if not ovrs:
                continue
            # Multi-venue shared arena cheats (e.g. Corner Items, Apron\1, Apron\2 spanning 2+ venues)
            if len(distinct_venues) >= 2:
                for a_addr, a_val, is_b in uncond_ovrs:
                    cht_global_arena_ovrs[(a_addr, is_b)] = a_val
                for v_id, v_recs in venue_ovrs.items():
                    vb = cht_venue_arena_ovrs.setdefault(v_id, {})
                    for a_addr, a_val, is_b in v_recs:
                        vb[(a_addr, is_b)] = a_val
                continue
            # Unconditional shared arena cheats (e.g. Barricades, Squarebarricades, Rafter Signs, Ropes)
            if not has_cond and not distinct_venues and any(
                g in cn_low for g in ("barricade", "rafter", "rope", "misc\\", "corner items")
            ):
                for a_addr, a_val, is_b in ovrs:
                    cht_global_arena_ovrs[(a_addr, is_b)] = a_val
                continue
            parts = [p.strip() for p in re.split(r"[\\/]", ch.name) if p.strip()]
            # Detect numeric 0-based venue segment in cheat path (e.g. Arenas\00\stage, Arenas\03\ringmat)
            path_venue_idx: Optional[int] = None
            for seg in parts:
                if re.fullmatch(r"0?[0-9]", seg):
                    path_venue_idx = int(seg)
                    break
            if base_idx is None:
                if path_venue_idx is not None:
                    base_idx = path_venue_idx
                elif len(distinct_venues) == 1:
                    base_idx = next(iter(distinct_venues))
                else:
                    # Infer from arena table block address (0x800503FC + idx * 0x54)
                    addrs = [
                        0x80000000 | (c & 0x00FFFFFF)
                        for c, _ in ch.pairs
                        if ((c >> 24) & 0xFF) == 0x81 and 0x800503FC <= (0x80000000 | (c & 0x00FFFFFF)) <= 0x80050743
                    ]
                    if addrs:
                        mid = (min(addrs) + max(addrs)) // 2
                        idx = (mid - 0x800503FC) // 0x54
                        if 0 <= idx <= 9:
                            base_idx = int(idx)
            # If the cheat is indexed purely by venue number (e.g. Arenas\00\stage, 00\removed, 00\barricade,
            # 00\announce, 00\ringmat, 08\apron), store directly in cht_venue_arena_ovrs[base_idx]!
            _GENERIC_ARENA_PART_LEAVES = {
                "stage", "removed", "ringmat", "barricade", "barricades",
                "announce", "announcer", "apron", "aprons", "crowd", "entrance",
                "lights", "lighting", "ramp", "tron", "titantron", "ring",
            }
            if base_idx is not None and (
                path_venue_idx is not None or parts[-1].lower() in _GENERIC_ARENA_PART_LEAVES
            ):
                vb = cht_venue_arena_ovrs.setdefault(base_idx, {})
                for a_addr, a_val, is_b in ovrs:
                    vb[(a_addr, is_b)] = a_val
                continue
            leaf = parts[-1]
            # Strip common sub-cheat suffixes like "\Arena", "\Crowd", "\Entrance\Part 1"
            for idx_p in range(len(parts) - 1, -1, -1):
                pl = parts[idx_p].lower()
                if pl in ("arena", "crowd", "entrance", "part 1", "part 2", "part 3"):
                    continue
                if pl in ("arenas", "wwf legends"):
                    break
                leaf = parts[idx_p]
                break
            m_num = re.match(r"^0*(\d{1,2})\s*[-_.]+\s*(.+)$", leaf)
            leaf_num = int(m_num.group(1)) if m_num else None
            clean_leaf = m_num.group(2).strip() if m_num else leaf
            nk_leaf = _norm_name(clean_leaf)
            if leaf_num is not None and nk_leaf:
                cht_arena_num_key[leaf_num] = nk_leaf
            if nk_leaf and clean_leaf:
                cht_arena_pretty.setdefault(nk_leaf, clean_leaf)
            if base_idx is not None and not any(s in cn_low for s in ("crowd", "entrance")):
                cht_arena_base[nk_leaf] = base_idx
            # Merge this arena's overrides (prefer Arena/Crowd/Entrance overrides for this arena)
            bucket = cht_arena_ovrs.setdefault(nk_leaf, {})
            for a_addr, a_val, is_b in ovrs:
                bucket[(a_addr, is_b)] = a_val

        def _fuzzy_match_key(nk_q: str, num_q: Optional[int], candidates: Iterable[str]) -> str:
            cands = [c for c in candidates if c]
            if nk_q in cands:
                return nk_q
            if num_q is not None and num_q in cht_arena_num_key and cht_arena_num_key[num_q] in cands:
                return cht_arena_num_key[num_q]
            for ck in cands:
                if ck in nk_q or nk_q in ck:
                    return ck
            best_ck, best_r = "", 0.0
            for ck in cands:
                r = difflib.SequenceMatcher(None, nk_q, ck).ratio()
                if r > best_r:
                    best_r, best_ck = r, ck
            return best_ck if best_r >= 0.78 else ""

        # Build per-mod shared arena Rice PNG pool (shared folders first, then sibling arena folders).
        # In Project64, all arenas in one mod share a single hires_texture tree, so an arena's .cht
        # frequently references a texture ID whose PNG lives in a sibling arena folder (e.g. Ch64 WM V's
        # ring mat 0x0849 -> D2BA7DCF in 03 - Saturday Night's Main Event/). The C++ engine indexes each
        # arena's own hires/ first, then falls back to this per-mod pool on exact (tex_crc, pal_crc) only.
        mod_arena_pool: List[str] = []
        seen_pool_bn = set()
        for pf in shared_arena_pngs:
            bn_l = os.path.basename(pf).lower()
            if bn_l not in seen_pool_bn:
                seen_pool_bn.add(bn_l)
                mod_arena_pool.append(pf)
        for _akey, (_aname, apngs) in sorted(arena_pngs.items()):
            for pf in apngs:
                if not is_hires_texture_filename(pf):
                    continue
                bn_l = os.path.basename(pf).lower()
                if bn_l not in seen_pool_bn:
                    seen_pool_bn.add(bn_l)
                    mod_arena_pool.append(pf)
        manifest.mod_all_arena_hires = mod_arena_pool

        # Load stock No Mercy unique venue (0..9) texture signature maps for universal Rice/Jabo venue detection
        nm_ar_jabo, nm_ar_both, nm_ar_tex = build_nm_arena_sig_maps(stock_nm_path or "")
        # Track pretty Arena Select preview folder names (e.g. 'Worlds End' fixing '1000 wolrds end')
        preview_pretty: Dict[str, str] = {}
        for pk_n, p_list in arena_previews.items():
            if p_list:
                p_parts = p_list[0].split("/")
                if len(p_parts) >= 2:
                    raw_p = p_parts[-2].strip()
                    if raw_p:
                        preview_pretty[pk_n] = raw_p.title() if raw_p.islower() else raw_p

        sorted_arena_items = sorted(arena_pngs.items())
        arenas: List[ArenaItem] = []
        for seq_idx, (akey, (aname, apngs)) in enumerate(sorted_arena_items):
            rice_only = [p for p in apngs if is_hires_texture_filename(p)]
            non_rice = [p for p in apngs if not is_hires_texture_filename(p)]
            m_anum = re.match(r"^0*(\d{1,4})_", akey)
            anum = int(m_anum.group(1)) if m_anum else None
            nk = _norm_name(aname)

            # Match Arena Select / Arena Select Pictures preview PNG when available
            prev = non_rice[0] if non_rice else ""
            matched_prev_k = _fuzzy_match_key(nk, None, arena_previews.keys()) if arena_previews else ""
            if not prev and matched_prev_k and arena_previews[matched_prev_k]:
                prev = arena_previews[matched_prev_k][0]

            if not rice_only and not prev:
                continue

            matched_base_k = _fuzzy_match_key(nk, anum, cht_arena_base.keys())
            detected_base = cht_arena_base.get(matched_base_k) if matched_base_k else None
            if detected_base is None and (nm_ar_jabo or nm_ar_both or nm_ar_tex):
                votes: Dict[int, int] = {}
                for pf in rice_only:
                    jm = parse_jabo_filename(pf)
                    if jm and jm in nm_ar_jabo:
                        v = nm_ar_jabo[jm]
                        votes[v] = votes.get(v, 0) + 1
                        continue
                    ri = parse_rice_filename(pf)
                    if ri is not None:
                        tc, _, _, pc, _ = ri
                        v = nm_ar_both.get((tc, pc)) if pc is not None else None
                        if v is None:
                            v = nm_ar_tex.get(tc)
                        if v is not None:
                            votes[v] = votes.get(v, 0) + 1
                if votes:
                    max_v = max(votes.values())
                    tied = [v for v, cnt in votes.items() if cnt == max_v]
                    if len(tied) == 1:
                        detected_base = tied[0]
                    elif seq_idx in tied:
                        detected_base = seq_idx
                    elif anum is not None and (anum - 1) in tied:
                        detected_base = anum - 1
                    else:
                        detected_base = min(tied)
            if detected_base is None and anum is not None and len(sorted_arena_items) <= 10 and 0 <= seq_idx <= 9:
                detected_base = seq_idx
            matched_leaf = _fuzzy_match_key(nk, anum, cht_arena_ovrs.keys())
            # Prefer cleaner .cht or Arena Select folder spelling (e.g. 'Worlds End' over 'wolrds end')
            disp_name = re.sub(r"(?i)\bsatruday\b", "Saturday", aname)
            if matched_prev_k and matched_prev_k in preview_pretty:
                pp = preview_pretty[matched_prev_k]
                if difflib.SequenceMatcher(None, nk, _norm_name(pp)).ratio() >= 0.80:
                    disp_name = pp
            if matched_leaf and matched_leaf != nk and matched_leaf in cht_arena_pretty:
                if difflib.SequenceMatcher(None, nk, matched_leaf).ratio() >= 0.85 and len(cht_arena_pretty[matched_leaf]) > len(disp_name):
                    disp_name = cht_arena_pretty[matched_leaf]

            merged_ao = dict(cht_global_arena_ovrs)
            if detected_base is not None and detected_base in cht_venue_arena_ovrs:
                merged_ao.update(cht_venue_arena_ovrs[detected_base])
            if matched_leaf:
                merged_ao.update(cht_arena_ovrs[matched_leaf])
            ao_list = sorted((addr, val, is_b) for (addr, is_b), val in merged_ao.items())
            bo_list = sorted((addr, val, is_b) for (addr, is_b), val in cht_global_bone_ovrs.items())
            based_on = str(detected_base) if detected_base is not None else guess_arena_base_from_name(disp_name)
            use_per_rope = cht_global_per_rope_colors or (detected_base is not None and detected_base in cht_venue_per_rope_colors)
            arenas.append(ArenaItem(
                key=akey,
                name=disp_name,
                based_on=based_on,
                hires_png_count=len(rice_only),
                has_preview=bool(prev),
                hires_files=rice_only,
                preview_file=prev,
                part_overrides=ao_list,
                bone_overrides=bo_list,
                per_rope_colors=use_per_rope,
            ))

        # Deduplicate wrestler keys safely
        seen_k = set()
        for w in wrestlers:
            base_k = w.key
            n = 2
            while w.key in seen_k:
                w.key = f"{base_k}_{n}"
                n += 1
            seen_k.add(w.key)

        manifest.wrestlers = wrestlers
        manifest.arenas = arenas
        # Collect global Toki-1 0x2BF animation-record patches so RomMovesetPorter bakes them
        # into each affected wrestler's moves/movex.json without touching stock ROM tables.
        g_rec: Dict[int, Dict[int, int]] = {}
        for tk in all_toki:
            for fid, patch_map in tk.rec_patches.items():
                if patch_map:
                    g_rec.setdefault(fid, {}).update(patch_map)
        manifest.global_rec_patches = g_rec
        return manifest


def _scan_standalone_rom(
    rom_path: str,
    mod_id: str,
    display_name: str,
    fingerprint: str,
    stock_nm_path: Optional[str],
    stock_wm_path: Optional[str],
) -> ModManifest:
    with open(rom_path, "rb") as f:
        raw = f.read()
    return _scan_rom_bytes(
        raw, rom_path, mod_id, display_name, fingerprint, stock_nm_path, stock_wm_path,
        is_zip=False, embedded_rom_member="",
    )


def _scan_rom_bytes(
    raw: bytes,
    source_path: str,
    mod_id: str,
    display_name: str,
    fingerprint: str,
    stock_nm_path: Optional[str],
    stock_wm_path: Optional[str],
    is_zip: bool,
    embedded_rom_member: str,
) -> ModManifest:
    ar = AkiRom(raw, label=source_path)
    stock_nm = AkiRom(stock_nm_path) if stock_nm_path and os.path.isfile(stock_nm_path) else None
    stock_wm = AkiRom(stock_wm_path) if stock_wm_path and os.path.isfile(stock_wm_path) else None

    if ar.engine in ("nomercy", "nmplus_v3"):
        rws = extract_nm_rom_wrestlers(ar, stock_nm)
        ras = extract_nm_rom_arenas(ar, stock_nm, mod_label=display_name)
    elif ar.engine == "wm2000":
        rws = extract_wm2k_rom_wrestlers(ar, stock_wm)
        ras = []
    else:
        rws = []
        ras = []

    wrestlers: List[WrestlerItem] = []
    seen_k = set()
    for rw in rws:
        k = slugify(rw.name)
        n = 2
        while k in seen_k:
            k = f"{slugify(rw.name)}_{n}"
            n += 1
        seen_k.add(k)
        wrestlers.append(WrestlerItem(
            key=k,
            name=rw.name,
            short_name=rw.short_name,
            roster_id=rw.roster_id,
            ordinal=rw.ordinal,
            brand_group=ar.engine.upper(),
            attire_count=4,
            hires_png_count=0,
            move_hack_count=0,
            part_override_count=0,
            has_portrait=bool(rw.photo_bin),
            has_theme=False,
            modified_vs_stock=rw.modified_vs_stock,
            rom_wrestler=rw,
        ))

    arenas: List[ArenaItem] = []
    seen_ak = set()
    for ra in ras:
        ak = slugify(ra.name) or f"arena_{ra.venue}"
        n = 2
        while ak in seen_ak:
            ak = f"{slugify(ra.name)}_{n}"
            n += 1
        seen_ak.add(ak)
        arenas.append(ArenaItem(
            key=ak,
            name=ra.name,
            based_on=str(ra.based_on),
            hires_png_count=len(ra.ext_files),
            has_preview=bool(ra.preview_tex_pairs),
            part_overrides=list(ra.part_overrides),
            rom_arena=ra,
        ))

    return ModManifest(
        mod_id=mod_id,
        display_name=display_name,
        source_path=source_path,
        fingerprint=fingerprint,
        kind="rom_hack",
        engine=ar.engine,
        category="rom_hack",
        is_zip=is_zip,
        embedded_rom_member=embedded_rom_member,
        wrestlers=wrestlers,
        arenas=arenas,
    )


def scan_game_mods(game_dir: str) -> List[ModManifest]:
    """Scan all mods in <game_dir>/mods/ and <game_dir>/roms/ (excluding official stock ROMs)."""
    stock_nm = find_stock_rom(game_dir, "nomercy")
    stock_wm = find_stock_rom(game_dir, "wm2000")
    out: List[ModManifest] = []
    for p in discover_mod_paths(game_dir):
        try:
            out.append(scan_mod(p, stock_nm_path=stock_nm, stock_wm_path=stock_wm))
        except Exception:
            continue
    return out
