# Ultimate No Mercy -- the developer guide (the source tree's README until the public release)

A native PC port of WWF No Mercy (N64) with the Ultimate No Mercy mod: the game's code converted to C++
(non-matching decompilation in progress), the mod (C), the importers that make wrestler and arena folders from the
player's own ROMs, a native renderer, the tests and the release pipeline.

## The three folders (2026-11-17)

| Folder | What |
|---|---|
| `source\` (this one) | everything the project made: a git repository, relative paths only, no game data. See `PUBLISHING.md` |
| `private\` (beside it) | never shared: the ROMs, the files extracted from them and everything our tools make from them, the third-party toolchain, build outputs, caches, test runs, notes. Linked into this tree at the paths the tools expect (`tools\layout\private_links.txt`, made by `tools\layout\link_private.ps1`; all git-ignored) |
| `game\` (beside it) | the playable install: `deploy.ps1` puts the build there, the importers write its wrestler folders. `$env:UNM_GAME` names another |

A fresh checkout: put the private folder beside it (or set `UNM_PRIVATE`) and run `tools\layout\link_private.ps1`.

## Do this

Open PowerShell in this folder:

| Command | Does |
|---|---|
| `.\build_mod.ps1` | builds the mod -> `mod\build\mod_six\nomercy_arcade.nrm` |
| `.\build_exe.ps1` | builds the game exe -> `exe\build\Ultimate No Mercy.exe` (first time ~10 min) |
| `.\build_test.ps1 -Movex` | builds the test-rig blob -> `mod\build\test6\arcade_test.bin` |
| `.\deploy.ps1` | backs up the game's current mod to `backups\<version>`, puts the new one in (`-Exe`: the exe too) |

## QA: testing in the real game

**Play Test Build.cmd** (double-click): the newest build, played by you in the QA copy of the game and recorded (`qa.ps1 -Record`); close the game when done.

`.\qa.ps1 <scenario>` plays a scenario in the exe and mod just built -- in its own copy of the game (`qa\game`; the
game itself is never touched) -- and checks it. A scenario (`qa\scenarios\<name>.json`; the format: the top of
`qa\qa_tool.py`) says the match: the two Superstars, costumes, arena, who controls each (the CPU or a scripted
controller), SPECIAL at the bell, other mod options, and what must be true (checks on the game's state, which the
exe writes 20 times a second). The mod's hidden QA mode sets the match up directly (no menus, no coins).
Each run: `qa\runs\<date>_<time>_<scenario>\` -- `report.txt` (PASS / FAIL, each check), `contact.png` (the
screenshots on one page), `shots\`, `state.csv`, the game's log. `python qa\qa_tool.py names` lists the
Superstars and arenas a scenario can name.

**The rule: nothing is called fixed until a scenario that showed the problem passes in the real game, and the
report and screenshots have been looked at.**

A new version: bump `version` in `mod\recomp\mod.toml` and the version line + changelog in `mod\README.txt`
(the player's "ARCADE README.txt"), build, deploy.

## What's where

| Folder | What |
|---|---|
| `mod\` | **the mod's source**: `src\` (C, runs inside the game), `gen\` (Python that makes data and headers), `recomp\mod.toml` (manifest, options), `README.txt` (player README + changelog), **`NOTES.md` (the technical notes: read first)**, `music\` (entrance themes: `<Superstar's name>.mp3`, built into the mod), `build\` (output; `content.bin`, `wmport.bin` are made by `gen\mkcontent.py` / `gen\wmport.py`) |
| `exe\` | the game exe: `WWFNoMercyRecomp\` (the PC port's source, our changes in), `patches\` (those changes as patches, and the CMake toolchain file), `commentary-sim\` (a desk test of the commentary director) |
| `six-engine\` | the six-man engine: `NoMercySix\` (its recomp project and ROM), `work\` (the scripts and data that made it; `db.pkl` is read by the mod build) |
| `libs\` | third-party sources: `AkiMods\` (mod linker script + headers), `N64Recomp\` (RecompModTool) |
| `roms\` | No Mercy Rev 1 and v1.0, the NoMercySix ROM, No Mercy Plus V3 (xdelta), WrestleMania 2000, WCW/nWo Revenge, WCW/nWo Revenge Redux (its release .zip or xdelta; optional: its entrance themes) |
| `commentary\` | `README.txt`: the commentary as a spreadsheet to edit -- the spreadsheet itself (`commentary.csv`, every line with its transcript), its clips and the transcripts are the developer's, in the private folder's `data\commentary_text\` (not published: a project decision); the game's recipe is `exe\WWFNoMercyRecomp\assets\commentary\wwe13\` (`tools\commentary\README.md`) |
| `data\` | inputs the generators read: files extracted from each game, No Mercy Plus unpacked, the WM2000 / Revenge ports' work and captures, commentary audio, RAM captures (`gen_data\`) |
| `rig\` | the headless test rig: `harness\` (Python; `rig.py`), `core\` (the parallel-n64 emulator core), `states\` (saved states) |
| `toolchain\` | python 3.10 (+ numpy, scipy, pillow), llvm-mingw, zig 0.13, cmake, ninja, ffmpeg, `bin\RecompModTool.exe`, `mingw\` (DirectX-Headers, FreeType); `env.ps1` puts them on PATH |
| `backups\` | each deployed version's mod + README, old crash reports, the old Linux build scripts |
| `scratch\` | made by scripts as they run (emulator work folders, temporary files): safe to delete |
| `nmpaths.py` | where every file is: the scripts name files by their old Linux paths and this maps them here |

## Python scripts

Run them with the toolchain's Python: `. .\toolchain\env.ps1` once in a PowerShell window, then `python mod\gen\x.py`.
A new script that reads project files starts with the same two lines the others have (they find `nmpaths.py`)
and names files through `nmp(...)`.

## Commentary

To edit it as a spreadsheet: `data\commentary_text\commentary.csv` (private; see `commentary\README.txt`); `python mod\gen\comcsv.py import`
then `.\deploy.ps1 -Commentary`. Below: the lower-level way.

The game's `commentary.pak` (+ `.1`, `.2`, `.3`) is the master copy of the commentary: every line JR and King can
say, what it's for, and its audio. To change it:

```
. .\toolchain\env.ps1
python mod\gen\compak.py unpack .. scratch\commentary          # -> lines.tsv, moves.tsv, clips\NNNN.ogg
#   edit lines.tsv (one row per line: clip, event, wrestler, speaker, weight, text, ...; compak.py's top explains
#   each field) -- delete rows to drop lines, change fields to re-file them
python mod\gen\compak.py add scratch\commentary new_line.wav   # a new clip (any audio file): prints its number
python mod\gen\compak.py pack scratch\commentary mod\build\commentary.pak
.\deploy.ps1 -Commentary                                        # backs up the game's pack, puts this one in
```
Unpacking and packing again gives the same files byte for byte. How the lines are chosen and played (timing,
who answers whom, splicing) is the exe's code: `exe\WWFNoMercyRecomp\src\main\commentary\director.cpp`.
What is worth saying, and what is true of the moment (match type, title, champion, object held, where it happened), comes from
`src\main\native\native_commentary.cpp`; a line asks for any of it in the conditions column of `lines.tsv` (`@tag,!@title`). A
line that names a match type, an object, a title or a place needs that condition, or it is said everywhere.
`python -I tools\commentary\move_table.py <ROM> <recipe folder> <native_comm_moves.inc>` makes the move names and kinds from the
ROM's move lists (`--check`: only compares); run it when a move is missing its name or is called as the wrong kind.
The commentary pack is built locally from the player's own disc images and is never shipped.
More lines from WWE games (not set up yet): Legends of WrestleMania's whole set is here (`data\commentary_audio\lowm\mp3`,
4794 clips, each titled with the game's own label; 1213 are in the pack). WWE '13: only the clips in the pack, its
soundbank layout (`wwe13\big.xml`) and vgmstream's source (`wwe13\vgm`); more needs the disc image again (the old
extraction scripts weren't kept). Speech-to-text: whisper.cpp's source is in `wwe13\wcpp` (to build with the
toolchain; its model, ggml-small.en, ~190 MB, to download). New clips are heard and kept by hand before they go in. (`mod\gen\mkcommentary.py` made the pack from the sorted
WWE '13 / Legends dialogue the first time; some of its inputs weren't kept, so it can't remake it from scratch.)

## The rule: change the game properly

Every change is made in the game's own code, properly. The game is C++ here (converted from the N64 game and proved), so
a feature or a fix changes that code: native C++ that takes over the game's own functions (below), data read natively,
drawing through the game's own draw paths. What isn't understood yet is reverse-engineered until it is.

Not accepted, anywhere in the project:
- patching over something instead of changing it (a patch or hook that corrects the game's result afterwards);
- drawing something new on top of something old (a menu over a menu, a model or picture over the game's, a second scene);
- hiding what the game draws instead of not making it (hiding triangles by position, covering a crowd);
- borrowing another feature's entries (menu kinds, labels, tables) for a new one: sharing the game's same item and
  patching over it. Copying something as a base is fine -- a copy of its own, owned by the new feature and built on
  until it is new (the menus copy the ROM's Multi Play definitions into their own block and add rows to the copy);
- a special case for one wrestler, arena or mode when the cause is general;
- developer-only switches as the way a feature reaches players;
- editing generated files (`lifted.cpp`) by hand.

Find the root cause and change the code that produces the behaviour; give new features entries, data and code paths of
their own; replace at the source what shouldn't be drawn or run. When something can't be done properly yet, it waits --
no stopgap ships. Older code that breaks this rule (the mod's MIPS patches among it) is being replaced the proper way
(docs/NATIVE_MIGRATION.md), and is never a pattern to copy.

## Changing the game natively

New features and fixes are written as native C++ in the exe, not as MIPS in the mod. To change what a game function does,
take over its converted version (one in `exe\WWFNoMercyRecomp\src\game\lifted.cpp`) with a **native override**:

1. Add it to `tools\lift\native_overrides.json`:
   `{"function": "func_8011D848", "native": "rumble_walk_in", "file": "native_rumble.cpp", "reason": "one line: why"}`.
   `function` is the converted function's entry (`func_X`, or a six-man stub's `rw_X`); `native` the C++ name of yours.
2. `python tools\lift\native_overrides.py apply` puts it in: in `lifted.cpp` the converted body becomes `game::orig::<name>`
   (unchanged, still the proved conversion) and the function's one `extern "C"` entry calls `native::<native>` with the same
   arguments; `src\game\lifted_overrides.h` declares both, with each override's file. Every way in reaches yours: converted
   callers (`lift_call(ctx, n64::X)`), translated callers, and calls through a pointer (the state table, `lift_pointer`), as
   they all go through that entry. `lift.py release` makes the same change, so a conversion night keeps the list.
3. Write `native::<native>` in `exe\WWFNoMercyRecomp\src\main\native\<file>` (picked up by the build, compiled with
   `lifted.cpp`'s arithmetic flags). `#include "lifted_overrides.h"`; call `game::orig::<name>(...)` for the game's own
   behaviour where you want it; read and write the game's memory with `lift_read32` / `lift_write16` ... (`lift_mem.h`);
   read the mod's settings with `recomp::mods::get_mod_config_value("nomercy_arcade", "<key>")`.

