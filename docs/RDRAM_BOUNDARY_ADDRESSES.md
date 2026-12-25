# RDRAM Literal-Address Boundary Inventory (Step A4)

Ground-truth audit of every literal N64 RDRAM address (`0x80xxxxxx`, `0x81xxxxxx`, `0x88xxxxxx`, `0x90xxxxxx`, `0xA0xxxxxx`, plus physical-offset RDRAM reads), `SIX_*` layout constant, `lift_bases.*` default, and `NM_*` address macro referenced outside `src/main/native/` and `src/game/mod_native.cpp`.

This document closes **Step A4** of `docs/RDRAM_DECOUPLING_PLAN.md` (Hazards **H1** and **H12**) and defines the exact mirror contract for Phases B through F.

**Scan scope:** All 213 C/C++ source and header files under `exe/WWFNoMercyRecomp/src/main/` (excluding `src/main/native/` and vendored `lodepng/`), `src/main/wwe13/`, `src/main/commentary/` (excluding vendored `stb_vorbis.c` and `vgmstream/`), `src/romimport/`, `include/`, `src/game/*.h` (plus non-lifted `src/game/` runtime helpers `lift_canary.cpp`, `lift_twin.cpp`, `raytracing.cpp`, `recomp_api.cpp`, `recomp_canary.c`), and `src/ra/ra_client.*`. Every symbol lookup was cross-checked against `src/main/native/nm_globals.h` (5,425 named addresses, 4,503 typed accessors).

---

## 1. Executive Summary

### 1.1 Headline Counts

| Metric | Count | Notes |
|---|---:|---|
| Total C/C++ files scanned outside `src/main/native/` and `mod_native.cpp` | **213** | 28 files touch live `rdram`; 185 never reference runtime RDRAM |
| Unique literal RDRAM addresses in hand-written host boundary code | **100** | Includes 33 ROM math/trig constants in `arcade_bones.cpp` and 15 QA/watch addresses |
| Total verified call sites across hand-written host boundary code | **201** | Every `file:line` citation verified directly against source |
| Named `nm_globals.h` symbols touched by live host boundary code | **73** | 8 mutable Tier 1 scalars + 4 scene/lighting scalars + 29 ROM math constants + 10 skeleton rodata tables + 14 Tier 2/3 runtime buffers + 5 QA symbols + 3 boot/bounds symbols |
| `SIX_*` layout constants defined (`six_layout.h` == `lifted_layout.h`) | **134** | 133 addresses + `SIX_SLOTS = 32`; **9** are referenced by host boundary code |
| `lift_bases.*` relocated table defaults (`src/game/lift_bases.h`) | **22** | 21 arena tables + 1 roster page table; retired in Phase E4 |
| Runtime `NM_*` address constants in host code (`arcade_arenas.cpp`) | **4** | `NM_MODE`, `NM_MENU_SCREEN`, `NM_VENUE`, `NM_FE_SEQ` |
| QA replay structure-hash table entries (`src/main/nm_replay_map.h`) | **1047** | 1040 unique start addresses across 35 structures; active only under `NM_REPLAY_HASH` / `NM_REPLAY_DUMP` (Phase E8) |
| Dynamic pointer-only RDRAM boundary files (zero literal addresses) | **11** | `arcade_audio.cpp`, `arcade_cont.cpp`, `arcade_hd.cpp`, `arcade_pads.cpp`, `arcade_pages.cpp`, `arcade_stories.cpp`, `arcade_wrestlers.cpp`, `arcade_host.cpp`, `arcade_media.cpp`, `recomp_api.cpp`, `ra_client.cpp` |

### 1.2 Breakdown by Boundary Subsystem

| Boundary Subsystem | Source Files | Unique Literal Addrs | Verified Call Sites | Access Pattern | Primary Retirement Phase |
|---|---|---:|---:|---|---|
| Renderer (`arcade_view`) | `arcade_view.cpp`, `src/game/raytracing.cpp` | 17 | 33 | Read (1 Both: `SIX_RW_DLTAB`) | Phase E3 (2 bone/hand arrays in E2) |
| Scene/Bones (`arcade_scene`) | `arcade_scene.cpp` | 7 | 13 | Read (writes caller `gfx`) | Phase E2 |
| Scene/Bones (`arcade_bones`) | `arcade_bones.cpp` | 53 | 81 | Read + 4 Both + 1 Write | Phase E2 (33 math constants in B/E2) |
| Arenas / Wrestlers (`arcade_arenas`) | `arcade_arenas.cpp` | 4 | 11 | Read (plus dynamic `MEM_B` copies) | Phase E4 / E6 |
| Arenas / Wrestlers (`arcade_packs`) | `arcade_packs.cpp` | 2 | 3 | Write (`0x88000000..0x90000000`) | Phase E6 / E7 |
| Arenas / Wrestlers (`arcade_menus`) | `arcade_menus.cpp` | 1 | 2 | Read (bounds check only) | Phase D / E6 |
| Host/Boot/Watch (`main`) | `main.cpp`, `six_blob.h`, `six_rompatch.h` | 9 | 16 | Read + Write (boot patches, speed, watch) | Phase E8 (watch/speed) & Phase F (boot) |
| QA/Diagnostics (`crash_report`) | `crash_report.cpp` | 16 | 21 | Read (flight log, guard, QA CSV) | Phase E8 |
| QA/Diagnostics (`nm_replay`) | `nm_replay.cpp`, `nm_replay_map.h` | 1 | 4 | Read (+ opt-in poke write) | Phase E8 |
| Runtime Bridge (`src/game`) | `lift_mem.h`, `lift_call.h`, `lift_twin.h/.cpp` | 1 | 17 | Both (`a - 0x80000000u`) | Phase F |
| Audio (`arcade_audio`) | `arcade_audio.cpp` | 0 *(24-bit dynamic DRAM ptrs)* | 0 | Both (`R[(dram + i) ^ 3u]`) | Phase E5 |
| Controllers (`arcade_cont`) | `arcade_cont.cpp`, `arcade_pads.cpp` | 0 *(caller `OSContPad`/`Status` ptrs)* | 0 | Write (`MEM_H`/`MEM_B`) | Phase E1 |
| Commentary (`commentary/`) | `arcade_commentary.cpp`, `director.cpp` | 0 *(register args only)* | 0 | None (no RDRAM deref) | Phase F (ABI cleanup only) |
| WWE '13 Extractors (`wwe13/`) | `wwe13_*.cpp` | 0 *(offline Wii `main.dol` only)* | 0 | None (no live RDRAM) | N/A (already decoupled) |
| ROM Importer (`romimport/`) | `ri_*.cpp`, `rr_core.cpp`, `revplay.cpp` | 0 *(offline ROM files only)* | 0 | None (no live RDRAM) | N/A (already decoupled) |

### 1.3 Breakdown by Migration Phase

| Migration Phase | Unique Literal Addrs | Call Sites | What Retires in This Phase |
|---|---:|---:|---|
| **Phase B / E2** | 33 | 39 | 33 read-only `f64`/`f32` math constants in `arcade_bones.cpp` (never written; safe to `constexpr` in Phase B and switch `arcade_bones.cpp` by Phase E2) |
| **Phase D / E6** | 1 | 2 | `arcade_menus.cpp` guest-address validation bounds (`0x80000400..0xA0000000`) |
| **Phase E2** | 26 | 57 | `arcade_scene.cpp` draw-group/light/descriptor readers and `arcade_bones.cpp` skeleton tables, animation streams, `bone_key_last`, `0x8009FDE0`, `0x800A9352`, `SIX_80076588`, `SIX_80091CC0`, `SIX_800A1130`, `SIX_800A8980`, `SIX_80061D40` |
| **Phase E3** | 14 | 26 | `arcade_view.cpp` & `raytracing.cpp` display-list, camera, entrance-lighting, `scene_word`, `front_end_mode`, `menu_screen`, `colour_tint_frame`, `SIX_RW_DLTAB`, and Titantron buffers |
| **Phase E3 / F** | 1 | 5 | `arcade_view.cpp` KSEG0 address translation and `[0x80000400, 0xA0000000)` range checks |
| **Phase E4 / E6** | 4 | 11 | `arcade_arenas.cpp` raw reads of `NM_MODE`, `NM_MENU_SCREEN`, `NM_VENUE`, `NM_FE_SEQ` (plus 22 `lift_bases.*` tables in `lift_bases.h`) |
| **Phase E6 / E7** | 1 | 2 | `arcade_packs.cpp` extended-RDRAM pack region (`0x88000000..0x90000000`) |
| **Phase E7** | 1 | 1 | `arcade_packs.cpp` high-heap ceiling (`0x90000000`) |
| **Phase E8** | 19 | 32 | `crash_report.cpp` (`0x807F2000..0x807F32E4`, `0x81000000`), `main.cpp` speed policy (`0x800457A0`, `0x801532C0`) & write-watch (`0x807F2F10`, `0x807F2F30`), `nm_replay.cpp` (`MOD_RAM` & 1,047-entry `nm_replay_map.h`) |
| **Phase F** | 6 | 26 | `main.cpp` boot-time six-man ROM/blob/BSS patches (`0x80000400`, `0x80052E2C`, `0x8016B9F0`, `0x80196000`, `0x80780000`) and `lift_mem.h` / `lift_call.h` / `lift_twin.*` (`0x80000000` KSEG0 base) |

---

## 2. Complete Layout Macro & Base-Table Reference (`SIX_*`, `NM_*`, `lift_bases.*`)

### 2.1 Runtime `NM_*` Address Constants (Host Code)

Only **4** `NM_*` constants outside `src/main/native/` and `src/romimport/` denote live N64 RDRAM addresses. All four are defined in `src/main/arcade_arenas.cpp`:

| Macro / Constant | Resolved Hex | `nm_globals.h` Symbol | Access | Call Sites | Retirement Phase |
|---|---|---|---|---|---|
| `NM_MODE` | `0x800457A0` | `nm::addr::front_end_mode` (`s32`) | Read | `arcade_arenas.cpp:482,675,875` | Phase E4 / E6 |
| `NM_MENU_SCREEN` | `0x800457A4` | `nm::addr::menu_screen` (`s16`) | Read | `arcade_arenas.cpp:669,679,879` | Phase E4 / E6 |
| `NM_VENUE` | `0x800A10F1` | `nm::addr::match_venue` (`u8`) | Read | `arcade_arenas.cpp:483,615` | Phase E4 / E6 |
| `NM_FE_SEQ` | `0x800A872C` | `nm::addr::front_end_sequence` (`s32`) | Read | `arcade_arenas.cpp:668,678,878` | Phase E4 / E6 |

Other `NM_*` identifiers found outside `src/main/native/` are **not** live RDRAM boundary addresses:

- **Environment variables (host process config):** `NM_AKI_ARENAS` (`arcade_aki_arenas.cpp:1056`), `NM_COMMENTARY_BUILD` (`arcade_commentary_build.cpp:178,198`), `NM_FIRSTRUN` (`arcade_firstrun.cpp:544`), `NM_FIRSTRUN_ONLY` (`main.cpp:1604`), `NM_HEADLESS` (`arcade_startup_status.cpp:165`, `nm_replay.cpp:632`), `NM_LOCKSTEP` (`nm_replay.cpp:648`), `NM_REPLAY_*` (`nm_replay.cpp:320..668`), `NM_STATUS_SHOT` (`arcade_startup_status.cpp:210`), `NM_WWE13_MEDIA` (`arcade_wwe13_media.cpp:285`).
- **Lifted-code build macros:** `NM_SELF`, `NM_TICK()` (`src/game/nm_native.h:263-264,323-325`).
- **Offline ROM-importer constants:** `NM_MAIN_VRAM` (`0x80000400`), `NM_ROSTER_TABLE` (`0x80047124`), `NM_STRUCTS` (`0x80401010`), `NM_UNPACK` (`0x80005F8C`), and file-index constants (`NM_MREC`, `NM_ANIM0`, `NM_PHOTO_FILE0`, etc.) in `src/romimport/*.cpp` (offline ROM extraction only; zero live RDRAM reads).
- **String labels in `nm_replay_map.h`:** 20 member name strings (`NM_ATTRACT_COUNTER`, `NM_CULL_K`, `NM_DEMO_TABLE`, `NM_ENTRANCES`, `NM_FRAME_DL`, `NM_HUD_LABEL`, `NM_HUD_TABLE_DEMO`, `NM_ITEM_GROUP`, `NM_LEGAL_PAGE`, `NM_MENU_TABLE`, `NM_MULTIPLAY_ITEMS`, `NM_PADS`, `NM_PAGE_TABLE`, `NM_RING_EDGE_B`, `NM_RR_SPOTS`, `NM_RR_TABLE_B`, `NM_RULE_ROWS`, `NM_TAB_TABLE`, `NM_TAB_TABLE_END`, plus `SIX_DLTAB`, `SIX_RESULT6`) inside the QA hash table (Section 3.7).

### 2.2 Complete `SIX_*` Layout Macro Table (`six_layout.h` & `lifted_layout.h`)

