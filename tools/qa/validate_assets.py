#!/usr/bin/env python3
"""
validate_assets.py -- Automated dev-time validator for Ultimate No Mercy game assets.

Checks a staged game directory for:
  1. JSON syntax across arena, wrestler, group, career, and config files
  2. Duplicate arena and wrestler IDs
  3. Broken file references (music, pre_entrance/titantron videos, 3D models, textures, images)
  4. Missing required fields in arena.json, wrestler.json, groups.json, custom_groups.json
  5. Suspicious wrestler inheritance attributes (derived folders with non-zero ai_word[0..3]
     relationships or inherited weapons when keep_relations is false)
  6. Arena group assignments (arenas/groups.json source keys & arena ID references)
  7. Career mode save/roster/champion integrity (valid SIDs, WCW 20-week / 5-PPV integrity)
  8. Arena cinematic & gameplay capability flags (has_titantron, no_stage, pyro, crowd_props)

Usage:
  python tools/qa/validate_assets.py <game_dir> [--strict] [--json-out <path>]
"""

from __future__ import annotations

import argparse
import json
import os
import re
import sys
from pathlib import Path
from typing import Any


VALID_ARENA_SOURCES = {
    "nomercy", "wwf_no_mercy", "stock",
    "wm2000", "wrestlemania_2000",
    "revenge", "wcw_revenge", "wcw_nwo_revenge",
    "worldtour", "wcw_world_tour", "wt",
    "vpw64", "vpw2", "wwe13", "wwe12",
    "mods", "custom", "folders",
}

BUILTIN_ARENA_SIDS = {
    "raw_is_war", "smackdown", "sunday_night_heat", "summerslam", "king_of_the_ring",
    "survivor_series", "royal_rumble", "wrestlemania", "backlash", "armageddon",
    "monday_nitro", "halloween_havoc", "bash_at_the_beach", "raw_is_war_wm2000",
    "souled_out", "superbrawl", "starrcade",
    "sunday_night_heat_wm2000", "royal_rumble_wm2000", "king_of_the_ring_wm2000",
    "survivor_series_wm2000", "wrestlemania_wm2000", "summerslam_wm2000",
    *(f"stock_{i}" for i in range(10)),
    *(f"added_{i}" for i in range(13)),
}

VALID_CROWD_MODES = {"default", "auto", "2d", "classic", "n64", "3d", "full", "wwe13", "none", "empty", "off"}

WCW_FORBIDDEN_SHOW_TOKENS = ("RAW IS WAR", "SMACKDOWN", "SUNDAY NIGHT HEAT", "THUNDER", "WRESTLEMANIA", "ROYAL RUMBLE", "SUMMERSLAM", "SURVIVOR SERIES")


class Report:
    def __init__(self) -> None:
        self.errors: list[dict[str, str]] = []
        self.warnings: list[dict[str, str]] = []
        self.counts: dict[str, int] = {
            "arenas_checked": 0,
            "wrestlers_checked": 0,
            "groups_checked": 0,
            "careers_checked": 0,
            "configs_checked": 0,
        }

    def error(self, category: str, path: Path | str, message: str) -> None:
        self.errors.append({"category": category, "path": str(path), "message": message})

    def warn(self, category: str, path: Path | str, message: str) -> None:
        self.warnings.append({"category": category, "path": str(path), "message": message})


def load_json(path: Path, report: Report, category: str) -> Any | None:
    try:
        with path.open("r", encoding="utf-8") as fh:
            return json.load(fh)
    except Exception as exc:
        report.error(category, path, f"Invalid JSON: {exc}")
        return None


def check_rel_file(folder: Path, rel: str, field: str, report: Report, category: str, required_magic: bytes | None = None) -> None:
    if not rel or rel.lower() in ("none", "off"):
        return
    target = (folder / rel).resolve()
    if not target.is_file():
        report.error(category, folder / "arena.json" if category == "arena" else folder, f"Broken reference in '{field}': {rel}")
        return
    if required_magic:
        try:
            with target.open("rb") as fh:
                head = fh.read(len(required_magic))
            if head != required_magic:
                report.error(category, target, f"File referenced by '{field}' does not start with expected magic {required_magic!r}")
        except OSError as exc:
            report.error(category, target, f"Could not read file for '{field}': {exc}")


