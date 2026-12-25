#!/usr/bin/env python3
"""validators.py -- Ultimate No Mercy's own reading rules, in Python, for Roster Studio.

What is here follows the game's sources rule for rule:
  wrestlers   exe arcade_wrestlers.cpp: read_one (what a wrestler.json may say), scan (string IDs, game numbers, ID
              clashes, "builtin" / "replaces", removal by stock_roster.json, nesting), apply_override (RFC 7386)
  overrides   tools/wrestler_override.py (O1-O7): merge_patch, effective, check_override -- the same results
  families    tools/families_check.py (F1-F5, U1, N1-N3, H1-H3, G1-G3): the same errors, warnings and notes
  arenas      exe arcade_arenas.cpp: read_one, parse_lighting_json, scan
  stories     exe arcade_stories.cpp: check(), scan_folder, who() / lookup(); story.schema.json through a small JSON
              Schema reader (the keywords that schema uses)
select_pages.json is checked against its own "about" text: the exe file that reads it (arcade_pages.cpp) was not part
of the pack this tool was built from, so those findings are warnings, never errors.

ERROR = the game leaves the thing out (a wrestler skipped, a family left out, a story that won't compile).
WARNING = legal but probably not meant, or cut / ignored by the game. INFO = worth knowing.

Python 3 standard library only.
"""
import json
import os
import re

try:
    from . import caw_schema as S
except ImportError:                      # run as a plain script folder
    import caw_schema as S

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "data")
OVERRIDE_FILE = "wrestler.override.json"


# ---- small things the game's code does --------------------------------------------------------------------------------
def _no_constants(c):
    raise ValueError("%s isn't JSON" % c)


def parse_json(text):
    """nlohmann's parse as the game calls it: no comments, no NaN / Infinity. Raises ValueError."""
    return json.loads(text, parse_constant=_no_constants)


def read_json(path):
    """-> (value, None) or (None, why). A UTF-8 BOM is fine."""
    try:
        with open(path, "rb") as f:
            raw = f.read()
    except OSError as e:
        return None, "can't be opened (%s)" % e.strerror
    try:
        return parse_json(raw.decode("utf-8-sig")), None
    except UnicodeDecodeError:
        return None, "isn't valid JSON (not UTF-8 text)"
    except ValueError as e:
        return None, "isn't valid JSON (%s)" % e


def is_int(v):
    """a JSON integer as nlohmann's is_number_integer has it: never true / false"""
    return isinstance(v, int) and not isinstance(v, bool)


_C_NUMBER = re.compile(r"^[ \t\n\r\f\v]*([+-]?)(0[xX][0-9a-fA-F]+|0[0-7]*|[1-9][0-9]*)$")


def number_of(v):
    """arcade_wrestlers.cpp number_of: a JSON integer, or a string that is wholly a C number ("0x0320", "800"; a
    leading 0 is octal, as strtoll with base 0 reads it). -1 if it isn't one."""
    if is_int(v):
        return v
    if not isinstance(v, str):
        return -1
    m = _C_NUMBER.match(v)
    if not m:
        return -1
    digits = m.group(2)
    if digits[:2] in ("0x", "0X"):
        n = int(digits, 16)
    elif digits[0] == "0":
        n = int(digits, 8) if len(digits) > 1 else 0
    else:
        n = int(digits)
    return -n if m.group(1) == "-" else n


def clean_id(s):
    """A string ID as the roster keeps it: lower case, "_" for spaces and punctuation; letters beyond ASCII and "~" stay."""
    out = bytearray()
    for u in s.encode("utf-8", "surrogateescape"):
        if u >= 0x80 or (48 <= u <= 57) or (97 <= u <= 122) or u == 0x7E:
            out.append(u)
        elif 65 <= u <= 90:
            out.append(u + 32)
        elif not out or out[-1] != 0x5F:
            out.append(0x5F)
    text = bytes(out).strip(b"_").decode("utf-8", "surrogateescape")
    return text or "wrestler"


def sid_key(s):
    """arcade_roster.h sid_key: lower case, a space or '-' as '_'"""
    return "".join("_" if c in " -" else (c.lower() if "A" <= c <= "Z" else c) for c in s)


def byte_len(s):
    return len(s.encode("utf-8", "surrogateescape"))


def lower_ascii(s):
    return "".join(chr(ord(c) + 32) if "A" <= c <= "Z" else c for c in s)


def folded_key(rel):
    """the collections' order (decision D2): A-Z folded to a-z, ties by the exact bytes"""
    rel = rel.replace("\\", "/")
    return (lower_ascii(rel), rel.encode("utf-8", "surrogateescape"))


def hex_ok(text, want):
    """bytes_of: a string of hex digits (spaces allowed) of exactly `want` bytes"""
    if not isinstance(text, str):
        return False
    digits = text.replace(" ", "")
    return len(digits) == want * 2 and all(c in "0123456789abcdefABCDEF" for c in digits)


# ---- overrides: tools/wrestler_override.py, the same ------------------------------------------------------------------
def merge_patch(target, patch):
    """RFC 7386: patch laid over target (a new value; neither is changed)."""
    if not isinstance(patch, dict):
        return patch
    out = dict(target) if isinstance(target, dict) else {}
    for k, v in patch.items():
        if v is None:
            out.pop(k, None)
        else:
            out[k] = merge_patch(out.get(k), v)
    return out


def diff_patch(base, edited):
    """The smallest merge patch that turns base into edited (objects key by key, anything else whole, a key taken out
    as null). merge_patch(base, diff_patch(base, edited)) == edited whenever edited holds no null of its own."""
    if not isinstance(base, dict) or not isinstance(edited, dict):
        return edited
    out = {}
    for k in base:
        if k not in edited:
            out[k] = None
    for k, v in edited.items():
        if k not in base:
            if v is not None:
                out[k] = v
        elif isinstance(v, dict) and isinstance(base[k], dict):
            sub = diff_patch(base[k], v)
            if sub:
                out[k] = sub
        elif v != base[k] or type(v) is not type(base[k]):
            out[k] = v                   # (a null here deletes the key: O3 -- the only thing an override can do with it)
    return out


def usable_override(override):
    """the override as the game uses it: its identity keys left out (O5); None when it isn't an object (O6)"""
    if not isinstance(override, dict):
        return None
    return {k: v for k, v in override.items() if k not in S.IDENTITY_KEYS}


def effective(folder):
    """his wrestler.json as the game reads it: with the folder's override laid over it (or as it is, without one)"""
    j, _ = read_json(os.path.join(folder, "wrestler.json"))
    op = os.path.join(folder, OVERRIDE_FILE)
    o = usable_override(read_json(op)[0]) if os.path.exists(op) else None
    return merge_patch(j, o) if isinstance(j, dict) and o else j


def check_override(folder):
    """(errors, warnings) for the folder's override file (none: ([], [])) -- wrestler_override.check_override"""
    p = os.path.join(folder, OVERRIDE_FILE)
    if not os.path.exists(p):
        return [], []
    errs, warns = [], []
    o, why = read_json(p)
    if why:
        return ["isn't valid JSON: not used (O6)"], []
    if not isinstance(o, dict):
        return ["isn't a JSON object: not used (O6)"], []
    if not os.path.exists(os.path.join(folder, "wrestler.json")):
        warns.append("no wrestler.json beside it: the folder is no wrestler, so nothing reads it")
    for k in S.IDENTITY_KEYS:
        if k in o:
            warns.append('"%s" is left out: a wrestler\'s identity is his folder\'s (O5)' % k)
    for k in o:
        if k not in S.GAME_KEYS and k not in S.NOTE_KEYS and k not in S.IDENTITY_KEYS:
            warns.append('"%s" is not a key the game reads (a typo?)' % k)
    merged = effective(folder)
    if isinstance(merged, dict):
        for k, n in S.TEXT_MAX.items():
            v = merged.get(k)
            if k in o and v is not None and not isinstance(v, str):
                errs.append('"%s" must be text (or null)' % k)
            elif k in o and isinstance(v, str) and len(v) > n:
                warns.append('"%s" is %d characters: the game shows %d' % (k, len(v), n))
        # (wrestler_override.py's own table: it lets "video" run to 65535; read_one then holds the merged value to 0-255)
        for k, lo, hi in (("height", 0, 255), ("weight", 0, 65535), ("size", 0, 255), ("music", 0, 255), ("video", 0, 65535)):
            if k in o and o[k] is not None and not (is_int(o[k]) and lo <= o[k] <= hi):
                errs.append('"%s" must be a whole number %d-%d (or null)' % (k, lo, hi))
        if "looks" in o and o["looks"] is not None and not (isinstance(o["looks"], list) and len(o["looks"]) == 4):
            errs.append('"looks" replaces the whole list: give all four variants (O2)')
    return errs, warns


# ---- one wrestler.json: arcade_wrestlers.cpp read_one -----------------------------------------------------------------
def check_wrestler_json(j):
    """Every finding for a wrestler.json as the game reads it (the override already laid over it), as (severity, code,
    message). An "error" is a reason read_one gives for skipping him; the game stops at the first, this lists them all."""
    out = []
    err = lambda code, msg: out.append(("error", code, msg))
    warn = lambda code, msg: out.append(("warning", code, msg))
    info = lambda code, msg: out.append(("info", code, msg))
    if not isinstance(j, dict):
        return [("error", "json", "wrestler.json isn't a JSON object: skipped")]
    if "id" in j:
        v = j["id"]
        if not (isinstance(v, str) and number_of(v) < 0):
            n = number_of(v)
            if not (0 < n < 0x1000 and (n & 0xF00) not in (0xA00, 0xB00)):
                warn("id", '"id" %s is neither a string ID nor a usable game number (0x001-0xFFF, not the '
                           'Create-a-Wrestler groups 0xA.., 0xB..): not used, his ID is his folder\'s name' % json.dumps(v))
    stock = "builtin" in j and "based_on" not in j
    if "replaces" in j and not (isinstance(j["replaces"], str) and j["replaces"]):
        err("replaces", '"replaces" must be a built-in Superstar\'s ID ("sting")')
    key = "builtin" if stock else "based_on"
    if key not in j:
        err("based_on", 'needs "based_on": the ID of the wrestler he starts as a copy of')
    else:
        base = number_of(j[key])
        if not (0 < base < 0x1000) and not isinstance(j[key], str):
            err("based_on", '"%s" must be a wrestler\'s ID' % key)
    for k, top in S.TEXT_MAX.items():
        if k not in j:
            continue
        v = j[k]
        if isinstance(v, str):
            if byte_len(v) > top:
                warn(k, '"%s" is %d bytes: the game keeps %d ("%s")' % (k, byte_len(v), top,
                     v.encode("utf-8", "surrogateescape")[:top].decode("utf-8", "replace")))
        elif not (k == "nick" and v is None):
            warn(k, '"%s" must be text%s: not read' % (k, " (or null: no nickname)" if k == "nick" else ""))
    for k, top in S.NUMBER_MAX.items():
        if k in j:
            if k == "music" and (j[k] is None or j[k] == ""):
                continue
            n = number_of(j[k])
            if n < 0 or n > top:
                err(k, '"%s" must be 0-%d' % (k, top))
    if "class" in j:
        c = j["class"].lower() if isinstance(j["class"], str) else ""
        if c not in S.CLASSES:
            warn("class", '"class" %s isn\'t one of %s: left out (the rule by his number)' % (json.dumps(j["class"]), ", ".join(S.CLASSES)))
    packed = "packed_variants" if "packed_variants" in j else "costumes"
    if packed in j:
        if not isinstance(j[packed], list) or len(j[packed]) != 4:
            err(packed, '"%s" must be a list of 4' % packed)
        elif not all(hex_ok(c, S.KEY_BYTES) for c in j[packed]):
            err(packed, 'each of "%s" must be 23 bytes of hex' % packed)
        elif "looks" in j:
            info(packed, '"%s" isn\'t read while "looks" is there' % packed)
        elif stock:
            warn(packed, '"%s" (packed looks) isn\'t read for a stock folder: give "looks"' % packed)
    if "looks" in j:
        lk = j["looks"]
        if not isinstance(lk, list) or len(lk) != 4:
            err("looks", '"looks" must be a list of 4 variants')
        else:
            for k, c in enumerate(lk):
                if not isinstance(c, list) or len(c) != S.LOOK_FIELDS_N:
                    err("looks", 'each of "looks" must be a list of 38 numbers (variant %d has %s)'
                        % (k + 1, len(c) if isinstance(c, list) else "no list"))
                    break
                if not all(is_int(v) and 0 <= v <= 255 for v in c):
                    err("looks", 'the numbers in "looks" must be 0-255 (variant %d)' % (k + 1))
                    break
    if "moveset" in j and not hex_ok(j["moveset"], S.MOVES_BYTES):
        err("moveset", '"moveset" must be 216 bytes of hex')
    per = "per_variant" if "per_variant" in j else "per_costume"
    if per in j:
        if not isinstance(j[per], list) or len(j[per]) != 4:
            err(per, '"%s" must be a list of 4' % per)
        else:
            for k, c in enumerate(j[per]):
                if not isinstance(c, dict):
                    err(per, 'each of "%s" must be an object ({} for none)' % per)
                    break
                if any(key in c and c[key] is not None and not isinstance(c[key], str) for key in S.TEXT_MAX):
                    err(per, 'a variant\'s names in "%s" must be text (null: none)' % per)
                    break
                if any(key in c and not 0 <= number_of(c[key]) <= top for key, top in S.PER_VARIANT_NUMBER_MAX.items()):
                    err(per, 'a variant\'s height, weight, music or video in "%s" is out of range' % per)
                    break
                for key, top in S.TEXT_MAX.items():
                    if isinstance(c.get(key), str) and byte_len(c[key]) > top:
                        warn(per, '"%s" variant %d: "%s" is %d bytes: the game keeps %d' % (per, k + 1, key, byte_len(c[key]), top))
            if not stock:
                info(per, '"%s" is read for a stock ("builtin") folder only' % per)
    if "wwe13_models" in j:
        if not isinstance(j["wwe13_models"], list):
            warn("wwe13_models", '"wwe13_models" must be a list of up to 4 file names: not read')
        elif not j["wwe13_models"] or not isinstance(j["wwe13_models"][0], str) or not j["wwe13_models"][0]:
            warn("wwe13_models", '"wwe13_models": the first must be a file name, or no WWE \'13 model is registered')
    if "entrance_model" in j and not isinstance(j["entrance_model"], str):
        warn("entrance_model", '"entrance_model" must be a file name: not read')
    if "voice" in j and j["voice"] is not None:
        for m in check_voice(j["voice"]):
            warn("voice", m)
    for k in j:
        if k not in S.GAME_KEYS and k not in S.NOTE_KEYS and k not in S.IDENTITY_KEYS:
            info("unknown_key", '"%s" is not a key the game reads (kept as a note)' % k)
    return out


