#!/usr/bin/env python3
"""caw_schema.py -- the tables Roster Studio shares between its server, its validators and its web app.

Everything here is taken from the game's own sources (exe arcade_wrestlers.cpp, arcade_arenas.cpp, arcade_stories.cpp,
tools/handlers nomercy_game.py, tools/wrestler_override.py). Where a value is the editor's own guess and not the
game's, it says so (LOOK_FIELDS "documented": False).

Python 3 standard library only.
"""
import json
import os

# ---- wrestler.json (arcade_wrestlers.cpp) ----------------------------------------------------------------------------
NAME_BYTES, SHORT_BYTES, NICK_BYTES = 0x15, 0x0B, 0x11        # each includes the game's terminating 0
KEY_BYTES, MOVES_BYTES, PHOTO_BYTES = 0x17, 0xD8, 32 + 2048
SLOTS_N = 292
LOOK_FIELDS_N = 38
VARIANTS = 4
TEXT_MAX = {"name": NAME_BYTES - 1, "short_name": SHORT_BYTES - 1, "nick": NICK_BYTES - 1}   # 20, 10, 16
# read_one's `value(key, top)`: a whole number 0..top (a JSON integer or a string that is wholly a C number)
NUMBER_MAX = {"height": 255, "weight": 65535, "music": 255, "video": 255, "size": 255}
PER_VARIANT_NUMBER_MAX = {"height": 255, "weight": 65535, "music": 255, "video": 255}
CLASSES = ["wrestler", "woman", "valet", "manager", "announcer", "referee", "official", "authority"]
IDENTITY_KEYS = ("id", "string_id", "builtin", "replaces")       # O5: never taken from an override
# What the game reads from a wrestler.json. wrestler_override.py's GAME_KEYS, plus the keys read_one has learnt since
# ("class", "voice", "wwe13_models", "entrance_model") and "source" (its "game" puts him on a select page).
GAME_KEYS = {"based_on", "name", "short_name", "nick", "height", "weight", "size", "music", "video", "packed_variants",
             "costumes", "looks", "moveset", "per_variant", "per_costume", "class", "voice", "wwe13_models",
             "entrance_model"}
NOTE_KEYS = {"about", "source", "model", "class_from"}
VOICE_MAX = {"nickname": 20, "finisher": 24, "insult": 16, "catchphrase": 40, "signoff_line": 40}
VOICE_CATCHPHRASES_MAX = 15
# wrestlers/<folder>/materials.json (arcade_wrestlers_material_for_id): the game clamps each to this range
MATERIAL_FIELDS = [
    {"key": "roughness", "min": 0.15, "max": 0.95, "step": 0.01},
    {"key": "metallic", "min": 0.0, "max": 1.0, "step": 0.01},
    {"key": "rim", "min": 0.0, "max": 2.5, "step": 0.01},
    {"key": "emissive", "min": 0.0, "max": 2.0, "step": 0.01},
]
THEME_EXTS = (".mp3", ".ogg", ".flac", ".wav")
VIDEO_EXTS = (".mp4", ".webm", ".mkv", ".wmv", ".avi", ".mov")
IMAGE_EXTS = (".png", ".jpg", ".jpeg", ".webp", ".gif")

# ---- the 38 looks fields ---------------------------------------------------------------------------------------------
# The folder's "looks" order is the looks struct's offsets in rising order (nomercy_game.py LOOK_OFFSETS; the same list
# is in arcade_wrestlers.cpp's header). The game's sources in this pack name three of them: 0x00 the body, 0x09 the
# entrance attire, 0x3C the photo. The names of the other 35 are in the mod's parts.c fields[], which Roster Studio
# has not seen: their labels below are the editor's working names, grouped by how the struct lays them out, and are
# marked documented=False. Put the real names in caw_labels.json beside this file (or use "Rename fields" in the
# editor) and they replace these everywhere.
LOOK_OFFSETS = [0x00, 0x01, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0F, 0x12, 0x13, 0x15, 0x18,
                0x1B, 0x1E, 0x1F, 0x21, 0x22, 0x24, 0x25, 0x27, 0x28, 0x2A, 0x2B, 0x2D, 0x2E, 0x30, 0x31, 0x32, 0x33,
                0x36, 0x37, 0x39, 0x3C]
