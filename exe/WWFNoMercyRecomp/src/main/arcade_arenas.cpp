// Arenas added from folders, without rebuilding the game.
//
// Each arena is a folder inside the game's "arenas" folder, holding an arena.json. Folders starting with an underscore are
// skipped, so arenas\_example can sit there as a template. At the start of the game this reads them all, the content pack
// loader puts their files in game memory, and the mod lists them after the built-in arenas (mod src/arena.c).
//
// What an arena folder holds:
//   arena.json     "name": up to 27 characters. "based_on": the number of the arena it starts as a copy of, from 10 up, the
//                  added arenas in the order of arena_files.h (tools/arena_folder.py lists them).
//   files\XXXX.bin the game file with that hexadecimal ID, used in place of the game's own while this arena is in play. This
//                  is how it gets its own stage, ring, crowd and pictures. tools/arena_folder.py exports them to edit.
//   label.bin      its row on the ARENA page: a 128 x 32, 16-colour picture, as the game's own label files are.
//
// What it can't do yet: new collision walls or a different number of stage parts (it keeps those of the arena it's based
// on). Only the mod's added files can be replaced, not the original cartridge's.
//
// New feature (Ultimate No Mercy) -- [wwe13 2026-11-28]: three more things an arena.json may say (the game writes such a folder,
// RAW IS WAR '98 (WWE '13), from the player's own WWE '13 disc: src/main/wwe13). Without them a folder is read as before.
//   "game_arena": true   "based_on" is one of the game's own ten (0..9): it plays as that arena, its walls, its stage map.
//   "walls": {"x": [from, to], "z_plus": [from, to], "z_minus": [from, to]}
//                        its barricade moved: x, the stage side and the other, each from the based-on arena's to here
//                        (native/native_arena_walls.cpp moves the based-on arena's wall records while it plays).
//   "picture": "<file>"  the arena's own set and crowd, a pieces file ("W13A": src/main/wwe13/wwe13_arena.cpp writes it): while
//                        it plays, the game's own builders make the set's and the crowd's nodes from it in place of the based-on
//                        arena's (native/native_arena_build.cpp: that arena's set and crowd are not loaded), and the native view
//                        draws each piece where its node is (src/main/arcade_view.cpp).
//   "stands": "<file>"   (with a "picture") its stands' crowd, a stands file ("W13D": src/main/wwe13/wwe13_stands.cpp writes it):
//                        WWE '13's bowl crowd, run and drawn with the arena's crowd piece (src/main/arcade_view.cpp).
//   "signs": "<file>"    (with "stands"; wwe13crowd step 12) its crowd's signs, a signs file ("W13G": src/main/wwe13/
//                        wwe13_signs.cpp writes it): WWE '13's sign pictures the ringside fans hold up for the match's men.
//   "ring": {"ropes": [[r, g, b] x 4], "corners": [[x, y, z] x 3]}
//                        (wwe13crowd step 9; with a "picture" that has the ring's pieces) its own ring art: the ring's mat, aprons
//                        and corners are its pieces (native/native_arena_build.cpp's ring path), and No Mercy's ropes -- still
//                        No Mercy's, moving as they do -- take these colours for their four points round (top, bottom, out, in;
//                        native/native_arena_build.cpp ring_side_ropes); "corners": each corner piece's centre (post, pads,
//                        hardware: No Mercy's first corner's frame), the point its corner bone's draw object is centred on.
//
// The limit is the ARENA page's list, whose entries are a byte each.
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include "lodepng/lodepng.h"
#include "native/native_hiac.h"
#include <fstream>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "json/json.hpp"
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "arcade_host.h"
#include "arcade_view_shared.h"
#include "wwe13/wwe13_walk.h"
#include "native/nm_custom_groups.h"
#include "native/nm_host_bridge.h"
#include "../romimport/n64seq_play.h"
#include "../romimport/ri_images.h"
#include "../romimport/ri_themes.h"
#include "../romimport/ri_vadpcm.h"
#include "../romimport/ri_wmport.h"

uint32_t arcade_packs_address_of_file(size_t index);     // (arcade_packs.cpp)
void arcade_packs_load(uint8_t* rdram);

namespace {
using json = nlohmann::json;
constexpr int NAME_BYTES = 28;
constexpr uint32_t PREVIEW_ID = 0xFFFEu;     // The key a folder's preview.bin (6 x 2576-byte CI8 TEX tiles) goes under.
constexpr uint32_t LABEL_ID = 0xFFFFu;       // The key a folder's label.bin goes under: no file has this ID.
constexpr uint32_t PREVIEW_TILE_BYTES = 2576u;

// Arena game categories (top-level ARENA menu order; mod/src/arena.c ARENA_CATS_MAX).
enum ArenaGameCat : int {
    CAT_NOMERCY = 0,
    CAT_WM2000 = 1,
    CAT_REVENGE = 2,
    CAT_WORLDTOUR = 3,
    CAT_VPW64 = 4,
    CAT_VPW2 = 5,
    CAT_WWE13 = 6,
    CAT_WWE12 = 7,
    CAT_CUSTOM = 8,
    CAT_COUNT = 9,
};
static const char* const CAT_LABELS[CAT_COUNT] = {
    "WWF NO MERCY",
    "WRESTLEMANIA 2000",
    "WCW/NWO REVENGE",
    "WORLD TOUR",
    "VPW 64",
    "VPW 2",
    "WWE '13",
    "WWE '12",
    "MODS",
};

// Crisp 5x7 uppercase bitmap font + 128x32 CI4 TEX\0 renderer matching No Mercy's arena row labels (file 0x462B).
constexpr uint32_t LABEL_TEX_BYTES = 2096u;  // 16-byte TEX\0 header + 32-byte CI4 palette + 2048-byte 128x32 pixels

struct Glyph5x7 { char ch; uint8_t rows[7]; };
static const Glyph5x7 FONT5X7[] = {
    {'A',{0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}}, {'B',{0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}},
    {'C',{0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}}, {'D',{0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}},
    {'E',{0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}}, {'F',{0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}},
    {'G',{0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}}, {'H',{0x11,0x11,0x11,0x1F,0x11,0x11,0x11}},
    {'I',{0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}}, {'J',{0x07,0x02,0x02,0x02,0x12,0x12,0x0C}},
    {'K',{0x11,0x12,0x14,0x18,0x14,0x12,0x11}}, {'L',{0x10,0x10,0x10,0x10,0x10,0x10,0x1F}},
    {'M',{0x11,0x1B,0x15,0x15,0x11,0x11,0x11}}, {'N',{0x11,0x19,0x15,0x13,0x11,0x11,0x11}},
    {'O',{0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}}, {'P',{0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}},
    {'Q',{0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}}, {'R',{0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}},
    {'S',{0x0F,0x10,0x10,0x0E,0x01,0x01,0x1E}}, {'T',{0x1F,0x04,0x04,0x04,0x04,0x04,0x04}},
    {'U',{0x11,0x11,0x11,0x11,0x11,0x11,0x0E}}, {'V',{0x11,0x11,0x11,0x11,0x11,0x0A,0x04}},
    {'W',{0x11,0x11,0x11,0x15,0x15,0x1B,0x11}}, {'X',{0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}},
    {'Y',{0x11,0x11,0x0A,0x04,0x04,0x04,0x04}}, {'Z',{0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}},
    {'0',{0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}}, {'1',{0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}},
    {'2',{0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}}, {'3',{0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E}},
    {'4',{0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}}, {'5',{0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}},
    {'6',{0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}}, {'7',{0x1F,0x01,0x02,0x04,0x08,0x08,0x08}},
    {'8',{0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}}, {'9',{0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}},
    {'/',{0x01,0x01,0x02,0x04,0x08,0x10,0x10}}, {'-',{0x00,0x00,0x00,0x1F,0x00,0x00,0x00}},
    {'.',{0x00,0x00,0x00,0x00,0x00,0x0C,0x0C}}, {'\'',{0x04,0x04,0x08,0x00,0x00,0x00,0x00}},
    {'&',{0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}}, {'!',{0x04,0x04,0x04,0x04,0x04,0x00,0x04}},
    {'(',{0x02,0x04,0x08,0x08,0x08,0x04,0x02}}, {')',{0x08,0x04,0x02,0x02,0x02,0x04,0x08}},
    {':',{0x00,0x04,0x04,0x00,0x04,0x04,0x00}}, {' ',{0x00,0x00,0x00,0x00,0x00,0x00,0x00}},
};

// Finds the 5x7 glyph for a character (lower case is drawn as upper case). A
// character the font doesn't have gets the font's last entry, its fallback
// glyph.
const uint8_t* find_glyph(char c) {
    if (c >= 'a' && c <= 'z') c = char(c - 32);
    for (const auto& g : FONT5X7) if (g.ch == c) return g.rows;
    return FONT5X7[sizeof(FONT5X7) / sizeof(FONT5X7[0]) - 1].rows;
}

// Cuts a trailing game tag such as " (WWE...", " (VPW..." or " (WT)" off an
// arena name, so the label shows the name alone.
std::string strip_game_suffix(std::string s) {
    static const char* const SUF[] = { " (WWE", " (VPW", " (WT)" };
    for (const char* suf : SUF) {
        const size_t pos = s.find(suf);
        if (pos != std::string::npos && pos > 0) {
            s.resize(pos);
            break;
        }
    }
    return s;
}

// Render a 128x32 CI4 TEX\0 arena row label with metallic shading + 1px dark outline (file 0x462B format).
std::vector<uint8_t> make_arena_label_tex(const std::string& raw_text) {
    std::vector<uint8_t> out(LABEL_TEX_BYTES, 0);
    // Header: "TEX\0", 128, 32, fmt 0x0402, npal 16
    out[0] = 'T'; out[1] = 'E'; out[2] = 'X'; out[3] = 0;
    out[4] = 0x00; out[5] = 0x80; out[6] = 0x00; out[7] = 0x20;
    out[8] = 0x04; out[9] = 0x02; out[10] = 0x00; out[11] = 0x10;
    // Linear 16-entry grayscale RGBA5551 ramp (index 0 transparent, 1..15 dark -> white).
    for (int i = 0; i < 16; i++) {
        uint16_t col = 0u;
        if (i > 0) {
            const uint16_t v = static_cast<uint16_t>((i * 31 + 7) / 15);
            col = static_cast<uint16_t>((v << 11) | (v << 6) | (v << 1) | 1u);
        }
        out[16 + 2 * i] = uint8_t(col >> 8);
        out[16 + 2 * i + 1] = uint8_t(col & 0xFF);
    }
    std::string text;
    for (char c : raw_text) text += (c >= 'a' && c <= 'z') ? char(c - 32) : c;
    if (text.empty()) return out;

    // Build source bitmap (5px glyph + 1px gap per char, 3px for space/apostrophe/period, 7px tall -> bold 2x vertical)
    std::vector<uint8_t> src;
    int sw = 0;
    std::vector<std::pair<const uint8_t*, int>> glyphs;
    for (size_t i = 0; i < text.size(); i++) {
        const char c = text[i];
        const int gw = (c == ' ') ? 3 : (c == '\'' || c == '.' || c == '!' || c == ':') ? 3 : 5;
        glyphs.push_back({ find_glyph(c), gw });
        sw += gw + (i + 1 < text.size() ? 1 : 0);
    }
    const int sh = 7;
    src.assign(size_t(sw * sh), 0);
    int cx = 0;
    for (size_t i = 0; i < glyphs.size(); i++) {
        const uint8_t* rows = glyphs[i].first;
        const int gw = glyphs[i].second;
        const int bit0 = (gw == 3) ? 1 : 0;  // center narrow glyphs
        for (int y = 0; y < sh; y++) {
            for (int x = 0; x < gw; x++) {
                if (rows[y] & (1u << (4 - (bit0 + x)))) src[size_t(y * sw + cx + x)] = 1;
            }
        }
        cx += gw + 1;
    }

    // Target box inside 128x32: height 14px (y=9..22), width up to 116px (centered, with slight italic slant)
    const int dh = 14;
    const int max_dw = 116;
    const int dw = std::min(max_dw, sw * 2);
    const int ox = (128 - dw) / 2;
    const int oy = 9;

    uint8_t img[32][128] = {};
    for (int y = 0; y < dh; y++) {
        const int sy = (y * sh) / dh;
        // Top-to-bottom metallic gradient (15 bright top -> 11 crisp silver bottom)
        const uint8_t shade = uint8_t(15 - (y * 4) / dh);
        for (int x = 0; x < dw; x++) {
            // Area-sample horizontally so compressed long titles never drop vertical strokes
            const int sx0 = (x * sw) / dw;
            const int sx1 = std::max(sx0 + 1, ((x + 1) * sw + dw - 1) / dw);
            bool hit = false;
            for (int sx = sx0; sx < sx1 && sx < sw; sx++) {
                if (src[size_t(sy * sw + sx)]) { hit = true; break; }
            }
            if (hit) {
                const int px = ox + x;
                const int py = oy + y;
                if (px >= 1 && px < 127 && py >= 1 && py < 31) img[py][px] = shade;
            }
        }
    }
    // 1-pixel dark outline (index 1) around all lit pixels
    for (int y = 1; y < 31; y++) {
        for (int x = 1; x < 127; x++) {
            if (img[y][x] != 0) continue;
            bool near = false;
            for (int dy = -1; dy <= 1 && !near; dy++)
                for (int dx = -1; dx <= 1 && !near; dx++)
                    if (img[y + dy][x + dx] > 1) near = true;
            if (near) img[y][x] = 1;
        }
    }
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 128; x += 2) {
            out[48 + y * 64 + (x >> 1)] = uint8_t((img[y][x] << 4) | (img[y][x + 1] & 0xF));
        }
    }
    return out;
}

std::vector<uint8_t> cat_label_tex[CAT_COUNT];
// Builds the label pictures for the game categories, once, the first time
// they are needed.
void ensure_cat_labels() {
    static bool built = false;
    if (built) return;
    built = true;
    for (int c = 0; c < CAT_COUNT; c++) cat_label_tex[c] = make_arena_label_tex(CAT_LABELS[c]);
}

struct OneFile { size_t index; uint32_t size; };     // Its place in file_list, and its bytes.
struct Arena {
    int based_on = 0;
    uint32_t flags = 0;                                   // ([wwe13] 1 game arena, 2 walls moved, 4 a picture: mod src/arena.c FA_*)
    int16_t walls[6] = {};
    std::filesystem::path folder;                         // Arena folder on disk (used for scoped hires/ Rice textures)
    std::filesystem::path shared_hires_dir;               // Optional per-mod shared hires/ fallback dir (exact CRC match)
    std::filesystem::path rom_files_dir;                  // Optional per-mod modified ROM arena mesh dir (0x03E0..0x0FFF / 0x7D80..0x7F7F)
    std::filesystem::path own_rom_files_dir;              // Optional per-arena rom_files/ dir (checked before shared rom_files_dir)
    std::vector<uint16_t> stage_meshes;                   // Optional custom N64 stage set mesh file IDs (up to 64)
    std::vector<uint16_t> stage_pals;                     // Optional custom N64 stage set palette file IDs (up to 64)
    std::filesystem::path picture;
    std::filesystem::path stands;                         // ([wwe13crowd step 4] its stands file: "" none)
    std::filesystem::path signs;                          // ([wwe13crowd step 12] its signs file: "" none)
    std::filesystem::path stage_wall;                     // optional 128x64 animated header/wall/minitron video
    std::filesystem::path stage_banner;                   // optional 512x16 animated scrolling LED ribbon/banner video
    std::filesystem::path backdrop_path;                  // optional 38432-byte 40-tile 320x240 CI4 VS screen backdrop
    std::filesystem::path nameplate_path;                 // optional 10304-byte 4x64x32 CI8 TEX\0 entrance nameplate & VS logo
    std::filesystem::path hd_preview_path;                // optional full-color RGBA8 HD arena select preview PNG
    bool hd_preview_checked = false;                      // avoids re-scanning custom mod hires/ every frame when no PNG art exists
    std::filesystem::path hd_backdrop_path;               // optional full-color RGBA8 HD VS screen backdrop PNG
    std::filesystem::path hd_nameplate_bar_path;          // optional full-color RGBA8 HD entrance nameplate bar PNG
    std::filesystem::path hd_nameplate_logo_path;         // optional full-color RGBA8 HD show/PPV logo PNG
    std::filesystem::path hd_show_banner_path;            // optional full-color RGBA8 authentic TV show-opening LIVE! banner PNG
    std::filesystem::path hd_show_bug_path;               // optional full-color RGBA8 authentic TV show-opening copyright/watermark bug PNG
    json walk;                                            // (wwe13scale) its own walk ("walk": wwe13/wwe13_walk.h), or null
    json barricade;                                       // its own curved barricade ("barricade": {back, segs}), or null
    bool ring = false;                                    // (wwe13crowd step 9) its own ring art ("ring"), and its ropes' colours
    bool ring_per_corner = false;                         // per-corner pieces (7..18) for 4-color AKI corners (Red/White/Blue/White)
    bool per_rope_colors = false;                         // 3-color ring ropes (reads row*4 from 0x80052860/6C/78 instead of colour_set*4)
    bool has_rope_colors = false;                         // explicit 3x4x3 per-rope RGB overrides in arena.json["rope_colors"]
    uint8_t rope_colors[3][4][3] = {};                    // [rope 0=bot..2=top][corner 0..3][r,g,b]
    bool no_stage = false;                                // ring-only arena: no stage walk map, no close-up stage scene, closed +Z barricade
    int8_t has_titantron = -1;                            // -1=auto, 0=no Titantron, 1=has Titantron (arena.json["has_titantron"])
    bool no_table = false;                                // no announce table / JR & King, continuous -Z barricade
    bool no_steps = false;                                // no steel ring steps (defaults to no_table)
    bool no_crowd = false;                                // empty arena (e.g. Halftime Heat): silence all crowd ambient & reaction noise
    int crowd_override = -1;                              // -1=auto, 0=classic/2d, 1=3d, 2=none (arena.json["crowd"])
    int announcers_override = -1;                         // -1=auto, 0=disabled, 1=enabled (arena.json["announcers"])
    int32_t commentators_mask = -1;                       // -1=auto/default, 0..31=explicit BoothBit mask (arena.json["commentators"])
    std::filesystem::file_time_type comm_json_mtime{};
    bool comm_json_has_mtime = false;
    std::filesystem::path music_path;                     // optional per-arena in-match BGM (arena.json["music"] or bgm.*)
    bool music_disabled = false;                          // explicit opt-out via arena.json["music"] = false / "none" / "off"
    float music_volume = 1.0f;                            // optional gain multiplier for music_path (0.0..2.0)
    bool music_loop = true;                               // whether music_path loops during the match
    std::string id;                                       // stable lowercase ID (arena.json["id"] or folder name)
    int match_start = 0;                                  // 0 normal, 1 "in_ring_taunt" (World Tour/VPW64), 2 "ringside_walk" (VPW2 ring-only)
    bool has_entrance_start = false;
    float entrance_start[2] = { 0.0f, 440.0f };
    struct PyroConfig {
        bool has_offset = false;
        float offset[3] = { 0.0f, 0.0f, 0.0f };
        bool has_z = false;
        float z = 0.0f;
        bool has_width = false;
        float width = 0.0f;
        bool has_height = false;
        float height = 0.0f;
        std::vector<std::array<float, 3>> emitters;
    } pyro;
    std::vector<std::array<int, 4>> crowd_props;          // Optional solid crowd-area prop boxes [xmin, xmax, zmin, zmax]
    bool bw_mode = false;                                 // classic black & white TV mode (VPW64 Shirokuro)
    bool has_lighting = false;                            // optional arenas/<folder>/lighting.json or arena.json["lighting"]
    struct PartOvr { uint32_t addr = 0; uint16_t val = 0; bool is_byte = false; };
    std::vector<PartOvr> part_overrides;                  // optional RAII-scoped .cht arena table overrides (0x80050000..0x80053FFF)
    std::vector<PartOvr> bone_overrides;                  // optional post-build ring bone overrides (Rev 1 0x800785B0..0x80079B2F)
    arcade_view::ArenaLighting lighting{};
    uint8_t ropes[4][3] = {};
    int16_t corners[3][3] = {};
    std::string name;
    std::string full_name;                            // Untruncated arena.json "name" (for clean label rendering without suffix cutoff)
    int game_cat = CAT_CUSTOM;                        // Top-level game category (CAT_WORLDTOUR / CAT_VPW64 / CAT_VPW2 / CAT_WWE13 / CAT_CUSTOM)
    bool is_wwe13_modern = false;                     // Non-Attitude Era WWE '13 / '12 arena (toggleable in F2 Game Settings)
    bool is_outdoor = false;                          // Outdoor venue without indoor upper deck (e.g. Tribute to the Troops)
    std::vector<uint8_t> gen_label;                   // Auto-generated 128x32 CI4 label when label.bin is not supplied on disk
    std::unordered_map<uint32_t, OneFile> files;      // By the game file ID it replaces.
};
    std::vector<Arena> arenas;
std::atomic<bool> g_wwe13_modern_arenas{ true };      // When false, hides non-Attitude Era WWE '13 arenas (stages 0000..0016)
std::atomic<bool> g_wwe13_stock_arenas{ []() { const char* e = std::getenv("WCW_STOCK_ARENAS"); return (e && e[0]) ? (std::atoi(e) != 0) : false; }() };      // When true, stock No Mercy ring arenas (0..9) use the WWE '13 stadium bowl, rounded barricade, 3D crowd & crowd-fighting (default OFF = classic stock NM)
std::atomic<bool> g_wwe13_classic_arenas{ []() { const char* e = std::getenv("WCW_CLASSIC_WWE13"); return (e && e[0]) ? (std::atoi(e) != 0) : false; }() };   // When true, WWE '13 arenas use classic No Mercy floor, square barricade, 2D crowd & stands while keeping their WWE '13 stage & ring

// Shared 19-segment WWE '13 curved barricade polyline (X=[-627..627], Z=[+627..-856] with 4 rounded corners + announce alcove).
const json& wwe13_curved_barricade_json() {
    static const json kBar = json{
        { "back", 9 },
        { "segs", json::array({
            {  200,  627,  468,  627 }, {  468,  627,  549,  616 }, {  549,  616,  607,  566 },
            {  607,  566,  627,  494 }, {  627,  494,  627, -494 }, {  627, -494,  607, -566 },
            {  607, -566,  549, -616 }, {  549, -616,  497, -633 }, {  497, -633,  494, -856 },
            {  494, -856, -493, -856 }, { -493, -856, -494, -636 }, { -494, -636, -549, -616 },
            { -549, -616, -607, -566 }, { -607, -566, -627, -494 }, { -627, -494, -627,  494 },
            { -627,  494, -607,  566 }, { -607,  566, -549,  616 }, { -549,  616, -468,  627 },
            { -468,  627, -200,  627 }
        }) }
    };
    return kBar;
}

std::filesystem::path wwe13_stock_shell_dir() {
    return arcade::program_folder() / "content" / "wwe13_arenas" / "raw_is_war_98_wwe13";
}
std::unordered_map<int, arcade_view::ArenaLighting> builtin_lighting;
std::vector<std::filesystem::path> file_list;         // Every file of every arena, in the order the pack loader loads them.
std::recursive_mutex g_scan_mtx;
bool g_scanned = false;
int g_extras_bits_cached = -1;

