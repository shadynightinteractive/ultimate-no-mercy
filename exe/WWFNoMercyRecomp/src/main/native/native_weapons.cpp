// native_weapons.cpp -- Non-destructive weapon registry, AKI ROM & mod-pack weapon importer,
// per-weapon availability settings, and dedicated RDRAM weapon model pool manager.
#include "native_weapons.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <unordered_map>

#include "json/json.hpp"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_globals.h"
#include "nm_vfile_ranges.h"
#include "../arcade_host.h"
#include "../lodepng/lodepng.h"
#include "../../romimport/ri_roms.h"

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace native {
namespace {

constexpr int kWeaponsManifestVersion = 2;
constexpr uint32_t kWeaponVFileBase = nm::vfile::kWeaponBegin;
constexpr uint32_t kWeaponVFileLimit = nm::vfile::kWeaponEnd;
constexpr int kMaxMatchObjects = 7;

std::mutex g_mu;
bool g_initialized = false;
std::vector<WeaponEntry> g_entries;
std::vector<WeaponEntry*> g_entry_ptrs;
std::unordered_map<uint32_t, std::vector<uint8_t>> g_vfiles;
uint32_t g_next_vfile = kWeaponVFileBase;

// Unknown/unmounted weapon IDs preserved across config saves so removing a ROM or mod never
// discards previously saved toggles.
std::map<std::string, int32_t> g_preserved_config;

// Per active MatchObject slot (0..6) custom weapon entry index (-1 = untouched stock weapon).
int32_t g_slot_entry[kMaxMatchObjects] = { -1, -1, -1, -1, -1, -1, -1 };
int32_t g_slot_attached[kMaxMatchObjects] = { -2, -2, -2, -2, -2, -2, -2 };

struct Rgba {
    uint8_t r = 0, g = 0, b = 0, a = 0;
};

inline uint16_t rgba_to_rgba5551(const Rgba& c) {
    if (c.a < 128u) return 0u;
    const uint16_t r = static_cast<uint16_t>((c.r * 31u + 127u) / 255u);
    const uint16_t g = static_cast<uint16_t>((c.g * 31u + 127u) / 255u);
    const uint16_t b = static_cast<uint16_t>((c.b * 31u + 127u) / 255u);
    return static_cast<uint16_t>((r << 11) | (g << 6) | (b << 1) | 1u);
}

inline Rgba rgba5551_to_rgba(uint16_t v) {
    if ((v & 1u) == 0u) return { 0, 0, 0, 0 };
    return {
        static_cast<uint8_t>(((v >> 11) & 31u) * 255u / 31u),
        static_cast<uint8_t>(((v >> 6) & 31u) * 255u / 31u),
        static_cast<uint8_t>(((v >> 1) & 31u) * 255u / 31u),
        255u
    };
}

inline void wr_be16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v >> 8);
    p[1] = static_cast<uint8_t>(v & 0xFFu);
}

bool read_file_bytes(const fs::path& p, std::vector<uint8_t>& out) {
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const std::streamoff sz = in.tellg();
    if (sz <= 0 || sz > 4 * 1024 * 1024) return false;
    out.resize(static_cast<size_t>(sz));
    in.seekg(0, std::ios::beg);
    return static_cast<bool>(in.read(reinterpret_cast<char*>(out.data()), sz));
}

bool write_file_bytes(const fs::path& p, const std::vector<uint8_t>& data) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::binary);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}

uint16_t alloc_vfile_single(std::vector<uint8_t> bytes) {
    if (g_next_vfile >= kWeaponVFileLimit || bytes.empty()) return 0u;
    const uint32_t id = g_next_vfile++;
    g_vfiles[id] = std::move(bytes);
    return static_cast<uint16_t>(id);
}

// Allocates an adjacent (pal_id, pal_id + 1) pair matching misc_set_part_shared_picture(part, pic+1, pic).
uint16_t alloc_vfile_pic_pair(std::vector<uint8_t> pal_bytes, std::vector<uint8_t> px_bytes) {
    if (g_next_vfile + 1u >= kWeaponVFileLimit || pal_bytes.empty() || px_bytes.empty()) return 0u;
    const uint32_t pal_id = g_next_vfile;
    g_next_vfile += 2u;
    g_vfiles[pal_id] = std::move(pal_bytes);
    g_vfiles[pal_id + 1u] = std::move(px_bytes);
    return static_cast<uint16_t>(pal_id);
}

