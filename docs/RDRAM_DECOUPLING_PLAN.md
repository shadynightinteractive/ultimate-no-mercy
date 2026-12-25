# RDRAM Decoupling Plan

Blueprint for moving the game's state out of the big-endian N64 RDRAM image and into native
C++ structs and host memory, one subsystem at a time, without ever breaking the build or the
gameplay QA scenarios.

**Scope of evidence.** Every address, offset, bit, size and behaviour in this document was read
from the files in `ref/`. Where a statement is an inference it is marked **[unverified]**. Things
the reference files do not contain (for example `six_layout.h`, `recomp.h`, the scripts of the six
QA scenarios, and the 3,435 converted function bodies themselves) are named as open inputs, not
described.

Companion files in this pack:

- `nm_constants.h`: the verified bitmasks, enums and sizes referred to below.
- `nm_native_structs_draft.h`: bridge-layout native structs for 34 core records, generated from
  `ref/nm_fields.h` with a `static_assert` on every field offset.

---

## 0. The memory model being retired

Four facts from `ref/lift_mem.h` and `ref/lift_call.h` drive everything else.

| Fact | Where verified | Consequence |
|---|---|---|
| `lift_rdram` is one flat byte block; game address `0x80000000` is byte 0. | `lift_mem.h` (`lift_rdram` comment) | Every piece of state has a fixed 32-bit address that other code may know. |
| Words are stored in **host** order. A byte at address `a` is at index `a ^ 3`, a halfword at `a ^ 2`, a word at `a`. | `lift_mem.h` (`lift_read8/16/32`, normal build) | A record cannot be copied out with `memcpy`; only its 32-bit fields would be right. |
| `P<T>` is a 32-bit address, `Ref<T>` a proxy that reads/writes through it. `P + n` moves **bytes**; only `p[i]` counts elements. A game pointer is 4 bytes whatever the host. | `lift_mem.h` (`P`, `Ref`, `LiftSize<P<U>>`) | Pointer fields stay 4 bytes until the last phase; pointer arithmetic in converted code is byte arithmetic. |
| Not-yet-direct calls pass arguments in `recomp_context` registers, and stack frames (`LiftFrame`) live in RDRAM at `ctx->r29`. | `lift_call.h` (`LiftFrame`, `LiftCall`) | Locals whose address is passed are RDRAM bytes too. |

`ref/nm_globals.h` names **5,425** addresses and gives **4,503** of them a typed accessor
(`nm::name()` returning `Ref<T>`); 922 are address-only. `ref/nm_fields.h` names **2,539** fields
in **297** record types, and `ref/nm_views.h` wraps each record type in a `...View`.

Accessor types in `nm_globals.h`: `s32` 1,950, `f64` 861, `s16` 453, `u8` 383, `s8` 270, `u16` 255,
`f32` 203, pointer types 112, `u32` 16. So 1,361 globals are narrower than a word and depend on
the `^ 3` / `^ 2` rule.

---

## 1. RDRAM memory region inventory

### 1.1 Address bands in `ref/nm_globals.h`

Counts are named addresses per 64 KB band. "Main content" is a keyword classification of the
names in that band; it is a guide to what dominates the band, not an exact partition.

