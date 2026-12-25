# Phase C / D stride verification report

Scope: the 20 records named for Phase C (simulation) and Phase D (front end and scene) whose
strides were open in `docs/RDRAM_DECOUPLING_PLAN.md` section 4, plus every bulk clear, bulk copy
and pull point that `ref/` shows for them.

Rules followed:

- Ground truth is `ref/` only. Every size, stride, offset and call site below was read from the
  cited `file:line`. Every citation in this report was machine-checked against the files. A
  bare `:NNN` continues the file of the citation before it.
- A stride counts as **[verified]** only when a call site in `ref/*.cpp` / `ref/*.inc` indexes,
  steps, allocates, clears or copies the record with that literal (or a named constant equal to
  it). A field extent on its own is a lower bound, never a stride.
- Anything that cannot be proven that way is marked **[still unverified]**, with the lower bound
  that the named fields give and the reason the proof is missing.
- "Lower bound" = offset just past the last field named in `ref/nm_fields.h`.

## 1. Result at a glance

9 of the 20 strides are now proven from call sites; 11 remain open.

| # | Record | Stride / size | Status | Deciding citation |
|---|---|---|---|---|
| 1 | `StepContext` | >= 0x40 | **[still unverified]** | no allocation, clear or index in `ref/` |
| 2 | `AiRecord` | **0xB0** | [verified] | `ref/native_ringstage_cpu.inc:43` |
| 3 | `MenuScreen` | **0x138** | [verified] | `ref/native_rom_hook_orig_menus.cpp:655` |
| 4 | `TitleRecord` | **0x34** | [verified] | `ref/native_photos.cpp:1361` |
| 5 | `DrawObject` | >= 0x124 | **[still unverified]** | reached only through a pointer |
| 6 | `MatchObject` | **0xB4** | [verified] | `ref/native_rom_match.cpp:2110` |
| 7 | `Widget` | >= 0x139 | **[still unverified]** | no caller in `ref/` uses the view |
| 8 | `WallRecord` | **0x30** | [verified] | `ref/native_arena_walls.cpp:67` |
| 9 | `RopePush` | **0x28** | [verified] | `ref/native_rom_sixman_a.cpp:586` |
| 10 | `ControlHistory` | >= 0x38 | **[still unverified]** | no caller in `ref/` uses the view |
| 11 | `SlotExtras` | >= 0x8 | **[still unverified]** | no caller in `ref/` uses the view |
| 12 | `MoveRecord` | >= 0x68 | **[still unverified]** | reached only through a pointer |
| 13 | `RosterRecord` | **0x4E** | [verified] | `ref/native_rom_menus.cpp:5317` |
| 14 | `SaveImage` | >= 0x7019 | **[still unverified]** | total size is a run-time argument |
| 15 | `Looks` | **0x3F** | [verified] | `ref/native_rom_menus.cpp:5399` |
| 16 | `CostumeDescriptor` | >= 0x26E | **[still unverified]** | candidate 0x270 not tied to the record |
| 17 | `EffectRecord` | **0xF4** | [verified] (see note) | `ref/native_rom_match.cpp:1364` |
| 18 | `PictureFile` | header >= 0x11 | **[still unverified]** | variable-length file, no stride exists |
| 19 | `FreeBlock` | >= 0x10 | **[still unverified]** | no caller in `ref/` uses the view |
| 20 | `MeshPool` | >= 0x10 | **[still unverified]** | no caller in `ref/` uses the view |

Six of the nine proven strides belong to records that `ref/nm_native_structs_draft.h` still marks
`[unverified]`, and in all six the proven stride equals the draft struct's extent exactly, so the
draft layouts need no change, only a `static_assert(sizeof ...)` (section 5).

## 2. Evidence per record

### 2.1 `StepContext` -- [still unverified], lower bound 0x40

- Fields: `ref/nm_fields.h:1643`; view: `ref/nm_views.h:2033`; draft struct:
  `ref/nm_native_structs_draft.h:451` (size note at `:447`). Last named field `other_record_3`
  is a pointer at +0x3C, so the extent is at least 0x40.
- Every use in `ref/` receives the record's address as a routine argument and wraps it in a view:
  `ref/native_rom_hook_orig_hud.cpp:91`, `:602`; `ref/native_rom_hook_orig_states.cpp:312`,
  `:820`; `ref/native_rom_hook_orig_menus.cpp:192`; `ref/native_ringstage_copies.inc:716`,
  `:1093`.