def check_voice(v):
    """ "voice": what doesn't fit is left out by the game (wrestlers README: HIS VOICE IN STORIES) -> messages"""
    if not isinstance(v, dict):
        return ['"voice" must be an object ({"nickname": ..., "finisher": ..., "insult": ..., "catchphrases": [...], "signoff": ...})']
    out = []
    for k in ("nickname", "finisher", "insult"):
        if k in v and not (isinstance(v[k], str) and len(v[k]) <= S.VOICE_MAX[k]):
            out.append('"voice": "%s" must be text of at most %d characters: left out' % (k, S.VOICE_MAX[k]))
    if "catchphrases" in v:
        c = v["catchphrases"]
        lines = [c] if isinstance(c, str) else c if isinstance(c, list) else None
        if lines is None:
            out.append('"voice": "catchphrases" must be a list of lines: left out')
        else:
            if len(lines) > S.VOICE_CATCHPHRASES_MAX:
                out.append('"voice": "catchphrases" has %d lines: the first %d are used' % (len(lines), S.VOICE_CATCHPHRASES_MAX))
            for k, line in enumerate(lines):
                if not isinstance(line, str) or len(line) > S.VOICE_MAX["catchphrase"]:
                    out.append('"voice": catchphrase %d must be text of at most %d characters: left out' % (k + 1, S.VOICE_MAX["catchphrase"]))
    if "signoff" in v:
        s = v["signoff"]
        if not isinstance(s, str) or len(s.split("\n")) > 2 or any(len(x) > S.VOICE_MAX["signoff_line"] for x in s.split("\n")):
            out.append('"voice": "signoff" must be at most two lines of %d characters (\\n between them): left out' % S.VOICE_MAX["signoff_line"])
    for k in v:
        if k not in ("nickname", "finisher", "insult", "catchphrases", "signoff"):
            out.append('"voice": "%s" isn\'t read' % k)
    return out


_MOVE_ID = re.compile(r"^[^:@\s]+:[^@\s]+(@\S+)?$")


def _check_move(v):
    """slot_move: None when the value can name a move, else why not"""
    if v is None:
        return None
    text = v[8:] if isinstance(v, str) and v.startswith("nomercy:") else v
    n = number_of(text) if isinstance(v, str) else number_of(v)
    if n >= 0:
        return None if n <= 0xFFFF else "a move number must be 0-65535"
    if not isinstance(v, str):
        return 'a move must be a number or an ID like "revenge:126c_1270"'
    if "@" in v:
        after = v.split("@", 1)[1]
        on, _, in_place = after.partition("/")
        if in_place and not 0 < number_of(in_place) <= 0xFFFF:
            return '"%s": after / goes the No Mercy move put in its place' % v
        if not 0 <= number_of(on) <= 0xFFFF:
            return '"%s": after @ goes the No Mercy move it\'s played on' % v
    return None


def check_moves_json(j):
    """moves.json as read_slots / read_edits read it -> [(severity, code, message)]. An error: his packed moveset is used."""
    out = []
    if not isinstance(j, dict) or not isinstance(j.get("slots"), list):
        return [("error", "moves", 'moves.json has no "slots" list: his packed moveset is used')]
    if len(j["slots"]) != S.SLOTS_N:
        return [("error", "moves", 'moves.json: "slots" must have %d entries (it has %d): his packed moveset is used' % (S.SLOTS_N, len(j["slots"])))]
    for k, e in enumerate(j["slots"]):
        if not isinstance(e, list) or len(e) != 4:
            out.append(("error", "moves", "moves.json slot %d: each slot must be [move, flag, flag, flag]" % k))
            break
        why = _check_move(e[0])
        if why:
            out.append(("error", "moves", "moves.json slot %d: %s" % (k, why)))
            break
        if any(number_of(f) not in (0, 1) for f in e[1:]):
            out.append(("error", "moves", "moves.json slot %d: a slot's flags must be 0 or 1" % k))
            break
    if "records" in j:
        r = j["records"]
        if not isinstance(r, dict):
            out.append(("warning", "moves", 'moves.json: "records" must be {"<slot>": {"<byte>": value}}: no record changes or extra entries'))
        else:
            for key, rec in r.items():
                slot = number_of(key[1:] if key[:1] in ("c", "C") else key)
                if not 0 <= slot < S.SLOTS_N:
                    out.append(("warning", "moves", 'moves.json: "records" names slot "%s": slots are 0 .. 291 (or c0 .. c291)' % key))
                elif not isinstance(rec, dict) or any(not 0 <= number_of(b) < 36 or not -128 <= number_of(x) <= 255 for b, x in rec.items()):
                    out.append(("warning", "moves", 'moves.json: "records" slot %s: bytes are 0 .. 35, values -128 .. 255' % key))
    if "extra" in j:
        x = j["extra"]
        if not isinstance(x, list):
            out.append(("warning", "moves", 'moves.json: "extra" must be a list of entries'))
        else:
            for k, e in enumerate(x):
                if not isinstance(e, dict) or "move" not in e or e["move"] is None or _check_move(e["move"]):
                    out.append(("warning", "moves", 'moves.json: "extra" entry %d needs a "move"' % (k + 1)))
                elif e.get("use") not in (None, "legdrop"):
                    out.append(("warning", "moves", 'moves.json: "extra" entry %d: "use" is "legdrop" (or none)' % (k + 1)))
    return out


def check_materials(j):
    out = []
    if not isinstance(j, dict):
        return [("warning", "materials", "materials.json isn't a JSON object: not used")]
    for f in S.MATERIAL_FIELDS:
        v = j.get(f["key"])
        if f["key"] in j and (isinstance(v, bool) or not isinstance(v, (int, float))):
            out.append(("warning", "materials", 'materials.json: "%s" must be a number: not read' % f["key"]))
        elif f["key"] in j and not f["min"] <= v <= f["max"]:
            out.append(("info", "materials", 'materials.json: "%s" %s is outside %s-%s: the game clamps it' % (f["key"], v, f["min"], f["max"])))
    return out


# ---- where a game folder keeps things ---------------------------------------------------------------------------------
class GamePaths:
    def __init__(self, game_dir):
        self.game = os.path.abspath(game_dir)
        self.wrestlers = os.path.join(self.game, "wrestlers")
        self.arenas = os.path.join(self.game, "arenas")
        self.stories = os.path.join(self.game, "stories")
        self.roster_json = os.path.join(self.stories, "_roster.json")
        self.groups = os.path.join(self.game, "mod", "gen", "roster_groups.json")
        self.ids = os.path.join(self.game, "mod", "gen", "roster_ids.json")
        root_pages = os.path.join(self.game, "select_pages.json")
        in_wrestlers = os.path.join(self.wrestlers, "select_pages.json")
        self.pages = in_wrestlers if os.path.isfile(in_wrestlers) and not os.path.isfile(root_pages) else root_pages
        self.schema = os.path.join(self.stories, "story.schema.json")

    def rel(self, path):
        return os.path.relpath(path, self.game).replace("\\", "/")


def folder_files(folder):
    """What a wrestler's folder holds beside wrestler.json, as the game looks for it."""
    try:
        names = sorted(os.listdir(folder))
    except OSError:
        names = []
    low = {n.lower(): n for n in names if os.path.isfile(os.path.join(folder, n))}
    theme = video = portrait = None
    for ext in S.THEME_EXTS:
        if "theme" + ext in low:
            theme = low["theme" + ext]
            break
    if not theme:
        for n in low:
            stem, ext = os.path.splitext(n)
            if stem == "theme" and ext and ext not in (".bin", ".meta", ".json", ".txt", ".bak", ".tmp"):
                theme = low[n]
                break
    for n in low:                          # folder_has_video: titantron.* / video.* (not .meta / .json / .txt; .bin only as video.bin)
        stem, ext = os.path.splitext(n)
        if stem in ("video", "titantron") and ext and ext not in (".meta", ".json", ".txt", ".bak", ".tmp") and ext != ".bin":
            if video is None or stem == "titantron":
                video = low[n]
    for n in ("photo.png", "portrait.png"):
        if n in low:
            portrait = low[n]
            break
    size = lambda n: os.path.getsize(os.path.join(folder, low[n])) if n in low else None
    return {"theme": theme, "theme_bin": "theme.bin" in low, "video": video, "video_bin": "video.bin" in low,
            "portrait": portrait, "photo_bin": size("photo.bin"), "photo_variants": [k for k in (1, 2, 3) if "photo_c%d.bin" % k in low],
            "moves_json": "moves.json" in low, "materials_json": "materials.json" in low, "override": OVERRIDE_FILE in low,
            "hd": "hd.bin" in low, "hd_json": "hd.json" in low, "pictures_pak": "pictures.pak" in low,
            "low_model": os.path.isfile(os.path.join(folder, "model", "model.json")),
            "own_moves": os.path.isfile(os.path.join(folder, "moves", "movex.json"))}


