// arcade_rice_hires.cpp -- Scoped per-wrestler and per-arena Rice/GlideN64 hi-res texture replacement.
#include "arcade_rice_hires.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "arcade_host.h"
#include "lodepng/lodepng.h"

bool arcade_texpacks_enabled();
std::vector<std::pair<int, std::filesystem::path>> arcade_wrestlers_folders();
std::vector<std::tuple<int, std::filesystem::path, std::filesystem::path>> arcade_arenas_hires_dirs();

namespace arcade_rice {
namespace {

struct RiceKey {
    uint32_t tex_crc = 0;
    uint32_t pal_crc = 0;
    uint8_t  fmt = 0;
    uint8_t  siz = 0;
    bool operator==(const RiceKey& o) const {
        return tex_crc == o.tex_crc && pal_crc == o.pal_crc && fmt == o.fmt && siz == o.siz;
    }
};

struct RiceKeyHash {
    size_t operator()(const RiceKey& k) const {
        uint64_t a = (uint64_t(k.tex_crc) << 32) | uint64_t(k.pal_crc);
        uint64_t b = (uint64_t(k.fmt) << 8) | uint64_t(k.siz);
        a ^= b * 0x9E3779B97F4A7C15ull;
        a ^= a >> 30;
        a *= 0xBF58476D1CE4E5B9ull;
        a ^= a >> 27;
        return static_cast<size_t>(a);
    }
};

struct JaboMd5Hash {
    size_t operator()(const JaboMd5& k) const {
        uint64_t a = k.hi ^ (k.lo * 0x9E3779B97F4A7C15ull);
        a ^= a >> 30;
        a *= 0xBF58476D1CE4E5B9ull;
        a ^= a >> 27;
        return static_cast<size_t>(a);
    }
};

struct ScopeTable {
    std::unordered_map<RiceKey, std::filesystem::path, RiceKeyHash> exact;
    std::unordered_map<uint64_t, std::filesystem::path> by_tex_fmt_siz; // fallback for palette-less / wildcard
    std::unordered_map<JaboMd5, std::filesystem::path, JaboMd5Hash> jabo; // Jabo Direct3D8 1.7 32-hex MD5 PNGs
    bool empty() const { return exact.empty() && by_tex_fmt_siz.empty() && jabo.empty(); }
    size_t count() const { return exact.size() + jabo.size(); }
};

struct WrestlerScope {
    ScopeTable shared;          // hires/ root (shared across all costumes of this wrestler)
    ScopeTable costume[4];      // optional hires/c0..c3/ (or costume1..4/ / attire1..4/)
    bool has_costume[4] = {};
    bool has_jabo = false;
};

struct ArenaScope {
    ScopeTable own;
    const ScopeTable* shared = nullptr; // optional per-mod shared hires pool (exact CRC/MD5 match only)
    bool has_jabo = false;
};

std::mutex g_mtx;
bool g_wrestlers_scanned = false;
bool g_arenas_scanned = false;
std::atomic<bool> g_wrestlers_ready{false};
std::atomic<bool> g_arenas_ready{false};
constexpr size_t WR_FLAG_CAP = 4096;
constexpr size_t AR_FLAG_CAP = 512;
uint8_t g_wr_flags[WR_FLAG_CAP] = {}; // bit 0: has_hires, bit 1: has_jabo
uint8_t g_ar_flags[AR_FLAG_CAP] = {}; // bit 0: has_hires, bit 1: has_jabo
std::unordered_map<int, WrestlerScope> g_wrestler_tables;
std::unordered_map<std::string, ScopeTable> g_shared_arena_tables;
std::unordered_map<int, ArenaScope> g_arena_tables;

uint64_t tex_only_key(uint32_t tex_crc, uint32_t fmt, uint32_t siz) {
    return (uint64_t(tex_crc) << 16) | ((uint64_t(fmt) & 0xFFu) << 8) | (uint64_t(siz) & 0xFFu);
}

bool parse_hex8(const std::string& s, uint32_t& out) {
    if (s.size() != 8) return false;
    uint32_t v = 0;
    for (unsigned char c : s) {
        v <<= 4;
        if (c >= '0' && c <= '9') v |= uint32_t(c - '0');
        else if (c >= 'a' && c <= 'f') v |= uint32_t(10 + (c - 'a'));
        else if (c >= 'A' && c <= 'F') v |= uint32_t(10 + (c - 'A'));
        else return false;
    }
    out = v;
    return true;
}

bool parse_jabo_filename(const std::string& stem, JaboMd5& out) {
    if (stem.size() != 32) return false;
    uint32_t w[4] = {};
    for (int i = 0; i < 4; ++i) {
        if (!parse_hex8(stem.substr(size_t(i) * 8u, 8u), w[i])) return false;
    }
    out.hi = (uint64_t(w[0]) << 32) | uint64_t(w[1]);
    out.lo = (uint64_t(w[2]) << 32) | uint64_t(w[3]);
    return true;
}

// Parses standard Rice / GlideN64 PNG filenames:
//   1. "<Prefix>#<TEX_CRC8>#<FMT>#<SIZ>#<PAL_CRC8>_<kind>.png"  (CI4/CI8, IA, RGBA)
//   2. "<Prefix>#<TEX_CRC8>#<FMT>#<SIZ>_<kind>.png"             (no palette CRC -> pal_crc = 0)
//   3. "<TEX_CRC8>_<PAL_CRC8>.png" or "<TEX_CRC8>_<FMT>_<SIZ>_<PAL_CRC8>.png" (compact)
bool parse_rice_filename(const std::string& stem, RiceKey& out, bool& has_pal) {
    has_pal = false;
    // Skip Rice "_a.png" alpha-split companions (we load full RGBA "_ciByRGBA" / "_all" / "_rgb" PNGs).
    if (stem.size() >= 2 && stem[stem.size() - 2] == '_' && (stem.back() == 'a' || stem.back() == 'A')) {
        return false;
    }
    // Split on '#'
    std::vector<std::string> parts;
    size_t pos = 0;
    while (pos <= stem.size()) {
        size_t next = stem.find('#', pos);
        if (next == std::string::npos) {
            parts.push_back(stem.substr(pos));
            break;
        }
        parts.push_back(stem.substr(pos, next - pos));
        pos = next + 1;
    }
    if (parts.size() >= 4) {
        // Find the 8-hex tex_crc token (usually parts[1], after "WWF No Mercy")
        for (size_t i = 1; i + 2 < parts.size(); i++) {
            uint32_t tc = 0;
            if (!parse_hex8(parts[i], tc)) continue;
            if (parts[i + 1].size() != 1 || !std::isdigit(static_cast<unsigned char>(parts[i + 1][0]))) continue;
            const uint8_t fmt = static_cast<uint8_t>(parts[i + 1][0] - '0');
            // parts[i+2] is either "<siz>" (if parts[i+3] has pal_crc) or "<siz>_all"
            const std::string& p2 = parts[i + 2];
            if (p2.empty() || !std::isdigit(static_cast<unsigned char>(p2[0]))) continue;
            const uint8_t siz = static_cast<uint8_t>(p2[0] - '0');
            uint32_t pc = 0;
            if (i + 3 < parts.size()) {
                std::string p3 = parts[i + 3];
                const size_t us = p3.find('_');
                if (us != std::string::npos) p3.resize(us);
                if (parse_hex8(p3, pc)) has_pal = (pc != 0u);
            }
            out = RiceKey{ tc, pc, fmt, siz };
            return true;
        }
    }
    // Compact form: "<TEX_CRC8>_<PAL_CRC8>" (defaults to fmt=2, siz=1)
    if (stem.size() == 17 && stem[8] == '_') {
        uint32_t tc = 0, pc = 0;
        if (parse_hex8(stem.substr(0, 8), tc) && parse_hex8(stem.substr(9, 8), pc)) {
            out = RiceKey{ tc, pc, 2, 1 };
            has_pal = (pc != 0u);
            return true;
        }
    }
    return false;
}

void add_rice_png(const std::filesystem::path& fp, ScopeTable& tbl) {
    const std::string stem = fp.stem().string();
    RiceKey rk{};
    bool has_pal = false;
    if (parse_rice_filename(stem, rk, has_pal)) {
        if (has_pal) {
            tbl.exact[rk] = fp;
            // Scoped fallback strictly within this single wrestler's/arena's hires/ folder:
            // exact (tex_crc, pal_crc) always wins first; if a hybrid mod altered a ROM palette
            // table, falling back by (tex_crc, fmt, siz) inside the same wrestler's own folder
            // still resolves cleanly with zero cross-wrestler bleed.
            tbl.by_tex_fmt_siz.emplace(tex_only_key(rk.tex_crc, rk.fmt, rk.siz), fp);
        } else {
            tbl.exact[rk] = fp;
            tbl.by_tex_fmt_siz[tex_only_key(rk.tex_crc, rk.fmt, rk.siz)] = fp;
        }
        return;
    }
    JaboMd5 jm{};
    if (parse_jabo_filename(stem, jm)) {
        tbl.jabo[jm] = fp;
    }
}

void scan_hires_dir(const std::filesystem::path& hires_dir, ScopeTable& tbl) {
    std::error_code ec;
    if (!std::filesystem::is_directory(hires_dir, ec)) return;
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(hires_dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::string ext = entry.path().extension().string();
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (ext != ".png") continue;
        files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    for (const auto& fp : files) add_rice_png(fp, tbl);
}

// Maps an optional top-level subfolder name under a wrestler's `hires/` directory to costume index 0..3,
// or -1 for wrestler-wide shared textures.
int costume_subdir_index(const std::filesystem::path& hires_dir, const std::filesystem::path& fp) {
    std::error_code ec;
    const std::filesystem::path rel = std::filesystem::relative(fp, hires_dir, ec);
    if (ec || rel.empty()) return -1;
    auto it = rel.begin();
    if (it == rel.end()) return -1;
    auto next = it;
    ++next;
    if (next == rel.end()) return -1; // file directly in hires/, not in a subdirectory
    std::string dir = it->string();
    for (char& c : dir) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (dir == "c0" || dir == "costume1" || dir == "attire1" || dir == "attire 1" || dir == "1") return 0;
    if (dir == "c1" || dir == "costume2" || dir == "attire2" || dir == "attire 2" || dir == "2") return 1;
    if (dir == "c2" || dir == "costume3" || dir == "attire3" || dir == "attire 3" || dir == "3") return 2;
    if (dir == "c3" || dir == "costume4" || dir == "attire4" || dir == "attire 4" || dir == "4") return 3;
    return -1;
}

void scan_wrestler_hires_dir(const std::filesystem::path& hires_dir, WrestlerScope& sc) {
    std::error_code ec;
    if (!std::filesystem::is_directory(hires_dir, ec)) return;
    std::vector<std::filesystem::path> files;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(hires_dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        std::string ext = entry.path().extension().string();
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (ext != ".png") continue;
        files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());
    for (const auto& fp : files) {
        const int ci = costume_subdir_index(hires_dir, fp);
        if (ci >= 0 && ci < 4) {
            const size_t before = sc.costume[ci].count();
            add_rice_png(fp, sc.costume[ci]);
            if (sc.costume[ci].count() > before) sc.has_costume[ci] = true;
            if (!sc.costume[ci].jabo.empty()) sc.has_jabo = true;
        } else {
            add_rice_png(fp, sc.shared);
            if (!sc.shared.jabo.empty()) sc.has_jabo = true;
        }
    }
}

void ensure_wrestlers_scanned_locked() {
    if (g_wrestlers_scanned) return;
    g_wrestlers_scanned = true;
    std::memset(g_wr_flags, 0, sizeof(g_wr_flags));
    size_t total_w = 0, total_png = 0, total_jabo = 0;
    for (const auto& [id, folder] : arcade_wrestlers_folders()) {
        std::error_code ec;
        const std::filesystem::path hd = folder / "hires";
        if (!std::filesystem::is_directory(hd, ec)) continue;
        WrestlerScope sc;
        scan_wrestler_hires_dir(hd, sc);
        bool any = !sc.shared.empty();
        size_t cnt = sc.shared.count();
        size_t jcnt = sc.shared.jabo.size();
        for (int c = 0; c < 4; c++) {
            if (sc.has_costume[c]) {
                any = true;
                cnt += sc.costume[c].count();
                jcnt += sc.costume[c].jabo.size();
            }
        }
        if (any) {
            total_w++;
            total_png += cnt;
            total_jabo += jcnt;
            if (id >= 0 && static_cast<size_t>(id) < WR_FLAG_CAP) {
                g_wr_flags[id] = static_cast<uint8_t>(1u | (sc.has_jabo ? 2u : 0u));
            }
            g_wrestler_tables[id] = std::move(sc);
        }
    }
    g_wrestlers_ready.store(true, std::memory_order_release);
    if (total_w > 0) {
        std::fprintf(stderr, "[rice_hires] indexed %zu wrestlers with %zu scoped hi-res PNGs (%zu Jabo MD5)\n",
                     total_w, total_png, total_jabo);
        std::fflush(stderr);
    }
}

void ensure_arenas_scanned_locked() {
    if (g_arenas_scanned) return;
    g_arenas_scanned = true;
    std::memset(g_ar_flags, 0, sizeof(g_ar_flags));
    size_t total_a = 0, total_png = 0;
    for (const auto& [idx, folder, shared_dir] : arcade_arenas_hires_dirs()) {
        std::error_code ec;
        ArenaScope sc;
        const std::filesystem::path hd = folder / "hires";
        if (std::filesystem::is_directory(hd, ec)) {
            scan_hires_dir(hd, sc.own);
        }
        if (!shared_dir.empty() && std::filesystem::is_directory(shared_dir, ec)) {
            const std::string skey = shared_dir.string();
            auto it = g_shared_arena_tables.find(skey);
            if (it == g_shared_arena_tables.end()) {
                ScopeTable st;
                scan_hires_dir(shared_dir, st);
                it = g_shared_arena_tables.emplace(skey, std::move(st)).first;
            }
            if (!it->second.empty()) sc.shared = &it->second;
        }
        sc.has_jabo = !sc.own.jabo.empty() || (sc.shared != nullptr && !sc.shared->jabo.empty());
        const bool has_own = !sc.own.empty();
        if (has_own || sc.shared != nullptr) {
            total_a++;
            total_png += sc.own.count();
            if (idx >= 0 && static_cast<size_t>(idx) < AR_FLAG_CAP) {
                g_ar_flags[idx] = static_cast<uint8_t>(1u | (sc.has_jabo ? 2u : 0u));
            }
            g_arena_tables[idx] = std::move(sc);
        }
    }
    g_arenas_ready.store(true, std::memory_order_release);
    if (total_a > 0) {
        size_t shared_png = 0;
        for (const auto& [k, st] : g_shared_arena_tables) shared_png += st.count();
        std::fprintf(stderr, "[rice_hires] indexed %zu arenas (%zu arena PNGs + %zu shared mod-pool PNGs)\n",
                     total_a, total_png, shared_png);
        std::fflush(stderr);
    }
}

// Dilates RGB from opaque/semi-opaque neighbors into fully transparent (a == 0) texels while preserving
// alpha untouched. Eliminates white (255,255,255, a=0) halo fringes under bilinear/anisotropic filtering
// on Rice/Jabo hires cutout textures (e.g., hair rims like Carlito's afro D076599B and female hair alpha).
void bleed_transparent_rgb(uint32_t w, uint32_t h, std::vector<uint8_t>& rgba) {
    if (w == 0 || h == 0 || rgba.size() < size_t(w) * size_t(h) * 4u) return;
    bool has_zero = false, has_opaque = false;
    const size_t n = size_t(w) * size_t(h);
    for (size_t i = 0; i < n; ++i) {
        const uint8_t a = rgba[i * 4u + 3u];
        if (a == 0u) has_zero = true;
        else if (a >= 16u) has_opaque = true;
        if (has_zero && has_opaque) break;
    }
    if (!has_zero || !has_opaque) return;

    std::vector<uint8_t> valid(n, 0u);
    for (size_t i = 0; i < n; ++i) {
        if (rgba[i * 4u + 3u] >= 16u) valid[i] = 1u;
    }
    std::vector<uint8_t> next_valid = valid;
    std::vector<uint8_t> next_rgba = rgba;
    for (int pass = 0; pass < 4; ++pass) {
        bool changed = false;
        for (uint32_t y = 0; y < h; ++y) {
            for (uint32_t x = 0; x < w; ++x) {
                const size_t idx = size_t(y) * size_t(w) + size_t(x);
                if (valid[idx]) continue;
                uint32_t sr = 0, sg = 0, sb = 0, cnt = 0;
                const uint32_t y0 = (y > 0) ? (y - 1) : 0;
                const uint32_t y1 = (y + 1 < h) ? (y + 1) : (h - 1);
                const uint32_t x0 = (x > 0) ? (x - 1) : 0;
                const uint32_t x1 = (x + 1 < w) ? (x + 1) : (w - 1);
                for (uint32_t ny = y0; ny <= y1; ++ny) {
                    for (uint32_t nx = x0; nx <= x1; ++nx) {
                        const size_t ni = size_t(ny) * size_t(w) + size_t(nx);
                        if (!valid[ni]) continue;
                        sr += rgba[ni * 4u + 0u];
                        sg += rgba[ni * 4u + 1u];
                        sb += rgba[ni * 4u + 2u];
                        cnt++;
                    }
                }
                if (cnt > 0u) {
                    next_rgba[idx * 4u + 0u] = static_cast<uint8_t>(sr / cnt);
                    next_rgba[idx * 4u + 1u] = static_cast<uint8_t>(sg / cnt);
                    next_rgba[idx * 4u + 2u] = static_cast<uint8_t>(sb / cnt);
                    next_valid[idx] = 1u;
                    changed = true;
                }
            }
        }
        if (!changed) break;
        rgba.swap(next_rgba);
        valid.swap(next_valid);
        if (pass + 1 < 4) {
            next_rgba = rgba;
            next_valid = valid;
        }
    }
}

struct DecodedPng {
    uint32_t w = 0;
    uint32_t h = 0;
    std::vector<uint8_t> rgba;
};
struct PngCacheEntry {
    std::shared_ptr<const DecodedPng> img;
    uint64_t last_use = 0;
    size_t bytes = 0;
};
constexpr size_t kPngCacheMaxBytes = size_t(160) << 20;  // 160 MB decoded-RGBA LRU cache (~35+ hi-res wrestlers for 30-man Rumbles)
std::mutex g_png_cache_mtx;
std::unordered_map<std::string, PngCacheEntry> g_png_cache;
size_t g_png_cache_bytes = 0;
uint64_t g_png_cache_seq = 0;

std::string png_cache_key(const std::filesystem::path& p) {
    const std::u8string u = p.u8string();
    return std::string(reinterpret_cast<const char*>(u.c_str()), u.size());
}

void evict_png_cache_locked(size_t target) {
    while (g_png_cache_bytes > target && !g_png_cache.empty()) {
        auto victim = g_png_cache.begin();
        for (auto it = g_png_cache.begin(); it != g_png_cache.end(); ++it) {
            if (it->second.last_use < victim->second.last_use) victim = it;
        }
        g_png_cache_bytes = (g_png_cache_bytes >= victim->second.bytes) ? (g_png_cache_bytes - victim->second.bytes) : 0;
        g_png_cache.erase(victim);
    }
}

std::shared_ptr<const DecodedPng> get_or_decode_png_path(const std::filesystem::path& p, bool only_if_missing = false) {
    const std::string key = png_cache_key(p);
    {
        std::lock_guard<std::mutex> lk(g_png_cache_mtx);
        auto it = g_png_cache.find(key);
        if (it != g_png_cache.end()) {
            it->second.last_use = ++g_png_cache_seq;
            return it->second.img;
        }
    }
    (void)only_if_missing;
    std::vector<uint8_t> pixels;
    unsigned nw = 0, nh = 0;
    const unsigned err = lodepng::decode(pixels, nw, nh, p.string());
    if (err || nw == 0 || nh == 0) {
        std::fprintf(stderr, "[rice_hires] failed to decode %s: %s\n",
                     arcade::shown(p).c_str(), lodepng_error_text(err));
        std::fflush(stderr);
        return nullptr;
    }
    bleed_transparent_rgb(nw, nh, pixels);
    auto img = std::make_shared<DecodedPng>();
    img->w = nw;
    img->h = nh;
    img->rgba = std::move(pixels);
    const size_t bytes = img->rgba.size();
    if (bytes <= kPngCacheMaxBytes / 2u) {
        std::lock_guard<std::mutex> lk(g_png_cache_mtx);
        auto it = g_png_cache.find(key);
        if (it == g_png_cache.end()) {
            if (g_png_cache_bytes + bytes > kPngCacheMaxBytes) {
                evict_png_cache_locked((kPngCacheMaxBytes * 3u) / 4u);
            }
            g_png_cache.emplace(key, PngCacheEntry{ img, ++g_png_cache_seq, bytes });
            g_png_cache_bytes += bytes;
        } else {
            it->second.last_use = ++g_png_cache_seq;
            return it->second.img;
        }
    }
    return img;
}

bool decode_png_path(const std::filesystem::path& p, uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba) {
    auto img = get_or_decode_png_path(p);
    if (!img) return false;
    w = img->w;
    h = img->h;
    rgba = img->rgba;
    return true;
}

const std::filesystem::path* lookup_exact(const ScopeTable& tbl, uint32_t tex_crc, uint32_t fmt, uint32_t siz,
                                          uint32_t pal_crc, uint32_t pal_crc_full) {
    if (pal_crc != 0u) {
        auto it = tbl.exact.find(RiceKey{ tex_crc, pal_crc, static_cast<uint8_t>(fmt), static_cast<uint8_t>(siz) });
        if (it != tbl.exact.end()) return &it->second;
    }
    if (pal_crc_full != 0u && pal_crc_full != pal_crc) {
        auto it = tbl.exact.find(RiceKey{ tex_crc, pal_crc_full, static_cast<uint8_t>(fmt), static_cast<uint8_t>(siz) });
        if (it != tbl.exact.end()) return &it->second;
    }
    return nullptr;
}

const std::filesystem::path* find_match(const ScopeTable& tbl, uint32_t tex_crc, uint32_t fmt, uint32_t siz,
                                        uint32_t pal_crc, uint32_t pal_crc_full) {
    const std::filesystem::path* found = lookup_exact(tbl, tex_crc, fmt, siz, pal_crc, pal_crc_full);
    if (!found) {
        auto it = tbl.by_tex_fmt_siz.find(tex_only_key(tex_crc, fmt, siz));
        if (it != tbl.by_tex_fmt_siz.end()) found = &it->second;
    }
    if (!found) {
        auto it = tbl.exact.find(RiceKey{ tex_crc, 0u, static_cast<uint8_t>(fmt), static_cast<uint8_t>(siz) });
        if (it != tbl.exact.end()) found = &it->second;
    }
    return found;
}

const std::filesystem::path* find_match_arena(const ArenaScope& sc, uint32_t tex_crc, uint32_t fmt, uint32_t siz,
                                              uint32_t pal_crc, uint32_t pal_crc_full) {
    // 1. Exact (tex_crc, pal_crc) in this arena's own hires/ always wins.
    const std::filesystem::path* found = lookup_exact(sc.own, tex_crc, fmt, siz, pal_crc, pal_crc_full);
    // 2. Exact (tex_crc, pal_crc) in this mod's shared arena pool (sibling arenas / Universal / Crowd),
    //    never wildcarding paletted textures across sibling arenas so palettes cannot bleed.
    if (!found && sc.shared) {
        found = lookup_exact(*sc.shared, tex_crc, fmt, siz, pal_crc, pal_crc_full);
    }
    // 3. Palette-agnostic fallback strictly within this arena's own hires/.
    if (!found) {
        auto it = sc.own.by_tex_fmt_siz.find(tex_only_key(tex_crc, fmt, siz));
        if (it != sc.own.by_tex_fmt_siz.end()) found = &it->second;
    }
    // 4. Unpaletted (_all / RGBA / IA) in this arena's own hires/, then shared mod pool.
    if (!found) {
        auto it = sc.own.exact.find(RiceKey{ tex_crc, 0u, static_cast<uint8_t>(fmt), static_cast<uint8_t>(siz) });
        if (it != sc.own.exact.end()) found = &it->second;
    }
    if (!found && sc.shared) {
        auto it = sc.shared->exact.find(RiceKey{ tex_crc, 0u, static_cast<uint8_t>(fmt), static_cast<uint8_t>(siz) });
        if (it != sc.shared->exact.end()) found = &it->second;
    }
    return found;
}

inline uint32_t md5_rotl(uint32_t x, uint32_t n) { return (x << n) | (x >> (32u - n)); }

void md5_compress(uint32_t state[4], const uint8_t block[64]) {
    static const uint32_t K[64] = {
        0xd76aa478u,0xe8c7b756u,0x242070dbu,0xc1bdceeeu,0xf57c0fafu,0x4787c62au,0xa8304613u,0xfd469501u,
        0x698098d8u,0x8b44f7afu,0xffff5bb1u,0x895cd7beu,0x6b901122u,0xfd987193u,0xa679438eu,0x49b40821u,
        0xf61e2562u,0xc040b340u,0x265e5a51u,0xe9b6c7aau,0xd62f105du,0x02441453u,0xd8a1e681u,0xe7d3fbc8u,
        0x21e1cde6u,0xc33707d6u,0xf4d50d87u,0x455a14edu,0xa9e3e905u,0xfcefa3f8u,0x676f02d9u,0x8d2a4c8au,
        0xfffa3942u,0x8771f681u,0x6d9d6122u,0xfde5380cu,0xa4beea44u,0x4bdecfa9u,0xf6bb4b60u,0xbebfbc70u,
        0x289b7ec6u,0xeaa127fau,0xd4ef3085u,0x04881d05u,0xd9d4d039u,0xe6db99e5u,0x1fa27cf8u,0xc4ac5665u,
        0xf4292244u,0x432aff97u,0xab9423a7u,0xfc93a039u,0x655b59c3u,0x8f0ccc92u,0xffeff47du,0x85845dd1u,
        0x6fa87e4fu,0xfe2ce6e0u,0xa3014314u,0x4e0811a1u,0xf7537e82u,0xbd3af235u,0x2ad7d2bbu,0xeb86d391u
    };
    static const uint32_t S[64] = {
        7,12,17,22,7,12,17,22,7,12,17,22,7,12,17,22,
        5, 9,14,20,5, 9,14,20,5, 9,14,20,5, 9,14,20,
        4,11,16,23,4,11,16,23,4,11,16,23,4,11,16,23,
        6,10,15,21,6,10,15,21,6,10,15,21,6,10,15,21
    };
    uint32_t M[16];
    for (int i = 0; i < 16; ++i) {
        M[i] = uint32_t(block[i * 4 + 0])
             | (uint32_t(block[i * 4 + 1]) << 8)
             | (uint32_t(block[i * 4 + 2]) << 16)
             | (uint32_t(block[i * 4 + 3]) << 24);
    }
    uint32_t a = state[0], b = state[1], c = state[2], d = state[3];
    for (uint32_t i = 0; i < 64; ++i) {
        uint32_t f, g;
        if (i < 16)      { f = (b & c) | ((~b) & d); g = i; }
        else if (i < 32) { f = (d & b) | ((~d) & c); g = (5u * i + 1u) & 15u; }
        else if (i < 48) { f = b ^ c ^ d;            g = (3u * i + 5u) & 15u; }
        else             { f = c ^ (b | (~d));       g = (7u * i) & 15u; }
        const uint32_t tmp = d;
        d = c;
        c = b;
        b = b + md5_rotl(a + f + K[i] + M[g], S[i]);
        a = tmp;
    }
    state[0] += a; state[1] += b; state[2] += c; state[3] += d;
}

}  // namespace

JaboMd5 calc_jabo_md5(const void* data, size_t len) {
    uint32_t state[4] = { 0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u };
    const uint8_t* p = static_cast<const uint8_t*>(data);
    size_t off = 0;
    while (off + 64u <= len) {
        md5_compress(state, p + off);
        off += 64u;
    }
    uint8_t tail[128] = {};
    const size_t rem = len - off;
    if (rem > 0) std::memcpy(tail, p + off, rem);
    tail[rem] = 0x80u;
    const size_t pad_len = (rem < 56u) ? 64u : 128u;
    const uint64_t bit_len = uint64_t(len) * 8ull;
    for (int i = 0; i < 8; ++i) tail[pad_len - 8u + size_t(i)] = static_cast<uint8_t>((bit_len >> (i * 8)) & 0xFFu);
    md5_compress(state, tail);
    if (pad_len == 128u) md5_compress(state, tail + 64);

    uint8_t dig[16];
    for (int i = 0; i < 4; ++i) {
        dig[i * 4 + 0] = static_cast<uint8_t>(state[i] & 0xFFu);
        dig[i * 4 + 1] = static_cast<uint8_t>((state[i] >> 8) & 0xFFu);
        dig[i * 4 + 2] = static_cast<uint8_t>((state[i] >> 16) & 0xFFu);
        dig[i * 4 + 3] = static_cast<uint8_t>((state[i] >> 24) & 0xFFu);
    }
    JaboMd5 out{};
    for (int i = 0; i < 8; ++i) out.hi = (out.hi << 8) | dig[i];
    for (int i = 0; i < 8; ++i) out.lo = (out.lo << 8) | dig[8 + i];
    return out;
}

bool wrestler_has_hires(int roster_id) {
    if (roster_id <= 0 || !arcade_texpacks_enabled()) return false;
    if (g_wrestlers_ready.load(std::memory_order_acquire) && static_cast<size_t>(roster_id) < WR_FLAG_CAP) {
        return (g_wr_flags[roster_id] & 1u) != 0;
    }
    std::lock_guard<std::mutex> lk(g_mtx);
    ensure_wrestlers_scanned_locked();
    return g_wrestler_tables.find(roster_id) != g_wrestler_tables.end();
}

bool arena_has_hires(int arena_idx) {
    if (arena_idx < 0 || !arcade_texpacks_enabled()) return false;
    if (g_arenas_ready.load(std::memory_order_acquire) && static_cast<size_t>(arena_idx) < AR_FLAG_CAP) {
        return (g_ar_flags[arena_idx] & 1u) != 0;
    }
    std::lock_guard<std::mutex> lk(g_mtx);
    ensure_arenas_scanned_locked();
    return g_arena_tables.find(arena_idx) != g_arena_tables.end();
}

bool wrestler_has_jabo(int roster_id) {
    if (roster_id <= 0 || !arcade_texpacks_enabled()) return false;
    if (g_wrestlers_ready.load(std::memory_order_acquire) && static_cast<size_t>(roster_id) < WR_FLAG_CAP) {
        return (g_wr_flags[roster_id] & 2u) != 0;
    }
    std::lock_guard<std::mutex> lk(g_mtx);
    ensure_wrestlers_scanned_locked();
    auto it = g_wrestler_tables.find(roster_id);
    return it != g_wrestler_tables.end() && it->second.has_jabo;
}

bool arena_has_jabo(int arena_idx) {
    if (arena_idx < 0 || !arcade_texpacks_enabled()) return false;
    if (g_arenas_ready.load(std::memory_order_acquire) && static_cast<size_t>(arena_idx) < AR_FLAG_CAP) {
        return (g_ar_flags[arena_idx] & 2u) != 0;
    }
    std::lock_guard<std::mutex> lk(g_mtx);
    ensure_arenas_scanned_locked();
    auto it = g_arena_tables.find(arena_idx);
    return it != g_arena_tables.end() && it->second.has_jabo;
}

bool wrestler_apply_jabo(int roster_id, int costume, const JaboMd5& md5,
                         uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba) {
    if (roster_id <= 0 || md5.empty() || !arcade_texpacks_enabled()) return false;
    std::filesystem::path hit;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        ensure_wrestlers_scanned_locked();
        auto it = g_wrestler_tables.find(roster_id);
        if (it == g_wrestler_tables.end() || !it->second.has_jabo) return false;
        const WrestlerScope& sc = it->second;
        if (costume >= 0 && costume < 4 && sc.has_costume[costume]) {
            auto jit = sc.costume[costume].jabo.find(md5);
            if (jit != sc.costume[costume].jabo.end()) hit = jit->second;
        }
        if (hit.empty()) {
            auto jit = sc.shared.jabo.find(md5);
            if (jit != sc.shared.jabo.end()) hit = jit->second;
        }
        // Scoped fallback across the same wrestler's other attire folders: modders frequently
        // reorder attires in .fla saves or place shared skin/hair textures only in Attire 1.
        if (hit.empty()) {
            for (int c = 0; c < 4; ++c) {
                if (c == costume || !sc.has_costume[c]) continue;
                auto oit = sc.costume[c].jabo.find(md5);
                if (oit != sc.costume[c].jabo.end()) { hit = oit->second; break; }
            }
        }
    }
    return !hit.empty() && decode_png_path(hit, w, h, rgba);
}

bool arena_apply_jabo(int arena_idx, const JaboMd5& md5,
                      uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba) {
    if (arena_idx < 0 || md5.empty() || !arcade_texpacks_enabled()) return false;
    std::filesystem::path hit;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        ensure_arenas_scanned_locked();
        auto it = g_arena_tables.find(arena_idx);
        if (it == g_arena_tables.end() || !it->second.has_jabo) return false;
        const ArenaScope& sc = it->second;
        auto jit = sc.own.jabo.find(md5);
        if (jit != sc.own.jabo.end()) hit = jit->second;
        else if (sc.shared) {
            auto sjit = sc.shared->jabo.find(md5);
            if (sjit != sc.shared->jabo.end()) hit = sjit->second;
        }
    }
    return !hit.empty() && decode_png_path(hit, w, h, rgba);
}