- No site allocates it, clears it, copies it, or steps from one context to the next. The routine
  that fills it once per wrestler per frame is not among the supplied files.
- Consequence for the sync header: `StepContext` is synchronised over its named extent (0x40);
  if the real record is longer, the tail is not touched.

### 2.2 `AiRecord` -- [verified] 0xB0

- `ref/native_ringstage_cpu.inc:43`: `ai_records + (u32)(slot * 0xB0)`, immediately wrapped in
  an `AiRecordView` and published as the current record (`:52`).
- The same routine indexes wrestlers with `slot * 0x358` (`:39`), so the CPU-opponent record table is one record
  per match slot.
- The draft struct (`ref/nm_native_structs_draft.h:480`, size note `:478`) ends at +0xB0: the
  stride equals the named extent, there is no unnamed tail.
- Raw offsets that no field names are written inside the record: `at<s8>(0x12)`
  (`ref/native_ringstage_cpu.inc:56`) and `at<s32>(0x58)` (`:405`). Both fall in `gap_`
  members of the draft struct, which is why the sync header copies gap bytes instead of
  skipping them.

### 2.3 `MenuScreen` -- [verified] 0x138

- `ref/native_rom_hook_orig_menus.cpp:655`: `menu_records + (u32)(screen_idx * 0x138)` wrapped in
  a `MenuScreenView`, inside the loop over all screens; the page table beside it steps by 8
  (`:654`).
- `ref/native_rom_menus_widgets.cpp:270`-`:272`: comment "records are 0x138 bytes apart" and the
  loop `for (off = 0x3330; off >= 0; off -= 0x138)`. 0x3330 / 0x138 = 42, so 43 records, matching
  `kMenuScreenCount = 43u` (`ref/nm_constants.h:582`).
- Same stride through a field address: `menu_screen_cursor + sound_screen * 0x138`
  (`ref/native_rom_menus.cpp:590`) and `menu_screen_cursor + scr * 0x138`
  (`ref/native_rom_save_story.cpp:437`).
- The draft struct (`ref/nm_native_structs_draft.h:911`, size note `:906`) ends at +0x138.
- Not every screen record is reached through the table: `exhibition_screen_record` is addressed
  directly (`ref/native_rom_hook_orig_menus.cpp:172`).
- Raw offset +0x10 (no named field, a draft gap) is written at
  `ref/native_rom_hook_orig_menus.cpp:660`.

### 2.4 `TitleRecord` -- [verified] 0x34

- `ref/native_photos.cpp:1361`-`:1362`: `name_title_idx * 0x34` added to `title_records`, then
  read through `TitleRecordView`. Second site: `:1628`.
- Both sites bound the index with `< 7U` (`:1359`, `:1626`): at least 7 records are addressed.
- The draft struct (`ref/nm_native_structs_draft.h:1030`, size note `:1028`) ends at +0x34.

### 2.5 `DrawObject` -- [still unverified], lower bound 0x124

- Fields: `ref/nm_fields.h:426` (last: `word_120_u`, u32 at +0x120); view:
  `ref/nm_views.h:547`; draft struct: `ref/nm_native_structs_draft.h:1210` (size note `:1205`).
- Callers only follow a bone's pointer to it; nothing indexes a table of draw objects.
- Do not confuse it with the 0x128 step at `ref/native_rom_hook_orig_menus.cpp:642`: that loop
  walks the pooled menu-row objects (an embedded bone plus an in-use word), a different record.

### 2.6 `MatchObject` -- [verified] 0xB4

- `ref/native_rom_match.cpp:2110`-`:2111`: `obj_idx * 0xB4` added to `match_objects`, then used
  through `MatchObjectView`.
- Table walk with a fixed count: `obj_ptr += 0xB4` while `obj_idx < 7`
  (`ref/native_rom_match.cpp:2182`-`:2183`): 7 records.
- Further sites: `ref/native_rom_sixman_a.cpp:152`; `ref/native_ringstage_copies.inc:1115`,
  `:1179`, `:1238`; field-address form at `ref/native_rom_match.cpp:2055`.
- The draft struct (`ref/nm_native_structs_draft.h:560`, size note `:558`) ends at +0xB4.

### 2.7 `Widget` -- [still unverified], lower bound 0x139