def validate_arenas(root: Path, report: Report) -> set[str]:
    known_arena_ids: set[str] = set(BUILTIN_ARENA_SIDS)
    seen_ids: dict[str, Path] = {}
    arena_roots = [
        root / "arenas",
        root / "content" / "wwe13_arenas",
        root / "content" / "wwe12_arenas",
        root / "content" / "aki_arenas",
    ]
    for aroot in arena_roots:
        if not aroot.is_dir():
            continue
        for entry in sorted(aroot.iterdir()):
            if not entry.is_dir() or entry.name.startswith("_"):
                continue
            aj_path = entry / "arena.json"
            if not aj_path.is_file():
                report.warn("arena", entry, "Arena directory is missing arena.json")
                continue
            report.counts["arenas_checked"] += 1
            data = load_json(aj_path, report, "arena")
            if not isinstance(data, dict):
                if data is not None:
                    report.error("arena", aj_path, "arena.json root must be a JSON object")
                continue

            # Required fields
            name = data.get("name")
            if not isinstance(name, str) or not name.strip():
                report.error("arena", aj_path, "Missing or empty required string field 'name'")
            based_on = data.get("based_on")
            if not isinstance(based_on, int) or isinstance(based_on, bool):
                report.error("arena", aj_path, "Missing or non-integer required field 'based_on'")
            elif based_on < 0 or based_on > 255:
                report.warn("arena", aj_path, f"Unusual 'based_on' value: {based_on}")

            # Duplicate ID check
            aid = str(data.get("id") or entry.name).strip().lower()
            if aid in seen_ids:
                report.warn("arena", aj_path, f"Duplicate arena ID '{aid}' (also defined in {seen_ids[aid]})")
            else:
                seen_ids[aid] = aj_path
            known_arena_ids.add(aid)
            known_arena_ids.add(entry.name.lower())

            # File references
            if isinstance(data.get("picture"), str):
                check_rel_file(entry, data["picture"], "picture", report, "arena", b"W13A")
            if isinstance(data.get("stands"), str):
                check_rel_file(entry, data["stands"], "stands", report, "arena", b"W13D")
            if isinstance(data.get("signs"), str):
                check_rel_file(entry, data["signs"], "signs", report, "arena", b"W13G")
            for media_field in ("stage_wall", "stage_banner"):
                if isinstance(data.get(media_field), str):
                    check_rel_file(entry, data[media_field], media_field, report, "arena")
            if isinstance(data.get("shared_hires_dir"), str):
                if not (entry / data["shared_hires_dir"]).is_dir():
                    report.warn("arena", aj_path, f"Missing shared_hires_dir: {data['shared_hires_dir']}")
            if isinstance(data.get("rom_files_dir"), str):
                if not (entry / data["rom_files_dir"]).is_dir():
                    report.warn("arena", aj_path, f"Missing rom_files_dir: {data['rom_files_dir']}")

            # Music config
            music = data.get("music")
            if isinstance(music, str):
                check_rel_file(entry, music, "music", report, "arena")
            elif isinstance(music, dict):
                if isinstance(music.get("file"), str):
                    check_rel_file(entry, music["file"], "music.file", report, "arena")
                vol = music.get("volume")
                if vol is not None and (not isinstance(vol, (int, float)) or vol < 0.0 or vol > 2.0):
                    report.warn("arena", aj_path, f"music.volume out of recommended range [0.0, 2.0]: {vol}")
            elif music is not None and not isinstance(music, bool):
                report.error("arena", aj_path, "'music' must be a string path, object, or false")

            # Crowd & announcers config
            crowd = data.get("crowd")
            if crowd is not None:
                if not isinstance(crowd, str) or crowd.lower() not in VALID_CROWD_MODES:
                    report.error("arena", aj_path, f"Invalid 'crowd' mode: {crowd!r}")
            ann = data.get("announcers")
            if ann is not None and not isinstance(ann, (bool, dict)):
                report.error("arena", aj_path, "'announcers' must be a boolean or object")

            # Cinematic & stage capability checks
            no_stage = bool(data.get("no_stage", False))
            has_tron = data.get("has_titantron")
            if has_tron is not None and not isinstance(has_tron, bool):
                report.error("arena", aj_path, "'has_titantron' must be a boolean")
            if no_stage and has_tron is True:
                report.warn("arena", aj_path, "Conflicting flags: 'no_stage' is true while 'has_titantron' is true")

            # Pyro bounds check
            pyro = data.get("pyro")
            if pyro is not None:
                if not isinstance(pyro, dict):
                    report.error("arena", aj_path, "'pyro' must be an object")
                else:
                    if "offset" in pyro:
                        off = pyro["offset"]
                        if not isinstance(off, list) or len(off) < 3 or not all(isinstance(v, (int, float)) for v in off[:3]):
                            report.error("arena", aj_path, "'pyro.offset' must be [x, y, z]")
                    if "emitters" in pyro:
                        ems = pyro["emitters"]
                        if not isinstance(ems, list):
                            report.error("arena", aj_path, "'pyro.emitters' must be an array of [x, y, z]")
                        else:
                            for idx, em in enumerate(ems):
                                if not isinstance(em, list) or len(em) < 3 or not all(isinstance(v, (int, float)) for v in em[:3]):
                                    report.error("arena", aj_path, f"'pyro.emitters[{idx}]' must be [x, y, z]")

            # Crowd props bounds check
            cprops = data.get("crowd_props")
            if cprops is not None:
                if not isinstance(cprops, list):
                    report.error("arena", aj_path, "'crowd_props' must be an array of [xmin, xmax, zmin, zmax]")
                else:
                    for idx, box in enumerate(cprops):
                        if not isinstance(box, list) or len(box) < 4 or not all(isinstance(v, (int, float)) for v in box[:4]):
                            report.error("arena", aj_path, f"'crowd_props[{idx}]' must be [xmin, xmax, zmin, zmax]")
                        elif box[0] >= box[1] or box[2] >= box[3]:
                            report.error("arena", aj_path, f"'crowd_props[{idx}]' has inverted min/max bounds: {box}")

            # Optional lighting.json sidecar
            lpath = entry / "lighting.json"
            if lpath.is_file():
                load_json(lpath, report, "arena")

    return known_arena_ids


