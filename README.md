# Ultimate No Mercy

An unofficial, fan-made native PC port of **WWF No Mercy** (Nintendo 64) with the **Ultimate No Mercy** mod, and a
modded decompilation of the game in progress.

> **No game data is included, here or in the releases.** You need your own copy of the game: the program is built from,
> and runs on, the ROMs and disc images you supply. This project is not affiliated with or endorsed by Nintendo, THQ, WWE,
> WCW, AKI Corporation or any other rights holder. All trademarks belong to their owners.

---

## What It Is

- **A native PC port.** Built on [WWF No Mercy: Recompiled](https://github.com/jessetbh/WWFNoMercyRecomp), statically
  recompiled with [N64Recomp](https://github.com/N64Recomp/N64Recomp) and running on
  [N64ModernRuntime](https://github.com/N64Recomp/N64ModernRuntime) with a native Direct3D 12 / Vulkan renderer.
- **A decompilation in progress (non-matching).** The game's own code is being converted to native C++
  (`exe/WWFNoMercyRecomp/src/game/lifted.cpp`, `src/main/native/`), each converted function random-tested against the
  original; what is not converted yet still runs as N64Recomp's translation.
- **The Ultimate No Mercy mod.** The complete WWF No Mercy game -- its original title, menus, championships and modes --
  expanded with native **Hell in a Cell**, **Enhanced Graphics** (with optional **4x HD UI & Sprites**), **Career Mode**
  (WWF & WCW schedules), **Survivor Series** (2v2 to 8v8), **Lumberjack matches**, **Royal Rumble** (up to 32 in the ring
  with live Final Four countdown), **Full Walk-to-Ring Entrances**, **In-Crowd Fighting**, **Multi-Commentator Booths**,
  **Custom Stories**, **Pack Select / Favorites / Custom Groups**, native **AKI & WWE '12 / '13** content support, an
  in-game **F2 Settings Menu**, full control remapping, and an optional **Arcade Mode**.
- **Windows for now.** Linux, macOS and Steam Deck are goals, not available yet.

---

## Getting Started

1. Download the latest zip from this repository's **Releases** page and unzip it anywhere you can write to (not `Program Files`).
   Saves, settings, and logs stay inside that folder (`portable.txt`).
2. Put your **WWF No Mercy (USA) (Rev 1)** ROM in the `roms\` folder (`.z64`, `.n64`, or `.v64` -- not zipped;
   SHA-1 of `.z64`: `91CEE3D096F4A76644D8B35B9AEAD6448909ABD1`). The original USA Rev 0 (`v1.0`) release is not accepted
   as the main ROM (it is only used as the base for the optional No Mercy Plus V3 patch).
3. Add any optional ROMs or disc images you own to `roms\` (table below).
4. Start **`Ultimate No Mercy.exe`**. The **first start builds everything natively** from your ROMs on your PC -- game-data
   tables, content packs, wrestler/arena folders, optional 4x HD sprites, and (if WWE '13 is present) 3D arenas and
   commentary (`commentary\wwe13.pak` builds in the background). Nothing is downloaded and nothing leaves your PC.
   Adding a new ROM later automatically updates what is needed (or drop an empty `content\reimport.txt` to force a full
   re-import).
5. Press **F2** at any time to open the in-game settings menu. Press **F11** or **Alt+Enter** for fullscreen.

Windows may warn that the program is unsigned (SmartScreen): click **More info** -> **Run anyway**.

---

## Supported Games & Optional ROMs / Discs (`roms\`)

ROMs are recognized by their contents (SHA-1), not by file name. Keep them in `roms\` so they remain active on launch.

| Game / Patch in `roms\` | Format | What It Adds |
|---|---|---|
| **WWF No Mercy (USA) (Rev 1)** *(required)* | `.z64`, `.n64`, or `.v64` | Base game, stock 64 Superstars, arenas, weapons, championships, modes |
| **WCW/nWo Revenge (USA)** | `.z64` / `.n64` / `.v64` / `.zip` | Revenge wrestlers, moves, taunts, arenas, 7 synthesized BGM tracks, 6 WCW weapons, 6 WCW championships (3D waist belts & WCW title overlays) |
| **WWF WrestleMania 2000 (USA)** | `.z64` / `.n64` / `.v64` / `.zip` | WM2000 wrestlers, moves, taunts, arenas, 12 imported weapons |
| **WCW vs. nWo: World Tour (USA)** | `.z64` / `.n64` / `.v64` / `.zip` | World Tour wrestlers, moves, taunts, arenas, WCW championships (fallback when Revenge is absent) |
| **Virtual Pro Wrestling 64 (Japan)** | `.z64` / `.n64` / `.v64` / `.zip` | VPW64 wrestlers, moves, taunts, arenas, VPW championships (fallback when VPW2 is absent) |
| **Virtual Pro Wrestling 2 (Japan)** | `.z64` / `.n64` / `.v64` / `.zip` | VPW2 wrestlers, moves, taunts, arenas (with Dome Road hanamichi entrances), 7 VPW championships (3D waist belts & VPW title overlays) |
| **No Mercy Plus V3** | `WWF No Mercy (USA) v1.0` + `No Mercy Plus V3.xdelta` | No Mercy Plus V3 Superstars, entrance themes, and videos |
| **WCW/nWo Revenge Redux** | Release `.zip` or `.xdelta` (with Revenge) | Revenge Redux entrance themes for Revenge Superstars |
| **WWE '13 (USA) (Wii)** | `.rvz` *(recommended)*, `.wia`, or `.iso`/`.wbfs` with your Wii `keys.bin`/`common-key.bin` | **Commentary** (**Jim Ross, Jerry Lawler & Michael Cole** built natively into `commentary\wwe13.pak`), 3D stadium arenas (Attitude Era + optional Modern arenas), 3D crowd & 108 era-filtered crowd signs, Hell in a Cell steel mesh, Attitude Era show themes, optional HD ring/mat SFX, and optional wrestler Titantron/themes (`wrestlers\...\wwe13\`) |
| **WWE '12 (USA) (Wii)** | `.rvz` or unencrypted `.nkit.iso` / `.iso` | Additional WWE '12 3D arenas (including classic **WCW arenas**) and extra era-filtered crowd signs |
| **WCW Mayhem (USA) (PS1)** | Extracted `.bin` or `.iso` *(not `.7z`/`.zip`)* | **WCW Commentary** (**Tony Schiavone & Bobby "The Brain" Heenan** built natively into `commentary\wcwmayhem.pak`, including dynamic wrestler name-splicing) |

- **How to convert a Wii disc to `.rvz`:** Open Dolphin, right-click your game, choose **Convert File...**, select **RVZ** (Zstandard), and place the `.rvz` file in `roms\`. No Wii key file is shipped or embedded.
- **How to add WCW Mayhem (PS1):** If your disc dump is packed in a `.7z` or `.zip` archive, extract the `.bin` (or `.iso`) file directly into `roms\` (`.cue` is optional and `.7z` archives cannot be read directly). On launch the game builds `commentary\wcwmayhem.pak` natively in seconds. Without it, WCW arenas automatically fall back to your installed commentators (JR & King by default).

---

## Hell in a Cell -- How to Play & Controls

Hell in a Cell is playable in **every arena** (WWE '12/'13 arenas use the full-size Cell; stock No Mercy & AKI arenas use an arena-proportioned Cell; visual mesh style can be set in **F2 > GAME SETTINGS > HIAC CELL STYLE**).

- **Break Out of the Cell (Door & Front Announce-Table Walls):**
  There are **3 breakable sections**: the **ramp-facing Cell Door** and both the **left and right front wall partitions** in front of the announce tables.
  1. **Irish Whip** (`A` then `C-Down`) your opponent into the Cell Door or either front wall partition so they slump **groggy** against the steel.
  2. **Standard Crash-Through:** Hit them with any **strong strike** (hold `B`, running strike, or strong weapon strike) while groggy to blast them straight through the door or wall.
  3. **Special Cell Wall Break Finisher:** With your **SPECIAL** meter full, stand near your wall-groggy opponent and press **SPECIAL** (right stick / `R3`) -- no grapple required -- to trigger the cinematic **Cell Wall Break** straight through the door or wall.
- **Climb Up & Down the Cell:**
  - Outside the Cell, push toward a Cell wall and press **C-Up** to climb up onto the roof.
  - On the roof, hold **C-Up** at any clear roof edge to climb back down to ringside.
- **Break Through the Roof:**
  - Land **3 strong grapple slams/throws** on a center roof panel to weaken and shatter it -- or hit any **SPECIAL / Finisher** on an intact panel to smash straight through to the ring mat immediately.
  - Walking or running near an open roof hole will never make you fall in by accident. Press **C-Up** at the hole rim to climb down cleanly into the ring, hold **C-Up + B** to dive through the hole, or land a slam/finisher right beside the rim to send an opponent down through it.
- **Throw an Opponent Off the Roof (Into Ringside / Announce Tables):**
  - **From a Teeter:** Irish whip an opponent into a roof edge so they teeter on the ledge, then press **A** or **B** (or strike/grapple) to throw them off the Cell.
  - **Direct Grapple Throw:** Lock a grapple near any roof edge, push toward the edge, and press **A** or **B** to launch them off the roof. Throwing them off the announce-table side sends them crashing through the table with Instant Replay.
- **Dive Off the Roof onto Ringside / Announce Tables:**
  - Stand near the roof edge facing a grounded opponent on the floor or laid out on an announce table within range and press **A** or **B** (hold **C-Up + A/B** if another wrestler is also on the roof) to dive off the Cell.
- **Camera Toggle:** **F2 > GAME SETTINGS > HIAC SPECIAL CAMS** (`ON` for cinematic angles & Instant Replays; `OFF` for straight-on gameplay camera only).

---

## Major Features & New Options (F2 Menu)

Press **F2** at any time (even mid-match) to open the in-game settings menu. Changes save to `mod_config\nomercy_arcade.json` and `mod_config\enhancements.json` when you choose **SAVE AND EXIT**.

### Graphics & Picture (`F2 > PICTURE`)
- **GRAPHICS MODE (`Enhanced` / `Classic`):** Live toggle between **Enhanced** (HDRI image-based lighting, physically based materials, contact shadows, atmospheric depth, reflections, subtle bloom, cinematic tone mapping, and temporal anti-aliasing) and **Classic** (original N64 look).
- **HD UI & SPRITES (`ON` / `OFF`):** Optional 4x upscaled HUD, menus, logos, portraits, and arena cards in Enhanced Mode (built once on first launch into `content\enhanced_sprites.pak`; yields automatically to any custom `texturepacks\`).
- **HD ARENA OVERLAYS / SMOOTH WRESTLER NORMALS / HD TEXTURE PACKS / ARENA ATMOSPHERE / SMOOTH MOTION / CRT / HDR / ASPECT RATIO** (`4:3`, `16:9`, ultrawide).

### Commentary (`F2 > COMMENTARY`)
- **DEFAULT COMMENTATORS:** Toggle **Jim Ross**, **Jerry Lawler**, **Michael Cole**, **Tony Schiavone**, and **Bobby Heenan** individually (solo, duo, 3-man booth, or none). Partner banter lines only play when both commentators are active.
- **COMMENTATORS BY ARENA:** Customize the announce booth for any individual arena across No Mercy and every imported game (synced with `arena.json`). Defaults:
  - No Mercy, WrestleMania 2000, VPW64, VPW2 & WWE '13 Attitude Era arenas -> **JR & King**
  - WWE '12 & WWE '13 Modern arenas -> **Michael Cole & King**
  - WCW/nWo Revenge, WCW vs. nWo: World Tour & WWE '12 WCW arenas -> **Tony Schiavone & Bobby Heenan** *(falls back to JR & King if `wcwmayhem.pak` is not installed)*
  - Custom arenas default to **JR & King** and can be customized via `"commentators"` in their `arena.json`.
- **ANNOUNCERS AT THE TABLE:** Dynamically renders JR, King, or Michael Cole at the announce booth to match your active commentators (no booth on WCW arenas).

### Game Settings (`F2 > GAME SETTINGS`)
- **FULL ENTRANCES:** Walk all the way from the stage curtain down the ramp and into the ring (supports optional per-wrestler `pre_entrance.mp4` intros).
- **ALWAYS SPECIAL (`OFF` / `PLAYERS ONLY` / `ALL`):** Keep Special meters full throughout the match.
- **CAMERA ANGLE (`CLASSIC` / `HARD CAM`) & OUTSIDE FOCUS CAMERA:** Switch between classic No Mercy camera and broadcast Hard Cam, plus dedicated focus when fighting on the ramp or in the crowd.
- **HIAC CELL STYLE (`AUTO` / `CLASSIC NM` / `WWE '13`) & HIAC SPECIAL CAMS (`ON` / `OFF`).**
- **3D STADIUM CROWD & ARENA OPTIONS (when WWE '13 is installed):** Fill ringside, the tiered lower/upper stadium bowl, and VIP luxury boxes with a living **3D stadium crowd** -- randomized every match with **60 distinct AKI / No Mercy CAW-part fan archetypes** (built natively from your No Mercy ROM with varied faces, hair, hats, shirts, accessories, Attitude Era merch, shader color variations, desynced animations, and **108 era-filtered crowd signs** that react to big moves and track the action in real time) or original **WWE '13 3D spectators**. Configure **STOCK NM ARENAS** (`CLASSIC NM` / `3D STADIUM`), **WWE '12/'13 ARENAS** (`3D STADIUM` / `CLASSIC NM`), **3D CROWD MODELS** (`WWE '13` / `AKI STYLE`), **3D STADIUM STANDS** (`2D CARDS` / `LOWER 3D` / `FULL 3D`), and **MODERN WWE ARENAS** (`ON` / `OFF`).
- **WEAPONS (`F2 > GAME SETTINGS > WEAPONS`):** Toggle individual weapons or whole game categories across WWF No Mercy, Alt Meshes, WCW/nWo Revenge, WrestleMania 2000, and Mod Packs.
- **PACK SELECT / MERGE SAME WRESTLERS / SMACKDOWN MALL SHOP / UNLOCK EVERYTHING / GAME SPEED / FAST GET UP / GAME MODE** (`Regular` or optional `Arcade Mode`).

### Targeting (`F2 > TARGETING`)
- **3D TARGET TRIANGLE**, **TRIANGLE TRANSPARENCY**, **TRIANGLE MATCH SCOPE** (`1v1+` / `3+` / `6+` / `10+`), **MULTIPLAYER STYLE** (distinct P1-P4 shapes & colors), **HOLD FOCUS AIM PAD** (hold `C-Right` to glide a 3D target reticle freely), and **FOCUS CYCLE TARGETS** (`ALL` / `NEAREST 4`).

### Sound & Feel (`F2 > SOUND & FEEL`)
- **48 KHZ HI-FI AUDIO** (64-voice host mixer), **SPATIAL STEREO SFX** (camera-relative panning), **CUSTOM HD SFX** (optional WWE '13 bell & mat slam SFX; `OFF` keeps stock No Mercy SFX), **MAIN VOLUME**, **RUMBLE STRENGTH**, and **STICK DEAD ZONE**.

### Modes, Roster & Customization
- **Career Mode (`Single Play > Career Mode`):** Multi-slot saves (`+ NEW CAREER MODE` & `Delete Career Mode`), full 3D backstage/ring/stage cutscenes, authentic broadcast show openings (pyro, camera sweeps, Attitude/WCW themes), WWF 48-week calendar, and an abridged **20-week WCW Career Mode** (Monday Nitro + Souled Out, SuperBrawl, Bash at the Beach, Halloween Havoc, and Starrcade).
- **In-Crowd Fighting & Dual Announce Tables:** Irish whip opponents over the barricade (or vault/climb over) to brawl in the crowd on 3D stadium arenas; climb onto either announce table and leap between them.
- **Royal Rumble:** Up to 32 wrestlers in the ring (8-meter widescreen HUD), live **FINAL FOUR / FINAL THREE / FINAL TWO** counter, human-only Random selection, and elimination walk-outs.
- **Survivor Series (`Multi Play > Survivor Series`):** 2v2 up to 8v8 elimination tag matches with team selection, nearest-teammate tagging, and automatic teammate takeover upon elimination.
- **Favorites & Custom Groups:** Press **Z** on **Superstar Select** or **Arena Select** to pin favorites to Slot 1 (`FAVORITES`), and organize custom roster packs in **Commissioner > Roster Groups**.
- **Custom Media & Mods:** Drop `theme.mp3`, `titantron.mp4`, or `pre_entrance.mp4` into any wrestler folder; install texture packs in `texturepacks\`; see `docs/FEATURES_REFERENCE.md` for custom entrance/VS/menu name art, HD helper bones, and asset validation.

---

## Story Mode: Write Your Own With an AI

Custom stories are `.json` files in the `stories\` folder; they appear on Story Mode's **Custom Story** row (supports live 3D backstage Titantron promos, >4-actor cutscenes, branches, choices, variables, and mid-match triggers). An AI chat can write one for you:

1. Start the game once. It writes `stories\AI_STORY_PROMPT.md` with **your own roster**: every wrestler folder you have
   (the built-ins as you edited them, the imported ones, your own -- not the hidden ones), each by the string ID a story
   names him by, with his voice. It is updated when your roster changes; if you edited it, your text is preserved beside
   it as `stories\AI_STORY_PROMPT.edited.md` (`edited2`, `3` ... never overwritten).
2. Paste it into an AI chat, describe your story under **MY STORY** at its end, and send it.
3. Save the resulting JSON as a file in `stories\` (for example `stories\my_feud.json`) and open **Custom Story**.
   A story with a syntax error shows as `ERROR: <file>`: select it to see why.

`stories\README.md` has the complete story format; `wrestlers\README.txt` explains how to give custom wrestlers a `"voice"`.

---

## Controls

- **Gamepads** (Xbox, PlayStation and most others; ~2,000 recognized automatically) and **keyboard** for Player 1.
  Swap controllers in **F2 > CONTROLS > SWAP CONTROLLERS 1/2**.
- **Default gamepad layout:** move with d-pad or left stick; `A` = A, `X` = B, left-stick click = Z, `LT` / `RT` = L / R,
  `Y` / `B` = C-up / C-down, `LB` / `RB` = C-left / C-right, **right stick** = N64 analog stick (taunts & specials),
  **R3** (right-stick click) = SPECIAL (one-button taunt or finisher in a tie-up), `START` = Start.
- **Remap anything:** **F2 > CONTROLS > KEYBOARD MANUAL MAPPING**, **DEFAULT MAPPING (ALL PLAYERS)**, **P1 .. P4 MANUAL MAPPING**,
  or **P1 .. P4 MAPPING WIZARD** (saves to `controls_n64.json` / `controller_map.txt`).
- **Control mode:** `N64` (default) or `6-BUTTON` (arcade cabinet layout) in **F2 > CONTROLS > CONTROL MODE**.
- **F2 > INPUT TEST** shows every control live as you press it.

---

## Updating

Download the new zip from **Releases**, unzip it over your existing folder, and replace all files: your saves, settings,
controls, wrestler/arena folders, custom stories, and edited files are preserved (the zip never includes them), and the next
start automatically rebuilds only what changed. If a default file you edited (`select_pages.json`, sample stories) has a
new version, your copy stays intact and the new default is placed beside it as `<name>.new`.

---

## Reporting a Problem

Open an issue on the **Issues** page and choose **Bug report** (or **Feature request**). Include your version and the ROMs
in your `roms\` folder -- **never upload ROMs or game files**. If the game crashes, it writes a local report and minidump
to `crash_reports\` (never uploaded automatically); inspect reports before sharing publicly, as local paths or hardware
info may appear in crash logs. See `CONTRIBUTING.md`.

---

## Building From Source

The source builds on Windows with the project's toolchain (Python 3.10, llvm-mingw, zig, CMake, Ninja; `toolchain\env.ps1`)
and PowerShell:

```powershell
.\build_mod.ps1                          # the mod  -> mod\build\mod_six\nomercy_arcade.nrm
.\build_exe.ps1                          # the exe  -> exe\build\Ultimate No Mercy.exe
.\tools\release\make_package.ps1         # the release folder and zip (docs\RELEASE.md)
```

**A fresh clone does not build on its own yet.** Besides the toolchain, the build reads files made from the ROMs that are
never published (`RecompiledFuncs`, RSP audio code, six-man ROM, and mod game-data headers). See `PUBLISHING.md` and
`docs/DEVELOPING.md`.

## Repository Layout

| Folder | What |
|---|---|
| `exe/` | PC program: `WWFNoMercyRecomp/` (native C++ overrides, first-start builder, ROM importer, commentary, graphics) |
| `mod/` | Ultimate No Mercy mod (`src/`, `gen/`, `stories/`, folder templates) |
| `six-engine/` | Six-man engine work |
| `tools/` | Converter (`lift/`), importers (`handlers/`, `romimport/`), Roster Studio (`roster_studio/`), first-start & release tools |
| `qa/` | Automated in-game QA scenarios and tools (`qa.ps1`) |
| `libs/` | AkiMods and N64Recomp (under their own licences) |
| `docs/` | Developer guide, feature reference (`FEATURES_REFERENCE.md`), arena customization, importing, releasing |
| `release/` | Player READMEs shipped inside the release zip |

## Licence

**GNU General Public License version 3** -- `LICENSE` (SPDX: `GPL-3.0-only`). Third-party libraries keep their own
licences in their folders: FFmpeg (LGPL 2.1+), SDL2 (zlib), libogg / libvorbis (BSD), zstd (BSD), CORE-MATH and musl
(MIT), vgmstream (ISC-style), Pillow's median cut (MIT-CMU), fonts (SIL OFL 1.1), controller database, m2c (GPL-3.0),
and other libraries under `exe/WWFNoMercyRecomp/lib/`, `exe/WWFNoMercyRecomp/third_party/`, `libs/`, and
`tools/lift/third_party/`.

WWF No Mercy and all other referenced games are the property of their respective rights holders; nothing from them is
included in this repository or its releases.

## Credits

- [WWF No Mercy: Recompiled](https://github.com/jessetbh/WWFNoMercyRecomp) and the AKI recompilation family by jessetbh,
  and [AkiMods](libs/AkiMods/README.md).
- [N64Recomp](https://github.com/N64Recomp/N64Recomp), [N64ModernRuntime](https://github.com/N64Recomp/N64ModernRuntime),
  and [plume](https://github.com/rt64/plume) (Wiseguy, DarioSamo and contributors).
- Frame interpolation by Gadge64.
- N64 SDK audio tools reconstructed by the [Super Mario 64 decompilation](https://github.com/n64decomp/sm64) (CC0): `CREDITS.md`.
- [m2c](https://github.com/matt-kempster/m2c).
- Thanks to the makers of the mods the game can read: **No Mercy Plus V3** and **WCW/nWo Revenge Redux** by
  Retro Randy Price. This project does **not** include anything from these mods -- their content appears only when you
  place your own copies in `roms\`. Please support the original mods.