| Band (first–last named address) | Names | Main content | Tier |
|---|---:|---|---|
| `0x80000300`–`0x8000E538` | 13 | boot words (`tv_type`, `rdram_min`), thread entry functions | 3 |
| `0x80026888`–`0x80036B28` | 24 | function addresses only: main game thread, audio manager, audio filter callbacks (`fn_al_*`) | 3 |
| `0x80040380`–`0x8004FFD0` | 210 | main-segment data: `front_end_mode` `0x800457A0`, `menu_screen` `0x800457A4`, moveset/ability bit tables, part and palette maps | 1 (state) + ROM tables |
| `0x8005002C`–`0x8005E8F0` | 436 | 183 `f64` constants, scheduler / VI contexts, object model mesh tables; default base of `lift_bases.arena_lists` (`0x80050000`) | 3 + constants |
| `0x80060AA0`–`0x8006A270` | 131 | `scene_record_block`, `camera_matrix_2`, `flash_read_buffer`, controller read block, `mesh_file_buffer`, `audio_rom_copy_buf` | 3 |
| `0x80070CF0`–`0x8007EC60` | 115 | `bgm_track_buffers`, rumble queues, arena bones/verts/meshes, `arena_area` `0x8007D798` | 3 (one Tier 1 word) |
| `0x80082D40`–`0x8008FA60` | 183 | backstage and object model parts, rope state, `audio_dma_messages`, SI message buffer | 3 |
| `0x80090B90`–`0x8009FF78` | 90 | `match_flags` `0x80097EC0`, `entrant_match_records` `0x80097FE0`, story state (`story_chapter_men` …), PIF status | 1 |
| `0x800A10B0`–`0x800AA088` | 202 | `match_result_bits`, `match_venue`, `title_records` `0x800A3EB0`, `menu_context`, `match_type` `0x800A957C`, `match_rules` `0x800A9950`, options | 1 + 2 |
| `0x800BD4CE`–`0x800BD960` | 35 | `entrant_ids`, `venue` `0x800BD5A0`, card presets and card matches, `si_access_queue` | 1 |
| `0x800D7968`–`0x800EF258` | 17 | function addresses; `nm_slot_wrestler` `0x800D7968` | 3 |
| `0x800F2950`–`0x800FBE72` | 144 | front-end overlay state, `save_image` `0x800F6134`, scene actor pool, move name banks, story node tables | 1 + 2 |
| `0x80102030`–`0x8010FD18` | 349 | `scene_actors` `0x80106128`, menu camera paths, scene lighting (`0x801056D4`–`D8`), story panels, part edit state | 1 + 2 |
| `0x801100B4`–`0x8012FB7C` | 76 | function addresses, scene scripts, entrance captions | 1 (tables) |
| `0x80130360`–`0x8013CD50` | 145 | intro/effect tables, 35 `f64` constants, scene layer bones | 2/3 |
| `0x801409E0`–`0x8014FFF8` | 1,387 | match overlay data: AI chance tables, widget definitions, 295 `f64` constants; default bases of the `lift_bases.arena_zone_*` relocations (`0x80147214`–`0x8014D290`) | 1 + 2 |
| `0x80150008`–`0x8015CDA0` | 1,251 | 376 `f64` constants, `menu_rows` `0x80155624`, `hud_sprite_records` `0x80158E00`, `camera_mode` `0x80159074`, `match_phase_counter` `0x801591FC`, replay cursors `0x801593E8`–`0x80159414`, `match_area` `0x80159628` | 1 + 2 |
| `0x80160B48`–`0x8016FA10` | 176 | widget pools, match objects, `match_big_block`, `match_lock_bits`, edit camera | 2 |
| `0x80170090`–`0x8018A930` | 155 | HUD parts, `move_tallies`, control history, `ai_records` `0x8017E8F0`, `wrestler_records` `0x8017FEF0`, slot clocks | 2 |
| `0x80192B30`–`0x8019600C` | 6 | `rw_hit_stat_matrices`, `rw_wide_winner_bits`, `heap_base` `0x80196000` | 1 + 3 |
| `0x801BB7F0`, `0x801C0800` | 2 | `nm_legal_page`, `arena_header_default_buf` | 3 |
| `0x804B0001`–`0x804ECF0C` | 88 | animation stream queues, model slot pools, hand meshes, face colours, `model_slot_bone_matrices` `0x804EBE1C` | 3 |
| `0x8051BFC0`–`0x805507C0` | 129 | per-slot match tables: `slot_extras`, `team_sizes`, `unpacked_movesets` `0x8051C360`, slot bone world positions, result records and tallies, `slot_move_records`, run-in conditions | 2 |
| `0x805EA9A0`–`0x805EF4A0` | 3 | `frame_draw_list`, `draw_build_queue` | 3 |
| `0x80638400` | 1 | `frame_buffer_a` | 3 |
| `0x806B8000`–`0x806EA000` | 6 | host-side video/picture buffers (`hc_vport`, `panel_copy`, `vid_dl`, `hd_stubs`, `tron_frame`, `tron_frame_b`) | 3 |
| `0x807846C0`–`0x80784D90` | 40 | six-man engine data: `six_current_count` `0x80784CEC`, `six_rumble_ring`, `six_display_list_table`, `rw_seq_lock`, `rw_cam_play`, `rw_rp_worthy`, replay bit tables, HUD strip positions | 1 |
| `0x807C4000` | 1 | `menu_dl_base` | 3 |
| `0x807F2000`–`0x807FFC00` | 10 | QA and diagnostics block: `flight`, `qa_watch_magic`, `qa_state`, `media_sound_log_ring`, `rdram_qa_scan_end` | 3 (boundary) |

Above the named bands the renderer also accepts heap addresses from `0x90000000` (physical
`0x10000000`) up to `0xA0000000` (`ref/arcade_view.cpp`, comment above `seg_addr()` and
`readable()`). No name in `nm_globals.h` lies there; it is dynamically allocated memory.

### 1.2 Tier 1: pure game state (move first)

Plain scalars and small fixed tables with no renderer, audio or DMA reader. All are reached today
only through `nm::name()` accessors in converted code.

