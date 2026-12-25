# RDRAM Overlapping, Unaligned & Rodata Globals Audit (Steps A6, A7 & Phase B1 Pre-Flight)

Ground-truth static audit of `exe/WWFNoMercyRecomp/src/main/native/nm_globals.h` (**5,425** named addresses, **4,503** typed accessors, **922** address-only constants) cross-referenced against all **122** `src/main/native/*.cpp` and **8** `src/main/native/*.inc` source files (plus `src/main/native/*.h`, `src/main/arcade_bones.cpp`, and `src/game/mod_native.cpp` where relevant).

This document supplies the complete evidence tables required to execute **Step A6** (Hazard **H9**), **Step A7** (Hazard **H3**), and **Phase B1** (Hazard **H5**) of `docs/RDRAM_DECOUPLING_PLAN.md` without breaking overlay aliasing, big-endian sub-word composition, or live runtime mutations.

---

## 1. Executive Summary

### 1.1 Headline Metrics

| Audit Scope | Metric | Verified Count | Key Finding |
|---|---|---:|---|
| `nm_globals.h` inventory | Named `nm::addr::*` / typed `nm::*()` / addr-only | **5,425** / **4,503** / **922** | Exact match with `RDRAM_DECOUPLING_PLAN.md` Section 0 |
| Native source scan | `src/main/native/*.cpp` + `*.inc` files scanned | **122** + **8** (**130**) | 0 `nm::*` references outside `src/main/native/` |
| **Audit 1 (Step A6a)** | Unaligned typed accessors (`addr % sizeof(T) != 0`) | **55** | **100% are `s32` placeholders**; **0** scalar `nm::foo()` calls anywhere; **43** used strictly via `nm::addr::`, **12** unused |
| **Audit 2 (Step A6b)** | Accessors whose `[addr, addr + sizeof(T))` contains another named address | **108** | **132** `(outer_accessor, inner_addr)` edges / **118** overlapping typed-accessor pairs: **43** overlay-aliased, **26** true struct/array base + member, **15** placeholder-`s32` false overlaps (12 eliminated by A6a + 3 aligned placeholders), **24** big-endian sub-word aliases |
| **Audit 3 (Step A7)** | `match_flags` naming collisions | **3** logical entities *(+1 second `match_type` local)* | Global `nm::match_flags()` (**328** calls across 56 files + **41** `nm::addr::` code refs + **12** raw `mod_native.cpp` + **2** big-endian `u16` high-half reads), `WrestlerView::match_flags()` (**154** calls across 35 files + **6** active slot-0 global refs), and **2** locals holding `nm::match_type()` (`fill_rumble_slots_past_four` + `ovl_set_up_story_match`) |
| **Audit 4 (Phase B1)** | `inline Ref<f64>` rodata accessors | **861** | **808** purely read-only (**172** permanent main/six-man segment + **636** overlay bands); **53** hazardous (**2** directly mutated at runtime, **36** overlapped by another named global, **15** additional non-`f64` overlay-aliased via `nm::addr::`) |
| **Audit 4 (IEEE-754)** | Mathematical exactness of all 861 `f64` constants | **633** exact / **228** ROM-bit check | **633** exact binary64 integers/dyadic decimals/powers-of-2; **228** non-dyadic decimals, truncated `pi`/trig approximations, fractions, or semantic names requiring exact ROM bit verification |

### 1.2 Critical Pre-Flight Hazards Discovered

1. **Two `f64` "constants" are actively written at runtime (`native_teams_rt.cpp:497-498`):** `nm::f64_20_3()` (`0x80151750`) and `nm::f64_minus_20()` (`0x80151758`) are mutated in `zone_team()` (`on ? -260.0 : 20.0` and `on ? 260.0 : -20.0`) to widen the apron tag zone for multi-man team matches. Turning them into `constexpr double` will fail to compile. Furthermore, `native_rom_physics.cpp:530,532` (`phys_at_own_tag_corner`, the sole original reader of those two ROM constants) already inlined literal `20.0` / `-20.0`, making `zone_team()`'s writes currently disconnected from `phys_at_own_tag_corner` — a latent behavioral discrepancy to resolve before Phase B1.
2. **51 overlay-aliased `f64` addresses cannot have their RDRAM backing retired in Phase B1:** **36** `f64` accessors overlap another named `nm_globals.h` symbol in the shared `0x8014xxxx..0x8015xxxx` overlay band, and **15** additional `f64` accessors with no second `nm_globals.h` name are accessed directly through `nm::addr::f64_*` as non-`f64` front-end tables or mutable scalars (**5** of those 51 are written as non-`f64` `s32`/`u8` variables in front-end/menu/editor overlays, including `ai_plan_65_66_f64_130` in `native_roster.cpp:2160-2170`, `ai_plan_65_66_f64_50` and `ai_plan_72_x_f64_330` in `native_rom_menus.cpp`, `ai_plan_123_f64_180_2` and `f64_minus_180_2` in `native_rom_hud_tiles_menus_ai.cpp`). For these 51 symbols, Phase B1 may replace `nm::f64_*()` *scalar reads* with `constexpr double` only if `nm::addr::*` and the overlapping front-end state remain intact in RDRAM until Phase D/E.
3. **Two big-endian halfword reads of global `nm::match_flags()` exist outside `ref/`:** `native_arena_build_ring.inc:179` and `:404` test steel-cage bit 16 (`0x10000`) via `nm::ref<u16>(nm::addr::match_flags) & 1u` (reading the big-endian high halfword at `0x80097EC0`). Both must be converted to `(nm::match_flags() & nm::consts::MatchFlags::kSteelCage) != 0` in Step A2/A7 before `match_flags` can leave `CellMode::Legacy`.
4. **A second local `match_flags` variable holds `nm::match_type()`:** Beyond `fill_rumble_slots_past_four` (`native_rom_sixman_b.cpp:34`), `ovl_set_up_story_match` (`native_rom_overlays_b.cpp:177-248`) constructs a `match_type` bitmask in `s32 match_flags = 0;` and stores it to `nm::match_type() = match_flags;`. A third local (`native_rom_goto_combat_editor.cpp:9377`) caches `WrestlerView::match_flags()` in `s32 match_flags`.
5. **Fixing placeholder `s32` declarations automatically removes 15 of the 108 overlaps:** Fifteen entries in Audit 2 are pure artifacts of unaligned (12 from Step A6a) or aligned over-wide (3: `flag_bits_last_byte`, `preview_actor_reaction_state_2`, `wrestler_0_rumble_index`) `s32` placeholder declarations bleeding 1–3 bytes into the next unrelated symbol.

---

## 2. Audit 1 (Step A6a): All 55 Unaligned Globals

Every typed accessor in `nm_globals.h` with `addr % sizeof(T) != 0` is listed below. All **55** are declared `inline Ref<s32>` at an address with `addr % 4 != 0` (`42` at `mod 4 == 2`, `7` at `mod 4 == 1`, `6` at `mod 4 == 3`). Zero `s16`, `u16`, `f32`, `u32`, `P<*>`, or `f64` accessors are unaligned.

**Safety confirmation:** **0** of the 55 have their scalar accessor `nm::<name>()` called anywhere in `src/main/native/*.cpp`, `*.inc`, or `*.h`. **43** are used strictly via `nm::addr::<name>` (as table bases, struct-field bases, or end sentinels), and **12** have zero references in `src/main/native/` (and zero hex hits in `src/game/lifted.cpp`).

### 2.1 Breakdown by Alignment & Usage

| Property | Count |
|---|---:|
| Declared `s32` at `addr % 4 == 2` (2-byte aligned) | 42 |
| Declared `s32` at `addr % 4 == 1` (odd byte) | 7 |
| Declared `s32` at `addr % 4 == 3` (odd byte) | 6 |
| Scalar accessor `nm::foo()` called (> 0 sites) | **0** |
| Address constant `nm::addr::foo` used (> 0 sites) | **43** |
| Unused in `src/main/native/` (candidate to keep address-only or drop accessor) | **12** |

### 2.2 Complete Table of All 55 Unaligned Globals