# ---- the wrestlers folder: arcade_wrestlers.cpp scan ------------------------------------------------------------------
class Roster:
    """The wrestlers the game ends up with, and what its log would say about each folder."""

    def __init__(self, game_dir):
        self.paths = GamePaths(game_dir)
        self.entries = []                # every wrestler folder, in the order the game takes them
        self.issues = []                 # (severity, code, where, message)
        self.sids, self.whose = {}, {}   # string ID -> game number; number -> string ID
        self.names = {}                  # a built-in's NAME (and each folder's name / short name in capitals) -> number
        self.builtin = set()             # the numbers _roster.json gives a string ID
        self.builtin_sid = {}            # number -> the built-in's frozen ID
        self.used = set()
        self.removed = []                # (string ID, number, the collection whose list names him)
        self.nests = []                  # (top number, [nested numbers in order])
        self.nest_notes = []
        self.collections = []            # folders that are the player's own sorting (relative paths)
        self.orphans = []
        self.roster_source = None
        self.arena_names = {}            # "@ARENA:<name>" entries of _roster.json: name -> number
        self.arena_sids = {}             # "@ARENA_SID:<sid>" entries of _roster.json: sid -> number
        self.groups_in_roster = {}       # "@GROUP:<NAME>" -> [numbers]
        self.retired = set()
        self._scan()

    def note(self, sev, code, where, msg):
        self.issues.append((sev, code, where, msg))

    # -- the built-in Superstars
    def _load_builtins(self):
        P = self.paths
        r, why = read_json(P.roster_json) if os.path.isfile(P.roster_json) else (None, "isn't there")
        if isinstance(r, dict):
            for key, v in r.items():
                if key.startswith("@GROUP:") and isinstance(v, list):
                    self.groups_in_roster[key[7:]] = [x for x in v if is_int(x)]
                if not is_int(v) or not key:
                    continue
                if key.startswith("@ARENA:"):
                    self.arena_names[key[7:]] = v
                if key.startswith("@ARENA_SID:"):
                    self.arena_sids[key[11:]] = v
                if v <= 0 or v >= 0x1000:
                    continue
                if key.startswith("@RETIRED:"):
                    self.retired.add(key[9:])
                    continue
                is_id = key.startswith("@ID:")
                if not is_id and key[0] == "@":
                    continue
                self.used.add(v)
                if is_id:
                    self.sids[key[4:]] = v
                    self.whose[v] = key[4:]
                    self.builtin.add(v)
                else:
                    self.names.setdefault(key, v)
            self.roster_source = P.rel(P.roster_json)
        if not self.sids:
            # No stories\_roster.json to read the built-ins from: the mod's own frozen table (mod/gen/roster_ids.json),
            # else the copy this tool carries, so "based_on" and families can still be checked.
            for path, shown in ((P.ids, P.rel(P.ids)), (os.path.join(DATA, "roster_ids.json"), "Roster Studio's own copy of roster_ids.json")):
                ids, _ = read_json(path) if os.path.isfile(path) else (None, None)
                if isinstance(ids, dict) and ids:
                    for sid, v in ids.items():
                        if is_int(v) and 0 < v < 0x1000:
                            self.sids[sid] = v
                            self.whose[v] = sid
                            self.builtin.add(v)
                            self.used.add(v)
                    self.roster_source = shown
                    self.note("info", "roster", "stories/_roster.json",
                              "%s: the built-in Superstars' IDs are read from %s instead (names in capitals aren't known)"
                              % ("it " + why if why else "it has no @ID: entries", shown))
                    break
        self.builtin_sid = {n: s for s, n in self.sids.items()}
        if not self.sids:
            self.note("warning", "roster", "stories/_roster.json", 'no built-in IDs found: "based_on" works by number only, '
                      "and a folder's number may land on a built-in's")

    # -- the folders
    def _walk(self):
        root = self.paths.wrestlers
        folders, nested_in, rosters, family_dirs = [], {}, [], []
        if os.path.exists(os.path.join(root, "stock_roster.json")):
            rosters.append(root)
        wrestlerish = ("moves.json", "photo.bin", OVERRIDE_FILE, "hd.bin", "theme.bin", "video.bin")

        def go(d, top):
            try:
                names = sorted(os.listdir(d))
            except OSError:
                return
            for name in names:
                p = os.path.join(d, name)
                if name.startswith(("_", ".")) or not os.path.isdir(p) or os.path.islink(p):
                    continue
                if os.path.exists(os.path.join(p, "wrestler.json")):
                    folders.append(p)
                    if top:
                        nested_in[p] = top
                    go(p, top or p)
                elif top:
                    go(p, top)
                else:
                    if os.path.exists(os.path.join(p, "stock_roster.json")):
                        rosters.append(p)
                    if os.path.exists(os.path.join(p, "families.json")):
                        family_dirs.append(p)
                    self.collections.append(self.paths.rel(p))
                    try:
                        inside = os.listdir(p)
                    except OSError:
                        inside = []
                    if any(x in inside for x in wrestlerish) or any(x.lower().startswith(("theme.", "titantron.")) for x in inside):
                        self.orphans.append(self.paths.rel(p))
                    go(p, None)
        if os.path.isdir(root):
            go(root, None)
        root_parts = lambda p: tuple(os.path.relpath(p, root).replace("\\", "/").split("/"))
        folders.sort(key=root_parts)
        return folders, nested_in, rosters, family_dirs

    def _free_id(self, sid, based_on, pinned):
        """A free number in the group of the one he's based on, from his string ID (FNV-1a): the same every time."""
        h = 2166136261
        for c in sid.encode("utf-8", "surrogateescape"):
            h = ((h ^ c) * 16777619) & 0xFFFFFFFF
        g0 = (based_on >> 8) & 0xF
        for gi in range(7):
            g = (g0 + gi if g0 <= 6 else gi) % 7
            for i in range(0x100):
                n = (g << 8) | ((h + i) & 0xFF)
                if (n & 0xFF) and n not in self.used and n not in pinned:
                    return n
        return 0

    def _scan(self):
        P = self.paths
        self._load_builtins()
        folders, nested_in, rosters, self.family_dirs = self._walk()
        read = []
        for folder in folders:
            rel = P.rel(folder)
            base, why = read_json(os.path.join(folder, "wrestler.json"))
            e = {"path": rel, "folder": os.path.basename(folder), "abs": folder, "status": "skipped", "sid": None, "number": 0,
                 "issues": [], "files": folder_files(folder), "nested_in": P.rel(nested_in[folder]) if folder in nested_in else None,
                 "base": base if isinstance(base, dict) else None, "json": None}
            collection = os.path.dirname(rel)[len("wrestlers"):].strip("/")
            e["collection"] = collection
            e["promotion"] = collection.split("/")[0] if collection and not e["nested_in"] else \
                (os.path.dirname(e["nested_in"])[len("wrestlers"):].strip("/").split("/")[0] if e["nested_in"] else "")
            self.entries.append(e)
            if why or not isinstance(base, dict):
                e["issues"].append(("error", "json", "wrestler.json %s: skipped" % (why or "isn't a JSON object")))
                continue
            oerrs, owarns = check_override(folder)
            e["issues"] += [("error", "override", OVERRIDE_FILE + ": " + m) for m in oerrs]
            e["issues"] += [("warning", "override", OVERRIDE_FILE + ": " + m) for m in owarns]
            j = effective(folder)
            e["json"] = j
            found = check_wrestler_json(j)
            e["issues"] += found
            if any(sev == "error" for sev, _, _ in found):
                continue
            read.append(e)
        # read_one's fields the scan goes by
        for e in read:
            j = e["json"]
            e["_sid"] = j["id"] if isinstance(j.get("id"), str) and number_of(j["id"]) < 0 else ""
            n = number_of(j["id"]) if "id" in j and not e["_sid"] else 0
            e["_id"] = n if 0 < n < 0x1000 and (n & 0xF00) not in (0xA00, 0xB00) else 0
            e["_stock"] = "builtin" in j and "based_on" not in j
            e["_replaces"] = j.get("replaces", "")
            ref = j["builtin" if e["_stock"] else "based_on"]
            b = number_of(ref)
            e["_based_on"] = b if 0 < b < 0x1000 else 0
            e["_based_on_sid"] = "" if e["_based_on"] else ref
        # A stock wrestler's folder that carries the built-in's own ID goes first; the rest stay in path order.
        def is_him(e):
            if not e["_stock"]:
                return False
            man = e["_based_on"] or self.sids.get(clean_id(e["_based_on_sid"]), 0)
            return bool(man and man in self.builtin and clean_id(e["_sid"] or e["folder"]) == self.whose.get(man))
        read = [e for e in read if is_him(e)] + [e for e in read if not is_him(e)]
        pinned = {e["_id"] for e in read if e["_id"] and not e["_stock"] and not e["_replaces"]}
        where, stock_seen, replaced, number_of_folder = {}, set(), {}, {}
        order = 0
        for e in read:
            j, place = e["json"], e["path"]
            based_on = e["_based_on"]
            if e["_based_on_sid"]:
                b = self.sids.get(clean_id(e["_based_on_sid"]))
                if b is None:
                    b = self.names.get(e["_based_on_sid"].upper())
                    if b is None:
                        e["issues"].append(("error", "based_on", '"%s": no wrestler %s: skipped' % ("builtin" if e["_stock"] else "based_on", e["_based_on_sid"])))
                        continue
                    e["issues"].append(("info", "based_on", '"based_on" %s is a name on screen: names change, use his ID (%s)'
                                        % (json.dumps(e["_based_on_sid"]), self.whose.get(b, "0x%04X" % b))))
                based_on = b
            e["based_on_number"] = based_on
            e["based_on_sid"] = self.whose.get(based_on, "0x%04X" % based_on)
            order += 1
            e["order"] = order
            if e["_stock"]:
                built_in = based_on in self.builtin
                first = built_in and based_on not in stock_seen
                if not built_in:
                    e["issues"].append(("warning", "builtin", '"builtin": 0x%04X isn\'t a built-in Superstar: a wrestler of his own, a copy of him' % based_on))
                elif first:
                    sid = clean_id(e["_sid"] or e["folder"])
                    if sid in self.sids and self.sids[sid] != based_on:
                        n = 2
                        while "%s~%d" % (sid, n) in self.sids:
                            n += 1
                        e["issues"].append(("warning", "id_clash", 'ID CLASH: the ID %s is already %s\'s: this one is %s~%d (to give him another, set "id" in his wrestler.json)'
                                            % (sid, where.get(sid, "another built-in Superstar"), sid, n)))
                        sid = "%s~%d" % (sid, n)
                    self.sids[sid] = based_on
                    where[sid] = place
                    stock_seen.add(based_on)
                    number_of_folder[e["abs"]] = based_on
                    e.update(status="stock", sid=sid, number=based_on, builtin_sid=self.builtin_sid.get(based_on))
                    continue
                else:
                    e["issues"].append(("info", "builtin", "another folder for the built-in %s: a wrestler of his own, a copy of him" % self.whose[based_on]))
            took_place = False
            sid_given, number = e["_sid"], e["_id"]
            if e["_replaces"]:
                rid = clean_id(e["_replaces"])
                rn = self.sids.get(rid, 0)
                if not rn or rn not in self.builtin:
                    e["issues"].append(("warning", "replaces", '"replaces": %s isn\'t a built-in Superstar: a wrestler of his own' % e["_replaces"]))
                elif rn in replaced:
                    e["issues"].append(("warning", "replaces", '"replaces": %s is already %s: a wrestler of his own' % (e["_replaces"], replaced[rn])))
                else:
                    sid_given, number, took_place = rid, rn, True
                    replaced[rn] = place
                    where[rid] = place
            sid = clean_id(sid_given or e["folder"])
            if not took_place and sid in self.sids:
                n = 2
                while "%s~%d" % (sid, n) in self.sids:
                    n += 1
                e["issues"].append(("warning", "id_clash", 'ID CLASH: the ID %s is already %s\'s: this one is %s~%d (to give him another, set "id" in his wrestler.json)'
                                    % (sid, where.get(sid, "a built-in Superstar"), sid, n)))
                sid = "%s~%d" % (sid, n)
            if not took_place and number and number in self.used:
                was = number
                number = self._free_id(sid, based_on, pinned)
                e["issues"].append(("warning", "number_clash", "ID CLASH: the number 0x%04X in his wrestler.json is already %s's: this one is 0x%04X"
                                    % (was, self.whose.get(was, "a built-in Superstar"), number)))
            if not number:
                number = self._free_id(sid, based_on, pinned)
            if not number:
                e["issues"].append(("error", "number", "no game number left: skipped"))
                continue
            self.used.add(number)
            self.sids[sid] = number
            where[sid] = place
            self.whose[number] = sid
            number_of_folder[e["abs"]] = number
            e.update(status="replaces" if took_place else "folder", sid=sid, number=number)
        self._folder_checks()
        # removed: a man a stock list names, by his frozen ID, with no stock folder of his anywhere
        seen_removed = set()
        for c in rosters:
            lst, _ = read_json(os.path.join(c, "stock_roster.json"))
            ids = [clean_id(x) for x in lst.get("builtin", []) if isinstance(x, str) and x] \
                if isinstance(lst, dict) and isinstance(lst.get("builtin"), list) else []
            shown = P.rel(os.path.join(c, "stock_roster.json"))
            if not ids:
                self.note("warning", "stock_roster", shown, 'no "builtin" list of string IDs: nobody in it is taken as removed')
                continue
            for sid in ids:
                n = self.sids.get(sid, 0)
                if not n or n not in self.builtin:
                    self.note("warning", "stock_roster", shown, "lists %s, who isn't a built-in Superstar: not taken as removed" % sid)
                    continue
                if n in stock_seen or n in replaced or n in seen_removed:
                    continue
                seen_removed.add(n)
                self.removed.append((sid, n, P.rel(c)))
                self.note("warning", "removed", shown, "REMOVED: %s (0x%04X): the list names him and his folder isn't anywhere in "
                          "wrestlers -- he is off the roster. To bring him back: put his folder back, or make a folder whose "
                          'wrestler.json says {"builtin": "%s"}' % (sid, n, sid))
        # nesting: top -> his nested, in case-insensitive path order
        by_top = {}
        for inner, top in nested_in.items():
            by_top.setdefault(top, []).append(inner)
        for top in sorted(by_top):
            tn = number_of_folder.get(top)
            kids = []
            for p in sorted(by_top[top], key=lambda p: folded_key(os.path.relpath(p, top))):
                n = number_of_folder.get(p)
                if not n:
                    continue
                if not tn:
                    self.nest_notes.append("%s is nested in %s, which isn't loaded: no family, a wrestler of his own" % (P.rel(p), P.rel(top)))
                else:
                    kids.append(n)
            if tn and kids:
                self.nests.append((tn, kids))
        for e in self.entries:               # each folder's name and short name in capitals (stories, select pages)
            if e["number"] and e["status"] != "stock" and isinstance(e["json"], dict):
                for k, top in (("name", 20), ("short_name", 10)):
                    v = e["json"].get(k)
                    if isinstance(v, str) and v:
                        self.names.setdefault(v[:top].upper(), e["number"])
        for rel in self.orphans:
            self.note("warning", "orphan", rel, "holds a wrestler's files but no wrestler.json: the game takes it for a "
                      "sorting folder and reads nothing in it")

    def _folder_checks(self):
        """a folder's optional files, as read_files / read_hd_files / read_stock_photos take them"""
        for e in self.entries:
            if not e["number"]:
                continue
            f, folder, add = e["files"], e["abs"], e["issues"].append
            if f["photo_bin"] is not None and f["photo_bin"] != S.PHOTO_BYTES:
                add(("warning", "photo", "photo.bin must be %d bytes (it is %d): no photo" % (S.PHOTO_BYTES, f["photo_bin"])))
                f["photo_bin"] = None
            if e["status"] != "stock":
                if f["low_model"] and f["photo_bin"] is None:
                    add(("warning", "model", "a model of his own needs a photo.bin too: no model"))
                if f["hd"]:
                    if f["photo_bin"] is None:
                        add(("warning", "model", "a full-detail model needs a photo.bin too: no model"))
                    elif not f["hd_json"]:
                        add(("warning", "model", "has hd.bin but no hd.json: no model"))
                    elif not f["pictures_pak"]:
                        add(("warning", "model", "has hd.bin but no pictures.pak: no model"))
                models = e["json"].get("wwe13_models")
                if isinstance(models, list):
                    for m in models[:4]:
                        if isinstance(m, str) and m and not os.path.isfile(os.path.join(folder, m)):
                            add(("warning", "wwe13_models", '"wwe13_models" names %s, which isn\'t in his folder' % m))
            if f["moves_json"]:
                mj, why = read_json(os.path.join(folder, "moves.json"))
                if why:
                    add(("warning", "moves", "moves.json %s: his packed moveset is used" % why))
                else:
                    add_all = [(("warning" if sev == "error" else sev), code, msg) for sev, code, msg in check_moves_json(mj)]
                    e["issues"] += add_all
            if f["materials_json"]:
                mj, why = read_json(os.path.join(folder, "materials.json"))
                e["issues"] += [("warning", "materials", "materials.json %s: not used" % why)] if why else check_materials(mj)
            leftovers = [n for n in os.listdir(folder) if n.endswith(".tmp")] if os.path.isdir(folder) else []
            if leftovers:
                add(("info", "tmp", "left-over temporary file%s: %s (a save that didn't finish; safe to delete)"
                     % ("" if len(leftovers) == 1 else "s", ", ".join(leftovers))))

    # -- for the families rules (families_check.Known)
    def who_one(self, v):
        n = number_of(v)
        if 0 < n < 0x1000:
            return n if n in self.whose else 0
        if not isinstance(v, str):
            return 0
        return self.sids.get(clean_id(v), 0)

    def who(self, v):
        if not isinstance(v, dict):
            return self.who_one(v)
        by_number = self.who_one(v["game_number"]) if "game_number" in v else 0
        if not isinstance(v.get("id"), str):
            return by_number
        sid = clean_id(v["id"])
        return self.sids[sid] if sid in self.sids else by_number

    def name(self, n):
        return self.whose.get(n, "0x%04X" % n)

    @property
    def removed_numbers(self):
        return {n for _, n, _ in self.removed}

    def lookup(self, s):
        """arcade_stories.cpp lookup: a Superstar by string ID, by his name in capitals, or by "0x.." number -> number, 0"""
        if s in self.sids:
            return self.sids[s]
        k = "".join("_" if c in " -" else c.lower() for c in s)
        if k in self.sids:
            return self.sids[k]
        if s.upper() in self.names:
            return self.names[s.upper()]
        if len(s) > 2 and s[:2] in ("0x", "0X"):
            try:
                v = int(s[2:], 16)
            except ValueError:
                return 0
            return v if 0 < v < 0x1000 else 0
        return 0


# ---- families: tools/families_check.py, rule for rule -----------------------------------------------------------------
def family_files(root):
    """The families.json files in the order the game reads them (F1): the folder's own, then the collections'."""
    out, found = [], []
    if os.path.isfile(os.path.join(root, "families.json")):
        out.append(root)
    for dirpath, dirnames, _ in os.walk(root):
        keep = []
        for d in sorted(dirnames):
            p = os.path.join(dirpath, d)
            if d.startswith("_") or d.startswith(".") or os.path.islink(p):
                continue
            if os.path.isfile(os.path.join(p, "wrestler.json")):
                continue                     # (a wrestler's folder: nothing in it is read)
            if os.path.isfile(os.path.join(p, "families.json")):
                found.append(p)
            keep.append(d)
        dirnames[:] = keep
    found.sort(key=lambda p: folded_key(os.path.relpath(p, root)))
    return [os.path.join(p, "families.json") for p in out + found]


