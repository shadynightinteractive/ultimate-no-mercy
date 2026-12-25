# Menus as data: the menu system (design)

(menus, 2026-11-28. Status: phase 1 built and proved in play 2026-11-29 (section 8). Branch `menus`; it starts from the 0.87.0 hotfix work `svladder`.)

Why: a player's report against 0.87.0 -- picking Survivor Series played a Ladder Match, and the PLAYER page seemed to
change with the Teams row. The cause was structural. Our Survivor Series and Lumberjack rows were built by *lending*
the game's own entries: the settings rows (Teams / Team 1 / Team 2, LUMBERJACKS / PICKED) were Ladder Match's kinds
(labels 0x8525..0x8527), the Regular Survivor row a Pay Per View match type's label (0x852D), the Lumberjack row
0x852E, Arcade's Survivor row Custom Story's 0x852F, and the pictures were swapped into those labels while our page was
up. The game gives a row its match type from its label whenever the game itself confirms that row. The mod caught A and
Start on the settings rows, but L / R (the tabs to the page before / after: confirm_menu_item's second branch) reached
the game, which played the lent label's meaning, a Ladder match.

The decision taken from that report: no more lending. Menus become data, the way the base game, the roster and the
arenas already are. The stock game's menus are built from shipped data and look and play exactly as before. New modes
add rows and pages in that data, with entries of their own.

## 1. What the stock menus are (the model the data has to express)

All of this is ovl_c (the menus' overlay). Addresses are the ROM's as loaded. Sources: the converted code (`lifted.cpp`
names, `tools/lift/fields.json` for the structures) and the menus study of 2026-10-28.

| piece | where | what |
|---|---|---|
| screens | 43, records 0x80158360 + 0x138 x screen (`MenuScreen`: +4 cursor, +0x14 rows) | a page = a screen; 2 Multi Play, 3 Single Play, 4 Commissioner, 5 ARENA, 6 PLAYER, 7 MATCH, 21 RULES, 22 the championship list, ... |
| page table | 0x8014DFC8 + 8 x screen: { defs, u8 count } | each screen's row definitions |
| row definition | 0x16 bytes (`MenuRowDef`): x, y, word_4, links up / down / left / right (row indices), label, help text id, style, anim flags, linked item, action, word_14 | what a row is |
| rows | 0x88 bytes (`MenuRow`), built ONCE for all 43 screens when ovl_c starts (func_801067B4, from the page table) into the pool *0x80155624 | what is drawn and updated each frame |
| labels | u16; the high byte is the row's kind of drawing (draw_menu_row): 0x85xx a picture, 0xF0xx-0xF3xx a text id, 0x65xx an arena, 0x30xx a Superstar box, ... | |
| picture labels | 0x80147F80 + 4 x (label & 0xFF): { u16 file, u16 variant }, entries 0x8500..0x8530 only (from 0x8531 on, other tables: 0x80148044 is the ARENA list's) | read only by func_80123588 (the mod's copy already: `draw_superstar_row_photo_mod_copy`) |
| MATCH page kinds | 0x8014FDB0: 22 kinds { u16 label, u16 help } (0x851C..0x8531), followed at once by the row lists | read only by init_exhibition_page (func_8012D720) |
| MATCH page row lists | 0x8014FE08..: s8 kinds, -1 ends, one list per menu context (0 Exhibition, 1 Royal Rumble, 2 PPV, 3 Ladder, 4 Guest Referee, 5 / 6 Ironman / ..., 15, default) | init_exhibition_page |
| match-type meaning | set_match_type_from_row (func_8012D918): hard-coded label -> set-up bits (0x800A957C) and count (0x800A9582) by context | callers confirm_match_setup_item, the Start skip-ahead, do_menu_action |
| confirm | confirm_menu_item (func_80110C20): A / Start -> the row's action (run_menu_action; Start -> menu_start_skip_ahead); B -> back; L / R -> confirm_match_setup_item (the tabs) -- all only for a row whose definition's action is >= 0 | |
| cursor | move_menu_cursor (func_8010BE34): the definitions' links, past hidden rows | |
| look | styles 0x8014BA98 + 12 x style (quads, layer), picture variants 0x8014BE64 (quads), fades / light / slide in the row update, the cursor's glow, the frame and the tabs (func_80119F1C), sounds through the menus' sound word 0x8015B9E0 | |

Conversion state of the functions involved (0.87.0): converted in `lifted.cpp` -- init_exhibition_page,
set_match_type_from_row, confirm_match_setup_item, confirm_menu_item, move_menu_cursor, draw_menu_row,
place_and_draw_menu_row, run_menu_frame, the row builder; the mod's copies (modrep, `lifted_changed.inc`) -- the menus'
main loop (func_80111158), the picture-row drawer (func_80123588), the Start skip-ahead (hooked); translated (not
converted) -- do_menu_action (func_8010DAF8).

## 2. The data

### 2.1 Files

Shipped under `defaults\menus\` and copied to `menus\` beside the program by the packstamp rule (arcade_defaults.cpp:
a missing file comes from the default, an untouched old default is replaced, a player's edit is kept and the new default
is written beside it as `.new`). The game reads `menus\`.

| file | holds |
|---|---|
| `menus\pages.json` | the pages: one entry per page, by string ID (`multi_play`, `exhibition`, `pay_per_view`, `king_of_the_ring`, `ladder_match`, `guest_referee`, `ironman_match`, `survivor_series`, `lumberjack_match`, `versus`, ...) |
| `menus\kinds.json` | the row kinds: every match type the stock MATCH pages list (Single Match .. the PPV / KOTR / Ladder / Ironman types), and ours |
| `menus\pictures\` | a row's picture, by file name: a 128 x 32 or 96 x 32 PNG (made into the game's 4-bit picture format with a label's own palette at start-up), or none, and the row names a text (2.3) |

One format whatever the presentation: positions, styles and quads are the NO MERCY presentation's (2.4), kept apart
from what a row *is*.

### 2.2 A page

```json
{
  "id": "survivor_series",
  "screen": "match",                       // which of the game's pages draws it: "multi_play" (screen 2), "match" (screen 7) ...
  "context": "exhibition",                 // the menus' context it runs in (what PLAYER / ARENA / RULES and the remembered
                                           //  choices go by): the game's own, never a new number (2.6)
  "modes": ["regular", "arcade"],          // where the page is offered
  "rows": [
    { "kind": "tag_match", "mode": "survivor_series" },
    { "setting": "survivor.size" },
    { "setting": "survivor.team1_pick" },
    { "setting": "survivor.team2_pick" }
  ],
  "layout": "match_list"                   // the presentation's layout for it (2.4): stock pages have the game's own
}
```

A row is one of:
- `{"kind": <kind id>, "mode": <mode id or absent>}`: a match type, confirmed the game's way (A, Start, L / R), its
  meaning from the kind (2.3), with the mode's request armed (`survivor_series`, `lumberjack`: the teams.c /
  lumberjack.c request the mod already has);
- `{"page": <page id>}`: opens another page (Multi Play's rows; Arcade's Ladder Match row, which opens Ladder Match's
  own MATCH page);
- `{"setting": <setting id>}`: a value the page sets. LEFT / RIGHT or A change it. A confirm never takes it (its row
  definition has no action, the game's own "nothing to confirm"), so no press of any kind plays it as a match. Its
  picture is the value's own picture (one label per value, 2.3), so the row shows the setting as the game shows any
  picture row;
- `{"action": "back"}` and the stock actions the game's rows carry (kept as their action words for stock pages).

Settings are named in `kinds.json` too: `survivor.size` 2..8 (default F2's MEN A SIDE), `survivor.team1_pick` /
`team2_pick` Random / Select, `lumberjack.count` 2..30, `lumberjack.pick` Random / Select. Their values feed the mode's
request when its match row is confirmed. F2 keeps the defaults it has now.

### 2.3 A kind

```json
{ "id": "tag_match", "picture": "@rom:0x44A2", "help": 0,
  "match": { "context_any": { "bits": "0x2", "count": 4 } } }
{ "id": "ladder_single", "picture": "@rom:0x44A9",
  "match": { "context_any": { "bits": "0x41", "count": 2 } } }
{ "id": "survivor_series_row", "picture": { "text": "Survivor Series" }, "page": "survivor_series" }
{ "id": "survivor.size", "values": [2, 8], "default": "@config:survivor_size",
  "picture": { "text": "Teams: {n} on {n}" } }
```

- `picture`: `@rom:<file>` a picture the ROM has; a file in `menus\pictures\`; or `{"text": ...}` set in the labels'
  own lettering (the letters cut from the ROM's labels, as gen/labeltex.py does now for "Survivor Series"), made at the
  first start from the player's ROM, never shipped. A setting has one picture per value.
- `match`: the set-up bits and count by context. Only our kinds have it; a stock kind (`"stock": true`) keeps the
  game's own meaning, because the native set_match_type_from_row hands its rows to `game::orig::`. 3.4 shows the same
  matches.
- Each kind and each picture gets an entry of its own in the game-format tables the system builds (2.5). Nothing is
  shared with another page's kind.

### 2.4 The NO MERCY presentation

The default, and the only one in phase 1. It draws every page with the game's own code: its row building, row update
(fades, light, slide), the cursor and its glow, picture rows, styles and quads, the frame and tabs, sounds and timing.
The data says what a page *has*. The presentation's own block says where the game draws it:

```json
"nm": { "x": -85, "y": [-35, 18], "style": 2, "variant": 9, "links": "column" }
```

Stock pages' `nm` blocks are the ROM's numbers. A new page takes a stock page's layout by name (`"layout":
"match_list"`: one column, 18 apart, the MATCH page's style) and so looks like the game's own. Another presentation
can come later and read the same pages, kinds and settings. `nm` is the only part it would ignore.

### 2.5 How the game runs it: native C++ in the exe

The menu system is native C++ in the exe (the data side in `src\main\arcade_menus.cpp`, beside the other `arcade_*.cpp`;
the functions it takes over in `src\main\native\menus_*.cpp`). It follows the
project's rule for new work: native C++ taking over converted functions, data read natively, no MIPS patches, no mod
copies, no table lending, `lifted.cpp` never edited by hand.

**Reading the data.** At start-up (after packstamp's defaults are in place) the exe reads `menus\*.json` with the
JSON library it already uses, checks it (section 4), and keeps the result. The pictures named by text are made at the
first start from the player's ROM, where `arcade_firstrun_labels.cpp` already makes the labels' lettering.

**The tables, in the game's formats.** At each ovl_c load, before any page is built, the exe writes into memory it owns
inside the game's RAM (a block reserved for it at start-up), in the game's own formats:
1. **row definitions** per page (0x16-byte entries: place, links, label, help, style, action), and the page table
   entries for screens 2 and 7 pointing at them. The game's row builder builds its rows from these as from the ROM's;
2. **the kind table** (the game's 22 { label, help } entries unchanged, then ours) and **the row lists**, one per page;
3. **the system's picture table**, for our labels only (low bytes 0x31..0xFF, 207 free: { file, variant } as the
   game's), read by the native draw_menu_row. The game's own table at 0x80147F80 is left as the ROM has it. Our pictures
   are served as files (ids from the free ranges);
4. **the meaning table**: kind -> { context mask, set-up bits, count, entrants, mode request, page to open }.

**The functions it takes over.** These are the readers of those tables, and the places a row's meaning is decided. The
exe defines each one natively, starting from its converted C++ (already proved against the original) and changing only
where it reads a table and what it does with our kinds:

| function | the native version |
|---|---|
| init_exhibition_page (func_8012D720) | kinds and row list from the system's tables, the row list by the page asked for |
| set_match_type_from_row (func_8012D918) | the meaning from the meaning table, by kind (the stock entries are its own switch written out as data) |
| confirm_menu_item (func_80110C20) | A / Start on a setting row: its next value (the row's definition has no action, so the game's own code would do nothing); every other row the game's |
| confirm_match_setup_item (func_80110788) | a kind's `page` (open that page: Arcade's Ladder row) and `mode` (the request armed), then the game's own flow |
| move_menu_cursor (func_8010BE34) | LEFT / RIGHT on a setting row change its value (the row's label to the value's picture, the menus' option sound 0x404); otherwise the game's |
| draw_menu_row (func_80106B14) | a row whose label is one of the menu system's own pictures (low byte past the game's 0x30) is drawn natively: the picture-row path of the game's drawer (load_menu_picture_block, the label quad, the lit glow) with the file and variant from the system's table; every other row by game::orig, as now |

(Changed when nativeov landed, 2026-11-29. The plan was to override the picture-row drawer, func_80123588. But its
converted version is the mod's copy (`lifted_changed.inc`: draw_superstar_row_photo_mod_copy, the "photo files" patch),
and nativeov refuses a function with a mod copy or in `lifted_changed.inc`. Without the mod's copy it would be
translated only, which nativeov also refuses. So the override goes one level up, in draw_menu_row, the converted
dispatcher that hands every 0x85xx row to it. The game's picture table and the mod's copy stay as they are. Our labels
never reach them.)

**How a native version takes over: the port's native overrides (nativeov, on main since 282b8a86).** The menu system
uses that API:
- `tools/lift/native_overrides.json` lists the game functions the exe implements natively.
- For a listed function, lift.py makes `game::<name>` and its `func_X` wrapper forward to `native::<name>` (exe
  `src\main\native\`), and keeps the converted body as `game::orig::<name>`. Converted callers (direct C++ calls and
  `lift_call` alike), translated callers and calls through a function pointer all reach the native version.
  `lifted.cpp` is still written only by lift.py.
- The menu system's natives live in `src\main\native\native_menus.cpp`. For a stock row each one calls
  `game::orig::<name>` and does nothing of its own. So stock behaviour is the proved conversion itself, not a rewrite of
  it.
- A function the mod replaces or hooks, or one in `lifted_changed.inc`, can't be overridden (the mod loader would patch
  over it). That is why draw_menu_row is taken over rather than func_80123588 (above). menu_start_skip_ahead keeps the
  mod's hook; it calls set_match_type_from_row, which the override covers.
- Each native function counts its calls in the QA state, and every menus scenario requires the count to be above zero.

**The mod's side.** The mode requests stay where they are (teams.c survivor_arm / survivor_menu_set, lumberjack.c). The
native confirm writes the request into a small mailbox in the mod's memory (its address passed to the exe at start
through an import), and the mod arms the mode from it. PLAYER, ARENA, RULES, the select and the match need nothing new: a
page runs in a game context (`exhibition` for both of ours, as now).

### 2.5.1 Why not the mod's copies

Considered and dropped. That route would have edited MIPS copies of the same functions in the mod (RECOMP_PATCH /
gen/asmpatch.py), relocated the tables for them, and waited for modrep and the random tester to convert the copies. It
has two problems. Every copy of a function `lifted.cpp` has converted stays unreached by converted callers until a
conversion run drops the game's version (the hooking lesson). And it adds MIPS patches, which the project no longer
takes for new work. The native route reads the same tables with the same game code paths, and nothing waits on a
conversion run.

### 2.6 What is never done

- No game entry lent to our rows, no picture swapped into a game label, no game row list or definition written while
  our page is up, nothing given back on leaving. Our rows are ours; stock pages read stock entries all the time.
- No new menu context number: the contexts pick the game's remembered-settings slots and the RULES presets
  (reset_remembered_choices). A page runs in an existing one.
- No input filter: what a press does on a row comes from that row's own definition and kind.

## 3. Stock reproduced, and proved identical

1. **Tables, byte for byte.** With the shipped `defaults\menus\`, the built row definitions, kind table, row lists and
   label table equal the ROM's (QA `menus_tables_stock`: the mod compares them in game and reports any difference).
   Our entries come after the game's and change none of them.
2. **The native functions: no separate check.** For a stock row each native function hands the call straight to
   `game::orig::<name>`, the already-proved conversion, so no per-function random-input or side-by-side check is run.
   What they do with our kinds is proved by 4 and 5, and the reach counters show the natives are the ones running.
3. **Pages, pixel for pixel.** Every stock match-selection page (Multi Play, Exhibition, PPV, KOTR, Ladder, Guest
   Referee, Ironman, Arcade's Versus and Versus's Ladder page) shot at the same frames on 0.87.0 and on the new build, on
   each row, and compared pixel for pixel (qa.ps1 shots, the mismatch count reported). Also: each of them visited
   after ours, still identical.
4. **The same matches.** Every stock row confirmed with A, Start, L and R on both builds: the same set-up bits, count,
   next screen and remembered choices (QA word `mt_conf`, svladder).
5. **Our rows.** Survivor Series and Lumberjack, Regular and Arcade: A / Start / L / R from every row, several team sizes
   and lumberjack counts. The 0.87.0 behaviour is shown first, on a build of 0.87.0 with only the QA drivers added
   (svladder's `qa_m7_walk` / `qa_m7_key` / `qa_m7_row` and the `mt_conf` word). Then a player-1 run through the menus.

## 4. Players changing it

- Edit `menus\pages.json`: reorder, hide (`"hidden": true`), or add rows; add a page by copying one; give a row a
  picture (a PNG in `menus\pictures\` or a text). Remove a file to get the default back (packstamp).
- Checked at start-up: an unknown kind, setting or page, a page with no rows, more rows than the screen's row pool
  holds, a link to nowhere. The mistake is said in the start-up status window and the log, and that page falls back to
  its default. Never a crash, never a half-built page.
- Limits are the game's: a screen's rows come from one pool built at ovl_c's start (counted at build), picture labels
  0x8531..0x85FF, kinds past 22 up to 127 (s8).
- New modes (Survivor Series, Lumberjack, 3-on-3 tag next) are entries in these files plus the mode's own request
  code, nothing else.

## 5. Phases

| phase | scope | ships |
|---|---|---|
| 1 | the match-selection menus: Multi Play (Regular), Exhibition and every MATCH page (Exhibition, PPV, KOTR, Ladder, Guest Referee, Ironman), Arcade's Versus MATCH page; Survivor Series and Lumberjack native in Regular and Arcade; all their lending code removed (the lent 0x852D / 0x852E / 0x852F / 0x8525.. labels, the swapped pictures, the row-list writes, Arcade's per-frame row relabelling, Multi Play's copied definitions); the 0.87.0 fix | 0.87.1 |
| 2 | PLAYER, ARENA, RULES as data (the ARENA window of arena.c, the Survivor Series' own RULES) | later |
| 3 | the title, Single Play, Commissioner, Options, the championship list (Arcade's Survival / Custom Story / Versus rows: their own lending, 0x852D for good and 0x8517, goes then) | later |
| 4 | another presentation reading the same data | later |

Phase 1's order of work, with estimates (working days; QA runs share the two game slots):

| step | what | estimate |
|---|---|---|
| (a) | the six functions listed in native_overrides.json, their natives forwarding to `game::orig::` unchanged (behaviour identical by construction); the reach counters (QA state nat_menus / nat_calls) | 0.5 |
| (b) | the data: the stock pages, kinds and pictures written out from the ROM by a generator (defaults\menus), the native reader and its checks, the tables builder; proof 3.1 | 1.5 |
| (c) | the six functions reading the system's tables; proofs 3.3, 3.4 against 0.87.0 | 1 |
| (d) | Survivor Series and Lumberjack as data, Regular and Arcade (settings rows, their value pictures, the mailbox); proof 3.5 | 1 |
| (e) | every piece of the lending code removed from the mod (logic.c's lent labels, swapped pictures, row-list writes, Arcade's per-frame row relabelling, Multi Play's copied definitions, the Arcade Ladder row's definitions edit), everything run again, a player-1 run | 1 |

About 5 working days for phase 1, QA included. That is the native route's estimate. The mod-copy route (2.5.1) came
to about 8, plus a conversion run before its copies could even be reached. The new QA drivers of phase 1 are native C++
in the exe, like its pads and QA code. svladder's drivers in logic.c stay for the 0.87.0 repro, and are ported when
the code they drive is replaced.

## 6. Open points to settle in phase 1 (a)

- Settled in (a), measured in play (2026-11-29). A / Start on a MATCH row go confirm_menu_item -> the row's action ->
  do_menu_action (translated), which calls set_match_type_from_row itself. Only the L / R tabs go through
  confirm_match_setup_item. So a kind's page and mode are acted on in the native confirm_menu_item, which every press
  reaches. confirm_match_setup_item stays overridden for the tabs.
- The row pool's room: Multi Play with two more rows already fits (0.87.0). Count the pool before adding pages.
- Help texts for new rows (the stock match kinds have none): through the mod's text-id answer, or none in phase 1.
- The Start skip-ahead (menu_start_skip_ahead, converted with the mod's hook) calls set_match_type_from_row through
  its entry, so the native version covers it. The reach counter confirms it.
- nativeov's signatures, settled: `native::<name>` takes the converted function's own parameters (lifted_overrides.h).
- Game RAM for tables: less is needed than planned. Our MATCH pages are one column, like Exhibition's. Their rows can
  keep the screen's own definitions (links and places), because the native init page sets each row's label and help
  and hides the rest, and the native confirm decides what a press on our row does. Only Multi Play's two extra rows
  need definitions of their own in RAM: the row builder reads them at ovl_c's start. The mod already builds those in
  its own memory (`mp_defs`). Phase 1 keeps them there, with the system's own labels in place of the lent ones.

## 7. Phase 1 (b)-(e): the implementation plan (2026-11-29, after (a))

The concrete pieces, in order. Each step is proved before the next.

**(b) Data and the native reader.**
- `defaults\menus\menus.json` (packstamp copies it to `menus\menus.json`): `kinds` and `pages` as in 2.2 / 2.3.
- Decision within the design, phase 1 only: a stock page is declared, not written out: `{"id": "exhibition",
  "stock": {"context": 0}}`. It is the game's own rows read from the ROM's tables at run time, so it is identical by
  construction (proof 3.1 becomes "the stock pages' tables untouched"). Writing every stock page out as data, which
  makes stock rows editable too, is moved to phase 2, with PLAYER / ARENA / RULES. Pages and rows of ours are full data.
- Phase 1's own entries:
  - Multi Play rows `lumberjack_match` and `survivor_series` (labels 0x8531 / 0x8532), each opening its page.
  - The pages `lumberjack_match` (Single / Tag / Triple Threat, then LUMBERJACKS and PICKED) and `survivor_series`
    (Tag Match, then Teams, Team 1 and Team 2).
  - Arcade's `versus` page: the stock Exhibition rows, then `ladder_match` (opens Ladder Match's page),
    `lumberjack_match` and `survivor_series` (kinds whose meaning is the Lumberjack / Survivor Series request, played
    as F2's type).
- `src\main\arcade_menus.cpp`: reads and checks the file (section 4), builds the in-memory model and the system's
  picture table (label low byte -> { file, variant }; our label low bytes start at 0x31).
- The pictures: the files the mod already serves from label_tex.h (FILE_LJ_LABEL, FILE_SV_LABEL), plus one file id per
  setting value, served as fixed pictures (label_sv_size has one per size, label_sv_pick one per choice, label_lj_count
  one per count). There is no dynamic file content any more: a value change changes the row's label, never a file's
  picture.

**(c) The natives on it** (native_menus.cpp):
- init page: our page asked for (the native state set by confirm_menu_item when Multi Play's or Versus's row of ours
  is confirmed, cleared by any other Multi Play row and by the main pages) -> our rows' labels and help on the screen's
  first rows, the rest hidden (`+0x4A |= 1`), and the cursor on a row of the page. Otherwise `game::orig`.
- confirm_menu_item:
  - a setting row: A / Start give the next value. L / R / B do what they do on a row with no action (the game's
    `def action < 0` branch: nothing for A / Start / L / R, B goes back).
  - a type row of ours: the mode's request through the mailbox, then `game::orig`.
  - Multi Play's / Versus's row of ours: the page asked for, then `game::orig`.
- set_match_type_from_row: our type rows -> their kind's meaning (Survivor Series: tag 0x2, count 4; Lumberjack:
  single / tag / triple). Stock rows -> `game::orig`.
- move_menu_cursor: LEFT / RIGHT on a setting row -> the value, the row's label, sound 0x404.
- draw_menu_row: a 0x85xx label with low byte >= 0x31 -> the picture-row path of the game's drawer, natively. It is
  taken from the converted text (lifted_changed.inc draw_superstar_row_photo_mod_copy, about lines 21050-21100: the lit
  glow and prim colour; 21352-21410: load_menu_picture_block, the variant's quads, draw_label_quad), with the file and
  variant from the system's table. Anything else -> `game::orig`.
- The mailbox: a few words in the mod's memory (survivor size / picks, lumberjack count / pick / variant, the request
  bits), whose address the mod hands the exe once at start (a RECOMP_IMPORT). teams.c / lumberjack.c read the request
  from it.
- Proofs 3.3 / 3.4: every stock MATCH page and Multi Play shot and compared with 0.87.0's, and A / Start / L / R on
  their rows set up the same matches (mt_conf).

**(d) Survivor Series and Lumberjack native.**
- The data entries above, and the QA drivers native in the exe: the presses of svladder's qa_m7_walk / key / row,
  read from the mod's config.
- Proof 3.5: A / Start / L / R from every row in Regular and Arcade, Teams 2 / 5 / 8, lumberjacks 2 / 12 / 30.

**(e) The lending code removed from logic.c, all of it.**
- The lent labels LABEL_LJ (0x852E), LABEL_SV (0x852D), LABEL_SV_ARCADE (0x852F) and LJ_OPT_LABEL0.. (0x8525..)
  with their save / give-back.
- lj_page_data, sv_page_data and their writes of the row list 0x8014FE08.
- lj_opt_show / sv_opt_show (pictures swapped in the sprite cache) and the dynamic FILE_*_OPT0 contents.
- exh_lumberjack_slot / exh_survivor_slot / exh_ladder_slot (Arcade's per-frame relabelling of hidden rows) and
  exh_ladder_defs (its edit of the game's definitions).
- The pad handlers' row redirects (exh_*_pad, lj_regular_pad / sv_regular_pad), now done by the natives.
- multiplay_lj_defs keeps building Multi Play's two rows, with the labels 0x8531 / 0x8532.
- Then every menus, survivor and lumberjack scenario again, svladder's repro scenarios (now expected fixed: 0x2 and
  asked for from every row and press), and a player-1 Survivor Series through the menus.
- The championship list's own lending (Custom Story's 0x852F in Regular, the Versus row's 0x852D, 0x8517) stays for
  phase 3. It is not on a match-selection page.

## 8. Phase 1 (b)-(e) as built (2026-11-29)

Built and tested as one step: with the lending still in the mod, the natives and the mod would have written the same
tables, so (b) and (c) could not be proved alone.

**Data.** `mod/menus/menus.json` (packaged as `defaults\menus\menus.json`; `menus/**` is a player's path,
player_files.py). `kinds`: Multi Play's `lumberjack_match` / `survivor_series` (they open a page), the match types of our
pages (`lumberjack_single` / `_tag` / `_triple`, `survivor_tag`, Arcade's `versus_lumberjack_match` (F2's type) and
`versus_survivor_series` (F2's settings)), the settings (`survivor.size` 2..8, `survivor.team1_pick` / `team2_pick`,
`lumberjack.count` 2..30, `lumberjack.pick`: one picture file a value, `pictures.first_file` on) and Arcade's
`versus_ladder_match` (`"action": "ladder_match"`, Multi Play's own Ladder Match action). `pages`: our two MATCH pages,
Multi Play and Arcade's Versus as `"base": "stock"` (the game's rows, then ours), and the stock pages declared by context
(0 Exhibition, 1 Royal Rumble, 2 Pay Per View, 3 King of the Ring, 4 Guest Referee, 5 Ladder Match, 6 Ironman Match, 15).
The reader (`src/main/arcade_menus.cpp`, at start after the defaults are in place) checks every kind and page; a page that
does not check out is said in the start-up status window and the log and taken from the default file. Labels are given
in the file's order, one a kind and one a setting value, from 0x8531.

**The natives** (`src/main/native/native_menus.cpp`, seven overrides; build_menu_rows, func_801067B4 in ovl_c, added):
- build_menu_rows: in Regular, Multi Play's definitions -- the ROM's seven copied, ours after them (the column's place
  and links, the Exhibition action 0x0402, no help text) -- in the mod's block, its page table entry pointed there, before
  the game builds the rows. This is the "clean way" asked for: a block the mod owns (`menus_block`, 0x200 bytes in
  logic.c), its address told to the exe at every overlay load (`recomp_arcade_menus_share`). The ROM's table is never
  written.
- init_exhibition_page: a page of ours asked for (Multi Play's row of ours confirmed) in its context -> its rows' labels
  on the screen's first rows, in one column (the screen's own spacing), the rest hidden, the cursor on the remembered row
  if it is on the page; Arcade's Versus -> the game's own set-up first, ours after its rows. A stock page -> game::orig.
- set_match_type_from_row: a match type of ours -> its bits and count; else game::orig.
- confirm_menu_item: a setting -> A / Start its next value, B the game's, L / R nothing; a match type of ours -> the
  request in the mailbox, then game::orig (A goes to do_menu_action, Start to the skip-ahead, L / R to
  confirm_match_setup_item: all three ask set_match_type_from_row, which is ours); Multi Play's row of ours -> the page
  asked for, then game::orig; the Ladder Match action -> run_menu_action(0x040E) with Multi Play's Ladder row, the page
  built again (Ladder Match's), L / R nothing. A stock row confirmed on a main page, Multi Play or a MATCH page ends the
  request and the page asked for.
- move_menu_cursor: on a page of ours LEFT / RIGHT change a setting (label to the value's, sound 0x404) and otherwise
  stay (one column).
- draw_menu_row: a label of ours -> the picture-row path of the game's drawer, natively (the frame and glow when lit,
  wave_table_offsets, load_menu_picture_block, draw_label_quad), the file and variant from the kind.
- QA words: mn_tables (+0x2D8: the stock tables against the ROM -- kind table, row lists, picture table less 0x8517's
  entry (phase 3), Multi Play's and MATCH's definitions, their page entries; Multi Play's copy in the block against the
  ROM's), mn_state (+0x2DC), mn_drawn, mn_wrong (a row drawn on a page it is not on).

**The mod.** The lending code listed in 7 (e) is gone from logic.c, and so are exh_ladder_defs / exh_ladder_slot, the
pad handlers' redirects and multiplay_lj_defs. What stays: the modes' requests (teams.c, lumberjack.c), armed from the
mailbox when its number changes (only what the mailbox armed does its "none" end), the old rule that the request ends
on Multi Play, the title and the championship list, the Superstar Select's picks, and the QA drivers, which now read
the menu system's state from the block. storylist_file serves one fixed picture a setting value (0x4E28 .. 0x4E51).

**QA.** `qa/scenarios/gen_menus_e.py` writes the menus_e_* scenarios (every row of both pages x A / R / L / Start,
Regular; Arcade's three rows x the four presses; a stock tag match; Arcade's Single Match; the frame-shot pair for the
pixel compare, `qa/menus_pixels.py`). The exe's WCW_QA_SHOT_SCREENS keeps a run's frame shots to the listed menu screens.

**Proved in play (2026-11-29, runs 02:44 .. 06:50).**
- Tables: every menus_e run's mn_tables -- the kind table, the row lists, the picture table (less the championship list's
  0x8517 and, in Arcade, 0x852D entries: phase 3), Multi Play's and MATCH's definitions and their page entries (Multi Play's
  copy of its seven: as the ROM's but for the two links to our rows) -- equal the ROM's at every comparison.
- The same matches from A / Start / L / R on every row: all 53 menus_e scenarios PASS. Survivor Series page: Tag Match
  is the Survivor Series (0x2, asked for) from each press; Teams / Team 1 / Team 2 confirm nothing from any press (A and
  Start give the next value). Lumberjack page: Single 0x1, Tag 0x2, Triple Threat 0x4, the Lumberjack match asked for, from
  each press; LUMBERJACKS / PICKED confirm nothing. Arcade's Versus: Survivor Series 0x2 and Lumberjack Match (F2's type,
  0x1) asked for from each press; Ladder Match: A / Start open Ladder Match's page (a Ladder single, 0x41, played), L / R
  nothing.
- The repro fixed: R on Teams (0.87.0: 0x41), L on Teams (0x41), R on Team 1 (0x42), R on Team 2 (0x44): nothing
  confirmed; Arcade's R on Survivor Series (0.87.0: 0x108): 0x2, asked for.
- Team sizes 2, 5 and 8 set on the page by presses: the match that many a side.
- Lumberjack and Ladder themselves: lumberjack_menu PASS (the page, 12 lumberjacks, the match to its end); Arcade's Ladder
  Match row plays a Ladder single.
- A stock tag match: the Exhibition page's Tag Match gives the game's tag match (0x2), nothing of ours asked for.
- Pixels: the game's Exhibition MATCH page after the Lumberjack page (menus_e_px_after) against the same page with no
  page of ours before it (menus_e_px_before), frame by frame: 7 of 7 settled frames after are each the same as a frame
  before, pixel for pixel (a frame of the Lumberjack page against them: 29,290 pixels different at least).
- Player 1: survivor_menu_reg PASS (player 1 plays a Survivor Series reached through the menus).
- Not driven by the QA drivers here: a tag or triple threat match past its PLAYER page (their PLAYER row is two players',
  the select waits for player 2), the PPV / KOTR / Guest Referee / Ironman pages' pixels.
