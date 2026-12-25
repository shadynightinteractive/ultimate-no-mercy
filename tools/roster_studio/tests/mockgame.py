"""A small made-up game folder for the tests (no game data: IDs, names and numbers only)."""
import json
import os
import struct

LOOKS = [[3, 4, 1] + [0] * 34 + [42] for _ in range(4)]
MOVESET = "04" * 216

ROSTER = {
    "THE ROCK": 1, "@ID:the_rock": 1, "STEVE AUSTIN": 2, "@ID:steve_austin": 2, "UNDERTAKER": 3, "@ID:undertaker": 3,
    "KANE": 4, "@ID:kane": 4, "@ID:undertaker_1999": 10, "TRIPLE H": 257, "@ID:triple_h": 257,
    "@ID:big_show": 0x201, "@ID:the_giant": 266, "@ID:bret_hart": 1549, "@ID:bret_hart_b": 1551, "@ID:viscera": 1541,
    "@ARENA:RAW IS WAR": 0, "@ARENA:SMACKDOWN!": 1, "@GROUP:DX": [257], "@RETIRED:stone_cold_2k15": 2,
}


def write(path, data, indent=1, raw=None):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(raw if raw is not None else (json.dumps(data, indent=indent, ensure_ascii=False) + "\n").encode("utf-8"))


