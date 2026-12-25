"""The WCW vs. nWo: World Tour handler (worldtour, 2026-12-01): where World Tour keeps its wrestlers, and how one becomes a
standard wrestler folder -- the Revenge handler's way (../revenge), since World Tour's engine is Revenge's elder: the same file
table scheme, the same mesh and picture formats, the same parts 1-19 and joins. Shared AKI work is in ../aki; the C++ twin is
the exe importer's ri_wtimport.cpp.

Inputs, all made from the player's own ROMs:
  - the World Tour ROM: its roster records (../aki/roster97.py), its costume lists and size table (below), its files;
  - per costume, the model World Tour's own code builds (tools/romimport/wtmodels.py: no capture, no load map);
  - the No Mercy ROM's files (No Mercy's hands: ../aki/skintone.py nm_hands), as for Revenge's men.

His name: the record's text in Revenge's marks (<> the short name's letters, {} put in the short name only), its two JIS
marks as the ASCII ones. His string ID: the name's slug with "_wt" (World Tour's men are their own wrestlers beside the same
men from other games -- source-game separation -- so the ID says the game, the way WrestleMania 2000's "_wm2000" does, for
every man: an ID never changes with the ROMs a player has); two records of the game with the same slug (World Tour's two
Stings: WCW's and the nWo's) -- the later in the roster's order takes its group's name first.

His size: World Tour scales a man's whole model by a class in his costume's record (bits 12-14 of its first half-word;
0x8000B8B0 reads it, the table 0x8002E5B0 holds the floats: 1.00, 0.98, 1.02, 1.04, 1.03), as Revenge does by its body word."""
import json, os, re, struct

GAME = "worldtour"
SOURCE = "WCW vs. nWo: World Tour"
SID_TAG = "wt"
# World Tour's groups (the roster record's group byte; the select screen's federations): names only, for the ID rule above
GROUPS = {0: "nWo", 1: "WCW", 2: "DOA", 3: "IU", 4: "Joe Bruiser", 5: "Black Widow"}
# World Tour's women: its group 5, Black Widow alone (its hidden woman; her model is a woman's) -- the group, as Revenge's handler
# takes its valets by its group 9: she gets No Mercy's women's hands (Revenge's build_model woman)
WOMEN_GROUPS = (5,)
COSTUMES = 0x80032B40         # a pointer per group to its rows' costume lists (0x8000B950: his count, the null-ended list)
SCALES, N_SCALES = 0x8002E5B0, 5
MAIN_ROM, MAIN_RAM = 0x1000, 0x80000400


def decode(b):
    """the record's text -> str: latin-1, with the JIS row-1 marks World Tour writes for ' and \""""
    return b.replace(b"\xa1\xc7", b"'").replace(b"\xa1\xc9", b'"').decode("latin1")


def names(full):
    """Revenge's marks (handlers.revenge.game.roster): -> (name, short)"""
    name = re.sub(r"\{[^}]*\}", "", full).replace("<", "").replace(">", "").strip()
    short = "".join(a or b for a, b in re.findall(r"<([^>]*)>|\{([^}]*)\}", full)).strip() or name
    return name, short


def slug(name):
    return re.sub(r"[^a-z0-9]+", "_", name.lower()).strip("_")


def roster(rom):
    """every World Tour wrestler in the roster's order: number, group, row, code (group << 8 | row: the model build's), class
    (5 / 6: the record's), name, short, height (inches over 5'0"), weight (lbs - 100), sid, costumes (each costume's record
    half-word), scale class and scale (his first costume's)"""
    from ..aki import roster97
    seg = roster97.main_segment(rom, GAME)
    r32 = lambda a: struct.unpack_from(">I", seg, a - MAIN_RAM)[0]
    r16 = lambda a: struct.unpack_from(">H", seg, a - MAIN_RAM)[0]
    scales = struct.unpack_from(">%df" % N_SCALES, seg, SCALES - MAIN_RAM)
    out, seen = [], set()
    for number, group, row, code, cls, word, name, profile, height, weight in roster97.records(rom, GAME):
        nm, short = names(decode(name))
        h = re.match(r"(\d+)'(\d+)", decode(height))
        w = re.match(r"(\d+)", decode(weight))
        hv = (int(h.group(1)) - 5) * 12 + int(h.group(2)) if h else None
        wv = int(w.group(1)) - 100 if w else None
        if hv is not None and not 0 <= hv <= 255: hv = None
        if wv is not None and wv < 0: wv = None
        lst = r32(r32(COSTUMES + 4 * group) + 4 * (row - 1))
        cost = []
        while r32(lst + 4 * len(cost)): cost.append(r16(r32(lst + 4 * len(cost))))
        sc = (cost[0] & 0x7000) >> 12
        sid = slug(nm) + "_" + SID_TAG
        if sid in seen: sid = slug(GROUPS[group]) + "_" + sid
        seen.add(sid)
        out.append(dict(number=number, group=group, row=row, code=group << 8 | row, cls=cls, woman=group in WOMEN_GROUPS,
                        name=nm, short=short,
                        height=hv, weight=wv, sid=sid, costumes=cost, scale_class=sc,
                        scale=round(scales[sc], 4) if sc < N_SCALES else None))
    return out


