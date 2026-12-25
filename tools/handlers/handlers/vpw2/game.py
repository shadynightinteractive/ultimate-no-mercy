"""The Virtual Pro Wrestling 2 handler (2026-12-03): Virtual Pro Wrestling 2 - Oudou Keishou (Japan, NA2J, 98 wrestlers) ->
standard wrestler folders. Uses VPW2's own model builder (tools/romimport/vpw2models.py: pure ROM-only, zero load maps),
WM2000-family descriptor conversion (SKEL_WM with part 21 preserved on head bone 5 via a free attachment slot), No Mercy hands
(aki/skintone.py nm_hands + aki/handfit.py fit_wrists), VPW2 movesets & movelib_vpw2.bin (tools/romimport/vpw2moves.py), and
the 4-tier Revenge/Redux/No Mercy theme pipeline. C++ twin: exe/WWFNoMercyRecomp/src/romimport/ri_vpw2import.cpp."""
import json, os, struct, sys
from ..worldtour import game as WT
from ..aki import model as M
from ..aki import skintone as ST
from ..aki import handfit as HF

HERE = os.path.dirname(os.path.abspath(__file__))
GAME = "vpw2"
SOURCE = "Virtual Pro Wrestling 2"
SID_TAG = "vpw2"

GROUPS = {
    0: "All Japan",
    1: "All Japan Foreigners",
    2: "New Japan",
    3: "nWo Japan",
    4: "New Japan Juniors",
    5: "FMW",
    6: "Michinoku Pro",
    7: "RINGS",
    8: "BattlARTS",
    9: "Pancrase",
    10: "PRIDE",
    11: "Legends",
}

MAIN_ROM, MAIN_END, MAIN_RAM = 0x1000, 0x4BF40, 0x80000400
ROSTER = 0x8003FAB0
HAND_KINDS = 0x8004067C
APP_FILE = 0x6B
APP_STRIDE = 49
NM_PAL_SIZE = 0x200
SKEL_WM_HANDS = 0x262

# Pinned numeric IDs: 0x061C + (k - 1) for k = 1..98 -> 0x061C..0x067D (Group 6 lower half, above built-ins 0x0601..0x061B
# and below FRESH 0x0680..0x06FF -- ri_place.cpp IMPORTER_NUMBERS).
ID0 = 0x061C

VPW2_NM_BODY_NAMES = {
    0: "Skinny 1", 1: "Skinny 2", 2: "Medium 1", 3: "Medium 2",
    4: "Thick 1", 5: "Thick 2", 6: "Fat 1", 7: "Fat 2", 9: "Giant",
}

ABOUT = ("%s from Virtual Pro Wrestling 2, made from the player's ROM: the model as Virtual Pro Wrestling 2's own code builds "
         "it (its game ID 0x%04X), the name, size and record from the ROM, the photo rendered from the model, the theme by the "
         "importer's rule (\"source\".\"theme\"). Edit freely: wrestler.override.json keeps a player's changes.")
MUSIC_WHY = ("music slot 64, every import's: its plain entrance lights; his theme files play over its song (Virtual Pro Wrestling "
             "2 themes use the importer's 4-tier rule)")
MOVES_WHY = ("his moves (\"moveset\" and moves.json): his own Virtual Pro Wrestling 2 moves, made from the ROM by the importer's "
             "rules -- tools/romimport/vpw2moves.py; moves.json's \"about\" says slot by slot where each comes from")

_ALIASES = None
def aliases_data():
    global _ALIASES
    if _ALIASES is None:
        _ALIASES = json.load(open(os.path.join(HERE, "aliases.json"), encoding="utf-8"))["names"]
    return _ALIASES


_COSTUMES = None
def costumes_data():
    global _COSTUMES
    if _COSTUMES is None:
        p = os.path.join(HERE, "costumes.json")
        _COSTUMES = json.load(open(p, encoding="utf-8")) if os.path.exists(p) else {}
    return _COSTUMES