- Fields: `ref/nm_fields.h:1749` (last: `delay`, u8 at +0x138); view: `ref/nm_views.h:2178`;
  draft struct: `ref/nm_native_structs_draft.h:975` (size note `:973`).
- No file in `ref/` constructs a `WidgetView` or indexes a widget pool; widgets are created and
  driven only through routine calls whose bodies are not supplied.
- The lower bound is odd (0x139), so the true record must be longer than the named fields, but
  `ref/` does not say by how much.

### 2.8 `WallRecord` -- [verified] 0x30

- `ref/native_arena_walls.cpp:67`: `constexpr u32 REC_SIZE = 0x30u;`, described at `:29` as
  "one 0x30-byte wall quad".
- The constant is used to allocate one record (`:174`, `:270`), to copy one record word by word
  (`:179`), to clear one (`:273`) and to test whether an address lies inside a record (`:253`).
- The draft struct (`ref/nm_native_structs_draft.h:677`, size note `:675`) ends at +0x30.
- Wall records are linked (`next` at +0x2C), not stored as one contiguous table: 0x30 is the
  record size, and no caller steps through them by adding 0x30.

### 2.9 `RopePush` -- [verified] 0x28

- `ref/native_rom_sixman_a.cpp:586`-`:587`: `rope_push_kind + (side * 3 + strand) * 0x28u`
  wrapped in a `RopePushView`.
- Loop bounds `side < 4` (`:583`) and `strand < 3` (`:584`): 12 records.
- The draft struct (`ref/nm_native_structs_draft.h:654`, size note `:652`) ends at +0x28.

### 2.10 `ControlHistory` -- [still unverified], lower bound 0x38

- Fields: `ref/nm_fields.h:414`; view: `ref/nm_views.h:530`; draft struct:
  `ref/nm_native_structs_draft.h:706` (size note `:704`, lower bound 0x36).
- A second, partial view of the same record names a u16 at +0x36
  (`ref/nm_fields.h:3740`), which raises the lower bound from 0x36 to 0x38.
- No caller in `ref/` uses either view or indexes the table.

### 2.11 `SlotExtras` -- [still unverified], lower bound 0x8

- Fields: `ref/nm_fields.h:2381`; view: `ref/nm_views.h:2926`; draft struct:
  `ref/nm_native_structs_draft.h:728` (size note `:726`). Eight named bytes, +0x0 to +0x7.
- No caller in `ref/` uses the view or indexes the table.

### 2.12 `MoveRecord` -- [still unverified], lower bound 0x68

- Fields: `ref/nm_fields.h:1010` (last: `word_66`, s16 at +0x66); view: `ref/nm_views.h:1246`;
  draft struct: `ref/nm_native_structs_draft.h:747` (size note `:745`).
- The only caller reaches it through the wrestler's `move_record` pointer
  (`ref/native_rom_match.cpp:925`).
- Two move tables in `ref/` use a 0x24 stride: `move_id * 0x24 + slot * 0x4D10`
  (`ref/native_rom_match.cpp:906`-`:907`, `ref/native_rom_ai_plans.cpp:107`) and
  `match_move_records + move_index * 0x24` (`ref/native_ringstage_copies.inc:1197`). 0x24 is
  smaller than this record's lower bound, so either those are a different record or `word_66`
  reads into a following entry. `ref/` does not settle it; the stride stays open.

### 2.13 `RosterRecord` -- [verified] 0x4E

- `ref/native_rom_menus.cpp:5317`: one roster record copied with length 0x4E, destination
  stepped by 0x4E (`:5319`); the build path steps the same way (`:5309`).
- Indexing by costume: `name_costume_idx * 0x4E` (`:5337`), `name_dst_slot * 0x4E` (`:5344`),
  `looks_costume_idx * 0x4E` (`:5355`).
- Sub-field extents agree with the field list (`ref/nm_fields.h:1353`): name at +0x0 copied
  with 0x15 bytes (`ref/native_rom_menus.cpp:5345`), short name at +0x15 with 0xB
  (`ref/native_rom_menus.cpp:5348`), packed looks at +0x31 with 0x17
  (`ref/native_rom_menus.cpp:5364`).

### 2.14 `SaveImage` -- [still unverified], lower bound 0x7019

- Fields: `ref/nm_fields.h:1399` (last: `titles`, u8 at +0x7018); view: `ref/nm_views.h:1747`.
- The image's total size is passed at run time (`save_open_flash(..., s32 image, s32 size)`,
  `ref/native_rom_save_story.cpp:147`); no literal for it appears in `ref/`.