assert len(LOOK_OFFSETS) == LOOK_FIELDS_N
_LOOK_LABELS = [
    # (key, label, group, documented)
    ("body", "Body type", "Body and head", True),
    ("skin", "Skin tone", "Body and head", False),
    ("head", "Head", "Body and head", False),
    ("face", "Face", "Body and head", False),
    ("hair_front", "Hair, front", "Body and head", False),
    ("hair_back", "Hair, back", "Body and head", False),
    ("hair_colour", "Hair colour", "Body and head", False),
    ("facial_hair", "Facial hair", "Body and head", False),
    ("entrance_attire", "Entrance attire", "Body and head", True),
    ("mask", "Mask or face paint", "Body and head", False),
    ("hat", "Hat or headgear", "Body and head", False),
    ("upper", "Upper attire", "Upper attire", False),
    ("upper_colour_a", "Upper attire colour A", "Upper attire", False),
    ("upper_colour_b", "Upper attire colour B", "Upper attire", False),
    ("ring", "Ring attire", "Ring attire", False),
    ("ring_colour_a", "Ring attire colour A", "Ring attire", False),
    ("ring_colour_b", "Ring attire colour B", "Ring attire", False),
    ("ring_colour_c", "Ring attire colour C", "Ring attire", False),
    ("gloves", "Gloves", "Arms and legs", False),
    ("gloves_colour", "Gloves colour", "Arms and legs", False),
    ("elbow_l", "Elbow pad, left", "Arms and legs", False),
    ("elbow_l_colour", "Elbow pad colour, left", "Arms and legs", False),
    ("elbow_r", "Elbow pad, right", "Arms and legs", False),
    ("elbow_r_colour", "Elbow pad colour, right", "Arms and legs", False),
    ("wrist", "Wrist bands", "Arms and legs", False),
    ("wrist_colour", "Wrist band colour", "Arms and legs", False),
    ("knee_l", "Knee pad, left", "Arms and legs", False),
    ("knee_l_colour", "Knee pad colour, left", "Arms and legs", False),
    ("knee_r", "Knee pad, right", "Arms and legs", False),
    ("knee_r_colour", "Knee pad colour, right", "Arms and legs", False),
    ("boots", "Boots", "Boots and extras", False),
    ("boots_colour_a", "Boots colour A", "Boots and extras", False),
    ("boots_colour_b", "Boots colour B", "Boots and extras", False),
    ("tattoo", "Tattoo or body paint", "Boots and extras", False),
    ("accessory", "Accessory", "Boots and extras", False),
    ("accessory_variant", "Accessory variant", "Boots and extras", False),
    ("extra", "Waist or extra item", "Boots and extras", False),
    ("photo", "Photo number", "Photo", True),
]
assert len(_LOOK_LABELS) == LOOK_FIELDS_N
LABELS_FILE = "caw_labels.json"


def look_fields(labels_path=None):
    """The 38 fields as the editor shows them: index, the looks struct's offset, key, label, group, whether the game's
    sources document the name. caw_labels.json ({"<index>": "label"} or {"<index>": {"label": .., "group": ..}})
    replaces labels; a field it names counts as documented."""
    over = {}
    if labels_path and os.path.isfile(labels_path):
        try:
            with open(labels_path, encoding="utf-8-sig") as f:
                raw = json.load(f)
            if isinstance(raw, dict):
                over = raw
        except (OSError, ValueError):
            over = {}
    out = []
    for i, (key, label, group, documented) in enumerate(_LOOK_LABELS):
        o = over.get(str(i))
        if isinstance(o, str) and o.strip():
            label, documented = o.strip(), True
        elif isinstance(o, dict):
            if isinstance(o.get("label"), str) and o["label"].strip():
                label, documented = o["label"].strip(), True
            if isinstance(o.get("group"), str) and o["group"].strip():
                group = o["group"].strip()
        out.append({"index": i, "offset": LOOK_OFFSETS[i], "key": key, "label": label, "group": group,
                    "documented": documented, "min": 0, "max": 255})
    return out