static bool parse_lighting_json(const json& j, arcade_view::ArenaLighting& out) {
    if (!j.is_object()) return false;
    auto read3 = [&](const char* k, float dst[3], float lo, float hi) {
        if (!j.contains(k) || !j[k].is_array() || j[k].size() < 3) return;
        for (int i = 0; i < 3; i++) if (j[k][i].is_number()) dst[i] = std::clamp(j[k][i].get<float>(), lo, hi);
    };
    auto read1 = [&](const char* k, float& dst, float lo, float hi) {
        if (j.contains(k) && j[k].is_number()) dst = std::clamp(j[k].get<float>(), lo, hi);
    };
    read3("key_dir", out.key_dir, -1.0f, 1.0f);
    read3("key_color", out.key_color, 0.0f, 2.0f);
    read3("fill_color", out.fill_color, 0.0f, 2.0f);
    read3("haze_color", out.haze_color, 0.0f, 1.0f);
    read1("haze_strength", out.haze_strength, 0.0f, 0.55f);
    read1("spot_inner", out.spot_inner, 0.6f, 1.6f);
    read1("spot_outer", out.spot_outer, 0.3f, 1.3f);
    read1("bloom_threshold", out.bloom_thresh, 0.6f, 3.0f);
    read1("bloom_strength", out.bloom_strength, 0.0f, 1.0f);
    read1("exposure", out.exposure, 0.5f, 2.0f);
    read1("saturation", out.saturation, 0.0f, 1.8f);
    read1("shadow_darkness", out.shadow_dark, 0.15f, 0.95f);
    read1("shadow_softness", out.shadow_soft, 0.5f, 8.0f);
    read3("stage_accent", out.stage_accent, 0.0f, 2.0f);
    read1("stage_bounce", out.bounce_strength, 0.0f, 1.0f);
    return true;
}

// Signature era/venue lighting profiles used automatically when an arena folder
// does not supply its own lighting.json / arena.json["lighting"] override.
static void apply_signature_venue_lighting(const std::string& raw_tag, int builtin_arena_id, arcade_view::ArenaLighting& out, bool is_outdoor = false) {
    std::string k = raw_tag;
    for (char& c : k) c = char(std::tolower(static_cast<unsigned char>(c)));
    auto has = [&](const char* sub) { return k.find(sub) != std::string::npos; };
    if (is_outdoor || has("tribute_to_the_troops") || has("tribute")) {
        // Bright outdoor desert daylight (e.g. Tribute to the Troops): high warm sun key,
        // bright open blue-sky fill, uniform daylight brightness (no dark indoor outer falloff).
        out.key_dir[0] = 0.35f; out.key_dir[1] = 0.85f; out.key_dir[2] = 0.40f;
        out.key_color[0] = 1.12f; out.key_color[1] = 1.08f; out.key_color[2] = 1.00f;
        out.fill_color[0] = 0.62f; out.fill_color[1] = 0.76f; out.fill_color[2] = 0.96f;
        out.haze_color[0] = 0.58f; out.haze_color[1] = 0.64f; out.haze_color[2] = 0.74f;
        out.haze_strength = 0.06f;
        out.spot_inner = 1.12f; out.spot_outer = 1.02f;
        out.exposure = 1.10f;
        out.shadow_dark = 0.44f; out.shadow_soft = 2.00f;
        out.bloom_thresh = 1.32f; out.bloom_strength = 0.22f;
        out.saturation = 1.06f;
        out.stage_accent[0] = 1.00f; out.stage_accent[1] = 0.92f; out.stage_accent[2] = 0.78f;
        out.bounce_strength = 0.12f;
    } else if (has("wrestlemania_xxviii") || has("outdoor_stadium") || has("outdoor")) {
        // Outdoor stadium sunset/daylight: warm sun key, cool open-sky fill, crisp shadows.
        out.key_dir[0] = 0.42f; out.key_dir[1] = 0.72f; out.key_dir[2] = 0.55f;
        out.key_color[0] = 1.06f; out.key_color[1] = 0.96f; out.key_color[2] = 0.82f;
        out.fill_color[0] = 0.48f; out.fill_color[1] = 0.58f; out.fill_color[2] = 0.78f;
        out.spot_inner = 1.12f; out.spot_outer = 0.94f;
        out.shadow_dark = 0.36f; out.shadow_soft = 2.40f;
        out.bloom_thresh = 1.26f; out.bloom_strength = 0.28f;
        out.saturation = 1.08f;
        out.stage_accent[0] = 1.00f; out.stage_accent[1] = 0.76f; out.stage_accent[2] = 0.42f;
        out.bounce_strength = 0.24f;
    } else if (has("smackdown") || has("royal_rumble") || has("backlash") || has("elimination_chamber") ||
               has("unforgiven") || has("over_the_limit") || has("capitol_punishment") || has("judgment_day") ||
               (k.empty() && (builtin_arena_id == 1 || builtin_arena_id == 6 || builtin_arena_id == 8))) {
        // Cool broadcast blue arena mood (SmackDown! / Royal Rumble / Backlash).
        out.key_color[0] = 0.94f; out.key_color[1] = 0.96f; out.key_color[2] = 1.02f;
        out.fill_color[0] = 0.34f; out.fill_color[1] = 0.48f; out.fill_color[2] = 0.74f;
        out.spot_inner = 1.12f; out.spot_outer = 0.84f;
        out.bloom_thresh = 1.20f; out.bloom_strength = 0.32f;
        out.saturation = 1.07f;
        out.stage_accent[0] = 0.24f; out.stage_accent[1] = 0.54f; out.stage_accent[2] = 1.00f;
        out.bounce_strength = 0.30f;
    } else if (has("raw") || has("heat") || has("extreme_rules") || has("badd_blood") || has("hell_in_a_cell") ||
               has("st_valentine") || has("rock_bottom") || has("vengeance") || has("tlc") || has("armageddon") ||
               (k.empty() && (builtin_arena_id == 0 || builtin_arena_id == 2 || builtin_arena_id == 9))) {
        // Attitude Era gritty crimson-warm RAW / Hardcore PPV mood.
        out.key_color[0] = 1.02f; out.key_color[1] = 0.93f; out.key_color[2] = 0.86f;
        out.fill_color[0] = 0.52f; out.fill_color[1] = 0.36f; out.fill_color[2] = 0.44f;
        out.spot_inner = 1.14f; out.spot_outer = 0.80f;
        out.shadow_dark = 0.38f; out.shadow_soft = 3.00f;
        out.bloom_thresh = 1.18f; out.bloom_strength = 0.34f;
        out.saturation = 1.07f;
        out.stage_accent[0] = 1.00f; out.stage_accent[1] = 0.24f; out.stage_accent[2] = 0.18f;
        out.bounce_strength = 0.30f;
    } else if (has("summerslam") || has("wrestlemania") || has("survivor_series") || has("king_of_the_ring") ||
               has("money_in_the_bank") || has("night_of_champions") ||
               (k.empty() && (builtin_arena_id == 3 || builtin_arena_id == 4 || builtin_arena_id == 5 || builtin_arena_id == 7))) {
        // Grand indoor PPV spectacle: warm golden key, rich bloom and vibrant contrast.
        out.key_color[0] = 1.04f; out.key_color[1] = 0.97f; out.key_color[2] = 0.88f;
        out.fill_color[0] = 0.46f; out.fill_color[1] = 0.48f; out.fill_color[2] = 0.62f;
        out.spot_inner = 1.14f; out.spot_outer = 0.84f;
        out.bloom_thresh = 1.16f; out.bloom_strength = 0.36f;
        out.saturation = 1.09f;
        out.stage_accent[0] = 0.98f; out.stage_accent[1] = 0.72f; out.stage_accent[2] = 0.28f;
        out.bounce_strength = 0.28f;
    } else if (has("tokyo_dome") || has("budokan") || has("aki_hall") || has("dome_road") ||
               has("vpw") || has("nitro") || has("wcw") || has("starrcade") || has("halloween") || has("bash")) {
        // Classic 90s broadcast TV studio & Japanese dome lighting.
        out.key_color[0] = 0.98f; out.key_color[1] = 0.98f; out.key_color[2] = 0.96f;
        out.fill_color[0] = 0.50f; out.fill_color[1] = 0.52f; out.fill_color[2] = 0.58f;
        out.spot_inner = 1.10f; out.spot_outer = 0.88f;
        out.bloom_thresh = 1.24f; out.bloom_strength = 0.26f;
        out.saturation = 1.08f;
        out.stage_accent[0] = 0.72f; out.stage_accent[1] = 0.78f; out.stage_accent[2] = 0.92f;
        out.bounce_strength = 0.18f;
    }
}

// Records one of an arena's replacement files: adds its path to the shared
// file list and notes its position and size under the game file ID. A missing
// or empty file is skipped.
void add_file(Arena& a, uint32_t id, const std::filesystem::path& path) {
    std::error_code ec;
    const uintmax_t size = std::filesystem::file_size(path, ec);
    if (ec || size == 0) return;
    a.files[id] = { file_list.size(), uint32_t(size) };
    file_list.push_back(path);
}