def lines(rom):
    """the roster as text lines (the twin's form, ri_cli wtroster): one a man, tab-separated"""
    f = lambda v: "-" if v is None else str(v)
    return ["\t".join([e["sid"], str(e["number"]), str(e["group"]), str(e["row"]), "0x%03X" % e["code"], str(e["cls"]),
                       "1" if e["woman"] else "0", e["name"], e["short"], f(e["height"]), f(e["weight"]),
                       ",".join("%04X" % c for c in e["costumes"]), str(e["scale_class"]), "%.4f" % e["scale"]])
            for e in roster(rom)]


# ---- his model: World Tour's own build per costume, made a No Mercy model the Revenge way ------------------------------------
# World Tour's parts 1-20 are Revenge's (the same places, joins and formats): Revenge's build_model takes them as they are, with
# World Tour's mesh files. The soles (21 / 22) are World Tour's own parts, each riding its foot rigidly (the only child of node
# 8 / 15, an identity local matrix, never posed: its 0x8000A5C4 poses bones 1-19 only, 0x8002D3C9): No Mercy has no part for
# them, so each goes INTO its foot -- one mesh, one picture (../aki/partmerge.py: the foot's and the sole's pictures side by
# side, 16 colours chosen over both; the owner's decision of 12-01, the slight colour loss accepted) -- as Revenge's own feet
# carry their soles.
BODY_PARTS = range(1, 21)
SOLES = ((8, 21), (15, 22))          # (foot, its sole)


def with_soles(g, files):
    """one costume's capture with each sole merged into its foot: {k: (mesh file or the merged mesh's bytes, picture, palette)}
    for parts 1-20"""
    from ..aki import partmerge as PM
    out = {k: v for k, v in g.items() if k in BODY_PARTS}
    for foot, sole in SOLES:
        if foot in g and sole in g:
            (fm, ft, fp), (sm, st, sp) = g[foot], g[sole]
            out[foot] = PM.merge(files(fm), ft, fp, files(sm), st, sp)
    return out


def build_model(sid, got, report, files, woman=False):
    """got: his four costumes' captures (wtmodels.capture); files: World Tour's files (roms.Roms().files) -> (descriptors,
    pool) as Revenge's men get them"""
    from ..revenge import game as RG
    fx = dict(key=sid, costumes=[dict(got=with_soles(g, files)) for g in got])
    return RG.build_model(fx, report, twin=False, woman=woman, meshes=files)


# ---- his folder's wrestler.json ------------------------------------------------------------------------------------------------
# His number: World Tour's own record number, from 0x0420 (0x0420-0x044A for its 43: tools/romimport ri_place's importer ranges
# reserve them), so a man keeps his number whatever other ROMs a player has. His string ID is the name everything refers to
# him by; the number only the game's own tables.
ID0 = 0x0420
MUSIC_SLOT = 64      # (the music slot every import has: its plain entrance lights; his theme files play over its song)
NM_WOMAN, NM_WOMAN_LOOKS, NM_WOMAN_HEIGHT, NM_WOMAN_WEIGHT = 15, 51, 36, 500
NM_NAMES = {0: "Skinny 1", 1: "Skinny 2", 2: "Medium 1", 3: "Medium 2", 4: "Thick 1", 5: "Thick 2", 6: "Fat 1", 7: "Fat 2",
            15: "a woman's"}
NM_BELT = [0, 0, 1, 1, 2, 2, 3, 4, 1, 5, 1, 0, 2, 6, 6, 7, 7, 8, 9, 9, 9, 10, 1, 1]   # 0x80048A48[body type] (revenge/body.py)
NM_HAND_CLASS = [0, 1, 1, 2, 3, 2, 4, 4, 4, 4, 4]                                     # 0x80047FE8[that]