// Resamples an RGBA image to (dw, dh) with clean box filtering and encodes it into a native
// AKI 32-byte CI4 palette + (8 + dw*dh/2)-byte raw CI4 texture pair matching WWF No Mercy weapons.
bool encode_png_to_aki_ci4_pair(const fs::path& png_path, int dw, int dh,
                                std::vector<uint8_t>& out_pal, std::vector<uint8_t>& out_px) {
    std::vector<unsigned char> raw_rgba;
    unsigned sw = 0, sh = 0;
    if (lodepng::decode(raw_rgba, sw, sh, png_path.string()) != 0 || sw == 0 || sh == 0) return false;

    std::vector<Rgba> dst(static_cast<size_t>(dw * dh));
    for (int y = 0; y < dh; ++y) {
        const unsigned y0 = (static_cast<unsigned>(y) * sh) / static_cast<unsigned>(dh);
        const unsigned y1 = std::max(y0 + 1u, (static_cast<unsigned>(y + 1) * sh) / static_cast<unsigned>(dh));
        for (int x = 0; x < dw; ++x) {
            const unsigned x0 = (static_cast<unsigned>(x) * sw) / static_cast<unsigned>(dw);
            const unsigned x1 = std::max(x0 + 1u, (static_cast<unsigned>(x + 1) * sw) / static_cast<unsigned>(dw));
            uint64_t sr = 0, sg = 0, sb = 0, sa = 0, solid_a = 0, solid_r = 0, solid_g = 0, solid_b = 0, cnt = 0;
            for (unsigned sy = y0; sy < std::min(y1, sh); ++sy) {
                for (unsigned sx = x0; sx < std::min(x1, sw); ++sx) {
                    const size_t off = (static_cast<size_t>(sy) * sw + sx) * 4u;
                    const uint64_t a = raw_rgba[off + 3u];
                    sr += raw_rgba[off + 0u] * a;
                    sg += raw_rgba[off + 1u] * a;
                    sb += raw_rgba[off + 2u] * a;
                    sa += a;
                    // Keep solid interior pixels separate so semi-transparent dark anti-aliased fringe
                    // never pollutes opaque border texels with black/grey halo artifacts.
                    if (a >= 192u) {
                        solid_r += raw_rgba[off + 0u] * a;
                        solid_g += raw_rgba[off + 1u] * a;
                        solid_b += raw_rgba[off + 2u] * a;
                        solid_a += a;
                    }
                    ++cnt;
                }
            }
            if (cnt == 0 || sa < cnt * 168u) {
                dst[static_cast<size_t>(y * dw + x)] = { 0, 0, 0, 0 };
            } else if (solid_a > 0u) {
                dst[static_cast<size_t>(y * dw + x)] = {
                    static_cast<uint8_t>(std::min<uint64_t>(255u, solid_r / solid_a)),
                    static_cast<uint8_t>(std::min<uint64_t>(255u, solid_g / solid_a)),
                    static_cast<uint8_t>(std::min<uint64_t>(255u, solid_b / solid_a)),
                    255u
                };
            } else {
                dst[static_cast<size_t>(y * dw + x)] = {
                    static_cast<uint8_t>(std::min<uint64_t>(255u, sr / sa)),
                    static_cast<uint8_t>(std::min<uint64_t>(255u, sg / sa)),
                    static_cast<uint8_t>(std::min<uint64_t>(255u, sb / sa)),
                    255u
                };
            }
        }
    }

    // Build 16-entry palette (index 0 transparent if any transparent pixels exist, else all 16 opaque).
    bool has_trans = false;
    std::map<uint16_t, int> hist;
    for (const auto& c : dst) {
        if (c.a < 128u) has_trans = true;
        else hist[rgba_to_rgba5551(c)]++;
    }
    std::vector<std::pair<int, Rgba>> colors;
    colors.reserve(hist.size());
    for (const auto& kv : hist) colors.push_back({ kv.second, rgba5551_to_rgba(kv.first) });
    std::sort(colors.begin(), colors.end(), [](const auto& a, const auto& b) { return a.first > b.first; });

    Rgba pal[16]{};
    const int first_opaque = has_trans ? 1 : 0;
    int used = first_opaque;
    if (colors.empty()) {
        pal[0] = { 0, 0, 0, 0 };
        used = 1;
    } else if (colors.size() <= static_cast<size_t>(16 - first_opaque)) {
        for (const auto& kv : colors) pal[used++] = kv.second;
    } else {
        pal[used++] = colors[0].second;
        while (used < 16) {
            int best_idx = 0;
            int64_t best_score = -1;
            for (size_t i = 0; i < colors.size(); ++i) {
                int64_t min_d = 1LL << 60;
                for (int k = first_opaque; k < used; ++k) {
                    const int dr = int(colors[i].second.r) - int(pal[k].r);
                    const int dg = int(colors[i].second.g) - int(pal[k].g);
                    const int db = int(colors[i].second.b) - int(pal[k].b);
                    const int64_t d = dr * dr + dg * dg + db * db;
                    if (d < min_d) min_d = d;
                }
                const int64_t score = min_d * (1 + int64_t(std::sqrt(double(colors[i].first))));
                if (score > best_score) {
                    best_score = score;
                    best_idx = static_cast<int>(i);
                }
            }
            pal[used++] = colors[static_cast<size_t>(best_idx)].second;
        }
        for (int iter = 0; iter < 4; ++iter) {
            double sr[16]{}, sg[16]{}, sb[16]{}, swt[16]{};
            for (const auto& kv : colors) {
                int best_k = first_opaque, best_d = 1 << 30;
                for (int k = first_opaque; k < used; ++k) {
                    const int dr = int(kv.second.r) - int(pal[k].r);
                    const int dg = int(kv.second.g) - int(pal[k].g);
                    const int db = int(kv.second.b) - int(pal[k].b);
                    const int d = dr * dr + dg * dg + db * db;
                    if (d < best_d) { best_d = d; best_k = k; }
                }
                sr[best_k] += double(kv.second.r) * kv.first;
                sg[best_k] += double(kv.second.g) * kv.first;
                sb[best_k] += double(kv.second.b) * kv.first;
                swt[best_k] += double(kv.first);
            }
            for (int k = first_opaque; k < used; ++k) {
                if (swt[k] > 0.0) {
                    pal[k].r = static_cast<uint8_t>(std::clamp(int(std::lround(sr[k] / swt[k])), 0, 255));
                    pal[k].g = static_cast<uint8_t>(std::clamp(int(std::lround(sg[k] / swt[k])), 0, 255));
                    pal[k].b = static_cast<uint8_t>(std::clamp(int(std::lround(sb[k] / swt[k])), 0, 255));
                    pal[k].a = 255u;
                }
            }
        }
    }

    out_pal.assign(32u, 0u);
    for (int k = 0; k < 16; ++k) {
        wr_be16(out_pal.data() + size_t(k) * 2u, (has_trans && k == 0) ? 0u : rgba_to_rgba5551(pal[k]));
    }

    auto log2_pow2 = [](int v) -> uint8_t {
        uint8_t p = 0;
        while ((1 << p) < v && p < 8) ++p;
        return p;
    };

    const size_t px_n = static_cast<size_t>((dw * dh) / 2);
    out_px.assign(8u + px_n, 0u);
    out_px[0] = static_cast<uint8_t>(dw - 1);
    out_px[1] = static_cast<uint8_t>(dh - 1);
    out_px[2] = 0x00u;
    out_px[3] = 0x10u; // CI4 (16 colors)
    // Clamp cutout textures so bilinear filtering never wraps opposite-edge pixels across silhouettes.
    out_px[4] = has_trans ? 0x02u : 0x01u;
    out_px[5] = has_trans ? 0x02u : 0x01u;
    out_px[6] = log2_pow2(dw);
    out_px[7] = log2_pow2(dh);

    auto match_pal = [&](const Rgba& c) -> uint8_t {
        if (has_trans && c.a < 128u) return 0u;
        int best_k = first_opaque, best_d = 1 << 30;
        for (int k = first_opaque; k < used; ++k) {
            const int dr = int(c.r) - int(pal[k].r);
            const int dg = int(c.g) - int(pal[k].g);
            const int db = int(c.b) - int(pal[k].b);
            const int d = dr * dr + dg * dg + db * db;
            if (d < best_d) { best_d = d; best_k = k; }
        }
        return static_cast<uint8_t>(best_k);
    };

    uint8_t* pdata = out_px.data() + 8u;
    for (int i = 0; i < dw * dh; i += 2) {
        const uint8_t hi = match_pal(dst[size_t(i)]);
        const uint8_t lo = match_pal(dst[size_t(i + 1)]);
        pdata[i / 2] = static_cast<uint8_t>((hi << 4) | lo);
    }
    return true;
}