// Reads one arena.json. Returns an empty string, or what's wrong with it.
std::string read_one(const std::filesystem::path& folder, Arena& a) {
    std::ifstream file(folder / "arena.json");
    if (!file.good()) return "has no arena.json";
    const json j = json::parse(file, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return "arena.json isn't valid JSON";
    if (!j.contains("name") || !j["name"].is_string() || j["name"].get<std::string>().empty()) return "arena.json needs a \"name\"";
    if (!j.contains("based_on") || !j["based_on"].is_number_integer()) return "arena.json needs \"based_on\", an arena's number";
    a.folder = folder;
    {
        std::string raw_id = (j.contains("id") && j["id"].is_string() && !j["id"].get<std::string>().empty())
            ? j["id"].get<std::string>() : folder.filename().string();
        for (char& c : raw_id) c = char(std::tolower(static_cast<unsigned char>(c)));
        a.id = std::move(raw_id);
    }
    const std::string full_name = j["name"].get<std::string>();
    a.name = full_name.substr(0, size_t(NAME_BYTES) - 1);
    a.full_name = full_name;
    a.based_on = j["based_on"].get<int>();
    // [wwe13 2026-11-28] (see the top)
    if (j.value("game_arena", false) == true && a.based_on >= 0 && a.based_on < 10) a.flags |= 1u;
    if (j.contains("walls") && j["walls"].is_object()) {
        bool ok = true;
        int k = 0;
        for (const char* key : { "x", "z_plus", "z_minus" }) {
            const json& w = j["walls"].contains(key) ? j["walls"][key] : json();
            if (!w.is_array() || w.size() != 2 || !w[0].is_number() || !w[1].is_number()) { ok = false; break; }
            for (int e = 0; e < 2; e++) {
                const double v = w[size_t(e)].get<double>();
                if (v < 100.0 || v > 3000.0) ok = false;
                a.walls[k++] = int16_t(v);
            }
        }
        if (ok && (a.flags & 1u)) a.flags |= 2u;
        else if (!ok) fprintf(stderr, "[arenas] %s: \"walls\" isn't {\"x\": [from, to], \"z_plus\": [..], \"z_minus\": [..]} (100..3000): its walls stay\n", folder.filename().string().c_str());
    }
    // (wwe13scale 2026-11-30) its own walk, made from its own pieces (wwe13/wwe13_walk.h): played by the native walls and the
    // mod's walk (native/native_arena_walls.cpp) for an arena that plays as one of the game's own with its own barricade
    int walk_ver = (j.contains("walk") && j["walk"].is_object()) ? j["walk"].value("version", 0) : 0;
    if (walk_ver >= 4 && walk_ver < wwe13_walk::kWalkVersion && (a.flags & 2u)) {
        json migrated_walk = j["walk"];
        if (wwe13_walk::upgrade_walk_to_current(migrated_walk)) {
            walk_ver = migrated_walk.value("version", walk_ver);
            a.walk = migrated_walk;
            // Persist migrated schema v5 back to arena.json so disk data is permanently clean.
            json j_out = j;
            j_out["walk"] = std::move(migrated_walk);
            std::error_code wec;
            const std::filesystem::path aj_path = folder / "arena.json";
            const std::filesystem::path tmp_path = folder / "arena.json.tmp";
            std::ofstream out(tmp_path, std::ios::binary | std::ios::trunc);
            if (out) {
                const std::string dump = j_out.dump();
                out.write(dump.data(), static_cast<std::streamsize>(dump.size()));
                out.close();
                if (out) {
                    std::filesystem::rename(tmp_path, aj_path, wec);
                    if (wec) std::filesystem::remove(tmp_path, wec);
                }
            }
        }
    }
    if (a.walk.is_null() && walk_ver >= 1 && walk_ver <= wwe13_walk::kWalkVersion && (a.flags & 2u)) a.walk = j["walk"];
    if (j.contains("barricade") && j["barricade"].is_object() && j["barricade"].contains("segs") && j["barricade"]["segs"].is_array() && (a.flags & 2u)) {
        a.barricade = j["barricade"];
    } else if ((a.flags & 2u) &&
               (folder.parent_path().filename() == "wwe13_arenas" || folder.parent_path().filename() == "wwe12_arenas") &&
               a.walls[1] >= 600 && a.walls[5] >= 800) {
        // All 10 early-Attitude 1997/98 steel-guardrail WWE '13 arenas (and WWE '12 arenas if barricade missing)
        // share the exact same 19-segment curved ringside guardrail footprint (X=[-627..627], Z=[+627..-856]).
        a.barricade = wwe13_curved_barricade_json();
    }
    if (j.contains("modern") && j["modern"].is_boolean()) {
        a.is_wwe13_modern = j["modern"].get<bool>();
    }
    a.is_outdoor = j.value("outdoor", false);
    if (j.contains("shared_hires_dir") && j["shared_hires_dir"].is_string()) {
        std::error_code shec;
        const std::filesystem::path sh = (folder / std::filesystem::u8path(j["shared_hires_dir"].get<std::string>())).lexically_normal();
        if (std::filesystem::is_directory(sh, shec)) a.shared_hires_dir = sh;
    }
    if (j.contains("rom_files_dir") && j["rom_files_dir"].is_string()) {
        std::error_code rfec;
        const std::filesystem::path rf = (folder / std::filesystem::u8path(j["rom_files_dir"].get<std::string>())).lexically_normal();
        if (std::filesystem::is_directory(rf, rfec)) a.rom_files_dir = rf;
    }
    {
        std::error_code orfec;
        const std::filesystem::path orf = folder / "rom_files";
        if (std::filesystem::is_directory(orf, orfec)) a.own_rom_files_dir = orf;
    }
    auto parse_u16_list = [](const json& arr, std::vector<uint16_t>& dst) {
        if (!arr.is_array()) return;
        dst.reserve(std::min<size_t>(arr.size(), 64u));
        for (size_t k = 0; k < arr.size() && k < 64u; k++) {
            unsigned long long v = 0;
            if (arr[k].is_number_integer()) {
                v = static_cast<unsigned long long>(arr[k].get<int64_t>());
            } else if (arr[k].is_string()) {
                const std::string s = arr[k].get<std::string>();
                char* ep = nullptr;
                v = std::strtoull(s.c_str(), &ep, 0);
                if (!ep || *ep != '\0') v = 0;
            }
            dst.push_back(static_cast<uint16_t>(v & 0xFFFFu));
        }
    };
    if (j.contains("stage_meshes")) parse_u16_list(j["stage_meshes"], a.stage_meshes);
    if (j.contains("stage_pals")) parse_u16_list(j["stage_pals"], a.stage_pals);
    auto parse_ovr_map = [](const json& obj, uint64_t lo, uint64_t hi, std::vector<Arena::PartOvr>& dst) {
        if (!obj.is_object()) return;
        for (auto it = obj.begin(); it != obj.end(); ++it) {
            const std::string& ks = it.key();
            char* ep = nullptr;
            const unsigned long long addr = std::strtoull(ks.c_str(), &ep, 0);
            if (!ep || *ep != '\0' || addr < lo || addr > hi) continue;
            bool is_byte = false;
            unsigned long long val = 0;
            if (it.value().is_string()) {
                std::string vs = it.value().get<std::string>();
                if (vs.size() > 2 && (vs[0] == 'b' || vs[0] == 'B') && vs[1] == ':') {
                    is_byte = true;
                    vs = vs.substr(2);
                }
                ep = nullptr;
                val = std::strtoull(vs.c_str(), &ep, 0);
                if (!ep || *ep != '\0') continue;
            } else if (it.value().is_number_integer()) {
                val = static_cast<unsigned long long>(it.value().get<int64_t>());
            } else {
                continue;
            }
            if (!is_byte && (addr & 1ULL) != 0) continue;
            if (val <= (is_byte ? 0xFFULL : 0xFFFFULL)) {
                dst.push_back(Arena::PartOvr{ static_cast<uint32_t>(addr), static_cast<uint16_t>(val), is_byte });
            }
        }
    };
    if (j.contains("part_overrides")) parse_ovr_map(j["part_overrides"], 0x80050000ULL, 0x80053FFFULL, a.part_overrides);
    if (j.contains("bone_overrides")) parse_ovr_map(j["bone_overrides"], 0x800785B0ULL, 0x80079B2FULL, a.bone_overrides);
    if (j.contains("picture") && j["picture"].is_string()) {
        const std::filesystem::path pic = folder / std::filesystem::u8path(j["picture"].get<std::string>());
        std::error_code ec;
        // (a pieces file: its first four bytes say so -- an arena whose file can't be read keeps the based-on arena's set and crowd)
        char magic[4] = {};
        if (std::filesystem::is_regular_file(pic, ec)) { std::ifstream f(pic, std::ios::binary); f.read(magic, 4); }
        if (!std::memcmp(magic, "W13A", 4)) { a.picture = pic; a.flags |= 4u; }
        else fprintf(stderr, "[arenas] %s: its \"picture\" isn't there or isn't a pieces file: its set and crowd are the based-on arena's\n", folder.filename().string().c_str());
    }
    if ((a.flags & 4u) && j.contains("ring") && j["ring"].is_object()) {
        const json& rr = j["ring"];
        bool ok = rr.contains("ropes") && rr["ropes"].is_array() && rr["ropes"].size() == 4;
        for (size_t k = 0; ok && k < 4; k++) {
            const json& c = rr["ropes"][k];
            ok = c.is_array() && c.size() == 3;
            for (size_t ch = 0; ok && ch < 3; ch++) {
                ok = c[ch].is_number_integer() && c[ch].get<int>() >= 0 && c[ch].get<int>() <= 255;
                if (ok) a.ropes[k][ch] = uint8_t(c[ch].get<int>());
            }
        }
        ok = ok && rr.contains("corners") && rr["corners"].is_array() && rr["corners"].size() == 3;
        for (size_t k = 0; ok && k < 3; k++) {
            const json& c = rr["corners"][k];
            ok = c.is_array() && c.size() == 3;
            for (size_t ch = 0; ok && ch < 3; ch++) {
                ok = c[ch].is_number_integer() && c[ch].get<int>() >= -4000 && c[ch].get<int>() <= 4000;
                if (ok) a.corners[k][ch] = int16_t(c[ch].get<int>());
            }
        }
        if (ok) {
            a.ring = true;
            a.ring_per_corner = rr.value("per_corner", false);
        }
        else fprintf(stderr, "[arenas] %s: its \"ring\" isn't {\"ropes\": [[r, g, b] x 4]}: , \"corners\": [[x, y, z] x 3]}: its ring is No Mercy's\n", folder.filename().string().c_str());
    }
    a.per_rope_colors = j.value("per_rope_colors", false);
    if (j.contains("rope_colors") && j["rope_colors"].is_array() && j["rope_colors"].size() == 3) {
        bool ok = true;
        for (size_t r = 0; ok && r < 3; r++) {
            const json& rv = j["rope_colors"][r];
            ok = rv.is_array() && rv.size() == 4;
            for (size_t k = 0; ok && k < 4; k++) {
                const json& cv = rv[k];
                ok = cv.is_array() && cv.size() == 3;
                for (size_t ch = 0; ok && ch < 3; ch++) {
                    ok = cv[ch].is_number_integer() && cv[ch].get<int>() >= 0 && cv[ch].get<int>() <= 255;
                    if (ok) a.rope_colors[r][k][ch] = uint8_t(cv[ch].get<int>());
                }
            }
        }
        if (ok) a.has_rope_colors = true;
    }
    a.no_stage = j.value("no_stage", false);
    if (j.contains("has_titantron") && j["has_titantron"].is_boolean()) {
        a.has_titantron = j["has_titantron"].get<bool>() ? 1 : 0;
    }
    if (j.contains("pyro") && j["pyro"].is_object()) {
        const auto& pj = j["pyro"];
        if (pj.contains("offset") && pj["offset"].is_array() && pj["offset"].size() >= 3) {
            a.pyro.offset[0] = pj["offset"][0].get<float>();
            a.pyro.offset[1] = pj["offset"][1].get<float>();
            a.pyro.offset[2] = pj["offset"][2].get<float>();
            a.pyro.has_offset = true;
        }
        if (pj.contains("z") && pj["z"].is_number()) { a.pyro.z = pj["z"].get<float>(); a.pyro.has_z = true; }
        if (pj.contains("width") && pj["width"].is_number()) { a.pyro.width = pj["width"].get<float>(); a.pyro.has_width = true; }
        if (pj.contains("height") && pj["height"].is_number()) { a.pyro.height = pj["height"].get<float>(); a.pyro.has_height = true; }
        if (pj.contains("emitters") && pj["emitters"].is_array()) {
            for (const auto& em : pj["emitters"]) {
                if (em.is_array() && em.size() >= 3 && em[0].is_number() && em[1].is_number() && em[2].is_number()) {
                    a.pyro.emitters.push_back({ em[0].get<float>(), em[1].get<float>(), em[2].get<float>() });
                }
            }
        }
    }
    if (j.contains("crowd_props") && j["crowd_props"].is_array()) {
        for (const auto& cp : j["crowd_props"]) {
            if (cp.is_array() && cp.size() >= 4 &&
                cp[0].is_number() && cp[1].is_number() && cp[2].is_number() && cp[3].is_number()) {
                a.crowd_props.push_back({
                    cp[0].get<int>(), cp[1].get<int>(), cp[2].get<int>(), cp[3].get<int>()
                });
            }
        }
    }
    a.no_table = j.value("no_table", false);
    a.no_steps = j.value("no_steps", a.no_table);
    a.bw_mode = j.value("bw_mode", false);
    if (j.contains("match_start") && j["match_start"].is_string()) {
        const std::string ms = j["match_start"].get<std::string>();
        if (ms == "in_ring_taunt") a.match_start = 1;
        else if (ms == "ringside_walk") a.match_start = 2;
    }
    if (j.contains("entrance_start") && j["entrance_start"].is_array() && j["entrance_start"].size() == 2 &&
        j["entrance_start"][0].is_number() && j["entrance_start"][1].is_number()) {
        a.entrance_start[0] = float(j["entrance_start"][0].get<double>());
        a.entrance_start[1] = float(j["entrance_start"][1].get<double>());
        a.has_entrance_start = true;
    }
    if ((a.flags & 4u) && j.contains("stands") && j["stands"].is_string()) {
        const std::filesystem::path st = folder / std::filesystem::u8path(j["stands"].get<std::string>());
        std::error_code ec;
        char magic[4] = {};
        if (std::filesystem::is_regular_file(st, ec)) { std::ifstream f(st, std::ios::binary); f.read(magic, 4); }
        if (!std::memcmp(magic, "W13D", 4)) a.stands = st;
        else fprintf(stderr, "[arenas] %s: its \"stands\" isn't there or isn't a stands file: its stands stay empty\n", folder.filename().string().c_str());
    }
    // Empty arena with no crowd: explicit "no_crowd": true, OR a WWE '13/'12 arena with custom .w13 geometry
    // and no stands.w13d (such as Halftime Heat). Never mute AKI N64 arenas (World Tour, VPW64, VPW2),
    // which bake their own audience directly into arena.w13 and always have live crowd ambience & cheers!
    const std::string parent_dir = folder.parent_path().filename().string();
    const bool is_wwe_folder = (parent_dir == "wwe13_arenas" || parent_dir == "wwe12_arenas");
    const bool w13_empty_arena = is_wwe_folder && ((a.flags & 4u) != 0u) && a.stands.empty() &&
                                 !a.picture.empty() && (a.picture.extension() == ".w13");
    a.no_crowd = j.value("no_crowd", w13_empty_arena);
    if (j.contains("crowd") && j["crowd"].is_string()) {
        std::string cm = j["crowd"].get<std::string>();
        for (char& c : cm) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (cm == "2d" || cm == "classic" || cm == "n64") a.crowd_override = 0;
        else if (cm == "3d" || cm == "full" || cm == "wwe13") a.crowd_override = 1;
        else if (cm == "none" || cm == "empty" || cm == "off") { a.crowd_override = 2; a.no_crowd = true; }
    }
    if (j.contains("announcers")) {
        if (j["announcers"].is_boolean()) {
            a.announcers_override = j["announcers"].get<bool>() ? 1 : 0;
        } else if (j["announcers"].is_object() && j["announcers"].contains("enabled") && j["announcers"]["enabled"].is_boolean()) {
            a.announcers_override = j["announcers"]["enabled"].get<bool>() ? 1 : 0;
        }
    }
    // Per-arena commentator booth selection via arena.json["commentators"]:
    //   Accepts an array of speaker names (["jr", "king"], ["cole", "king"], ["tony", "bobby"], [] for none),
    //   a string ("jr+king", "cole+king", "tony+bobby", "none", "off"), or false (none).
    //   Speaker IDs: jr (Jim Ross), king (Jerry Lawler), cole (Michael Cole), tony (Tony Schiavone), bobby (Bobby Heenan).
    if (j.contains("commentators")) {
        auto parse_spk_token = [](std::string tok) -> uint32_t {
            for (char& c : tok) c = char(std::tolower(static_cast<unsigned char>(c)));
            while (!tok.empty() && (tok.front() == ' ' || tok.front() == '\t')) tok.erase(tok.begin());
            while (!tok.empty() && (tok.back() == ' ' || tok.back() == '\t')) tok.pop_back();
            if (tok == "jr" || tok == "j" || tok == "jim" || tok == "jim ross" || tok == "jim_ross" || tok == "ross") return 0x01u;
            if (tok == "king" || tok == "k" || tok == "jerry" || tok == "jerry lawler" || tok == "jerry_lawler" || tok == "lawler") return 0x02u;
            if (tok == "cole" || tok == "c" || tok == "michael" || tok == "michael cole" || tok == "michael_cole") return 0x04u;
            if (tok == "tony" || tok == "t" || tok == "schiavone" || tok == "tony schiavone" || tok == "tony_schiavone") return 0x08u;
            if (tok == "bobby" || tok == "b" || tok == "heenan" || tok == "brain" || tok == "bobby heenan" || tok == "bobby_heenan") return 0x10u;
            return 0u;
        };
        const auto& cj = j["commentators"];
        if (cj.is_boolean()) {
            if (!cj.get<bool>()) a.commentators_mask = 0;
        } else if (cj.is_array()) {
            uint32_t m = 0u;
            for (const auto& el : cj) {
                if (el.is_string()) m |= parse_spk_token(el.get<std::string>());
            }
            a.commentators_mask = static_cast<int32_t>(m & 0x1Fu);
        } else if (cj.is_string()) {
            std::string s = cj.get<std::string>();
            for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
            if (s == "none" || s == "off" || s.empty()) {
                a.commentators_mask = 0;
            } else if (s != "default" && s != "auto") {
                uint32_t m = 0u;
                size_t pos = 0;
                while (pos < s.size()) {
                    size_t sep = s.find_first_of("+,|/&", pos);
                    if (sep == std::string::npos) sep = s.size();
                    m |= parse_spk_token(s.substr(pos, sep - pos));
                    pos = sep + 1;
                }
                a.commentators_mask = static_cast<int32_t>(m & 0x1Fu);
            }
        }
    }
    {
        std::error_code mec;
        bool music_disabled = false;
        if (j.contains("music")) {
            if (j["music"].is_boolean() && !j["music"].get<bool>()) {
                music_disabled = true;
            } else if (j["music"].is_string()) {
                const std::string ms = j["music"].get<std::string>();
                if (ms.empty() || ms == "none" || ms == "off") {
                    music_disabled = true;
                } else {
                    const std::filesystem::path mp = folder / std::filesystem::u8path(ms);
                    if (std::filesystem::is_regular_file(mp, mec)) a.music_path = mp;
                    else fprintf(stderr, "[arenas] %s: music file \"%s\" not found\n", folder.filename().string().c_str(), ms.c_str());
                }
            } else if (j["music"].is_object()) {
                const auto& mj = j["music"];
                if (mj.contains("volume") && mj["volume"].is_number()) {
                    a.music_volume = std::clamp(mj["volume"].get<float>(), 0.0f, 2.0f);
                }
                if (mj.contains("loop") && mj["loop"].is_boolean()) {
                    a.music_loop = mj["loop"].get<bool>();
                }
                if (mj.contains("file") && mj["file"].is_string()) {
                    const std::string ms = mj["file"].get<std::string>();
                    if (ms.empty() || ms == "none" || ms == "off") {
                        music_disabled = true;
                    } else {
                        const std::filesystem::path mp = folder / std::filesystem::u8path(ms);
                        if (std::filesystem::is_regular_file(mp, mec)) a.music_path = mp;
                        else fprintf(stderr, "[arenas] %s: music file \"%s\" not found\n", folder.filename().string().c_str(), ms.c_str());
                    }
                }
            }
        }
        // Auto-discover bgm.(mp3|ogg|flac|wav) or music.(mp3|ogg|flac|wav) placed directly in the arena folder.
        a.music_disabled = music_disabled;
        if (!music_disabled && a.music_path.empty()) {
            static const char* const kAudioExts[] = { ".mp3", ".ogg", ".flac", ".wav" };
            static const char* const kAudioStems[] = { "bgm", "music" };
            for (const char* st : kAudioStems) {
                for (const char* ex : kAudioExts) {
                    const std::filesystem::path cand = folder / (std::string(st) + ex);
                    if (std::filesystem::is_regular_file(cand, mec)) {
                        a.music_path = cand;
                        break;
                    }
                }
                if (!a.music_path.empty()) break;
            }
        }
    }
    if (!a.stands.empty() && j.contains("signs") && j["signs"].is_string()) {
        const std::filesystem::path sg = folder / std::filesystem::u8path(j["signs"].get<std::string>());
        std::error_code ec;
        char magic[4] = {};
        if (std::filesystem::is_regular_file(sg, ec)) { std::ifstream f(sg, std::ios::binary); f.read(magic, 4); }
        if (!std::memcmp(magic, "W13G", 4)) a.signs = sg;
        else fprintf(stderr, "[arenas] %s: its \"signs\" isn't there or isn't a signs file: its fans hold none\n", folder.filename().string().c_str());
    }
    {
        std::error_code sec;
        if (j.contains("stage_wall") && j["stage_wall"].is_string()) {
            const std::filesystem::path p = folder / std::filesystem::u8path(j["stage_wall"].get<std::string>());
            if (std::filesystem::is_regular_file(p, sec)) a.stage_wall = p;
        }
        if (j.contains("stage_banner") && j["stage_banner"].is_string()) {
            const std::filesystem::path p = folder / std::filesystem::u8path(j["stage_banner"].get<std::string>());
            if (std::filesystem::is_regular_file(p, sec)) a.stage_banner = p;
        }
        // Also auto-discover custom stage_wall.* / stage_banner.* videos placed directly in any arena folder.
        if (a.stage_wall.empty() || a.stage_banner.empty()) {
            for (const auto& entry : std::filesystem::directory_iterator(folder, sec)) {
                if (!entry.is_regular_file(sec)) continue;
                std::string stem = entry.path().stem().string();
                for (char& c : stem) c = char(std::tolower(static_cast<unsigned char>(c)));
                if (a.stage_wall.empty() && stem == "stage_wall") a.stage_wall = entry.path();
                if (a.stage_banner.empty() && stem == "stage_banner") a.stage_banner = entry.path();
            }
        }
    }
    std::error_code ec;
    for (const auto& entry : std::filesystem::directory_iterator(folder / "files", ec)) {
        if (entry.path().extension() != ".bin") continue;
        char* end = nullptr;
        const std::string stem = entry.path().stem().string();
        const unsigned long id = strtoul(stem.c_str(), &end, 16);
        if (stem.empty() || *end || id == 0 || id >= PREVIEW_ID) continue;
        add_file(a, uint32_t(id), entry.path());
    }
    if (j.contains("lighting") && j["lighting"].is_object()) {
        a.has_lighting = parse_lighting_json(j["lighting"], a.lighting);
    }
    {
        std::error_code lec;
        const std::filesystem::path lp = folder / "lighting.json";
        if (std::filesystem::is_regular_file(lp, lec)) {
            std::ifstream lf(lp);
            json lj = json::parse(lf, nullptr, false);
            if (parse_lighting_json(lj, a.lighting)) a.has_lighting = true;
        }
    }
    add_file(a, LABEL_ID, folder / "label.bin");
    add_file(a, PREVIEW_ID, folder / "preview.bin");
    {
        std::error_code gec;
        const std::filesystem::path bp = folder / "backdrop.bin";
        if (std::filesystem::is_regular_file(bp, gec) && std::filesystem::file_size(bp, gec) == 38432u) a.backdrop_path = bp;
        const std::filesystem::path np = folder / "nameplate.bin";
        if (std::filesystem::is_regular_file(np, gec) && std::filesystem::file_size(np, gec) == 4u * 2576u) a.nameplate_path = np;
        const std::filesystem::path hdp = folder / "preview_hd.png";
        const std::filesystem::path vs_png = folder / "vs_backdrop.png";
        if (std::filesystem::is_regular_file(hdp, gec)) a.hd_preview_path = hdp;
        const std::filesystem::path hdb = folder / "backdrop_hd.png";
        if (std::filesystem::is_regular_file(hdb, gec)) a.hd_backdrop_path = hdb;
        else if (std::filesystem::is_regular_file(vs_png, gec)) a.hd_backdrop_path = vs_png;
        const std::filesystem::path hdbar = folder / "nameplate_bar.png";
        if (std::filesystem::is_regular_file(hdbar, gec)) a.hd_nameplate_bar_path = hdbar;
        const std::filesystem::path hdlogo = folder / "nameplate_logo.png";
        if (std::filesystem::is_regular_file(hdlogo, gec)) a.hd_nameplate_logo_path = hdlogo;
        const std::filesystem::path hdsb = folder / "show_open_banner.png";
        if (std::filesystem::is_regular_file(hdsb, gec)) a.hd_show_banner_path = hdsb;
        const std::filesystem::path hdbug = folder / "show_open_bug.png";
        if (std::filesystem::is_regular_file(hdbug, gec)) a.hd_show_bug_path = hdbug;
    }
    return "";
}

// Reads the arena folders, once per run: the player's own arenas folder (or
// the folder named by WCW_ARENAS_DIR for testing), then the arenas made from
// the player's WWE '13 disc, then the classic AKI arenas, in that order so
// existing arenas keep their numbers.
void scan_locked() {
    if (g_scanned) return;
    g_scanned = true;
    const char* from_environment = getenv("WCW_ARENAS_DIR");          // (QA: the test arenas)
    const std::filesystem::path root = (from_environment && from_environment[0]) ? std::filesystem::path(from_environment) : arcade::program_folder() / "arenas";
    std::error_code ec;
    // Optional built-in arena lighting presets (arenas/lighting_defaults.json keyed by arena number string).
    if (std::filesystem::is_regular_file(root / "lighting_defaults.json", ec)) {
        std::ifstream lf(root / "lighting_defaults.json");
        json lj = json::parse(lf, nullptr, false);
        if (lj.is_object()) {
            for (auto it = lj.begin(); it != lj.end(); ++it) {
                char* end = nullptr;
                long id = std::strtol(it.key().c_str(), &end, 10);
                if (end && *end == '\0' && id >= 0 && id < 256 && it.value().is_object()) {
                    arcade_view::ArenaLighting al{};
                    if (parse_lighting_json(it.value(), al)) builtin_lighting[int(id)] = al;
                }
            }
        }
    }
    struct FolderEntry { std::filesystem::path path; int game_cat; };
    std::vector<FolderEntry> folders;
    {
        std::vector<std::filesystem::path> custom;
        for (const auto& entry : std::filesystem::directory_iterator(root, ec)) {
            if (entry.is_directory(ec) && entry.path().filename().string()[0] != '_') custom.push_back(entry.path());
        }
        std::sort(custom.begin(), custom.end());
        for (auto& p : custom) folders.push_back({ std::move(p), CAT_CUSTOM });
    }
    // (wwe13 step 3c, 2026-11-29) then the arenas the game made from the player's own WWE '13 disc (content\wwe13_arenas:
    //  arcade_wwe13_media.cpp), after the player's own, so those keep their numbers
    {
        std::vector<std::filesystem::path> made;
        for (const auto& entry : std::filesystem::directory_iterator(arcade::program_folder() / "content" / "wwe13_arenas", ec)) {
            if (entry.is_directory(ec) && entry.path().filename().string()[0] != '_') made.push_back(entry.path());
        }
        std::sort(made.begin(), made.end());
        for (auto& p : made) folders.push_back({ std::move(p), CAT_WWE13 });
    }
    // WWE '12 arenas built from the player's own WWE '12 disc (content\wwe12_arenas)
    {
        std::vector<std::filesystem::path> made12;
        for (const auto& entry : std::filesystem::directory_iterator(arcade::program_folder() / "content" / "wwe12_arenas", ec)) {
            if (entry.is_directory(ec) && entry.path().filename().string()[0] != '_') made12.push_back(entry.path());
        }
        std::sort(made12.begin(), made12.end());
        for (auto& p : made12) folders.push_back({ std::move(p), CAT_WWE12 });
    }
    // Classic AKI N64 arenas (VPW2, World Tour, VPW64) built from the player's own ROMs into content\aki_arenas,
    // scanned after content\wwe13_arenas so existing WWE '13 arena indices stay unchanged.
    {
        std::vector<std::filesystem::path> aki_made;
        for (const auto& entry : std::filesystem::directory_iterator(arcade::program_folder() / "content" / "aki_arenas", ec)) {
            if (entry.is_directory(ec) && entry.path().filename().string()[0] != '_') aki_made.push_back(entry.path());
        }
        std::sort(aki_made.begin(), aki_made.end());
        for (auto& p : aki_made) {
            const std::string fn = p.filename().string();
            int cat = CAT_CUSTOM;
            if (fn.rfind("wt_", 0) == 0) cat = CAT_WORLDTOUR;
            else if (fn.rfind("vpw64_", 0) == 0) cat = CAT_VPW64;
            else if (fn.rfind("vpw2_", 0) == 0) cat = CAT_VPW2;
            folders.push_back({ std::move(p), cat });
        }
    }
    auto is_wwe13_modern_folder = [](const std::string& fn) -> bool {
        static const char* const kModern[] = {
            "smackdown_wwe13", "raw_wwe13", "nxt_wwe13", "superstars_wwe13",
            "over_the_limit_wwe13", "capitol_punishment_wwe13", "money_in_the_bank_wwe13",
            "summerslam_wwe13", "night_of_champions_wwe13", "hell_in_a_cell_wwe13",
            "vengeance_wwe13", "survivor_series_wwe13", "tlc_wwe13",
            "royal_rumble_wwe13", "elimination_chamber_wwe13", "wrestlemania_xxviii_wwe13",
            "extreme_rules_wwe13",
        };
        for (const char* m : kModern) if (fn == m) return true;
        return false;
    };
    for (const auto& fe : folders) {
        Arena a;
        a.game_cat = fe.game_cat;
        if (fe.game_cat == CAT_WWE13) a.is_wwe13_modern = is_wwe13_modern_folder(fe.path.filename().string());
        const std::string wrong = read_one(fe.path, a);
        if (!wrong.empty()) { fprintf(stderr, "[arenas] %s: %s: skipped\n", fe.path.filename().string().c_str(), wrong.c_str()); continue; }
        if (!a.files.count(LABEL_ID)) a.gen_label = make_arena_label_tex(strip_game_suffix(a.full_name.empty() ? a.name : a.full_name));
        fprintf(stderr, "[arenas] %s: \"%s\", based on %d, %zu files\n", fe.path.filename().string().c_str(), a.name.c_str(), a.based_on, a.files.size());
        arenas.push_back(std::move(a));
    }
    fflush(stderr);
}

void scan() {
    std::lock_guard<std::recursive_mutex> lk(g_scan_mtx);
    scan_locked();
}

}  // namespace