def number_id(e):
    return "0x%04X" % (ID0 + e["number"] - 1)


def body_type(e):
    """his No Mercy body type (the looks' first field: his champion's belt mesh and his fingers' class -- revenge/body.py says
    why) -> (type, why). World Tour keeps no body frame; its record's class says which men are its light ones (6: its
    cruiserweights -- the select screen's cruiserweight list is theirs), so: a woman No Mercy's women's type; class 6 the
    small frame's types (Revenge's rule: Skinny 2 from 180 lbs); else the standard frames' weight steps"""
    lbs = e["weight"] + 100 if e["weight"] is not None else None
    if e["woman"]: return NM_WOMAN, "World Tour's group %d (%s): a woman -- No Mercy's women's type" % (e["group"], GROUPS[e["group"]])
    if e["cls"] == 6:
        if lbs is not None and lbs >= 180: return 1, "World Tour's class 6 (its light men), %d lbs: Skinny 2" % lbs
        return 0, "World Tour's class 6 (its light men)%s: Skinny 1" % ("" if lbs is None else ", %d lbs" % lbs)
    if lbs is None: return 3, "World Tour's class %d, no weight on his record: Medium 2 (the standard build)" % e["cls"]
    for top, t in ((230, 2), (265, 3), (275, 4)):
        if lbs < top: return t, "World Tour's class %d, %d lbs: %s" % (e["cls"], lbs, NM_NAMES[t])
    return 5, "World Tour's class %d, %d lbs: Thick 2" % (e["cls"], lbs)


def nm_size_for_scale(scale): return max(0, min(255, int(round((scale - 0.97) / 0.00047))))
def scale_of_size(size): return round(0.97 + size * 0.00047, 4)
def nm_scale(height):
    h = max(0, min(height, 35))
    return round(0.97 + (h * 255 // 36) * 0.00047, 4)


# No Mercy's own: the ordinal a man is based on (Revenge's rule: Kane from 300 lbs, else The Rock; a woman Stephanie McMahon),
# its number, and its four costumes' looks (ri_revimport.cpp base_looks: the appearance entries of file 1 as the 38 fields)
NM_MAIN_VRAM, NM_MAIN_ROM, NM_ROSTER_TABLE = 0x80000400, 0x1000, 0x80047124
APP_TO_LOOKS = [(0x00, 0x00), (0x01, 0x01), (0x02, 0x03), (0x03, 0x04), (0x04, 0x05), (0x05, 0x06), (0x06, 0x07), (0x07, 0x08),
                (0x08, 0x09), (0x09, 0x0A), (0x0A, 0x0B), (0x1C, 0x0C), (0x1D, 0x0F), (0x1E, 0x12), (0x1F, 0x13), (0x20, 0x15),
                (0x21, 0x18), (0x22, 0x1B), (0x0C, 0x1E), (0x0D, 0x1F), (0x11, 0x21), (0x12, 0x22), (0x13, 0x24), (0x14, 0x25),
                (0x0F, 0x27), (0x10, 0x28), (0x15, 0x2A), (0x16, 0x2B), (0x17, 0x2D), (0x18, 0x2E), (0x19, 0x30), (0x1A, 0x31),
                (0x1B, 0x32), (0x0E, 0x33), (0x23, 0x36), (0x24, 0x37), (0x0B, 0x39), (0x25, 0x3C)]


def _nm32(rom, a): return struct.unpack_from(">I", rom, a - NM_MAIN_VRAM + NM_MAIN_ROM)[0]
def _nm16(rom, a): return struct.unpack_from(">H", rom, a - NM_MAIN_VRAM + NM_MAIN_ROM)[0]


def nm_ordinal_id(nm_rom, o):
    return _nm16(nm_rom, _nm32(nm_rom, NM_ROSTER_TABLE + 16 * o))


def nm_base_looks(nm_rom, nm_files, o):
    app = nm_files(1)
    out = []
    for c in range(4):
        a = _nm16(nm_rom, _nm32(nm_rom, NM_ROSTER_TABLE + 16 * o + 4 * c) + 0xE)
        ent = app[a * 0x26:a * 0x26 + 0x26]
        row = []
        for off, ai in sorted((l, a_) for a_, l in APP_TO_LOOKS):
            v = ent[ai]
            if off == 3: v = {131: 129, 143: 130, 151: 131}.get(v, v)
            elif off == 6: v = {107: 0x80}.get(v, v)
            elif off == 0xF: v = {82: 0x80, 83: 0x81, 132: 0x82}.get(v, v)
            row.append(v)
        out.append(row)
    return out


# ---- his theme (themes.json: the order) -------------------------------------------------------------------------------------
def match_key(name):
    """the editor's match_key (aliases.json "rules") for an ASCII name: AKI marks, upper case, a quoted nickname, a leading
    THE, then letters and digits"""
    s = re.sub(r"\{[^}]*\}", "", name).replace("<", "").replace(">", "")
    s = "".join(c for c in s if " " <= c != "\x7f").upper().strip()
    if len(s) >= 2 and s[0] == s[-1] == '"' and s.count('"') == 2: s = s[1:-1]
    else: s = re.sub(r'"[^"]*"', " ", s)
    s = s.strip()
    if len(s) > 3 and s.startswith("THE") and not s[3].isalnum(): s = s[3:]
    return re.sub(r"[^A-Z0-9]", "", s)


REV_GROUPS, REV_GROUP_N, REV_BOOT_MAP = 0x8003A4F8, 11, "rev_boot"
def revenge_names(R):
    """WCW/nWo Revenge's roster as its boot builds it: [(full name, model code)] in its order (revenge/game.py roster's
    records, without the managers' groups 10 and up)"""
    import json as _json, images
    maps = os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))), "romimport", "loadmaps")
    r = images.build(_json.load(open(os.path.join(maps, REV_BOOT_MAP + ".json"))), R)
    r32 = lambda a: struct.unpack_from(">I", r, a & 0x7FFFFF)[0]
    r16 = lambda a: struct.unpack_from(">H", r, a & 0x7FFFFF)[0]
    out = []
    for g in range(REV_GROUP_N):
        p, n = r32(REV_GROUPS + 8 * g), r16(REV_GROUPS + 8 * g + 4)
        for i in range(n):
            rec = r32(p + 4 * i)
            code = r16(rec)
            if code >> 8 >= 10: continue
            a = r32(rec + 8) & 0x7FFFFF
            full = bytes(r[a:a + 40]).split(b"\0")[0].decode("latin1")
            out.append((names(full)[0], code))
    return out


