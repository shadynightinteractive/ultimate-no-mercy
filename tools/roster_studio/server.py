#!/usr/bin/env python3
"""Ultimate No Mercy -- Roster & Content Studio: the local server.

    python tools/roster_studio/server.py --game-dir D:/path/to/game

Serves the web app in static/ and a small JSON API over the game folder's own files (wrestlers/, arenas/, stories/,
families.json, select_pages.json, mod/gen/roster_groups.json). Python 3 standard library only; it listens on
127.0.0.1 and never reaches the network.

How it writes:
  * JSON is written to "<file>.tmp", the file there now is copied to "<file>.bak", then the .tmp takes its place
    (os.replace: the file is never half-written). A file that was plain json.dump output is written back in exactly
    that form, so loading and saving an importer's file without a change gives the same bytes.
  * A change to an imported or built-in wrestler goes into wrestler.override.json (only the keys that differ, as a
    JSON Merge Patch), the way tools/FORMATS_overrides.md says an editor must.
  * A media file that is replaced is kept as "<file>.bak" first.
  * Nothing outside --game-dir is ever read or written (except caw_labels.json beside this file).
"""
import argparse
import base64
import json
import mimetypes
import os
import re
import shutil
import struct
import sys
import threading
import time
import urllib.parse
import webbrowser
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import caw_schema as S          # noqa: E402
import story_prompt as SP       # noqa: E402
import validators as V          # noqa: E402

VERSION = "1.0.0"
STATIC = os.path.join(HERE, "static")
DATA = os.path.join(HERE, "data")
MAX_JSON = 32 << 20
MAX_MEDIA = 2 << 30
AUDIO_EXTS = (".mp3", ".ogg", ".flac", ".wav", ".m4a", ".opus", ".aac", ".wma")
VIDEO_EXTS = (".mp4", ".webm", ".mkv", ".wmv", ".avi", ".mov", ".m4v")
SERVED_EXTS = AUDIO_EXTS + VIDEO_EXTS + (".png", ".jpg", ".jpeg", ".webp", ".gif")
MEDIA_TYPES = {".mp3": "audio/mpeg", ".ogg": "audio/ogg", ".flac": "audio/flac", ".wav": "audio/wav", ".m4a": "audio/mp4",
               ".opus": "audio/ogg", ".aac": "audio/aac", ".wma": "audio/x-ms-wma", ".mp4": "video/mp4", ".m4v": "video/mp4",
               ".webm": "video/webm", ".mkv": "video/x-matroska", ".wmv": "video/x-ms-wmv", ".avi": "video/x-msvideo",
               ".mov": "video/quicktime", ".png": "image/png", ".jpg": "image/jpeg", ".jpeg": "image/jpeg",
               ".webp": "image/webp", ".gif": "image/gif"}
BAD_NAME = re.compile(r'[<>:"/\\|?*\x00-\x1f]')


class ApiError(Exception):
    def __init__(self, status, message, **extra):
        super().__init__(message)
        self.status, self.message, self.extra = status, message, extra


# ---- writing JSON safely ----------------------------------------------------------------------------------------------
def _inline(v):
    return json.dumps(v, ensure_ascii=False, separators=(", ", ": "))


def dump_compact(v, indent=2, width=110, level=0):
    """The studio's own layout for hand-kept files: objects one key a line; a list of plain values, or a small flat
    object inside a list, on one line while it fits."""
    pad, pad_in = " " * (indent * level), " " * (indent * (level + 1))
    scalar = lambda x: not isinstance(x, (dict, list))
    if isinstance(v, dict):
        if not v:
            return "{}"
        return "{\n" + ",\n".join("%s%s: %s" % (pad_in, json.dumps(k, ensure_ascii=False), dump_compact(x, indent, width, level + 1))
                                  for k, x in v.items()) + "\n" + pad + "}"
    if isinstance(v, list):
        if not v:
            return "[]"
        if all(scalar(x) for x in v):
            one = _inline(v)
            if len(one) + len(pad_in) <= max(width, 190 if all(isinstance(x, (int, float)) for x in v) else width):
                return one
        parts = []
        for x in v:
            if isinstance(x, dict) and x and all(scalar(y) or (isinstance(y, list) and all(scalar(z) for z in y)) for y in x.values()) \
                    and len(_inline(x)) + len(pad_in) <= width:
                parts.append(pad_in + _inline(x))
            else:
                parts.append(pad_in + dump_compact(x, indent, width, level + 1))
        return "[\n" + ",\n".join(parts) + "\n" + pad + "]"
    return json.dumps(v, ensure_ascii=False)


def detect_style(raw):
    """How a JSON file on disk was written -> a style to write it back in. A file that is exactly json.dumps output
    (any indent, either ensure_ascii) keeps that form byte for byte."""
    style = {"kind": "compact", "indent": 2, "newline": "\n", "final": True, "bom": False}
    if raw is None:
        return style
    style["bom"] = raw.startswith(b"\xef\xbb\xbf")
    try:
        text = raw.decode("utf-8-sig")
        obj = V.parse_json(text)
    except (UnicodeDecodeError, ValueError):
        return style
    style["newline"] = "\r\n" if "\r\n" in text else "\n"
    plain = text.replace("\r\n", "\n")
    body = plain.rstrip("\n")
    style["final"] = plain.endswith("\n")
    for indent in (1, 2, 4, 3, None, "\t"):
        for ascii_only in (False, True):
            try:
                if json.dumps(obj, indent=indent, ensure_ascii=ascii_only) == body:
                    style.update(kind="dump", indent=indent, ensure_ascii=ascii_only)
                    return style
            except (TypeError, ValueError):
                pass
    m = re.search(r"\n( +)\S", plain)
    if m:
        style["indent"] = min(len(m.group(1)), 8)
    return style


def render_json(data, style):
    if style["kind"] == "dump":
        text = json.dumps(data, indent=style["indent"], ensure_ascii=style.get("ensure_ascii", False))
    else:
        text = dump_compact(data, style["indent"])
    if style["final"]:
        text += "\n"
    if style["newline"] != "\n":
        text = text.replace("\n", style["newline"])
    return (b"\xef\xbb\xbf" if style["bom"] else b"") + text.encode("utf-8", "surrogateescape")


def keep_order(original, edited):
    """edited with its objects' keys in the order the file had them (new keys after): a browser sorts number-like keys."""
    if isinstance(original, dict) and isinstance(edited, dict):
        out = {k: keep_order(original[k], edited[k]) for k in original if k in edited}
        out.update((k, v) for k, v in edited.items() if k not in original)
        return out
    if isinstance(original, list) and isinstance(edited, list):
        return [keep_order(o, e) if i < len(original) else e for i, (o, e) in enumerate(zip(original + [None] * len(edited), edited))]
    return edited


# ---- photos: photo.bin (wrestlers README: 16 colours, then 64 x 64 at 4 bits a pixel) ----------------------------------
def _chunk(tag, data):
    return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)


def png_rgba(w, h, rgba):
    raw = b"".join(b"\x00" + rgba[y * w * 4:(y + 1) * w * 4] for y in range(h))
    return b"\x89PNG\r\n\x1a\n" + _chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) + \
        _chunk(b"IDAT", zlib.compress(raw, 9)) + _chunk(b"IEND", b"")


