"""The Virtual Pro Wrestling 64 handler (2026-12-03): where Virtual Pro Wrestling 64 (Japan, NVPJ, 99 wrestlers) keeps its
wrestlers, and how one becomes a standard wrestler folder -- sharing AKI's 1997 engine with the World Tour handler (../worldtour),
its model steps with ../revenge, and its soles merge with ../aki/partmerge.py. The C++ twin is exe src/romimport/ri_wtimport.cpp.

Inputs, all made from the player's own ROMs:
  - the Virtual Pro Wrestling 64 ROM: its roster records (../aki/roster97.py), its body/scale table (0x8002F448 / 0x8002F194),
    its files;
  - per costume (0-3), the model VPW64's own code builds (tools/romimport/wtmodels.py vpw64_load: no capture, no load map);
  - the No Mercy ROM's files (No Mercy's hands: ../aki/skintone.py nm_hands).

Names: decoded from EUC-JP, pure Japanese kana romanized in modified Hepburn with short long vowels (o/u, never ou/uu or
macrons) and <surname> given swapped to Given Surname; foreign, licensed WCW/nWo, and katakana names come from aliases.json
(keyed by model code; data only, no game bytes). Every wrestler gets a unique <slug>_vpw64 string ID."""
import json, os, re, struct
from ..worldtour import game as WT

GAME = "vpw64"
SOURCE = "Virtual Pro Wrestling 64"
SID_TAG = "vpw64"
# VPW64's 9 select-screen federations (first-appearance group index in 0x80048C9C; groups 9-10 repeat cruiserweights)
GROUPS = {
    0: "WCW", 1: "nWo", 2: "New Japan", 3: "All Japan", 4: "Shoot Style",
    5: "Indies", 6: "Michinoku", 7: "Legends", 8: "Extra",
}
GROUP_TABLE = 0x80048C9C
HWORD_TABLE = 0x8002F448      # a pointer per internal group (0-8) to u16 per row: scale class (bits 12-14) & body id (bits 0-6)
SCALES, N_SCALES = 0x8002F194, 5
WOMAN_BODY = 0x2A             # hword & 0x7F == 0x2A -> woman (ONLY 0x610 Pretty Tomoko)
MAIN_ROM, MAIN_RAM = 0x1000, 0x80000400

# EUC-JP kana-to-Latin modified Hepburn tables (short long vowels: ou/oo -> o, uu -> u)
_DIGR = {
    "きゃ": "kya", "きゅ": "kyu", "きょ": "kyo", "しゃ": "sha", "しゅ": "shu", "しょ": "sho",
    "ちゃ": "cha", "ちゅ": "chu", "ちょ": "cho", "にゃ": "nya", "にゅ": "nyu", "にょ": "nyo",
    "ひゃ": "hya", "ひゅ": "hyu", "ひょ": "hyo", "みゃ": "mya", "みゅ": "myu", "みょ": "myo",
    "りゃ": "rya", "りゅ": "ryu", "りょ": "ryo", "ぎゃ": "gya", "ぎゅ": "gyu", "ぎょ": "gyo",
    "じゃ": "ja",  "じゅ": "ju",  "じょ": "jo",  "びゃ": "bya", "びゅ": "byu", "びょ": "byo",
    "ぴゃ": "pya", "ぴゅ": "pyu", "ぴょ": "pyo",
}
_MONO = {
    "あ": "a",  "い": "i",   "う": "u",   "え": "e",  "お": "o",
    "か": "ka", "き": "ki",  "く": "ku",  "け": "ke", "こ": "ko",
    "さ": "sa", "し": "shi", "す": "su",  "せ": "se", "そ": "so",
    "た": "ta", "ち": "chi", "つ": "tsu", "て": "te", "と": "to",
    "な": "na", "に": "ni",  "ぬ": "nu",  "ね": "ne", "の": "no",
    "は": "ha", "ひ": "hi",  "ふ": "fu",  "へ": "he", "ほ": "ho",
    "ま": "ma", "み": "mi",  "む": "mu",  "め": "me", "も": "mo",
    "や": "ya", "ゆ": "yu",  "よ": "yo",
    "ら": "ra", "り": "ri",  "る": "ru",  "れ": "re", "ろ": "ro",
    "わ": "wa", "ゐ": "i",   "ゑ": "e",   "を": "o",  "ん": "n",
    "が": "ga", "ぎ": "gi",  "ぐ": "gu",  "げ": "ge", "ご": "go",
    "ざ": "za", "じ": "ji",  "ず": "zu",  "ぜ": "ze", "ぞ": "zo",
    "だ": "da", "ぢ": "ji",  "づ": "zu",  "で": "de", "ど": "do",
    "ば": "ba", "び": "bi",  "ぶ": "bu",  "べ": "be", "ぼ": "bo",
    "ぱ": "pa", "ぴ": "pi",  "ぷ": "pu",  "ぺ": "pe", "ぽ": "po",
    "ぁ": "a",  "ぃ": "i",   "ぅ": "u",   "ぇ": "e",  "ぉ": "o",
    "ゃ": "ya", "ゅ": "yu",  "ょ": "yo",  "ゎ": "wa",
}