def patched_f6b(rom, F):
    """Return File 0x6B with pure-data costume field overrides from costumes.json applied in memory."""
    f6b = bytearray(F(APP_FILE))
    cost = costumes_data().get("costumes", {})
    if not cost:
        return bytes(f6b)
    seg = rom[MAIN_ROM:MAIN_END]
    r32 = lambda a: struct.unpack_from(">I", seg, a - MAIN_RAM)[0]
    for k in range(1, 99):
        ptr = r32(ROSTER + 4 * k)
        gid = struct.unpack_from(">H", seg, ptr - MAIN_RAM)[0]
        app_i = struct.unpack_from(">H", seg, ptr - MAIN_RAM + 0x0E)[0]
        gk = "0x%04X" % gid
        wc = cost.get(gk)
        if not wc:
            continue
        for ck, fields in wc.items():
            c = int(ck)
            base = (app_i + c) * APP_STRIDE
            for fk, val in fields.items():
                off = int(fk)
                if 0 <= off < APP_STRIDE and base + off < len(f6b):
                    f6b[base + off] = int(val)
    return bytes(f6b)

_THEMES = None
def themes_data():
    global _THEMES
    if _THEMES is None:
        _THEMES = json.load(open(os.path.join(HERE, "themes.json"), encoding="utf-8"))
    return _THEMES


def roster(rom, F):
    """The 98 real wrestlers (k=1..98) from VPW2's static roster table 0x8003FAB0 and File 0x6B."""
    if len(rom) < MAIN_END:
        raise SystemExit("Virtual Pro Wrestling 2 ROM is shorter than its main segment")
    seg = rom[MAIN_ROM:MAIN_END]
    r32 = lambda a: struct.unpack_from(">I", seg, a - MAIN_RAM)[0]
    f6b = patched_f6b(rom, F)
    al = aliases_data()
    bio = costumes_data().get("bio", {})
    out, seen = [], set()
    for k in range(1, 99):
        ptr = r32(ROSTER + 4 * k)
        gid, ord_, mus, call_id, b6, b7, b8, b9, mv_f, ab_f, app_i, name_i, unk12 = struct.unpack_from(
            ">HHBBBBBBHHHHH", seg, ptr - MAIN_RAM)
        gk = "0x%04X" % gid
        if gk not in al:
            raise SystemExit("vpw2/aliases.json missing entry for %s (k=%d)" % (gk, k))
        nm, short = al[gk][0], al[gk][1]
        h_cm = bio.get(gk, {}).get("height_cm", 150 + b6)
        w_kg = bio.get(gk, {}).get("weight_kg", 65 + b7)
        # Exact integer rounding identical to VPW64 (floor(cm / 2.54 + 0.5) - 60, floor(kg * 2.20462 + 0.5) - 100)
        hv = (h_cm * 100 + 127) // 254 - 60
        wv = (w_kg * 220462 + 50000) // 100000 - 100
        if not 0 <= hv <= 255: hv = None
        if wv < 0: wv = None
        bts = [f6b[(app_i + c) * APP_STRIDE] for c in range(4)]
        sks = [f6b[(app_i + c) * APP_STRIDE + 1] for c in range(4)]
        glvs = [f6b[(app_i + c) * APP_STRIDE + 12] for c in range(4)]
        group = gid >> 8
        sid = WT.slug(nm) + "_" + SID_TAG
        if sid in seen:
            sid = WT.slug(GROUPS[group]) + "_" + sid
        seen.add(sid)
        out.append(dict(
            k=k, gid=gid, ordinal=ord_, group=group, music_slot=mus, call_id=call_id,
            height_cm=h_cm, weight_kg=w_kg, height=hv, weight=wv,
            moves_file=mv_f, abilities_file=ab_f, app_idx=app_i, name_idx=name_i,
            body_types=bts, skin_tones=sks, gloves=glvs, name=nm, short=short, sid=sid,
        ))
    return out


def lines(rom, F):
    """Tab-separated roster dump for Python <-> C++ twin verification (ri_cli vpw2roster)."""
    f = lambda v: "-" if v is None else str(v)
    return ["\t".join([
        e["sid"], str(e["k"]), "0x%04X" % e["gid"], str(e["group"]), e["name"], e["short"],
        f(e["height"]), f(e["weight"]), "0x%03X" % e["moves_file"], "0x%03X" % e["abilities_file"],
        ",".join(str(x) for x in e["body_types"]), ",".join(str(x) for x in e["skin_tones"]),
    ]) for e in roster(rom, F)]


def number_id(e):
    return "0x%04X" % (ID0 + e["k"] - 1)


