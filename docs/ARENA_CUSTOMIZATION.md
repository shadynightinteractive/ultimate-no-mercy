# Arena Customization & Grouping Guide

Ultimate No Mercy loads custom arenas directly from folders inside `arenas/` (alongside built-in arenas and imported disc/ROM arenas in `content/wwe13_arenas/`, `content/wwe12_arenas/`, and `content/aki_arenas/`). Any folder whose name begins with `_` (such as `arenas/_example`) is ignored so templates can live next to active arenas.

---

## 1. Arena Folder Layout

```text
arenas/
  groups.json                # Optional: custom arena select categories & ordering
  my_custom_arena/
    arena.json               # Required metadata & feature configuration
    bgm.mp3                  # Optional: in-match background music (auto-discovered: bgm.* or music.*)
    arena.w13                # Optional: custom 3D stage/ring/bowl model (W13A format)
    stands.w13d              # Optional: 3D animated crowd stands (W13D format)
    signs.w13g               # Optional: crowd signs (W13G format)
    stage_wall.mp4           # Optional: animated stage header/minitron video
    stage_banner.mp4         # Optional: animated scrolling LED ribbon video
    lighting.json            # Optional: per-arena enhanced lighting profile
    label.bin                # Optional: 128x32 CI4 TEX\0 menu row label (auto-generated if omitted)
    preview.bin              # Optional: 6-tile CI8 preview card
    preview_hd.png           # Optional: RGBA8 HD Arena Select preview
    backdrop_hd.png          # Optional: RGBA8 HD VS screen backdrop
    nameplate_bar.png        # Optional: RGBA8 HD entrance nameplate bar
    nameplate_logo.png       # Optional: RGBA8 HD show/PPV logo
    files/                   # Optional: N64 replacement file IDs (<HEX>.bin)
    rom_files/               # Optional: scoped N64 arena mesh overrides (0x03E0..0x0FFF)
    hires/                   # Optional: scoped Rice hi-res PNG textures
```

---

## 2. `arena.json` Reference

### Required Fields
- `"name"` (string): Display name shown on the Arena Select menu (up to 27 characters; full untruncated name is used for auto-generated row labels).
- `"based_on"` (integer): Template arena number (`0..9` for stock WWF No Mercy venues when `"game_arena": true`, or `10..22` for built-in WrestleMania 2000 / WCW/nWo Revenge arenas).

### Identity & Arena Behavior
- `"id"` (string, optional): Stable lowercase identifier used in `arenas/groups.json` and save/story references. Defaults to the lowercase folder name.
- `"game_arena"` (boolean, optional): Set `true` when `"based_on"` is one of the ten stock WWF No Mercy arenas (`0..9`).
- `"modern"` (boolean, optional): Marks a modern WWE arena that can be hidden via the Attitude-only toggle.
- `"outdoor"` (boolean, optional): Enables outdoor daylight lighting and outdoor crowd/wall handling.
- `"bw_mode"` (boolean, optional): Classic black-and-white TV broadcast presentation.
- `"no_stage"` (boolean, optional): Ring-only arena with no entrance stage/ramp and closed `+Z` barricade.
- `"has_titantron"` (boolean, optional): Explicitly declares whether the arena has a working Titantron screen for Story and Career Mode promos. When `false` (or when `"no_stage": true`), Titantron promos automatically play as live stage/ring-area promos instead of cutting to a broken screen.
- `"no_table"` (boolean, optional): Removes the announce table and closes the `-Z` barricade.
- `"no_steps"` (boolean, optional): Removes steel ring steps (defaults to `"no_table"`).
- `"no_crowd"` (boolean, optional): Empty-arena mode; silences crowd ambient and reaction audio.

### In-Match Background Music (`"music"`)
Custom arenas can play their own looping audio track (`.mp3`, `.ogg`, `.flac`, or `.wav`) during active matches.
- **Auto-discovery:** Drop `bgm.mp3` (or `bgm.ogg`/`bgm.flac`/`bgm.wav`, or `music.*`) directly inside the arena folder.
- **Explicit JSON string:** `"music": "audio/show_theme.mp3"`
- **Explicit JSON object:**
  ```json
  "music": {
    "file": "bgm.mp3",
    "volume": 0.9,
    "loop": true
  }
  ```
- **Disable auto-discovery:** `"music": false` or `"music": "none"`.
- **Lifecycle behavior:** Plays cleanly during active matches (`venue_mode == 1`), honors the in-game music volume setting, yields immediately to wrestler entrance themes, Royal Rumble run-ins, and victory themes, and stops cleanly when leaving the match.