# ---- families.json (families_check.py, arcade_wrestlers.cpp default_families_json) -----------------------------------
_FOUR = (1, 2, 3, 4)
DEFAULT_FAMILIES = [
    ("undertaker", [("undertaker", v) for v in _FOUR] + [("undertaker_1999", v) for v in _FOUR]),
    ("big_show", [("big_show", v) for v in _FOUR] + [("the_giant", v) for v in _FOUR]),
]
DROPPED_LOOKS = ("bret_hart_b", "randy_savage_b", "scott_steiner_b", "booker_t_b", "stevie_ray_b", "rey_mysterio_b")
BIG_SHOW = 0x0201
KNOWN_FAMILY_KEYS = {"id", "name", "about", "variants", "unlisted"}
KNOWN_VARIANT_KEYS = {"wrestler", "variant", "about"}


def default_families_json():
    return {"about": "The families the game has with no families.json anywhere (2026-11-14): each one select box, its "
                     "variants in the order the Type arrows step through them. Edit freely: once this file is here, it is "
                     "what the game reads.",
            "families": [{"id": i, "variants": [{"wrestler": w, "variant": v} for w, v in vs]} for i, vs in DEFAULT_FAMILIES]}


# ---- select_pages.json (its own "about" text is the rule book in this pack) ------------------------------------------
PAGE_NAME_MAX = 15
PAGES_MAX = 128
PAGE_SIZE = 9
UNLISTED_MODES = ("append", "hide")
SPECIAL_PAGE_IDS = {"chris_benoit", "undertaker_1999"} | {"caw_%d" % k for k in range(1, 19)}

# ---- arenas (arcade_arenas.cpp) --------------------------------------------------------------------------------------
ARENA_NAME_BYTES = 28
ARENA_LABEL_BYTES = 16 + 32 + 2048           # "TEX\0" header, 16-colour palette, 128 x 32 at 4 bits
ARENA_PREVIEW_BYTES = 6 * 2576
ARENA_ADDED = 13                             # the arcade's own arenas after the game's ten (ri::wm_arena_count)
ARENA_FOLDER_MAX = 256 - 10 - ARENA_ADDED
ARENA_MATCH_START = ("in_ring_taunt", "ringside_walk")
ARENA_KEYS = {"name", "based_on", "game_arena", "walls", "walk", "barricade", "picture", "ring", "no_stage", "no_table",
              "no_steps", "bw_mode", "match_start", "entrance_start", "stands", "signs", "stage_wall", "stage_banner",
              "lighting"}
ARENA_NOTE_KEYS = {"about", "source"}
ARENA_MAGIC = {"picture": b"W13A", "stands": b"W13D", "signs": b"W13G"}
# content\wwe13_arenas folders that are NOT Attitude Era (is_wwe13_modern_folder): F2's option can hide them
WWE13_MODERN = {"smackdown_wwe13", "raw_wwe13", "nxt_wwe13", "superstars_wwe13", "over_the_limit_wwe13",
                "capitol_punishment_wwe13", "money_in_the_bank_wwe13", "summerslam_wwe13", "night_of_champions_wwe13",
                "hell_in_a_cell_wwe13", "vengeance_wwe13", "survivor_series_wwe13", "tlc_wwe13", "royal_rumble_wwe13",
                "elimination_chamber_wwe13", "wrestlemania_xxviii_wwe13", "extreme_rules_wwe13"}