| Group | Anchors in `ref/nm_globals.h` | Notes |
|---|---|---|
| Menu navigation | `front_end_mode` `0x800457A0` (s32), `menu_screen` `0x800457A4` (s16), `return_screen` `0x800457A6`, `return_screen_cursor` `0x800457A8`, `front_end_started` `0x800457AB`, `menu_context` `0x800A9578` (s8), `match_type_cursor` `0x80158BEC` | `front_end_mode` and `menu_screen` are also read raw by `ref/arcade_view.cpp` and `ref/main.cpp`: keep them mirrored until Phase E. |
| Match rules / setup | `match_flags` `0x80097EC0`, `match_type` `0x800A957C`, `match_rules` `0x800A9950` (all s32), `venue` `0x800BD5A0`, `match_venue` `0x800A10F1` (u8), `entrant_ids` `0x800BD4D0`, `team_sizes` `0x8051C120` | Bit meanings: `nm_constants.h` `MatchFlags`, `MatchType`, `MatchRules`. |
| Match progress words | `match_phase_counter` `0x801591FC`, `match_area` `0x80159628`, `match_result_bits` `0x800A10EC`, `match_lock_bits` `0x8016B650` (u16), `match_start_flags`, `match_fade_flags`, `match_event_bits` | Written with raw `lift_read*/lift_write*` in `ref/native_hooks.cpp` `hooks_match_step_body`; those call sites must be converted to accessors in Phase A. |
| Story / championship | story band `0x80097F18`…, `title_records` `0x800A3EB0`, card tables `0x800BD5A1`… | `save_image` (`0x800F6134`) packs some of this for flash: the save path is Tier 3. |
| Camera mode | `camera_mode` `0x80159074`, `pause_camera_mode` `0x80151FF8`, `camera_mode_option` `0x800A946B`, `camera_area` `0x800A8968` | Camera *matrices* (`camera_matrix_2` `0x80062BB0`) are Tier 3. |
| Six-man counters | `six_current_count` `0x80784CEC`, `rw_seq_lock`, `rw_cam_play`, `rw_cam_view`, `rw_rp_worthy`, `rw_wide_winner_bits` `0x80194330` | `six_current_count` is read raw by `hooks_frame_list_begin` to pick the display-list table. |
| Replay bookkeeping | `replay_frame`, `replay_length`, `replay_ring_position`, `replay_start_position`, `replay_end_position`, `replay_kind` (`0x801593F0`–`0x80159414`) | The sample rings themselves are carved out of the match scratch allocation (`ref/native_rom_sixman_b.cpp` `start_replay_rings`): 0x1C20 bytes per wrestler. Move the cursors first, the rings with Phase C. |
| Constants | 861 `f64` accessors (bands `0x8005`, `0x8013`, `0x8014`, `0x8015`) | Read-only rodata. Each becomes a `constexpr double` whose bits are taken from the ROM image, not from the decimal in its name. |

### 1.3 Tier 2: core simulation structs (medium)

| Record | Location / count evidence | Size evidence | Draft |
|---|---|---|---|
| `Wrestler` | `wrestler_records` `0x8017FEF0`; one per slot, count = `nm_slot_count(ctx)` (4–6) | `0x358`: `WrestlerView::kStride`, `mem_zero_bytes(…, 0x358)` | yes, 201 fields + 16 aliases |
| `StepContext` | passed as `step` to every state routine | **[unverified]**, last field ends at `+0x40` | yes |
| `MatchInfo` | `unpacked_movesets` `0x8051C360` + `slot << 6`; `Wrestler::match_info` points at it | `0x40` | yes |
| `AiRecord` | `ai_records` `0x8017E8F0` | **[unverified]**, last field ends at `+0xB0` | yes |
| `SceneActor` | `scene_actors` `0x80106128` (pointer global), pool from `scene_actor_pool_start` | `0x318`: `SceneActorView::kStride` | yes |
| `MenuRow` | reached through `MenuScreen::rows`; `menu_rows` `0x80155624` | `0x88`: `MenuRowView::kStride` | yes |
| `MenuScreen` | 43 records built by `orig_build_menu_rows` | **[unverified]**, last field ends at `+0x138` | yes |
| `HudSprite` | `hud_sprite_records` `0x80158E00` | `0x18`: `HudSpriteView::kStride` | yes |
| `TitleRecord` | `title_records` `0x800A3EB0` | **[unverified]**, last field ends at `+0x34` | yes |
| Also | `MatchObject`, `MatchRules`, `RopePush`, `WallRecord`, `ControlHistory`, `SlotExtras`, `MoveRecord`, `Widget` | see draft header | yes |

The remaining 263 record types in `ref/nm_fields.h` (audio, libultra, editor, story, intro and
small helper records) are not drafted; the generator that produced the draft handles them
unchanged when their phase arrives.

### 1.4 Tier 3: renderer, audio, DMA and mod-boundary buffers (last)