class FamilyReport:
    def __init__(self):
        self.files = []          # (path, errors, warnings)
        self.families = []       # (where, family id, slot number, [(number, variant 1-4)])
        self.hidden = {}         # number -> mask of hidden variants (0xF: he is hidden)
        self.notes = []
        self.from_default = False

    @property
    def errors(self):
        return [(f, e) for f, es, _ in self.files for e in es]

    @property
    def warnings(self):
        return [(f, w) for f, _, ws in self.files for w in ws] + [("", n) for n in self.notes]


def _sid_of(w):
    return w.get("id") if isinstance(w, dict) else w


def pair_warnings(at, w):
    if not isinstance(w, dict):
        return []
    out = ['%s: "wrestler" {...}: "%s" isn\'t read (only "id" and "game_number")' % (at, k) for k in w if k not in ("id", "game_number")]
    if "id" in w and not isinstance(w["id"], str):
        out.append('%s: "wrestler" {...}: "id" should be text (his string ID)' % at)
    return out


def check_hidden_json(j, known, hidden):
    """A file's "hidden" list (H1) into hidden (number -> mask) -> (errors, warnings)."""
    errs, warns = [], []
    if "hidden" not in j:
        return errs, warns
    if not isinstance(j["hidden"], list):
        return ['"hidden" must be a list: not read (H1)'], warns
    for k, h in enumerate(j["hidden"]):
        at = "hidden %d" % (k + 1)
        if not isinstance(h, dict) or "wrestler" not in h:
            errs.append('%s: needs "wrestler": not read (H1)' % at)
            continue
        n = known.who(h["wrestler"])
        if not n:
            warns.append("%s: no wrestler %s now: hides him when he is there (H1)" % (at, json.dumps(h["wrestler"])))
            continue
        for key in h:
            if key not in ("wrestler", "variant", "about"):
                warns.append('%s: "%s" isn\'t read' % (at, key))
        if "variant" in h:
            look = number_of(h["variant"])
            if not 1 <= look <= 4:
                errs.append('%s: "variant" must be 1-4: not read (H1)' % at)
                continue
            hidden[n] = hidden.get(n, 0) | (1 << (look - 1))
        else:
            hidden[n] = 0xF
        warns += pair_warnings(at, h["wrestler"])
        if isinstance(_sid_of(h["wrestler"]), str) and "~" in _sid_of(h["wrestler"]):
            warns.append('%s: %s is a clash ID (two folders, one ID): it changes if folders move -- give that folder an "id" of its own'
                         % (at, _sid_of(h["wrestler"])))
    return errs, warns


def check_families_json(j, known, taken=None, where="families.json", hidden=None):
    """One file's "families" -> (errors, warnings, families kept as (id, slot, [(number, variant)], unlisted off))."""
    errs, warns, kept = [], [], []
    taken = {} if taken is None else taken
    hidden = hidden or {}
    if not isinstance(j, dict):
        return ["isn't a JSON object: not read (F2)"], warns, kept
    for key in j:
        if key not in ("about", "families", "hidden"):
            warns.append('"%s" isn\'t read' % key)
    if "families" not in j:
        return errs, warns, kept
    if not isinstance(j["families"], list):
        return ['"families" must be a list: not read (F2)'], warns, kept
    removed = known.removed_numbers
    for fi, fj in enumerate(j["families"]):
        fid = fj.get("id") if isinstance(fj, dict) and isinstance(fj.get("id"), str) else ""
        label = "family %d%s" % (fi + 1, " (%s)" % fid if fid else "")
        if not isinstance(fj, dict) or not isinstance(fj.get("variants"), list):
            errs.append('%s: needs a "variants" list: left out (F3)' % label)
            continue
        for key in fj:
            if key not in S.KNOWN_FAMILY_KEYS:
                warns.append('%s: "%s" isn\'t read' % (label, key))
        if "id" in fj and not isinstance(fj["id"], str):
            warns.append('%s: "id" should be text' % label)
        if "unlisted" in fj and fj["unlisted"] not in ("off", "on"):
            warns.append('%s: "unlisted" is "off" or "on" (U1)' % label)
        vs, seen, mine, slot, big = [], [], [], 0, False
        for k, v in enumerate(fj["variants"]):
            at = "%s, variant %d" % (label, k + 1)
            if not isinstance(v, dict) or "wrestler" not in v or "variant" not in v:
                errs.append('%s: needs "wrestler" and "variant": left out (F3)' % at)
                continue
            for key in v:
                if key not in S.KNOWN_VARIANT_KEYS:
                    warns.append('%s: "%s" isn\'t read' % (at, key))
            n = known.who(v["wrestler"])
            look = number_of(v["variant"])
            warns += pair_warnings(at, v["wrestler"])
            if not n:
                warns.append("%s: no wrestler %s now: left out while he isn't there (F3)" % (at, json.dumps(v["wrestler"])))
                continue
            if not 1 <= look <= 4:
                errs.append('%s: "variant" must be 1-4 (a wrestler\'s four looks): left out (F3)' % at)
                continue
            if not is_int(v["variant"]):
                warns.append('%s: "variant" should be a plain number (1-4), not %s' % (at, json.dumps(v["variant"])))
            if n in taken:
                errs.append("%s: %s is in %s already: left out (F4: a wrestler is in one family)" % (at, known.name(n), taken[n]))
                continue
            if (n, look) in seen:
                errs.append("%s: %s's variant %d is in it already: left out (F5)" % (at, known.name(n), look))
                continue
            seen.append((n, look))
            if isinstance(_sid_of(v["wrestler"]), str) and "~" in _sid_of(v["wrestler"]):
                warns.append('%s: %s is a clash ID (two folders, one ID): it changes if folders move -- give that folder an "id" of its own'
                             % (at, _sid_of(v["wrestler"])))
            if not slot:
                slot = n
                if n in removed:
                    warns.append("%s: %s, the family's first, is removed (his folder deleted): the family stays in his box, headed by "
                                 "the next one in play (G2)" % (at, known.name(n)))
            elif n in removed and n not in mine:
                warns.append("%s: %s is removed: left out while he is (G1)" % (at, known.name(n)))
            if n == S.BIG_SHOW:
                big = True
            if n not in mine:
                mine.append(n)
            if hidden.get(n, 0) & (1 << (look - 1)):
                continue                     # (H2: hidden -- never stepped to)
            vs.append((n, look))
        if not slot:
            errs.append("%s: no variant left: left out (F3)" % label)
            continue
        if big:
            warns.append("%s: big_show is in play only with the Big Show option on; off, that number is Chris Benoit's box (G3)" % label)
        if len(seen) == 1:
            warns.append("%s: only one variant: the box can't step anywhere" % label)
        if not vs:
            warns.append("%s: every variant of it is hidden: no box (H2)" % label)
        name = fid or known.name(slot)
        for n in mine:
            taken[n] = "%s, family %s" % (where, name)
        kept.append((name, slot, vs, fj.get("unlisted") == "off"))
    return errs, warns, kept


def check_families(root, known, files=None, loaded_docs=None):
    """families_check.check_families with this tool's scan as its Known. loaded_docs: {shown path: document} to check
    in place of what is on disk (the editor's unsaved copy)."""
    rep = FamilyReport()
    files = files if files is not None else family_files(root)
    loaded = []
    for path in files:
        try:
            shown = os.path.relpath(path, root)
        except ValueError:
            shown = path
        if loaded_docs and shown.replace("\\", "/") in loaded_docs:
            j, why = loaded_docs[shown.replace("\\", "/")], None
        else:
            j, why = read_json(path)
        if why or not isinstance(j, dict):
            rep.files.append((shown, ["isn't valid JSON: not read (F2)" if why else "isn't a JSON object: not read (F2)"], []))
            continue
        if "families" not in j and "hidden" not in j:
            rep.files.append((shown, [], ['has neither "families" nor "hidden": nothing in it is read (F2)']))
            continue
        e, w = check_hidden_json(j, known, rep.hidden)
        loaded.append((shown, j, e, w))
    taken, any_list, off_ids = {}, False, []
    for shown, j, e, w in loaded:
        errs, warns, kept = check_families_json(j, known, taken, shown, rep.hidden)
        if isinstance(j.get("families"), list):
            any_list = True
        rep.files.append((shown, e + errs, w + warns))
        rep.families += [(shown, n, sl, vs) for n, sl, vs, off in kept]
        off_ids += [n for n, sl, vs, off in kept if off]
    if not any_list:
        rep.from_default = True
        _, _, kept = check_families_json(S.default_families_json(), known, taken, "the default data", rep.hidden)
        rep.families += [("(the default data)", n, sl, vs) for n, sl, vs, off in kept]
        off_ids += [n for n, sl, vs, off in kept if off]
        rep.notes.append("no families.json with a \"families\" list: the game uses the families it always had (F1)")
    else:
        mentioned = {n for _, _, _, vs in rep.families for n, _ in vs}
        lost = [i for i, vs in S.DEFAULT_FAMILIES if not any(known.who(w) in mentioned for w, _ in vs[4:])]
        if lost:
            rep.notes.append("the default families %s aren't in any file: with a families.json the game has only what the files "
                             "say (F1) -- those wrestlers get boxes of their own" % ", ".join(lost))
    # N2/N3: the nested folders, after the data (the data wins)
    where_of = {}
    for i, (_, _, s, vs) in enumerate(rep.families):
        for n in [s] + [x for x, _ in vs]:
            where_of.setdefault(n, i)
    four = lambda n: [(n, v) for v in (1, 2, 3, 4) if not rep.hidden.get(n, 0) & (1 << (v - 1))]
    for top, kids in known.nests:
        join = []
        for k in kids:
            if k in where_of:
                rep.notes.append("%s is nested in %s's folder, but the data puts him in family %s: there -- the data wins (N2)"
                                 % (known.name(k), known.name(top), rep.families[where_of[k]][1]))
            else:
                join.append(k)
        if not join:
            continue
        if top in where_of:
            i = where_of[top]
        else:
            rep.families.append(("(nested folders)", known.name(top), top, four(top)))
            i = len(rep.families) - 1
            where_of[top] = i
        for k in join:
            rep.families[i][3].extend(four(k))
            where_of[k] = i
        rep.notes.append("%s's folder holds %s: in his family, after him (N1)" % (known.name(top), ", ".join(known.name(k) for k in join)))
    rep.notes += known.nest_notes
    # U1: a partial family -- the first wrestler's unlisted variants at its end, another's in a box of his own
    for i in range(len(rep.families)):
        where, name, slot, vs = rep.families[i]
        if where.startswith("(") and where != "(the default data)" or name in off_ids:
            continue
        for w in list(dict.fromkeys(x for x, _ in vs)):
            have = {v for x, v in vs if x == w}
            rest = [(w, v) for v in (1, 2, 3, 4) if v not in have and not rep.hidden.get(w, 0) & (1 << (v - 1))]
            if not rest:
                continue
            if w == slot:
                vs.extend(rest)
                rep.notes.append("family %s: %s's variants it doesn't list go at its end: %s (U1)" % (name, known.name(w), ", ".join(str(v) for _, v in rest)))
            else:
                rep.families.append(("(his own box: variants family %s doesn't list)" % name, known.name(w), w, rest))
                rep.notes.append("%s's variants family %s doesn't list keep his own box: %s (U1)" % (known.name(w), name, ", ".join(str(v) for _, v in rest)))
    # H3: a wrestler in no family with some of his variants hidden: a family of his own of the rest
    for n, mask in sorted(rep.hidden.items()):
        if mask != 0xF and n not in where_of:
            rep.families.append(("(his variants not hidden)", known.name(n), n, [(n, v) for v in (1, 2, 3, 4) if not mask & (1 << (v - 1))]))
    for n, mask in sorted(rep.hidden.items()):
        if mask == 0xF and n in where_of and rep.families[where_of[n]][2] == n:
            rest = rep.families[where_of[n]][3]
            rep.notes.append("%s is hidden and heads family %s: %s" % (known.name(n), rep.families[where_of[n]][1],
                             "its box stays where his is, headed by %s (H2)" % known.name(rest[0][0]) if rest else "every variant of it is hidden: no box (H2)"))
    return rep


def families_summary(rep, known):
    return {"from_default": rep.from_default,
            "files": [{"file": f.replace("\\", "/"), "errors": e, "warnings": w} for f, e, w in rep.files],
            "families": [{"file": f.replace("\\", "/"), "id": n, "slot": known.name(sl),
                          "variants": [{"wrestler": known.name(x), "number": "0x%04X" % x, "variant": v} for x, v in vs]}
                         for f, n, sl, vs in rep.families],
            "hidden": [{"wrestler": known.name(x), "variants": [v for v in (1, 2, 3, 4) if m & (1 << (v - 1))]} for x, m in sorted(rep.hidden.items())],
            "notes": rep.notes}


# ---- select_pages.json ------------------------------------------------------------------------------------------------
def resolve_page_entry(entry, known, games):
    """One "wrestlers" entry -> ([numbers], kind, why not). kind: "id" / "number" / "pair" / "game" / "caw" / "bad"."""
    if isinstance(entry, dict):
        if "game" in entry:
            if not isinstance(entry["game"], str):
                return [], "bad", '"game" must be a game\'s name'
            return games.get(entry["game"], []), "game", None if entry["game"] in games else "no wrestler folder says \"source\": {\"game\": %s} now" % json.dumps(entry["game"])
        n = known.who(entry)
        return ([n], "pair", None) if n else ([], "pair", "no wrestler %s now" % json.dumps(entry))
    if isinstance(entry, str):
        if sid_key(entry) in S.SPECIAL_PAGE_IDS and not known.lookup(entry):
            return [], "caw", None
        n = known.lookup(entry)
        return ([n], "id", None) if n else ([], "id", "no wrestler %s now" % json.dumps(entry))
    if is_int(entry) and 0 < entry < 0x1000:
        return ([entry], "number", None) if entry in known.whose else ([], "number", "no wrestler has the number 0x%04X now" % entry)
    return [], "bad", "must be a string ID, a number, {\"id\", \"game_number\"} or {\"game\"}"