- Proven sub-extents: the saved-progress block is 0x88 bytes at +0x6F90
  (`ref/native_rom_save_story.cpp:236`); the image is filled from flash in blocks of 0x78 bytes
  (`:136`).

### 2.15 `Looks` -- [verified] 0x3F

- `ref/native_rom_menus.cpp:5399`: the editor's looks record is copied to the actor's looks
  record (`:5398`) with length 0x3F.
- Independent confirmation from the layout: a scene actor embeds two looks records,
  `built_looks` at +0x270 (`ref/nm_fields.h:1439`) and `wanted_looks` at +0x2AF (`:1442`),
  exactly 0x3F apart, and the next field after the second one (`built_size`, `:1452`) sits at
  +0x2EE = 0x2AF + 0x3F. The photo byte lands at +0x3C in both (`:1441`, `:1451`).
- Named fields end at +0x3D (`ref/nm_fields.h:761`), so the last two bytes are unnamed.

### 2.16 `CostumeDescriptor` -- [still unverified], lower bound 0x26E

- Fields: `ref/nm_fields.h:2188` (last: `mask_tint`, s8 at +0x26D); view: `ref/nm_views.h:2665`.
- No caller in `ref/` uses the view.
- Candidate only: a per-slot model table is indexed with `slot * 0x270`
  (`ref/native_ringstage_copies.inc:579`). 0x270 is the lower bound rounded up to a word, but
  nothing in `ref/` says that table holds this record. Not counted as proof.

### 2.17 `EffectRecord` -- [verified] 0xF4, with one caveat

- `ref/native_rom_match.cpp:1364`-`:1365`: the effect placement loop advances both of its
  cursors by 0xF4 per record, for `effect_record_count` records (`:1366`), starting from
  `match_effect_records_base` (`:1286`).
- The named fields (`ref/nm_fields.h:636`) end at +0xF4 exactly (`colour_a`, u8 at +0xF3), and
  the embedded bone fits: bone at +0x8, bone size 0xDC (`ref/nm_constants.h:87`), next field
  `burst_x` at +0xE4 = 0x8 + 0xDC.
- Caveat: that loop uses raw pointers, not `EffectRecordView`; the link to this record is the
  routine's own name and the exact extent match. Treat 0xF4 as proven for the table that loop
  walks, and confirm the view binding when the routine is converted.

### 2.18 `PictureFile` -- [still unverified]; no stride exists

- Fields: `ref/nm_fields.h:1298` (`palette` starts at +0x10); view: `ref/nm_views.h:1602`.
- It is the header of a loaded picture file, read through a pointer to the file
  (`ref/native_photos.cpp:1739`, `:2320`, `:2355`, `:2403`). The palette and pixel data that
  follow are variable in length, so there is no fixed record size to verify.

### 2.19 `FreeBlock` -- [still unverified], lower bound 0x10

- Fields: `ref/nm_fields.h:660` (last: `tag`, s32 at +0xC); view: `ref/nm_views.h:810`.
- No caller in `ref/` uses the view; callers only call the heap's allocate and free routines.
  The header describes block sizes "in units", and `ref/` does not give the unit.

### 2.20 `MeshPool` -- [still unverified], lower bound 0x10

- Fields: `ref/nm_fields.h:962`; view: `ref/nm_views.h:1186`; draft struct:
  `ref/nm_native_structs_draft.h:1286` (size note `:1284`).
- No caller in `ref/` uses the view or indexes a table of pools.

## 3. The five records that were already verified

For completeness, the other records handled by `nm_rdram_sync_draft.h`:

| Record | Size | Citation |
|---|---|---|
| `Wrestler` | 0x358 | `ref/nm_views.h:2222`; `ref/nm_constants.h:82`; cleared one record at a time at `ref/native_rom_hook_orig_ring.cpp:560`-`:561` |
| `MatchInfo` | 0x40 | `ref/nm_constants.h:85`; indexed at `ref/native_rom_hook_orig_ring.cpp:587` and `ref/native_rom_hook_orig_hud.cpp:742` |
| `MenuRow` | 0x88 | `ref/nm_views.h:1090`; `cursor * 0x88` at `ref/native_rom_menus.cpp:1237` |
| `HudSprite` | 0x18 | `ref/nm_views.h:848` |
| `SceneActor` | 0x318 | `ref/nm_views.h:1782` |