| # | Address | Mod 4 | Symbol | Declared | `nm::foo()` | `nm::addr::foo` | Verified Real Element Type / Role | Call-Site Evidence |
|---:|---|---:|---|---|---:|---:|---|---|
| 1 | `0x800443FA` | 2 | `moveset_choice_range_ends` | `s32` | 0 | 1 | `s16[]` (parallel to `moveset_choice_range_starts` at `-2`) | `*P<s16>(... + tid*2)` in `native_rom_hud_tiles_menus_ai.cpp:867` |
| 2 | `0x800477E5` | 1 | `paired_ordinal_list_values` | `s32` | 0 | 1 | `u8[]` (stride 2, byte +1 of `paired_ordinal_list`) | `*P<u8>(... + off)` in `native_rom_cards_hud_sound.cpp:1026` |
| 3 | `0x80067C61` | 1 | `wide_character_second_bytes` | `s32` | 0 | 1 | `u8[]` (stride 2, byte +1 of `wide_character_table`) | `*P<u8>(brc_addr::wide_character_second_bytes + off)` in `native_rom_bones_rules_combat.cpp:1754` |
| 4 | `0x8007657B` | 3 | `rumble_queue_countdown_end` | `s32` | 0 | 0 | `s8` end-sentinel (`rumble_queue_countdown_3 + 4`, unused) | 0 call sites; follows `rumble_queue_countdown_3` (`s8` at `0x80076577`); over-wide `s32` collides with `hand_mesh_pool` |
| 5 | `0x8008438A` | 2 | `ring_side_rope_bends_1` | `s32` | 0 | 1 | `s16[]` (index 1 of `ring_side_rope_bends` at `-2`) | `*P<s16>(b1)` stepped by `+2` in `native_rom_gfx_editor_ai.cpp:3729-3733` |
| 6 | `0x80097F85` | 1 | `story_chart_links_9` | `s32` | 0 | 1 | `s8[]` (reverse-indexed tail of `story_chart_links` at `0x80097F7C`) | `*P<s8>(... - k) = 0xFF` in `native_rom_lookup_dispatch.cpp:1390` |
| 7 | `0x800980D1` | 1 | `entrant_record_short_name` | `s32` | 0 | 1 | `u8[0xA]` / char buffer (stride `0x114`, +0x15 into `entrant_record_name`) | Returned as text address (`+ rec_idx * 0x114`) in `native_rom_menus_pages.cpp:60` |
| 8 | `0x800A3EE2` | 2 | `title_0_state` | `s32` | 0 | 0 | `u16` (`TitleRecord::state` at `+0x32`, unused) | 0 call sites; `nm_fields.h` `TitleRecord::state` = `+0x32` (`u16` / `s16`) from `title_records` `0x800A3EB0` |
| 9 | `0x800A87CA` | 2 | `entrant_team_names` | `s32` | 0 | 4 | `char[][0x18]` / `u8[]` string table (stride `0x18`) | Passed as text ptrs (`+ idx * 0x18`) in `native_rom_audio_gfx_menus.cpp:273`, `native_rom_goto_ai_menus.cpp:4196-4197`, `native_rom_hud_tiles_menus_ai.cpp:1554` |
| 10 | `0x800A95D3` | 3 | `select_pick_controller_4` | `s32` | 0 | 1 | `u8` bound pointer (pick #4 controller field, stride `0xC`) | Address boundary comparison (`rec >= ...`) walking `*P<u8>(rec)` in `native_rom_controllers.cpp:515-520` |
| 11 | `0x800A97FB` | 3 | `select_picks_controller_end` | `s32` | 0 | 1 | `u8` end-sentinel (end of `select_pick_controller` stride-`0xC` walk) | Loop end comparison (`rec < ...`) walking `*P<u8>(rec)` in `native_rom_controllers.cpp:522` |
| 12 | `0x800BD5B7` | 3 | `card_entry_rules` | `s32` | 0 | 4 | `u8[0xC]` byte block (stride `0x22` per card preset) | `mem_copy_memory(..., 0xC)` & `wr_pack_rules` in `native_rom_goto_loops_combat.cpp:1093`, `native_rom_hook_orig_states.cpp:505`, `native_rom_menus.cpp:1354`, `native_rom_pfs_menus_combat.cpp:1555` |
| 13 | `0x800BD90E` | 2 | `text_cast_names_7` | `s32` | 0 | 1 | `s16` / `u16` (element 7 of `text_cast_names` `u16[8]`) | `*P<s16>(... - (7-k)*2) = 0` in `native_rom_gfx_editor_ai.cpp:293` |
| 14 | `0x800F6372` | 2 | `title_default_partners` | `s32` | 0 | 1 | `u16[]` (stride 4, +2 into `title_default_holders`) | `*P<u16>(... + title*4)` in `native_rom_goto_loops_combat.cpp:1335` |
| 15 | `0x800F63C6` | 2 | `moveset_ability_widths_end` | `s32` | 0 | 2 | `u8` end-sentinel (`moveset_ability_widths + 0x36`) | Loop end comparisons (`p >= ...`, `w < ...`) walking `*P<u8>` in `native_rom_wrestler_anim.cpp:730,1003` |
| 16 | `0x800F8C06` | 2 | `story_substitute_replacements` | `s32` | 0 | 1 | `u16[]` (stride 4, +2 into `story_substitute_ids`) | `*P<u16>(rep_at)` stepped by `+4` in `native_rom_tournament_fx_save.cpp:94,1950-1963` |
| 17 | `0x800FBE72` | 2 | `story_cast_part_words` | `s32` | 0 | 2 | `u16` / `CharPair` field (+0xA into `story_cast_parts`, stride `0xC`) | `*P<u16>(... + *0xC)` in `native_rom_gfx_editor_ai.cpp:313` & `CharPairView::c1()` in `native_rom_overlays_b.cpp:276-282` |
| 18 | `0x80104C52` | 2 | `story_panel_targets` | `s32` | 0 | 1 | `StoryPanelTarget` struct base (`u16` counter / `u8` step, +2 into `story_panels`) | `StoryPanelTargetView` (`u16`/`u8`) in `native_rom_goto_large_b.cpp:1012-1024` |
| 19 | `0x80104CFA` | 2 | `story_chart_row_link_starts_end` | `s32` | 0 | 1 | `u8` end-sentinel (`story_chart_row_link_starts + 0xA`) | Loop end comparison (`rls < ...`) stepped by `+1` in `native_rom_combat_ai_audio.cpp:3749-3752` |
| 20 | `0x80105E3A` | 2 | `profile_short_name_text` | `s32` | 0 | 4 | `char[0xA]` / `u8[0xA]` short-name buffer | `mem_copy_memory(..., 0xA)` & text ptr in `native_rom_audio_gfx_menus.cpp:269`, `native_rom_gfx_text_audio.cpp:805`, `native_rom_menus_ai_fx_pfs.cpp:1156`, `native_rom_overlays_b.cpp:1018` |
| 21 | `0x801064C6` | 2 | `part_row_colour_bgr555` | `s32` | 0 | 1 | `s16[]` (BGR555 16-bit colours) | `P<s16> bgr(...)` in `native_rom_hud_flash_story.cpp:1755` |
| 22 | `0x80106712` | 2 | `parameters_page_preset_values` | `s32` | 0 | 1 | `u16[]` (stride 2, matches `parameters_page_preset_values_13` `u16`) | `*P<u16>(... + idx)` in `native_rom_hud_tiles_menus_ai.cpp:2669` |
| 23 | `0x8010C496` | 2 | `scene_fixed_text_styles` | `s32` | 0 | 2 | `u16[]` (stride 4, +2 into `scene_fixed_text_ids`) | `*P<u16>` / `Ref<u16>` in `native_rom_goto_ai_menus.cpp:4162`, `native_rom_hook_orig_menus.cpp:513` |
| 24 | `0x8012599A` | 2 | `victory_scene_entry_3_superstar` | `s32` | 0 | 1 | `u16[]` (+0x12 into `victory_scene_table`) | `P<u16> src_p(...)` in `native_rom_goto_large_a.cpp:791` |
| 25 | `0x8012ECAE` | 2 | `name_ticker_text_end` | `s32` | 0 | 1 | `u8` end-sentinel (end of `text_chris_jericho` ticker string) | Wrap comparison (`letter >= ...`) walking `*P<u8>` in `native_rom_hud_flash_story.cpp:2246-2253` |
| 26 | `0x8013134E` | 2 | `effect_texture_file_runs` | `s32` | 0 | 2 | `u16[]` (stride 4 pairs of `u16`) | `P<u16> entry_at(...)` & `*P<u16>(run_addr - 6/-4)` in `native_rom_overlays_a.cpp:670-682` |
| 27 | `0x80133BFE` | 2 | `after_match_saved_name_2` | `s32` | 0 | 1 | `u8[]` / text buffer (+0x16 into `after_match_saved_names`) | Passed as text ptr to `hooks_sprite_request` in `native_rom_ai_menus_audio.cpp:1722` |
| 28 | `0x80143CE6` | 2 | `pause_picture_x` | `s32` | 0 | 2 | `u16[]` (parallel to `pause_picture_y` `u16`) | `*P<u16>(... + off)` in `native_rom_menus_widgets.cpp:130`, `native_rom_misc_helpers.cpp:659` |
| 29 | `0x8014B662` | 2 | `picture_cache_small_use_order` | `s32` | 0 | 3 | `s16[6]` LRU slot-order array | `*P<s16>(... + i*2)` in `native_rom_ai_menus_audio.cpp:1752-1763`, `native_rom_bones_rules_combat.cpp:175,338`, `native_rom_quads_combat_save.cpp:698` |
| 30 | `0x8014B66E` | 2 | `picture_cache_large_use_order` | `s32` | 0 | 3 | `s16[3]` LRU slot-order array | `*P<s16>(... + j*2)` in `native_rom_ai_menus_audio.cpp:1752-1763`, `native_rom_bones_rules_combat.cpp:176,338`, `native_rom_quads_combat_save.cpp:702` |
| 31 | `0x8014B6CE` | 2 | `intro_man_0_frame` | `s32` | 0 | 1 | `s16` field (stride `0x1C` per intro man) | `*P<s16>(frame_at)` & `*P<s16>(frame_at - 2)` in `native_rom_gfx_text_audio.cpp:1278-1286` |
| 32 | `0x8014B896` | 2 | `effect_particle_0_rate` | `s32` | 0 | 1 | `EffectParticleRec` sub-view base (`s16` / `EffectParticleRecView`, stride `0x178`) | `EffectParticleRecView(rec)` & `*P<s16>(rec - 4/-6)` in `native_rom_engine_utils.cpp:509-516` |
| 33 | `0x8014B89E` | 2 | `effect_particle_0_z` | `s32` | 0 | 0 | `s16` / `f32`-overlay field (`effect_particle_0_rate + 8`, unused) | 0 call sites; +8 inside `EffectParticleRec` (`0x8014B896 + 8`), stride `0x178` |
| 34 | `0x8014DF66` | 2 | `rope_exit_steps_sticks_zone_2` | `s32` | 0 | 1 | `u16[]` D-pad mask table | `*P<u16>(... + i*2)` in `native_rom_goto_combat_editor.cpp:3181` |
| 35 | `0x8014F87A` | 2 | `player_setup_box_places_5` | `s32` | 0 | 1 | `S8Pair[5]` (`s8[2]` per box, stride 2) | `S8PairView` via `eng_player_setup_box_spans` in `native_rom_clean_final_goto.cpp:602,610` & `native_rom_engine_utils.cpp:982-983` |
| 36 | `0x8014F892` | 2 | `player_setup_box_places_4` | `s32` | 0 | 1 | `S8Pair[4]` (`s8[2]` per box, stride 2) | `S8PairView` via `eng_player_setup_box_spans` in `native_rom_clean_final_goto.cpp:599,610` & `native_rom_engine_utils.cpp:982-983` |
| 37 | `0x8014F89A` | 2 | `player_setup_box_places_6` | `s32` | 0 | 1 | `S8Pair[6]` (`s8[2]` per box, stride 2) | `S8PairView` via `eng_player_setup_box_spans` in `native_rom_clean_final_goto.cpp:605,610` & `native_rom_engine_utils.cpp:982-983` |
| 38 | `0x8014FD91` | 1 | `seeding_value_range_max` | `s32` | 0 | 1 | `u8[]` (stride 2, byte +1 of `seeding_value_range_min`) | `*P<u8>(... + val_off)` in `native_rom_pfs_menus_combat.cpp:2167` |
| 39 | `0x8014FDB2` | 2 | `exhibition_match_type_help` | `s32` | 0 | 0 | `u16[]` (stride 4, +2 into `exhibition_match_type_labels`, unused) | 0 call sites; +2 into 4-byte `{u16 label, u16 help}` pairs at `0x8014FDB0` |
| 40 | `0x8015038A` | 2 | `card_row_places_y` | `s32` | 0 | 1 | `s16[]` (stride 4, +2 into `card_row_places_x`) | `P<s16> y_at(...)` in `native_rom_pfs_menus_combat.cpp:377` |
| 41 | `0x8015046E` | 2 | `profile_field_value_end_4` | `s32` | 0 | 1 | `u16[]` (stride 4, row list-count table) | `*P<u16>(end_ptr)` stepped by `+4` in `native_rom_menus_ai_fx_pfs.cpp:1174-1181` |
| 42 | `0x8015047E` | 2 | `vs_card_slot_layout_y` | `s32` | 0 | 0 | `s16[]` (+2 into `vs_card_slot_layouts` `{s16 x, s16 y}`, unused) | 0 call sites; `vs_card_slot_layouts` (`0x8015047C`) is read as `*P<s16>` in `native_rom_controllers.cpp:749` |
| 43 | `0x801504DB` | 3 | `gallery_item_slot_99` | `s32` | 0 | 0 | `s8` (element 99 of `gallery_item_slots` `s8[100]`, unused) | 0 call sites; `0x80150478 + 99 = 0x801504DB`, immediately before `gallery_item_slots_end` (`s8` at `0x801504DC`) |
| 44 | `0x80150651` | 1 | `costume_copy_row_5` | `s32` | 0 | 0 | `s8` (element 5 of `costume_copy_rows` `s8[6]`, unused) | 0 call sites; `0x8015064C + 5 = 0x80150651`, immediately before `costume_copy_no_choice` (`u8` at `0x80150652`) |
| 45 | `0x80150787` | 3 | `match_unlock_flag_bits` | `s32` | 0 | 1 | `s8[]` (stride 8, +7 into `match_unlock_records`) | `*P<s8>(flag_addr)` stepped by `+8` in `native_rom_lookup_dispatch.cpp:608-636` |
| 46 | `0x80156C56` | 2 | `card_match_filled_14` | `s32` | 0 | 1 | `s8` (element 14 of `card_match_filled` `s8[15]`) | `*P<s8>(... - k) = 0` in `native_rom_gfx_editor_ai.cpp:1588` |
| 47 | `0x80158296` | 2 | `screen_history_last` | `s32` | 0 | 0 | `s16` (last element of `screen_history` `s16[64]`, unused) | 0 call sites; `0x80158218 + 0x7E = 0x80158296`, immediately before `remembered_settings_slot` (`s8` at `0x80158298`) |
| 48 | `0x8015B7D6` | 2 | `screen_39_slot_direction` | `s32` | 0 | 1 | `u16` field (stride 8, +6 into `screen_39_slots`) | `*P<u16>(dir_rec)` in `native_rom_audio_gfx_menus.cpp:1817-1819` |
| 49 | `0x8015C9EA` | 2 | `intro_layer_0_y` | `s32` | 0 | 0 | `s16` (`0x8015C908 + 0xE2`, inside `intro_layers` stride `0xF0`, unused) | 0 call sites; lies 14 bytes before `intro_layer_1` (`0x8015C9F8`), aligned to 2 bytes (`s16` coordinate) |
| 50 | `0x8016B9FA` | 2 | `player_hud_panel_y` | `s32` | 0 | 1 | `u16` field (stride `0xC`, +2 into `player_hud_panel_x`) | `*P<u16>(y_ptr)` stepped by `+0xC` in `native_rom_goto_combat_fx.cpp:1691,1704,1707` |
| 51 | `0x8016CBD2` | 2 | `widget_picture_cache_palette_file` | `s32` | 0 | 0 | `u16` field (stride `0x10`, +2 into `widget_picture_cache`, unused) | 0 call sites; +2 inside 16-byte cache entries (`0x8016CBD0`..`0x8016CBD8`) |
| 52 | `0x8016D8EE` | 2 | `scroll_list_row_lock_5` | `s32` | 0 | 0 | `u8` (element 5 of `scroll_list_row_locks` `u8[6]`, unused) | 0 call sites; `0x8016D8E9 + 5 = 0x8016D8EE`, immediately before `edit_view_camera` at `0x8016D8F0` |
| 53 | `0x8017FF7E` | 2 | `wrestler_0_flags_8e` | `s32` | 0 | 1 | `u16` (`Wrestler::flags_8e` at `+0x8E`, stride `0x358`) | `*P<u16>(f8e_addr)` stepped by `+0x358` in `native_rom_hud_tiles_menus_ai.cpp:1992,2055-2059`; matches `nm_fields.h` `Wrestler::flags_8e` |
| 54 | `0x8017FF92` | 2 | `wrestler_0_anim_frames_left` | `s32` | 0 | 0 | `s16` (`Wrestler::anim_frames_left` at `+0xA2`, stride `0x358`, unused) | 0 call sites; `0x8017FEF0 + 0xA2 = 0x8017FF92`; matches `nm_fields.h` `Wrestler::anim_frames_left` (`s16`) |
| 55 | `0x8017FFDA` | 2 | `wrestler_0_dive_flags` | `s32` | 0 | 1 | `u8` (`Wrestler::dive_flags` at `+0xEA`, stride `0x358`) | `*P<u8>(dive)` stepped by `+0x358` in `native_rom_arena_widgets_anim.cpp:188,805-812`; matches `nm_fields.h` `Wrestler::dive_flags` |

### 2.3 Recommended Step A6a Resolution

- **For the 43 `nm::addr::`-only table bases / sentinels:** Remove the unused `inline Ref<s32>` scalar accessor (making them address-only like the existing 922 `nm::addr::*` constants) or re-type to the verified element type (`u8`, `s8`, `u16`, `s16`) where a typed scalar accessor at element `[0]` is meaningful. Removing the bogus `Ref<s32>` accessor on end-sentinels (`*_end`, `*_last`) and multi-byte string/struct bases (`card_entry_rules`, `entrant_team_names`, `profile_short_name_text`, `entrant_record_short_name`) prevents accidental scalar dereference.
- **For the 12 unused accessors (#4, #8, #33, #39, #42, #43, #44, #47, #49, #51, #52, #54):** Remove their `Ref<s32>` scalar accessors (retain `nm::addr::*` if referenced by docs/replay maps, or re-type `#8 title_0_state` -> `u16` and `#54 wrestler_0_anim_frames_left` -> `s16` to match `nm_fields.h`).

---

## 3. Audit 2 (Step A6b): All 108 Overlapping Globals

In `nm_globals.h`, exactly **108** typed `nm::*()` accessors have a byte extent `[addr, addr + sizeof(T))` that contains at least one other named address in `namespace addr`. There are **0** exact-duplicate addresses in `nm_globals.h`. Expanding each outer accessor to every inner named address yields **132** `(outer_accessor, inner_named_addr)` edges (**118** pairwise typed-accessor overlaps + **14** overlaps with `addr-only` symbols). Every single one of the **118** typed overlapping pairs is accounted for inside these **108** accessors.

### 3.1 Category Summary

| Category | Outer Accessors | `(Outer, Inner)` Edges | Typed-Accessor Pairs | Migration Rule |
|---|---:|---:|---:|---|
| **(a) Overlay aliasing** | **43** | 59 | 51 | Mutually exclusive overlays share RAM (`0x800F612C`, `0x80106380`, `0x8014DEB0..0x80151F18`). Never merge into one native scalar; keep separate per-overlay native variables (or keep RDRAM-backed until both overlays migrate). |
| **(b1) Struct/array base vs inner member** | **26** | 34 | 30 | Outer symbol is a struct/array base (`s32`/`u16` placeholder); inner symbol is an element or field at `+1..+3`. Remove outer scalar accessor (keep `nm::addr::` base) and migrate as a native struct/array. |
| **(b2) Placeholder-`s32` false overlap** *(subset of b)* | **15** | 15 | 14 | Outer symbol is an unaligned or over-wide `s32` placeholder (12 from Step A6a + 3 aligned `s32` placeholders: `flag_bits_last_byte`, `preview_actor_reaction_state_2`, `wrestler_0_rumble_index`) bleeding into the next unrelated global. Eliminated automatically once outer type is fixed. |
| **(c) Sub-word alias** | **24** | 24 | 23 | Same logical scalar accessed as full big-endian `s32`/`s16`/`u16` and as its low byte/halfword (or byte `+1` in `entrance_style`). Migrate one canonical native variable and replace the narrow accessor with a shift/mask inline helper (never a host `union`). |
| **Total** | **108** | **132** | **118** | |

### 3.2 Category (a): Overlay Aliasing (43 Outer Accessors)

All 43 outer accessors where two mutually exclusive N64 overlays share the same RAM address range (`36` match-overlay `f64` rodata constants vs front-end/menu/editor/gallery/preview data, plus `7` non-`f64` cross-overlay collisions):

| # | Outer Addr | Outer Symbol (`Type`) | Outer Calls (`acc`/`addr`) | Inner Symbol(s) (`+off`, `Type`, `acc`/`addr`) | Overlay Collision Detail |
|---:|---|---|---:|---|---|
| 1 | `0x800F612C` | `superstar_extra_data_block` (`s32`) | 9/4 | `row_kind_7b_flag_table` (`+3`, `addr-only`, 0/1) | Overlay aliasing (`0x800F612C` `s32` pointer vs `+3` `row_kind_7b_flag_table` `s8[]` stride-4 table in `native_rom_hud_flash_story.cpp:1353`) |
| 2 | `0x80106380` | `scene_actor_part_states` (`s32`) | 0/4 | `part_saved_choice_1` (`+1`, `u8`, 0/1); `part_saved_choice_2` (`+2`, `u8`, 0/1); `part_saved_choice_3` (`+3`, `u8`, 0/1) | Overlay aliasing (`0x80106380` scene actor part-state buffer stride `0x2A` vs editor `part_saved_choice_0..3` `u8` at `+0..+3`) |
| 3 | `0x8014DEB0` | `f64_2_pow_32_10` (`f64`) | 1/0 | `mu_bits32` (`+4`, `addr-only`, 0/2) | Match overlay `f64` rodata vs front-end/menu `mu_bits32` (`+4`) |
| 4 | `0x8014E190` | `f64_7` (`f64`) | 1/0 | `parameter_group_entries` (`+4`, `s32`, 0/1) | Match overlay `f64` rodata vs CAW/menu `parameter_group_entries` (`+4`) |
| 5 | `0x8014E1A0` | `f64_1_24` (`f64`) | 1/0 | `parameter_group_2_entry` (`+4`, `s32`, 0/1) | Match overlay `f64` rodata vs CAW/menu `parameter_group_2_entry` (`+4`) |
| 6 | `0x8014E1A8` | `f64_2_pow_31_6` (`f64`) | 1/0 | `moves_page_heading_text_ids` (`+4`, `u16`, 0/1) | Match overlay `f64` rodata vs moves-page `moves_page_heading_text_ids` (`+4`) |
| 7 | `0x8014E1B8` | `f64_0p025_2` (`f64`) | 1/0 | `move_slot_pow_text` (`+4`, `s32`, 0/1) | Match overlay `f64` rodata vs moves-page `move_slot_pow_text` (`+4`) |
| 8 | `0x8014E1C0` | `hud_panels_f64_1_over_60` (`f64`) | 1/1 | `move_choice_flag_mark_text` (`+4`, `s32`, 0/2) | Match HUD `f64` rodata vs menu `move_choice_flag_mark_text` (`+4`; also read as text ptr at `+0`) |
| 9 | `0x8014E1C8` | `hud_panels_f64_1_over_60_2` (`f64`) | 1/3 | `rule_label_ko` (`+4`, `addr-only`, 0/1) | Match HUD `f64` rodata vs menu `rule_label_ko` (`+4`; also read as text ptr at `+0`) |
| 10 | `0x8014E1F0` | `f64_0p85` (`f64`) | 1/0 | `move_damage_grade_strings` (`+4`, `s32`, 0/1) | Match overlay `f64` rodata vs moves-page `move_damage_grade_strings` (`+4`) |
| 11 | `0x8014E208` | `f64_1p1` (`f64`) | 1/0 | `bracket_mode_cursor_start` (`+4`, `addr-only`, 0/1); `bracket_mode_cursor_x1` (`+5`, `addr-only`, 0/1) | Match overlay `f64` rodata vs tournament bracket `bracket_mode_cursor_start` (`+4`) & `bracket_mode_cursor_x1` (`+5`) |
| 12 | `0x8014E220` | `f64_1p4` (`f64`) | 1/0 | `menu_box_rects` (`+4`, `s32`, 0/4) | Match overlay `f64` rodata vs menu `menu_box_rects` (`+4`) |
| 13 | `0x8014E408` | `f64_280_5` (`f64`) | 1/0 | `button_layout_text_ids` (`+4`, `s32`, 0/2) | Match overlay `f64` rodata vs menu `button_layout_text_ids` (`+4`) |
| 14 | `0x8014E468` | `f64_0p5_23` (`f64`) | 1/0 | `card_names_layout_kind_10` (`+4`, `s32`, 0/1) | Match overlay `f64` rodata vs card-menu `card_names_layout_kind_10` (`+4`) |
| 15 | `0x8014E4C8` | `f64_30` (`f64`) | 1/0 | `match_card_layout_c` (`+4`, `addr-only`, 0/1) | Match overlay `f64` rodata vs front-end photo `match_card_layout_c` (`+4`) |
| 16 | `0x8014F7A8` | `f64_130_16` (`f64`) | 0/0 | `parts_page_part_table` (`+4`, `s32`, 0/6) | Match overlay `f64` rodata vs CAW parts-page `parts_page_part_table` (`+4`) |
| 17 | `0x8014F7B0` | `f64_130_17` (`f64`) | 0/0 | `parts_page_part_colour_index` (`+2`, `s8`, 0/3); `parts_page_part_colour_count` (`+3`, `s8`, 0/3); `parts_page_part_looks_slot` (`+4`, `u8`, 0/1); `parts_page_part_kind` (`+5`, `u8`, 0/1) | Match overlay `f64` rodata vs CAW parts-page `parts_page_part_colour_index/count/looks_slot/kind` (`+2..+5`) |
| 18 | `0x8014FD10` | `f64_170_28` (`f64`) | 1/0 | `two_digit_number_strings` (`+4`, `s32`, 0/1) | Match overlay `f64` rodata vs menu `two_digit_number_strings` (`+4`) |
| 19 | `0x801500A8` | `f64_180_7` (`f64`) | 1/0 | `vs_card_options_two_entrants_tag` (`+4`, `s32`, 0/1) | Match overlay `f64` rodata vs VS-card `vs_card_options_two_entrants_tag` (`+4`) |
| 20 | `0x801500B0` | `f64_160_33` (`f64`) | 1/0 | `difficulty_option_entrant_levels` (`+4`, `u8`, 0/1) | Match overlay `f64` rodata vs menu `difficulty_option_entrant_levels` (`+4`) |
| 21 | `0x801500B8` | `f64_160_34` (`f64`) | 1/0 | `time_limit_by_rule_choice` (`+4`, `u8`, 0/1) | Match overlay `f64` rodata vs rules-menu `time_limit_by_rule_choice` (`+4`) |
| 22 | `0x801500C0` | `f64_230_5` (`f64`) | 1/0 | `time_limit_minutes` (`+4`, `addr-only`, 0/1) | Match overlay `f64` rodata vs match/rules `time_limit_minutes` (`+4`) |
| 23 | `0x801500C8` | `f64_530_5` (`f64`) | 1/0 | `tag_out_of_place_by_rule_choice` (`+4`, `u8`, 0/1) | Match overlay `f64` rodata vs rules-menu `tag_out_of_place_by_rule_choice` (`+4`) |
| 24 | `0x80150108` | `f64_100_10` (`f64`) | 1/0 | `bracket_match_slot_table` (`+4`, `s32`, 0/1) | Match overlay `f64` rodata vs tournament `bracket_match_slot_table` (`+4`) |
| 25 | `0x801502E8` | `appearance_marker_screen_y` (`f32`) | 2/2 | `edit_field_max_lengths` (`+1`, `u8`, 0/1); `edit_field_extras` (`+2`, `u8`, 0/1) | CAW appearance-edit `f32` (`0x801502E8`) vs text-edit `edit_field_max_lengths` (`+1`) & `edit_field_extras` (`+2`) |
| 26 | `0x801502F8` | `ai_plan_65_66_f64_50` (`f64`) | 1/4 | `editor_gender_choice` (`+4`, `addr-only`, 0/6) | Match AI `f64` rodata vs CAW editor `editor_gender_choice` (`+4`; `+0` also written as `s32` in `native_rom_menus.cpp`) |
| 27 | `0x80150300` | `ai_plan_65_66_f64_130` (`f64`) | 1/7 | `editor_question_choice` (`+1`, `u8`, 6/0); `video_preview_frame_entry` (`+2`, `s16`, 4/0); `menu_video_next_frame` (`+4`, `s16`, 7/0); `menu_video_frame_timer` (`+6`, `s16`, 6/0) | Match AI `f64` rodata vs editor `editor_question_choice` (`+1`), video-preview `s16` state (`+2/+4/+6`), and roster `u8` toggle (`+0`) |
| 28 | `0x801503C8` | `appearance_body_option_kind` (`s32`) | 6/0 | `name_entry_letters_shift_base` (`+2`, `u8`, 0/1); `name_entry_letters_base` (`+3`, `u8`, 0/3) | CAW appearance `s32` (`0x801503C8`) vs name-entry `name_entry_letters_shift_base` (`+2`) & `name_entry_letters_base` (`+3`) |
| 29 | `0x80150410` | `ai_plan_72_x_f64_330` (`f64`) | 1/4 | `part_option_rows_part` (`+4`, `s32`, 33/0) | Match AI `f64` rodata vs CAW parts-edit `part_option_rows_part` (`+4`; `+0` also written as `s32` in `native_rom_menus.cpp`) |
| 30 | `0x8015046C` | `gallery_cursor_item` (`s32`) | 5/0 | `profile_field_value_end_4` (`+2`, `s32`, 0/1) | Gallery overlay `s32` (`0x8015046C`) vs profile-edit `profile_field_value_end_4` (`u16[]` at `+2`, Step A6a #41) |
| 31 | `0x8015046E` | `profile_field_value_end_4` (`s32`) | 0/1 | `gallery_turn_delay` (`+2`, `s8`, 4/1); `gallery_page_count` (`+3`, `u8`, 5/0) | Profile-edit `u16[]` (Step A6a #41, `0x8015046E`) vs gallery `gallery_turn_delay` (`+2`) & `gallery_page_count` (`+3`) — also mis-typed `s32` |
| 32 | `0x801504B8` | `f64_50_11` (`f64`) | 1/0 | `keyboard_key_chars` (`+4`, `s8`, 0/1) | Match overlay `f64` rodata vs name-entry `keyboard_key_chars` (`+4`) |
| 33 | `0x801504D8` | `f64_60_4` (`f64`) | 1/0 | `gallery_item_slot_99` (`+3`, `s32`, 0/0); `gallery_item_slots_end` (`+4`, `s8`, 1/0) | Match overlay `f64` rodata vs gallery `gallery_item_slot_99` (`+3`) & `gallery_item_slots_end` (`+4`) |
| 34 | `0x80150518` | `f64_560` (`f64`) | 1/0 | `special_match_table` (`+4`, `s32`, 0/2); `special_match_table_ordinal` (`+5`, `u8`, 0/0) | Match overlay `f64` rodata vs front-end `special_match_table` (`+4`) & `special_match_table_ordinal` (`+5`) |
| 35 | `0x80150650` | `f64_75_2` (`f64`) | 1/0 | `costume_copy_row_5` (`+1`, `s32`, 0/0); `costume_copy_no_choice` (`+2`, `u8`, 5/0) | Match overlay `f64` rodata vs CAW costume-copy `costume_copy_row_5` (`+1`) & `costume_copy_no_choice` (`+2`) |
| 36 | `0x80150670` | `ai_plan_123_f64_180_2` (`f64`) | 1/1 | `move_subcategory_count` (`+4`, `s32`, 3/1) | Match AI `f64` rodata vs moves-edit `move_subcategory_count` (`+4`; `+0` also written as `s32` in `native_rom_hud_tiles_menus_ai.cpp:6647`) |
| 37 | `0x801506A8` | `f64_280_10` (`f64`) | 1/0 | `move_slots_list_cursor` (`+4`, `s32`, 3/0) | Match overlay `f64` rodata vs moves-edit `move_slots_list_cursor` (`+4`) |
| 38 | `0x80150728` | `f64_70_3` (`f64`) | 1/0 | `effect_records_timer` (`+4`, `s32`, 0/3) | Match overlay `f64` rodata vs front-end/scene `effect_records_timer` (`+4`) |
| 39 | `0x80150758` | `f64_160_41` (`f64`) | 1/0 | `preview_anim_states` (`+4`, `s16`, 51/7); `preview_anim_state_1` (`+6`, `s16`, 17/0) | Match overlay `f64` rodata vs move-preview `preview_anim_states` (`+4`) & `preview_anim_state_1` (`+6`) |
| 40 | `0x80150760` | `f64_180_11` (`f64`) | 1/1 | `preview_animation_kinds` (`+2`, `s16`, 0/4) | Match overlay `f64` rodata vs move-preview `preview_animation_kinds` (`+2`; `+0` also read as `s16` in `native_rom_goto_large_d.cpp:2856`) |
| 41 | `0x801511D0` | `f64_15_4` (`f64`) | 1/0 | `effect_segment_records` (`+4`, `s32`, 0/6) | Match overlay `f64` rodata vs scene-fx `effect_segment_records` (`+4`) |
| 42 | `0x80151CD0` | `f64_minus_0p173648177` (`f64`) | 1/0 | `bracket_layout_8_entrants` (`+4`, `s32`, 0/3) | Match overlay `f64` rodata vs tournament `bracket_layout_8_entrants` (`+4`) |
| 43 | `0x80151F18` | `bracket_side2_layout_4` (`s32`) | 0/1 | `pause_bone_own_display_list` (`+1`, `s8`, 1/0) | Tournament-bracket overlay table (`0x80151F18`) vs match-pause overlay `pause_bone_own_display_list` (`s8` at `+1`) |

### 3.3 Category (b1): Struct/Array Base vs Inner Member (26 Outer Accessors)

| # | Outer Addr | Outer Symbol (`Type`) | Outer Calls (`acc`/`addr`) | Inner Symbol(s) (`+off`, `Type`, `acc`/`addr`) | Structure / Array Detail |
|---:|---|---|---:|---|---|
| 1 | `0x800443F8` | `moveset_choice_range_starts` (`s32`) | 0/1 | `moveset_choice_range_ends` (`+2`, `s32`, 0/1) | 2-byte `s16[]` pair table (`{start, end}`); both mis-typed `s32` in `nm_globals.h` |
| 2 | `0x80048A48` | `looks_body_type_entries` (`u16`) | 0/2 | `looks_body_type_sizes` (`+1`, `s8`, 0/1) | Table of 2-byte `{u8 body_type, s8 size}` (or `u16` entry containing `+1` `s8` size); read as `u16`/`s16` and `+1` `s8` |
| 3 | `0x80054BC0` | `vi_contexts_1` (`s32`) | 0/1 | `vi_contexts_1_retrace_count` (`+2`, `s16`, 0/1) | `OSViContext` struct base (`0x80054BC0`) containing `retrace_count` `s16` at `+2` |
| 4 | `0x800570F8` | `rom_read_io_message` (`s32`) | 0/1 | `rom_dma_req_priority` (`+2`, `addr-only`, 0/1) | `OSIoMesg` struct base (`0x800570F8`) containing `rom_dma_req_priority` (`s8`) at `+2` |
| 5 | `0x80063350` | `controller_read_pads` (`s32`) | 0/9 | `controller_read_stick_x` (`+2`, `u8`, 0/0); `controller_read_stick_y` (`+3`, `u8`, 0/0) | `OSContPad[4]` array base (`0x80063350`) containing `stick_x` (`+2`) and `stick_y` (`+3`) |
| 6 | `0x80067C60` | `wide_character_table` (`s32`) | 0/3 | `wide_character_second_bytes` (`+1`, `s32`, 0/1) | 2-byte character pairs (`{b0, b1}`); `wide_character_second_bytes` is byte `+1` (Step A6a #3) |
| 7 | `0x800698F0` | `mesh_file_buffer` (`s32`) | 0/8 | `mesh_header_point_count` (`+1`, `u8`, 4/1); `mesh_header_triangle_count` (`+2`, `u8`, 1/1); `mesh_header_group_sizes` (`+3`, `u8`, 1/0) | Loaded mesh buffer base (`0x800698F0`) containing header bytes `point_count` (`+1`), `triangle_count` (`+2`), `group_sizes` (`+3`) |
| 8 | `0x80084388` | `ring_side_rope_bends` (`s32`) | 0/2 | `ring_side_rope_bends_1` (`+2`, `s32`, 0/1) | `s16[]` array base (`0x80084388`); `ring_side_rope_bends_1` is element `[1]` at `+2` (Step A6a #5) |
| 9 | `0x80097FE0` | `entrant_match_records` (`s32`) | 0/14 | `entrant_record_size` (`+1`, `u8`, 1/1); `entrant_record_weight` (`+2`, `u16`, 0/1) | Entrant record array base (stride `0x114`) containing `entrant_record_size` (`u8` at `+1`) and `entrant_record_weight` (`u16` at `+2`) |
| 10 | `0x800F3B20` | `tint_quad_colours` (`s32`) | 0/2 | `tint_quad_colour_red` (`+1`, `u8`, 0/0); `tint_quad_colour_green` (`+2`, `u8`, 0/0) | `ColourRgba8` table base (`0x800F3B20`) containing byte channels at `+1` (`red`) and `+2` (`green`) |
| 11 | `0x800F6370` | `title_default_holders` (`s32`) | 0/1 | `title_default_partners` (`+2`, `s32`, 0/1) | 4-byte `{u16 holder, u16 partner}` table; `title_default_partners` is `+2` (Step A6a #14) |
| 12 | `0x800F8C04` | `story_substitute_ids` (`s32`) | 0/1 | `story_substitute_replacements` (`+2`, `s32`, 0/1) | 4-byte `{u16 id, u16 replacement}` table; `story_substitute_replacements` is `+2` (Step A6a #16) |
| 13 | `0x80104C08` | `league_standings_rows` (`s32`) | 0/4 | `league_standings_entrant` (`+1`, `u8`, 1/3); `league_standings_row_1_place` (`+2`, `u8`, 2/0) | 2-byte `{u8 place, u8 entrant}` row array (`0x80104C08`); `+1` is row 0 `entrant`, `+2` is row 1 `place` |
| 14 | `0x8010C494` | `scene_fixed_text_ids` (`s32`) | 0/2 | `scene_fixed_text_styles` (`+2`, `s32`, 0/2) | 4-byte `{u16 id, u16 style}` table; `scene_fixed_text_styles` is `+2` (Step A6a #23) |
| 15 | `0x8012588C` | `scene_animation_values` (`s32`) | 0/3 | `scene_animation_flags` (`+2`, `u16`, 0/4) | 4-byte `{u16 anim, u16 flags}` (`SceneTextRecView`) table; `scene_animation_flags` is `+2` |
| 16 | `0x8014FB4C` | `option_row_table` (`s32`) | 0/2 | `option_row_table_choices` (`+2`, `u16`, 0/1) | 10-byte (`0xA`) option-row table base (`0x8014FB4C`) containing `option_row_table_choices` (`u16`) at `+2` |
| 17 | `0x8014FD90` | `seeding_value_range_min` (`s32`) | 0/1 | `seeding_value_range_max` (`+1`, `s32`, 0/1) | 2-byte `{u8 min, u8 max}` table (`0x8014FD90`); `seeding_value_range_max` is `+1` (Step A6a #38) |
| 18 | `0x8014FDB0` | `exhibition_match_type_labels` (`s32`) | 0/3 | `exhibition_match_type_help` (`+2`, `s32`, 0/0) | 4-byte `{u16 label, u16 help}` table (`0x8014FDB0`); `exhibition_match_type_help` is `+2` (Step A6a #39) |
| 19 | `0x80150388` | `card_row_places_x` (`s32`) | 0/1 | `card_row_places_y` (`+2`, `s32`, 0/1) | 4-byte `{s16 x, s16 y}` table (`0x80150388`); `card_row_places_y` is `+2` (Step A6a #40) |
| 20 | `0x8015047C` | `vs_card_slot_layouts` (`s32`) | 0/2 | `vs_card_slot_layout_y` (`+2`, `s32`, 0/0) | 4-byte `{s16 x, s16 y}` table (`0x8015047C`); `vs_card_slot_layout_y` is `+2` (Step A6a #42) |
| 21 | `0x8015051C` | `special_match_table` (`s32`) | 0/2 | `special_match_table_ordinal` (`+1`, `u8`, 0/0) | Table base (`0x8015051C`) containing `special_match_table_ordinal` (`u8`) at `+1` |
| 22 | `0x80150710` | `preview_move_entry` (`s32`) | 0/5 | `preview_move_entry_kind` (`+2`, `u16`, 2/0) | Move-preview entry struct base (`0x80150710`) containing `preview_move_entry_kind` (`u16`) at `+2` (note: address also read as `f64` in match overlay) |
| 23 | `0x8016B9F8` | `player_hud_panel_x` (`s32`) | 0/1 | `player_hud_panel_y` (`+2`, `s32`, 0/1) | HUD panel record base (`0x8016B9F8`, stride `0xC`) containing `player_hud_panel_y` (`u16`) at `+2` (Step A6a #50) |
| 24 | `0x8016CBD0` | `widget_picture_cache` (`s32`) | 0/2 | `widget_picture_cache_palette_file` (`+2`, `s32`, 0/0) | 16-byte widget picture cache entry base (`0x8016CBD0`) containing `widget_picture_cache_palette_file` (`u16`) at `+2` (Step A6a #51) |
| 25 | `0x80189D90` | `ai_plan_history` (`s32`) | 0/2 | `ai_plan_history_1` (`+2`, `s16`, 0/1) | `s16[]` AI plan history ring (stride `0x14` per slot, `0x80189D90`); `ai_plan_history_1` is element `[1]` at `+2` |
| 26 | `0x804DED00` | `model_slot_part_states` (`s32`) | 0/2 | `face_key_colour_slot_1` (`+1`, `addr-only`, 0/1); `face_key_colour_slots` (`+2`, `addr-only`, 0/3); `face_key_colour_slot_3` (`+3`, `addr-only`, 0/1) | Model slot part-state byte array (stride `0x2A`, `0x804DED00`) containing `face_key_colour_slot_1/slots/3` bytes at `+1..+3` |

### 3.4 Category (b2): Placeholder-`s32` False Overlaps (15 Outer Accessors)

These 15 overlaps are purely caused by an over-wide `s32` placeholder (12 unaligned entries from Step A6a plus 3 aligned `s32` placeholders whose real element type is `u8` or `s16`) extending past the end of its true element into the adjacent global:

| # | Outer Addr | Outer Symbol (`Type`) | Outer Calls (`acc`/`addr`) | Inner Symbol(s) (`+off`, `Type`, `acc`/`addr`) | Resolution |
|---:|---|---|---:|---|---|
| 1 | `0x800477E5` | `paired_ordinal_list_values` (`s32`) | 0/1 | `caw_slot_ordinals` (`+3`, `u8`, 0/1) | Unaligned `s32` placeholder (real type `u8[]`, Step A6a #2) bleeds +3 into separate `caw_slot_ordinals` |
| 2 | `0x80076578` | `hand_mesh_pool` (`s32`) | 0/4 | `rumble_queue_countdown_end` (`+3`, `s32`, 0/0) | Adjacent sentinel bleed: `rumble_queue_countdown_end` (`0x8007657B`, unused Step A6a #4) sits 3 bytes past `hand_mesh_pool` base (`0x80076578`) |
| 3 | `0x80097F85` | `story_chart_links_9` (`s32`) | 0/1 | `story_nodes_seen` (`+1`, `u8`, 0/3) | Unaligned `s32` placeholder (real type `s8`, Step A6a #6) bleeds +1 into adjacent `story_nodes_seen` (`u8` at `0x80097F86`) |
| 4 | `0x800BD90E` | `text_cast_names_7` (`s32`) | 0/1 | `flag_bits` (`+2`, `u8`, 0/9) | Unaligned `s32` placeholder (real type `s16`, Step A6a #13) bleeds +2 into separate `flag_bits` (`u8` at `0x800BD910`) |
| 5 | `0x800BD928` | `flag_bits_last_byte` (`s32`) | 0/0 | `tag_out_of_place_limit_choice` (`+1`, `u8`, 5/1) | Over-wide `s32` placeholder (real type `u8`, last byte of `flag_bits[0x19]`) bleeds +1 into `tag_out_of_place_limit_choice` (`u8` at `0x800BD929`) |
| 6 | `0x80104CFA` | `story_chart_row_link_starts_end` (`s32`) | 0/1 | `front_end_controller` (`+2`, `s32`, 4/9) | Unaligned `s32` placeholder (real type `u8` end-sentinel, Step A6a #19) bleeds +2 into `front_end_controller` (`s32` at `0x80104CFC`) |
| 7 | `0x801504DB` | `gallery_item_slot_99` (`s32`) | 0/0 | `gallery_item_slots_end` (`+1`, `s8`, 1/0) | Unaligned `s32` placeholder (real type `s8`, Step A6a #43) bleeds +1 into `gallery_item_slots_end` (`s8` at `0x801504DC`) |
| 8 | `0x80150651` | `costume_copy_row_5` (`s32`) | 0/0 | `costume_copy_no_choice` (`+1`, `u8`, 5/0) | Unaligned `s32` placeholder (real type `s8`, Step A6a #44) bleeds +1 into `costume_copy_no_choice` (`u8` at `0x80150652`) |
| 9 | `0x801507A4` | `preview_actor_reaction_state_2` (`s32`) | 0/1 | `move_preview_restage_timer` (`+2`, `s16`, 7/0) | Over-wide `s32` placeholder (real type `s16` at `0x801507A4`, `P<s16> reaction_p` in `native_rom_goto_large_d.cpp:1580`) bleeds +2 into `move_preview_restage_timer` (`s16` at `0x801507A6`) |
| 10 | `0x80158296` | `screen_history_last` (`s32`) | 0/0 | `remembered_settings_slot` (`+2`, `s8`, 4/0) | Unaligned `s32` placeholder (real type `s16`, Step A6a #47) bleeds +2 into `remembered_settings_slot` (`s8` at `0x80158298`) |
| 11 | `0x8016B9FA` | `player_hud_panel_y` (`s32`) | 0/1 | `player_hud_slot_1` (`+2`, `s8`, 2/0) | Unaligned `s32` placeholder (real type `u16`, Step A6a #50) bleeds +2 into `player_hud_slot_1` (`s8` at `0x8016B9FC`) |
| 12 | `0x8016D8EE` | `scroll_list_row_lock_5` (`s32`) | 0/0 | `edit_view_camera` (`+2`, `s32`, 0/1) | Unaligned `s32` placeholder (real type `u8`, Step A6a #52) bleeds +2 into `edit_view_camera` (`s32` at `0x8016D8F0`) |
| 13 | `0x8017FF7E` | `wrestler_0_flags_8e` (`s32`) | 0/1 | `count_out_slot_flags` (`+2`, `addr-only`, 0/0) | Unaligned `s32` placeholder (real type `u16` `Wrestler::flags_8e`, Step A6a #53) bleeds +2 into `count_out_slot_flags` (`0x8017FF80` = `Wrestler +0x90`) |
| 14 | `0x8017FFDA` | `wrestler_0_dive_flags` (`s32`) | 0/1 | `rw_wrestler_0_posture` (`+2`, `s32`, 0/0) | Unaligned `s32` placeholder (real type `u8` `Wrestler::dive_flags`, Step A6a #55) bleeds +2 into `rw_wrestler_0_posture` (`0x8017FFDC` = `Wrestler +0xEC`) |
| 15 | `0x8017FFE8` | `wrestler_0_rumble_index` (`s32`) | 0/0 | `wrestler_0_team_entrant_end` (`+1`, `s8`, 0/2) | Over-wide `s32` placeholder (real type `u8` `Wrestler::rumble_index` at `+0xF8`, unused) bleeds +1 into `wrestler_0_team_entrant_end` (`s8` at `+0xF9`) |

### 3.5 Category (c): Big-Endian Sub-Word Aliases (24 Outer Accessors)

Each pair below accesses the **same logical big-endian value** at two widths. Because N64 RDRAM is big-endian, offset `+3` of an `s32` is bits `0..7` (low byte), offset `+2` of an `s32` is bits `0..15` (low halfword), offset `+1` of an `s16`/`u16` is bits `0..7` (low byte), and offset `+1` of an `s32` (`entrance_style_speed_byte`) is bits `16..23`.

| # | Outer Addr | Outer Symbol (`Type`) | Outer Calls (`acc`/`addr`) | Inner Alias (`+off`, `Type`, `acc`/`addr`) | Big-Endian Relationship |
|---:|---|---|---:|---|---|
| 1 | `0x80043610` | `colour_tint_frame` (`s16`) | 7/3 | `colour_tint_kind` (`+1`, `u8`, 1/0) | Big-endian `s16` parity (0/1) at `0x80043610`; low byte `+1` read as `u8` `colour_tint_kind` in `native_rom_hud_ui.cpp:48` |
| 2 | `0x800A110C` | `result_reveal_progress` (`s32`) | 18/2 | `result_reveal_progress_low_byte` (`+3`, `u8`, 1/0) | Big-endian `s32` counter (`0x800A110C`); low byte `+3` read as `u8` `result_reveal_progress_low_byte` |
| 3 | `0x800A1114` | `bracket_match` (`s32`) | 43/1 | `bracket_match_low_byte` (`+3`, `s8`, 1/0) | Big-endian `s32` match index (`0x800A1114`); low byte `+3` read as `s8` `bracket_match_low_byte` |
| 4 | `0x800A8730` | `entrance_match_code_word` (`u16`) | 2/1 | `entrance_match_standing_code` (`+1`, `u8`, 0/1) | Big-endian `u16` packed match/standing code (`0x800A8730`); low byte `+1` read as `u8` `entrance_match_standing_code` |
| 5 | `0x800A93C4` | `save_request` (`s32`) | 74/4 | `save_request_low_byte` (`+3`, `u8`, 2/0) | Big-endian `s32` request code (`0x800A93C4`); low byte `+3` read as `u8` `save_request_low_byte` |
| 6 | `0x800A958A` | `entrant_count` (`s16`) | 107/5 | `entrant_count_low_byte` (`+1`, `u8`, 0/1) | Big-endian `s16` entrant count (`0x800A958A`); low byte `+1` read as `u8` `entrant_count_low_byte` |
| 7 | `0x800F295C` | `scene_fade_value` (`s32`) | 38/0 | `scene_fade_level_byte` (`+3`, `u8`, 1/0) | Big-endian `s32` fade level (`0x800F295C`); low byte `+3` read as `u8` `scene_fade_level_byte` |
| 8 | `0x80106260` | `entrant_word` (`s32`) | 19/1 | `entrant_word_low_byte` (`+3`, `u8`, 3/0) | Big-endian `s32` entrant word (`0x80106260`); low byte `+3` read as `u8` `entrant_word_low_byte` |
| 9 | `0x80106464` | `entrance_style` (`s32`) | 11/1 | `entrance_style_speed_byte` (`+1`, `u8`, 4/0) | Big-endian `s32` entrance style word (`0x80106464`); byte `+1` read/written as `u8` `entrance_style_speed_byte` |
| 10 | `0x8014816A` | `button_label_row_text_indexes` (`u16`) | 0/2 | `button_label_row_text_index_low` (`+1`, `u8`, 0/1) | `u16` text index table (stride 4); low byte `+1` read as `u8` `button_label_row_text_index_low` in `native_rom_menus_ai_fx_pfs.cpp:3531` |
| 11 | `0x8015041C` | `part_edit_body_option_kind` (`s32`) | 7/0 | `part_edit_body_option_kind_low` (`+3`, `u8`, 7/0) | Big-endian `s32` option kind (`0x8015041C`); low byte `+3` read as `u8` `part_edit_body_option_kind_low` |
| 12 | `0x80150620` | `select_confirmed` (`s32`) | 23/1 | `select_confirmed_low_byte` (`+3`, `u8`, 6/0) | Big-endian `s32` flag (`0x80150620`); low byte `+3` read as `u8` `select_confirmed_low_byte` (note: address also read as `f64` in match AI overlay) |
| 13 | `0x80150AA4` | `options_choice_count` (`s16`) | 0/1 | `options_choice_count_byte` (`+1`, `u8`, 0/1) | Big-endian `s16` choice count (stride `0x14`, `0x80150AA4`); low byte `+1` read as `u8` `options_choice_count_byte` |
| 14 | `0x80158218` | `screen_history` (`s16`) | 0/3 | `screen_history_prev` (`+1`, `addr-only`, 0/1) | Big-endian `s16[64]` screen-ID stack (`0x80158218`); low byte `+1` read as `u8` `screen_history_prev` (`native_rom_menus.cpp:503`) |
| 15 | `0x80158F10` | `men_in_match` (`u16`) | 3/1 | `men_in_match_low_byte` (`+1`, `u8`, 1/0) | Big-endian `u16` active wrestler count (`0x80158F10`); low byte `+1` read as `u8` `men_in_match_low_byte` |
| 16 | `0x80158F12` | `overlay_quad_level` (`s16`) | 6/0 | `overlay_quad_alpha` (`+1`, `u8`, 2/0) | Big-endian `s16` fade/level (`0x80158F12`); low byte `+1` read as `u8` `overlay_quad_alpha` |
| 17 | `0x80159204` | `pin_count_man` (`s32`) | 13/3 | `pin_count_man_low_half` (`+2`, `s16`, 1/0) | Big-endian `s32` wrestler slot (`0x80159204`); low halfword `+2` read as `s16` `pin_count_man_low_half` |
| 18 | `0x8016B930` | `match_minutes` (`s32`) | 14/3 | `match_minutes_low_half` (`+2`, `s16`, 1/0) | Big-endian `s32` match clock minutes (`0x8016B930`); low halfword `+2` read as `s16` `match_minutes_low_half` |
| 19 | `0x8016B934` | `match_seconds` (`s32`) | 7/0 | `match_seconds_low_half` (`+2`, `s16`, 1/0) | Big-endian `s32` match clock seconds (`0x8016B934`); low halfword `+2` read as `s16` `match_seconds_low_half` |
| 20 | `0x80189D10` | `slot_controllers_in_match` (`s32`) | 0/14 | `slot_controller_in_match_byte` (`+3`, `s8`, 0/1) | Big-endian `s32[]` per-slot controller array (`0x80189D10`); low byte `+3` read as `s8` `slot_controller_in_match_byte` |
| 21 | `0x8053BCA0` | `match_slot_superstars` (`s32`) | 14/85 | `match_slot_superstar_ids` (`+2`, `u16`, 1/2) | Big-endian `s32[]` per-slot superstar IDs (`0x8053BCA0`); low halfword `+2` read as `u16` `match_slot_superstar_ids` |
| 22 | `0x8053BCA4` | `match_slot_superstar_1` (`s32`) | 11/2 | `match_slot_superstar_id_1` (`+2`, `u16`, 0/1) | Big-endian `s32` slot-1 superstar ID (`0x8053BCA4`); low halfword `+2` read as `u16` `match_slot_superstar_id_1` |
| 23 | `0x8054B840` | `match_slot_costumes` (`s32`) | 5/54 | `match_slot_costume_bytes` (`+3`, `s8`, 1/2) | Big-endian `s32[]` per-slot costume indices (`0x8054B840`); low byte `+3` read as `s8` `match_slot_costume_bytes` |
| 24 | `0x8054B844` | `match_slot_costume_1` (`s32`) | 3/1 | `match_slot_costume_byte_1` (`+3`, `s8`, 0/1) | Big-endian `s32` slot-1 costume index (`0x8054B844`); low byte `+3` read as `s8` `match_slot_costume_byte_1` |

---

## 4. Audit 3 (Step A7): Duplicate `match_flags` Name Audit

Hazard **H3** in `docs/RDRAM_DECOUPLING_PLAN.md` identifies three distinct entities sharing the identifier `match_flags`. A repository-wide scan across `exe/WWFNoMercyRecomp/src/` confirms all three and uncovers **four additional details** not visible in the original 8-file `ref/` sample:

1. **A second local `match_flags` variable holding `nm::match_type()`** exists in `native_rom_overlays_b.cpp:177-248` (`ovl_set_up_story_match`), alongside `native_rom_sixman_b.cpp:34` (`fill_rumble_slots_past_four`).
2. **Two big-endian 16-bit high-halfword reads** of the global `0x80097EC0` exist in `native_arena_build_ring.inc:179` and `:404` (`nm::ref<u16>(nm::addr::match_flags) & 1u`, testing bit 16 = steel cage).
3. **Twelve raw `0x80097EC0` reads/writes** exist in `src/game/mod_native.cpp` (`(*(NPtr<u32>)(0x80097EC0u))`).
4. **One local variable named `match_flags` holds `WrestlerView::match_flags()`** (`native_rom_goto_combat_editor.cpp:9377`), while **18** local variables named `match_flags` cache `nm::match_flags()`.

### 4.1 Complete Inventory of All Three `match_flags` Entities

| Entity (H3) | Canonical Definition | Type & Location | Exact Call-Site Counts Across Codebase | Recommended Step A7 Rename |
|---|---|---|---|---|
| **1. Global match flags** | `nm::match_flags()` (`nm_globals.h:6173`), `nm::addr::match_flags` (`nm_globals.h:743`), `nm::state::MatchSetupState::match_flags` (`nm_native_state.h:87`) | `s32` at `0x80097EC0` | **328** `nm::match_flags()` calls across **56** files; **41** `nm::addr::match_flags` refs across **15** files (incl. **2** `u16` high-half reads & **3** file-local `constexpr u32` aliases); **19** local caches; **12** raw `0x80097EC0` in `src/game/mod_native.cpp`; **1** `nm_replay_map.h:73` | `nm::global_match_flags()` / `nm::addr::global_match_flags` *(or keep `nm::match_flags()` and rename #2 and #3; rename recommended for unambiguous grep)* |
| **2. Per-wrestler match flags** | `nm::field::Wrestler::match_flags` (`nm_fields.h:1708`), `WrestlerView::match_flags()` (`nm_views.h:2126`), `nm::native_data::Wrestler::match_flags` (`nm_native_structs_draft.h:137`), plus slot-0 alias `nm::wrestler_match_flags()` (`nm_globals.h:3371,8801`) | `u16` at `Wrestler +0x94` (slot 0 = `0x8017FF84`) | **154** `.match_flags()` calls across **35** files; **6** `wrestler_match_flags` refs (6 active `P<u16>`/`P<s16>` slot-stride accesses in 2 files + 2 defs); **1** local cache (`native_rom_goto_combat_editor.cpp:9377`); **1** `static_assert` (`native_struct_checks.cpp:117`) | `WrestlerView::wrestler_flags()` / `Wrestler::wrestler_flags` (or `wrestler_match_flags`) |
| **3. Local variables holding `nm::match_type()`** | Local `s32 match_flags` in `native_rom_sixman_b.cpp:34` & `native_rom_overlays_b.cpp:177` | Local `s32` (actually `MatchType` bits, NOT `0x80097EC0`!) | **2** declarations (**14** total local lines: 3 in `native_rom_sixman_b.cpp:34,37-38` + 11 in `native_rom_overlays_b.cpp:177-248`) | `match_type_bits` (eliminates active semantic confusion with `nm::match_flags()`) |

*Related non-colliding symbols (for completeness):* `nm::consts::MatchFlags` (`nm_constants.h`, **58** references across **22** files — bitmasks for Entity #1); `nm::after_match_flags()` (`nm_globals.h:1523,6953`, `s32` at `0x80133BA0`, 3 call sites — separate post-match bitmask).

### 4.2 High-Risk `match_flags` Sites Requiring Attention Before Migration

1. **Big-endian halfword reads of `0x80097EC0` (Entity #1 — Step A2/A7 blocker):**
   - `main/native/native_arena_build_ring.inc:179`: `if ((static_cast<u16>(nm::ref<u16>(nm::addr::match_flags)) & 1u & (post_piece == 2u)) != 0u) {` (reads high 16 bits `[31:16]` as `u16` and masks `& 1u` -> equivalent to `(nm::match_flags() & 0x10000) != 0`).
   - `main/native/native_arena_build_ring.inc:404`: `const u8 flags = ((static_cast<u16>(nm::ref<u16>(nm::addr::match_flags)) & 1u & (post_piece == 2u)) != 0u)` (reads high 16 bits `[31:16]` as `u16` and masks `& 1u` -> equivalent to `(nm::match_flags() & 0x10000) != 0`).
2. **File-local `constexpr u32 match_flags = nm::addr::match_flags;` bypasses (Entity #1):**
   - `main/native/native_rom_arena_widgets_anim.cpp:53`: `constexpr u32 match_flags = nm::addr::match_flags;                   // s32` (used via `*P<s32>(awa_addr::match_flags)` at `native_rom_arena_widgets_anim.cpp:631`, `*P<s32>(brc_addr::match_flags)` at `native_rom_bones_rules_combat.cpp:932`, and `*P<s32>(tfs_addr::match_flags)` at `native_rom_tournament_fx_save.cpp:1529`).
   - `main/native/native_rom_bones_rules_combat.cpp:84`: `constexpr u32 match_flags = nm::addr::match_flags;                    // s32` (used via `*P<s32>(awa_addr::match_flags)` at `native_rom_arena_widgets_anim.cpp:631`, `*P<s32>(brc_addr::match_flags)` at `native_rom_bones_rules_combat.cpp:932`, and `*P<s32>(tfs_addr::match_flags)` at `native_rom_tournament_fx_save.cpp:1529`).
   - `main/native/native_rom_tournament_fx_save.cpp:56`: `constexpr u32 match_flags = nm::addr::match_flags;                      // s32` (used via `*P<s32>(awa_addr::match_flags)` at `native_rom_arena_widgets_anim.cpp:631`, `*P<s32>(brc_addr::match_flags)` at `native_rom_bones_rules_combat.cpp:932`, and `*P<s32>(tfs_addr::match_flags)` at `native_rom_tournament_fx_save.cpp:1529`).
3. **Remaining `nm::addr::match_flags` direct reads (`nm::ref<s32>` / `nm::ref<u32>` / `rd_s32`) — 36 sites across 11 files:**
   - `native_ringstage_arrive.inc` (18), `native_ringstage_copies.inc` (3), `native_ringstage_cpu.inc` (1), `native_rom_ai.cpp` (4), `native_rom_ai_plans.cpp` (1), `native_rom_core_helpers.cpp` (1), `native_rom_goto_ai_menus.cpp` (4), `native_rom_goto_combat_fx.cpp` (1), `native_rom_physics.cpp` (1), `native_rom_short_helpers.cpp` (1), `native_rom_wrestler_helpers.cpp` (1).
4. **Raw `0x80097EC0` accesses in `src/game/mod_native.cpp` (12 sites):**
   - Lines `19628, 19654, 19660, 21183, 21184, 32374, 34559, 34561, 41580, 42390, 128980, 150008` (includes both reads and writes; requires `CellMode::Mirror` until `mod_native.cpp` switches to `nm::match_flags()` or is retired).
5. **Slot-0 middle-of-record walkers on `wrestler_match_flags` (`0x8017FF84`, Entity #2 — Step A3):**
   - `main/native/native_rom_goto_combat_editor.cpp:4953`: `s32 other_mf = (s32)*P<u16>(nm::addr::wrestler_match_flags + (u32)offset_2) & 0x801;`
   - `main/native/native_rom_goto_combat_editor.cpp:9462`: `s32 other_match_flags = *P<u16>(nm::addr::wrestler_match_flags + (u32)offset);`
   - `main/native/native_rom_goto_combat_editor.cpp:14281`: `P<u16> record_at(nm::addr::wrestler_match_flags);`
   - `main/native/native_rom_goto_combat_editor.cpp:14405`: `s32 cur_flags = *P<u16>(nm::addr::wrestler_match_flags + (u32)target_slot_times_856);`
   - `main/native/native_rom_goto_combat_editor.cpp:14407`: `*P<s16>(nm::addr::wrestler_match_flags + (u32)target_slot_times_856) = (s16)updated_flags;`
   - `main/native/native_rom_goto_wrestler_menus.cpp:3839`: `if (skip_flag_check || (*P<u16>(nm::addr::wrestler_match_flags + (u32)(*first_at * 0x358)) & 1u) == 0) {`
6. **Local variables named `match_flags` holding `nm::match_type()` (Entity #3 — rename immediately in Step A7):**
   - `main/native/native_rom_sixman_b.cpp:34,37-38` (`fill_rumble_slots_past_four`): `const s32 match_flags = nm::match_type();`
   - `main/native/native_rom_overlays_b.cpp:177-248` (`ovl_set_up_story_match`): `s32 match_flags = 0; ... nm::match_type() = match_flags;`
7. **Local variable named `match_flags` holding `WrestlerView::match_flags()` (Entity #2 local collision):**
   - `main/native/native_rom_goto_combat_editor.cpp:9377-9378`: `s32 match_flags = nm::view::WrestlerView(his_record_2).match_flags();`

### 4.3 Per-File Call-Site Counts (Top Files)

| Scope | Files | Total Sites | Top 10 Files by Count |
|---|---:|---:|---|
| `nm::match_flags()` | 56 | **328** | `native_rom_goto_combat_editor.cpp` (80), `native_rom_goto_large_b.cpp` (15), `native_rom_hook_orig_ring.cpp` (14), `native_rom_goto_loops_combat.cpp` (13), `native_rom_goto_wrestler_menus.cpp` (13), `native_rom_hud_tiles_menus_ai.cpp` (11), `native_logic_qa.cpp` (10), `native_rom_menus_ai_fx_pfs.cpp` (10), `native_logic_rumble.cpp` (9), `native_arena_build_ring.inc` (8) |
| `WrestlerView::match_flags()` | 35 | **154** | `native_rom_goto_combat_editor.cpp` (21), `native_rom_goto_large_a.cpp` (14), `native_logic_rumble.cpp` (13), `native_story.cpp` (13), `native_rom_goto_wrestler_menus.cpp` (12), `native_teams_rt.cpp` (8), `native_rom_hook_orig_ring.cpp` (7), `native_rom_goto_large_b.cpp` (6), `native_rumble.cpp` (6), `native_commentary.cpp` (5) |

---

## 5. Audit 4 (Phase B1 Pre-Flight): All 861 `f64` Rodata Constants

All **861** `inline Ref<f64>` accessors in `nm_globals.h` are 8-byte aligned (`addr % 8 == 0`), and **0** have their address taken via `&nm::foo()`. However, scanning all 130 `.cpp`/`.inc` files reveals that **they are NOT uniformly read-only or un-overlapped**: **808** are purely read-only, while **53** carry runtime mutation or overlay-aliasing hazards that MUST be handled explicitly in Phase B1.

### 5.1 Mutually Exclusive Partition of All 861 `f64` Accessors

| Partition | Count | Bands | Phase B1 Action |
|---|---:|---|---|
| **Pure Read-Only — Permanent Segments** | **172** | `0x8005` (170), `0x8078` (2) | **Wave 1 (safest):** Never overlaid, never written, never overlapped. **24** in `0x8005` are also read raw by `arcade_bones.cpp` (read-only host consumer; safe for native `constexpr double` immediately, switch `arcade_bones.cpp` in Phase E2). |
| **Pure Read-Only — Overlay Bands** | **636** | `0x8010` (14), `0x8013` (22), `0x8014` (270), `0x8015` (330) | **Wave 2:** Never written, never overlapped in `nm_globals.h`, never accessed as non-`f64`. Safe to turn `nm::f64_*()` into `constexpr double` (keep `nm::addr::*` for the **8** pure-RO offset-arithmetic anchors in Section 5.4). Note: **81** of all 861 `f64` accessors have 0 direct `nm::foo()` / `nm::addr::` sites in `src/main/native/`. |
| **Hazardous — Runtime-Mutated `f64`** | **2** | `0x8015` (2) | **DO NOT make `constexpr`:** `f64_20_3` (`0x80151750`) & `f64_minus_20` (`0x80151758`) are written in `native_teams_rt.cpp:497-498`. Resolve disconnect with `phys_at_own_tag_corner` (`native_rom_physics.cpp:530,532`) and migrate as mutable native `double` state (or retire if obsolete). |
| **Hazardous — Named-Overlapped (Overlay-Aliased)** | **36** | `0x8014` (16), `0x8015` (20) | **Overlay-guarded:** `[addr, addr+8)` overlaps another named global in `nm_globals.h` (**7** are ALSO accessed directly via `nm::addr::f64_*` as non-`f64`, **4** with writes). Scalar `nm::f64_*()` reads may become `constexpr double`, but **never remove RDRAM backing or `nm::addr::*`** while the aliased overlay lives in RDRAM. |
| **Hazardous — Unlisted Non-`f64` Overlay Alias via `nm::addr::`** | **15** | `0x8014` (9), `0x8015` (6) | **Overlay-guarded:** No second name in `nm_globals.h`, yet `nm::addr::f64_*` is directly read or written as `u8`/`u16`/`s16`/`s32`/`u32` (**1** written: `f64_minus_180_2`). Give the front-end overlay data its own `nm::addr::` name before touching the `f64` accessor. |
| **Total** | **861** | `0x8005` (170), `0x8010` (14), `0x8013` (22), `0x8014` (291), `0x8015` (362), `0x8078` (2) | **808** pure read-only + **53** hazardous = **861** |

### 5.2 Complete Table of All 53 Hazardous `f64` Accessors

| # | Address | Symbol | `nm::foo()` | Hazard Flags | Overlapping Symbol(s) / Non-`f64` Call Sites |
|---:|---|---|---:|---|---|
| 1 | `0x8014DEB0` | `f64_2_pow_32_10` | 1 | NAMED OVERLAP | Overlaps `mu_bits32` (`+4`, `addr-only`) |
| 2 | `0x8014E190` | `f64_7` | 1 | NAMED OVERLAP | Overlaps `parameter_group_entries` (`+4`, `s32`) |
| 3 | `0x8014E1A0` | `f64_1_24` | 1 | NAMED OVERLAP | Overlaps `parameter_group_2_entry` (`+4`, `s32`) |
| 4 | `0x8014E1A8` | `f64_2_pow_31_6` | 1 | NAMED OVERLAP | Overlaps `moves_page_heading_text_ids` (`+4`, `u16`) |
| 5 | `0x8014E1B8` | `f64_0p025_2` | 1 | NAMED OVERLAP | Overlaps `move_slot_pow_text` (`+4`, `s32`) |
| 6 | `0x8014E1C0` | `hud_panels_f64_1_over_60` | 1 | NON-`f64` READ (1), NAMED OVERLAP | Non-`f64` addr use at `native_rom_clean_final_goto.cpp:10019`; Overlaps `move_choice_flag_mark_text` (`+4`, `s32`) |
| 7 | `0x8014E1C8` | `hud_panels_f64_1_over_60_2` | 1 | NON-`f64` READ (1), NAMED OVERLAP | Non-`f64` addr use at `native_rom_clean_final_goto.cpp:10040`; Overlaps `rule_label_ko` (`+4`, `addr-only`) |
| 8 | `0x8014E1F0` | `f64_0p85` | 1 | NAMED OVERLAP | Overlaps `move_damage_grade_strings` (`+4`, `s32`) |
| 9 | `0x8014E208` | `f64_1p1` | 1 | NAMED OVERLAP | Overlaps `bracket_mode_cursor_start` (`+4`, `addr-only`), `bracket_mode_cursor_x1` (`+5`, `addr-only`) |
| 10 | `0x8014E220` | `f64_1p4` | 1 | NAMED OVERLAP | Overlaps `menu_box_rects` (`+4`, `s32`) |
| 11 | `0x8014E408` | `f64_280_5` | 1 | NAMED OVERLAP | Overlaps `button_layout_text_ids` (`+4`, `s32`) |
| 12 | `0x8014E420` | `f64_pi` | 1 | NON-`f64` READ (2) | Non-`f64` addr use at `native_rom_clean_final_goto.cpp:6220`, `native_rom_hud_tiles_menus_ai.cpp:677` |
| 13 | `0x8014E430` | `f64_minus_3p141592653589793` | 1 | NON-`f64` READ (1) | Non-`f64` addr use at `native_rom_clean_final_goto.cpp:6210` |
| 14 | `0x8014E468` | `f64_0p5_23` | 1 | NAMED OVERLAP | Overlaps `card_names_layout_kind_10` (`+4`, `s32`) |
| 15 | `0x8014E4C0` | `special_shot_f64_pi_over_180` | 1 | NON-`f64` READ (1) | Non-`f64` addr use at `native_photos.cpp:828` |
| 16 | `0x8014E4C8` | `f64_30` | 1 | NAMED OVERLAP | Overlaps `match_card_layout_c` (`+4`, `addr-only`) |
| 17 | `0x8014E4D8` | `special_shot_f64_pi_over_180_2` | 1 | NON-`f64` READ (1) | Non-`f64` addr use at `native_photos.cpp:811` |
| 18 | `0x8014E4E8` | `special_shot_f64_pi` | 1 | NON-`f64` READ (1) | Non-`f64` addr use at `native_photos.cpp:815` |
| 19 | `0x8014E4F8` | `special_shot_f64_minus_pi` | 1 | NON-`f64` READ (1) | Non-`f64` addr use at `native_photos.cpp:807` |
| 20 | `0x8014E508` | `f64_0p5_24` | 1 | NON-`f64` READ (1) | Non-`f64` addr use at `native_rom_tournament_fx_save.cpp:471` |
| 21 | `0x8014F7A8` | `f64_130_16` | 0 | NAMED OVERLAP | Overlaps `parts_page_part_table` (`+4`, `s32`) |
| 22 | `0x8014F7B0` | `f64_130_17` | 0 | NAMED OVERLAP | Overlaps `parts_page_part_colour_index` (`+2`, `s8`), `parts_page_part_colour_count` (`+3`, `s8`), `parts_page_part_looks_slot` (`+4`, `u8`), `parts_page_part_kind` (`+5`, `u8`) |
| 23 | `0x8014FC18` | `f64_230_3` | 0 | NON-`f64` READ (1) | Non-`f64` addr use at `native_rom_gfx_editor_ai.cpp:3191` |
| 24 | `0x8014FC48` | `f64_160_28` | 1 | NON-`f64` READ (5) | Non-`f64` addr use at `native_rom_quads_combat_save.cpp:1452`, `native_rom_wrestler_anim.cpp:70`, `native_rom_wrestler_anim.cpp:71` (+2) |
| 25 | `0x8014FD10` | `f64_170_28` | 1 | NAMED OVERLAP | Overlaps `two_digit_number_strings` (`+4`, `s32`) |
| 26 | `0x801500A8` | `f64_180_7` | 1 | NAMED OVERLAP | Overlaps `vs_card_options_two_entrants_tag` (`+4`, `s32`) |
| 27 | `0x801500B0` | `f64_160_33` | 1 | NAMED OVERLAP | Overlaps `difficulty_option_entrant_levels` (`+4`, `u8`) |
| 28 | `0x801500B8` | `f64_160_34` | 1 | NAMED OVERLAP | Overlaps `time_limit_by_rule_choice` (`+4`, `u8`) |
| 29 | `0x801500C0` | `f64_230_5` | 1 | NAMED OVERLAP | Overlaps `time_limit_minutes` (`+4`, `addr-only`) |
| 30 | `0x801500C8` | `f64_530_5` | 1 | NAMED OVERLAP | Overlaps `tag_out_of_place_by_rule_choice` (`+4`, `u8`) |
| 31 | `0x801500E0` | `f64_180_8` | 1 | NON-`f64` READ (1) | Non-`f64` addr use at `native_rom_match.cpp:1812` |
| 32 | `0x801500F8` | `f64_170_34` | 1 | NON-`f64` READ (1) | Non-`f64` addr use at `native_rom_menus_widgets.cpp:491` |
| 33 | `0x80150108` | `f64_100_10` | 1 | NAMED OVERLAP | Overlaps `bracket_match_slot_table` (`+4`, `s32`) |
| 34 | `0x801502F8` | `ai_plan_65_66_f64_50` | 1 | **NON-`f64` WRITE (1)**, NON-`f64` READ (3), NAMED OVERLAP | Non-`f64` write at `native_rom_menus.cpp:3307`; Non-`f64` addr use at `native_rom_menus.cpp:3515`, `native_rom_menus.cpp:3728`, `native_rom_menus.cpp:3846`; Overlaps `editor_gender_choice` (`+4`, `addr-only`) |
| 35 | `0x80150300` | `ai_plan_65_66_f64_130` | 1 | **NON-`f64` WRITE (1)**, NON-`f64` READ (6), NAMED OVERLAP | Non-`f64` write at `native_roster.cpp:2164`; Non-`f64` addr use at `native_roster.cpp:2160`, `native_roster.cpp:2161`, `native_roster.cpp:2163` (+3); Overlaps `editor_question_choice` (`+1`, `u8`), `video_preview_frame_entry` (`+2`, `s16`), `menu_video_next_frame` (`+4`, `s16`), `menu_video_frame_timer` (`+6`, `s16`) |
| 36 | `0x80150410` | `ai_plan_72_x_f64_330` | 1 | **NON-`f64` WRITE (2)**, NON-`f64` READ (2), NAMED OVERLAP | Non-`f64` write at `native_rom_menus.cpp:3285`, `native_rom_menus.cpp:3977`; Non-`f64` addr use at `native_rom_menus.cpp:3290`, `native_rom_menus.cpp:3789`; Overlaps `part_option_rows_part` (`+4`, `s32`) |
| 37 | `0x801504B8` | `f64_50_11` | 1 | NAMED OVERLAP | Overlaps `keyboard_key_chars` (`+4`, `s8`) |
| 38 | `0x801504D8` | `f64_60_4` | 1 | NAMED OVERLAP | Overlaps `gallery_item_slot_99` (`+3`, `s32`), `gallery_item_slots_end` (`+4`, `s8`) |
| 39 | `0x80150518` | `f64_560` | 1 | NAMED OVERLAP | Overlaps `special_match_table` (`+4`, `s32`), `special_match_table_ordinal` (`+5`, `u8`) |
| 40 | `0x80150520` | `ai_plan_103_f64_230` | 1 | NON-`f64` READ (1) | Non-`f64` addr use at `native_rom_menus.cpp:4699` |
| 41 | `0x80150650` | `f64_75_2` | 1 | NAMED OVERLAP | Overlaps `costume_copy_row_5` (`+1`, `s32`), `costume_copy_no_choice` (`+2`, `u8`) |
| 42 | `0x80150670` | `ai_plan_123_f64_180_2` | 1 | **NON-`f64` WRITE (1)**, NAMED OVERLAP | Non-`f64` write at `native_rom_hud_tiles_menus_ai.cpp:6647`; Overlaps `move_subcategory_count` (`+4`, `s32`) |
| 43 | `0x80150678` | `f64_minus_180_2` | 1 | **NON-`f64` WRITE (2)**, NON-`f64` READ (1) | Non-`f64` write at `native_rom_hud_tiles_menus_ai.cpp:2961`, `native_rom_hud_tiles_menus_ai.cpp:2974`; Non-`f64` addr use at `native_rom_hud_tiles_menus_ai.cpp:6642` |
| 44 | `0x80150680` | `ai_plan_127_129_f64_180` | 1 | NON-`f64` READ (1) | Non-`f64` addr use at `native_rom_menus.cpp:4696` |
| 45 | `0x801506A8` | `f64_280_10` | 1 | NAMED OVERLAP | Overlaps `move_slots_list_cursor` (`+4`, `s32`) |
| 46 | `0x801506C8` | `f64_100_16` | 1 | NON-`f64` READ (2) | Non-`f64` addr use at `native_rom_clean_final_goto.cpp:10082`, `native_rom_clean_final_goto.cpp:10100` |
| 47 | `0x80150728` | `f64_70_3` | 1 | NAMED OVERLAP | Overlaps `effect_records_timer` (`+4`, `s32`) |
| 48 | `0x80150758` | `f64_160_41` | 1 | NAMED OVERLAP | Overlaps `preview_anim_states` (`+4`, `s16`), `preview_anim_state_1` (`+6`, `s16`) |
| 49 | `0x80150760` | `f64_180_11` | 1 | NON-`f64` READ (1), NAMED OVERLAP | Non-`f64` addr use at `native_rom_goto_large_d.cpp:2856`; Overlaps `preview_animation_kinds` (`+2`, `s16`) |
| 50 | `0x801511D0` | `f64_15_4` | 1 | NAMED OVERLAP | Overlaps `effect_segment_records` (`+4`, `s32`) |
| 51 | `0x80151750` | `f64_20_3` | 1 | **MUTATED `f64`** | Written via `nm::f64_20_3() = ...` at `native_teams_rt.cpp:497` |
| 52 | `0x80151758` | `f64_minus_20` | 1 | **MUTATED `f64`** | Written via `nm::f64_minus_20() = ...` at `native_teams_rt.cpp:498` |
| 53 | `0x80151CD0` | `f64_minus_0p173648177` | 1 | NAMED OVERLAP | Overlaps `bracket_layout_8_entrants` (`+4`, `s32`) |

### 5.3 Mathematical Exactness vs IEEE-754 ROM-Bit Verification (All 861 `f64` Constants)

Hazard **H5** requires bit-exact IEEE-754 binary64 constants. Even though `0.5` or `180.0` has a single exact binary64 representation, non-dyadic decimals and trig constants in N64 ROMs frequently come from truncated source literals (verified directly in `nm_globals.h`: e.g. `f64_0p01745327777777778` = `3.14159 / 180` vs `f64_0p017453292222222222` = `3.1415926 / 180`, and `f64_3p1415926218032837` used in polynomial `sin`/`cos` range reduction).

| Mathematical Class | Total (861) | Exact in Binary64 from Name? | Examples |
|---|---:|---|---|
| Exact integers (`|n| <= 2^53`) | **518** | **Yes** (unambiguous bit pattern) | `f64_0`, `f64_1`, `f64_180`, `f64_minus_180`, `f64_65535` |
| Exact dyadic decimals (`k / 2^m`) | **96** | **Yes** (unambiguous bit pattern) | `f64_0p5`, `f64_0p25`, `f64_0p125`, `f64_0p3515625`, `f64_0p5625`, `f64_1p25` |
| Exact powers of 2 (`±2^n`) | **19** | **Yes** (unambiguous bit pattern) | `f64_2_pow_31`, `f64_2_pow_32` |
| **Subtotal: Mathematically Exact** | **633** | **Directly deducible** *(still cross-check ROM bits once during generator run)* | |
| Non-dyadic decimal literals | **196** | **No — verify ROM bits** | `f64_0p1`, `f64_0p01`, `f64_0p6000000000000001`, `f64_0p007874015748031496`, `f64_0p01745327777777778`, `f64_minus_0p173648177` |
| Non-dyadic rational fractions (`a_over_b`) | **3** | **No — verify ROM bits** | `hud_panels_f64_1_over_60`, `hud_panels_f64_1_over_60_2`, `f64_1_over_3` |
| Named math / scientific constants (`pi`, `e-06`, etc.) | **26** | **No — verify ROM bits** | `f64_pi`, `f64_2_pi`, `f64_pi_over_2`, `f64_pi_over_180`, `f64_180_over_pi`, `f64_2p605780637968037_e_minus_06` |
| Semantic non-numeric names | **3** | **No — verify ROM bits** | `envmixer_rate_one` (`0x80056200`), `replay_angle_scale` (`0x807847C8`), `replay_position_scale` (`0x807847D0`) |
| **Subtotal: Needs ROM-Bit Verification** | **228** | **Must verify exact IEEE-754 `u64` bits from ROM** | |

#### Cross-Tabulation: Readiness × Exactness

| Readiness Bucket | Exact Binary64 | Needs ROM-Bit Verification | Total |
|---|---:|---:|---:|
| Pure Read-Only — Permanent (`0x8005`, `0x8078`) | 101 | 71 | **172** |
| Pure Read-Only — Overlay Bands (`0x8010..0x8015`) | 492 | 144 | **636** |
| Hazardous (Mutated / Overlapped / Non-`f64` Aliased) | 40 | 13 | **53** |
| **Total** | **633** | **228** | **861** |

### 5.4 Additional Phase B1 Dependencies (Offset Anchors, Host Readers & Unlisted `f64` Reads)

1. **9 `f64` offset-arithmetic anchors reaching 33 adjacent unnamed `f64` constants:**
   - `f64_0p1` (`0x80055D30`, `-0x10`, `-0x8` in `native_arena_build_ring.inc:22-23`, `native_rom_hook_orig_ring.cpp:32`)
   - `f64_2_pow_31_2` (`0x80055D70`, `+0x10..+0x48` — 8 constants in `native_arena_copies.inc:81-88`)
   - `hud_panels_f64_1_over_60_2` (`0x8014E1C8`, `+8`, `+16` in `native_rom_hook_orig_hud.cpp:349-350`)
   - `f64_5_2` (`0x8014E248`, `+8` in `native_ringstage_copies.inc:619`)
   - `f64_308` (`0x8014EA28`, `+8` in `native_ringstage_cpu.inc:18`)
   - `f64_170_10` (`0x8014F058`, `+8`, `+0x10` in `native_ringstage_copies.inc:957-958`)
   - `f64_minus_0p642787609_2` (`0x801508A0`, `+8..+0x18` in `native_ringstage_copies.inc:704-706`)
   - `f64_0p03333333333333333` (`0x80151E80`, `+8..+0x20` in `native_ringstage_copies.inc:1083-1086`)
   - `f64_26` (`0x80153F80`, `-0x80..-0x38` — 10 constants in `native_rom_hook_orig_rows.cpp:22-31`)
   - *Rule:* Keep `nm::addr::*` for these 9 anchors (or give all 33 unnamed `f64` targets their own `constexpr double` constants in Phase B1).
2. **24 main-segment `f64` constants (`0x80055BA0..0x80056400`) also read raw by host `src/main/arcade_bones.cpp`:**
   - Cross-referenced with `docs/RDRAM_BOUNDARY_ADDRESSES.md` Section 1.3: all 24 are read-only trig/angle constants in `0x8005`. Native code can immediately switch to `constexpr double` in Phase B1 while `arcade_bones.cpp` continues reading the immutable ROM bytes until Phase E2.
3. **52 non-`f64` `nm::addr::*` symbols read as `f64` via `nm::ref<f64>` / `*P<f64>`:**
   - Total distinct non-`f64` symbols read as `f64`: **52** — **19** address-only `f64` constants (`f64_center_y_offset, f64_contact_dist_limit, f64_contact_prop_y_bias, f64_dive_table_base_y, f64_dive_table_target_h, f64_menu_actor_y_scale, f64_menu_actor_zoom_scale, f64_seg_start_y_offset_a, f64_seg_start_y_offset_b, f64_skel_vis_x_max, f64_skel_vis_y_min, f64_skel_vis_z_max, f64_skel_vis_z_near, f64_wall_half_extent, f64_wall_pad_margin, f64_wall_push_damp, f64_wall_ray_y_offset_a, f64_wall_ray_y_offset_b, nm_cull_k`) plus **33** typed non-`f64` symbols (`envmixer_rate_table` `f64[]` plus **32** front-end/menu/editor globals whose addresses double as match-overlay `f64` rodata: `bracket_layout_3_entrants, card_names_layout_kind_2, card_names_layout_three, card_names_layout_two, editor_state_music, exhibition_match_type_labels, gallery_item_slots, gallery_page_step, gallery_turn_delay, height_weight_value, keyboard_keys_frame_counter, move_choice_settle, move_slot_file_ids, move_slots_chosen_slot, name_entry_text_cursor, part_option_rows_group, player_hud_danger_picture, player_hud_mark_picture, player_hud_special_picture, preview_anim_one_short, preview_move_entry, preview_move_second_anim_base, row_effect_alt_colours_kind_4_up, row_effect_colours_kind_0_1, row_effect_piece_kind_tables, row_frame_pulse_rising, select_box_half, select_boxes, select_confirmed, select_held_id, superstar_select_back_page, weapon_page_saved_weapon`).
4. **Clean-room Phase B1 execution pattern:**
   - Do **not** embed extracted ROM byte tables into committed headers (`tools/release/release_audit.py` flags runs of >= 35 ROM-matching bytes). For the **633** exact binary64 constants, write standard C++ `constexpr double` literals directly; for the **228** non-dyadic/trig/semantic constants, verify each individual `constexpr double` literal (exact shortest round-trip decimal or `std::bit_cast<double>(...)` derived from mathematical expression / individual verified value) against `ARCADE_LIFT_TWIN` and the six automated QA scenarios.
