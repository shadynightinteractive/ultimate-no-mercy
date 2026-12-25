# Roster Studio

A roster and content editor for Ultimate No Mercy's own folders: `wrestlers/`, `arenas/`, `stories/`,
`families.json`, `select_pages.json` and `mod/gen/roster_groups.json`.

It is a web page served from your own computer by one Python script. Python 3 (3.8 or later) and its standard
library are all it needs: no pip installs, no build step, no network.

## Run it

```
python tools/roster_studio/server.py --game-dir D:/path/to/game
```

Your browser opens at `http://127.0.0.1:8713/`. Ctrl+C in the console stops it.

| Option | What it does |
|---|---|
| `--game-dir <folder>` | The game folder (the one holding `wrestlers/`). Left out: the game this tool sits in, else the current folder |
| `--port <n>` | Another port (default 8713) |
| `--backups central` | Keep replaced files as dated copies in `<game>/_roster_studio_backups/` instead of `<file>.bak` beside them |
| `--no-browser` | Don't open the browser |
| `--check` | Print every problem found and stop. Exit code 1 when there is an error |

## What is in it

| Section | What you do there |
|---|---|
| Roster | Every wrestler folder as a select box: photo (`photo.png`, else `photo.bin` drawn, else initials), name, ID, game number, where he comes from, listed or unlisted, hidden, family. Search, filter by promotion folder or tag. Drag a box into a family, a select page or a group. New wrestler: from the template or as a copy |
| A wrestler | Every field of `wrestler.json`; the 38 looks fields for each of the four attires with copy and paste between them (and between wrestlers); the packed moveset and `moves.json` slot by slot; drop a picture, a theme or a Titantron video; `materials.json`; per-variant records, packed looks, WWE '13 models, voice |
| Arenas | `arena.json`, stage wall and banner videos, walls, entrance start, lighting with the game's five moods as starting points, `lighting_defaults.json` |
| Stories | Each story checked against `story.schema.json` and the compiler's rules; title, menu name, championship, start and cast edited in place; the flow of matches and branches drawn |
| Checks | Everything wrong in the game folder, in one list. Click a row to go there |

## How it saves

- **JSON**: written to `<file>.tmp`, the file there now copied to `<file>.bak`, then the `.tmp` put in its place
  in one step. A file is never left half-written.