What is refused, and why:
* A function that isn't converted, proved and in this release, one the mods hook (`hooks.py`), one with a converted copy of
  the mod's (`modrep.py`), one with the port's additions, one in `lifted_changed.inc`, or one whose parameters are the
  named field types (not supported yet): `lift.py release` and `apply` stop with the reason.
* A `RECOMP_HOOK` / `RECOMP_HOOK_RETURN` / `RECOMP_PATCH` in the mod on a listed function: `build_mod.ps1` stops
  (`native_overrides.py check-mod`). The loader would put its own copy of the original MIPS at the entry, past the override.
* `apply` on a `lifted.cpp` that isn't a release: its text without overrides must have a SHA-1 in
  `tools\lift\known_releases.txt` (`lift.py release` adds each release it writes). A hand-changed `lifted.cpp` is never
  built on. Never edit `lifted.cpp` by hand.

What the proofs say: the random tester and the twins prove the converted original (they compile `candidates.json`'s text,
not `lifted.cpp`), so its proof stands; the override is ours and nothing claims it does what the game does. `lift.py
release` prints each override (function, native name, file, reason), and `lifted.cpp`'s header counts them. With an empty
list `apply` and `release` give exactly the text they gave before (checked 2026-11-28: `apply` byte-identical on main's
`lifted.cpp`; `release` with and without the mechanism byte-identical on the same inputs).