# parse_lighting_json: key, how many numbers, the range the game clamps to
LIGHTING_FIELDS = [
    {"key": "key_dir", "n": 3, "min": -1.0, "max": 1.0, "label": "Key light direction (x, y, z)"},
    {"key": "key_color", "n": 3, "min": 0.0, "max": 2.0, "label": "Key light colour (r, g, b)"},
    {"key": "fill_color", "n": 3, "min": 0.0, "max": 2.0, "label": "Fill light colour (r, g, b)"},
    {"key": "haze_color", "n": 3, "min": 0.0, "max": 1.0, "label": "Haze colour (r, g, b)"},
    {"key": "haze_strength", "n": 1, "min": 0.0, "max": 0.55, "label": "Haze strength"},
    {"key": "spot_inner", "n": 1, "min": 0.6, "max": 1.6, "label": "Spotlight, inner"},
    {"key": "spot_outer", "n": 1, "min": 0.3, "max": 1.3, "label": "Spotlight, outer"},
    {"key": "bloom_threshold", "n": 1, "min": 0.6, "max": 3.0, "label": "Bloom threshold"},
    {"key": "bloom_strength", "n": 1, "min": 0.0, "max": 1.0, "label": "Bloom strength"},
    {"key": "exposure", "n": 1, "min": 0.5, "max": 2.0, "label": "Exposure"},
    {"key": "saturation", "n": 1, "min": 0.0, "max": 1.8, "label": "Saturation"},
    {"key": "shadow_darkness", "n": 1, "min": 0.15, "max": 0.95, "label": "Shadow darkness"},
    {"key": "shadow_softness", "n": 1, "min": 0.5, "max": 8.0, "label": "Shadow softness"},
    {"key": "stage_accent", "n": 3, "min": 0.0, "max": 2.0, "label": "Stage accent colour (r, g, b)"},
    {"key": "stage_bounce", "n": 1, "min": 0.0, "max": 1.0, "label": "Stage bounce"},
]
# apply_signature_venue_lighting's five moods, as lighting.json values (only the fields each one sets)
LIGHTING_PRESETS = {
    "Outdoor stadium": {"key_dir": [0.42, 0.72, 0.55], "key_color": [1.06, 0.96, 0.82], "fill_color": [0.48, 0.58, 0.78],
                        "spot_inner": 1.12, "spot_outer": 0.94, "shadow_darkness": 0.36, "shadow_softness": 2.40,
                        "bloom_threshold": 1.26, "bloom_strength": 0.28, "saturation": 1.08,
                        "stage_accent": [1.00, 0.76, 0.42], "stage_bounce": 0.24},
    "Broadcast blue (SmackDown, Royal Rumble)": {"key_color": [0.94, 0.96, 1.02], "fill_color": [0.34, 0.48, 0.74],
                        "spot_inner": 1.12, "spot_outer": 0.84, "bloom_threshold": 1.20, "bloom_strength": 0.32,
                        "saturation": 1.07, "stage_accent": [0.24, 0.54, 1.00], "stage_bounce": 0.30},
    "Attitude Era crimson (RAW, hardcore pay-per-views)": {"key_color": [1.02, 0.93, 0.86], "fill_color": [0.52, 0.36, 0.44],
                        "spot_inner": 1.14, "spot_outer": 0.80, "shadow_darkness": 0.38, "shadow_softness": 3.00,
                        "bloom_threshold": 1.18, "bloom_strength": 0.34, "saturation": 1.07,
                        "stage_accent": [1.00, 0.24, 0.18], "stage_bounce": 0.30},
    "Grand pay-per-view gold (SummerSlam, WrestleMania)": {"key_color": [1.04, 0.97, 0.88], "fill_color": [0.46, 0.48, 0.62],
                        "spot_inner": 1.14, "spot_outer": 0.84, "bloom_threshold": 1.16, "bloom_strength": 0.36,
                        "saturation": 1.09, "stage_accent": [0.98, 0.72, 0.28], "stage_bounce": 0.28},
    "Classic 90s studio and Japanese dome": {"key_color": [0.98, 0.98, 0.96], "fill_color": [0.50, 0.52, 0.58],
                        "spot_inner": 1.10, "spot_outer": 0.88, "bloom_threshold": 1.24, "bloom_strength": 0.26,
                        "saturation": 1.08, "stage_accent": [0.72, 0.78, 0.92], "stage_bounce": 0.18},
}

# ---- stories (arcade_stories.cpp) ------------------------------------------------------------------------------------
STORY_BELTS = {"world", "tag", "ic", "intercontinental", "european", "hardcore", "lightheavy", "light heavyweight",
               "womens", "women's"}
