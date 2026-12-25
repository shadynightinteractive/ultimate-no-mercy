// native_belts.cpp -- Native AKI Championship Importer, 3D Waist Belt Bridge, and WCW/VPW Title Overlays.
#include "native_belts.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>

#include "json/json.hpp"
#include "../arcade_host.h"
#include "../../romimport/ri_roms.h"
#include "nm_globals.h"
#include "nm_vfile_ranges.h"
#include "nm_views.h"
#include "native_logic_rumble.h"
#include "native_roster.h"
#include "native_save_store.h"

uint16_t arcade_wrestlers_id_for_sid(const std::string& sid);
std::string arcade_wrestlers_sid_for_id(uint16_t id);

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace native {
namespace {

constexpr int kManifestVersion = 1;
constexpr uint32_t kBeltFileBase     = nm::vfile::kBeltBegin;
constexpr uint32_t kRowLabelFileBase = nm::vfile::kBeltRowLabelBase;
constexpr uint32_t kLogoWcwFile      = nm::vfile::kBeltLogoWcw;
constexpr uint32_t kLogoNwoFile      = nm::vfile::kBeltLogoNwo;
constexpr uint32_t kLogoVpwFile      = nm::vfile::kBeltLogoVpw;
constexpr uint32_t kActiveTitleRdram = 0x807F4860u;    // 96 bytes
constexpr uint32_t kActiveSubtitleRdram = 0x807F48C0u; // 64 bytes

struct BeltSpec {
    const char* id;
    const char* name;
    const char* short_name;
    const char* promotion;   // "wcw" | "vpw"
    const char* career_slot; // "world" | "tag" | "ic" | "european" | "hardcore" | "lightheavy" | "womens"
    bool is_tag;
    // Primary source (Revenge for WCW, VPW2 for VPW)
    const char* prim_game;
    uint32_t prim_waist_pal; // 512B pal file ID (0 if none)
    uint32_t prim_waist_tex; // 2056B 64x32 CI8 tex file ID
    bool prim_flip_waist_x;  // Revenge waist textures have center plate on right; NM expects left
    uint32_t prim_icon_tex0; // Optional 64x32 half-belt TEX\0 (VPW2)
    uint32_t prim_banner_tex0; // Optional 128x32 title banner TEX\0 (Revenge)
    // Per-title fallback source (World Tour for WCW, VPW64 for VPW)
    const char* fb_game;
    uint32_t fb_icon_tex0;   // 64x64 TEX\0 emblem icon
};

constexpr BeltSpec kSpecs[] = {
    // WCW Championships: WCW/nWo Revenge preferred, WCW vs. nWo: World Tour per-title fallback.
    { "wcw_world",   "WCW World Heavyweight Title",        "WCW WORLD TITLE",        "wcw", "world",      false, "revenge", 0x41Du, 0x41Eu, true,  0u,     0x0097u, "worldtour", 0x0069u },
    { "wcw_tag",     "WCW World Tag Team Championship",    "WCW TAG TEAM TITLES",    "wcw", "tag",        true,  "revenge", 0x421u, 0x422u, true,  0u,     0x0096u, "worldtour", 0x006Au },
    { "wcw_us",      "WCW United States Championship",     "WCW U.S. TITLE",         "wcw", "ic",         false, "revenge", 0x417u, 0x418u, true,  0u,     0x0094u, "worldtour", 0x006Eu },
    { "wcw_tv",      "WCW World Television Championship",  "WCW TV TITLE",           "wcw", "european",   false, "revenge", 0x419u, 0x41Au, true,  0u,     0x0098u, "worldtour", 0x006Cu },
    { "wcw_nwo",     "nWo World Heavyweight Championship", "NWO WORLD TITLE",        "wcw", "hardcore",   false, "revenge", 0x41Fu, 0x420u, true,  0u,     0x0097u, "worldtour", 0x0071u },
    { "wcw_cruiser", "WCW Cruiserweight Championship",     "WCW CRUISERWEIGHT",      "wcw", "lightheavy", false, "revenge", 0x41Bu, 0x41Cu, true,  0u,     0x0095u, "worldtour", 0x006Bu },

    // VPW Championships: Virtual Pro Wrestling 2 preferred, Virtual Pro Wrestling 64 per-title fallback.
    { "vpw_triple_crown", "Triple Crown Heavyweight Championship", "TRIPLE CROWN TITLE",   "vpw", "world",      false, "vpw2", 0x1A58u, 0x1A59u, false, 0x006Eu, 0u, "vpw64", 0x001Du },
    { "vpw_world_tag",    "World Tag Team Championship",           "WORLD TAG TITLES",     "vpw", "tag",        true,  "vpw2", 0x1A5Au, 0x1A5Bu, false, 0x006Fu, 0u, "vpw64", 0x001Eu },
    { "vpw_iwgp_heavy",   "IWGP Heavyweight Championship",         "IWGP HEAVYWEIGHT",     "vpw", "ic",         false, "vpw2", 0x1A60u, 0x1A61u, false, 0x0072u, 0u, "vpw64", 0x0022u },
    { "vpw_all_asia_tag", "All Asia Tag Team Championship",        "ALL ASIA TAG TITLES",  "vpw", "european",   true,  "vpw2", 0x1A5Eu, 0x1A5Fu, false, 0x0071u, 0u, "vpw64", 0x0020u },
    { "vpw_openweight",   "Openweight Shoot Championship",         "OPENWEIGHT TITLE",     "vpw", "hardcore",   false, "vpw2", 0x1A64u, 0x1A65u, false, 0x0074u, 0u, "vpw64", 0x0025u },
    { "vpw_world_jr",     "World Jr. Heavyweight Championship",    "WORLD JR. TITLE",      "vpw", "lightheavy", false, "vpw2", 0x1A5Cu, 0x1A5Du, false, 0x0070u, 0u, "vpw64", 0x001Fu },
    { "vpw_iwgp_jr",      "IWGP Jr. Heavyweight Championship",     "IWGP JR. TITLE",       "vpw", "womens",     false, "vpw2", 0x1A62u, 0x1A63u, false, 0x0073u, 0u, "vpw64", 0x0023u },
};

struct Rgba { uint8_t r, g, b, a; };

inline uint16_t rd_be16(const uint8_t* p) {
    return static_cast<uint16_t>((uint16_t(p[0]) << 8) | uint16_t(p[1]));
}

inline void wr_be16(uint8_t* p, uint16_t v) {
    p[0] = static_cast<uint8_t>(v >> 8);
    p[1] = static_cast<uint8_t>(v & 0xFFu);
}

inline Rgba rgba5551_to_rgba(uint16_t v) {
    return {
        static_cast<uint8_t>(((v >> 11) & 31u) * 255u / 31u),
        static_cast<uint8_t>(((v >> 6) & 31u) * 255u / 31u),
        static_cast<uint8_t>(((v >> 1) & 31u) * 255u / 31u),
        static_cast<uint8_t>((v & 1u) ? 255u : 0u),
    };
}

inline uint16_t rgba_to_rgba5551(const Rgba& c) {
    if (c.a < 128u) return 0u;
    const uint16_t r = static_cast<uint16_t>((c.r * 31u + 127u) / 255u);
    const uint16_t g = static_cast<uint16_t>((c.g * 31u + 127u) / 255u);
    const uint16_t b = static_cast<uint16_t>((c.b * 31u + 127u) / 255u);
    return static_cast<uint16_t>((r << 11) | (g << 6) | (b << 1) | 1u);
}

// Decodes an AKI TEX\0 (CI4 or CI8) file into RGBA pixels.
bool decode_tex0(const std::vector<uint8_t>& buf, int& w, int& h, std::vector<Rgba>& out) {
    if (buf.size() < 32u || std::memcmp(buf.data(), "TEX\0", 4) != 0) return false;
    w = static_cast<int>(rd_be16(buf.data() + 4));
    h = static_cast<int>(rd_be16(buf.data() + 6));
    const uint8_t bpp = buf[8];
    const uint8_t fmt = buf[9];
    const int n_pal = static_cast<int>(rd_be16(buf.data() + 10));
    if (w <= 0 || h <= 0 || w > 512 || h > 512 || fmt != 2) return false;
    const size_t pal_off = 16u;
    const size_t px_off = pal_off + static_cast<size_t>(n_pal) * 2u;
    if (px_off > buf.size()) return false;
    std::vector<Rgba> pal(static_cast<size_t>(n_pal));
    for (int i = 0; i < n_pal; ++i) pal[size_t(i)] = rgba5551_to_rgba(rd_be16(buf.data() + pal_off + size_t(i) * 2u));
    out.assign(static_cast<size_t>(w * h), { 0, 0, 0, 0 });
    if (bpp == 4) {
        const size_t need = static_cast<size_t>(w * h) / 2u;
        if (px_off + need > buf.size()) return false;
        for (size_t i = 0; i < need; ++i) {
            const uint8_t b = buf[px_off + i];
            const int hi = (b >> 4) & 0xF;
            const int lo = b & 0xF;
            if (hi < n_pal) out[i * 2u] = pal[size_t(hi)];
            if (lo < n_pal) out[i * 2u + 1u] = pal[size_t(lo)];
        }
        return true;
    }
    if (bpp == 8) {
        const size_t need = static_cast<size_t>(w * h);
        if (px_off + need > buf.size()) return false;
        for (size_t i = 0; i < need; ++i) {
            const int idx = buf[px_off + i];
            if (idx < n_pal) out[i] = pal[size_t(idx)];
        }
        return true;
    }
    return false;
}

// Encodes RGBA pixels into a native WWF No Mercy CI4 TEX\0 file (16 colors, index 0 = transparent).
// Uses crisp deterministic k-means palette quantization so every icon/logo/banner renders cleanly in CI4 hardware paths.
std::vector<uint8_t> encode_ci4_tex0(int w, int h, const std::vector<Rgba>& rgba) {
    // Gather opaque colors (weighted by frequency)
    std::map<uint16_t, int> hist;
    for (const auto& c : rgba) {
        if (c.a >= 128u) hist[rgba_to_rgba5551(c)]++;
    }
    std::vector<std::pair<int, Rgba>> colors;
    colors.reserve(hist.size());
    for (const auto& kv : hist) colors.push_back({ kv.second, rgba5551_to_rgba(kv.first) });
    std::sort(colors.begin(), colors.end(), [](const auto& a, const auto& b) { return a.first > b.first; });

    Rgba pal[16]{};
    pal[0] = { 0, 0, 0, 0 };
    int used = 1;
    if (colors.size() <= 15u) {
        for (const auto& kv : colors) pal[used++] = kv.second;
    } else {
        // Seed 15 centroids via farthest-point sampling from top color
        pal[used++] = colors[0].second;
        while (used < 16) {
            int best_idx = 0;
            int64_t best_score = -1;
            for (size_t i = 0; i < colors.size(); ++i) {
                int64_t min_d = 1LL << 60;
                for (int k = 1; k < used; ++k) {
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
            pal[used++] = colors[size_t(best_idx)].second;
        }
        // 4 Lloyd iterations for smooth color fidelity
        for (int iter = 0; iter < 4; ++iter) {
            double sr[16]{}, sg[16]{}, sb[16]{}, sw[16]{};
            for (const auto& kv : colors) {
                int best_k = 1;
                int best_d = 1 << 30;
                for (int k = 1; k < 16; ++k) {
                    const int dr = int(kv.second.r) - int(pal[k].r);
                    const int dg = int(kv.second.g) - int(pal[k].g);
                    const int db = int(kv.second.b) - int(pal[k].b);
                    const int d = dr * dr + dg * dg + db * db;
                    if (d < best_d) { best_d = d; best_k = k; }
                }
                sr[best_k] += double(kv.second.r) * kv.first;
                sg[best_k] += double(kv.second.g) * kv.first;
                sb[best_k] += double(kv.second.b) * kv.first;
                sw[best_k] += double(kv.first);
            }
            for (int k = 1; k < 16; ++k) {
                if (sw[k] > 0.0) {
                    pal[k].r = static_cast<uint8_t>(std::clamp(int(std::lround(sr[k] / sw[k])), 0, 255));
                    pal[k].g = static_cast<uint8_t>(std::clamp(int(std::lround(sg[k] / sw[k])), 0, 255));
                    pal[k].b = static_cast<uint8_t>(std::clamp(int(std::lround(sb[k] / sw[k])), 0, 255));
                    pal[k].a = 255u;
                }
            }
        }
    }

    const size_t px_bytes = static_cast<size_t>((w * h + 1) / 2);
    std::vector<uint8_t> out(16u + 32u + px_bytes, 0u);
    std::memcpy(out.data(), "TEX\0", 4);
    wr_be16(out.data() + 4, static_cast<uint16_t>(w));
    wr_be16(out.data() + 6, static_cast<uint16_t>(h));
    out[8] = 4u;
    out[9] = 2u;
    wr_be16(out.data() + 10, 16u);
    for (int k = 0; k < 16; ++k) {
        wr_be16(out.data() + 16u + size_t(k) * 2u, (k == 0) ? 0u : rgba_to_rgba5551(pal[k]));
    }
    auto match_pal = [&](const Rgba& c) -> uint8_t {
        if (c.a < 128u) return 0u;
        int best_k = 1;
        int best_d = 1 << 30;
        for (int k = 1; k < used; ++k) {
            const int dr = int(c.r) - int(pal[k].r);
            const int dg = int(c.g) - int(pal[k].g);
            const int db = int(c.b) - int(pal[k].b);
            const int d = dr * dr + dg * dg + db * db;
            if (d < best_d) { best_d = d; best_k = k; }
        }
        return static_cast<uint8_t>(best_k);
    };
    uint8_t* dst = out.data() + 48u;
    for (int i = 0; i < w * h; i += 2) {
        const uint8_t hi = match_pal(rgba[size_t(i)]);
        const uint8_t lo = (i + 1 < w * h) ? match_pal(rgba[size_t(i + 1)]) : 0u;
        dst[i / 2] = static_cast<uint8_t>((hi << 4) | lo);
    }
    return out;
}

// Builds a full symmetric 128x32 RGBA championship belt image from a 64x32 half-belt (center plate on left).
std::vector<Rgba> mirror_half_belt_to_128x32(const std::vector<Rgba>& half_left_center) {
    std::vector<Rgba> full(128u * 32u, { 0, 0, 0, 0 });
    for (int y = 0; y < 32; ++y) {
        for (int x = 0; x < 64; ++x) {
            const Rgba c = half_left_center[size_t(y * 64 + x)];
            full[size_t(y * 128 + (64 + x))] = c;
            full[size_t(y * 128 + (63 - x))] = c;
        }
    }
    return full;
}

// Centers a square (e.g. 64x64) fallback emblem icon cleanly inside a 128x32 canvas.
std::vector<Rgba> fit_emblem_to_128x32(int sw, int sh, const std::vector<Rgba>& src) {
    std::vector<Rgba> out(128u * 32u, { 0, 0, 0, 0 });
    const int tw = std::min(128, (sw * 32 + sh / 2) / std::max(1, sh));
    const int ox = (128 - tw) / 2;
    for (int y = 0; y < 32; ++y) {
        const int sy = (y * sh) / 32;
        for (int x = 0; x < tw; ++x) {
            const int sx = (x * sw) / std::max(1, tw);
            out[size_t(y * 128 + ox + x)] = src[size_t(sy * sw + sx)];
        }
    }
    return out;
}

bool read_bytes_file(const fs::path& p, std::vector<uint8_t>& out) {
    std::ifstream in(p, std::ios::binary | std::ios::ate);
    if (!in) return false;
    const auto sz = in.tellg();
    if (sz <= 0) return false;
    out.resize(static_cast<size_t>(sz));
    in.seekg(0);
    return static_cast<bool>(in.read(reinterpret_cast<char*>(out.data()), sz));
}

bool write_bytes_file(const fs::path& p, const std::vector<uint8_t>& data) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    return out.good();
}

struct BeltsState {
    std::mutex mu;
    bool loaded = false;
    std::vector<ImportedBeltInfo> belts;
    std::map<uint32_t, std::vector<uint8_t>> vfiles;

    // Active match / cutscene championship context
    std::string active_promo = "wwf";
    std::string active_belt_id;
    std::string active_name;
    std::string active_short;
    uint16_t active_waist_pal = 0;
    uint16_t active_waist_tex = 0;
    uint16_t active_icon_file = 0;
    uint16_t active_banner_file = 0;
    uint16_t active_logo_file = 0;

    // Screen 12 (BELT) scrollable window state
    std::vector<TitlePageEntry> title_page_entries;
    int title_page_scroll = 0;
};

BeltsState& st() {
    static BeltsState s;
    return s;
}

uint32_t detect_rom_mask(ri::Roms& R) {
    uint32_t m = 0;
    if (R.rom("revenge"))   m |= 1u;
    if (R.rom("worldtour")) m |= 2u;
    if (R.rom("vpw2"))      m |= 4u;
    if (R.rom("vpw64"))     m |= 8u;
    if (R.rom("wm2000"))    m |= 16u;
    return m;
}

void extract_all_from_roms(const fs::path& belts_dir, ri::Roms& R, uint32_t rom_mask) {
    std::error_code ec;
    fs::create_directories(belts_dir, ec);

    std::map<std::string, std::unique_ptr<ri::RomFiles>> rf;
    for (const char* g : { "revenge", "worldtour", "vpw2", "vpw64" }) {
        if (auto bytes = R.rom(g)) {
            if (const ri::GameInfo* gi = ri::game_info(g)) {
                rf[g] = std::make_unique<ri::RomFiles>(bytes, *gi);
            }
        }
    }

    auto get_file = [&](const std::string& g, uint32_t fid) -> const ri::Bytes* {
        auto it = rf.find(g);
        if (it == rf.end() || !it->second || fid == 0u) return nullptr;
        return it->second->get(fid);
    };

    // Extract promotion emblem logos (CI4 TEX\0) for Task 4 overlays
    auto extract_logo = [&](const char* fname, const char* g1, uint32_t f1, const char* g2, uint32_t f2) -> bool {
        const ri::Bytes* src = get_file(g1, f1);
        if (!src && g2) src = get_file(g2, f2);
        if (!src) return false;
        int w = 0, h = 0;
        std::vector<Rgba> rgba;
        if (!decode_tex0(*src, w, h, rgba)) return false;
        // Scale 128x128 down to crisp 64x64 CI4 TEX\0 so Sequence 44 / VS cards stay fast & sharp
        if (w > 96 || h > 96) {
            const int nw = w / 2, nh = h / 2;
            std::vector<Rgba> ds(static_cast<size_t>(nw * nh));
            for (int y = 0; y < nh; ++y) {
                for (int x = 0; x < nw; ++x) {
                    ds[size_t(y * nw + x)] = rgba[size_t((y * 2) * w + (x * 2))];
                }
            }
            w = nw; h = nh; rgba = std::move(ds);
        }
        return write_bytes_file(belts_dir / fname, encode_ci4_tex0(w, h, rgba));
    };

    const bool has_wcw_logo = extract_logo("logo_wcw.tex", "vpw64", 0x002Eu, "worldtour", 0x0070u);
    const bool has_nwo_logo = extract_logo("logo_nwo.tex", "vpw64", 0x0030u, "worldtour", 0x0071u);
    const bool has_vpw_logo = extract_logo("logo_vpw.tex", "vpw64", 0x002Fu, "vpw2", 0x0022u);

    json manifest = json::object();
    manifest["version"] = kManifestVersion;
    manifest["roms_mask"] = rom_mask;
    manifest["has_logo_wcw"] = has_wcw_logo;
    manifest["has_logo_nwo"] = has_nwo_logo;
    manifest["has_logo_vpw"] = has_vpw_logo;
    manifest["wm2000_duplicates_skipped"] = (rom_mask & 16u) ? 5 : 0;
    json arr = json::array();

    for (const auto& sp : kSpecs) {
        std::string used_source;
        bool has_waist = false;
        bool has_icon = false;
        bool has_banner = false;

        // Try primary ROM first (Revenge for WCW, VPW2 for VPW)
        const ri::Bytes* wp = get_file(sp.prim_game, sp.prim_waist_pal);
        const ri::Bytes* wt = get_file(sp.prim_game, sp.prim_waist_tex);
        if (wp && wt && wp->size() == 512u && wt->size() == 2056u) {
            used_source = sp.prim_game;
            ri::Bytes norm_tex = *wt;
            // Normalize header to match No Mercy's 64x32 CI8 waist belt texture header and left-center UV orientation.
            if (sp.prim_flip_waist_x) {
                for (int y = 0; y < 32; ++y) {
                    uint8_t* row = norm_tex.data() + 8u + static_cast<size_t>(y) * 64u;
                    std::reverse(row, row + 64u);
                }
            }
            if (write_bytes_file(belts_dir / (std::string(sp.id) + "_pal.bin"), *wp) &&
                write_bytes_file(belts_dir / (std::string(sp.id) + "_tex.bin"), norm_tex)) {
                has_waist = true;
            }
            // Build full 128x32 symmetric belt icon (preferring dedicated half-belt TEX\0 if present, else waist CI8!)
            std::vector<Rgba> half_rgba;
            if (sp.prim_icon_tex0 != 0u) {
                if (const ri::Bytes* ic = get_file(sp.prim_game, sp.prim_icon_tex0)) {
                    int iw = 0, ih = 0;
                    if (decode_tex0(*ic, iw, ih, half_rgba) && iw == 64 && ih == 32) {
                        // VPW2 0x006E..0x0075 have center plate on right (mirror left/right first!)
                        for (int y = 0; y < 32; ++y) {
                            std::reverse(half_rgba.begin() + y * 64, half_rgba.begin() + (y + 1) * 64);
                        }
                    } else {
                        half_rgba.clear();
                    }
                }
            }
            if (half_rgba.empty()) {
                half_rgba.resize(64u * 32u);
                for (int i = 0; i < 64 * 32; ++i) {
                    const uint8_t idx = norm_tex[8u + size_t(i)];
                    half_rgba[size_t(i)] = rgba5551_to_rgba(rd_be16(wp->data() + size_t(idx) * 2u));
                }
            }
            const auto full_icon = mirror_half_belt_to_128x32(half_rgba);
            if (write_bytes_file(belts_dir / (std::string(sp.id) + "_icon.tex"), encode_ci4_tex0(128, 32, full_icon))) {
                has_icon = true;
            }
            // Extract authentic Revenge title banner TEX\0 when available
            if (sp.prim_banner_tex0 != 0u) {
                if (const ri::Bytes* bn = get_file(sp.prim_game, sp.prim_banner_tex0)) {
                    int bw = 0, bh = 0;
                    std::vector<Rgba> brgba;
                    if (decode_tex0(*bn, bw, bh, brgba)) {
                        if (write_bytes_file(belts_dir / (std::string(sp.id) + "_banner.tex"), encode_ci4_tex0(bw, bh, brgba))) {
                            has_banner = true;
                        }
                    }
                }
            }
        } else if (sp.fb_game && sp.fb_icon_tex0 != 0u) {
            // Per-title fallback (World Tour for WCW, VPW64 for VPW) when primary ROM isn't present
            if (const ri::Bytes* fb = get_file(sp.fb_game, sp.fb_icon_tex0)) {
                int fw = 0, fh = 0;
                std::vector<Rgba> frgba;
                if (decode_tex0(*fb, fw, fh, frgba)) {
                    used_source = sp.fb_game;
                    const auto fitted = fit_emblem_to_128x32(fw, fh, frgba);
                    if (write_bytes_file(belts_dir / (std::string(sp.id) + "_icon.tex"), encode_ci4_tex0(128, 32, fitted))) {
                        has_icon = true;
                    }
                }
            }
        }

        if (!used_source.empty()) {
            arr.push_back(json{
                { "id", sp.id },
                { "name", sp.name },
                { "short_name", sp.short_name },
                { "promotion", sp.promotion },
                { "source_game", used_source },
                { "career_slot", sp.career_slot },
                { "is_tag", sp.is_tag },
                { "has_waist", has_waist },
                { "has_icon", has_icon },
                { "has_banner", has_banner },
            });
        }
    }

    manifest["belts"] = arr;
    std::ofstream mf(belts_dir / "manifest.json", std::ios::binary | std::ios::trunc);
    if (mf) mf << manifest.dump(2) << "\n";
    std::fprintf(stderr, "[belts] extracted %zu AKI championships (roms_mask=0x%X, logos wcw=%d nwo=%d vpw=%d, wm2000_dups_skipped=%d)\n",
                 arr.size(), rom_mask, int(has_wcw_logo), int(has_nwo_logo), int(has_vpw_logo), (rom_mask & 16u) ? 5 : 0);
}

void write_rdram_str(uint32_t addr, size_t cap, const std::string& text) {
    const size_t n = std::min(text.size(), cap - 1u);
    for (size_t i = 0; i < n; ++i) nm::ref<u8>(addr + static_cast<u32>(i)) = static_cast<u8>(text[i]);
    nm::ref<u8>(addr + static_cast<u32>(n)) = 0u;
}

} // namespace

void belts_ensure_loaded() {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    if (s.loaded) return;
    s.loaded = true;

    const fs::path belts_dir = arcade::program_folder() / "content" / "belts";
    const fs::path mf_path = belts_dir / "manifest.json";

    uint32_t rom_mask = 0;
    bool need_extract = true;
    json mf;
    {
        std::ifstream in(mf_path, std::ios::binary);
        if (in) {
            mf = json::parse(in, nullptr, false);
            if (mf.is_object() && mf.value("version", 0) == kManifestVersion && mf.contains("belts")) {
                need_extract = false;
            }
        }
    }

    // Check ROMs if manifest missing/stale (or to pick up newly added ROMs)
    const fs::path roms_dir = arcade::program_folder() / "roms";
    std::error_code ec;
    if (need_extract && fs::is_directory(roms_dir, ec)) {
        try {
            ri::Roms R(roms_dir);
            rom_mask = detect_rom_mask(R);
            if (rom_mask != 0u) {
                extract_all_from_roms(belts_dir, R, rom_mask);
                std::ifstream in(mf_path, std::ios::binary);
                if (in) mf = json::parse(in, nullptr, false);
            }
        } catch (const std::exception& ex) {
            std::fprintf(stderr, "[belts] ROM extraction skipped: %s\n", ex.what());
        }
    }

    if (!mf.is_object() || !mf.contains("belts") || !mf["belts"].is_array()) return;

    auto load_vfile = [&](uint32_t fid, const fs::path& p) -> uint16_t {
        std::vector<uint8_t> bytes;
        if (!read_bytes_file(p, bytes)) return 0u;
        s.vfiles[fid] = std::move(bytes);
        return static_cast<uint16_t>(fid);
    };

    load_vfile(kLogoWcwFile, belts_dir / "logo_wcw.tex");
    load_vfile(kLogoNwoFile, belts_dir / "logo_nwo.tex");
    load_vfile(kLogoVpwFile, belts_dir / "logo_vpw.tex");

    uint32_t next_fid = kBeltFileBase;
    for (const auto& jb : mf["belts"]) {
        if (!jb.is_object()) continue;
        ImportedBeltInfo info;
        info.id = jb.value("id", "");
        info.name = jb.value("name", "");
        info.short_name = jb.value("short_name", "");
        info.promotion = jb.value("promotion", "");
        info.source_game = jb.value("source_game", "");
        info.career_slot = jb.value("career_slot", "");
        info.is_tag = jb.value("is_tag", false);
        if (info.id.empty()) continue;

        if (jb.value("has_waist", false) && next_fid + 1u < kRowLabelFileBase) {
            const uint16_t p_id = load_vfile(next_fid, belts_dir / (info.id + "_pal.bin"));
            const uint16_t t_id = load_vfile(next_fid + 1u, belts_dir / (info.id + "_tex.bin"));
            if (p_id && t_id) {
                info.waist_pal_file = p_id;
                info.waist_tex_file = t_id;
                next_fid += 2u;
            }
        }
        if (jb.value("has_icon", false) && next_fid < kRowLabelFileBase) {
            const uint16_t ic_id = load_vfile(next_fid, belts_dir / (info.id + "_icon.tex"));
            if (ic_id) {
                info.icon_file = ic_id;
                next_fid += 1u;
            }
        }
        if (jb.value("has_banner", false) && next_fid < kRowLabelFileBase) {
            const uint16_t bn_id = load_vfile(next_fid, belts_dir / (info.id + "_banner.tex"));
            if (bn_id) {
                info.banner_file = bn_id;
                next_fid += 1u;
            }
        }
        s.belts.push_back(std::move(info));
    }
    std::fprintf(stderr, "[belts] loaded %zu imported AKI championships (%zu virtual belt textures)\n",
                 s.belts.size(), s.vfiles.size());
}

const std::vector<ImportedBeltInfo>& belts_imported_list() {
    belts_ensure_loaded();
    return st().belts;
}

namespace {

bool pick_first_installed_singles(const std::initializer_list<const char*>& candidates, std::string& out_sid) {
    for (const char* sid : candidates) {
        if (sid && *sid && arcade_wrestlers_id_for_sid(sid) != 0u) {
            out_sid = sid;
            return true;
        }
    }
    return false;
}

bool pick_first_installed_tag(const std::initializer_list<std::pair<const char*, const char*>>& candidates,
                              std::string& out_a, std::string& out_b) {
    for (const auto& pr : candidates) {
        if (pr.first && pr.second &&
            arcade_wrestlers_id_for_sid(pr.first) != 0u &&
            arcade_wrestlers_id_for_sid(pr.second) != 0u) {
            out_a = pr.first;
            out_b = pr.second;
            return true;
        }
    }
    return false;
}

bool seed_default_champion_for_belt(const ImportedBeltInfo& b, nm::save::TitleLineage& tl) {
    if (!tl.reigns.empty()) return false;
    std::string h, p;
    bool found = false;
    if (b.id == "wcw_world") {
        found = pick_first_installed_singles({ "goldberg", "sting", "hollywood_hogan", "diamond_dallas_page", "hulk_hogan_wt", "sting_wt", "ric_flair_wt" }, h);
    } else if (b.id == "wcw_tag") {
        found = pick_first_installed_tag({ { "scott_hall", "kevin_nash" }, { "rick_steiner", "scott_steiner" }, { "booker_t", "stevie_ray" }, { "scott_hall_wt", "kevin_nash_wt" }, { "rick_steiner_wt", "scott_steiner_wt" } }, h, p);
    } else if (b.id == "wcw_us") {
        found = pick_first_installed_singles({ "bret_hart", "diamond_dallas_page", "lex_luger", "mr_perfect", "diamond_dallas_page_wt", "lex_luger_wt" }, h);
    } else if (b.id == "wcw_tv") {
        found = pick_first_installed_singles({ "booker_t", "fit_finley", "chris_benoit", "chris_jericho", "steven_regal_wt", "chris_benoit_wt" }, h);
    } else if (b.id == "wcw_nwo") {
        found = pick_first_installed_singles({ "hollywood_hogan", "kevin_nash", "randy_savage", "the_giant", "hulk_hogan_wt", "randy_savage_wt" }, h);
    } else if (b.id == "wcw_cruiser") {
        found = pick_first_installed_singles({ "chris_jericho", "rey_mysterio", "juventud_guerrera", "dean_malenko", "eddy_guerrero", "ultimo_dragon", "kidman", "rey_mysterio_jr_wt", "dean_malenko_wt" }, h);
    } else if (b.id == "vpw_triple_crown") {
        found = pick_first_installed_singles({ "mitsuharu_misawa_vpw2", "toshiaki_kawada_vpw2", "kenta_kobashi_vpw2", "vader_vpw2", "stan_hansen_vpw2", "mitsuharu_misawa_vpw64", "kenta_kobashi_vpw64" }, h);
    } else if (b.id == "vpw_world_tag") {
        found = pick_first_installed_tag({ { "kenta_kobashi_vpw2", "jun_akiyama_vpw2" }, { "toshiaki_kawada_vpw2", "akira_taue_vpw2" }, { "stan_hansen_vpw2", "vader_vpw2" }, { "kenta_kobashi_vpw64", "jun_akiyama_vpw64" } }, h, p);
    } else if (b.id == "vpw_iwgp_heavy") {
        found = pick_first_installed_singles({ "keiji_mutoh_vpw2", "shinya_hashimoto_vpw2", "kensuke_sasaki_vpw2", "masahiro_chono_vpw2", "scott_norton_vpw2", "keiji_mutoh_vpw64", "shinya_hashimoto_vpw64" }, h);
    } else if (b.id == "vpw_all_asia_tag") {
        found = pick_first_installed_tag({ { "takao_omori_vpw2", "yoshihiro_takayama_vpw2" }, { "hayabusa_vpw2", "jinsei_shinzaki_vpw2" }, { "johnny_ace_vpw2", "mike_barton_vpw2" }, { "hayabusa_vpw64", "jinsei_shinzaki_vpw64" } }, h, p);
    } else if (b.id == "vpw_openweight") {
        found = pick_first_installed_singles({ "kazushi_sakuraba_vpw2", "nobuhiko_takada_vpw2", "bas_rutten_vpw2", "akira_maeda_vpw2", "masakatsu_funaki_vpw2", "nobuhiko_takada_vpw64", "bas_rutten_vpw64" }, h);
    } else if (b.id == "vpw_world_jr") {
        found = pick_first_installed_singles({ "yoshinari_ogawa_vpw2", "ultimo_dragon_vpw2", "the_great_sasuke_vpw2", "maunakea_mossman_vpw2", "ultimo_dragon_vpw64", "masanobu_fuchi_vpw64" }, h);
    } else if (b.id == "vpw_iwgp_jr") {
        found = pick_first_installed_singles({ "jushin_thunder_liger_vpw2", "koji_kanemoto_vpw2", "shinjiro_otani_vpw2", "kendo_kashin_vpw2", "el_samurai_vpw2", "jushin_thunder_liger_vpw64", "koji_kanemoto_vpw64" }, h);
    }
    if (!found) return false;
    nm::save::TitleReign r;
    r.holder_id = h;
    r.partner_id = p;
    r.holder_costume = 0;
    r.partner_costume = 0;
    r.defenses = 0;
    r.days = 0;
    r.active = true;
    tl.reigns.push_back(std::move(r));
    return true;
}

std::string menu_row_display_label(const ImportedBeltInfo& b) {
    if (b.id == "wcw_world")        return "WCW World";
    if (b.id == "wcw_tag")          return "WCW Tag Team";
    if (b.id == "wcw_us")           return "WCW U.S.";
    if (b.id == "wcw_tv")           return "WCW Television";
    if (b.id == "wcw_nwo")          return "nWo World";
    if (b.id == "wcw_cruiser")      return "WCW Cruiser";
    if (b.id == "vpw_triple_crown") return "Triple Crown";
    if (b.id == "vpw_world_tag")    return "VPW World Tag";
    if (b.id == "vpw_iwgp_heavy")   return "IWGP Heavy";
    if (b.id == "vpw_all_asia_tag") return "All Asia Tag";
    if (b.id == "vpw_openweight")   return "Openweight";
    if (b.id == "vpw_world_jr")     return "World Jr.";
    if (b.id == "vpw_iwgp_jr")      return "IWGP Jr.";
    return !b.short_name.empty() ? b.short_name : b.name;
}

} // namespace

void belts_sync_to_save_store() {
    belts_ensure_loaded();
    const auto& imported = st().belts;
    if (imported.empty()) return;
    auto& store = save_store();
    bool changed = false;
    for (const auto& b : imported) {
        nm::save::TitleLineage* tl = store.find_title(b.id);
        if (!tl) {
            nm::save::TitleLineage created;
            created.id = b.id;
            created.name = b.name;
            created.is_tag = b.is_tag;
            created.stock_index = -1;
            store.titles.push_back(std::move(created));
            tl = &store.titles.back();
            changed = true;
        }
        if (seed_default_champion_for_belt(b, *tl)) {
            changed = true;
        }
    }
    if (changed) save_store_flush();
}

bool belts_is_imported_index(int32_t title_idx) {
    if (title_idx < kImportedBeltBase) return false;
    belts_ensure_loaded();
    const size_t idx = static_cast<size_t>(title_idx - kImportedBeltBase);
    return idx < st().belts.size();
}

const ImportedBeltInfo* belts_imported_at(int32_t title_idx) {
    if (title_idx < kImportedBeltBase) return nullptr;
    belts_ensure_loaded();
    const size_t idx = static_cast<size_t>(title_idx - kImportedBeltBase);
    if (idx >= st().belts.size()) return nullptr;
    return &st().belts[idx];
}

int32_t belts_index_for_id(const std::string& id) {
    if (id.empty()) return -1;
    if (id == "world")      return 0;
    if (id == "tag")        return 1;
    if (id == "ic")         return 2;
    if (id == "european")   return 3;
    if (id == "hardcore")   return 4;
    if (id == "lightheavy") return 5;
    if (id == "womens")     return 6;
    belts_ensure_loaded();
    const auto& bs = st().belts;
    for (size_t i = 0; i < bs.size(); ++i) {
        if (bs[i].id == id) return kImportedBeltBase + static_cast<int32_t>(i);
    }
    return -1;
}

bool belts_index_is_tag(int32_t title_idx) {
    if (title_idx == 1) return true;
    if (const ImportedBeltInfo* b = belts_imported_at(title_idx)) return b->is_tag;
    return false;
}

uint16_t belts_icon_file_for_index(int32_t title_idx) {
    if (const ImportedBeltInfo* b = belts_imported_at(title_idx)) {
        if (b->icon_file != 0u) return b->icon_file;
        return belts_icon_file_for_scaffold(b->promotion, b->career_slot);
    }
    if (title_idx >= 0 && title_idx < 7) {
        return nm::ref<u16>(nm::addr::belt_picture_ids + static_cast<u32>(title_idx * 2));
    }
    return 0x461Fu;
}

uint16_t belts_row_label_file_for_index(int32_t title_idx) {
    if (!belts_is_imported_index(title_idx)) return 0u;
    const size_t idx = static_cast<size_t>(title_idx - kImportedBeltBase);
    const uint32_t fid = kRowLabelFileBase + static_cast<uint32_t>(idx);
    if (fid >= kLogoWcwFile) return 0u;
    auto& s = st();
    std::string lbl;
    {
        std::lock_guard<std::mutex> lk(s.mu);
        auto it = s.vfiles.find(fid);
        if (it != s.vfiles.end() && !it->second.empty()) return static_cast<uint16_t>(fid);
        if (idx >= s.belts.size()) return 0u;
        lbl = menu_row_display_label(s.belts[idx]);
    }
    std::vector<uint8_t> buf(2096u, 0u);
    if (native::logic_label_text_render_host(buf.data(), lbl.c_str())) {
        std::lock_guard<std::mutex> lk(s.mu);
        s.vfiles[fid] = std::move(buf);
        return static_cast<uint16_t>(fid);
    }
    return 0u;
}

bool belts_get_holder(int32_t title_idx,
                      uint16_t& out_holder_id, uint8_t& out_holder_costume,
                      uint16_t& out_partner_id, uint8_t& out_partner_costume) {
    out_holder_id = 0u;
    out_holder_costume = 0u;
    out_partner_id = 0u;
    out_partner_costume = 0u;
    if (title_idx >= 0 && title_idx < 7) {
        const u32 rec = nm::addr::title_records + static_cast<u32>(title_idx * 0x34);
        const auto tv = nm::view::TitleRecordView(rec);
        out_holder_id = static_cast<uint16_t>(native::roster_ord_to_id(static_cast<s32>(tv.holder())) & 0xFFFF);
        out_holder_costume = static_cast<uint8_t>(tv.holder_costume());
        if (title_idx == 1) {
            out_partner_id = static_cast<uint16_t>(native::roster_ord_to_id(static_cast<s32>(tv.partner())) & 0xFFFF);
            out_partner_costume = static_cast<uint8_t>(tv.partner_costume());
        }
        return out_holder_id != 0u;
    }
    const ImportedBeltInfo* b = belts_imported_at(title_idx);
    if (!b) return false;
    auto& store = save_store();
    nm::save::TitleLineage* tl = store.find_title(b->id);
    if (!tl || tl->reigns.empty()) {
        belts_sync_to_save_store();
        tl = store.find_title(b->id);
    }
    if (!tl || tl->reigns.empty() || !tl->reigns[0].active) return false;
    const auto& r = tl->reigns[0];
    out_holder_id = arcade_wrestlers_id_for_sid(r.holder_id);
    out_holder_costume = static_cast<uint8_t>(r.holder_costume & 3);
    if (b->is_tag && !r.partner_id.empty()) {
        out_partner_id = arcade_wrestlers_id_for_sid(r.partner_id);
        out_partner_costume = static_cast<uint8_t>(r.partner_costume & 3);
    }
    return out_holder_id != 0u;
}

void belts_sync_active_from_title_index(int32_t title_idx) {
    if (const ImportedBeltInfo* b = belts_imported_at(title_idx)) {
        belts_set_active_match_title(b->promotion, b->id);
    } else {
        belts_clear_active_match_title();
    }
}

void belts_record_match_outcome(int32_t title_idx,
                                uint16_t champion_wid, int champion_costume,
                                uint16_t partner_wid, int partner_costume) {
    const ImportedBeltInfo* b = belts_imported_at(title_idx);
    if (!b || champion_wid == 0u) return;
    belts_sync_to_save_store();
    auto& store = save_store();
    nm::save::TitleLineage* tl = store.find_title(b->id);
    if (!tl) return;
    const std::string h_sid = arcade_wrestlers_sid_for_id(champion_wid);
    const std::string p_sid = (b->is_tag && partner_wid != 0u) ? arcade_wrestlers_sid_for_id(partner_wid) : std::string();
    if (h_sid.empty()) return;
    const int hc = champion_costume & 3;
    const int pc = partner_costume & 3;
    if (!tl->reigns.empty() && tl->reigns[0].active) {
        auto& cur = tl->reigns[0];
        const bool same_single = !b->is_tag && cur.holder_id == h_sid;
        const bool same_tag = b->is_tag &&
            ((cur.holder_id == h_sid && cur.partner_id == p_sid) ||
             (cur.holder_id == p_sid && cur.partner_id == h_sid));
        if (same_single || same_tag) {
            cur.defenses += 1;
            cur.holder_costume = hc;
            if (b->is_tag) cur.partner_costume = pc;
            save_store_flush();
            return;
        }
        cur.active = false;
    }
    nm::save::TitleReign nr;
    nr.holder_id = h_sid;
    nr.partner_id = p_sid;
    nr.holder_costume = hc;
    nr.partner_costume = pc;
    nr.defenses = 0;
    nr.days = 0;
    nr.active = true;
    tl->reigns.insert(tl->reigns.begin(), std::move(nr));
    save_store_flush();
}

void belts_title_page_set_entries(std::vector<TitlePageEntry> entries, int initial_scroll) {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    s.title_page_entries = std::move(entries);
    const int max_scroll = std::max(0, static_cast<int>(s.title_page_entries.size()) - 8);
    s.title_page_scroll = std::clamp(initial_scroll, 0, max_scroll);
}

int belts_title_page_scroll() {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    return s.title_page_scroll;
}

int belts_title_page_count() {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    return static_cast<int>(s.title_page_entries.size());
}

bool belts_title_page_apply_window(uint32_t rows_base, int scroll) {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    if (s.title_page_entries.empty()) return false;
    const int total = static_cast<int>(s.title_page_entries.size());
    const int max_scroll = std::max(0, total - 8);
    s.title_page_scroll = std::clamp(scroll, 0, max_scroll);
    uint32_t row_ptr = rows_base;
    int shown = 0;
    for (int i = 0; i < 8; ++i, row_ptr += 0x88u) {
        const int ei = s.title_page_scroll + i;
        if (ei < total) {
            const auto& e = s.title_page_entries[static_cast<size_t>(ei)];
            u16 flags = static_cast<u16>(nm::view::MenuRowView(row_ptr).flags() & 0xFFF0u);
            if (e.locked) flags = static_cast<u16>(flags | 8u);
            nm::view::MenuRowView(row_ptr).flags() = flags;
            nm::view::MenuRowView(row_ptr).label() = e.label;
            nm::view::MenuRowView(row_ptr).style() = P<void>(static_cast<s32>(e.style_addr));
            shown++;
        } else {
            u16 flags = nm::view::MenuRowView(row_ptr).flags();
            nm::view::MenuRowView(row_ptr).label() = static_cast<u16>(0xFFFFu);
            nm::view::MenuRowView(row_ptr).flags() = static_cast<u16>(flags | 1u);
        }
    }
    return shown > 0;
}

bool belts_title_page_try_scroll(int direction_bits, int& inout_cursor, uint32_t rows_base) {
    auto& s = st();
    std::unique_lock<std::mutex> lk(s.mu);
    const int total = static_cast<int>(s.title_page_entries.size());
    if (total <= 8) return false;
    const int max_scroll = total - 8;
    const bool go_up = (direction_bits & 0x800) != 0;
    const bool go_down = (direction_bits & 0x400) != 0;
    if (!go_up && !go_down) return false;
    int new_scroll = s.title_page_scroll;
    int new_cursor = inout_cursor;
    if (go_up && inout_cursor <= 0) {
        if (s.title_page_scroll > 0) {
            new_scroll = s.title_page_scroll - 1;
            new_cursor = 0;
        } else {
            new_scroll = max_scroll;
            new_cursor = 7;
        }
    } else if (go_down && inout_cursor >= 7) {
        if (s.title_page_scroll < max_scroll) {
            new_scroll = s.title_page_scroll + 1;
            new_cursor = 7;
        } else {
            new_scroll = 0;
            new_cursor = 0;
        }
    } else {
        return false;
    }
    lk.unlock();
    belts_title_page_apply_window(rows_base, new_scroll);
    inout_cursor = new_cursor;
    return true;
}

bool belts_virtual_file(uint32_t file_id, const uint8_t*& out_ptr, uint32_t& out_size) {
    if (file_id < nm::vfile::kBeltBegin || file_id >= nm::vfile::kBeltEnd) return false;
    belts_ensure_loaded();
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    auto it = s.vfiles.find(file_id);
    if (it == s.vfiles.end() || it->second.empty()) return false;
    out_ptr = it->second.data();
    out_size = static_cast<uint32_t>(it->second.size());
    return true;
}

int32_t belts_stock_slot_for_id(const std::string& slot_or_id) {
    if (slot_or_id == "world")      return 0;
    if (slot_or_id == "tag")        return 1;
    if (slot_or_id == "ic")         return 2;
    if (slot_or_id == "european")   return 3;
    if (slot_or_id == "hardcore")   return 4;
    if (slot_or_id == "lightheavy") return 5;
    if (slot_or_id == "womens")     return 6;
    belts_ensure_loaded();
    for (const auto& b : st().belts) {
        if (b.id == slot_or_id) return belts_stock_slot_for_id(b.career_slot);
    }
    return -1;
}

void belts_set_active_match_title(const std::string& scaffold_or_promo, const std::string& slot_or_belt_id) {
    belts_ensure_loaded();
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    const std::string promo = (scaffold_or_promo == "wcw" || scaffold_or_promo == "revenge") ? "wcw"
                            : ((scaffold_or_promo == "vpw" || scaffold_or_promo == "vpw2") ? "vpw" : "wwf");
    s.active_promo = promo;
    s.active_belt_id.clear();
    s.active_name.clear();
    s.active_short.clear();
    s.active_waist_pal = 0;
    s.active_waist_tex = 0;
    s.active_icon_file = 0;
    s.active_banner_file = 0;
    s.active_logo_file = 0;

    if (promo == "wwf" || slot_or_belt_id.empty()) return;

    const ImportedBeltInfo* match = nullptr;
    for (const auto& b : s.belts) {
        if (b.id == slot_or_belt_id) { match = &b; break; }
    }
    if (!match) {
        for (const auto& b : s.belts) {
            if (b.promotion == promo && b.career_slot == slot_or_belt_id) { match = &b; break; }
        }
    }
    if (!match) {
        for (const auto& b : s.belts) {
            if (b.promotion == promo) { match = &b; break; }
        }
    }
    if (match) {
        s.active_belt_id = match->id;
        s.active_name = match->name;
        s.active_short = match->short_name;
        s.active_waist_pal = match->waist_pal_file;
        s.active_waist_tex = match->waist_tex_file;
        s.active_icon_file = match->icon_file;
        s.active_banner_file = match->banner_file;
        if (match->id == "wcw_nwo" && s.vfiles.count(kLogoNwoFile)) s.active_logo_file = static_cast<uint16_t>(kLogoNwoFile);
        else if (promo == "wcw" && s.vfiles.count(kLogoWcwFile)) s.active_logo_file = static_cast<uint16_t>(kLogoWcwFile);
        else if (promo == "vpw" && s.vfiles.count(kLogoVpwFile)) s.active_logo_file = static_cast<uint16_t>(kLogoVpwFile);
    } else {
        s.active_name = (promo == "wcw") ? "WCW CHAMPIONSHIP" : "VPW CHAMPIONSHIP";
        s.active_short = s.active_name;
    }
}

void belts_clear_active_match_title() {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    s.active_promo = "wwf";
    s.active_belt_id.clear();
    s.active_name.clear();
    s.active_short.clear();
    s.active_waist_pal = 0;
    s.active_waist_tex = 0;
    s.active_icon_file = 0;
    s.active_banner_file = 0;
    s.active_logo_file = 0;
}

bool belts_active_is_non_wwf() {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    return s.active_promo == "wcw" || s.active_promo == "vpw";
}

std::string belts_active_promotion() {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    return s.active_promo;
}

std::string belts_active_display_name() {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    return s.active_name;
}

std::string belts_active_short_name() {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    return !s.active_short.empty() ? s.active_short : s.active_name;
}

int32_t belts_active_title_rdram(bool short_form) {
    std::string txt;
    {
        auto& s = st();
        std::lock_guard<std::mutex> lk(s.mu);
        txt = short_form && !s.active_short.empty() ? s.active_short : s.active_name;
    }
    if (txt.empty()) txt = "CHAMPIONSHIP MATCH";
    // Uppercase for authentic broadcast title cards
    for (char& ch : txt) {
        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
    }
    write_rdram_str(kActiveTitleRdram, 96u, txt);
    return static_cast<int32_t>(kActiveTitleRdram);
}

int32_t belts_active_subtitle_rdram() {
    std::string sub;
    {
        auto& s = st();
        std::lock_guard<std::mutex> lk(s.mu);
        if (s.active_promo == "wcw") sub = "WCW CHAMPIONSHIP MATCH";
        else if (s.active_promo == "vpw") sub = "VPW CHAMPIONSHIP MATCH";
        else sub = "CHAMPIONSHIP MATCH";
    }
    write_rdram_str(kActiveSubtitleRdram, 64u, sub);
    return static_cast<int32_t>(kActiveSubtitleRdram);
}

uint16_t belts_active_icon_file_id() {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    return s.active_icon_file;
}

uint16_t belts_active_banner_file_id() {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    return s.active_banner_file;
}

uint16_t belts_active_logo_file_id() {
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    return s.active_logo_file;
}

bool belts_waist_files_for_belt(int32_t belt, uint16_t& out_pal_file, uint16_t& out_tex_file) {
    // belt < 0 explicitly requests hiding/clearing the 3D belt model (e.g. challenger on select/entrance).
    if (belt < 0) return false;
    belts_ensure_loaded();
    auto& s = st();
    std::lock_guard<std::mutex> lk(s.mu);
    // Direct imported belt index (kImportedBeltBase = 10+)
    if (belt >= kImportedBeltBase) {
        const size_t idx = static_cast<size_t>(belt - kImportedBeltBase);
        if (idx < s.belts.size() && s.belts[idx].waist_pal_file && s.belts[idx].waist_tex_file) {
            out_pal_file = s.belts[idx].waist_pal_file;
            out_tex_file = s.belts[idx].waist_tex_file;
            return true;
        }
    }
    if (s.active_promo == "wcw" || s.active_promo == "vpw") {
        // Match the specific career slot belt (0..6) within the active promotion!
        static constexpr const char* kSlots[7] = { "world", "tag", "ic", "european", "hardcore", "lightheavy", "womens" };
        if (belt >= 0 && belt < 7) {
            const char* slot_name = kSlots[belt];
            for (const auto& b : s.belts) {
                if (b.promotion == s.active_promo && b.career_slot == slot_name && b.waist_pal_file && b.waist_tex_file) {
                    out_pal_file = b.waist_pal_file;
                    out_tex_file = b.waist_tex_file;
                    return true;
                }
            }
        }
        if (s.active_waist_pal && s.active_waist_tex) {
            out_pal_file = s.active_waist_pal;
            out_tex_file = s.active_waist_tex;
            return true;
        }
    }
    return false;
}

uint16_t belts_icon_file_for_scaffold(const std::string& scaffold_id, const std::string& career_slot) {
    belts_ensure_loaded();
    const std::string promo = (scaffold_id == "wcw" || scaffold_id == "revenge") ? "wcw"
                            : ((scaffold_id == "vpw" || scaffold_id == "vpw2") ? "vpw" : "wwf");
    if (promo != "wwf") {
        auto& s = st();
        std::lock_guard<std::mutex> lk(s.mu);
        for (const auto& b : s.belts) {
            if (b.promotion == promo && b.career_slot == career_slot && b.icon_file != 0u) {
                return b.icon_file;
            }
        }
        for (const auto& b : s.belts) {
            if (b.promotion == promo && b.icon_file != 0u) return b.icon_file;
        }
    }
    // Corrected WWF No Mercy ROM 128x32 CI4 TEX\0 championship belt file IDs (visually verified):
    if (career_slot == "world")      return 0x461Fu; // WWF Championship (Big Eagle)
    if (career_slot == "tag")        return 0x4620u; // WWF Tag Team Championship
    if (career_slot == "womens")     return 0x4621u; // Women's Championship
    if (career_slot == "ic")         return 0x4622u; // Intercontinental Championship
    if (career_slot == "european")   return 0x4623u; // European Championship
    if (career_slot == "hardcore")   return 0x4624u; // Hardcore Championship
    if (career_slot == "lightheavy") return 0x4625u; // Light Heavyweight Championship
    return 0x461Fu;
}

} // namespace native