void add_stock_weapons() {
    struct StockSpec {
        const char* id;
        const char* name;
        int32_t kind;
    };
    static constexpr StockSpec kStock[] = {
        { "stock_bat",               "BAT",                 0 },
        { "stock_sledgehammer",      "SLEDGE HAMMER",       1 },
        { "stock_nightstick",        "NIGHT STICK",         2 },
        { "stock_barbed_2x4",        "BARBED WIRE 2X4",     3 },
        { "stock_2x4",               "2X4",                 4 },
        { "stock_kendo",             "KENDO STICK",         5 },
        { "stock_pool_cue",          "POOL CUE",            6 },
        { "stock_microphone",        "MICROPHONE",          7 },
        { "stock_head",              "HEAD",                8 },
        { "stock_water_bottle",      "WATER BOTTLE",        9 },
        { "stock_roses",             "ROSES",              10 },
        { "stock_metal_chair",       "METAL CHAIR",        11 },
        { "stock_table",             "TABLE",              12 },
        { "stock_cheese",            "CHEESE",             13 },
        { "stock_belt",              "CHAMPIONSHIP BELT",  14 },
        { "stock_foam_finger",       "FOAM FINGER",        15 },
        { "stock_foam_bull",         "FOAM BULL",          16 },
        { "stock_stop_sign",         "STOP SIGN",          17 },
        { "stock_trash_can",         "TRASH CAN",          18 },
        { "stock_steves_can",        "STEVE'S CAN",        20 },
        { "stock_book",              "THE ROCK SAYS...",   21 },
        { "stock_briefcase",         "BRIEFCASE",          22 },
        { "stock_ring_bell",         "RING BELL",          23 },
        { "stock_fire_extinguisher", "FIRE EXTINGUISHER",  24 },
    };
    for (const auto& s : kStock) {
        WeaponEntry e;
        e.id = s.id;
        e.name = s.name;
        e.source = "nomercy";
        e.group = WG_NOMERCY;
        e.base_kind = s.kind;
        e.enabled = 1;
        e.default_enabled = 1;
        e.custom_model = false;
        g_entries.push_back(std::move(e));
    }

    // 12 built-in WWF No Mercy alternate/oversized weapon meshes (0x2CD7..0x2CE6), registered as
    // separate selectable entries without replacing any stock weapon.
    struct AltSpec {
        const char* id;
        const char* name;
        int32_t kind;
        int32_t parts;
        uint16_t m0, m1;
        uint16_t p0, p1;
    };
    static constexpr AltSpec kAlt[] = {
        { "nm_alt_bat",          "GIANT BAT (ALT)",          0, 2, 0x2CD7u, 0x2CD8u, 0x2CF3u, 0x2CF3u },
        { "nm_alt_sledgehammer", "GIANT SLEDGE (ALT)",       1, 2, 0x2CD9u, 0x2CDAu, 0x2CF5u, 0x2CF5u },
        { "nm_alt_nightstick",   "GIANT NIGHT STICK (ALT)",  2, 1, 0x2CDBu, 0u,      0x2CF7u, 0u      },
        { "nm_alt_barbed_2x4",   "GIANT BARBED 2X4 (ALT)",   3, 2, 0x2CDCu, 0x2CDDu, 0x2CF9u, 0x2CFBu },
        { "nm_alt_2x4",          "GIANT 2X4 (ALT)",          4, 1, 0x2CDEu, 0u,      0x2CFDu, 0u      },
        { "nm_alt_kendo",        "GIANT KENDO STICK (ALT)",  5, 1, 0x2CDFu, 0u,      0x2CFFu, 0u      },
        { "nm_alt_pool_cue",     "GIANT POOL CUE (ALT)",     6, 1, 0x2CE0u, 0u,      0x2D01u, 0u      },
        { "nm_alt_microphone",   "GIANT MICROPHONE (ALT)",   7, 1, 0x2CE1u, 0u,      0x2D03u, 0u      },
        { "nm_alt_head",         "GIANT HEAD (ALT)",         8, 1, 0x2CE2u, 0u,      0x2D05u, 0u      },
        { "nm_alt_water_bottle", "GIANT WATER BOTTLE (ALT)", 9, 1, 0x2CE3u, 0u,      0x2D07u, 0u      },
        { "nm_alt_roses",        "GIANT ROSES (ALT)",       10, 1, 0x2CE4u, 0u,      0x2D09u, 0u      },
        { "nm_alt_book",         "GIANT BOOK (ALT)",        21, 1, 0x2CE6u, 0u,      0x2D21u, 0u      },
    };
    for (const auto& a : kAlt) {
        WeaponEntry e;
        e.id = a.id;
        e.name = a.name;
        e.source = "nomercy_alt";
        e.group = WG_NOMERCY_ALT;
        e.base_kind = a.kind;
        e.enabled = 0; // Opt-in by default so standard matches stay classic until toggled ON
        e.default_enabled = 0;
        e.custom_model = true;
        e.part_count = a.parts;
        e.mesh_files[0] = a.m0;
        e.mesh_files[1] = a.m1;
        e.pic_files[0] = a.p0;
        e.pic_files[1] = a.p1;
        g_entries.push_back(std::move(e));
    }
}

// Converts a legacy AKI weapon mesh (Revenge / WM2000, b0 & 0x80 == 0, which packs 8-bit UVs +
// hardware-lighting vertex normals such as (73,73,73)) into WWF No Mercy's native untinted weapon
// mesh format (b0 |= 0x80: 16-bit big-endian (s, t) UVs and native 0xC8 light-grey vertex shading).
// Also normalizes single-tile UV offsets into [0, tex_w - 1] x [0, tex_h - 1] so cutout textures
// can use G_TX_CLAMP cleanly with zero edge-wrap border artifacts.
void convert_legacy_aki_mesh_to_nm(std::vector<uint8_t>& mesh, int tex_w, int tex_h,
                                   bool& out_single_s, bool& out_single_t) {
    out_single_s = false;
    out_single_t = false;
    if (mesh.size() < 16u || tex_w <= 0 || tex_h <= 0) return;
    const uint8_t b0 = mesh[0];
    const uint8_t cnt = static_cast<uint8_t>(mesh[1] & 0x7Fu);
    if (cnt == 0u || mesh.size() < 8u + static_cast<size_t>(cnt) * 8u) return;

    std::vector<int> us(cnt), vs(cnt);
    if ((b0 & 0x80u) == 0u) {
        const int off_s = static_cast<int>(mesh[7] & 0xF0u);
        const int off_t = static_cast<int>((static_cast<uint32_t>(mesh[7]) * 0x10u) & 0xF0u);
        for (uint8_t i = 0; i < cnt; ++i) {
            const size_t off = 8u + static_cast<size_t>(i) * 8u;
            us[i] = static_cast<int>(mesh[off + 3u]) + off_s;
            vs[i] = static_cast<int>(mesh[off + 4u]) + off_t;
        }
    } else {
        for (uint8_t i = 0; i < cnt; ++i) {
            const size_t off = 8u + static_cast<size_t>(i) * 8u;
            us[i] = (static_cast<int>(mesh[off + 4u]) << 8) | static_cast<int>(mesh[off + 5u]);
            vs[i] = (static_cast<int>(mesh[off + 6u]) << 8) | static_cast<int>(mesh[off + 7u]);
        }
    }

    int min_u = us[0], max_u = us[0], min_v = vs[0], max_v = vs[0];
    for (uint8_t i = 1; i < cnt; ++i) {
        if (us[i] < min_u) min_u = us[i];
        if (us[i] > max_u) max_u = us[i];
        if (vs[i] < min_v) min_v = vs[i];
        if (vs[i] > max_v) max_v = vs[i];
    }

    const int span_u = max_u - min_u;
    const int span_v = max_v - min_v;
    int shift_u = 0, shift_v = 0;
    if (span_u < tex_w) {
        const int tile_u = (min_u >= 0) ? (min_u / tex_w) : -((-min_u + tex_w - 1) / tex_w);
        if (max_u - tile_u * tex_w < tex_w) {
            shift_u = tile_u * tex_w;
            out_single_s = true;
        }
    }
    if (span_v < tex_h) {
        const int tile_v = (min_v >= 0) ? (min_v / tex_h) : -((-min_v + tex_h - 1) / tex_h);
        if (max_v - tile_v * tex_h < tex_h) {
            shift_v = tile_v * tex_h;
            out_single_t = true;
        }
    }

    mesh[0] = static_cast<uint8_t>(b0 | 0x80u);
    mesh[7] = 0u;
    for (uint8_t i = 0; i < cnt; ++i) {
        const size_t off = 8u + static_cast<size_t>(i) * 8u;
        const uint16_t u16 = static_cast<uint16_t>(std::max(0, us[i] - shift_u));
        const uint16_t v16 = static_cast<uint16_t>(std::max(0, vs[i] - shift_v));
        mesh[off + 3u] = 0u;
        wr_be16(mesh.data() + off + 4u, u16);
        wr_be16(mesh.data() + off + 6u, v16);
    }
}