STORY_MENU_MAX = 24
STORY_BASE_ROLES = ("player", "partner", "champion", "champion2")
# Exact match types supported by arcade_stories.cpp + native career/rumble/survivor/lumberjack/multiman engines.
STORY_MATCH_TYPES = {"single", "tag", "triple", "handicap", "fourway", "rumble", "single_runin", "cage", "ladder",
                     "ironman", "handicap_runin", "3v3", "6man", "4v4", "8man", "survivor", "survivor_3v3",
                     "survivor_4v4", "survivor_5v5", "lumberjack", "battle_royal", "multiman"}
STORY_MATCH_TYPES_AUTHOR = [
    "single", "tag", "triple", "handicap", "fourway",
    "3v3", "6man", "4v4", "8man", "survivor_3v3", "survivor_4v4", "survivor_5v5",
    "lumberjack", "rumble", "battle_royal", "multiman",
    "cage", "ladder", "ironman",
]
_R_SINGLE = ["normal", "no dq", "hardcore", "submission", "anywhere", "street fight", "pinfall only", "first blood"]
_R_TAG = ["normal", "tornado", "no dq", "hardcore"]
_R_HANDICAP = ["normal", "hardcore"]
STORY_MATCH_RULES = {
    "single": _R_SINGLE, "single_runin": _R_SINGLE, "lumberjack": _R_SINGLE,
    "tag": _R_TAG, "3v3": _R_TAG, "6man": _R_TAG, "4v4": _R_TAG, "8man": _R_TAG,
    "survivor": _R_TAG, "survivor_3v3": _R_TAG, "survivor_4v4": _R_TAG, "survivor_5v5": _R_TAG,
    "triple": ["normal", "hardcore"],
    "handicap": _R_HANDICAP, "handicap_runin": _R_HANDICAP,
    "fourway": ["normal", "no dq"], "multiman": ["normal", "no dq"],
    "rumble": ["normal"], "battle_royal": ["normal"],
    "cage": ["normal"], "ladder": ["normal"], "ironman": ["normal"],
}
STORY_MATCH_META = {
    "single":       {"label": "Singles (1v1)", "min_slots": 2, "max_slots": 2, "fixed": True,  "runins": 2, "backstage": True,  "teams": [[1, 1]]},
    "tag":          {"label": "Tag Team (2v2)", "min_slots": 4, "max_slots": 4, "fixed": True,  "runins": 0, "backstage": True,  "teams": [[2, 2]]},
    "triple":       {"label": "Triple Threat (3-Way)", "min_slots": 3, "max_slots": 3, "fixed": True,  "runins": 0, "backstage": True,  "teams": [[1, 1, 1]]},
    "handicap":     {"label": "Handicap (2v1 / 1v2)", "min_slots": 3, "max_slots": 3, "fixed": True,  "runins": 1, "backstage": True,  "teams": [[2, 1], [1, 2]]},
    "fourway":      {"label": "Fatal 4-Way", "min_slots": 4, "max_slots": 4, "fixed": True,  "runins": 0, "backstage": True,  "teams": [[1, 1, 1, 1]]},
    "3v3":          {"label": "6-Man Tag (3v3)", "min_slots": 4, "max_slots": 6, "fixed": False, "runins": 0, "backstage": False, "teams": [[3, 3]], "team_size": 3},
    "6man":         {"label": "6-Man Tag (3v3)", "min_slots": 4, "max_slots": 6, "fixed": False, "runins": 0, "backstage": False, "teams": [[3, 3]], "team_size": 3},
    "4v4":          {"label": "8-Man Tag (4v4)", "min_slots": 4, "max_slots": 8, "fixed": False, "runins": 0, "backstage": False, "teams": [[4, 4]], "team_size": 4},
    "8man":         {"label": "8-Man Tag (4v4)", "min_slots": 4, "max_slots": 8, "fixed": False, "runins": 0, "backstage": False, "teams": [[4, 4]], "team_size": 4},
    "survivor":     {"label": "Survivor Series (4v4 Elim)", "min_slots": 4, "max_slots": 8, "fixed": False, "runins": 0, "backstage": False, "teams": [[4, 4]], "team_size": 4, "elimination": True},
    "survivor_3v3": {"label": "Survivor Series (3v3 Elim)", "min_slots": 4, "max_slots": 6, "fixed": False, "runins": 0, "backstage": False, "teams": [[3, 3]], "team_size": 3, "elimination": True},
    "survivor_4v4": {"label": "Survivor Series (4v4 Elim)", "min_slots": 4, "max_slots": 8, "fixed": False, "runins": 0, "backstage": False, "teams": [[4, 4]], "team_size": 4, "elimination": True},
    "survivor_5v5": {"label": "Survivor Series (5v5 Elim)", "min_slots": 4, "max_slots": 10,"fixed": False, "runins": 0, "backstage": False, "teams": [[5, 5]], "team_size": 5, "elimination": True},
    "lumberjack":   {"label": "Lumberjack (up to 28 outside)", "min_slots": 2, "max_slots": 30,"fixed": False, "runins": 0, "backstage": False, "teams": [[1, 1]], "lumberjack": True},
    "rumble":       {"label": "Royal Rumble (4-30 entrants)", "min_slots": 2, "max_slots": 30,"fixed": False, "runins": 0, "backstage": False, "rumble": True},
    "battle_royal": {"label": "Battle Royal (4-30 entrants)", "min_slots": 2, "max_slots": 30,"fixed": False, "runins": 0, "backstage": False, "rumble": True},
    "multiman":     {"label": "Multi-Man Free-For-All (5-32)", "min_slots": 2, "max_slots": 32,"fixed": False, "runins": 0, "backstage": False},
    "cage":         {"label": "Steel Cage (1v1)", "min_slots": 2, "max_slots": 2, "fixed": True,  "runins": 0, "backstage": False, "teams": [[1, 1]]},
    "ladder":       {"label": "Ladder Match (1v1)", "min_slots": 2, "max_slots": 2, "fixed": True,  "runins": 0, "backstage": False, "teams": [[1, 1]]},
    "ironman":      {"label": "Iron Man (1v1)", "min_slots": 2, "max_slots": 2, "fixed": True,  "runins": 0, "backstage": False, "teams": [[1, 1]]},
}
STORY_LOCATIONS = ["ring", "pool hall", "parking lot", "boiler room"]
STORY_PLACES = ["ring", "stage", "hall", "locker room", "boiler room", "pool hall", "parking lot"]
STORY_ANIMS = [
    "stand", "mic", "talk", "shout", "point", "interview", "shrug", "rub face",
    "turn away", "drink", "laugh", "punch", "fist up", "arms up", "hurt",
    "hold out mic", "swing", "fall", "down", "get up", "bring it",
    "walk", "run", "entrance", "tag entrance",
    "taunt", "taunt 1", "taunt 2", "taunt 3", "taunt 4", "win taunt",
]
STORY_RUNIN_TIMES = ["0:15", "0:30", "0:35", "0:40", "0:45", "1:00", "1:10", "1:30", "2:00", "3:00"]
STORY_END_HOW = ["pinfall", "submission", "tko", "dq", "countout", "ladder", "escape"]
STORY_TRON_MODES = ["live", "stage", "video"]
STORY_SHOW_THEMES = ["raw", "heat", "rumble", "nitro", "ppv"]
STORY_CONTROLS = ["", "player", "p1", "p2", "p3", "p4", "cpu"]
STOCK_ARENAS = [
    ("raw is war", "RAW IS WAR", True),
    ("no mercy", "NO MERCY", True),
    ("smackdown", "SMACKDOWN", True),
    ("king of the ring", "KING OF THE RING", True),
    ("summerslam", "SUMMERSLAM", False),
    ("survivor series", "SURVIVOR SERIES", False),
    ("royal rumble", "ROYAL RUMBLE", False),
    ("wrestlemania", "WRESTLEMANIA", True),
    ("backlash", "BACKLASH", True),
    ("armageddon", "ARMAGEDDON", False),
]
# Built-in imported ROM arenas (choice 10..22): (choice, canonical_sid, display_name, source_game, extras_bit, has_titantron)
# Matches arcade_arenas.cpp kAddedSids[13], ri::wm_arena_source, and native_story.cpp tron_screen_place_native.
BUILTIN_ADDED_ARENAS = [
    (10, "monday_nitro", "MONDAY NITRO", "WCW/nWo Revenge", 1, False),
    (11, "halloween_havoc", "HALLOWEEN HAVOC", "WCW/nWo Revenge", 1, False),
    (12, "bash_at_the_beach", "BASH AT THE BEACH", "WCW/nWo Revenge", 1, True),
    (13, "raw_is_war_wm2000", "RAW IS WAR (WM 2000)", "WWF WrestleMania 2000", 2, True),
    (14, "souled_out", "SOULED OUT", "WCW/nWo Revenge", 1, False),
    (15, "superbrawl", "SUPERBRAWL", "WCW/nWo Revenge", 1, False),
    (16, "starrcade", "STARRCADE", "WCW/nWo Revenge", 1, False),
    (17, "sunday_night_heat_wm2000", "SUNDAY NIGHT HEAT (WM 2000)", "WWF WrestleMania 2000", 2, True),
    (18, "royal_rumble_wm2000", "ROYAL RUMBLE (WM 2000)", "WWF WrestleMania 2000", 2, False),
    (19, "king_of_the_ring_wm2000", "KING OF THE RING (WM 2000)", "WWF WrestleMania 2000", 2, False),
    (20, "survivor_series_wm2000", "SURVIVOR SERIES (WM 2000)", "WWF WrestleMania 2000", 2, False),
    (21, "wrestlemania_wm2000", "WRESTLEMANIA (WM 2000)", "WWF WrestleMania 2000", 2, False),
    (22, "summerslam_wm2000", "SUMMERSLAM (WM 2000)", "WWF WrestleMania 2000", 2, False),
]
# Built-in ROM / classic arenas without a Titantron screen fall back to stage callouts automatically.
NO_TITANTRON_ARENA_TOKENS = (
    "nitro", "thunder", "halloween_havoc", "starrcade", "superbrawl",
    "souled_out", "world_war", "slamboree", "unforgiven_aki", "wt_", "vpw64_", "vpw2_",
    "ecw", "gym", "hall", "summerslam_wm2000", "survivor_series_wm2000",
    "royal_rumble_wm2000", "king_of_the_ring_wm2000", "wrestlemania_wm2000",
)