`src/main/six_layout.h` and `src/game/lifted_layout.h` are **byte-for-byte identical** and define **134** constants (`SIX_SLOTS = 32` plus 133 relocated N64 addresses; 130 match an exact `nm::addr::*` symbol in `nm_globals.h`). Only **9** of these constants are referenced by host boundary code outside `src/main/native/` and `src/game/mod_native.cpp`; the rest are referenced only by converted/lifted game code.

| Constant | Resolved Address | Stock Address | Slot Stride | `nm_globals.h` Symbol | Host Boundary Call Sites | Purpose |
|---|---|---|---|---|---|---|
| `SIX_SLOTS` | `32` | — | `—` | — | `src/main/arcade_scene.cpp:36`, `src/main/arcade_view.cpp:1591`, `src/main/arcade_view.cpp:1604` | Maximum wrestler/model slots in six-man layout (32) |
| `SIX_OVLE_BSS_END` | `0x80196000` | — | `—` | `nm::addr::heap_base` | `src/main/main.cpp:269` | the BSS end of the match overlay (stock 0x8016B9F0): its moved arrays |
| `SIX_HEAP` | `0x80196000` | — | `—` | `nm::addr::heap_base` | *(none outside native/lifted)* | the game heap, between the two |
| `SIX_HEAP_END` | `0x804B0000` | — | `—` | — | *(none outside native/lifted)* | the game heap, between the two |
| `SIX_RW_DLTAB` | `0x80784CDC` | — | `—` | `nm::addr::six_display_list_table` | `src/main/arcade_view.cpp:2131` | the engine blob: rw_dltab, u32[2], the display lists of a frame (they move with the blob) |
| `SIX_80060BA0` | `0x805EA9A0` | `0x80060BA0` | `0x258` | `nm::addr::frame_draw_list` | *(none outside native/lifted)* | scene draw list (u32, 150 a slot) (0x258 a slot) |
| `SIX_80061D40` | `0x805EF4A0` | `0x80061D40` | `0x258` | `nm::addr::draw_build_queue` | `src/main/arcade_scene.cpp:29` | scene sorted groups (u32, 150 a slot) (0x258 a slot) |
| `SIX_80069F20` | `0x804B0000` | `0x80069F20` | `0xC0` | — | `src/main/arcade_bones.cpp:246` | model anim stream state (0xC0 a slot) |
| `SIX_8006A228` | `0x804B1800` | `0x8006A228` | `0x8` | `nm::addr::slot_rope_hold_ropes` | *(none outside native/lifted)* | model anim bytes (0x8 a slot) |
| `SIX_8006A248` | `0x804B1900` | `0x8006A248` | `0x8` | `nm::addr::slot_rope_hold_sides` | *(none outside native/lifted)* | model anim bytes 2 (0x8 a slot) |
| `SIX_8006A268` | `0x804B1A00` | `0x8006A268` | `0x1` | `nm::addr::model_slot_body_class` | `src/main/arcade_bones.cpp:46` | model body class (0x1 a slot) |
| `SIX_80070D02` | `0x804B1A20` | `0x80070D02` | `0x2` | `nm::addr::model_slot_size` | *(none outside native/lifted)* | model s16 (func_80013F48) (0x2 a slot) |
| `SIX_80070D0A` | `0x804B1A60` | `0x80070D0A` | `0x2` | `nm::addr::model_slot_body_type` | *(none outside native/lifted)* | model short (0x80048A48 id) (0x2 a slot) |
| `SIX_80070D12` | `0x804B1AA0` | `0x80070D12` | `0x2` | `nm::addr::model_slot_requested_costumes` | *(none outside native/lifted)* | model variant/costume (0x2 a slot) |
| `SIX_80070D20` | `0x804B1AE0` | `0x80070D20` | `0x10` | `nm::addr::model_slot_mesh_pools` | *(none outside native/lifted)* | model 16-byte record (0x10 a slot) |
| `SIX_80070D60` | `0x804B1CE0` | `0x80070D60` | `0x410` | `nm::addr::model_slot_extra_parts` | *(none outside native/lifted)* | model buffer (0x410 a slot) |
| `SIX_80071DA0` | `0x804B9EE0` | `0x80071DA0` | `0x1130` | `nm::addr::model_slot_extra_bones` | *(none outside native/lifted)* | model buffer 2 (0x1130 a slot) |
| `SIX_80076260` | `0x804DC4E0` | `0x80076260` | `0x1` | `nm::addr::model_slot_loaded` | *(none outside native/lifted)* | model loaded flag (0x1 a slot) |
| `SIX_80076264` | `0x804DC500` | `0x80076264` | `0x2` | `nm::addr::model_slot_superstars` | *(none outside native/lifted)* | model loaded id (0x2 a slot) |
| `SIX_8007626C` | `0x804DC540` | `0x8007626C` | `0x1` | `nm::addr::model_slot_costumes` | *(none outside native/lifted)* | model loaded variant (0x1 a slot) |
| `SIX_80076270` | `0x804DC560` | `0x80076270` | `0x2` | `nm::addr::model_slot_ids` | *(none outside native/lifted)* | model requested id (0x2 a slot) |
| `SIX_80076278` | `0x804DC5A0` | `0x80076278` | `0x1` | `nm::addr::model_slot_load_states` | *(none outside native/lifted)* | model load state (0x1 a slot) |
| `SIX_80076588` | `0x804DC5C0` | `0x80076588` | `0x1` | `nm::addr::model_slot_hand_pose` | `src/main/arcade_bones.cpp:488`, `src/main/arcade_view.cpp:1643` | model attachment state (0x1 a slot) |
| `SIX_80076590` | `0x804DC5E0` | `0x80076590` | `0x4` | `nm::addr::model_slot_hand_part_marks` | *(none outside native/lifted)* | model attachment parts (0x4 a slot) |
| `SIX_800765A0` | `0x804DC660` | `0x800765A0` | `0x90` | `nm::addr::hand_mesh_triple_pools` | *(none outside native/lifted)* | model face parts set A (0x90 a slot) |
| `SIX_800767E0` | `0x804DD860` | `0x800767E0` | `0x50` | `nm::addr::hand_mesh_buffers` | *(none outside native/lifted)* | model face parts set B (0x50 a slot) |
| `SIX_80076BC0` | `0x804DE260` | `0x80076BC0` | `0x40` | `nm::addr::six_hand_joints` | *(none outside native/lifted)* | model joint copies (0x40 a slot) |
| `SIX_80076CC0` | `0x804DEA60` | `0x80076CC0` | `0x4` | `nm::addr::model_slot_fade_level` | *(none outside native/lifted)* | model blend (0x4 a slot) |
| `SIX_80076CD0` | `0x804DEAE0` | `0x80076CD0` | `0x4` | `nm::addr::model_slot_fade_rate` | *(none outside native/lifted)* | model fade rate (0x4 a slot) |
| `SIX_80076CE0` | `0x804DEB60` | `0x80076CE0` | `0x2` | `nm::addr::model_slot_fade_frames_a` | *(none outside native/lifted)* | model timer (0x2 a slot) |
| `SIX_80076CE8` | `0x804DEBA0` | `0x80076CE8` | `0x2` | `nm::addr::model_slot_fade_frames_b` | *(none outside native/lifted)* | model timer copy (0x2 a slot) |
| `SIX_80076CF0` | `0x804DEBE0` | `0x80076CF0` | `0x1` | `nm::addr::model_slot_morph_scaled` | *(none outside native/lifted)* | model byte (0x1 a slot) |
| `SIX_80076CF8` | `0x804DEC00` | `0x80076CF8` | `0x8` | `nm::addr::model_slot_picture_blocks` | *(none outside native/lifted)* | model handles (0x8 a slot) |
| `SIX_80077120` | `0x804DED00` | `0x80077120` | `0x2A` | `nm::addr::model_slot_part_states` | *(none outside native/lifted)* | model texture/part state (0x2A a slot) |
| `SIX_8008826F` | `0x804DF240` | `0x8008826F` | `0x2` | `nm::addr::slot_belt_wearer` | *(none outside native/lifted)* | model attached (model, node) byte pairs (0x2 a slot) |
| `SIX_80088278` | `0x804DF280` | `0x80088278` | `0xDC` | `nm::addr::belt_models` | *(none outside native/lifted)* | model attached scene object (0xDC a slot) |
| `SIX_800885E8` | `0x804E0E00` | `0x800885E8` | `0x24` | `nm::addr::belt_slot_triple_pools` | *(none outside native/lifted)* | model DL object (0x24 a slot) |
| `SIX_80088678` | `0x804E1280` | `0x80088678` | `0x10` | `nm::addr::belt_slot_pose_meshes` | *(none outside native/lifted)* | model DL object 2 (0x10 a slot) |
| `SIX_800886B8` | `0x804E1480` | `0x800886B8` | `0x14` | `nm::addr::belt_slot_picture_entries` | *(none outside native/lifted)* | model DL object 3 (0x14 a slot) |
| `SIX_80088708` | `0x804E1700` | `0x80088708` | `0x10` | `nm::addr::belt_slot_mesh_pools` | *(none outside native/lifted)* | model DL object 4 (0x10 a slot) |
| `SIX_80088748` | `0x804E1900` | `0x80088748` | `0xDC` | `nm::addr::model_shadow_objects` | *(none outside native/lifted)* | model shadow object (0xDC a slot) |
| `SIX_80088F10` | `0x804E3480` | `0x80088F10` | `0x2` | `nm::addr::model_shadow_frame_counters` | *(none outside native/lifted)* | model shadow state (0x2 a slot) |
| `SIX_8008FA70` | `0x804E34C0` | `0x8008FA70` | `0x448` | `nm::addr::slot_moveset_move_ids` | *(none outside native/lifted)* | per-model anim table A (0x448 a slot) |
| `SIX_80091CC0` | `0x804EBDC0` | `0x80091CC0` | `0x1810` | `nm::addr::model_slot_bones` | `src/main/arcade_bones.cpp:46`, `src/main/arcade_scene.cpp:36`, `src/main/arcade_scene.cpp:36`, `src/main/arcade_scene.cpp:37`, `src/main/arcade_view.cpp:1633` | model render struct (0x1810 a slot) |
| `SIX_80097FB8` | `0x8051BFC0` | `0x80097FB8` | `0x8` | `nm::addr::slot_extras` | *(none outside native/lifted)* | match results (0x8 a slot) |
| `SIX_8009ED10` | `0x8051C0C0` | `0x8009ED10` | `0x2` | `nm::addr::slot_difficulty` | *(none outside native/lifted)* | CPU difficulty (0x2 a slot) |
| `SIX_8009ED20` | `0x8051C100` | `0x8009ED20` | `0x1` | `nm::addr::slot_human_flags` | *(none outside native/lifted)* | slot human flag (0x1 a slot) |
| `SIX_8009ED24` | `0x8051C120` | `0x8009ED24` | `0x1` | `nm::addr::team_sizes` | *(none outside native/lifted)* | slot team/queue size (0x1 a slot) |
| `SIX_8009EDA0` | `0x8051C140` | `0x8009EDA0` | `0xC` | `nm::addr::controller_records` | *(none outside native/lifted)* | controller pads per port (0xC a slot) |
| `SIX_8009FDF4` | `0x8051C2C0` | `0x8009FDF4` | `0x1` | `nm::addr::match_end_target_slots` | *(none outside native/lifted)* | result byte (0x1 a slot) |
| `SIX_8009FE58` | `0x8051C2E0` | `0x8009FE58` | `0x4` | `nm::addr::slot_elimination_seconds` | *(none outside native/lifted)* | elimination time (0x4 a slot) |
| `SIX_8009FE78` | `0x8051C360` | `0x8009FE78` | `0x40` | `nm::addr::unpacked_movesets` | *(none outside native/lifted)* | per-slot block (0x40 a slot) |
| `SIX_8009FF90` | `0x8051CB60` | `0x8009FF90` | `0x448` | `nm::addr::slot_move_variant_table` | *(none outside native/lifted)* | per-model anim table B (0x448 a slot) |
| `SIX_800A10CC` | `0x80525460` | `0x800A10CC` | `0x1` | `nm::addr::slot_model_flag` | *(none outside native/lifted)* | model byte (0x1 a slot) |
| `SIX_800A10D9` | `0x80525480` | `0x800A10D9` | `0x1` | `nm::addr::slot_model_clear_bytes` | *(none outside native/lifted)* | model byte 2 (0x1 a slot) |
| `SIX_800A1130` | `0x805254A0` | `0x800A1130` | `0xB24` | `nm::addr::slot_bone_bounds` | `src/main/arcade_bones.cpp:46` | model bones (0xB24 a slot) |
| `SIX_800A3DC0` | `0x8053B920` | `0x800A3DC0` | `0x1C` | `nm::addr::slot_result_records` | *(none outside native/lifted)* | rumble per-slot record (0x1C a slot) |
| `SIX_800A4038` | `0x8053BCA0` | `0x800A4038` | `0x4` | `nm::addr::match_slot_superstars` | *(none outside native/lifted)* | slot wrestler id (0x4 a slot) |
| `SIX_800A4050` | `0x8053BD20` | `0x800A4050` | `0x5B0` | `nm::addr::model_slot_parts` | *(none outside native/lifted)* | model parts (0x5B0 a slot) |
| `SIX_800A5720` | `0x80547320` | `0x800A5720` | `0x224` | `nm::addr::slot_move_records` | *(none outside native/lifted)* | special move map (0x224 a slot) |
| `SIX_800A6028` | `0x8054B7A0` | `0x800A6028` | `0x4` | `nm::addr::match_slot_controllers` | *(none outside native/lifted)* | slot pad (0x4 a slot) |
| `SIX_800A84F0` | `0x8054B820` | `0x800A84F0` | `0x1` | `nm::addr::model_slot_spirit` | *(none outside native/lifted)* | slot byte (0x1 a slot) |
| `SIX_800A8958` | `0x8054B840` | `0x800A8958` | `0x4` | `nm::addr::match_slot_costumes` | *(none outside native/lifted)* | slot costume (0x4 a slot) |
| `SIX_800A8980` | `0x8054B8C0` | `0x800A8980` | `0x270` | `nm::addr::model_slot_records` | `src/main/arcade_scene.cpp:43` | model descriptor (0x270 a slot) |
| `SIX_800A9458` | `0x805506C0` | `0x800A9458` | `0x1` | `nm::addr::model_slot_blood_level` | *(none outside native/lifted)* | model variant (0x1 a slot) |
| `SIX_800A9946` | `0x805506E0` | `0x800A9946` | `0x2` | `nm::addr::match_area_build_costumes` | *(none outside native/lifted)* | model costume (0x2 a slot) |
| `SIX_800AA078` | `0x80550720` | `0x800AA078` | `0x4` | `nm::addr::run_in_conditions` | *(none outside native/lifted)* | team int (0x4 a slot) |
| `SIX_800AA090` | `0x805507A0` | `0x800AA090` | `0x4D10` | `nm::addr::slot_move_record_table` | *(none outside native/lifted)* | AI per model (0x4D10 a slot) |
| `SIX_80145210` | `0x8018A010` | `0x80145210` | `0x3` | `nm::addr::slot_clocks` | *(none outside native/lifted)* | CPU timers per slot (func_800F0D04) (0x3 a slot) |
| `SIX_8014521C` | `0x80189D90` | `0x8014521C` | `0x14` | `nm::addr::ai_plan_history` | *(none outside native/lifted)* | CPU recent actions per model (0x14 a slot) |
| `SIX_801452C4` | `0x8018A0F0` | `0x801452C4` | `0x2` | — | *(none outside native/lifted)* | CPU last action per model (func_800F03F0) (0x2 a slot) |
| `SIX_801452CC` | `0x8018A130` | `0x801452CC` | `0x2` | `nm::addr::cpu_same_plan_timers` | *(none outside native/lifted)* | CPU same-action frames per model (func_800F03F0) (0x2 a slot) |
| `SIX_80154638` | `0x8016B9F0` | `0x80154638` | `0xC` | `nm::addr::player_hud_slots` | *(none outside native/lifted)* | HUD entry per wrestler (0xC a slot) |
| `SIX_80154668` | `0x8016BB70` | `0x80154668` | `0xDC` | `nm::addr::player_hud_panel_bones` | *(none outside native/lifted)* | HUD panel sprite A (0xDC a slot) |
| `SIX_801549D8` | `0x8016D6F0` | `0x801549D8` | `0x8` | `nm::addr::hud_player_picture_copies` | *(none outside native/lifted)* | HUD texture/palette (0x8 a slot) |
| `SIX_80154AA8` | `0x8016D7F0` | `0x80154AA8` | `0x34` | `nm::addr::player_hud_panel_parts` | *(none outside native/lifted)* | HUD sprite params (0x34 a slot) |
| `SIX_80154B78` | `0x8016DE70` | `0x80154B78` | `0x1` | `nm::addr::player_hud_palette_choice` | *(none outside native/lifted)* | HUD color index (0x1 a slot) |
| `SIX_80154B80` | `0x8016DE90` | `0x80154B80` | `0xDC` | `nm::addr::hud_special_quad_bones` | *(none outside native/lifted)* | HUD sprite D (0xDC a slot) |
| `SIX_80154F08` | `0x8016FA10` | `0x80154F08` | `0x34` | `nm::addr::player_hud_mark_parts` | *(none outside native/lifted)* | HUD sprite D params 1 (0x34 a slot) |
| `SIX_80154FD8` | `0x80170090` | `0x80154FD8` | `0x34` | `nm::addr::player_hud_special_parts` | *(none outside native/lifted)* | HUD sprite D params 2 (0x34 a slot) |
| `SIX_801550A8` | `0x80170710` | `0x801550A8` | `0x34` | `nm::addr::player_hud_danger_parts` | *(none outside native/lifted)* | HUD sprite D params 3 (0x34 a slot) |
| `SIX_80155178` | `0x80170D90` | `0x80155178` | `0x8` | `nm::addr::hud_panel_picture_pairs` | *(none outside native/lifted)* | HUD image refs (0x8 a slot) |
| `SIX_80155198` | `0x80170E90` | `0x80155198` | `0xDC` | `nm::addr::player_hud_icon_bones` | *(none outside native/lifted)* | HUD sprite C (0xDC a slot) |
| `SIX_80155508` | `0x80172A10` | `0x80155508` | `0x34` | `nm::addr::hud_player_quad3_parts` | *(none outside native/lifted)* | HUD sprite C params (0x34 a slot) |
| `SIX_801556F0` | `0x80173090` | `0x801556F0` | `0xDC` | `nm::addr::player_hud_spirit_bar_bones` | *(none outside native/lifted)* | HUD panel sprite (0xDC a slot) |
| `SIX_80155A60` | `0x80174C10` | `0x80155A60` | `0x34` | `nm::addr::player_hud_spirit_bar_parts` | *(none outside native/lifted)* | HUD sprite E params (0x34 a slot) |
| `SIX_80155B30` | `0x80175290` | `0x80155B30` | `0x8` | `nm::addr::rumble_name_plate_pictures` | *(none outside native/lifted)* | HUD texture pair (0x8 a slot) |
| `SIX_80155B50` | `0x80175390` | `0x80155B50` | `0xDC` | `nm::addr::player_hud_name_plate_bones` | *(none outside native/lifted)* | HUD panel sprite (0xDC a slot) |
| `SIX_80155EC0` | `0x80176F10` | `0x80155EC0` | `0x34` | `nm::addr::player_hud_name_plate_parts` | *(none outside native/lifted)* | HUD sprite B params (0x34 a slot) |
| `SIX_80157F60` | `0x80177590` | `0x80157F60` | `0x294` | `nm::addr::player_hud_number_bones` | *(none outside native/lifted)* | HUD digits (0x294 a slot) |
| `SIX_801589B0` | `0x8017C810` | `0x801589B0` | `0x3` | `nm::addr::rw_rumble_count_digits` | *(none outside native/lifted)* | HUD digit chars (0x3 a slot) |
| `SIX_80158EC0` | `0x8017C870` | `0x80158EC0` | `0x14` | `nm::addr::slot_place_x` | *(none outside native/lifted)* | camera position snapshot (0x14 a slot) |
| `SIX_801590C0` | `0x8018A170` | `0x801590C0` | `0x4` | `nm::addr::taunt_turn_angles` | *(none outside native/lifted)* | per-slot word (state 27 taunt, func_800E67F0) (0x4 a slot) |
| `SIX_801590D0` | `0x8018A070` | `0x801590D0` | `0x4` | `nm::addr::slot_run_headings` | *(none outside native/lifted)* | per-slot word (func_8010EFB0 / func_8010FF78) (0x4 a slot) |
| `SIX_801590E0` | `0x8017CAF0` | `0x801590E0` | `0x3C` | `nm::addr::move_tallies` | *(none outside native/lifted)* | input history per model (30 byte pairs; wrestler +0x344 points at its own) (0x3C a slot) |
| `SIX_801591D0` | `0x8017D270` | `0x801591D0` | `0x4` | `nm::addr::pin_hold_damage_timer` | *(none outside native/lifted)* | action counter (0x4 a slot) |
| `SIX_80159218` | `0x8017D2F0` | `0x80159218` | `0x4` | `nm::addr::slot_falls` | *(none outside native/lifted)* | team score part (0x4 a slot) |
| `SIX_80159240` | `0x8018A1F0` | `0x80159240` | `0x4` | `nm::addr::hold_grapple_distances` | *(none outside native/lifted)* | per-slot float (state 127 hold from a grapple, func_80119E00) (0x4 a slot) |
| `SIX_80159250` | `0x8018A270` | `0x80159250` | `0x2` | `nm::addr::grapple_rope_walk_heading` | *(none outside native/lifted)* | D-pad copy per slot (states 17 / 19 rope walk, func_8011BAC4) (0x2 a slot) |
| `SIX_80159270` | `0x8017D370` | `0x80159270` | `0x4` | `nm::addr::e3_timers` | *(none outside native/lifted)* | per-model timer (func_80122AB0, model +0x9E) (0x4 a slot) |
| `SIX_80159280` | `0x8018A2B0` | `0x80159280` | `0x4` | `nm::addr::grapple_reversal_target_slot` | *(none outside native/lifted)* | target slot per slot (state 129 grapple reversed, func_80125190) (0x4 a slot) |
| `SIX_80159290` | `0x8017D3F0` | `0x80159290` | `0x18` | `nm::addr::grapple_steer_records` | *(none outside native/lifted)* | run/rope record (0x18 a slot) |
| `SIX_801592F0` | `0x8018A330` | `0x801592F0` | `0x18` | `nm::addr::turnaround_partner_offset` | *(none outside native/lifted)* | move place record (state 89 move in progress, func_80129128: +8 distance, +0x10 angle) (0x18 a slot) |
| `SIX_801593A0` | `0x8017D6F0` | `0x801593A0` | `0x2` | `nm::addr::slot_last_anim_file` | *(none outside native/lifted)* | per-model s16 (func_8012F848: +0xA6) (0x2 a slot) |
| `SIX_801593A8` | `0x8017D730` | `0x801593A8` | `0xC` | `nm::addr::slot_look_angles` | *(none outside native/lifted)* | head-look angles (0xC a slot) |
| `SIX_801593D8` | `0x8017D8B0` | `0x801593D8` | `0x4` | `nm::addr::slot_animation_start_kind` | *(none outside native/lifted)* | head-look value (0x4 a slot) |
| `SIX_80159420` | `0x8017D930` | `0x80159420` | `0x4` | `nm::addr::mash_presses` | *(none outside native/lifted)* | press counter (0x4 a slot) |
| `SIX_80159430` | `0x8017D9B0` | `0x80159430` | `0x4` | `nm::addr::mash_counts` | *(none outside native/lifted)* | press count (0x4 a slot) |
| `SIX_80159440` | `0x8017DA30` | `0x80159440` | `0x4` | `nm::addr::mash_steps_since` | *(none outside native/lifted)* | press delay (0x4 a slot) |
| `SIX_80159450` | `0x8017DAB0` | `0x80159450` | `0x2` | `nm::addr::reversal_counts` | *(none outside native/lifted)* | per-model flags (func_80132FFC) (0x2 a slot) |
| `SIX_80159458` | `0x8017DAF0` | `0x80159458` | `0x2` | `nm::addr::reversal_button_bits` | *(none outside native/lifted)* | per-model flags 2 (func_80132FFC) (0x2 a slot) |
| `SIX_80159460` | `0x8018A630` | `0x80159460` | `0x18` | `nm::addr::ground_grapple_offset_records` | *(none outside native/lifted)* | move place record 2 (state 70 ground grapple set-up, func_80136240) (0x18 a slot) |
| `SIX_801594C0` | `0x8017DB30` | `0x801594C0` | `0x4` | `nm::addr::held_damage_step_count` | *(none outside native/lifted)* | hold counter (0x4 a slot) |
| `SIX_801594E0` | `0x8017DBB0` | `0x801594E0` | `0xC` | `nm::addr::ai_move_list_counts` | *(none outside native/lifted)* | CPU move-list counts (func_800FB038) (0xC a slot) |
| `SIX_80159518` | `0x8017DD30` | `0x80159518` | `0x38` | `nm::addr::control_histories` | *(none outside native/lifted)* | input per slot (0x38 a slot) |
| `SIX_80159608` | `0x8017E430` | `0x80159608` | `0x4` | `nm::addr::area_change_slot_order` | *(none outside native/lifted)* | sequence slot list (0x4 a slot) |
| `SIX_8015961C` | `0x8017E4B0` | `0x8015961C` | `0x2` | `nm::addr::match_slot_model_costumes` | *(none outside native/lifted)* | costume per slot (0x2 a slot) |
| `SIX_80159630` | `0x8017E4F0` | `0x80159630` | `0x10` | `nm::addr::ai_move_list_c` | *(none outside native/lifted)* | CPU move list C (func_800FB038) (0x10 a slot) |
| `SIX_80159680` | `0x8017E6F0` | `0x80159680` | `0x10` | `nm::addr::ai_move_list_f` | *(none outside native/lifted)* | CPU move list F (func_800FB038) (0x10 a slot) |
| `SIX_801596C0` | `0x8017E8F0` | `0x801596C0` | `0xB0` | `nm::addr::ai_records` | *(none outside native/lifted)* | CPU AI per slot (0xB0 a slot) |
| `SIX_80159990` | `0x8017FEF0` | `0x80159990` | `0x358` | `nm::addr::wrestler_records` | *(none outside native/lifted)* | wrestlers (0x358 a slot) |
| `SIX_8016B300` | `0x801869F0` | `0x8016B300` | `0x10` | `nm::addr::ai_move_list_e` | *(none outside native/lifted)* | CPU move list E (func_800FB038) (0x10 a slot) |
| `SIX_8016B350` | `0x80186BF0` | `0x8016B350` | `0x88` | `nm::addr::reach_state_entries` | *(none outside native/lifted)* | per-slot 17 records (0x88 a slot) |
| `SIX_8016B570` | `0x80187CF0` | `0x8016B570` | `0x2` | `nm::addr::match_memory_slot_superstars` | *(none outside native/lifted)* | slot in use (0x2 a slot) |
| `SIX_8016B580` | `0x80187D30` | `0x8016B580` | `0x4` | `nm::addr::ai_slot_move_kind` | *(none outside native/lifted)* | pending action (0x4 a slot) |
| `SIX_8016B5A0` | `0x80187DB0` | `0x8016B5A0` | `0x20` | `nm::addr::wrestler_state_histories` | *(none outside native/lifted)* | state history (0x20 a slot) |
| `SIX_8016B620` | `0x801881B0` | `0x8016B620` | `0xC` | `nm::addr::ai_move_list_d` | *(none outside native/lifted)* | CPU move list D (func_800FB038) (0xC a slot) |
| `SIX_8016B658` | `0x80188330` | `0x8016B658` | `0x30` | `nm::addr::ai_move_list_a` | *(none outside native/lifted)* | CPU move list A (func_800FB038) (0x30 a slot) |
| `SIX_8016B718` | `0x80188930` | `0x8016B718` | `0x1` | `nm::addr::ai_slot_prefers_move_kind` | *(none outside native/lifted)* | per-wrestler char (0x1 a slot) |
| `SIX_8016B728` | `0x80188950` | `0x8016B728` | `0x70` | `nm::addr::wrestler_body_part_radii` | *(none outside native/lifted)* | hit radius (0x70 a slot) |
| `SIX_8016B8F0` | `0x80189750` | `0x8016B8F0` | `0xC` | `nm::addr::pin_count_clocks` | *(none outside native/lifted)* | per-slot state (0xC a slot) |
| `SIX_8016B920` | `0x801898D0` | `0x8016B920` | `0x2` | `nm::addr::match_slot_entrants` | *(none outside native/lifted)* | roster id per slot (0x2 a slot) |
| `SIX_8016B940` | `0x80189910` | `0x8016B940` | `0x20` | `nm::addr::ai_move_list_b` | *(none outside native/lifted)* | CPU move list B (func_800FB038) (0x20 a slot) |
| `SIX_8016B9D0` | `0x80189D10` | `0x8016B9D0` | `0x4` | `nm::addr::slot_controllers_in_match` | *(none outside native/lifted)* | slot controller port (0x4 a slot) |