| Boundary | What reads RDRAM directly | Evidence |
|---|---|---|
| Display lists | `ref/arcade_view.cpp` walks F3DEX2 lists out of RDRAM with its own `Mem` reader, resolves segment and physical addresses (`seg_addr`, `kseg`), and reads vertices, matrices and textures by address. | `Mem::at/s16/u16/u8_`, `case 0xDA` (G_MTX), `case 0xDE`, segment table writes |
| Display-list production | Converted code writes commands with `lift_write32` (`hooks_frame_list_begin`, `add_env_color_command`); the buffer is picked from `graphics_task_record_ptrs` or `six_display_list_table`. | `ref/native_hooks.cpp`, `ref/native_rom_sixman_b.cpp` |
| Scene draw items, bone matrices | `ref/arcade_scene.cpp` reads the sorted item list (`0x80061D40`, count `0x800619B4`), each item's per-slot matrix at `item + 0x38 + slot * 64`, light sets `0x80062B68` / `0x80062B88`, and recognises wrestler bones by address arithmetic (`% 0xDC`). | file header comment, `w13_wrestler_node` |
| Audio | `ref/arcade_audio.cpp` copies ADPCM and state between RDRAM and its 4 KB work area byte by byte (`R[(dram + i) ^ 3]`), with 24-bit addresses. | `from_game`, command loop |
| Controllers | `ref/arcade_cont.cpp` fills `OSContPad` / `OSContStatus` blocks in RDRAM (`MEM_H`, `MEM_B`). | `recomp_arcade_cont_read/status` |
| ROM / flash / pak DMA | `ref/nm_libultra.h` wrappers hand RDRAM buffer addresses to `osFlash*_recomp`, `os_epi_start_dma`, `os_si_raw_start_dma`; file loads go through `native::files_read(…, address)`. | `os_flash_read_array` etc.; `orig_set_up_match_memory` (ten `files_read` calls) |
| Heap | `mem_heap_alloc` returns RDRAM addresses stored in s32 globals (`match_big_block`, `record_buffer`); `heap_base` `0x80196000`; second region from `0x90000000`. | `ref/native_rom_hook_orig_ring.cpp`, `ref/arcade_view.cpp` |
| Engine patches at boot | `ref/main.cpp` `six_engine_init` writes the six-man blob and BSS end into RDRAM before the entry point runs. | `main.cpp` lines around `six_blob_vram`, `SIX_OVLE_BSS_END` |
| ABI stubs | `nm_slot_count(ctx)` reads `ctx->r28` (`$gp`); several six-man stubs take or return values in `r2`, `r3`, `r9`, `r17`, `r20`, `f0`, `f2`. | `ref/native_direct_call.h`; comments in `ref/native_rom_sixman_b.cpp`, `ref/native_six_rw.cpp` |
| QA / diagnostics | Fixed block `0x807F2000`–`0x807FFC00` and host memory-watch slots keyed by game address. | `nm_globals.h`; `ref/main.cpp` watch code |

---

## 2. Endianness, alignment and aliasing hazard audit

Each hazard has an ID used by the phase plan in section 3.

### H1. Host-order words: the `^ 3` / `^ 2` rule exists in five places

`lift_mem.h` is not the only implementation. `arcade_view.cpp` (`Mem`), `arcade_scene.cpp` (`Mem`),
`arcade_audio.cpp` (`R[(dram + i) ^ 3u]`), `arcade_cont.cpp` (`MEM_H` / `MEM_B`) and raw
expressions in `main.cpp` (`(0x801532C0u ^ 2u)`) each re-implement it.

*Care needed:* a field that moves to a native struct is invisible to all five unless it is
mirrored back. Do not delete a mirror while any of these readers still names the address.

### H2. Word-sized access to sub-word fields

The original code sometimes loads a whole word and masks bits that belong to a narrower field.
On big-endian memory the **first** halfword is the **high** half of the word.

| Site | Detail | Evidence |
|---|---|---|
| `Wrestler +0x84 / +0x86` | A word load at `+0x84` masked with `0x220` tests `run_flags` (`+0x86`, low half), not `state_counter` (`+0x84`, high half). | `ref/native_rom_hook_orig_hud.cpp`, comment above the `& 0x220u` test |
| `Wrestler +0x80` | `flags_80_word` (s32) = `(flags_80 << 16) \| area_bits`. | `ref/nm_fields.h` |
| `Wrestler +0x9E`, `+0xA0`, `+0x94` | `word_9e` / `slot`, `superstar_s` / `superstar`, `byte_94_s` (high byte of `match_flags` u16). | `ref/nm_fields.h` |
| `Bone +0x18` | `draw_flags_i` (s32) = `hidden`, `own_display_list`, `part_flag_6`, `vertex_count` packed high to low. | `ref/nm_fields.h` |
| `MenuRow +0x60` | `label` (u16), `label_index` (u8 at `+0x61`, low byte of `label`), `label_w` (s32 over `label` + `kind_data`), `flag_63`. | `ref/nm_fields.h`; `row.label_index() & 0xF` in `orig_confirm_match_setup_item` |
| `StepContext +0x24` | `stick_heading` (s32) overlaps `buttons` (u16 at `+0x26`, its low half). | `ref/nm_fields.h` |
| `TitleRecord +0x30` | `holder_u` (u16) overlaps `flag_31` (its low byte). | `ref/nm_fields.h` |
| `Vec3f` | `s1` (s16 at `+2`) and `s2` (s16 at `+4`) overlay the float words. | `ref/nm_fields.h` |

Across all 297 record types there are **179** such overlapping accessors (most in `MenuRow` 18,
`Wrestler` 16, `EditorState` 7, `SoundChannel` 6, `DrawObject` 6, `CostumeLooksChunk` 6). The draft
header lists each one for the 34 drafted records with its exact shift and mask.

*Care needed:* in a native struct only one of the overlapping accessors can be a member. The
others must become small inline functions that rebuild the big-endian value from the member(s),
never a `union` (a host union would give little-endian composition).

### H3. `match_flags`: one name, three different things

| What | Type and place | Evidence |
|---|---|---|
| Global match flags | `nm::match_flags()`, s32 at `0x80097EC0` | `ref/nm_globals.h` |
| Per-wrestler flags | `WrestlerView::match_flags()`, u16 at `Wrestler +0x94`; slot 0's copy is also the global `wrestler_match_flags` `0x8017FF84` (= `wrestler_records + 0x94`) | `ref/nm_fields.h`, `ref/nm_globals.h` |
| A local variable holding `nm::match_type()` | `const s32 match_flags = nm::match_type();` | `ref/native_rom_sixman_b.cpp` `fill_rumble_slots_past_four` |

