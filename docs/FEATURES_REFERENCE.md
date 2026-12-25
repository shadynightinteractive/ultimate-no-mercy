# Ultimate No Mercy Feature & Asset Reference

Quick reference for custom wrestler media, roster & arena favorites, AKI championships & weapons, WCW Career Mode, stage-based cinematics, and dev-time asset validation.

---

## 1. Optional Pre-Entrance Videos (`pre_entrance.mp4`)

Any wrestler folder can include an optional pre-entrance intro video (such as a countdown, lightning strike, or vignette) that plays full-screen before the wrestler walks out to their main entrance theme and Titantron video.

- **Auto-discovery:** Place `pre_entrance.mp4` (or `.webm`, `.mkv`, `.mov`, `.avi`, `.ogv`) inside `wrestlers/<pack>/<wrestler>/`.
- **Explicit JSON override:** Set `"pre_entrance": "videos/intro.mp4"` in `wrestler.json`.
- **Playback flow:**
  1. When full entrances are enabled, the pre-entrance video plays first (centered, aspect-ratio preserved on a black backdrop) with its own audio track.
  2. When the video finishes (or the player skips it with **A** or **B**), playback cleans up immediately and transitions seamlessly into the wrestler's normal entrance music, Titantron video, and walkout.
  3. On wrestlers with built-in pre-entrance sequences (such as Chris Jericho's Millennium Countdown), adding a custom `pre_entrance.mp4` cleanly replaces the built-in pre-entrance audio/visual sequence without duplication.
  4. Wrestlers without a `pre_entrance.*` file behave normally with zero added delay.

---

## 2. Wrestler Custom Groups & Favorites

Custom groups and Favorites are non-destructive: wrestlers always remain in their original game/mod packs and also appear in any custom group or Favorites list.

### In-Game Controls
- **Quick Favorite Toggle:** On **Superstar Select** (Level 1 wrestler grid), press **Z** on any wrestler to add or remove them from **FAVORITES**. Favorited portraits show a gold star badge in the top-right corner, and the HUD displays `Z: FAVORITE` / `* Z: FAVORITED`.
- **Quick Access:** Whenever at least one wrestler is favorited, the **FAVORITES** pack is pinned at **Slot 1** (top-left) of Game/Pack Select with a dedicated gold-star emblem.
- **Roster Groups Organizer:** Open **Commissioner -> Roster Groups** to create, rename, delete, and populate custom packs, or select the pinned **`* FAVORITES`** entry to batch-edit Favorites.

### File Format (`content/custom_groups.json`)
```json
{
  "favorites": ["the_rock", "stone_cold", "chris_jericho"],
  "groups": [
    {
      "name": "DREAM MATCHUPS",
      "wrestlers": ["bret_hart", "kurt_angle", "eddie_guerrero"]
    }
  ]
}
```

### Arena Favorites (`content/arena_favorites.json`)
Arena Favorites mirrors the Wrestler Favorites workflow on the **Arena Select** screen:
- **Quick Toggle:** Inside any arena pack on **Arena Select** (Level 1), press **Z** to add or remove the highlighted arena from **FAVORITES**. Favorited arenas display a gold star badge, and the HUD shows `Z: FAVORITE` / `* Z: FAVORITED`.
- **Quick Access:** Whenever at least one arena is favorited, the **FAVORITES** pack is pinned at **Slot 1** (top of Pack Select).
- **Non-Destructive & Resilient:** Favorited arenas remain in their original packs. Unmounted/missing pack IDs are preserved in `content/arena_favorites.json` without crashes or data loss if a pack is temporarily removed.

---

## 3. Wrestler Inheritance Hygiene & Entrance Theme Precedence (`wrestler.json`)

When creating a derived wrestler using `"based_on": "<template>"`:
- **Strict Entrance Theme Precedence:**
  1. Wrestler-folder custom entrance audio (`theme.*`) or video with audio (`titantron.*`).
  2. Explicitly configured `"music"` or imported wrestler-specific source theme (such as WCW/nWo Revenge or WrestleMania 2000 themes).
  3. Neutral stock WWF No Mercy fallback theme — derived/imported wrestlers never silently inherit the replaced base template wrestler's signature theme.
- Explicitly setting `"music"` or any other field to `""` or `null` clears that field rather than falling back to the template wrestler.
- Relationship data (inherited managers, allies, rivals, and inherited signature weapons from the template's moveset `ai_word[0..3]` / `ai_byte[0..3]` / manager bit `212`) is automatically stripped on load unless `"keep_relations": true` is explicitly set in `wrestler.json`.
- Set `"clear_weapon": true` to explicitly clear any favourite weapon even when keeping other moveset properties.
- Female body types (`15..21`) automatically infer the female wrestler class (`CLASS_WOMAN`) when `"class"` is omitted.

---

## 4. Multi-Career Saves & WCW Career Mode Schedule

### Multiple Career Mode Saves
- Selecting **Single Play -> Career Mode** opens the **Career Mode Select** screen listing **`+ NEW CAREER MODE`** alongside all existing saved careers (displaying superstar portrait, promotion/schedule, alignment, target belt, year/week progress, and PPV wins).
- Starting **`+ NEW CAREER MODE`** creates a new independent career slot inside `<save>.career.json["career_saves"]` without overwriting any other saved career.
- Returning from a Career match or cutscene resumes directly into the active career hub.
- To delete an existing career, open it, navigate to the **RECORD** tab (`L`/`R`), select **Delete Career Mode**, and confirm in the prompt — other saved careers remain untouched.
- Existing single-slot saves migrate automatically on first load.

### WCW Career Mode Abridged Schedule

WCW Career Mode runs an authentic **20-week abridged annual calendar** built entirely around WCW programming:
- **Weekly Show:** **Monday Nitro** every week (Weeks 1–20; no Thunder and no WWF show fallbacks).
- **5 Authentic WCW/nWo Revenge PPVs** (one every 4 weeks):
  1. **Week 4 (January):** Souled Out
  2. **Week 8 (February):** SuperBrawl *(8-man championship bracket)*
  3. **Week 12 (July):** Bash at the Beach *(5-on-5 WCW vs nWo main event)*
  4. **Week 16 (October):** Halloween Havoc *(30-man battle royal for Starrcade title shot)*
  5. **Week 20 (December):** Starrcade *(Season Finale)*
- Existing WCW career saves migrate cleanly to the 20-week calendar on load, while WWF Attitude / WM2000 careers continue using the full 48-week / 12-PPV calendar unchanged.

---

## 5. Story & Career Stage-Based Cinematics

Titantron promo and callout cutscenes check whether the active arena actually has a Titantron (`arcade_choice_has_titantron_native`):
- **Arenas without a Titantron** (WCW/nWo Revenge, World Tour, VPW64, VPW2, Halftime Heat, or custom arenas with `"has_titantron": false` / `"no_stage": true`): Titantron promos automatically play as **stage-based live promos** (wrestler on the entrance stage/ramp or ringside on `no_stage` arenas) with adapted dialogue.
- **Arenas with a Titantron** (RAW IS WAR, SmackDown!, WWE '13 Titantron stages): Promos vary naturally between Titantron video promos and live stage appearances (~50/50 split) for presentation variety.

---

## 6. Dev-Time Asset Validation (`tools/qa/validate_assets.py`)

Run the automated validator against any staged build folder to catch broken JSON, duplicate IDs, missing media references, suspicious `based_on` inheritance, invalid arena groups, or invalid career saves:

```bash
python tools/qa/validate_assets.py <staged_game_dir> [--strict] [--json-out report.json]
```

---

## 7. Dynamic Classic Wrestler Mesh Pools & Safe Overflow Guards

Classic (N64-format) folder wrestlers with high-detail accessories (such as 3D arm tassels, knee ropes, fringes, or CAW extended parts) are no longer constrained by the stock 900-point / 1,300-command per-slot pool cap:

- **Stock Superstars:** Keep No Mercy's exact `900` points / `1,300` commands pool budget with zero extra heap usage.
- **Folder Superstars:** `build_slot_model` and the announcer model loader inspect the costume's actual mesh headers (`pts` and `cmds` per part) plus extended CAW headroom and allocate a right-sized pool automatically (clamped cleanly up to `8,192` points / `12,288` commands).
- **Safe Overflow Guard:** If a single mesh ever exceeds remaining pool space, the pool allocators no longer advance past capacity and `load_mesh` / `load_pose_mesh` log `[mesh_pool] overflow ...` and safely skip that part instead of writing to address 0.

---

## 8. HD Folder Model Procedural Helper Bones (`hd.json` `"helpers"`)

HD folder models (`hd.bin` / `hd.json`) can opt into up to **8 procedural helper bones** in bone slots **`20..27`** (slots `1..19` remain the standard game skeleton). Helpers require no animation changes and no `hd.bin` format changes — vertices simply reference slot `20..27` as any of their 3 blend bones.

### `hd.json` Schema
```json
{
  "helpers": [
    {
      "id": 20,
      "base": 3,
      "driver": 12,
      "mode": "swing",
      "axis": [1, 0, 0],
      "pivot": [0.0, 0.0, 0.0],
      "fraction": 0.35,
      "max_deg": 45
    },
    {
      "id": 21,
      "base": 3,
      "driver": 19,
      "mode": "swing",
      "axis": [-1, 0, 0],
      "fraction": 0.35,
      "max_deg": 45
    }
  ]
}
```

- **`id`** *(required, `20..27`)*: Destination helper bone slot in `hd_m[id]`.
- **`base`** *(required, `1..27`)*: Parent/reference bone (e.g. `3` = chest, `12`/`19` = upper arms, `1` = pelvis). Helpers are evaluated in array order, so later helpers can chain from earlier helper slots.
- **`driver`** *(required, `1..27`)*: Driving bone whose rotation relative to `base` controls the helper (e.g. `12` = right upper arm, `19` = left upper arm, `13`/`20`-forearm, thighs).
- **`mode`** *(optional, default `"swing"`)*:
  - `"swing"` — extracts only the swing (lift/forward) component perpendicular to `axis`, ideal for collarbones/shoulders and hips.
  - `"twist"` — extracts only the axial roll around `axis`, ideal for forearm/upper-arm twist distribution.
  - `"full"` — scales the full relative rotation.
- **`axis`** *(optional, 3 floats)*: Twist axis in `base`-local space. Defaults automatically to `[1, 0, 0]` for bone `12`, `[-1, 0, 0]` for bone `19`, and `[0, -1, 0]` otherwise.
- **`pivot`** *(optional, 3 floats)*: Anchor point in `base`-local space. When omitted, defaults to the matching `joints` entry for `(bone == driver, parent == base)`.
- **`fraction`** *(optional, default `0.35`, range `-2.0..2.0`)*: Fraction of the extracted angle applied to the helper matrix.
- **`max_deg`** *(optional, default `0` = unclamped)*: Optional maximum helper rotation in degrees.

Models without `"helpers"` behave identically to before with zero overhead.

---

## 9. Custom Entrance Caption, VS Screen, and Menu Name Art

Wrestlers and arenas can supply full-color RGBA8 PNG artwork to replace N64 entrance captions, supplementary caption lines, VS screen names, and universal menu names. Every layer is opt-in and falls back seamlessly to the game's original graphics and text when a PNG is not present.

### Per-Costume Name Key (`wrestler.json`)
Add an optional `"name_art"` field to map each of the 4 costumes to its art stem (defaults to the wrestler's string ID when omitted):

```json
{
  "name_art": ["haku", "haku", "king_haku", "king_haku"]
}
```
A single string (`"name_art": "haku"`) applies to all 4 costumes.

### Entrance Captions & Supplementary Lines
Full-screen RGBA8 PNG overlays rendered with the game's exact fade-in / fade-out alpha timing:
- **4:3 Canvas:** `1920x1440` (or any 4:3 RGBA8 PNG, drawn over the 4:3 safe area without stretching even when widescreen is active).
- **Optional 16:9 Widescreen Canvas:** Add a `_16x9.png` sibling (e.g. `2560x1440`) alongside the `.png`; when widescreen is active, the `_16x9.png` is selected automatically and drawn edge-to-edge across the full viewport.

| Layer | Lookup Order (first match wins) | Behaviour When Found |
| :--- | :--- | :--- |
| **Entrant Name + Frame** | `<wrestler>/names/<arena_id>/<key>[_16x9].png`<br>`<game_root>/names/<arena_id>/<key>[_16x9].png` | Skips venue frame pieces, name text, and nickname text; layers any active supplementary lines on top. |
| **Manager (`WITH ...`)** | `<arena>/presentation/with/<partner_key>[_16x9].png`<br>`<game_root>/presentation/<arena_id>/with/<partner_key>[_16x9].png` | Drawn layered on top of the entrant art; falls back to text if absent. |
| **Tag Partner** | `<arena>/presentation/tag/<partner_key>[_16x9].png` (falls back to `with/`)<br>`<game_root>/presentation/<arena_id>/tag/<partner_key>[_16x9].png` | Drawn layered on top of the entrant art; falls back to text if absent. |
| **Carried Championship Belt** | `<arena>/presentation/title/<belt>[_16x9].png`<br>`<game_root>/presentation/<arena_id>/title/<belt>[_16x9].png` | `<belt>` is one of `world`, `tag`, `ic`, `european`, `hardcore`, `lightheavy`, `womens` (or `0`–`6`). |
| **Special Guest Referee (`0xF0EF`)** | `<arena>/presentation/special_referee[_16x9].png` (or `extra/special_referee`)<br>`<game_root>/presentation/<arena_id>/special_referee[_16x9].png` | Replaces the Special Referee header line (flag `0x200`). |

- **Arena IDs (`<arena_id>`):** Every arena is fully separate (including VS screens):
  - Stock No Mercy: `raw_is_war`, `smackdown`, `sunday_night_heat`, `summerslam`, `king_of_the_ring`, `survivor_series`, `royal_rumble`, `wrestlemania`, `backlash`, `armageddon`
  - Added Revenge / WM2000: `monday_nitro`, `halloween_havoc`, `bash_at_the_beach`, `souled_out`, `superbrawl`, `starrcade`, `raw_is_war_wm2000`, `sunday_night_heat_wm2000`, `royal_rumble_wm2000`, `king_of_the_ring_wm2000`, `survivor_series_wm2000`, `wrestlemania_wm2000`, `summerslam_wm2000`
  - Folder arenas: the arena's own `id` from `arena.json`.

### Per-Arena VS Screen & Universal Menu Name Art
PNGs are fitted inside each screen's target box while preserving their authored pixel aspect ratio and original left/center/right alignment:

- **Per-Arena VS Screen Name:** `<wrestler>/names/<arena_id>/vs/<key>.png` or `<game_root>/names/<arena_id>/vs/<key>.png` (falls back to universal long menu art if absent, then to N64 text).
  - Special Referee on VS screen: `presentation/<arena_id>/vs/special_referee.png`.
- **Universal Menu Long Name** *(KOTR bracket, KOTR congratulations, Superstar Select, Match Results, Title History)*:
  - `<wrestler>/names/menu/long/<key>.png` or `<game_root>/names/menu/long/<key>.png`
  - Recommended canvas: **`512x64`** RGBA8 (8:1 aspect; ~`150x16` virtual box).
- **Universal Menu Short Name** *(Royal Rumble Team Battle name plates, Survival, tight list rows)*:
  - `<wrestler>/names/menu/short/<key>.png` or `<game_root>/names/menu/short/<key>.png`
  - Recommended canvas: **`256x64`** RGBA8 (4:1 aspect; ~`96x16` virtual box).

---

## 10. Imported AKI Championships & WCW/VPW Title Presentation

Championships from other AKI N64 games in `roms/` are imported automatically alongside stock WWF No Mercy titles (cached under `content/belts/`):

- **Deterministic Source Precedence:**
  - **WCW Titles (6):** Imported from **WCW/nWo Revenge** when present, falling back to **WCW vs. nWo: World Tour** (World Heavyweight, US Heavyweight, TV, Cruiserweight, World Tag Team, Heavyweight).
  - **VPW Titles (7):** Imported from **Virtual Pro Wrestling 2** when present, falling back to **Virtual Pro Wrestling 64** (Triple Crown, World Tag, World Jr., Openweight, Intercontinental, Universal, Lightweight).
  - **WrestleMania 2000:** Duplicates of existing WWF No Mercy championships are skipped automatically.
- **In-Ring & Career Integration:**
  - Imported championships render as 3D waist belts during entrances and title celebrations using their extracted textures.
  - WCW and VPW Career/Story modes automatically target promotion-authentic championships and track live titleholders in `<save>.career.json`.
- **WCW / VPW Championship Match Overlays:**
  - Championship matches in WCW and VPW modes display authentic promotion-specific title match overlays instead of WWF championship graphics, while WWF modes keep WWF No Mercy's original championship presentation unchanged.

---

## 11. Show-Intro Cinematics & Cutscene Dialogue Readability

- **Overhead Rig Hiding During Show Intros:** Overhead arena lighting structures and trusses are hidden automatically during show-intro pyro/aerial cinematics so camera sweeps stay unobstructed, then restored immediately once the intro finishes. Scene lighting remains active throughout.
- **Cutscene Speaker Attribution & Readability:** Career and story dialogue boxes display a gold speaker nameplate identifying the active speaker and dynamically bias bubble placement and tail direction toward the speaking wrestler's 3D projected head position (keeping text readable without overlapping the speaker's face or running off-screen).

---

## 12. WWE '12 & WWE '13 Stage Collisions & Visual Entrance Openings

Imported WWE '12 and WWE '13 stages use `walk.json` version `4` collision geometry (upgraded automatically on launch while preserving all shipped HD overlay art such as `backdrop_hd.png`, `preview_hd.png`, `nameplate_*.png`, and `show_open_*.png`):

- **Solid Stage Video Walls:** Vertical Titantron/minitron movie screens and solid stage structures block wrestlers cleanly so nobody can clip behind or through screens.
- **Visual Backstage Entrance Triggers:** Every stage's backstage entrance doorway (`door`) is placed in an unobstructed non-screen opening with verified clear line-of-sight from the ramp/stage so wrestlers walk cleanly to the visual entrance opening to transition backstage.

---

## 13. F2 Weapons Menu & Non-Destructive Weapon Imports

Open **F2 -> Game Settings -> Weapons** to configure the default pool of match weapons:

- **Per-AKI-Game Sub-Menus:** Separate sub-menus appear dynamically for each available weapon source:
  - **WWF No Mercy** (all 24 stock weapons, including Pool Cue and Trash Can)
  - **WWF No Mercy Alt Meshes** (12 alternate-mesh variants kept distinct from standard stock weapons)
  - **WCW/nWo Revenge** (6 imported weapons, including Sting's Black Bat, WCW Barbed-Wire Bat, WCW Blue Chair, nWo White Chair, WCW Steel Pipe, and WCW Wooden Broom)
  - **WrestleMania 2000** (12 imported weapons, including Acoustic Guitar, Gangrel's Goblet, Boombox, Pimp Cane, Attitude Chair, and Wooden Broom)
  - **Mod Pack Weapons** (non-destructive variants detected from installed texture/mod packs)
- **Bulk & Per-Weapon Controls:** Toggle any individual weapon **ON/OFF**, use **Select All** / **Deselect All** globally or per game sub-menu, or **Reset Weapon Defaults**.
- **Non-Destructive Guarantee:** Imported weapons and variants never overwrite, replace, or delete existing weapons. Every entry has its own stable ID, dedicated model pool, and provenance manifest (`content/weapons/manifest.json`).
- **Persistence & Safety:**
  - Selections persist in `mod_config/weapons.json`; unknown IDs from temporarily unmounted ROMs or packs are preserved untouched across saves.
  - Disabling all selectable weapons never crashes or softlocks matches; match-required objects (such as the **Ladder** and **Hanging Belt/Bag** in Ladder matches, and structural **Ring Steps**) remain exempt so core match rules always work.

---

## 14. Widescreen 8-Meter HUD Layout (16:9 and Wider)

In Royal Rumbles or any match with more than 6 active power meters:
- **16:9 and Ultrawide (21:9):** Automatically expands from 6 to **8 power meters**, arranged strictly along the **top and bottom** (`4` top, `4` bottom) using the widescreen left and right sides (`x = -68, +48, +335, +451`) while keeping the center open for the match clock and Rumble entrant counter.
- **4:3, 16:10, and Matches with 6 or Fewer Meters:** Automatically keeps the classic 6-meter layout (switching live if the aspect ratio is changed mid-match).

---

## 15. Custom Story Creator GUI, Extended Schema & Diagnostics

Ultimate No Mercy ships a browser-based **Story Creator** tab inside `tools/roster_studio/` (`python tools/roster_studio/server.py`) alongside an extended custom story runtime and validation pipeline:
- **Interactive Story Creator GUI:**
  - Create, open, edit, validate, import, and save stories in `stories/<name>.json` with searchable wrestler, attire, and arena pickers populated from the active install.
  - Visual node-graph editor supporting branching (`win`, `lose`, `notlose`, variable/choice/chance conditions), multi-page narration, 3D backstage/stage/Titantron promo cutscenes, interactive choices, variable sets, match scripts (`time`, `health`, `outside`, `hold`, `finisher` -> `end`, `runin`, `no dq`, `no countout`), and optional per-node `show_opening` intros with pyro.
  - **Generate AI Story Prompt:** Generates a complete, self-contained AI story authoring prompt on demand (with optional roster/arena source filters) for pasting into any external AI tool; no static `AI_STORY_PROMPT.md` file is written on game startup.
  - **Import & Validate Story:** Paste JSON or upload a `.json` file, run full schema + cross-reference + asset validation with line/path diagnostics, preview missing-asset substitutions, and save directly into `stories/`.
- **Extended Runtime Match Support:**
  - Beyond standard 1v1–4-way/tag/ladder/cage/backstage matches, custom story nodes support **Survivor Series** (`survivor_3v3`, `survivor_4v4`, `survivor_5v5`), **Lumberjack** (`lumberjack`, `lumberjack_triple`, `lumberjack_tag`), **Multi-Man** (`five_way`, `six_man_tag`, `six_way`, `eight_man_tag`, `eight_way`, `ten_man_tag`, `ten_way`), and **Royal Rumble** with `rumble_order` (`"fixed"` / `"random"`), `player_entry`, `entrants`, `in_ring`, and `interval`.
  - Per-slot attire overrides (`attire` / `wrestler#N`) and `control` (`"player"` / `"cpu"`).
  - Defensive missing-asset fallback: uninstalled pack wrestlers, out-of-range attires, or missing arenas cleanly substitute a valid installed fallback and log the substitution instead of crashing.
- **In-Game Story Diagnostics:**
  - Invalid or unreadable JSON files in `stories/` appear in the Custom Stories menu as `ERROR: <filename>`, display their exact error message when selected, and write detailed diagnostics to `stories/story_diagnostics.log`.

---

## 16. SmackDown Mall Shop Option & Story Payday Removal

- **SmackDown Mall Shop (`F2` > `GAME SETTINGS` > `SMACKDOWN MALL SHOP`):** Defaults to **OFF** (persisted in `mod_config/nomercy_arcade.json`). When OFF, the **Shop** entry is removed natively from SmackDown Mall while **Superstar Options** and **Data / Pak** remain fully accessible. Toggling it **ON** restores Shop cleanly.
- **Story Monetary Earnings Removed:** Story Mode charts, branch rewards, and post-match flows no longer display cash counters (`$`) or monetary payday/payout screens; match wins proceed directly to post-match cutscenes, the next chapter, or story completion. This behavior is independent of the SmackDown Mall Shop toggle.