### 2.3 Relocated Table Defaults (`src/game/lift_bases.h`)

All **22** `lift_bases.*` pointers start at the stock guest addresses below and are retired together in **Phase E4** (Hazard **H7**):

| `lift_bases` Field | Default Hex | `nm_globals.h` Symbol | Purpose |
|---|---|---|---|
| `lift_bases.arena_lists` | `0x80050000` | *(+0x30 after `nm::addr::outfit_hat_disable_flags`)* | the arena's ring, crowd, truss, apron and rope lists: the game's arena data read in place (mod/src/arena.c arena_lists) |
| `lift_bases.arena_close` | `0x80050000` | *(+0x30 after `nm::addr::outfit_hat_disable_flags`)* | the arena's entrance close-up scene: the game's arena data read in place (mod/src/arena.c arena_close) |
| `lift_bases.arena_table` | `0x80050000` | *(+0x30 after `nm::addr::outfit_hat_disable_flags`)* | the arena's announce table and steps (mod/src/arena.c arena_table) |
| `lift_bases.arena_zone_top` | `0x80147E20` | `nm::addr::arena_zone_top_default` *(addr-only)* | the announce table top's zone list (mod/src/arena.c arena_zone_top) |
| `lift_bases.arena_zone_t28` | `0x80147E28` | `nm::addr::arena_zone_t28_default` *(addr-only)* | the announce table's first plane zone list (mod/src/arena.c arena_zone_t28) |
| `lift_bases.arena_zone_t30` | `0x80147E30` | `nm::addr::arena_zone_t30_default` *(addr-only)* | the announce table's second plane zone list (mod/src/arena.c arena_zone_t30) |
| `lift_bases.arena_zone_plane` | `0x80147B7C` | `nm::addr::arena_zone_plane_default` *(addr-only)* | the far plane's zone list (mod/src/arena.c arena_zone_plane) |
| `lift_bases.arena_zone_aisle` | `0x80147408` | `nm::addr::arena_zone_aisle_default` *(addr-only)* | the aisle's zone list (mod/src/arena.c arena_zone_aisle) |
| `lift_bases.arena_rec_top` | `0x80147E38` | `nm::addr::arena_rec_top_default` *(addr-only)* | the table top's record (mod/src/arena.c arena_rec_top) |
| `lift_bases.arena_brk_val` | `0x80147218` | `nm::addr::arena_brk_wall_value` *(addr-only)* | the table broken: the record its link is set to (mod/src/arena.c arena_brk_val) |
| `lift_bases.arena_brk_at` | `0x80147214` | `nm::addr::arena_brk_wall_slot` *(addr-only)* | the table broken: the link it sets (mod/src/arena.c arena_brk_at) |
| `lift_bases.arena_brk_zone` | `0x8014CACC` | `nm::addr::arena_brk_zone_default` *(addr-only)* | the table broken: the floor zone it clears (mod/src/arena.c arena_brk_zone) |
| `lift_bases.arena_zone_table` | `0x8014D290` | `nm::addr::ring_zone_table` *(addr-only)* | the ring's zone table (19 rows of 4 quadrant lists): the arena's own copy, row 0 its own lists (src/main/native/native_arena_walls.cpp) |
| `lift_bases.arena_zone_fix0` | `0x80147BB4` | `nm::addr::arena_zone_fix0_default` *(addr-only)* | func_80140FD4's fixed zone list 0: the arena's own (src/main/native/native_arena_walls.cpp) |
| `lift_bases.arena_zone_fix4` | `0x80147BF4` | `nm::addr::arena_zone_fix4_default` *(addr-only)* | func_80140FD4's fixed zone list 4: the arena's own (src/main/native/native_arena_walls.cpp) |
| `lift_bases.arena_zone_fix1` | `0x80147BC4` | `nm::addr::arena_zone_fix1_default` *(addr-only)* | func_80140FD4's fixed zone list 1: the arena's own (src/main/native/native_arena_walls.cpp) |
| `lift_bases.arena_zone_fix5` | `0x80147C04` | `nm::addr::arena_zone_fix5_default` *(addr-only)* | func_80140FD4's fixed zone list 5: the arena's own (src/main/native/native_arena_walls.cpp) |
| `lift_bases.arena_zone_fix2` | `0x80147BD4` | `nm::addr::arena_zone_fix2_default` *(addr-only)* | func_80140FD4's fixed zone list 2: the arena's own (src/main/native/native_arena_walls.cpp) |
| `lift_bases.arena_zone_fix6` | `0x80147C14` | `nm::addr::arena_zone_fix6_default` *(addr-only)* | func_80140FD4's fixed zone list 6: the arena's own (src/main/native/native_arena_walls.cpp) |
| `lift_bases.arena_zone_fix3` | `0x80147BE4` | `nm::addr::arena_zone_fix3_default` *(addr-only)* | func_80140FD4's fixed zone list 3: the arena's own (src/main/native/native_arena_walls.cpp) |
| `lift_bases.arena_zone_fix7` | `0x80147C24` | `nm::addr::arena_zone_fix7_default` *(addr-only)* | func_80140FD4's fixed zone list 7: the arena's own (src/main/native/native_arena_walls.cpp) |
| `lift_bases.roster_pages_tab` | `0x800A9990` | `nm::addr::roster_pages_table` *(addr-only)* | expanded Superstar Select pages table (mod/src/roster.c roster_pages_tab, set in src/main/native/native_roster.cpp) |

