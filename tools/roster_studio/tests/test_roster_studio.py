#!/usr/bin/env python3
"""Roster Studio's tests: the validators, the safe writes and the server's API, each against a made-up game folder in a
temporary place. Python 3 standard library only.

    python -m unittest discover -s tools/roster_studio/tests -v
    python tools/roster_studio/tests/test_roster_studio.py

Set UNM_FAMILIES_CHECK to the game's own tools/families_check.py to also compare this tool's family checks with it,
message for message (it is skipped otherwise: that file is not part of Roster Studio).
"""
import base64
import importlib.util
import json
import os
import shutil
import sys
import tempfile
import threading
import types
import unittest
import urllib.error
import urllib.parse
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(HERE))
sys.path.insert(0, HERE)
import caw_schema as S          # noqa: E402
import mockgame                 # noqa: E402
import server                   # noqa: E402
import validators as V          # noqa: E402


class GameCase(unittest.TestCase):
    """a fresh mock game folder for every test"""

    def setUp(self):
        self.tmp = os.path.realpath(tempfile.mkdtemp(prefix="roster_studio_test_"))
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.game = mockgame.build(self.tmp)

    def path(self, *parts):
        return os.path.join(self.game, *parts)

    def load(self, *parts):
        with open(self.path(*parts), encoding="utf-8-sig") as f:
            return json.load(f)

    def raw(self, *parts):
        with open(self.path(*parts), "rb") as f:
            return f.read()

    def entry(self, roster, rel):
        return next(e for e in roster.entries if e["path"] == rel)


# ---- the game's small rules -------------------------------------------------------------------------------------------
class RulesTest(unittest.TestCase):
    def test_number_of_reads_what_strtoll_reads(self):
        for value, want in ((800, 800), ("0x0320", 0x320), ("800", 800), ("010", 8), ("0", 0), (" 12", 12), ("-5", -5),
                            ("", -1), ("12a", -1), ("0x", -1), (None, -1), (True, -1), (1.0, -1), ([], -1), ("1 ", -1)):
            self.assertEqual(V.number_of(value), want, value)

    def test_clean_id_is_the_roster_form(self):
        for value, want in (("Rock On Austin", "rock_on_austin"), ("  --The.Rock!! ", "the_rock"), ("rock_on_austin~2", "rock_on_austin~2"),
                            ("___", "wrestler"), ("", "wrestler"), ("Señor X", "señor_x"), ("A  B", "a_b"), ("D'Lo Brown", "d_lo_brown")):
            self.assertEqual(V.clean_id(value), want, value)

    def test_merge_patch_is_rfc_7386(self):
        base = {"name": "A", "nick": "N", "body": {"nm_size": 64, "frame": 1}, "looks": [[1], [2], [3], [4]]}
        patch = {"name": "THE LADY", "nick": None, "height": 8, "body": {"nm_size": 70}, "looks": [[9]]}
        self.assertEqual(V.merge_patch(base, patch),
                         {"name": "THE LADY", "body": {"nm_size": 70, "frame": 1}, "looks": [[9]], "height": 8})
        self.assertEqual(base["name"], "A")                      # (neither is changed)
        self.assertEqual(V.merge_patch({"a": 1}, [1, 2]), [1, 2])

    def test_diff_patch_is_the_smallest_patch_that_gives_the_edit(self):
        base = {"name": "A", "nick": "N", "body": {"nm_size": 64, "frame": 1}, "looks": [[1], [2]], "music": 5}
        edited = {"name": "B", "body": {"nm_size": 70, "frame": 1}, "looks": [[1], [3]], "music": 5, "video": 0}
        patch = V.diff_patch(base, edited)
        self.assertEqual(patch, {"nick": None, "name": "B", "body": {"nm_size": 70}, "looks": [[1], [3]], "video": 0})
        self.assertEqual(V.merge_patch(base, patch), edited)
        self.assertEqual(V.diff_patch(base, json.loads(json.dumps(base))), {})
        self.assertEqual(V.diff_patch({"a": 1}, {"a": True}), {"a": True})      # (1 and true are not the same JSON)

    def test_hex_strings(self):
        self.assertTrue(V.hex_ok("04" * 216, 216))
        self.assertTrue(V.hex_ok("04 " * 23, 23))
        self.assertFalse(V.hex_ok("04" * 215, 216))
        self.assertFalse(V.hex_ok("zz" * 23, 23))
        self.assertFalse(V.hex_ok(None, 23))

    def test_looks_table_has_the_games_38_offsets(self):
        fields = S.look_fields()
        self.assertEqual(len(fields), 38)
        self.assertEqual([f["offset"] for f in fields], S.LOOK_OFFSETS)
        self.assertEqual(fields[0]["key"], "body")
        self.assertEqual(S.LOOK_OFFSETS.index(0x09), next(f["index"] for f in fields if f["key"] == "entrance_attire"))
        self.assertEqual(S.LOOK_OFFSETS.index(0x3C), 37)
        self.assertEqual([f["key"] for f in fields if f["documented"]], ["body", "entrance_attire", "photo"])
        self.assertEqual((S.NAME_BYTES, S.SHORT_BYTES, S.NICK_BYTES), (0x15, 0x0B, 0x11))

    def test_look_labels_can_be_replaced(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "caw_labels.json")
            with open(p, "w") as f:
                json.dump({"1": "Skin colour", "2": {"label": "Head model", "group": "Head"}, "99": "x"}, f)
            fields = S.look_fields(p)
            self.assertEqual((fields[1]["label"], fields[1]["documented"]), ("Skin colour", True))
            self.assertEqual((fields[2]["label"], fields[2]["group"]), ("Head model", "Head"))
            self.assertFalse(fields[3]["documented"])


class WrestlerJsonTest(unittest.TestCase):
    def found(self, j, severity):
        return [(code, msg) for sev, code, msg in V.check_wrestler_json(j) if sev == severity]

    def codes(self, j, severity="error"):
        return [code for code, _ in self.found(j, severity)]

    def test_a_template_wrestler_is_clean(self):
        j = {"about": "x", "based_on": "the_rock", "name": "MY WRESTLER", "short_name": "MINE", "nick": "", "height": 14,
             "weight": 150, "music": 5, "video": 0}
        self.assertEqual(V.check_wrestler_json(j), [])

    def test_based_on_is_needed(self):
        self.assertEqual(self.codes({"name": "X"}), ["based_on"])
        self.assertEqual(self.codes({"builtin": "the_rock"}), [])
        self.assertEqual(self.codes({"based_on": 0}), ["based_on"])
        self.assertEqual(self.codes({"based_on": "0x0002"}), [])
        self.assertEqual(self.codes({"based_on": ["x"]}), ["based_on"])

    def test_names_longer_than_the_games_record_are_warned_of(self):
        ok = {"based_on": "the_rock", "name": "N" * 20, "short_name": "S" * 10, "nick": "K" * 16}
        self.assertEqual(self.codes(ok, "warning"), [])
        long = {"based_on": "the_rock", "name": "N" * 21, "short_name": "S" * 11, "nick": "K" * 17}
        self.assertEqual(self.codes(long, "warning"), ["name", "short_name", "nick"])
        self.assertEqual(self.codes(long), [])                    # (cut, never skipped)
        # the limit is in bytes (NAME_BYTES 0x15 with its 0): twenty two-byte letters don't fit
        self.assertEqual(self.codes({"based_on": "the_rock", "name": "É" * 11}, "warning"), ["name"])
        self.assertEqual(self.codes({"based_on": "the_rock", "nick": None}, "warning"), [])
        self.assertEqual(self.codes({"based_on": "the_rock", "name": 5}, "warning"), ["name"])

    def test_numbers_out_of_range_skip_him(self):
        for key, top in S.NUMBER_MAX.items():
            self.assertEqual(self.codes({"based_on": "the_rock", key: top}), [], key)
            self.assertEqual(self.codes({"based_on": "the_rock", key: top + 1}), [key], key)
            self.assertEqual(self.codes({"based_on": "the_rock", key: -1}), [key], key)
            self.assertEqual(self.codes({"based_on": "the_rock", key: None}), [] if key == "music" else [key], key)
            self.assertEqual(self.codes({"based_on": "the_rock", key: "0x10"}), [], key)
            self.assertEqual(self.codes({"based_on": "the_rock", key: 1.5}), [key], key)

    def test_looks_must_be_four_lists_of_38(self):
        good = [[0] * 38 for _ in range(4)]
        self.assertEqual(self.codes({"based_on": "the_rock", "looks": good}), [])
        self.assertEqual(self.codes({"based_on": "the_rock", "looks": good[:3]}), ["looks"])
        self.assertEqual(self.codes({"based_on": "the_rock", "looks": [[0] * 37] + good[1:]}), ["looks"])
        self.assertEqual(self.codes({"based_on": "the_rock", "looks": [[0] * 39] + good[1:]}), ["looks"])
        self.assertEqual(self.codes({"based_on": "the_rock", "looks": [[256] + [0] * 37] + good[1:]}), ["looks"])
        self.assertEqual(self.codes({"based_on": "the_rock", "looks": [[True] + [0] * 37] + good[1:]}), ["looks"])
        self.assertEqual(self.codes({"based_on": "the_rock", "looks": "x"}), ["looks"])

    def test_moveset_packed_variants_and_per_variant(self):
        base = {"based_on": "the_rock"}
        self.assertEqual(self.codes(dict(base, moveset="04" * 216)), [])
        self.assertEqual(self.codes(dict(base, moveset="04" * 200)), ["moveset"])
        self.assertEqual(self.codes(dict(base, packed_variants=["00" * 23] * 4)), [])
        self.assertEqual(self.codes(dict(base, costumes=["00" * 23] * 3)), ["costumes"])
        self.assertEqual(self.codes(dict(base, packed_variants=["00" * 22] * 4)), ["packed_variants"])
        self.assertEqual(self.codes({"builtin": "the_rock", "per_variant": [{}, {"name": "X", "height": 3}, {}, {}]}), [])
        self.assertEqual(self.codes({"builtin": "the_rock", "per_variant": [{}, {}, {}]}), ["per_variant"])
        self.assertEqual(self.codes({"builtin": "the_rock", "per_costume": [{}, {"height": 256}, {}, {}]}), ["per_costume"])
        self.assertEqual(self.codes({"builtin": "the_rock", "per_variant": [{}, {"name": 5}, {}, {}]}), ["per_variant"])

    def test_class_voice_and_unknown_keys(self):
        self.assertEqual(self.codes({"based_on": "x", "class": "Wrestler"}, "warning"), [])
        self.assertEqual(self.codes({"based_on": "x", "class": "luchador"}, "warning"), ["class"])
        voice = {"nickname": "N" * 21, "catchphrases": ["ok", "x" * 41], "signoff": "a\nb\nc"}
        self.assertEqual(len(self.codes({"based_on": "x", "voice": voice}, "warning")), 3)
        self.assertEqual(self.codes({"based_on": "x", "nmae": "TYPO"}, "info"), ["unknown_key"])

    def test_moves_json(self):
        slots = [[None, 0, 0, 0] for _ in range(292)]
        self.assertEqual(V.check_moves_json({"slots": slots}), [])
        self.assertTrue(V.check_moves_json({"slots": slots[:291]}))
        self.assertTrue(V.check_moves_json({}))
        for move in (12, "nomercy:12", "revenge:58", "revenge:126c_1270@940", "own:sharpshooter", "revenge:1@940/941", None):
            self.assertEqual(V.check_moves_json({"slots": [[move, 0, 1, 1]] + slots[1:]}), [], move)
        for move in (70000, 1.5, "revenge:1@x", "revenge:1@940/0"):
            self.assertTrue(V.check_moves_json({"slots": [[move, 0, 0, 0]] + slots[1:]}), move)
        self.assertTrue(V.check_moves_json({"slots": [[1, 0, 2, 0]] + slots[1:]}))
        self.assertTrue(V.check_moves_json({"slots": slots, "records": {"292": {"6": 1}}}))
        self.assertEqual(V.check_moves_json({"slots": slots, "records": {"c12": {"6": -3}}, "extra": [{"move": 5, "use": "legdrop"}]}), [])