// ---- the arena choice (wwe13crowd step 10 S4, 2026-12-01; notes PLAN_step11 11e) ---------------------------------------------
// Which arena the next match plays in is the exe's: the arena numbers, which of them can be played, the one picked and the one in
// play, a folder arena's files. Until now it was the mod's (mod src/arena.c a_pick / a_in, its copy of the folder arenas filled
// through recomp_arcade_arena_get). The arena numbers: 0-9 the game's ten (its venues), 10 + k the arcade's own k (the importer's
// list: romimport ri_wmarenas.cpp ARENAS), then the folder arenas in scan() order.
//
// THE CHOICE INTERFACE -- the one way the mod reaches the choice (mod src/arena.c declares these imports and nothing else of it;
// docs/WWE13.md "The arena choice"): every reader of the choice in the mod asks through these, none keeps a copy of it.
//   recomp_arcade_choice_count()        how many arena numbers there are
//   recomp_arcade_choice_there(a)       1: arena a can be played (an arcade arena only when its source game is in)
//   recomp_arcade_choice_random(r)      an arena drawn from the number r: any arena that can be played
//   recomp_arcade_choice_venue(a)       the game's venue byte arena a plays with
//   recomp_arcade_choice_plays_as(a)    the built-in arena a plays as (itself, unless it is a folder arena)
//   recomp_arcade_choice_label(a)       1: folder arena a has a label of its own (its file: recomp_arcade_choice_file 0x7000 + i)
//   recomp_arcade_choice_choose(a)      the arena for the next match (one that can't be played: -1, the game's venue as it is)
//   recomp_arcade_choice_picked()       the arena chosen (-1: none)
//   recomp_arcade_choice_current()      the arena in play: 0-9 the game's (its venue byte), 10.. the arcade's or what a folder
//                                       arena plays as
//   recomp_arcade_choice_file(file, dest)  the folder arena's own file `file` while it plays (or its label, 0x7000 + i): its size,
//                                       its bytes put at dest if dest isn't 0; 0 when it has none (the game's file is used)
//   recomp_arcade_choice_frame()        once a frame (the mod's frame, mod src/arena.c arena_frame): back in the menus or at the
//                                       title after the match it was chosen for, the choice is cleared
// Writers: the ARENA page (mod src/arena.c arena_page_frame), QA's and the attract demo's arena, a story's arena (mod src/logic.c).
namespace {
constexpr uint32_t FOLDER_LABEL_FILE0 = 0x7000u;        // legacy 16-bit IDs for first 233 folder labels (0x7000..0x70E8)
constexpr uint32_t CAT_LABEL_FILE0 = 0x70E9u;           // arena game-category labels (0x70E9..0x70F0)
constexpr uint32_t FOLDER_PREVIEW_FILE0 = 0x7100u;      // legacy 16-bit IDs for first 233 folder previews (0x7100..0x7675)
constexpr uint32_t CHOICE_BACKDROP_FILE0 = 0x7700u;     // 40 tiles (0x7700..0x7727) for active arena's 320x240 CI4 VS backdrop
constexpr uint32_t CHOICE_NAMEPLATE_FILE0 = 0x7780u;    // legacy 4 CI8 TEX\0 tiles per choice 0..255 (0x7780..0x7B7F)
constexpr uint32_t LEGACY_FOLDER_MAX = 233u;            // 0x70E9 - 0x7000; preserves 16-bit RDRAM pool IDs untouched
constexpr uint32_t WIDE_FOLDER_MAX = 4096u;             // lifted N64 256-arena single-byte cap (supports 4096+ folder arenas)
constexpr uint32_t WIDE_FOLDER_LABEL_FILE0 = 0x10000u;  // 32-bit virtual IDs for folder labels (0x10000..0x10FFF)
constexpr uint32_t WIDE_FOLDER_PREVIEW_FILE0 = 0x12000u;// 32-bit virtual IDs for folder previews (6 tiles each, 0x12000..0x17FFF)
constexpr uint32_t WIDE_NAMEPLATE_FILE0 = 0x20000u;     // 32-bit virtual IDs for nameplates on choices >= 256 (4 tiles each)
constexpr uint32_t WIDE_GROUP_LABEL_FILE0 = 0x30000u;   // 32-bit virtual IDs for configurable arena group labels (0x30000..0x30FFF)
constexpr uint32_t WIDE_GROUP_MAX = 4096u;
int added_n();
int folder_n();

struct ArenaGroup {
    std::string id;
    std::string name;
    bool hidden = false;
    bool is_unassigned_bucket = false;
    bool is_favorites = false;
    std::vector<std::string> sources;
    std::vector<std::string> arenas_list;
    std::vector<std::string> exclude;
    std::vector<uint8_t> label_tex;
};
std::vector<ArenaGroup> g_arena_groups;
bool g_arena_groups_loaded = false;

std::string to_lower_copy(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string choice_sid_impl(int a) {
    static const char* const kStockSids[10] = {
        "raw_is_war", "no_mercy", "smackdown", "king_of_the_ring", "summerslam",
        "survivor_series", "royal_rumble", "wrestlemania", "backlash", "armageddon"
    };
    static const char* const kAddedSids[13] = {
        "monday_nitro", "halloween_havoc", "bash_at_the_beach", "raw_is_war_wm2000",
        "souled_out", "superbrawl", "starrcade",
        "sunday_night_heat_wm2000", "royal_rumble_wm2000", "king_of_the_ring_wm2000",
        "survivor_series_wm2000", "wrestlemania_wm2000", "summerslam_wm2000"
    };
    if (a >= 0 && a < 10) return kStockSids[a];
    const int an = added_n();
    if (a >= 10 && a < 10 + an) {
        const int k = a - 10;
        return (k < 13) ? std::string(kAddedSids[k]) : ("added_" + std::to_string(k));
    }
    const int i = a - (10 + an);
    if (i >= 0 && i < folder_n()) return arenas[size_t(i)].id;
    return "arena_" + std::to_string(a);
}

std::string choice_source_key(int a) {
    int cat = CAT_CUSTOM;
    if (a < 10) cat = CAT_NOMERCY;
    else if (a < 10 + added_n()) cat = ri::wm_arena_source(a - 10) == 2u ? CAT_WM2000 : CAT_REVENGE;
    else {
        const int i = a - (10 + added_n());
        cat = (i >= 0 && i < folder_n()) ? arenas[size_t(i)].game_cat : CAT_CUSTOM;
    }
    switch (cat) {
        case CAT_NOMERCY: return "nomercy";
        case CAT_WM2000: return "wm2000";
        case CAT_REVENGE: return "revenge";
        case CAT_WORLDTOUR: return "worldtour";
        case CAT_VPW64: return "vpw64";
        case CAT_VPW2: return "vpw2";
        case CAT_WWE13: return "wwe13";
        case CAT_WWE12: return "wwe12";
        default: return "mods";
    }
}

bool arena_matches_token(int a, const std::string& raw_tok) {
    const std::string tok = to_lower_copy(raw_tok);
    if (tok.empty()) return false;
    if (tok == choice_sid_impl(a)) return true;
    if (a < 10 && tok == ("stock_" + std::to_string(a))) return true;
    if (a >= 10 && a < 10 + added_n() && tok == ("added_" + std::to_string(a - 10))) return true;
    if (tok == std::to_string(a)) return true;
    const int i = a - (10 + added_n());
    if (i >= 0 && i < folder_n()) {
        if (tok == to_lower_copy(arenas[size_t(i)].folder.filename().string())) return true;
        if (tok == to_lower_copy(arenas[size_t(i)].name)) return true;
    }
    return false;
}

bool source_matches_token(const std::string& src, const std::string& raw_tok) {
    const std::string tok = to_lower_copy(raw_tok);
    if (tok == src) return true;
    if (src == "mods" && (tok == "custom" || tok == "folders")) return true;
    if (src == "nomercy" && (tok == "wwf_no_mercy" || tok == "stock")) return true;
    if (src == "wm2000" && tok == "wrestlemania_2000") return true;
    if (src == "revenge" && (tok == "wcw_revenge" || tok == "wcw_nwo_revenge")) return true;
    if (src == "worldtour" && (tok == "wcw_world_tour" || tok == "wt")) return true;
    return false;
}

void prepend_favorites_arena_group() {
    ArenaGroup fav;
    fav.id = "_favorites";
    fav.name = "FAVORITES";
    fav.is_favorites = true;
    fav.label_tex = make_arena_label_tex(fav.name);
    g_arena_groups.insert(g_arena_groups.begin(), std::move(fav));
}

void build_default_arena_groups() {
    g_arena_groups.clear();
    prepend_favorites_arena_group();
    static const char* const kDefIds[CAT_COUNT] = {
        "nomercy", "wm2000", "revenge", "worldtour", "vpw64", "vpw2", "wwe13", "wwe12", "mods"
    };
    for (int c = 0; c < CAT_COUNT; c++) {
        ArenaGroup g;
        g.id = kDefIds[c];
        g.name = CAT_LABELS[c];
        g.sources.push_back(kDefIds[c]);
        g.label_tex = make_arena_label_tex(g.name);
        g_arena_groups.push_back(std::move(g));
    }
}

void ensure_arena_groups() {
    if (g_arena_groups_loaded) return;
    g_arena_groups_loaded = true;
    scan();
    const char* from_env = getenv("WCW_ARENAS_DIR");
    const std::filesystem::path root = (from_env && from_env[0]) ? std::filesystem::path(from_env) : (arcade::program_folder() / "arenas");
    const std::filesystem::path cfg_path = root / "groups.json";
    std::error_code ec;
    if (!std::filesystem::is_regular_file(cfg_path, ec)) {
        build_default_arena_groups();
        return;
    }
    std::ifstream in(cfg_path);
    const json j = in.good() ? json::parse(in, nullptr, false) : json();
    if (j.is_discarded() || !j.is_object() || !j.contains("groups") || !j["groups"].is_array()) {
        fprintf(stderr, "[arenas] %s: invalid groups.json (expected {\"groups\": [...]}); using defaults\n",
                cfg_path.string().c_str());
        build_default_arena_groups();
        return;
    }
    g_arena_groups.clear();
    for (const auto& gj : j["groups"]) {
        if (!gj.is_object()) continue;
        if (gj.value("hidden", false)) continue;
        const std::string name = gj.value("name", std::string());
        if (name.empty()) continue;
        ArenaGroup g;
        g.id = to_lower_copy(gj.value("id", name));
        g.name = name;
        auto read_str_arr = [](const json& obj, const char* key, std::vector<std::string>& dst) {
            if (!obj.contains(key) || !obj[key].is_array()) return;
            for (const auto& v : obj[key]) {
                if (v.is_string() && !v.get<std::string>().empty()) dst.push_back(v.get<std::string>());
                else if (v.is_number_integer()) dst.push_back(std::to_string(v.get<int64_t>()));
            }
        };
        read_str_arr(gj, "sources", g.sources);
        read_str_arr(gj, "arenas", g.arenas_list);
        read_str_arr(gj, "exclude", g.exclude);
        g.label_tex = make_arena_label_tex(g.name);
        g_arena_groups.push_back(std::move(g));
    }
    if (g_arena_groups.empty()) {
        fprintf(stderr, "[arenas] %s: no visible groups defined; using defaults\n", cfg_path.string().c_str());
        build_default_arena_groups();
        return;
    }
    prepend_favorites_arena_group();
    const bool include_unassigned = j.value("include_unassigned", true);
    if (include_unassigned) {
        ArenaGroup u;
        u.id = "_unassigned";
        u.name = j.value("unassigned_group_name", std::string("OTHER ARENAS"));
        if (u.name.empty()) u.name = "OTHER ARENAS";
        u.is_unassigned_bucket = true;
        u.label_tex = make_arena_label_tex(u.name);
        g_arena_groups.push_back(std::move(u));
    }
    fprintf(stderr, "[arenas] loaded %zu arena groups from %s\n", g_arena_groups.size(), cfg_path.string().c_str());
    fflush(stderr);
}

std::vector<int32_t> group_members_impl(int32_t group_idx, const std::vector<int32_t>& playable_all) {
    ensure_arena_groups();
    std::vector<int32_t> out;
    if (group_idx < 0 || size_t(group_idx) >= g_arena_groups.size()) return out;
    const ArenaGroup& g = g_arena_groups[size_t(group_idx)];

    auto member_of_normal = [&](const ArenaGroup& grp, const std::vector<int32_t>& pool) -> std::vector<int32_t> {
        std::vector<int32_t> res;
        auto is_excluded = [&](int32_t a) -> bool {
            for (const auto& ex : grp.exclude) if (arena_matches_token(a, ex)) return true;
            return false;
        };
        auto add_unique = [&](int32_t a) {
            if (is_excluded(a)) return;
            if (std::find(res.begin(), res.end(), a) == res.end()) res.push_back(a);
        };
        // 1. Explicit arena list first (preserves custom ordering)
        for (const auto& tok : grp.arenas_list) {
            for (int32_t a : pool) {
                if (arena_matches_token(a, tok)) { add_unique(a); break; }
            }
        }
        // 2. Source-game rules in playable scan order
        if (!grp.sources.empty()) {
            for (int32_t a : pool) {
                const std::string src = choice_source_key(a);
                for (const auto& stok : grp.sources) {
                    if (source_matches_token(src, stok)) { add_unique(a); break; }
                }
            }
        }
        return res;
    };

    if (g.is_favorites) {
        const auto fav_sids = nm::custom_groups::arena_favorite_sids();
        for (const std::string& fsid : fav_sids) {
            for (int32_t a : playable_all) {
                if (to_lower_copy(choice_sid_impl(a)) == fsid) {
                    if (std::find(out.begin(), out.end(), a) == out.end()) out.push_back(a);
                    break;
                }
            }
        }
        return out;
    }
    if (!g.is_unassigned_bucket) {
        return member_of_normal(g, playable_all);
    }
    // Unassigned fallback bucket: collect every playable arena not claimed by any normal group.
    std::vector<bool> claimed(playable_all.size(), false);
    for (size_t gi = 0; gi < g_arena_groups.size(); gi++) {
        if (g_arena_groups[gi].is_unassigned_bucket || g_arena_groups[gi].is_favorites) continue;
        const auto m = member_of_normal(g_arena_groups[gi], playable_all);
        for (int32_t a : m) {
            for (size_t idx = 0; idx < playable_all.size(); idx++) {
                if (playable_all[idx] == a) claimed[idx] = true;
            }
        }
    }
    for (size_t idx = 0; idx < playable_all.size(); idx++) {
        if (!claimed[idx]) out.push_back(playable_all[idx]);
    }
    return out;
}
constexpr uint32_t BACKDROP_TOTAL_BYTES = 38432u;       // 32B TLUT + 40 * 960B CI4 tiles
constexpr uint32_t NAMEPLATE_TILE_BYTES = 2576u;        // 16B TEX\0 + 512B CI8 TLUT + 2048B 64x32 CI8 pixels
int added_n();
int folder_n();

std::filesystem::path choice_backdrop_file_path(int a) {
    if (a < 10) return {};
    std::error_code ec;
    if (a < 10 + added_n()) {
        const std::filesystem::path p = arcade::program_folder() / "content" / "arena_gfx" / ("added_" + std::to_string(a - 10)) / "backdrop.bin";
        return (std::filesystem::is_regular_file(p, ec) && std::filesystem::file_size(p, ec) == BACKDROP_TOTAL_BYTES) ? p : std::filesystem::path();
    }
    const int i = a - (10 + added_n());
    if (i < 0 || i >= folder_n()) return {};
    return arenas[size_t(i)].backdrop_path;
}
std::filesystem::path choice_nameplate_file_path(int a) {
    if (a < 10) return {};
    std::error_code ec;
    if (a < 10 + added_n()) {
        const std::filesystem::path p = arcade::program_folder() / "content" / "arena_gfx" / ("added_" + std::to_string(a - 10)) / "nameplate.bin";
        return (std::filesystem::is_regular_file(p, ec) && std::filesystem::file_size(p, ec) == 4u * NAMEPLATE_TILE_BYTES) ? p : std::filesystem::path();
    }
    const int i = a - (10 + added_n());
    if (i < 0 || i >= folder_n()) return {};
    return arenas[size_t(i)].nameplate_path;
}
bool read_host_bytes_cached(const std::filesystem::path& p, uint32_t expected_size, std::filesystem::path& cache_path, std::vector<uint8_t>& cache_data) {
    if (p.empty()) return false;
    if (cache_path == p && cache_data.size() == expected_size) return true;
    std::ifstream in(p, std::ios::binary);
    if (!in) return false;
    std::vector<uint8_t> tmp(expected_size);
    if (!in.read(reinterpret_cast<char*>(tmp.data()), std::streamsize(expected_size))) return false;
    cache_path = p;
    cache_data = std::move(tmp);
    return true;
}
std::filesystem::path g_backdrop_cache_path;
std::vector<uint8_t> g_backdrop_cache_data;
std::filesystem::path g_nameplate_cache_path;
std::vector<uint8_t> g_nameplate_cache_data;
// How many arenas the arcade itself adds after the game's ten.
int added_n() { return ri::wm_arena_count(); }       // the arcade's own arenas (13)
// Maximum folder arenas supported (N64 256-entry single-byte cap lifted via native 32-bit arena lists & wide virtual IDs).
int folder_max() { return int(WIDE_FOLDER_MAX); }
// How many folder arenas are in use (scans the folders first if that hasn't
// happened yet), capped at folder_max().
int folder_n() { scan(); return int(std::min<size_t>(arenas.size(), size_t(folder_max()))); }

// The extras' source games the mod was made with (content\firstrun.json "extras_bits", as the first start wrote them into the mod's
// arcade_extras_in): an arcade arena is there only when its own game is (its tables are zeros without it). The developer's own
// mod (no firstrun\plan.bin beside the exe) has them all.
uint32_t extras_bits() {
    if (g_extras_bits_cached >= 0) return uint32_t(g_extras_bits_cached);
    std::error_code ec;
    const std::filesystem::path top = arcade::program_folder();
    if (!std::filesystem::is_regular_file(top / "firstrun" / "plan.bin", ec)) { g_extras_bits_cached = 15; return 15u; }
    g_extras_bits_cached = 0;
    std::ifstream f(top / "content" / "firstrun.json");
    const json rec = f.good() ? json::parse(f, nullptr, false) : json();
    if (rec.is_object() && rec.value("state", std::string()) == "done" && rec.value("extras_in", false)) g_extras_bits_cached = int(rec.value("extras_bits", 0u) & 15u);
    return uint32_t(g_extras_bits_cached);
}

// The built-in arena an arena number plays as: itself, unless it's from a folder (one based on a number that isn't a built-in
// added arena reads as the first of them; a "game_arena" one plays as the game's arena it names, 0..9).
int plays_as(int a) {
    const int i = a - (10 + added_n());
    if (i < 0 || i >= folder_n()) return a;
    const Arena& f = arenas[size_t(i)];
    const bool game = (f.flags & 1u) && f.based_on >= 0 && f.based_on < 10;
    return !game && (f.based_on < 10 || f.based_on >= 10 + added_n()) ? 10 : f.based_on;
}
// The total number of arenas on the ARENA page: the game's ten, the added
// ones, then the folder arenas.
int count() { return 10 + added_n() + folder_n(); }
// Whether added arena k can be played: the ROMs it is built from must all
// have been imported.
bool added_there(int k) { const uint32_t need = ri::wm_arena_source(k), b = extras_bits(); return b != 0 && (b & need) == need; }
// Whether arena number a can be chosen. The game's ten always can; an added
// arena needs its source ROM; a folder arena needs the arena it plays as to
// be available.
bool there(int a) {
    if (a < 0 || a >= count()) return false;
    if (a < 10) return true;
    // A folder arena: playable if the arena it plays as is (and not filtered out by WWE '13 Attitude-only mode).
    if (a >= 10 + added_n()) {
        const int i = a - (10 + added_n());
        if (i >= 0 && i < folder_n() && arenas[size_t(i)].is_wwe13_modern &&
            !g_wwe13_modern_arenas.load(std::memory_order_relaxed)) {
            return false;
        }
        return plays_as(a) < 10 || added_there(plays_as(a) - 10);
    }
    return added_there(a - 10);
}
// Picks a random playable arena from a random number. When everything is
// available it is a plain modulus; otherwise only the arenas that are there
// are counted.
int random_arena(uint32_t r) {
    bool all = true;
    for (int a = 0; a < count(); a++) { if (!there(a)) { all = false; break; } }
    // Everything is available: any arena, each as likely as the next.
    if (all) return int(r % uint32_t(count()));
    int n = 0;
    for (int a = 0; a < count(); a++) n += there(a);
    if (n <= 0) return 0;
    int want = int(r % uint32_t(n));
    for (int a = 0; a < count(); a++) if (there(a) && want-- == 0) return a;
    return 0;
}
// The base venue (0..9) the game should load for an arena: its own number for
// the game's ten, the arena it plays as for a folder arena, and venue 7 for
// an arcade arena.
int venue_of(int a) {
    if (a >= 10 && a < count()) return plays_as(a) < 10 ? plays_as(a) : 7;   // (an arcade arena: the base venue, XARENA_BASE)
    return a >= 0 && a < 10 ? a : 0;
}

int a_pick = -1;      // the arena chosen (-1: the game's venue, as it is)
int a_in = 0;         // the arena in play past the game's ten (0: the game's; 1.. its number - 9)
bool left_menus = false;   // (the game left the menus since the arena was chosen)

// recomp_arcade_choice_*: the interface above
void choice_count(uint8_t* rdram, recomp_context* ctx) { (void)rdram; _return<int32_t>(ctx, count()); }
// Mod export: whether an arena can be chosen (see there()).
void choice_there(uint8_t* rdram, recomp_context* ctx) { _return<int32_t>(ctx, there(_arg<0, int32_t>(rdram, ctx)) ? 1 : 0); }
// Mod export: a random playable arena (see random_arena()).
void choice_random(uint8_t* rdram, recomp_context* ctx) { _return<int32_t>(ctx, random_arena(_arg<0, uint32_t>(rdram, ctx))); }
// Mod export: the base venue of an arena (see venue_of()).
void choice_venue(uint8_t* rdram, recomp_context* ctx) { _return<int32_t>(ctx, venue_of(_arg<0, int32_t>(rdram, ctx))); }
// Mod export: the arena number a folder arena plays as.
void choice_plays_as(uint8_t* rdram, recomp_context* ctx) { _return<int32_t>(ctx, plays_as(_arg<0, int32_t>(rdram, ctx))); }
// Mod export: whether a folder arena has a label picture, its own label.bin
// or a generated one.
void choice_label(uint8_t* rdram, recomp_context* ctx) {
    const int i = _arg<0, int32_t>(rdram, ctx) - (10 + added_n());
    _return<int32_t>(ctx, i >= 0 && i < folder_n() && (arenas[size_t(i)].files.count(LABEL_ID) || !arenas[size_t(i)].gen_label.empty()) ? 1 : 0);
}
// Mod export: which game category an arena is listed under (No Mercy,
// WrestleMania 2000, Revenge, or the folder arena's own category).
void choice_game(uint8_t* rdram, recomp_context* ctx) {
    const int a = _arg<0, int32_t>(rdram, ctx);
    int cat = CAT_NOMERCY;
    if (a < 10) cat = CAT_NOMERCY;
    else if (a < 10 + added_n()) cat = ri::wm_arena_source(a - 10) == 2u ? CAT_WM2000 : CAT_REVENGE;
    else {
        const int i = a - (10 + added_n());
        cat = (i >= 0 && i < folder_n()) ? arenas[size_t(i)].game_cat : CAT_CUSTOM;
    }
    _return<int32_t>(ctx, cat);
}
// Mod export: whether a folder arena has a complete preview picture (six
// tiles of the expected size).
void choice_preview(uint8_t* rdram, recomp_context* ctx) {
    const int i = _arg<0, int32_t>(rdram, ctx) - (10 + added_n());
    if (i < 0 || i >= folder_n()) { _return<int32_t>(ctx, 0); return; }
    const auto it = arenas[size_t(i)].files.find(PREVIEW_ID);
    _return<int32_t>(ctx, it != arenas[size_t(i)].files.end() && it->second.size == 6u * PREVIEW_TILE_BYTES ? 1 : 0);
}
// Mod export: records the arena the player chose on the ARENA page (-1 if it
// isn't available) and which folder or added arena, if any, is now in play.
void choice_choose(uint8_t* rdram, recomp_context* ctx) {
    const int a = _arg<0, int32_t>(rdram, ctx);
    a_pick = there(a) ? a : -1; left_menus = false;
    a_in = a_pick >= 10 ? a_pick - 9 : 0;
}
// Mod export: the arena last chosen, or -1.
void choice_picked(uint8_t* rdram, recomp_context* ctx) { (void)rdram; _return<int32_t>(ctx, a_pick); }
// Mod export: the venue the game should treat as current: the base of the
// chosen added arena, or the game's own venue byte.
void choice_current(uint8_t* rdram, recomp_context* ctx) { _return<int32_t>(ctx, a_in ? plays_as(9 + a_in) : int(nm::host::match_venue())); }
// Serves a file the ARENA page asks for: the category labels, and the labels,
// previews and replacement files of the arena concerned. Copies the bytes to
// game memory when a destination is given and returns the size either way (0
// when there is no such file).
static uint32_t choice_file_impl(uint8_t* rdram, uint32_t file, uint32_t dest_addr) {
    const PTR(void) dest = static_cast<PTR(void)>(dest_addr);
    // Active arena's custom 40-tile 320x240 CI4 VS screen backdrop (0x7700..0x7727)
    if (file >= CHOICE_BACKDROP_FILE0 && file < CHOICE_BACKDROP_FILE0 + 40u) {
        const uint32_t t = file - CHOICE_BACKDROP_FILE0;
        const std::filesystem::path p = choice_backdrop_file_path(a_pick);
        if (!read_host_bytes_cached(p, BACKDROP_TOTAL_BYTES, g_backdrop_cache_path, g_backdrop_cache_data)) return 0;
        const uint32_t off = (t == 0u) ? 0u : (0x3E0u + (t - 1u) * 0x3C0u);
        const uint32_t len = (t == 0u) ? 0x3E0u : 0x3C0u;
        if (dest) for (uint32_t k = 0; k < len; k++) MEM_B(int32_t(k), dest) = int8_t(g_backdrop_cache_data[off + k]);
        return len;
    }
    // Per-arena 4-tile CI8 TEX\0 entrance nameplate + VS logo: legacy 0..255 (0x7780..0x7B7F) and wide >= 256 (0x20000+)
    if ((file >= CHOICE_NAMEPLATE_FILE0 && file < CHOICE_NAMEPLATE_FILE0 + 4u * 256u) ||
        (file >= WIDE_NAMEPLATE_FILE0 && file < WIDE_NAMEPLATE_FILE0 + 4u * (256u + WIDE_FOLDER_MAX))) {
        const uint32_t k = (file >= WIDE_NAMEPLATE_FILE0) ? (file - WIDE_NAMEPLATE_FILE0) : (file - CHOICE_NAMEPLATE_FILE0);
        const int choice = int(k / 4u);
        const uint32_t tile = k % 4u;
        const std::filesystem::path p = choice_nameplate_file_path(choice);
        if (!read_host_bytes_cached(p, 4u * NAMEPLATE_TILE_BYTES, g_nameplate_cache_path, g_nameplate_cache_data)) return 0;
        const uint32_t off = tile * NAMEPLATE_TILE_BYTES;
        if (dest) for (uint32_t j = 0; j < NAMEPLATE_TILE_BYTES; j++) MEM_B(int32_t(j), dest) = int8_t(g_nameplate_cache_data[off + j]);
        return NAMEPLATE_TILE_BYTES;
    }
    // Top-level game category labels (legacy 0x70E9..0x70F1)
    if (file >= CAT_LABEL_FILE0 && file < CAT_LABEL_FILE0 + uint32_t(CAT_COUNT)) {
        ensure_cat_labels();
        const auto& b = cat_label_tex[file - CAT_LABEL_FILE0];
        if (dest) for (uint32_t k = 0; k < b.size(); k++) MEM_B(int32_t(k), dest) = int8_t(b[k]);
        return uint32_t(b.size());
    }
    // Configurable arena group labels (0x30000..0x30FFF)
    if (file >= WIDE_GROUP_LABEL_FILE0 && file < WIDE_GROUP_LABEL_FILE0 + WIDE_GROUP_MAX) {
        ensure_arena_groups();
        const uint32_t gi = file - WIDE_GROUP_LABEL_FILE0;
        if (gi < g_arena_groups.size() && !g_arena_groups[gi].label_tex.empty()) {
            const auto& b = g_arena_groups[gi].label_tex;
            if (dest) for (uint32_t k = 0; k < b.size(); k++) MEM_B(int32_t(k), dest) = int8_t(b[k]);
            return uint32_t(b.size());
        }
        return 0;
    }
    int i = -1;
    uint32_t id = file;
    uint32_t slice_off = 0, slice_len = 0;
    if (file >= FOLDER_LABEL_FILE0 && file < FOLDER_LABEL_FILE0 + LEGACY_FOLDER_MAX) {
        i = int(file - FOLDER_LABEL_FILE0); id = LABEL_ID;
    } else if (file >= WIDE_FOLDER_LABEL_FILE0 && file < WIDE_FOLDER_LABEL_FILE0 + WIDE_FOLDER_MAX) {
        i = int(file - WIDE_FOLDER_LABEL_FILE0); id = LABEL_ID;
    } else if (file >= FOLDER_PREVIEW_FILE0 && file < FOLDER_PREVIEW_FILE0 + 6u * LEGACY_FOLDER_MAX) {
        const uint32_t k = file - FOLDER_PREVIEW_FILE0;
        i = int(k / 6u); id = PREVIEW_ID; slice_off = (k % 6u) * PREVIEW_TILE_BYTES; slice_len = PREVIEW_TILE_BYTES;
    } else if (file >= WIDE_FOLDER_PREVIEW_FILE0 && file < WIDE_FOLDER_PREVIEW_FILE0 + 6u * WIDE_FOLDER_MAX) {
        const uint32_t k = file - WIDE_FOLDER_PREVIEW_FILE0;
        i = int(k / 6u); id = PREVIEW_ID; slice_off = (k % 6u) * PREVIEW_TILE_BYTES; slice_len = PREVIEW_TILE_BYTES;
    } else if (a_in > added_n()) i = a_in - 1 - added_n();
    uint32_t size = 0;
    if (i >= 0 && i < folder_n()) {
        const auto it = arenas[size_t(i)].files.find(id);
        if (it != arenas[size_t(i)].files.end()) {
            arcade_packs_load(rdram);                   // (the packs loaded first: then the exe knows where a file landed)
            const uint32_t from = arcade_packs_address_of_file(it->second.index);
            if (from) {
                if (slice_len) {
                    if (slice_off + slice_len <= it->second.size) {
                        size = slice_len;
                        if (dest) for (uint32_t k = 0; k < size; k++) MEM_B(int32_t(k), dest) = MEM_B(int32_t(slice_off + k), (int32_t)from);
                    }
                } else {
                    size = it->second.size;
                    if (dest) for (uint32_t k = 0; k < size; k++) MEM_B(int32_t(k), dest) = MEM_B(int32_t(k), (int32_t)from);
                }
            }
        } else if (id == LABEL_ID && !arenas[size_t(i)].gen_label.empty()) {
            const auto& b = arenas[size_t(i)].gen_label;
            size = uint32_t(b.size());
            if (dest) for (uint32_t k = 0; k < size; k++) MEM_B(int32_t(k), dest) = int8_t(b[k]);
        }
    }
    return size;
}
// Mod export wrapping choice_file_impl: file ID and destination address in,
// size out.
void choice_file(uint8_t* rdram, recomp_context* ctx) {
    _return<uint32_t>(ctx, choice_file_impl(rdram, _arg<0, uint32_t>(rdram, ctx), _arg<1, uint32_t>(rdram, ctx)));
}
// Mod export, called every frame: forgets the chosen arena once the player
// has left the match and is back in the menus, but keeps it through the
// after-match screens and story scenes.
void choice_frame(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    if (nm::host::front_end_mode() != 0) {
        left_menus = true;
    } else if (left_menus) {
        const int32_t seq = nm::host::front_end_sequence();
        const int16_t scr = nm::host::menu_screen();
        // Keep the chosen arena across post-match victory cutscenes (0x2D), after-match winner/celebration
        // screens (0x23/0x24), post-match results/rematch/Up Next (scr 25/28/29/40/42, seq 0x5D/0x5E),
        // and post-match story scenes (0x29..0x2E).
        const bool after_match =
            (seq == 0x23 || seq == 0x24 || (seq >= 0x29 && seq <= 0x2E) ||
             seq == 0x5D || seq == 0x5E ||
             scr == 25 || scr == 28 || scr == 29 || scr == 40 || scr == 42);
        if (!after_match) { a_pick = -1; a_in = 0; left_menus = false; }
    }
}

// [wwe13 2026-11-28] the folder arena in play (-1: none), taken at every ring build (arcade_arenas_take_in_play): the native view
// draws its picture (arcade_arenas_picture), the native walls take its own barricade (arcade_arenas_walls_in_play)
std::atomic<int> in_play{ -1 };
// True when a pure stock WWF No Mercy ring arena (0..9) is enhanced with the neutral WWE '13 stadium bowl,
// 3D folding chairs, and 3D animated audience & signs placed tightly behind No Mercy's original square guardrail
// and extending back along both sides of the entrance ramp.
std::atomic<bool> stock_shell_in_play{ false };
std::atomic<int> stock_shell_venue{ -1 };
// True when a populated WWE '13 arena is running with WWF No Mercy's classic N64 floor, square barricade,
// 2D crowd, stands & light truss while keeping its own WWE '13 entrance stage, ramp, Titantron & ring.
std::atomic<bool> classic_wwe13_in_play{ false };
std::atomic<bool> outdoor_in_play{ false };
}  // namespace

// At every ring build (native/native_ringstage.cpp's take, first): the folder arena in play is the one chosen, from now until the
// next build -- its picture, its stands, its ring, its walls and walk (the functions below).
void arcade_arenas_take_in_play(int venue, int arcade) {
    const int i = a_in > added_n() ? a_in - 1 - added_n() : -1;
    const int ip = (i >= 0 && size_t(i) < arenas.size()) ? i : -1;
    in_play.store(ip, std::memory_order_relaxed);
    bool use_shell = false;
    const bool want_shell_global = (ip < 0 && a_in == 0 && arcade < 0 && venue >= 0 && venue < 10 &&
                                    g_wwe13_stock_arenas.load(std::memory_order_relaxed));
    const bool want_shell_custom = (ip >= 0 && size_t(ip) < arenas.size() &&
                                    !(arenas[size_t(ip)].flags & 4u) &&
                                    arenas[size_t(ip)].crowd_override == 1);
    if (want_shell_global || want_shell_custom) {
        const std::filesystem::path dir = wwe13_stock_shell_dir();
        std::error_code ec1, ec2;
        if (std::filesystem::is_regular_file(dir / "arena.w13", ec1) &&
            std::filesystem::is_regular_file(dir / "stands.w13d", ec2)) {
            use_shell = true;
        }
    }
    stock_shell_in_play.store(use_shell, std::memory_order_relaxed);
    stock_shell_venue.store(use_shell ? venue : -1, std::memory_order_relaxed);
    bool use_classic_w13 = false;
    if (ip >= 0 && size_t(ip) < arenas.size() && (arenas[size_t(ip)].flags & 4u) && !arenas[size_t(ip)].no_crowd) {
        const int co = arenas[size_t(ip)].crowd_override;
        if (co == 0) {
            use_classic_w13 = true;
        } else if (co == 1) {
            use_classic_w13 = false;
        } else if (g_wwe13_classic_arenas.load(std::memory_order_relaxed) &&
                   (arenas[size_t(ip)].picture.parent_path().parent_path().filename() == "wwe13_arenas" ||
                    arenas[size_t(ip)].picture.parent_path().parent_path().filename() == "wwe12_arenas")) {
            use_classic_w13 = true;
        }
    }
    classic_wwe13_in_play.store(use_classic_w13, std::memory_order_relaxed);
    const bool is_out = (ip >= 0 && size_t(ip) < arenas.size()) ? arenas[size_t(ip)].is_outdoor : false;
    outdoor_in_play.store(is_out, std::memory_order_relaxed);
}

bool arcade_arenas_stock_shell_active() {
    return stock_shell_in_play.load(std::memory_order_relaxed);
}

int arcade_arenas_stock_shell_venue() {
    return stock_shell_venue.load(std::memory_order_relaxed);
}

bool arcade_arenas_classic_wwe13_active() {
    return classic_wwe13_in_play.load(std::memory_order_relaxed);
}

bool arcade_arenas_outdoor_active() {
    return outdoor_in_play.load(std::memory_order_relaxed);
}

// [wwe13 2026-11-28] the picture of the folder arena in play ("" none), and a number that changes when another one plays
// (-2 = neutral WWE '13 stadium shell for an Enhanced Stock No Mercy ring arena).
std::filesystem::path arcade_arenas_picture(int& which) {
    which = in_play.load();
    if (which >= 0 && (size_t(which) >= arenas.size() || !(arenas[size_t(which)].flags & 4u))) which = -1;
    if (which >= 0) return arenas[size_t(which)].picture;
    if (stock_shell_in_play.load(std::memory_order_relaxed)) {
        which = -2;
        return wwe13_stock_shell_dir() / "arena.w13";
    }
    return std::filesystem::path();
}

// [wwe13crowd step 4] the stands file of the folder arena in play ("" none)
std::filesystem::path arcade_arenas_stands() {
    if (classic_wwe13_in_play.load(std::memory_order_relaxed)) return std::filesystem::path();
    const int i = in_play.load();
    if (i >= 0 && size_t(i) < arenas.size() && (arenas[size_t(i)].flags & 4u)) return arenas[size_t(i)].stands;
    if (stock_shell_in_play.load(std::memory_order_relaxed)) return wwe13_stock_shell_dir() / "stands.w13d";
    return std::filesystem::path();
}

// [wwe13crowd step 12] the signs file of the folder arena in play ("" none)
std::filesystem::path arcade_arenas_signs() {
    if (classic_wwe13_in_play.load(std::memory_order_relaxed)) return std::filesystem::path();
    const int i = in_play.load();
    if (i >= 0 && size_t(i) < arenas.size() && (arenas[size_t(i)].flags & 4u)) return arenas[size_t(i)].signs;
    if (stock_shell_in_play.load(std::memory_order_relaxed)) {
        const std::filesystem::path p = wwe13_stock_shell_dir() / "signs.w13g";
        std::error_code ec;
        if (std::filesystem::is_regular_file(p, ec)) return p;
    }
    return std::filesystem::path();
}

// (wwe13, 2026-11-29) the folder arena in play has its own set and crowd (its pieces file): the game's builders make them from it
// (native/native_arena_build.cpp)
bool arcade_arenas_own_pieces() {
    const int i = in_play.load();
    return i >= 0 && size_t(i) < arenas.size() && (arenas[size_t(i)].flags & 4u);
}

// (wwe13crowd step 9) the folder arena in play has its own ring art (its pieces file's ring pieces; "ring" in its arena.json): the
// ring's mat, aprons and corners are built from it (native/native_arena_build.cpp), and ropes (when given) gets its ropes' colours
// for No Mercy's rope points round (top, bottom, out, in)
bool arcade_arenas_own_ring(uint8_t ropes[4][3]) {
    const int i = in_play.load();
    if (i < 0 || size_t(i) >= arenas.size() || !(arenas[size_t(i)].flags & 4u) || !arenas[size_t(i)].ring) return false;
    if (ropes) std::memcpy(ropes, arenas[size_t(i)].ropes, sizeof arenas[size_t(i)].ropes);
    return true;
}
// ... and its corner piece k's centre (k 0 the post, 1 the pads, 2 the hardware; No Mercy's first corner's frame)
bool arcade_arenas_ring_corner(int k, int16_t centre[3]) {
    const int i = in_play.load();
    if (k < 0 || k > 2 || i < 0 || size_t(i) >= arenas.size() || !(arenas[size_t(i)].flags & 4u) || !arenas[size_t(i)].ring) return false;
    for (int c = 0; c < 3; c++) centre[c] = arenas[size_t(i)].corners[k][c];
    return true;
}

// [wwe13 step 3b, 2026-11-29] the folder arena in play's own barricade ("walls": x, +z, -z, each from / to), for the native walls
// (native/native_arena_walls.cpp); false when the arena in play has none
bool arcade_arenas_walls_in_play(int16_t w[6]) {
    if (classic_wwe13_in_play.load(std::memory_order_relaxed)) {
        // Keep Classic No Mercy's exact +-530 / -690 square barricade while letting make_own splice WWE '13's stage walk map.
        static constexpr int16_t kClassicWalls[6] = { 530, 530, 530, 530, 690, 690 };
        for (int k = 0; k < 6; k++) w[k] = kClassicWalls[k];
        return true;
    }
    int i = in_play.load();
    if (i < 0 && a_in > added_n()) i = a_in - 1 - added_n();
    if (i >= 0 && size_t(i) < arenas.size() && (arenas[size_t(i)].flags & 2u)) {
        for (int k = 0; k < 6; k++) w[k] = arenas[size_t(i)].walls[k];
        return true;
    }
    return false;
}

// (wwe13scale 2026-11-30) the folder arena in play's own walk ("walk" of its arena.json), for the native walls and the mod's walk
// (native/native_arena_walls.cpp); null when the arena in play has none
const nlohmann::json* arcade_arenas_walk_in_play() {
    const int i = in_play.load();
    if (i < 0 || size_t(i) >= arenas.size() || !(arenas[size_t(i)].flags & 2u) || !arenas[size_t(i)].walk.is_object()) return nullptr;
    return &arenas[size_t(i)].walk;
}

// The barricade description of the folder arena in play, or null when the
// arena has none or doesn't ask for its own barricade.
const nlohmann::json* arcade_arenas_barricade_in_play() {
    if (classic_wwe13_in_play.load(std::memory_order_relaxed)) return nullptr;
    const int i = in_play.load();
    if (i >= 0 && size_t(i) < arenas.size() && (arenas[size_t(i)].flags & 2u) && arenas[size_t(i)].barricade.is_object()) {
        return &arenas[size_t(i)].barricade;
    }
    return nullptr;
}

// Shift in Z for the announce table & announcers when a folder arena expands the -z barricade (e.g. -690 -> -855 => -165.0f).
float arcade_arenas_table_dz() {
    if (classic_wwe13_in_play.load(std::memory_order_relaxed)) return 0.0f;
    const int i = in_play.load();
    if (i >= 0 && size_t(i) < arenas.size()) {
        if (!(arenas[size_t(i)].flags & 2u) || arenas[size_t(i)].no_table) return 0.0f;
        const auto& w = arenas[size_t(i)].walls;
        return w[4] > 75 && w[5] > w[4] ? -float(w[5] - w[4]) : 0.0f;
    }
    return 0.0f;
}

// Optional explicit crowd-area solid prop boxes from arena.json["crowd_props"].
std::vector<std::array<int, 4>> arcade_arenas_crowd_props() {
    const int i = in_play.load();
    if (i >= 0 && size_t(i) < arenas.size()) return arenas[size_t(i)].crowd_props;
    return {};
}

// Whether the active folder arena uses per-rope 3-color indexing (row * 4 into 0x80052860/6C/78, e.g. Red/White/Blue).
bool arcade_arenas_per_rope_colors() {
    const int i = in_play.load();
    return i >= 0 && size_t(i) < arenas.size() && arenas[size_t(i)].per_rope_colors;
}

// Copies explicit 3x4x3 per-rope RGB overrides from arena.json["rope_colors"] if present.
bool arcade_arenas_rope_colors(uint8_t out[3][4][3]) {
    const int i = in_play.load();
    if (i < 0 || size_t(i) >= arenas.size() || !arenas[size_t(i)].has_rope_colors) return false;
    if (out) std::memcpy(out, arenas[size_t(i)].rope_colors, sizeof arenas[size_t(i)].rope_colors);
    return true;
}

// Optional arena.json["pyro"] stage pyro override for the folder arena in play.
bool arcade_arenas_pyro_override(bool* has_offset, float offset_out[3],
                                 bool* has_z, float* z_out,
                                 bool* has_width, float* width_out,
                                 bool* has_height, float* height_out,
                                 float (*emitters_out)[3], int* emitters_count, int max_emitters) {
    const int i = in_play.load();
    if (i < 0 || size_t(i) >= arenas.size()) return false;
    const auto& p = arenas[size_t(i)].pyro;
    const bool any = p.has_offset || p.has_z || p.has_width || p.has_height || !p.emitters.empty();
    if (!any) return false;
    if (has_offset) *has_offset = p.has_offset;
    if (offset_out && p.has_offset) std::memcpy(offset_out, p.offset, 12);
    if (has_z) *has_z = p.has_z;
    if (z_out && p.has_z) *z_out = p.z;
    if (has_width) *has_width = p.has_width;
    if (width_out && p.has_width) *width_out = p.width;
    if (has_height) *has_height = p.has_height;
    if (height_out && p.has_height) *height_out = p.height;
    if (emitters_count) *emitters_count = 0;
    if (emitters_out && emitters_count && max_emitters > 0) {
        const int n = std::min(static_cast<int>(p.emitters.size()), max_emitters);
        for (int k = 0; k < n; k++) {
            emitters_out[k][0] = p.emitters[size_t(k)][0];
            emitters_out[k][1] = p.emitters[size_t(k)][1];
            emitters_out[k][2] = p.emitters[size_t(k)][2];
        }
        *emitters_count = n;
    }
    return true;
}

// Whether the folder arena in play asks for no entrance stage.
bool arcade_arenas_no_stage() {
    const int i = in_play.load();
    return i >= 0 && size_t(i) < arenas.size() && arenas[size_t(i)].no_stage;
}

// Whether the folder arena in play is a WWE '12 or WWE '13 arena (used for larger WWE '13-scale HIAC).
bool arcade_arenas_is_wwe12_or_wwe13() {
    int i = in_play.load();
    if (i < 0 && a_in > added_n()) i = a_in - 1 - added_n();
    if (i < 0 || size_t(i) >= arenas.size()) return false;
    const int cat = arenas[size_t(i)].game_cat;
    return cat == CAT_WWE13 || cat == CAT_WWE12;
}

// Whether the folder arena in play asks for no announcers' table.
bool arcade_arenas_no_table() {
    const int i = in_play.load();
    return i >= 0 && size_t(i) < arenas.size() && arenas[size_t(i)].no_table;
}

// Whether the folder arena in play asks for no steel ring steps (defaults to no_table).
bool arcade_arenas_no_steps() {
    const int i = in_play.load();
    return i >= 0 && size_t(i) < arenas.size() && arenas[size_t(i)].no_steps;
}

// Whether the folder arena in play is an empty arena with no crowd (e.g. Halftime Heat).
bool arcade_arenas_no_crowd() {
    const int i = in_play.load();
    return i >= 0 && size_t(i) < arenas.size() && arenas[size_t(i)].no_crowd;
}

// Whether commentators/announcers are enabled for the active arena (respects arena.json["announcers"] and "no_table").
bool arcade_arenas_announcers_enabled() {
    const int i = in_play.load();
    if (i < 0 || size_t(i) >= arenas.size()) return true;
    const Arena& a = arenas[size_t(i)];
    if (a.no_table) return false;
    if (a.announcers_override == 0) return false;
    return true;
}

// Writes a 16-bit mono PCM WAV file from synthesized PCM samples.
static bool write_pcm16_mono_wav(const std::filesystem::path& out_wav, const std::vector<int16_t>& pcm, int sample_rate) {
    if (pcm.empty() || sample_rate <= 0) return false;
    std::error_code ec;
    std::filesystem::create_directories(out_wav.parent_path(), ec);
    const std::filesystem::path tmp = out_wav.string() + ".tmp";
    std::ofstream f(tmp, std::ios::binary);
    if (!f) return false;
    const uint32_t data_bytes = static_cast<uint32_t>(pcm.size() * 2u);
    const uint32_t riff_size = 36u + data_bytes;
    const uint32_t byte_rate = static_cast<uint32_t>(sample_rate) * 2u;
    auto w16 = [&](uint16_t v) { f.put(char(v & 0xFF)); f.put(char((v >> 8) & 0xFF)); };
    auto w32 = [&](uint32_t v) { w16(uint16_t(v & 0xFFFF)); w16(uint16_t(v >> 16)); };
    f.write("RIFF", 4); w32(riff_size); f.write("WAVE", 4);
    f.write("fmt ", 4); w32(16u); w16(1u); w16(1u); w32(static_cast<uint32_t>(sample_rate)); w32(byte_rate); w16(2u); w16(16u);
    f.write("data", 4); w32(data_bytes);
    f.write(reinterpret_cast<const char*>(pcm.data()), static_cast<std::streamsize>(data_bytes));
    f.close();
    if (!f) { std::filesystem::remove(tmp, ec); return false; }
    std::filesystem::rename(tmp, out_wav, ec);
    if (ec) { std::filesystem::remove(tmp, ec); return false; }
    return true;
}

// Lazily caches one authentic WCW/nWo Revenge in-match gameplay BGM track (files 0x0218..0x021E)
// directly from the player's Revenge ROM into content/game_bgm/revenge/bgm_XXXX_hq.wav at native N64 rate.
static bool ensure_revenge_bgm_track(int track_idx, std::filesystem::path& out_path) {
    static constexpr int kRevengeBgmFiles[7] = { 0x0218, 0x0219, 0x021A, 0x021B, 0x021C, 0x021D, 0x021E };
    static bool s_rom_missing = false;
    static bool s_failed_mask[7] = {};
    const int base_slot = ((track_idx % 7) + 7) % 7;

    for (int off = 0; off < 7; ++off) {
        const int slot = (base_slot + off) % 7;
        if (s_failed_mask[slot]) continue;
        const int file_id = kRevengeBgmFiles[slot];
        char fname[32]{};
        std::snprintf(fname, sizeof(fname), "bgm_%04X_hq2.wav", file_id);
        const std::filesystem::path cached = arcade::program_folder() / "content" / "game_bgm" / "revenge" / fname;
        std::error_code ec;
        if (std::filesystem::is_regular_file(cached, ec)) {
            out_path = cached;
            return true;
        }
        if (s_rom_missing) return false;
        try {
            ri::Roms roms(arcade::program_folder() / "roms");
            auto rom = roms.rom("revenge");
            if (!rom || rom->empty()) { s_rom_missing = true; return false; }
            revplay::Result res;
            std::string err;
            if (!revplay::bgm(*rom, file_id, res, err)) {
                std::fprintf(stderr, "[arenas] Revenge BGM 0x%04X synth failed: %s\n", file_id, err.c_str());
                s_failed_mask[slot] = true;
                continue;
            }
            const int sr = std::max(8000, static_cast<int>(std::lround(res.rate)));
            if (!write_pcm16_mono_wav(cached, res.pcm, sr)) {
                s_failed_mask[slot] = true;
                continue;
            }
            std::fprintf(stderr, "[arenas] cached WCW/nWo Revenge gameplay BGM 0x%04X (%d Hz, %.1fs) -> %s\n",
                         file_id, sr, double(res.pcm.size()) / double(sr), arcade::shown(cached).c_str());
            out_path = cached;
            return true;
        } catch (const std::exception& ex) {
            std::fprintf(stderr, "[arenas] Revenge BGM extract error: %s\n", ex.what());
            s_failed_mask[slot] = true;
        }
    }
    return false;
}

// Decodes one looped VADPCM track from an AKI PtrTablesV2 music bank (WM2000 or VPW2) directly into a WAV file.
static bool extract_aki_bank_wave_wav(const std::vector<uint8_t>& rom,
                                      uint32_t hdr, uint32_t ctl, uint32_t smp,
                                      uint32_t wav_idx, const std::filesystem::path& out_wav) {
    try {
        ri::Bytes img(ri::IMAGE_SIZE, 0);
        constexpr uint32_t kB = 0x80700000u, kC = 0x80704000u;
        ri::bank_place_at(img, rom, hdr, ctl, smp, kB, kC);
        auto r32 = [&](uint32_t a) {
            const uint32_t o = a & 0x7FFFFFu;
            return (uint32_t(img[o]) << 24) | (uint32_t(img[o + 1]) << 16) | (uint32_t(img[o + 2]) << 8) | img[o + 3];
        };
        const uint32_t n_wav = r32(kC + 0x20u);
        if (wav_idx >= n_wav) return false;
        const uint32_t e = r32(r32(kC + 0x2Cu) + 4u * wav_idx);
        const uint32_t rom_base = r32(e + 0u);
        const uint32_t len      = r32(e + 4u);
        const uint32_t lp_ptr   = r32(e + 0x0Cu);
        const uint32_t bk_ptr   = r32(e + 0x10u);
        if (len < 18u || rom_base + len > rom.size()) return false;
        const uint32_t order = r32(bk_ptr + 0u);
        const uint32_t npred = r32(bk_ptr + 4u);
        const uint32_t bk_bytes = 8u + order * npred * 16u;
        if (order == 0 || order > 4 || npred == 0 || npred > 16) return false;
        ri::Bytes data(rom.begin() + rom_base, rom.begin() + rom_base + len);
        ri::Bytes book(img.begin() + (bk_ptr & 0x7FFFFFu), img.begin() + (bk_ptr & 0x7FFFFFu) + bk_bytes);
        const size_t n_whole = (len / 9u) * 16u;
        std::vector<int16_t> pcm = ri::vadpcm_decode(data, book, n_whole);
        if (lp_ptr != 0u) {
            const uint32_t loop_end = r32(lp_ptr + 4u);
            if (loop_end > 16u && loop_end < pcm.size()) pcm.resize(loop_end);
        }
        const uint32_t tune_bits = r32(r32(kC + 0x28u) + 4u * wav_idx);
        float tune_f = -48.0f;
        std::memcpy(&tune_f, &tune_bits, 4);
        const double src_rate = 28818.9 * std::pow(2.0, (double(tune_f) + 48.0) / 12.0);
        const int sr = std::clamp(static_cast<int>(std::lround(src_rate)), 4000, 48000);
        // RMS-normalize to a consistent -17.0 dBFS target (matching Revenge/World Tour/VPW64)
        // with a peak ceiling at 28000 (-1.36 dBFS) so hot VPW2 VADPCM waves never clip or drown out SFX/commentary.
        double sum_sq = 0.0;
        int16_t peak = 0;
        for (int16_t s : pcm) {
            const double v = static_cast<double>(s);
            sum_sq += v * v;
            peak = std::max<int16_t>(peak, static_cast<int16_t>(std::abs(int(s))));
        }
        const double rms = pcm.empty() ? 0.0 : std::sqrt(sum_sq / static_cast<double>(pcm.size()));
        if (rms > 50.0 && peak > 100) {
            constexpr double kTargetRms = 4629.0; // -17.0 dBFS
            double g = kTargetRms / rms;
            if (static_cast<double>(peak) * g > 28000.0) g = 28000.0 / static_cast<double>(peak);
            if (std::fabs(g - 1.0) > 0.03) {
                for (int16_t& s : pcm) {
                    s = static_cast<int16_t>(std::clamp(static_cast<long>(std::lround(static_cast<double>(s) * g)), -32767l, 32767l));
                }
            }
        }
        return write_pcm16_mono_wav(out_wav, pcm, sr);
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "[arenas] AKI bank BGM extract error: %s\n", ex.what());
        return false;
    }
}