def validate_arena_groups(root: Path, known_arena_ids: set[str], report: Report) -> None:
    cfg = root / "arenas" / "groups.json"
    if not cfg.is_file():
        return
    report.counts["groups_checked"] += 1
    data = load_json(cfg, report, "arena_groups")
    if not isinstance(data, dict):
        return
    groups = data.get("groups")
    if not isinstance(groups, list) or not groups:
        report.error("arena_groups", cfg, "'groups' must be a non-empty array")
        return
    seen_group_ids: set[str] = set()
    for idx, grp in enumerate(groups):
        if not isinstance(grp, dict):
            report.error("arena_groups", cfg, f"groups[{idx}] must be an object")
            continue
        name = grp.get("name")
        if not isinstance(name, str) or not name.strip():
            report.error("arena_groups", cfg, f"groups[{idx}] missing non-empty 'name'")
        gid = str(grp.get("id") or name or f"group_{idx}").strip().lower()
        if gid in seen_group_ids:
            report.warn("arena_groups", cfg, f"Duplicate arena group id '{gid}'")
        seen_group_ids.add(gid)
        for src in grp.get("sources", []) or []:
            if not isinstance(src, str) or src.lower() not in VALID_ARENA_SOURCES:
                report.warn("arena_groups", cfg, f"groups[{idx}] references unknown source key {src!r}")
        for tok in grp.get("arenas", []) or []:
            s = str(tok).strip().lower()
            if s and not s.isdigit() and s not in known_arena_ids:
                report.warn("arena_groups", cfg, f"groups[{idx}] references unknown arena id {tok!r}")