def decode_euc(b):
    """EUC-JP bytes -> Unicode str (ASCII, row 0xA1 marks, row 0xA3 full-width ASCII, 0xA4 hiragana, 0xA5 katakana)"""
    out, i, n = [], 0, len(b)
    while i < n:
        c = b[i]
        if c < 0x80:
            out.append(chr(c)); i += 1
        elif i + 1 < n:
            c2 = b[i + 1]; i += 2
            if c == 0xA1:
                if c2 == 0xA1: out.append(" ")
                elif c2 == 0xA6: out.append(" ")
                elif c2 == 0xBC: out.append("\u30fc")
            elif c == 0xA3 and 0xA1 <= c2 <= 0xFE:
                out.append(chr(c2 - 0x80))
            elif c == 0xA4 and 0xA1 <= c2 <= 0xF3:
                out.append(chr(0x3041 + (c2 - 0xA1)))
            elif c == 0xA5 and 0xA1 <= c2 <= 0xF6:
                out.append(chr(0x30A1 + (c2 - 0xA1)))
        else:
            i += 1
    return "".join(out)


def _to_hira(s):
    out = []
    for c in s:
        o = ord(c)
        if 0x30A1 <= o <= 0x30F3: out.append(chr(o - 0x60))
        elif c == "\u30fc": pass
        else: out.append(c)
    return "".join(out)


def romanize_word(w):
    """single kana/ASCII token -> modified Hepburn with short long vowels (ou/oo -> o, uu -> u), capitalized"""
    h = _to_hira(w)
    out, i, n = [], 0, len(h)
    while i < n:
        c = h[i]
        if c == "っ":
            nxt = ""
            if i + 2 < n and h[i + 1:i + 3] in _DIGR: nxt = _DIGR[h[i + 1:i + 3]]
            elif i + 1 < n and h[i + 1] in _MONO: nxt = _MONO[h[i + 1]]
            if nxt.startswith("ch"): out.append("t")
            elif nxt: out.append(nxt[0])
            i += 1; continue
        if i + 1 < n and h[i:i + 2] in _DIGR:
            out.append(_DIGR[h[i:i + 2]]); i += 2; continue
        if c in _MONO:
            out.append(_MONO[c]); i += 1; continue
        out.append(c); i += 1
    s = "".join(out).replace("ou", "o").replace("oo", "o").replace("uu", "u")
    if s and all("a" <= ch <= "z" for ch in s):
        s = s[0].upper() + s[1:]
    return s


def romanize_name(raw_bytes):
    """EUC-JP name bytes with AKI marks -> (full, short); swaps <surname> given -> Given Surname"""
    raw = decode_euc(raw_bytes).strip()
    m = re.fullmatch(r"<([^>]+)> +([^<>{}]+)", raw)
    if m:
        sur = " ".join(romanize_word(t) for t in m.group(1).split())
        giv = " ".join(romanize_word(t) for t in m.group(2).split())
        return "%s %s" % (giv, sur), sur
    # insert a space before '<' when preceded by a non-space (e.g. にんじゃ<タスケ>)
    spaced = re.sub(r"([^\s<])<", r"\1 <", raw)
    full = re.sub(r"\{[^}]*\}", "", spaced).replace("<", "").replace(">", "")
    short = "".join(a or b for a, b in re.findall(r"<([^>]*)>|\{([^}]*)\}", spaced))
    fn = " ".join(romanize_word(t) for t in full.split())
    sn = " ".join(romanize_word(t) for t in short.split()) or fn
    return fn, sn