bool palette_has_transparent_entry(const std::vector<uint8_t>& pal) {
    const size_t n = pal.size() / 2u;
    for (size_t k = 0; k < n; ++k) {
        const uint16_t v = static_cast<uint16_t>((static_cast<uint16_t>(pal[2u * k]) << 8) | pal[2u * k + 1u]);
        if ((v & 1u) == 0u) return true;
    }
    return false;
}

void normalize_weapon_px_clamp(std::vector<uint8_t>& px, const std::vector<uint8_t>& pal,
                               bool single_s, bool single_t) {
    if (px.size() < 8u) return;
    if (!palette_has_transparent_entry(pal)) return;
    // Clamp cutout textures whose UVs fit inside a single tile so hardware filtering never wraps
    // opposite edges across transparent sprite silhouettes.
    if (single_s) px[4] = 0x02u; // G_TX_CLAMP
    else if (px[4] == 0x00u) px[4] = 0x01u; // G_TX_MIRROR fallback
    if (single_t) px[5] = 0x02u; // G_TX_CLAMP
    else if (px[5] == 0x00u) px[5] = 0x01u; // G_TX_MIRROR fallback
}

struct RomWeaponSpec {
    const char* id;
    const char* name;
    const char* rom_key;
    WeaponGroup group;
    int32_t base_kind;
    int32_t part_count;
    uint32_t meshes[3];
    uint32_t pals[3];
    uint32_t pxs[3];
};

static constexpr RomWeaponSpec kRomWeapons[] = {
    // WCW/nWo Revenge weapons -- complete multi-part 3D assemblies with per-part authentic palettes/textures.
    { "revenge_black_bat",  "STING'S BLACK BAT",   "revenge", WG_REVENGE,  0, 2,
      { 0x0401u, 0x0404u, 0u },      { 0x0402u, 0x0402u, 0u },      { 0x0403u, 0x0403u, 0u } },
    { "revenge_barbed_bat", "WCW BARBED-WIRE BAT", "revenge", WG_REVENGE,  3, 2,
      { 0x0401u, 0x0404u, 0u },      { 0x0405u, 0x0405u, 0u },      { 0x0406u, 0x0406u, 0u } },
    { "revenge_wcw_chair",  "WCW BLUE CHAIR",      "revenge", WG_REVENGE, 11, 3,
      { 0x0407u, 0x040Au, 0x040Du }, { 0x0408u, 0x040Bu, 0x040Eu }, { 0x0409u, 0x040Cu, 0x040Fu } },
    { "revenge_nwo_chair",  "NWO WHITE CHAIR",     "revenge", WG_REVENGE, 11, 3,
      { 0x0407u, 0x040Au, 0x040Du }, { 0x040Bu, 0x040Bu, 0x040Eu }, { 0x040Cu, 0x040Cu, 0x040Fu } },
    { "revenge_mallet",     "WCW WOODEN MALLET",   "revenge", WG_REVENGE,  1, 3,
      { 0x0427u, 0x0428u, 0x0429u }, { 0x0423u, 0x0425u, 0x0425u }, { 0x0424u, 0x0426u, 0x0426u } },
    { "revenge_trash_can",  "WCW STEEL TRASH CAN", "revenge", WG_REVENGE, 18, 3,
      { 0x0430u, 0x0431u, 0x0432u }, { 0x042Au, 0x042Cu, 0x042Eu }, { 0x042Bu, 0x042Du, 0x042Fu } },

    // WWF WrestleMania 2000 weapons -- verified mesh/texture/kind pairings.
    { "wm2000_guitar",      "ACOUSTIC GUITAR",     "wm2000",  WG_WM2000,  11, 3,
      { 0x07C1u, 0x07C0u, 0x07C2u }, { 0x079Au, 0x079Au, 0x079Au }, { 0x079Bu, 0x079Bu, 0x079Bu } },
    { "wm2000_goblet",      "GANGREL'S GOBLET",    "wm2000",  WG_WM2000,   9, 1,
      { 0x07BFu, 0u, 0u },           { 0x0798u, 0u, 0u },           { 0x0799u, 0u, 0u } },
    { "wm2000_boombox",     "BOOMBOX",             "wm2000",  WG_WM2000,  22, 1,
      { 0x07C6u, 0u, 0u },           { 0x07A0u, 0u, 0u },           { 0x07A1u, 0u, 0u } },
    { "wm2000_broom",       "WOODEN BROOM",        "wm2000",  WG_WM2000,   5, 2,
      { 0x07BDu, 0x07BEu, 0u },      { 0x0796u, 0x0796u, 0u },      { 0x0797u, 0x0797u, 0u } },
    { "wm2000_cane",        "PIMP CANE",           "wm2000",  WG_WM2000,   5, 1,
      { 0x07CCu, 0u, 0u },           { 0x07A8u, 0u, 0u },           { 0x07A9u, 0u, 0u } },
    { "wm2000_chair",       "ATTITUDE CHAIR",      "wm2000",  WG_WM2000,  11, 3,
      { 0x073Fu, 0x0742u, 0x0745u }, { 0x07B0u, 0x07B2u, 0x07B4u }, { 0x07B1u, 0x07B3u, 0x07B5u } },
    { "wm2000_hockey_stick","HOCKEY STICK",        "wm2000",  WG_WM2000,   5, 1,
      { 0x07C3u, 0u, 0u },           { 0x079Cu, 0u, 0u },           { 0x079Du, 0u, 0u } },
    { "wm2000_kendo",       "WM2000 KENDO SHINAI", "wm2000",  WG_WM2000,   5, 2,
      { 0x07BAu, 0x07BBu, 0u },      { 0x07AAu, 0x07AAu, 0u },      { 0x07ABu, 0x07ABu, 0u } },
    { "wm2000_bat",         "WM2000 WOODEN BAT",   "wm2000",  WG_WM2000,   0, 2,
      { 0x0739u, 0x073Cu, 0u },      { 0x07B6u, 0x07B6u, 0u },      { 0x07B7u, 0x07B7u, 0u } },
    { "wm2000_trash_can",   "WM2000 TRASH CAN",    "wm2000",  WG_WM2000,  18, 3,
      { 0x0768u, 0x0769u, 0x076Au }, { 0x0762u, 0x0764u, 0x0766u }, { 0x0763u, 0x0765u, 0x0767u } },
    { "wm2000_2x4",         "WM2000 2X4",          "wm2000",  WG_WM2000,   4, 1,
      { 0x07C4u, 0u, 0u },           { 0x079Eu, 0u, 0u },           { 0x079Fu, 0u, 0u } },
    { "wm2000_nightstick",  "WM2000 NIGHTSTICK",   "wm2000",  WG_WM2000,   2, 1,
      { 0x07C5u, 0u, 0u },           { 0x07ACu, 0u, 0u },           { 0x07ADu, 0u, 0u } },
    { "wm2000_shovel",      "SHOVEL",              "wm2000",  WG_WM2000,   5, 1,
      { 0x07C8u, 0u, 0u },           { 0x07A4u, 0u, 0u },           { 0x07A5u, 0u, 0u } },
    { "wm2000_mic",         "WM2000 MICROPHONE",   "wm2000",  WG_WM2000,   7, 2,
      { 0x07CDu, 0x07CEu, 0u },      { 0x07AEu, 0x07AEu, 0u },      { 0x07AFu, 0x07AFu, 0u } },
    { "wm2000_water_bottle","KAYO WATER BOTTLE",   "wm2000",  WG_WM2000,   9, 1,
      { 0x07BCu, 0u, 0u },           { 0x0794u, 0u, 0u },           { 0x0795u, 0u, 0u } },
};