_THEMES = None
def themes_data():
    global _THEMES
    if _THEMES is None: _THEMES = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "themes.json"), encoding="utf-8"))
    return _THEMES


def theme_plan(e, R, rev=None, have=()):
    """which theme his folder gets, by themes.json's order -> dict(kind: own / revenge / redux / nomercy, song, text: the
    folder's "source"."theme"); rev: revenge_names(R) when the Revenge ROM is there; have: theme files his folder holds"""
    T = themes_data()
    if have: return dict(kind="own", song=None, text="his own theme kept (%s)" % ", ".join(sorted(have)))
    if R.rom("revenge") is not None:
        want = T["revenge_same"].get(e["sid"]) or e["name"]
        same = [(n, c) for n, c in (rev or []) if match_key(n) == match_key(want)]
        if same:
            n, code = same[0]
            rx = R.rom("revenge_redux")
            if rx is not None:
                import reduxmusic
                song = reduxmusic.song_of(rx, n) if reduxmusic.of_name(n) else reduxmusic.song_for(rx, code)
                if song is not None:
                    return dict(kind="redux", song=song, text="Revenge Redux's song 0x%02X: the theme his WCW/nWo Revenge folder gets "
                                "with the Redux patch (he is Revenge's %s, its model code 0x%03X)" % (song, n, code))
            return dict(kind="revenge", song=0x214, text="Revenge's song 0x214: the theme his WCW/nWo Revenge folder gets (he is "
                        "Revenge's %s, its model code 0x%03X)" % (n, code))
        g = T["revenge_song_by_group"][str(e["group"])]
        song = int(g["song"], 16)
        return dict(kind="revenge", song=song, text="Revenge's song 0x%03X: World Tour's %s (no Revenge man of his) -- "
                    "themes.json" % (song, g["group"]))
    lr = T["last_resort"]
    from ..nomercy import game as N
    nm = R.rom("nomercy")
    o, slot = N.record_by_name(nm, R.files("nomercy"), lr["no_mercy_record_name"], lr["costume"])
    song = struct.unpack_from(">h", nm, N.ENTRANCE - N.OVL_A_VRAM + N.OVL_A_ROM + 12 * slot)[0]
    return dict(kind="nomercy", song=song, text="No Mercy's song %d, the song alone (his entrance lights his own music "
                "slot's): the one its record %s (ordinal %d, music slot %d) plays -- there is no WCW/nWo Revenge ROM"
                % (song, lr["no_mercy_record_name"], o, slot))