def body_type(e, c=0):
    """VPW2 body type (0..8) -> (No Mercy body type, why). Giant (8) maps to No Mercy Giant (9, heavy hand class 2)."""
    bt = e["body_types"][c]
    if bt == 8:
        return 9, "Virtual Pro Wrestling 2's Giant body type (8): No Mercy's Giant (type 9, heavy hand class)"
    if 0 <= bt <= 7:
        return bt, "Virtual Pro Wrestling 2's body type (%d: No Mercy's %s)" % (bt, VPW2_NM_BODY_NAMES[bt])
    return 3, "Virtual Pro Wrestling 2's body type (%d): No Mercy's Medium 2" % bt


def hand_kind_for(kinds, bt):
    """VPW2 HAND_KINDS[bt] mapped to WM2000/No Mercy's 0..2 hand kind (Giant type 8's 3 -> 0 heavy/giant)."""
    hk = kinds[bt] if bt < len(kinds) else 1
    return 0 if hk >= 3 else hk


# Fallback RGB skin tones by VPW2 skin tone byte (0..3) if a fully-masked/suited wrestler has zero bare skin anywhere
_VPW2_FALLBACK_SKIN = {
    0: (224.0, 176.0, 144.0),
    1: (216.0, 160.0, 120.0),
    2: (184.0, 128.0, 88.0),
    3: (128.0, 80.0, 56.0),
}


def build_model(rom, F, nmf, caps, e, report):
    """Four costumes' (vpw2_desc, vpw2_parts) -> (descriptors, pool) using the WM2000-family pipeline."""
    import wmport as W, vpw2models as VM
    from ..revenge.game import _PoolAsFiles
    from ..wm2000.game import head_tone
    W.nmf = nmf
    pool = M.Pool()
    kinds = rom[MAIN_ROM + (HAND_KINDS - MAIN_RAM):MAIN_ROM + (HAND_KINDS - MAIN_RAM) + 0x20]
    descs = []
    for c, (vd, parts) in enumerate(caps):
        nmd, p21_slot = VM.nm_descriptor(vd)
        nm = bytearray(nmd)
        for o in list(range(8, 0xB0, 8)) + list(range(0xC8, 0xE0, 8)):
            nm[o:o + 6] = bytes(6)
        for p in parts:
            if p["k"] <= 20:
                o = p["at"]
            elif p["k"] == 21:
                o = 0xC8 + 8 * p21_slot
            else:
                o = 0xC8 + 8 * (p["k"] - 22)
            m = pool.one(F(p["mesh"]))
            if p["tex"]:
                if not p["pal"]:
                    raise SystemExit("%s costume %d part %d: a picture with no palette" % (e["sid"], c, p["k"]))
                t, q = pool.pair(p["tex"], p["pal"])
            else:
                t, q = 0, 0
            struct.pack_into(">HHH", nm, o, m, t, q)
        nm[SKEL_WM_HANDS] = hand_kind_for(kinds, e["body_types"][c])
        descs.append(bytes(nm))
    PF = _PoolAsFiles(pool)
    skins = {}
    gloves = e.get("gloves", [0, 0, 0, 0])
    out, later = [None] * len(descs), []
    for c, d in enumerate(descs):
        try:
            out[c] = ST.nm_hands(W, d, PF, "%s %d" % (e["sid"], c), report, skins, e["sid"], None,
                                 keep_source_hands=(gloves[c] != 0))
        except SystemExit:
            later.append(c)
    if later and e["sid"] not in skins:
        tone = next((h for h in (head_tone(descs[c], pool) for c in range(len(descs))) if h), None)
        if tone is None:
            tone = _VPW2_FALLBACK_SKIN.get(e["skin_tones"][0], _VPW2_FALLBACK_SKIN[0])
            report.append("%s: no bare skin in any costume or face -- VPW2 skin tone %d %s" % (
                e["sid"], e["skin_tones"][0], tuple(int(x) for x in tone)))
        else:
            report.append("%s: no bare skin in any costume -- his face's tone %s" % (e["sid"], tuple(int(x) for x in tone)))
        skins[e["sid"]] = tone
    for c in later:
        out[c] = ST.nm_hands(W, descs[c], PF, "%s %d" % (e["sid"], c), report, skins, e["sid"], None,
                             keep_source_hands=(gloves[c] != 0))
    descs = HF.fit_wrists(out, pool, report, e["sid"], nmf)
    pals = set()
    for d in descs:
        for kk in range(1, 28):
            o = 8 * kk if kk <= 20 else (0xA8 + 8 * (kk - 21))
            q = struct.unpack_from(">H", d, o + 4)[0]
            if pool.ours(q):
                pals.add(q)
    for q in pals:
        b = pool.data[q - M.POOL0]
        if len(b) < NM_PAL_SIZE:
            pool.data[q - M.POOL0] = bytes(b) + bytes(NM_PAL_SIZE - len(b))
    return descs, pool