- **Same bytes back**: a file that was written by `json.dump` (the importers' files) is written back in that exact
  form. Open and save without a change and nothing is written at all. Key order, BOM and line endings are kept.
- **Overrides**: a change to an imported or built-in wrestler is saved to `wrestler.override.json` as a JSON Merge
  Patch holding only what differs, as `tools/FORMATS_overrides.md` asks of an editor. Identity keys (`id`,
  `string_id`, `builtin`, `replaces`) are never written to one. A key put back to its `wrestler.json` value leaves
  the override; when nothing is left, the file is taken away (and kept as `.bak`). The switch at the top of a
  wrestler's page saves to `wrestler.json` instead: right for a wrestler you made yourself.
- **Media**: a dropped theme is saved as `theme.<ext>`, a video as `titantron.<ext>`, a stage video as
  `stage_wall.<ext>` or `stage_banner.<ext>`, the names the game looks for. The file it replaces becomes `.bak`.
- **Photos**: a dropped picture is cropped to a square from its centre and saved as `photo.bin` (64 x 64, 16
  colours, the format in `tools/wrestler_photo.py`: this is what the game shows) and as `photo.png`.
- **Unsaved changes**: named in the left rail. Leaving a page or closing the tab asks first.
- **Changed on disk**: if a file changed since the page loaded it, the save stops and asks.
- **What the game would refuse is not saved** unless you choose "Save anyway".

A note on backups and re-imports: the wrestlers README says a re-import leaves alone any folder that had a file
added. A `.bak` beside a file is such a file. If you rely on `content/reimport.txt` to refresh imported folders,
run with `--backups central`.

## Where each rule comes from

| What | Source it follows |
|---|---|
| What a `wrestler.json` may say, limits, what gets him skipped | `arcade_wrestlers.cpp` `read_one` (`NAME_BYTES` 0x15, `SHORT_BYTES` 0x0B, `NICK_BYTES` 0x11: 20, 10 and 16 bytes of text) |
| String IDs, game numbers, `~2` clashes, pinned numbers, `builtin`, `replaces`, nesting, removal by `stock_roster.json` | `arcade_wrestlers.cpp` `scan`, `clean_id`, `free_id` (the same FNV hash, so the numbers shown are the game's) |
| Overrides | `tools/wrestler_override.py`, rules O1 to O7 |
| Families, hidden, partial families, nesting | `tools/families_check.py`, rules F1 to F5, U1, N1 to N3, H1 to H3, G1 to G3, with the same messages |
| `moves.json` | `read_slots`, `slot_move`, `read_edits` |
| `materials.json` | `arcade_wrestlers_material_for_id` |
| Arenas and lighting | `arcade_arenas.cpp` `read_one`, `parse_lighting_json`, `apply_signature_venue_lighting`, `scan` |
| Stories | `arcade_stories.cpp` `check`, `scan_folder`, `who`, `lookup`; `story.schema.json` |
| The 38 looks offsets | `tools/handlers` `nomercy_game.py` `LOOK_OFFSETS` |

The family checks were compared with the game's own `families_check.py` on nine made-up cases and gave the same
files, families, hidden list and notes. The test suite repeats that when `UNM_FAMILIES_CHECK` names that file.

## What to know before trusting it

- **Looks field names.** The game's sources this tool was built from name three of the 38 fields: the body
  (byte 0x00), the entrance attire (0x09) and the photo (0x3C). The other 35 names are in the mod's `parts.c`,
  which was not available. Those 35 carry working names, marked with a `?` in the editor. The position and byte of
  every field are exact; only the words are provisional. Use "Rename fields" on the Looks tab, or write
  `caw_labels.json` beside `server.py` (`{"1": "Skin colour", ...}`), and your names replace them everywhere.
- **`select_pages.json`.** The exe file that reads it (`arcade_pages.cpp`) was not available. The checks follow
  the file's own "about" text and are warnings only. The file is looked for in the game folder, then in
  `wrestlers/`.
- **`arenas.json`, `mini_still` and screen overrides.** The arena reader supplied does not read any of them.
  `arenas.json` is offered as a text editor with safe saves if the file exists. Keys such as `mini_still` are kept
  untouched and edited under "Every other key".
- **Wrestler materials** are read by the game from `materials.json` in his folder (despite a comment that also
  mentions `wrestler.json`), so that is the file the studio writes.
- **Removal.** A built-in is shown as removed when a `stock_roster.json` names him and he has no folder. The
  second rule, from `content/firstrun.json`, needs `ri_builtins.h`, which was not available, and is not applied.
- **Built-in IDs** come from `stories/_roster.json`. Without it, from `mod/gen/roster_ids.json`, else from the copy
  in `data/`; names in capitals are then unknown and unknown story references become warnings.
- **Move libraries.** A `moves.json` ID such as `revenge:58` is checked for form only: the library files are game
  data and are not read.
- **A story's match type** that the compiler knows but the schema file does not (`3v3`, `lumberjack` ...) is a
  warning, not an error.

## Files

```
tools/roster_studio/
  server.py         the local server: API, safe writes, photos, media, the New Wrestler wizard
  validators.py     the game's reading rules in Python
  caw_schema.py     tables: the 38 looks fields, limits, lighting fields and moods
  static/           index.html, style.css, app.js (no libraries, nothing fetched)
  data/             fallbacks: roster_ids.json, roster_groups.json, story.schema.json, the two templates
  tests/            test_roster_studio.py, mockgame.py
  caw_labels.json   yours, once you rename a looks field
```

## Tests

```
python -m unittest discover -s tools/roster_studio/tests -v
```

71 tests, standard library only. Each builds a small made-up game folder in a temporary place and checks the
validators, the safe writes (same bytes back, `.bak`, no `.tmp` left, paths that try to leave the game folder) and
the server's API over real HTTP.

## Safety

The server listens on 127.0.0.1 only. It reads and writes nothing outside `--game-dir` (apart from
`caw_labels.json`), follows no link that leads out of it, and refuses any write that does not come from its own
page.