def check_pages(j, known, games):
    """select_pages.json by its own "about" text -> (issues [(severity, message)], listed {number: [page names]})."""
    out, listed = [], {}
    if not isinstance(j, dict):
        return [("error", "isn't a JSON object: the game's own pages are used")], listed
    if "unlisted" in j and j["unlisted"] not in S.UNLISTED_MODES:
        out.append(("warning", '"unlisted" is "append" (everyone the pages leave out goes on MORE pages) or "hide"'))
    pages = j.get("pages")
    if not isinstance(pages, list):
        return out + [("error", '"pages" must be a list: the game\'s own pages are used')], listed
    if len(pages) > S.PAGES_MAX:
        out.append(("warning", "%d pages: the select has room for %d" % (len(pages), S.PAGES_MAX)))
    seen_names = set()
    for pi, p in enumerate(pages):
        at = "page %d" % (pi + 1)
        if not isinstance(p, dict):
            out.append(("warning", "%s: must be an object with a \"name\" and \"wrestlers\"" % at))
            continue
        name = p.get("name")
        if not isinstance(name, str) or not name:
            out.append(("warning", '%s: needs a "name"' % at))
            name = "?"
        else:
            at = "page %d (%s)" % (pi + 1, name)
            if len(name) > S.PAGE_NAME_MAX:
                out.append(("warning", "%s: the name is %d letters: up to %d fit" % (at, len(name), S.PAGE_NAME_MAX)))
            if name != name.upper():
                out.append(("info", "%s: page names are shown in capitals" % at))
            if name in seen_names:
                out.append(("info", "%s: another page has this name" % at))
            seen_names.add(name)
        if "rumble" in p and not isinstance(p["rumble"], bool):
            out.append(("warning", '%s: "rumble" is true or false' % at))
        ws = p.get("wrestlers")
        if not isinstance(ws, list):
            out.append(("warning", '%s: needs a "wrestlers" list' % at))
            continue
        nobody = True
        for wi, entry in enumerate(ws):
            numbers, kind, why = resolve_page_entry(entry, known, games)
            if why:
                out.append(("warning", "%s, entry %d: %s: left out" % (at, wi + 1, why)))
            if kind == "caw" or numbers:
                nobody = False
            for n in numbers:
                if name in listed.get(n, []):
                    continue
                if n in listed and kind != "game":
                    out.append(("info", "%s: %s is also on page %s" % (at, known.name(n), listed[n][0])))
                listed.setdefault(n, []).append(name)
        if nobody:
            out.append(("info", "%s: nobody on it is on the roster now: the page isn't shown" % at))
        for key in p:
            if key not in ("name", "wrestlers", "rumble", "about"):
                out.append(("info", '%s: "%s" isn\'t a key the pages are known to read' % (at, key)))
    return out, listed


def check_groups(j, known):
    """mod/gen/roster_groups.json: {"group": [string IDs]} -> [(severity, message)]"""
    if not isinstance(j, dict):
        return [("error", "isn't a JSON object of group -> list of string IDs")]
    out = []
    for g, members in j.items():
        if not isinstance(members, list) or not all(isinstance(m, str) for m in members):
            out.append(("error", 'group "%s" must be a list of string IDs' % g))
            continue
        for m in members:
            if not known.lookup(m):
                out.append(("warning", 'group "%s": no wrestler %s now' % (g, m)))
        dup = sorted({m for m in members if members.count(m) > 1})
        if dup:
            out.append(("warning", 'group "%s" names %s more than once' % (g, ", ".join(dup))))
    return out


def check_roster_ids(j):
    """mod/gen/roster_ids.json: {"string_id": game number}, the frozen table -> [(severity, message)]"""
    if not isinstance(j, dict):
        return [("error", "isn't a JSON object of string ID -> game number")]
    out, by_number = [], {}
    for sid, n in j.items():
        if not is_int(n) or not 0 < n < 0x1000:
            out.append(("error", '"%s": %s isn\'t a game number (1 .. 0xFFF)' % (sid, json.dumps(n))))
            continue
        if clean_id(sid) != sid:
            out.append(("warning", '"%s" isn\'t written as the roster keeps IDs (%s)' % (sid, clean_id(sid))))
        if n in by_number:
            out.append(("error", '"%s" and "%s" have the same number 0x%04X' % (by_number[n], sid, n)))
        by_number[n] = sid
    return out


# ---- arenas: arcade_arenas.cpp ----------------------------------------------------------------------------------------
def check_lighting(j, where="lighting"):
    """parse_lighting_json: what it would not read or would clamp -> [(severity, message)]"""
    if not isinstance(j, dict):
        return [("warning", "%s isn't a JSON object: not used" % where)]
    out = []
    num = lambda v: isinstance(v, (int, float)) and not isinstance(v, bool)
    known = set()
    for f in S.LIGHTING_FIELDS:
        k = f["key"]
        known.add(k)
        if k not in j:
            continue
        v = j[k]
        if f["n"] == 3:
            if not isinstance(v, list) or len(v) < 3:
                out.append(("warning", '%s: "%s" must be a list of 3 numbers: not read' % (where, k)))
                continue
            vals = v[:3]
        else:
            vals = [v]
        if not all(num(x) for x in vals):
            out.append(("warning", '%s: "%s" must be %s: not read' % (where, k, "numbers" if f["n"] == 3 else "a number")))
        elif any(not f["min"] <= x <= f["max"] for x in vals):
            out.append(("info", '%s: "%s" is outside %s .. %s: the game clamps it' % (where, k, f["min"], f["max"])))
    for k in j:
        if k not in known and k != "about":
            out.append(("info", '%s: "%s" isn\'t read' % (where, k)))
    return out


def _magic(path):
    try:
        with open(path, "rb") as f:
            return f.read(4)
    except OSError:
        return b""


def check_arena_json(j, folder=None):
    """arena.json as read_one reads it -> [(severity, code, message)]; an error: the arena is skipped."""
    out = []
    add = lambda sev, code, msg: out.append((sev, code, msg))
    if not isinstance(j, dict):
        return [("error", "json", "arena.json isn't valid JSON: skipped")]
    if not isinstance(j.get("name"), str) or not j["name"]:
        add("error", "name", 'arena.json needs a "name": skipped')
    elif byte_len(j["name"]) > S.ARENA_NAME_BYTES - 1:
        add("warning", "name", '"name" is %d bytes: the game keeps %d' % (byte_len(j["name"]), S.ARENA_NAME_BYTES - 1))
    if not is_int(j.get("based_on")):
        add("error", "based_on", 'arena.json needs "based_on", an arena\'s number: skipped')
    based_on = j.get("based_on") if is_int(j.get("based_on")) else -1
    flags = 0
    if j.get("game_arena") is True:
        if 0 <= based_on < 10:
            flags |= 1
        else:
            add("warning", "game_arena", '"game_arena": true needs "based_on" 0-9 (one of the game\'s own ten): not used')
    elif based_on >= 0 and based_on < 10:
        add("info", "based_on", '"based_on" %d is one of the game\'s own ten: say "game_arena": true to play as it; without it '
                                "the number is read as an added arena's (from 10 up)" % based_on)
    num = lambda v: isinstance(v, (int, float)) and not isinstance(v, bool)
    if isinstance(j.get("walls"), dict):
        ok = True
        for key in ("x", "z_plus", "z_minus"):
            w = j["walls"].get(key)
            if not isinstance(w, list) or len(w) != 2 or not all(num(v) for v in w) or any(v < 100 or v > 3000 for v in w):
                ok = False
        if not ok:
            add("warning", "walls", '"walls" isn\'t {"x": [from, to], "z_plus": [..], "z_minus": [..]} (100..3000): its walls stay')
        elif flags & 1:
            flags |= 2
        else:
            add("info", "walls", '"walls" is used only with "game_arena": true')
    elif "walls" in j:
        add("warning", "walls", '"walls" must be an object: its walls stay')
    for key in ("walk", "barricade"):
        if key in j and not flags & 2:
            add("info", key, '"%s" is used only for a game arena with "walls" moved' % key)
    if "walk" in j and flags & 2 and not (isinstance(j["walk"], dict) and j["walk"].get("version", 0) == 1):
        add("warning", "walk", '"walk" must be an object with "version": 1: not used')
    if "barricade" in j and flags & 2 and not (isinstance(j["barricade"], dict) and isinstance(j["barricade"].get("segs"), list)):
        add("warning", "barricade", '"barricade" must be an object with a "segs" list: not used')
    if isinstance(j.get("picture"), str):
        if folder is None or _magic(os.path.join(folder, j["picture"])) == S.ARENA_MAGIC["picture"]:
            flags |= 4
        else:
            add("warning", "picture", 'its "picture" isn\'t there or isn\'t a pieces file (W13A): its set and crowd are the based-on arena\'s')
    if "ring" in j:
        rr = j["ring"]
        if not flags & 4:
            add("info", "ring", '"ring" is used only with a "picture"')
        elif not (isinstance(rr, dict) and isinstance(rr.get("ropes"), list) and len(rr["ropes"]) == 4
                  and all(isinstance(c, list) and len(c) == 3 and all(is_int(v) and 0 <= v <= 255 for v in c) for c in rr["ropes"])
                  and isinstance(rr.get("corners"), list) and len(rr["corners"]) == 3
                  and all(isinstance(c, list) and len(c) == 3 and all(is_int(v) and -4000 <= v <= 4000 for v in c) for c in rr["corners"])):
            add("warning", "ring", 'its "ring" isn\'t {"ropes": [[r, g, b] x 4], "corners": [[x, y, z] x 3]}: its ring is No Mercy\'s')
    for key in ("no_stage", "no_table", "no_steps", "bw_mode", "game_arena"):
        if key in j and not isinstance(j[key], bool):
            add("error", key, '"%s" must be true or false (anything else stops the game reading this arena)' % key)
    if "match_start" in j and j["match_start"] not in S.ARENA_MATCH_START:
        add("warning", "match_start", '"match_start" is "in_ring_taunt" or "ringside_walk": anything else is the normal start')
    if "entrance_start" in j and not (isinstance(j["entrance_start"], list) and len(j["entrance_start"]) == 2 and all(num(v) for v in j["entrance_start"])):
        add("warning", "entrance_start", '"entrance_start" must be [x, z]: not read')
    if "stands" in j:
        if not flags & 4:
            add("info", "stands", '"stands" is used only with a "picture"')
        elif not isinstance(j["stands"], str) or (folder is not None and _magic(os.path.join(folder, j["stands"])) != S.ARENA_MAGIC["stands"]):
            add("warning", "stands", 'its "stands" isn\'t there or isn\'t a stands file (W13D): its stands stay empty')
    if "signs" in j:
        if "stands" not in j:
            add("info", "signs", '"signs" is used only with "stands"')
        elif not isinstance(j["signs"], str) or (folder is not None and _magic(os.path.join(folder, j["signs"])) != S.ARENA_MAGIC["signs"]):
            add("warning", "signs", 'its "signs" isn\'t there or isn\'t a signs file (W13G): its fans hold none')
    for key in ("stage_wall", "stage_banner"):
        if key in j:
            if not isinstance(j[key], str):
                add("warning", key, '"%s" must be a file name: not read' % key)
            elif folder is not None and not os.path.isfile(os.path.join(folder, j[key])):
                add("warning", key, '"%s" names %s, which isn\'t in the folder (a %s.* file there is found by itself)' % (key, j[key], key))
    if "lighting" in j:
        if not isinstance(j["lighting"], dict):
            add("warning", "lighting", '"lighting" must be an object: not read')
        else:
            out += [(sev, "lighting", msg) for sev, msg in check_lighting(j["lighting"], '"lighting"')]
    for k in j:
        if k not in S.ARENA_KEYS and k not in S.ARENA_NOTE_KEYS:
            add("info", "unknown_key", '"%s" isn\'t read by the game\'s arena reader (kept as a note)' % k)
    return out


def arena_folder_info(folder):
    """what an arena folder holds, as read_one finds it"""
    try:
        names = sorted(os.listdir(folder))
    except OSError:
        names = []
    files = [n for n in names if os.path.isfile(os.path.join(folder, n))]
    stage = {}
    for n in files:
        stem = os.path.splitext(n)[0].lower()
        if stem in ("stage_wall", "stage_banner") and not n.endswith((".bak", ".tmp")) and stem not in stage:
            stage[stem] = n
    replaced, bad = [], []
    fdir = os.path.join(folder, "files")
    if os.path.isdir(fdir):
        for n in sorted(os.listdir(fdir)):
            stem, ext = os.path.splitext(n)
            if ext != ".bin":
                continue
            try:
                fid = int(stem, 16)
            except ValueError:
                fid = 0
            (replaced if 0 < fid < 0xFFFE and re.fullmatch(r"[0-9A-Fa-f]+", stem) else bad).append(n)
    size = lambda n: os.path.getsize(os.path.join(folder, n)) if n in files else None
    return {"files": files, "stage_wall": stage.get("stage_wall"), "stage_banner": stage.get("stage_banner"),
            "replaced": replaced, "bad_files": bad, "label": size("label.bin"), "preview": size("preview.bin"),
            "lighting_json": "lighting.json" in files}


ARENA_ROOTS = (
    ("arenas", "custom", "Custom"),
    ("content/wwe13_arenas", "wwe13", "WWE '13"),
    ("content/wwe12_arenas", "wwe12", "WWE '12"),
    ("content/aki_arenas", "aki", "Classic AKI"),
)