void extract_and_register_rom_weapons(const fs::path& top, const fs::path& cache_dir) {
    std::map<std::string, std::unique_ptr<ri::RomFiles>> open_roms;
    std::unique_ptr<ri::Roms> rom_scan;

    auto get_rom = [&](const std::string& key) -> ri::RomFiles* {
        auto it = open_roms.find(key);
        if (it != open_roms.end()) return it->second.get();
        if (!rom_scan) {
            try {
                rom_scan = std::make_unique<ri::Roms>(top / "roms");
            } catch (...) {
                rom_scan.reset();
            }
        }
        if (!rom_scan) {
            open_roms[key] = nullptr;
            return nullptr;
        }
        const auto bytes = rom_scan->rom(key);
        const ri::GameInfo* gi = ri::game_info(key);
        if (!bytes || !gi) {
            open_roms[key] = nullptr;
            return nullptr;
        }
        try {
            auto rf = std::make_unique<ri::RomFiles>(bytes, *gi);
            ri::RomFiles* ptr = rf.get();
            open_roms[key] = std::move(rf);
            return ptr;
        } catch (...) {
            open_roms[key] = nullptr;
            return nullptr;
        }
    };

    int rev_n = 0, wm_n = 0;
    for (const auto& s : kRomWeapons) {
        std::vector<uint8_t> mesh_b[3];
        std::vector<uint8_t> pal_b[3];
        std::vector<uint8_t> px_b[3];
        bool ok = true;
        for (int k = 0; k < s.part_count; ++k) {
            const fs::path mp = cache_dir / (std::string(s.id) + "_m" + std::to_string(k) + ".mesh");
            const fs::path pal_p = cache_dir / (std::string(s.id) + "_p" + std::to_string(k) + ".pal");
            const fs::path px_p = cache_dir / (std::string(s.id) + "_p" + std::to_string(k) + ".px");
            if (!read_file_bytes(mp, mesh_b[k]) || !read_file_bytes(pal_p, pal_b[k]) || !read_file_bytes(px_p, px_b[k])) {
                ok = false;
                break;
            }
        }
        if (!ok) {
            ri::RomFiles* rf = get_rom(s.rom_key);
            if (!rf) continue;
            try {
                ok = true;
                for (int k = 0; k < s.part_count; ++k) {
                    const ri::Bytes* mp = rf->get(s.meshes[k]);
                    const ri::Bytes* pal_ptr = rf->get(s.pals[k]);
                    const ri::Bytes* px_ptr = rf->get(s.pxs[k]);
                    if (!mp || mp->size() < 16u || !pal_ptr || pal_ptr->empty() || !px_ptr || px_ptr->size() < 8u) {
                        ok = false;
                        break;
                    }
                    mesh_b[k] = *mp;
                    pal_b[k] = *pal_ptr;
                    px_b[k] = *px_ptr;
                    const int tex_w = static_cast<int>(px_b[k][0]) + 1;
                    const int tex_h = static_cast<int>(px_b[k][1]) + 1;
                    bool single_s = false, single_t = false;
                    convert_legacy_aki_mesh_to_nm(mesh_b[k], tex_w, tex_h, single_s, single_t);
                    normalize_weapon_px_clamp(px_b[k], pal_b[k], single_s, single_t);
                }
                if (!ok) continue;
                for (int k = 0; k < s.part_count; ++k) {
                    write_file_bytes(cache_dir / (std::string(s.id) + "_m" + std::to_string(k) + ".mesh"), mesh_b[k]);
                    write_file_bytes(cache_dir / (std::string(s.id) + "_p" + std::to_string(k) + ".pal"), pal_b[k]);
                    write_file_bytes(cache_dir / (std::string(s.id) + "_p" + std::to_string(k) + ".px"), px_b[k]);
                }
            } catch (...) {
                continue;
            }
        }

        WeaponEntry e;
        e.id = s.id;
        e.name = s.name;
        e.source = s.rom_key;
        e.group = s.group;
        e.base_kind = s.base_kind;
        e.enabled = 1;
        e.default_enabled = 1;
        e.custom_model = true;
        e.part_count = s.part_count;
        bool parts_ok = true;
        for (int k = 0; k < s.part_count; ++k) {
            // Reuse an already-allocated virtual pic pair if an earlier part of the same weapon
            // shares identical (pal, px) bytes (e.g., 2-plane cross-card bats or multi-part guitars).
            uint16_t pic_vfile = 0u;
            for (int prev = 0; prev < k; ++prev) {
                if (s.pals[prev] == s.pals[k] && s.pxs[prev] == s.pxs[k] &&
                    pal_b[prev] == pal_b[k] && px_b[prev] == px_b[k]) {
                    pic_vfile = e.pic_files[prev];
                    break;
                }
            }
            if (!pic_vfile) {
                pic_vfile = alloc_vfile_pic_pair(pal_b[k], px_b[k]);
            }
            e.mesh_files[k] = alloc_vfile_single(std::move(mesh_b[k]));
            e.pic_files[k] = pic_vfile;
            if (!e.mesh_files[k] || !e.pic_files[k]) { parts_ok = false; break; }
        }
        if (!parts_ok) continue;
        g_entries.push_back(std::move(e));
        if (s.group == WG_REVENGE) ++rev_n;
        else if (s.group == WG_WM2000) ++wm_n;
    }
    std::fprintf(stderr, "[weapons] AKI ROM imports ready: revenge=%d wm2000=%d\n", rev_n, wm_n);
}

