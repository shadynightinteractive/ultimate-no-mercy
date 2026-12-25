Ultimate No Mercy 0.88.1 -- Native PC Port & Ultimate No Mercy Mod for WWF No Mercy (N64)
==========================================================================================

READ THIS FIRST: what this download is
--------------------------------------
This download contains NO game data: no ROM, no graphics, sound, models or other files from
any game. You must own WWF No Mercy and supply your own ROM of the USA Rev 1 release.

In it: the program (Ultimate No Mercy.exe and its DLLs), the Ultimate No Mercy mod without
its game-data tables (firstrun\: the first start fills them from your ROM), the AkiMods, the
program's own fonts and icons, sample custom stories, the Superstar Select's page list
(select_pages.json), the templates for your own wrestlers and arenas (wrestlers\_example,
arenas\_example), and these READMEs and licences.

THE FIRST START BUILDS EVERYTHING FROM YOUR ROMS
-----------------------------------------------
The mod's game-data tables, content packs ("content" folder), wrestler & arena folders,
optional 4x HD UI & sprites pack, and (if WWE '13 is installed) 3D arenas and commentary are
built natively from YOUR ROMs on your PC on first start. A status window shows progress (about
1 to 2 minutes with every ROM). Nothing is downloaded and nothing leaves your PC. Later starts
only rebuild when you add a new ROM (or create an empty content\reimport.txt).

Getting started
---------------
1. Unzip this folder anywhere you can write to (not Program Files): everything the game
   writes -- saves, settings, logs -- stays in this folder (portable.txt).
2. Put your WWF No Mercy (USA) (Rev 1) ROM in the "roms" folder (a .z64, .n64 or .v64 file --
   not zipped; SHA-1 of .z64: 91CEE3D096F4A76644D8B35B9AEAD6448909ABD1). The original USA
   release (Rev 0, "v1.0") is not accepted as the main ROM (it is only No Mercy Plus V3's base).
   See roms\README.txt.
3. Add any optional ROMs or Wii disc images you own into "roms" (see below and roms\README.txt).
4. Double-click "Ultimate No Mercy.exe". It launches straight into Regular Mode (No Mercy's
   original title, menus and modes, with all mod features active). Keep your optional ROMs in
   roms\: removing a ROM leaves it out on the next start (existing wrestler folders stay).
   - Windows SmartScreen warning: click "More info" > "Run anyway".
   - Upgrading from an older install: unzip over your old folder and replace all files (your
     saves, settings, controls, wrestler folders and custom stories are preserved). If an old
     "NoMercy Arcade.exe" is still present, delete that old exe and run "Ultimate No Mercy.exe".
5. Press F2 at any time for the in-game settings menu (graphics, commentary, controls, weapons,
   targeting, camera, quit). Press F11 or Alt+Enter for fullscreen. "ARCADE README.txt" explains
   the optional Arcade Mode (coins: 5/6, start: 1/2).

Optional: more Superstars, arenas, weapons & titles from other AKI games
------------------------------------------------------------------------
Place your own copies of any of these in the "roms" folder (recognized by content, not name):
  - WCW/nWo Revenge (USA): wrestlers, moves, taunts, arenas, 7 synthesized BGM tracks,
    6 WCW weapons, and 6 WCW championships (with 3D waist belts & WCW title match overlays).
  - WWF WrestleMania 2000 (USA): wrestlers, moves, taunts, arenas, and 12 imported weapons.
  - WCW vs. nWo: World Tour (USA): wrestlers, moves, taunts, arenas, and WCW championships
    (fallback when Revenge is not present).
  - Virtual Pro Wrestling 64 (Japan): wrestlers, moves, taunts, arenas, and VPW championships.
  - Virtual Pro Wrestling 2 (Japan): wrestlers, moves, taunts, arenas (with Dome Road
    hanamichi entrances), and 7 VPW championships (with 3D waist belts & VPW title overlays).
  - WWF No Mercy (USA) v1.0 + "No Mercy Plus V3.xdelta": No Mercy Plus V3 Superstars,
    entrance themes and videos.
  - WCW/nWo Revenge Redux patch (release .zip or .xdelta, with Revenge): Redux entrance themes.

Every Superstar gets a folder under "wrestlers" (wrestlers\README.txt): drop a theme.mp3,
titantron.mp4, or pre_entrance.mp4 into any wrestler's folder and they will use it. Your own
folders and edits are never overwritten. Put an empty content\reimport.txt to force a re-import.

Optional: WWE '13, WWE '12 & WCW Commentary
-------------------------------------------
- WWE '13 (USA) (Wii): Put your disc image in roms\ as an .rvz file (in Dolphin: right-click
  the game > Convert File... > RVZ, Zstandard). On first launch the game natively builds:
    * Jim Ross, Jerry Lawler & Michael Cole commentary (commentary\wwe13.pak, built in the
      background; see commentary\wwe13_import_report.txt)
    * 3D stadium arenas (Attitude Era arenas + optional Modern arenas toggle in F2)
    * 3D stadium crowd & 108 era-filtered crowd signs
    * Hell in a Cell steel mesh, Attitude Era show opening themes, optional HD bell/mat SFX
    * Optional per-wrestler Titantron/themes under wrestlers\...\<wrestler>\wwe13\ (copy up
      into the wrestler's folder if you want to use them)
  Plain encrypted .iso / .wbfs files work only if you also place your Wii key file in roms\
  (BootMii keys.bin or common-key.bin); otherwise convert to RVZ first. No key is shipped.
- WWE '12 (USA) (Wii): Put your disc image in roms\ as an .rvz or unencrypted .nkit.iso / .iso
  to add WWE '12's 3D arenas (including classic WCW arenas) and additional era-filtered signs.
- WCW Mayhem (USA) (PS1): Put your extracted .bin (or .iso) disc image in roms\ (if your dump
  is a .7z or .zip archive, extract the .bin/.iso file into roms\ first; the .cue file is not
  needed). On first launch the game natively builds Tony Schiavone & Bobby "The Brain" Heenan
  commentary (commentary\wcwmayhem.pak, including dynamic wrestler name-splicing) in the
  background (see commentary\wcwmayhem_import_report.txt). If no WCW Mayhem disc is present,
  WCW arenas gracefully fall back to your installed commentators (JR & King by default).
  Any custom pack you place in commentary\ (or commentary.pak beside the exe) is always kept
  and never overwritten.

Hell in a Cell -- How to Play & Controls
----------------------------------------
Playable in EVERY arena (visual mesh style configurable in F2 > GAME SETTINGS > HIAC CELL STYLE):
  - Break Out (Cell Door & Left/Right Front Walls by the Announce Tables):
      1. Irish Whip (A then C-Down) your opponent into the Cell Door or either front wall
         partition until they slump groggy against the steel.
      2. Standard Break: Hit any strong strike (hold B, running strike, or strong weapon
         strike) while they are groggy to blast them straight through.
      3. Special Cell Wall Break Finisher: With SPECIAL full, stand near your wall-groggy
         opponent and press SPECIAL (right stick / R3) -- no grapple needed -- to crash
         straight through!
  - Climb Up / Down the Cell:
      * Outside the Cell: push toward a wall and press C-Up to climb to the roof.
      * On the roof: hold C-Up at a clear edge to climb down, or press C-Up at a broken roof
        hole rim to climb down cleanly into the ring.
  - Break Through the Roof:
      * Hit 3 strong grapple slams/throws over a center roof panel to shatter it -- or hit any
        SPECIAL / Finisher on an intact panel to smash through immediately!
      * Open roof holes have safe rims (you won't fall in by walking). Hold C-Up + B at a hole
        rim to dive through into the ring, or slam an opponent right next to the rim.
  - Throw Off the Roof (Into Ringside / Announce Tables):
      * Irish whip an opponent into a roof edge so they teeter, then press A or B (or strike/
        grapple) to launch them off the Cell; OR lock a grapple near a roof edge, push toward
        the edge, and press A or B for a direct Throw Off the Cell (with table crash & replay).
  - Dive Off the Roof:
      * Near a roof edge facing a grounded opponent at ringside or on an announce table within
        striking distance, press A or B (hold C-Up + A/B if someone else is also on the roof).
  - Camera Option: F2 > GAME SETTINGS > HIAC SPECIAL CAMS (OFF disables cinematic cuts/replays).

What's New in 0.88.1 (Hotfix)
-----------------------------
  - Fixed F2 > Game Settings freezing on Launch 2+ when WWE '13 is installed.
  - Fixed Superstar Select / Wrestler Pack Select soft-locking when scrolling off a row or
    pressing L/R on a single-page Select Game grid, and fixed Royal Rumble / Multi Play
    Superstar Select locking when backing out.
  - Fixed Game Mode unexpectedly reverting to Arcade (which hid Career Mode and Regular menus)
    and removed Arena Select scrolling / sound delay.
  - Fixed WWE '12 / WWE '13 stage video walls (bundled FFmpeg Bink support), first-launch
    visibility for WWE '12, WWE '13, World Tour, VPW64 and VPW2 arenas, World Tour WCW Arena
    naming & turnbuckle connectors, and No Mercy Plus imported Titantron playback.
  - Fixed Undertaker (and other remapped roster entries) playing the wrong entrance music,
    The Rock's full-entrance corner pathing, opening-bell false "busted open" commentary calls,
    and set World Tour & VPW arenas to no commentary by default.
  - Fixed Hard Cam (2K view) on WWE '12/'13 and classic stages: stays active on the ramp and
    stage, frames all active competing wrestlers across ring/ramp splits, and returns to
    traditional camera only in backstage areas.
  - Upgraded Enhanced Mode shading & blending in the Parking Lot and all backstage areas,
    fixed the Parking Lot floor square bug, Bar bottle overlay bug, and classic-arena washed-out
    crowd lighting. HD UI & Sprites now defaults to OFF (toggleable in F2 > PICTURE).

What's New in 0.88.0 (Since 0.87.0)
-----------------------------------
  - Hell in a Cell in every arena (4-partition walls, breakable door & left/right front bays,
    Special Cell Wall Break finisher, climbing, rooftop fighting, progressive roof panel breaks,
    roof-hole climb-down, Throw Off Cell into announce tables with Instant Replay, roof dives).
  - Living 3D Stadium Crowd (ringside floor, tiered lower/upper stadium bowl & VIP luxury boxes)
    randomized every match from 60 distinct AKI / No Mercy CAW-part fan archetypes (varied faces,
    hair, hats, shirts, accessories, Attitude Era merch & per-fan color variations, built natively
    from your No Mercy ROM) or original WWE '13 3D spectators, with 108 era-filtered crowd signs,
    action-following reactions, and In-Crowd Fighting across WWE '12/'13 and 3D Stock NM arenas.
  - Enhanced Graphics Mode (F2 > PICTURE > GRAPHICS MODE: Enhanced or Classic): HDRI lighting,
    PBR materials, contact shadows, atmospheric depth, reflections, tone mapping, bloom, TAA.
  - Optional 4x HD UI & Sprites (F2 > PICTURE > HD UI & SPRITES): toggleable live in Enhanced
    Mode; builds persistent content\enhanced_sprites.pak once on launch; yields to texturepacks\.
  - Full AKI N64 library support: WCW vs. nWo: World Tour, Virtual Pro Wrestling 64, and
    Virtual Pro Wrestling 2 (wrestlers, moves, taunts, arenas, 3D waist belts & title overlays)
    plus imported weapons from Revenge & WM2000 (F2 > GAME SETTINGS > WEAPONS).
  - WWE '12 & WWE '13 (Wii) 3D arenas, solid stage video-wall collisions, and Attitude Era themes.
  - Career Mode (Single Play > Career Mode): multi-slot career saves, 3D cutscenes, authentic
    broadcast show openings with pyro & themes, WWF 48-week calendar, and 20-week WCW Career
    Mode (Monday Nitro + 5 authentic WCW PPVs).
  - Full Walk-to-Ring Entrances (F2 > GAME SETTINGS > FULL ENTRANCES) & optional pre_entrance.mp4.
  - Expanded Multi-Commentator Booths (F2 > COMMENTARY): JR, King, Michael Cole, Tony Schiavone
    & Bobby Heenan; per-arena booth settings (synced with arena.json); dynamic announce-booth
    models; audited 5,728-clip / 6,890-line WWE '13 recipe & WCW Mayhem name-splicing.
  - Royal Rumble Final Four / Final Three / Final Two live counter, 8-meter widescreen HUD,
    3D Targeting Indicator & Hold-Focus Aim Pad (F2 > TARGETING), Hard Cam (F2 > GAME SETTINGS),
    Always Special, 48 kHz Hi-Fi host audio & spatial stereo SFX (F2 > SOUND & FEEL).
  - 2-Level Pack Select, Z-button Favorites on Superstar & Arena Select, Commissioner > Roster
    Groups organizer, dual announce-table climbing/leaping, and zero-stall Select prefetch.

Story mode: write your own with an AI
-------------------------------------
Custom stories are .json files in the "stories" folder: they appear on Story Mode's Custom
Story row. An AI chat can write one for you:
1. Start the game once. It writes stories\AI_STORY_PROMPT.md with YOUR roster: every
   wrestler folder you have (built-ins as edited, imported, custom -- not hidden), each by the
   ID a story names him by, with his voice. If you edited it, your text is preserved beside it
   as stories\AI_STORY_PROMPT.edited.md (edited2, 3 ... never overwritten).
2. Paste it into an AI chat, describe your story under MY STORY at its end, send it.
3. Save the JSON the AI answers with in stories\ (e.g. stories\my_feud.json) and open Custom
   Story. A story that doesn't compile shows as "ERROR: <file>": pick it to read why.
stories\README.md has the complete story format; wrestlers\README.txt explains wrestler voices.

Survivor Series
---------------
Multi Play > Survivor Series (Arcade Mode: the Versus list). Two teams, 4 on 4 by default
(2 on 2 to 8 on 8: its MATCH page or F2 > SURVIVOR SERIES), picked on Superstar Select or
drawn at random. Each fall eliminates a wrestler (pinfall, submission, DQ or 20 count-out);
when your wrestler is eliminated you take over your team's next active teammate.

Files
-----
  Ultimate No Mercy.exe       the program
  *.dll                       SDL2 and FFmpeg (FFmpeg-*.txt: licence and build)
  mods\, assets\mods\         the AkiMods; the Ultimate No Mercy mod once built on first start
  firstrun\                   first-start recipes and templates (ours, no game data)
  roms\                       your ROMs and optional Wii disc images go here (roms\README.txt)
  commentary\                 built wwe13.pak and any optional packs (e.g. wcwmayhem.pak)
  wrestlers\, arenas\         your Superstars and arenas (README.txt & _example in each)
  stories\                    custom stories (JSON); samples; README.md (with an AI)
  texturepacks\               your own hi-res texture packs (README.txt)
  select_pages.json           Superstar Select page list: yours to edit
  defaults\                   shipped defaults (don't edit -- delete your copy to reset)
  portable.txt                keeps saves, settings and logs in this folder

Updating
--------
Download the new zip from https://github.com/shadynightinteractive/ultimate-no-mercy/releases,
unzip over your existing folder, and replace all files: your settings, saves, controls,
wrestler/arena folders, stories, and edited files are kept, and the next start rebuilds only
what changed. Edited defaults (select_pages.json, sample stories) stay intact with the new
default saved beside them as <name>.new.

Reporting a problem
-------------------
Open an issue on https://github.com/shadynightinteractive/ultimate-no-mercy/issues and choose
"Bug report". Say which version you play and list the ROMs in your roms\ folder -- never
upload ROMs or game files. UltimateNoMercy.log in this folder helps too.

Credits and thanks
------------------
A big thank-you to the makers of the mods this game can read:
  - No Mercy Plus V3 -- by Retro Randy Price
  - WCW/nWo Revenge Redux -- by Retro Randy Price
Ultimate No Mercy does NOT include anything from these mods: their content appears only if you
put your own copies in roms\. Please support the original mods.

Also built on: WWF No Mercy: Recompiled and AkiMods by jessetbh; N64Recomp, N64ModernRuntime
and RT64 by Wiseguy, DarioSamo and contributors; frame interpolation by Gadge64.

Licences
--------
GNU GPL version 3 (COPYING; GPL-3.0-only): the port (based on WWF No Mercy: Recompiled,
https://github.com/jessetbh/WWFNoMercyRecomp) and the mod. FFmpeg: LGPL (FFmpeg-LICENSE.txt,
FFmpeg-dav1d-LICENSE.txt, FFmpeg-BUILD.txt). SDL2: zlib (SDL2_LICENSE.txt). Controller
database: gamecontrollerdb_LICENSE.txt. Fonts (SIL OFL 1.1): assets\Inter_OFL.txt,
assets\NotoEmoji_OFL.txt, assets\promptfont\LICENSE.txt. Other libraries: libogg, libvorbis,
zstd, CORE-MATH, musl, vgmstream, Pillow (their *_LICENSE.txt).
This project is not affiliated with or endorsed by Nintendo, THQ, WWE, WCW or AKI.