---

## 3. Subsystem-by-Subsystem Literal RDRAM Address Inventory

Every literal address below is verified directly from source. **R/W** reflects how the host boundary file accesses that address (`Read`, `Write`, or `Both`).

### 3.1 Renderer (`arcade_view.cpp` & `src/game/raytracing.cpp`)

`arcade_view.cpp` walks F3DEX2 display lists out of RDRAM using its own `Mem` reader (`at(a) = rdram + (a - 0x80000000u)`), resolves segment/physical pointers, reads live bone matrices and hand poses for WWE '13 3D wrestlers, reads menu/entrance/replay state words, and inspects Titantron render targets. `raytracing.cpp` compares `dest_vaddr == 0x80062BA8u` to latch the camera projection/view matrices.

| Address | Expression / Macro | `nm_globals.h` Symbol | R/W | File & Line Citations | Migration Phase | Mirror Rule & Notes |
|---|---|---|---|---|---|---|
| `0x80043610` | `0x80043610u` | `nm::addr::colour_tint_frame` (`s16`) | **Read** | `arcade_view.cpp:801,2127` | **Phase E3** | **Mirror until Phase E3.** Frame buffer / slot index (`s16`); selects `SIX_RW_DLTAB[idx]` and matrix slot fallback |
| `0x800457A0` | `0x800457A0u` | `nm::addr::front_end_mode` (`s32`) | **Read** | `arcade_view.cpp:1020,1610,2113` | **Phase E3** | **Mirror (Tier 1) until Phase E3 / E8.** `s32` front-end mode (`0` = menus/entrance); checked for menu filter, WWE '13 wrestler entrance model, and entrance lighting |
| `0x800457A4` | `0x800457A4u` | `nm::addr::menu_screen` (`s16`) | **Read** | `arcade_view.cpp:1021,1610,2113` | **Phase E3** | **Mirror (Tier 1) until Phase E3 / E8.** `s16` menu screen (`42` = entrance); checked alongside `0x800457A0` |
| `0x80062BA8` | `0x80062BA8u` / `CAMERA_MATRIX` | `nm::addr::camera_matrix` (`f32`) | **Read** | `arcade_view.cpp:2273`, `src/game/raytracing.cpp:43,126` | **Phase E3** | **Mirror until Phase E3.** 64-byte combined camera matrix (`f32[16]`); copied into `snap_c_` (`arcade_view.cpp:2273`) and matched as `dest_vaddr` in `wcw_rt_latch_camera_multiply` (`raytracing.cpp:126`) |
| `0x801056D4` | `0x801056D4u` | `nm::addr::light_colour_red` (`s16`) | **Read** | `arcade_view.cpp:2114` | **Phase E3** | **Mirror until Phase E3.** Entrance lighting red channel (`s16`, neutral `0x80`) for WWE '13 arena pieces & crowd |
| `0x801056D6` | `0x801056D6u` | `nm::addr::light_colour_green` (`s16`) | **Read** | `arcade_view.cpp:2115` | **Phase E3** | **Mirror until Phase E3.** Entrance lighting green channel (`s16`, neutral `0x80`) |
| `0x801056D8` | `0x801056D8u` | `nm::addr::light_colour_blue` (`s16`) | **Read** | `arcade_view.cpp:2116` | **Phase E3** | **Mirror until Phase E3.** Entrance lighting blue channel (`s16`, neutral `0x80`) |
| `0x80162A7C` | `0x80162A7Cu` | `nm::addr::scene_word` (`s32`) | **Read** | `arcade_view.cpp:2145` | **Phase E3** | **Mirror (Tier 1/2) until Phase E3.** `s32` instant-replay / scene word (bits 2 and 8 active during replay; controls Smooth Motion interpolation) |
| `0x804DC5C0` | `SIX_80076588` | `nm::addr::model_slot_hand_pose` (`s8`) | **Read** | `arcade_view.cpp:1643` | **Phase E2** | **Mirror until Phase E2.** Per-slot hand attachment/pose byte (`+ slot`, stride `0x1`) read for WWE '13 3D wrestler hand pose |
| `0x804EBDC0` | `SIX_80091CC0` | `nm::addr::model_slot_bones` (`s32`) | **Read** | `arcade_view.cpp:1633` | **Phase E2** | **Mirror until Phase E2.** Per-slot model render struct (`+ slot * 0x1810 + b * 0xDC + 0x5C`); reads 20 live bone world matrices for WWE '13 wrestlers |
| `0x80680000` | `0x80680000u`..`0x806A0000u` | *(unnamed)* | **Read** | `arcade_view.cpp:800` | **Phase E3** | **Keep RDRAM range until Phase E3.** Hard-cam Titantron matrix ring (`HC_MTX`..`HC_DL`, 64-byte slots); maps matrix source address to `tron_items_` identity key |
| `0x806C0000` | `0x806C0000u` | *(unnamed)* | **Read** | `arcade_view.cpp:190,870,871,2140` | **Phase E3** | **Keep RDRAM buffer until Phase E3.** Titantron render-target / 64x32 RGBA16 video picture (`TRON_IMG`); matched as target 1 and read pixel-by-pixel at `:2140` |
| `0x806C4000` | `0x806C4000u` | *(unnamed)* | **Read** | `arcade_view.cpp:191,870,871` | **Phase E3** | **Keep RDRAM tag until Phase E3.** Titantron masked-sign render-target address tag (`tron.c mask_compose`, target 2) |
| `0x806E8100` | `0x806E8100u + 16u + 512u` | `nm::addr::tron_frame` *(addr-only)* | **Read** | `arcade_view.cpp:148` | **Phase E3** | **Keep RDRAM buffer until Phase E3.** `TRON_FRAME` texel base (`0x806E8310` top half, `0x806E8B10` bottom half); matched against `s.tex_img` for native video overlay |
| `0x806EA000` | `0x806EA000u + 16u + 512u` | `nm::addr::tron_frame_b` *(addr-only)* | **Read** | `arcade_view.cpp:148` | **Phase E3** | **Keep RDRAM buffer until Phase E3.** `TRON_FRAME_B` double-buffer texel base (`0x806EA210` top half, `0x806EAA10` bottom half) |
| `0x80784CDC` | `SIX_RW_DLTAB` | `nm::addr::six_display_list_table` *(addr-only)* | **Both** | `arcade_view.cpp:2131` | **Phase E3** | **Mirror until Phase E3.** `u32[2]` display-list head table; reads `head = SIX_RW_DLTAB[idx]` (`:2131`) and in native-only mode (`mode_ == 2`) writes `G_ENDDL` (`0xE9000000`, `0`) at `*head` (`:2147`) |
| `0x80000400` | `0x80000400u` / `0x80000000u` / `0xA0000000u` | `nm::addr::rdram_min` *(addr-only)* | **Read** | `arcade_view.cpp:82,91,204,721,723` | **Phase E3 / F** | **Retire in Phase E3 / F.** KSEG0 translation and readable guest-address bounds `[0x80000400, 0xA0000000)` covering low 8 MB + mod RAM + content packs + high heap (`0x90000000`) |