ABOUT = ("%s from WCW vs. nWo: World Tour, made from the player's ROM: the model as World Tour's own code builds it (its model "
         "code 0x%03X), the name, size and record from the ROM, the photo rendered from the model, the theme by the importer's "
         "rule (\"source\".\"theme\"). Edit freely: wrestler.override.json keeps a player's changes.")
HW_WOMAN_WHY = ("World Tour's record: %s, %d lbs -- as every imported woman, No Mercy's own women's codes, height %d and weight "
                "%d (the select screen's text for a woman and the engine's woman's weight class)")
MUSIC_WHY = ("music slot 64, every import's: its plain entrance lights; his theme files play over its song (World Tour has no "
             "entrance themes)")
MOVES_WHY = ("his moves (\"moveset\" and moves.json): his own World Tour moves, made from the ROM by the importer's rules -- "
             "tools/romimport/wtmoves.py; moves.json's \"about\" says slot by slot where each comes from")
CLASS_FROM = {"wrestler": "World Tour's own wrestlers' groups (its model codes 0x0xx-0x4xx)",
              "woman": "World Tour's group 5 (its model code 0x501): its woman"}


def wrestler_json(e, R, theme_text, moveset=None):
    """his wrestler.json (key for key in the order the folder has them; ri_wtimport.cpp wt_wrestler_json is its twin);
    moveset: his packed moveset, hex (tools/romimport/wtmoves.py), or None"""
    import rr_model
    nm, nmf = R.rom("nomercy"), R.files("nomercy")
    body, why = body_type(e)
    woman = body == NM_WOMAN
    ref = NM_WOMAN_LOOKS if woman else 4 if (e["weight"] or 0) >= 200 else 1
    lbs = e["weight"] + 100 if e["weight"] is not None else None
    size = nm_size_for_scale(e["scale"])
    w = {}
    w["about"] = ABOUT % (e["name"], e["code"])
    w["id"] = number_id(e)
    w["string_id"] = e["sid"]
    w["name"] = e["name"].upper()[:20]
    w["short_name"] = e["short"].upper()[:10]
    w["nick"] = None
    if woman: w["height"], w["weight"] = NM_WOMAN_HEIGHT, NM_WOMAN_WEIGHT
    else:
        if e["height"] is not None: w["height"] = e["height"]
        if e["weight"] is not None: w["weight"] = e["weight"]
    w["based_on"] = "0x%04X" % nm_ordinal_id(nm, ref)
    s = {}
    s["game"] = SOURCE
    s["handler"] = "worldtour"
    s["record"] = e["number"]
    s["group"] = GROUPS[e["group"]]
    s["code"] = "0x%03X" % e["code"]
    s["class"] = e["cls"]
    s["costumes"] = ["0x%04X" % c for c in e["costumes"]]
    b = {}
    b["scale_class"] = e["scale_class"]; b["scale"] = e["scale"]
    belt = NM_BELT[body]
    b["nm_body_type"] = body; b["nm_name"] = NM_NAMES[body]; b["why"] = why; b["nm_belt"] = belt; b["nm_hand_class"] = NM_HAND_CLASS[belt]
    b["nm_height_scale"] = nm_scale(e["height"]) if e["height"] is not None else None
    b["nm_size"] = size; b["nm_size_scale"] = scale_of_size(size)
    s["body"] = b
    if woman:
        s["looks_from"] = "No Mercy's ordinal %d (a woman: type 15)" % NM_WOMAN_LOOKS
        s["height_from"] = HW_WOMAN_WHY % ("%d'%d\"" % (5 + e["height"] // 12, e["height"] % 12) if e["height"] is not None else "no height",
                                           lbs or 0, NM_WOMAN_HEIGHT, NM_WOMAN_WEIGHT)
    s["model"] = "World Tour's own model build (its 0x8000C854), run from the ROM: tools/romimport/wtmodels.py"
    s["photo"] = rr_model.PHOTO_HOW
    s["theme"] = theme_text
    s["music"] = MUSIC_WHY
    if moveset is not None: s["moves"] = MOVES_WHY
    w["source"] = s
    looks = []
    for l in nm_base_looks(nm, nmf, ref): looks.append([body] + l[1:])
    w["looks"] = looks
    w["size"] = size
    if moveset is not None: w["moveset"] = moveset
    w["model"] = "model/model.json"
    w["music"] = MUSIC_SLOT
    c = "woman" if woman else "wrestler"
    w["class"] = c
    w["class_from"] = CLASS_FROM[c]
    return w