# ---- the wrestlers folder ---------------------------------------------------------------------------------------------
class ScanTest(GameCase):
    def test_ids_numbers_and_clashes(self):
        r = V.Roster(self.game)
        rock = self.entry(r, "wrestlers/No Mercy/the_rock")
        self.assertEqual((rock["status"], rock["sid"], rock["number"]), ("stock", "the_rock", 1))
        aki = self.entry(r, "wrestlers/Revenge/aki_man")
        self.assertEqual((aki["status"], aki["sid"], aki["number"]), ("folder", "aki_man", 0x379))     # (his pinned number)
        self.assertEqual(self.entry(r, "wrestlers/Other/Badd Blood/vader")["number"], 0x391)
        first = self.entry(r, "wrestlers/Custom/Copies/Rock On Austin")
        second = self.entry(r, "wrestlers/Custom/Rock On Austin")
        self.assertEqual((first["sid"], second["sid"]), ("rock_on_austin", "rock_on_austin~2"))      # (the later one, by path)
        self.assertIn("id_clash", [c for _, c, _ in second["issues"]])
        numbers = [e["number"] for e in r.entries if e["number"]]
        self.assertEqual(len(numbers), len(set(numbers)), "every wrestler has a number of his own")
        for e in r.entries:
            if e["status"] == "folder" and e["path"].startswith("wrestlers/Custom"):
                self.assertNotIn(e["number"], {v for v in mockgame.ROSTER.values() if isinstance(v, int)})
                self.assertTrue(e["number"] & 0xFF and (e["number"] >> 8) <= 6, "a free number, groups 0-6")

    def test_numbers_are_the_same_every_time(self):
        a = {e["path"]: e["number"] for e in V.Roster(self.game).entries}
        b = {e["path"]: e["number"] for e in V.Roster(self.game).entries}
        self.assertEqual(a, b)

    def test_a_number_someone_has_is_not_taken_twice(self):
        mockgame.write(self.path("wrestlers", "Custom", "thief", "wrestler.json"), {"id": "0x0001", "based_on": "the_rock"})
        r = V.Roster(self.game)
        thief = self.entry(r, "wrestlers/Custom/thief")
        self.assertNotEqual(thief["number"], 1)
        self.assertIn("number_clash", [c for _, c, _ in thief["issues"]])
        self.assertEqual(r.sids["the_rock"], 1)

    def test_what_the_game_skips(self):
        r = V.Roster(self.game)
        for rel, code in (("wrestlers/Custom/broken", "json"), ("wrestlers/Custom/bad_looks", "looks"), ("wrestlers/Custom/nobody_base", "based_on")):
            e = self.entry(r, rel)
            self.assertEqual(e["status"], "skipped", rel)
            self.assertIn(("error", code), [(s, c) for s, c, _ in e["issues"]], rel)
        self.assertNotIn("wrestlers/_example", [e["path"] for e in r.entries])                   # (folders starting _ are passed over)

    def test_oversized_names_are_warnings(self):
        e = self.entry(V.Roster(self.game), "wrestlers/Custom/long_name")
        self.assertEqual(e["status"], "folder")
        self.assertEqual(sorted(c for s, c, _ in e["issues"] if s == "warning"), ["name", "nick", "short_name"])

    def test_removed_nested_and_orphaned(self):
        r = V.Roster(self.game)
        self.assertEqual([(s, n) for s, n, _ in r.removed], [("kane", 4)])                         # (the stock list names him; no folder)
        top, kid = r.sids["rock_on_austin~2"], r.sids["evil_twin"]
        self.assertEqual(r.nests, [(top, [kid])])
        self.assertEqual(r.orphans, ["wrestlers/Custom/leftovers"])
        self.assertEqual(self.entry(r, "wrestlers/Custom/Rock On Austin/Evil Twin")["nested_in"], "wrestlers/Custom/Rock On Austin")

    def test_based_on_by_name_still_works(self):
        mockgame.write(self.path("wrestlers", "Custom", "old_style", "wrestler.json"), {"based_on": "Steve Austin"})
        e = self.entry(V.Roster(self.game), "wrestlers/Custom/old_style")
        self.assertEqual((e["status"], e["based_on_number"]), ("folder", 2))

    def test_the_override_is_laid_over_before_he_is_read(self):
        folder = self.path("wrestlers", "Revenge", "aki_man")
        mockgame.write(os.path.join(folder, "wrestler.override.json"), {"name": "THE LADY", "nick": None, "id": "someone_else", "looks": [[0] * 38]})
        r = V.Roster(self.game)
        e = self.entry(r, "wrestlers/Revenge/aki_man")
        self.assertEqual(e["json"]["name"], "THE LADY")
        self.assertEqual(e["number"], 0, "one look in place of four: the game skips him")
        errs, warns = V.check_override(folder)
        self.assertEqual(errs, ['"looks" replaces the whole list: give all four variants (O2)'])
        self.assertEqual(warns, ['"id" is left out: a wrestler\'s identity is his folder\'s (O5)'])
        self.assertEqual(V.effective(folder)["id"], "0x0379")                                      # (O5)

    def test_without_roster_json_the_ids_come_from_the_frozen_table(self):
        os.remove(self.path("stories", "_roster.json"))
        r = V.Roster(self.game)
        self.assertEqual(r.sids["the_rock"], 1)
        self.assertEqual(r.roster_source, "mod/gen/roster_ids.json")
        os.remove(self.path("mod", "gen", "roster_ids.json"))
        self.assertIn("triple_h", V.Roster(self.game).sids)                                        # (this tool's own copy)