void extract_and_register_mod_weapons(const fs::path& top, const fs::path& cache_dir) {
    struct ModWeaponSpec {
        const char* id;
        const char* name;
        const char* source;
        const char* rel_png;
        int32_t base_kind;
        uint16_t base_mesh;
        int w;
        int h;
    };
    static constexpr ModWeaponSpec kMods[] = {
        { "mod_aew_chair_black", "AEW METAL CHAIR",  "mod:AEW DON",
          "mods/AEW DON/textures-load/WWF No Mercy/Weapon's/Chair's/A2D53BAAF4266C67B7A725D80CEADBC2.png",
          11, 0x2CC1u, 32, 64 },
        { "mod_aew_chair_alt",   "AEW ALT CHAIR",    "mod:AEW DON",
          "mods/AEW DON/textures-load/WWF No Mercy/Weapon's/Chair's/D46C561BED71A86BF9888FDB1E4B8004.png",
          11, 0x2CC1u, 32, 64 },
        { "mod_aew_briefcase",   "AEW BRIEFCASE",    "mod:AEW DON",
          "mods/AEW DON/textures-load/WWF No Mercy/Weapon's/Briefcase/6FF732F2F7CD70B4938F6E543949E940.png",
          22, 0x2CC5u, 64, 64 },
    };

    int mod_n = 0;
    std::error_code ec;
    for (const auto& m : kMods) {
        const fs::path src_png = top / fs::u8path(m.rel_png);
        if (!fs::is_regular_file(src_png, ec)) continue;

        const fs::path pal_p = cache_dir / (std::string(m.id) + ".pal");
        const fs::path px_p = cache_dir / (std::string(m.id) + ".px");
        std::vector<uint8_t> pal_b, px_b;
        if (!read_file_bytes(pal_p, pal_b) || !read_file_bytes(px_p, px_b)) {
            if (!encode_png_to_aki_ci4_pair(src_png, m.w, m.h, pal_b, px_b)) continue;
            write_file_bytes(pal_p, pal_b);
            write_file_bytes(px_p, px_b);
        }
        const uint16_t pic_vfile = alloc_vfile_pic_pair(std::move(pal_b), std::move(px_b));
        if (!pic_vfile) continue;

        WeaponEntry e;
        e.id = m.id;
        e.name = m.name;
        e.source = m.source;
        e.group = WG_MODS;
        e.base_kind = m.base_kind;
        e.enabled = 1;
        e.default_enabled = 1;
        e.custom_model = true;
        e.part_count = 1;
        e.mesh_files[0] = m.base_mesh;
        e.pic_files[0] = pic_vfile;
        g_entries.push_back(std::move(e));
        ++mod_n;
    }

    // Data-driven additive mod-pack weapons exported by tools/mod_importer into content/weapons/mod_weapons/*.json.
    const fs::path mw_dir = cache_dir / "mod_weapons";
    if (fs::is_directory(mw_dir, ec)) {
        std::vector<fs::path> manifests;
        for (const auto& de : fs::directory_iterator(mw_dir, ec)) {
            if (de.is_regular_file(ec) && de.path().extension() == ".json") manifests.push_back(de.path());
        }
        std::sort(manifests.begin(), manifests.end());
        for (const auto& mp : manifests) {
            std::ifstream in(mp, std::ios::binary);
            if (!in) continue;
            const json doc = json::parse(in, nullptr, false);
            if (!doc.is_object() || !doc.contains("weapons") || !doc["weapons"].is_array()) continue;
            for (const auto& item : doc["weapons"]) {
                if (!item.is_object()) continue;
                const std::string id = item.value("id", "");
                const std::string name = item.value("name", "");
                const std::string source = item.value("source", "mod");
                const std::string png_rel = item.value("png", "");
                if (id.empty() || name.empty() || png_rel.empty()) continue;
                bool dup = false;
                for (const auto& ex : g_entries) { if (ex.id == id) { dup = true; break; } }
                if (dup) continue;
                const fs::path src_png = mw_dir / fs::u8path(png_rel);
                if (!fs::is_regular_file(src_png, ec)) continue;
                const int32_t base_kind = item.value("base_kind", 11);
                uint16_t base_mesh = 0x2CC1u;
                if (item.contains("base_mesh") && item["base_mesh"].is_string()) {
                    base_mesh = static_cast<uint16_t>(std::strtoul(item["base_mesh"].get<std::string>().c_str(), nullptr, 0));
                } else if (item.contains("base_mesh") && item["base_mesh"].is_number_integer()) {
                    base_mesh = static_cast<uint16_t>(item["base_mesh"].get<int>());
                }
                const int dw = std::clamp(item.value("w", 32), 16, 64);
                const int dh = std::clamp(item.value("h", 64), 16, 64);

                const fs::path pal_p = cache_dir / (id + ".pal");
                const fs::path px_p = cache_dir / (id + ".px");
                std::vector<uint8_t> pal_b, px_b;
                if (!read_file_bytes(pal_p, pal_b) || !read_file_bytes(px_p, px_b)) {
                    if (!encode_png_to_aki_ci4_pair(src_png, dw, dh, pal_b, px_b)) continue;
                    write_file_bytes(pal_p, pal_b);
                    write_file_bytes(px_p, px_b);
                }
                const uint16_t pic_vfile = alloc_vfile_pic_pair(std::move(pal_b), std::move(px_b));
                if (!pic_vfile) continue;

                WeaponEntry e;
                e.id = id;
                e.name = name;
                e.source = source;
                e.group = WG_MODS;
                e.base_kind = base_kind;
                e.enabled = 1;
                e.default_enabled = 1;
                e.custom_model = true;
                e.part_count = 1;
                e.mesh_files[0] = base_mesh;
                e.pic_files[0] = pic_vfile;
                g_entries.push_back(std::move(e));
                ++mod_n;
            }
        }
    }
    if (mod_n > 0) {
        std::fprintf(stderr, "[weapons] Mod-pack non-destructive variants ready: %d\n", mod_n);
    }
}

void write_manifest(const fs::path& cache_dir) {
    json arr = json::array();
    for (const auto& e : g_entries) {
        arr.push_back({
            { "id", e.id },
            { "name", e.name },
            { "source", e.source },
            { "base_kind", e.base_kind },
            { "custom_model", e.custom_model },
        });
    }
    json doc = { { "version", kWeaponsManifestVersion }, { "weapons", arr } };
    std::error_code ec;
    fs::create_directories(cache_dir, ec);
    std::ofstream out(cache_dir / "manifest.json", std::ios::binary);
    if (out) out << doc.dump(2) << "\n";
}

void rebuild_entry_ptrs_locked() {
    g_entry_ptrs.clear();
    g_entry_ptrs.reserve(g_entries.size());
    for (auto& e : g_entries) g_entry_ptrs.push_back(&e);
}

void load_config_locked() {
    g_preserved_config.clear();
    for (auto& e : g_entries) e.enabled = e.default_enabled;

    std::ifstream in("mod_config/weapons.json", std::ios::binary);
    if (!in) return;
    const json j = json::parse(in, nullptr, false);
    if (!j.is_object() || !j.contains("enabled") || !j["enabled"].is_object()) return;

    std::unordered_map<std::string, size_t> id_map;
    for (size_t i = 0; i < g_entries.size(); ++i) id_map[g_entries[i].id] = i;

    for (auto it = j["enabled"].begin(); it != j["enabled"].end(); ++it) {
        int32_t val = 1;
        if (it.value().is_boolean()) val = it.value().get<bool>() ? 1 : 0;
        else if (it.value().is_number_integer()) val = it.value().get<int>() ? 1 : 0;
        else continue;

        auto found = id_map.find(it.key());
        if (found != id_map.end()) {
            g_entries[found->second].enabled = val;
        } else {
            g_preserved_config[it.key()] = val;
        }
    }
}