static bool ensure_wm2000_bgm_track(int track_idx, std::filesystem::path& out_path) {
    static constexpr uint32_t kWm2kBgmWaves[6] = { 38u, 40u, 41u, 42u, 43u, 44u };
    const uint32_t wav_idx = kWm2kBgmWaves[((track_idx % 6) + 6) % 6];
    char fname[32]{};
    std::snprintf(fname, sizeof(fname), "bgm_%02u_v3.wav", wav_idx);
    const std::filesystem::path cached = arcade::program_folder() / "content" / "game_bgm" / "wm2000" / fname;
    std::error_code ec;
    if (std::filesystem::is_regular_file(cached, ec)) { out_path = cached; return true; }
    static bool s_rom_missing = false;
    if (s_rom_missing) return false;
    try {
        ri::Roms roms(arcade::program_folder() / "roms");
        auto rom = roms.rom("wm2000");
        if (!rom || rom->empty()) { s_rom_missing = true; return false; }
        if (!extract_aki_bank_wave_wav(*rom, 0x143FD70u, 0x14407C0u, 0x1442E20u, wav_idx, cached)) return false;
        std::fprintf(stderr, "[arenas] cached WWF WrestleMania 2000 gameplay BGM wav %u -> %s\n",
                     wav_idx, arcade::shown(cached).c_str());
        out_path = cached;
        return true;
    } catch (...) { return false; }
}