_ALIASES = None
def aliases_data():
    global _ALIASES
    if _ALIASES is None:
        _ALIASES = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "aliases.json"), encoding="utf-8"))["names"]
    return _ALIASES


_COSTUMES = None
def costumes_data():
    global _COSTUMES
    if _COSTUMES is None:
        p = os.path.join(os.path.dirname(os.path.abspath(__file__)), "costumes.json")
        _COSTUMES = json.load(open(p, encoding="utf-8")) if os.path.exists(p) else {}
    return _COSTUMES


def costume_override(code, costume):
    """(attire, mask, (col0, col1, col2)) override from costumes.json if present, else None."""
    c = costumes_data().get("costumes", {}).get("0x%03X" % code, {}).get(str(costume))
    return (c[0], c[1], (c[2], c[3], c[4])) if c is not None else None


_THEMES = None
def themes_data():
    global _THEMES
    if _THEMES is None:
        _THEMES = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "themes.json"), encoding="utf-8"))
    return _THEMES


def _select_feds(seg):
    """(group, row) -> select-screen federation index (0-8) where first listed in 0x80048C9C"""
    r32 = lambda a: struct.unpack_from(">I", seg, a - MAIN_RAM)[0]
    feds, seen = {}, set()
    for i in range(9):
        lst, n = r32(GROUP_TABLE + 16 * i), r32(GROUP_TABLE + 16 * i + 4)
        for k in range(n):
            rec = r32(lst + 4 * k)
            if rec in seen: continue
            seen.add(rec)
            grp, row = seg[rec - MAIN_RAM + 2], seg[rec - MAIN_RAM + 3]
            feds[(grp, row)] = i
    return feds


def roster(rom):
    """every VPW64 wrestler in roster97 order: number, rc (1-99), group (0-8 internal), fed (0-8 select screen), row, code
    (group << 8 | row), cls (6 light / 5 heavyweight), woman, name, short, height (inches over 5'0"), weight (lbs - 100), sid,
    costumes ([hword]), scale_class, scale"""
    from ..aki import roster97
    seg = roster97.main_segment(rom, GAME)
    r32 = lambda a: struct.unpack_from(">I", seg, a - MAIN_RAM)[0]
    r16 = lambda a: struct.unpack_from(">H", seg, a - MAIN_RAM)[0]
    scales = struct.unpack_from(">%df" % N_SCALES, seg, SCALES - MAIN_RAM)
    feds = _select_feds(seg)
    al = aliases_data()
    bio = costumes_data().get("bio", {})
    out, seen = [], set()
    for number, group, row, rc, raw_cls, word, name, profile, height, weight in roster97.records(rom, GAME):
        code = group << 8 | row
        ck = "0x%03X" % code
        if ck in al:
            nm, short = al[ck][0], al[ck][1]
        else:
            nm, short = romanize_name(name)
        hm = re.match(r"(\d+)", decode_euc(height).strip())
        wm = re.match(r"(\d+)", decode_euc(weight).strip())
        h_cm = bio.get(ck, {}).get("height_cm", int(hm.group(1)) if hm else None)
        w_kg = bio.get(ck, {}).get("weight_kg", int(wm.group(1)) if wm else None)
        # exact integer rounding matching floor(cm / 2.54 + 0.5) - 60 and floor(kg * 2.20462 + 0.5) - 100
        hv = (h_cm * 100 + 127) // 254 - 60 if h_cm is not None else None
        wv = (w_kg * 220462 + 50000) // 100000 - 100 if w_kg is not None else None
        if hv is not None and not 0 <= hv <= 255: hv = None
        if wv is not None and wv < 0: wv = None
        hw = r16(r32(HWORD_TABLE + 4 * group) + 2 * (row - 1))
        sc = (hw & 0x7000) >> 12
        woman = (hw & 0x7F) == WOMAN_BODY
        cls = 6 if raw_cls in (2, 6) else 5
        fed = feds.get((group, row), 0)
        sid = WT.slug(nm) + "_" + SID_TAG
        if sid in seen: sid = WT.slug(GROUPS[fed]) + "_" + sid
        seen.add(sid)
        out.append(dict(number=number, rc=rc, group=group, fed=fed, row=row, code=code, cls=cls, woman=woman,
                        name=nm, short=short, height=hv, weight=wv, sid=sid, costumes=[hw], scale_class=sc,
                        scale=round(scales[sc], 4) if sc < N_SCALES else None))
    return out