void save_config_locked() {
    std::error_code ec;
    fs::create_directories("mod_config", ec);
    json enabled_obj = json::object();
    for (const auto& kv : g_preserved_config) {
        enabled_obj[kv.first] = (kv.second != 0);
    }
    for (const auto& e : g_entries) {
        enabled_obj[e.id] = (e.enabled != 0);
    }
    json doc = { { "version", 1 }, { "enabled", enabled_obj } };
    std::ofstream out("mod_config/weapons.json", std::ios::binary);
    if (out) out << doc.dump(2) << "\n";
}

}  // namespace

void weapons_init() {
    std::lock_guard<std::mutex> lk(g_mu);
    if (g_initialized) return;
    g_initialized = true;
    g_entries.clear();
    g_vfiles.clear();
    g_next_vfile = kWeaponVFileBase;

    const fs::path top = arcade::program_folder();
    const fs::path cache_dir = top / "content" / "weapons";

    // Invalidate older cached .mesh/.pal/.px files when the weapon cache schema version bumps
    // so legacy dark-normal / unwrapped / mismatched caches rebuild cleanly automatically.
    {
        int cached_ver = 0;
        std::ifstream min(cache_dir / "manifest.json", std::ios::binary);
        if (min) {
            const json mj = json::parse(min, nullptr, false);
            if (mj.is_object()) cached_ver = mj.value("version", 0);
        }
        if (cached_ver > 0 && cached_ver < kWeaponsManifestVersion) {
            std::error_code ec;
            for (const auto& entry : fs::directory_iterator(cache_dir, ec)) {
                if (!entry.is_regular_file(ec)) continue;
                const std::string ext = entry.path().extension().string();
                if (ext == ".mesh" || ext == ".pal" || ext == ".px") {
                    fs::remove(entry.path(), ec);
                }
            }
            std::fprintf(stderr, "[weapons] refreshed weapon cache from v%d to v%d\n", cached_ver, kWeaponsManifestVersion);
        }
    }

    add_stock_weapons();
    extract_and_register_rom_weapons(top, cache_dir);
    extract_and_register_mod_weapons(top, cache_dir);
    write_manifest(cache_dir);
    rebuild_entry_ptrs_locked();
    load_config_locked();

    std::fprintf(stderr, "[weapons] initialized %zu selectable weapons (%zu virtual files in 0x%04X..0x%04X)\n",
                 g_entries.size(), g_vfiles.size(), static_cast<unsigned>(kWeaponVFileBase), static_cast<unsigned>(g_next_vfile));
}

void weapons_load_config() {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_initialized) return;
    load_config_locked();
}

void weapons_save_config() {
    std::lock_guard<std::mutex> lk(g_mu);
    if (!g_initialized) return;
    save_config_locked();
}

void weapons_reset_defaults() {
    std::lock_guard<std::mutex> lk(g_mu);
    for (auto& e : g_entries) e.enabled = e.default_enabled;
    save_config_locked();
}

void weapons_set_all(int32_t on) {
    std::lock_guard<std::mutex> lk(g_mu);
    const int32_t v = on ? 1 : 0;
    for (auto& e : g_entries) e.enabled = v;
}

void weapons_set_group(WeaponGroup group, int32_t on) {
    std::lock_guard<std::mutex> lk(g_mu);
    const int32_t v = on ? 1 : 0;
    for (auto& e : g_entries) {
        if (e.group == group) e.enabled = v;
    }
}

int32_t weapons_group_count(WeaponGroup group) {
    std::lock_guard<std::mutex> lk(g_mu);
    int32_t n = 0;
    for (const auto& e : g_entries) if (e.group == group) ++n;
    return n;
}

int32_t weapons_group_enabled_count(WeaponGroup group) {
    std::lock_guard<std::mutex> lk(g_mu);
    int32_t n = 0;
    for (const auto& e : g_entries) if (e.group == group && e.enabled) ++n;
    return n;
}

std::vector<WeaponEntry*>& weapons_entries_mut() {
    return g_entry_ptrs;
}

const char* weapons_group_title(WeaponGroup group) {
    switch (group) {
        case WG_NOMERCY:     return "WWF NO MERCY WEAPONS";
        case WG_NOMERCY_ALT: return "NO MERCY ALT MESHES";
        case WG_REVENGE:     return "WCW/NWO REVENGE WEAPONS";
        case WG_WM2000:      return "WRESTLEMANIA 2000 WEAPONS";
        case WG_MODS:        return "MOD PACK WEAPONS";
        default:             return "WEAPONS";
    }
}

const char* weapons_group_tip(WeaponGroup group) {
    switch (group) {
        case WG_NOMERCY:     return "ORIGINAL WWF NO MERCY WEAPONS (INCLUDING POOL CUE & TRASH CAN)";
        case WG_NOMERCY_ALT: return "OPTIONAL OVERSIZED / ALTERNATE MESH VARIANTS FROM NO MERCY";
        case WG_REVENGE:     return "IMPORTED WCW/NWO REVENGE WEAPONS (SEPARATE FROM STOCK)";
        case WG_WM2000:      return "IMPORTED WRESTLEMANIA 2000 WEAPONS INCLUDING GUITAR & BOOMBOX";
        case WG_MODS:        return "NON-DESTRUCTIVE WEAPON VARIANTS FROM INSTALLED MOD PACKS";
        default:             return "CONFIGURE WEAPON AVAILABILITY";
    }
}

bool weapons_virtual_file(uint32_t file_id, const uint8_t*& out_ptr, size_t& out_size) {
    if (!g_initialized) weapons_init();
    auto it = g_vfiles.find(file_id);
    if (it == g_vfiles.end() || it->second.empty()) return false;
    out_ptr = it->second.data();
    out_size = it->second.size();
    return true;
}

void weapons_free_extra_pools() {
    std::lock_guard<std::mutex> lk(g_mu);
    weapons_clear_all_slots();
    for (auto& e : g_entries) {
        if (e.rdram_pool != 0u && e.rdram_parts != 0u) {
            native::chs_free_model_parts(
                static_cast<s32>(e.rdram_parts),
                static_cast<s32>(e.rdram_pool),
                e.part_count);
        }
        if (e.rdram_parts != 0u) {
            native::mem_heap_free(P<void>(e.rdram_parts));
        }
        e.rdram_parts = 0u;
        e.rdram_pool = 0u;
    }
}