static bool ensure_vpw2_bgm_track(int track_idx, std::filesystem::path& out_path) {
    const uint32_t wav_idx = static_cast<uint32_t>(((track_idx % 10) + 10) % 10);
    char fname[32]{};
    std::snprintf(fname, sizeof(fname), "bgm_%02u_v2.wav", wav_idx);
    const std::filesystem::path cached = arcade::program_folder() / "content" / "game_bgm" / "vpw2" / fname;
    std::error_code ec;
    if (std::filesystem::is_regular_file(cached, ec)) { out_path = cached; return true; }
    static bool s_rom_missing = false;
    if (s_rom_missing) return false;
    try {
        ri::Roms roms(arcade::program_folder() / "roms");
        auto rom = roms.rom("vpw2");
        if (!rom || rom->empty()) { s_rom_missing = true; return false; }
        if (!extract_aki_bank_wave_wav(*rom, 0x156E7D0u, 0x156EA30u, 0x156F2E0u, wav_idx, cached)) return false;
        std::fprintf(stderr, "[arenas] cached Virtual Pro Wrestling 2 gameplay BGM wav %u -> %s\n",
                     wav_idx, arcade::shown(cached).c_str());
        out_path = cached;
        return true;
    } catch (...) { return false; }
}

static bool ensure_n64seq_bgm_track(const char* rom_key, const char* game_label,
                                    uint32_t ctl_off, uint32_t tbl_off, uint32_t seq_off,
                                    const int* tracks, int n_tracks, int track_idx,
                                    bool& rom_missing_flag, std::filesystem::path& out_path) {
    const int seq_id = tracks[((track_idx % n_tracks) + n_tracks) % n_tracks];
    char fname[32]{};
    std::snprintf(fname, sizeof(fname), "bgm_%02d_v2.wav", seq_id);
    const std::filesystem::path cached = arcade::program_folder() / "content" / "game_bgm" / rom_key / fname;
    std::error_code ec;
    if (std::filesystem::is_regular_file(cached, ec)) { out_path = cached; return true; }
    if (rom_missing_flag) return false;
    try {
        ri::Roms roms(arcade::program_folder() / "roms");
        auto rom = roms.rom(rom_key);
        if (!rom || rom->empty()) { rom_missing_flag = true; return false; }
        n64seq::Bank bank;
        if (!n64seq::parse_bank(*rom, ctl_off, tbl_off, bank)) {
            std::fprintf(stderr, "[arenas] %s ALBankFile parse failed\n", game_label);
            return false;
        }
        std::vector<int16_t> pcm;
        if (!n64seq::synth_seq(*rom, seq_off, seq_id, bank, pcm, 22050, 90.0)) {
            std::fprintf(stderr, "[arenas] %s ALSeqFile seq %d synth failed\n", game_label, seq_id);
            return false;
        }
        if (!write_pcm16_mono_wav(cached, pcm, 22050)) return false;
        std::fprintf(stderr, "[arenas] cached %s gameplay BGM seq %d -> %s\n",
                     game_label, seq_id, arcade::shown(cached).c_str());
        out_path = cached;
        return true;
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "[arenas] %s BGM error: %s\n", game_label, ex.what());
        return false;
    }
}

static bool ensure_worldtour_bgm_track(int track_idx, std::filesystem::path& out_path) {
    static constexpr int kWtTracks[5] = { 0, 1, 2, 3, 4 };
    static bool s_wt_missing = false;
    return ensure_n64seq_bgm_track("worldtour", "WCW vs. nWo World Tour",
                                   0x008E8C60u, 0x008EEB60u, 0x00A092D0u,
                                   kWtTracks, 5, track_idx, s_wt_missing, out_path);
}

static bool ensure_vpw64_bgm_track(int track_idx, std::filesystem::path& out_path) {
    static constexpr int kVpw64Tracks[6] = { 2, 3, 8, 9, 0, 1 };
    static bool s_vpw64_missing = false;
    return ensure_n64seq_bgm_track("vpw64", "Virtual Pro Wrestling 64",
                                   0x00D736F0u, 0x00D7BF70u, 0x00EF3FF0u,
                                   kVpw64Tracks, 6, track_idx, s_vpw64_missing, out_path);
}

static bool pick_source_game_bgm(int cat, int match_song_hint, int exact_track_idx, std::filesystem::path& out_path) {
    const char* key = nullptr;
    switch (cat) {
    case CAT_REVENGE:   key = "revenge";   break;
    case CAT_WM2000:    key = "wm2000";    break;
    case CAT_WORLDTOUR: key = "worldtour"; break;
    case CAT_VPW64:     key = "vpw64";     break;
    case CAT_VPW2:      key = "vpw2";      break;
    default: return false;
    }
    const int idx = (exact_track_idx >= 0) ? exact_track_idx : std::max(0, match_song_hint - 1);
    std::error_code ec;
    // 1. User-supplied source-game BGM folder (music/games/<key>/) takes highest priority over auto-extracted cache.
    const std::filesystem::path user_dir = arcade::program_folder() / "music" / "games" / key;
    if (std::filesystem::is_directory(user_dir, ec)) {
        std::vector<std::filesystem::path> files;
        for (const auto& entry : std::filesystem::directory_iterator(user_dir, ec)) {
            if (!entry.is_regular_file(ec)) continue;
            std::string ext = entry.path().extension().string();
            for (char& ch : ext) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            if (ext == ".ogg" || ext == ".mp3" || ext == ".flac" || ext == ".wav") {
                files.push_back(entry.path());
            }
        }
        if (!files.empty()) {
            std::sort(files.begin(), files.end());
            out_path = files[static_cast<size_t>(idx) % files.size()];
            return true;
        }
    }
    // 2. Lazily synthesize/extract & cache the exact track matching `idx` directly from the player's ROM!
    switch (cat) {
    case CAT_REVENGE:   return ensure_revenge_bgm_track(idx, out_path);
    case CAT_WM2000:    return ensure_wm2000_bgm_track(idx, out_path);
    case CAT_VPW2:      return ensure_vpw2_bgm_track(idx, out_path);
    case CAT_WORLDTOUR: return ensure_worldtour_bgm_track(idx, out_path);
    case CAT_VPW64:     return ensure_vpw64_bgm_track(idx, out_path);
    default:            return false;
    }
}

// QA-21: Resolves in-match gameplay BGM with strict priority:
//   1. Explicit arena opt-out (arena.json["music"] = false / "none" / "off") -> false (stock fallback)
//   2. Per-arena custom music (arena.json["music"] or <arena>/bgm.*|music.*) -> highest priority override
//   3. Source-game default in-match BGM (e.g., WCW/nWo Revenge arenas -> Revenge gameplay music)
//   4. Fallback -> false (stock WWF No Mercy in-match BGM)
bool arcade_arenas_in_match_music(std::filesystem::path& out_path, float& out_vol, bool& out_loop, int match_song_hint) {
    out_path.clear();
    out_vol = 1.0f;
    out_loop = true;
    const int i = in_play.load();
    int active_cat = CAT_NOMERCY;
    int exact_track_idx = -1;
    if (i >= 0 && size_t(i) < arenas.size()) {
        const Arena& a = arenas[size_t(i)];
        if (a.music_disabled) return false;
        if (!a.music_path.empty()) {
            std::error_code ec;
            if (std::filesystem::is_regular_file(a.music_path, ec)) {
                out_path = a.music_path;
                out_vol = a.music_volume;
                out_loop = a.music_loop;
                return true;
            }
        }
        active_cat = a.game_cat;
    } else if (a_in >= 1 && a_in <= added_n()) {
        const int added_idx = a_in - 1;
        if (ri::wm_arena_source(added_idx) == 2u) {
            active_cat = CAT_WM2000;
            // Exact WM2000 venue index (0..6) maps deterministically onto WM2000's match BGM tracks.
            exact_track_idx = ri::wm_arena_wm_idx(added_idx);
        } else {
            active_cat = CAT_REVENGE;
            // Exact WCW/nWo Revenge venue index (0..5: Nitro=0..Starrcade=5 -> files 0x0218..0x021D).
            exact_track_idx = ri::wm_arena_rev_idx(added_idx);
        }
    }
    if (active_cat != CAT_NOMERCY && active_cat != CAT_WWE13 && active_cat != CAT_WWE12 && active_cat != CAT_CUSTOM) {
        return pick_source_game_bgm(active_cat, match_song_hint, exact_track_idx, out_path);
    }
    return false;
}

// Canonical string ID for any arena choice (0..9 stock, 10..22 added, 23+ folder).
std::string arcade_choice_sid_native(int32_t a) {
    return choice_sid_impl(a);
}

// Folder path on disk for a folder arena choice (empty for stock/added arenas).
std::filesystem::path arcade_choice_folder_native(int32_t a) {
    const int i = a - (10 + added_n());
    if (i < 0 || i >= folder_n()) return {};
    return arenas[size_t(i)].folder;
}

// Configurable arena group API (backed by arenas/groups.json or default source-game groups).
int32_t arcade_arena_group_count_native() {
    ensure_arena_groups();
    return static_cast<int32_t>(g_arena_groups.size());
}

uint32_t arcade_arena_group_label_file_native(int32_t group_idx) {
    ensure_arena_groups();
    if (group_idx < 0 || size_t(group_idx) >= g_arena_groups.size()) return CAT_LABEL_FILE0;
    return WIDE_GROUP_LABEL_FILE0 + static_cast<uint32_t>(group_idx);
}

std::vector<int32_t> arcade_arena_group_members_native(int32_t group_idx, const std::vector<int32_t>& playable_all) {
    return group_members_impl(group_idx, playable_all);
}

int32_t arcade_arena_group_find_for_choice_native(int32_t choice, const std::vector<int32_t>& playable_all) {
    ensure_arena_groups();
    for (int32_t gi = 0; gi < static_cast<int32_t>(g_arena_groups.size()); gi++) {
        if (g_arena_groups[size_t(gi)].is_favorites) continue;
        const auto m = group_members_impl(gi, playable_all);
        if (std::find(m.begin(), m.end(), choice) != m.end()) return gi;
    }
    return 0;
}

bool arcade_arena_is_favorites_group_native(int32_t group_idx) {
    ensure_arena_groups();
    return group_idx >= 0 && size_t(group_idx) < g_arena_groups.size() && g_arena_groups[size_t(group_idx)].is_favorites;
}

bool arcade_arena_is_favorite_native(int32_t choice) {
    if (choice < 0) return false;
    return nm::custom_groups::is_arena_favorite_sid(choice_sid_impl(choice));
}

bool arcade_arena_toggle_favorite_native(int32_t choice) {
    if (choice < 0) return false;
    return nm::custom_groups::toggle_arena_favorite_sid(choice_sid_impl(choice));
}

// Whether the folder arena in play has its own ring with a separate picture
// per corner.
bool arcade_arenas_ring_per_corner() {
    const int i = in_play.load();
    return i >= 0 && size_t(i) < arenas.size() && (arenas[size_t(i)].flags & 4u) && arenas[size_t(i)].ring && arenas[size_t(i)].ring_per_corner;
}

// The match start setting of the folder arena in play (0 when no folder arena
// is in play).
int arcade_arenas_match_start() {
    const int i = in_play.load();
    return (i >= 0 && size_t(i) < arenas.size()) ? arenas[size_t(i)].match_start : 0;
}

// Gives the entrance start position (x, z) of the folder arena in play.
// Returns false, and leaves x and z alone, when the arena doesn't set one.
bool arcade_arenas_entrance_start(float* x, float* z) {
    const int i = in_play.load();
    if (i < 0 || size_t(i) >= arenas.size() || !arenas[size_t(i)].has_entrance_start) return false;
    if (x) *x = arenas[size_t(i)].entrance_start[0];
    if (z) *z = arenas[size_t(i)].entrance_start[1];
    return true;
}

// Whether the folder arena in play is drawn in black and white.
bool arcade_arenas_bw_mode() {
    const int i = in_play.load();
    return i >= 0 && size_t(i) < arenas.size() && arenas[size_t(i)].bw_mode;
}
void arcade_arenas_stage_movies(std::filesystem::path& wall, std::filesystem::path& banner) {
    wall.clear(); banner.clear();
    const int i = in_play.load();
    if (i >= 0 && size_t(i) < arenas.size()) {
        wall = arenas[size_t(i)].stage_wall;
        banner = arenas[size_t(i)].stage_banner;
    }
}
// Enhanced-mode lighting overrides for the arena currently in play (folder sidecar
// lighting.json / arena.json["lighting"], or arenas/lighting_defaults.json for built-ins).
bool arcade_arenas_lighting_in_play(int builtin_arena_id, arcade_view::ArenaLighting& out) {
    const int i = in_play.load();
    if (i >= 0 && size_t(i) < arenas.size()) {
        if (arenas[size_t(i)].has_lighting) {
            out = arenas[size_t(i)].lighting;
            if (arenas[size_t(i)].bw_mode) out.saturation = 0.0f;
            return true;
        }
        const std::string tag = arenas[size_t(i)].name + " " + arenas[size_t(i)].full_name + " " + arenas[size_t(i)].picture.parent_path().filename().string();
        apply_signature_venue_lighting(tag, builtin_arena_id, out, arenas[size_t(i)].is_outdoor);
        if (arenas[size_t(i)].bw_mode) { out.saturation = 0.0f; }
        return true;
    }
    auto it = builtin_lighting.find(builtin_arena_id);
    if (it != builtin_lighting.end()) { out = it->second; return true; }
    apply_signature_venue_lighting("", builtin_arena_id, out);
    return true;
}

// Returns the active folder arena index (0..arenas.size()-1), or -1 if a built-in arena is in play.
int arcade_arenas_in_play_index() {
    const int i = in_play.load();
    return (i >= 0 && size_t(i) < arenas.size()) ? i : -1;
}

// Returns the stock game venue (0..9) if the active folder arena is a stock-based game_arena
// without own W13A pieces (e.g. imported Rice/.cht mod arenas), or -1 otherwise.
int arcade_arenas_in_play_game_venue() {
    const int i = in_play.load();
    if (i < 0 || size_t(i) >= arenas.size()) return -1;
    const Arena& a = arenas[size_t(i)];
    if (!(a.flags & 1u) || (a.flags & 4u)) return -1;
    return (a.based_on >= 0 && a.based_on < 10) ? a.based_on : -1;
}

// Returns scoped ROM table overrides (addr, val, is_byte) for the active custom arena, if any.
bool arcade_arenas_in_play_overrides(std::vector<std::tuple<uint32_t, uint16_t, bool>>& out) {
    out.clear();
    const int i = in_play.load();
    if (i < 0 || size_t(i) >= arenas.size()) return false;
    const auto& ov = arenas[size_t(i)].part_overrides;
    if (ov.empty()) return false;
    out.reserve(ov.size());
    for (const auto& e : ov) out.emplace_back(e.addr, e.val, e.is_byte);
    return true;
}

// Returns post-build ring bone transform overrides (Rev 1 0x800785B0..0x80079B2F) for the active custom arena.
bool arcade_arenas_in_play_bone_overrides(std::vector<std::tuple<uint32_t, uint16_t, bool>>& out) {
    out.clear();
    const int i = in_play.load();
    if (i < 0 || size_t(i) >= arenas.size()) return false;
    const auto& ov = arenas[size_t(i)].bone_overrides;
    if (ov.empty()) return false;
    out.reserve(ov.size());
    for (const auto& e : ov) out.emplace_back(e.addr, e.val, e.is_byte);
    return true;
}

// Returns custom N64 stage set mesh/palette arrays from arena.json["stage_meshes"/"stage_pals"], if present.
bool arcade_arenas_in_play_stage_set(std::vector<uint16_t>& meshes, std::vector<uint16_t>& pals) {
    meshes.clear();
    pals.clear();
    const int i = in_play.load();
    if (i < 0 || size_t(i) >= arenas.size()) return false;
    const Arena& a = arenas[size_t(i)];
    if (a.stage_meshes.empty() || a.stage_meshes.size() != a.stage_pals.size()) return false;
    meshes = a.stage_meshes;
    pals = a.stage_pals;
    return true;
}

// Returns true if the active folder arena has scoped ROM override files (own rom_files/ or shared rom_files_dir).
bool arcade_arenas_in_play_has_rom_files() {
    const int i = in_play.load();
    if (i < 0 || size_t(i) >= arenas.size()) return false;
    const Arena& a = arenas[size_t(i)];
    return !a.own_rom_files_dir.empty() || !a.rom_files_dir.empty();
}

// Returns all scanned folder arenas as (arena_index, folder_path, shared_hires_dir) tuples for scoped hires/ lookup.
std::vector<std::tuple<int, std::filesystem::path, std::filesystem::path>> arcade_arenas_hires_dirs() {
    std::lock_guard<std::recursive_mutex> lk(g_scan_mtx);
    scan_locked();
    std::vector<std::tuple<int, std::filesystem::path, std::filesystem::path>> out;
    out.reserve(arenas.size());
    for (size_t i = 0; i < arenas.size(); i++) {
        if (!arenas[i].folder.empty()) out.emplace_back(int(i), arenas[i].folder, arenas[i].shared_hires_dir);
    }
    return out;
}

// Every file of every arena, in order, for the content pack loader.
const std::vector<std::filesystem::path>& arcade_arenas_files() {
    scan();
    return file_list;
}

// Each folder arena's name in capitals, with its number: stories name arenas by these. The added arenas' numbers carry on
// after the built-in ones, and `first` is the first number free.
void arcade_arenas_each_name(int first, const std::function<void(const std::string&, int)>& use) {
    scan();
    int number = first;
    for (const Arena& a : arenas) {
        auto emit = [&](const std::string& raw) {
            std::string name = raw;
            for (char& c : name) if (c >= 'a' && c <= 'z') c = char(c - 32);
            use(name, number);
        };
        emit(a.name);
        if (!a.full_name.empty() && a.full_name != a.name) emit(a.full_name);
        ++number;
    }
}

// Each playable arena choice's canonical string ID (and choice index >= 0) for unambiguous story lookup.
void arcade_arenas_each_sid(const std::function<void(const std::string&, int)>& use) {
    scan();
    const int n = count();
    for (int a = 0; a < n; ++a) {
        if (!there(a)) continue;
        std::string sid = choice_sid_impl(a);
        if (!sid.empty()) use(sid, a);
    }
}

// Number of built-in ROM/arcade arenas added after the 10 stock No Mercy arenas.
int32_t arcade_arenas_added_count_native() {
    scan();
    return added_n();
}

// Enables or disables non-Attitude Era WWE '13 arenas (stages 0000..0016) in the arena list and random picks.
void arcade_set_wwe13_modern_arenas_native(int on) {
    g_wwe13_modern_arenas.store(on != 0, std::memory_order_relaxed);
}