bool wrestler_apply_hires(int roster_id, int costume, uint32_t tex_crc, uint32_t fmt, uint32_t siz,
                          uint32_t pal_crc, uint32_t pal_crc_full,
                          uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba) {
    if (roster_id <= 0 || !arcade_texpacks_enabled()) return false;
    std::filesystem::path hit;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        ensure_wrestlers_scanned_locked();
        auto it = g_wrestler_tables.find(roster_id);
        if (it == g_wrestler_tables.end()) return false;
        const WrestlerScope& sc = it->second;
        const std::filesystem::path* p = nullptr;
        if (costume >= 0 && costume < 4 && sc.has_costume[costume]) {
            p = find_match(sc.costume[costume], tex_crc, fmt, siz, pal_crc, pal_crc_full);
        }
        if (!p) {
            p = find_match(sc.shared, tex_crc, fmt, siz, pal_crc, pal_crc_full);
        }
        // Scoped fallback across the same wrestler's other attire folders (reordered .fla attires
        // or base skin/hair textures placed only in Attire 1).
        if (!p) {
            for (int c = 0; c < 4; ++c) {
                if (c == costume || !sc.has_costume[c]) continue;
                p = find_match(sc.costume[c], tex_crc, fmt, siz, pal_crc, pal_crc_full);
                if (p) break;
            }
        }
        if (p) hit = *p;
    }
    return !hit.empty() && decode_png_path(hit, w, h, rgba);
}