### 3.2 Scene Draw-List Emitter (`arcade_scene.cpp`)

`arcade_scene.cpp` is the native implementation of `func_800028B4`. It reads the sorted draw-group list, light colour sets, and model descriptor tags from RDRAM and writes F3DEX2 commands to the caller-supplied `gfx` pointer.

| Address | Expression / Macro | `nm_globals.h` Symbol | R/W | File & Line Citations | Migration Phase | Mirror Rule & Notes |
|---|---|---|---|---|---|---|
| `0x80043610` | `0x80043610u` (`LIGHT_SET`) | `nm::addr::colour_tint_frame` (`s16`) | **Read** | `arcade_scene.cpp:29,95` | **Phase E2** | **Mirror until Phase E2 / E3.** `s16` active colour-tint / light-set index (`colour_tint_frame`) used to index `LIGHT_A` and `LIGHT_B` |
| `0x800619B4` | `0x800619B4u` (`ITEM_N`) | `nm::addr::draw_group_count` (`s16`) | **Read** | `arcade_scene.cpp:29,59` | **Phase E2** | **Mirror until Phase E2.** `s16` sorted draw-group count (`draw_group_count`) |
| `0x80062B68` | `0x80062B68u` (`LIGHT_A`) | `nm::addr::colour_tint_amounts` (`s32`) | **Read** | `arcade_scene.cpp:29,96` | **Phase E2** | **Mirror until Phase E2.** Primary light / prim-colour table (`colour_tint_amounts`), emitted as `G_SETPRIMCOLOR` (`0xFA000000`) |
| `0x80062B88` | `0x80062B88u` (`LIGHT_B`) | `nm::addr::colour_tint_signs` (`s32`) | **Read** | `arcade_scene.cpp:29,97` | **Phase E2** | **Mirror until Phase E2.** Secondary light / env-colour table (`colour_tint_signs`), emitted as `G_SETENVCOLOR` (`0xFB000000`) |
| `0x804EBDC0` | `SIX_80091CC0` | `nm::addr::model_slot_bones` (`s32`) | **Read** | `arcade_scene.cpp:36,37` | **Phase E2** | **Mirror until Phase E2.** Address-arithmetic wrestler-bone identification (`(node - SIX_80091CC0) / 0x1810`, `% 0xDC`); see Hazard H6 |
| `0x8054B8C0` | `SIX_800A8980` | `nm::addr::model_slot_records` (`s32`) | **Read** | `arcade_scene.cpp:43` | **Phase E2** | **Mirror until Phase E2.** Per-slot model descriptor (`+ slot * 0x270`); reads `+0x268` (`W13W_MAGIC`) and `+0x264` (`w13_id`/`costume` tag) |
| `0x805EF4A0` | `SIX_80061D40` (`ITEMS`) | `nm::addr::draw_build_queue` (`s32`) | **Read** | `arcade_scene.cpp:29,55` | **Phase E2** | **Mirror until Phase E2.** Sorted scene draw-group pointer array (`draw_build_queue`, `u32`, 150 per slot); emits display-list commands to caller's `gfx` pointer |

### 3.3 Skeletal Animation & Bone Matrices (`arcade_bones.cpp`)

`arcade_bones.cpp` natively runs keyframe decoding, interpolation, skeleton matrix building, and the animation driver (`func_800135D0`, `build`, `drive`). In addition to five `SIX_*` per-slot arrays and `bone_key_last` (`0x80069F10`), it reads **two live Tier 1/scene scalars (`0x8009FDE0`, `0x800A9352`)**, **12 skeleton/blend rodata tables (`0x80047ED0..0x8004800C`)**, and **33 read-only ROM math constants (`0x80047EC0`, `0x80053790`, `0x80055BA0..0x80056470`)**.