class FamiliesTest(GameCase):
    def check(self):
        r = V.Roster(self.game)
        return r, V.check_families(self.path("wrestlers"), r)

    def write_families(self, doc, *where):
        mockgame.write(self.path("wrestlers", *where, "families.json"), doc)

    def test_the_file_as_built(self):
        r, rep = self.check()
        self.assertEqual(rep.errors, [])
        self.assertFalse(rep.from_default)
        fams = {name: [(r.name(n), v) for n, v in vs] for _, name, _, vs in rep.families}
        # U1: the first wrestler's unlisted variants go at the family's end; another's keep a box of his own
        self.assertEqual(fams["austins"], [("steve_austin", 1), ("steve_austin", 2), ("aki_man", 1), ("steve_austin", 3), ("steve_austin", 4)])
        self.assertEqual(fams["aki_man"], [("aki_man", 2), ("aki_man", 3), ("aki_man", 4)])
        self.assertEqual(len(fams["undertaker"]), 8)
        # N1: a folder nested in a wrestler's folder joins his family
        self.assertEqual(fams["rock_on_austin~2"][-1], ("evil_twin", 4))
        # H3: a wrestler in no family with one variant hidden
        self.assertEqual(rep.hidden[r.sids["triple_h"]], 0b0010)
        self.assertEqual(fams["triple_h"], [("triple_h", 1), ("triple_h", 3), ("triple_h", 4)])
        self.assertTrue(any("big_show" in n and "(F1)" in n for n in rep.notes))

    def test_no_file_means_the_default_families(self):
        os.remove(self.path("wrestlers", "families.json"))
        r, rep = self.check()
        self.assertTrue(rep.from_default)
        self.assertEqual([name for _, name, _, _ in rep.families][:1], ["undertaker"])
        self.assertTrue(any("(F1)" in n for n in rep.notes))

    def test_malformed_families_are_errors(self):
        self.write_families({"families": [
            {"id": "x", "variants": "nope"},                                                              # F3
            {"variants": [{"wrestler": "the_rock"}, {"wrestler": "the_rock", "variant": 5}, {"wrestler": "ghost", "variant": 1}]},
            {"id": "a", "variants": [{"wrestler": "the_rock", "variant": 1}, {"wrestler": "the_rock", "variant": 1}]},   # F5
            {"id": "b", "variants": [{"wrestler": "the_rock", "variant": 2}, {"wrestler": "steve_austin", "variant": 1}]}],  # F4
            "hidden": [{"variant": 1}, {"wrestler": "aki_man", "variant": 7}, {"wrestler": "nobody"}]})
        r, rep = self.check()
        text = "\n".join(e for _, e in rep.errors)
        for tag in ('needs a "variants" list: left out (F3)', 'needs "wrestler" and "variant": left out (F3)', '"variant" must be 1-4',
                    "no variant left: left out (F3)", "is in it already: left out (F5)", "(F4: a wrestler is in one family)",
                    'needs "wrestler": not read (H1)', '"variant" must be 1-4: not read (H1)'):
            self.assertIn(tag, text)
        warned = "\n".join(w for _, w in rep.warnings)
        self.assertIn('no wrestler "ghost" now', warned)
        self.assertIn('no wrestler "nobody" now', warned)
        self.assertIn("only one variant", warned)

    def test_a_file_that_is_not_json_is_not_read(self):
        with open(self.path("wrestlers", "families.json"), "w") as f:
            f.write("{nope")
        r, rep = self.check()
        self.assertEqual(rep.errors, [("families.json", "isn't valid JSON: not read (F2)")])
        self.assertTrue(rep.from_default)

    def test_collections_files_are_read_after_the_folders_own(self):
        self.write_families({"families": [{"id": "late", "variants": [{"wrestler": "steve_austin", "variant": 3}, {"wrestler": "vader", "variant": 1}]}]}, "Other")
        self.write_families({"families": []}, "Custom", "Rock On Austin")          # (inside a wrestler's folder: never read)
        files = [os.path.relpath(p, self.path("wrestlers")).replace("\\", "/") for p in V.family_files(self.path("wrestlers"))]
        self.assertEqual(files, ["families.json", "Other/families.json"])
        r, rep = self.check()
        self.assertIn("(F4: a wrestler is in one family)", "\n".join(e for _, e in rep.errors))

    def test_unlisted_off_leaves_the_other_variants_out(self):
        doc = self.load("wrestlers", "families.json")
        doc["families"][0]["unlisted"] = "off"
        self.write_families(doc)
        r, rep = self.check()
        names = [name for _, name, _, _ in rep.families]
        self.assertNotIn("aki_man", names)
        self.assertEqual(len(next(vs for _, name, _, vs in rep.families if name == "austins")), 3)

    @unittest.skipUnless(os.environ.get("UNM_FAMILIES_CHECK"), "set UNM_FAMILIES_CHECK to the game's tools/families_check.py")
    def test_same_results_as_the_games_own_families_check(self):
        stub = types.ModuleType("wrestler_check")       # (the editor's wrestler_check.py: only what a given Known needs of it)
        stub.number_of, stub.clean_id, stub.lower_ascii = V.number_of, V.clean_id, V.lower_ascii
        sys.modules["wrestler_check"] = stub
        self.addCleanup(sys.modules.pop, "wrestler_check", None)
        spec = importlib.util.spec_from_file_location("families_check_original", os.environ["UNM_FAMILIES_CHECK"])
        fc = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(fc)
        for doc in (None, {"families": []}, {"hidden": [{"wrestler": "the_rock"}, "x", {"wrestler": "aki_man", "variant": 9}]},
                    {"families": [{"id": 5, "variants": "x"}, {"id": "c", "unlisted": "off", "variants": [
                        {"wrestler": "kane", "variant": 1}, {"wrestler": "big_show", "variant": "1"}, {"wrestler": "rock_on_austin~2", "variant": 2}]}]}):
            if doc is not None:
                self.write_families(doc)
            r = V.Roster(self.game)
            k = fc.Known()
            k.sids, k.whose, k.removed, k.builtin, k.nests, k.nest_notes = dict(r.sids), dict(r.whose), set(r.removed_numbers), set(r.builtin), list(r.nests), list(r.nest_notes)
            mine, theirs = V.check_families(self.path("wrestlers"), r), fc.check_families(self.path("wrestlers"), known=k)
            their_files = [x for x in theirs.files if not x[0].endswith("wrestler.override.json")]
            self.assertEqual((mine.files, mine.families, mine.hidden, mine.notes), (their_files, theirs.families, theirs.hidden, theirs.notes))