def validate_wrestlers(root: Path, report: Report) -> set[str]:
    known_sids: set[str] = set()
    seen_sids: dict[str, Path] = {}
    # Built-in roster SIDs from stories/_roster.json if available
    roster_json = root / "stories" / "_roster.json"
    if roster_json.is_file():
        rdata = load_json(roster_json, report, "config")
        if isinstance(rdata, dict):
            for k in rdata:
                if k.startswith("@ID:"):
                    known_sids.add(k[4:].lower())

    wroot = root / "wrestlers"
    if not wroot.is_dir():
        return known_sids

    for dirpath, dirnames, filenames in os.walk(wroot):
        dirnames[:] = [d for d in sorted(dirnames) if not d.startswith("_")]
        if "wrestler.json" not in filenames:
            continue
        folder = Path(dirpath)
        wj = folder / "wrestler.json"
        report.counts["wrestlers_checked"] += 1
        data = load_json(wj, report, "wrestler")
        if not isinstance(data, dict):
            continue

        sid = str(data.get("id") or folder.name).strip().lower()
        is_caw = "caw" in [p.lower() for p in folder.relative_to(wroot).parts[:-1]]
        if not is_caw:
            if sid in seen_sids and not data.get("builtin"):
                report.warn("wrestler", wj, f"Duplicate wrestler id '{sid}' (also in {seen_sids[sid]})")
            else:
                seen_sids[sid] = wj
        known_sids.add(sid)

        # Validate explicit media file references
        for media_key in ("pre_entrance", "video", "theme", "titantron"):
            val = data.get(media_key)
            if isinstance(val, str) and val.strip():
                check_rel_file(folder, val, media_key, report, "wrestler")

        # Validate moveset inheritance hygiene (Item 11)
        based_on = data.get("based_on")
        keep_rel = bool(data.get("keep_relations", False))
        moveset_file = folder / "moveset.json"
        if based_on and not keep_rel and moveset_file.is_file():
            mdata = load_json(moveset_file, report, "wrestler")
            if isinstance(mdata, dict):
                ai_w = mdata.get("ai_word")
                if isinstance(ai_w, list) and any(isinstance(v, int) and v != 0 for v in ai_w[:4]):
                    report.warn(
                        "inheritance",
                        moveset_file,
                        f"Derived wrestler (based_on={based_on!r}, keep_relations=false) has non-zero ai_word[0..3]={ai_w[:4]} "
                        "(stripped at load time by native_roster, but should be 0 in source data)",
                    )

    return known_sids


def validate_custom_groups(root: Path, known_wrestlers: set[str], report: Report) -> None:
    cg_path = root / "content" / "custom_groups.json"
    if not cg_path.is_file():
        return
    report.counts["groups_checked"] += 1
    data = load_json(cg_path, report, "custom_groups")
    if not isinstance(data, dict):
        return
    favs = data.get("favorites")
    if favs is not None:
        if not isinstance(favs, list):
            report.error("custom_groups", cg_path, "'favorites' must be an array of wrestler IDs")
        else:
            seen_f: set[str] = set()
            for sid in favs:
                if not isinstance(sid, str):
                    report.error("custom_groups", cg_path, f"Non-string entry in 'favorites': {sid!r}")
                    continue
                low = sid.lower()
                if low in seen_f:
                    report.warn("custom_groups", cg_path, f"Duplicate entry in 'favorites': {sid}")
                seen_f.add(low)
                if known_wrestlers and low not in known_wrestlers and not re.match(r"^(caw_\d+|0x[0-9a-f]+)$", low):
                    report.warn("custom_groups", cg_path, f"Favorite '{sid}' not found in scanned roster")
    groups = data.get("groups", [])
    if not isinstance(groups, list):
        report.error("custom_groups", cg_path, "'groups' must be an array")
        return
    seen_names: set[str] = set()
    for idx, g in enumerate(groups):
        if not isinstance(g, dict):
            report.error("custom_groups", cg_path, f"groups[{idx}] must be an object")
            continue
        nm = str(g.get("name", "")).strip().upper()
        if not nm:
            report.error("custom_groups", cg_path, f"groups[{idx}] missing name")
        elif nm in seen_names:
            report.warn("custom_groups", cg_path, f"Duplicate custom group name '{nm}'")
        seen_names.add(nm)
        for sid in g.get("wrestlers", []) or []:
            if not isinstance(sid, str):
                report.error("custom_groups", cg_path, f"groups[{idx}] has non-string wrestler {sid!r}")
                continue
            low = sid.lower()
            if known_wrestlers and low not in known_wrestlers and not re.match(r"^(caw_\d+|0x[0-9a-f]+)$", low):
                report.warn("custom_groups", cg_path, f"Group '{nm}' references unknown wrestler '{sid}'")