def client_schema(labels_path=None):
    """Everything the web app needs to draw its forms."""
    return {
        "text_max": TEXT_MAX, "number_max": NUMBER_MAX, "per_variant_number_max": PER_VARIANT_NUMBER_MAX,
        "classes": CLASSES, "identity_keys": list(IDENTITY_KEYS), "game_keys": sorted(GAME_KEYS | NOTE_KEYS | set(IDENTITY_KEYS)),
        "voice_max": VOICE_MAX, "voice_catchphrases_max": VOICE_CATCHPHRASES_MAX, "material_fields": MATERIAL_FIELDS,
        "look_fields": look_fields(labels_path), "slots_n": SLOTS_N, "key_bytes": KEY_BYTES, "moves_bytes": MOVES_BYTES,
        "theme_exts": THEME_EXTS, "video_exts": VIDEO_EXTS, "page_name_max": PAGE_NAME_MAX, "pages_max": PAGES_MAX,
        "arena_name_max": ARENA_NAME_BYTES - 1, "arena_keys": sorted(ARENA_KEYS | ARENA_NOTE_KEYS),
        "arena_match_start": ARENA_MATCH_START, "lighting_fields": LIGHTING_FIELDS, "lighting_presets": LIGHTING_PRESETS,
        "story_belts": sorted(STORY_BELTS), "story_menu_max": STORY_MENU_MAX,
        "story_match_types": STORY_MATCH_TYPES_AUTHOR, "story_match_rules": STORY_MATCH_RULES,
        "story_match_meta": STORY_MATCH_META, "story_locations": STORY_LOCATIONS,
        "story_places": STORY_PLACES, "story_anims": STORY_ANIMS,
        "story_runin_times": STORY_RUNIN_TIMES, "story_end_how": STORY_END_HOW,
        "story_tron_modes": STORY_TRON_MODES, "story_show_themes": STORY_SHOW_THEMES,
        "story_controls": STORY_CONTROLS,
    }