def photo_bin():
    palette = b"".join(struct.pack(">H", (i * 2) << 11 | (i * 2) << 6 | (i * 2) << 1 | 1) for i in range(16))
    return palette + bytes((y // 4) << 4 | (x // 2 % 16) for y in range(64) for x in range(32))


def build(root):
    """-> the game folder's path"""
    g = os.path.join(root, "game")
    w = os.path.join(g, "wrestlers")
    write(os.path.join(g, "stories", "_roster.json"), ROSTER)
    # the game's own Superstars, as the importer writes them (indent 1)
    write(os.path.join(w, "No Mercy", "the_rock", "wrestler.json"),
          {"about": "A built-in Superstar.", "id": "the_rock", "builtin": "the_rock", "source": {"game": "WWF No Mercy"}})
    write(os.path.join(w, "No Mercy", "steve_austin", "wrestler.json"),
          {"id": "steve_austin", "builtin": "steve_austin", "name": "STEVE AUSTIN", "short_name": "AUSTIN", "nick": "Stone Cold",
           "height": 14, "weight": 152, "looks": LOOKS, "per_variant": [{}, {"name": "STONE COLD"}, {}, {}],
           "source": {"game": "WWF No Mercy"}})
    write(os.path.join(w, "No Mercy", "steve_austin", "photo.bin"), None, raw=photo_bin())
    write(os.path.join(w, "No Mercy", "undertaker", "wrestler.json"), {"id": "undertaker", "builtin": "undertaker", "source": {"game": "WWF No Mercy"}})
    write(os.path.join(w, "No Mercy", "triple_h", "wrestler.json"), {"id": "triple_h", "builtin": "triple_h", "source": {"game": "WWF No Mercy"}})
    write(os.path.join(w, "No Mercy", "stock_roster.json"), {"builtin": ["the_rock", "steve_austin", "undertaker", "triple_h", "kane"]})
    # imports
    write(os.path.join(w, "Revenge", "aki_man", "wrestler.json"),
          {"about": "AKI man.", "id": "0x0379", "name": "AKI MAN", "short_name": "AKI MAN", "nick": None, "height": 13, "weight": 142,
           "based_on": "0x0001", "source": {"game": "WCW/nWo Revenge", "code": "0x601"}, "looks": LOOKS, "size": 64,
           "moveset": MOVESET, "string_id": "aki_man", "music": 64, "class": "wrestler"})
    write(os.path.join(w, "Revenge", "aki_man", "photo.bin"), None, raw=photo_bin())
    write(os.path.join(w, "Other", "Badd Blood", "vader", "wrestler.json"),
          {"id": "0x0391", "name": "VADER", "short_name": "VADER", "nick": None, "height": 17, "weight": 350, "based_on": "viscera",
           "looks": LOOKS, "source": {"game": "WWF WarZone - Badd Blood (a WrestleMania 2000 mod)", "roster_index": 19}})
    # the player's own
    write(os.path.join(w, "Custom", "Rock On Austin", "wrestler.json"),
          {"based_on": "steve_austin", "name": "ROCK ON AUSTIN", "short_name": "ROA", "nick": "", "height": 14, "weight": 150,
           "music": 5, "video": 0, "voice": {"nickname": "The Mash-up", "catchphrases": ["Gimme a hell yeah!"]}}, indent=2)
    write(os.path.join(w, "Custom", "Rock On Austin", "Evil Twin", "wrestler.json"), {"based_on": "rock_on_austin", "name": "EVIL TWIN"}, indent=2)
    write(os.path.join(w, "Custom", "Copies", "Rock On Austin", "wrestler.json"), {"based_on": "the_rock", "name": "ROCK ON AUSTIN II"}, indent=2)
    write(os.path.join(w, "Custom", "broken", "wrestler.json"), None, raw=b'{"based_on": "the_rock", ')
    write(os.path.join(w, "Custom", "bad_looks", "wrestler.json"), {"based_on": "the_rock", "looks": [[0] * 37] * 4})
    write(os.path.join(w, "Custom", "long_name", "wrestler.json"),
          {"based_on": "the_rock", "name": "A NAME THAT IS FAR TOO LONG", "short_name": "ELEVEN CHARS", "nick": "seventeen letters"})
    write(os.path.join(w, "Custom", "nobody_base", "wrestler.json"), {"based_on": "no_such_man"})
    write(os.path.join(w, "Custom", "leftovers", "photo.bin"), None, raw=photo_bin())           # an orphan: files, no wrestler.json
    write(os.path.join(w, "_example", "wrestler.json"),
          {"about": "A template.", "based_on": "the_rock", "name": "MY WRESTLER", "short_name": "MINE", "nick": "", "height": 14,
           "weight": 150, "music": 5, "video": 0}, indent=2)
    write(os.path.join(w, "families.json"),
          {"families": [{"id": "austins", "variants": [{"wrestler": "steve_austin", "variant": 1}, {"wrestler": "steve_austin", "variant": 2},
                                                       {"wrestler": "aki_man", "variant": 1}]},
                        {"id": "undertaker", "variants": [{"wrestler": "undertaker", "variant": v} for v in (1, 2, 3, 4)] +
                                                         [{"wrestler": "undertaker_1999", "variant": v} for v in (1, 2, 3, 4)]}],
           "hidden": [{"wrestler": "triple_h", "variant": 2}]})
    write(os.path.join(g, "select_pages.json"),
          {"about": "The Superstar Select's pages.", "unlisted": "append",
           "pages": [{"name": "SUPERSTARS 1", "wrestlers": ["the_rock", "triple_h", "steve_austin", "undertaker", "caw_1"]},
                     {"name": "REVENGE", "rumble": False, "wrestlers": [{"game": "WCW/nWo Revenge"}]}]}, indent=2)
    write(os.path.join(g, "mod", "gen", "roster_groups.json"), {"dx": ["triple_h"], "face": ["the_rock", "steve_austin"]}, indent=2)
    write(os.path.join(g, "mod", "gen", "roster_ids.json"), {k[4:]: v for k, v in ROSTER.items() if k.startswith("@ID:")}, indent=2)
    # arenas
    a = os.path.join(g, "arenas")
    write(os.path.join(a, "my_arena", "arena.json"), {"name": "MY ARENA", "based_on": 13}, indent=2)
    write(os.path.join(a, "my_arena", "lighting.json"), {"key_color": [1.0, 0.9, 0.8], "exposure": 1.1}, indent=2)
    write(os.path.join(a, "my_arena", "files", "4E21.bin"), None, raw=b"\0" * 64)
    write(os.path.join(a, "raw98", "arena.json"), {"name": "RAW IS WAR '98 (WWE '13)", "based_on": 0, "game_arena": True,
                                                   "walls": {"x": [600, 700], "z_plus": [600, 650], "z_minus": [600, 640]},
                                                   "mini_still": "mini.png"}, indent=2)
    write(os.path.join(a, "no_json", "notes.txt"), None, raw=b"nothing")
    write(os.path.join(a, "_example", "arena.json"), {"name": "MY ARENA", "based_on": 13}, indent=2)
    write(os.path.join(a, "lighting_defaults.json"), {"0": {"exposure": 1.2}}, indent=2)
    # stories
    s = os.path.join(g, "stories")
    write(os.path.join(s, "rise.json"),
          {"title": "The Rise", "menu": "The Rise", "championship": "world", "cast": {"rival": "triple_h", "boss": ["undertaker", "kane"]},
           "start": "first",
           "nodes": {"first": {"chapter": "One", "pages": ["{player} meets {rival}."], "match": {"type": "single", "slots": ["player", "rival"]},
                               "branches": [{"if": "win", "next": "final"}, {"if": "lose", "next": "first"}]},
                     "final": {"match": {"type": "single", "slots": ["player", "boss"], "title": "world", "arena": "RAW IS WAR"},
                               "branches": [{"if": "win", "next": "end"}, {"next": "gameover"}]},
                     "island": {"match": {"type": "tag", "slots": ["player", "partner", "the_rock", "ROCK ON AUSTIN"]}}}}, indent=2)
    write(os.path.join(s, "bad.json"),
          {"menu": "A menu name that is much too long", "nodes": {"a": {"match": {"type": "single", "slots": ["player", "nobody_at_all"]},
                                                                      "branches": [{"next": "nowhere"}]}, "b": {"pages": []}}}, indent=2)
    write(os.path.join(s, "test_skip.json"), {"nodes": {"a": {"match": {}}}}, indent=2)
    return g
