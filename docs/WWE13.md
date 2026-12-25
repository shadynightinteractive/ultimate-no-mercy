# WWE '13 (Wii) as a source of better visuals: feasibility (research, 2026-11-28)

Branch `wwe13`. This is research, not a feature. The five things looked at:

- better textures;
- better arenas, and new arenas;
- a better audience;
- automatic Titantron videos;
- full entrances.

Everything below was measured on the player's own WWE '13 (USA) Wii disc image (game id S3XE78, RVZ). It was read in
place with the game's own disc reader (`src/main/commentary/packbuild/wii_disc.*`, through its `wii_disc_test` CLI).
Samples were extracted only to the developer's private scratch folder. Nothing from the disc is in this repository.

The research tools are in `tools/wwe13/`. Both are developer-only and need Python 3, plus Pillow for PNGs:

- `ypac.py`: EPAC / EPK8 / PACH / BPE;
- `tpl.py`: texture lists and TPL.

## The posture (as for commentary)

- **No asset ever ships.** What ships is a recipe: disc file names, IDs, and a mapping from WWE '13 IDs to our
  wrestlers and arenas.
- **The game builds everything on the player's PC.** It builds from the player's own disc, once, at first start, in the
  background. It records this in `content\firstrun.json` and never overwrites a player's own files. This is the
  commentary builder's pattern (`tools/commentary/README.md`), and its disc reader already handles RVZ / WIA, an
  extracted folder, and an encrypted ISO / WBFS with the player's own key file.