def scan_arenas(game_dir):
    """Every arena folder in the order the game reads them -> (arenas, issues [(severity, code, where, message)])."""
    P = GamePaths(game_dir)
    arenas, issues = [], []
    loaded = 0
    for sub, cat, cat_label in ARENA_ROOTS:
        root = os.path.join(P.game, *sub.split("/"))
        if not os.path.isdir(root):
            continue
        for name in sorted(os.listdir(root)):
            folder = os.path.join(root, name)
            if not os.path.isdir(folder) or name.startswith("_"):
                continue
            rel = P.rel(folder)
            a = {"path": rel, "folder": name, "category": cat, "category_label": cat_label, "issues": [], "number": None,
                 "name": None, "based_on": None, "info": arena_folder_info(folder), "editable": True}
            if cat == "aki":
                a["category_label"] = "World Tour" if name.startswith("wt_") else "VPW 64" if name.startswith("vpw64_") else \
                    "VPW 2" if name.startswith("vpw2_") else "Custom"
            if cat == "wwe13":
                a["era"] = "modern" if name in S.WWE13_MODERN else "attitude"
            if not os.path.isfile(os.path.join(folder, "arena.json")):
                a["issues"].append(("error", "json", "has no arena.json: skipped"))
                arenas.append(a)
                continue
            j, why = read_json(os.path.join(folder, "arena.json"))
            if why or not isinstance(j, dict):
                a["issues"].append(("error", "json", "arena.json isn't valid JSON: skipped"))
                arenas.append(a)
                continue
            a["issues"] += check_arena_json(j, folder)
            a["name"], a["based_on"] = j.get("name"), j.get("based_on")
            a["game_arena"] = j.get("game_arena") is True
            info = a["info"]
            if info["lighting_json"]:
                lj, lwhy = read_json(os.path.join(folder, "lighting.json"))
                a["issues"] += [("warning", "lighting", "lighting.json %s: not used" % lwhy)] if lwhy else \
                    [(sev, "lighting", msg) for sev, msg in check_lighting(lj, "lighting.json")]
            a["has_lighting"] = info["lighting_json"] or isinstance(j.get("lighting"), dict)
            if info["label"] is not None and info["label"] != S.ARENA_LABEL_BYTES:
                a["issues"].append(("info", "label", "label.bin is %d bytes: the game's own labels are %d (a 128 x 32, 16-colour picture)" % (info["label"], S.ARENA_LABEL_BYTES)))
            if info["preview"] is not None and info["preview"] != S.ARENA_PREVIEW_BYTES:
                a["issues"].append(("info", "preview", "preview.bin is %d bytes: six 2576-byte tiles are %d" % (info["preview"], S.ARENA_PREVIEW_BYTES)))
            for n in info["bad_files"]:
                a["issues"].append(("warning", "files", "files/%s: the name must be a game file ID in hex (0001 .. FFFD): not used" % n))
            if not any(sev == "error" for sev, _, _ in a["issues"]):
                a["number"] = 10 + S.ARENA_ADDED + loaded
                loaded += 1
                if loaded > S.ARENA_FOLDER_MAX:
                    a["issues"].append(("warning", "limit", "more than %d folder arenas: the ARENA page's list has no room for this one" % S.ARENA_FOLDER_MAX))
            arenas.append(a)
    ld = os.path.join(P.arenas, "lighting_defaults.json")
    if os.path.isfile(ld):
        j, why = read_json(ld)
        if why or not isinstance(j, dict):
            issues.append(("warning", "lighting", P.rel(ld), "isn't a JSON object: no built-in lighting presets are read"))
        else:
            for key, v in j.items():
                if not (key.isdigit() and int(key) < 256) or not isinstance(v, dict):
                    issues.append(("warning", "lighting", P.rel(ld), '"%s": each entry is an arena number ("0" .. "255") and a lighting object: not read' % key))
                else:
                    issues += [(sev, "lighting", P.rel(ld), msg) for sev, msg in check_lighting(v, 'arena "%s"' % key)]
    for a in arenas:
        issues += [(sev, code, a["path"], msg) for sev, code, msg in a["issues"]]
    return arenas, issues


def _arena_folder_has_titantron(sid, name, aj=None):
    """Determine whether an installed folder arena has a usable Titantron screen."""
    if isinstance(aj, dict):
        if aj.get("no_stage") is True:
            return False
        if isinstance(aj.get("screen"), dict):
            return True
        if aj.get("has_titantron") is False or aj.get("titantron") is False:
            return False
        if aj.get("has_titantron") is True or aj.get("titantron") is True:
            return True
    low = (str(sid) + " " + str(name)).lower()
    if any(tok in low for tok in S.NO_TITANTRON_ARENA_TOKENS):
        return False
    return True


def _installed_extras_bits(game_dir):
    """Read imported ROM pack bits from content/firstrun.json (bit 0=Revenge, bit 1=WM2000)."""
    fp = os.path.join(game_dir, "content", "firstrun.json")
    if os.path.isfile(fp):
        rec, why = read_json(fp)
        if not why and isinstance(rec, dict) and rec.get("state") == "done" and rec.get("extras_in"):
            return int(rec.get("extras_bits", 0)) & 15
    # Developer install without firstrun/plan.bin has all built-in extras available when wmport.bin exists.
    if not os.path.isfile(os.path.join(game_dir, "firstrun", "plan.bin")):
        if os.path.isfile(os.path.join(game_dir, "content", "wmport.bin")):
            return 15
    return 0


def installed_arenas_catalog(game_dir, roster=None, scanned_arenas=None):
    """Scan ALL installed arenas (stock + imported ROM packs + custom/WWE13/WWE12/AKI folders).

    Returns (arenas_list, valid_tokens_set, tron_map_dict) where each entry in arenas_list has:
      sid (canonical ID), key (canonical ID), aliases (display/legacy names), name, group, has_titantron.
    """
    P = GamePaths(game_dir)
    r = roster or Roster(game_dir)
    arenas = []
    seen_sids = set()
    valid_tokens = set()
    tron_map = {}

    def register(entry, aliases=()):
        sid = entry["sid"]
        if sid in seen_sids:
            return
        seen_sids.add(sid)
        arenas.append(entry)
        for tok in (sid, entry["key"], entry["name"], *aliases):
            if isinstance(tok, str) and tok.strip():
                valid_tokens.add(tok.strip())
                valid_tokens.add(tok.strip().lower())
                valid_tokens.add(sid_key(tok.strip()))
                tron_map[tok.strip().lower()] = bool(entry["has_titantron"])
                tron_map[sid_key(tok.strip())] = bool(entry["has_titantron"])

    # 1. Stock WWF No Mercy arenas (0..9)
    for legacy_key, display, has_tron in S.STOCK_ARENAS:
        sid = legacy_key.replace(" ", "_")
        register({
            "sid": sid,
            "key": sid,
            "legacy_key": legacy_key,
            "name": display,
            "group": "WWF No Mercy Stock",
            "has_titantron": has_tron,
        }, aliases=(legacy_key,))

    # 2. Installed built-in ROM arenas (WCW/nWo Revenge & WWF WrestleMania 2000, choices 10..22)
    extras_bits = _installed_extras_bits(game_dir)
    roster_arena_sids = {sid_key(k) for k in r.arena_sids} | {sid_key(k) for k in r.arena_names}
    roster_arena_nums = set(r.arena_sids.values()) | set(r.arena_names.values())
    builtin_by_sid = {}
    for choice, sid, display, grp, need_bit, has_tron in S.BUILTIN_ADDED_ARENAS:
        builtin_by_sid[sid] = (choice, display, grp, has_tron)
        installed = bool(extras_bits & need_bit) or (sid in roster_arena_sids) or (choice in roster_arena_nums)
        if installed:
            register({
                "sid": sid,
                "key": sid,
                "name": display,
                "group": grp,
                "has_titantron": has_tron,
            }, aliases=(display.lower(), sid.replace("_", " ")))

    # 3. Any additional @ARENA: entries from stories/_roster.json not covered above (before folder scan)
    scanned = scanned_arenas if scanned_arenas is not None else scan_arenas(game_dir)[0]
    folder_sids = set()
    for a in scanned:
        if not a.get("name") or a.get("number") is None:
            continue
        aj, _ = read_json(os.path.join(P.game, *a["path"].split("/"), "arena.json"))
        raw_id = aj.get("id") if isinstance(aj, dict) and isinstance(aj.get("id"), str) and aj.get("id").strip() else a["folder"]
        sid = sid_key(raw_id) or sid_key(a["folder"]) or sid_key(a["name"])
        folder_sids.add(sid)
        folder_sids.add(sid_key(a["folder"]))
        folder_sids.add(sid_key(a["name"]))
        grp = a.get("category_label") or "Custom"
        if a.get("category") == "custom":
            fn = a["folder"].lower()
            if fn.startswith("aew_"):
                grp = "AEW Custom Pack"
            elif fn.startswith("ch64_"):
                grp = "Challenge 64 Pack"
            elif fn.startswith("ecw_"):
                grp = "ECW Custom Pack"
            elif fn.startswith("wcw_"):
                grp = "WCW Custom Pack"
            elif fn.startswith("wwf_") or fn.startswith("wwe_"):
                grp = "WWF / WWE Custom Pack"
        register({
            "sid": sid,
            "key": sid,
            "name": a["name"],
            "folder": a["folder"],
            "group": grp,
            "era": a.get("era", ""),
            "has_titantron": _arena_folder_has_titantron(sid, a["name"], aj),
        }, aliases=(a["folder"], a["name"], a["name"].lower()))

    # Catch any extra @ARENA: entries in _roster.json that didn't match a builtin or folder
    for a_name in sorted(r.arena_names):
        s = sid_key(a_name)
        if s in seen_sids or s in folder_sids:
            continue
        if s in builtin_by_sid:
            _, display, grp, has_tron = builtin_by_sid[s]
            register({"sid": s, "key": s, "name": display, "group": grp, "has_titantron": has_tron}, aliases=(a_name,))
        else:
            has_tron = not any(tok in s for tok in S.NO_TITANTRON_ARENA_TOKENS)
            register({"sid": s, "key": s, "name": a_name.upper(), "group": "Imported ROM Pack", "has_titantron": has_tron}, aliases=(a_name,))

    return arenas, valid_tokens, tron_map


# ---- JSON Schema: the keywords story.schema.json uses -----------------------------------------------------------------
_TYPES = {"object": dict, "array": list, "string": str, "boolean": bool, "null": type(None)}


def _is_type(v, t):
    if t == "integer":
        return is_int(v) or (isinstance(v, float) and v.is_integer())
    if t == "number":
        return isinstance(v, (int, float)) and not isinstance(v, bool)
    return isinstance(v, _TYPES.get(t, ()))


def _deref(schema, root):
    seen = 0
    while isinstance(schema, dict) and "$ref" in schema and seen < 32:
        ref = schema["$ref"]
        if not ref.startswith("#"):
            return {}
        node = root
        for part in ref[1:].strip("/").split("/"):
            if part:
                node = node[part.replace("~1", "/").replace("~0", "~")]
        schema, seen = node, seen + 1
    return schema


def schema_errors(value, schema, root=None, path="$", limit=200):
    """-> [(where in the document, message)]. Reads: $ref (within the file), type, enum, const, required, properties,
    additionalProperties, items, min/maxItems, min/maxLength, min/maxProperties, minimum, maximum, pattern, oneOf, anyOf,
    allOf, not, if / then / else. Annotations (description, examples, default, title) are passed over."""
    root = schema if root is None else root
    out = []

    def walk(v, s, p):
        if len(out) >= limit:
            return
        s = _deref(s, root)
        if s is True or s == {}:
            return
        if s is False:
            out.append((p, "isn't allowed here"))
            return
        if "type" in s:
            types = s["type"] if isinstance(s["type"], list) else [s["type"]]
            if not any(_is_type(v, t) for t in types):
                out.append((p, "must be %s" % " or ".join(("an " if t[0] in "aeio" else "a ") + t for t in types)))
                return
        if "enum" in s and not any(v == e and type(v) is type(e) for e in s["enum"]):
            shown = ", ".join(json.dumps(e) for e in s["enum"][:12]) + (" ..." if len(s["enum"]) > 12 else "")
            out.append((p, "%s isn't one of %s" % (json.dumps(v)[:60], shown)))
        if "const" in s and v != s["const"]:
            out.append((p, "must be %s" % json.dumps(s["const"])))
        if isinstance(v, str):
            if "maxLength" in s and len(v) > s["maxLength"]:
                out.append((p, "is %d characters: %d at most" % (len(v), s["maxLength"])))
            if "minLength" in s and len(v) < s["minLength"]:
                out.append((p, "is %d characters: %d at least" % (len(v), s["minLength"])))
            if "pattern" in s and not re.search(s["pattern"], v):
                out.append((p, "doesn't match %s" % s["pattern"]))
        if isinstance(v, (int, float)) and not isinstance(v, bool):
            if "minimum" in s and v < s["minimum"]:
                out.append((p, "%s is below %s" % (v, s["minimum"])))
            if "maximum" in s and v > s["maximum"]:
                out.append((p, "%s is above %s" % (v, s["maximum"])))
        if isinstance(v, list):
            if "maxItems" in s and len(v) > s["maxItems"]:
                out.append((p, "has %d entries: %d at most" % (len(v), s["maxItems"])))
            if "minItems" in s and len(v) < s["minItems"]:
                out.append((p, "has %d entries: %d at least" % (len(v), s["minItems"])))
            if "items" in s:
                for i, x in enumerate(v):
                    walk(x, s["items"], "%s[%d]" % (p, i))
        if isinstance(v, dict):
            for k in s.get("required", []):
                if k not in v:
                    out.append((p, 'needs "%s"' % k))
            if "maxProperties" in s and len(v) > s["maxProperties"]:
                out.append((p, "has %d keys: %d at most" % (len(v), s["maxProperties"])))
            if "minProperties" in s and len(v) < s["minProperties"]:
                out.append((p, "has %d keys: %d at least" % (len(v), s["minProperties"])))
            props = s.get("properties", {})
            for k, x in v.items():
                if k in props:
                    walk(x, props[k], "%s.%s" % (p, k))
                elif "additionalProperties" in s:
                    if s["additionalProperties"] is False:
                        out.append((p, '"%s" isn\'t a key that belongs here' % k))
                    else:
                        walk(x, s["additionalProperties"], "%s.%s" % (p, k))
        for key in ("oneOf", "anyOf"):
            if key in s:
                tries = [schema_errors(v, sub, root, p, 20) for sub in s[key]]
                good = sum(1 for t in tries if not t)
                if good == 0:
                    best = min(tries, key=len)
                    out.append((p, "fits none of the %d forms allowed here (closest: %s)" % (len(tries), "; ".join(
                        "%s %s" % (bp[len(p):] or "it", bm) for bp, bm in best[:2]))))
                elif key == "oneOf" and good > 1:
                    out.append((p, "fits %d of the forms allowed here: it must fit exactly one" % good))
        for sub in s.get("allOf", []):
            walk(v, sub, p)
        if "not" in s and not schema_errors(v, s["not"], root, p, 1):
            out.append((p, "isn't allowed here"))
        if "if" in s and isinstance(s["if"], (dict, bool)):
            branch = "then" if not schema_errors(v, s["if"], root, p, 1) else "else"
            if branch in s:
                walk(v, s[branch], p)
    walk(value, schema, path)
    return out[:limit]