bool arena_apply_hires(int arena_idx, uint32_t tex_crc, uint32_t fmt, uint32_t siz,
                       uint32_t pal_crc, uint32_t pal_crc_full,
                       uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba) {
    if (arena_idx < 0 || !arcade_texpacks_enabled()) return false;
    std::filesystem::path hit;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        ensure_arenas_scanned_locked();
        auto it = g_arena_tables.find(arena_idx);
        if (it == g_arena_tables.end()) return false;
        if (const std::filesystem::path* p = find_match_arena(it->second, tex_crc, fmt, siz, pal_crc, pal_crc_full)) {
            hit = *p;
        }
    }
    return !hit.empty() && decode_png_path(hit, w, h, rgba);
}

void warmup_index() {
    if (!arcade_texpacks_enabled()) return;
    std::lock_guard<std::mutex> lk(g_mtx);
    ensure_wrestlers_scanned_locked();
    ensure_arenas_scanned_locked();
}

void prefetch_wrestler(int roster_id, int costume, bool (*should_stop)(void*), void* user) {
    if (roster_id <= 0 || !arcade_texpacks_enabled()) return;
    if (should_stop && should_stop(user)) return;
    std::vector<std::filesystem::path> paths;
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        ensure_wrestlers_scanned_locked();
        auto it = g_wrestler_tables.find(roster_id);
        if (it == g_wrestler_tables.end()) return;
        const WrestlerScope& sc = it->second;
        std::unordered_set<std::string> seen;
        auto collect = [&](const ScopeTable& tbl) {
            for (const auto& kv : tbl.exact) {
                if (seen.insert(png_cache_key(kv.second)).second) paths.push_back(kv.second);
            }
            for (const auto& kv : tbl.jabo) {
                if (seen.insert(png_cache_key(kv.second)).second) paths.push_back(kv.second);
            }
        };
        if (costume >= 0 && costume < 4 && sc.has_costume[costume]) collect(sc.costume[costume]);
        collect(sc.shared);
        if (paths.empty()) {
            for (int c = 0; c < 4; ++c) {
                if (sc.has_costume[c]) { collect(sc.costume[c]); break; }
            }
        }
    }
    for (const auto& p : paths) {
        if (should_stop && should_stop(user)) return;
        (void)get_or_decode_png_path(p);
    }
}

void reload() {
    {
        std::lock_guard<std::mutex> lk(g_mtx);
        g_wrestlers_ready.store(false, std::memory_order_release);
        g_arenas_ready.store(false, std::memory_order_release);
        g_wrestlers_scanned = false;
        g_arenas_scanned = false;
        std::memset(g_wr_flags, 0, sizeof(g_wr_flags));
        std::memset(g_ar_flags, 0, sizeof(g_ar_flags));
        g_wrestler_tables.clear();
        g_arena_tables.clear();
        g_shared_arena_tables.clear();
    }
    {
        std::lock_guard<std::mutex> lk(g_png_cache_mtx);
        g_png_cache.clear();
        g_png_cache_bytes = 0;
    }
}

void reload_arenas() {
    if (!arcade_texpacks_enabled()) return;
    std::lock_guard<std::mutex> lk(g_mtx);
    g_arenas_ready.store(false, std::memory_order_release);
    g_arenas_scanned = false;
    std::memset(g_ar_flags, 0, sizeof(g_ar_flags));
    g_arena_tables.clear();
    g_shared_arena_tables.clear();
    ensure_arenas_scanned_locked();
}

}  // namespace arcade_rice