**Do not regenerate `lifted.cpp` until the next conversion night** (noted 2026-11-28): `lift.py release` on today's
inputs does not give main's release (86.73% against main's 93.43%: the mod's converted copies are stale against today's mod
build, and the tester's report here is 22 November's, older than the night main's release came from). Add overrides with
`apply`, which works on the committed release; the night's conversion is a task of its own.

### Functions the mod replaces: the originals tier

A function the mod replaces (a `RECOMP_PATCH`, an edited MIPS copy from `mod\gen\patches.py`, a replacement in a built
`.nrm`) is never converted by the normal run: converted callers would reach the conversion and skip the mod's version. To
take one over natively, its **original** has to be proved first. `LIFT_ORIGINALS=1` runs `lift.py candidates`, `fuzz`,
`too-few`, `reach` and `score` for those originals only, in files of their own (`tools\lift\candidates_orig.json`,
`tools\lift\fuzz\report_orig.txt`), to the same bar as every converted function (200,000 plain random tests, no
difference, every instruction reached by a compared test or shown dead by `unreach.py`, the read-set checker and rule B
with `LIFT_CHECK_READS=1`). Nothing of theirs reaches `candidates.json`, the counted figure or a release: `release` and
`twin` refuse to run with it, and the plain `score` shows them on a line of their own, "proved originals of mod-replaced
functions". A proved original becomes usable once the mod lets go of the function (its patch deleted); the score stops
counting one the mod no longer replaces, as the normal run then converts it.