## 4. Bulk clears, bulk copies and pull points

A pull point is a place where memory is written in bulk behind the accessors, so a native mirror
of the record must be refreshed (`pull`) straight after it. All 26 bulk clear / bulk copy call
sites in `ref/*.cpp` and `ref/*.inc` are listed; "none of the 20" means the target is another
record.

### 4.1 Sites that write a Phase C / D record

| Site | Call | Bytes | Record written | Action when the record is mirrored |
|---|---|---|---|---|
| `ref/native_rom_hook_orig_ring.cpp:560` | clear | 0x358 per slot | `Wrestler` (whole record) | pull point; later value-initialise natively and push |
| `ref/native_ringstage_copies.inc:1197` | copy | 0x24 | `Wrestler` +0x320..+0x343, from the match move table | **pull point inside a record** (see below) |
| `ref/native_rom_menus.cpp:5290` | clear | 0x4E | `RosterRecord` work copy 0 | pull point |
| `ref/native_rom_menus.cpp:5317` | copy | 0x4E x 4 | `RosterRecord` work copies | pull point |
| `ref/native_rom_menus.cpp:5345` | copy | 0x15 | `RosterRecord` name | pull point |
| `ref/native_rom_menus.cpp:5348` | copy | 0xB | `RosterRecord` short name | pull point |
| `ref/native_rom_menus.cpp:5364` | copy | 0x17 | `RosterRecord` packed looks (+0x31) | pull point |
| `ref/native_rom_menus.cpp:4461` | copy | string length + 1 | `RosterRecord` name | pull point |
| `ref/native_rom_menus.cpp:4463` | copy | string length + 1 | `RosterRecord` short name (+0x15) | pull point |
| `ref/native_rom_menus.cpp:4465` | copy | string length + 1 | `RosterRecord` nickname (+0x20) | pull point |
| `ref/native_rom_menus.cpp:5399` | copy | 0x3F | `Looks` (editor to actor; the destination lies inside a `SceneActor`) | pull point for `Looks` and for the owning `SceneActor` |
| `ref/native_rom_save_story.cpp:133` | copy | up to 0x78 | `SaveImage` block from flash | pull point |
| `ref/native_rom_save_story.cpp:236` | clear | 0x88 | `SaveImage` +0x6F90 saved progress | pull point |

The copy at `ref/native_ringstage_copies.inc:1197` deserves attention: it writes 0x24 bytes into
the middle of a wrestler record. In the draft struct that range covers `gap_320`, the damage
bytes from +0x326 to +0x33C, `gap_33e` and the word `taken_record_flags` at +0x340. It is the one
bulk writer in `ref/` that lands inside a record the plan migrates in Phase C, and it is a second
reason the sync header carries gap bytes verbatim.

### 4.2 Word loops and raw-address writers (not bulk calls, but they bypass the views)

| Site | What it does | Record |
|---|---|---|
| `ref/native_arena_walls.cpp:179` | copies one record, 0x30 bytes, a word at a time | `WallRecord` (private copy) |
| `ref/native_arena_walls.cpp:273` | zeroes one record, 0x30 bytes, a word at a time | `WallRecord` (private copy) |
| `ref/native_rom_menus_widgets.cpp:272` | clears one halfword (+0x6) in each of the 43 records | `MenuScreen` |
| `ref/native_rom_menus.cpp:590` | writes the cursor through `menu_screen_cursor + n * 0x138` | `MenuScreen` |
| `ref/native_rom_match.cpp:2055` | writes object fields through per-field base addresses `+ n * 0xB4` (to `:2066`) | `MatchObject` |
| `ref/native_ringstage_cpu.inc:56`, `:405` | raw `at<>` writes at +0x12 and +0x58 | `AiRecord` |
| `ref/native_rom_hook_orig_menus.cpp:660` | raw `at<s16>(0x10)` write | `MenuScreen` |

A word-at-a-time copy keeps the host-order image of every word intact, so 8-bit and 16-bit fields
inside it survive unchanged; these loops need a pull, not a byte-order fix.

### 4.3 Pull points named by the plan but not present in `ref/`

- `MatchInfo`: the plan pulls after the moveset unpack routine; that routine's body is not
  supplied, and no bulk call in `ref/` writes the table.
- `TitleRecord`: the save pack / unpack routines are not supplied.
- `StepContext`, `HudSprite`, `MenuRow`, `SceneActor` (apart from the looks copy above),
  `RopePush`, `MatchObject`: no bulk clear or bulk copy of these records appears in `ref/`.