class OtherFilesTest(GameCase):
    def test_select_pages(self):
        r = V.Roster(self.game)
        issues, listed = V.check_pages(self.load("select_pages.json"), r, V.source_games(r))
        self.assertEqual([m for s, m in issues if s != "info"], [])
        self.assertEqual(listed[r.sids["the_rock"]], ["SUPERSTARS 1"])
        self.assertEqual(listed[r.sids["aki_man"]], ["REVENGE"])                                   # ({"game": ...}: everyone imported from it)
        self.assertNotIn(r.sids["vader"], listed)
        bad = {"unlisted": "sometimes", "pages": [{"name": "A NAME OF SIXTEEN", "wrestlers": ["ghost", {"game": "No Such Game"}, 5.5]}, "x", {"name": "", "wrestlers": 3}]}
        text = "\n".join(m for _, m in V.check_pages(bad, r, {})[0])
        for part in ('"unlisted" is "append"', "up to 15 fit", 'no wrestler "ghost" now', "No Such Game", "must be a string ID", 'needs a "name"', 'needs a "wrestlers" list'):
            self.assertIn(part, text)
        self.assertEqual(V.check_pages([], r, {})[0][0][0], "error")

    def test_groups_and_the_frozen_id_table(self):
        r = V.Roster(self.game)
        self.assertEqual(V.check_groups(self.load("mod", "gen", "roster_groups.json"), r), [])
        self.assertEqual([s for s, _ in V.check_groups({"dx": ["triple_h", "ghost", "triple_h"], "bad": "x"}, r)], ["warning", "warning", "error"])
        self.assertEqual(V.check_roster_ids(self.load("mod", "gen", "roster_ids.json")), [])
        self.assertEqual([s for s, _ in V.check_roster_ids({"a": 1, "b": 1, "c": 0, "Bad Id": 9})], ["error", "error", "warning"])

    def test_arenas(self):
        arenas, issues = V.scan_arenas(self.game)
        by = {a["folder"]: a for a in arenas}
        self.assertEqual(sorted(by), ["my_arena", "no_json", "raw98"])                             # (_example is passed over)
        self.assertEqual((by["my_arena"]["number"], by["raw98"]["number"]), (23, 24))              # (after the game's 10 and the 13 added)
        self.assertIsNone(by["no_json"]["number"])
        self.assertEqual(by["my_arena"]["info"]["replaced"], ["4E21.bin"])
        self.assertTrue(by["my_arena"]["has_lighting"])
        self.assertIn(("info", "unknown_key"), [(s, c) for s, c, _ in by["raw98"]["issues"]])      # ("mini_still": kept, not read)
        codes = lambda j: [c for s, c, _ in V.check_arena_json(j) if s != "info"]
        self.assertEqual(codes({"name": "MY ARENA", "based_on": 13}), [])
        self.assertEqual(codes({"based_on": 13}), ["name"])
        self.assertEqual(codes({"name": "X"}), ["based_on"])
        self.assertEqual(codes({"name": "X", "based_on": "13"}), ["based_on"])
        self.assertEqual(codes({"name": "N" * 28, "based_on": 13}), ["name"])
        self.assertEqual(codes({"name": "X", "based_on": 13, "game_arena": True}), ["game_arena"])
        self.assertEqual(codes({"name": "X", "based_on": 3, "game_arena": True, "walls": {"x": [50, 700], "z_plus": [600, 650], "z_minus": [600, 640]}}), ["walls"])
        self.assertEqual(codes({"name": "X", "based_on": 13, "match_start": "running"}), ["match_start"])
        self.assertEqual(codes({"name": "X", "based_on": 13, "no_stage": "yes"}), ["no_stage"])
        self.assertEqual(codes({"name": "X", "based_on": 13, "stage_wall": 5}), ["stage_wall"])

    def test_lighting(self):
        self.assertEqual(V.check_lighting({"key_color": [1, 0.9, 0.8], "exposure": 1.1}), [])
        for name, preset in S.LIGHTING_PRESETS.items():
            self.assertEqual(V.check_lighting(preset), [], name)
        sev = [s for s, _ in V.check_lighting({"key_color": [1, 2], "exposure": 9, "saturation": "high", "glow": 1})]
        self.assertEqual(sev, ["warning", "info", "warning", "info"])

    def test_stories(self):
        info = V.scan_stories(self.game)
        by = {s["file"]: s for s in info["stories"]}
        self.assertEqual(sorted(by), ["bad.json", "rise.json", "test_skip.json"])
        self.assertEqual([i for i in by["rise.json"]["issues"] if i[0] != "info"], [])
        self.assertFalse(by["test_skip.json"]["listed"])
        bad = "\n".join(m for s, _, m in by["bad.json"]["issues"] if s == "error")
        for part in ('a branch goes to "nowhere", which isn\'t a node', 'node "b" has no match', "24 letters at most", 'unknown Superstar or role "nobody_at_all"'):
            self.assertIn(part, bad)
        g = V.story_graph(self.load("stories", "rise.json"))
        self.assertEqual(g["start"], "first")
        self.assertEqual([(n["id"], n["reachable"]) for n in g["nodes"]], [("first", True), ("final", True), ("island", False)])
        self.assertEqual(g["nodes"][0]["branches"], [{"if": "win", "next": "final"}, {"if": "lose", "next": "first"}])

    def test_story_rules_one_by_one(self):
        r = V.Roster(self.game)
        errs = lambda st: [m for s, c, m in V.check_story(st, r) if s == "error"]
        ok = {"nodes": {"a": {"match": {}}}}
        self.assertEqual(errs(ok), [])
        self.assertEqual(errs([]), ["not a story (a JSON object)"])
        self.assertEqual(errs({}), ['no "nodes"'])
        self.assertEqual(errs({"nodes": {}}), ["no nodes"])
        self.assertEqual(len(errs(dict(ok, championship="heavyweight"))), 1)
        self.assertEqual(errs(dict(ok, championship="Women's")), [])
        self.assertEqual(errs(dict(ok, start="z")), ['start "z" isn\'t a node'])
        self.assertEqual(errs({"nodes": {"a": {"match": {"slots": ["player", "THE ROCK", "0x0002", "Rock On Austin", "-", {"id": "aki_man", "game_number": "0x0379"}]}}}}), [])
        self.assertEqual(len(errs({"cast": {"rival": "triple_h"}, "nodes": {"a": {"match": {"slots": ["rival", "enemy"]}}}})), 1)

    def test_the_schema_reader(self):
        schema, where = V.load_story_schema(self.game)
        self.assertIn("story.schema.json", where)
        self.assertEqual(V.schema_errors(self.load("stories", "rise.json"), schema), [])
        where_of = lambda st: [w for w, _ in V.schema_errors(st, schema)]
        self.assertEqual(where_of({"nodes": {"a": {"match": {"type": "single"}}}, "extra": 1}), ["$"])
        self.assertEqual(where_of({"nodes": {"a": {"match": {"type": "boxing"}}}}), ["$.nodes.a.match.type"])
        self.assertEqual(where_of({"nodes": {"a": {"match": {}, "retries": 16}}}), ["$.nodes.a.retries"])
        self.assertEqual(where_of({"nodes": {"a": {"match": {}, "scene": [{"raw": "XYZ"}]}}}), ["$.nodes.a.scene"])
        self.assertEqual(where_of({"nodes": {"a": {"match": {}, "scene": [{"if": "win", "then": [{"say": "hi"}], "else": [{"wait": True}]}]}}}), [])
        # 3v3 is now natively in the synchronized story.schema.json: zero warnings or errors
        found = V.check_story({"nodes": {"a": {"match": {"type": "3v3"}}}}, None, schema)
        self.assertEqual(found, [])
        mini = {"type": "object", "required": ["a"], "properties": {"a": {"oneOf": [{"type": "integer", "minimum": 1}, {"enum": ["x"]}]},
                                                                  "b": {"$ref": "#/$defs/t"}}, "additionalProperties": False, "$defs": {"t": {"type": "array", "maxItems": 1}}}
        self.assertEqual(V.schema_errors({"a": 3, "b": [1]}, mini), [])
        self.assertEqual(sorted(w for w, _ in V.schema_errors({"a": 0, "b": [1, 2], "c": 1}, mini)), ["$", "$.a", "$.b"])
        self.assertEqual([w for w, _ in V.schema_errors({}, mini)], ["$"])

    def test_diagnostics_count_everything(self):
        d = V.diagnostics(self.game)
        c = d["counts"]
        self.assertEqual((c["wrestlers"], c["skipped"], c["arenas"], c["stories"]), (10, 3, 3, 3))
        self.assertEqual(c["error"], sum(1 for i in d["issues"] if i["severity"] == "error"))
        where = {(i["area"], i["where"]) for i in d["issues"] if i["severity"] == "error"}
        self.assertIn(("wrestlers", "wrestlers/Custom/bad_looks"), where)
        self.assertIn(("arenas", "arenas/no_json"), where)
        self.assertIn(("stories", "stories/bad.json"), where)
        self.assertIn("orphan", [i["code"] for i in d["issues"]])