Using a proved original once the mod's patch on it is deleted, without regenerating `lifted.cpp`:
1. In `tools\lift\native_overrides.json`, either add an override with `"tier": "original"` (your C++ at the function's entry,
   the proved original as `game::orig::func_X`), or put the name in `"release_originals"` (the proved original runs as the
   function itself; where `"bases"` lists it, the transformed text, its tables read through `lift_bases`).
2. `python tools\lift\lift.py origtier-release` writes `exe\WWFNoMercyRecomp\src\game\lifted_origtier.inc` from the tier's
   proofs only (and `lift_bases.h` when a based function is in it), and records its SHA-1 in `tools\lift\known_origtier.txt`.
   It refuses a function whose original (or transformed text) is not proved, that the mods as built still replace or hook,
   that `lifted.cpp` converts already, or that has the port's additions or hook calls.
3. `python tools\lift\native_overrides.py apply` adds one line to `lifted.cpp`, the `.inc`'s `#include` after
   `lifted_changed.inc`'s (its `undo` takes it out, so the release's SHA-1 is unchanged), and declares the tier's overrides
   in `lifted_overrides.h`. It refuses an `.inc` whose SHA-1 is not recorded. With no function in the `.inc` it adds nothing.
4. `build_mod.ps1` checks the mods as built (`native_overrides.py check-built`: the edited MIPS copies in
   `mod\build\patches\mod.S` and every `.nrm`'s replacements and hooks) besides the sources (`check-mod`): a function the port
   takes over must not be patched or hooked in either.

### Tables we move or enlarge: the table bases

`tools\lift\table_bases.py` is the relocated-table transform. `native_overrides.json` `"bases"` lists, per table, a C++ name,
the table's own address (`default`) and the `lui` instructions (by address, per function) that reach it. In each listed
function's converted text, every address literal those `lui`s reach is written `LIFT_BASE(<base>, <default>, <literal>)`,
which is `lift_bases.<base> + (<literal> - <default>)`; `lift_bases.<base>` starts at `<default>` (`lift_bases.h`), so with
nothing moved the function is the proved conversion, and the exe moves a table by setting its base. Which literals move is
worked out from the MIPS (the values each listed `lui` reaches through the function's flow; every other `lui` of the same
high half gives the values that stay), never from the value alone. A function is refused when a literal in its text is
both, or is in a moved table's 64 KB window and neither. Its proofs: `table_bases.py prove <folder>` compiles each
function's text and its transformed text with the bases fixed at their defaults and requires identical machine code, then
writes `candidates_bases.json`; `LIFT_BASES=1 lift.py fuzz` tests the transformed text (bases as variables, at their
defaults) against the translated original to the usual bar (`fuzz\report_bases.txt`).

## Known gaps

* `rig\core\win\parallel_n64_libretro.dll` is libretro's stock build: the old Linux core's memory-trace functions
  (`retro_trace_*`, used by research scripts in `six-engine\work`, `data\wmport`, `data\revport`) aren't in it.
* Not carried over from the old setup (only needed to remake the commentary splices / one data pack, not to
  build): `nmbank.pkl`, the `names\`, `leads\`, `elim\`, `names2\`, `ainames\` splice work, the whisper.cpp build.

## Custom stories

The game reads `stories\*.json` in the game folder (the exe's `exe\WWFNoMercyRecomp\src\main\arcade_stories.cpp`
compiles them when the Custom Story list opens: the same packs as `mod\gen\storyc.py`, byte for byte). The samples
are `mod\stories\*.json`; `build_mod.ps1` checks them and puts them, with `_roster.json` (the Superstars' names),
in `mod\build\stories\`, which `qa.ps1` and `deploy.ps1` copy to the game. Authoring guide: `mod\stories\README.md`.
The "Custom Story" picture is made by `mod\gen\labeltex.py` (letters cut from the ROM's own labels) -> `src\label_tex.h`.