def lines(rom):
    """the roster as text lines (the twin's form, ri_cli vpw64roster): one a wrestler, tab-separated"""
    f = lambda v: "-" if v is None else str(v)
    return ["\t".join([e["sid"], str(e["number"]), str(e["rc"]), str(e["group"]), str(e["fed"]), str(e["row"]),
                       "0x%03X" % e["code"], str(e["cls"]), "1" if e["woman"] else "0", e["name"], e["short"],
                       f(e["height"]), f(e["weight"]), ",".join("%04X" % c for c in e["costumes"]),
                       str(e["scale_class"]), "%.4f" % e["scale"]])
            for e in roster(rom)]


def build_model(sid, got, report, files, woman=False):
    """reuse World Tour's with_soles + Revenge's build_model (parts 1-20 preserved, soles 21->8 / 22->15 merged)"""
    return WT.build_model(sid, got, report, files, woman=woman)


# ---- wrestler.json and themes ----------------------------------------------------------------------------------------------------
# Pinned numeric IDs: 0x051C + rc - 1 (rc = 1..99 -> 0x051C..0x057E: Group 5's lower half, above built-ins 0x0501..0x051B
# and below FRESH 0x0580..0x05FF -- ri_place.cpp IMPORTER_NUMBERS).
ID0 = 0x051C
ABOUT = ("%s from Virtual Pro Wrestling 64, made from the player's ROM: the model as Virtual Pro Wrestling 64's own code builds "
         "it (its model code 0x%03X), the name, size and record from the ROM, the photo rendered from the model, the theme by the "
         "importer's rule (\"source\".\"theme\"). Edit freely: wrestler.override.json keeps a player's changes.")
HW_WOMAN_WHY = ("Virtual Pro Wrestling 64's record: %s, %d lbs -- as every imported woman, No Mercy's own women's codes, height "
                "%d and weight %d (the select screen's text for a woman and the engine's woman's weight class)")
MUSIC_WHY = ("music slot 64, every import's: its plain entrance lights; his theme files play over its song (Virtual Pro Wrestling "
             "64 has no entrance themes)")
MOVES_WHY = ("his moves (\"moveset\" and moves.json): his own Virtual Pro Wrestling 64 moves, made from the ROM by the importer's "
             "rules -- tools/romimport/wtmoves.py; moves.json's \"about\" says slot by slot where each comes from")
CLASS_FROM = {"wrestler": "Virtual Pro Wrestling 64's male wrestlers",
              "woman": "Virtual Pro Wrestling 64's body 0x2A (model code 0x610): its woman"}


def number_id(e):
    return "0x%04X" % (ID0 + e["rc"] - 1)


def body_type(e):
    lbs = e["weight"] + 100 if e["weight"] is not None else None
    if e["woman"]:
        return WT.NM_WOMAN, "Virtual Pro Wrestling 64's body 0x2A (0x%03X): a woman -- No Mercy's women's type" % e["code"]
    if e["cls"] == 6:
        if lbs is not None and lbs >= 180: return 1, "Virtual Pro Wrestling 64's light class, %d lbs: Skinny 2" % lbs
        return 0, "Virtual Pro Wrestling 64's light class%s: Skinny 1" % ("" if lbs is None else ", %d lbs" % lbs)
    if lbs is None: return 3, "Virtual Pro Wrestling 64's heavyweight class, no weight on his record: Medium 2 (the standard build)"
    for top, t in ((230, 2), (265, 3), (275, 4)):
        if lbs < top: return t, "Virtual Pro Wrestling 64's heavyweight class, %d lbs: %s" % (lbs, WT.NM_NAMES[t])
    return 5, "Virtual Pro Wrestling 64's heavyweight class, %d lbs: Thick 2" % lbs