| Address | Expression / Macro | `nm_globals.h` Symbol | R/W | File & Line Citations | Migration Phase | Mirror Rule & Notes |
|---|---|---|---|---|---|---|
| `0x80047EC0` | `0x80047EC0u` | `nm::addr::degrees_to_radians` (`f32`) | **Read** | `arcade_bones.cpp:95,429` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `f32` `degrees_to_radians` (`pi / 180.0f`); read-only ROM constant |
| `0x80047ED0` | `0x80047ED0u` (`OFFS`) | `nm::addr::announce_head_offset_x` *(addr-only)* | **Read** | `arcade_bones.cpp:46` | **Phase E2** | **ROM rodata table.** Skeleton bone XY offset table (`s8[20][2]`, `announce_head_offset_x`) |
| `0x80047EF8` | `0x80047EF8u` (`ORDER`) | `nm::addr::announce_bone_order` *(addr-only)* | **Read** | `arcade_bones.cpp:46` | **Phase E2** | **ROM rodata table.** Skeleton traversal order table (`s8[20]`, `announce_bone_order`) |
| `0x80047F0C` | `0x80047F0Cu` (`PARENT`) | `nm::addr::announce_bone_parent` *(addr-only)* | **Read** | `arcade_bones.cpp:46` | **Phase E2** | **ROM rodata table.** Skeleton parent bone index table (`s8[20]`, `announce_bone_parent`) |
| `0x80047F40` | `0x80047F40u` (`PART`) | `nm::addr::announce_bone_part_flag` *(addr-only)* | **Read** | `arcade_bones.cpp:46` | **Phase E2** | **ROM rodata table.** Bone part-scale flag table (`s8[20]`, `announce_bone_part_flag`) |
| `0x80047F54` | `0x80047F54u` | `nm::addr::announce_head_scale_x` *(addr-only)* | **Read** | `arcade_bones.cpp:144` | **Phase E2** | **ROM rodata table.** Body-class X scale table (`f32[5]`, `announce_head_scale_x`) |
| `0x80047F68` | `0x80047F68u` | `nm::addr::announce_head_scale_y` *(addr-only)* | **Read** | `arcade_bones.cpp:144` | **Phase E2** | **ROM rodata table.** Body-class Y scale table (`f32[5]`, `announce_head_scale_y`) |
| `0x80047F7C` | `0x80047F7Cu` | `nm::addr::announce_head_scale_z` *(addr-only)* | **Read** | `arcade_bones.cpp:144` | **Phase E2** | **ROM rodata table.** Body-class Z scale table (`f32[5]`, `announce_head_scale_z`) |
| `0x80047FB8` | `0x80047FB8u` | `nm::addr::announce_bone_offset_y` *(addr-only)* | **Read** | `arcade_bones.cpp:146` | **Phase E2** | **ROM rodata table.** Body-class Y offset table (`f32[5]`, `announce_bone_offset_y`) |
| `0x80047FCC` | `0x80047FCCu` | `nm::addr::announce_bone_offset_z` *(addr-only)* | **Read** | `arcade_bones.cpp:147` | **Phase E2** | **ROM rodata table.** Body-class Z offset table (`f32[5]`, `announce_bone_offset_z`) |
| `0x80047FE0` | `0x80047FE0u` | `nm::addr::announce_bone_offset_x_ptrs` *(addr-only)* | **Read** | `arcade_bones.cpp:145` | **Phase E2** | **ROM rodata table.** Pointer table to body-class X offset tables (`u32[]`, `announce_bone_offset_x_ptrs`) |
| `0x80047FF8` | `0x80047FF8u` | *(+0x4 after `nm::addr::anim_headers_need_load`)* | **Read** | `arcade_bones.cpp:313` | **Phase E2** | **ROM rodata table.** Settle-key interpolation weight table (`f32[5]`) |
| `0x8004800C` | `0x8004800Cu` | *(+0x18 after `nm::addr::anim_headers_need_load`)* | **Read** | `arcade_bones.cpp:272` | **Phase E2** | **ROM rodata table.** Blend-key interpolation share table (`f32[3]`) |
| `0x80053790` | `0x80053790u` | `nm::addr::f32_pi_over_180_2` (`f32`) | **Read** | `arcade_bones.cpp:436` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `f32` `pi / 180.0f` constant (`f32_pi_over_180_2`) used in `rot_rpy` |
| `0x80055BA0` | `0x80055BA0u` | `nm::addr::f64_180` (`f64`) | **Read** | `arcade_bones.cpp:226` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `f64` `180.0` angle-wrap upper limit |
| `0x80055BA8` | `0x80055BA8u` | `nm::addr::f64_360` (`f64`) | **Read** | `arcade_bones.cpp:228` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `f64` `360.0` angle-wrap turn |
| `0x80055BB0` | `0x80055BB0u` | `nm::addr::f64_minus_180` (`f64`) | **Read** | `arcade_bones.cpp:233` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `f64` `-180.0` angle-wrap lower limit |
| `0x80055BB8` | `0x80055BB8u` | `nm::addr::f64_360_2` (`f64`) | **Read** | `arcade_bones.cpp:235` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `f64` `360.0` angle-wrap turn (2) |
| `0x80055BD8` | `0x80055BD8u` | *(+0x10 after `nm::addr::f64_1_3`)* | **Read** | `arcade_bones.cpp:485` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `f64` yaw-unit scale constant (`drive`) |
| `0x80055BE0` | `0x80055BE0u` | *(+0x18 after `nm::addr::f64_1_3`)* | **Read** | `arcade_bones.cpp:525` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `f64` `p5` bone-5 angle offset (`drive`) |
| `0x80055BE8` | `0x80055BE8u` | *(+0x20 after `nm::addr::f64_1_3`)* | **Read** | `arcade_bones.cpp:314` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `f64` settle-key wrap limit |
| `0x80055BF0` | `0x80055BF0u` | *(+0x28 after `nm::addr::f64_1_3`)* | **Read** | `arcade_bones.cpp:282` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `f64` blend-key wrap limit |
| `0x80055BF8` | `0x80055BF8u` | `nm::addr::f64_0p3515625` (`f64`) | **Read** | `arcade_bones.cpp:167` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `f64` `0.3515625` (`360/1024`) packed-key angle scale |
| `0x80055C00` | `0x80055C00u` | `nm::addr::f64_0p5` (`f64`) | **Read** | `arcade_bones.cpp:176` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `f64` `0.5` packed-key delta-position scale |
| `0x800562F8` | `0x800562F8u` | `nm::addr::f64_minus_0p16666659550427756` (`f64`) | **Read** | `arcade_bones.cpp:88` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_cos` polynomial coeff `c1` |
| `0x80056300` | `0x80056300u` | `nm::addr::f64_0p008333066246082155` (`f64`) | **Read** | `arcade_bones.cpp:87` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_cos` polynomial coeff `c2` |
| `0x80056308` | `0x80056308u` | `nm::addr::f64_minus_0p0001980960290193795` (`f64`) | **Read** | `arcade_bones.cpp:87` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_cos` polynomial coeff `c3` |
| `0x80056310` | `0x80056310u` | `nm::addr::f64_2p605780637968037_e_minus_06` (`f64`) | **Read** | `arcade_bones.cpp:87` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_cos` polynomial coeff `c4` |
| `0x80056318` | `0x80056318u` | `nm::addr::f64_0p3183098861837907` (`f64`) | **Read** | `arcade_bones.cpp:81` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_cos` `1/pi` reduction constant |
| `0x80056320` | `0x80056320u` | `nm::addr::f64_3p1415926218032837` (`f64`) | **Read** | `arcade_bones.cpp:85` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_cos` `pi` high part |
| `0x80056328` | `0x80056328u` | `nm::addr::f64_3p178650954705639_e_minus_08` (`f64`) | **Read** | `arcade_bones.cpp:85` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_cos` `pi` low part |
| `0x80056330` | `0x80056330u` | `nm::addr::f32_0` (`f32`) | **Read** | `arcade_bones.cpp:91` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_cos` `0.0f` overflow result |
| `0x80056338` | `0x80056338u` | `nm::addr::f64_0p5_12` (`f64`) | **Read** | `arcade_bones.cpp:80` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_cos` `0.5` rounding bias |
| `0x80056340` | `0x80056340u` | `nm::addr::f64_0p5_13` (`f64`) | **Read** | `arcade_bones.cpp:84` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_cos` `0.5` quadrant offset |
| `0x800563B8` | `0x800563B8u` | `nm::addr::f64_minus_0p16666659550427756_2` (`f64`) | **Read** | `arcade_bones.cpp:56,66` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_sin` polynomial coeff `s1` |
| `0x800563C0` | `0x800563C0u` | `nm::addr::f64_0p008333066246082155_2` (`f64`) | **Read** | `arcade_bones.cpp:55,65` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_sin` polynomial coeff `s2` |
| `0x800563C8` | `0x800563C8u` | `nm::addr::f64_minus_0p0001980960290193795_2` (`f64`) | **Read** | `arcade_bones.cpp:55,65` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_sin` polynomial coeff `s3` |
| `0x800563D0` | `0x800563D0u` | `nm::addr::f64_2p605780637968037_e_minus_06_2` (`f64`) | **Read** | `arcade_bones.cpp:55,65` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_sin` polynomial coeff `s4` |
| `0x800563D8` | `0x800563D8u` | `nm::addr::f64_0p3183098861837907_2` (`f64`) | **Read** | `arcade_bones.cpp:59` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_sin` `1/pi` reduction constant |
| `0x800563E0` | `0x800563E0u` | `nm::addr::f64_3p1415926218032837_2` (`f64`) | **Read** | `arcade_bones.cpp:63` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_sin` `pi` high part |
| `0x800563E8` | `0x800563E8u` | `nm::addr::f64_3p178650954705639_e_minus_08_2` (`f64`) | **Read** | `arcade_bones.cpp:63` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_sin` `pi` low part |
| `0x800563F0` | `0x800563F0u` | `nm::addr::f32_0_2` (`f32`) | **Read** | `arcade_bones.cpp:69` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_sin` `0.0f` overflow result |
| `0x800563F8` | `0x800563F8u` | `nm::addr::f64_0p5_14` (`f64`) | **Read** | `arcade_bones.cpp:60` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_sin` `+0.5` rounding bias |
| `0x80056400` | `0x80056400u` | `nm::addr::f64_0p5_15` (`f64`) | **Read** | `arcade_bones.cpp:60` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `n64_sin` `-0.5` rounding bias |
| `0x80056470` | `0x80056470u` | `nm::addr::libm_quiet_nan_f32` (`f32`) | **Read** | `arcade_bones.cpp:69,91` | **Phase B / E2** | **ROM rodata (constexpr in Phase B/E2).** `f32` quiet NaN fallback (`libm_quiet_nan_f32`) |
| `0x80069F10` | `0x80069F10u` | `nm::addr::bone_key_last_x` (`f32`) | **Both** | `arcade_bones.cpp:200..723` (17 sites) | **Phase E2** | **Mirror until Phase E2.** 12-byte `float[3]` last decoded bone-key position (`bone_key_last_x/y/z`, `0x80069F10..0x80069F1B`); read before decode and written back after |
| `0x8009FDE0` | `0x8009FDE0u` | `nm::addr::audio_active_mask` *(addr-only)* | **Read** | `arcade_bones.cpp:482` | **Phase E2** | **Mirror (Tier 1) until Phase E2.** `u16` 1-based target slot for shake offset (`audio_active_mask`); compared against `slot + 1` in `drive` |
| `0x800A9352` | `0x800A9352u` | `nm::addr::arena_shake_offset` (`s16`) | **Read** | `arcade_bones.cpp:482` | **Phase E2** | **Mirror (Tier 1) until Phase E2.** `s16` `arena_shake_offset` applied to root position when slot matches `0x8009FDE0` |
| `0x804B0000` | `SIX_80069F20` (`STREAM`) | *(unnamed)* | **Both** | `arcade_bones.cpp:246,477` | **Phase E2** | **Mirror until Phase E2.** Per-slot animation stream state (`0xC0` bytes/slot); reads key buffer index/move/frame and writes `+1`, `+4`, `+6` in `drive` |
| `0x804B1A00` | `SIX_8006A268` (`BUILD`) | `nm::addr::model_slot_body_class` (`u8`) | **Read** | `arcade_bones.cpp:46,142` | **Phase E2** | **Mirror until Phase E2.** Per-slot body class (`s8`, stride `0x1`) used to select part scale/offset tables |
| `0x804DC5C0` | `SIX_80076588` | `nm::addr::model_slot_hand_pose` (`s8`) | **Write** | `arcade_bones.cpp:488` | **Phase E2** | **Mirror until Phase E2.** Per-slot hand attachment/pose byte (`+ slot`); cleared to `0` on move change (`func_80017160(slot, 0)`) |
| `0x804EBDC0` | `SIX_80091CC0` (`NODES`) | `nm::addr::model_slot_bones` (`s32`) | **Both** | `arcade_bones.cpp:46,115,478` | **Phase E2** | **Mirror until Phase E2.** Per-slot model render nodes (`0x1810`/slot, `0xDC`/bone); reads parent links and writes world matrices at `+0x1C` |
| `0x805254A0` | `SIX_800A1130` (`ANIM`) | `nm::addr::slot_bone_bounds` (`s32`) | **Both** | `arcade_bones.cpp:46,115,478` | **Phase E2** | **Mirror until Phase E2.** Per-slot model animation bone records (`0xB24`/slot, 124 bytes/bone); read/written by `build`, `step_keys`, `blend_keys`, `settle_keys`, `drive` |

### 3.4 Arenas, Content Packs, Menus & Wrestlers (`arcade_arenas.cpp`, `arcade_packs.cpp`, `arcade_menus.cpp`, `arcade_wrestlers.cpp`)

`arcade_arenas.cpp` reads four Tier 1 front-end/venue globals raw via `MEM_W`/`MEM_H`/`MEM_BU`. `arcade_packs.cpp` places content packs in extended RDRAM `[0x88000000, 0x90000000)`. `arcade_wrestlers.cpp`, `arcade_hd.cpp`, `arcade_pages.cpp`, and `arcade_stories.cpp` contain **zero literal RDRAM addresses** (they operate strictly on guest buffer pointers passed in `ctx` registers, plus a `0x80000000` KSEG0-prefix check at `arcade_wrestlers.cpp:760`).

| Address | Expression / Macro | `nm_globals.h` Symbol | R/W | File & Line Citations | Migration Phase | Mirror Rule & Notes |
|---|---|---|---|---|---|---|
| `0x800457A0` | `NM_MODE` (`0x800457A0u`) | `nm::addr::front_end_mode` (`s32`) | **Read** | `arcade_arenas.cpp:482,675,875` | **Phase E4 / E6** | **Mirror (Tier 1) until Phase E4/E6.** `s32` front-end mode (`0` = menus/title); `choice_frame` and `arcade_choice_frame_native` track leaving menus |
| `0x800457A4` | `NM_MENU_SCREEN` (`0x800457A4u`) | `nm::addr::menu_screen` (`s16`) | **Read** | `arcade_arenas.cpp:669,679,879` | **Phase E4 / E6** | **Mirror (Tier 1) until Phase E4/E6.** `s16` menu screen (`40` = `screen_after_match`); keeps chosen arena alive across after-match screens |
| `0x800A10F1` | `NM_VENUE` (`0x800A10F1u`) | `nm::addr::match_venue` (`u8`) | **Read** | `arcade_arenas.cpp:483,615` | **Phase E4 / E6** | **Mirror (Tier 1) until Phase E4/E6.** `u8` `match_venue`; read by legacy export `choice_current` (`arcade_choice_current_native` already accepts `venue_byte` directly) |
| `0x800A872C` | `NM_FE_SEQ` (`0x800A872Cu`) | `nm::addr::front_end_sequence` (`s32`) | **Read** | `arcade_arenas.cpp:668,678,878` | **Phase E4 / E6** | **Mirror (Tier 1) until Phase E4/E6.** `s32` `front_end_sequence` (`0x23`/`0x24`, `0x29..0x2E`); preserves chosen folder arena across post-match & story cutscenes |
| `0x88000000` | `CONTENT_BASE` (`0x88000000u`) | *(unnamed)* | **Write** | `arcade_packs.cpp:42,83` | **Phase E6 / E7** | **Keep RDRAM region until Phase E6/E7.** Start of 128 MB host-loaded content pack region in extended RDRAM (`0x88000000..0x90000000`); packs and `pack_reserve` blocks are copied here |
| `0x90000000` | `CONTENT_TOP` (`0x90000000u`) | *(unnamed)* | **Write** | `arcade_packs.cpp:43` | **Phase E7** | **Keep RDRAM ceiling until Phase E7.** Upper ceiling of content pack region / base of high heap region (`0x90000000..0xA0000000`) |
| `0x80000400` | `0x80000400u`..`0xA0000000u` | `nm::addr::rdram_min` *(addr-only)* | **Read** | `arcade_menus.cpp:276,343` | **Phase D / E6** | **Validation bounds until Phase F.** Validates guest block address passed to `menus_share` / `arcade_menus_share_native` |

### 3.5 Host, Boot Patching & Hardware Write-Watch (`main.cpp`, `six_blob.h`, `six_rompatch.h`)

`main.cpp` injects the six-man engine boot patches and blob before entry (`six_engine_init`), reads two Tier 1 globals (`front_end_mode` and `match_frames`) in `arcade_speed_policy()`, and reads the QA write-watch mailbox and guard snapshot via physical offsets `mw_base + 0x7F2F10u` and `mw_base + 0x7F2F30u`.

| Address | Expression / Macro | `nm_globals.h` Symbol | R/W | File & Line Citations | Migration Phase | Mirror Rule & Notes |
|---|---|---|---|---|---|---|
| `0x80000400` | `0x80000400u` | `nm::addr::rdram_min` *(addr-only)* | **Write** | `main.cpp:258,1571` | **Phase F** | **Retire in Phase F.** Main segment boot load base (`six_rom_patch` boot words patched into `0x80000400..0x801003FF` at `:258`) and game entrypoint (`:1571`) |
| `0x800457A0` | `0x800457A0u` | `nm::addr::front_end_mode` (`s32`) | **Read** | `main.cpp:502,512` | **Phase E8** | **Mirror (Tier 1) until Phase E8.** `s32` `front_end_mode`; read by `arcade_speed_policy` (`mode == -2 || mode == -6`) to engage match fast-forward in QA |
| `0x80052E2C` | `0x80052E2Cu` | *(+0x10 after `nm::addr::overlay_descriptor_3_word_4`)* | **Both** | `main.cpp:268,269` | **Phase F** | **Retire in Phase F.** Match overlay (`ovl_e`) descriptor BSS-end word; `six_engine_init` replaces stock `0x8016B9F0` with `SIX_OVLE_BSS_END` (`0x80196000`) |
| `0x801532C0` | `0x801532C0u` | `nm::addr::match_frames` (`u16`) | **Read** | `main.cpp:503,513` | **Phase E8** | **Mirror (Tier 1) until Phase E8.** `u16` `match_frames` (read via `(0x801532C0u ^ 2u)`); checked `!= 0xFFFF` by `arcade_speed_policy` |
| `0x8016B9F0` | `0x8016B9F0u` | `nm::addr::player_hud_slots` (`s8`) | **Read** | `main.cpp:269` | **Phase F** | **Retire in Phase F.** Stock match-overlay BSS-end sentinel matched before patching `0x80052E2C` to `SIX_OVLE_BSS_END` |
| `0x80196000` | `SIX_OVLE_BSS_END` | `nm::addr::heap_base` (`s32`) | **Write** | `main.cpp:269` | **Phase F** | **Retire in Phase F.** Expanded match-overlay BSS end / `heap_base` written into overlay descriptor `0x80052E2C` |
| `0x80780000` | `six_blob_vram` (`0x80780000u`) | *(unnamed)* | **Write** | `six_blob.h:4`, `main.cpp:267,273` | **Phase F** | **Retire in Phase F.** Six-man engine MIPS blob (`4,926` words, `0x80780000..0x80784CF7`) written to RDRAM and registered via `load_overlays` at boot |
| `0x807F2F10` | `mw_base + 0x7F2F10u` | `nm::addr::qa_watch_magic` *(addr-only)* | **Read** | `main.cpp:1904,1906` | **Phase E8** | **Mirror/keep until Phase E8.** QA hardware write-watch mailbox (`nm::addr::qa_watch_magic`, `'WTCH'` + 4 guest addresses `0x807F2F14..0x807F2F20`, bounds `[0x80000400, 0x80800000)`) |
| `0x807F2F30` | `mw_base + 0x7F2F30u` | *(+0x1C after `nm::addr::qa_watch_slots`)* | **Read** | `main.cpp:1837` | **Phase E8** | **Mirror/keep until Phase E8.** 6-word `pal_group_guard` snapshot (`0x807F2F30..0x807F2F44`) copied by write-watch VEH handler |

### 3.6 QA, Crash Reporting & Deterministic Replay (`crash_report.cpp`, `nm_replay.cpp`)

`crash_report.cpp` reads the arcade flight log (`0x807F2000`), pack guard (`0x807F2F00`), `pal_group_guard` snapshot (`0x807F2F30..0x807F2F48`), QA telemetry CSV block (`0x807F3000..0x807F32E4`), and announcer diagnostic word (`0x807F3240`). `nm_replay.cpp` hashes/dumps low RDRAM (`0x80000000..0x80800000`) and mod RAM (`0x81000000 + mod_span`) plus any structures selected from `nm_replay_map.h`.

| Address | Expression / Macro | `nm_globals.h` Symbol | R/W | File & Line Citations | Migration Phase | Mirror Rule & Notes |
|---|---|---|---|---|---|---|
| `0x807F2000` | `0x807F2000u` (`F`) | `nm::addr::flight` *(addr-only)* | **Read** | `crash_report.cpp:207,335` | **Phase E8** | **Keep until Phase E8.** Arcade flight recorder base (`nm::addr::flight`, `'ARCL'`), plus offsets `+0x04..+0x7C` (header), `+0x80..+0x47C` (64-entry event ring), `+0x480..+0xC7C` (128-entry frame ring) |
| `0x807F2004` | `0x807F2004u` / `F + 4` | *(+0x4 after `nm::addr::flight`)* | **Read** | `crash_report.cpp:210,336` | **Phase E8** | **Keep until Phase E8.** Flight recorder frame counter (`modframe`); polled by `glitch_watch` for stall detection |
| `0x807F206C` | `0x807F206Cu` / `F + 0x6C` | `nm::addr::flight_badmtx` *(addr-only)* | **Read** | `crash_report.cpp:222,336,406` | **Phase E8** | **Keep until Phase E8.** `nm::addr::flight_badmtx`; polled by `glitch_watch` and periodic watchdog `[mem]` log |
| `0x807F2070` | `0x807F2070u` / `F + 0x70` | *(+0x4 after `nm::addr::flight_badmtx`)* | **Read** | `crash_report.cpp:222,340` | **Phase E8** | **Keep until Phase E8.** Last bad-matrix node address (`flight_badmtx + 4`) |
| `0x807F2F00` | `0x807F2F00u` | *(unnamed)* | **Read** | `crash_report.cpp:380` | **Phase E8** | **Keep until Phase E8.** Pack guard magic (`'GARD'`); triggers `VirtualProtect(..., PAGE_READONLY)` on `[a, b)` when `WCW_GUARD_MOD` is set |
| `0x807F2F04` | `0x807F2F04u` | *(unnamed)* | **Read** | `crash_report.cpp:382` | **Phase E8** | **Keep until Phase E8.** Pack guard start address `a` (must be `>= 0x81000000`) |
| `0x807F2F08` | `0x807F2F08u` | *(unnamed)* | **Read** | `crash_report.cpp:382` | **Phase E8** | **Keep until Phase E8.** Pack guard end address `b` |
| `0x807F2F30` | `0x807F2F30u` | *(+0x1C after `nm::addr::qa_watch_slots`)* | **Read** | `crash_report.cpp:474` | **Phase E8** | **Keep until Phase E8.** `pal_group_guard` last call: `g_part` |
| `0x807F2F34` | `0x807F2F34u` | *(+0x20 after `nm::addr::qa_watch_slots`)* | **Read** | `crash_report.cpp:474` | **Phase E8** | **Keep until Phase E8.** `pal_group_guard` last call: `g_pal` |
| `0x807F2F38` | `0x807F2F38u` | *(+0x24 after `nm::addr::qa_watch_slots`)* | **Read** | `crash_report.cpp:474` | **Phase E8** | **Keep until Phase E8.** `pal_group_guard` last call: `g_room` |
| `0x807F2F3C` | `0x807F2F3Cu` | *(+0x28 after `nm::addr::qa_watch_slots`)* | **Read** | `crash_report.cpp:474` | **Phase E8** | **Keep until Phase E8.** `pal_group_guard` last call: `g_at_n` (`at | n << 16`) |
| `0x807F2F48` | `0x807F2F48u` | *(+0x34 after `nm::addr::qa_watch_slots`)* | **Read** | `crash_report.cpp:474` | **Phase E8** | **Keep until Phase E8.** `pal_group_guard` last call: `g_slot` (`slot | flag << 8`) |
| `0x807F3000` | `0x807F3000u` (`Q`) | `nm::addr::qa_state` *(addr-only)* | **Read** | `crash_report.cpp:449` | **Phase E8** | **Keep until Phase E8.** QA telemetry block base (`nm::addr::qa_state`, `'QAST'`), read across offsets `+0x04..+0x2E4` (`0x807F3004..0x807F32E4`) at 20 Hz into CSV |
| `0x807F3240` | `0x807F3240u` | `nm::addr::announce_diag_state` *(addr-only)* | **Read** | `crash_report.cpp:345` | **Phase E8** | **Keep until Phase E8.** Announcer pose NaN diagnostic marker (`nm::addr::announce_diag_state`, `'ADIA'`) |
| `0x807F32C0` | `Q + 0x2C0` | *(+0x80 after `nm::addr::announce_diag_state`)* | **Read** | `crash_report.cpp:469` | **Phase E8** | **Keep until Phase E8.** Announcer fallback-pose counter (`ann_fallbacks`) |
| `0x81000000` | `0x81000000u` | *(unnamed)* | **Read** | `crash_report.cpp:384` | **Phase E8** | **Keep until Phase E8.** Minimum guardable mod/pack address threshold (`mod_rdram_start`) |
| `0x81000000` | `MOD_RAM` (`0x81000000u`) | *(unnamed)* | **Read** | `nm_replay.cpp:59,411,414,450` | **Phase E8** | **Retire/re-point in Phase E8.** Mod RAM base hashed/dumped (`+ mod_span`, default `0x600000`) alongside low 8 MB (`0x80000000..0x80800000`) when `NM_REPLAY_RAM` / `NM_REPLAY_DUMP` is active; `NM_REPLAY_POKE` (`:517`) can also XOR-write an arbitrary caller-supplied address |

### 3.7 QA Structure-Hash Map (`src/main/nm_replay_map.h`)

`src/main/nm_replay_map.h` is a generated table (`map 0.82`) listing **1,047** fixed N64 address ranges (**1,040** unique start addresses) read by `nm_replay.cpp::hash_retrace()` and `dump_retrace()` **only when `NM_REPLAY_HASH` or `NM_REPLAY_DUMP` is set** (normal gameplay and standard QA runs do not invoke it). It retires/re-points to native state in **Phase E8**.

| Group | Entries | Structures Covered |
|---|---:|---|
| `front_end` | 460 | `menus` (173), `scenes` (136), `editor` (101), `story` (41), `text` (9) |
| `engine` | 249 | `match` (58), `ring_arena` (51), `ai` (34), `match_objects` (26), `moves_animation` (26), `wrestler` (26), `controls` (20), `step_context` (6), `random` (2) |
| `system` | 122 | `save` (41), `audio` (36), `controllers` (14), `graphics` (13), `files_rom` (9), `os` (6), `heap` (2), `devices` (1) |
| `match_presentation` | 53 | `hud` (53) |
| `graphics_side` | 50 | `models` (50) |
| `shared` | 31 | `match_setup` (30), `math` (1) |
| `content` | 27 | `roster` (23), `titles` (4) |
| `mod` | 27 | `mod_scratch` (22), `mod_heap` (4), `mod_data` (1) |
| `engine_edge` | 26 | `camera` (20), `replay` (6) |
| `port` | 1 | `six_engine` (1) |
| `unsorted` | 1 | `unsorted_mod_names` (1) |

### 3.8 Runtime Memory Bridge (`src/game/lift_mem.h`, `lift_call.h`, `lift_twin.h/.cpp`)

Core guest-to-host KSEG0 translation layer (`lift_rdram + (a - 0x80000000u)`). Retired last in **Phase F**.

| Address | Expression / Macro | `nm_globals.h` Symbol | R/W | File & Line Citations | Migration Phase | Mirror Rule & Notes |
|---|---|---|---|---|---|---|
| `0x80000000` | `0x80000000u` | *(unnamed)* | **Both** | `src/game/lift_call.h:68`, `src/game/lift_mem.h:61..78` (12 sites), `src/game/lift_twin.cpp:32,44`, `src/game/lift_twin.h:62,64` | **Phase F** | **Retire in Phase F.** Core KSEG0 base subtraction (`a - 0x80000000u`) implementing `lift_rdram` flat byte-swapped memory access (and `0xA4000000u` MMIO fuzz guard at `lift_mem.h:68`) |

### 3.9 Dynamic Pointer-Only RDRAM Boundary Subsystems (Zero Literal Addresses)

These boundary files access live RDRAM **only** through guest addresses passed via registers/arguments, task headers, or external diagnostic requests—never hard-coded literal addresses:

| Subsystem / File | RDRAM Access Mechanism | R/W | Retirement Phase |
|---|---|---|---|
| Audio (`src/main/arcade_audio.cpp`) | 24-bit DRAM addresses in RSP audio command list (`R[(dram + i) ^ 3u]`; Hazard **H13**) | Both | **Phase E5** |
| Controllers (`src/main/arcade_cont.cpp`) | Writes `OSContStatus[4]` (`:39-47`) and `OSContPad[4]` (`:60-69`) at caller-supplied guest pointer `data` via `MEM_H`/`MEM_B` | Write | **Phase E1** |
| Controller/Pad Helpers (`src/main/arcade_pads.cpp`) | Copies strings to/from caller-supplied guest buffer `addr` via `MEM_B` (`:104-113`) | Both | **Phase E1 / E6** |
| HD Skinning (`src/main/arcade_hd.cpp`) | Reads/writes caller-supplied `bones`, `table`, `vtx`, `mats` guest pointers via `rdram + (a - 0x80000000u)` | Both | **Phase E2** |
| Wrestlers / Assets (`src/main/arcade_wrestlers.cpp`) | Walks caller-supplied shared/slot descriptors and writes unpacked movesets/looks/themes/videos/W13W tags via `MEM_B`/`MEM_H`/`MEM_W` | Both | **Phase E2 / E6** |
| Pages & Stories (`arcade_pages.cpp`, `arcade_stories.cpp`) | Writes story/page pack bytes and strings to caller-supplied guest buffer `dst`/`buf` via `MEM_B` | Write | **Phase E6** |
| Commentary (`src/main/commentary/arcade_commentary.cpp`) | Reads integer register arguments only (`_arg<0..3>`); **zero RDRAM dereferences** | None | **Phase F** (signature cleanup) |
| Host Exports (`arcade_host.cpp`, `arcade_media.cpp`) | Reads integer register arguments only (`_arg<0..2>`); **zero RDRAM dereferences** | None | **Phase F** (signature cleanup) |
| Debug Print (`src/game/recomp_api.cpp`) | Reads guest C-string at `cur_str` via `MEM_B` (`:32`) | Read | **Phase F** |
| RetroAchievements (`src/ra/ra_client.cpp`) | Optional `WCW_RA=1` background thread peeking arbitrary offsets `[0, 8 MB)` in `g_rdram` | Read | **Phase E8** |

---

## 4. Tier 1 Globals Audit: Safe to Flip `Native` in Phase B vs Must Stay `Mirror` Until Phase E

Cross-referencing all Tier 1 pure game-state groups from `docs/RDRAM_DECOUPLING_PLAN.md` (Section 1.2 & Phase B) against the complete host boundary inventory yields an exact Phase B rule:

> [!IMPORTANT]
> **Every single mutable Tier 1 global that has an outside runtime host reader is listed in Section 4.1 below — there are only 8 of them** (plus 4 scene/lighting scalars: `colour_tint_frame` at `0x80043610` and entrance lighting `0x801056D4..D8`, making 12 total). Every other Tier 1 global has **ZERO** live host readers outside converted code and can flip straight from `Legacy` -> `Mirror` (shadow-check gate) -> **`Native`** in **Phase B**.
>
> *Note on `nm_replay_map.h`:* If running deterministic replay hashing (`NM_REPLAY_HASH=1`), `nm_replay.cpp` reads RDRAM byte ranges from `nm_replay_map.h` until Phase E8; normal gameplay and the six automated gameplay QA scenarios do **not** read those addresses from RDRAM.

### 4.1 Tier 1 & Scene Scalars That DO Have Live Host Readers (MUST Stay `Mirror` Until Phase E)

| Address | `nm_globals.h` Symbol | Type | Host Reader(s) | Keep `Mirror` Until | Notes |
|---|---|---|---|---|---|
| `0x800457A0` | `nm::addr::front_end_mode` | `s32` | `arcade_view.cpp:1020,1610,2113`, `arcade_arenas.cpp:675,875`, `main.cpp:502,512` | **Phase E3 / E4 / E8** | Most widely read Tier 1 scalar (3 host subsystems) |
| `0x800457A4` | `nm::addr::menu_screen` | `s16` | `arcade_view.cpp:1021,1610,2113`, `arcade_arenas.cpp:679,879` | **Phase E3 / E4** | Read for entrance screen `42` and after-match screen `40` |
| `0x800A10F1` | `nm::addr::match_venue` | `u8` | `arcade_arenas.cpp:615` (`NM_VENUE`) | **Phase E4 / E6** | **Newly discovered vs plan draft:** read by legacy `choice_current` export (`arcade_choice_current_native` already passes `venue_byte`) |
| `0x800A872C` | `nm::addr::front_end_sequence` | `s32` | `arcade_arenas.cpp:678,878` (`NM_FE_SEQ`) | **Phase E4 / E6** | **Newly discovered vs plan draft:** checked for post-match/story sequence IDs `0x23..0x2E` |
| `0x801532C0` | `nm::addr::match_frames` | `u16` | `main.cpp:503,513` (`(0x801532C0u ^ 2u)`) | **Phase E8** | Polled by QA fast-forward speed policy (`arcade_speed_policy`) |
| `0x80162A7C` | `nm::addr::scene_word` | `s32` | `arcade_view.cpp:2145` | **Phase E3** | Instant-replay scene bits (bits 2 and 8) used by Smooth Motion |
| `0x8009FDE0` | `nm::addr::audio_active_mask` | `u16` | `arcade_bones.cpp:482` | **Phase E2** | **Newly discovered vs plan draft:** 1-based shake-target slot index read in `arcade_bones.cpp::drive` |
| `0x800A9352` | `nm::addr::arena_shake_offset` | `s16` | `arcade_bones.cpp:482` | **Phase E2** | **Newly discovered vs plan draft:** shake displacement applied when slot matches `0x8009FDE0` |
| `0x80043610` | `nm::addr::colour_tint_frame` | `s16` | `arcade_scene.cpp:29,95`, `arcade_view.cpp:801,2127` | **Phase E2 / E3** | Double-buffer frame/light-set index (Tier 1/3 boundary) |
| `0x801056D4` | `nm::addr::light_colour_red` | `s16` | `arcade_view.cpp:2114` | **Phase E3** | Live entrance lighting R channel |
| `0x801056D6` | `nm::addr::light_colour_green` | `s16` | `arcade_view.cpp:2115` | **Phase E3** | Live entrance lighting G channel |
| `0x801056D8` | `nm::addr::light_colour_blue` | `s16` | `arcade_view.cpp:2116` | **Phase E3** | Live entrance lighting B channel |

**Read-only ROM constants with a host reader (`arcade_bones.cpp`):** 33 `f64`/`f32` math constants (`0x80047EC0`, `0x80053790`, `0x80055BA0..0x80055C00`, `0x800562F8..0x80056470`; 29 named in `nm_globals.h` + 4 unnamed) are read from RDRAM by `arcade_bones.cpp`. Because nothing ever writes them and the ROM image remains in RDRAM until Phase F, **all 861 `f64` and `f32` rodata constants in `src/main/native/` can still become `constexpr` in Phase B step 1 with zero mirror overhead**, and `arcade_bones.cpp` can drop its RDRAM reads of those 33 constants in Phase B or Phase E2.

### 4.2 Tier 1 Globals With ZERO Outside Runtime Readers (Safe to Flip Directly to `Native` in Phase B)

After passing the Phase B shadow check across all six gameplay QA scenarios (and completing Step A2 on raw `lift_read*`/`lift_write*` inside `src/main/native/`), every Tier 1 global below has **zero** readers or writers outside `src/main/native/` and `src/game/mod_native.cpp`:

| Tier 1 Group (Phase B Step) | Globals Safe to Flip Directly to `Native` | Exact Addresses & Caveats |
|---|---|---|
| **B1. `f64` / `f32` rodata constants** | All **861** `f64` accessors + all read-only `f32` constants in `nm_globals.h` | Read-only ROM bits; zero writers anywhere. (Switch `arcade_bones.cpp`'s 33 constant reads to shared `constexpr` values in Phase B or E2.) |
| **B2. Six-man counters** (`0x807846C0..0x80784D90`, `0x80194330`) | `six_current_count` (`0x80784CEC`), `six_match_count` (`0x80784CE4`), `rw_last_match_count` (`0x80784CD8`), `rw_seq_lock` (`0x80784CD4`), `rw_rp_worthy` (`0x80784CD0`), `rw_cam_view` (`0x80784D00`), `rw_cam_play` (`0x80784D04`), `rw_wide_winner_bits` (`0x80194330`), `six_rumble_ring` (`0x80784CB0`), `rw_clock_y`..`rw_results_column_entrant` (39 of 40 names in band) | **Only exception in band:** `six_display_list_table` (`0x80784CDC` = `SIX_RW_DLTAB`) is Tier 3 (`arcade_view.cpp:2131`) -> stays `Mirror` until Phase E3. `six_current_count` needs Step A2 (`hooks_frame_list_begin`) before flipping `Native`. |
| **B3. Menu navigation** | `return_screen` (`0x800457A6`), `return_screen_cursor` (`0x800457A8`), `attract_counter` (`0x800457AA`), `front_end_started` (`0x800457AB`), `entrant_list_count` (`0x800457AC`), `current_player` (`0x8004597C`), `menu_context` (`0x800A9578`), `match_type_cursor` (`0x80158BEC`), `menu_overlay_active_slot` (`0x80147F28`) | **Keep `Mirror`:** `front_end_mode` (`0x800457A0`), `menu_screen` (`0x800457A4`), `front_end_sequence` (`0x800A872C`). |
| **B4. Match rules & setup** | `match_flags` (`0x80097EC0`), `match_type` (`0x800A957C`), `match_rules` (`0x800A9950`), `venue` (`0x800BD5A0`), `entrant_ids` (`0x800BD4D0`), `team_sizes` (`0x8051C120`), `picks_wanted` (`0x800A9582`), `mode_number` (`0x800A958C`), `time_limit` (`0x8009FE6C`), `count_out_kind` (`0x800A9462`), `locked_weapon_bits` (`0x8009FDEA`), `venue_mode` (`0x80097FD8`), `picks_placed` (`0x800BD948`), `tag_out_of_place_limit_choice` (`0x800BD929`) | **Keep `Mirror`:** `match_venue` (`0x800A10F1`, read by `arcade_arenas.cpp:615`). Convert raw `lift_read32(match_flags)` in `native_hooks.cpp` / `native_six_rw.cpp` in Step A2 first. |
| **B5. Match progress words** | `match_phase_counter` (`0x801591FC`), `match_area` (`0x80159628`), `match_result_bits` (`0x800A10EC`), `match_lock_bits` (`0x8016B650`), `match_start_flags` (`0x8016B598`), `match_fade_flags` (`0x8016B599`), `match_event_bits` (`0x8009FE68`), `match_winner_override` (`0x801591E8`), `winner_slot` (`0x8008FA60`), `arena_area` (`0x8007D798`) | **Keep `Mirror`:** `match_frames` (`0x801532C0`, `main.cpp:503`), `scene_word` (`0x80162A7C`, `arcade_view.cpp:2145`), `audio_active_mask` (`0x8009FDE0`, `arcade_bones.cpp:482`), `arena_shake_offset` (`0x800A9352`, `arcade_bones.cpp:482`). |
| **B6. Camera mode & replay cursors** | `camera_mode` (`0x80159074`), `pause_camera_mode` (`0x80151FF8`), `camera_mode_option` (`0x800A946B`), `camera_area` (`0x800A8968`); `replay_slot_a` (`0x801593F0`), `replay_slot_b` (`0x801593F4`), `replay_frame` (`0x801593F8`), `replay_length` (`0x801593FC`), `finish_replay_frames_back` (`0x80159400`), `replay_ring_position` (`0x80159404`), `replay_start_position` (`0x80159408`), `replay_end_position` (`0x8015940C`), `replay_camera_word` (`0x80159410`), `replay_kind` (`0x80159414`) | Zero outside readers. (Camera *matrices* at `0x80062BA8` stay Tier 3 until Phase E3; `replay_wrestler_rings`/`replay_prop_rings` pointers move with replay rings in Phase C7.) |
| **B7. Story, championship & card state** | All 34 story scalars/tables in `0x80097EC8..0x80097F86` (`story_chapter`, `story_championship`, `scene_choice`, `story_retries_used`, `story_node`, `story_phase`, `story_money`, `story_money_won`, `story_money_before`, `story_next_node`, `story_scene`, `story_champion`, `story_partner`, `story_participant`, `story_chapter_men`, `story_chart_links`, `story_nodes_seen`, etc.) and card tables in `0x800BD5A1..0x800BD5C6` (`card_preset`, `story_cast_belts`, `card_entries`, `card_matches_in_use`, `card_match_superstar_*`, `card_match_costume_*`, `card_entry_rules`, `card_match_result`) | Zero outside readers. Add explicit `pull_from_rdram()` after flash `save_image` (`0x800F6134`) unpack and push before pack until Phase E6. |

---

## 5. Non-RDRAM / Offline Address Literals Audited & Excluded

Every remaining `0x80xxxxxx` / `0x90xxxxxx` literal encountered across the 213 scanned files was verified to be **non-runtime** (zero dereferences of live `rdram`):

| Category | Files | Matched Lines | Hex Literals | Why Excluded from Live RDRAM Boundary |
|---|---|---:|---:|---|
| Offline ROM asset extractors (`arcade_aki_arenas.cpp`, `arcade_firstrun_ports.cpp`, `arcade_firstrun_stages.cpp`) | `arcade_aki_arenas.cpp`, `arcade_firstrun_ports.cpp`, `arcade_firstrun_stages.cpp` | 25 | 73 | Offline ROM-image virtual addresses converted to ROM file offsets during first-run / AKI arena extraction |
| Non-address hex constants (SHA-256 `K[]`, CRC32/RVZ bit-31 sign masks) | `arcade_firstrun.cpp`, `comm_encode.cpp`, `wii_disc.cpp` (+ sign-bit masks in `arcade_view.cpp`, `arcade_bones.cpp`, `wwe13_crowd.cpp`) | 6 | 5 | SHA-256 `K[]` constants (`0x80deb1fe`, `0x90befffa`), CRC32 polynomial shift mask (`0x80000000u`), RVZ/bit-31 flag tests |
| MIPS boot-patch tables (`six_blob.h`, `six_rompatch.h`) | `six_blob.h` (`4,926` words), `six_rompatch.h` (`9,637` pairs) | 333 | 335 | Generated MIPS machine-code words (`lb`/`lbu` opcodes start with `0x80`/`0x90`); injected wholesale at boot by `main.cpp:258,267` (already tracked in Section 3.5) |
| WWE 13 Wii `main.dol` PowerPC addresses (`src/main/wwe13/*.cpp`) | `wwe13_arena.cpp`, `wwe13_crowd.cpp`, `wwe13_excite.cpp`, `wwe13_motion.cpp`, `wwe13_signs.cpp`, `wwe13_stands.cpp` | 85 | 155 | PowerPC virtual addresses read from offline Wii `main.dol` (`dol.at(...)` / `dol_bytes(...)`) |
| Offline ROM importer (`src/romimport/*.cpp`, `*.h`) | 26 files under `src/romimport/` (`ri_*.cpp`, `ri_*.h`, `revplay.cpp`) | 365 | 394 | Offline N64 ROM-image virtual addresses (No Mercy, WM2000, Revenge, VPW2, World Tour) converted to ROM file offsets during asset import |
