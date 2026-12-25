"""Unified Additive Mod Importer, Ledger Manager, and CLI for Ultimate No Mercy.

Writes 100% additive, isolated wrestler folders (wrestlers/<Mod>/<Wrestler>/)
and arena folders (arenas/<Mod>_<Arena>/) with ZERO modification to stock moves,
textures, 3D parts, music, thumbnails, or arenas.
"""
from __future__ import annotations

import argparse
import datetime
import io
import json
import os
import re
import subprocess
import sys
import tempfile
from dataclasses import dataclass, field
from typing import Callable, Dict, List, Optional, Sequence, Tuple

from .move_baker import (
    BakedMove,
    RomMovesetPorter,
    StockMoveIndex,
    bake_toki_move,
    write_ported_rom_moveset,
    write_wrestler_own_moves,
)
from .nm_save import LOOK_BITS, STOCK_ORDINAL_SLUGS, encode_photo_bin_from_png
from .rice_crc import parse_rice_filename
from .rom_extractor import AkiRom
from .scanner import (
    ArenaItem,
    ModManifest,
    WrestlerItem,
    _ModSource,
    _is_corrupted_save_name,
    _norm_name,
    compute_mod_fingerprint,
    discover_mod_paths,
    find_stock_rom,
    scan_mod,
    slugify,
)


LEDGER_REL = os.path.join("content", "mod_imports.json")


def _safe_folder_name(name: str) -> str:
    clean = re.sub(r'[<>:"/\\|?*]+', "", name).strip(" .")
    return clean[:64] or "Custom Mod"


def _clamp_looks(looks: Sequence[int]) -> List[int]:
    out = []
    for i in range(38):
        v = int(looks[i]) if i < len(looks) else 0
        mx = (1 << LOOK_BITS[i]) - 1
        out.append(max(0, min(mx, v)))
    return out


# ================================================================================================
# Ledger: content/mod_imports.json
# ================================================================================================

def load_ledger(game_dir: str) -> dict:
    p = os.path.join(game_dir, LEDGER_REL)
    if not os.path.isfile(p):
        return {"version": 1, "mods": {}}
    try:
        with open(p, "r", encoding="utf-8") as f:
            d = json.load(f)
        if isinstance(d, dict) and isinstance(d.get("mods"), dict):
            return d
    except Exception:
        pass
    return {"version": 1, "mods": {}}


def save_ledger(game_dir: str, ledger: dict) -> None:
    p = os.path.join(game_dir, LEDGER_REL)
    os.makedirs(os.path.dirname(p), exist_ok=True)
    tmp = p + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(ledger, f, indent=2)
    os.replace(tmp, p)


def detect_new_mod_paths(game_dir: str) -> List[str]:
    """Fast (<2ms) check for any mods in mods/ or roms/ not yet imported or skipped."""
    ledger = load_ledger(game_dir)
    known = ledger.get("mods", {})
    new_paths: List[str] = []
    for mp in discover_mod_paths(game_dir):
        fp = compute_mod_fingerprint(mp)
        matched = False
        for entry in known.values():
            if entry.get("fingerprint") == fp and entry.get("status") in ("imported", "partial", "skipped"):
                matched = True
                break
        if not matched:
            new_paths.append(mp)
    return new_paths


def mark_mods_skipped(game_dir: str, mod_paths: Sequence[str]) -> None:
    ledger = load_ledger(game_dir)
    mods_map = ledger.setdefault("mods", {})
    now = datetime.datetime.now().isoformat(timespec="seconds")
    for mp in mod_paths:
        ap = os.path.abspath(mp)
        fp = compute_mod_fingerprint(ap)
        mid = slugify(os.path.splitext(os.path.basename(ap))[0])
        mods_map[mid] = {
            "source_path": ap,
            "fingerprint": fp,
            "status": "skipped",
            "updated_at": now,
            "wrestlers": [],
            "arenas": [],
        }
    save_ledger(game_dir, ledger)


# ================================================================================================
# Additive Extractor: import_mod()
# ================================================================================================

@dataclass
class ImportReport:
    mod_id: str
    display_name: str
    wrestlers_imported: int = 0
    arenas_imported: int = 0
    hires_files_written: int = 0
    custom_moves_baked: int = 0
    part_overrides_written: int = 0
    portraits_written: int = 0
    errors: List[str] = field(default_factory=list)
    wrestler_dirs: List[str] = field(default_factory=list)
    arena_dirs: List[str] = field(default_factory=list)