def theme_plan(e, R, rev=None, have=()):
    """4-tier theme rule (same as World Tour's, using vpw64/themes.json and select-screen federation e['fed'])"""
    T = themes_data()
    if have: return dict(kind="own", song=None, text="his own theme kept (%s)" % ", ".join(sorted(have)))
    if R.rom("revenge") is not None:
        want = T["revenge_same"].get(e["sid"]) or e["name"]
        same = [(n, c) for n, c in (rev or []) if WT.match_key(n) == WT.match_key(want)]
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
        g = T["revenge_song_by_group"][str(e["fed"])]
        song = int(g["song"], 16)
        return dict(kind="revenge", song=song, text="Revenge's song 0x%03X: Virtual Pro Wrestling 64's %s (no Revenge man of his) -- "
                    "themes.json" % (song, g["group"]))
    lr = T["last_resort"]
    from ..nomercy import game as N
    nm = R.rom("nomercy")
    o, slot = N.record_by_name(nm, R.files("nomercy"), lr["no_mercy_record_name"], lr["costume"])
    song = struct.unpack_from(">h", nm, N.ENTRANCE - N.OVL_A_VRAM + N.OVL_A_ROM + 12 * slot)[0]
    return dict(kind="nomercy", song=song, text="No Mercy's song %d, the song alone (his entrance lights his own music "
                "slot's): the one its record %s (ordinal %d, music slot %d) plays -- there is no WCW/nWo Revenge ROM"
                % (song, lr["no_mercy_record_name"], o, slot))


def wrestler_json(e, R, theme_text, moveset=None):
    import rr_model
    nm, nmf = R.rom("nomercy"), R.files("nomercy")
    body, why = body_type(e)
    woman = body == WT.NM_WOMAN
    ref = WT.NM_WOMAN_LOOKS if woman else 4 if (e["weight"] or 0) >= 200 else 1
    lbs = e["weight"] + 100 if e["weight"] is not None else None
    size = WT.nm_size_for_scale(e["scale"])
    w = {}
    w["about"] = ABOUT % (e["name"], e["code"])
    w["id"] = number_id(e)
    w["string_id"] = e["sid"]
    w["name"] = e["name"].upper()[:20]
    w["short_name"] = e["short"].upper()[:10]
    w["nick"] = None
    if woman: w["height"], w["weight"] = WT.NM_WOMAN_HEIGHT, WT.NM_WOMAN_WEIGHT
    else:
        if e["height"] is not None: w["height"] = e["height"]
        if e["weight"] is not None: w["weight"] = e["weight"]
    w["based_on"] = "0x%04X" % WT.nm_ordinal_id(nm, ref)
    s = {}
    s["game"] = SOURCE
    s["handler"] = "vpw64"
    s["record"] = e["number"]
    s["group"] = GROUPS[e["fed"]]
    s["code"] = "0x%03X" % e["code"]
    s["class"] = e["cls"]
    s["costumes"] = ["0x%04X" % c for c in e["costumes"]]
    b = {}
    b["scale_class"] = e["scale_class"]; b["scale"] = e["scale"]
    belt = WT.NM_BELT[body]
    b["nm_body_type"] = body; b["nm_name"] = WT.NM_NAMES[body]; b["why"] = why; b["nm_belt"] = belt; b["nm_hand_class"] = WT.NM_HAND_CLASS[belt]
    b["nm_height_scale"] = WT.nm_scale(e["height"]) if e["height"] is not None else None
    b["nm_size"] = size; b["nm_size_scale"] = WT.scale_of_size(size)
    s["body"] = b
    if woman:
        s["looks_from"] = "No Mercy's ordinal %d (a woman: type 15)" % WT.NM_WOMAN_LOOKS
        s["height_from"] = HW_WOMAN_WHY % ("%d'%d\"" % (5 + e["height"] // 12, e["height"] % 12) if e["height"] is not None else "no height",
                                           lbs or 0, WT.NM_WOMAN_HEIGHT, WT.NM_WOMAN_WEIGHT)
    s["model"] = "Virtual Pro Wrestling 64's own model build (its 0x8000DF3C), run from the ROM: tools/romimport/wtmodels.py"
    s["photo"] = rr_model.PHOTO_HOW
    s["theme"] = theme_text
    s["music"] = MUSIC_WHY
    if moveset is not None: s["moves"] = MOVES_WHY
    w["source"] = s
    looks = []
    for l in WT.nm_base_looks(nm, nmf, ref): looks.append([body] + l[1:])
    w["looks"] = looks
    w["size"] = size
    if moveset is not None: w["moveset"] = moveset
    w["model"] = "model/model.json"
    w["music"] = WT.MUSIC_SLOT
    c = "woman" if woman else "wrestler"
    w["class"] = c
    w["class_from"] = CLASS_FROM[c]
    return w