# ---- stories: arcade_stories.cpp --------------------------------------------------------------------------------------
def load_story_schema(game_dir):
    P = GamePaths(game_dir)
    for path in (P.schema, os.path.join(DATA, "story.schema.json")):
        if os.path.isfile(path):
            j, why = read_json(path)
            if isinstance(j, dict):
                return j, (P.rel(path) if path == P.schema else "Roster Studio's own copy of story.schema.json")
    return None, None


def _unwrap_who(v):
    """Extract base wrestler/role ref + optional attire (1..4) from string, '#N', or object."""
    if isinstance(v, dict):
        if "who" in v:
            base, inner_att = _unwrap_who(v["who"])
            att = v.get("attire")
            if att is None and "costume" in v and is_int(v["costume"]):
                att = v["costume"] + 1
            return base, att if att is not None else inner_att
        att = v.get("attire")
        if att is None and "costume" in v and is_int(v["costume"]):
            att = v["costume"] + 1
        return v, att
    if isinstance(v, str) and "#" in v:
        base, tail = v.rsplit("#", 1)
        if base and tail.isdigit():
            return base, int(tail)
    return v, None


def story_refs(st):
    """Every place a story names a Superstar or a role -> [(where, value)]; and its arenas -> [(where, name)]."""
    refs, arenas = [], []
    one = lambda where, v: refs.append((where, v)) if v is not None else None

    def many(where, v):
        if isinstance(v, list):
            for i, x in enumerate(v):
                many("%s[%d]" % (where, i), x)
        else:
            one(where, v)

    def cast_list(where, lst):
        for i, c in enumerate(lst if isinstance(lst, list) else []):
            one("%s[%d]" % (where, i), c)

    def tron_refs(where, tv):
        if isinstance(tv, list):
            for i, item in enumerate(tv):
                one("%s[%d]" % (where, i), item)
        else:
            one(where, tv)

    def steps(where, lst):
        for i, s in enumerate(lst if isinstance(lst, list) else []):
            if not isinstance(s, dict):
                continue
            at = "%s[%d]" % (where, i)
            cast_list(at + ".cast", s.get("cast"))
            if "tron" in s:
                tron_refs(at + ".tron", s.get("tron"))
            for k in ("who", "with"):
                one(at + "." + k, s.get(k))
            many(at + ".on", s.get("on"))
            steps(at + ".then", s.get("then"))
            steps(at + ".else", s.get("else"))

    def scene(where, sc):
        if isinstance(sc, list):
            steps(where, sc)
        elif isinstance(sc, dict):
            cast_list(where + ".cast", sc.get("cast"))
            steps(where + ".steps", sc.get("steps"))

    for role, v in (st.get("cast") or {}).items() if isinstance(st.get("cast"), dict) else []:
        many("cast.%s" % role, v)
    nodes = st.get("nodes") if isinstance(st.get("nodes"), dict) else {}
    for name, d in nodes.items():
        if not isinstance(d, dict):
            continue
        at = "nodes.%s" % name
        scene(at + ".scene", d.get("scene"))
        m = d.get("match") if isinstance(d.get("match"), dict) else {}
        many(at + ".match.slots", m.get("slots"))
        many(at + ".match.teams", m.get("teams"))
        for i, r in enumerate(m.get("runins") if isinstance(m.get("runins"), list) else []):
            if isinstance(r, dict):
                one("%s.match.runins[%d].who" % (at, i), r.get("who"))
        for i, t in enumerate(m.get("script") if isinstance(m.get("script"), list) else []):
            if isinstance(t, dict):
                one("%s.match.script[%d].winner" % (at, i), t.get("winner"))
                one("%s.match.script[%d].loser" % (at, i), t.get("loser"))
        if isinstance(m.get("arena"), str):
            arenas.append((at + ".match.arena", m["arena"]))
        for i, b in enumerate(d.get("branches") if isinstance(d.get("branches"), list) else []):
            if isinstance(b, dict):
                scene("%s.branches[%d].scene" % (at, i), b.get("scene"))
    return refs, arenas


def story_graph(st):
    """The story's flow for the overview: nodes in file order, each branch's condition and where it goes."""
    nodes = st.get("nodes") if isinstance(st, dict) and isinstance(st.get("nodes"), dict) else {}
    order = list(nodes)
    start = st.get("start", order[0] if order else None) if isinstance(st, dict) else None
    out = []
    for name in order:
        d = nodes[name] if isinstance(nodes[name], dict) else {}
        m = d.get("match") if isinstance(d.get("match"), dict) else {}
        branches = []
        for b in d.get("branches") if isinstance(d.get("branches"), list) else []:
            if isinstance(b, dict):
                nxt = b.get("next", "end")
                branches.append({"if": b.get("if") if isinstance(b.get("if"), str) else "", "next": nxt if isinstance(nxt, str) else json.dumps(nxt)})
        scene = d.get("scene")
        steps_n = len(scene) if isinstance(scene, list) else len(scene.get("steps", [])) if isinstance(scene, dict) and isinstance(scene.get("steps"), list) else 0
        out.append({"id": name, "chapter": d.get("chapter") if isinstance(d.get("chapter"), str) else "",
                    "match": m.get("type", "single") if isinstance(m.get("type", "single"), str) else "?",
                    "title": m.get("title") if isinstance(m.get("title"), str) else "", "arena": m.get("arena") if isinstance(m.get("arena"), str) else "",
                    "show_opening": bool(d.get("show_opening")),
                    "pages": len(d["pages"]) if isinstance(d.get("pages"), list) else 0, "scene_steps": steps_n,
                    "has_scene": scene is not None, "branches": branches})
    reach, todo = set(), [start] if start in nodes else []
    while todo:
        n = todo.pop()
        if n in reach:
            continue
        reach.add(n)
        d = nodes[n] if isinstance(nodes[n], dict) else {}
        for b in d.get("branches") if isinstance(d.get("branches"), list) else []:
            if isinstance(b, dict) and b.get("next") in nodes:
                todo.append(b["next"])
    for n in out:
        n["reachable"] = n["id"] in reach
    return {"start": start, "nodes": out}


def _check_scene_compat(sc, where, arena_has_tron, add):
    steps = sc if isinstance(sc, list) else (sc.get("steps", []) if isinstance(sc, dict) else [])
    cur_place = sc.get("place") if isinstance(sc, dict) else None
    unique_actors = set()
    def note_actor(v):
        if v is None:
            return
        if isinstance(v, dict) and "who" in v:
            v = v["who"]
        if isinstance(v, str) and v and v != "-":
            unique_actors.add(v.lower())
        elif isinstance(v, dict) and isinstance(v.get("id"), str):
            unique_actors.add(v["id"].lower())
    def walk(lst, p, pl):
        for i, st in enumerate(lst if isinstance(lst, list) else []):
            if not isinstance(st, dict):
                continue
            sp = "%s[%d]" % (p, i)
            if "place" in st:
                pl = st["place"]
                cl = st.get("cast")
                if isinstance(cl, list):
                    if len(cl) > 8:
                        add("error", "compat", "%s.cast: a place shows 8 Superstars on screen at once at most (has %d)" % (sp, len(cl)))
                    for c in cl:
                        note_actor(c)
            for k in ("who", "with"):
                if k in st:
                    note_actor(st.get(k))
            if "on" in st:
                on_v = st.get("on")
                if isinstance(on_v, list):
                    for w in on_v:
                        note_actor(w)
                else:
                    note_actor(on_v)
            if "commentary" in st and pl != "ring":
                add("error", "compat", "%s.commentary: commentary is only valid when place is \"ring\" (current place: %s)" % (sp, json.dumps(pl)))
            if st.get("do") in ("entrance", "tag entrance") and pl != "stage":
                add("error", "compat", "%s.do: \"%s\" is only valid when place is \"stage\" (current place: %s)" % (sp, st.get("do"), json.dumps(pl)))
            if "tron" in st:
                tr = st.get("tron")
                for item in (tr if isinstance(tr, list) else [tr]):
                    note_actor(item)
                tm = st.get("tron_mode", "live")
                if tm not in ("live", "video", "stage"):
                    add("error", "compat", "%s.tron_mode: expected \"live\", \"video\", or \"stage\", got %s" % (sp, json.dumps(tm)))
                if pl not in ("ring", "stage", "entrance", "ramp"):
                    add("warning", "compat", "%s.tron: Titantron/stage callouts require place \"ring\" or \"stage\" (backstage shows dialogue bubble only)" % sp)
                elif tm == "live" and arena_has_tron is False:
                    add("warning", "compat", "%s.tron: chosen arena has no Titantron screen -- game will automatically fall back to Stage Callout" % sp)
            if "then" in st:
                walk(st["then"], sp + ".then", pl)
            if "else" in st:
                walk(st["else"], sp + ".else", pl)
    walk(steps, where, cur_place)
    if len(unique_actors) > 32:
        add("error", "compat", "%s: a scene names 32 Superstars at most (has %d)" % (where, len(unique_actors)))