void weapons_load_extra_pools() {
    if (!g_initialized) weapons_init();
    // Normal teardown already calls weapons_free_extra_pools() via htm_free_match_object_models();
    // if a mode reset wiped the RDRAM heap directly, freeing stale handles here would corrupt the fresh heap.
    std::lock_guard<std::mutex> lk(g_mu);
    weapons_clear_all_slots();
    int loaded = 0;
    for (auto& e : g_entries) {
        e.rdram_parts = 0u;
        e.rdram_pool = 0u;
        if (!e.custom_model || !e.enabled || e.part_count <= 0 || e.part_count > 3) continue;

        const u32 parts_bytes = static_cast<u32>(e.part_count) * 0x34u;
        const u32 parts_addr = native::mem_heap_alloc(static_cast<s32>(parts_bytes)).a;
        const u32 scratch_addr = native::mem_heap_alloc(16).a; // 3x s16 meshes (6B) + 3x u16 pics (6B)
        if (!parts_addr || !scratch_addr) {
            if (scratch_addr) native::mem_heap_free(P<void>(scratch_addr));
            if (parts_addr) native::mem_heap_free(P<void>(parts_addr));
            continue;
        }

        for (u32 b = 0; b < parts_bytes; ++b) nm::ref<u8>(parts_addr + b) = 0u;
        const u32 meshes_addr = scratch_addr;
        const u32 pics_addr = scratch_addr + 8u;
        for (int k = 0; k < e.part_count; ++k) {
            nm::ref<s16>(meshes_addr + static_cast<u32>(k) * 2u) = static_cast<s16>(e.mesh_files[k]);
            nm::ref<u16>(pics_addr + static_cast<u32>(k) * 2u) = e.pic_files[k];
        }
        const u32 pool = native::gcf_load_model_parts(
            static_cast<s32>(parts_addr),
            static_cast<s32>(meshes_addr),
            static_cast<s32>(pics_addr),
            e.part_count).a;
        native::mem_heap_free(P<void>(scratch_addr));
        if (pool != 0u) {
            e.rdram_parts = parts_addr;
            e.rdram_pool = pool;
            ++loaded;
        } else {
            native::mem_heap_free(P<void>(parts_addr));
        }
    }
    if (loaded > 0) {
        std::fprintf(stderr, "[weapons] loaded %d dedicated custom weapon model pools alongside stock pools\n", loaded);
    }
}

void weapons_clear_all_slots() {
    for (int i = 0; i < kMaxMatchObjects; ++i) {
        g_slot_entry[i] = -1;
        g_slot_attached[i] = -2;
    }
}

void weapons_clear_slot(int32_t obj_idx) {
    if (obj_idx >= 0 && obj_idx < kMaxMatchObjects) {
        g_slot_entry[obj_idx] = -1;
        g_slot_attached[obj_idx] = -2;
    }
}

void weapons_set_slot(int32_t obj_idx, int32_t entry_idx) {
    if (obj_idx >= 0 && obj_idx < kMaxMatchObjects) {
        g_slot_entry[obj_idx] = entry_idx;
    }
}

const char* weapons_slot_entry_id(int32_t obj_idx) {
    if (obj_idx < 0 || obj_idx >= kMaxMatchObjects) return nullptr;
    const int32_t eidx = g_slot_entry[obj_idx];
    return (eidx >= 0 && static_cast<size_t>(eidx) < g_entries.size()) ? g_entries[static_cast<size_t>(eidx)].id.c_str() : nullptr;
}

bool weapons_slot_changed(int32_t obj_idx) {
    if (obj_idx < 0 || obj_idx >= kMaxMatchObjects) return false;
    return g_slot_entry[obj_idx] != g_slot_attached[obj_idx];
}

bool weapons_on_set_model(int32_t obj_idx, int32_t kind, uint32_t model_bone_addr) {
    if (obj_idx < 0 || obj_idx >= kMaxMatchObjects) return false;
    const int32_t eidx = g_slot_entry[obj_idx];
    g_slot_attached[obj_idx] = eidx;
    if (eidx < 0 || static_cast<size_t>(eidx) >= g_entries.size()) return false;
    const WeaponEntry& e = g_entries[static_cast<size_t>(eidx)];
    if (!e.custom_model || e.base_kind != kind || e.rdram_parts == 0u || e.rdram_pool == 0u) return false;
    native::gta_attach_part_mesh_from_pool(
        static_cast<s32>(model_bone_addr),
        static_cast<s32>(e.rdram_parts),
        static_cast<s32>(e.rdram_pool),
        0);
    std::fprintf(stderr, "[weapons] attached custom weapon '%s' (%s) to obj=%d kind=%d\n",
                 e.id.c_str(), e.name.c_str(), obj_idx, kind);
    return true;
}

bool weapons_pick_random(uint32_t match_flags, int32_t& out_kind, int32_t& out_entry_idx) {
    std::vector<int32_t> cands;
    cands.reserve(g_entries.size());
    const bool extra_ring_piece = (match_flags & nm::consts::MatchFlags::kExtraRingPiece) != 0u;
    for (size_t i = 0; i < g_entries.size(); ++i) {
        const WeaponEntry& e = g_entries[i];
        if (!e.enabled) continue;
        if (e.custom_model && e.rdram_pool == 0u) continue;
        if (extra_ring_piece && (e.base_kind == 0x0E || e.base_kind == 0x16)) continue;
        // Respect stock unlock state for standard No Mercy entries (Pool Cue kind 6 & Trash Can kind 18
        // are always unlocked when enabled).
        if (!e.custom_model && e.base_kind != 6 && e.base_kind != 18) {
            if (native::save_weapon_kind_unlocked(e.base_kind) == 0) continue;
        }
        cands.push_back(static_cast<int32_t>(i));
    }
    if (cands.empty()) return false;
    const s32 r = native::math_random_0_to_999();
    const int32_t pick = cands[static_cast<size_t>(r % static_cast<s32>(cands.size()))];
    out_entry_idx = pick;
    out_kind = g_entries[static_cast<size_t>(pick)].base_kind;
    return true;
}

bool weapons_pick_for_kind(int32_t preferred_kind, uint32_t match_flags, int32_t& out_kind, int32_t& out_entry_idx) {
    const bool extra_ring_piece = (match_flags & nm::consts::MatchFlags::kExtraRingPiece) != 0u;
    if (extra_ring_piece && (preferred_kind == 0x0E || preferred_kind == 0x16)) return false;

    std::vector<int32_t> same_kind;
    for (size_t i = 0; i < g_entries.size(); ++i) {
        const WeaponEntry& e = g_entries[i];
        if (!e.enabled || e.base_kind != preferred_kind) continue;
        if (e.custom_model && e.rdram_pool == 0u) continue;
        same_kind.push_back(static_cast<int32_t>(i));
    }
    if (same_kind.empty()) return false;
    const s32 r = native::math_random_0_to_999();
    const int32_t pick = same_kind[static_cast<size_t>(r % static_cast<s32>(same_kind.size()))];
    out_entry_idx = pick;
    out_kind = preferred_kind;
    return true;
}

bool weapons_pick_for_backstage_kind(int32_t preferred_kind, int32_t& out_kind, int32_t& out_entry_idx) {
    // Match-required / structural objects (Ring Steps 0x13, Ladder 0x19) stay strictly exempt.
    if (preferred_kind == 0x13 || preferred_kind == 0x19) {
        out_kind = preferred_kind;
        out_entry_idx = -1;
        return true;
    }
    std::vector<int32_t> same_kind;
    for (size_t i = 0; i < g_entries.size(); ++i) {
        const WeaponEntry& e = g_entries[i];
        if (!e.enabled || e.base_kind != preferred_kind) continue;
        if (e.custom_model && e.rdram_pool == 0u) continue;
        same_kind.push_back(static_cast<int32_t>(i));
    }
    if (same_kind.empty()) return false;
    const s32 r = native::math_random_0_to_999();
    const int32_t pick = same_kind[static_cast<size_t>(r % static_cast<s32>(same_kind.size()))];
    out_entry_idx = pick;
    out_kind = preferred_kind;
    return true;
}

}  // namespace native