// Enables or disables the WWE '13 stadium bowl, rounded barricade, 3D crowd & crowd-fighting on stock No Mercy ring arenas (0..9).
void arcade_set_wwe13_stock_arenas_native(int on) {
    g_wwe13_stock_arenas.store(on != 0, std::memory_order_relaxed);
}

// Enables or disables WWF No Mercy's classic N64 floor, square barricade, 2D crowd & stands inside WWE '13 arenas (default OFF).
void arcade_set_wwe13_classic_arenas_native(int on) {
    g_wwe13_classic_arenas.store(on != 0, std::memory_order_relaxed);
}

// Native-call twin of the choice_count export.
int32_t arcade_choice_count_native() { return count(); }
// Native-call twin of choice_there.
int32_t arcade_choice_there_native(int32_t a) { return there(a) ? 1 : 0; }
// Native-call twin of choice_random.
int32_t arcade_choice_random_native(uint32_t r) { return random_arena(r); }
// Native-call twin of choice_venue.
int32_t arcade_choice_venue_native(int32_t a) { return venue_of(a); }
// Native-call twin of choice_plays_as.
int32_t arcade_choice_plays_as_native(int32_t a) { return plays_as(a); }
// Native-call twin of choice_label.
int32_t arcade_choice_label_native(int32_t a) {
    const int i = a - (10 + added_n());
    return (i >= 0 && i < folder_n() && (arenas[size_t(i)].files.count(LABEL_ID) || !arenas[size_t(i)].gen_label.empty())) ? 1 : 0;
}
// Native-call twin of choice_game.
int32_t arcade_choice_game_native(int32_t a) {
    if (a < 10) return CAT_NOMERCY;
    if (a < 10 + added_n()) return ri::wm_arena_source(a - 10) == 2u ? CAT_WM2000 : CAT_REVENGE;
    const int i = a - (10 + added_n());
    return (i >= 0 && i < folder_n()) ? arenas[size_t(i)].game_cat : CAT_CUSTOM;
}
// Native-call twin of choice_preview.
int32_t arcade_choice_preview_native(int32_t a) {
    const int i = a - (10 + added_n());
    if (i < 0 || i >= folder_n()) return 0;
    const auto it = arenas[size_t(i)].files.find(PREVIEW_ID);
    return (it != arenas[size_t(i)].files.end() && it->second.size == 6u * PREVIEW_TILE_BYTES) ? 1 : 0;
}
// Native-call twin of choice_choose.
void arcade_choice_choose_native(int32_t a) {
    a_pick = there(a) ? a : -1;
    left_menus = false;
    a_in = a_pick >= 10 ? a_pick - 9 : 0;
}
// Native-call twin of choice_picked.
int32_t arcade_choice_picked_native() { return a_pick; }
// Native-call twin of choice_frame: drops the chosen arena once the game is
// back in the menus, except on the after-match screens.
void arcade_choice_frame_native(uint8_t* rdram) {
    if (nm::host::front_end_mode() != 0) {
        left_menus = true;
    } else if (left_menus) {
        const int32_t seq = nm::host::front_end_sequence();
        const int16_t scr = nm::host::menu_screen();
        // Keep the chosen arena across winner/results/rematch/Up Next screens and post-match story scenes.
        const bool after_match =
            (seq == 0x23 || seq == 0x24 || (seq >= 0x29 && seq <= 0x2E) ||
             seq == 0x5D || seq == 0x5E ||
             scr == 25 || scr == 28 || scr == 29 || scr == 40 || scr == 42);
        if (!after_match) { a_pick = -1; a_in = 0; left_menus = false; }
    }
}

// Native-call twin of choice_current; the caller passes the game's venue
// byte.
int32_t arcade_choice_current_native(uint8_t venue_byte) {
    return a_in ? plays_as(9 + a_in) : static_cast<int32_t>(venue_byte);
}

// Finds an arena choice index by numeric index or case-insensitive substring match across stock
// venues (0..9), built-in Revenge/WM2000 venues (10..22), and folder arenas (23+); returns -1 if none.
int32_t arcade_choice_find_native(const char* query) {
    if (!query || !query[0]) return -1;
    // Exact numeric index?
    bool all_digits = true;
    for (const char* p = query; *p; ++p) {
        if (*p < '0' || *p > '9') { all_digits = false; break; }
    }
    if (all_digits) {
        const int idx = std::atoi(query);
        return there(idx) ? idx : -1;
    }
    auto to_low = [](std::string s) {
        for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        return s;
    };
    const std::string q = to_low(query);
    static constexpr const char* kStockNames[10] = {
        "raw is war", "no mercy", "smackdown", "king of the ring", "summerslam",
        "survivor series", "royal rumble", "wrestlemania", "backlash", "armageddon"
    };
    for (int i = 0; i < 10; ++i) {
        if (std::string(kStockNames[i]).find(q) != std::string::npos && there(i)) return i;
    }
    static constexpr const char* kAddedNames[13] = {
        "monday nitro", "halloween havoc", "bash at the beach", "raw is war wm 2000",
        "souled out", "superbrawl", "starrcade", "sunday night heat",
        "royal rumble wm 2000", "king of the ring wm 2000", "survivor series wm 2000",
        "wrestlemania wm 2000", "summerslam wm 2000"
    };
    const int an = added_n();
    for (int k = 0; k < an && k < 13; ++k) {
        if (std::string(kAddedNames[k]).find(q) != std::string::npos && there(10 + k)) return 10 + k;
    }
    for (int i = 0; i < folder_n(); ++i) {
        const Arena& ar = arenas[size_t(i)];
        const int choice = 10 + an + i;
        if (!there(choice)) continue;
        if (to_low(ar.id).find(q) != std::string::npos ||
            to_low(ar.name).find(q) != std::string::npos ||
            to_low(ar.folder.filename().string()).find(q) != std::string::npos) {
            return choice;
        }
    }
    return -1;
}

// Maps any active arena choice (stock 0..9, built-in Revenge/WM2000 10..22, or folder arenas 23+)
// to its commentary @arena qualifier tag (e.g. "@raw", "@wrestlemania", "@backlash", "@wcw", "@ecw").
const char* arcade_choice_comm_tag_native(int32_t choice) {
    static constexpr const char* kStockTags[10] = {
        "@raw", "@nomercy", "@smackdown", "@kotr", "@summerslam",
        "@survivor", "@rumble", "@wrestlemania", "@backlash", "@armageddon"
    };
    if (choice >= 0 && choice < 10) return kStockTags[choice];
    static constexpr const char* kAddedTags[13] = {
        "@wcw", "@wcw", "@wcw", "@raw",
        "@wcw", "@wcw", "@wcw", "@heat",
        "@rumble", "@kotr", "@survivor",
        "@wrestlemania", "@summerslam"
    };
    const int an = added_n();
    if (choice >= 10 && choice < 10 + an) {
        const int idx = choice - 10;
        if (idx < 13) return kAddedTags[idx];
    }
    const int fi = choice - (10 + an);
    if (fi >= 0 && fi < folder_n()) {
        const Arena& ar = arenas[size_t(fi)];
        std::string s = ar.id + " " + ar.name + " " + ar.folder.filename().string();
        for (char& c : s) if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        auto has = [&](const char* needle) { return s.find(needle) != std::string::npos; };
        if (has("wrestlemania") || has("wm2000") || has("wm 2000") || has("wm15") || has("wm17") || has("wm_")) return "@wrestlemania";
        if (has("summerslam")) return "@summerslam";
        if (has("royal rumble") || has("rumble")) return "@rumble";
        if (has("survivor")) return "@survivor";
        if (has("king of the ring") || has("kotr")) return "@kotr";
        if (has("backlash")) return "@backlash";
        if (has("judgment")) return "@judgmentday";
        if (has("no mercy") || has("nomercy")) return "@nomercy";
        if (has("armageddon")) return "@armageddon";
        if (has("heat")) return "@heat";
        if (has("smackdown")) return "@smackdown";
        if (has("ecw")) return "@ecw";
        if (has("wcw") || has("nitro") || has("thunder") || has("starrcade") ||
            has("havoc") || has("superbrawl") || has("bash at the beach") || has("souled out")) return "@wcw";
        if (has("raw")) return "@raw";
    }
    return "";
}

namespace {

constexpr const char* kStockCommIds[10] = {
    "raw_is_war", "no_mercy", "smackdown", "king_of_the_ring", "summerslam",
    "survivor_series", "royal_rumble", "wrestlemania", "backlash", "armageddon"
};
constexpr const char* kStockCommLabels[10] = {
    "RAW IS WAR", "NO MERCY", "SMACKDOWN", "KING OF THE RING", "SUMMERSLAM",
    "SURVIVOR SERIES", "ROYAL RUMBLE", "WRESTLEMANIA", "BACKLASH", "ARMAGEDDON"
};
constexpr const char* kAddedCommIds[13] = {
    "monday_nitro", "halloween_havoc", "bash_at_the_beach", "raw_is_war_wm2000",
    "souled_out", "superbrawl", "starrcade", "sunday_night_heat_wm2000",
    "royal_rumble_wm2000", "king_of_the_ring_wm2000", "survivor_series_wm2000",
    "wrestlemania_wm2000", "summerslam_wm2000"
};
constexpr const char* kAddedCommLabels[13] = {
    "MONDAY NITRO", "HALLOWEEN HAVOC", "BASH AT THE BEACH", "RAW IS WAR (WM2000)",
    "SOULED OUT", "SUPERBRAWL", "STARRCADE", "SUNDAY NIGHT HEAT",
    "ROYAL RUMBLE (WM2000)", "KING OF THE RING (WM2000)", "SURVIVOR SERIES (WM2000)",
    "WRESTLEMANIA (WM2000)", "SUMMERSLAM (WM2000)"
};

std::mutex g_comm_json_mtx;
std::unordered_map<std::string, int32_t> g_comm_json_overrides;
bool g_comm_json_loaded = false;
std::filesystem::file_time_type g_comm_json_mtime{};
bool g_comm_json_has_mtime = false;

std::filesystem::path comm_arenas_json_path() {
    return arcade::program_folder() / "arenas" / "commentary_arenas.json";
}

uint32_t parse_comm_spk_token(std::string tok) {
    for (char& c : tok) c = char(std::tolower(static_cast<unsigned char>(c)));
    while (!tok.empty() && (tok.front() == ' ' || tok.front() == '\t')) tok.erase(tok.begin());
    while (!tok.empty() && (tok.back() == ' ' || tok.back() == '\t')) tok.pop_back();
    if (tok == "jr" || tok == "j" || tok == "jim" || tok == "jim ross" || tok == "jim_ross" || tok == "ross") return 0x01u;
    if (tok == "king" || tok == "k" || tok == "jerry" || tok == "jerry lawler" || tok == "jerry_lawler" || tok == "lawler") return 0x02u;
    if (tok == "cole" || tok == "c" || tok == "michael" || tok == "michael cole" || tok == "michael_cole") return 0x04u;
    if (tok == "tony" || tok == "t" || tok == "schiavone" || tok == "tony schiavone" || tok == "tony_schiavone") return 0x08u;
    if (tok == "bobby" || tok == "b" || tok == "heenan" || tok == "brain" || tok == "bobby heenan" || tok == "bobby_heenan") return 0x10u;
    return 0u;
}

int32_t parse_comm_json_val(const json& cj) {
    if (cj.is_boolean()) return cj.get<bool>() ? -1 : 0;
    if (cj.is_array()) {
        uint32_t m = 0u;
        for (const auto& el : cj) {
            if (el.is_string()) m |= parse_comm_spk_token(el.get<std::string>());
        }
        return static_cast<int32_t>(m & 0x1Fu);
    }
    if (cj.is_string()) {
        std::string s = cj.get<std::string>();
        for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
        if (s == "none" || s == "off" || s.empty()) return 0;
        if (s == "default" || s == "auto") return -1;
        uint32_t m = 0u;
        size_t pos = 0;
        while (pos < s.size()) {
            size_t sep = s.find_first_of("+,|/&", pos);
            if (sep == std::string::npos) sep = s.size();
            m |= parse_comm_spk_token(s.substr(pos, sep - pos));
            pos = sep + 1;
        }
        return static_cast<int32_t>(m & 0x1Fu);
    }
    return -1;
}

json mask_to_comm_json_array(uint32_t mask) {
    json arr = json::array();
    if (mask & 0x01u) arr.push_back("jr");
    if (mask & 0x02u) arr.push_back("king");
    if (mask & 0x04u) arr.push_back("cole");
    if (mask & 0x08u) arr.push_back("tony");
    if (mask & 0x10u) arr.push_back("bobby");
    return arr;
}

void write_comm_arenas_json_locked() {
    const auto p = comm_arenas_json_path();
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    json root = json::object();
    root["_instructions"] = json::array({
        "Per-arena commentator overrides for Stock No Mercy, WM2000, WCW Revenge, AKI, WWE '12, and WWE '13 arenas.",
        "Valid commentator names (case-insensitive): \"jr\" (Jim Ross), \"king\" (Jerry Lawler), \"cole\" (Michael Cole), \"tony\" (Tony Schiavone), \"bobby\" (Bobby Heenan).",
        "Use [] for no commentary in an arena, or combine any speakers e.g. [\"jr\", \"king\"], [\"cole\", \"king\"], [\"tony\", \"bobby\"], [\"jr\", \"king\", \"cole\"].",
        "Edits to this file (or to any arena's own arena.json \"commentators\" field) reflect BOTH in-game and in F2 -> COMMENTARY -> COMMENTATORS BY ARENA.",
        "Built-in defaults: No Mercy / WM2000 / WWE '13 Attitude = [\"jr\", \"king\"]; WCW Revenge / WWE '12 WCW = [\"tony\", \"bobby\"]; WWE '12 & '13 Modern = [\"cole\", \"king\"]; World Tour / VPW64 / VPW2 = [] (none)."
    });
    root["_custom_arena_instructions"] = json::array({
        "Custom arenas default to Jim Ross & Jerry Lawler ([\"jr\", \"king\"]) and are intentionally omitted from the Options menu.",
        "To choose commentators for a custom arena, open its arenas/<your_arena>/arena.json and add a \"commentators\" field:",
        "  \"commentators\": [\"tony\", \"bobby\"]   (or any combination of \"jr\", \"king\", \"cole\", \"tony\", \"bobby\", or [] for none).",
        "You can also override any custom arena here under \"arenas\" using its folder/arena ID."
    });
    json amap = json::object();
    for (const auto& kv : g_comm_json_overrides) {
        if (kv.second >= 0) amap[kv.first] = mask_to_comm_json_array(static_cast<uint32_t>(kv.second));
    }
    root["arenas"] = std::move(amap);
    const auto tmp = p.parent_path() / (p.filename().string() + ".tmp");
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    if (out) {
        const std::string dump = root.dump(2) + "\n";
        out.write(dump.data(), static_cast<std::streamsize>(dump.size()));
        out.close();
        if (out) {
            std::filesystem::rename(tmp, p, ec);
            if (ec) {
                std::filesystem::remove(p, ec);
                std::filesystem::rename(tmp, p, ec);
            }
            auto mt = std::filesystem::last_write_time(p, ec);
            if (!ec) { g_comm_json_mtime = mt; g_comm_json_has_mtime = true; }
        }
    }
}

void ensure_comm_arenas_json_loaded_locked(bool force_reload = false) {
    const auto p = comm_arenas_json_path();
    std::error_code ec;
    if (!std::filesystem::is_regular_file(p, ec)) {
        if (!g_comm_json_loaded) {
            g_comm_json_loaded = true;
            write_comm_arenas_json_locked();
        }
        return;
    }
    const auto mt = std::filesystem::last_write_time(p, ec);
    if (!force_reload && g_comm_json_loaded && g_comm_json_has_mtime && !ec && mt == g_comm_json_mtime) {
        return;
    }
    g_comm_json_loaded = true;
    if (!ec) { g_comm_json_mtime = mt; g_comm_json_has_mtime = true; }
    std::ifstream in(p);
    if (!in) return;
    const json j = json::parse(in, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return;
    g_comm_json_overrides.clear();
    if (j.contains("arenas") && j["arenas"].is_object()) {
        for (auto it = j["arenas"].begin(); it != j["arenas"].end(); ++it) {
            std::string k = it.key();
            for (char& c : k) c = char(std::tolower(static_cast<unsigned char>(c)));
            const int32_t m = parse_comm_json_val(it.value());
            if (m >= 0) g_comm_json_overrides[k] = m;
        }
    }
}

void reload_folder_arena_comm_json(Arena& ar, bool force = false) {
    const auto p = ar.folder / "arena.json";
    std::error_code ec;
    const auto mt = std::filesystem::last_write_time(p, ec);
    if (!force && ar.comm_json_has_mtime && !ec && mt == ar.comm_json_mtime) return;
    if (!ec) { ar.comm_json_mtime = mt; ar.comm_json_has_mtime = true; }
    std::ifstream file(p);
    if (!file) return;
    const json j = json::parse(file, nullptr, false);
    if (j.is_discarded() || !j.is_object()) return;
    ar.commentators_mask = j.contains("commentators") ? parse_comm_json_val(j["commentators"]) : -1;
}

}  // namespace

const char* arcade_choice_id_native(int32_t choice) {
    if (choice >= 0 && choice < 10) return kStockCommIds[choice];
    const int an = added_n();
    if (choice >= 10 && choice < 10 + an) {
        const int idx = choice - 10;
        if (idx >= 0 && idx < 13) return kAddedCommIds[idx];
    }
    const int fi = choice - (10 + an);
    if (fi >= 0 && fi < folder_n()) return arenas[size_t(fi)].id.c_str();
    return "";
}

const char* arcade_choice_display_name_native(int32_t choice) {
    if (choice >= 0 && choice < 10) return kStockCommLabels[choice];
    const int an = added_n();
    if (choice >= 10 && choice < 10 + an) {
        const int idx = choice - 10;
        if (idx >= 0 && idx < 13) return kAddedCommLabels[idx];
    }
    const int fi = choice - (10 + an);
    if (fi >= 0 && fi < folder_n()) {
        static thread_local std::string up;
        up = arenas[size_t(fi)].name;
        for (char& c : up) c = char(std::toupper(static_cast<unsigned char>(c)));
        return up.c_str();
    }
    return "ARENA";
}

// Authentic per-arena default commentator booth:
//   - No Mercy, WM2000, WWE '13 Attitude Era, Custom Arenas -> JR & King (0x03)
//   - WCW Revenge, WWE '12 WCW arenas                       -> Tony Schiavone & Bobby Heenan (0x18)
//   - WWE '12 modern & WWE '13 modern arenas                -> Michael Cole & Jerry Lawler (0x06)
//   - WCW vs. nWo World Tour, VPW64, VPW2                   -> None (0x00)
uint32_t arcade_choice_default_comm_mask_native(int32_t choice) {
    constexpr uint32_t kJrKing    = 0x03u; // BOOTH_JR | BOOTH_KING
    constexpr uint32_t kColeKing  = 0x06u; // BOOTH_KING | BOOTH_COLE
    constexpr uint32_t kTonyBobby = 0x18u; // BOOTH_TONY | BOOTH_BOBBY
    const int cat = arcade_choice_game_native(choice);
    if (cat == CAT_WORLDTOUR || cat == CAT_VPW64 || cat == CAT_VPW2) return 0u;
    if (cat == CAT_REVENGE) return kTonyBobby;
    if (cat == CAT_NOMERCY || cat == CAT_WM2000 || cat == CAT_CUSTOM) {
        return kJrKing;
    }
    const int fi = choice - (10 + added_n());
    if (fi >= 0 && fi < folder_n()) {
        const Arena& ar = arenas[size_t(fi)];
        if (cat == CAT_WWE12) {
            const char* tag = arcade_choice_comm_tag_native(choice);
            const bool is_wcw = !ar.is_wwe13_modern || (tag && std::strcmp(tag, "@wcw") == 0);
            return is_wcw ? kTonyBobby : kColeKing;
        }
        if (cat == CAT_WWE13) {
            return ar.is_wwe13_modern ? kColeKing : kJrKing;
        }
    }
    return kJrKing;
}

void arcade_choice_reload_comm_json_native() {
    std::lock_guard<std::mutex> lk(g_comm_json_mtx);
    ensure_comm_arenas_json_loaded_locked(true);
    for (Arena& ar : arenas) {
        reload_folder_arena_comm_json(ar, true);
    }
}

int32_t arcade_choice_json_comm_mask_native(int32_t choice) {
    std::lock_guard<std::mutex> lk(g_comm_json_mtx);
    ensure_comm_arenas_json_loaded_locked(false);
    const int fi = choice - (10 + added_n());
    if (fi >= 0 && fi < folder_n()) {
        reload_folder_arena_comm_json(arenas[size_t(fi)]);
        if (arenas[size_t(fi)].commentators_mask >= 0) {
            return arenas[size_t(fi)].commentators_mask;
        }
    }
    const char* cid = arcade_choice_id_native(choice);
    if (cid && cid[0]) {
        std::string k = cid;
        for (char& c : k) c = char(std::tolower(static_cast<unsigned char>(c)));
        const auto it = g_comm_json_overrides.find(k);
        if (it != g_comm_json_overrides.end()) return it->second;
    }
    return -1;
}

bool arcade_choice_set_json_comm_mask_native(int32_t choice, int32_t mask) {
    std::lock_guard<std::mutex> lk(g_comm_json_mtx);
    ensure_comm_arenas_json_loaded_locked(false);
    const char* cid = arcade_choice_id_native(choice);
    std::string key = cid ? cid : "";
    for (char& c : key) c = char(std::tolower(static_cast<unsigned char>(c)));

    // Folder arenas (AKI / WWE '12 / WWE '13 / Custom): persist directly in their own arena.json!
    const int fi = choice - (10 + added_n());
    if (fi >= 0 && fi < folder_n()) {
        Arena& ar = arenas[size_t(fi)];
        ar.commentators_mask = (mask >= 0) ? (mask & 0x1F) : -1;
        const auto aj_path = ar.folder / "arena.json";
        std::ifstream in(aj_path);
        if (in) {
            json j = json::parse(in, nullptr, false);
            in.close();
            if (!j.is_discarded() && j.is_object()) {
                if (mask >= 0) {
                    j["commentators"] = mask_to_comm_json_array(static_cast<uint32_t>(mask & 0x1F));
                } else {
                    j.erase("commentators");
                }
                std::error_code ec;
                const auto tmp = ar.folder / "arena.json.tmp";
                std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
                if (out) {
                    const std::string dump = j.dump(2) + "\n";
                    out.write(dump.data(), static_cast<std::streamsize>(dump.size()));
                    out.close();
                    if (out) {
                        std::filesystem::rename(tmp, aj_path, ec);
                        if (ec) {
                            std::filesystem::remove(aj_path, ec);
                            std::filesystem::rename(tmp, aj_path, ec);
                        }
                    }
                }
            }
        }
        // Keep commentary_arenas.json free of stale duplicate for this folder arena so arena.json stays source of truth
        if (!key.empty() && g_comm_json_overrides.erase(key) > 0) {
            write_comm_arenas_json_locked();
        }
        return true;
    }

    // Stock No Mercy (0..9) & built-in Revenge/WM2000 (10..22): persist in arenas/commentary_arenas.json!
    if (key.empty()) return false;
    if (mask >= 0) g_comm_json_overrides[key] = (mask & 0x1F);
    else           g_comm_json_overrides.erase(key);
    write_comm_arenas_json_locked();
    return true;
}

// Whether arena choice `a` has a usable Titantron screen for cinematic promos.
bool arcade_choice_has_titantron_native(int32_t a) {
    auto builtin_has_tron = [](int32_t id) -> bool {
        switch (id) {
            case 0: case 1: case 2: case 3: case 7: case 8:
            case 12: case 13: case 17:
                return true;
            default:
                return false;
        }
    };
    if (a < 0) return false;
    if (a < 10 + added_n()) return builtin_has_tron(a);
    const int i = a - (10 + added_n());
    if (i < 0 || i >= folder_n()) return false;
    const Arena& ar = arenas[size_t(i)];
    if (ar.has_titantron >= 0) return ar.has_titantron != 0;
    if (ar.no_stage) return false;
    if (!ar.picture.empty()) {
        // WWE '13 / '12 3D arenas: check except known screenless classics/outdoor venues if needed.
        if (ar.name.find("halftime") != std::string::npos || ar.name.find("tribute") != std::string::npos) {
            return false;
        }
        return true;
    }
    if (!ar.stage_meshes.empty()) return false;
    return builtin_has_tron(plays_as(a));
}

// Native-call twin of choice_file.
uint32_t arcade_choice_file_native(uint8_t* rdram, uint32_t file, uint32_t dest) {
    return choice_file_impl(rdram, file, dest);
}

namespace {
std::mutex g_arena_rom_ovr_mtx;
std::unordered_map<std::string, std::unordered_map<uint32_t, std::vector<uint8_t>>> g_arena_rom_ovr_cache;

const std::vector<uint8_t>* find_arena_rom_override_bytes_in_dir(const std::filesystem::path& dir, uint32_t file) {
    if (dir.empty()) return nullptr;
    std::lock_guard<std::mutex> lk(g_arena_rom_ovr_mtx);
    const std::string key = dir.string();
    auto dit = g_arena_rom_ovr_cache.find(key);
    if (dit == g_arena_rom_ovr_cache.end()) {
        std::unordered_map<uint32_t, std::vector<uint8_t>> tbl;
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(dir, ec)) {
            if (!entry.is_regular_file(ec) || entry.path().extension() != ".bin") continue;
            const std::string stem = entry.path().stem().string();
            char* end = nullptr;
            const unsigned long fid = std::strtoul(stem.c_str(), &end, 16);
            const bool valid_stock_rng = (fid >= 0x03E0ul && fid < 0x1000ul);
            const bool valid_ext_rng = (fid >= 0x7D80ul && fid < 0x7F80ul);
            if (stem.empty() || !end || *end != '\0' || (!valid_stock_rng && !valid_ext_rng)) continue;
            std::ifstream in(entry.path(), std::ios::binary | std::ios::ate);
            if (!in) continue;
            const std::streamoff sz = in.tellg();
            if (sz <= 0 || sz > 4 * 1024 * 1024) continue;
            std::vector<uint8_t> buf(static_cast<size_t>(sz));
            in.seekg(0);
            if (in.read(reinterpret_cast<char*>(buf.data()), sz)) {
                tbl[static_cast<uint32_t>(fid)] = std::move(buf);
            }
        }
        if (!tbl.empty()) {
            std::fprintf(stderr, "[arenas] cached %zu scoped ROM arena overrides from %s\n",
                         tbl.size(), arcade::shown(dir).c_str());
            std::fflush(stderr);
        }
        dit = g_arena_rom_ovr_cache.emplace(key, std::move(tbl)).first;
    }
    const auto fit = dit->second.find(file);
    return (fit != dit->second.end()) ? &fit->second : nullptr;
}

const std::vector<uint8_t>* find_arena_rom_override_bytes(uint32_t file) {
    const bool valid_stock_rng = (file >= 0x03E0u && file < 0x1000u);
    const bool valid_ext_rng = (file >= 0x7D80u && file < 0x7F80u);
    if (!valid_stock_rng && !valid_ext_rng) return nullptr;
    int i = in_play.load();
    if (i < 0 && a_in > added_n()) i = a_in - 1 - added_n();
    if (i < 0 || size_t(i) >= arenas.size()) return nullptr;
    const Arena& a = arenas[size_t(i)];
    if (!a.own_rom_files_dir.empty()) {
        if (const auto* b = find_arena_rom_override_bytes_in_dir(a.own_rom_files_dir, file)) return b;
    }
    return find_arena_rom_override_bytes_in_dir(a.rom_files_dir, file);
}
}  // namespace