def photo_to_rgba(data):
    """photo.bin -> 64 x 64 RGBA bytes"""
    if len(data) != S.PHOTO_BYTES:
        raise ValueError("photo.bin must be %d bytes" % S.PHOTO_BYTES)
    pal = []
    for c in struct.unpack(">16H", data[:32]):
        r, g, b = c >> 11, (c >> 6) & 31, (c >> 1) & 31
        pal.append(bytes(((r << 3) | (r >> 2), (g << 3) | (g >> 2), (b << 3) | (b >> 2), 255)))
    out = bytearray()
    for byte in data[32:]:
        out += pal[byte >> 4] + pal[byte & 15]
    return bytes(out)


def rgba_to_photo(rgba):
    """64 x 64 RGBA -> photo.bin: reduced to 16 colours by median cut (tools/wrestler_photo.py's format: the palette as
    RGBA5551, big-endian, then two pixels a byte)."""
    if len(rgba) != 64 * 64 * 4:
        raise ValueError("the picture must be 64 x 64 RGBA")
    px = []
    for i in range(0, len(rgba), 4):
        a = rgba[i + 3]
        px.append((rgba[i] * a // 255, rgba[i + 1] * a // 255, rgba[i + 2] * a // 255))
    boxes = [sorted(set(px))]
    counts = {}
    for p in px:
        counts[p] = counts.get(p, 0) + 1
    while len(boxes) < 16:
        best, best_span, best_ch = None, 0, 0
        for bi, box in enumerate(boxes):
            if len(box) < 2:
                continue
            for ch in range(3):
                span = max(c[ch] for c in box) - min(c[ch] for c in box)
                weight = span * sum(counts[c] for c in box)
                if weight > best_span:
                    best, best_span, best_ch = bi, weight, ch
        if best is None:
            break
        box = sorted(boxes.pop(best), key=lambda c: c[best_ch])
        half, run, cut = sum(counts[c] for c in box) / 2, 0, 1
        for k, c in enumerate(box[:-1]):
            run += counts[c]
            cut = k + 1
            if run >= half:
                break
        boxes += [box[:cut], box[cut:]]
    palette, index = [], {}
    for bi, box in enumerate(boxes):
        n = sum(counts[c] for c in box)
        palette.append(tuple(sum(c[ch] * counts[c] for c in box) // n for ch in range(3)))
        for c in box:
            index[c] = bi
    palette += [(0, 0, 0)] * (16 - len(palette))
    tlut = b"".join(struct.pack(">H", (r >> 3) << 11 | (g >> 3) << 6 | (b >> 3) << 1 | 1) for r, g, b in palette)
    idx = [index[p] for p in px]
    return tlut + bytes(idx[i] << 4 | idx[i + 1] for i in range(0, len(idx), 2))


# ---- the studio: every operation on a game folder ---------------------------------------------------------------------
class Studio:
    def __init__(self, game_dir, backups="beside", labels_path=None):
        self.game = os.path.realpath(game_dir)
        if not os.path.isdir(self.game):
            raise SystemExit("not a folder: %s" % game_dir)
        self.paths = V.GamePaths(self.game)
        self.backups = backups
        self.labels_path = labels_path or os.path.join(HERE, S.LABELS_FILE)
        self.lock = threading.RLock()

    # -- paths
    def resolve(self, rel, must_exist=False):
        """A path inside the game folder, or ApiError: nothing outside it is ever touched."""
        if not isinstance(rel, str) or "\x00" in rel:
            raise ApiError(400, "a path inside the game folder is needed")
        rel = rel.replace("\\", "/")
        if rel.startswith("/"):
            raise ApiError(400, "a path inside the game folder is needed, not %s" % rel)
        rel = rel.rstrip("/")
        if os.path.isabs(rel) or re.match(r"^[A-Za-z]:", rel) or any(p in ("..", "") for p in rel.split("/") if rel):
            raise ApiError(400, "the path must stay inside the game folder: %s" % rel)
        path = os.path.join(self.game, *rel.split("/")) if rel else self.game
        real = os.path.realpath(path)
        if real != self.game and not real.startswith(self.game + os.sep):
            raise ApiError(400, "the path leads outside the game folder: %s" % rel)
        if must_exist and not os.path.exists(path):
            raise ApiError(404, "%s isn't there" % rel)
        return path

    def rel(self, path):
        return os.path.relpath(path, self.game).replace("\\", "/")

    # -- backups and writes
    def backup(self, path):
        """Keeps the file at `path` before it is replaced -> where the copy went (None: there was nothing to keep)."""
        if not os.path.isfile(path):
            return None
        if self.backups == "central":
            dest = os.path.join(self.game, "_roster_studio_backups", self.rel(path) + "." + time.strftime("%Y%m%d-%H%M%S") + ".bak")
            os.makedirs(os.path.dirname(dest), exist_ok=True)
        else:
            dest = path + ".bak"
        shutil.copy2(path, dest)
        return dest

    def write_bytes(self, path, data):
        """.tmp, .bak, replace -> the backup's path (or None)"""
        os.makedirs(os.path.dirname(path), exist_ok=True)
        tmp = path + ".tmp"
        with open(tmp, "wb") as f:
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        try:
            kept = self.backup(path)
            os.replace(tmp, path)
        except BaseException:
            if os.path.exists(tmp):
                os.remove(tmp)
            raise
        return kept

    def write_json(self, path, data):
        raw = None
        if os.path.isfile(path):
            with open(path, "rb") as f:
                raw = f.read()
        style = detect_style(raw)
        if raw is not None:
            try:
                data = keep_order(V.parse_json(raw.decode("utf-8-sig")), data)
            except (UnicodeDecodeError, ValueError):
                pass
        new = render_json(data, style)
        if raw is not None and new == raw:
            return {"changed": False, "backup": None}
        kept = self.write_bytes(path, new)
        return {"changed": True, "backup": self.rel(kept) if kept else None}

    def remove(self, path):
        """takes a file away, keeping it as a backup"""
        kept = self.backup(path)
        os.remove(path)
        return self.rel(kept) if kept else None

    @staticmethod
    def mtime(path):
        """the file's change stamp, as text: a browser can't hold a nanosecond count in a number"""
        try:
            st = os.stat(path)
            return "%d-%d" % (st.st_mtime_ns, st.st_size)
        except OSError:
            return None

    def check_unchanged(self, path, expect):
        """the dirty-state guard between the browser and the disk: 409 when the file changed since it was loaded"""
        if expect is not None and self.mtime(path) != expect:
            raise ApiError(409, "%s changed on disk since it was opened here. Reload it, or save again to overwrite."
                           % self.rel(path), conflict=True)

    # -- overall
    def state(self):
        P = self.paths
        there = lambda p: os.path.exists(p)
        return {"version": VERSION, "game_dir": self.game, "backups": self.backups,
                "has": {"wrestlers": there(P.wrestlers), "arenas": there(P.arenas), "stories": there(P.stories),
                        "roster_json": there(P.roster_json), "pages": there(P.pages), "groups": there(P.groups), "ids": there(P.ids)},
                "files": {"pages": self.rel(P.pages), "groups": self.rel(P.groups), "ids": self.rel(P.ids),
                          "families": "wrestlers/families.json"},
                "schema": S.client_schema(self.labels_path)}

    def diagnostics(self):
        d = V.diagnostics(self.game)
        return {"issues": d["issues"], "counts": d["counts"]}

    # -- roster
    def _card(self, e, fam_of, hidden, listed, groups):
        j = e["json"] if isinstance(e["json"], dict) else {}
        f = e["files"]
        n = e["number"]
        name = j.get("name") if isinstance(j.get("name"), str) and j.get("name") else None
        kinds = []
        if e["status"] == "stock":
            kinds.append("builtin")
        elif e["status"] == "replaces":
            kinds.append("replaces")
        elif "based_on" in j or "builtin" in j:
            kinds.append("based_on")
        if "looks" in j:
            kinds.append("looks")
        if f["low_model"]:
            kinds.append("low_model")
        if f["hd"]:
            kinds.append("hd_model")
        if isinstance(j.get("wwe13_models"), list) and j["wwe13_models"] and j["wwe13_models"][0]:
            kinds.append("wwe13")
        src = j.get("source") if isinstance(j.get("source"), dict) else {}
        sid = e["sid"]
        return {"path": e["path"], "folder": e["folder"], "sid": sid, "number": "0x%04X" % n if n else None, "status": e["status"],
                "name": name or (sid or e["folder"]).replace("_", " ").upper(), "has_name": bool(name),
                "short_name": j.get("short_name") if isinstance(j.get("short_name"), str) else "",
                "nick": j.get("nick") if isinstance(j.get("nick"), str) else "",
                "promotion": e["promotion"], "collection": e["collection"], "nested_in": e["nested_in"],
                "kinds": kinds, "based_on": e.get("based_on_sid"), "class": j.get("class") if isinstance(j.get("class"), str) else "",
                "source_game": src.get("game") if isinstance(src.get("game"), str) else "",
                "imported": bool(src) or e["status"] == "stock",
                "override": f["override"], "portrait": bool(f["portrait"] or f["photo_bin"]), "theme": f["theme"], "video": f["video"],
                "family": fam_of.get(n), "hidden": hidden.get(n, 0), "pages": listed.get(n, []),
                "groups": sorted(g for g, members in groups.items() if sid in members) if sid else [],
                "errors": sum(1 for s, _, _ in e["issues"] if s == "error"),
                "warnings": sum(1 for s, _, _ in e["issues"] if s == "warning"),
                "mtime": self.mtime(os.path.join(e["abs"], "photo.bin")) or 0}

    def load_doc(self, path, default=None):
        """a JSON file for an editor -> {path, exists, data, error, mtime}"""
        out = {"path": self.rel(path), "exists": os.path.isfile(path), "data": default, "error": None, "mtime": self.mtime(path)}
        if out["exists"]:
            data, why = V.read_json(path)
            if why:
                out["error"] = why
                with open(path, "rb") as f:
                    out["raw"] = f.read(MAX_JSON).decode("utf-8", "replace")
            else:
                out["data"] = data
        return out

    def groups_doc(self):
        P = self.paths
        doc = self.load_doc(P.groups)
        if not doc["exists"]:
            fallback, _ = V.read_json(os.path.join(DATA, "roster_groups.json"))
            doc["data"] = fallback if isinstance(fallback, dict) else {}
            doc["from_default"] = True
        return doc

    def roster(self):
        P = self.paths
        r = V.Roster(self.game)
        rep = V.check_families(P.wrestlers, r) if os.path.isdir(P.wrestlers) else V.FamilyReport()
        fam_of = {}
        for where, name, slot, vs in rep.families:
            for n in dict.fromkeys([slot] + [x for x, _ in vs]):
                fam_of.setdefault(n, {"id": name, "head": n == slot, "size": len(vs), "from": where.replace("\\", "/")})
        games = V.source_games(r)
        pages = self.load_doc(P.pages)
        page_issues, listed = V.check_pages(pages["data"], r, games) if isinstance(pages["data"], dict) else ([], {})
        groups = self.groups_doc()
        group_map = {g: m for g, m in groups["data"].items() if isinstance(m, list)} if isinstance(groups["data"], dict) else {}
        cards = [self._card(e, fam_of, rep.hidden, listed, group_map) for e in r.entries]
        family_docs = [self.load_doc(p) for p in V.family_files(P.wrestlers)] if os.path.isdir(P.wrestlers) else []
        builtins = [{"sid": sid, "number": "0x%04X" % n} for n, sid in sorted(r.builtin_sid.items())]
        stock_folders = {e["number"] for e in r.entries if e["status"] in ("stock", "replaces")}
        return {"wrestlers": cards, "promotions": sorted({c["promotion"] for c in cards}), "collections": sorted(r.collections),
                "games": sorted(games), "roster_source": r.roster_source,
                "builtins": builtins, "builtins_without_folder": [b["sid"] for b in builtins if int(b["number"], 16) not in stock_folders],
                "known_ids": sorted(r.sids),
                "removed": [{"sid": s, "number": "0x%04X" % n, "collection": c} for s, n, c in r.removed],
                "families": V.families_summary(rep, r), "family_docs": family_docs,
                "default_families": S.default_families_json(),
                "pages": pages, "page_issues": [{"severity": s, "message": m} for s, m in page_issues],
                "groups": groups, "ids": self.load_doc(P.ids)}

    def _wrestler_folder(self, rel):
        folder = self.resolve(rel, must_exist=True)
        if not os.path.isfile(os.path.join(folder, "wrestler.json")):
            raise ApiError(404, "%s has no wrestler.json" % rel)
        if not (self.rel(folder) + "/").startswith("wrestlers/"):
            raise ApiError(400, "%s isn't in the wrestlers folder" % rel)
        return folder

    def wrestler(self, rel):
        folder = self._wrestler_folder(rel)
        r = V.Roster(self.game)
        e = next((x for x in r.entries if x["path"] == self.rel(folder)), None)
        base = self.load_doc(os.path.join(folder, "wrestler.json"))
        over = self.load_doc(os.path.join(folder, V.OVERRIDE_FILE))
        eff = V.effective(folder)
        files = V.folder_files(folder)
        imported = isinstance(base["data"], dict) and (isinstance(base["data"].get("source"), dict) or
                                                      ("builtin" in base["data"] and "based_on" not in base["data"]))
        based_on_looks = None
        if e and e.get("based_on_number"):
            b = next((x for x in r.entries if x["number"] == e["based_on_number"] and isinstance(x["json"], dict) and "looks" in x["json"]), None)
            if b and not any(s == "error" and c == "looks" for s, c, _ in b["issues"]):
                based_on_looks = b["json"]["looks"]
        return {"path": self.rel(folder), "base": base, "override": over, "effective": eff if isinstance(eff, dict) else None,
                "files": files, "listing": sorted(os.listdir(folder)), "imported": imported,
                "save_mode": "override" if imported or over["exists"] else "json",
                "sid": e["sid"] if e else None, "number": "0x%04X" % e["number"] if e and e["number"] else None,
                "status": e["status"] if e else "skipped", "based_on_sid": e.get("based_on_sid") if e else None,
                "based_on_looks": based_on_looks,
                "issues": [{"severity": s, "code": c, "message": m} for s, c, m in (e["issues"] if e else [])],
                "moves": self.load_doc(os.path.join(folder, "moves.json")) if files["moves_json"] else None,
                "materials": self.load_doc(os.path.join(folder, "materials.json")) if files["materials_json"] else None,
                "known_ids": sorted(r.sids)}

    def validate(self, kind, data, rel=None):
        """Live checks on what an editor holds, before anything is written."""
        folder = self.resolve(rel) if rel else None
        if kind == "wrestler":
            found = V.check_wrestler_json(data)
        elif kind == "moves":
            found = V.check_moves_json(data)
        elif kind == "materials":
            found = V.check_materials(data)
        elif kind == "arena":
            found = V.check_arena_json(data, folder if folder and os.path.isdir(folder) else None)
        elif kind == "lighting":
            found = [(s, "lighting", m) for s, m in V.check_lighting(data, "lighting")]
        elif kind == "story":
            r = V.Roster(self.game)
            schema, _ = V.load_story_schema(self.game)
            strict = os.path.isfile(self.paths.roster_json) and r.roster_source == self.rel(self.paths.roster_json)
            _, arenas, tron_map = V.installed_arenas_catalog(self.game, roster=r)
            return {"issues": [{"severity": s, "code": c, "message": m} for s, c, m in V.check_story(data, r, schema, arenas, strict, tron_map)],
                    "graph": V.story_graph(data) if isinstance(data, dict) else None}
        elif kind in ("families", "pages", "groups", "ids"):
            r = V.Roster(self.game)
            if kind == "families":
                root = self.paths.wrestlers
                target = folder or os.path.join(root, "families.json")
                shown = os.path.relpath(target, root).replace("\\", "/")
                files = V.family_files(root)
                if target not in files:                 # (a file not written yet: where the game would read it)
                    own = [p for p in files + [target] if os.path.dirname(p) == root]
                    rest = sorted((p for p in files + [target] if os.path.dirname(p) != root),
                                  key=lambda p: V.folded_key(os.path.relpath(os.path.dirname(p), root)))
                    files = own + rest
                rep = V.check_families(self.paths.wrestlers, r, files, {shown: data})
                mine = [(e, w) for f, e, w in rep.files if f.replace("\\", "/") == shown]
                found = [("error", "families", m) for e, _ in mine for m in e] + [("warning", "families", m) for _, w in mine for m in w]
                return {"issues": [{"severity": s, "code": c, "message": m} for s, c, m in found], "families": V.families_summary(rep, r)}
            if kind == "pages":
                found = [(s, "pages", m) for s, m in V.check_pages(data, r, V.source_games(r))[0]]
            elif kind == "groups":
                found = [(s, "groups", m) for s, m in V.check_groups(data, r)]
            else:
                found = [(s, "ids", m) for s, m in V.check_roster_ids(data)]
        else:
            found = []
        return {"issues": [{"severity": s, "code": c, "message": m} for s, c, m in found]}

    def kind_of(self, path):
        """which checker a JSON file's name asks for"""
        rel, name = self.rel(path), os.path.basename(path)
        if rel.startswith("wrestlers/"):
            return {"families.json": "families", "wrestler.json": "wrestler", "moves.json": "moves", "materials.json": "materials"}.get(name) \
                or ("pages" if name == "select_pages.json" else None)
        if path == self.paths.pages:
            return "pages"
        if path == self.paths.groups:
            return "groups"
        if path == self.paths.ids:
            return "ids"
        if name == "arena.json":
            return "arena"
        if name == "lighting.json":
            return "lighting"
        if rel.startswith("stories/") and V.story_listed(name) or rel.startswith("stories/test_"):
            return "story"
        return None

    def save_json(self, rel, data, expect=None, force=False):
        """Any .json file in the game folder, checked by its kind first. Errors stop the save unless force."""
        path = self.resolve(rel)
        if not path.lower().endswith(".json"):
            raise ApiError(400, "only .json files are saved this way")
        with self.lock:
            self.check_unchanged(path, expect)
            kind = self.kind_of(path)
            checked = self.validate(kind, data, self.rel(os.path.dirname(path)) if kind == "arena" else rel) if kind else {"issues": []}
            errors = [i for i in checked["issues"] if i["severity"] == "error"]
            if errors and not force:
                raise ApiError(422, "not saved: %d problem%s the game would not accept" % (len(errors), "" if len(errors) == 1 else "s"),
                               issues=checked["issues"])
            done = self.write_json(path, data)
            return dict(done, path=self.rel(path), mtime=self.mtime(path), issues=checked["issues"])

    def save_wrestler(self, rel, data, mode, expect=None, force=False):
        """mode "json": data is his wrestler.json. mode "override": data is the wrestler as he should load; only what
        differs from his wrestler.json is written to wrestler.override.json (identity keys never: O5)."""
        folder = self._wrestler_folder(rel)
        if not isinstance(data, dict):
            raise ApiError(400, "a wrestler is a JSON object")
        if mode not in ("json", "override"):
            raise ApiError(400, 'mode is "json" or "override"')
        jp, op = os.path.join(folder, "wrestler.json"), os.path.join(folder, V.OVERRIDE_FILE)
        expect = expect or {}
        with self.lock:
            base, why = V.read_json(jp)
            if mode == "override":
                if why or not isinstance(base, dict):
                    raise ApiError(409, "his wrestler.json isn't valid JSON: fix it before saving an override over it")
                if "override" in expect:
                    self.check_unchanged(op, expect["override"])
                if "json" in expect:
                    self.check_unchanged(jp, expect["json"])
                changed_identity = [k for k in S.IDENTITY_KEYS if data.get(k) != base.get(k)]
                if changed_identity:
                    raise ApiError(400, "%s can't change through an override (a wrestler's identity is his folder's: O5). "
                                        "Save to wrestler.json to change it." % ", ".join('"%s"' % k for k in changed_identity))
                patch = {k: v for k, v in V.diff_patch(base, data).items() if k not in S.IDENTITY_KEYS}
                result = V.merge_patch(base, patch)
            else:
                if "json" in expect:
                    self.check_unchanged(jp, expect["json"])
                old_over = V.usable_override(V.read_json(op)[0]) if os.path.exists(op) else None
                result = V.merge_patch(data, old_over) if old_over else data
            found = V.check_wrestler_json(result)
            issues = [{"severity": s, "code": c, "message": m} for s, c, m in found]
            errors = [i for i in issues if i["severity"] == "error"]
            if errors and not force:
                raise ApiError(422, "not saved: the game would skip him (%s)" % errors[0]["message"], issues=issues)
            if mode == "override":
                if patch:
                    done = self.write_json(op, patch)
                    done["keys"] = len(patch)
                elif os.path.isfile(op):
                    done = {"changed": True, "backup": self.remove(op), "keys": 0, "removed": True}
                else:
                    done = {"changed": False, "backup": None, "keys": 0}
                done["path"] = self.rel(op)
            else:
                done = self.write_json(jp, data)
                done["path"] = self.rel(jp)
            return dict(done, issues=issues, mtimes={"json": self.mtime(jp), "override": self.mtime(op)})

    def _new_folder(self, parent_rel, folder, root_rel):
        if not isinstance(folder, str) or not folder.strip() or BAD_NAME.search(folder) or folder.strip() != folder or folder.endswith("."):
            raise ApiError(400, 'the folder\'s name can\'t be empty, end with a dot or hold any of < > : " / \\ | ? *')
        if folder.startswith(("_", ".")):
            raise ApiError(400, "a folder starting with _ or . is skipped by the game")
        parent = self.resolve((root_rel + "/" + (parent_rel or "")).strip("/"))
        for part in [p for p in (parent_rel or "").replace("\\", "/").split("/") if p]:
            if BAD_NAME.search(part) or part.startswith(("_", ".")):
                raise ApiError(400, "the collection folder %s would be skipped by the game or isn't a valid name" % part)
        dest = os.path.join(parent, folder)
        if os.path.exists(dest):
            raise ApiError(409, "%s is there already" % self.rel(dest))
        return dest

    def new_wrestler(self, req):
        """The New Wrestler wizard: from the template (wrestlers/_example/wrestler.json, else this tool's copy) or as a
        copy of a wrestler's folder. His ID must be one nobody has."""
        source = req.get("source", "template")
        with self.lock:
            r = V.Roster(self.game)
            dest = self._new_folder(req.get("collection", ""), req.get("folder"), "wrestlers")
            walk = os.path.dirname(dest)
            while os.path.realpath(walk) != os.path.realpath(self.paths.wrestlers):
                if os.path.isfile(os.path.join(walk, "wrestler.json")) and not req.get("nest"):
                    raise ApiError(400, "%s is a wrestler's folder: a folder made inside it joins his family (nesting). "
                                        "Pick a collection folder, or confirm nesting." % self.rel(walk))
                walk = os.path.dirname(walk)
            wanted = req.get("id") or ""
            if wanted and (not isinstance(wanted, str) or V.number_of(wanted) >= 0):
                raise ApiError(400, 'the ID is text ("stone_cold_99"), not a number: the game gives the number itself')
            sid = V.clean_id(wanted or os.path.basename(dest))
            if sid in r.sids:
                raise ApiError(409, 'the ID %s is taken (%s): he would load as %s~2. Pick another folder name or ID.'
                               % (sid, "a built-in Superstar's or another folder's", sid), field="id")
            if source == "clone":
                src = self._wrestler_folder(req.get("clone_path"))
                j, why = V.read_json(os.path.join(src, "wrestler.json"))
                if why or not isinstance(j, dict):
                    raise ApiError(409, "the wrestler to copy has a wrestler.json that isn't valid JSON")
                j = dict(j)
                e = next((x for x in r.entries if x["abs"] == src), None)
                if "builtin" in j and "based_on" not in j:        # a copy of a built-in's folder is a wrestler of his own
                    j = {("based_on" if k == "builtin" else k): v for k, v in j.items()}
                for k in ("id", "string_id", "replaces"):
                    j.pop(k, None)
                j["about"] = "A copy of %s, made with Roster Studio." % (e["sid"] if e and e["sid"] else os.path.basename(src))
            else:
                j = None
                for path in (os.path.join(self.paths.wrestlers, "_example", "wrestler.json"), os.path.join(DATA, "example_wrestler.json")):
                    if os.path.isfile(path):
                        j, _ = V.read_json(path)
                        if isinstance(j, dict):
                            break
                if not isinstance(j, dict):
                    j = {"based_on": "the_rock", "name": "MY WRESTLER", "short_name": "MINE"}
                j = dict(j)
                j.pop("id", None)
                j["about"] = "Made with Roster Studio from the template."
                if req.get("based_on"):
                    j["based_on"] = req["based_on"]
            for k in ("name", "short_name"):
                if isinstance(req.get(k), str) and req[k]:
                    j[k] = req[k]
            if wanted and sid != V.clean_id(os.path.basename(dest)):
                j = dict([("id", sid)] + [(k, v) for k, v in j.items()])
            ref = j.get("based_on")
            if isinstance(ref, str) and V.number_of(ref) < 0 and not r.lookup(ref):
                raise ApiError(400, '"based_on": no wrestler %s' % ref, field="based_on")
            found = V.check_wrestler_json(j)
            errors = [m for s, _, m in found if s == "error"]
            if errors:
                raise ApiError(422, "not made: " + errors[0], issues=[{"severity": s, "code": c, "message": m} for s, c, m in found])
            if source == "clone":
                def skip(d, names):
                    return [n for n in names if n.endswith((".bak", ".tmp")) or
                            (os.path.isdir(os.path.join(d, n)) and os.path.isfile(os.path.join(d, n, "wrestler.json")))]
                shutil.copytree(src, dest, ignore=skip)
                op = os.path.join(dest, V.OVERRIDE_FILE)
                if os.path.isfile(op) and (isinstance(req.get("name"), str) and req["name"] or isinstance(req.get("short_name"), str) and req["short_name"]):
                    o, _ = V.read_json(op)                      # (the copy's own name must not be undone by the copied override)
                    if isinstance(o, dict):
                        for k in ("name", "short_name"):
                            if req.get(k):
                                o.pop(k, None)
                        with open(op, "wb") as f:
                            f.write(render_json(o, detect_style(None)))
            else:
                os.makedirs(dest)
            with open(os.path.join(dest, "wrestler.json"), "wb") as f:
                f.write(render_json(j, detect_style(None)))
            return {"path": self.rel(dest), "sid": sid}

    # -- media
    def portrait(self, rel):
        """-> (bytes, content type): photo.png / portrait.png if there, else photo.bin drawn as a PNG"""
        folder = self._wrestler_folder(rel)
        files = V.folder_files(folder)
        if files["portrait"]:
            with open(os.path.join(folder, files["portrait"]), "rb") as f:
                return f.read(), "image/png"
        p = os.path.join(folder, "photo.bin")
        if os.path.isfile(p):
            with open(p, "rb") as f:
                data = f.read()
            if len(data) == S.PHOTO_BYTES:
                return png_rgba(64, 64, photo_to_rgba(data)), "image/png"
        raise ApiError(404, "no photo")

    def save_portrait(self, rel, rgba_b64, png_b64=None):
        """His select photo from a picture the browser cropped to 64 x 64: photo.bin (what the game reads), and
        photo.png beside it (the picture as dropped, for this studio's cards)."""
        folder = self._wrestler_folder(rel)
        try:
            rgba = base64.b64decode(rgba_b64 or "", validate=True)
            png = base64.b64decode(png_b64, validate=True) if png_b64 else None
        except (ValueError, TypeError):
            raise ApiError(400, "the picture didn't arrive whole")
        if len(rgba) != 64 * 64 * 4:
            raise ApiError(400, "the picture must be 64 x 64")
        if png is not None and (not png.startswith(b"\x89PNG\r\n\x1a\n") or len(png) > 8 << 20):
            raise ApiError(400, "the preview must be a PNG of at most 8 MB")
        with self.lock:
            kept = [self.write_bytes(os.path.join(folder, "photo.bin"), rgba_to_photo(rgba))]
            if png is not None:
                kept.append(self.write_bytes(os.path.join(folder, "photo.png"), png))
            return {"path": self.rel(folder), "backups": [self.rel(k) for k in kept if k], "files": V.folder_files(folder)}

    MEDIA = {"theme": ("wrestlers", "theme", AUDIO_EXTS), "video": ("wrestlers", "titantron", VIDEO_EXTS),
             "stage_wall": ("arena", "stage_wall", VIDEO_EXTS + (".png", ".jpg", ".jpeg")),
             "stage_banner": ("arena", "stage_banner", VIDEO_EXTS + (".png", ".jpg", ".jpeg"))}

    def _media_now(self, folder, kind):
        """the files in the folder that play this part now"""
        out = []
        for n in sorted(os.listdir(folder)):
            stem, ext = os.path.splitext(n.lower())
            if not os.path.isfile(os.path.join(folder, n)) or ext in (".bak", ".tmp", ".bin", ".meta", ".json", ".txt", ""):
                continue
            if (kind == "theme" and stem == "theme") or (kind == "video" and stem in ("titantron", "video")) or \
                    (kind in ("stage_wall", "stage_banner") and stem == kind):
                out.append(n)
        return out

    def _media_folder(self, rel, kind):
        if kind not in self.MEDIA:
            raise ApiError(400, "kind is one of %s" % ", ".join(self.MEDIA))
        if self.MEDIA[kind][0] == "wrestlers":
            return self._wrestler_folder(rel)
        folder = self.resolve(rel, must_exist=True)
        if not os.path.isfile(os.path.join(folder, "arena.json")):
            raise ApiError(404, "%s has no arena.json" % rel)
        return folder

    def save_media(self, rel, kind, filename, stream, length):
        """A dropped theme, Titantron or stage video: written as theme.<ext> / titantron.<ext> / stage_wall.<ext> (the
        names the game looks for), the file it replaces kept as .bak."""
        folder = self._media_folder(rel, kind)
        _, stem, exts = self.MEDIA[kind]
        ext = os.path.splitext(filename or "")[1].lower()
        if ext not in exts:
            raise ApiError(400, "a %s file is one of %s (this one is %s)" % (stem, ", ".join(exts), ext or "without an extension"))
        if length <= 0 or length > MAX_MEDIA:
            raise ApiError(413, "the file must be between 1 byte and %d MB" % (MAX_MEDIA >> 20))
        dest = os.path.join(folder, stem + ext)
        tmp = dest + ".tmp"
        with self.lock:
            left = length
            try:
                with open(tmp, "wb") as f:
                    while left > 0:
                        chunk = stream.read(min(left, 1 << 20))
                        if not chunk:
                            raise ApiError(400, "the upload stopped early")
                        f.write(chunk)
                        left -= len(chunk)
                    f.flush()
                    os.fsync(f.fileno())
                backups = []
                for n in self._media_now(folder, kind):
                    p = os.path.join(folder, n)
                    backups.append(self.rel(self.backup(p)))
                    if p != dest:
                        os.remove(p)
                os.replace(tmp, dest)
            finally:
                if os.path.exists(tmp):
                    os.remove(tmp)
            note = None
            if self.MEDIA[kind][0] == "arena":            # an arena.json that names another file would win: point it here
                jp = os.path.join(folder, "arena.json")
                j, why = V.read_json(jp)
                if isinstance(j, dict) and isinstance(j.get(kind), str) and j[kind] != stem + ext:
                    j[kind] = stem + ext
                    self.write_json(jp, j)
                    note = 'arena.json\'s "%s" now names %s' % (kind, stem + ext)
            return {"file": stem + ext, "path": self.rel(dest), "backups": backups, "note": note}

    def delete_media(self, rel, kind):
        folder = self._media_folder(rel, kind)
        with self.lock:
            gone = []
            for n in self._media_now(folder, kind):
                gone.append({"file": n, "backup": self.remove(os.path.join(folder, n))})
            return {"removed": gone}

    def file(self, rel):
        """a media file for a preview -> its path (only pictures, sound and video are served)"""
        path = self.resolve(rel, must_exist=True)
        if not os.path.isfile(path) or os.path.splitext(path)[1].lower() not in SERVED_EXTS:
            raise ApiError(404, "not a media file")
        return path

    # -- arenas
    def arenas(self):
        arenas, issues = V.scan_arenas(self.game)
        P = self.paths
        extra = [p for p in (os.path.join(P.arenas, "arenas.json"), os.path.join(self.game, "arenas.json")) if os.path.isfile(p)]
        return {"arenas": [dict(a, issues=[{"severity": s, "code": c, "message": m} for s, c, m in a["issues"]]) for a in arenas],
                "lighting_defaults": self.load_doc(os.path.join(P.arenas, "lighting_defaults.json")),
                "arenas_json": self.load_doc(extra[0]) if extra else None,
                "folder_max": S.ARENA_FOLDER_MAX, "first_number": 10 + S.ARENA_ADDED}

    def arena(self, rel):
        folder = self.resolve(rel, must_exist=True)
        if not os.path.isdir(folder):
            raise ApiError(404, "%s isn't a folder" % rel)
        doc = self.load_doc(os.path.join(folder, "arena.json"))
        issues = V.check_arena_json(doc["data"], folder) if doc["data"] is not None else [("error", "json", doc["error"] or "has no arena.json: skipped")]
        return {"path": self.rel(folder), "arena": doc, "lighting": self.load_doc(os.path.join(folder, "lighting.json")),
                "info": V.arena_folder_info(folder),
                "issues": [{"severity": s, "code": c, "message": m} for s, c, m in issues]}

    def new_arena(self, req):
        with self.lock:
            dest = self._new_folder("", req.get("folder"), "arenas")
            if req.get("clone_path"):
                src = self.resolve(req["clone_path"], must_exist=True)
                j, why = V.read_json(os.path.join(src, "arena.json"))
                if why or not isinstance(j, dict):
                    raise ApiError(409, "the arena to copy has no valid arena.json")
                j = dict(j)
            else:
                j, _ = V.read_json(os.path.join(DATA, "example_arena.json"))
                j = dict(j) if isinstance(j, dict) else {"name": "MY ARENA", "based_on": 13}
                if req.get("based_on") is not None:
                    j["based_on"] = req["based_on"]
            if isinstance(req.get("name"), str) and req["name"]:
                j["name"] = req["name"]
            found = V.check_arena_json(j)
            errors = [m for s, _, m in found if s == "error"]
            if errors:
                raise ApiError(422, "not made: " + errors[0])
            if req.get("clone_path"):
                shutil.copytree(src, dest, ignore=lambda d, names: [n for n in names if n.endswith((".bak", ".tmp"))])
            else:
                os.makedirs(dest)
            with open(os.path.join(dest, "arena.json"), "wb") as f:
                f.write(render_json(j, detect_style(None)))
            return {"path": self.rel(dest)}

    # -- stories
    def stories(self):
        info = V.scan_stories(self.game)
        for s in info["stories"]:
            s["issues"] = [{"severity": sev, "code": c, "message": m} for sev, c, m in s["issues"]]
        return info

    def story(self, rel):
        path = self.resolve(rel, must_exist=True)
        if not self.rel(path).startswith("stories/") or not path.lower().endswith(".json"):
            raise ApiError(400, "%s isn't a story file" % rel)
        doc = self.load_doc(path)
        checked = self.validate("story", doc["data"]) if doc["error"] is None else {"issues": [{"severity": "error", "code": "json", "message": doc["error"]}], "graph": None}
        refs = [{"where": w, "value": v} for w, v in V.story_refs(doc["data"])[0]] if isinstance(doc["data"], dict) else []
        return {"path": self.rel(path), "story": doc, "issues": checked["issues"], "graph": checked["graph"], "refs": refs}

    def story_catalog(self):
        return SP.scan_story_catalog(self.game)

    def generate_story_prompt(self, req):
        filters = req.get("filters") if isinstance(req.get("filters"), dict) else req
        return SP.generate_story_prompt(self.game, filters)

    def _story_filename(self, raw_name):
        name = (raw_name or "").strip()
        if not name:
            raise ApiError(400, "a story filename is required")
        if name.lower().endswith(".json"):
            name = name[:-5]
        slug = re.sub(r"[^a-zA-Z0-9_-]+", "_", name).strip("_").lower()
        if not slug or slug.startswith(("_", ".")) or slug == "story.schema":
            raise ApiError(400, "invalid story filename: %s" % raw_name)
        return slug + ".json"

    def new_story(self, req):
        title = (req.get("title") or "New Custom Story").strip() or "New Custom Story"
        menu = (req.get("menu") or title)[:S.STORY_MENU_MAX].strip() or "New Custom Story"
        champ = (req.get("championship") or "world").strip().lower()
        if champ not in S.STORY_BELTS:
            champ = "world"
        fname = self._story_filename(req.get("filename") or title)
        rel = "stories/" + fname
        dest = self.resolve(rel)
        with self.lock:
            if os.path.exists(dest) and not req.get("overwrite"):
                raise ApiError(409, "%s already exists; choose a different filename" % rel)
            data = req.get("data") if isinstance(req.get("data"), dict) else {
                "title": title,
                "menu": menu,
                "championship": champ,
                "cast": {"rival": "the_rock"},
                "vars": {"heat": 0},
                "start": "match_1",
                "nodes": {
                    "match_1": {
                        "chapter": "CHAPTER 1",
                        "requirement": "Defeat {rival} to start your rise!",
                        "scene": [
                            {"place": "ring", "cast": [{"who": "player", "at": 1, "do": "stand"}], "camera": "wide"},
                            {"tron": "rival", "tron_mode": "live", "say": "Step up, {player}. Let's see what you've got!"}
                        ],
                        "match": {
                            "type": "single",
                            "arena": "raw is war",
                            "rules": "normal",
                            "slots": ["player", "rival"]
                        },
                        "branches": [
                            {"if": "win", "next": "end"},
                            {"next": "gameover"}
                        ]
                    }
                }
            }
            os.makedirs(os.path.dirname(dest), exist_ok=True)
            self.write_bytes(dest, render_json(data, {"kind": "dump", "indent": 2, "newline": "\n", "final": True, "bom": False, "ensure_ascii": False}))
            return {"path": rel, "file": fname}

    def delete_story(self, req):
        rel = req.get("path", "")
        path = self.resolve(rel, must_exist=True)
        if not self.rel(path).startswith("stories/") or not path.lower().endswith(".json"):
            raise ApiError(400, "%s isn't a story file" % rel)
        with self.lock:
            bak = self.remove(path)
            return {"deleted": rel, "backup": bak}

    def import_validate_story(self, req):
        raw = req.get("raw")
        if raw is None and isinstance(req.get("data"), dict):
            raw = json.dumps(req["data"], ensure_ascii=False)
        if not isinstance(raw, str) or not raw.strip():
            raise ApiError(400, "provide JSON text to validate")
        return V.validate_story_import(raw, self.game)

    def import_save_story(self, req):
        raw = req.get("raw")
        if raw is None and isinstance(req.get("data"), dict):
            raw = json.dumps(req["data"], ensure_ascii=False)
        if not isinstance(raw, str) or not raw.strip():
            raise ApiError(400, "provide JSON text to import")
        checked = V.validate_story_import(raw, self.game)
        if not checked["ok"] and not req.get("force"):
            raise ApiError(422, "story has %d fatal error(s); fix them before saving" % len(checked["errors"]), validation=checked)
        fname = self._story_filename(req.get("filename") or (checked["data"] or {}).get("title") or "imported_story")
        rel = "stories/" + fname
        dest = self.resolve(rel)
        with self.lock:
            if os.path.exists(dest) and not req.get("overwrite"):
                raise ApiError(409, "%s already exists; choose a new filename or confirm overwrite" % rel, conflict=True)
            os.makedirs(os.path.dirname(dest), exist_ok=True)
            out_bytes = render_json(checked["data"], {"kind": "dump", "indent": 2, "newline": "\n", "final": True, "bom": False, "ensure_ascii": False})
            bak = self.write_bytes(dest, out_bytes)
            return {"path": rel, "file": fname, "backup": self.rel(bak) if bak else None, "validation": checked}

    # -- the looks fields' names
    def save_labels(self, labels):
        if not isinstance(labels, dict) or any(not (k.isdigit() and int(k) < S.LOOK_FIELDS_N and isinstance(v, str)) for k, v in labels.items()):
            raise ApiError(400, 'labels are {"<field 0-37>": "name"}')
        clean = {k: v.strip()[:60] for k, v in sorted(labels.items(), key=lambda kv: int(kv[0])) if v.strip()}
        with self.lock:
            tmp = self.labels_path + ".tmp"
            with open(tmp, "w", encoding="utf-8", newline="\n") as f:
                json.dump(clean, f, indent=1, ensure_ascii=False)
                f.write("\n")
            os.replace(tmp, self.labels_path)
        return {"look_fields": S.look_fields(self.labels_path)}


# ---- HTTP ------------------------------------------------------------------------------------------------------------
class Handler(BaseHTTPRequestHandler):
    server_version = "RosterStudio/" + VERSION
    protocol_version = "HTTP/1.1"
    studio = None
    quiet = False

    def log_message(self, fmt, *args):
        if not self.quiet:
            sys.stderr.write("[studio] %s\n" % (fmt % args))

    # -- replies
    def send_bytes(self, status, body, ctype, extra=None):
        self.send_response(status)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Content-Type-Options", "nosniff")
        if getattr(self, "unread", False):       # (a request refused before its body was read: don't reuse the connection)
            self.send_header("Connection", "close")
        for k, v in (extra or {}).items():
            self.send_header(k, v)
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def send_json(self, status, obj):
        self.send_bytes(status, json.dumps(obj, ensure_ascii=False).encode("utf-8"), "application/json; charset=utf-8")

    def fail(self, e):
        self.send_json(e.status, dict(e.extra, error=e.message))

    def host_ok(self):
        """Only this computer's own browser, on the address the server listens on (a page elsewhere can't reach in)."""
        host = (self.headers.get("Host") or "").rsplit(":", 1)[0].strip("[]").lower()
        return host in ("localhost", "127.0.0.1", "::1", self.server.server_address[0])

    def send_file(self, path):
        size = os.path.getsize(path)
        ctype = MEDIA_TYPES.get(os.path.splitext(path)[1].lower()) or mimetypes.guess_type(path)[0] or "application/octet-stream"
        start, end, status = 0, size - 1, 200
        m = re.match(r"bytes=(\d*)-(\d*)$", self.headers.get("Range") or "")
        if m and (m.group(1) or m.group(2)):
            if m.group(1):
                start = int(m.group(1))
                end = min(int(m.group(2)), size - 1) if m.group(2) else size - 1
            else:
                start = max(size - int(m.group(2)), 0)
            if start > end or start >= size:
                self.send_bytes(416, b"", ctype, {"Content-Range": "bytes */%d" % size})
                return
            status = 206
        self.send_response(status)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(end - start + 1))
        self.send_header("Accept-Ranges", "bytes")
        self.send_header("Cache-Control", "no-store")
        if status == 206:
            self.send_header("Content-Range", "bytes %d-%d/%d" % (start, end, size))
        self.end_headers()
        if self.command == "HEAD":
            return
        with open(path, "rb") as f:
            f.seek(start)
            left = end - start + 1
            while left > 0:
                chunk = f.read(min(left, 1 << 18))
                if not chunk:
                    break
                try:
                    self.wfile.write(chunk)
                except (BrokenPipeError, ConnectionResetError):
                    return
                left -= len(chunk)

    def static(self, name):
        name = "index.html" if name in ("", "/") else name.lstrip("/")
        path = os.path.realpath(os.path.join(STATIC, *name.split("/")))
        if not path.startswith(os.path.realpath(STATIC) + os.sep) or not os.path.isfile(path):
            self.send_json(404, {"error": "not found"})
            return
        with open(path, "rb") as f:
            body = f.read()
        ctype = {".html": "text/html; charset=utf-8", ".css": "text/css; charset=utf-8", ".js": "text/javascript; charset=utf-8",
                 ".svg": "image/svg+xml"}.get(os.path.splitext(path)[1], "application/octet-stream")
        self.send_bytes(200, body, ctype)

    # -- requests
    def do_HEAD(self):
        self.do_GET()

    def do_GET(self):
        url = urllib.parse.urlsplit(self.path)
        q = {k: v[0] for k, v in urllib.parse.parse_qs(url.query).items()}
        if not self.host_ok():
            self.send_json(403, {"error": "this studio answers only on its own address"})
            return
        if not url.path.startswith("/api/"):
            self.static(url.path)
            return
        st = self.studio
        try:
            route = url.path[5:]
            if route == "state":
                self.send_json(200, st.state())
            elif route == "roster":
                self.send_json(200, st.roster())
            elif route == "wrestler":
                self.send_json(200, st.wrestler(q.get("path", "")))
            elif route == "portrait":
                body, ctype = st.portrait(q.get("path", ""))
                self.send_bytes(200, body, ctype)
            elif route == "file":
                self.send_file(st.file(q.get("path", "")))
            elif route == "json":
                self.send_json(200, st.load_doc(st.resolve(q.get("path", ""))))
            elif route == "arenas":
                self.send_json(200, st.arenas())
            elif route == "arena":
                self.send_json(200, st.arena(q.get("path", "")))
            elif route == "stories":
                self.send_json(200, st.stories())
            elif route == "story":
                self.send_json(200, st.story(q.get("path", "")))
            elif route == "story/catalog":
                self.send_json(200, st.story_catalog())
            elif route == "diagnostics":
                self.send_json(200, st.diagnostics())
            else:
                self.send_json(404, {"error": "no such API: %s" % route})
        except ApiError as e:
            self.fail(e)
        except Exception as e:            # a bug must answer, not hang the page
            self.send_json(500, {"error": "%s: %s" % (type(e).__name__, e)})

    def do_POST(self):
        url = urllib.parse.urlsplit(self.path)
        q = {k: v[0] for k, v in urllib.parse.parse_qs(url.query).items()}
        st = self.studio
        try:
            length = int(self.headers.get("Content-Length") or 0)
        except ValueError:
            length = 0
        self.unread = length > 0
        try:
            if not self.host_ok() or self.headers.get("X-Roster-Studio") != "1":
                # (a plain web page can't set this header across sites, so another site can't make the studio write)
                raise ApiError(403, "this request didn't come from the studio's own page")
            route = url.path[5:] if url.path.startswith("/api/") else ""
            if route == "media/upload":
                out = st.save_media(q.get("path", ""), q.get("kind", ""), q.get("filename", ""), self.rfile, length)
                self.unread = False
                self.send_json(200, out)
                return
            if length > MAX_JSON:
                raise ApiError(413, "too much to save at once")
            body = self.rfile.read(length) if length else b""
            self.unread = False
            try:
                req = json.loads(body.decode("utf-8")) if length else {}
            except (UnicodeDecodeError, ValueError):
                raise ApiError(400, "the request isn't JSON")
            if not isinstance(req, dict):
                raise ApiError(400, "the request must be a JSON object")
            if route == "json/save":
                out = st.save_json(req.get("path", ""), req.get("data"), req.get("expect"), bool(req.get("force")))
            elif route == "wrestler/save":
                out = st.save_wrestler(req.get("path", ""), req.get("data"), req.get("mode", "json"), req.get("expect"), bool(req.get("force")))
            elif route == "wrestler/new":
                out = st.new_wrestler(req)
            elif route == "portrait":
                out = st.save_portrait(req.get("path", ""), req.get("rgba"), req.get("png"))
            elif route == "media/delete":
                out = st.delete_media(req.get("path", ""), req.get("kind", ""))
            elif route == "arena/new":
                out = st.new_arena(req)
            elif route == "validate":
                out = st.validate(req.get("kind"), req.get("data"), req.get("path"))
            elif route == "caw/labels":
                out = st.save_labels(req.get("labels"))
            elif route == "story/new":
                out = st.new_story(req)
            elif route == "story/delete":
                out = st.delete_story(req)
            elif route == "story/import/validate":
                out = st.import_validate_story(req)
            elif route == "story/import/save":
                out = st.import_save_story(req)
            elif route == "story/prompt":
                out = st.generate_story_prompt(req)
            else:
                raise ApiError(404, "no such API: %s" % route)
            self.send_json(200, out)
        except ApiError as e:
            self.fail(e)
        except Exception as e:
            self.send_json(500, {"error": "%s: %s" % (type(e).__name__, e)})


def make_server(game_dir, host="127.0.0.1", port=0, backups="beside", quiet=True, labels_path=None):
    studio = Studio(game_dir, backups, labels_path)
    handler = type("StudioHandler", (Handler,), {"studio": studio, "quiet": quiet})
    httpd = ThreadingHTTPServer((host, port), handler)
    httpd.daemon_threads = True
    return httpd, studio


def default_game_dir():
    """the game folder this tool sits in (<game>/tools/roster_studio), else the folder it is run from"""
    up = os.path.dirname(os.path.dirname(HERE))
    return up if os.path.isdir(os.path.join(up, "wrestlers")) else os.getcwd()


def main(argv=None):
    ap = argparse.ArgumentParser(description="Ultimate No Mercy -- Roster & Content Studio (a local web app; Python 3 standard library only).")
    ap.add_argument("--game-dir", default=None, help="the game folder (the one holding wrestlers/, arenas/, stories/). "
                    "Default: the game this tool sits in, else the current folder")
    ap.add_argument("--host", default="127.0.0.1", help="the address to listen on (default 127.0.0.1: this computer only)")
    ap.add_argument("--port", type=int, default=8713)
    ap.add_argument("--backups", choices=("beside", "central"), default="beside",
                    help='where the copy of a replaced file goes: "beside" it as <file>.bak (default), or "central": '
                         "dated copies in <game>/_roster_studio_backups, so no wrestler folder gains a file")
    ap.add_argument("--no-browser", action="store_true", help="don't open the browser")
    ap.add_argument("--check", action="store_true", help="print the diagnostics and stop (exit 1 on an error)")
    a = ap.parse_args(argv)
    game = a.game_dir or default_game_dir()
    if a.check:
        d = V.diagnostics(game)
        for i in d["issues"]:
            if i["severity"] != "info":
                print("%-7s %s: %s" % (i["severity"].upper() if i["severity"] == "error" else i["severity"], i["where"], i["message"]))
        c = d["counts"]
        print("%d wrestlers (%d skipped), %d families, %d arenas, %d stories: %d errors, %d warnings"
              % (c["wrestlers"], c["skipped"], c["families"], c["arenas"], c["stories"], c["error"], c["warning"]))
        return 1 if c["error"] else 0
    try:
        httpd, studio = make_server(game, a.host, a.port, a.backups, quiet=False)
    except OSError as e:
        print("can't listen on %s:%d (%s). Try --port with another number." % (a.host, a.port, e.strerror))
        return 2
    url = "http://%s:%d/" % ("127.0.0.1" if a.host in ("0.0.0.0", "") else a.host, httpd.server_address[1])
    print("Roster Studio %s\n  game folder: %s\n  open:        %s\n  Ctrl+C stops it." % (VERSION, studio.game, url))
    if not a.no_browser:
        threading.Timer(0.4, lambda: webbrowser.open(url)).start()
    try:
        httpd.serve_forever()
    except KeyboardInterrupt:
        print("\nstopped")
    finally:
        httpd.server_close()
    return 0


if __name__ == "__main__":
    sys.exit(main())