Bit 16 (`0x10000`, steel cage) of the global lies in the **high** halfword, bytes `+0` and `+1` of
the big-endian word. A 16-bit read at `0x80097EC0` therefore returns bits 16–31 and a 16-bit read
at `0x80097EC2` returns bits 0–15. `ref/` contains no halfword access to the global, but
`ref/native_hooks.cpp` reads it with `lift_read32(nm::addr::match_flags)` and
`ref/native_six_rw.cpp` with `lift_read32(kFlags)`, bypassing the accessor.

*Care needed:* give the three things three distinct native names before migrating any of them,
and convert the two raw `lift_read32` sites to the accessor in Phase A so that the bridge sees
every read.

### H4. One word used as both float and integer

`x` / `x_bits`, `y` / `y_bits`, `body_x` / `body_x_bits` (Wrestler), `depth` / `depth_f`,
`depth_bias` / `depth_bias_i` (DrawObject), `place` / `place_f` (RopePush), `y` / `y_i`, `z` / `z_i`
(Vec3f). `lift_mem.h` handles the same thing for frame locals with `Ref<LiftWord<T>>`, and floats
are passed to not-yet-direct callees as raw bits (`0x40800000 /* 4.0f */` in
`ref/native_rom_hook_orig_hud.cpp`).

*Care needed:* always `std::bit_cast`, never a numeric cast. Keep the member in the type that the
first-declared accessor uses and expose the other as a bit-cast function.

### H5. `f64` values are two words, high word first

`lift_load<T>` for 8-byte types reads `lift_read32(a) << 32 | lift_read32(a + 4)`. All 861 `f64`
accessors are 8-byte aligned. They are read-only constants.

*Care needed:* replace with `constexpr double` carrying the exact ROM bit pattern. Summation
order must not change either: `ref/native_rom_sixman_a.cpp` `multiply_matrices` documents that the
original left-to-right addition order is preserved without reassociation.

### H6. 32-bit pointers stored inside records and globals

- 98 fields of type `P<…>` in `ref/nm_fields.h`; 112 pointer-typed global accessors.
- **Hidden pointers** typed as integers. Verified cases: `match_big_block` and `record_buffer`
  (s32 globals holding `mem_heap_alloc` results), `arena_extra_piece_pool` (s32 set from a
  `P<void>`), `exhibition_screen_rows` (s32 global used as the address of a `MenuRow` array), all in
  `ref/native_rom_hook_orig_ring.cpp` / `ref/native_rom_hook_orig_menus.cpp`. `lift_mem.h`
  explicitly allows this (`Ref<T>::operator=(P<U>)`: "an address stored into a number"). By name,
  `Bone::display_list`, `Bone::vertices`, `MenuRow::draw_object`, `DrawObject::mesh` / `pool` /
  `next_u` are the same kind of field: **[unverified]**.
- Pointers into the **middle** of a record: `ref/native_six_rw.cpp` walks from
  `nm::addr::wrestler_control_flags` with negative offsets (`-0x49`, `-0x55`) and stride `0x358`;
  `ref/native_hooks.cpp` uses `0x80180000 + s0` with `base - 0x70` and `base - 0x27`.