// Scoped per-arena ROM mesh override (0x0400..0x0FFF) for hybrid ROM mods (e.g. Ch64 1x1 ring mat UVs).
// Returns unpacked file size (0 if no override for the active folder arena), copying to `dest` when non-zero.
uint32_t arcade_arena_rom_override_native(uint8_t* rdram, uint32_t file, uint32_t dest) {
    const auto* bytes = find_arena_rom_override_bytes(file);
    if (!bytes || bytes->empty()) return 0u;
    if (dest) {
        const PTR(void) d = static_cast<PTR(void)>(dest);
        for (size_t k = 0; k < bytes->size(); k++) MEM_B(int32_t(k), d) = int8_t((*bytes)[k]);
    }
    return static_cast<uint32_t>(bytes->size());
}

uint32_t arcade_arena_rom_override_host(uint32_t file, uint8_t* dst, size_t cap) {
    const auto* bytes = find_arena_rom_override_bytes(file);
    if (!bytes || bytes->empty()) return 0u;
    if (dst && cap > 0) {
        const size_t n = std::min(bytes->size(), cap);
        std::memcpy(dst, bytes->data(), n);
    }
    return static_cast<uint32_t>(bytes->size());
}
bool arcade_choice_has_backdrop_native(int32_t a) {
    return !choice_backdrop_file_path(a).empty();
}
bool arcade_choice_has_nameplate_native(int32_t a) {
    return !choice_nameplate_file_path(a).empty();
}
uint32_t arcade_choice_backdrop_file0_native() {
    return CHOICE_BACKDROP_FILE0;
}
uint32_t arcade_choice_nameplate_file0_native(int32_t a) {
    if (a < 0 || a >= count()) return 0u;
    if (a < 256) return CHOICE_NAMEPLATE_FILE0 + 4u * uint32_t(a);
    return WIDE_NAMEPLATE_FILE0 + 4u * uint32_t(a);
}
namespace {
std::atomic<bool> g_hd_overlays_enabled{ true };
}
void arcade_arenas_set_hd_overlays_native(int on) {
    g_hd_overlays_enabled.store(on != 0, std::memory_order_relaxed);
}
namespace {
std::mutex g_hd_prev_cache_mu;
std::unordered_map<int32_t, std::filesystem::path> g_hd_prev_cache;
std::unordered_set<int32_t> g_hd_prev_gen_inflight;

void generate_custom_preview_hd_bg(int32_t choice, std::filesystem::path folder) {
    std::error_code ec;
    const std::filesystem::path gen_path = folder / "preview_hd.png";
    std::filesystem::path result;
    if (std::filesystem::is_regular_file(gen_path, ec)) {
        result = gen_path;
    } else if (std::filesystem::is_directory(folder, ec)) {
        constexpr unsigned kW = 512u, kH = 384u;
        auto score_candidate = [](const std::filesystem::path& p, bool is_explicit_prev,
                                  std::vector<uint8_t>& out_px, unsigned& out_w, unsigned& out_h) -> double {
            std::vector<uint8_t> px;
            unsigned w = 0, h = 0;
            if (lodepng::decode(px, w, h, p.string()) != 0 || w < 64u || h < 48u) return -1.0;
            const size_t total = size_t(w) * size_t(h);
            const size_t step = std::max<size_t>(1u, total / 4096u);
            size_t n = 0, trans = 0;
            double sum_l = 0.0, sum_l2 = 0.0, sum_sat = 0.0;
            for (size_t idx = 0; idx < total; idx += step) {
                const size_t o = idx * 4u;
                const uint8_t r = px[o + 0], g = px[o + 1], b = px[o + 2], a = px[o + 3];
                ++n;
                if (a < 128u) { ++trans; continue; }
                const double lum = 0.299 * r + 0.587 * g + 0.114 * b;
                sum_l += lum;
                sum_l2 += lum * lum;
                const int mx = std::max({ int(r), int(g), int(b) });
                const int mn = std::min({ int(r), int(g), int(b) });
                sum_sat += double(mx - mn);
            }
            if (n == 0) return -1.0;
            const double trans_ratio = double(trans) / double(n);
            if (trans_ratio > 0.45) return -1.0;
            const size_t opaque_n = n - trans;
            if (opaque_n < 16) return -1.0;
            const double mean_l = sum_l / double(opaque_n);
            const double var_l = std::max(0.0, (sum_l2 / double(opaque_n)) - mean_l * mean_l);
            const double stddev_l = std::sqrt(var_l);
            const double mean_sat = sum_sat / double(opaque_n);
            if (stddev_l < 18.0 && mean_sat < 14.0) return -1.0;
            const double aspect = double(w) / double(h);
            if (aspect < 0.55 || aspect > 4.5) return -1.0;
            double aspect_fit = 1.0;
            if (aspect >= 1.15 && aspect <= 2.4) aspect_fit = 2.4;
            else if (aspect >= 0.9 && aspect <= 3.0) aspect_fit = 1.4;
            const double area_score = std::sqrt(std::min<double>(double(w) * double(h), 640.0 * 480.0));
            const double richness = std::min(stddev_l, 80.0) + 0.8 * std::min(mean_sat, 90.0);
            const double bonus = is_explicit_prev ? 1.5 : 1.0;
            out_px = std::move(px);
            out_w = w;
            out_h = h;
            return area_score * aspect_fit * (richness / 60.0) * bonus * (1.0 - 0.5 * trans_ratio);
        };

        std::vector<uint8_t> best_px;
        unsigned best_w = 0, best_h = 0;
        double best_score = 0.0;
        auto try_file = [&](const std::filesystem::path& p, bool is_explicit) {
            std::error_code fec;
            if (!std::filesystem::is_regular_file(p, fec)) return;
            const auto fsz = std::filesystem::file_size(p, fec);
            if (fec || fsz < 2048u) return;
            std::vector<uint8_t> px;
            unsigned w = 0, h = 0;
            const double sc = score_candidate(p, is_explicit, px, w, h);
            if (sc > best_score) {
                best_score = sc;
                best_px = std::move(px);
                best_w = w;
                best_h = h;
            }
        };
        try_file(folder / "preview.png", true);
        try_file(folder / "vs_backdrop.png", true);
        if (best_score < 600.0) {
            const std::filesystem::path hires_dir = folder / "hires";
            if (std::filesystem::is_directory(hires_dir, ec)) {
                int checked = 0;
                for (const auto& de : std::filesystem::directory_iterator(hires_dir, ec)) {
                    if (++checked > 160) break;
                    if (!de.is_regular_file(ec)) continue;
                    if (to_lower_copy(de.path().extension().string()) != ".png") continue;
                    try_file(de.path(), false);
                }
            }
        }
        if (!best_px.empty() && best_w > 0u && best_h > 0u) {
            std::vector<uint8_t> canvas(size_t(kW) * kH * 4u, 0u);
            for (unsigned y = 0; y < kH; ++y) {
                const float ty = float(y) / float(kH - 1u);
                const float vig_y = 1.0f - 0.35f * std::fabs(ty - 0.45f);
                for (unsigned x = 0; x < kW; ++x) {
                    const float tx = float(x) / float(kW - 1u);
                    const float vig_x = 1.0f - 0.35f * std::fabs(tx - 0.5f);
                    const float vig = std::clamp(vig_x * vig_y, 0.3f, 1.0f);
                    const bool outer = (x < 4u || x >= kW - 4u || y < 4u || y >= kH - 4u);
                    const bool inner = (!outer && (x < 7u || x >= kW - 7u || y < 7u || y >= kH - 7u));
                    const size_t off = (size_t(y) * kW + x) * 4u;
                    if (outer) {
                        canvas[off + 0] = 175u; canvas[off + 1] = 185u; canvas[off + 2] = 205u;
                    } else if (inner) {
                        canvas[off + 0] = 42u; canvas[off + 1] = 48u; canvas[off + 2] = 66u;
                    } else {
                        canvas[off + 0] = uint8_t(18.0f * vig + 8.0f * (1.0f - ty));
                        canvas[off + 1] = uint8_t(24.0f * vig + 12.0f * (1.0f - ty));
                        canvas[off + 2] = uint8_t(42.0f * vig + 22.0f * (1.0f - ty));
                    }
                    canvas[off + 3] = 255u;
                }
            }
            const float max_w = float(kW - 20u);
            const float max_h = float(kH - 20u);
            const float sc = std::min(max_w / float(best_w), max_h / float(best_h));
            const unsigned dw = std::max(1u, unsigned(std::lround(float(best_w) * sc)));
            const unsigned dh = std::max(1u, unsigned(std::lround(float(best_h) * sc)));
            const unsigned ox = (kW - dw) / 2u;
            const unsigned oy = (kH - dh) / 2u;
            for (unsigned y = 0; y < dh; ++y) {
                const unsigned sy = std::min(best_h - 1u, (y * best_h) / dh);
                for (unsigned x = 0; x < dw; ++x) {
                    const unsigned sx = std::min(best_w - 1u, (x * best_w) / dw);
                    const size_t soff = (size_t(sy) * best_w + sx) * 4u;
                    const size_t doff = (size_t(oy + y) * kW + (ox + x)) * 4u;
                    const uint32_t sa = best_px[soff + 3];
                    const uint32_t ia = 255u - sa;
                    canvas[doff + 0] = uint8_t((best_px[soff + 0] * sa + canvas[doff + 0] * ia) / 255u);
                    canvas[doff + 1] = uint8_t((best_px[soff + 1] * sa + canvas[doff + 1] * ia) / 255u);
                    canvas[doff + 2] = uint8_t((best_px[soff + 2] * sa + canvas[doff + 2] * ia) / 255u);
                    canvas[doff + 3] = 255u;
                }
            }
            if (lodepng::encode(gen_path.string(), canvas, kW, kH) == 0) {
                result = gen_path;
            }
        }
    }
    std::lock_guard<std::mutex> lk(g_hd_prev_cache_mu);
    g_hd_prev_cache[choice] = result;
    g_hd_prev_gen_inflight.erase(choice);
}
}  // namespace

// Forces a clean re-scan of all arena folders (custom, WWE '13, WWE '12, AKI) and resets
// cached arena groups / preview paths. Called right after startup builders finish so
// arenas generated on first launch (or when adding new ROMs) are immediately visible
// without requiring a restart, even if background warmup touched arenas early.
void arcade_arenas_rescan() {
    {
        std::lock_guard<std::recursive_mutex> lk(g_scan_mtx);
        arenas.clear();
        file_list.clear();
        builtin_lighting.clear();
        g_arena_groups.clear();
        g_arena_groups_loaded = false;
        g_extras_bits_cached = -1;
        g_scanned = false;
        scan_locked();
    }
    {
        std::lock_guard<std::mutex> lk(g_hd_prev_cache_mu);
        g_hd_prev_cache.clear();
    }
}

std::filesystem::path arcade_choice_hd_preview_path(int32_t a) {
    if (!g_hd_overlays_enabled.load(std::memory_order_relaxed)) return {};
    if (a < 0) return {};
    {
        std::lock_guard<std::mutex> lk(g_hd_prev_cache_mu);
        auto it = g_hd_prev_cache.find(a);
        if (it != g_hd_prev_cache.end()) return it->second;
    }
    std::error_code ec;
    if (a < 10) {
        const std::filesystem::path p = arcade::program_folder() / "content" / "arena_gfx" / ("stock_" + std::to_string(a)) / "preview_hd.png";
        const std::filesystem::path res = std::filesystem::is_regular_file(p, ec) ? p : std::filesystem::path();
        std::lock_guard<std::mutex> lk(g_hd_prev_cache_mu);
        g_hd_prev_cache[a] = res;
        return res;
    }
    if (a < 10 + added_n()) {
        const std::filesystem::path p = arcade::program_folder() / "content" / "arena_gfx" / ("added_" + std::to_string(a - 10)) / "preview_hd.png";
        const std::filesystem::path res = std::filesystem::is_regular_file(p, ec) ? p : std::filesystem::path();
        std::lock_guard<std::mutex> lk(g_hd_prev_cache_mu);
        g_hd_prev_cache[a] = res;
        return res;
    }
    const int i = a - (10 + added_n());
    if (i < 0 || i >= folder_n()) return {};
    Arena& ar = arenas[size_t(i)];
    if (!ar.hd_preview_path.empty() && std::filesystem::is_regular_file(ar.hd_preview_path, ec)) {
        std::lock_guard<std::mutex> lk(g_hd_prev_cache_mu);
        g_hd_prev_cache[a] = ar.hd_preview_path;
        return ar.hd_preview_path;
    }
    const std::filesystem::path gen_path = ar.folder / "preview_hd.png";
    if (std::filesystem::is_regular_file(gen_path, ec)) {
        ar.hd_preview_path = gen_path;
        std::lock_guard<std::mutex> lk(g_hd_prev_cache_mu);
        g_hd_prev_cache[a] = gen_path;
        return gen_path;
    }
    // Never block the 30 Hz game thread with hires/ PNG scanning + lodepng encode:
    // generate custom mod preview_hd.png asynchronously on a background thread.
    if (!ar.hd_preview_checked) {
        ar.hd_preview_checked = true;
        bool launch = false;
        {
            std::lock_guard<std::mutex> lk(g_hd_prev_cache_mu);
            if (!g_hd_prev_gen_inflight.count(a)) {
                g_hd_prev_gen_inflight.insert(a);
                launch = true;
            }
        }
        if (launch) {
            std::thread(generate_custom_preview_hd_bg, a, ar.folder).detach();
        }
    }
    return {};
}
std::filesystem::path arcade_choice_hd_backdrop_path(int32_t a) {
    if (!g_hd_overlays_enabled.load(std::memory_order_relaxed)) return {};
    if (a < 0) return {};
    std::error_code ec;
    if (a < 10) {
        const std::filesystem::path p = arcade::program_folder() / "content" / "arena_gfx" / ("stock_" + std::to_string(a)) / "backdrop_hd.png";
        return std::filesystem::is_regular_file(p, ec) ? p : std::filesystem::path();
    }
    if (a < 10 + added_n()) {
        const std::filesystem::path p = arcade::program_folder() / "content" / "arena_gfx" / ("added_" + std::to_string(a - 10)) / "backdrop_hd.png";
        return std::filesystem::is_regular_file(p, ec) ? p : std::filesystem::path();
    }
    const int i = a - (10 + added_n());
    if (i < 0 || i >= folder_n()) return {};
    if (!arenas[size_t(i)].hd_backdrop_path.empty()) {
        return arenas[size_t(i)].hd_backdrop_path;
    }
    if (!arcade_choice_has_backdrop_native(a) && plays_as(a) < 10) {
        return arcade_choice_hd_preview_path(a);
    }
    return {};
}
std::filesystem::path arcade_choice_hd_nameplate_bar_path(int32_t a) {
    if (!g_hd_overlays_enabled.load(std::memory_order_relaxed)) return {};
    if (a < 10) return {};
    std::error_code ec;
    if (a < 10 + added_n()) {
        const std::filesystem::path p = arcade::program_folder() / "content" / "arena_gfx" / ("added_" + std::to_string(a - 10)) / "nameplate_bar.png";
        return std::filesystem::is_regular_file(p, ec) ? p : std::filesystem::path();
    }
    const int i = a - (10 + added_n());
    if (i < 0 || i >= folder_n()) return {};
    return arenas[size_t(i)].hd_nameplate_bar_path;
}
std::filesystem::path arcade_choice_hd_nameplate_logo_path(int32_t a) {
    if (!g_hd_overlays_enabled.load(std::memory_order_relaxed)) return {};
    if (a < 10) return {};
    std::error_code ec;
    if (a < 10 + added_n()) {
        const std::filesystem::path p = arcade::program_folder() / "content" / "arena_gfx" / ("added_" + std::to_string(a - 10)) / "nameplate_logo.png";
        return std::filesystem::is_regular_file(p, ec) ? p : std::filesystem::path();
    }
    const int i = a - (10 + added_n());
    if (i < 0 || i >= folder_n()) return {};
    return arenas[size_t(i)].hd_nameplate_logo_path;
}
std::filesystem::path arcade_choice_hd_show_banner_path(int32_t a) {
    if (a < 0) return {};
    std::error_code ec;
    if (a < 10) {
        const std::filesystem::path p = arcade::program_folder() / "content" / "arena_gfx" / ("stock_" + std::to_string(a)) / "show_open_banner.png";
        return std::filesystem::is_regular_file(p, ec) ? p : std::filesystem::path();
    }
    if (a < 10 + added_n()) {
        const std::filesystem::path p = arcade::program_folder() / "content" / "arena_gfx" / ("added_" + std::to_string(a - 10)) / "show_open_banner.png";
        return std::filesystem::is_regular_file(p, ec) ? p : std::filesystem::path();
    }
    const int i = a - (10 + added_n());
    if (i < 0 || i >= folder_n()) return {};
    return arenas[size_t(i)].hd_show_banner_path;
}
std::filesystem::path arcade_choice_hd_show_bug_path(int32_t a) {
    if (a < 0) return {};
    std::error_code ec;
    if (a < 10) {
        const std::filesystem::path p = arcade::program_folder() / "content" / "arena_gfx" / ("stock_" + std::to_string(a)) / "show_open_bug.png";
        return std::filesystem::is_regular_file(p, ec) ? p : std::filesystem::path();
    }
    if (a < 10 + added_n()) {
        const std::filesystem::path p = arcade::program_folder() / "content" / "arena_gfx" / ("added_" + std::to_string(a - 10)) / "show_open_bug.png";
        return std::filesystem::is_regular_file(p, ec) ? p : std::filesystem::path();
    }
    const int i = a - (10 + added_n());
    if (i < 0 || i >= folder_n()) return {};
    return arenas[size_t(i)].hd_show_bug_path;
}

// Registers the arena choice functions above under the names the mod imports
// them by.
void arcade_arenas_register_exports() {
    // (wwe13crowd step 10 S4) the arena choice interface (above); the folder arenas' own exports (count, get, file, in_play) are gone
    // with the mod's copy of them
    recomp::overlays::register_base_export("recomp_arcade_choice_count", choice_count);
    recomp::overlays::register_base_export("recomp_arcade_choice_there", choice_there);
    recomp::overlays::register_base_export("recomp_arcade_choice_random", choice_random);
    recomp::overlays::register_base_export("recomp_arcade_choice_venue", choice_venue);
    recomp::overlays::register_base_export("recomp_arcade_choice_plays_as", choice_plays_as);
    recomp::overlays::register_base_export("recomp_arcade_choice_label", choice_label);
    recomp::overlays::register_base_export("recomp_arcade_choice_game", choice_game);
    recomp::overlays::register_base_export("recomp_arcade_choice_preview", choice_preview);
    recomp::overlays::register_base_export("recomp_arcade_choice_choose", choice_choose);
    recomp::overlays::register_base_export("recomp_arcade_choice_picked", choice_picked);
    recomp::overlays::register_base_export("recomp_arcade_choice_current", choice_current);
    recomp::overlays::register_base_export("recomp_arcade_choice_file", choice_file);
    recomp::overlays::register_base_export("recomp_arcade_choice_frame", choice_frame);
}