def theme_plan(e, R, rev=None, have=()):
    """4-tier theme rule (same as World Tour & VPW64, using vpw2/themes.json and group e['group'])."""
    T = themes_data()
    if have:
        return dict(kind="own", song=None, text="his own theme kept (%s)" % ", ".join(sorted(have)))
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
        g = T["revenge_song_by_group"][str(e["group"])]
        song = int(g["song"], 16)
        return dict(kind="revenge", song=song, text="Revenge's song 0x%03X: Virtual Pro Wrestling 2's %s (no Revenge man of his) -- "
                    "themes.json" % (song, g["group"]))
    lr = T["last_resort"]
    from ..nomercy import game as N
    nm = R.rom("nomercy")
    o, slot = N.record_by_name(nm, R.files("nomercy"), lr["no_mercy_record_name"], lr["costume"])
    song = struct.unpack_from(">h", nm, N.ENTRANCE - N.OVL_A_VRAM + N.OVL_A_ROM + 12 * slot)[0]
    return dict(kind="nomercy", song=song, text="No Mercy's song %d, the song alone (his entrance lights his own music "
                "slot's): the one its record %s (ordinal %d, music slot %d) plays -- there is no WCW/nWo Revenge ROM"
                % (song, lr["no_mercy_record_name"], o, slot))


def wrestler_json(e, R, scales, theme_text, moveset=None):
    import rr_model
    nm, nmf = R.rom("nomercy"), R.files("nomercy")
    bodies = [body_type(e, c)[0] for c in range(4)]
    body, why = body_type(e, 0)
    ref = 4 if (e["weight"] or 0) >= 200 else 1
    size = WT.nm_size_for_scale(scales[0])
    w = {}
    w["about"] = ABOUT % (e["name"], e["gid"])
    w["id"] = number_id(e)
    w["string_id"] = e["sid"]
    w["name"] = e["name"].upper()[:20]
    w["short_name"] = e["short"].upper()[:10]
    w["nick"] = None
    if e["height"] is not None: w["height"] = e["height"]
    if e["weight"] is not None: w["weight"] = e["weight"]
    w["based_on"] = "0x%04X" % WT.nm_ordinal_id(nm, ref)
    s = {}
    s["game"] = SOURCE
    s["handler"] = "vpw2"
    s["roster_index"] = e["k"]
    s["game_id"] = "0x%04X" % e["gid"]
    s["group"] = GROUPS[e["group"]]
    s["moves_file"] = "0x%X" % e["moves_file"]
    s["abilities_file"] = "0x%X" % e["abilities_file"]
    b = {}
    b["vpw2_body_types"] = e["body_types"]
    b["scale"] = [round(sc, 5) for sc in scales]
    belt = WT.NM_BELT[body]
    b["nm_body_type"] = body
    b["nm_name"] = VPW2_NM_BODY_NAMES.get(body, "?")
    b["why"] = why
    b["nm_belt"] = belt
    b["nm_hand_class"] = WT.NM_HAND_CLASS[belt]
    b["nm_height_scale"] = WT.nm_scale(e["height"]) if e["height"] is not None else None
    b["nm_size"] = size
    b["nm_size_scale"] = WT.scale_of_size(size)
    s["body"] = b
    s["model"] = "Virtual Pro Wrestling 2's own model build (its 0x80014730), run from the ROM: tools/romimport/vpw2models.py"
    s["photo"] = rr_model.PHOTO_HOW
    s["theme"] = theme_text
    s["music"] = MUSIC_WHY
    if moveset is not None: s["moves"] = MOVES_WHY
    w["source"] = s
    looks = []
    for c, l in enumerate(WT.nm_base_looks(nm, nmf, ref)):
        looks.append([bodies[c]] + l[1:])
    w["looks"] = looks
    w["size"] = size
    if moveset is not None: w["moveset"] = moveset
    w["model"] = "model/model.json"
    w["music"] = WT.MUSIC_SLOT
    w["class"] = "wrestler"
    w["class_from"] = "Virtual Pro Wrestling 2's 98 wrestlers"
    return w