### 4.4 Remaining bulk sites (none of the 20 records)

| Site | Bytes | Target |
|---|---|---|
| `ref/native_rom_hook_orig_menus.cpp:550` | 0x2B20 (`ref/nm_constants.h:111`) | entrant match record table |
| `ref/native_rom_menus.cpp:4675` | 0x6CE4 | the same table, cleared over a larger extent |
| `ref/native_rom_hook_orig_states.cpp:524` | 0xC | card entry rules |
| `ref/native_rom_menus.cpp:1354` | 0xC | card entry rules |
| `ref/native_rom_menus.cpp:2829`, `:2838`, `:2848` | 0x14 | editor state, +0x4 |
| `ref/native_rom_menus.cpp:4533` | 0x6D8 | unpacked moves work buffer |
| `ref/native_rom_menus.cpp:5291` | 0xD8 | moveset work buffer (clear) |
| `ref/native_rom_menus.cpp:5292` | 0x6C | unpacked abilities work buffer |
| `ref/native_rom_menus.cpp:5313` | 0xD8 | moveset work buffer (copy) |
| `ref/native_rom_menus_widgets.cpp:216` | 0x410 (`:218`) | entrant name plate picture |
| `ref/native_rom_menus_widgets.cpp:400` | 0x38 | screen 39 slot data |

One inconsistency worth recording for the plan's size hazard list: the entrant match record table
is cleared with two different extents, 0x2B20 (40 records of 0x114) at
`ref/native_rom_hook_orig_menus.cpp:550` and 0x6CE4 (101 records of 0x114) at
`ref/native_rom_menus.cpp:4675`. The plan lists only the first.

## 5. What this changes in the draft header

These six `[unverified]` size notes in `ref/nm_native_structs_draft.h` can become
`static_assert(sizeof ...)`, because the proven stride equals the struct's current extent:

| Struct | Note to replace | Assert |
|---|---|---|
| `AiRecord` | `:478` | `sizeof(AiRecord) == 0xB0` |
| `MatchObject` | `:558` | `sizeof(MatchObject) == 0xB4` |
| `RopePush` | `:652` | `sizeof(RopePush) == 0x28` |
| `WallRecord` | `:675` | `sizeof(WallRecord) == 0x30` |
| `MenuScreen` | `:906` | `sizeof(MenuScreen) == 0x138` |
| `TitleRecord` | `:1028` | `sizeof(TitleRecord) == 0x34` |

`nm_rdram_sync_draft.h` already asserts these six sizes, together with the five from section 3,
so a later change to the draft that breaks one of them fails to compile.

Still open in the draft: `StepContext` (`:447`), `ControlHistory` (`:704`, and its lower bound
should read 0x38), `SlotExtras` (`:726`), `MoveRecord` (`:745`), `Widget` (`:973`),
`DrawObject` (`:1205`), `MeshPool` (`:1284`). `RosterRecord` (0x4E), `Looks` (0x3F) and
`EffectRecord` (0xF4) have proven sizes but no struct in the draft yet.

## 6. Byte-order rule the sync header relies on

From the plain build in `ref/lift_mem.h`: an 8-bit access uses `address ^ 3` (`:73`), a 16-bit
access uses `address ^ 2` (`:75`), a 32-bit access uses the address unchanged (`:77`), all
relative to address 0x80000000. `nm_rdram_sync_draft.h` applies exactly these three rules per
field, and `test_rdram_sync.cpp` checks the result against local copies of the same three
accessors.

## 7. What is needed to close the 11 open strides

| Record | Missing input |
|---|---|
| `StepContext` | the routine that builds the context each frame, or its stack frame size |
| `DrawObject` | the routine that gives a bone its draw object (allocation size) |
| `Widget` | the widget pool set-up or the pool flip routine |
| `ControlHistory`, `SlotExtras` | any routine that indexes these per-slot tables |
| `MoveRecord` | the loader or indexer of the table that `move_record` pointers point into |
| `SaveImage` | the call that opens the save image (the size argument) |
| `CostumeDescriptor` | a caller that ties the `slot * 0x270` model table to this record |
| `PictureFile` | nothing: variable-length by nature; document the header only |
| `FreeBlock` | the heap allocator body (unit size) |
| `MeshPool` | the mesh builder that owns the pools |