- **The readers are our own code, or are LGPL.**
  - Our own code, written from public descriptions or measured here: EPAC, PACH, BPE (Gage's algorithm) and TPL.
  - LGPL: FFmpeg's Bink decoder.

## What is on the disc (461 files, 4.06 GB)

| where | what | measured |
|---|---|---|
| `movies/titantron/NNN.bik` (164 files) | Titantron videos, named by WWE '13 wrestler ID (`100.bik` = The Rock) | **Bink 1, revision `i`, 224 x 192, 29.97 fps, no audio**, ~28 s each (~5.6 MB) |
| `pac/ch/chNNN.pac` (about 90) | one wrestler each: model, textures, face animation, collision ("JUDE") data, per attire | EPK8 > PACH > BPE parts |
| `pac/bg/bg.pac` (33 MB) | every arena | 63 stages + 30 lighting sets + effects |
| `pac/audience.pac` | fan signs (480, by wrestler) + crowd control tables | 64 x 32 CMPR signs |
| `pac/evt/Entrance00-08.pac` | per wrestler: `EVP` (entrance program) + `EVT` (its motions) | EVT/100 = 108 YANM motions |
| `pac/evt/evtobj.pac`, `pac/prtcls.pac` | entrance props (235 + 91), particles / pyro (249) | EPAC groups |
| `pac/m.pac`, `pac/mRR.pac` (139 + 134 MB) | move / match motions | not opened yet |
| `pac/string.pac` | the game's text (names, arena names) | 9,108 strings in SDB tables |
| `sound/Music.pck`, `sound/Entrance.pck`, `sound/Crowd.pck` | themes, entrance SFX, crowd audio | Wwise packages (commentary's reader already decodes these) |

### Containers (measured; see `tools/wwe13/ypac.py`)

**EPAC / EPK8.** Header:

- magic;
- u32 directory bytes;
- u32;
- u32 `7`.

At 0x800 are groups. Each group header is a 4-character tag, then a u16 giving the records' size in words, then u16,
then u32 0. The records are:

- EPAC: name[4], u32 offset / 0x800, u32 size / 0x100;
- EPK8: name[8], the same two fields.

Data starts at 0x4000. This is the same family that the WWE 2K modding tools list (EPAC, EPK8, PACH; see Sources).

**PACH.** Magic, u32 n, then n records of (u32 id, u32 offset, u32 size), with the data after the table.

**BPE.** Header: `BPE `, u32 0x100, u32 packed, u32 unpacked. The body is Philip Gage's byte-pair encoding (1994), with
one change: each block's u16 length is **little-endian**. This was verified on whole parts: 115 blocks giving exactly the
stated unpacked size.

**DUMY > YOBJ.** Models are Yuke's YOBJ, big-endian here, inside a 0x18-byte `DUMY` wrapper. The header gives 7 tables.
For The Rock (`ch100`, attire `00010002`), with a model of 122 KB unpacked:

- **106 bones**, 3ds Max Biped names. Body: `Bip Pelvis`, `Bip L UpperArm`, all ten fingers. Face: `mayu` (brows),
  `kuchi` (mouth), `hoho` (cheeks), `mabuta` (eyelids). There are also twist and helper bones (`_x`, `_m`).
- 13 materials with GX TEV settings.
- 6 meshes.

The vertex and index encoding is **not decoded yet**. It is not a plain GX display list. This is the main open research
item.

**Textures.** Each wrestler or stage has a named list. The list header is:

- u32 count;
- u32 0x100;
- u32 0;
- u32 0x10.

Then come records of name[16], `tpl\0`, u32 size and u32 offset. Each record is a **standard Nintendo TPL** (magic
`00 20 AF 30`), which is publicly documented. `tpl.py` decodes I4, I8, IA4, IA8, RGB565, RGB5A3, RGBA8 and CMPR.

### Measured content

- **Wrestler.** The Rock has one **512 x 512 CMPR atlas** (`color`), 128 x 256 `trans` (C8) and blood maps.
  - For comparison, No Mercy's parts are 32 x 32 to 64 x 64, 4/8-bit.
  - The atlas decodes cleanly: face, body, tattoos, gear.
- **Arenas.** 4,735 textures over all stages, mostly 64 x 64 CMPR, with up to 256 x 128 for Titantron art.
  - That is about 0.5 Mtexels per arena.
  - One stage (`STG/0000`, SmackDown) has about 90 YOBJ parts, named by role:
    - ground and seats;
    - ring: `ar_mat`, ropes with bones `ar_rope`, posts `ar_post`, turnbuckles `ar_tb`, aprons `ar_epron`;
    - barricade `ar_fence`, steps `ar_sak`;
    - stands `Sta_Seat2F/3F`, VIP boxes;
    - trusses, lights, ramp `slo_*`;
    - video screens `Titantron_movie` / `Arena_movie` / `header_wall_movi`, which are meshes the Bink videos are mapped
      onto.
  - It also has text configs, with Shift-JIS comments.
- **Arena names (string.pac).** The disc has the Attitude Era arenas of No Mercy's own period:
  - Raw '98, SmackDown 1999, Sunday Night Heat;
  - Royal Rumble '98 / '99, WrestleMania XIV / XV;
  - SummerSlam '97 / '98, Survivor Series '97 / '98;
  - King of the Ring '98, Over the Edge '98, Judgment Day '98, Unforgiven '98, Breakdown '98, Rock Bottom '98;
  - Badd Blood '97, One Night Only '97.

  The bg.pac IDs (`0000`-`0080`, `CAGE`, `CELL`, `LADR` ...) still have to be matched to these names.
- **Crowd.** Each stage has a **skinned low-poly 3D crowd person** (part 20000):
  - bones `atama` / `koshi` / `momo` / `sune` / `kote` ...;
  - a sign board;
  - 6 body textures x 3 variants (`aud3d_0Na/b/c`, 64 x 32);
  - plus a flat far crowd (`fleet_2d_audi`, 128 x 32).

  Fan signs are in `audience.pac`.
- **Entrances.** `EVP/<id>` is a program (`FOP0`, the wrestler's internal name, e.g. `The_Rock`). `EVT/<id>` holds that
  entrance's motions: 108 `YANM` plus `YAT2` blocks for The Rock. IDs are the same as the models' and Titantrons'.
- **IDs and names.** The `EVP` header names each ID; 1,225 entrance programs list every name. The No Mercy wrestlers with
  a WWE '13 model, Titantron and entrance (a draft for the recipe, by name):

  | No Mercy wrestler | WWE '13 IDs |
  |---|---|
  | The Rock | 100; Attitude Era 344 |
  | Stone Cold | 101 |
  | Triple H | 102; HHH 345; Attitude Era 358 |
  | Undertaker | 103 |
  | Chris Jericho | 104; classic 347 |
  | Kane | 107; Attitude Era 348 |
  | Edge | 110; Attitude Era 349 |
  | Vince McMahon | 115 |
  | Bradshaw | 124 |
  | Big Show | 125; Attitude Era 351 |
  | Shawn Michaels | 145 |
  | Stephanie McMahon | 147 |
  | Shane McMahon | 152 |
  | Mark Henry | 179 |
  | British Bulldog | 212 |
  | Big Boss Man | 238 |
  | Cactus Jack | 245 |
  | Mankind | 246 |
  | Dude Love | 247 |
  | Christian | 276; 350 |
  | Trish Stratus | 302 |
  | Lita | 305 |
  | Ken Shamrock | 311 |
  | Road Dogg | 312 |
  | Billy Gunn | 313 |
  | X-Pac | 314 |
  | Faarooq | 315 |
  | Godfather | 316 |
  | Vader | 337 |
  | Booker T | 338 |
  | Kevin Nash | 335 |
  | Hawk | 332 |
  | Animal | 333 |
  | Mike Tyson | 310 |

  Kurt Angle, the Hardys and others have an entrance program but no model on the disc.

## The five items

### 4. Automatic Titantron videos: low difficulty (do first)

- **On the disc.** Per-wrestler `movies/titantron/<id>.bik`: Bink 1 revision `i`, **224 x 192**, about 28 s, silent.
- **Decoding.** FFmpeg's `binkvideo` decodes them; this was checked with a stock FFmpeg on two files. The game's own FFmpeg
  8.1.3 is built with `--disable-everything` and lacks it. To add it, put `--enable-demuxer=bink --enable-decoder=bink` in
  `tools/ffmpeg_build/build_ffmpeg.sh`, `.ps1` and `build_ffmpeg_linux.sh` (LGPL, as now). Bink audio isn't needed.
- **In the game.** The media player already plays any `titantron.*` in a wrestler folder (`arcade_media.cpp names_in`), so
  `titantron.bik` plays as soon as FFmpeg can decode it. The video is silent, so the theme plays, as the media rules want.
- **The pipeline.** At first start, a recipe (`assets/wwe13/titantron.json`: WWE '13 ID -> our wrestler ID) is read. Each
  `.bik` is copied byte for byte into that wrestler's folder as `titantron.bik`, unless the folder already has a
  `titantron.*` or `video.*`. The step is recorded in `firstrun.json`, and the report lists what was placed. No encoder is
  needed. "Every wrestler a folder" (the next release) gives the stock men folders to put it in.
- **Risks.**
  - Low resolution: it is sharper than the N64 screen but softer than a player's own MP4.
  - The 224 x 192 frame is anamorphic: draw it filling the screen, as WWE '13 does.
  - The mapping is hand-made (names), about 35 wrestlers.
- **Time.** 2-4 days, including the FFmpeg rebuild and QA.

### 1. Better textures: the realistic route is WWE '13 models, not textures

WWE '13 textures cannot be put on No Mercy's models as they are:

- one 512 x 512 atlas per wrestler, laid out for a different mesh;
- No Mercy uses many small per-part pictures with their own UVs.

Two routes:

- **a. Bake onto No Mercy's UVs: research-risk, 2-4 weeks, quality uncertain.** For each No Mercy texel, cast onto the
  aligned WWE '13 mesh and sample its atlas. Then deliver through the existing texture-pack path
  (`arcade_texpacks_apply`). This needs the YOBJ mesh anyway, the bodies must line up (they don't: the 2K15 trial showed
  how far apart the shapes are), and faces would smear. It is not recommended except perhaps for faces.
- **b. WWE '13 models as full-detail men: high difficulty, 3-6 weeks.** This is the "Austin trial" path, which is still
  in the code: `mod/src/hd.c` (the folder `hd.bin` / `hd.json` / `pictures.pak`), `arcade_hd.cpp`, the native renderer's
  folder pictures.
  - Better than the 2K15 OBJ rips: the YOBJ has **its own skin weights and a real Biped skeleton**.
  - The 106 bones map onto No Mercy's 28 parts: pelvis, spine, neck, head, arms, legs, hands. Fingers already follow the
    game's hand poses.
  - Hits and grabs stay No Mercy's (hd.c only moves the drawing).
  - Work:
    - decode YOBJ geometry (the open item);
    - write an `hd.json` / `hd.bin` builder in the game (first start, per matched wrestler);
    - set the rest pose from the bind pose;
    - fix proportions against No Mercy's animations (the 2K15 trial needed several rounds of checks).
  - Fit as an opt-in **variant**, e.g. "The Rock (WWE '13)", following the roster rules (named variants), so stock looks
    are never replaced unasked.
  - Perf: the native renderer draws 45 k-triangle men cheaply (native_test measured 32 men at 980 fps). Wii models are
    smaller still (122 KB of model data).

### 2. Better and new arenas: high difficulty, the first arena 4-8 weeks, then about a week each

- **Data.** Every arena is a set of YOBJ static parts with roles in their names, plus:
  - TPL lists;
  - a lighting set (`STGL`);
  - text configs;
  - video-screen meshes (the Titantron videos map straight onto them).
- **Rendering.** The port's renderer is now native (`arcade_view*.cpp`: the N64 renderer isn't started by default; the
  game's lists are read as data). A WWE '13 arena would be an extra world-space layer in that renderer. It would draw with
  the frame's own camera, while the arena's No Mercy stage set and crowd are hidden.
  - Keep **No Mercy's ring**, at least at first: its ropes move with the game, and collision, rope bounces and the
    camera's framing are built for it. Later, WWE '13 ring art can be laid over it, scaled so the posts match.
  - Scale and place the arena so its ring centre and aisle match No Mercy's. The entrance walk and the Rumble entry
    points follow No Mercy's aisle.
  - Collision: keep the arena's floor zones (`arena_ring.c` zones), set to the WWE '13 barricade's outline.
  - Materials: GX TEV setups. Most are texture x vertex colour, with alpha test or blend, so a small shader set should
    cover them. The lights come from `STGL`.
- **New arenas.** The same pipeline per stage. The Attitude Era ones are the obvious set: about 18 arenas of No Mercy's
  own period. Each new arena is a folder the builder writes (`arenas\<name>\`) plus our alignment numbers in the recipe.
- **Risks.**
  - YOBJ geometry decode (research).
  - Alignment of each arena with No Mercy's aisle and stage close-up.
  - The entrance close-up scene (`arena_entrance.c`) must be replaced or blended for each arena.
  - Matching bg IDs to names.

### 3. Better audience: medium-high difficulty, 2-4 weeks, on top of the arenas

- **WWE '13's crowd:**
  - **instanced skinned low-poly people**: one model per stage, with 6 x 3 textures;
  - signs from `audience.pac`, chosen by wrestler, which suits No Mercy's matches;
  - a flat crowd far away.
- **No Mercy's crowd** is flat animated sprites in the arena lists.
- **Replacing it** means drawing WWE '13's crowd natively at the stage's seat areas and hiding the N64 sprites. Still to
  find:
  - the placement and cheer animations: probably the stage's text configs and the YANMs in `m*.pac` / misc;
  - how cheering follows the match. No Mercy's crowd excitement can drive it.
- **Risks.** The animation data hasn't been located yet. Without it, a static crowd would look worse than No Mercy's
  animated sprites. This item depends on item 2 (it needs the stands).

### 5. Full entrance animations: research-risk, 2-3 months

- **On the disc, per wrestler:** an `EVP` program, which holds the timing, camera cuts, effects and props, plus `EVT`
  motions (108 YANM for The Rock). Also:
  - props: `evtobj.pac`;
  - pyro and particles: `prtcls.pac`;
  - entrance SFX: `Entrance.pck`;
  - themes: `Music.pck` (Wwise: our commentary code already decodes it).
- **Retargeting onto No Mercy's skeletons.** Possible in principle for body rotations: Biped to No Mercy's 28 parts. But
  the motions are authored with WWE '13's proportions, its stage, ramp and cameras, and finger and face animation. On No
  Mercy's models, feet would slide and props would float.
- **The realistic route** needs the WWE '13 model (item 1b) and arena (item 2): play the entrance as a native cutscene
  with the YANM, the EVP's cameras and the pyro. Hand back to No Mercy's own walk or ring entry at the end, as our
  entrance player already hands over between its steps.
- **A smaller first step:** retarget only the stage pose into No Mercy's close-up.
- **Risks.**
  - YANM and the EVP script are undocumented: research.
  - Pyro and particle formats.
  - Syncing with the theme.
- **A low-difficulty extra** (2-4 days, not asked): **automatic themes** from `Music.pck` into `theme.ogg`, through the
  existing Wwise decoder, for wrestlers without a theme of their own.

## Recommended order and first milestone

1. **Milestone 1 (on screen in days): Titantron videos from the disc.**
   - Add Bink to the game's FFmpeg build.
   - Write the recipe mapping.
   - Add the first-start step that copies `titantron.bik` into matched folders.
   - Show: The Rock's own WWE '13 video on the Titantron in a match.
2. **YOBJ geometry decode** (the shared blocker for items 1b, 2, 3 and 5). Write a developer viewer that exports a stage
   part and a wrestler to OBJ, with textures from `tpl.py`. The first visual target is The Rock's model in the viewer.
3. **One Attitude Era arena drawn natively** around No Mercy's ring (e.g. Raw '98 or WrestleMania XV), with its video
   screens playing the Titantron videos.
4. WWE '13 models as opt-in wrestler variants (hd path).
5. The crowd, with the arena work.
6. Entrances as cutscenes (themes earlier, as a small extra).

## Milestone 1 (built, 2026-11-28): Titantron videos and themes from the disc

Decided (2026-11-28):

- titantron.bik and an entrance theme for each matched built-in wrestler;
- nothing is ever replaced;
- made once, recorded in content\firstrun.json;
- the recipe is all that ships.

Decided (2026-11-30): **options, never used automatically.** WWE '13's Titantrons and themes don't always fit the
wrestler's era, so the game never assigns them:

- They go into a `wwe13` folder inside the wrestler's folder: `wrestlers\...\the_rock\wwe13\titantron.bik` and
  `theme.ogg`.
- The game plays media only from a wrestler folder's top level (`arcade_media.cpp names_in`; a sub-folder is never read as
  media), so these play only after the player moves or copies one up into the wrestler's folder.
- A selector comes later.

**How to use one:** move or copy `titantron.bik` and/or `theme.ogg` from `<wrestler>\wwe13\` up into `<wrestler>\`. A
theme or video file of the player's own already there is played first, so take it out.

### What the game does

At a start, right after the first-start builder (which writes the built-in wrestlers' folders) and before the media player
lists the folders, `src/main/wwe13/arcade_wwe13_media.cpp` runs:

- **When.** The first time a WWE '13 image is in roms\. The images it accepts are the commentary builder's: RVZ / WIA, an
  extracted disc folder, or a plain .iso / .wbfs with the player's key file.
  - It takes about 20 s on 4 threads at low priority, under the start-up status window.
  - It is recorded as `"wwe13_media": {"state": "done", ...}` and never runs again.
  - With no disc in roms\ nothing happens, not even an early read of the folders.
- **What it makes.** `wwe13_media.cpp` does the work:
  - **titantron.bik:** the disc's Bink file, byte for byte, checked against the recipe's size and SHA-1.
  - **theme.ogg:** the disc's Wwise music, read from Music.pck's stream table (not a bank's shortened prefetch copy),
    checked by SHA-1, decoded (`wem_decode_float`), and encoded as plain Ogg Vorbis (libvorbis VBR quality 5, stereo,
    28 kHz: about 1 MB a theme).
- **Where.** The `wwe13` folder inside each built-in's own folder, the one whose media the game plays for him
  (`arcade_wrestlers_folders`). Nothing is written at the folder's top level. A `wwe13` folder that already has a theme.* /
  titantron.* / video.* the game didn't make is left as it is.
- **Earlier builds.** A test build of 2026-11-28/29 put the files at the folder's top level, where they played. At each
  start, `move_to_options` moves the files the record (`wwe13_media` -> `men` -> each wrestler's `files`, with SHA-1s) says
  the game made, still exactly as made, into `wwe13\`, and marks the entry `"dir": "wwe13"`. A file the player changed or
  replaced stays where it is. A wrestler who got nothing then (his own media) or not all his files is made due again.
- **Folder records.** The importer's folder digests (`ri_place.cpp folder_digest`) leave out a folder's `wwe13\`, and a
  refresh in place keeps it, so the options never make a folder "changed by the player".
- **The report.** `wrestlers\wwe13_import_report.txt`, under a free name, gives each wrestler's outcome and the recipe's
  era notes.
- **NM_WWE13_MEDIA=0** turns it off. It is also off in lockstep, as for commentary.

### The recipe

`assets/wwe13/media.json`, made by `tools/wwe13/media_recipe.py`, holds 33 wrestlers: 33 videos and 25 themes.

- **Themes.** The game posts `Play_MUS_%04d_%d_%d` (the format string in its main.dol). The events are FNV-1 hashes in
  Music.pck's bank `Entrance_Music`; 838 of its 860 events are such names. Each Play action leads, through
  `Entrance_Music_M`, to one streamed .wem.
- **Numbering.** For WWE '13 IDs 100-358, the video, theme and model numbers are the wrestler's. Hawk and Animal share one
  theme, and Road Dogg and Billy Gunn share one video.
- **Other ranges.** The 4xx and 5xx videos are NOT numbered by wrestler: 5xx are championship videos, and 411 is the APA.
  Those are used only where a picture shows who it is (410: the Ministry-era Undertaker).
- **Every video was checked by a frame.**

### FFmpeg

`tools/ffmpeg_build/build_ffmpeg.sh` and `tools/build_ffmpeg_linux.sh` add the `bink` demuxer and decoder. The game's
FFmpeg was rebuilt with them on this branch (`BUILD.txt`'s configure line shows them). FFmpeg has no Bink 2 decoder, so
the Xbox 360 version's videos still wouldn't play.

### Left out on purpose (still to be decided)

These are not guesses:

- **Mick Foley** (the commissioner): WWE '13 has Mankind, Cactus Jack and Dude Love only.
- **The Giant** (WCW): WWE '13 has only Big Show.
- **Hollywood Hogan and Mr. Perfect:** their themes are numbered 552 and 555 in the 5xx range, whose numbering isn't the
  wrestlers'. 578 Demolition shares a sound with 526 Tommy Dreamer, so the range can't be trusted.
- **Randy Savage, Lex Luger, Sting, Kurt Angle, the Hardys, Tazz and William Regal:** only an entrance program, with no
  video or theme of theirs on the disc.
- **Triple H, Road Dogg, Mr. Ass, Edge, Christian, Faarooq and Bradshaw:** video only.
  - Their themes of No Mercy's era aren't numbered as theirs.
  - Billy Gunn's 313 theme is most likely the New Age Outlaws', not Mr. Ass's.
- **The second versions** (`booker_t_b` ...) and the imported WrestleMania 2000 / Badd Blood wrestlers: the imports have
  their own theme.bin / video.bin, so the rule leaves them alone anyway.

## Entrances on No Mercy's models: first decoding (2026-11-28)

These are the first steps of the retarget route chosen for the branch: WWE '13's entrance motions played on the No Mercy
model in the No Mercy arena.

- **The entrance motion pack** (`EVT/<id>` in `pac/evt/EntranceNN.pac`, BPE-packed) has a directory and then its motions.
  - The directory starts with `root`, then 0x28-byte entries: u32, u32, and a name. The names are numbers: the motion IDs
    `25000`, `00100001` ...
  - The Rock has 108 `YANM` motions, each followed by `POF0`, and `YAT2` blocks.
- **YANM.** The header (big-endian) is `YANM`, u32 size, u16 0x0400, u16 track count, u32 8.
  - Each track is u8 kind + u24 record size, u32 track ID, then (u32 offset, u32 count) channel pairs, offsets from the
    YANM's start:
    - `S` (0x38) has 4 channels (`base`, `Bip`: the root's place and turn);
    - `R` (0x20) has 3;
    - `B` (0x18) has 2;
    - `C` tracks are the camera's and props' (`Eyes`, `Jaw`, `rope` ...).
- **The track ID is a hash of the bone's name.** It is `h = rotl32(h, 7) ^ byte`, from 0, over the name as written in the
  YOBJ (`Bip Pelvis`, `Bip L Thigh` ...).
  - 55 of the 76 distinct IDs in The Rock's entrance are bones of his model.
  - The others are props, the camera, and names to find.
  - So every track can be put on a Biped bone with no guessing.
- **Not yet decoded:** the keys.
  - A rotation channel is an array of 4-byte entries: three signed bytes and a step (04, 08 ...), which looks like
    delta-coded angles with frame steps.
  - The last channel (2 entries) looks like a header: the range and the scale.
  - This is the next piece of work.
- **Then:**
  - the Biped -> No Mercy 28-part map, with fingers and face dropped;
  - the pose prototype in No Mercy's entrance close-up;
  - the EVP program for the sequence: timing, cameras, pyro, music cues.

## Arena models: rigid parts decoded, and which arena is which (2026-11-28)

- **YOBJ, rigid parts** (`tools/wwe13/yobj.py`). Big-endian, every offset from the word after the YOBJ size.
  - **The header:** mesh count, meshes, objects, materials, textures, the GCTC list.
  - **A mesh (0x40 bytes):** points (float x, y, z), normals, colours (RGBA8), UVs (s16 / 1024), groups.
  - **A group:** its material in the high byte, its strip count, then strips. Each strip is u32 n, then n
    (point, colour, UV) u16 triples.
  - **A material** leads through its stage record (+0x18) to a TEV block with the texture's index at +0x12. Textures are
    16-byte names.
  - **Coordinates:** y points down. The ring's centre is at 0, and the entrance set is at +z, about 3,000 out.
  - **Coverage:** 54-57 of each arena's parts decode. Not yet: the ring's ropes, posts and turnbuckles (parts 95x, which
    have bones) and a few others.
- **A picture of an arena** (`tools/wwe13/render_stage.py`): a software render of the decoded parts with their textures.
  - It leaves out the blended glows, light shades and shadows, which would cover the set if drawn solid.
  - It is a developer's check only. The pictures stay in the developer's private scratch folder.
- **Which arena is which.** An arena's name string is 40001 + its STG number in bg.pac. For example, 40003 "NXT" is STG
  0002, which has NXT's billboard textures, and 40017 "EXTREME RULES" is STG 0016 (`er_*`).
  - **Raw '98 (RAW IS WAR '98, 40031): STG 0030.** The render shows the 1998 Raw set: the scaffold, the curtain and the
    Raw banners.
  - **SmackDown '99 (40030): STG 0029.** Rendered, it is the original 1999 set: the blue draped tent, a spiral of rings
    around the entrance, and the starburst props. It is **not** the fist stage.
  - **WCW Nitro (40018) would be STG 0017**, but bg.pac has no STG 0017-0020 (Nitro, Clash of the Champions, Starrcade,
    Tribute to the Troops), and RAW IS WAR '97 (STG 0027) is also missing. Only their names are on this Wii disc.

## The arena's own set and crowd, built by the game (2026-11-29)

A WWE '13 arena is a folder arena (`content\wwe13_arenas\<folder>`, made at the first start from the player's own disc:
step 5 below) whose `arena.json` names its pieces file (`"picture": "arena.w13"`). While it plays, its set and its crowd are
its own, made by the game's own builders; No Mercy's set and crowd are not part of it at all -- they are never loaded, so
nothing of them is drawn, hidden or covered.

- **The pieces file** (`src/main/wwe13/wwe13_arena.cpp`; its developer twin `tools/wwe13/arena_pack.py`, byte for byte):
  the stage's rigid parts in No Mercy's world (a half turn about z -- WWE '13's y points down -- and the recipe's scale:
  Raw '98's 0.95, the men's true scale -- "The outside at the men's true scale" below; WrestleMania XV's still 0.836, WWE
  '13's ring base +-335 on No Mercy's mat +-280; the aisle fitted, step 1), its pictures, and its draws, each with its
  flags (0 solid, 1 a light's glow added, 2 a shadow or sheet blended over) and, from the file's version 2 (maker 3), its
  piece: 0 the set, 1 the crowd (the pictures whose names have one of the recipe's `"crowd"` parts: the stands' crowd
  cards, `fleet_2d_audi`). Point colours are twice the file's (the Wii's lit vertex colour is a half-scale one).
- **The builders** (`src/main/native/native_arena_build.cpp`). The ring arena's build (func_8001B548) makes the stage set
  (func_8001D8EC; made again in place at the entrances' end, func_8001DA6C) and the crowd (func_8001CD34: the light truss,
  the stands, the far crowd, the four near rows; made again in place, func_8001D4D4). The four are the exe's now:
  - func_8001D8EC and 8001DA6C are whole native overrides (`"tier": "native"`): our own copies of their converted text,
    reading mod/src/arena.c's set as the mod's patches of them did (its lists, count, z, its 64-part array; the count built
    written back for the set's freeing, func_8001DA24, still the mod's). Their mod patches are gone.
  - func_8001CD34 and 8001D4D4 are their proved originals (`"tier": "original"`, the originals tier), their lists through
    `lift_bases.arena_lists` (proof 1 identical machine code, proof 2 200,000 tests), set from arena.c's arena_lists before
    each call. Their mod patches are gone.
  - arena.c tells the exe where those variables are, once (`recomp_arcade_arena_build`): the arena chosen is still arena.c's.
  - For an arena with its own pieces (`arcade_arenas_own_pieces`: the folder arena in play, told at each ring build), they
    build its own set and crowd on the game's own structures: the same nodes, tree, draw order and lists' words, each node
    hanging a display list of the arena's own -- made in the game's heap, as the game's builder makes its lists, so the
    game's own freeing frees it -- that names one piece: `G_EX_ARENA_PIECE` (`0x64000100`, w1 the piece; 0x64 is the
    extended commands' opcode, as the full-detail men's `0x64000034`). The set's node (at no place: the pieces are in the
    world's own terms) names the set; the stands' node names the crowd; the other crowd nodes name nothing. Their part
    records are empty but for one point at the node, which the game centres a node's draw object on, so the game's freeing
    of the set (the count built 0) and of the crowd (func_8001D354) frees only the lists.
- **The draw** (`src/main/arcade_view.cpp`, "an arena's own pieces"). Where the game's list calls such a node's list --
  after the node's own matrix, in the scene the game is drawing (the match, the Titantron's camera) -- that piece's
  triangles go into the frame with that matrix: depth tested and written like the scene's solid draws, each picture times
  its points' colours, cut-outs dropped below alpha 0.3; the glows added and the shadows blended, depth tested only, after
  the list's other draws. When the game doesn't draw its arena (the entrances' close scene), the arena's nodes aren't drawn
  either: they are the game's.
- **The ring** (func_8001B548, made again in place 8001C62C: their proved originals with `arena_lists`, `"tier": "original"`;
  their mod patches gone). For an arena with its own pieces the ring takes its own path (`native/native_arena_build_ring.inc`,
  written by `tools/lift/arena_own_ring.py` from the two functions' proved transformed texts, changed only at these loads):
  the barricade's ten bones (0x80079BCC on, meshes 0x54E-0x557) take empty records and no list of No Mercy's: the arena's
  barricade is its set's (WWE '13's `ar_fence`, at Raw '98's own walls, step 3). The ring's size and play stay No Mercy's, and
  so, for now, do its mat (0x55D), aprons (0x562-0x568), floor (0x55B / 0x55C), corners (0x54B-0x54D) and ropes: WWE '13's
  ring art is in its skinned parts -- 953 `ar_mat00`, 954 / 958 / 2710 / 2720 `rin_ep` (the aprons), 951 `ar_pos00`, 952 the
  turnbuckles, 950 / 959 `ar_rop00`, and 190-193 more `ar_fence` -- whose mesh layout (another header: u16 +4 0x0203, the groups
  elsewhere) is not decoded yet. The group loads for the mat, aprons and floor are marked in tools/lift/arena_own_ring.py for
  when it is. The announce table with JR and King stays.
  (Since step 9 the skinned layout is read and the mat, aprons and corners are WWE '13's: "WWE '13's ring on No Mercy's" below.)
- **The light and the material** (the file's versions 3 and 4; superseded by version 5, "The stage's light, as WWE '13 sets it"
  below). Every material of Raw '98 and WrestleMania XV is one TEV stage: colour = the texture x the lit colour, alpha = the
  texture's. Versions 3 and 4 lit only the `l(n)` parts, by part 60100's set, and drew every other point as its colour times its
  material's first colour x 2 -- guesses, since replaced by WWE '13's own rule as traced in its GX state.
- **Each part's own draw flags (the pieces file's version 4, maker 4).** A stage's part 50001 is its per-part flag table, with
  its own legend (Shift-JIS comments): `s` blended, `a` added, `k` blended before the shadows, `z` no depth write, `l(n)` the
  light it takes, `w` in a match shown only by the move camera (`wh`: in HIC matches), `x` left out in heavy match types, `g`
  in a match only, `e` in events only, `p` casts a shadow, `n` near clip, `r` / `y` also drawn mirrored in YZ / turned 180
  about Y, `i` / `j` / `o` draw-order groups, `f(x.y.z)` hidden near the camera. The maker reads it (wwe13_arena.cpp
  part_flags, the twin's part_flags): a draw is a picture's triangles of parts with the same flags, its flags the part's (1
  added, 2 blended, 4 no depth write, 8 lit, 16 `w`, 32 `x`, 64 `g`, 128 `k`); a part the table doesn't list is solid and
  unlit. This replaces the earlier guesses by picture name (glow / beam / light ... added, shadow names blended). The recipe's
  `skip` keeps the pictures that aren't the arena's: the ring's centre cross, blood, the weapons' shadow (`kyouki_shd`).
  - **Lighting** (since version 5): every stage part is lit as WWE '13 lights its stage models in a match; `l(n)` gives the part
    its own ambient ("The stage's light, as WWE '13 sets it" below).
  - **Carried, not honoured yet:** `w`, `x` and `g` (parts 14, 18, 40, 41, 180-183 are `w`; 40 and 41, the ring's light
    truss, also `x`): drawn always for now.
  - **The stands.** WWE '13's own crowd cards (`fleet_2d_audi`) are only in the four corner sections of Raw '98's lower bowl;
    the long sides and the ends are rows of seats (`fleet_sh2`), which WWE '13 fills at run time (its crowd system,
    `CStageAudienceManager` in main.dol: not ported yet).
- **Not yet:** the entrances' close shots still show No Mercy's close set (func_8001F2D8 / 80020B58 / 8001FFA8, the close
  scene): a known unfinished part. The plan is for the close shots to show the arena in play itself (notes). The 3D audience
  (part 20000 and the seat files), the ring art (the skinned parts above) and the screens' video come next.

## Raw '98: the steps to a finished arena (2026-11-29)

- **Step 1, the aisle:** done (7eff7cba). WWE '13's ramp, its fences and the set are fitted onto No Mercy's RAW IS WAR
  walk, as measured in QA: flat to z 1500, the ramp up to 160 at z 2300.
- **Step 2, the lighting:** done (7eff7cba).
  - The arena's glows, beams and light cones are drawn added; its shadows are blended over.
  - Both native backends have an added blend for this.
  - The disc's STGL entries are the ladder props, not lighting sets.
- **Step 4, No Mercy's crowd and set:** not part of the arena (above: the arena's own set and crowd, built by the game).
- **Step 5, made at first start:** done natively.
  - `src/main/wwe13/wwe13_arena.cpp` reads the disc's arena pack, models and pictures. It makes the picture file byte for
    byte as `tools/wwe13/arena_pack.py` does: 2,282,372 bytes on the real disc.
  - `arcade_wwe13_media.cpp` writes it once, recorded as `"wwe13_arenas"`, with the recipe `assets/wwe13/arenas.json`.
  - It is written to `content\wwe13_arenas\<folder>` for now, not `arenas\`. Its entry on the ARENA page comes with the
    native menu system (branch `menus`).
- **Step 3, the barricade (2026-11-29):**
  - **3a, the arenas' walls read natively.** The mod's MIPS edits of the eleven collision functions are gone
    (mod/gen/patches.py): the wall test and push func_8012CB8C, the ray func_8012D58C, the CPU's look ahead func_8012D82C,
    the announce table's planes func_8011B5B0 / 8011E748 / 8011EBC0 / 8011FDE8, the far plane func_800EB334, the aisle
    func_800EB0DC, the table top func_80139D80 and the table's break func_8012DCC0. They run their originals, converted
    and proved apart (the originals tier: `src/game/lifted_origtier.inc`, written by `lift.py origtier-release`), with
    the table addresses the patches had pointed elsewhere read through `lift_bases` (tools/lift/table_bases.py; proved
    identical at the defaults, and tested to the usual bar). `src/main/native/native_arena_walls.cpp` gives them each
    arena's walls as the patched code read them: arena.c tells the exe where its wall variables are each time they change
    (`recomp_arcade_arena_walls`) and the bases follow them. (As first made, the entries of func_8012CB8C, 8012D58C and
    8012D82C put the arena's lists into row 0 of the game's tables for each call and back after it, and func_8012DDD8 and
    80140FD4 kept their patches: replaced by 3d.)
  - **3a's proof, play the same:** a build before (the branch with main merged) and after, each in its own fresh install,
    a CPU match in lockstep with the fight put outside by the barricade every 600 frames (qa_outfight), hashed every
    retrace (`NM_REPLAY_HASH`): a stock arena (RAW IS WAR, scenario `origuse_walls_stock`) and a folder arena
    (`origuse_walls_folder`, based on arena 13). Every engine structure agrees at every retrace but for words holding
    pointers into the mod's own memory -- the walls the men last touched (wrestler +0x348 / +0x34C) and two words of the
    loading area -- which are the same records 0x28B0 bytes apart: the mod's layout moved with its patches gone (102 dumps
    of every hashed member, every differing word such a pointer). The "ram" column (all of the game's memory and the mod's)
    is left out for the same reason.
  - **3b, Raw '98's own barricade.** While an arena with its own "walls" plays (a folder arena's arena.json), the corners
    of every wall and floor record the arena's zone lists reach are moved by three piecewise-straight maps (as first made,
    in place, put back when another arena was built: replaced by 3d's own copies):
    - x 455..530 onto 455..610, beyond moved +80 (up to z 1500 only: the stage's walls stay);
    - +z 455..530 onto 455..803, then 530..1500 squeezed back to 1500 (the aisle rails keep their stage end);
    - -z 615..690 onto 615..811, beyond moved -121.

    Each moved record's normal is worked out again from its moved corners, turned the old one's way. The ring itself
    (inside 455) is never touched.
  - **3b's proof, the barricade stops a man (QA 2026-11-29):**
    - `wwe13_raw98_walk`: player 1 holds LEFT the whole match (his own controller, scripted), put outside by turns
      (qa_outfight). With Raw '98's walls he stops at x -580 (its barricade at -610, less the body), never past it; the
      same scenario with No Mercy's walls (WCW_WWE13_WALLS unset), the control: he stops at -501 (530, less the body),
      and its "walked to Raw '98's barricade" check fails, as it must.
    - `wwe13_raw98_barricade`: player 1 played by the QA driver against the CPU, the fight put outside: 28 records moved,
      the collision walks the -z barricade at -811 (state.csv bs_tries), men up to |x| 582 by the sides, none past 650.
  - **3d, every arena's walls its own, natively (2026-11-29).** Nothing of the game's tables is written any more, and no
    record is moved in place:
    - The ring's zone table 0x8014D290 (19 rows of four quadrant lists, func_8012CB8C and 8012D58C) is read through its
      base `arena_zone_table`: the arena's own copy, made by the exe from the game's (the ROM's ovl_e), its row 0 the
      arena's quadrant lists. func_80140FD4's eight fixed lists are read through eight bases (`arena_zone_fix0..7`).
      Each base proved as the others: identical machine code at the defaults, then 200,000 tests (tools/lift).
      func_8012CB8C, 8012D58C and 80140FD4 are released from the originals tier like the other eight.
    - func_8012D82C (the CPU's look ahead) and func_8012DDD8 (the floor zone under a point) are whole native overrides
      ("tier": "native"): our own copies of their converted text in `native_arena_walls.cpp`, changed only where they read
      row 0 of their tables (0x8014DA2C, 0x8014DA6C): the arena's look list and floor zones in play. Proved by parity.
    - The walls in play are the exe's: arena.c's set as told, or -- for a folder arena with its own "walls" -- that arena's
      own copies of every record, span and list the set reaches, made by the exe from the set it is based on (corners
      moved by the maps above, normals worked out again, the chains and the table break's two words pointed at the
      copies), in game memory of the exe's own (`arcade_packs_native_block`, the top of the content area). The mod's own
      readers (the QA reader, announce.c's table top) ask for them: `recomp_arcade_arena_wall` (the ring-and-stage walk, the
      mod's then, reads them natively since step 10 S3).
    - The mod's patches of func_8012DDD8 and 80140FD4 are gone (mod/gen/patches.py).
- **The pictures the right way up (2026-11-29).** Every WWE '13 picture was drawn upside down (WrestleMania XV's
  "WRESTLEMANIA" banners read "MRESTLEWANIA", the logos above the stages stood on their heads). The cause: the picture
  file wrote t as 1 - t. GX's texture coordinates are like the native view's -- t 0 at a picture's first row, the row
  the TPL decoder puts first -- so they are written as they are (`wwe13_arena.cpp`, `tools/wwe13/arena_pack.py`,
  `render_stage.py`). The geometry was right: the half turn about z (x, y to -x, -y) is a turn, not a reflection, so
  nothing is mirrored and no triangle's winding changes; the shots' lettering ran left to right with only W and M
  swapped, a flip of t alone. The maker's version (`wwe13_arena::MAKER_VERSION`, 2) is part of each arena's recipe hash,
  so an arena folder made by the older maker is made again at the next start when it is still exactly what was made.

## The outside at the men's true scale (2026-11-30, Raw '98)

No Mercy's ring stays exactly as it is (size, ropes, collision, play). Everything outside it -- the stage, ramp, set,
barricade, floor, crowd and stands, lights -- is put at the men's own scale, so it looks right next to No Mercy's men.
Before, the whole arena was scaled so WWE '13's ring matched No Mercy's mat (0.836), and No Mercy's men are big for their
ring, so the set looked small.

- **The scale, measured.** A standing man: WWE '13's wrestler models (`pac/ch/chNNN.pac`, part 2: a YOBJ whose objects are
  its bones, 80-byte records: the name, the place, the turn (euler, z y x), the parent at +0x30, the length at +0x34) all
  share one skeleton -- the pelvis 96.6 up, the neck 167.1, the head's joint 175.9, the head's top 182.6-188.4 (17 models
  measured): about 186 (centimetres). No Mercy's men: their models' rest pose (tools/romrender) 175-183 tall, and in play
  (the bone records at 0x805254A0, 0xB24 a man, 0x7C a bone, the world place at +0x54) a man standing on the mat has his
  pelvis 85 above it and his head's joint 159: the models are drawn at scale 1, a man about 177 tall. **177 / 186 = 0.95.**
- **The other yardsticks disagree, and why.** No Mercy / WWE '13: the ring's edge 280 / 335 = 0.836, the posts 540 / 642
  apart = 0.84, the mat's height 90 / 120 = 0.75, the posts' tops above the mat 150 / 130 = 1.15, the pelvis 85 / 96.6 =
  0.88, the head's joint 159 / 176 = 0.90. No Mercy's ring is small for its men (about 0.84 of true) with a high mat and
  tall posts, and its men have big heads (their joints sit lower than the height ratio says). The height is what the eye
  compares a set with, so the outside takes the height's ratio. (WWE '13's rope heights are in its ring's skinned meshes,
  the packed 0x203 layout: not decoded.)
- **Placed.** The recipe's `"scale": 0.95`, centred on the ring, every piece where it stands: WWE '13's aisle at its true
  length (the ramp from z 900 up to 171 at 2230, a landing to 2400, the deck x +-880 from 2400, the curtain line 2928). (A
  first version fitted the ramp's length onto No Mercy's walk, 1500..2300: short and steep, bare floor between the rails'
  end and the ramp's foot with the walk's aisle walls standing unseen there, No Mercy's set legs' walls on WWE '13's open
  deck. The arena's own walk replaced it: below.)
- **The floor.** No Mercy's floor (the ring's floor group 0x8007A228: 0x55B / 0x55C, +-530) is the arena's own in the own
  pieces' ring path (tools/lift/arena_own_ring.py: own_group, as the barricade's bones): WWE '13's floor art -- its arena
  floor, the ringside mats `ar_dm` (+-665) and the floor under the ring `ar_rnd` -- reaches from the ring to the barricade.
- **The barricade's collision** follows WWE '13's barricade's inner faces (700 by the sides and the aisle's end, 940 at
  the far end, x 0.95): `"walls": {"x": [530, 665], "z_plus": [530, 665], "z_minus": [690, 893]}` (step 3d's own copies).
- **The arena's own walk, made from its own pieces** (`src/main/wwe13/wwe13_walk.cpp`, maker 6). No Mercy's own arenas get
  their walk from their models when the mod is built (mod gen/arenas_collide.py: the ground, what stands in a man's way,
  the walkable area flooded from the aisle's mouth, its edge traced into walls; the ringstage part of gen/arenas_walls.py:
  the door at the stage's back, the raised ground as floor strips, the arrival). The same making runs natively when the
  game makes the folder arena from the disc, on its own triangles at the men's scale: its aisle's parts (the recipe's
  `"walk"`: meshes whose points' z all lie in `aisle_z`, WWE '13's units -- the ramp, its rails and stairs, the stage and its
  set) and its crowd. The recipe gives what the pieces don't say: the walk's mouth at the barricade's face (`mouth_z` 665),
  the aisle's half width there (`aisle_x` 200, WWE '13's rails), the aisle walkable to the rails' end (`door_line` 880);
  the door's record is the based-on arena's stage area's (RAW IS WAR's 306). The result goes into the arena's arena.json
  (`"walk"`: the map, the path round the stage with each wall's kind, the props, the floor strips, the front, the arrival).
  Its twin: `tools/wwe13/walk_twin.py` runs the Python it ports on the same triangles (from the test tool
  `test/wwe13_walk_test.cpp`) -- the same, number for number, on Raw '98: 1,929 aisle triangles, 248 crowd; 41 walls round
  the stage, no props, a 44 x 66 map, the front at 2405, the door at the back of the entrance's tunnel (z 3085).
- **Played natively.** The arena's own copies of the barricade (step 3d) take the arena's own walk where the based-on
  arena's set had its own stage's walk: the path from the barricade's record 20 round the stage to its 12 (21 first, 11
  last, the door, the crash walls and the drops as arena_set makes them), its props in the quadrant-0, fix0 and fix4 lists,
  its raised ground in the floor ring (55, the aisle's own floor, to the first strip, then the strips, then 56), the CPU's
  look list made again from the quadrant lists; the barricade's ends at the aisle (x +-140) onto its own opening (+-200)
  (`native_arena_walls.cpp` splice_walk). Nothing of RAW IS WAR's stage walk is reached. The walk (the mod's arena_ringstage.c
  then; native_ringstage.cpp since step 10 S3) takes the arena's own map (arena_own_walk_map: the map, the front, the arrival,
  the QA crash target, the crowd's rows) where the arena in play has one, the based-on arena's otherwise -- a stock arena's
  walk as ever. A Rumble entrant's height is still the game's own (RAW IS WAR's own_y): the game's ray finds the walk's
  floor strips under him.
- **Proved (QA 2026-11-30, a fresh install with the disc, the arena made at its first start):** `wwe13_raw98_stage_p1` (new:
  player 1 walks out, up WWE '13's ramp onto its deck and fights there, the CPU following -- he reached z 3140, through the
  entrance's tunnel and the door to the backstage hallway and back; the CPU 3705 ticks up there, 4 of them walking in place);
  `wwe13_raw98_walk` (the barricade stops him at -636, its face 665); `wwe13_raw98_barricade` (player 1's match, the -z
  barricade walked at -893; nobody more than 40 past a side's face -- one sample at -694, pushed out the next, as the game's
  push-out does); `wwe13_raw98_entrance`; smoke_singles. Stock parity (origuse_walls_stock, lockstep, own installs): against
  main a5fbdc30 and against this branch before the walk, every structure that differs differs only in mod pointers moved by
  the layout (dumps_check, 120 words, all of them pointers); the whole-memory compare gives no verdict for this branch's
  builds: its self-check finds media.o's tables not as built in the run, before the walk too (not looked into further).
- WrestleMania XV keeps 0.836 and its fit until its own barricade walls are made.

## The crowd: WWE '13's own audience, ported (2026-11-30, from Raw '98)

WWE '13's bowl crowd is not in the stage's models. Its `CStageAudienceManager` (main.dol) fills the stands at load with up
to 5,040 seated members, and each frame draws every member as a 120 x 240 card whose picture is one of 18 small pictures it
renders that frame from its six 3D audience bodies (parts 20000-20005), posed by their motions. The port follows the game
step by step, each step proved before the next: (1) the seat grid, (2) the skinned body format, (3) the motions, (4) the 18
pictures rendered each frame and the cards drawn through the arena's own pieces, (5) the 3D ringside audience and the
excitement.

- **Step 1, the seat grid** (`src/main/wwe13/wwe13_crowd.cpp`; its developer twin `tools/wwe13/crowd_fill.py`, byte for
  byte; the test tool `test/wwe13_crowd_test.cpp`). The port of the loader 801034C8: the stand quads (the stage's text
  part 21201 + 2 x level: a quad a row, its corners x10 and the height turned into WWE '13's y-down), each quad a section
  (80118B2C: its centre and reach), its row facing (806CC938 -> 80778950, the table atan, -> 800167D8), its spacings by the
  level and the quad's inner corner, the trapezoid of rows, each member jittered by the 256-byte table (80103DA8) and odd
  rows staggered by a fifth; then the list split into 18 groups (member 18i + g into group g, the last total % 18 dropped),
  each member's distance shade (80102648 -> 801024C4: 1500..2600 from the ring's centre onto 31%..17%), and the groups
  shuffled (80017F88: per index, 18 swaps). Every number comes from the player's own `sys/main.dol` (read from the disc
  like its other files: `wii_disc` gives the program from the boot header) and the quads from `pac/bg/bg.pac`; none is in
  the source. The arithmetic is the Wii CPU's (single precision, fused multiply-adds, its reciprocal square root estimate
  and the game's Newton step).
  - **Proof.** WWE '13 running from the player's disc in an emulator (research only), a Raw '98 match: its member array
    (802017D8() + 0x70, 18 groups 0x1180 apart, the counts at +0x13B00) read the moment the loader had written it. All
    3,924 members the same as the port's, byte for byte (positions, facing, section, shade and the shuffled order), with
    the two running counters at 0 (the jitter table's index: the first fill since power-on) and 27 (80017F88's). C++ and
    Python the same byte for byte on Raw '98, WrestleMania XV and a modern stage, at levels 0, 1 and 2.
  - **Facts the proof showed.** Raw '98 and WrestleMania XV have the same stands (3,940 members, 92 sections at level 0;
    218 a group). Each load moves the jitter counter on by 100 (3,940 mod 256), and a match loads its stage twice (the
    entrances, then the match), so the later fills are the same seats jittered from another start. Once the match runs, the
    game turns six groups a frame, in turn, to face the action (the facing byte; 80104C60, mgr+0x2B8): part of step 4.
  - **The level.** WWE '13 thins the crowd for 3+ and 5+ wrestler matches (21203 / 21205, wider spacing, 12 groups, 600
    cards a frame): here the full crowd always, level 0 (the project's decision).
- **Step 2, the skinned bodies: the decoder** (`src/main/wwe13/wwe13_body.cpp`; its twin `tools/wwe13/body.py`, the same
  JSON number for number on all twelve parts; the test tool `test/wwe13_body_test.cpp`). The six people are a stage's parts
  20000-20005 nested in its part 20000 (20040-20045 are the same bytes); their pictures `aud3d_NNa` are in the stage's texture
  list (part 200, with the b / c variants: 18 in all). Each is one YOBJ mesh of type 0x0203: 18 bones (name, local place,
  turn in radians, parent, length, bound sphere), up to 144 vertices of s16 position (the bind pose in the body's own world,
  y down, 6 fraction bits) and s16 normal (4.12), runs of vertices by one or two bones (records of 0x14 bytes: the bones,
  the count, the weights' table, the unused vertices after the run), u16 uvs (10 fraction bits) and one group of strips.
  The game's loader relocates exactly these offsets (seen in its memory) and leaves the vertex data as it is: the posing is
  done at draw time. Checked so far: the bind-pose bone origins sit where their vertex runs are, every strip uses covered
  vertices only, and the six render as six textured people in their bind pose (offline).
  - **Posing (proved, 2026-11-30).** Each frame WWE '13 skins every body on the CPU (801084EC with 806F6C7C / 6D20 / 6EA4,
    one, two or three bones) into one of the body object's two position buffers (F32 xyz, swapped each frame), and the
    draw sends that buffer with prebuilt display lists. A vertex's posed place is its bind position as a row vector times
    its bones' skin matrices, weighted. The model holds three arrays of 4x4 row-vector matrices per bone: local (+0x9C:
    the motion's turn with the bone's own place), world (+0xA0) and skin (+0xA4: the inverse bind times the world).
    `wwe13_body::skin` (twin `body.py --skin`, the same numbers) posed by the skin matrices read from WWE '13's memory in a
    Raw '98 match gives its own skinned buffers for all six bodies within 2e-5 (two or three float ulps: the Wii skins in
    paired singles from s16).
  - **The impostor textures.** The 18 targets (64 x 128, RGBA8) are drawn with the body unlit (material and ambient
    white), its texture variant bound by name, the view turned to face it and moved (0, -125, -600), and WWE '13's own
    frustum (806F8F0C): top = near x tan(0.65 x fov), right = top x w / h x 0.945, with fov 0.2992; when the console is
    set to widescreen (800DB518) the fov is x1.2 (806F8DF8) and top x0.75; near 10. Our offline render of the posed
    bodies with that camera matches WWE '13's own targets read from its memory: 96-99% of the silhouette, colours within
    a few levels. The texture shown is two frames behind the matrices (the double buffer and the GPU).
- **Step 3, the motions: the decoder** (`src/main/wwe13/wwe13_motion.cpp`; its twin `tools/wwe13/motion.py`, the same JSON
  number for number for all 264 motions, 7,941 keys; the test tool `test/wwe13_motion_test.cpp`). The crowd's motions are
  the bank /MOT/M3DA of the disc's m2.pac (format in motion.py's header). WWE '13 plays a motion by frame: block i of its
  bytes is read at frame 2i (80736260); each block's commands (the audience's decoder, CMotionData mode 1, 8073E034) give
  every slot, a mask of slots or one slot of the 25-slot motion skeleton a new turn to reach in (n + 1) x 2 frames, and
  with it the root's place. The turns are packed in a bit stream by each slot's type (main.dol 808D5610, two slots changed
  for the audience at 8073AE48) at the audience's widths (8073D9B4); both are read from the player's main.dol. The audience
  bodies' 18 bones take the slots by name (slot 0 the root, slot 1 the hips). Checked against WWE '13's own motion state
  in a Raw '98 match at two times: every one of the 84 non-full-turn slot targets equal bit for bit (the angle is the
  16-bit value x 2 pi / 65536 in single precision, 80073508), and all six roots (x 0.02, then x 10 in the model).
- **Step 3, the motions: the playback** (`wwe13_motion::Player`; its twin motion.py's `Player`; `wwe13_motion_test --play`
  and `motion.py --play` give the same numbers for every update of all 264 motions, 42,323 updates). Per update (30 a
  second, step 2): CMotionData (8073C5CC) plays block frame / 2 on an even frame and steps the frame by speed x step, or
  steps an odd frame by one; past its last block (80736260: index >= the motion's frames) the motion begins again from
  frame 0 in the same update. A key sets each named slot's target and its frames (8073CBB8 / 8073CE20): a turned axis
  starts from where it is, the short way round; a full-turn slot (type 7) keeps the key as a matrix (Rx Ry Rz by the
  library's table sine, 806CD56C / 80778710) and the start as three parameters seen from it (by the table atan2,
  80778950). Then CMotionHokan (8073B8AC) moves every slot by w = 1 - elapsed / frames: a turned axis to key - w (key -
  start), wrapped to +-pi, its matrix by type (y; z; y then z; x y; else x y z, all by the series sine 806CCE6C); a
  full-turn slot as Rx(w c - a) Ry(w b) Rx(a) times the key's matrix (8073B2E0); the root's place from start to key.
  Each slot's matrix times its base turn (main.dol 808D5630, not the body's own bind turn) gives the bone's local turn;
  the root (and any slot moved with it) takes the place as its translation, the others keep their bind place. World =
  local x the parent's world; skin = the inverse bind (806F9E8C: Rx Ry Rz of the bone's turn and its place, chained,
  inverted by cofactors, 806CCBA8) x world. Every operation is single precision as the Wii does it (a fused
  multiply-add is the double a x c + b rounded to a float). **Proved** against WWE '13's own state, frame-stepped in an
  emulator in a Raw '98 match: from one snapshot, our playback ran on for 60 updates and equals all six bodies' motion
  records, local, world and skin matrices **bit for bit** at every update (480,240 values), through two motion ends and
  two motion changes (given the entry's choice of the next motion); the slots' bases and the inverse binds equal bit for
  bit too. Drawn offline with the impostor camera, the posed bodies match WWE '13's 18 crowd textures at the same
  updates (the texture two updates behind): 96-99% of the silhouette over ten updates.
  A block's command list (the bytes before its keys; walked by the bank's own command-length table at +0x10, 807334E8)
  carries two commands the crowd acts on: 7 counts a play of the motion (80735E58, the body's +0x160) and 1 n plays on
  from block n at once, in the same update (807348C8 -> 8073A574, then 8073C714): every idle motion loops that way from
  its last block, so its first block plays one update earlier than an end-and-restart would. Both sides take them
  (`Motion::cmds`; the twins still give the same numbers, 42,553 updates).
- **Step 4a, the motion chooser** (`src/main/wwe13/wwe13_excite.cpp`; its twin `tools/wwe13/excite.py`; the test tool
  `test/wwe13_excite_test.cpp`). Which motion each body plays is WWE '13's CAudienceExciteManager (main.dol 80113518 ..
  80115C70), in an exhibition its mode 1 (80114800: the game mode is not 1). Each update, after the bodies' blocks
  (80104C60), it moves on any body that has played its motion past a limit (80115098; 8011363C / 80113F84: twice for the
  long cheers 14006 / 14007, else once): a pending reaction starts, a repeated one plays again until its count runs out,
  then the idle motion comes back; a body otherwise loops its motion. The match calls in: a reaction (8011AC14 /
  8011AB78 -> 80115628: kinds 0..15; a share of the bodies, by kind or by a percentage, picked by six swaps from WWE '13's
  random table; motion 14005, 14009 or 14030..14038), a burst (8011AB24 -> 80115480), a crowd level 1..7 (80321448 ->
  80115268: the idle motions 14001..14008 by category, shuffled). At the start of a match (80113DA8) the four random
  tables are made again by WWE '13's linear congruential generator (x 0x343FD + 0x269EC3) from one seed byte, a byte of
  its 256-byte table at its running counter (80113518, 80017F88), and the idle categories come from the excitement level
  of the two sides' values (801145A0: thresholds and a level table in the disc's audience.pac AUDE/CTRL, part 0). A motion
  set starts at once from frame 0 (80119828 -> 80102AE4), and a motion of id 0 is not set. **Proved** against WWE '13
  itself: a whole Raw '98 exhibition (Austin v Punk, CPU) traced in an emulator from the match's start to the next
  start (2,270 updates: every call in, every motion set, every play counted) runs the same in the twin -- 99 of 99
  motion sets and 123 of 123 plays at the same update, through the start, 2 crowd levels, 17 reactions and 50 bursts --
  and the random tables made from the seed equal WWE '13's own, byte for byte. The C++ equals the twin on that match
  and on two 20,000-update scripts of every kind of call. What drives the calls in WWE '13 -- its match code at the
  moves (8076565C, 800E1418, 8010B330 ...), the sides' values (801146A8 / 8011474C: the wrestlers'), the crowd level
  (80321448: who leads) -- is the excitement step.
- **Step 4, the crowd in our game** (`src/main/wwe13/wwe13_stands.cpp`; its twin `tools/wwe13/stands.py`; the test tool
  `test/wwe13_stands_test.cpp`; the drawing in `src/main/arcade_view.cpp`, "the arena's stands", and both backends).
  - **Made at the first start.** The recipe (`assets/wwe13/arenas.json`) gives an arena `"stands": true`, and its top-level
    `"stands"` names the disc's program (`sys/main.dol`), motions (`pac/m2.pac`) and audience tables (`pac/audience.pac`),
    each checked by its size and SHA-1 as the arena pack is. The maker (`arcade_wwe13_media.cpp`, maker version 7) writes the
    arena's `stands.w13d` ("W13D") beside its pieces and names it in its `arena.json` (`"stands"`): the stand quads (part
    21201) and the seat grid's numbers, the six audience bodies (parts 20000-20005) and their 18 pictures (aud3d_NN a / b / c,
    decoded), the motion bank, the motion format and playback tables, the chooser's tables, the crowd camera and the card
    (80104304's corner and texture tables). Nothing of it is in the source or in git. An arena whose stands can't be made is
    made without them (the report says why).
  - **Built as WWE '13 loads its stands.** Each time the game builds the arena's crowd (func_8001CD34 at the ring's build,
    func_8001D4D4 at the entrances' end: `native/native_arena_build.cpp`) the seats are filled again (801034C8) and the
    match's crowd is started (80113DA8) -- as WWE '13 fills its stands at each stage load and starts its crowd at the match.
  - **The two running counters.** WWE '13 keeps two bytes for as long as the game is on: the seat fill's jitter index
    (0x808EAE81, 80103DA8: one a seat) and the library's running counter (0x808EAE80, 80017F88). The second is the one
    counter the groups' shuffle (two a swap) and the chooser's seed byte (one a start) both take from, in that order, as in
    WWE '13. Ours are the same two bytes, kept by `wwe13_stands` for as long as the game runs, both 0 at power-on (WWE '13's
    library counter had reached 27 at its first fill through its own earlier users, which our game doesn't have). The log
    says where they stand after each build (`[view] the stands: built`).
  - **Each update** (every frame the game begins, its 30 a second): each body's motion block (80104C60 -> 80102778, the
    Player), then the chooser's walk of the blocks and its exhibition update (80115098), whose motion sets start from frame
    0 at the next update, then the pose (skinned as WWE '13 skins). The match start and the idle levels only: the match's
    calls (reactions, bursts, crowd levels) and the sides' values (both 0 until then) come with step 5.
  - **The facing** (80104C60): six groups an update -- 0-5, 6-11, 12-17, then one update with none, as WWE '13's cursor
    runs -- each seat's top byte set to the angle from it to the camera's place (806CC880: the table atan2, less a quarter
    turn, wrapped; 800167D8: 4096ths of a turn, the top seven bits). The camera's place is the game's camera's, taken from
    its view (No Mercy's world into WWE '13's units: the arena's half turn and scale). WWE '13 skips the seats its last
    draw culled (bit 31); here the graphics card does the culling, so every seat is turned (the ones off the screen too).
  - **The 18 pictures** (80105DAC): every frame the crowd is drawn, body t / 3 posed this update with its picture t % 3,
    drawn unlit (the texture as it is) by WWE '13's crowd camera -- at (0, -125, -600) from the body (80105C24, x10), its
    frustum 806F8F0C's (top = near x tan(0.65 x fov), right = top x 64 / 128 x 0.945; near 1, far 65536, fov 0.2992) --
    into a 64 x 128 cell of the stands' target: render-to-texture in the native view (target 3: six cells across, three
    down; both backends, Direct3D 12 and Vulkan), cleared to nothing, depth tested, the picture's alpha kept. **The
    widescreen rule:** on a picture wider than 4 : 3 (the PICTURE page's 16 : 9, 16 : 10, 21 : 9) the camera is WWE '13's
    widescreen one (806F8DF8: fov x 1.2; 806F8F0C: top x 3 x 0.25), as WWE '13 set to widescreen draws it.
  - **The cards** (801047CC -> 80104304), drawn where the game's list draws the arena's crowd piece (`G_EX_ARENA_PIECE`,
    piece 1) with that node's matrix, through the material path as the arena's own pieces are: a group a draw, each seat a
    card of the program's table (corners (-60, -240) .. (60, 0): 120 wide, 240 tall, standing on its place), turned about y
    by its facing (806CD47C, row vectors), its picture the group's cell (texture -5), its colour the seat's shade x the
    tint (below) >> 8, each channel, doubled (80102B58, at most 255) -- unlit; depth tested and
    written, the picture's alpha cut at half (0x80).
  - **The tint: the stage's own light.** The global colour 0x80970560 is light slot 7 of WWE '13's light block (0x809704B0:
    slots 0-3 the stage's part 60100 set, colours at +0x10 x n; slots 4-7 colours at +0x80 + 0x10 x (n - 4); slots 8 on, the lit
    parts' lights, colours from +0x100, places from +0x2E0). Slots 4-7 are the stage's **light model**, its part 30000 (loaded
    as a `CMOL` light object: a root and seven named lights, `44500`-`44503` and `44600`-`44602`, each with a light motion, a
    `YANM` of a place track and a colour track): 80741254 gives slot n the motion named 44496 + n, so slot 7 is light `44503`;
    each update 80773458 copies the motion's colour into the block. The cards' tint is full - (1 - colour) x 0x808E5AB8,
    cut to an integer (80104360-8010438C); 0x808E5AB8 is 128 in play (80104D18 / 80104D24; 256 only in a camera state of
    WWE '13's own, 80104D0C: 803159A4 and a camera check, not met in an exhibition's play -- not ported). Raw '98's and
    WrestleMania XV's light `44503` is (64, 64, 64) / 255: a tint of 160 a channel. The maker reads it from the player's disc
    (wwe13_stands.cpp read_light: the slot from 8010434C's load, the name's numbers from 80741284 / 8074128C, the tint's two
    numbers from main.dol) into stands.w13d (version 2, chunk `LITE`; maker version 8). A light whose colour moves (any key
    of its colour track not 0) isn't ported: the maker refuses it (no stage's light `44503` moves).
    - Proof: tools/wwe13/stands.py (light_tint, card_colour) == test/wwe13_stands_test.cpp, every seat's card colour, stages
      0030 and 0047; WWE '13 in Dolphin (a breakpoint at 801043B0, the tint's three integers): 160, 160, 160 in Raw '98's and
      WrestleMania XV's matches, slot 7 = 0x3E808081 x 3, 0x808E5AB8 = 128.
    - WWE '13's **entrances** play their own light motions over slots 0-7 (pac/evt/evtmot.pac, by wrestler and cut: Punk's
      Raw '98 entrance gives slot 7 (73, 66, 84), a tint of (164, 161, 170) -- the value step 4 measured in a save state taken
      in an entrance). Our game runs No Mercy's entrance, so the stands keep the match's light.
    - The same light model holds the lit parts' lights: `l(44600)` / `l(44601)` (part 50001) are its lights `44600` (255 grey)
      and `44601` (128 grey), which WWE '13 puts in slots 9 and 8 for a Raw '98 match. Not ported yet (the arena's lit draws
      still take part 60100's set, with the channel's provisional scale of 2): a separate item. Part 31010 is a second light
      model (the same lights, warmer colours); an exhibition match loads 30000.
  - **Not ported, on purpose.** The thinning for 3+ wrestlers (the update's half rate, +0x470, and the levels 1 / 2 grids,
    600-card cap and 12 targets): a Wii performance rule, and the project's decision is the full crowd always. WiseAudience
    (entries 6..16) and the chooser's modes 0 / 3: not in an exhibition. The PAL rule of 806F8F0C (80006CA0 == 4: top x
    0.909): not this game's.
  - **Proved.** The C++ equals its twin `tools/wwe13/stands.py` (made of the proved twins crowd_fill / excite / motion /
    body, in the C++'s order, with crowd_fill's new `face`) number for number on Raw '98: the stands built twice (the
    counters 200 / 82 after), then 600 updates with the camera at eight places round the ring in turn -- every body's motion
    and every posed point every 25 updates, every seat's word (its facing) at the end.
  - **In the game (QA, a fresh install with the disc, the arena and its stands made at its first start):**
    `wwe13_raw98_view_wide`, `wwe13_raw98_view_ringside` and `wwe13_raw98_stage_p1` (player 1 at his controller) pass;
    3,924 seats in 18 groups, the stands built twice a match (the counters 100 / 169, then 200 / 82); the pictures' work
    in a Raw '98 match 0.52 ms a picture on average (0.79 at most; 0.44-0.55 before the crowd), 58-60 pictures a second
    from 30 game updates. **Stock parity** (origuse_walls_stock in lockstep, own installs): against the branch before this
    step (wwe13scale's pkg4, the same mod) every hashed structure agrees at every retrace, dumps_check finds no difference
    and the whole-memory compare (stack-pointer files, string pool) finds none; against the merge base with main
    (537126af) the differences are the branch's own from before -- mod pointers moved by its layout and the mod's
    folder-arena list holding the two arenas made from the disc.
  - **The Vulkan backend** has the same target 3 pass and texture -5; it is not part of the Direct3D 12 build these proofs
    ran on, and is compiled only where the Vulkan build (plume) is made: not yet checked.

  - **Step 5: the crowd's reactions (2026-11-30).** WWE '13's crowd is driven by four calls into its chooser (ported above):
    the start (the sides' star values), the crowd level (whom the crowd is on, 1..7), a reaction (kind, repeats, share) and a
    burst (on / off). WWE '13 makes them from its own data, keyed to its own moves and presentation, so they can't be ported
    as they are. No Mercy decides for itself when its crowd reacts; the game's own functions at those moments are taken over
    natively (`src/main/native/native_crowd.cpp`, `tools/lift/native_overrides.json`): each runs the game's original first,
    with the same arguments, then tells the crowd (`src/main/wwe13/wwe13_cheer.h`), and writes nothing of the game's.

    | No Mercy's own point | the event | WWE '13's call(s) |
    |---|---|---|
    | play_crowd_cue (func_80017568), cue > 0 | the animations' crowd moments, the entrance pop (0x4F) | a spot: burst(0), burst(1) 9 updates later (WWE '13's own spacing); a cue while a spot's burst(1) is still to come joins it |
    | show_hud_message_801448E4 (func_800E14C8) | the near fall (kick-out at two, a partner's save) | reaction(3, 2, 40) |
    | award_move_spirit (func_8011CF9C) | a landed move or taunt: the move record's byte 7 (the spirit it gives) | 5-7: reaction(1, 0, 30); 8-10: reaction(2, 1, 40); 11-15, or 8+ with SPECIAL! ready: burst(1) + reaction(3, 2, 100) |
    | add_to_spirit (func_8011D05C) | SPECIAL lit | reaction(2, 1, 40) + the crowd level |
    | show_rope_break_message (func_800E14A8) | the rope break | reaction(1, 0, 20) |
    | eliminate_wrestlers (rw_80118A20) | the match's end (its result put up) | burst(1) + reaction(3, 2, 100) + the crowd level (no winner: 2) |
    | play_entrance_music (func_8010B5BC) | a man's entrance (his song's start) | the crowd level |

    The values are the ranges WWE '13 itself sends (its traced exhibition and its AUDE/CTRL rule records); nothing is tuned
    to a look. **The near fall is not cue 0x49**: run_pin_count plays its sound 0x49 straight (play_wrestler_sound under
    0x100), and cue 0x49 is an ordinary animation crowd moment (`tools/wwe13/nm_cues.py`, the census: 2,845 of No Mercy's
    5,787 animations carry a crowd cue; 0x47 1,315, 0x49 1,167, 0x46 522, 0x45 384, 0x48 311, 0x4A 142, 0x4E 83, 0x4F 18).
    No Mercy's own crowd (its sounds) is untouched: the WWE '13 crowd answers the same events.
  - **One star value for every man, for now** (`wwe13_cheer::NEUTRAL_STAR`, 70: the mean WWE '13 computed for its traced
    exhibition). The start is WWE '13's with both sides 70; the crowd level is WWE '13's own rule (803210D4: tier 2 at 16 or
    more) -- level 3, the hot crowd WWE '13 gives every man of its. Per-wrestler star values from the folders and faces /
    heels were built and proved on the side branch `wwe13stars` and are parked: a later item.
  - **The crowd's motions, named** (offline strips of WWE '13's own motions on body 0): 14001 seated calm, 14002 seated
    clapping, 14003 standing, 14004 standing clapping, 14005 fist pump, 14006 / 14007 the long arms-up cheers, 14008 / 14009
    the heel side (jeering, pointing), 14030-14038 assorted big reactions, 14500-14505 applause.
  - **Proved.** Tool-only: `tools/wwe13/cheer.py` == `test/wwe13_cheer_test.cpp` (600 scripted events: every kind, spots that
    join, every excitement band's edges); `tools/wwe13/stands.py --match` == `test/wwe13_stands_test.cpp` with 48 events
    over 600 updates (every body's motion and every posed point; without events too). **In the game** (a fresh install with
    the disc, `wwe13_raw98_stage_p1`, player 1 at his controller, PASS): the QA log's `[crowd]` lines (WCW_QA_STATE) through
    `cheer.py --log` -- for each of the match's three builds of the stands, the events the game's own functions gave (92
    cues, 55 landed moves, 2 SPECIALs, the end) made into the same calls as the twin, update for update, and the start and
    those calls through WWE '13's chooser twin (proved against WWE '13 itself) give the game's motion sets body for body
    (206, 139, 12: ALL THE SAME). Rates over 3.8 minutes: 4.4 reactions, 22.1 spots and 0.8 level calls a minute (WWE '13's
    traced exhibition: 13.5, 4, 2 in 1.26 minutes) -- reported, not tuned. The pictures' work 0.48 ms a picture on average
    (0.86 at most; step 4: 0.52). **Stock parity** (origuse_walls_stock in lockstep, fresh install): against the branch's previous head (w13c_C) every hashed structure
    agrees at every retrace both have (25,210), dumps_check finds no difference (102 dumps), and the whole-memory compare finds
    none (game words, mod bytes, heap, stack-pointer files, string pool: 0 differences no map explains). The overrides call
    the game's originals and write nothing of the game's.

  - **Step 6: the ringside fans (2026-11-30).** Besides the bowl's cards, WWE '13's `CStageAudienceManager` seats the front
    rows round the ring with whole 3D people: the same six audience bodies the bowl's 18 pictures are rendered from, each
    drawn in full at its seat, posed as its body is posed this update. Ported (`src/main/wwe13/wwe13_ringside.{h,cpp}`; its
    twin `tools/wwe13/ringside.py`; the test tool `test/wwe13_ringside_test.cpp`):
    - **The seats** are the stage's text part 21100 (80119928): rows `%c(%f,%f,%f,%f)` (a row letter, its first seat's x and
      z, the step from seat to seat), then `[g] n` groups of 3 n members (`C02` = row C, seat 2; `C02(b07)` holds sign 7);
      a member's place is the row's first seat + the seat number x the step, on the floor. Any stage with a part 21100 gets
      its fans; one without has none, as in WWE '13. The maker keeps the file as it is (stands.w13d chunk `SEAT`, maker 9)
      and the game reads it with the port at every stage build.
    - **Turned and shaded** after the read (80102F58): each member of groups 0-5 faces the ring's centre (the bowl's facing,
      `wwe13_crowd::facing`) and takes the bowl's distance shade (`wwe13_crowd::shade`) in all three colour bytes. A match's
      point to face (80104C60, set by 8011A9D8 from WWE '13's presentation) stays the centre in play (measured in WWE '13's
      own match); at its entrances it is the entrant -- not ported, No Mercy's entrance is its own.
    - **Drawn** (801051A0 -> 80104950) with the stands' crowd piece, after the cards (`arcade_view.cpp` w13s_ringside):
      groups 0-5, the first third of a group in its body's picture a, the next b, the last c; each member the whole body as
      posed this update, turned about y by its facing, at its place, put in No Mercy's world as the arena's pieces (the half
      turn about z, the arena's scale); unlit, its colour each channel's shade byte x the stage's light tint >> 8, doubled
      (80102B58), times the picture; depth tested and written; the picture's alpha kept from 1 up (GX greater-or-equal).
    - **Play is not touched.** The fans are pictures only: no collision, nothing of the game's memory. On Raw '98 all 156 sit
      behind the barricade's faces (at the arena's 0.95: the sides beyond x 665 by 95 or more, the far end beyond z -893, the
      aisle end beyond z 665 and at least 104 outside the aisle's walls at x +-200, all before the stage's deck at z 2405).
    - **Not ported:** the signs (80102BD4, only in motions 14006 / 14007: WWE '13's own superstars' signs -- ported since, for
      No Mercy's men: "The crowd's signs" below), the per-group frustum cull (8010402C: a draw saving with no visible effect;
      the graphics card clips), the thinner seat files of WWE '13's lower crowd levels (21101 / 21102: the full crowd always).
    - **Proved.** Tool-only: `ringside.py` == `wwe13_ringside_test` on stages 0030, 0047, 0004 and two synthetic edge files;
      against WWE '13 itself (Dolphin memory captures of the member array) 156 / 156 members the same -- place, word, sign --
      in Raw '98's match, and 156 / 156 turned toward the entrance's target (`--turn`). `stands.py --check` (50 updates) ==
      `wwe13_stands_test` with the ringside key: counters, words, colours, ringside members and posed frames the same.
      In the game: `wwe13_raw98_view_ringside`, `wwe13_raw98_view_wide` and `wwe13_raw98_stage_p1` (player 1) on a fresh
      install with the disc; the fans' brightness in the ringside view 31-33 (mean luminance) against WWE '13's 30-34 for its
      front rows in a Raw '98 match. The pictures' work in the player-1 match 0.54 ms a picture on average (0.77 at most;
      step 5: 0.48), about 36,000 triangles a picture on average (step 5: 15,000). **Stock parity** (origuse_walls_stock in
      lockstep, fresh install): against the branch's previous head every hashed structure agrees at every retrace both have
      (25,209), dumps_check finds no difference (102 dumps), and the whole-memory compare finds none (0 differences no map
      explains).

## Every piece the stage draws (2026-12-01, Raw '98's missing barricade corners)

Raw '98's barricade had a gap at each of its four corners. The cause was the arena maker's reader, not the data: the corners
are their own parts (190-193, `ar_fence`), and they are **skinned** meshes -- a layout the maker couldn't read, so it left
them out without a word. The maker now reads every mesh layout and takes WWE '13's own rules for which parts a stage draws
and where:

- **The mesh layouts** (`tools/wwe13/yobj.py`, `wwe13_arena.cpp` read_yobj; checked on every stage of the disc). A mesh's
  u16 at +4 says how it is laid out: bit 0x200 skinned, bit 0x4 a colour index in each strip entry, bit 0x2 a uv index.
  Rigid meshes come as 0x6 (point, colour, uv: the old reader's only layout), 0x2 (point, uv: WrestleMania XV's parts 66 /
  67, Extreme Rules' 72, SmackDown '99's 80 ...) and 0x0. Skinned meshes are 0x203 (the audience bodies, the ring's ropes,
  turnbuckles and mat) and 0x207 (the barricade's corners: with colours): s16 points and normals (a normal's three s16
  stored z, x, y -- found at step 9, measured against the faces round each vertex of every skinned part: before, the corners
  were lit with their normals turned), runs of vertices by bone,
  uvs with their own fraction bits (`wwe13_body`'s layout). A stage's skinned part is drawn in its **bind pose** -- every bone
  at rest -- as WWE '13 draws it until something moves it (the corners' three bones bend only when the barricade is hit:
  `CStageBarricade::Action`, not ported).
- **Which parts are the stage's models.** WWE '13's stage loader (main.dol 8013994C..80139980) makes a model of each part
  0 .. 198 the stage has (the loop's own compare, 0xC7), into the stage's model array (+0x2360, one word a part). Parts from
  199 on belong to other systems: the ring (950-964, 2710 / 2720 -- No Mercy's ring stays), the Titantron's movie screens
  (803 / 808), the ring's centre cross (31000), blood (32000), the weapons' shadow (2050), the crowd (20000 on). So the maker
  makes parts 0 .. 198 only. (Before, it made every rigid part it could read: the ring's turnbuckle part 964, `ar_tb`, was drawn
  at the ring's centre, under the mat.)
- **Where the barricade's corners stand.** After the loader, WWE '13's barricade (80139E88) makes, for i = 0..3, a
  `CStageBarricade` of model 190 + i -- with model 194 + i, a sign on that corner, where the stage has one -- placed at the
  i-th entry of a table of four `(x, y, z, 1)` in the program (0x808302F0: (+-561, 0, -560) at the far end, (+-532.9, 0, 560)
  at the aisle's), a translation only. The corners' own points are round their part's origin (a quarter circle of radius
  140-170), so this is what puts them at the barricade's ends.
- **"e" parts** (part 50001: shown in events only) are never made into the arena: WWE '13 doesn't show them in a match (no
  Raw '98 part has it; 16 parts of other stages do).
- Every number is read from the player's own `sys/main.dol` (the stands' `"program"` in the recipe), each the immediate of the
  instruction that uses it, the rest of that instruction checked (`wwe13_arena::stage_rules`; the twin's `stage_rules`): the
  loader's 0xC7, the model array's base, the corners' and signs' model words, the table's `lis` / `addi`, its count 4 and its
  stride 0x10. An arena isn't made without them (maker version 10).
- **Proved** (tool-only): `arena_pack.py --dol` == `wwe13_arena_test dol=` byte for byte on Raw '98 (0.95, no fit), WrestleMania
  XV (its recipe's fit) and stages 0002, 0004, 0016, 0025, 0029, 0078. Raw '98: +192 triangles (the four corners), -46 (part
  964). Offline views of the made file: the corners close the barricade where the straight runs end, at both ends.
- **Still not drawn, and why** (other systems than the stage's models): the Titantron's movie screens (803 / 808, the video;
  the stage's own still picture `raw_titan01`, part 84, is drawn; since step 13 the movie screens are made: "The Titantron's
  screens" below), the `HMD` parts (995 / 996 / 997 / 999, 10060, 10320: the
  light flares' and shafts' data), the shadows the "p" parts cast. Each is its own system to port.

## The far crowd as cards (2026-12-01): a deliberate difference from WWE '13

WWE '13 fills its arena in three tiers: the 3D fans at ringside (step 6), the card crowd over its stand quads (steps 1-5),
and a lowest tier of painted people -- rows of 2D people standing on the steps of the corner sections (`fleet_2d_audi`, Raw
'98's part 16) and a crowd photo over the upper deck's slope (`st_sheat02`, part 17). Ultimate No Mercy replaces that lowest
tier with more of the card crowd: its places get real, animated cards, and the painted tier is **not made** (not hidden, not
covered: the arena's pieces never hold it).

- **The recipe's `"far_tier"`** (`assets/wwe13/arenas.json`): the painted tier's pictures by name (`"audi"`, `"sheat"`: the
  same names in every stage measured -- 0004, 0029, 0030, 0047) and the stage's own seat picture (`"seat_picture"`:
  `fleet_sh2`, the empty seat rows its lower bowl is drawn with).
- **Its places become stand quads** (`wwe13_arena::make_picture`'s far rows; twin `arena_pack.py --far`). Its triangles, in
  the order the stage has them, are paired into quads (two sharing an edge, both standing or both sloped: the first later
  one that fits). A **standing** quad (a row of 2D people on its step: its normal more level than not) becomes one row of
  seats along its foot (WWE '13's quad with its last row's edge one unit toward the ring: one row). A **sloped** quad (the
  upper deck) becomes a quad from its back (higher) edge to its front edge; a lone triangle from its level edge to its apex.
  Each is written as a line of the stage's own stand-quad text (part 21201's: x z height a corner, WWE '13's units / 10) and
  the stands file (`wwe13_stands::make_file`) fills them after the stage's own quads, with WWE '13's own fill (801034C8:
  its spacings by height and depth, jitter, stagger, the 18 groups, the shuffle, the distance shade, the facing to the
  camera, the 18 pictures of the six bodies). Raw '98: 149 more quads, 3,781 more cards (7,721 in all; 3,940 before).
- **The upper deck keeps its surface:** its slope is drawn with the stage's own seat picture in place of the crowd photo,
  at the size the stage itself draws that picture (the mean world length of one uv unit along u and along v over the
  triangles the stage draws it on), u along the row and v down the slope. The 2D rows' steps are the stage's own seat rows
  already.
- **Two limits of WWE '13's own structures, lifted for this tier only:** its member buffer (5,040: the stage's own quads
  never reach it; with the far tier the stands hold up to four times that) and the word's section byte (WWE '13's stages
  have fewer than 256 quads; the far tier's quads past 255 share 255 -- the section is only WWE '13's per-section cull,
  which the graphics card does here). WWE '13's own members are made as before, bit for bit (the fill runs the stage's
  quads first).
- **The walk** still takes the painted tier's triangles as the crowd's (wwe13_walk: what stands in a man's way): the
  seats are still there, now with cards.
- **Proved (tool-only):** `arena_pack.py --far` == `wwe13_arena_test far=` byte for byte (the pieces and the far rows) on
  0030, 0047, 0004, 0016, 0029; `stands.py --far` == `wwe13_stands_test far=` on Raw '98 (600 updates, eight eyes: counters,
  words, colours, ringside, every pose) and on WrestleMania XV (100 updates; 8,391 cards in 331 sections). Without
  `far_tier` both makers give the same bytes as before.

## The ring area round No Mercy's ring (2026-12-01)

No Mercy's ring stays exactly as it is (its size, ropes, collision, camera, play). It is smaller than WWE '13's at the men's
true scale, so with everything outside at that scale the floor between No Mercy's ring and WWE '13's barricade was wider
than WWE '13's own. The ring area is now fitted round No Mercy's ring so that the distance from the ring to the barricade
is WWE '13's own, at the true scale.

- **Measured** (WWE '13's units; No Mercy's after the 0.95 of the true scale): WWE '13's ring edge at 335 (its ring's base,
  `ar_rnd`; the posts at +-321), No Mercy's at 280 (the yardsticks of "The outside at the men's true scale"); WWE '13's
  barricade's inner faces at 700 (the sides and the aisle's end) and 940 (the far end), its outer faces 730 / 970.
  WWE '13's ring-to-barricade distance: 365 at the sides and the aisle's end, 605 at the far end -- 346.75 and 574.75 at the
  true scale. Ours before: 665 - 280 = 385 and 893 - 280 = 613, 38.25 too wide on every side. Now: the barricade's inner
  faces at 626.75 / 626.75 / 854.75 (346.75 / 346.75 / 574.75 from No Mercy's ring, WWE '13's own).
- **How** (the recipe's `"ring_fit"`, `wwe13_arena.cpp` ring_fit; twin `arena_pack.py --ringfit`): every point of the ring
  area -- inside the barricade's outer faces and no higher than 150 above the floor (the barricade, its corners, the
  ringside mats `ar_dm`, the floor under the ring `ar_rnd`, the timekeeper's chairs and table, the floor's nearest points)
  -- is moved, each axis apart: up to the aisle's half width (200) as it is (the aisle's opening keeps its width); from
  there to WWE '13's ring edge squeezed onto No Mercy's (under No Mercy's ring, unseen); from the ring edge to the outer
  face moved in whole by the difference (40.26 of WWE '13's units). Everything keeps its true size; outside the box nothing
  moves (the floor's triangles between stretch). The light truss over the ring is higher than the box: it stays.
- **The collision** follows (the recipe's `"walls"`): x 530 -> 627, +z 530 -> 627, -z 690 -> 855 (step 3d's own copies of
  the barricade), and **the arena's own walk** starts at the new barricade face (`"mouth_z"` 627; wwe13_walk makes it from
  the moved pieces: its aisle walls from the new mouth, the stage's front 2407, the arrival 3027 -- the walk's own grid,
  anchored at the mouth, gives these two units apart from before).
- **The ringside fans stay where WWE '13 seats them** (part 21100: the side rows at 800 and 900, the far rows at 1040 and
  1140). The space between the moved barricade and the first row grew from WWE '13's 70 to 110 (WWE '13's units): less
  than one more row at WWE '13's spacing (100 between rows, 70 from the barricade). **No row was added**: see "Open".
- **Checked offline:** with the arena's own walk and the moved walls, no place a man can stand (inside the barricade less
  his body, or in the aisle's corridor) is nearer than 145 to any of the 156 fans' seats (125 before).
- **Proved (tool-only):** `arena_pack.py --ringfit` == `wwe13_arena_test ringfit=` byte for byte on Raw '98 and WrestleMania
  XV; without a ring_fit the bytes are as before. QA's Raw '98 scenarios take the new faces (`wwe13_raw98_barricade`: the
  -z side walked at -855, nobody past |x| 667; `wwe13_raw98_walk`; `wwe13_raw98_sidewall`).
- **Open (the owner's call):** another front row of ringside fans does not fit in the freed space at WWE '13's own spacing
  (40 freed; a row needs 100 plus 70 clear of the barricade). Recommended: keep WWE '13's rows as they are. Other ways: move
  the existing rows in with the barricade (WWE '13's 70 clearance kept; nothing freed), or a new row packed tighter than WWE
  '13 seats its rows.

## The stage's light, as WWE '13 sets it (2026-12-01, maker 13, the pieces file's version 5)

Traced in WWE '13 running Raw '98 in a match (an emulator, research only): every GX call of a frame -- each display list, each
immediate draw, each texture and light load -- with the GX library's own state block (its shadow of the channel, TEV, blend and
depth registers) and each list's own register writes, so every stage draw's complete set-up is known. Then the code that makes
that set-up was read. What it showed:

- **Every stage part is lit, not only the `l(n)` parts.** For each stage model (806F1580 -> 806E34D0, called by the stage's draw
  8013C430) the colour channel COLOR0 is: lighting on, the material colour from the points (their mesh's colour array, as it is),
  the ambient from a register, lights 0-2, diffuse clamped, no attenuation. One TEV stage: the picture x the lit colour (x1, no
  scale), alpha the picture's alone. No material colour is used and nothing is doubled: the earlier x2 and "times the material's
  first colour" were guesses, and wrong.
- **The lights** (806F28A0, the model's light set, from the light manager that 8070A8C4 fills each frame from the light block
  0x809704B0): the stage light model's nodes 44500, 44501, 44502 (part 30000; slots 4-6 of the block, 80741254 names slot k's
  node 44496 + k). Each light's colour is the node's colour clamped to 0..1, x 510 for lights 0 and 2 and x 255 for light 1
  (806F2AC0 / 806F2AC8, `cmplwi r25, 1`), clamped to 255 and truncated: Raw '98's are (128, 128, 128), (111, 111, 111) and black.
  Each light's direction is (0, 1, 0) turned by its node's turn track (807736xx: the light motion's matrix applied to (0, 1, 0)):
  44500 turns 45 degrees about x (its key 0x20000000, a binary angle) to (0, 0.7071, 0.7071); 44501 and 44502 stay (0, 1, 0). The
  GX light is placed at 1e6 along it, (-x, y, z) x 1e6 (806F299C / 806F29AC) -- **in the camera's space**: the stage's normal matrix
  is the camera's own turn (traced: the normal matrix loaded for a stage draw is the position matrix's rotation), so the lights
  turn with the camera -- one from above and behind the viewer, one from straight above it. Every stage of the disc has the same
  turns.
- **The ambient** is the light model's node 44503 colour (slot 7) x 255 (806E7E30), x 2 (806F2D78), clamped and truncated: Raw
  '98's (128, 128, 128). A part with `l(n)` (8013C430 -> 80138FCC, before its draw; put back after it, 8013C70C) takes node n's
  colour instead, so the same rule makes its ambient: Raw '98's 44601 (0.502) and 44600 (1.0) both give white. So the ad boards
  (part 20), the slope glows (67 / 68) and the beam glows (81-83) show their own colours, and everything else is shaded by the two
  lights over an ambient of half. (8013F38C gives each distinct `l(n)` of the stage's models a slot, at most 20; a node the light
  model doesn't have gives no light.)
- **Measured against WWE '13's own registers** (the emulator trace of a Raw '98 match): light 0 colour 808080 at (0, 707106.8,
  707106.8), light 1 6F6F6F at (0, 1e6, 0), light 2 black; ambient 808080 for the barricade, the floor, the stands, and FFFFFF
  for the ad boards and the beam glows -- the pieces file's numbers exactly.
- **What wasn't the stage's:** part 60100 (three lights and an ambient, the file's light set in versions 3 and 4) is the light
  block's slots 0-3 -- the characters' and crowd's lights in a match, not the stage's.

**Ported** (`wwe13_arena::light_rules`, every number read from the player's `sys/main.dol`: the immediate of the instruction that
uses it with the rest of the instruction checked, the floats from its small-data constants; `make_picture`; twin
`tools/wwe13/arena_pack.py`): the pieces file keeps each point's own colour and normal, each draw's ambient register, and the three
lights' colour registers and places in the camera's space. The native view (`arcade_view.cpp` w13_lit) lights each point at
each update as GX's channel does, with the node's own matrix (the camera's): per point, the ambient plus each light's
round(max(0, N . L) x its colour), clamped to 0..255, then the point's colour x (lit + lit >> 7) >> 8 (the integer channel as
the Wii's hardware -- and Dolphin's emulation of it -- has it). A light model whose colour or turn changes over its keys, or with a
second turn, isn't ported: the maker refuses it (none on the disc).

**The pictures** (the trace's texture loads): every stage picture is sampled with GX's mode 0x200095 / max LOD 0 -- wrap repeat,
bilinear, **no mipmaps**, LOD bias 0, no anisotropy; the audience bodies the same; the crowd cards clamp, bilinear, no mips. The
native view made every picture's smaller versions and sampled them trilinearly (softer at a distance than WWE '13): an arena's
pictures and the audience bodies' are now one level (NewTex::mips, both backends). They are decoded as GX's hardware decodes them
(tpl.py and the maker): 5- / 6- / 3-bit channels widened by repeating their bits, CMPR's in-between colours 5/8 + 3/8 (not thirds)
and, where a block has a see-through texel, that texel keeping the halfway colour instead of black -- before, filtered cut-out
edges (fences, glows, truss) were darkened by the black. The pictures are WWE '13's own, at their full size (16 x 64 to 256 x 256).

**What WWE '13 draws in a Raw '98 match, all of it** (one traced frame, every draw by its caller): the stage's models (display
lists, 8013C430), the ring (No Mercy's stays), the 18 crowd pictures, the cards and the ringside fans (ported, steps 1-6), the
crowd's signs (80102BD4: not ported, no No Mercy equivalent), the wrestlers and their shadows, the HUD logo. **No fog** (GXSetFog
is called only by GXInit, with no fog), **no screen pass** (no full-screen draw, no copy but the crowd's targets), no camera flashes
or lens flares besides the stage's own added parts (the beam glows and flares 81-83 and the slope glows 67 / 68, ported, added
and lit as above). The particle pack (pac/prtcls.pac) drew nothing in the traced match frames: it is event-driven (not ported:
its own system). The Titantron's screen in a match is the stage's still picture (`raw_titan01`, part 84, ported); its movie
screens (parts 803 / 808) belong to the entrances.


## Why No Mercy's own arenas look livelier, and what WWE '13 has for it (2026-12-01, for the owner's decision)

Compared from the same matches (No Mercy's stock RAW IS WAR arena, origuse_walls_stock; the ported Raw '98; WWE '13 itself):

- **The light.** No Mercy's arenas are evenly bright: every surface at its baked colour, the crowd and the set fully lit.
  WWE '13's arena is deliberately dark -- an ambient of half and two camera-fixed lights -- a TV look in which the ring and
  the men stand out. The port now has WWE '13's own light (above), so it is darker than No Mercy's arenas by design.
  *Question:* keep WWE '13's light as it is? *Recommended:* yes -- it is WWE '13's look, and the reason the earlier version
  looked flat was its guessed x2, not WWE '13.
- **The crowd.** No Mercy's crowd is photographic, saturated and dense, with many signs held high; WWE '13's card crowd is
  dimmer (its stage tint, 160 / 256) and its front rows hold signs only in WWE '13's sign motions, with signs made for its own
  roster (80102BD4, pictures per match). *Question:* port WWE '13's sign system (its own sign pictures, shown by its motions
  14006 / 14007) for the men WWE '13 has, generic signs for the rest? *Recommended:* yes, as WWE '13's own system with its
  own pictures; no signs copied from No Mercy.
- **The Titantron.** No Mercy's arenas play video on their screens during the match; WWE '13's Raw '98 shows its stage's
  still picture in a match and plays video only in entrances (its movie screens, parts 803 / 808, another system).
  *Question:* give the Raw '98 screen the arena's own video in a match as No Mercy does? *Recommended:* not now -- it would
  put a No Mercy feature into WWE '13's arena; port WWE '13's own movie screens for the entrances first.
- **The set's lights.** No Mercy's sets have bright light panels; WWE '13's set has its own added glows and flares
  (parts 67 / 68, 81-83), drawn here as WWE '13 draws them. Nothing more of WWE '13's exists in a match (no fog, no screen
  pass, no lens flares; its particles are event-driven).
- **Textures.** No Mercy's pictures are tiny (32 x 32 - 64 x 64) but saturated; WWE '13's are larger and now drawn at full
  sharpness (no mips) and decoded as the hardware does. No gap here.

## Step 7 in the game (2026-12-01)

A fresh install with the disc (the arenas made at its first start; the game's own arena.w13 and stands.w13d the same bytes as
the twins'): `wwe13_raw98_view_wide` and `wwe13_raw98_view_ringside` (the corners, the far crowd as cards),
`wwe13_raw98_barricade` (player 1: the -z side walked at -855, nobody past |x| 667; the farthest sample 651, a strike's slide
as before), `wwe13_raw98_view_ringside` and `wwe13_raw98_stage_p1` (player 1 up the ramp onto the deck from the new mouth)
pass. The pictures' work in the player-1 match 0.57 ms a picture on average (0.81 at most; step 6: 0.54), 58.6+ pictures a
second, about 42,000 triangles. **Stock parity** (origuse_walls_stock in lockstep, fresh install) against step 6's head:
every hashed structure the same at every retrace both have (25,207), dumps_check no difference (102 dumps), and in the
whole-memory compare game memory, heap and stacks the same; the only words that differ are the mod's arena.o
`folder_arenas` (303 words: Raw '98's walls record, 665 -> 627 and 893 -> 855 -- this step's own change).

## Step 8 in the game (2026-12-01): the stage's light

A fresh install with the disc (maker 13: both arenas made again; the game's own arena.w13 the same bytes as the twin's for Raw
'98 and WrestleMania XV): `wwe13_raw98_view_wide`, `wwe13_raw98_view_ringside` and `wwe13_raw98_stage_p1` (player 1) pass. The
pictures' work in the player-1 match 0.60 ms a picture on average (0.75 at most; step 7: 0.57 / 0.81), 60 pictures a second,
about 54,000 triangles; the lists' reading, where the points are lit, 1.6 ms an update (1.0 before), off the picture's thread.
Brightness depends on the view now, as in WWE '13 (its lights turn with the camera): the ringside floor 33 (mean luminance) here
against WWE '13's 37 from a similar low view and 21-24 from its higher match views; the barricade's face 9-16 here, 12 in WWE '13.
**Stock parity** (origuse_walls_stock in lockstep, fresh install) against step 7's head: every hashed structure the same at
every retrace both have (25,207), dumps_check no difference, and the whole-memory compare 0 words no map explains.

## WWE '13's ring on No Mercy's (2026-12-01, step 9; maker 14)

No Mercy's ring keeps its size and its play: its ropes (their bones, bends, pushes and holds), its collision, its camera, the
men's places on the apron and the turnbuckles, its bounce. What is seen of it is WWE '13's: the mat, the four aprons, the posts,
the turnbuckle pads and the turnbuckles' hardware, and the ropes' colour. Made by the arena maker from the player's own disc for
any WWE '13 arena whose stage has the ring's parts (every stage of the disc has the same eleven: Raw '98, WrestleMania XV ...).

- **How WWE '13 builds its ring** (read from its program, not by eye; `wwe13_arena::ring_rules`, its twin `tools/wwe13/ring.py`):
  its ring object (8013F858, `CStage`'s ring set-up) makes models of the stage's parts 950 (the ropes, 12), 952 (the turnbuckles'
  hardware, 12), 964 (the pads, 12), 953 (the mat), 951 (the post, drawn four times) and 2710 / 2720 (the aprons of sides 0 and 2,
  1 and 3). Its draws place them each frame: the mat where its own bones put it (top at 120, edge +-311.9); an apron at the i-th
  place of a table of four (0x8082D3B0: 332 from the centre) turned i quarter turns (800D47F0); the post turned a quarter turn a
  corner, its mesh on its own bone (`bone01`: (-321, -111, -321), 45 degrees); for each corner and rope (800D1A44) the pad's bone
  at the rope's corner point turned (pi/2) ((corner + 1) mod 4) + 3 pi / 2, and the hardware's two bones turned the corner's turn
  (0x80873440), one at the rope's corner point, the other at the corner's post (0x80873400: (+-320, -120, +-320)) at the rope's
  height. The ropes are a rope object's loops (CRope, physics); their corner points at rest (+-288, 154 + 42 r up, +-288).
  A rigid mesh of a skinned model has its points in one bone's frame (the mesh's u16 at +2): the post's and the pads'.
- **How it is put on No Mercy's ring** (the recipe's top-level `"ring"`: No Mercy's mat edge 280 and height 90 -- its mesh
  0x55D --, its posts at 270 -- 0x54B --, its ropes' corner at 230 -- `set_up_ring_ropes` -- and heights 140, 175, 210 --
  0x80052888): the mat and the aprons scaled onto No Mercy's mat (280 / 311.9 across, 90 / 120 up); every corner part at the
  men's true size (the arena's scale) at No Mercy's own places, by WWE '13's own rules -- the post's centre on No Mercy's post,
  each pad and the hardware's rope end at No Mercy's rope corner at No Mercy's rope heights, the hardware's other end at the post
  (its two bones placed, its points following their bones as WWE '13's skinning does) -- so the men line up with them as they
  do with No Mercy's own corner. The post's height through the ring's height map (the floor, the mat and the three ropes onto No
  Mercy's; above the top rope at the true scale: its top 11 above the top rope, as in WWE '13). Lit as WWE '13 lights its ring
  (traced: the stage's channel, the material colour a register -- white --, the stage's ambient and lights). A skinned part's normals
  are stored z, x, y (measured against the faces round each vertex: 0.97-1.00 agreement on every skinned part of Raw '98); read
  as x, y, z the canvas faced sideways and came out grey instead of WWE '13's white (the barricade's corners, step 7, were lit
  the same wrong way until now).
- **Where it goes in the game.** The pieces file's draws name the ring's pieces (2 the mat, 3 the aprons -- in the world --, 4 a
  corner's post, 5 its pads, 6 its hardware -- in No Mercy's first corner's frame). The ring's own path
  (`native/native_arena_build_ring.inc`, tools/lift/arena_own_ring.py from the ring's two proved texts) gives the mat's group
  (0x8007A048) and the aprons' (0x8007A080) the arena's own records and a list naming their piece (`own_group_piece`), and each
  corner's three bones -- No Mercy's post, pads and straps -- a list naming the corner piece (`own_corner_part`): the game draws
  them with those bones' own matrices (the corner's turn, the ring's bounce), shows and hides them as it does its own; nothing of
  No Mercy's ring art is loaded. Each corner bone's one point is its piece's centre (the maker writes them into arena.json,
  `"corners"`): the game centres a bone's draw object on its points and draws it only when that centre is in view
  (draw_node_in_view), as with No Mercy's own corner meshes -- with the point at the ring's centre (a first try) a near corner
  was left out whenever the ring's centre was off the screen. Without `"ring"` in the arena's arena.json the ring path loads No Mercy's art, as before.
- **The ropes stay No Mercy's** (their four points round, bent and pushed and held by No Mercy's rope code) in WWE '13's rope
  colour: each point's colour (top, bottom, out, in) is the rope picture's (`ar_rop00`) row where WWE '13's rope mesh has that
  side (its v, averaged along the rope), lit as WWE '13 lights the ring for that side seen by a level camera outside the ring.
  The maker writes them into arena.json (`"ring": {"ropes": [...]}`); `build_ring_side_ropes` (func_80021F38) is a native
  override: its converted original for every other arena, and for one with its own ring art our own copy whose rope points are
  made by `own_rope_vertices` (build_rope_vertices' own steps, the same rand draws, the arena's colours). Raw '98's ropes: red
  (156, 27, 27) on top to (64, 6, 6) underneath; No Mercy's RAW IS WAR ropes were (160, 32, 32) to (16, 0, 0).
- **What stays No Mercy's, and why:** the ring's size and shape (its play: WWE '13's ring is larger for its men), the ropes'
  geometry and movement (No Mercy's rope physics is the game's), the floor under the ring (the arena's set already has WWE '13's,
  step 3). **Steps:** WWE '13's ring object makes none (they are not
  among its parts); the steel steps by Raw '98's ring in the pictures were there before this step and are left as they are. WWE '13's **rope shadows** (part 955, `ropeshad`, to its shadow system) are not
  made: the ropes are No Mercy's, which draws none.
- **A stage whose ring can't be made** (no ring parts, a mat with no shape: of the stages checked, 0025 and 0078) is made
  without it, its ring No Mercy's (the import report says why).
- **Proved (tool-only):** `arena_pack.py --ring` == `wwe13_arena_test ring=` byte for byte (the file and the rope colours) on Raw
  '98, WrestleMania XV and stages 0002, 0004, 0016, 0025, 0029, 0078 (scratch tool `ring\twins.sh`); without a ring the bytes are
  as before.

## Step 9 in the game (2026-12-01): WWE '13's ring

A fresh install with the disc (maker 14: both arenas made again; the game's own arena.w13 the same bytes as the twin's for Raw
'98 and WrestleMania XV, its arena.json's ropes and corners the twin's): `wwe13_raw98_view_ring` (a fixed camera at the near west
corner), `wwe13_raw98_view_ring_wide` (the whole ring) and `wwe13_raw98_stage_p1` (player 1) pass. The ring's look against WWE
'13's (the same disc in an emulator): the canvas white, the black RAW IS WAR aprons, black posts, the black WWE pads, the
turnbuckle hardware to the posts, red ropes. The "before" pictures: the same install with `"ring"` taken out of the arena's
arena.json (No Mercy's ring art, as test 6 drew it). The pictures' work in the player-1 match 0.55 ms a picture on average (0.75
at most; step 8: 0.60 / 0.75), 7,072 pictures of 9,000 (step 8: 7,095). **Stock parity** (origuse_walls_stock in lockstep, fresh
install) against step 8's head: every hashed structure the same at every retrace both have (25,208),
dumps_check no difference (102 dumps), and the whole-memory compare 0 words no map explains. (The same on the first build of
this step, before the two fixes below the ring's section: 25,210 retraces, 0 words.)

## The arena's functions out of the mod (2026-12-01, step 10)

Notes PLAN_step11 steps 11a-11d: every game function the mod still changed by editing its MIPS for the arenas
(mod/gen/patches.py) runs natively in the exe now, but for the five listed at the end. Each arena -- the game's ten, the arcade's
own, a folder's -- still reads its own data through them, as with the mod's edits.

- **Proved originals with their tables through a base** ("tier": "original", exe `native/native_arena_copies.cpp`): the crowd
  freed (func_8001D354, arena_lists), the close scene's breakable pieces put back, freed and shown (func_8001F088, 80020940,
  8002173C, arena_close), the announce table put back (func_8001B0B8, arena_table) and its break started (func_8001B08C). Each
  sets its base from arena.c's variable at its entry -- what the mod's edit read at that moment -- and runs the original (their
  proofs: identical machine code with the bases at their defaults, 200,000 random tests of the transformed text). The two
  table ones do nothing in an arena without a table, as the edits returned at their entries then.
- **Our own copies of the converted texts** ("tier": "native", `native/native_arena_copies.inc`, written by
  `tools/lift/arena_native_copies.py` from the proved texts), changed only where the edits changed them:
  - func_80021980 (a ring side's rope points) and the close scene's build, frame and build-again (func_8001F2D8, 8001FFA8,
    80020B58). The relocated-table transform refuses these four: m2c folds the bare `lui 0x8005` of a moved and of a kept
    table into one literal, 0x80050000, with the field offset after it. The script places each literal by the address it
    reads (the literal plus that offset) against the transform's own plan from the MIPS (`table_bases.plan`: the values the
    listed luis reach are moved, every other lui's are kept; in these four the two sets never share an address). Moved:
    4, 40, 16 and 48 literals; kept (the game's shared data): 0x80052850 (the ropes' heights) and 0x80051C7C..0x80051CB4,
    0x80055D80..0x80055DB8. Each copy's head lists every literal, the address it reads and where it went.
  - func_8001E488 (the table put right for the ring made again): its transformed text, the game's own "no table" test (rules
    0x100000 / the cage) also true for an arena without one -- what the edit or-ed in.
  - func_8001DA24 (the stage set freed): the arena's parts array and the count built (the arena's set can be larger than the
    game's 15-part array).
  - func_8000A470 (the nameplate font), func_8011D2F8 (the entrance effect sets), func_80116194 / 8011649C (the VS screen):
    their table by the venue byte is the arena's own.
- **Where the values come from:** arena.c's variables, as before -- the arena chosen and its data are still the mod's (11e) --
  told to the exe with the stage set's (`recomp_arcade_arena_build`, a table of 15 addresses now), from the first frame (the
  VS screen comes before the first arena is built).
- **Still the mod's edits, and why:**
  - func_8001B220 / 8001B3E4, the arena's build entries: arena.c hooks them to take the arena chosen (11e: the choice and the
    data into the exe), and the ring and stage as one area (11f, native since step 10 S3: below) is told there too;
  - func_8001DB4C / 8001DF38, the announce table's set-up and per-frame work: the mod's announcers, JR and King, hook their
    returns (hooks_recomp.c announce_on_table_setup / _frame) -- they move with the announcers;
  - func_80109F88, ovl_b's entrance step: its close-shot byte edit shares the function with the media's video step
    (logic.c entrance_video_step: media_video_select and FULL SCREEN TITANTRONS) -- it moves with the media. (Native since
    step 11: "The entrance's step picker, the exe's" below.)
- **The proof tool:** `lift.py origtier-release` refused func_8001C62C (already released) once the tree had the replay's
  lockstep mark in the runtime's eight thread / message functions (`CallSp call_sp_{ ctx->r29 }`, 608c32db): the read-set
  checker could no longer read those bodies, so every caller of osSendMesg / osRecvMesg took an unknown callee's reads.
  `tools/lift/system_reads.py` now reads that line itself (sp_value_only): a read of ctx->r29 whose value only initialises an
  object of a type defined in the runtime with no way to the game's memory is a read of sp alone, which is no parameter; the
  eight bodies' reads come out as they were before (a0-a2 / a0-a1 / a0 / none), derived from the source, and the release is the
  same text (35 functions, SHA-1 53a959d8).

## The ring and its stage one area, native (2026-12-01, step 10 S3; notes PLAN_step11 11f)

Every arena's ring and stage as one fightable area (data/ringstage/RINGSTAGE.md) was the mod's: mod/src/arena_ringstage.c and
13 MIPS edits in mod/gen/patches.py. It is the exe's now: `src/main/native/native_ringstage.cpp`, the C file deleted.

- **Our own copies of the converted originals** ("tier": "native", `native/native_ringstage_copies.inc`, written by
  `tools/lift/ringstage_native_copies.py` from candidates_orig.json's proved texts), changed only where the edits changed them:
  a man's pose lifted by the ground under him (func_8012F9CC: the y handed to func_80012130 plus his lift, the lift taken off
  what comes back) and the replay's pose the same way (8013140C); the count-out none past the old door line (801166B8); the
  shadows' height his lift (80014494, and 800E1E60's per-man height); the frame's camera (800E1E60: the ring's camera blended
  into the stage area's by how far up the ramp the men are, with the Guest Referee match a computer referees framed as the
  match between its competitors -- guestref.c's camera part, moved here); the door at the back of the stage opening only with
  someone else on the stage (80110D7C, else the game's own bounce, state 0x15); the CPU's back-to-the-ring not with his man up
  the aisle (800F6154); a weapon's height against the man's real height (80142B28, 80141508).
- **The way back from backstage** (func_800EDCF4's six-man tail, rw_800EDCF4, converted): an override of its original, then
  the ring's world backstage was entered from asked again where its stage is one area with it (the mod's edit there had
  replaced the tail call).
- **A fix on the way:** the mod's shadow height away from the map (backstage, or an arena with none) tested the man's z at
  0x800A1144 + 0xB24 x slot -- the stock game's place for that table, which the six-man engine keeps at 0x805254B4 (where the
  game's own func_800E1E60 reads it). The copy keeps the game's own test.
- **Still the mod's edits, as thin calls into the exe:** func_800F03F0 (the CPU's step) and func_80115000 (arrival in an area)
  are hooked by the mod's own features (hooks_recomp.c: the Royal Rumble's CPU eliminations, Survivor Series' teams_cpu_pre /
  dodge, any32's match_slots_cpu, apronaudit; the Rumble's match set-up), and a native override can't share a function with a
  hook. Their edits stay in patches.py until those features are native: 800F03F0's calls arena.c ringstage_ai / _ai_post ->
  `recomp_arcade_ringstage_ai` / `_ai_post`; 80115000's reads the arrival spots at arena.c `arena_arrive`, the place
  `recomp_arcade_ringstage_take` hands back (arena.c's arrive_spots, which the exe fills -- the game's table from the ROM, its
  first entry the arena's spot by the door at the back of its stage --, or the game's 0x8014638C with no map).
  func_80116CDC's edit (story.c story_co_call: a story's, Survivor Series' and the Rumble's count-out results) was listed with
  ringstage's but is the story's; it stays the mod's until those features are native.
- **The one handoff:** at every ring build arena.c tells the exe where the maps are (gen/arenas_walls.py write_ringstage:
  `xrs_arenas`, still in the mod's image with the rest of the arena data until 11e moves that data's home into the exe), the
  venue and the arcade arena in play: `recomp_arcade_ringstage_take`. A folder arena's own walk map is made in the exe
  (`native_arena_walls.cpp` arena_own_walk_map; `recomp_arcade_arena_ringstage` is gone); the arrival spots are the game's
  table read from the ROM. The mod's readers ask the exe: the Lumberjack match the floor's height
  (`recomp_arcade_ringstage_ground_at`), QA the stage's front and its state words (`_front`, `_qa`).

## The arena choice, the exe's (2026-12-01, step 10 S4; notes PLAN_step11 11e)

Which arena the next match plays in was the mod's (mod/src/arena.c: the arena picked, the one in play, its own copy of the
folder arenas filled through `recomp_arcade_arena_get`). It is the exe's now: `src/main/arcade_arenas.cpp`, "the arena choice".

- **The arena numbers:** 0-9 the game's ten (its venues), 10 + k the arcade's own k (the importer's list, romimport
  `ri_wmarenas.cpp` ARENAS: `ri::wm_arena_count`, and each one's source game, `ri::wm_arena_source`), then the folder arenas in
  the order the exe reads them. An arcade arena can be played only when its own game is in (the first start's extras bits,
  content\firstrun.json `extras_bits`, the ones it made the mod's tables with; the developer's own mod, with no
  firstrun\plan.bin beside the exe, has them all). A folder arena plays as the built-in one it is based on (one based on a
  number that isn't an added arena: the first of them; a "game_arena" one: the game's arena it names).
- **The interface** -- the one way the mod reaches the choice; mod/src/arena.c declares the imports, and every reader in the
  mod asks through arena.c's functions of the same meaning, none keeps a copy:
  `recomp_arcade_choice_count` (arena_count), `_there`, `_random` (arena_random), `_venue` (arena_venue), `_plays_as`, `_label`
  (a folder arena's own label), `_choose` (arena_choose), `_picked` (arena_picked), `_current` (arena_current: 0-9 the game's,
  its venue byte; 10.. the arcade's or what a folder arena plays as), `_file` (arena_file: a folder arena's own file while it
  plays, or its label for the ARENA page, copied where the mod asks) and `_frame` (once a frame, arena.c arena_frame: back in
  the menus after the match it was chosen for, the choice is cleared).
- **Its readers in the mod, and what removes each:** logic.c (QA's arena, the attract demo's, a story's, QA's state word) --
  QA's and the stories' code going native; commentary.c (the arena's lines) -- the commentary native; roster.c (the colour
  effects in an arcade arena) -- the roster native; tron.c (the screen's panels of the arena in play) -- the Titantron native;
  files.c (a folder arena's files in the game's file loader) -- the file loader native; arena.c itself: the ARENA page (it
  writes the choice through `_choose`; a mod page until the menu track moves it) and the arena's build data (arena_take,
  arena_scene, the tables by the venue byte, RAW IS WAR's fist screens) -- step 11e part B, the arena data and its build
  entries native.
- **The folder arena in play** (its picture, stands, ring, walls and walk for the native view and walls) is taken by the exe
  at every ring build from its own choice (`arcade_arenas_take_in_play`, first thing in `recomp_arcade_ringstage_take`):
  `recomp_arcade_arena_in_play` is gone, with `recomp_arcade_arena_count` / `_get` / `_file`, the mod's
  `plat_arena_folder_*` (hooks_recomp.c), its FolderArena table and extras.c `arcade_arena_needs`.

## JR and King, the exe's (2026-12-01, step 10 S5)

Jim Ross and Jerry Lawler at the announce table (No Mercy's own models of them, built outside the match's slots, seated behind
the table, posed every frame) were the mod's (mod/src/announce.c), run by two hooks on the returns of the table's own functions
and two MIPS edits of those functions (mod/gen/patches.py). They are the exe's now: `src/main/native/native_announce.cpp`.

- **The table's functions:** `func_8001DB4C` (the table set up with the arena) and `func_8001DF38` (the table every frame) are
  native overrides (tools/lift/native_overrides.json, "tier": "native"): each runs our own copy of the function's proved
  converted text (tools/lift/arena_native_copies.py -> native_arena_copies.inc: the table through the arena's base, the game's
  "no table" test -- rules 0x100000, the cage -- true for an arena without one, as the mod's edits made it), then JR's and
  King's own work: made anew for the scene (a model slot borrowed and put back, their looks unpacked on the game's stack as the
  game's own builder of a match's men does, their chairs), and every frame their pose, where they look, their draw order
  against the table, their own depth-buffer lists, their chairs.
- **What they read:** the options the mod keeps (mod.toml "announcers", and the QA ones as the mod's load_settings reads them),
  the commentary's speaker as the exe's own tick last found it, the arena's "no table" and table base as arena.c tells them
  (the build's told variables), the table top's wall record in play. Their data: `ann_slot.h` (mod/gen/mkannsave.py),
  `ann_poses.h`, `ann_chair.h`, beside the code.
- **The interface** -- the one way the mod's features that aren't native yet reach them; exe exports
  `recomp_arcade_announce_*`, declared in mod/src/arcade.h and made in mod/recomp/hooks_recomp.c as `plat_announce_*`:
  `_frame` (logic.c's frame: the table top's record, a man up on the table kept on it, them hidden with the table), `_file`
  (files.c, the game's file loader: the chairs' meshes, files 0xFFF0 / 0xFFF1), `_where` (story.c: their middle, for a story's
  close shot of them), `_owner` (tron.c, logic.c QA: whose a model node is), `_free`, `_zbuf_wanted`, `_zdl_orig` (tron.c: drawn
  as a Superstar by the ring's side without a table; their depth buffer cleared; the game's own list of a piece of theirs for
  the hard camera), `_qa`, `_listed`, `_table_qa` (logic.c's QA state words). What removes each: the frame's and QA's code
  going native (logic.c), the file loader native (files.c), the story runner native (story.c), the Titantron and hard camera
  native (tron.c).
- **Gone from the mod:** announce.c (its test camera, never theirs, is mod/src/qa_camera.c now), the hooks on 8001DB4C /
  8001DF38, their two MIPS edits (26 sites), commentary.c's `comm_speaker`, arena.c's `arena_has_table`; the test rig
  (ARCADE_TEST) has no JR and King.

## The entrance's step picker, the exe's (2026-12-02, step 11)

func_80109F88 (ovl_b, pick_entrance_step: each entrant's next sub-step -- the light, the wide shot, the full-screen video, the
close shot, the walk -- picked and set up) is a whole native override (`"tier": "native"`): `src/main/native/native_entrance.cpp`,
our own copy of its proved converted text (`native_entrance_copies.inc`, written by `tools/lift/entrance_native_copies.py` from
`candidates_orig.json`), changed only where the mod's two MIPS edits changed it:

- **The video step's test** (steps 4 / 10 / 16 / 22) asks the game's func_8010C998 entry for the entering Superstar's video, as
  the game does. The mod still answers that entry (its RECOMP_PATCH: media.c's media_video_select, which knows the videos past
  the game's and picks the arena's Titantron screen's video), so media.c stays the mod's. The answer becomes "none" with FULL
  SCREEN TITANTRONS off (the option read from the mod's settings at the step, as JR and King read theirs): the game goes
  straight on to the stage step and sets it up itself, the walk paths with it, as for a Superstar with no video.
- **The close shot's byte** (0x80106518, stored at the close shot; no code reads it) from the arena's own table: arena.c's
  arena_close_tab (3 bytes a venue), told to the exe with the arena's other variables (`build_vars`, now 17 words).

Gone from the mod: the 80109F88 block of `gen/patches.py` (both edits) and logic.c's entrance_video_step. Proof: lockstep
parity against the build before (703656a8) on entrances with the option off and on (a stock arena, an arcade arena, Raw '98).

## Entrances in the full arena (2026-12-02, step 11)

Each entrant's close shot (he steps out, the camera on one of five shots, the sparks, then his pose under his caption) shows the
arena in play -- its own stage, set, ramp, Titantron screen and crowd -- where the arena has a stage. No Mercy played that shot in
a separate close scene (a small stage set, "scene venue + 10", built over the ring arena at the entrances' start and shown in its
place); for those entrances it is no longer built or shown. `src/main/native/native_entrance.cpp`:

- **The frame.** The close scene's data -- the entrant's paths (ovl_b 0x8012E038: he starts at (0, -128) and walks toward -z),
  the camera's moves (ovl_b's table 0x80124148: the five close shots are page 1 to 4..8), the close scene's effect sets
  (0x80132CC0[venue + 10]) -- are in its own frame, its deck at height 0. No Mercy's own data relate it to the arena by a move
  (the stage's set of effects goes into the close scene 2600 along z, its height dropped). At the entrances' start the frame is
  placed on the arena's stage, from the arena's ring-and-stage map (`native_ringstage.cpp`: every arena with a stage has one):
  the entrant's second stop, (0, -512), 96 behind the stage's front, at the arrival line's x, at the map's ground there.
- **Its data, the arena's own.** Our own copies, in game memory of the exe's own, made for that frame: the camera's table (every
  move's place -- its x, y and z paths -- moved; the angles the game's), the scene paths 0..9 (moved), and the arena's entrance
  effect table (its close sets 10..19 moved). The game's own code runs on them.
- **run_entrance_step** (func_8010B778, our own copy of its converted text): step 1 builds the close scene only where the arena
  has no stage for the entrance (the ring alone) or the entrance starts on a story's close stage; steps 0x1F and 0x1E (a Royal
  Rumble leaves its entrances there) end the frame.
- **pick_entrance_step** (func_80109F88, our copy): the close shot keeps the arena shown and the close scene hidden; its effect
  sets are the frame's (`entrance_effect_sets_full`: our copy of func_8011D2F8, the stage's own set where it stands); the camera's
  table of moves is the frame's while the shot is on (its five shots, the stage phases' 4 -> 0xD and 4 -> 0x28, the caption), the
  game's again from the next step; scene paths read the frame's copy (func_8010EF5C, `scene_path_point`).
- **The men on the stage** (func_800E6274 / 800E5F64, our copies): during the close shot a scene actor's pose and shadow are
  lifted by the arena's ground under him (deck, ramp), as a man in a match is lifted; his place stays the game's, and the camera
  looks at him there.
- **What stays.** The wide shots, the full-screen video, the walk to the ring and the ring introductions are the game's, in the
  arena as ever. Story scenes and the intro keep their close stages (scene stages 0x0A..0x13): their data stays.
- **Arenas:** No Mercy's ten venues, the arcade's arenas and WWE '13's Raw '98 and WrestleMania XV all have a stage map; the ring
  alone (venue 30) has none and keeps the close scene.

Proof (lockstep against the step picker's commit, a Royal Rumble's entrances at RAW IS WAR and Raw '98, a story at King of the
Ring / WrestleMania): the random numbers, the controls, the CPU, the match and the moves are the same at every retrace; the
entrant's place and the arena's shown / hidden bits differ only in the entrances; a story's scenes before its match are the same
in all of memory. In the match the heap's block map is the same; the memory that differs is the close scene's own (its static
arrays and its frame count, the old build's scene still built), words written in the entrances and not since, and what is
stepped once per graphics task (the task count per picture follows the frame's drawing, so JR and King's animation phase and the
counters kept per task differ by a constant). Frame time in the entrances, each run alone: 33.3..36.1 ms a picture before,
33.3..35.1 after. QA: `step11_pic_*` (the game's own five shots, the stage poses and the caption), `step11_tag_stock`,
`step11_p1_*`.

## The crowd's signs (2026-12-02, step 12)

WWE '13's ringside fans hold up signs for the superstars in the match. Ported as WWE '13 does it, with No Mercy's match in
place of WWE '13's (`src/main/wwe13/wwe13_signs.{h,cpp}`, its twin `tools/wwe13/signs.py`, the test tool
`test/wwe13_signs_test.cpp`; the recipe `assets/wwe13/signs.json`). Measured in WWE '13 itself (Dolphin with the player's own
disc: a whole Raw '98 exhibition traced, the sign matrices captured).

**What WWE '13 does** (main.dol, USA):

- **The pictures.** `pac/audience.pac` AUDE/BORD: 480 texture lists of one 64 x 32 CMPR picture each, numbered
  NNN x 10 + k. 85 superstars have four (NNN = the superstar's ID, the same as his Titantron's and entrance's: 100 The Rock,
  344 The Rock (Attitude Era) ...); the rest are single pictures in pools: 600-615 (modern) and 700-715 (Attitude Era) are the
  two a match uses; 400-453 and 480-533 are never loaded in a match.
- **Who holds one.** Only the ringside fans (the seat file's `(bNN)`: sign slot NN; Raw '98: 36 of its 156 fans, slots 0-3
  three each, 4-15 two each). The bowl's cards never: their pictures are the bodies only.
- **The match's 16 slots** (80107560 at the stage's load, then 80107228). The match's men (up to six) each give k of their four
  signs (the superstar record's four, in sign order), in an order of their own (0..3 shuffled by five swaps of two C-library
  `rand()` draws); k is 4, 3 with five men, 2 with six. Then the stage's pool (the Attitude Era one for stages 0x1C..0x31: Raw
  '98, WrestleMania XV), shuffled by the running counter's draws (80017F88), fills the rest: slot i = pool[i - n] x 10 + 1.
- **During the match** (8032126C, from the presentation): at each entrant's entrance and for the winner at the end, the man in
  match slot s puts the last of his record's four that is loaded into slot (4 s) % 16.
- **Held up.** A fan holds his slot's sign up while his body plays a cheering motion (number ending in 6 or 7: 14006 / 14007);
  it has no raise or wave of its own -- it is in the right hand (bone `r_te`) and moves with the cheer. The board is the stage's
  part 40000 (a two-sided quad, 71 x 99; the picture on the front, one of its texels on the back), placed by the hand's posed
  matrix x the fan's turn and place; unlit, coloured by the fan's shade x (1 - (1 - light) x 128 / 256), doubled.

**What is ours (DESIGN)** -- No Mercy's wrestlers aren't WWE '13's superstars, so who may hold which sign is our data, the
recipe `assets/wwe13/signs.json` (no disc material: numbers, identity keys, years, a word on each picture):

- Each sign naming someone lists who (`who`: identity keys -- the identity list's character keys, `data/aliases.json`, or for a
  wrestler that list knows by name only his full name's key, `x_pac`) and the years it fits (`years`). It is held only when
  one of them is in the match **as a version of a fitting year**: his year is `version_years` by his string ID, else
  `game_years` by the game he comes from (No Mercy 2000, WrestleMania 2000 1999, Revenge 1998, WarZone / Badd Blood 1998, World
  Tour 1997); a version from no known game has no year and holds none.
- A man's record (WWE '13's four) is the WWE '13 superstar's set most of whose signs fit him (ties in the recipe's order), then
  the next set's: No Mercy's The Rock gets the Attitude Era Rock's four, not 2012's.
- The pool's signs show in any match, the ones naming someone (Hangover 3:16, The People's Sign, the DX ones) too, as WWE '13
  has them (the owner, 2026-12-02: "Generic pool is fine"; the first build left a named pool sign out unless he was in the
  match). A sign is not taken twice for two men.
- A match whose men have no signs still fills its 16 slots from the pool (WWE '13's own path in its other mode).
- In ours the entrance's moment is No Mercy's (his song's start), the match's men are No Mercy's slots (func_80114348, a native
  override that reads them after the game's own code), the winner is the match's own.

**The list** (every sign, what it shows, for whom and the years proposed; contact sheets for review are made from the disc,
privately). Owner questions below the table.

| WWE '13 | superstar | held for (identity keys) | its four signs (number: what it shows, years it fits) |
|---|---|---|---|
| 100 | The Rock | the_rock | 1001: Brahma bull logo (1998-now); 1002: BOOTS TO ASSES (1999-2003); 1003: THE ROCK HAS COME HOME (2011-2013); 1004: TEAM BRING IT (2011-2013) |
| 101 | Steve Austin | steve_austin | 1011: AUSTIN 3:16 (1996-2003); 1012: AND THAT'S THE BOTTOM LINE (1996-2003); 1013: DTA (skull) (1997-2003); 1014: GIMME A HELL YEAH! (1998-2003) |
| 102 | Triple H | triple_h | 1021: skull and cross logo (his 2000s logo) (2002-now); 1022: C.O.O. (sledgehammers) (2011-2013); 1023: THE GAME (1999-now); 1024: THE GAME (skull) (1999-now) |
| 103 | The Undertaker | undertaker | 1031: 20-0 (2012-2013); 1032: LAST OF AN ERA (2010-now); 1033: THE PHENOM (1990-now); 1034: the Dead Man in his hat, UNDERTAKER (1990-1999) |
| 104 | Chris Jericho | chris_jericho | 1041: IN Y2J WE TRUST (1999-now); 1042: Y2J RETURNS! (2007-2013); 1043: TRUE BEST IN THE WORLD (2012-2013); 1044: 2ND BEST IN THE WORLD (2012-2013) |
| 107 | Kane | kane, undertaker | 1071: KANE! (1997-now); 1072: BROTHERS OF DESTRUCTION (1998-now); 1073: DEVIL'S FAVORITE DEMON (1997-now); 1074: KANE IS CRAZY! (1997-now) |
| 110 | Edge | edge | 1101: Rated-R logo (2006-2011); 1102: SPEAR SPEAR SPEAR (2000-now); 1103: THE MASTER MANIPULATOR (2007-2011); 1104: EDGE logo (1998-now) |
| 114 | JBL | bradshaw | 1141: IN JBL WE TRUST (2004-2009); 1142: JBL logo (2004-2009); 1143: SELF PROCLAIMED WRESTLING GOD (2004-2009); 1144: TEXAS LONGHORN (1996-1998) |
| 115 | Mr. McMahon | vince_mcmahon | 1151: DON'T CROSS THE BOSS (1997-now); 1152: VINNIE MAC ATTACK! (1997-now); 1153: GENETIC JACKHAMMER (2005-now); 1154: YOU'VE GOT NO CHANCE! (1998-now) |
| 123 | Rey Mysterio | rey_mysterio | 1231: BOOYAKA! BOOYAKA! (1996-now); 1232: THAT'S MY PUEBLO! (2005-2013); 1233: RESPECT THE MASK (1996-now); 1234: his mask logo with the cross (2005-now) |
| 124 | Bradshaw (APA) | bradshaw, faarooq | 1241: HELL'S HENCHMEN (1998-2000); 1242: ACOLYTES (1998-2000); 1243: CAN I BE YOUR ACOLYTE? (1998-2000); 1244: ACOLYTES (1998-2000) |
| 125 | Big Show | big_show | 1251: WEAPON OF MASS DESTRUCTION (2008-now); 1252: WORLD'S LARGEST ATHLETE (1999-now); 1253: INCOMING WMD!! (2008-now); 1254: his fist logo (2008-now) |
| 131 | CM Punk | (none of ours) | 1311: BEST IN THE WORLD (never); 1312: FUEL DIGS CRAZY CHICKS (never); 1313: PIPE BOMB! (never); 1314: STRAIGHT EDGE (never) |
| 139 | John Cena | (none of ours) | 1391: THE PERSON BEHIND ME CAN'T SEE YOU (never); 1392: RISE ABOVE HATE (never); 1393: WHAT COLOR SHIRT IS IT THIS WEEK? (never); 1394: ATTITUDE ADJUSTMENT NEEDED (never) |
| 145 | Shawn Michaels (DX) | shawn_michaels | 1451: his heartbreak logo (1996-now); 1452: THE SHOW STOPPER (1995-now); 1453: SHAWN MICHAELS (heart) (1995-now); 1454: SWEET CHIN MUSIC (1995-now) |
| 147 | Stephanie McMahon | stephanie_mcmahon | 1471: DADDY'S PRINCESS (1999-2001); 1472: IT'S STEPH'S TIME (2000-now); 1473: BILLION DOLLAR PRINCESS (2000-now); 1474: THE BOSS'S DAUGHTER (1999-2002) |
| 152 | Shane McMahon | shane_mcmahon | 1521: I'M FROM THE MEAN STREETS OF GREENWICH (1999-2001); 1522: SHANE-O-MAC (1998-now); 1523: FOUNDER OF THE UNION (1999-1999); 1524: HERE COMES THE MONEY (1998-now) |
| 156 | Eddie Guerrero | eddie_guerrero | 1561: VIVA LA RAZA! (2002-2005); 1562: LIES, CHEATS & STEALS (2003-2005); 1563: LATINO HEAT (2000-2005); 1564: ORIGINAL LOW-RIDER (2002-2005) |
| 161 | Randy Orton | (none of ours) | 1611: RKO logo (never); 1612: VIPER (skull) (never); 1613: a snake (never); 1614: a snake, APEX PREDATOR (never) |
| 164 | Kelly Kelly | (none of ours) | 1641: K2 ME TOO! (never); 1642: I'M JELLI OF KELLY (never); 1643: SO HOT THEY NAMED HER TWICE (never); 1644: HOLLA HOLLA KELLY KELLY (never) |
| 166 | The Great Khali | (none of ours) | 1661: THE GREAT KHALI (eyes) (never); 1662: FROM INDIA, WITH LOVE (never); 1663: PUNJABI NIGHTMARE (never); 1664: BRING BACK THE KISS CAM!! (never) |
| 176 | Kofi Kingston | (none of ours) | 1761: a Jamaican flag (never); 1762: BOOM (never); 1763: KOFI (never); 1764: BOOM BOOM BOOM (never) |
| 177 | Bret Hart | bret_hart | 1771: YOU GOTTA HAVE HART (skull) (1990-1999); 1772: HITMAN (1990-now); 1773: PUT 'EM IN THE SHARPSHOOTER! (1990-2000); 1774: THE EXCELLENCE OF EXECUTION (1990-now) |
| 179 | Mark Henry | mark_henry | 1791: HALL OF PAIN INDUCTEE (2011-2013); 1792: HALL OF PAIN INDUCTOR (2011-2013); 1793: ALL WILL SUFFER (2011-2013); 1794: WORLD'S STRONGEST FAN (1996-now) |
| 201 | Santino Marella | (none of ours) | 2011: a cobra (never); 2012: GO SANTINO! (never); 2013: BEWARE THE COBRA (never); 2014: YOU SON A MAGUN! (never) |
| 205 | Cody Rhodes | (none of ours) | 2051: SMOKE AND MIRRORS (never); 2052: CROSS RHODES (never); 2053: his logo (never); 2054: FROM LEGACY TO LEGENDARY (never) |
| 212 | British Bulldog | british_bulldog | 2121: BULLDOG (skull) (1990-2000); 2122: UNLEASH THE BULLDOG (1990-2000); 2123: a bulldog on the Union Jack (1990-2000); 2124: YOU'RE GONNA BE DOGFOOD (1990-2000) |
| 218 | The Miz | (none of ours) | 2181: MIZ IS AWWW FULL (never); 2182: SKULL CRUSHING FINALE (never); 2183: MIZ IS AWESOME (never); 2184: I'M AWESOME (never) |
| 219 | Zack Ryder | (none of ours) | 2191: TAKE CARE SPIKE YOUR HAIR (never); 2192: LONG ISLAND ICED Z (never); 2193: YOU KNOW IT (never); 2194: ARE YOU SERIOUS BRO? (never) |
| 224 | Beth Phoenix | (none of ours) | 2241: THE MIGHTY GLAMAZON (never); 2242: PINUP STRONG (never); 2243: BETH PHOENIX (never); 2244: THE DOMINANT DIVA (never) |
| 238 | Big Boss Man | big_boss_man | 2381: BOSS MAN SLAM (1988-2003); 2382: BIG BOSS (1988-2003); 2383: BIG BOSS MAN (sunglasses) (1988-2003); 2384: THE ENFORCER (1998-2000) |
| 245 | Cactus Jack | cactus_jack, dude_love, mankind, mick_foley | 2451: crossed guns (1991-2000); 2452: WANTED: CACTUS JACK (1991-2000); 2453: HARDCORE LEGEND (1998-now); 2454: BANG BANG!! (1991-2000) |
| 246 | Mankind | mankind | 2461: MR. SOCKO BRINGS HOME THE GOLD (1998-1999); 2462: MRS. FOLEY'S BABY BOY (1996-2000); 2463: HAVE A NICE DAY! (1996-2000); 2464: MANKIND (1996-2000) |
| 247 | Dude Love | dude_love | 2471: DUDE LOVE (heart) (1997-1999); 2472: a peace sign (1997-1999); 2473: flowers (1997-1999); 2474: DUDE LOVE (1997-1999) |
| 261 | Ted DiBiase (Jr.) | (none of ours) | 2611: A MILLION DOLLAR DREAM (never); 2612: THE FORTUNATE SON (never); 2613: I WANNA COME FROM MONEY (never); 2614: I COME FROM MONEY (never) |
| 267 | Jack Swagger | (none of ours) | 2671: SWAGGER BOMB (never); 2672: NICE HAIRCUT (never); 2673: ALL AMERICAN AMERICAN (never); 2674: FEAR THE ANKLE LOCK (never) |
| 271 | Primo | (none of ours) | 2711: BACKSTABBER (never); 2712: SO COOL (never); 2713: PRIMO! (never); 2714: COUSINS RULE! (never) |
| 272 | R-Truth | (none of ours) | 2721: LITTLE JIMMY'S TAG TEAM PARTNER (never); 2722: JIMMY JIMMY (never); 2723: LITTLE JIMMY SAYS (never); 2724: I CAN SEE LITTLE JIMMY! (never) |
| 275 | Dolph Ziggler | (none of ours) | 2751: DZ (never); 2752: SHOW OFF (never); 2753: ZIG ZAG (never); 2754: IT'S NOT SHOWING OFF... (never) |
| 276 | Christian | christian | 2761: his emblem (2004-now); 2762: NEXT ON THE PEEP SHOW! (2004-2006); 2763: Ch (a periodic table square) (2009-2013); 2764: CHRISTIAN'S PEEPS! (2004-2013) |
| 279 | Sheamus | (none of ours) | 2791: WHITE NOISE (never); 2792: CELTIC CROSS (never); 2793: CELTIC WARRIOR (never); 2794: a shark (never) |
| 292 | Eve | (none of ours) | 2921: EXECUTIVE ADMINISTRATOR (never); 2922: THE HELLACIOUS HEARTBREAKER (never); 2923: SHE LOOKS GOOD TO ME (never); 2924: PEOPLE POWER ADMINISTRATOR (never) |
| 294 | Brie Bella | (none of ours) | 2941: BRIE BELLA (never); 2942: TWIN MAGIC (never); 2943: BRIE IS MORE THAN JUST EYE CANDY (never); 2944: a heart, BRIE (never) |
| 295 | Nikki Bella | (none of ours) | 2951: NIKKI IS PRETTIER THAN BRIE! (never); 2952: I CAN'T TELL THEM APART (never); 2953: TWICE THE PRETTY (never); 2954: #BELLAARMY (never) |
| 297 | Alicia Fox | (none of ours) | 2971: ONE HOT FOX! (never); 2972: MARRY ME ALICIA! (never); 2973: I LOVE YOU ALICIA! (never); 2974: WHAT A FOX! (never) |
| 300 | John Laurinaitis | (none of ours) | 3001: MY NAME IS MR. JOHN LAURINAITIS (never); 3002: PEOPLE POWER (never); 3003: BIG JOHNNY (never); 3004: FUTURE ENDEAVORED (never) |
| 302 | Trish Stratus | trish_stratus | 3021: I WANNA BE STRATUS-FIED (2000-2006); 3022: TRISH IS QUITE A DISH! (2000-2006); 3023: TAKE ME TO THE STRATUSPHERE! (2000-2006); 3024: CANADA'S GREATEST EXPORT (2000-2006) |
| 305 | Lita | lita | 3051: QUEEN OF XTREME (2000-2006); 3052: LITA-CANRANA ME! (2000-2006); 3053: LITA (2000-2006); 3054: MARRY ME LITA (2000-2006) |
| 308 | Kharma | (none of ours) | 3081: KHARMA IS HARM (never); 3082: no Divas (never); 3083: KHARMA WILL DESTROY YOU! (never); 3084: THE ONE-WOMAN WRECKING CREW! (never) |
| 309 | Hunico | (none of ours) | 3091: LOW RIDIN' STYLE! (never); 3092: TOO COOL FOR A MASK (never); 3093: HUNICO IS MY HOMIE! (never); 3094: a lowrider bike (never) |
| 310 | Mike Tyson | (none of ours) | 3101: BADDEST MAN ON THE PLANET (never); 3102: IRON MIKE (never); 3103: THE BADDEST ENFORCER EVER! (never); 3104: TYSON + DX = AWESOME (never) |
| 311 | Ken Shamrock | ken_shamrock | 3111: a shamrock (1997-2000); 3112: THE WORLD'S MOST DANGEROUS MAN (1997-2000); 3113: ANKLE LOCK... TAP OR SNAP! (1997-2000); 3114: I'M GOING TO SNAP! (1997-2000) |
| 312 | Road Dogg | road_dogg | 3121: OH YOU DIDN'T KNOW? (1997-2000); 3122: a dog's skull (1997-2000); 3123: WELCOME TO THE DOGHOUSE (1997-2000); 3124: ROAD DOGG (bone) (1997-2000) |
| 313 | Billy Gunn | mr_ass | 3131: MR. ASS (lips) (1999-2000); 3132: ASS-TITUDE (1999-2000); 3133: BADD ASS (a gun) (1999-2000); 3134: I'LL MAKE U FAMEASS (1999-2000) |
| 314 | X-Pac | chyna, mr_ass, road_dogg, shawn_michaels, triple_h, x_pac | 3141: D-X (1997-2000); 3142: X-PAC (1998-2000); 3143: D-GENERATION X-PAC (1998-2000); 3144: MAKE SOME NOISE!! (1998-2000) |
| 315 | Faarooq | bradshaw, faarooq | 3151: CAN I BE YOUR ACOLYTE? (1998-2000); 3152: HELL'S HENCHMEN (1998-2000); 3153: HELL'S HENCHMEN (1998-2000); 3154: ACOLYTES (1998-2000) |
| 316 | The Godfather | godfather | 3161: PIMPIN' AIN'T EASY! (1998-2000); 3162: his hat (1998-2000); 3163: WHERE DA HONEYS AT? (1998-2000); 3164: PIMP DROP (1998-2000) |
| 318 | Jinder Mahal | (none of ours) | 3181: JINDER MAHAL (never); 3182: PUNJABI CLUTCH (never); 3183: BETTER THAN YOU PEASANTS (never); 3184: MAHARAJA OF THE RING (never) |
| 319 | Brodus Clay | (none of ours) | 3191: FUNKASAURUS (never); 3192: FUNKASAURUS (never); 3193: a cassette (never); 3194: BC (never) |
| 321 | Epico | (none of ours) | 3211: a Puerto Rico flag (never); 3212: GANGSTA (never); 3213: EPICO! (never); 3214: LET THE DANCING BEGIN! (never) |
| 322 | Alberto Del Rio | (none of ours) | 3221: ALBERTO DEL RIO (never); 3222: EL PATRON (never); 3223: Ricardo Rodriguez (never); 3224: RRRRR RIO! (never) |
| 324 | Daniel Bryan | (none of ours) | 3241: I'M BETTER BECAUSE I EAT MEAT! (never); 3242: NO! NO! NO! (never); 3243: THE YES LOCK (never); 3244: YES! YES! YES! (never) |
| 325 | Wade Barrett | (none of ours) | 3251: INTO THE WASTELAND (never); 3252: BARE KNUCKLE BRAWLER (never); 3253: BARRETT BARRAGE (never); 3254: WINDS OF CHANGE (never) |
| 326 | David Otunga | (none of ours) | 3261: LAWYER OR SUPERSTAR? (never); 3262: PROFESSIONAL POSER (never); 3263: OTUNGA'S SUCH A POSER (never); 3264: PUT THE COFFEE DOWN (never) |
| 327 | Justin Gabriel | (none of ours) | 3271: THE CAPETOWN WEREWOLF (never); 3272: CAPE TOWN FLYER (never); 3273: THE DAREDEVIL (never); 3274: THE SOUTH AFRICAN SENSATION (never) |
| 332 | Hawk | animal, hawk, road_warrior_animal, road_warrior_hawk | 3321: INCOMING DOOMSDAY DEVICE! (1984-2003); 3322: ROAD WARRIORS (1984-2003); 3323: HAWK logo (1984-2003); 3324: OOOOOOH WHAT A RUSH! (1984-2003) |
| 333 | Animal | animal, hawk, road_warrior_animal, road_warrior_hawk | 3331: WARRIOR (1984-2003); 3332: GREATEST TAG TEAM OF ALL TIME (1984-2003); 3333: ANIMAL logo (1984-2003); 3334: ROAD WARRIORS RULE! (1984-2003) |
| 335 | Kevin Nash | diesel, kevin_nash | 3351: OUTSIDER (1996-1999); 3352: KEVIN NASH ONE-MAN WOLFPAC (1998-1999); 3353: NASH (1996-now); 3354: BIG DADDY COOL (1993-now) |
| 337 | Vader | vader | 3371: THE MASTODON (1996-1998); 3372: V (a bomb) (1990-1998); 3373: VADER logo (1990-1998); 3374: IT'S VADER TIME (1990-1998) |
| 338 | Booker T | booker_t | 3381: I CAN DIG IT! (1998-now); 3382: SUCKAAAAA! (1998-now); 3383: SPIN-A-ROONIE! (1998-now); 3384: SIX TIME WORLD CHAMPION! (2006-now) |
| 339 | Heath Slater | (none of ours) | 3391: YOU SING LIKE A BIRD (never); 3392: GO BACK TO NXT! (never); 3393: ONE-MAN ROCK BAND! (never); 3394: SLATER'S HAIR ROCKS! (never) |
| 342 | Sin Cara | (none of ours) | 3421: CAUGHT UP IN THE LIGHTS (never); 3422: DON'T BLINK OR YOU'LL MISS IT! (never); 3423: SIN CARA logo (never); 3424: SIN CARA (never) |
| 343 | Brock Lesnar | (none of ours) | 3431: HERE COMES THE PAIN (never); 3432: THE BEAST (never); 3433: F5 (never); 3434: BROCK LESNAR (skull) (never) |
| 344 | The Rock (Attitude Era) | the_rock | 3441: FINALLY... (1998-2003); 3442: SMACKDOWN HOTEL (1998-2001); 3443: LAYETH THE SMACKETH DOWN (1998-2003); 3444: THE PEOPLE'S CHAMP (1998-2002) |
| 345 | Hunter Hearst Helmsley | hunter_hearst_helmsley | 3451: the blueblood (1995-1998); 3452: CONNECTICUT BLUEBLOOD (1995-1998); 3453: WINNING JUST COMES NATURALLY (1995-1998); 3454: HIGH CLASS (1995-1998) |
| 346 | The Undertaker (Attitude Era) | undertaker | 3461: THE PHENOM (purple) (1990-now); 3462: REST IN... PEACE! (1990-1999); 3463: THE PHENOM (1990-now); 3464: REST IN... PEACE! (1990-1999) |
| 347 | Chris Jericho (classic) | chris_jericho | 3471: AYATOLLAH OF ROCK 'N' ROLLA! (1999-2003); 3472: SAVE US Y2J (1999-2001); 3473: RAW IS JERICHO (1999-2002); 3474: BREAK THE WALLS DOWN (1999-2005) |
| 348 | Kane (Attitude Era) | kane | 3481: his mask (1997-2002); 3482: FEED THE FLAMES (1997-2002); 3483: THAT'S GOTTA BE KANE! (1997-2002); 3484: HELLFIRE + BRIMSTONE = KANE (1997-2002) |
| 349 | Edge (alternate gear) | christian, edge | 3491: EDGE (green spikes) (1998-2002); 3492: YOU THINK YOU KNOW ME (2004-2011); 3493: TLC MASTER (2000-2002); 3494: EDGE-HEAD (2000-2002) |
| 350 | Christian (alternate gear) | christian, edge | 3501: DO THE 5 SECOND POSE (2000-2002); 3502: FOR THE BENEFIT OF THOSE WITH FLASH PHOTOGRAPHY (2000-2002); 3503: BROODING CHRISTIAN (1998-1999); 3504: CON-CHAIR-TO (2000-2002) |
| 351 | Big Show (Attitude Era) | big_show | 3511: PAUL WIGHT (1999-2000); 3512: THE GIANT (1995-1999); 3513: PAUL WIGHT (1999-2000); 3514: BIG NASTY (2000-2001) |
| 352 | Mark Henry (Attitude Era) | mark_henry | 3521: WORLD'S STRONGEST MAN (1996-now); 3522: NATION OF DOMINATION'S STRONGEST MEMBER (1997-1999); 3523: ENFORCER OF THE DOMINATION (1997-1999); 3524: MARK HENRY (1996-now) |
| 356 | John Cena (Thuganomics) | (none of ours) | 3561: a target (never); 3562: WORD LIFE (never); 3563: CHAIN GANG SOLDIER (never); 3564: THUGANOMICS (never) |
| 357 | Lita (Attitude Era) | edge, lita | 3571: R-RATED DIVA (2006-2006); 3572: EXTREME DIVA (2000-2006); 3573: HARDCORE DIVA (2000-2002); 3574: LITA & EDGE FOREVER (2005-2006) |
| 358 | Triple H (Attitude Era) | chyna, mr_ass, road_dogg, shawn_michaels, triple_h, x_pac | 3581: HHH (1998-now); 3582: FOR THE THOUSANDS IN ATTENDANCE... (1998-2000); 3583: the DX logo (1997-2000); 3584: BREAK IT DOWN (1997-2000) |
| pool | attitude (16 signs) | generic, any match | 7001: IF YOU'RE NOT DOWN WITH THAT (1997-2000, triple_h/x_pac/road_dogg/mr_ass/shawn_michaels/chyna); 7011: NEXT KING OF THE RING (any); 7021: HE'S NOT "DOWN WITH THAT" (1997-2000, triple_h/x_pac/road_dogg/mr_ass/shawn_michaels/chyna); 7031: YOU'RE FIRED! (any); 7041: BRING OUT DA DIVAS (any); 7051: JUST MARRIED (any); 7061: THE PEOPLE'S SIGN (1998-2003, the_rock); 7071: HIGH FLIERS DO IT FROM THE TOP ROPE! (any); 7081: TWO WORDS... (1997-2000, triple_h/x_pac/road_dogg/mr_ass/shawn_michaels/chyna); 7091: FREE THE PUPPIES (any); 7101: MONDAY NIGHT WARS (any); 7111: RAW > NITRO (any); 7121: ALREADY HEARD THE RESULTS ON WCW (any); 7131: VINCE FEARS WCW (any); 7141: HANGOVER 3:16 (1996-2003, steve_austin); 7151: IN YOUR HOUSE (any) |
| pool | modern (16 signs) | generic, any match | 6001: I SUBMIT TO DIVAS (any); 6011: PEOPLE POWER (John Laurinaitis) (never); 6021: BEAST MODE (any); 6031: LITTLE JIMMY (R-Truth) (never); 6041: KING OF KINGS (2002-now, triple_h); 6051: SETTLE IT IN THE RING (any); 6061: I (heart) U (any); 6071: YOU STILL GOT IT (any); 6081: THE RING IS GONNA BREAK (any); 6091: MY ENTRANCE WAS BETTER (any); 6101: I BROUGHT MY OWN SINGLET (any); 6111: F.T.W. (any); 6121: I (heart) DEMONS (any); 6131: TAG ME IN (any); 6141: GO BIG OR SELL OUT (any); 6151: KUNG FU TRENDING WORLDWIDE (any) |

**The owner's answers (2026-12-02)** to the questions this section asked:

1. Superstar sets: WWE '13's default -- a man in the match brings his own set; the identity / era mapping (a sign fits a version
   whose year is inside its years, the version's year from his game) picks which WWE '13 superstar's set fits his version. Kept.
2. Versions of no known game (an imported custom): hold no named signs. Not answered: the default kept.
3. Lasting nicknames and logos (The Rock's Brahma bull, Kane's KANE!, Edge's logo, Booker T's SPIN-A-ROONIE, HHH's THE GAME) are
   allowed for No Mercy's versions; dated ones (C.O.O., 20-0, TEAM BRING IT, Rated-R) are not. Kept.
4. Group signs (DX, the Acolytes, the Road Warriors, E&C) are held for any member in the match. Kept.
5. Pool signs: shown in any match, the ones naming someone too, as WWE '13 does ("Generic pool is fine"). CHANGED: the filter
   that held a named pool sign back unless he was in the match is gone (wwe13_signs.cpp choose, signs.py).
6. A match with no signed men fills all 16 from the pool. Kept.
7. WWE '13-only superstars (CM Punk, Cena, Orton, ...): no version of ours. If imported modern versions come later, their keys
   and years can be added to the recipe. Not answered: as is.

**Proved.** Tool: `signs.py make` == the C++ byte for byte on stages 0030, 0047 and 0004; the choice (33 cases: one to seven
men, every k, entrances, colours) the same; the held board's points the same and equal to WWE '13's (31 captured matrices,
within 0.00007); with WWE '13's own records and the seeds read in Dolphin, the choice gives the traced match's 16 slots exactly
and its entrance swaps. The stands' twin unchanged (50 updates).

**In the game** (fresh installs with the disc): both arenas' signs files as the game makes them are the twin's byte for byte.
No Mercy plays its entrances before it sets the match up, so the signs are chosen from the match slots (0x8053BCA0) when the
arena's crowd is built for the entrances -- WWE '13's moment, the stage's load -- and each entrant puts his sign up at his song
(seen: `[crowd] sign focus 0`, `1` in a Raw '98 Rumble), the winner at the end (seen after a player-1 match). Raw '98, THE ROCK
v STEVE AUSTIN: slots 3442 3444 3441 3443 (the Attitude Era Rock's) 1011 1013 1014 1012 (Austin's) and eight of the Attitude
Era pool. Player 1's match on Raw '98 (`wwe13_raw98_stage_p1`, alone): 0.714 ms of work a picture on average (1.10 at most),
59.9 pictures a second; the same match without signs (the step before): 0.754 / 0.96, 60.1. **Parity** (lockstep, the step
before's exe against this one, the same package, the same save): stock RAW IS WAR and Raw '98 Rumbles -- every hashed structure
the same at every retrace both have (17,500 / 18,025), every dump the same (the stock run's last, cut short as that run ended,
aside), the whole-memory compare 0 differences no map explains, on both: the signs are drawn by the exe and touch nothing of
the game's. Pictures: `wwe13_raw98_signs`, `_wide`, `_aisle`.

## The Titantron's screens (2026-12-02, step 13)

Ultimate No Mercy's Titantron feature plays the entering wrestler's video (a `titantron.*` in his folder, played by the exe's
media player; or No Mercy's own video) on the arena's screen during his entrance. On WWE '13's arenas the video goes onto the
set's own movie screens.

**What WWE '13 has.**

- A stage's movie screens are other systems' parts, past the stage's models: parts 800-812 with the movie's picture names
  (`titantron_movie`, `Arena_movie`, `header_wall_movi`), a picture that is not in the stage's pictures (it is the movie's).
  WWE '13's movie picker (8030EA80) chooses among them.
- **Raw '98 (stage 0030)**: parts 803 and 808, `titantron_movie`, each one quad exactly where the stage's still picture is
  (part 84, `raw_titan01`): 1275 x 747 WWE '13 units (shape 1.707), above the entrance. 803 lays the picture once across it; 808
  lays another movie layout (v 0..0.6875). Part 84's flags are `n g`: `g` is "shown in a match only" (part 50001's legend). So
  in a match the screen shows the still picture (traced, step 8); in an event (the entrance) the movie part is drawn in its
  place. In Dolphin, CM Punk's entrance at Raw '98 opens on the screen with his Titantron movie filling it, bright and
  saturated against the dark set: unlit.
- **WrestleMania XV (stage 0047)**: no movie part at all (no part 800-812, no `*_movi*` picture). WWE '13's WrestleMania XV set
  has no video screen, so it gets none (nothing is added that the set doesn't have).
- WWE '13's own Titantron movies (`movies/titantron/NNN.bik`, 224 x 192) are drawn stretched over the 1.707 screen: their
  picture is wider than its pixels (non-square pixels). Ultimate No Mercy plays a video's pixels as square.

**How No Mercy's arenas get the video.** The mod's Titantron (tron.c) draws the screen's picture, a 64 x 32 picture of its own:
in an entrance, while the entrant has a video, the TITANTRON VIDEOS option is on and his music plays, its video pass draws the
video's frame into it as two rectangles (a native video: a black frame the exe's view replaces with the decoded picture, cropped
to fill). The arena's screen panels show that picture. With no video (none of his own, the option off), the arena's screens keep
their own picture.

**What Ultimate No Mercy does on WWE '13's arenas.**

- The maker (recipe `screens`: the movie picture names; maker 16) makes each movie screen of the stage into the arena file as a
  draw of its own (texture none of the file's, flag 512), its picture laid 0..1 across it as the movie part lays it; a second
  part at the very same points (another movie layout, Raw '98's 808) is the same screen. A match-only part on a screen's place
  (Raw '98's part 84) is marked the screen's still picture (flag 1024). The twin (tools/wwe13/arena_pack.py `--screens`) makes
  the same bytes.
- The native view draws a movie screen while the Titantron's own feature shows the entrant's video -- its video pass drew the
  video into the Titantron's picture this frame or the last -- so every rule is the feature's: its option, its entrant, his
  music, his no-video rule. The screen's picture is the video: a native video's decoded picture itself (its own shape), or the
  game's own video frame the pass drew (the 64 x 64 frame in memory, decoded natively; its shape 4 : 3, as the game's
  full-screen Titantron shows its frames); filled with a centre crop to the screen's own shape (the same crop as the media
  player's other screens: never stretched, never bars); unlit, as WWE '13's movie screens are. The still picture isn't drawn then (WWE
  '13's `g`: its event shows the movie part in its place). Otherwise the movie screen isn't drawn and the still picture is, as
  before.
- The theme beats the video's sound, the video loops, old files play as before: the media player and the Titantron feature are
  unchanged; the screens only show what they play.
- FULL SCREEN TITANTRONS: the entrance's full-screen video step is the game's (the arena is not shown in it); the arena's shots
  around it show the video on the screen.
- No video: the screen keeps its still picture (No Mercy's arenas keep their own screen picture: the feature's rule).
- Why not the Titantron's picture itself for the game's own videos: on an arena with no No Mercy screen panels the mod's
  Titantron keeps its "framed" default, so its video pass calls the game's viewport list before the video's rectangles, and the
  native view then lays them out for a 480 x 240 picture -- the video lands in the top eighth of the Titantron's picture (found
  in a traced run: the screen came out black). The frame itself is what the pass draws, so the screens take that.

**Proved.** Tool: `arena_pack.py --screens` == `wwe13_arena_test screens=` byte for byte on Raw '98 (with and without screens),
WrestleMania XV and stages 0000, 0002, 0004, 0016, 0029 (Raw '98: one screen, part 803; 808 the same place; WrestleMania XV:
none; stage 0000: four); the game's own arena files at first start == the twin's. QA on Raw '98 (a Royal Rumble's first two
entrances, the game's own camera shots): a 4:3 and a 16:9 folder video (test pictures) fill the screen centred and unstretched,
the theme playing over a silent video and a video's own sound without a theme; No Mercy's own videos (Triple H, Kane) on the
screen as on No Mercy's RAW IS WAR; no video (Bret Hart) and TITANTRON VIDEOS off: the still picture; FULL SCREEN TITANTRONS on:
the full-screen step as before, the screen in the arena's shots; in the match: the still picture. No Mercy's arenas unchanged:
lockstep against the build before (Titantron videos on, off, and folder videos at RAW IS WAR): the same replay, memory dumps and
RAM over 18,000 / 17,229 / 7,217 retraces. Entrances' frame time on Raw '98 with the videos, the game alone: 33.3 / 35.0 ms a
picture against 34.0 before (30 a second; one 1 s pause at the entrances' start in one run, before any video, not in the
other). Player 1's Rumble on Raw '98 with his folder video: PASS.

## PS3 / Xbox 360 versions

They are HD versions, so their models and textures are larger: likely 1024+ textures and denser meshes. The containers
are the same Yuke's family, better documented by the WWE 2K modding tools. But:

- **Xbox 360 WWE '13 uses Bink 2 (`KB2`, revision `d`)** (MultimediaWiki). FFmpeg has no Bink 2 decoder, so automatic
  Titantrons would not work from that disc.
- Xbox 360 textures are tiled (platform swizzle), and the PS3 disc image is encrypted. It needs either the player's own
  disc key or a decrypted dump folder.
- No PS3 or Xbox 360 disc was examined: everything about them here is unverified.

Recommendation: Wii first, since the disc is in hand, its reader is done, and its videos are Bink 1. Treat an HD version
as a later optional "higher detail" source for models and textures, behind the same importer pattern, for a player who owns it.

## Sources

- Dolphin, `docs/WiaAndRvz.md` (RVZ / WIA): used by our disc reader.
- MultimediaWiki, "Bink Container": header, revisions, Bink 2 in WWE '13 (Xbox 360):
  https://wiki.multimedia.cx/index.php/Bink_Container
- FFmpeg `libavformat/bink.c`, `libavcodec/bink.c` (Bink 1 demuxer and decoder, LGPL):
  https://ffmpeg.org/doxygen/trunk/libavformat_2bink_8c_source.html
- WrestleMINUS (MIT): Yuke's EPAC / EPK8 / PACH containers, BPE / ZLIB compression, YOBJ, YANM:
  https://github.com/pozzum/WrestleMINUS
- PyYPAC (PyPI): Yuke's PAC / DPAC / EPAC / EPK8: https://pypi.org/project/PyYPAC/
- P. Gage, "A New Algorithm for Data Compression", C Users Journal, February 1994: byte pair encoding. A ZenHax thread
  on Yuke's BPE: https://www.zenhax.com/viewtopic.php@t=2644.html
- TPL and GX texture formats:
  - Wii.py's TPL / image code: https://git.randommeaninglesscharacters.com/grp/Wii.py/src/branch/master/image.py
  - DevIL's TPL loader: https://grok.dragonflybsd.org/xref/dports/graphics/devil/devil-1.7.8/src-IL/src/il_tpl.c?a=true
  - Dolphin's `TextureDecoder` (CMPR)
- WWE '13 (Wikipedia): platforms and developer: https://en.wikipedia.org/wiki/WWE_%2713