# ---- writing ----------------------------------------------------------------------------------------------------------
class SafeWriteTest(GameCase):
    def setUp(self):
        super().setUp()
        self.studio = server.Studio(self.game)

    def test_an_unchanged_importer_file_comes_back_byte_for_byte(self):
        for parts in (("wrestlers", "Revenge", "aki_man", "wrestler.json"), ("wrestlers", "families.json"), ("select_pages.json",), ("stories", "rise.json")):
            before = self.raw(*parts)
            out = self.studio.write_json(self.path(*parts), json.loads(json.dumps(self.load(*parts))))
            self.assertEqual((out["changed"], self.raw(*parts)), (False, before), parts)
            self.assertFalse(os.path.exists(self.path(*parts) + ".bak"), "nothing changed, so nothing to keep")

    def test_a_change_keeps_the_old_file_and_the_files_own_style(self):
        p = self.path("wrestlers", "Revenge", "aki_man", "wrestler.json")
        before = self.raw("wrestlers", "Revenge", "aki_man", "wrestler.json")
        j = self.load("wrestlers", "Revenge", "aki_man", "wrestler.json")
        j["name"] = "THE LADY"
        out = self.studio.write_json(p, j)
        self.assertEqual(out, {"changed": True, "backup": "wrestlers/Revenge/aki_man/wrestler.json.bak"})
        self.assertEqual(self.raw("wrestlers", "Revenge", "aki_man", "wrestler.json.bak"), before)
        self.assertFalse(os.path.exists(p + ".tmp"))
        self.assertEqual(self.raw("wrestlers", "Revenge", "aki_man", "wrestler.json"), (json.dumps(j, indent=1, ensure_ascii=False) + "\n").encode())
        self.assertEqual(list(self.load("wrestlers", "Revenge", "aki_man", "wrestler.json")), list(json.loads(before)))      # (key order kept)

    def test_number_like_keys_keep_the_files_order(self):
        p = self.path("arenas", "lighting_defaults.json")
        mockgame.write(p, {"10": {"exposure": 1}, "2": {"exposure": 1}, "1": {"exposure": 1}}, indent=2)
        browser_order = {"1": {"exposure": 1}, "2": {"exposure": 1.5}, "10": {"exposure": 1}, "30": {}}          # (as a browser hands it back)
        self.studio.write_json(p, browser_order)
        self.assertEqual(list(self.load("arenas", "lighting_defaults.json")), ["10", "2", "1", "30"])

    def test_bom_and_crlf_are_kept(self):
        p = self.path("wrestlers", "Custom", "long_name", "wrestler.json")
        with open(p, "wb") as f:
            f.write(b"\xef\xbb\xbf" + json.dumps({"based_on": "the_rock", "name": "X"}, indent=2).replace("\n", "\r\n").encode() + b"\r\n")
        self.studio.write_json(p, {"based_on": "the_rock", "name": "Y"})
        raw = self.raw("wrestlers", "Custom", "long_name", "wrestler.json")
        self.assertTrue(raw.startswith(b"\xef\xbb\xbf{\r\n  \"based_on\""))
        self.assertTrue(raw.endswith(b"}\r\n"))
        self.assertEqual(raw.count(b"\n"), raw.count(b"\r\n"))

    def test_hand_laid_out_files_get_the_compact_layout(self):
        p = self.path("hand.json")
        with open(p, "w") as f:
            f.write('{"pages": [\n  {"name": "A", "wrestlers": ["x", "y"]}\n]}\n')
        self.studio.write_json(p, {"pages": [{"name": "A", "wrestlers": ["x", "y", "z"]}], "looks": [[0] * 38]})
        text = self.raw("hand.json").decode()
        self.assertIn('{"name": "A", "wrestlers": ["x", "y", "z"]}', text)
        self.assertIn("[" + ", ".join(["0"] * 38) + "]", text)                                    # (38 numbers on one line)
        self.assertEqual(json.loads(text)["looks"], [[0] * 38])

    def test_a_failed_write_leaves_the_file_and_no_tmp(self):
        p = self.path("wrestlers", "families.json")
        before = self.raw("wrestlers", "families.json")
        with self.assertRaises(TypeError):
            self.studio.write_json(p, {"families": {1, 2}})                                       # (a set isn't JSON)
        self.assertEqual(self.raw("wrestlers", "families.json"), before)
        self.assertFalse(os.path.exists(p + ".tmp"))

    def test_central_backups_leave_the_folder_alone(self):
        studio = server.Studio(self.game, backups="central")
        p = self.path("wrestlers", "Revenge", "aki_man", "wrestler.json")
        out = studio.write_json(p, {"based_on": "the_rock"})
        self.assertTrue(out["backup"].startswith("_roster_studio_backups/wrestlers/Revenge/aki_man/wrestler.json."))
        self.assertEqual(sorted(os.listdir(os.path.dirname(p))), ["photo.bin", "wrestler.json"])
        self.assertNotIn("_roster_studio_backups", [e["path"] for e in V.Roster(self.game).entries])

    def test_paths_stay_inside_the_game_folder(self):
        for bad in ("../outside.json", "wrestlers/../../x", "/etc/passwd", "C:/Windows/x", "wrestlers//x", "a\x00b", None, 5):
            with self.assertRaises(server.ApiError, msg=bad):
                self.studio.resolve(bad)
        self.assertEqual(self.studio.resolve("wrestlers\\Revenge/aki_man"), self.path("wrestlers", "Revenge", "aki_man"))
        if hasattr(os, "symlink"):
            try:
                os.symlink(self.tmp, self.path("wrestlers", "way_out"))
            except OSError:
                return
            with self.assertRaises(server.ApiError):
                self.studio.resolve("wrestlers/way_out/x.json")

    def test_photo_bin_round_trip(self):
        colours = [(i * 16 & 0xF8, 255 - i * 16 & 0xF8, (i * 40) & 0xF8) for i in range(16)]
        rgba = b"".join(bytes(colours[(x // 4 + y // 4) % 16]) + b"\xff" for y in range(64) for x in range(64))
        photo = server.rgba_to_photo(rgba)
        self.assertEqual(len(photo), S.PHOTO_BYTES)
        back = server.photo_to_rgba(photo)
        # five bits a channel in the game's palette: the top five bits of every pixel survive
        self.assertEqual(bytes(b & 0xF8 for b in back[0::4]), rgba[0::4])
        self.assertEqual(bytes(b & 0xF8 for b in back[2::4]), rgba[2::4])
        self.assertEqual(server.photo_to_rgba(mockgame.photo_bin())[3::4], b"\xff" * 4096)
        many = bytes((x * 4 & 255, y * 4 & 255, (x * y) & 255, 255)[k] for y in range(64) for x in range(64) for k in range(4))
        self.assertEqual(len(server.rgba_to_photo(many)), S.PHOTO_BYTES)                          # (more than 16 colours: reduced)
        with self.assertRaises(ValueError):
            server.photo_to_rgba(b"short")
        png = server.png_rgba(64, 64, back)
        self.assertTrue(png.startswith(b"\x89PNG\r\n\x1a\n") and png.endswith(b"IEND\xaeB`\x82"))


# ---- the server -------------------------------------------------------------------------------------------------------
class ApiTest(GameCase):
    def setUp(self):
        super().setUp()
        self.labels = os.path.join(self.tmp, "caw_labels.json")
        self.httpd, self.studio = server.make_server(self.game, port=0, labels_path=self.labels)
        self.base = "http://127.0.0.1:%d" % self.httpd.server_address[1]
        t = threading.Thread(target=self.httpd.serve_forever, daemon=True)
        t.start()
        self.addCleanup(lambda: (self.httpd.shutdown(), self.httpd.server_close(), t.join(5)))

    def call(self, route, body=None, raw=None, headers=None, method=None):
        """-> (status, JSON or bytes, response headers)"""
        h = {"X-Roster-Studio": "1"} if (body is not None or raw is not None) else {}
        h.update(headers or {})
        data = raw if raw is not None else json.dumps(body).encode() if body is not None else None
        req = urllib.request.Request(self.base + route, data, h, method=method)
        try:
            with urllib.request.urlopen(req, timeout=20) as res:
                status, payload, rh = res.status, res.read(), res.headers
        except urllib.error.HTTPError as e:
            status, payload, rh = e.code, e.read(), e.headers
        if (rh.get("Content-Type") or "").startswith("application/json"):
            payload = json.loads(payload)
        return status, payload, rh

    def get(self, route):
        status, payload, _ = self.call(route)
        self.assertEqual(status, 200, payload)
        return payload

    def post(self, route, body, want=200):
        status, payload, _ = self.call(route, body)
        self.assertEqual(status, want, payload)
        return payload

    AKI = "wrestlers/Revenge/aki_man"

    def test_the_page_and_its_files_are_served(self):
        for route, kind, part in (("/", "text/html", b"Roster Studio"), ("/style.css", "text/css", b"--gold"), ("/app.js", "text/javascript", b"viewRoster")):
            status, body, headers = self.call(route)
            self.assertEqual(status, 200)
            self.assertTrue(headers["Content-Type"].startswith(kind))
            self.assertIn(part, body)
        self.assertEqual(self.call("/../server.py")[0], 404)
        self.assertEqual(self.call("/api/nothing")[0], 404)

    def test_state_and_schema(self):
        st = self.get("/api/state")
        self.assertEqual(os.path.realpath(st["game_dir"]), os.path.realpath(self.game))
        self.assertEqual(len(st["schema"]["look_fields"]), 38)
        self.assertEqual(st["schema"]["text_max"], {"name": 20, "short_name": 10, "nick": 16})
        self.assertTrue(all(st["has"].values()))

    def test_roster(self):
        r = self.get("/api/roster")
        by = {c["path"]: c for c in r["wrestlers"]}
        self.assertEqual(len(by), 13)
        austin = by["wrestlers/No Mercy/steve_austin"]
        self.assertEqual((austin["sid"], austin["number"], austin["status"], austin["promotion"]), ("steve_austin", "0x0002", "stock", "No Mercy"))
        self.assertEqual(austin["kinds"], ["builtin", "looks"])
        self.assertEqual(austin["family"]["id"], "austins")
        self.assertTrue(austin["family"]["head"] and austin["portrait"] and austin["imported"])
        self.assertEqual((austin["pages"], austin["groups"]), (["SUPERSTARS 1"], ["face"]))
        self.assertEqual(by["wrestlers/No Mercy/triple_h"]["hidden"], 2)
        self.assertEqual(by[self.AKI]["pages"], ["REVENGE"])
        self.assertEqual(by["wrestlers/Other/Badd Blood/vader"]["promotion"], "Other")
        self.assertEqual(by["wrestlers/Custom/broken"]["status"], "skipped")
        self.assertEqual(r["promotions"], ["Custom", "No Mercy", "Other", "Revenge"])
        self.assertEqual(r["games"], ["WCW/nWo Revenge", "WWF WarZone - Badd Blood (a WrestleMania 2000 mod)"])
        self.assertEqual([x["sid"] for x in r["removed"]], ["kane"])
        self.assertEqual(r["family_docs"][0]["path"], "wrestlers/families.json")
        self.assertIn("kane", r["builtins_without_folder"])

    def test_writes_need_the_studios_own_header_and_host(self):
        body = json.dumps({"path": self.AKI, "data": {}, "mode": "json"}).encode()
        req = urllib.request.Request(self.base + "/api/wrestler/save", body, {"Content-Type": "application/json"})
        with self.assertRaises(urllib.error.HTTPError) as cm:
            urllib.request.urlopen(req, timeout=20)
        self.assertEqual(cm.exception.code, 403)
        self.assertEqual(self.call("/api/state", headers={"Host": "evil.example"})[0], 403)
        self.assertEqual(self.load("wrestlers", "Revenge", "aki_man", "wrestler.json")["name"], "AKI MAN")

    def test_nothing_outside_the_game_folder(self):
        for route in ("/api/wrestler?path=../x", "/api/json?path=..%2F..%2Fetc%2Fpasswd", "/api/file?path=%2Fetc%2Fpasswd", "/api/arena?path=..", "/api/portrait?path=C:%5CWindows"):
            self.assertIn(self.call(route)[0], (400, 404), route)
        self.post("/api/json/save", {"path": "../evil.json", "data": {}}, 400)
        self.post("/api/json/save", {"path": "stories/notes.txt", "data": {}}, 400)
        self.assertFalse(os.path.exists(os.path.join(self.tmp, "evil.json")))
        self.assertEqual(self.call("/api/file?path=stories/_roster.json")[0], 404)                 # (only media is served)

    def test_wrestler_page_data(self):
        w = self.get("/api/wrestler?path=" + urllib.parse.quote(self.AKI))
        self.assertEqual((w["sid"], w["number"], w["status"], w["save_mode"]), ("aki_man", "0x0379", "folder", "override"))
        self.assertTrue(w["imported"])
        self.assertEqual(w["effective"], w["base"]["data"])
        self.assertFalse(w["override"]["exists"])
        own = self.get("/api/wrestler?path=" + urllib.parse.quote("wrestlers/Custom/Rock On Austin"))
        self.assertEqual((own["save_mode"], own["based_on_sid"]), ("json", "steve_austin"))
        self.assertEqual(len(own["based_on_looks"]), 4)                                           # (to start his own looks from)

    def test_saving_an_imported_wrestler_writes_an_override(self):
        w = self.get("/api/wrestler?path=" + urllib.parse.quote(self.AKI))
        before = self.raw("wrestlers", "Revenge", "aki_man", "wrestler.json")
        data = dict(w["effective"], name="THE LADY", height=8)
        del data["size"]
        out = self.post("/api/wrestler/save", {"path": self.AKI, "data": data, "mode": "override",
                                               "expect": {"json": w["base"]["mtime"], "override": w["override"]["mtime"]}})
        self.assertEqual((out["path"], out["keys"], out["changed"]), (self.AKI + "/wrestler.override.json", 3, True))
        self.assertEqual(self.load("wrestlers", "Revenge", "aki_man", "wrestler.override.json"), {"size": None, "name": "THE LADY", "height": 8})
        self.assertEqual(self.raw("wrestlers", "Revenge", "aki_man", "wrestler.json"), before)     # (the importer's file: untouched)
        again = self.get("/api/wrestler?path=" + urllib.parse.quote(self.AKI))
        self.assertEqual(again["effective"], data)
        self.assertEqual(V.effective(self.path("wrestlers", "Revenge", "aki_man")), data)
        # a key put back as wrestler.json has it leaves the override; with nothing left the file goes (kept as .bak)
        out = self.post("/api/wrestler/save", {"path": self.AKI, "data": again["base"]["data"], "mode": "override"})
        self.assertTrue(out["removed"])
        self.assertFalse(os.path.exists(self.path("wrestlers", "Revenge", "aki_man", "wrestler.override.json")))
        self.assertTrue(os.path.exists(self.path("wrestlers", "Revenge", "aki_man", "wrestler.override.json.bak")))

    def test_an_override_cannot_change_identity(self):
        w = self.get("/api/wrestler?path=" + urllib.parse.quote(self.AKI))
        out = self.post("/api/wrestler/save", {"path": self.AKI, "data": dict(w["effective"], id="new_id"), "mode": "override"}, 400)
        self.assertIn("O5", out["error"])
        self.assertFalse(os.path.exists(self.path("wrestlers", "Revenge", "aki_man", "wrestler.override.json")))

    def test_what_the_game_would_skip_is_not_saved(self):
        w = self.get("/api/wrestler?path=" + urllib.parse.quote(self.AKI))
        before = self.raw("wrestlers", "Revenge", "aki_man", "wrestler.json")
        for change in ({"looks": [[0] * 38] * 3}, {"looks": [[0] * 37] * 4}, {"height": 300}, {"moveset": "zz"}):
            out = self.post("/api/wrestler/save", {"path": self.AKI, "data": dict(w["base"]["data"], **change), "mode": "json"}, 422)
            self.assertEqual([i["severity"] for i in out["issues"] if i["severity"] == "error"], ["error"], change)
        self.assertEqual(self.raw("wrestlers", "Revenge", "aki_man", "wrestler.json"), before)
        self.post("/api/wrestler/save", {"path": self.AKI, "data": dict(w["base"]["data"], height=300), "mode": "json", "force": True})
        self.assertEqual(self.load("wrestlers", "Revenge", "aki_man", "wrestler.json")["height"], 300)

    def test_a_file_changed_on_disk_is_not_overwritten_blindly(self):
        w = self.get("/api/wrestler?path=" + urllib.parse.quote(self.AKI))
        mockgame.write(self.path("wrestlers", "Revenge", "aki_man", "wrestler.json"), dict(w["base"]["data"], name="CHANGED ELSEWHERE"))
        body = {"path": self.AKI, "data": dict(w["base"]["data"], name="MINE"), "mode": "json", "expect": {"json": w["base"]["mtime"]}}
        out = self.post("/api/wrestler/save", body, 409)
        self.assertTrue(out["conflict"])
        self.assertEqual(self.load("wrestlers", "Revenge", "aki_man", "wrestler.json")["name"], "CHANGED ELSEWHERE")
        body.pop("expect")
        self.post("/api/wrestler/save", body)
        self.assertEqual(self.load("wrestlers", "Revenge", "aki_man", "wrestler.json")["name"], "MINE")
        doc = self.get("/api/json?path=select_pages.json")
        mockgame.write(self.path("select_pages.json"), {"pages": []})
        self.post("/api/json/save", {"path": "select_pages.json", "data": doc["data"], "expect": doc["mtime"]}, 409)

    def test_live_validation(self):
        out = self.post("/api/validate", {"kind": "wrestler", "data": {"based_on": "the_rock", "name": "N" * 30, "looks": []}})
        self.assertEqual(sorted((i["severity"], i["code"]) for i in out["issues"]), [("error", "looks"), ("warning", "name")])
        fam = self.load("wrestlers", "families.json")
        fam["families"].append({"id": "dup", "variants": [{"wrestler": "steve_austin", "variant": 4}]})
        out = self.post("/api/validate", {"kind": "families", "path": "wrestlers/families.json", "data": fam})
        self.assertIn("F4", out["issues"][0]["message"])
        self.assertEqual(out["families"]["families"][0]["id"], "austins")
        self.assertEqual(self.load("wrestlers", "families.json")["families"][-1]["id"], "undertaker", "validating writes nothing")
        out = self.post("/api/validate", {"kind": "story", "data": {"nodes": {"a": {"match": {}, "branches": [{"next": "b"}]}}}})
        self.assertEqual(out["graph"]["nodes"][0]["branches"], [{"if": "", "next": "b"}])
        self.assertTrue(any("isn't a node" in i["message"] for i in out["issues"]))

    def test_saving_families_pages_and_groups(self):
        fam = self.load("wrestlers", "families.json")
        fam["families"][0]["variants"].append({"wrestler": "vader", "variant": 1})
        fam["families"][0]["unlisted"] = "off"
        fam["hidden"].append({"wrestler": "the_rock"})
        out = self.post("/api/json/save", {"path": "wrestlers/families.json", "data": fam})
        self.assertEqual(out["backup"], "wrestlers/families.json.bak")
        r = self.get("/api/roster")
        by = {c["sid"]: c for c in r["wrestlers"] if c["sid"]}
        self.assertEqual((by["vader"]["family"]["id"], by["the_rock"]["hidden"]), ("austins", 15))
        self.assertNotIn("aki_man", [f["id"] for f in r["families"]["families"]])                 # ("unlisted": "off")
        fam["families"].append({"id": "broken", "variants": [{"wrestler": "the_rock"}]})
        out = self.post("/api/json/save", {"path": "wrestlers/families.json", "data": fam}, 422)
        self.assertTrue(any("(F3)" in i["message"] for i in out["issues"]))
        pages = self.load("select_pages.json")
        pages["pages"].append({"name": "MINE", "wrestlers": ["vader", "rock_on_austin"]})
        pages["unlisted"] = "hide"
        self.post("/api/json/save", {"path": "select_pages.json", "data": pages})
        by = {c["sid"]: c for c in self.get("/api/roster")["wrestlers"] if c["sid"]}
        self.assertEqual((by["vader"]["pages"], by["evil_twin"]["pages"]), (["MINE"], []))
        self.post("/api/json/save", {"path": "mod/gen/roster_groups.json", "data": {"dx": ["triple_h", "vader"]}})
        self.assertEqual({c["sid"]: c["groups"] for c in self.get("/api/roster")["wrestlers"]}["vader"], ["dx"])
        self.post("/api/json/save", {"path": "mod/gen/roster_groups.json", "data": {"dx": "triple_h"}}, 422)
        # a families.json that isn't there yet is made where the game reads it
        self.post("/api/json/save", {"path": "wrestlers/Other/families.json", "data": {"hidden": [{"wrestler": "vader", "variant": 2}]}})
        self.assertEqual({c["sid"]: c["hidden"] for c in self.get("/api/roster")["wrestlers"]}["vader"], 2)

    def test_new_wrestler_from_the_template(self):
        out = self.post("/api/wrestler/new", {"source": "template", "collection": "Custom/Mine", "folder": "Stone Cold 99", "name": "STONE COLD 99", "based_on": "steve_austin"})
        self.assertEqual(out, {"path": "wrestlers/Custom/Mine/Stone Cold 99", "sid": "stone_cold_99"})
        j = self.load("wrestlers", "Custom", "Mine", "Stone Cold 99", "wrestler.json")
        self.assertEqual((j["based_on"], j["name"], j["short_name"], j["music"]), ("steve_austin", "STONE COLD 99", "MINE", 5))   # (the game's _example)
        card = next(c for c in self.get("/api/roster")["wrestlers"] if c["path"] == out["path"])
        self.assertEqual((card["sid"], card["status"], card["errors"]), ("stone_cold_99", "folder", 0))
        out = self.post("/api/wrestler/new", {"source": "template", "collection": "Custom", "folder": "Whatever", "id": "my_own_id"})
        self.assertEqual(self.load("wrestlers", "Custom", "Whatever", "wrestler.json")["id"], "my_own_id")
        self.assertEqual(next(c for c in self.get("/api/roster")["wrestlers"] if c["path"] == out["path"])["sid"], "my_own_id")

    def test_new_wrestler_refuses_what_would_clash_or_break(self):
        for req, status in (({"folder": "The Rock"}, 409), ({"folder": "aki man"}, 409), ({"folder": "x", "id": "steve_austin"}, 409),
                            ({"folder": "x", "id": "0x0005"}, 400), ({"folder": "_hidden"}, 400), ({"folder": "a/b"}, 400), ({"folder": ""}, 400),
                            ({"folder": "x", "collection": "../.."}, 400), ({"folder": "x", "based_on": "nobody_real"}, 400),
                            ({"folder": "Rock On Austin", "collection": "Custom"}, 409), ({"folder": "x", "name": "N", "collection": "Custom/Rock On Austin"}, 400),
                            ({"folder": "x", "source": "clone", "clone_path": "wrestlers/Custom/broken"}, 409)):
            out = self.post("/api/wrestler/new", dict({"source": "template", "collection": "Custom"}, **req), status)
            self.assertIn("error", out)
        self.assertEqual(len(self.get("/api/roster")["wrestlers"]), 13, "nothing was made")

    def test_clone_a_wrestler(self):
        mockgame.write(self.path("wrestlers", "Revenge", "aki_man", "wrestler.override.json"), {"name": "OVERRIDDEN", "height": 9})
        mockgame.write(self.path("wrestlers", "Revenge", "aki_man", "wrestler.json.bak"), {})
        out = self.post("/api/wrestler/new", {"source": "clone", "clone_path": self.AKI, "collection": "Custom", "folder": "Aki Two", "name": "AKI TWO"})
        self.assertEqual(out["sid"], "aki_two")
        j = self.load("wrestlers", "Custom", "Aki Two", "wrestler.json")
        self.assertNotIn("id", j)                                                                 # (his own number, not the original's pinned one)
        self.assertNotIn("string_id", j)
        self.assertEqual((j["name"], j["looks"], j["moveset"]), ("AKI TWO", mockgame.LOOKS, mockgame.MOVESET))
        self.assertEqual(sorted(os.listdir(self.path("wrestlers", "Custom", "Aki Two"))), ["photo.bin", "wrestler.json", "wrestler.override.json"])
        r = V.Roster(self.game)
        two = self.entry(r, "wrestlers/Custom/Aki Two")
        self.assertEqual((two["status"], two["json"]["name"], two["json"]["height"]), ("folder", "AKI TWO", 9))
        self.assertNotEqual(two["number"], 0x379)
        self.assertEqual(self.entry(r, self.AKI)["number"], 0x379)
        # a copy of a built-in's folder is a wrestler of his own, based on him
        self.post("/api/wrestler/new", {"source": "clone", "clone_path": "wrestlers/No Mercy/steve_austin", "collection": "Custom", "folder": "Austin Clone"})
        j = self.load("wrestlers", "Custom", "Austin Clone", "wrestler.json")
        self.assertEqual((j.get("based_on"), "builtin" in j), ("steve_austin", False))
        r = V.Roster(self.game)
        self.assertEqual(self.entry(r, "wrestlers/Custom/Austin Clone")["status"], "folder")
        self.assertEqual(self.entry(r, "wrestlers/No Mercy/steve_austin")["status"], "stock")

    def test_theme_and_titantron(self):
        q = "?path=" + urllib.parse.quote(self.AKI)
        out = self.call("/api/media/upload" + q + "&kind=theme&filename=My%20Song.OGG", raw=b"OggS-first")[1]
        self.assertEqual((out["file"], out["backups"]), ("theme.ogg", []))
        out = self.call("/api/media/upload" + q + "&kind=theme&filename=other.mp3", raw=b"ID3-second")[1]
        self.assertEqual((out["file"], out["backups"]), ("theme.mp3", [self.AKI + "/theme.ogg.bak"]))
        folder = self.path("wrestlers", "Revenge", "aki_man")
        self.assertEqual(sorted(n for n in os.listdir(folder) if n.startswith("theme")), ["theme.mp3", "theme.ogg.bak"])   # (one theme: the game takes theme.<anything>)
        self.assertEqual(self.raw("wrestlers", "Revenge", "aki_man", "theme.ogg.bak"), b"OggS-first")
        out = self.call("/api/media/upload" + q + "&kind=theme&filename=again.mp3", raw=b"ID3-third")[1]
        self.assertEqual(self.raw("wrestlers", "Revenge", "aki_man", "theme.mp3.bak"), b"ID3-second")
        self.call("/api/media/upload" + q + "&kind=video&filename=tron.mp4", raw=b"\0\0\0\x18ftypmp42")
        w = self.get("/api/wrestler" + q)
        self.assertEqual((w["files"]["theme"], w["files"]["video"]), ("theme.mp3", "titantron.mp4"))
        self.assertEqual(V.folder_files(folder)["video"], "titantron.mp4")
        for name, status in (("song.exe", 400), ("song", 400), ("movie.mp4", 400)):
            self.assertEqual(self.call("/api/media/upload" + q + "&kind=theme&filename=" + name, raw=b"x")[0], status, name)
        self.assertEqual(self.call("/api/media/upload" + q + "&kind=other&filename=a.mp3", raw=b"x")[0], 400)
        self.assertEqual(self.call("/api/media/upload?path=wrestlers/No%20Mercy&kind=theme&filename=a.mp3", raw=b"x")[0], 404)
        # previews: the whole file, and a part of it
        status, body, headers = self.call("/api/file?path=" + urllib.parse.quote(self.AKI + "/theme.mp3"))
        self.assertEqual((status, body, headers["Content-Type"]), (200, b"ID3-third", "audio/mpeg"))
        status, body, headers = self.call("/api/file?path=" + urllib.parse.quote(self.AKI + "/theme.mp3"), headers={"Range": "bytes=4-6"})
        self.assertEqual((status, body, headers["Content-Range"]), (206, b"thi", "bytes 4-6/9"))
        out = self.post("/api/media/delete", {"path": self.AKI, "kind": "video"})
        self.assertEqual(out["removed"], [{"file": "titantron.mp4", "backup": self.AKI + "/titantron.mp4.bak"}])
        self.assertIsNone(self.get("/api/wrestler" + q)["files"]["video"])
        self.assertFalse([n for n in os.listdir(folder) if n.endswith(".tmp")])

    def test_portrait(self):
        q = "?path=" + urllib.parse.quote(self.AKI)
        status, body, headers = self.call("/api/portrait" + q)                                    # (photo.bin drawn as a picture)
        self.assertEqual((status, headers["Content-Type"], body[:8]), (200, "image/png", b"\x89PNG\r\n\x1a\n"))
        self.assertEqual(self.call("/api/portrait?path=" + urllib.parse.quote("wrestlers/No Mercy/the_rock"))[0], 404)
        old = self.raw("wrestlers", "Revenge", "aki_man", "photo.bin")
        rgba = bytes((200, 40, 40, 255)) * 4096
        png = server.png_rgba(64, 64, rgba)
        out = self.post("/api/portrait", {"path": self.AKI, "rgba": base64.b64encode(rgba).decode(), "png": base64.b64encode(png).decode()})
        self.assertEqual(out["backups"], [self.AKI + "/photo.bin.bak"])
        self.assertEqual(self.raw("wrestlers", "Revenge", "aki_man", "photo.bin.bak"), old)
        new = self.raw("wrestlers", "Revenge", "aki_man", "photo.bin")
        self.assertEqual(len(new), S.PHOTO_BYTES)
        self.assertEqual(server.photo_to_rgba(new)[:4], bytes((206, 41, 41, 255)))                # (200, 40, 40 at five bits a channel)
        self.assertEqual(self.raw("wrestlers", "Revenge", "aki_man", "photo.png"), png)
        self.assertEqual(self.call("/api/portrait" + q)[1], png)
        self.post("/api/portrait", {"path": self.AKI, "rgba": base64.b64encode(b"tiny").decode()}, 400)
        self.post("/api/portrait", {"path": self.AKI, "rgba": "not base64!"}, 400)
        self.assertEqual(self.entry(V.Roster(self.game), self.AKI)["issues"], [])

    def test_moves_and_materials_files(self):
        slots = [[None, 0, 0, 0] for _ in range(292)]
        slots[5] = ["revenge:58", 0, 0, 1]
        self.post("/api/json/save", {"path": self.AKI + "/moves.json", "data": {"slots": slots}})
        self.assertEqual(self.get("/api/wrestler?path=" + urllib.parse.quote(self.AKI))["moves"]["data"]["slots"][5], ["revenge:58", 0, 0, 1])
        self.post("/api/json/save", {"path": self.AKI + "/moves.json", "data": {"slots": slots[:10]}}, 422)
        self.post("/api/json/save", {"path": self.AKI + "/materials.json", "data": {"roughness": 0.5, "rim": 1.2}})
        self.assertEqual(self.get("/api/wrestler?path=" + urllib.parse.quote(self.AKI))["materials"]["data"], {"roughness": 0.5, "rim": 1.2})

    def test_arenas(self):
        a = self.get("/api/arenas")
        self.assertEqual([(x["folder"], x["number"]) for x in a["arenas"]], [("my_arena", 23), ("no_json", None), ("raw98", 24)])
        self.assertTrue(a["lighting_defaults"]["exists"])
        one = self.get("/api/arena?path=arenas/raw98")
        self.assertEqual(one["arena"]["data"]["mini_still"], "mini.png")
        data = dict(one["arena"]["data"], name="RAW IS WAR", no_table=True)
        self.post("/api/json/save", {"path": "arenas/raw98/arena.json", "data": data, "expect": one["arena"]["mtime"]})
        saved = self.load("arenas", "raw98", "arena.json")
        self.assertEqual((saved["name"], saved["no_table"], saved["mini_still"]), ("RAW IS WAR", True, "mini.png"))      # (keys with no form are kept)
        self.post("/api/json/save", {"path": "arenas/raw98/arena.json", "data": {"name": ""}}, 422)
        self.post("/api/json/save", {"path": "arenas/my_arena/lighting.json", "data": S.LIGHTING_PRESETS["Outdoor stadium"]})
        self.post("/api/json/save", {"path": "arenas/lighting_defaults.json", "data": {"0": {"exposure": 1.3}, "5": {"saturation": 1.1}}})
        out = self.post("/api/arena/new", {"folder": "new_place", "name": "NEW PLACE", "based_on": 12})
        self.assertEqual(self.load("arenas", "new_place", "arena.json"), {"name": "NEW PLACE", "based_on": 12})
        self.post("/api/arena/new", {"folder": "new_place"}, 409)
        self.post("/api/arena/new", {"folder": "_x"}, 400)
        self.post("/api/arena/new", {"folder": "copy", "clone_path": "arenas/my_arena", "name": "THE COPY"})
        self.assertEqual(sorted(os.listdir(self.path("arenas", "copy"))), ["arena.json", "files", "lighting.json"])
        # a stage video; an arena.json that named another file is pointed at the new one
        mockgame.write(self.path("arenas", "copy", "arena.json"), {"name": "THE COPY", "based_on": 13, "stage_wall": "old_wall.webm"}, indent=2)
        res = self.call("/api/media/upload?path=arenas/copy&kind=stage_wall&filename=wall.mp4", raw=b"video")[1]
        self.assertEqual(res["file"], "stage_wall.mp4")
        self.assertEqual(self.load("arenas", "copy", "arena.json")["stage_wall"], "stage_wall.mp4")
        self.assertEqual(self.get("/api/arena?path=arenas/copy")["info"]["stage_wall"], "stage_wall.mp4")
        self.assertEqual(len(self.get("/api/arenas")["arenas"]), 5)

    def test_stories(self):
        s = self.get("/api/stories")
        self.assertEqual([x["file"] for x in s["stories"]], ["bad.json", "rise.json", "test_skip.json"])
        one = self.get("/api/story?path=stories/rise.json")
        self.assertEqual(len(one["graph"]["nodes"]), 3)
        self.assertIn({"where": "cast.rival", "value": "triple_h"}, one["refs"])
        data = one["story"]["data"]
        data["cast"]["rival"] = "vader"
        data["menu"] = "Vader's Rise"
        self.post("/api/json/save", {"path": "stories/rise.json", "data": data, "expect": one["story"]["mtime"]})
        self.assertEqual(self.load("stories", "rise.json")["cast"], {"rival": "vader", "boss": ["undertaker", "kane"]})
        data["cast"]["rival"] = "nobody_here"
        out = self.post("/api/json/save", {"path": "stories/rise.json", "data": data}, 422)
        self.assertTrue(any("unknown Superstar or role" in i["message"] for i in out["issues"]))
        self.assertEqual(self.load("stories", "rise.json")["cast"]["rival"], "vader")
        self.assertEqual(self.call("/api/story?path=wrestlers/families.json")[0], 400)

    def test_diagnostics(self):
        d = self.get("/api/diagnostics")
        self.assertEqual(d["counts"]["wrestlers"], 10)
        self.assertGreater(d["counts"]["error"], 0)
        self.assertEqual({"severity", "area", "code", "where", "message"}, set(d["issues"][0]))
        # fixing what is wrong makes the errors go
        mockgame.write(self.path("wrestlers", "Custom", "bad_looks", "wrestler.json"), {"based_on": "the_rock", "looks": mockgame.LOOKS})
        after = self.get("/api/diagnostics")
        self.assertEqual(after["counts"]["error"], d["counts"]["error"] - 1)
        self.assertEqual(after["counts"]["wrestlers"], 11)

    def test_renaming_the_looks_fields(self):
        out = self.post("/api/caw/labels", {"labels": {"1": "Skin colour", "4": "  "}})
        self.assertEqual((out["look_fields"][1]["label"], out["look_fields"][1]["documented"]), ("Skin colour", True))
        with open(self.labels, encoding="utf-8") as f:
            self.assertEqual(json.load(f), {"1": "Skin colour"})
        self.assertEqual(self.get("/api/state")["schema"]["look_fields"][1]["label"], "Skin colour")
        self.post("/api/caw/labels", {"labels": {"38": "x"}}, 400)

    def test_the_check_command(self):
        import contextlib
        import io
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            code = server.main(["--game-dir", self.game, "--check"])
        self.assertEqual(code, 1)
        self.assertIn("10 wrestlers (3 skipped)", buf.getvalue())
        self.assertIn("wrestlers/Custom/bad_looks", buf.getvalue())

    def test_story_creator_crud_import_and_prompt(self):
        # Catalog scan
        cat = self.get("/api/story/catalog")
        self.assertGreater(cat["counts"]["wrestlers"], 0)
        self.assertGreater(cat["counts"]["arenas"], 0)
        self.assertIn("survivor_4v4", [m["id"] for m in cat["match_modes"]])
        self.assertIn("rumble", [m["id"] for m in cat["match_modes"]])

        # AI Story Prompt generation (full catalog + filtered subset)
        p_all = self.post("/api/story/prompt", {"include_all": True})
        self.assertIn("How You Must Work With Me", p_all["prompt"])
        self.assertIn("player_entry", p_all["prompt"])
        self.assertIn("show_opening", p_all["prompt"])
        self.assertGreater(p_all["stats"]["wrestlers"], 0)
        p_filt = self.post("/api/story/prompt", {"include_all": False, "wrestler_ids": ["the_rock"], "match_types": ["single", "rumble"]})
        self.assertEqual(p_filt["stats"]["wrestlers"], 1)
        self.assertEqual(p_filt["stats"]["match_modes"], 2)

        # Create, edit, save, reopen, delete a custom story with Round 3 features
        created = self.post("/api/story/new", {"title": "Round 3 Gauntlet", "filename": "round3_gauntlet", "championship": "ic"})
        self.assertEqual(created["path"], "stories/round3_gauntlet.json")
        doc = self.get("/api/story?path=stories/round3_gauntlet.json")
        data = doc["story"]["data"]
        data["nodes"]["match_1"]["show_opening"] = {"when": "scene", "show_name": "RAW IS WAR", "subtitle": "WEEK 1", "theme": "raw", "ppv": False}
        data["nodes"]["match_2"] = {
            "chapter": "RUMBLE",
            "match": {"type": "rumble", "rumble_order": "fixed", "player_entry": 3, "entrants": 6, "in_ring": 4,
                      "slots": ["the_rock", {"who": "triple_h", "attire": 2, "control": "cpu"}, "player", "kane"]},
            "branches": [{"if": "win", "next": "end"}, {"next": "gameover"}],
        }
        data["nodes"]["match_1"]["branches"] = [{"if": "win", "next": "match_2"}, {"next": "gameover"}]
        self.post("/api/json/save", {"path": "stories/round3_gauntlet.json", "data": data, "expect": doc["story"]["mtime"]})
        reopened = self.get("/api/story?path=stories/round3_gauntlet.json")
        self.assertEqual([i for i in reopened["issues"] if i["severity"] == "error"], [])
        self.assertEqual(reopened["story"]["data"]["nodes"]["match_2"]["match"]["player_entry"], 3)
        self.post("/api/story/delete", {"path": "stories/round3_gauntlet.json"})

        # Import & Validate Story: distinguishes fatal errors from recoverable substitutions & never touches disk on validate
        bad_compat = json.dumps({
            "title": "Bad Compat", "menu": "Bad Compat",
            "nodes": {"n1": {"match": {"type": "rumble", "location": "boiler room", "entrants": 6, "player_entry": 9, "slots": ["player", "the_rock"]}}},
        })
        v_bad = self.post("/api/story/import/validate", {"raw": bad_compat})
        self.assertFalse(v_bad["ok"])
        self.assertTrue(any("backstage" in e["message"] for e in v_bad["errors"]))
        self.assertTrue(any("player_entry" in e["message"] for e in v_bad["errors"]))

        bad_arena_story = json.dumps({
            "title": "Missing Arena Story", "menu": "Missing Arena",
            "nodes": {"n1": {"match": {"type": "single", "arena": "uninstalled_arena", "slots": ["player", "the_rock"]}, "branches": [{"next": "end"}]}},
        })
        v_bad_arena = self.post("/api/story/import/validate", {"raw": bad_arena_story})
        self.assertFalse(v_bad_arena["ok"])
        self.assertTrue(any("not found among installed arenas" in e["message"] for e in v_bad_arena["errors"]))

        sub_story = json.dumps({
            "title": "Missing Pack Story", "menu": "Missing Pack",
            "nodes": {"n1": {"match": {"type": "single", "arena": "raw_is_war", "slots": ["player", "uninstalled_wrestler"]}, "branches": [{"next": "end"}]}},
        })
        v_sub = self.post("/api/story/import/validate", {"raw": sub_story})
        self.assertTrue(v_sub["ok"])
        self.assertTrue(v_sub["can_play_with_substitutions"])
        self.assertGreaterEqual(len(v_sub["substitutions"]), 1)
        saved = self.post("/api/story/import/save", {"raw": sub_story, "filename": "imported_sub_test"})
        self.assertEqual(saved["path"], "stories/imported_sub_test.json")
        self.assertTrue(os.path.isfile(self.path("stories", "imported_sub_test.json")))


if __name__ == "__main__":
    unittest.main(verbosity=2)