def check_story(st, known=None, schema=None, arena_names=None, strict_refs=True, arena_tron_map=None, allow_substitutions=False):
    """-> [(severity, code, message)]: mirrors arcade_stories.cpp check() & Pack, validates match/scene
    compatibility, completion paths, and separates fatal errors from recoverable roster/arena substitutions."""
    out = []
    add = lambda sev, code, msg: out.append((sev, code, msg))
    if not isinstance(st, dict):
        return [("error", "compiler", "not a story (a JSON object)")]
    nodes = st.get("nodes")
    if "nodes" not in st:
        add("error", "compiler", 'no "nodes"')
    elif not isinstance(nodes, dict):
        add("error", "compiler", '"nodes" isn\'t an object')
    ch = st.get("championship", "world")
    if not isinstance(ch, str) or ch.lower() not in S.STORY_BELTS:
        add("error", "compiler", "championship %s: one of %s" % (json.dumps(ch), ", ".join(sorted(S.STORY_BELTS))))
    types_ok = set()
    if isinstance(nodes, dict):
        if not nodes:
            add("error", "compiler", "no nodes")
        has_any_completion = False
        for name, d in nodes.items():
            np = "$.nodes.%s" % name
            if not isinstance(d, dict) or "match" not in d:
                add("error", "compiler", "node %s has no match" % json.dumps(name))
                continue
            branches = d.get("branches") if isinstance(d.get("branches"), list) else []
            if not branches:
                has_any_completion = True  # implicit default branch goes to "end"
            for bi, b in enumerate(branches):
                if not isinstance(b, dict):
                    add("error", "compiler", "%s.branches[%d]: expected an object" % (np, bi))
                    continue
                nx = b.get("next", "end")
                if nx in ("end", "gameover"):
                    has_any_completion = True
                elif not (isinstance(nx, str) and nx in nodes):
                    add("error", "compiler", "node %s: a branch goes to %s, which isn't a node (%s.branches[%d].next)" % (json.dumps(name), json.dumps(nx), np, bi))
            # Validate requirement {name} interpolation rule (matches arcade_stories.cpp)
            req_s = d.get("requirement")
            if isinstance(req_s, str) and ("{" in req_s and "}" in req_s):
                has_pages = isinstance(d.get("pages"), list) and len(d["pages"]) > 0
                has_scene = d.get("scene") is not None
                if not has_pages and not has_scene:
                    add("error", "compiler", "%s.requirement: a requirement that names Superstars ({...}) needs non-empty \"pages\" or a \"scene\" before the match" % np)
            # Show opening validation
            if "show_opening" in d:
                so = d["show_opening"]
                if isinstance(so, dict):
                    wh = so.get("when", "scene")
                    if wh not in ("scene", "match", "start", "night", "entrances"):
                        add("error", "compat", "%s.show_opening.when: expected \"scene\" or \"match\", got %s" % (np, json.dumps(wh)))
                elif not isinstance(so, bool):
                    add("error", "compiler", "%s.show_opening: expected boolean or object" % np)
            m = d["match"] if isinstance(d["match"], dict) else None
            if m is None:
                add("error", "compiler", "%s.match: expected an object" % np)
                continue
            mp = np + ".match"
            t = m.get("type", "single")
            if not isinstance(t, str) or t not in S.STORY_MATCH_TYPES:
                add("error", "compiler", "%s.type: unknown match type %s (expected one of: %s)" % (mp, json.dumps(t), ", ".join(S.STORY_MATCH_TYPES_AUTHOR)))
                continue
            types_ok.add(mp + ".type")
            meta = S.STORY_MATCH_META.get(t, {})
            if "slots" in m and "teams" in m:
                add("error", "compat", "%s: specify either \"slots\" or \"teams\", never both" % mp)
            # Validate rules compatibility
            if "rules" in m:
                rv = m["rules"]
                valid_rules = S.STORY_MATCH_RULES.get(t, ["normal"])
                if not isinstance(rv, str) or rv.lower() not in valid_rules:
                    add("error", "compat", "%s.rules: %s is not valid for match type %s (expected: %s)" % (mp, json.dumps(rv), t, ", ".join(valid_rules)))
            # Validate location / backstage compatibility
            loc = m.get("location", "ring")
            if isinstance(loc, str) and loc.lower() not in S.STORY_LOCATIONS:
                add("error", "compat", "%s.location: %s is invalid (expected: %s)" % (mp, json.dumps(loc), ", ".join(S.STORY_LOCATIONS)))
            elif isinstance(loc, str) and loc.lower() != "ring" and not meta.get("backstage", False):
                add("error", "compat", "%s.location: backstage location %s is not supported for %s matches (ring only)" % (mp, json.dumps(loc), t))
            # Validate teams shape
            if "teams" in m:
                tm = m["teams"]
                if not isinstance(tm, list) or not all(isinstance(x, list) for x in tm):
                    add("error", "compiler", "%s.teams: expected a list of team lists" % mp)
                else:
                    sh = [len(x) for x in tm]
                    valid_shapes = ([1, 1], [2, 2], [3, 3], [4, 4], [5, 5], [1, 2], [2, 1], [1, 1, 1], [1, 1, 1, 1])
                    if sh not in valid_shapes:
                        add("error", "compat", "%s.teams: shape %s is unsupported (expected 1v1, 2v2, 3v3, 4v4, 5v5, 1v2, 2v1, 1v1v1, or 1v1v1v1)" % (mp, sh))
                    elif meta.get("teams") and sh not in meta["teams"]:
                        add("error", "compat", "%s.teams: shape %s does not match match type %s (expected %s)" % (mp, sh, t, meta["teams"]))
            # Validate slots count & per-slot controls/attires
            if "slots" in m:
                sl = m["slots"]
                if not isinstance(sl, list):
                    add("error", "compiler", "%s.slots: expected an array" % mp)
                else:
                    if meta.get("fixed") and not m.get("runins") and len(sl) != meta["min_slots"]:
                        # Only enforce strict slot count when slots is explicitly larger/smaller than fixed match count and not a 1-slot shorthand test
                        if len(sl) < 2 or (t != "single" and len(sl) != meta["min_slots"]) or (t == "single" and len(sl) > 2 and "type" in m):
                            add("error", "compat", "%s.slots: %s match requires exactly %d slots (got %d)" % (mp, t, meta["min_slots"], len(sl)))
                    elif not meta.get("fixed") and not (2 <= len(sl) <= meta.get("max_slots", 32)):
                        add("error", "compat", "%s.slots: %s match takes 2 to %d slots (got %d)" % (mp, t, meta.get("max_slots", 32), len(sl)))
                    for si, item in enumerate(sl):
                        if isinstance(item, dict) and "control" in item:
                            cv = item["control"]
                            if not isinstance(cv, str) or cv.lower() not in ("player", "p1", "p2", "p3", "p4", "cpu", "ai"):
                                add("error", "compat", "%s.slots[%d].control: invalid control %s (expected player, p1..p4, or cpu)" % (mp, si, json.dumps(cv)))
            # Validate runins
            if m.get("runins"):
                ri = m["runins"]
                max_ri = meta.get("runins", 0)
                if not isinstance(ri, list):
                    add("error", "compiler", "%s.runins: expected an array" % mp)
                elif max_ri == 0:
                    add("error", "compat", "%s.runins: run-ins are only supported in single (up to 2) and handicap (1) matches, not %s" % (mp, t))
                elif len(ri) > max_ri:
                    add("error", "compat", "%s.runins: %s matches support at most %d run-in(s) (got %d)" % (mp, t, max_ri, len(ri)))
                else:
                    sides = set()
                    for ridx, r in enumerate(ri):
                        if not isinstance(r, dict) or "who" not in r:
                            add("error", "compiler", "%s.runins[%d]: requires {\"who\": ...}" % (mp, ridx))
                            continue
                        side = r.get("helps", "opponents")
                        if side not in ("player", "opponents"):
                            add("error", "compat", "%s.runins[%d].helps: expected \"player\" or \"opponents\"" % (mp, ridx))
                        elif t == "handicap" and side != "opponents":
                            add("error", "compat", "%s.runins[%d].helps: handicap run-in must help \"opponents\"" % (mp, ridx))
                        elif side in sides:
                            add("error", "compat", "%s.runins[%d]: duplicate run-in for side %s (max 1 per side)" % (mp, ridx, side))
                        sides.add(side)
            # Validate Rumble / Battle Royal options
            if t in ("rumble", "battle_royal"):
                ro = m.get("rumble_order", "fixed")
                if ro not in ("fixed", "random"):
                    add("error", "compat", "%s.rumble_order: expected \"fixed\" or \"random\", got %s" % (mp, json.dumps(ro)))
                ent = m.get("entrants", max(4, len(m.get("slots", []))) if isinstance(m.get("slots"), list) else 10)
                if not is_int(ent) or not (4 <= ent <= 30):
                    add("error", "compat", "%s.entrants: expected integer 4..30 (got %s)" % (mp, json.dumps(ent)))
                    ent = 10
                if "player_entry" in m:
                    pe = m["player_entry"]
                    if not is_int(pe) or not (1 <= pe <= ent):
                        add("error", "compat", "%s.player_entry: expected integer 1..%d (got %s)" % (mp, ent, json.dumps(pe)))
                if "in_ring" in m:
                    ir = m["in_ring"]
                    if not is_int(ir) or not (4 <= ir <= min(ent, 30)):
                        add("error", "compat", "%s.in_ring: expected integer 4..%d (got %s)" % (mp, min(ent, 30), json.dumps(ir)))
            # Scene compatibility & arena Titantron awareness
            a_key = m.get("arena", "raw is war")
            a_has_tron = arena_tron_map.get(a_key.lower()) if (arena_tron_map and isinstance(a_key, str)) else None
            if "scene" in d:
                _check_scene_compat(d["scene"], np + ".scene", a_has_tron, add)
            for bi, b in enumerate(branches):
                if isinstance(b, dict) and "scene" in b:
                    _check_scene_compat(b["scene"], "%s.branches[%d].scene" % (np, bi), a_has_tron, add)
        if nodes and not has_any_completion:
            add("warning", "flow", "$.nodes: no branch leads to \"end\" or \"gameover\" -- story may loop indefinitely")
        if nodes and "start" in st and not (isinstance(st["start"], str) and st["start"] in nodes):
            add("error", "compiler", "start %s isn't a node" % json.dumps(st["start"]))
    menu = st.get("menu", "Custom Story")
    if not isinstance(menu, str):
        add("error", "compiler", "menu %s isn't a string" % json.dumps(menu))
    elif len(menu) > S.STORY_MENU_MAX:
        add("error", "compiler", "menu %s: 24 letters at most" % json.dumps(menu))
    if schema:
        for where, msg in schema_errors(st, schema):
            if where in types_ok and "isn't one of" in msg:
                add("warning", "schema", "%s: %s -- the game's compiler does know this match type; the schema file is older" % (where, msg))
            else:
                add("error", "schema", "%s: %s" % (where, msg))
    if known is not None:
        roles = set(S.STORY_BASE_ROLES) | (set(st["cast"]) if isinstance(st.get("cast"), dict) else set())
        refs, arenas = story_refs(st)
        said = set()
        for where, raw_v in refs:
            v, att = _unwrap_who(raw_v)
            if att is not None and (not is_int(att) or not (1 <= att <= 4)):
                add("warning", "substitution", "%s: attire %s is out of range 1..4 (runtime clamps safely to attire 1)" % (where, json.dumps(att)))
            key = json.dumps(v, sort_keys=True)
            if isinstance(v, dict):
                ok = bool(known.who(v))
            elif isinstance(v, str):
                ok = v in ("", "-") or v in roles or bool(known.lookup(v))
            else:
                ok = False
            if where.startswith("cast.") and isinstance(v, str) and v in roles and v not in S.STORY_BASE_ROLES and "[" in where:
                add("error", "reference", "%s: cast fallback list must contain Superstars, not role %s" % (where, json.dumps(v)))
                continue
            if not ok and key not in said:
                said.add(key)
                if allow_substitutions and isinstance(v, (str, dict)):
                    add("warning", "substitution", "%s: unknown Superstar or role %s -- runtime will substitute next available wrestler in roster order" % (where, json.dumps(v)))
                else:
                    sev = "error" if strict_refs else "warning"
                    add(sev, "reference", "%s: unknown Superstar or role %s" % (where, json.dumps(v)))
        if arena_names:
            low = {a.lower() for a in arena_names} | {sid_key(a) for a in arena_names}
            for where, name in arenas:
                if name.lower() not in low and sid_key(name) not in low:
                    add("error", "arena", "%s: arena %s was not found among installed arenas (check the Arena Catalog for valid canonical IDs or install the required arena pack)" % (where, json.dumps(name)))
        if isinstance(nodes, dict) and nodes:
            g = story_graph(st)
            lost = [n["id"] for n in g["nodes"] if not n["reachable"]]
            if lost and g["start"] in nodes:
                add("info", "flow", "no branch leads to %s from start (%s)" % (", ".join(lost[:8]) + (" ..." if len(lost) > 8 else ""), g["start"]))
    return out


def validate_story_import(raw_text, game_dir):
    """Validate external story JSON text against the live installed catalog without modifying any file on disk."""
    try:
        data = parse_json(raw_text)
    except ValueError as e:
        return {
            "ok": False, "can_play_with_substitutions": False, "data": None, "graph": None,
            "errors": [{"severity": "error", "code": "json", "message": "Invalid JSON syntax: %s" % e}],
            "substitutions": [], "warnings": [], "info": [],
        }
    r = Roster(game_dir)
    schema, _ = load_story_schema(game_dir)
    _, arena_names, arena_tron_map = installed_arenas_catalog(game_dir, roster=r)
    raw_issues = check_story(data, r, schema, arena_names, True, arena_tron_map, allow_substitutions=True)
    errors, substitutions, warnings, info = [], [], [], []
    for sev, code, msg in raw_issues:
        item = {"severity": sev, "code": code, "message": msg}
        if sev == "error":
            errors.append(item)
        elif code == "substitution":
            substitutions.append(item)
        elif sev == "warning":
            warnings.append(item)
        else:
            info.append(item)
    return {
        "ok": len(errors) == 0,
        "can_play_with_substitutions": len(errors) == 0 and len(substitutions) > 0,
        "data": data if isinstance(data, dict) else None,
        "graph": story_graph(data) if isinstance(data, dict) else None,
        "errors": errors,
        "substitutions": substitutions,
        "warnings": warnings,
        "info": info,
    }


def story_listed(name):
    """scan_folder: which files in stories\\ the Custom Story list takes"""
    low = name.lower()
    return low.endswith(".json") and not name.startswith(("test_", "_", ".")) and name != "story.schema.json"


def scan_stories(game_dir, roster=None, arenas=None):
    P = GamePaths(game_dir)
    roster = roster or Roster(game_dir)
    schema, schema_from = load_story_schema(game_dir)
    _, arena_names, arena_tron_map = installed_arenas_catalog(game_dir, roster=roster, scanned_arenas=arenas)
    strict = os.path.isfile(P.roster_json) and roster.roster_source == P.rel(P.roster_json)
    stories = []
    if os.path.isdir(P.stories):
        for name in sorted(os.listdir(P.stories)):
            path = os.path.join(P.stories, name)
            if not os.path.isfile(path) or not name.lower().endswith(".json") or name.startswith(("_", ".")) or name == "story.schema.json":
                continue
            s = {"path": P.rel(path), "file": name, "listed": story_listed(name), "issues": [], "title": "", "menu": "", "nodes": 0}
            st, why = read_json(path)
            if why:
                s["issues"].append(("error", "json", why))
            else:
                s["issues"] = check_story(st, roster, schema, arena_names, strict, arena_tron_map)
                if isinstance(st, dict):
                    s["title"] = st.get("title") if isinstance(st.get("title"), str) else ""
                    s["menu"] = st.get("menu", "Custom Story") if isinstance(st.get("menu", ""), str) else ""
                    s["championship"] = st.get("championship", "world")
                    s["nodes"] = len(st["nodes"]) if isinstance(st.get("nodes"), dict) else 0
            if not s["listed"]:
                s["issues"].append(("info", "listed", "the Custom Story list passes over files starting test_"))
            stories.append(s)
    return {"stories": stories, "schema_from": schema_from, "strict_refs": strict, "arena_names": sorted(arena_names)}


# ---- everything at once -----------------------------------------------------------------------------------------------
def source_games(roster):
    games = {}
    for e in roster.entries:
        j = e.get("json")
        g = j["source"].get("game") if e["number"] and isinstance(j, dict) and isinstance(j.get("source"), dict) else None
        if isinstance(g, str) and e["status"] != "stock":
            games.setdefault(g, []).append(e["number"])
    return games


def diagnostics(game_dir):
    """Every check on a game folder -> {"issues": [{severity, area, code, where, message}], "counts": {...}}."""
    P = GamePaths(game_dir)
    issues = []
    put = lambda sev, area, code, where, msg: issues.append({"severity": sev, "area": area, "code": code, "where": where, "message": msg})
    roster = Roster(game_dir)
    for sev, code, where, msg in roster.issues:
        put(sev, "wrestlers", code, where, msg)
    by_number = {}
    for e in roster.entries:
        for sev, code, msg in e["issues"]:
            put(sev, "wrestlers", code, e["path"], msg)
        if e["number"]:
            by_number.setdefault(e["number"], []).append(e["path"])
    if not os.path.isdir(P.wrestlers):
        put("warning", "wrestlers", "folder", "wrestlers", "there is no wrestlers folder in this game folder")
    rep = check_families(P.wrestlers, roster) if os.path.isdir(P.wrestlers) else FamilyReport()
    for f, errs, warns in rep.files:
        where = "wrestlers/" + f.replace("\\", "/")
        if where.endswith(OVERRIDE_FILE):
            continue
        for m in errs:
            put("error", "families", "families", where, m)
        for m in warns:
            put("warning", "families", "families", where, m)
    for n in rep.notes:
        put("info", "families", "families", "wrestlers", n)
    if os.path.isfile(P.pages):
        j, why = read_json(P.pages)
        if why:
            put("error", "pages", "json", P.rel(P.pages), why + ": the game's own pages are used")
        else:
            for sev, msg in check_pages(j, roster, source_games(roster))[0]:
                put(sev, "pages", "pages", P.rel(P.pages), msg)
    for path, check, area in ((P.groups, lambda j: check_groups(j, roster), "groups"), (P.ids, check_roster_ids, "groups")):
        if os.path.isfile(path):
            j, why = read_json(path)
            for sev, msg in ([("error", why)] if why else check(j)):
                put(sev, area, area, P.rel(path), msg)
    arenas, arena_issues = scan_arenas(game_dir)
    for sev, code, where, msg in arena_issues:
        put(sev, "arenas", code, where, msg)
    stories = scan_stories(game_dir, roster, arenas)
    for s in stories["stories"]:
        for sev, code, msg in s["issues"]:
            put(sev, "stories", code, s["path"], msg)
    counts = {sev: sum(1 for i in issues if i["severity"] == sev) for sev in ("error", "warning", "info")}
    counts.update(wrestlers=sum(1 for e in roster.entries if e["number"]), skipped=sum(1 for e in roster.entries if not e["number"]),
                  arenas=len(arenas), stories=len(stories["stories"]), families=len(rep.families))
    return {"issues": issues, "counts": counts, "roster": roster, "families": rep, "arenas": arenas, "stories": stories}