### Crowd & Announcer Overrides
- `"crowd"` (string, optional): Overrides the global crowd presentation for this arena:
  - `"default"` / `"auto"`: Follows global game settings.
  - `"3d"` / `"full"`: Uses the full 3D stadium crowd (including on stock-based custom arenas when WWE '13 stands assets are installed).
  - `"2d"` / `"classic"`: Uses classic N64 2D crowd and square ringside floor/barricade.
  - `"none"` / `"empty"`: Empty arena with silent crowd.
- `"announcers"` (boolean or `{"enabled": boolean}`, optional): Enables or disables ringside commentators (JR & King) for this arena regardless of the global commentator option. Setting `"no_table": true` also disables announcers.

### Custom 3D Arena Models (`.w13` / W13A Format)
- `"picture"` (string, optional): Relative path to a W13A 3D arena geometry file (e.g. `"arena.w13"`). The native renderer builds the stage, crowd, and optional ring pieces directly from this file in place of the template arena's N64 lists.
- `"stands"` (string, optional): Relative path to a W13D animated 3D audience file (`"stands.w13d"`).
- `"signs"` (string, optional): Relative path to a W13G crowd sign pack (`"signs.w13g"`).
- `"ring"` (object, optional): Custom ring geometry alignment and rope colors:
  ```json
  "ring": {
    "ropes": [[200, 24, 24], [140, 16, 16], [180, 20, 20], [160, 18, 18]],
    "corners": [[0, 0, 0], [0, 0, 0], [0, 0, 0]],
    "per_corner": false
  }
  ```
- `"walls"` (object, optional): Barricade dimensions `{"x": [530, 627], "z_plus": [530, 627], "z_minus": [690, 855]}`.
- `"walk"` (object, optional): Custom stage/aisle walk mesh (version 1).
- `"barricade"` (object, optional): Custom multi-segment curved barricade polyline `{"back": 9, "segs": [[x0, z0, x1, z1], ...]}`.

### Stage Pyro Alignment (`"pyro"`)
Stage pyro effects automatically align to each arena's active entrance stage and walkable ramp bounds. Arenas with unusual stage heights, ramp depths, or emitter placements can provide explicit overrides:
```json
"pyro": {
  "offset": [0.0, 10.0, -40.0],
  "z": 1650.0,
  "width": 220.0,
  "height": 140.0,
  "emitters": [
    [-160.0, 120.0, 1650.0],
    [ 160.0, 120.0, 1650.0]
  ]
}
```
All subfields are optional and can be combined as needed.

### Crowd-Area Solid Props (`"crowd_props"`)
For arenas with in-crowd fighting, solid crowd-area props (crates, vehicles, production tables) can be given axis-aligned collision boxes `[xmin, xmax, zmin, zmax]` so wrestlers collide cleanly with them instead of clipping through:
```json
"crowd_props": [
  [-652, -532, -927, -804]
]
```

### Example `arena.json`
```json
{
  "id": "my_indie_hall",
  "name": "INDIE HALL '99",
  "based_on": 0,
  "game_arena": true,
  "has_titantron": false,
  "crowd": "classic",
  "announcers": false,
  "music": {
    "file": "bgm.mp3",
    "volume": 0.85,
    "loop": true
  },
  "pyro": {
    "offset": [0.0, 0.0, -30.0]
  }
}
```

---

## 3. Configurable Arena Groups (`arenas/groups.json`)

By default, the two-level Arena Select menu groups arenas by source game (`WWF NO MERCY`, `WRESTLEMANIA 2000`, `WCW/NWO REVENGE`, `WORLD TOUR`, `VPW 64`, `VPW 2`, `WWE '13`, `WWE '12`, `MODS`).

To create custom groups, rename or reorder categories, hide categories, or place an arena in multiple groups, create `arenas/groups.json`:

```json
{
  "include_unassigned": true,
  "unassigned_group_name": "OTHER ARENAS",
  "groups": [
    {
      "id": "attitude_era",
      "name": "ATTITUDE ERA",
      "sources": ["nomercy", "wm2000"],
      "arenas": [
        "raw_is_war_98_wwe13",
        "smackdown_99_wwe13",
        "wrestlemania_xv_wwe13"
      ],
      "exclude": ["armageddon"]
    },
    {
      "id": "wcw_classics",
      "name": "WCW",
      "sources": ["revenge", "worldtour"]
    },
    {
      "id": "puroresu",
      "name": "JAPAN / PURO",
      "sources": ["vpw64", "vpw2"]
    },
    {
      "id": "custom_mods",
      "name": "CUSTOM ARENAS",
      "sources": ["mods"]
    }
  ]
}
```

### Rules & Behavior
- **Group order:** Displayed in the exact order listed in `"groups"`. More than 10 groups scroll automatically on the Arena Select page.
- **Arena ordering inside a group:** Explicit `"arenas"` entries appear first in their listed order, followed by arenas matched by `"sources"`, deduplicated per group.
- **Multi-group membership:** The same arena ID can appear in multiple groups (non-destructive).
- **Valid `"sources"` keys:** `"nomercy"`, `"wm2000"`, `"revenge"`, `"worldtour"`, `"vpw64"`, `"vpw2"`, `"wwe13"`, `"wwe12"`, `"mods"` (alias `"custom"`).
- **Built-in arena IDs:**
  - Stock WWF No Mercy (`0..9`): `raw_is_war`, `smackdown`, `sunday_night_heat`, `summerslam`, `king_of_the_ring`, `survivor_series`, `royal_rumble`, `wrestlemania`, `backlash`, `armageddon` (or `stock_0`..`stock_9`).
  - Added arenas (`10..22`): `monday_nitro`, `halloween_havoc`, `bash_at_the_beach`, `raw_is_war_wm2000`, `souled_out`, `superbrawl`, `starrcade`, `sunday_night_heat_wm2000`, `royal_rumble_wm2000`, `king_of_the_ring_wm2000`, `survivor_series_wm2000`, `wrestlemania_wm2000`, `summerslam_wm2000` (or `added_0`..`added_12`).
  - Folder arenas: their `"id"` field in `arena.json` or their lowercase folder name.
- **Unassigned / newly installed arenas:** When `"include_unassigned"` is `true` (default), any playable arena not matched by a visible group automatically appears under `"unassigned_group_name"` (default `"OTHER ARENAS"`).
- **Fallback safety:** If `arenas/groups.json` is missing or contains invalid JSON, the game logs a warning and falls back cleanly to the default source-game categories.