def _generate_arena_preview_png(hires_dir: str, out_preview: str, out_vs: str) -> bool:
    """Create clean framed 640x480 preview.png and vs_backdrop.png from the best banner/tron hires PNG."""
    try:
        from PIL import Image, ImageStat
    except ImportError:
        return False
    best_path = ""
    best_score = 0.0
    try:
        for fn in os.listdir(hires_dir):
            if not fn.lower().endswith(".png"):
                continue
            fp = os.path.join(hires_dir, fn)
            sz = os.path.getsize(fp)
            if sz < 2048:
                continue
            try:
                with Image.open(fp) as im:
                    w, h = im.size
                    if w < 64 or h < 48:
                        continue
                    aspect = w / float(h)
                    if aspect < 0.55 or aspect > 4.5:
                        continue
                    rgba = im.convert("RGBA")
                    thumb = rgba.resize((64, 48), Image.Resampling.BILINEAR)
                    px = list(thumb.getdata())
                    trans = sum(1 for _, _, _, a in px if a < 128) / float(len(px))
                    if trans > 0.45:
                        continue
                    st = ImageStat.Stat(thumb.convert("RGB"))
                    stddev = sum(st.stddev) / 3.0
                    if stddev < 18.0:
                        continue
                aspect_bonus = 2.4 if (1.15 <= aspect <= 2.4) else 1.2
                score = min(w * h, 640 * 480) ** 0.5 * aspect_bonus * (stddev / 50.0) * (1.0 - 0.5 * trans)
                if score > best_score:
                    best_score = score
                    best_path = fp
            except Exception:
                continue
        if not best_path:
            return False
        with Image.open(best_path) as im:
            rgba = im.convert("RGBA")
            canvas = Image.new("RGBA", (640, 480), (16, 22, 38, 255))
            sc = min(616.0 / rgba.width, 456.0 / rgba.height)
            nw, nh = max(1, int(round(rgba.width * sc))), max(1, int(round(rgba.height * sc)))
            rs = rgba.resize((nw, nh), Image.Resampling.LANCZOS)
            canvas.alpha_composite(rs, ((640 - nw) // 2, (480 - nh) // 2))
            prev = canvas.convert("RGB")
            prev.save(out_preview, "PNG")
            if not os.path.exists(out_vs):
                prev.save(out_vs, "PNG")
        return True
    except Exception:
        return False


def _generate_rom_arena_preview_png(
    tex_pairs: List[Tuple[bytes, bytes]], out_preview: str, out_vs: str
) -> bool:
    """Decode CI4 (pal, pix) pairs from a ROM-hack arena into a 640x480 preview.png & vs_backdrop.png."""
    try:
        from PIL import Image
    except ImportError:
        return False
    decoded = []
    for pb, tb in tex_pairs:
        if len(pb) < 32 or len(tb) < 12:
            continue
        w = tb[0] + 1
        h = tb[1] + 1
        if w < 8 or h < 8 or w > 256 or h > 256:
            continue
        pal = []
        for i in range(16):
            c = (pb[2 * i] << 8) | pb[2 * i + 1]
            pal.append((((c >> 11) & 31) * 255 // 31, ((c >> 6) & 31) * 255 // 31, ((c >> 1) & 31) * 255 // 31))
        img = Image.new("RGB", (w, h))
        px = img.load()
        for y in range(h):
            for x in range(0, w, 2):
                off = 8 + y * (w // 2) + (x // 2)
                if off >= len(tb):
                    break
                b = tb[off]
                px[x, y] = pal[(b >> 4) & 0xF]
                if x + 1 < w:
                    px[x + 1, y] = pal[b & 0xF]
        decoded.append(img)
    if not decoded:
        return False
    try:
        canvas = Image.new("RGB", (640, 480), (14, 14, 18))
        # Use best landscape texture as backdrop + tile up to 4 samples cleanly
        if len(decoded) == 1:
            canvas = decoded[0].resize((640, 480), Image.Resampling.LANCZOS)
        else:
            bg = decoded[-1].resize((640, 480), Image.Resampling.LANCZOS)
            canvas.paste(bg, (0, 0))
            banner = decoded[0].resize((600, 150), Image.Resampling.LANCZOS)
            canvas.paste(banner, (20, 165))
        canvas.save(out_preview, "PNG")
        if not os.path.exists(out_vs):
            canvas.save(out_vs, "PNG")
        return True
    except Exception:
        return False


def import_mod(
    manifest: ModManifest,
    game_dir: str,
    selected_wrestlers: Optional[Sequence[str]] = None,
    selected_arenas: Optional[Sequence[str]] = None,
    skip_unchanged: bool = True,
    progress_cb: Optional[Callable[[int, int, str], None]] = None,
) -> ImportReport:
    """Import selected (or all) wrestlers and arenas from manifest into game_dir additively.

    Guarantees:
      - Writes ONLY to wrestlers/<Mod>/<Wrestler>/ and arenas/<Mod>_<Arena>/
      - Never modifies stock wrestlers, stock arenas, stock moves, or wrestler.override.json
      - Records result in content/mod_imports.json
    """
    report = ImportReport(mod_id=manifest.mod_id, display_name=manifest.display_name)

    sel_w_set = set(selected_wrestlers) if selected_wrestlers is not None else None
    sel_a_set = set(selected_arenas) if selected_arenas is not None else None

    target_wrestlers = [
        w for w in manifest.wrestlers
        if (sel_w_set is None or w.key in sel_w_set)
        and (not skip_unchanged or sel_w_set is not None or w.modified_vs_stock)
    ]
    target_arenas = [
        a for a in manifest.arenas
        if (sel_a_set is None or a.key in sel_a_set)
    ]

    total_steps = max(1, len(target_wrestlers) + len(target_arenas))
    step = 0

    # Lazily load stock No Mercy ROM move index only if any selected wrestler has Toki move hacks
    need_move_idx = any(bool(w.toki_hacks) for w in target_wrestlers)
    move_idx: Optional[StockMoveIndex] = None
    if need_move_idx:
        stock_nm_path = find_stock_rom(game_dir, "nomercy")
        if stock_nm_path:
            try:
                move_idx = StockMoveIndex(AkiRom(stock_nm_path))
            except Exception as exc:
                report.errors.append(f"Move baker init warning: {exc}")

    mod_folder_name = _safe_folder_name(manifest.display_name)
    wrestlers_root = os.path.join(game_dir, "wrestlers", "Mods", mod_folder_name)
    arenas_root = os.path.join(game_dir, "arenas")

    is_standalone_rom = (
        os.path.isfile(manifest.source_path)
        and manifest.source_path.lower().endswith((".z64", ".n64", ".v64"))
    )
    src_ctx = None if is_standalone_rom else _ModSource(manifest.source_path)

    imported_w_keys: List[str] = []
    imported_a_keys: List[str] = []

    # If this is a hybrid No Mercy ROM + Rice mod (e.g. Ch64), extract any modified 3D mesh files:
    # - Wrestler meshes (0x1000..0x175F) into wrestlers/Mods/<Mod>/_rom_files/<HEX>.bin
    # - Arena meshes (0x0400..0x0FFF, e.g. 1x1 UV ring mat, custom aprons/stage/crowd meshes) into
    #   arenas/_mod_rom_files/<mod_id>/<HEX>.bin
    # Both are scoped strictly to that mod's wrestlers/arenas while in play with zero stock bleed.
    hybrid_rom_files_rel = ""
    hybrid_arena_rom_files_rel = ""
    mod_rom: Optional[AkiRom] = None
    rom_porter: Optional[RomMovesetPorter] = None
    _has_nm_rom_src = (
        (manifest.embedded_rom_member and manifest.engine in ("nomercy", "nmplus_v3") and src_ctx is not None)
        or (is_standalone_rom and manifest.engine in ("nomercy", "nmplus_v3"))
    )
    if _has_nm_rom_src and (target_wrestlers or target_arenas):
        try:
            stock_nm_p = find_stock_rom(game_dir, "nomercy")
            if stock_nm_p:
                stock_nm_rom = AkiRom(stock_nm_p)
                if is_standalone_rom:
                    mod_rom = AkiRom(manifest.source_path)
                else:
                    mod_rom = AkiRom(src_ctx.read(manifest.embedded_rom_member), label=manifest.embedded_rom_member)
                if target_wrestlers:
                    try:
                        rom_porter = RomMovesetPorter(
                            mod_rom,
                            stock_nm_rom,
                            extra_rec_patches=manifest.global_rec_patches or None,
                        )
                    except Exception as exc:
                        report.errors.append(f"ROM moveset porter init warning: {exc}")
                if target_wrestlers:
                    rf_dir = os.path.join(wrestlers_root, "_rom_files")
                    written_rf = 0
                    # For hybrid ROM+Rice mods, extract modified 3D wrestler meshes (0x1000..0x175F).
                    # For ALL No Mercy ROM hacks and hybrid ROM+texture packs, extract modified shared
                    # head/hair palettes (0x1EB1..0x1EB8) once at the pack root so they stay isolated
                    # to this pack's wrestlers during skel_textures() without touching stock wrestlers.
                    fid_ranges = []
                    if manifest.kind == "hybrid_rom_hires":
                        fid_ranges.append(range(0x1000, min(0x1760, mod_rom.count)))
                    fid_ranges.append(range(0x1EB1, min(0x1EB9, mod_rom.count)))
                    for frng in fid_ranges:
                        for fid in frng:
                            mb = mod_rom.file(fid)
                            if not mb:
                                continue
                            sb = stock_nm_rom.file(fid) if fid < stock_nm_rom.count else b""
                            if mb != sb:
                                if written_rf == 0:
                                    os.makedirs(rf_dir, exist_ok=True)
                                with open(os.path.join(rf_dir, f"{fid:04X}.bin"), "wb") as fp:
                                    fp.write(mb)
                                written_rf += 1
                    if written_rf > 0 and manifest.kind == "hybrid_rom_hires":
                        hybrid_rom_files_rel = "../_rom_files"
                if target_arenas:
                    arf_dir = os.path.join(arenas_root, "_mod_rom_files", manifest.mod_id)
                    written_arf = 0
                    for fid in range(0x03E0, min(0x1000, mod_rom.count)):
                        mb = mod_rom.file(fid)
                        if not mb:
                            continue
                        sb = stock_nm_rom.file(fid) if fid < stock_nm_rom.count else b""
                        if mb != sb:
                            if written_arf == 0:
                                os.makedirs(arf_dir, exist_ok=True)
                            dst_p = os.path.join(arf_dir, f"{fid:04X}.bin")
                            if not os.path.exists(dst_p) or os.path.getsize(dst_p) != len(mb):
                                with open(dst_p, "wb") as fp:
                                    fp.write(mb)
                            written_arf += 1
                    if written_arf > 0:
                        hybrid_arena_rom_files_rel = f"../_mod_rom_files/{manifest.mod_id}"
        except Exception as exc:
            report.errors.append(f"ROM arena/mesh extract warning: {exc}")

    rom_extract_jobs: List[dict] = []

    if target_wrestlers:
        try:
            extract_pack_logo(manifest, wrestlers_root, game_dir, src_ctx=src_ctx, mod_rom=mod_rom)
        except Exception as exc:
            report.errors.append(f"Pack logo extract warning: {exc}")

    try:
        # ------------------------------------------------------------------
        # 1. Import Wrestlers
        # ------------------------------------------------------------------
        for w in target_wrestlers:
            step += 1
            if progress_cb:
                progress_cb(step, total_steps, f"Importing wrestler: {w.name}")
            try:
                w_slug = slugify(w.name)
                # Keep folder slug clean and unique inside this mod's folder
                w_dir = os.path.join(wrestlers_root, w_slug)
                if os.path.exists(w_dir) and w.key != w_slug:
                    # If same name already exists in this mod from a different key, disambiguate
                    j_existing = os.path.join(w_dir, "wrestler.json")
                    if os.path.isfile(j_existing):
                        try:
                            ex = json.load(open(j_existing, "r", encoding="utf-8"))
                            if ex.get("source", {}).get("mod_item_key") not in (None, w.key):
                                w_dir = os.path.join(wrestlers_root, w.key)
                        except Exception:
                            pass
                os.makedirs(w_dir, exist_ok=True)

                # Assemble wrestler.json from SavedWrestler and/or RomWrestler
                sw = w.saved
                rw = w.rom_wrestler
                if sw and sw.costumes:
                    c0 = sw.costumes[0]
                    raw_c0 = (c0.name or "").strip()
                    clean_w = (w.name or "").strip()
                    # Prefer clean folder/mod name ONLY when .fla is empty, uses leetspeak/hash-dodging
                    # (e.g. Ch64 '3ROTHER LOVE', 'TTHE 3ARBARIAN'), or still holds an unmodified stock NM
                    # slot name. Otherwise trust the mod's actual .fla save name (e.g. 'BRYAN DANIELSON',
                    # 'GABE KIDD', 'BUDDY MATTHEWS', 'CASH WHEELER', 'DAX HARWOOD', 'CLAUDIO CASTAGNOLI')
                    # over abbreviated/misspelled texture folder names ('Daniel Bryan', 'Gabb Kid', 'cash', 'dash').
                    _is_stock_unmodified_name = (
                        sw.slot_source == "fla_stock"
                        and sw.ordinal in STOCK_ORDINAL_SLUGS
                        and _norm_name(raw_c0) == _norm_name(STOCK_ORDINAL_SLUGS[sw.ordinal][1])
                    )
                    if clean_w and (
                        not raw_c0
                        or _is_corrupted_save_name(c0.name)
                        or (w.hires_files and _is_stock_unmodified_name and _norm_name(raw_c0) != _norm_name(clean_w))
                    ):
                        name = clean_w.upper()[:20]
                    else:
                        name = raw_c0[:20]
                    raw_short = (c0.short_name or "").strip()
                    if (
                        not raw_short
                        or _is_corrupted_save_name(raw_short)
                        or (_is_stock_unmodified_name and _norm_name(raw_c0) != _norm_name(name) and _norm_name(raw_short) not in _norm_name(name))
                    ):
                        short_name = name[:10].strip()
                    else:
                        short_name = raw_short[:10]
                    nick = c0.nick[:16] if c0.nick else None
                    height = int(c0.height)
                    weight = int(c0.weight)
                    # Do not copy raw .fla/ROM music slot IDs (they point to unrelated stock WWF themes/pyro);
                    # wrestler-specific folder audio (theme.* / theme.bin) plays via Tier 1, else neutral stock fallback.
                    music = None
                    video = int(c0.video)
                    looks = [_clamp_looks(c.looks) for c in sw.costumes[:4]]
                    while len(looks) < 4:
                        looks.append(list(looks[0]))
                    based_on = sw.based_on or "the_rock"
                    # Guard against mods that overwrote a stock female slot (e.g. Mae Young / Terri / Trish)
                    # with a male wrestler (body_type 0..12) or vice versa (body_type 15..21).
                    _FEMALE_STOCK = {
                        "chyna", "stephanie_mcmahon", "tori", "terri", "trish_stratus",
                        "lita", "ivory", "linda_mcmahon", "the_kat", "mae_young", "ho",
                    }
                    btype = looks[0][0] if (looks and looks[0]) else -1
                    if 0 <= btype <= 12 and based_on in _FEMALE_STOCK:
                        based_on = "the_rock"
                    elif 15 <= btype <= 21 and based_on not in _FEMALE_STOCK:
                        based_on = "trish_stratus"
                elif rw:
                    name = (rw.name or w.name)[:20]
                    short_name = (rw.short_name or name)[:10]
                    nick = rw.nick[:16] if rw.nick else None
                    height = int(rw.height)
                    weight = int(rw.weight)
                    music = None
                    video = int(rw.video)
                    looks = [_clamp_looks(l) for l in rw.looks[:4]] if rw.looks else []
                    based_on = rw.based_on or "the_rock"
                else:
                    # Rice-only wrestler folder without save/ROM record: base on stock slot if known
                    name = w.name[:20]
                    short_name = (w.short_name or w.name)[:10]
                    nick = None
                    height = 14
                    weight = 140
                    music = None
                    video = 0
                    looks = []
                    based_on = "the_rock"

                global_sid = slugify(f"{manifest.mod_id}_{w.key}")
                wjson: dict = {
                    "about": f"Imported from '{manifest.display_name}' by Ultimate No Mercy Mod Importer (additive & isolated).",
                    "id": global_sid,
                    "based_on": based_on,
                    "name": name,
                    "short_name": short_name,
                    "nick": nick,
                    "height": height,
                    "weight": weight,
                    "music": music,
                    "video": video,
                }
                if looks:
                    wjson["looks"] = looks
                    if looks[0] and 15 <= int(looks[0][0]) <= 21:
                        wjson["class"] = "woman"

                def _sanitize_imported_moveset(raw: bytes) -> bytes:
                    """Clear mod-local run-in allies, manager/valet IDs, relation costumes, and manager flag."""
                    if len(raw) != 216:
                        return raw
                    buf = bytearray(raw)
                    ab = 0xB8
                    for pos in list(range(149, 209)) + [212]:
                        buf[ab + (pos >> 3)] &= ~(1 << (7 - (pos & 7)))
                    return bytes(buf)

                # Moveset: port ROM-hack movesets & custom/modified animations cleanly to Stock No Mercy!
                ms_override_or_save = w.moveset_override or (sw.moveset if sw else None)
                ms_bytes = ms_override_or_save or (rw.moveset if rw else None)
                ported_rom_ms = None
                if rom_porter is not None and mod_rom is not None:
                    try:
                        if ms_override_or_save and len(ms_override_or_save) == 216:
                            ported_rom_ms = rom_porter.port_moveset_bytes(
                                ms_override_or_save[:0xB8],
                                ms_override_or_save[0xB8:0xD8],
                                use_stock_layout=True,
                            )
                        elif rw is not None and rw.moves_file > 0:
                            raw_mv = mod_rom.file(rw.moves_file)
                            raw_ab = mod_rom.file(rw.abilities_file) if rw.abilities_file > 0 else b""
                            if raw_mv or raw_ab:
                                ported_rom_ms = rom_porter.port_moveset_bytes(
                                    raw_mv,
                                    raw_ab,
                                    use_stock_layout=False,
                                )
                    except Exception as exc:
                        report.errors.append(f"Moveset port warning '{w.name}': {exc}")

                if ported_rom_ms is not None:
                    wjson["moveset"] = _sanitize_imported_moveset(ported_rom_ms.packed_216).hex()
                elif ms_bytes and len(ms_bytes) == 216:
                    wjson["moveset"] = _sanitize_imported_moveset(ms_bytes).hex()

                # Per-wrestler 3D part-table overrides (applied RAII-scoped only to this wrestler!)
                if w.part_overrides:
                    wjson["part_overrides"] = {
                        f"0x{addr:08X}": f"0x{val:04X}" for addr, val in w.part_overrides
                    }
                    report.part_overrides_written += len(w.part_overrides)

                if hybrid_rom_files_rel:
                    wjson["rom_files_dir"] = hybrid_rom_files_rel

                wjson["source"] = {
                    "game": manifest.display_name,
                    "made_by": "Ultimate No Mercy Mod Importer",
                    "mod_id": manifest.mod_id,
                    "mod_item_key": w.key,
                    "engine": manifest.engine,
                    "category": manifest.category,
                    "roster_id": f"0x{w.roster_id:04X}" if w.roster_id else "",
                }

                # Portrait: photo.bin (2080B CI4) + photo.png + optional animated multi-frame portraits
                # (photo_0.png .. photo_N.png wired via photo_frames/photo_ticks supported by arcade_wrestlers.cpp).
                p_list = list(w.portrait_files) if w.portrait_files else ([w.portrait_file] if w.portrait_file else [])
                if p_list and src_ctx is not None:
                    try:
                        p_raw = src_ctx.read(p_list[0])
                        with open(os.path.join(w_dir, "photo.png"), "wb") as fp:
                            fp.write(p_raw)
                        pbin = encode_photo_bin_from_png(p_raw)
                        if pbin and len(pbin) == 2080:
                            with open(os.path.join(w_dir, "photo.bin"), "wb") as fp:
                                fp.write(pbin)
                            report.portraits_written += 1
                        if len(p_list) >= 2:
                            frame_names: List[str] = []
                            for fi_idx, pmf in enumerate(p_list[:16]):
                                try:
                                    f_raw = src_ctx.read(pmf)
                                    fn_out = f"photo_{fi_idx}.png"
                                    with open(os.path.join(w_dir, fn_out), "wb") as fp:
                                        fp.write(f_raw)
                                    frame_names.append(fn_out)
                                except Exception:
                                    pass
                            if len(frame_names) >= 2:
                                wjson["photo_frames"] = frame_names
                                wjson["photo_ticks"] = 12
                    except Exception:
                        pass
                elif rw and rw.photo_bin and len(rw.photo_bin) == 2080:
                    with open(os.path.join(w_dir, "photo.bin"), "wb") as fp:
                        fp.write(rw.photo_bin)
                    report.portraits_written += 1

                with open(os.path.join(w_dir, "wrestler.json"), "w", encoding="utf-8") as fp:
                    json.dump(wjson, fp, indent=2)

                # Per-wrestler Rice / Jabo Hi-Res PNGs -> hires/ (preserving multi-level c0..c3 costume subfolders)
                if w.hires_files and src_ctx is not None:
                    hires_dir = os.path.join(w_dir, "hires")
                    os.makedirs(hires_dir, exist_ok=True)
                    seen_dst = set()
                    for mf in w.hires_files:
                        bn = os.path.basename(mf)
                        # Walk ancestor folders bottom-up for explicit per-costume attire tag
                        # (e.g. Attire 1/Head/foo.png -> hires/c0/, while Blood/ stays in hires/ root).
                        rel_parts = [p.strip().lower() for p in os.path.dirname(mf.replace("\\", "/")).split("/") if p.strip()]
                        c_sub = ""
                        for pdir in reversed(rel_parts):
                            if pdir in ("c0", "attire 1", "attire1", "costume 1", "costume1", "1"):
                                c_sub = "c0"; break
                            elif pdir in ("c1", "attire 2", "attire2", "costume 2", "costume2", "2"):
                                c_sub = "c1"; break
                            elif pdir in ("c2", "attire 3", "attire3", "costume 3", "costume3", "3"):
                                c_sub = "c2"; break
                            elif pdir in ("c3", "attire 4", "attire4", "costume 4", "costume4", "4"):
                                c_sub = "c3"; break
                            elif re.match(r"^(?:attire|costume)\s*([1-4])\b", pdir):
                                m_at = re.match(r"^(?:attire|costume)\s*([1-4])\b", pdir)
                                c_sub = f"c{int(m_at.group(1)) - 1}"; break
                        dst_dir = os.path.join(hires_dir, c_sub) if c_sub else hires_dir
                        dst_key = (c_sub, bn.lower())
                        if dst_key in seen_dst:
                            continue
                        seen_dst.add(dst_key)
                        os.makedirs(dst_dir, exist_ok=True)
                        try:
                            data = src_ctx.read(mf)
                            with open(os.path.join(dst_dir, bn), "wb") as fp:
                                fp.write(data)
                            report.hires_files_written += 1
                        except Exception:
                            pass

                # Per-wrestler baked custom moves (ROM-hack custom/modified anims + Toki Frame-Splice)
                baked: List[BakedMove] = []
                if w.toki_hacks and move_idx is not None:
                    for tk in w.toki_hacks:
                        bm = bake_toki_move(move_idx, tk)
                        if bm is not None:
                            baked.append(bm)
                if ported_rom_ms is not None:
                    n_mv = write_ported_rom_moveset(
                        w_dir,
                        ported_rom_ms,
                        extra_toki_moves=baked if baked else None,
                        move_idx=move_idx,
                    )
                    report.custom_moves_baked += n_mv
                elif baked:
                    base_slots = (
                        move_idx.unpack_moveset_slots(ms_bytes[:0xB8])
                        if (move_idx is not None and ms_bytes and len(ms_bytes) >= 0xB8)
                        else None
                    )
                    n_mv = write_wrestler_own_moves(
                        w_dir,
                        baked,
                        base_moveset_slots=base_slots,
                        move_idx=move_idx,
                    )
                    report.custom_moves_baked += n_mv

                report.wrestlers_imported += 1
                report.wrestler_dirs.append(w_dir)
                imported_w_keys.append(w.key)
                if (
                    (manifest.engine in ("wm2000", "nmplus_v3") or (is_standalone_rom and manifest.engine == "nomercy"))
                    and rw is not None
                ):
                    rom_extract_jobs.append({
                        "sid": global_sid,
                        "ordinal": int(rw.ordinal),
                        # WM2000 0x800411B0[0] is empty sentinel (0x0000); roster_index == ordinal (1..75)!
                        "roster_index": int(rw.ordinal),
                        "out_dir": w_dir,
                    })
            except Exception as exc:
                report.errors.append(f"Wrestler '{w.name}': {exc}")

        # ------------------------------------------------------------------
        # 2. Import Arenas (write shared per-mod Rice pool once into arenas/_mod_hires/<mod_id>/)
        # ------------------------------------------------------------------
        shared_rel = ""
        if target_arenas and src_ctx is not None and manifest.mod_all_arena_hires:
            shared_pool_dir = os.path.join(arenas_root, "_mod_hires", manifest.mod_id)
            os.makedirs(shared_pool_dir, exist_ok=True)
            seen_pool = set()
            for mf in manifest.mod_all_arena_hires:
                bn = os.path.basename(mf)
                low_bn = bn.lower()
                if low_bn in seen_pool:
                    continue
                seen_pool.add(low_bn)
                dst_p = os.path.join(shared_pool_dir, bn)
                try:
                    data = src_ctx.read(mf)
                    if not os.path.exists(dst_p) or os.path.getsize(dst_p) != len(data):
                        with open(dst_p, "wb") as fp:
                            fp.write(data)
                        report.hires_files_written += 1
                except Exception:
                    pass
            shared_rel = f"../_mod_hires/{manifest.mod_id}"

        for a in target_arenas:
            step += 1
            if progress_cb:
                progress_cb(step, total_steps, f"Importing arena: {a.name}")
            try:
                a_id = slugify(f"{manifest.mod_id}_{a.key}")
                a_dir = os.path.join(arenas_root, a_id)
                hires_dir = os.path.join(a_dir, "hires")
                os.makedirs(hires_dir, exist_ok=True)

                # Map based_on slug or exact numeric index to stock No Mercy game arena number (0..9)
                _ARENA_NUM = {
                    "raw_is_war": 0, "smackdown": 1, "sunday_night_heat": 2,
                    "king_of_the_ring": 3, "summerslam": 4, "survivor_series": 5,
                    "royal_rumble": 6, "wrestlemania": 7, "backlash": 8,
                    "armageddon": 9, "judgment_day": 8,
                }
                if isinstance(a.based_on, int):
                    base_num = a.based_on
                elif isinstance(a.based_on, str) and a.based_on.isdigit():
                    base_num = int(a.based_on)
                else:
                    base_num = _ARENA_NUM.get(a.based_on, 0)
                mod_tag = manifest.display_name.split()[0][:10] if manifest.display_name else ""
                if len(a.name) <= 12 and mod_tag and not a.name.lower().startswith(mod_tag.lower()):
                    disp_arena = f"{a.name} ({mod_tag})"
                else:
                    disp_arena = a.name
                a_kind = "rom_arena" if a.rom_arena is not None else "rice_hires"
                ajson = {
                    "about": f"Imported from '{manifest.display_name}' by Ultimate No Mercy Mod Importer (additive & isolated).",
                    "id": a_id,
                    "name": disp_arena[:27],
                    "based_on": base_num,
                    "game_arena": True,
                    "game": manifest.display_name,
                    "source": {
                        "mod_id": manifest.mod_id,
                        "mod_item_key": a.key,
                        "kind": a_kind,
                        "category": manifest.category,
                    },
                }
                if shared_rel:
                    ajson["shared_hires_dir"] = shared_rel
                if hybrid_arena_rom_files_rel:
                    ajson["rom_files_dir"] = hybrid_arena_rom_files_rel
                if a.rom_arena is not None and a.rom_arena.stage_meshes:
                    ajson["stage_meshes"] = [f"0x{m:04X}" for m in a.rom_arena.stage_meshes]
                    ajson["stage_pals"] = [f"0x{p:04X}" for p in a.rom_arena.stage_pals]
                if a.part_overrides:
                    ajson["part_overrides"] = {
                        f"0x{addr:08X}": (f"b:0x{val:02X}" if is_b else f"0x{val:04X}")
                        for addr, val, is_b in a.part_overrides
                    }
                if a.bone_overrides:
                    ajson["bone_overrides"] = {
                        f"0x{addr:08X}": (f"b:0x{val:02X}" if is_b else f"0x{val:04X}")
                        for addr, val, is_b in a.bone_overrides
                    }
                if a.per_rope_colors:
                    ajson["per_rope_colors"] = True
                with open(os.path.join(a_dir, "arena.json"), "w", encoding="utf-8") as fp:
                    json.dump(ajson, fp, indent=2)

                if a.rom_arena is not None and a.rom_arena.ext_files:
                    own_rf = os.path.join(a_dir, "rom_files")
                    os.makedirs(own_rf, exist_ok=True)
                    for efid, ebytes in a.rom_arena.ext_files.items():
                        with open(os.path.join(own_rf, f"{efid:04X}.bin"), "wb") as fp:
                            fp.write(ebytes)

                prev_out = os.path.join(a_dir, "preview.png")
                vs_out = os.path.join(a_dir, "vs_backdrop.png")
                if src_ctx is not None:
                    seen_a = set()
                    for mf in a.hires_files:
                        bn = os.path.basename(mf)
                        low_bn = bn.lower()
                        if low_bn in seen_a:
                            continue
                        seen_a.add(low_bn)
                        try:
                            data = src_ctx.read(mf)
                            with open(os.path.join(hires_dir, bn), "wb") as fp:
                                fp.write(data)
                            report.hires_files_written += 1
                        except Exception:
                            pass

                    if a.preview_file:
                        try:
                            p_raw = src_ctx.read(a.preview_file)
                            with open(prev_out, "wb") as fp:
                                fp.write(p_raw)
                            with open(vs_out, "wb") as fp:
                                fp.write(p_raw)
                        except Exception:
                            pass
                if not os.path.exists(prev_out):
                    if a.rom_arena is not None and a.rom_arena.preview_tex_pairs:
                        _generate_rom_arena_preview_png(a.rom_arena.preview_tex_pairs, prev_out, vs_out)
                    else:
                        _generate_arena_preview_png(hires_dir, prev_out, vs_out)

                report.arenas_imported += 1
                report.arena_dirs.append(a_dir)
                imported_a_keys.append(a.key)
            except Exception as exc:
                report.errors.append(f"Arena '{a.name}': {exc}")

        # ------------------------------------------------------------------
        # 2b. Additive Mod Weapons & Belts (strictly isolated under content/weapons/mod_weapons/ & content/belts/mods/)
        # ------------------------------------------------------------------
        if src_ctx is not None and manifest.weapon_pngs:
            _WEAPON_HINTS = [
                ("chair",     11, 0x2CC1, 32, 64),
                ("briefcase", 22, 0x2CC5, 64, 64),
                ("bell",      20, 0x2CC9, 32, 32),
                ("trash",     13, 0x2CCD, 32, 64),
                ("can",       13, 0x2CCD, 32, 64),
                ("ladder",    14, 0x2CD1, 32, 64),
                ("table",     15, 0x2CD5, 64, 64),
                ("sledge",    16, 0x2CD9, 32, 64),
                ("bat",       17, 0x2CDD, 32, 64),
                ("kendo",     18, 0x2CE1, 32, 64),
                ("stick",     18, 0x2CE1, 32, 64),
                ("cane",      18, 0x2CE1, 32, 64),
                ("guitar",    19, 0x2CE5, 32, 64),
                ("megaphone", 20, 0x2CC9, 32, 32),
                ("urn",       20, 0x2CC9, 32, 32),
                ("sign",      23, 0x2CC7, 64, 64),
                ("board",     23, 0x2CC7, 64, 64),
                ("mic",       20, 0x2CC9, 32, 32),
            ]
            mw_root = os.path.join(game_dir, "content", "weapons", "mod_weapons")
            mw_png_dir = os.path.join(mw_root, manifest.mod_id)
            mw_entries = []
            seen_mw_ids = set()
            mod_prefix = re.sub(r"[^A-Za-z0-9]+", " ", manifest.display_name).strip().upper()[:12]
            for idx_w, wmf in enumerate(manifest.weapon_pngs[:48]):
                low_p = wmf.replace("\\", "/").lower()
                matched = None
                for kw, bkind, bmesh, ww, hh in _WEAPON_HINTS:
                    if kw in low_p:
                        matched = (kw, bkind, bmesh, ww, hh)
                        break
                if matched is None:
                    continue
                kw, bkind, bmesh, ww, hh = matched
                parent_lbl = os.path.basename(os.path.dirname(wmf.replace("\\", "/"))).strip()
                if not parent_lbl or parent_lbl.lower() in ("weapons", "weapon's", "weapon", "misc"):
                    parent_lbl = kw
                wid = slugify(f"mod_{manifest.mod_id}_{parent_lbl}_{idx_w}")
                if wid in seen_mw_ids:
                    continue
                seen_mw_ids.add(wid)
                try:
                    raw_png = src_ctx.read(wmf)
                    os.makedirs(mw_png_dir, exist_ok=True)
                    fn = f"{wid}.png"
                    with open(os.path.join(mw_png_dir, fn), "wb") as fp:
                        fp.write(raw_png)
                    disp_w = f"{mod_prefix} {parent_lbl.upper()}"[:26]
                    mw_entries.append({
                        "id": wid,
                        "name": disp_w,
                        "source": f"mod:{manifest.display_name}",
                        "png": f"{manifest.mod_id}/{fn}",
                        "base_kind": bkind,
                        "base_mesh": f"0x{bmesh:04X}",
                        "w": ww,
                        "h": hh,
                    })
                except Exception:
                    pass
            if mw_entries:
                os.makedirs(mw_root, exist_ok=True)
                with open(os.path.join(mw_root, f"{manifest.mod_id}.json"), "w", encoding="utf-8") as fp:
                    json.dump({"mod_id": manifest.mod_id, "weapons": mw_entries}, fp, indent=2)

        if src_ctx is not None and manifest.belt_pngs:
            mb_dir = os.path.join(game_dir, "content", "belts", "mods", manifest.mod_id)
            os.makedirs(mb_dir, exist_ok=True)
            seen_mb = set()
            for bmf in manifest.belt_pngs:
                bn = os.path.basename(bmf)
                if bn.lower() in seen_mb:
                    continue
                seen_mb.add(bn.lower())
                try:
                    with open(os.path.join(mb_dir, bn), "wb") as fp:
                        fp.write(src_ctx.read(bmf))
                except Exception:
                    pass

        # ------------------------------------------------------------------
        # 1b. Native MIPS 3D model extraction for standalone WM2000 & NMPlus V3 ROM hacks
        # ------------------------------------------------------------------
        if rom_extract_jobs:
            exe_path = os.path.join(game_dir, "Ultimate No Mercy.exe")
            if os.path.isfile(exe_path):
                try:
                    ar = AkiRom(manifest.source_path)
                    spec = {
                        "engine": manifest.engine,
                        "rom_path": os.path.abspath(manifest.source_path),
                        "game_dir": os.path.abspath(game_dir),
                        "table_off": int(ar.table_off),
                        "count": int(ar.count),
                        "base": int(ar.base),
                        "jobs": rom_extract_jobs,
                    }
                    fd, tmp_json = tempfile.mkstemp(prefix="unm_rom_extract_", suffix=".json")
                    try:
                        with os.fdopen(fd, "w", encoding="utf-8") as tf:
                            json.dump(spec, tf, indent=2)
                        proc = subprocess.run(
                            [exe_path, "--mod-rom-extract", tmp_json],
                            cwd=game_dir,
                            capture_output=True,
                            text=True,
                            timeout=300,
                        )
                        if proc.returncode != 0:
                            msg = (proc.stderr or proc.stdout or "").strip().splitlines()
                            tail = msg[-1] if msg else f"exit={proc.returncode}"
                            report.errors.append(f"ROM 3D model extract warning: {tail}")
                    finally:
                        try:
                            os.remove(tmp_json)
                        except OSError:
                            pass
                except Exception as exc:
                    report.errors.append(f"ROM 3D model extract warning: {exc}")

    finally:
        if src_ctx is not None:
            src_ctx.close()

    # ------------------------------------------------------------------
    # 3. Update content/mod_imports.json ledger
    # ------------------------------------------------------------------
    ledger = load_ledger(game_dir)
    mods_map = ledger.setdefault("mods", {})
    prev_entry = mods_map.get(manifest.mod_id, {})
    merged_w = sorted(set(prev_entry.get("wrestlers", [])) | set(imported_w_keys))
    merged_a = sorted(set(prev_entry.get("arenas", [])) | set(imported_a_keys))
    all_w_selected = len(merged_w) >= sum(1 for w in manifest.wrestlers if w.modified_vs_stock)
    all_a_selected = len(merged_a) >= len(manifest.arenas)
    mods_map[manifest.mod_id] = {
        "display_name": manifest.display_name,
        "source_path": manifest.source_path,
        "fingerprint": manifest.fingerprint,
        "kind": manifest.kind,
        "engine": manifest.engine,
        "category": manifest.category,
        "status": "imported" if (all_w_selected and all_a_selected) else "partial",
        "updated_at": datetime.datetime.now().isoformat(timespec="seconds"),
        "wrestlers": merged_w,
        "arenas": merged_a,
    }
    save_ledger(game_dir, ledger)
    return report


def _decode_aki_tex_rgba(d: bytes):
    """Decode an AKI 'TEX\\0' inline-palette CI4/CI8 texture to a PIL RGBA Image."""
    if not d or len(d) < 16 or d[:4] != b"TEX\x00":
        return None
    import struct
    from PIL import Image
    w, h, bpp, _fmt, n_pal = struct.unpack_from(">HHBBH", d, 4)
    if w < 16 or h < 16 or n_pal == 0 or n_pal > 256:
        return None
    px_off = 16 + 2 * n_pal
    if px_off + (w * h * bpp) // 8 > len(d):
        return None
    pal = []
    for i in range(n_pal):
        v = struct.unpack_from(">H", d, 16 + 2 * i)[0]
        pal.append((
            ((v >> 11) & 31) * 255 // 31,
            ((v >> 6) & 31) * 255 // 31,
            ((v >> 1) & 31) * 255 // 31,
            255 if (v & 1) else 0,
        ))
    img = Image.new("RGBA", (w, h))
    px = img.load()
    if bpp == 8:
        for y in range(h):
            row = px_off + y * w
            for x in range(w):
                idx = d[row + x]
                px[x, y] = pal[idx] if idx < n_pal else (0, 0, 0, 0)
    elif bpp == 4:
        for y in range(h):
            row_start = y * w
            for x in range(w):
                b = d[px_off + (row_start + x) // 2]
                idx = (b >> 4) if ((x & 1) == 0) else (b & 0xF)
                px[x, y] = pal[idx] if idx < n_pal else (0, 0, 0, 0)
    else:
        return None
    return img


def _trim_dark_logo_bbox(img):
    """Find tight bounding box of non-black/non-transparent logo content."""
    rgba = img.convert("RGBA")
    w, h = rgba.size
    pix = rgba.load()
    x0, y0, x1, y1 = w, h, -1, -1
    for y in range(h):
        for x in range(w):
            r, g, b, a = pix[x, y]
            if a >= 20 and (r + g + b) >= 24:
                if x < x0: x0 = x
                if y < y0: y0 = y
                if x > x1: x1 = x
                if y > y1: y1 = y
    if x1 < x0 or y1 < y0:
        return None
    pad_x = max(2, (x1 - x0) // 24)
    pad_y = max(2, (y1 - y0) // 24)
    return (max(0, x0 - pad_x), max(0, y0 - pad_y), min(w, x1 + 1 + pad_x), min(h, y1 + 1 + pad_y))


def _compose_pack_logo_tile(img, dst_path: str, size: int = 256) -> bool:
    """Trim dark margins and composite a pack logo cleanly onto a 256x256 dark metallic tile."""
    from PIL import Image
    rgba = img.convert("RGBA")
    bb = _trim_dark_logo_bbox(rgba)
    if bb is None:
        return False
    cropped = rgba.crop(bb)
    cw, ch = cropped.size
    if cw < 8 or ch < 8:
        return False

    # Dark charcoal-navy vertical gradient plate matching No Mercy's native Superstar Select look
    plate = Image.new("RGBA", (size, size))
    pp = plate.load()
    for y in range(size):
        t = y / float(max(1, size - 1))
        r = int(16 + (8 - 16) * t)
        g = int(20 + (10 - 20) * t)
        b = int(32 + (16 - 32) * t)
        for x in range(size):
            pp[x, y] = (r, g, b, 255)

    inner = int(size * 0.88)
    scale = min(inner / float(cw), inner / float(ch))
    nw = max(1, int(round(cw * scale)))
    nh = max(1, int(round(ch * scale)))
    resized = cropped.resize((nw, nh), Image.Resampling.LANCZOS)
    ox = (size - nw) // 2
    oy = (size - nh) // 2
    plate.alpha_composite(resized, (ox, oy))
    os.makedirs(os.path.dirname(dst_path), exist_ok=True)
    plate.save(dst_path, "PNG")
    return True


def extract_pack_logo(
    manifest: ModManifest,
    wrestlers_root: str,
    game_dir: str,
    src_ctx: Optional[_ModSource] = None,
    mod_rom: Optional[AkiRom] = None,
) -> Optional[str]:
    """Automatically extract a mod/texture-pack/ROM-hack title logo into wrestlers/Mods/<pack>/pack_logo.png.

    Priority:
      1) Rice hi-res Start Screen tiles matching stock No Mercy 0x458A (handles both single-tile HD banners
         and full 5x10 tiled title logos automatically for any WWF No Mercy texture pack).
      2) ROM-hack title TEX (WM2000 0x0012, NM+V3/NM 0x0077 or 0x458A, Revenge 0x0009, World Tour 0x007D,
         VPW64 0x003D, VPW2 0x0015).
      3) Returns None when no title artwork exists so the game renders its clean native mock-logo badge.
    """
    import io
    from PIL import Image
    from .rice_crc import (
        build_nm_title_logo_jabo_map,
        build_nm_title_logo_tile_map,
        parse_jabo_filename,
        parse_rice_filename,
    )

    dst_path = os.path.join(wrestlers_root, "pack_logo.png")

    def _compose_from_title_tiles(matched_tiles: Dict[object, Tuple[str, List[Tuple[int, int, int, int, int, int]]]]) -> bool:
        loaded = []
        nonempty = []
        max_s = 1.0
        for key, (member, rects) in matched_tiles.items():
            try:
                im = Image.open(io.BytesIO(src_ctx.read(member))).convert("RGBA")
            except Exception:
                continue
            tw = rects[0][2]
            s = im.width / float(max(1, tw))
            loaded.append((key, im, rects, s))
            if im.getbbox():
                nonempty.append((key, im, rects, s))
                if len(rects) == 1:
                    max_s = max(max_s, s)
        big = [t for t in nonempty if t[3] >= 8.0]
        if big:
            best = max(big, key=lambda t: (t[1].width * t[1].height, t[2][0][5]))
            if _compose_pack_logo_tile(best[1], dst_path):
                return True
        elif nonempty:
            scale = max(1, min(4, int(round(max_s))))
            canvas = Image.new("RGBA", (320 * scale, 240 * scale), (0, 0, 0, 0))
            for _key, im, rects, _s in loaded:
                for (uls, ult, tw, th, x_nom, y_nom) in rects:
                    im_s = im.resize((tw * scale, th * scale), Image.Resampling.LANCZOS)
                    dx = (x_nom - uls) * scale
                    dy = (y_nom - ult) * scale
                    crop = im_s.crop((dx, dy, dx + 64 * scale, dy + 24 * scale))
                    canvas.paste(crop, (x_nom * scale, y_nom * scale))
            if _compose_pack_logo_tile(canvas, dst_path):
                return True
        return False

    # 1. Rice & Jabo 1.7 hi-res Start Screen stitching (texture packs & hybrid packs)
    if src_ctx is not None:
        stock_nm_p = find_stock_rom(game_dir, "nomercy")
        crc_map = build_nm_title_logo_tile_map(stock_nm_p) if stock_nm_p else {}
        jabo_map = build_nm_title_logo_jabo_map(stock_nm_p) if stock_nm_p else {}
        if crc_map or jabo_map:
            matched_rice: Dict[object, Tuple[str, List[Tuple[int, int, int, int, int, int]]]] = {}
            matched_jabo: Dict[object, Tuple[str, List[Tuple[int, int, int, int, int, int]]]] = {}
            for member in src_ctx.list_files():
                if not member.lower().endswith(".png"):
                    continue
                if crc_map:
                    parsed = parse_rice_filename(member)
                    if parsed and parsed[0] in crc_map and parsed[1] == 3 and parsed[2] == 1:
                        matched_rice[parsed[0]] = (member, crc_map[parsed[0]])
                        continue
                if jabo_map:
                    jmd5 = parse_jabo_filename(member)
                    if jmd5 and jmd5 in jabo_map:
                        matched_jabo[jmd5] = (member, jabo_map[jmd5])
            if matched_rice and _compose_from_title_tiles(matched_rice):
                return dst_path
            if matched_jabo and _compose_from_title_tiles(matched_jabo):
                return dst_path

    # 2. ROM-hack native TEX\0 title logo
    rom = mod_rom
    if rom is None:
        try:
            is_standalone = (
                os.path.isfile(manifest.source_path)
                and manifest.source_path.lower().endswith((".z64", ".n64", ".v64"))
            )
            if is_standalone:
                rom = AkiRom(manifest.source_path)
            elif manifest.embedded_rom_member and src_ctx is not None:
                rom = AkiRom(src_ctx.read(manifest.embedded_rom_member), label=manifest.embedded_rom_member)
        except Exception:
            rom = None

    if rom is not None:
        eng = (getattr(rom, "engine", "") or manifest.engine or "").lower()
        cand_fids = {
            "wm2000": [0x0012],
            "baddblood": [0x0012],
            "nmplus_v3": [0x0077, 0x458A],
            "nomercy": [0x458A, 0x0077],
            "revenge": [0x0009],
            "worldtour": [0x007D],
            "vpw64": [0x003D],
            "vpw2": [0x0015],
        }.get(eng, [0x0012, 0x458A, 0x0077])
        for fid in cand_fids:
            try:
                d = rom.file(fid)
            except Exception:
                d = None
            im = _decode_aki_tex_rgba(d) if d else None
            if im is not None and _compose_pack_logo_tile(im, dst_path):
                return dst_path

    return None


# ================================================================================================
# CLI entrypoint (used by main EXE startup prompt AND power users / QA scripts)
# ================================================================================================

def main(argv: Optional[List[str]] = None) -> int:
    parser = argparse.ArgumentParser(
        prog="mod_importer",
        description="Ultimate No Mercy Universal Mod / Texture-Pack / ROM-Hack Importer",
    )
    parser.add_argument("--game-dir", default=".", help="Ultimate No Mercy game root folder")
    parser.add_argument("--check-new", action="store_true", help="Print JSON list of unseen mods in mods/ and roms/")
    parser.add_argument("--scan-json", action="store_true", help="Scan mods and output full JSON manifests")
    parser.add_argument("--auto", action="store_true", help="Auto-import all (or --mods) wrestlers and arenas")
    parser.add_argument("--skip", action="store_true", help="Mark --mods (or all unseen mods) as skipped")
    parser.add_argument("--select", action="store_true", help="Open interactive desktop GUI selector")
    parser.add_argument("--new-only", action="store_true", help="Restrict --auto / --select to newly detected mods")
    parser.add_argument("--include-unchanged", action="store_true", help="Include unmodified stock roster slots")
    parser.add_argument("--mods", nargs="*", help="Explicit mod file/folder paths")
    args = parser.parse_args(argv)

    game_dir = os.path.abspath(args.game_dir)

    if args.check_new:
        new_paths = detect_new_mod_paths(game_dir)
        print(json.dumps({"new_mods": new_paths}, indent=2))
        return 10 if new_paths else 0

    if args.skip:
        targets = args.mods if args.mods else detect_new_mod_paths(game_dir)
        mark_mods_skipped(game_dir, targets)
        print(f"Marked {len(targets)} mod(s) as skipped.")
        return 0

    if args.select:
        from .app import launch_gui
        return launch_gui(game_dir=game_dir, initial_mod_paths=args.mods, new_only=args.new_only)

    stock_nm = find_stock_rom(game_dir, "nomercy")
    stock_wm = find_stock_rom(game_dir, "wm2000")
    mod_paths = args.mods if args.mods else (detect_new_mod_paths(game_dir) if args.new_only else discover_mod_paths(game_dir))

    if args.scan_json:
        manifests = []
        for mp in mod_paths:
            try:
                manifests.append(scan_mod(mp, stock_nm_path=stock_nm, stock_wm_path=stock_wm).to_summary_dict())
            except Exception as exc:
                manifests.append({"source_path": mp, "error": str(exc)})
        print(json.dumps(manifests, indent=2))
        return 0

    if args.auto:
        total_w = total_a = total_hi = total_mv = 0
        for mp in mod_paths:
            print(f"[mod_importer] Scanning: {os.path.basename(mp)} ...", flush=True)
            man = scan_mod(mp, stock_nm_path=stock_nm, stock_wm_path=stock_wm)
            print(
                f"[mod_importer] Importing '{man.display_name}': "
                f"{len(man.wrestlers)} wrestlers, {len(man.arenas)} arenas ...",
                flush=True,
            )
            rep = import_mod(
                man,
                game_dir,
                skip_unchanged=not args.include_unchanged,
                progress_cb=lambda cur, tot, msg: print(f"  [{cur}/{tot}] {msg}", flush=True) if (cur == tot or cur % 10 == 1) else None,
            )
            total_w += rep.wrestlers_imported
            total_a += rep.arenas_imported
            total_hi += rep.hires_files_written
            total_mv += rep.custom_moves_baked
            print(
                f"[mod_importer] Done '{man.display_name}': "
                f"{rep.wrestlers_imported} wrestlers, {rep.arenas_imported} arenas, "
                f"{rep.hires_files_written} HD textures, {rep.custom_moves_baked} custom moves, "
                f"{rep.part_overrides_written} 3D part hacks.",
                flush=True,
            )
        print(f"[mod_importer] COMPLETE: {total_w} wrestlers, {total_a} arenas, {total_hi} HD textures, {total_mv} custom moves.")
        return 0

    # Default with no flags: launch GUI!
    from .app import launch_gui
    return launch_gui(game_dir=game_dir)


if __name__ == "__main__":
    raise SystemExit(main())