- Reaches into the **next** record: `Bone::flag_f4` (`+0xF4` = next bone's `+0x18`) and
  `Bone::flag_1d0` (`+0x1D0` = two bones on).
- Address arithmetic as identity: `arcade_scene.cpp` decides "this is wrestler bone N of slot S"
  from `(node - base) / 0x1810` and `% 0xDC`.

*Care needed:* until Phase F a migrated record must keep a **stable guest address** (its mirror
location) so that every stored pointer to it stays meaningful. Pointer fields stay `GuestPtr<T>`
(4 bytes). Middle-of-record walkers must be rewritten to index whole records before their record
type migrates.

### H7. `lift_bases.*` arena relocations

`ref/lift_bases.h` defines 22 bases read through `LIFT_BASE(base, start, address)`. Three share the
default `0x80050000` (`arena_lists`, `arena_close`, `arena_table`), eighteen `arena_zone_*`,
`arena_rec_top` and `arena_brk_*` default into `0x80147214`–`0x8014D290`, and `roster_pages_tab`
defaults to `0x800A9990`. Each "starts at the table's own address … until the exe moves it".
With `LIFT_BASES_FIXED` (the proof build) they are compile-time constants.

Converted code already uses them, for example `const u32 lists = lift_bases.arena_lists;`
followed by `lists + 0x44u`, `lists + 0x7D4u + area_word_off` in
`ref/native_rom_hook_orig_ring.cpp`.

*Care needed:* a base is a guest address, so a relocated table must still live inside the guest
address space while any `P<T>` reads it. These tables are the natural first candidates for
host-owned data in Phase E, but only together with their readers. Keep the fixed proof build
green at every step; it is the only build where the bases are provably inert.

### H8. The slot count travels in `$gp`, and other hidden registers

`nm_slot_count(ctx)` returns `ctx->r28`. `six_rw_run_overlay` sets `r28` and `six_current_count`
for the match overlay and restores `r28 = 4` afterwards. The stubs in
`ref/native_rom_sixman_b.cpp` document further hidden inputs and outputs (`r2`, `r3`, `r9`, `r17`,
`r20`, `f0`, `f2`).

*Care needed:* these are not memory, so no mirror covers them. Each must become an explicit
parameter or return value (Phase F), and `six_current_count` must stay equal to the parameter
for as long as `hooks_frame_list_begin` reads it raw.

### H9. Typed accessors at unaligned addresses

55 accessors in `ref/nm_globals.h` are typed `s32` at an address that is not a multiple of 4, for
example `moveset_choice_range_ends` `0x800443FA`, `paired_ordinal_list_values` `0x800477E5`,
`title_0_state` `0x800A3EE2`, `card_entry_rules` `0x800BD5B7`. `lift_mem.h` states that only aligned
access is modelled. A further 108 accessors have an extent that contains another named address
(for example `colour_tint_frame` s16 at `0x80043610` contains `colour_tint_kind` at `0x80043611`).

*Care needed:* treat these types as placeholders for table bases. Establish the real element
type from the call sites before giving any of them a native type. Never call the scalar accessor.

### H10. Sizes that are baked into clears, copies and partitions

`mem_zero_bytes(wrestler, 0x358)`, `mem_zero_bytes(entrant_match_records, 0x2B20)`,
`mem_heap_alloc(0x448E0)`, `rec_count * 0x24`, the replay partition (`0x1C20` per wrestler), the
hit-stat matrices (`0x800` apart), `slot << 6` for `MatchInfo`, `k * 0x1C` for result columns.

*Care needed:* a native struct must keep `sizeof` equal to these literals while in bridge layout
(the draft header asserts it where the size is verified), and each literal must be replaced by
`sizeof` in the same change that migrates the record.

### H11. Stack frames and address-taken locals live in RDRAM

`LiftFrame frame(ctx, 0x20u); const P<void> file_info(frame.at(0x10u));` in
`orig_set_up_match_memory` is the pattern: a callee writes into the caller's frame through a guest
address.

*Care needed:* a function can only drop its `LiftFrame` once every callee that receives one of its
frame addresses takes a native reference instead.

### H12. Addresses that are not what they seem

- Comments keep stock addresses next to moved data: `kWrBase = nm::addr::wrestler_records;
  // A_80159990` while the constant is `0x8017FEF0` (`ref/native_six_rw.cpp`). The six-man layout
  moved the per-wrestler arrays (`ref/main.cpp`, comment on `SIX_OVLE_BSS_END`).
- Boundary files use `SIX_*` symbols from `six_layout.h`, which is **not in `ref/`**
  (`SIX_80061D40`, `SIX_80091CC0`, `SIX_800A8980`, `SIX_RW_DLTAB`, `SIX_SLOTS`). One was once "typed
  in as `0x807845A4`" and went stale (`ref/arcade_view.cpp`).
- `arcade_view.cpp` and `main.cpp` hard-code `0x800457A0`, `0x800457A4`, `0x801056D4`–`D8`,
  `0x80162A7C`, `0x801532C0`.

*Care needed:* Phase A must produce one table of every literal game address used outside
`nm_globals.h`, with its owning subsystem, before anything moves.

### H13. Address ranges with reduced width

Sound commands carry 24-bit addresses (first 16 MB only; `ref/arcade_audio.cpp` warns when data is
"past 16 MB"). Display-list words carry segment-relative or physical addresses
(`& 0x1FFFFFFF`). The heap's second region is at `0x90000000`.

*Care needed:* audio and display-list buffers cannot simply be handed host pointers; the consumer
must change in the same step (Phase E).

---

## 3. Phase-by-phase migration plan

### 3.1 The bridge that keeps every phase shippable

The accessors already return proxy objects (`Ref<T>`), and call sites use them as
`nm::match_flags() = (s32)nm::match_flags() | 1;`. That makes a source-compatible bridge
possible: change what the accessor returns, not the call sites.

**`Cell<T>` (new, Phase A).** A proxy with the same operator set as `Ref<T>` (`operator T`, `=`,
`|=`, `&=`, `^=`, `+=`, `-=`, `<<=`, `>>=`, `++`, `--`, `operator&`) backed by a native object plus
the legacy guest address. It has three modes, chosen per field at build time:

| Mode | Reads | Writes | Use |
|---|---|---|---|
| `Legacy` | RDRAM | RDRAM | not yet migrated (identical to `Ref<T>`) |
| `Mirror` | native | native, then big-endian store to the legacy address | migrated, but some reader still uses the address |
| `Native` | native | native | no reader of the address remains |

**Shadow check (QA builds).** In `Mirror` mode a frame-end pass compares each mirrored native
value with the bytes at its legacy address. A mismatch means some code wrote RDRAM directly
(raw `lift_write*`, a pointer walk, a DMA, a `mem_zero_bytes`). It reports the address and the
frame and fails the run. This reuses the idea of the existing side-by-side proof builds
(`ARCADE_LIFT_TWIN`, `ARCADE_AUDIO_TWIN`, the scene check in `arcade_scene.cpp`).

**Pull points.** Where a legitimate bulk writer exists (file load, flash read, the
`mem_zero_bytes` clears in H10), the owning phase adds an explicit `pull_from_rdram()` call right
after it, until the bulk writer itself is converted.

**Records.** A migrated record type gets a `View` whose accessors return `Cell<T>` bound to the
native struct member, so `wrestler.run_flags() |= 0x200u` keeps compiling. The record's guest
address stays reserved (H6).

**Gate for every phase** (all must hold before the phase is closed):

1. All builds compile: normal, `LIFT_BASES_FIXED`, `ARCADE_LIFT_TWIN`, `ARCADE_LIFT_FUZZ`.
2. All six automated gameplay QA scenarios pass with zero regressions. Their scripts are not in
   `ref/`; they are referenced here by count only.
3. The shadow check reports zero mismatches over those six runs.
4. The headers in this pack still compile with their `static_assert`s.

### Phase A: instrument and freeze (no state moves)

| Step | Work | Hazards closed |
|---|---|---|
| A1 | Add `Cell<T>` in `Legacy` mode and make every `nm::` global accessor and every `…View` accessor return it. Behaviour is unchanged by construction. | n/a |
| A2 | Replace raw `lift_read*/lift_write*` and `nm::ref<T>(addr + …)` on **named** state with accessors, starting with `hooks_match_step_body`, `hooks_frame_list_begin`, `six_rw_80119C28` and `rw_80117438_body`. | H3, H6 |
| A3 | Rewrite middle-of-record walkers to whole-record indexing (`wrestlers[i].control_flags()`), keeping results byte-identical under the fuzz build. | H6 |
| A4 | Build the literal-address table for `arcade_view.cpp`, `arcade_scene.cpp`, `arcade_audio.cpp`, `arcade_cont.cpp`, `main.cpp`, plus the `SIX_*` layout symbols. | H1, H12 |
| A5 | Adopt `nm_constants.h` in converted code (replace magic masks) and the offset asserts of `nm_native_structs_draft.h` as a compile-time check against `nm_fields.h`. | H2, H10 |
| A6 | Resolve the 55 unaligned and 108 overlapping global accessors to real element types. | H9 |
| A7 | Rename the three `match_flags` so no two share a name. | H3 |

*Exit:* the gate, with every `Cell` still `Legacy`. This phase is pure refactoring and is the
safety net for all later ones.

### Phase B: Tier 1 pure game state

Order (each line is one change set; each ends with the gate):

1. **`f64` / `f32` rodata constants** to `constexpr` (bits from the ROM). No mirror needed: nothing
   writes them. Closes H5.
2. **Six-man counters** (`0x80784Cxx`): `Mirror` for `six_current_count` (raw reader in
   `hooks_frame_list_begin` until A2 has landed, then `Native`); the rest `Native`.
3. **Menu navigation**: `menu_context`, cursors, remembered choices to `Native`;
   `front_end_mode` and `menu_screen` to `Mirror` (renderer and host read them raw).
4. **Match setup**: `match_type`, `match_rules`, `match_flags`, `venue`, `match_venue`,
   `entrant_ids`, `team_sizes`, `picks_wanted`, `mode_number`. `Mirror` first; switch each to
   `Native` once the shadow check has been clean for all six scenarios and the address table (A4)
   shows no outside reader.
5. **Match progress words**: phase counter and timers, `match_area` family, lock / fade / start /
   event bits, result bits, wide winner / loser words.
6. **Camera mode** words and **replay cursors**.
7. **Story / championship / card state**, with a `pull_from_rdram()` after the save-image unpack
   and a push before the pack (the flash path stays Tier 3).

*Exit:* group all Tier 1 state into a small number of native aggregates (`MenuState`,
`MatchSetup`, `MatchProgress`, `StoryState`, `SixManState`), still reached through the old
accessor names.

### Phase C: Tier 2 simulation records

1. **`MatchInfo`** (0x40, read-mostly after unpack; pull after `crowd_unpack_match_movesets`).
2. **`Wrestler`**: native array sized for the engine maximum; `Mirror` for every field. The
   `mem_zero_bytes(…, 0x358)` clear becomes value-initialisation plus a mirror push (H10). The
   body points (`+0x120…`) are written by `copy_body_points_from_models` from renderer-side
   model data, so that routine becomes the pull point. Fields read by the renderer boundary stay
   `Mirror`; the rest go `Native` field by field.
3. **`StepContext`**: created per step; once `Wrestler` is native its record pointers can carry a
   slot index alongside the guest address.
4. **`AiRecord`**, `ControlHistory`, `SlotExtras`, slot clocks, move tallies, hit-stat matrices.
5. **Per-slot match tables** in `0x8051BFC0`–`0x805507C0` and results columns.
6. **`MatchObject`, `WallRecord`, `RopePush`**; collision records (allocated from the heap: keep
   the guest allocation as the mirror).
7. **Replay rings**: the recorder (`record_replay_frame_any_count`) writes 12-byte samples; move
   ring storage to host memory together with its only reader.

Rule for this phase: a field may leave `Mirror` only when the A4 table and a repository search
show no reader outside converted code. Expect `Wrestler::x/y/z`, `facing`, `superstar`, `state`
and the body points to stay mirrored until Phase E.

### Phase D: Tier 2 front-end and scene records

1. **`HudSprite`** (0x18) and HUD panel state.
2. **`MenuRow` / `MenuScreen` / `MenuRowDef`**: resolve the 18 `MenuRow` aliases into accessor
   functions first (H2). `MenuScreen::rows` and `MenuRow::def/style` stay `GuestPtr`.
3. **`TitleRecord`** with its save pack/unpack pull points.
4. **`SceneActor`** (0x318) and scene cast tables.
5. **`Widget`** pools.

Each record's draw-side fields (`draw_object`, bone anchors, display-list words) stay `Mirror`:
they are consumed by Tier 3.

### Phase E: Tier 3 boundaries

Each boundary moves producer and consumer in one change, because no mirror can represent a host
pointer inside a display list or a sound command (H13).

| Order | Boundary | Change |
|---|---|---|
| E1 | Controllers | Game code receives pad state as native values; `OSContPad` / `OSContStatus` blocks disappear. |
| E2 | Scene draw items and bones | `arcade_scene.cpp` builds from native `Bone` / draw-item objects; identity comes from an explicit slot and bone index, not address arithmetic (H6). `Bone`, `DrawObject`, `ModelPart`, `MeshPool` go native. |
| E3 | Display lists | Producers append to a native command buffer; `arcade_view.cpp` consumes that buffer with typed references in place of segment / physical addresses. `Gfx`, `Vertex`, `MtxF` buffers leave RDRAM. Camera and lighting words lose their mirrors. |
| E4 | Arena data and `lift_bases` | The 22 relocated tables become host-owned tables with typed accessors; `LIFT_BASE` and `LiftBases` are deleted (H7). |
| E5 | Audio | The command list and ADPCM data are passed as host spans; the 24-bit address limit goes away. |
| E6 | Files, ROM DMA, flash, pak | `files_read` and the flash wrappers fill host buffers; save pack/unpack works on native story/title state. All `pull_from_rdram()` points are removed here. |
| E7 | Heap | `mem_heap_alloc` call sites become owning native containers; `match_big_block` and friends disappear. |
| E8 | QA block and host watches | Re-point QA readers (`0x807F2000`…) and memory watches at native state. |

*Exit:* no `Cell` is in `Mirror` mode; the shadow check has nothing left to compare.

### Phase F: retire `recomp_context`, `P<T>` and RDRAM

1. **Slot count**: add an explicit `slot_count` parameter (or a field of the native match state)
   to every routine that calls `nm_slot_count(ctx)`; delete the `r28` writes in
   `six_rw_run_overlay`. Do the same for each hidden-register stub (H8).
2. **Direct calls everywhere**: remove the remaining `nm_call_r2` / `nm_call_f0` /
   `nm_lookup_*` uses, then `lift_call.h`.
3. **Frames**: with no callee taking a guest frame address, delete each `LiftFrame` (H11).
4. **Pointers**: replace `GuestPtr<T>` members by references, indices or owning pointers one
   record type at a time, removing that struct's offset asserts in the same change. Replace
   `P<T>` parameters by native references.
5. **Proxies**: `Cell<T>` in `Native` mode is a plain reference; change accessor return types to
   `T&` and delete `Cell`, `Ref`, `P`, `nm::addr`, `nm::view`.
6. **Memory**: delete `lift_rdram`, `lift_mem.h`, the boot-time RDRAM patches in `main.cpp`, and
   finally the `recomp_context` parameter.

*Exit:* the gate, on a build that allocates no RDRAM block.

### 3.2 Phase summary

| Phase | Moves | Bridge state at exit | Main risk |
|---|---|---|---|
| A | nothing | all `Legacy` | hidden raw accesses (found by A2/A3) |
| B | Tier 1 scalars and constants | Tier 1 `Native`, a few `Mirror` | outside readers of menu / match words |
| C | simulation records | hot fields `Mirror` | bulk clears, middle-of-record pointers |
| D | front-end and scene records | draw-side fields `Mirror` | overlapping aliases |
| E | renderer, audio, DMA, heap | no `Mirror` left | producer / consumer must move together |
| F | ABI and pointer types | no bridge | hidden-register ABIs |

---

## 4. Open inputs (not in `ref/`)

- `six_layout.h` (`SIX_*` addresses and `SIX_SLOTS`) and `recomp.h` (`recomp_context`, `gpr`).
- The scripts and pass criteria of the six QA scenarios.
- The bodies of the converted functions outside the eight `native_*.cpp` files supplied; the
  counts of raw accesses in A2/A3 can only be completed against the full source tree.
- Strides of `StepContext`, `AiRecord`, `MenuScreen`, `TitleRecord`, `DrawObject`, `MatchObject`,
  `Widget`, `WallRecord`: marked **[unverified]** in the draft header.
- Individual meanings of the match-flag bits marked `[behaviour]` or `[unverified]` in
  `nm_constants.h`.