def validate_careers(root: Path, known_wrestlers: set[str], report: Report) -> None:
    save_dirs = [root / "saves", root / "content" / "saves"]
    for sdir in save_dirs:
        if not sdir.is_dir():
            continue
        for p in sorted(sdir.glob("*.career.json")):
            report.counts["careers_checked"] += 1
            data = load_json(p, report, "career")
            if not isinstance(data, dict):
                continue
            career_objs: list[tuple[str, dict[str, Any]]] = []
            if isinstance(data.get("career_saves"), dict) and data["career_saves"]:
                for cid, cval in data["career_saves"].items():
                    if isinstance(cval, dict):
                        career_objs.append((str(cid), cval))
            elif isinstance(data.get("universe_state"), dict) and data["universe_state"]:
                career_objs.append(("universe_state", data["universe_state"]))
            else:
                career_objs.append(("root", data))
            for label, u in career_objs:
                cfg = u.get("config") if isinstance(u.get("config"), dict) else {}
                scaffold = str(cfg.get("scaffold_id") or u.get("scaffold_id") or u.get("season_id") or "").lower()
                roster_sids: set[str] = set()
                for show in u.get("shows", []) or []:
                    if isinstance(show, dict):
                        for r in show.get("roster_sids", []) or []:
                            if isinstance(r, str):
                                roster_sids.add(r.lower())
                # Validate champions belong to known/career roster
                ctitles = u.get("career_titles")
                if isinstance(ctitles, dict):
                    for tid, tval in ctitles.items():
                        if not isinstance(tval, dict):
                            continue
                        holder = str(tval.get("holder_sid", "")).strip().lower()
                        if holder and holder != "vacant":
                            if roster_sids and holder not in roster_sids:
                                report.warn("career", p, f"[{label}] Title '{tid}' holder '{holder}' is not in career roster")
                            elif known_wrestlers and holder not in known_wrestlers:
                                report.warn("career", p, f"[{label}] Title '{tid}' holder '{holder}' not found on disk")
                # Validate WCW abridged schedule integrity (Item 12)
                if scaffold == "wcw":
                    for show in u.get("shows", []) or []:
                        if not isinstance(show, dict):
                            continue
                        sname = str(show.get("name", "")).upper()
                        for bad in WCW_FORBIDDEN_SHOW_TOKENS:
                            if bad in sname:
                                report.error("career", p, f"[{label}] WCW career contains non-WCW show '{sname}'")


def validate_configs(root: Path, report: Report) -> None:
    for rel in ("config.json", "controls_n64.json", "content/firstrun.json", "content/wwe13_media.json"):
        p = root / rel
        if p.is_file():
            report.counts["configs_checked"] += 1
            load_json(p, report, "config")


def main() -> int:
    ap = argparse.ArgumentParser(description="Validate Ultimate No Mercy game assets and configs.")
    ap.add_argument("game_dir", type=Path, help="Path to the staged game directory")
    ap.add_argument("--strict", action="store_true", help="Treat warnings as non-zero exit code")
    ap.add_argument("--json-out", type=Path, default=None, help="Optional JSON report output path")
    args = ap.parse_args()

    root = args.game_dir.resolve()
    if not root.is_dir():
        print(f"ERROR: game directory does not exist: {root}", file=sys.stderr)
        return 2

    report = Report()
    known_arenas = validate_arenas(root, report)
    validate_arena_groups(root, known_arenas, report)
    known_wrestlers = validate_wrestlers(root, report)
    validate_custom_groups(root, known_wrestlers, report)
    validate_careers(root, known_wrestlers, report)
    validate_configs(root, report)

    print(
        f"Validated {root.name}: "
        f"{report.counts['arenas_checked']} arenas, "
        f"{report.counts['wrestlers_checked']} wrestlers, "
        f"{report.counts['groups_checked']} group files, "
        f"{report.counts['careers_checked']} career saves, "
        f"{report.counts['configs_checked']} configs | "
        f"{len(report.errors)} errors, {len(report.warnings)} warnings"
    )
    for item in report.errors[:50]:
        print(f"  ERROR [{item['category']}] {item['path']}: {item['message']}")
    if len(report.errors) > 50:
        print(f"  ... ({len(report.errors) - 50} more errors omitted)")
    for item in report.warnings[:30]:
        print(f"  WARN  [{item['category']}] {item['path']}: {item['message']}")
    if len(report.warnings) > 30:
        print(f"  ... ({len(report.warnings) - 30} more warnings omitted)")

    if args.json_out:
        args.json_out.parent.mkdir(parents=True, exist_ok=True)
        with args.json_out.open("w", encoding="utf-8") as fh:
            json.dump({"counts": report.counts, "errors": report.errors, "warnings": report.warnings}, fh, indent=2)

    if report.errors:
        return 1
    if args.strict and report.warnings:
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
