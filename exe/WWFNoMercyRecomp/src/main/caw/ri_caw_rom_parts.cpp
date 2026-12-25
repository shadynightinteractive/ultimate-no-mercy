// ri_caw_rom_parts.cpp -- see ri_caw_rom_parts.h.
//
// Clean-room per-part CAW extractor: reads the player's own WM2000 & VPW2 ROMs in memory via
// ri::Roms / ri::RomFiles, converts torso CI4 textures (128x32 pelvis/waist/chest and 64x64
// 90-degree-rotated shirts) onto No Mercy's split 64x32 torso bones (1/22, 2/23, 3/24), passes
// UV-identical limb/boot/pad CI4 layers directly, preserves AKI key-color recoloring, deduplicates
// against stock No Mercy parts, and writes CawSkeleton::NoMercy manifests + deduplicated blobs.
#include "ri_caw_rom_parts.h"
#include "caw_ext_parts.h"
#include "ri_caw_export.h"

#include "../../romimport/ri_roms.h"
#include "../../romimport/ri_wmroster.h"
#include "../../romimport/ri_json.h"
#include "../../romimport/ri_akimodel.h"
#include "../../romimport/ri_models.h"
#include "../../romimport/ri_capture.h"
#include "../../romimport/ri_aki97.h"
#include "../../romimport/ri_images.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace caw {

namespace {

using C = CawCategory;
namespace fs = std::filesystem;

constexpr uint32_t kMainVram = 0x80000400u;
constexpr uint32_t kMainRom  = 0x00001000u;

inline uint32_t moff(uint32_t va) { return kMainRom + (va - kMainVram); }

inline bool valid_va(const ri::Bytes& rom, uint32_t va, size_t need = 4) {
    if (va < kMainVram || va >= 0x80080000u) return false;
    const size_t o = moff(va);
    return o + need <= rom.size();
}

inline uint32_t r32(const ri::Bytes& rom, uint32_t va) {
    return ri::be32(rom, moff(va));
}

inline uint16_t r16(const ri::Bytes& rom, uint32_t va) {
    return ri::be16(rom, moff(va));
}

inline uint8_t r8(const ri::Bytes& rom, uint32_t va) {
    return rom[moff(va)];
}

// ---- AKI key-colour detection (matches No Mercy agm_set_part_colours_native) ----------------
// key_colour_masks[0] = 0x07C1 (pure green + alpha 1), key_colour_masks[1] = 0x003F (pure blue + alpha 1).
bool palette_has_key_colors(const Bytes& pal) {
    const size_t entries = std::min<size_t>(16, pal.size() / 2);
    for (size_t i = 0; i < entries; i++) {
        const uint16_t v = be16(pal, i * 2);
        if (v < 2u) continue;
        if ((v & ~0x07C1u) == 0u || (v & ~0x003Fu) == 0u) return true;
    }
    return false;
}

// Ensures a stamped CI4 palette is 64 bytes (No Mercy's standard stamped layer palette size).
Bytes normalize_layer_pal(const Bytes& in) {
    Bytes out = in;
    if (out.size() < 64) out.resize(64, 0);
    return out;
}

// ---- CI4 texture helpers & deterministic torso UV remapping ---------------------------------
inline uint8_t log2_pow2(int v) {
    uint8_t n = 0;
    while ((1 << n) < v && n < 10) n++;
    return n;
}

inline uint8_t get_ci4(const Bytes& tex, int w, int x, int y) {
    const size_t idx = size_t(y) * size_t(w) + size_t(x);
    const size_t off = 8 + (idx >> 1);
    if (off >= tex.size()) return 0;
    const uint8_t b = tex[off];
    return (idx & 1) ? uint8_t(b & 0x0Fu) : uint8_t(b >> 4);
}

inline void set_ci4(Bytes& tex, int w, int x, int y, uint8_t val) {
    const size_t idx = size_t(y) * size_t(w) + size_t(x);
    const size_t off = 8 + (idx >> 1);
    if (off >= tex.size()) return;
    val &= 0x0Fu;
    if (idx & 1) tex[off] = uint8_t((tex[off] & 0xF0u) | val);
    else         tex[off] = uint8_t((tex[off] & 0x0Fu) | (val << 4));
}

bool ci4_has_opaque_pixels(const Bytes& tex, const Bytes& pal) {
    if (tex.size() < 8 || tex[2] != 0) return false;
    const int w = tex[0] + 1;
    const int h = tex[1] + 1;
    const size_t n = size_t(w) * size_t(h);
    std::array<uint8_t, 16> opaque{};
    for (size_t i = 0; i < 16; i++) {
        opaque[i] = (i * 2 + 1 < pal.size() && be16(pal, i * 2) != 0) ? 1 : 0;
    }
    for (size_t i = 0; i < n / 2 && 8 + i < tex.size(); i++) {
        const uint8_t b = tex[8 + i];
        if (opaque[b >> 4] || opaque[b & 0x0Fu]) return true;
    }
    return false;
}

// Normalizes a direct-stamped CI4 limb/boot texture header so htm_stamp_picture_on_part reads
// exact width = 1 << hdr[6], height = 1 << hdr[7].
Bytes normalize_ci4_tex(const Bytes& src, int expected_w, int expected_h) {
    if (src.size() < 8 || src[2] != 0) return {};
    const int w = src[0] + 1;
    const int h = src[1] + 1;
    if (w != expected_w || h != expected_h) return {};
    const size_t body = size_t(w) * size_t(h) / 2;
    if (src.size() < 8 + body) return {};
    Bytes out(8 + body, 0);
    out[0] = uint8_t(w - 1);
    out[1] = uint8_t(h - 1);
    out[2] = 0;
    out[3] = 32;
    out[4] = 1;
    out[5] = 1;
    out[6] = log2_pow2(w);
    out[7] = log2_pow2(h);
    std::memcpy(out.data() + 8, src.data() + 8, body);
    return out;
}

template <typename Fn>
Bytes remap_ci4_to_64x32(const Bytes& src, int sw, int sh, Fn&& src_xy) {
    if (src.size() < 8 + size_t(sw) * size_t(sh) / 2 || src[2] != 0) return {};
    Bytes dst(8 + 64 * 32 / 2, 0);
    dst[0] = 63; dst[1] = 31; dst[2] = 0; dst[3] = 32;
    dst[4] = 1;  dst[5] = 1;  dst[6] = 6; dst[7] = 5;
    for (int dy = 0; dy < 32; dy++) {
        for (int dx = 0; dx < 64; dx++) {
            int sx = 0, sy = 0;
            src_xy(dx, dy, sx, sy);
            sx = std::clamp(sx, 0, sw - 1);
            sy = std::clamp(sy, 0, sh - 1);
            set_ci4(dst, 64, dx, dy, get_ci4(src, sw, sx, sy));
        }
    }
    return dst;
}

// Reads an exact 64x32 opacity mask from a stock No Mercy pelvis CI4 texture+palette pair
// (e.g. Trunks 0x1806 for briefs without thigh cloth, Half Tights 0x1814 for shorts/tights
// with thigh cloth). Keeps the center crotch 100% solid while cutting out ONLY the exact
// inner-thigh flap / leg-opening pixels that AKI masked on No Mercy's pelvis meshes.
std::array<uint8_t, 64 * 32> build_nm_stock_pelvis_mask(const ri::RomFiles* nm_files, uint16_t pal_id) {
    std::array<uint8_t, 64 * 32> mask;
    mask.fill(1);
    if (!nm_files) return mask;
    const Bytes* pal = nm_files->get(pal_id);
    const Bytes* tex = nm_files->get(uint32_t(pal_id) + 1u);
    if (!pal || !tex || pal->size() < 32 || tex->size() < 8 + 64 * 32 / 2) return mask;
    if ((*tex)[0] != 63 || (*tex)[1] != 31 || (*tex)[2] != 0) return mask;
    std::array<uint8_t, 16> op{};
    for (int i = 0; i < 16; i++) op[size_t(i)] = (be16(*pal, size_t(i) * 2u) != 0) ? 1 : 0;
    for (int dy = 0; dy < 32; dy++) {
        for (int dx = 0; dx < 64; dx++) {
            mask[size_t(dy * 64 + dx)] = op[get_ci4(*tex, 64, dx, dy)];
        }
    }
    return mask;
}

// Reads the exact front_v_min of a bone-2 (waist) mesh directly from raw AKI mesh bytes.
int query_mesh_waist_v_min(const Bytes* mp) {
    if (!mp || mp->size() < 8) return 10;
    const Bytes& m = *mp;
    const int sc = (m[0] & 0x7F) + 1;
    const int nv = m[1] & 0x7F;
    if (m.size() < size_t(8 + 8 * nv)) return 10;
    auto s8 = [](uint8_t b) -> int { return b >= 128 ? int(b) - 256 : int(b); };
    const int oz = s8(m[6]) * 16;
    const int hv = (m[7] << 4) & 0xF0;
    int fv_min = 31;
    bool found = false;
    for (int i = 0; i < nv; i++) {
        const uint8_t* p = &m[size_t(8 + 8 * i)];
        const int z = (s8(p[2]) + oz) * sc;
        if (z > 5) {
            const int v = (int(p[4]) + hv) & 31;
            if (v < fv_min) fv_min = v;
            found = true;
        }
    }
    return found ? fv_min : 10;
}

// Reads the exact front_v_min of a WM2000/VPW2 item's bone-2 (waist) mesh from its ROM mesh table:
// tight base waist (m2 == 0) starts at v=10 (so v=0..9 is hidden chest overlap);
// t-shirts start at v=7; baggy jerseys/coats start at v=0..1.
int query_src_waist_front_v_min(const ri::Bytes& rom, const ri::RomFiles& files,
                                uint32_t mesh_table_va, int idx, int bone2_slot) {
    if (!mesh_table_va || !valid_va(rom, mesh_table_va + uint32_t(idx) * 4u)) return 10;
    const uint32_t p1 = r32(rom, mesh_table_va + uint32_t(idx) * 4u);
    if (!valid_va(rom, p1)) return 10;
    const uint32_t p2 = r32(rom, p1);  // build 0
    if (!valid_va(rom, p2 + uint32_t(bone2_slot) * 2u + 2u)) return 10;
    const uint16_t m2 = r16(rom, p2 + uint32_t(bone2_slot) * 2u);
    if (!m2) return 10;  // base waist mesh 0x842 has front_v = 10..31
    return query_mesh_waist_v_min(files.get(m2));
}

// Per-item vertical u bounds for a 64x64 rotated bone-3 (chest) mesh:
// - Base mesh (m3 == 0): active front ends at u=56 (u=57..62 is hidden overlap under b2, e.g. Kane's red bar);
// - Custom meshes (m3 != 0): read exact center-front and center-back u bounds directly from the mesh vertices.
struct ChestUvBounds {
    int f_top = 32;
    int f_bot = 56;
    int b_top = 27;
    int b_bot = 1;
    bool custom_mesh = false;
};

ChestUvBounds query_mesh_chest_uv(const Bytes* mp) {
    ChestUvBounds out;
    if (!mp || mp->size() < 8) return out;
    const Bytes& m = *mp;
    const int sc = (m[0] & 0x7F) + 1;
    const int nv = m[1] & 0x7F;
    if (m.size() < size_t(8 + 8 * nv)) return out;
    auto s8 = [](uint8_t b) -> int { return b >= 128 ? int(b) - 256 : int(b); };
    const int ox = s8(m[4]) * 16;
    const int oz = s8(m[6]) * 16;
    int fu_min = 63, fu_max = 0, bu_min = 63, bu_max = 0;
    bool has_f = false, has_b = false;
    for (int i = 0; i < nv; i++) {
        const uint8_t* p = &m[size_t(8 + 8 * i)];
        const int xx = (s8(p[0]) + ox) * sc;
        const int zz = (s8(p[2]) + oz) * sc;
        const int u = int(p[3]);
        if (u >= 64) continue;
        if (zz > 5 && std::abs(xx) <= 14) {
            if (u < fu_min) fu_min = u;
            if (u > fu_max) fu_max = u;
            has_f = true;
        }
        if (zz < -5 && std::abs(xx) <= 14) {
            if (u < bu_min) bu_min = u;
            if (u > bu_max) bu_max = u;
            has_b = true;
        }
    }
    if (has_f && has_b && fu_max >= 50 && bu_min <= 20) {
        out.f_top = std::clamp(fu_min - 5, 31, 36);
        out.f_bot = std::clamp(fu_max, 52, 63);
        out.b_top = std::clamp(bu_max + 4, 25, 28);
        out.b_bot = std::clamp(bu_min, 0, 16);
        out.custom_mesh = true;
    }
    return out;
}

ChestUvBounds query_src_chest_uv_bounds(const ri::Bytes& rom, const ri::RomFiles& files,
                                        uint32_t mesh_table_va, int idx, int bone3_slot) {
    ChestUvBounds out;
    if (!mesh_table_va || !valid_va(rom, mesh_table_va + uint32_t(idx) * 4u)) return out;
    const uint32_t p1 = r32(rom, mesh_table_va + uint32_t(idx) * 4u);
    if (!valid_va(rom, p1)) return out;
    const uint32_t p2 = r32(rom, p1);
    if (!valid_va(rom, p2 + uint32_t(bone3_slot) * 2u + 2u)) return out;
    const uint16_t m3 = r16(rom, p2 + uint32_t(bone3_slot) * 2u);
    if (!m3) return out;  // base mesh 0x843: f_top=32, f_bot=56, b_top=27, b_bot from opaque scan
    return query_mesh_chest_uv(files.get(m3));
}

// Finds a transparent (0x0000) palette entry in a CI4 palette; if all 16 entries are opaque,
// merges the two closest colours so we always have a clean transparent slot for masking.
uint8_t ensure_transparent_slot(Bytes& pal, Bytes& tex_64x32) {
    for (int i = 0; i < 16; i++) {
        if (be16(pal, size_t(i) * 2u) == 0) return uint8_t(i);
    }
    int best_a = 14, best_b = 15, best_d = 1 << 30;
    auto rgb = [&](int idx, int out[3]) {
        const uint16_t v = be16(pal, size_t(idx) * 2u);
        out[0] = (v >> 11) & 31; out[1] = (v >> 6) & 31; out[2] = (v >> 1) & 31;
    };
    for (int a = 0; a < 16; a++) {
        int ra[3]; rgb(a, ra);
        for (int b = a + 1; b < 16; b++) {
            int rb[3]; rgb(b, rb);
            const int d = (ra[0] - rb[0]) * (ra[0] - rb[0]) + (ra[1] - rb[1]) * (ra[1] - rb[1]) + (ra[2] - rb[2]) * (ra[2] - rb[2]);
            if (d < best_d) { best_d = d; best_a = a; best_b = b; }
        }
    }
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 64; x++) {
            if (get_ci4(tex_64x32, 64, x, y) == uint8_t(best_b)) set_ci4(tex_64x32, 64, x, y, uint8_t(best_a));
        }
    }
    pal[size_t(best_b) * 2u] = 0;
    pal[size_t(best_b) * 2u + 1u] = 0;
    return uint8_t(best_b);
}

// Splits a WM2000/VPW2 torso CI4 bone texture into No Mercy's paired 64x32 bone textures.
// bone 1 (pelvis 128x32)  -> NM bone 1 (left) & bone 22 (right), masked with NM's own stock Trunks/HalfTights cutout
// bone 2 (waist  128x32)  -> NM bone 2 (front, mapped from per-item waist_front_v_min..31 to NM v=7..31, 1.16x X-matched) & bone 23 (back)
// bone 3 (chest  64x64 or 128x32) -> NM bone 3 (front, WM u=27..56, masked with NM's own crewneck neck cutout 0x2015) & bone 24 (back, WM u=27..9)
void remap_torso_bone(int wm_bone, const Bytes& tex, const Bytes& pal,
                      const std::array<uint8_t, 64 * 32>* pelvis_mask,
                      const std::array<uint8_t, 64 * 32>* chest_neck_mask,
                      int waist_front_v_min,
                      const ChestUvBounds& chest_uv,
                      std::map<int, std::pair<Bytes, Bytes>>& out_nm_bones) {
    if (tex.size() < 8 || tex[2] != 0) return;
    const int sw = tex[0] + 1;
    const int sh = tex[1] + 1;
    const Bytes npal = normalize_layer_pal(pal);

    auto emit = [&](int nm_bone, Bytes&& t, const std::array<uint8_t, 64 * 32>* mask = nullptr) {
        if (t.empty()) return;
        Bytes use_pal = npal;
        if (mask) {
            bool any_masked = false;
            for (uint8_t m : *mask) if (!m) { any_masked = true; break; }
            if (any_masked) {
                const uint8_t tidx = ensure_transparent_slot(use_pal, t);
                for (int dy = 0; dy < 32; dy++) {
                    for (int dx = 0; dx < 64; dx++) {
                        if (!(*mask)[size_t(dy * 64 + dx)]) set_ci4(t, 64, dx, dy, tidx);
                    }
                }
            }
        }
        if (ci4_has_opaque_pixels(t, use_pal)) {
            out_nm_bones[nm_bone] = { std::move(use_pal), std::move(t) };
        }
    };

    if (wm_bone == 1 && sw == 128 && sh == 32) {
        emit(1,  remap_ci4_to_64x32(tex, 128, 32, [](int dx, int dy, int& sx, int& sy) { sx = 63 - dx; sy = dy; }), pelvis_mask);
        emit(22, remap_ci4_to_64x32(tex, 128, 32, [](int dx, int dy, int& sx, int& sy) { sx = 64 + dx; sy = dy; }), pelvis_mask);
    } else if (wm_bone == 2 && sw == 128 && sh == 32) {
        // NM front waist (b2) maps y=40..21 across v=7..31 (v=0..6 is above the seam);
        // map per-item WM front_v_min..31 into NM v=7..31 so hidden overlap rows (v=0..9 on tight tops) never repeat.
        // Horizontally, WM's 128-wide cylindrical waist has ~1.16x higher texel density than NM's 64-wide front/back waist.
        const int fv = std::clamp(waist_front_v_min, 0, 20);
        const int span = 31 - fv;
        emit(2,  remap_ci4_to_64x32(tex, 128, 32, [fv, span](int dx, int dy, int& sx, int& sy) {
            sx = std::clamp(int(std::lround(63.5 + (dx - 31.5) * 1.16)), 0, 127);
            sy = (dy <= 7) ? fv : fv + ((dy - 7) * span + 12) / 24;
        }));
        emit(23, remap_ci4_to_64x32(tex, 128, 32, [](int dx, int dy, int& sx, int& sy) {
            sx = (int(std::lround(127.5 + (dx - 31.5) * 1.16)) % 128 + 128) % 128;
            sy = dy;
        }));
    } else if (wm_bone == 3 && sw == 128 && sh == 32) {
        emit(3,  remap_ci4_to_64x32(tex, 128, 32, [](int dx, int dy, int& sx, int& sy) { sx = 32 + dx; sy = dy; }), chest_neck_mask);
        emit(24, remap_ci4_to_64x32(tex, 128, 32, [](int dx, int dy, int& sx, int& sy) { sx = (96 + dx) & 127; sy = dy; }));
    } else if (wm_bone == 3 && sw == 64 && sh == 64) {
        // WM2000/VPW2 64x64 90-degree over-the-shoulder shirt texture:
        // - Vertical u bounds come directly from the item's ROM m3 mesh (custom_mesh -> exact f_top..f_bot & b_top..b_bot;
        //   base mesh m3==0 -> f_top=32..f_bot=56 to hide u=57..62 overlap bleed, and b_bot from opaque scan).
        // - Horizontal v scale MUST match b2/b23 waist's 1.16x exactly so V-necks (Gangrel), vests (Godfather/Austin),
        //   chest protectors (D'Lo), ties (Mankind), zippers, and referee stripes align pixel-for-pixel across the seam!
        std::array<uint8_t, 16> op{};
        for (int i = 0; i < 16; i++) op[size_t(i)] = (i * 2 + 1 < npal.size() && be16(npal, size_t(i) * 2u) != 0) ? 1 : 0;
        auto col_has_opaque = [&](int u) -> bool {
            for (int v = 0; v < 64; v++) if (op[get_ci4(tex, 64, u, v)]) return true;
            return false;
        };
        auto row_has_opaque = [&](int v) -> bool {
            for (int u = 0; u < 64; u++) if (op[get_ci4(tex, 64, u, v)]) return true;
            return false;
        };
        // Find sheet-wide horizontal opaque span so full-width shirts with 4px unused border (v=0..3 / 60..63 on 0x981)
        // clamp cleanly onto cloth at extreme side ribs while narrow singlets keep their open armholes.
        int v_sheet_min = 0;
        while (v_sheet_min < 6 && !row_has_opaque(v_sheet_min)) v_sheet_min++;
        int v_sheet_max = 63;
        while (v_sheet_max > 57 && !row_has_opaque(v_sheet_max)) v_sheet_max--;
        if (v_sheet_min > 5) v_sheet_min = 0;
        if (v_sheet_max < 58) v_sheet_max = 63;

        int u_back_min = chest_uv.custom_mesh ? chest_uv.b_bot : 1;
        while (u_back_min < 22 && !col_has_opaque(u_back_min)) u_back_min++;
        if (u_back_min >= 22) u_back_min = 9;

        int u_front_max = chest_uv.f_bot;
        while (u_front_max > 48 && !col_has_opaque(u_front_max)) u_front_max--;
        if (u_front_max <= 48) u_front_max = 56;

        const int u_front_top = chest_uv.f_top;
        const int u_back_top  = chest_uv.b_top;
        constexpr double kTorsoHorizScale = 1.16;  // identical to b2/b23 waist for seamless chest-to-waist alignment

        emit(3,  remap_ci4_to_64x32(tex, 64, 64, [u_front_top, u_front_max, v_sheet_min, v_sheet_max](int dx, int dy, int& sx, int& sy) {
            sx = std::clamp(u_front_top + (dy * (u_front_max - u_front_top) + 15) / 31, u_front_top, u_front_max);
            sy = std::clamp(int(std::lround(31.5 - (dx - 31.5) * kTorsoHorizScale)), v_sheet_min, v_sheet_max);
        }), chest_neck_mask);
        emit(24, remap_ci4_to_64x32(tex, 64, 64, [u_back_top, u_back_min, v_sheet_min, v_sheet_max](int dx, int dy, int& sx, int& sy) {
            sx = std::clamp(u_back_top - (dy * (u_back_top - u_back_min) + 13) / 26, u_back_min, u_back_top);
            sy = std::clamp(int(std::lround(31.5 + (dx - 31.5) * kTorsoHorizScale)), v_sheet_min, v_sheet_max);
        }));
    }
}

// ---- No Mercy descriptor layer layout per category ------------------------------------------
struct NmLayerLayout {
    CawCategory cat;
    uint16_t desc_base;
    uint8_t fallback;
    std::vector<int> nm_bones;       // exact order in No Mercy's descriptor map (each entry is 4 bytes)
    bool supports_stock_colors;
};

const NmLayerLayout& nm_layout_for(C cat) {
    static const NmLayerLayout kRing   { C::RingAttire,     0x0E0, 0x00, { 1, 22, 2, 23, 3, 24, 12, 11, 7, 6, 8, 19, 16, 14, 13, 15, 5 }, true };
    static const NmLayerLayout kUpper  { C::UpperBody,      0x124, 0x7D, { 1, 22, 2, 23, 3, 24, 12, 11, 19, 16, 5 }, true };
    static const NmLayerLayout kEnt    { C::EntranceAttire, 0x150, 0x00, { 1, 22, 2, 23, 3, 24, 12, 11, 7, 6, 19, 16, 14, 13, 5, 20, 21 }, true };
    static const NmLayerLayout kElbowL { C::ElbowLeft,      0x1AC, 0x00, { 12, 11 }, true };
    static const NmLayerLayout kElbowR { C::ElbowRight,     0x1B4, 0x00, { 19, 16 }, true };
    static const NmLayerLayout kKneeL  { C::KneeLeft,       0x1BC, 0x00, { 7, 6 }, true };
    static const NmLayerLayout kKneeR  { C::KneeRight,      0x1C4, 0x00, { 14, 13 }, true };
    static const NmLayerLayout kBoots  { C::Boots,          0x1CC, 0x00, { 6, 8, 13, 15 }, true };
    static const NmLayerLayout kWrist  { C::Wrist,          0x1DC, 0x00, { 11 }, true };
    static const NmLayerLayout kMask   { C::Mask,           0x22C, 0x00, { 5, 20, 3, 24 }, false };
    switch (cat) {
    case C::RingAttire:     return kRing;
    case C::UpperBody:      return kUpper;
    case C::EntranceAttire: return kEnt;
    case C::ElbowLeft:      return kElbowL;
    case C::ElbowRight:     return kElbowR;
    case C::KneeLeft:       return kKneeL;
    case C::KneeRight:      return kKneeR;
    case C::Boots:          return kBoots;
    case C::Mask:           return kMask;
    default:                return kWrist;
    }
}

// Expected CI4 dimensions for direct-stamped No Mercy limb/boot bones.
bool nm_limb_dims(int bone, int& w, int& h) {
    switch (bone) {
    case 6: case 7: case 11: case 12: case 13: case 14: case 16: case 19:
        w = 32; h = 64; return true;
    case 8: case 15:
        w = 64; h = 32; return true;
    default:
        return false;
    }
}

void nm_expected_dims(int bone, int& w, int& h) {
    if (nm_limb_dims(bone, w, h)) return;
    if (bone == 20) { w = 32; h = 64; return; }
    w = 64; h = 32;
}

// ---- Blob store & pack accumulator ----------------------------------------------------------
struct PackBuilder {
    fs::path caw_root;
    std::map<std::string, Bytes> blobs;  // sha -> bytes (written deduplicated to blobs/<2>/<16>.bin)
    std::unordered_set<std::string> stock_hashes;

    uint32_t add_blob(CawExtPart& part, const Bytes& data, CawBlobKind kind) {
        const std::string sha = sha1_hex(data);
        blobs.emplace(sha, data);
        for (uint32_t i = 0; i < part.blobs.size(); i++) {
            if (part.blobs[i].sha == sha && part.blobs[i].kind == kind) return i;
        }
        part.blobs.push_back({ sha, kind });
        return uint32_t(part.blobs.size() - 1);
    }

    // Builds a CawSkeleton::NoMercy layered part from mapped NM bone (pal, tex) pairs.
    bool build_layer_part(CawSource src, C cat, const std::string& label, const std::string& wrestler,
                          const std::map<int, std::pair<Bytes, Bytes>>& nm_bones,
                          std::vector<CawExtPart>& out_parts,
                          std::unordered_set<std::string>& seen_hashes,
                          int& skipped_stock_dups) {
        if (nm_bones.empty()) return false;
        const NmLayerLayout& lay = nm_layout_for(cat);

        CawExtPart p;
        p.category = cat;
        p.source = src;
        p.skeleton = CawSkeleton::NoMercy;
        p.label = label;
        p.wrestler = wrestler;
        p.fallback = lay.fallback;

        // Zero the entire category layer region first so stock fallback layers never bleed through.
        p.raw.push_back({ lay.desc_base, Bytes(lay.nm_bones.size() * 4u, 0u) });
        if (cat == C::Mask) {
            // Clear stock mask_tint (0x26D) so face skin-tone offset does not corrupt custom mask palettes.
            p.raw.push_back({ 0x26Du, Bytes{ 0u } });
        }

        bool any_key = false;
        int matched = 0;
        for (size_t idx = 0; idx < lay.nm_bones.size(); idx++) {
            const int bone = lay.nm_bones[idx];
            const auto it = nm_bones.find(bone);
            if (it == nm_bones.end()) continue;
            const Bytes& pal = it->second.first;
            const Bytes& tex = it->second.second;
            if (pal.empty() || tex.empty()) continue;
            if (palette_has_key_colors(pal)) any_key = true;

            const uint32_t b_pal = add_blob(p, pal, CawBlobKind::Palette);
            const uint32_t b_tex = add_blob(p, tex, CawBlobKind::Picture);
            CawRawField rf;
            rf.offset = uint16_t(lay.desc_base + idx * 4u);
            rf.file = { CawFileRef::Blob, b_pal, 0 };
            rf.paired_pic = { CawFileRef::Blob, b_tex, 0 };
            rf.stock_colours = lay.supports_stock_colors;
            p.raw_fields.push_back(rf);
            if (!p.attach_bone) p.attach_bone = uint8_t(bone);
            matched++;
        }
        if (!matched) return false;

        p.recolor = (lay.supports_stock_colors && any_key) ? kRecolorStockParams : kRecolorNone;
        p.content_hash = part_content_hash(p);
        p.uid = std::string(category_info(cat).key) + "." + p.content_hash.substr(0, 12);

        if (stock_hashes.count(p.content_hash)) {
            skipped_stock_dups++;
            return false;
        }
        if (!seen_hashes.insert(p.content_hash).second) return false;
        out_parts.push_back(std::move(p));
        return true;
    }

    bool write_blobs() const {
        std::error_code ec;
        for (const auto& [sha, data] : blobs) {
            const fs::path p = caw_root / "blobs" / sha.substr(0, 2) / (sha.substr(0, 16) + ".bin");
            if (fs::is_regular_file(p, ec)) continue;
            try { ri::write_file(p, data); } catch (...) { return false; }
        }
        return true;
    }
};

// ---- Hash stock No Mercy parts so we never emit exact stock duplicates ----------------------
void collect_nm_stock_hashes(const ri::Bytes& nm_rom, const ri::RomFiles& nm_files,
                             std::unordered_set<std::string>& stock_hashes) {
    auto hash_table = [&](C cat, uint32_t table_va, int count) {
        const NmLayerLayout& lay = nm_layout_for(cat);
        for (int i = 0; i < count; i++) {
            if (!valid_va(nm_rom, table_va + uint32_t(i) * 4u)) break;
            const uint32_t desc_va = r32(nm_rom, table_va + uint32_t(i) * 4u);
            if (!valid_va(nm_rom, desc_va, lay.nm_bones.size() * 2u)) continue;

            CawExtPart p;
            p.category = cat;
            p.skeleton = CawSkeleton::NoMercy;
            p.raw.push_back({ lay.desc_base, Bytes(lay.nm_bones.size() * 4u, 0u) });
            if (cat == C::Mask) p.raw.push_back({ 0x26Du, Bytes{ 0u } });

            bool any_key = false;
            int matched = 0;
            for (size_t j = 0; j < lay.nm_bones.size(); j++) {
                const uint16_t pal_id = r16(nm_rom, desc_va + uint32_t(j) * 2u);
                if (!pal_id) continue;
                const Bytes* pal_p = nm_files.get(pal_id);
                const Bytes* tex_p = nm_files.get(uint32_t(pal_id) + 1u);
                if (!pal_p || !tex_p || pal_p->empty() || tex_p->size() < 8) continue;

                const int bone = lay.nm_bones[j];
                int ew = 64, eh = 32;
                nm_expected_dims(bone, ew, eh);
                const Bytes npal = normalize_layer_pal(*pal_p);
                const Bytes ntex = normalize_ci4_tex(*tex_p, ew, eh);
                if (ntex.empty() || !ci4_has_opaque_pixels(ntex, npal)) continue;
                if (palette_has_key_colors(npal)) any_key = true;

                const std::string sp = sha1_hex(npal);
                const std::string st = sha1_hex(ntex);
                uint32_t b_pal = uint32_t(p.blobs.size());
                p.blobs.push_back({ sp, CawBlobKind::Palette });
                uint32_t b_tex = uint32_t(p.blobs.size());
                p.blobs.push_back({ st, CawBlobKind::Picture });
                CawRawField rf;
                rf.offset = uint16_t(lay.desc_base + j * 4u);
                rf.file = { CawFileRef::Blob, b_pal, 0 };
                rf.paired_pic = { CawFileRef::Blob, b_tex, 0 };
                rf.stock_colours = lay.supports_stock_colors;
                p.raw_fields.push_back(rf);
                matched++;
            }
            if (!matched) continue;
            p.recolor = (lay.supports_stock_colors && any_key) ? kRecolorStockParams : kRecolorNone;
            stock_hashes.insert(part_content_hash(p));
        }
    };

    // No Mercy Rev 1 stock tables (verified against nm_globals.h / native_parts.cpp)
    hash_table(C::RingAttire,     0x8004D018u, 0x84);
    hash_table(C::UpperBody,      0x8004EC18u, 0x7D);
    hash_table(C::EntranceAttire, 0x8004F89Cu, 0x20);
    hash_table(C::Boots,          0x8004F2C8u, 0x40);
    hash_table(C::ElbowLeft,      0x8004D234u, 8);
    hash_table(C::ElbowRight,     0x8004D234u, 8);
    hash_table(C::KneeLeft,       0x8004EE4Cu, 16);
    hash_table(C::KneeRight,      0x8004EE4Cu, 16);
    hash_table(C::Wrist,          0x8004FCDCu, 8);
    hash_table(C::Mask,           0x8004EF84u, 0x20);

    // Hash stock No Mercy Faces (0x8004D254, 128 u16s: pal_id, tex = pal_id + 1)
    for (int i = 0; i < 0x80; i++) {
        if (!valid_va(nm_rom, 0x8004D254u + uint32_t(i) * 2u, 2)) break;
        const uint16_t pid = r16(nm_rom, 0x8004D254u + uint32_t(i) * 2u);
        if (!pid) continue;
        const Bytes* pal_p = nm_files.get(pid);
        const Bytes* tex_p = nm_files.get(uint32_t(pid) + 1u);
        if (!pal_p || !tex_p || tex_p->size() < 2056 || (*tex_p)[0] != 31 || (*tex_p)[1] != 63 || (*tex_p)[2] != 1) continue;
        Bytes tex(tex_p->begin(), tex_p->begin() + 2056);
        tex[0] = 31; tex[1] = 63; tex[2] = 1; tex[3] = 0; tex[4] = 1; tex[5] = 1; tex[6] = 5; tex[7] = 6;
        Bytes pal = *pal_p;
        if (pal.size() < 512) pal.resize(512, 0); else if (pal.size() > 512) pal.resize(512);
        CawExtPart p;
        p.category = C::Face;
        p.skeleton = CawSkeleton::NoMercy;
        p.blobs.push_back({ sha1_hex(pal), CawBlobKind::Palette });
        p.blobs.push_back({ sha1_hex(tex), CawBlobKind::Picture });
        CawRawField rf;
        rf.offset = 0xA4; rf.file = { CawFileRef::Blob, 0, 0 }; rf.paired_pic = { CawFileRef::Blob, 1, 0 }; rf.pic_offset = 0xA2;
        p.raw_fields.push_back(rf);
        Bytes fb(4, 0); put_be32(fb, 0, kSkelFlagKeepFacePal);
        p.raw.push_back({ uint16_t(kDescSkelFlags), std::move(fb) });
        stock_hashes.insert(part_content_hash(p));
    }
    // Hash stock No Mercy Front Hairs (0x800490AC, 64 u16s) & Facial Hairs (0x8004D528, 32 u16s)
    for (int i = 0; i < 64; i++) {
        if (!valid_va(nm_rom, 0x800490ACu + uint32_t(i) * 2u, 2)) break;
        const uint16_t tid = r16(nm_rom, 0x800490ACu + uint32_t(i) * 2u);
        if (!tid) continue;
        const Bytes* tp = nm_files.get(tid);
        if (!tp || tp->size() < 1032) continue;
        Bytes tex(tp->begin(), tp->begin() + 1032);
        tex[0] = 31; tex[1] = 63; tex[2] = 0; tex[3] = 16; tex[4] = 0; tex[5] = 0; tex[6] = 5; tex[7] = 6;
        CawExtPart p;
        p.category = C::FrontHair; p.skeleton = CawSkeleton::NoMercy;
        p.blobs.push_back({ sha1_hex(tex), CawBlobKind::Picture });
        CawRawField rf; rf.offset = 0x24Cu; rf.file = { CawFileRef::Blob, 0, 0 };
        p.raw_fields.push_back(rf);
        stock_hashes.insert(part_content_hash(p));
    }
    for (int i = 0; i < 32; i++) {
        if (!valid_va(nm_rom, 0x8004D528u + uint32_t(i) * 2u, 2)) break;
        const uint16_t tid = r16(nm_rom, 0x8004D528u + uint32_t(i) * 2u);
        if (!tid) continue;
        const Bytes* tp = nm_files.get(tid);
        if (!tp || tp->size() < 1032) continue;
        Bytes tex(tp->begin(), tp->begin() + 1032);
        tex[0] = 31; tex[1] = 63; tex[2] = 0; tex[3] = 16; tex[4] = 0; tex[5] = 0; tex[6] = 5; tex[7] = 6;
        CawExtPart p;
        p.category = C::FacialHair; p.skeleton = CawSkeleton::NoMercy;
        p.blobs.push_back({ sha1_hex(tex), CawBlobKind::Picture });
        CawRawField rf; rf.offset = 0x250u; rf.file = { CawFileRef::Blob, 0, 0 };
        p.raw_fields.push_back(rf);
        p.raw.push_back({ 0x26Cu, Bytes{ 0u } });
        stock_hashes.insert(part_content_hash(p));
    }
}

// ---- Generic WM2000/VPW2 category table extractor -------------------------------------------
struct SrcCategorySpec {
    C nm_cat;
    uint32_t ptr_table_va;
    uint32_t mesh_table_va;      // optional: per-item mesh pointer table (for exact waist front_v_min)
    int count;
    std::vector<int> src_bones;  // bone number for each u16 slot in the ROM entry
    const char* default_noun;
    const char* item_noun;
};

std::string clean_label(const std::string& s) {
    std::string out;
    bool prev_sp = true;
    for (unsigned char ch : s) {
        if (ch < 32 || ch > 126) continue;
        if (ch == ' ' || ch == '\t' || ch == '_') {
            if (!prev_sp) { out.push_back(' '); prev_sp = true; }
        } else {
            out.push_back(char(ch));
            prev_sp = false;
        }
    }
    while (!out.empty() && out.back() == ' ') out.pop_back();
    return title_case(out);
}

void extract_source_rom(PackBuilder& pb,
                        CawSource source,
                        const ri::Bytes& rom,
                        const ri::RomFiles& files,
                        const std::vector<SrcCategorySpec>& specs,
                        const std::map<std::pair<C, int>, std::pair<std::string, std::string>>& roster_names,
                        const std::array<uint8_t, 64 * 32>& trunks_pelvis_mask,
                        const std::array<uint8_t, 64 * 32>& shorts_pelvis_mask,
                        const std::array<uint8_t, 64 * 32>& chest_neck_mask,
                        std::vector<CawExtPart>& out_parts,
                        std::unordered_set<std::string>& seen_hashes,
                        int& skipped_stock_dups) {
    for (const SrcCategorySpec& sp : specs) {
        std::map<std::string, int> name_counts;
        for (int idx = 1; idx < sp.count; idx++) {
            if (!valid_va(rom, sp.ptr_table_va + uint32_t(idx) * 4u)) break;
            const uint32_t entry_va = r32(rom, sp.ptr_table_va + uint32_t(idx) * 4u);
            if (!valid_va(rom, entry_va, sp.src_bones.size() * 2u)) continue;

            // Classify RingAttire / lower-body pelvis mask matching No Mercy's own stock ROM rules:
            // - Long pants / knee shorts (has shins b6/b13, OR thigh b7/b14 opaque down to row >= 28):
            //   pelvis is 100% SOLID (nullptr) — applying 0x1814's inner-thigh cutout causes triangular skin holes on pants!
            // - Short tights (no shins, flat thigh hem rows 19..27): use NM Half Tights mask (0x1814).
            // - High-cut trunks (no thighs, OR jagged diagonal hip-flap b7 with full_rows < 14 && partial_rows >= 6):
            //   use NM Trunks mask (0x1806) and omit the jagged diagonal b7/b14 hip flap.
            bool has_thighs = false;
            bool has_shins = false;
            int bone2_slot = -1;
            int bone3_slot = -1;
            int thigh_last_op = -1;
            int thigh_full_rows = 0;
            int thigh_partial_rows = 0;
            for (size_t j = 0; j < sp.src_bones.size(); j++) {
                const int sb = sp.src_bones[j];
                const uint16_t pid = r16(rom, entry_va + uint32_t(j) * 2u);
                if (sb == 2) bone2_slot = int(j);
                if (sb == 3) bone3_slot = int(j);
                if (!pid) continue;
                if (sb == 6 || sb == 13) has_shins = true;
                if (sb == 7 || sb == 14) {
                    has_thighs = true;
                    if (thigh_last_op < 0) {
                        const Bytes* pp = files.get(pid);
                        const Bytes* tp = files.get(uint32_t(pid) + 1u);
                        if (pp && tp && tp->size() >= 8 && (*tp)[2] == 0) {
                            const int tw = (*tp)[0] + 1, th = (*tp)[1] + 1;
                            if (tw == 32 && th == 64 && tp->size() >= 8 + size_t(tw) * size_t(th) / 2) {
                                std::array<uint8_t, 16> op{};
                                for (int k = 0; k < 16; k++) op[size_t(k)] = (size_t(k) * 2u + 1u < pp->size() && be16(*pp, size_t(k) * 2u) != 0) ? 1 : 0;
                                for (int y = 0; y < th; y++) {
                                    int cnt = 0;
                                    for (int x = 0; x < tw; x++) if (op[get_ci4(*tp, tw, x, y)]) cnt++;
                                    if (cnt > 0) {
                                        thigh_last_op = y;
                                        if (cnt >= tw - 2) thigh_full_rows++;
                                        else thigh_partial_rows++;
                                    }
                                }
                            }
                        }
                    }
                }
            }
            const bool drop_diag_trunk_thigh = (!has_shins && has_thighs && thigh_last_op >= 0 && thigh_last_op <= 19 &&
                                                thigh_full_rows < 14 && thigh_partial_rows >= 6);
            const std::array<uint8_t, 64 * 32>* pelvis_mask = nullptr;
            if (has_shins || (has_thighs && thigh_last_op >= 28)) {
                pelvis_mask = nullptr;                // long pants / full tights / knee shorts: 100% solid pelvis
            } else if (has_thighs && !drop_diag_trunk_thigh) {
                pelvis_mask = &shorts_pelvis_mask;    // short tights (rows 19..27): NM Half Tights cutout 0x1814
            } else {
                pelvis_mask = &trunks_pelvis_mask;    // trunks / briefs: NM Trunks cutout 0x1806
            }
            const int waist_fv = (bone2_slot >= 0) ? query_src_waist_front_v_min(rom, files, sp.mesh_table_va, idx, bone2_slot) : 10;
            const ChestUvBounds chest_uv = (bone3_slot >= 0) ? query_src_chest_uv_bounds(rom, files, sp.mesh_table_va, idx, bone3_slot) : ChestUvBounds{};

            std::map<int, std::pair<Bytes, Bytes>> nm_bones;
            for (size_t j = 0; j < sp.src_bones.size(); j++) {
                const uint16_t pal_id = r16(rom, entry_va + uint32_t(j) * 2u);
                if (!pal_id) continue;
                const Bytes* pal_p = files.get(pal_id);
                const Bytes* tex_p = files.get(uint32_t(pal_id) + 1u);
                if (!pal_p || !tex_p || pal_p->empty() || tex_p->size() < 8) continue;

                const int wm_bone = sp.src_bones[j];
                if (drop_diag_trunk_thigh && (wm_bone == 7 || wm_bone == 14)) continue;
                if (wm_bone == 1 || wm_bone == 2 || wm_bone == 3) {
                    remap_torso_bone(wm_bone, *tex_p, *pal_p, pelvis_mask, &chest_neck_mask, waist_fv, chest_uv, nm_bones);
                } else {
                    int ew = 0, eh = 0;
                    if (!nm_limb_dims(wm_bone, ew, eh)) continue;
                    const Bytes npal = normalize_layer_pal(*pal_p);
                    const Bytes ntex = normalize_ci4_tex(*tex_p, ew, eh);
                    if (!ntex.empty() && ci4_has_opaque_pixels(ntex, npal)) {
                        nm_bones[wm_bone] = { npal, ntex };
                    }
                }
            }

            if (nm_bones.empty()) continue;

            // For single-slot mirrored categories (ElbowRight uses R bones [19,16], KneeRight uses [14,13])
            // when source table only lists L bones ([12,11] or [7,6]):
            if (sp.nm_cat == C::ElbowRight && nm_bones.count(12) && !nm_bones.count(19)) {
                nm_bones[19] = nm_bones[12]; nm_bones.erase(12);
            }
            if (sp.nm_cat == C::ElbowRight && nm_bones.count(11) && !nm_bones.count(16)) {
                nm_bones[16] = nm_bones[11]; nm_bones.erase(11);
            }
            if (sp.nm_cat == C::KneeRight && nm_bones.count(7) && !nm_bones.count(14)) {
                nm_bones[14] = nm_bones[7]; nm_bones.erase(7);
            }
            if (sp.nm_cat == C::KneeRight && nm_bones.count(6) && !nm_bones.count(13)) {
                nm_bones[13] = nm_bones[6]; nm_bones.erase(6);
            }

            std::string label;
            std::string wrestler;
            const auto nit = roster_names.find({ sp.nm_cat, idx });
            if (nit != roster_names.end() && !nit->second.first.empty()) {
                wrestler = nit->second.second;
                const std::string base = clean_label(nit->second.first) + " " + sp.item_noun;
                const int n = ++name_counts[base];
                label = (n > 1) ? (base + " " + std::to_string(n)) : base;
            } else {
                char buf[64];
                std::snprintf(buf, sizeof buf, "%s %02d", sp.default_noun, idx);
                label = buf;
            }

            pb.build_layer_part(source, sp.nm_cat, label, wrestler, nm_bones, out_parts, seen_hashes, skipped_stock_dups);
        }
    }
}

// Mirrors an AKI97 half-face 32x64 CI8 texture (x=0..15 ear/side, x=16..31 right half of face
// with nose/mouth centerline at x=31) into a full front-on 32x64 No Mercy face texture.
static void mirror_half_face_ci8(Bytes& tex) {
    if (tex.size() < 2056) return;
    Bytes src = tex;
    for (int y = 0; y < 64; y++) {
        const size_t row = 8u + size_t(y) * 32u;
        for (int dx = 0; dx < 16; dx++) {
            const uint8_t px = src[row + size_t(16 + dx)];
            tex[row + size_t(dx)] = px;
            tex[row + size_t(31 - dx)] = px;
        }
    }
}

static bool needs_half_face_mirror(CawSource src, const std::string& sid) {
    if (src == CawSource::VPW64 || src == CawSource::WorldTour) return true;
    if (src == CawSource::Revenge && (sid == "rey_mysterio" || sid == "ultimo_dragon")) return true;
    return false;
}

// ---- Standalone 32x64 CI8 Face extractor from imported wrestler folders ---------------------
void extract_standalone_faces(PackBuilder& pb,
                              const fs::path& wrestlers_root,
                              std::map<CawSource, std::vector<CawExtPart>>& by_source,
                              std::unordered_set<std::string>& seen_hashes) {
    std::error_code ec;
    if (!fs::is_directory(wrestlers_root, ec)) return;

    std::vector<fs::path> todo = { wrestlers_root };
    std::map<std::pair<CawSource, std::string>, int> name_counts;

    while (!todo.empty()) {
        const fs::path dir = todo.back();
        todo.pop_back();
        std::vector<fs::path> subs;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code e2;
            if (!it->is_directory(e2)) continue;
            const std::string fn = it->path().filename().generic_string();
            if (fn.empty() || fn[0] == '_' || fn[0] == '.' || fn == "model" || fn == "moves") continue;
            subs.push_back(it->path());
        }
        std::sort(subs.begin(), subs.end(), std::greater<>());
        todo.insert(todo.end(), subs.begin(), subs.end());

        if (!fs::is_regular_file(dir / "wrestler.json", ec) || !fs::is_regular_file(dir / "model" / "model.json", ec)) continue;

        Bytes wj_bytes;
        if (!read_file(dir / "wrestler.json", wj_bytes)) continue;
        ri::ojson wj;
        try { wj = ri::ojson::parse(std::string(wj_bytes.begin(), wj_bytes.end())); } catch (...) { continue; }
        if (!wj.is_object()) continue;

        std::string sid = wj.contains("string_id") && wj["string_id"].is_string() ? wj["string_id"].get<std::string>() : dir.filename().generic_string();
        std::string name;
        if (wj.contains("short_name") && wj["short_name"].is_string()) name = wj["short_name"].get<std::string>();
        if (name.empty() && wj.contains("name") && wj["name"].is_string()) name = wj["name"].get<std::string>();
        if (name.empty()) name = sid;

        CawSource src = CawSource::Custom;
        if (wj.contains("source") && wj["source"].is_object()) {
            const auto& so = wj["source"];
            std::string game;
            if (so.contains("game") && so["game"].is_string()) game = so["game"].get<std::string>();
            else if (so.contains("looks_and_model") && so["looks_and_model"].is_object() &&
                     so["looks_and_model"].contains("game") && so["looks_and_model"]["game"].is_string()) {
                game = so["looks_and_model"]["game"].get<std::string>();
            }
            src = source_from_game_name(game);
        }
        if (src == CawSource::NoMercy || src == CawSource::NoMercyPlus) continue;

        // Parse model.json directly and read ONLY the 2 face files (0xA2/0xA4 or 0x2A/0x2C)
        // instead of loading all ~80 mesh/texture/palette blobs per wrestler.
        const fs::path mdir = dir / "model";
        Bytes mj_bytes;
        if (!read_file(mdir / "model.json", mj_bytes)) continue;
        ri::ojson mj;
        try { mj = ri::ojson::parse(std::string(mj_bytes.begin(), mj_bytes.end())); } catch (...) { continue; }
        if (!mj.is_object() || !mj.contains("files") || !mj["files"].is_array() ||
            !mj.contains("costumes") || !mj["costumes"].is_array()) continue;
        const auto& mfiles = mj["files"];
        const auto& mcostumes = mj["costumes"];

        std::map<int, Bytes> file_cache;
        auto read_mfile = [&](int idx) -> const Bytes* {
            if (idx < 0 || size_t(idx) >= mfiles.size() || !mfiles[size_t(idx)].is_string()) return nullptr;
            auto it = file_cache.find(idx);
            if (it != file_cache.end()) return &it->second;
            const std::string rel = mfiles[size_t(idx)].get<std::string>();
            if (rel.empty() || rel.find("..") != std::string::npos || rel.find(':') != std::string::npos || rel[0] == '/' || rel[0] == '\\') return nullptr;
            Bytes b;
            if (!read_file(mdir / fs::path(rel), b)) return nullptr;
            return &file_cache.emplace(idx, std::move(b)).first->second;
        };

        for (size_t c = 0; c < mcostumes.size() && c < 4; c++) {
            const auto& co = mcostumes[c];
            if (!co.is_object() || !co.contains("fields") || !co["fields"].is_array()) continue;
            std::map<int, int> fmap;
            for (const auto& f : co["fields"]) {
                if (f.is_array() && f.size() == 2) fmap[f[0].get<int>()] = f[1].get<int>();
            }
            // WM2000/VPW2/BaddBlood keep the 32x64 CI8 face at part 20 (0xA2 tex, 0xA4 pal);
            // Revenge/WorldTour/VPW64 keep the face at part 5 (0x2A tex, 0x2C pal), while part 20
            // in Revenge is the side-of-head/ear texture (with a solid black bottom half) and MUST NOT be used!
            const bool is_aki97_layout = (src == CawSource::Revenge || src == CawSource::VPW64 || src == CawSource::WorldTour);
            const Bytes *raw_tex = nullptr, *raw_pal = nullptr;
            auto try_pair = [&](int to, int po) -> bool {
                auto it_t = fmap.find(to), it_p = fmap.find(po);
                if (it_t == fmap.end() || it_p == fmap.end()) return false;
                const Bytes* t = read_mfile(it_t->second);
                const Bytes* p = read_mfile(it_p->second);
                if (t && p && t->size() >= 2056 && (*t)[0] == 31 && (*t)[1] == 63 && (*t)[2] == 1 && !p->empty()) {
                    raw_tex = t; raw_pal = p; return true;
                }
                return false;
            };
            if (is_aki97_layout) {
                if (!try_pair(0x2A, 0x2C)) continue;
            } else {
                if (!try_pair(0xA2, 0xA4)) continue;
            }

            Bytes tex(raw_tex->begin(), raw_tex->begin() + 2056);
            tex[0] = 31; tex[1] = 63; tex[2] = 1; tex[3] = 0;
            tex[4] = 1;  tex[5] = 1;  tex[6] = 5; tex[7] = 6;
            if (needs_half_face_mirror(src, sid)) {
                mirror_half_face_ci8(tex);
            }

            Bytes pal = *raw_pal;
            if (pal.size() < 512) pal.resize(512, 0);
            else if (pal.size() > 512) pal.resize(512);

            CawExtPart p;
            p.category = C::Face;
            p.source = src;
            p.skeleton = CawSkeleton::NoMercy;
            p.wrestler = sid;
            p.costume = int(c);
            p.fallback = 0;
            p.recolor = kRecolorNone;
            p.attach_bone = 20;

            const uint32_t b_pal = pb.add_blob(p, pal, CawBlobKind::Palette);
            const uint32_t b_tex = pb.add_blob(p, tex, CawBlobKind::Picture);

            // Write ONLY 0xA4 (face pal) and 0xA2 (face tex = pal + 1); leave 0xA0 (head/hair mesh) intact!
            CawRawField rf;
            rf.offset = 0xA4;
            rf.file = { CawFileRef::Blob, b_pal, 0 };
            rf.paired_pic = { CawFileRef::Blob, b_tex, 0 };
            rf.pic_offset = 0xA2;
            p.raw_fields.push_back(rf);

            // Preserve imported CI8 face palette rows across all 8 No Mercy skin tones.
            Bytes flag_bytes(4, 0);
            put_be32(flag_bytes, 0, kSkelFlagKeepFacePal);
            p.raw.push_back({ uint16_t(kDescSkelFlags), std::move(flag_bytes) });

            p.content_hash = part_content_hash(p);
            if (!seen_hashes.insert(p.content_hash).second) continue;
            p.uid = "face." + p.content_hash.substr(0, 12);

            const std::string base = clean_label(name) + " Face";
            const int n = ++name_counts[{ src, base }];
            p.label = (n > 1) ? (base + " " + std::to_string(n)) : base;
            by_source[src].push_back(std::move(p));
        }
    }
}

// ---- Baked AKI model -> Mix-and-Match No Mercy CAW extractor --------------------------------
// Extracts standalone, skin-keyed mix-and-match No Mercy CAW layers (Upper Body, Ring Attire,
// Boots, Knee Pads, Elbow Pads, Wrists, plus Faces for built-in Revenge legends) from Revenge,
// VPW64, World Tour, and Badd Blood wrestler models.
struct BakedBone {
    const Bytes* tex = nullptr;
    const Bytes* pal = nullptr;
    const Bytes* mesh = nullptr;
};

struct KeyedCi4 {
    Bytes tex;
    Bytes pal;
    int w = 0;
    int h = 0;
    double cloth_frac = 0.0;
};

void rgb_to_hsv_255(double r, double g, double b, double& h, double& s, double& v) {
    r /= 255.0; g /= 255.0; b /= 255.0;
    const double mx = std::max({ r, g, b });
    const double mn = std::min({ r, g, b });
    v = mx;
    const double d = mx - mn;
    s = (mx > 1e-6) ? (d / mx) : 0.0;
    if (d < 1e-6) { h = 0.0; return; }
    if (mx == r)      h = 60.0 * std::fmod(((g - b) / d) + 6.0, 6.0);
    else if (mx == g) h = 60.0 * (((b - r) / d) + 2.0);
    else              h = 60.0 * (((r - g) / d) + 4.0);
}

// Inclusive AKI human skin-tone detector covering pale, olive, tan, and rich dark-brown
// wrestlers (e.g. Abdullah, Ali, Bruiser Brody, Booker T, Stevie Ray) while rejecting bright
// red/orange/yellow clothing (e.g. red pants (255,8,8) or yellow tights (255,230,0)).
bool is_aki_skin_color(int r, int g, int b, bool strict) {
    if (ri::wm_skin(r, g, b)) {
        if (!strict) return true;
        double h = 0, s = 0, v = 0;
        rgb_to_hsv_255(r, g, b, h, s, v);
        return h >= 6.0 && h <= 42.0 && s >= 0.14 && s <= 0.78 && v >= 0.24;
    }
    // Deep / dark brown human skin ramp (r > g > b, warm brown hue 16..38 deg, mid-low luminance)
    if (r < 72 || r > 210 || g < 32 || r <= g || g <= b || (r - b) < 28) return false;
    if (g * 100 < r * 40 || g * 100 > r * 78) return false;  // excludes pure red (g/r < 0.40) and yellow (g/r > 0.78)
    double h = 0, s = 0, v = 0;
    rgb_to_hsv_255(r, g, b, h, s, v);
    return h >= 16.0 && h <= 38.0 && s >= 0.35 && v >= 0.28 && v <= 0.82;
}

// Calibrates this costume's own skin RGB tone from its barest body parts (or face fallback).
std::optional<std::array<double, 3>> calibrate_costume_skin(const std::map<int, BakedBone>& bones) {
    auto scan = [&](bool strict) -> std::optional<std::array<double, 3>> {
        double fa[3] = { 0, 0, 0 }, ha[3] = { 0, 0, 0 };
        size_t fn = 0, hn = 0;
        for (int k : { 1, 2, 3, 6, 7, 11, 12, 13, 14, 16, 19 }) {
            const auto it = bones.find(k);
            if (it == bones.end() || !it->second.tex || !it->second.pal) continue;
            const Bytes& tex = *it->second.tex;
            const Bytes& pal = *it->second.pal;
            if (tex.size() < 8 || pal.size() < 2) continue;
            const auto px = ri::tex_pixels(tex);
            if (px.empty()) continue;
            const size_t np = pal.size() / 2;
            std::vector<std::array<int, 3>> cs(np);
            std::vector<uint8_t> is_sk(np, 0);
            for (size_t i = 0; i < np; i++) {
                const uint16_t v = be16(pal, i * 2);
                if ((v & 1u) == 0u) continue;
                cs[i] = ri::rgb5551(v);
                is_sk[i] = is_aki_skin_color(cs[i][0], cs[i][1], cs[i][2], strict) ? 1 : 0;
            }
            double acc[3] = { 0, 0, 0 };
            size_t n = 0;
            for (int idx : px) {
                if (idx >= 0 && size_t(idx) < np && is_sk[size_t(idx)]) {
                    acc[0] += cs[size_t(idx)][0];
                    acc[1] += cs[size_t(idx)][1];
                    acc[2] += cs[size_t(idx)][2];
                    n++;
                }
            }
            const double frac = double(n) / double(px.size());
            if (frac >= 0.85) { for (int j = 0; j < 3; j++) fa[j] += acc[j]; fn += n; }
            if (frac >= 0.40) { for (int j = 0; j < 3; j++) ha[j] += acc[j]; hn += n; }
        }
        if (fn > 0) return std::array<double, 3>{ fa[0] / fn, fa[1] / fn, fa[2] / fn };
        if (hn > 0) return std::array<double, 3>{ ha[0] / hn, ha[1] / hn, ha[2] / hn };
        return std::nullopt;
    };
    if (auto s = scan(true)) return s;
    // Fallback to face/head skin pixels (parts 4, 5, 20)
    {
        double acc[3] = { 0, 0, 0 };
        size_t n = 0;
        for (int k : { 4, 5, 20 }) {
            const auto it = bones.find(k);
            if (it == bones.end() || !it->second.tex || !it->second.pal) continue;
            const Bytes& tex = *it->second.tex;
            const Bytes& pal = *it->second.pal;
            if (tex.size() < 8 || pal.size() < 2) continue;
            const auto px = ri::tex_pixels(tex);
            const size_t np = pal.size() / 2;
            for (int idx : px) {
                if (idx < 0 || size_t(idx) >= np) continue;
                const uint16_t v = be16(pal, size_t(idx) * 2u);
                if ((v & 1u) == 0u) continue;
                const auto c = ri::rgb5551(v);
                if (is_aki_skin_color(c[0], c[1], c[2], true)) {
                    acc[0] += c[0]; acc[1] += c[1]; acc[2] += c[2]; n++;
                }
            }
        }
        if (n >= 120) return std::array<double, 3>{ acc[0] / n, acc[1] / n, acc[2] / n };
    }
    return scan(false);
}

bool entry_matches_skin(uint16_t rgb5551_val, const std::optional<std::array<double, 3>>& own_skin) {
    if ((rgb5551_val & 1u) == 0u) return true;  // already transparent
    if (!own_skin) return false;
    const auto c = ri::rgb5551(rgb5551_val);
    const std::array<double, 3> cd{ double(c[0]), double(c[1]), double(c[2]) };
    if (ri::deep_skin(cd, *own_skin)) return true;
    if (!is_aki_skin_color(c[0], c[1], c[2], false)) return false;
    double h = 0, s = 0, v = 0, oh = 0, os = 0, ov = 0;
    rgb_to_hsv_255(cd[0], cd[1], cd[2], h, s, v);
    rgb_to_hsv_255((*own_skin)[0], (*own_skin)[1], (*own_skin)[2], oh, os, ov);
    double dh = std::fabs(h - oh);
    if (dh > 180.0) dh = 360.0 - dh;
    return dh <= 13.0 && std::fabs(s - os) <= 0.24 && v >= ov * 0.40 && v <= ov * 1.45;
}

// Keys out this costume's skin tone to transparent index 0 and packs the remaining clothing
// pixels into a clean CI4 texture + 64-byte palette (handles both CI4 and CI8 input textures).
KeyedCi4 key_out_skin_to_ci4(const Bytes& src_tex, const Bytes& src_pal,
                             const std::optional<std::array<double, 3>>& own_skin) {
    KeyedCi4 out;
    if (src_tex.size() < 8 || src_pal.size() < 2) return out;
    const int w = src_tex[0] + 1;
    const int h = src_tex[1] + 1;
    if (w <= 0 || h <= 0 || (w & 1) != 0) return out;
    const auto px = ri::tex_pixels(src_tex);
    if (px.size() < size_t(w) * size_t(h)) return out;
    const size_t np = src_pal.size() / 2;

    std::vector<uint8_t> is_trans(np, 1);
    std::vector<uint16_t> raw_col(np, 0);
    for (size_t i = 0; i < np; i++) {
        raw_col[i] = be16(src_pal, i * 2u);
        is_trans[i] = entry_matches_skin(raw_col[i], own_skin) ? 1 : 0;
    }

    // Collect distinct opaque non-skin colors referenced by pixels (with pixel weights).
    struct ColBucket {
        uint16_t col;
        int r, g, b;
        size_t count;
        std::vector<size_t> src_indices;
    };
    std::vector<ColBucket> buckets;
    std::map<uint16_t, size_t> col_to_bucket;
    std::vector<size_t> src_counts(np, 0);
    for (size_t i = 0; i < size_t(w) * size_t(h); i++) {
        const int idx = px[i];
        if (idx >= 0 && size_t(idx) < np) src_counts[size_t(idx)]++;
    }
    for (size_t i = 0; i < np; i++) {
        if (!src_counts[i] || is_trans[i]) continue;
        const uint16_t c = raw_col[i];
        auto it = col_to_bucket.find(c);
        if (it != col_to_bucket.end()) {
            buckets[it->second].count += src_counts[i];
            buckets[it->second].src_indices.push_back(i);
        } else {
            const auto rgb = ri::rgb5551(c);
            col_to_bucket[c] = buckets.size();
            buckets.push_back({ c, rgb[0], rgb[1], rgb[2], src_counts[i], { i } });
        }
    }
    if (buckets.empty()) return out;

    // Reduce to at most 15 opaque colors so index 0 is ALWAYS transparent 0x0000.
    while (buckets.size() > 15) {
        size_t ba = 0, bb = 1;
        int best_d = 1 << 30;
        for (size_t a = 0; a < buckets.size(); a++) {
            for (size_t b = a + 1; b < buckets.size(); b++) {
                const int dr = buckets[a].r - buckets[b].r;
                const int dg = buckets[a].g - buckets[b].g;
                const int db = buckets[a].b - buckets[b].b;
                const int d = dr * dr + dg * dg + db * db;
                if (d < best_d) { best_d = d; ba = a; bb = b; }
            }
        }
        // Keep the higher-count bucket's color
        if (buckets[bb].count > buckets[ba].count) std::swap(ba, bb);
        buckets[ba].count += buckets[bb].count;
        buckets[ba].src_indices.insert(buckets[ba].src_indices.end(),
                                       buckets[bb].src_indices.begin(), buckets[bb].src_indices.end());
        buckets.erase(buckets.begin() + ptrdiff_t(bb));
    }

    std::vector<uint8_t> remap(np, 0);
    out.pal.assign(64, 0);
    for (size_t i = 0; i < buckets.size(); i++) {
        const uint8_t ci4_idx = uint8_t(i + 1);
        out.pal[size_t(ci4_idx) * 2u]      = uint8_t(buckets[i].col >> 8);
        out.pal[size_t(ci4_idx) * 2u + 1u] = uint8_t(buckets[i].col & 0xFFu);
        for (size_t si : buckets[i].src_indices) remap[si] = ci4_idx;
    }

    const size_t body = size_t(w) * size_t(h) / 2;
    out.tex.assign(8 + body, 0);
    out.tex[0] = uint8_t(w - 1);
    out.tex[1] = uint8_t(h - 1);
    out.tex[2] = 0;
    out.tex[3] = 32;
    out.tex[4] = 1;
    out.tex[5] = 1;
    out.tex[6] = log2_pow2(w);
    out.tex[7] = log2_pow2(h);

    size_t op_cnt = 0;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            const int idx = px[size_t(y) * size_t(w) + size_t(x)];
            const uint8_t v = (idx >= 0 && size_t(idx) < np) ? remap[size_t(idx)] : 0;
            if (v) op_cnt++;
            set_ci4(out.tex, w, x, y, v);
        }
    }
    out.w = w;
    out.h = h;
    out.cloth_frac = double(op_cnt) / double(size_t(w) * size_t(h));
    return out;
}

// Expands a VPW64 mirrored 64x32 torso CI4 texture (back=0, side=32, front=63) into a standard
// 128x32 cylindrical CI4 texture (back=0/127, sides=32/95, front=63/64).
Bytes expand_mirrored_64x32_to_128x32(const Bytes& src) {
    if (src.size() < 8 + 64 * 32 / 2 || src[0] != 63 || src[1] != 31 || src[2] != 0) return {};
    Bytes dst(8 + 128 * 32 / 2, 0);
    dst[0] = 127; dst[1] = 31; dst[2] = 0; dst[3] = 32;
    dst[4] = 0;   dst[5] = 1;  dst[6] = 7; dst[7] = 5;
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 64; x++) {
            const uint8_t v = get_ci4(src, 64, x, y);
            set_ci4(dst, 128, x, y, v);
            set_ci4(dst, 128, 127 - x, y, v);
        }
    }
    return dst;
}

// Remaps a World Tour / VPW64 64x64 merged foot texture (left half x=0..31: boot upper/laces;
// right half x=32..63: sole) onto No Mercy's 64x32 boot texture.
Bytes remap_wt_boot_64x64_to_64x32(const Bytes& src) {
    if (src.size() < 8 + 64 * 64 / 2 || src[0] != 63 || src[1] != 63 || src[2] != 0) return {};
    return remap_ci4_to_64x32(src, 64, 64, [](int dx, int dy, int& sx, int& sy) {
        if (dy >= 28) {
            sx = 36 + (dx * 24) / 64;
            sy = 16 + ((dy - 28) * 32) / 4;
        } else {
            // Left half: x=15..16 is laces/top center, x=0 is outer bottom; y=8..56 runs toe->heel.
            sy = 8 + (dx * 48) / 63;
            sx = 15 - (dy * 15) / 27;
        }
    });
}

// Returns a copy of a 32x64 CI4 limb texture with all rows outside [y_lo, y_hi] cleared to 0.
Bytes crop_ci4_32x64_rows(const Bytes& src, int y_lo, int y_hi) {
    if (src.size() < 8 + 32 * 64 / 2 || src[0] != 31 || src[1] != 63 || src[2] != 0) return {};
    Bytes dst = src;
    for (int y = 0; y < 64; y++) {
        if (y >= y_lo && y <= y_hi) continue;
        for (int x = 0; x < 32; x++) set_ci4(dst, 32, x, y, 0);
    }
    return dst;
}

// Counts opaque pixels (index != 0) per row on a 32x64 skin-keyed CI4 limb texture.
std::array<int, 64> limb_row_counts(const Bytes& tex) {
    std::array<int, 64> cnt{};
    if (tex.size() < 8 + 32 * 64 / 2 || tex[0] != 31 || tex[1] != 63 || tex[2] != 0) return cnt;
    for (int y = 0; y < 64; y++) {
        int c = 0;
        for (int x = 0; x < 32; x++) if (get_ci4(tex, 32, x, y) != 0) c++;
        cnt[size_t(y)] = c;
    }
    return cnt;
}

// Finds the first bare-skin gap of >= min_run consecutive bare rows (count < 5) inside [y_start, y_end].
bool find_bare_gap(const std::array<int, 64>& cnt, int y_start, int y_end, int min_run,
                   int& gap_start, int& gap_end) {
    int run = 0;
    for (int y = y_start; y <= y_end; y++) {
        if (cnt[size_t(y)] < 5) {
            if (run == 0) gap_start = y;
            run++;
            if (run >= min_run) {
                gap_end = y;
                while (gap_end + 1 <= y_end && cnt[size_t(gap_end + 1)] < 5) gap_end++;
                return true;
            }
        } else {
            run = 0;
        }
    }
    return false;
}

// Extracts mix-and-match Upper Body, Ring Attire, Boots, Knee Pads, Elbow Pads, and Wrists
// from one baked AKI wrestler costume (Revenge, VPW64, World Tour, or Badd Blood).
void extract_baked_aki_costume(PackBuilder& pb,
                               CawSource src,
                               const std::string& disp_name,
                               const std::string& sid,
                               const std::map<int, BakedBone>& bones,
                               const std::array<uint8_t, 64 * 32>& trunks_pelvis_mask,
                               const std::array<uint8_t, 64 * 32>& shorts_pelvis_mask,
                               const std::array<uint8_t, 64 * 32>& chest_neck_mask,
                               std::vector<CawExtPart>& out_parts,
                               std::unordered_set<std::string>& seen_hashes,
                               std::map<std::pair<CawSource, std::string>, int>& name_counts,
                               int& skipped_stock_dups) {
    const auto own_skin = calibrate_costume_skin(bones);

    std::map<int, KeyedCi4> keyed;
    bool tan_tights_pelvis = false;
    for (int k : { 1, 2, 3, 6, 7, 8, 11, 12, 13, 14, 15, 16, 19 }) {
        const auto it = bones.find(k);
        if (it == bones.end() || !it->second.tex || !it->second.pal) continue;
        // Boots (8, 15) should NOT have skin keyed out unless the foot is actually barefoot (>65% skin).
        if (k == 8 || k == 15) {
            KeyedCi4 probe = key_out_skin_to_ci4(*it->second.tex, *it->second.pal, own_skin);
            if (probe.cloth_frac < 0.35) continue;  // barefoot wrestler
            // Re-pack without skin keying so tan/brown leather boots stay 100% solid.
            keyed[k] = key_out_skin_to_ci4(*it->second.tex, *it->second.pal, std::nullopt);
            continue;
        }
        KeyedCi4 kc = key_out_skin_to_ci4(*it->second.tex, *it->second.pal, own_skin);
        // Pelvis safety guard: wrestlers are NEVER naked on p1! If skin keying removed >55% of p1
        // (e.g. Buff Bagwell's tan/gold tights Attire 4), keep p1 opaque and mark tan_tights_pelvis.
        if (k == 1 && kc.cloth_frac < 0.45) {
            tan_tights_pelvis = true;
            kc = key_out_skin_to_ci4(*it->second.tex, *it->second.pal, std::nullopt);
        }
        if (!kc.tex.empty() && kc.cloth_frac > 0.02) {
            keyed[k] = std::move(kc);
        }
    }
    // If pelvis wore tan/gold tights, also keep legs (7, 14, 6, 13) un-keyed if they were mostly erased
    // AND share the pelvis's non-skin stripe/cloth palette (like Bagwell Attire 4).
    if (tan_tights_pelvis) {
        for (int leg : { 7, 14, 6, 13 }) {
            const auto it = bones.find(leg);
            if (it == bones.end() || !it->second.tex || !it->second.pal) continue;
            if (!keyed.count(leg) || keyed[leg].cloth_frac < 0.45) {
                // Only preserve if the un-keyed texture has some non-skin detail (stripes/shading) or matching tights
                KeyedCi4 raw_leg = key_out_skin_to_ci4(*it->second.tex, *it->second.pal, std::nullopt);
                if (keyed.count(leg) && keyed[leg].cloth_frac >= 0.05) {
                    keyed[leg] = std::move(raw_leg);
                }
            }
        }
    }

    auto make_label = [&](const char* noun) -> std::string {
        const std::string base = clean_label(disp_name) + " " + noun;
        const int n = ++name_counts[{ src, base }];
        return (n > 1) ? (base + " " + std::to_string(n)) : base;
    };

    auto get_torso_tex = [&](int k) -> Bytes {
        auto it = keyed.find(k);
        if (it == keyed.end()) return {};
        if (it->second.w == 64 && it->second.h == 32) return expand_mirrored_64x32_to_128x32(it->second.tex);
        return it->second.tex;
    };

    const int waist_fv = bones.count(2) ? query_mesh_waist_v_min(bones.at(2).mesh) : 10;
    const ChestUvBounds chest_uv = bones.count(3) ? query_mesh_chest_uv(bones.at(3).mesh) : ChestUvBounds{};

    const double chest_cloth = keyed.count(3) ? keyed[3].cloth_frac : 0.0;
    const double waist_cloth = keyed.count(2) ? keyed[2].cloth_frac : 0.0;

    // ---- 1) UPPER BODY (shirts, vests, singlets, bodysuits, rib tape) ----
    if (chest_cloth >= 0.16 || (chest_cloth < 0.16 && waist_cloth >= 0.32)) {
        std::map<int, std::pair<Bytes, Bytes>> ub;
        if (chest_cloth >= 0.16) {
            const Bytes t3 = get_torso_tex(3);
            if (!t3.empty()) {
                remap_torso_bone(3, t3, keyed[3].pal, nullptr, &chest_neck_mask, waist_fv, chest_uv, ub);
            }
        }
        if (waist_cloth >= 0.14) {
            const Bytes t2 = get_torso_tex(2);
            if (!t2.empty()) {
                remap_torso_bone(2, t2, keyed[2].pal, nullptr, &chest_neck_mask, waist_fv, chest_uv, ub);
            }
        }
        // Only attach arm sleeves when chest itself has a shirt/top (never on bare-chest rib-tape tops!).
        if (chest_cloth >= 0.16) {
            for (int arm : { 12, 19 }) {
                if (!keyed.count(arm) || keyed[arm].w != 32 || keyed[arm].h != 64) continue;
                const auto rc = limb_row_counts(keyed[arm].tex);
                int top_clothed = 0;
                for (int y = 0; y < 28; y++) if (rc[size_t(y)] >= 8) top_clothed++;
                if (top_clothed >= 12) {
                    int gs = 0, ge = 0;
                    Bytes t = find_bare_gap(rc, 10, 52, 5, gs, ge) ? crop_ci4_32x64_rows(keyed[arm].tex, 0, gs - 1) : keyed[arm].tex;
                    if (ci4_has_opaque_pixels(t, keyed[arm].pal)) ub[arm] = { keyed[arm].pal, std::move(t) };
                }
            }
            for (const auto& [ua, fa] : { std::pair{ 12, 11 }, std::pair{ 19, 16 } }) {
                if (!ub.count(ua) || !keyed.count(fa) || keyed[fa].w != 32 || keyed[fa].h != 64) continue;
                const auto rc = limb_row_counts(keyed[fa].tex);
                int top_clothed = 0;
                for (int y = 0; y < 24; y++) if (rc[size_t(y)] >= 8) top_clothed++;
                if (top_clothed >= 14) {
                    ub[fa] = { keyed[fa].pal, keyed[fa].tex };
                }
            }
        }
        if (!ub.empty()) {
            pb.build_layer_part(src, C::UpperBody, make_label("Top"), sid, ub, out_parts, seen_hashes, skipped_stock_dups);
        }
    }

    // ---- 2) RING ATTIRE (trunks, shorts, tights, jeans, pants) ----
    if (keyed.count(1) && keyed[1].cloth_frac >= 0.25) {
        std::map<int, std::pair<Bytes, Bytes>> ra;
        bool has_thighs = false;
        bool has_shins = false;
        int thigh_last_op = -1;
        int thigh_full_rows = 0;
        int thigh_partial_rows = 0;

        // Analyze thighs (7, 14): clip before any bare-skin gap above a knee pad.
        std::map<int, std::pair<Bytes, Bytes>> ra_thighs;
        for (int th : { 7, 14 }) {
            if (!keyed.count(th) || keyed[th].w != 32 || keyed[th].h != 64) continue;
            const auto rc = limb_row_counts(keyed[th].tex);
            int top_clothed = 0;
            for (int y = 0; y < 24; y++) if (rc[size_t(y)] >= 5) top_clothed++;
            if (top_clothed < 4) continue;  // bare thigh (only has knee pad at bottom)
            int gs = 0, ge = 0;
            Bytes t = find_bare_gap(rc, 8, 54, 4, gs, ge) ? crop_ci4_32x64_rows(keyed[th].tex, 0, gs - 1) : keyed[th].tex;
            if (!ci4_has_opaque_pixels(t, keyed[th].pal)) continue;
            has_thighs = true;
            if (thigh_last_op < 0) {
                const auto crc = limb_row_counts(t);
                for (int y = 0; y < 64; y++) {
                    if (crc[size_t(y)] > 0) {
                        thigh_last_op = y;
                        if (crc[size_t(y)] >= 30) thigh_full_rows++;
                        else thigh_partial_rows++;
                    }
                }
            }
            ra_thighs[th] = { keyed[th].pal, std::move(t) };
        }

        // Include shins (6, 13) only for long pants/tights (thigh reaches bottom AND shin top is clothed with no bare gap).
        for (const auto& [th, sh] : { std::pair{ 7, 6 }, std::pair{ 14, 13 } }) {
            if (!ra_thighs.count(th) || !keyed.count(sh) || keyed[sh].w != 32 || keyed[sh].h != 64) continue;
            const auto th_rc = limb_row_counts(ra_thighs[th].second);
            int th_bot = 0;
            for (int y = 50; y < 64; y++) if (th_rc[size_t(y)] >= 5) th_bot++;
            if (th_bot < 8) continue;
            const auto sh_rc = limb_row_counts(keyed[sh].tex);
            int sh_top = 0;
            for (int y = 0; y < 24; y++) if (sh_rc[size_t(y)] >= 5) sh_top++;
            int gs = 0, ge = 0;
            if (sh_top >= 14 && !find_bare_gap(sh_rc, 8, 50, 6, gs, ge)) {
                has_shins = true;
                ra[sh] = { keyed[sh].pal, keyed[sh].tex };
            }
        }

        const bool drop_diag_trunk_thigh = (!has_shins && has_thighs && thigh_last_op >= 0 && thigh_last_op <= 19 &&
                                            thigh_full_rows < 14 && thigh_partial_rows >= 6);
        const std::array<uint8_t, 64 * 32>* pelvis_mask = nullptr;
        if (has_shins || (has_thighs && thigh_last_op >= 28)) {
            pelvis_mask = nullptr;
        } else if (has_thighs && !drop_diag_trunk_thigh) {
            pelvis_mask = &shorts_pelvis_mask;
        } else {
            pelvis_mask = &trunks_pelvis_mask;
        }

        if (!drop_diag_trunk_thigh) {
            for (auto& [th, pr] : ra_thighs) ra[th] = std::move(pr);
        }
        const Bytes t1 = get_torso_tex(1);
        if (!t1.empty()) {
            remap_torso_bone(1, t1, keyed[1].pal, pelvis_mask, &chest_neck_mask, waist_fv, chest_uv, ra);
        }
        // Include high-waisted belt/pants waist only when chest is bare and waist has modest cloth (e.g. belt/waistband)
        if (chest_cloth < 0.16 && waist_cloth >= 0.08 && waist_cloth < 0.32) {
            const Bytes t2 = get_torso_tex(2);
            if (!t2.empty()) {
                remap_torso_bone(2, t2, keyed[2].pal, nullptr, &chest_neck_mask, waist_fv, chest_uv, ra);
            }
        }
        if (!ra.empty()) {
            pb.build_layer_part(src, C::RingAttire, make_label("Attire"), sid, ra, out_parts, seen_hashes, skipped_stock_dups);
        }
    }

    // ---- 3) BOOTS (foot 8/15 + lower shin boot/sock 6/13) ----
    if (keyed.count(8) || keyed.count(15)) {
        std::map<int, std::pair<Bytes, Bytes>> bt;
        for (int ft : { 8, 15 }) {
            if (!keyed.count(ft)) continue;
            Bytes t;
            if (keyed[ft].w == 64 && keyed[ft].h == 32)      t = normalize_ci4_tex(keyed[ft].tex, 64, 32);
            else if (keyed[ft].w == 64 && keyed[ft].h == 64) t = remap_wt_boot_64x64_to_64x32(keyed[ft].tex);
            if (!t.empty() && ci4_has_opaque_pixels(t, keyed[ft].pal)) bt[ft] = { keyed[ft].pal, std::move(t) };
        }
        // Include lower shin boot portion (6, 13):
        // - If there is a bare-skin gap above the boot, take everything below the gap;
        // - If the wrestler wears long tights + boots (no bare gap, e.g. Vader / AKI Man),
        //   take the standard boot shaft region (y=28..63) when its colors match the foot palette.
        for (const auto& [sh, ft] : { std::pair{ 6, 8 }, std::pair{ 13, 15 } }) {
            if (!keyed.count(sh) || keyed[sh].w != 32 || keyed[sh].h != 64) continue;
            const auto rc = limb_row_counts(keyed[sh].tex);
            int gs = 0, ge = 0;
            if (find_bare_gap(rc, 2, 48, 5, gs, ge)) {
                int bot_clothed = 0;
                for (int y = ge + 1; y < 64; y++) if (rc[size_t(y)] >= 5) bot_clothed++;
                if (bot_clothed >= 8) {
                    Bytes t = crop_ci4_32x64_rows(keyed[sh].tex, ge + 1, 63);
                    if (ci4_has_opaque_pixels(t, keyed[sh].pal)) bt[sh] = { keyed[sh].pal, std::move(t) };
                }
            } else if (bt.count(ft)) {
                // Compare lower shin (y=30..63) RGBs against the foot palette's colors
                std::vector<std::array<int, 3>> fcols;
                const Bytes& fpal = bt[ft].first;
                for (int i = 1; i < 16; i++) {
                    const uint16_t v = be16(fpal, size_t(i) * 2u);
                    if (v & 1u) fcols.push_back(ri::rgb5551(v));
                }
                std::array<bool, 16> sh_matches{};
                for (int i = 1; i < 16; i++) {
                    const uint16_t v = be16(keyed[sh].pal, size_t(i) * 2u);
                    if ((v & 1u) == 0u) continue;
                    const auto sc = ri::rgb5551(v);
                    for (const auto& fc : fcols) {
                        const int dr = sc[0] - fc[0], dg = sc[1] - fc[1], db = sc[2] - fc[2];
                        if (dr * dr + dg * dg + db * db <= 55 * 55) { sh_matches[size_t(i)] = true; break; }
                    }
                }
                int match_px = 0, total_px = 0;
                for (int y = 30; y < 64; y++) {
                    for (int x = 0; x < 32; x++) {
                        const uint8_t idx = get_ci4(keyed[sh].tex, 32, x, y);
                        if (idx) { total_px++; if (sh_matches[idx]) match_px++; }
                    }
                }
                if (total_px > 200 && match_px * 100 >= total_px * 60) {
                    // Find highest row down from y=18 that still matches boot colors
                    int boot_top = 30;
                    for (int y = 29; y >= 18; y--) {
                        int rm = 0;
                        for (int x = 0; x < 32; x++) if (sh_matches[get_ci4(keyed[sh].tex, 32, x, y)]) rm++;
                        if (rm >= 16) boot_top = y;
                        else break;
                    }
                    Bytes t = crop_ci4_32x64_rows(keyed[sh].tex, boot_top, 63);
                    if (ci4_has_opaque_pixels(t, keyed[sh].pal)) bt[sh] = { keyed[sh].pal, std::move(t) };
                }
            }
        }
        if (bt.count(8) || bt.count(15)) {
            pb.build_layer_part(src, C::Boots, make_label("Boots"), sid, bt, out_parts, seen_hashes, skipped_stock_dups);
        }
    }

    // ---- 4) KNEE PADS (localized band around knee: bottom of thigh 7/14 + top of shin 6/13) ----
    for (const auto& [cat, th, sh] : { std::tuple{ C::KneeLeft, 7, 6 }, std::tuple{ C::KneeRight, 14, 13 } }) {
        std::map<int, std::pair<Bytes, Bytes>> kp;
        if (keyed.count(th) && keyed[th].w == 32 && keyed[th].h == 64) {
            const auto rc = limb_row_counts(keyed[th].tex);
            int gs = 0, ge = 0;
            if (find_bare_gap(rc, 10, 50, 5, gs, ge)) {
                int bot = 0;
                for (int y = ge + 1; y < 64; y++) if (rc[size_t(y)] >= 5) bot++;
                if (bot >= 4) {
                    Bytes t = crop_ci4_32x64_rows(keyed[th].tex, ge + 1, 63);
                    if (ci4_has_opaque_pixels(t, keyed[th].pal)) kp[th] = { keyed[th].pal, std::move(t) };
                }
            }
        }
        if (keyed.count(sh) && keyed[sh].w == 32 && keyed[sh].h == 64) {
            const auto rc = limb_row_counts(keyed[sh].tex);
            int gs = 0, ge = 0;
            if (find_bare_gap(rc, 6, 46, 5, gs, ge)) {
                int top = 0;
                for (int y = 0; y < gs; y++) if (rc[size_t(y)] >= 5) top++;
                if (top >= 4) {
                    Bytes t = crop_ci4_32x64_rows(keyed[sh].tex, 0, gs - 1);
                    if (ci4_has_opaque_pixels(t, keyed[sh].pal)) kp[sh] = { keyed[sh].pal, std::move(t) };
                }
            }
        }
        if (!kp.empty()) {
            pb.build_layer_part(src, cat, make_label("Knee"), sid, kp, out_parts, seen_hashes, skipped_stock_dups);
        }
    }

    // ---- 5) ELBOW PADS (localized band around elbow: bottom of upper arm 12/19 + top of forearm 11/16) ----
    for (const auto& [cat, ua, fa] : { std::tuple{ C::ElbowLeft, 12, 11 }, std::tuple{ C::ElbowRight, 19, 16 } }) {
        std::map<int, std::pair<Bytes, Bytes>> ep;
        if (keyed.count(ua) && keyed[ua].w == 32 && keyed[ua].h == 64) {
            const auto rc = limb_row_counts(keyed[ua].tex);
            int gs = 0, ge = 0;
            if (find_bare_gap(rc, 4, 46, 12, gs, ge)) {
                int bot = 0;
                for (int y = ge + 1; y < 64; y++) if (rc[size_t(y)] >= 5) bot++;
                if (bot >= 5) {
                    Bytes t = crop_ci4_32x64_rows(keyed[ua].tex, ge + 1, 63);
                    if (ci4_has_opaque_pixels(t, keyed[ua].pal)) ep[ua] = { keyed[ua].pal, std::move(t) };
                }
            }
        }
        if (keyed.count(fa) && keyed[fa].w == 32 && keyed[fa].h == 64) {
            const auto rc = limb_row_counts(keyed[fa].tex);
            int gs = 0, ge = 0;
            if (find_bare_gap(rc, 10, 48, 8, gs, ge)) {
                int top = 0;
                for (int y = 0; y < gs; y++) if (rc[size_t(y)] >= 5) top++;
                if (top >= 4) {
                    Bytes t = crop_ci4_32x64_rows(keyed[fa].tex, 0, gs - 1);
                    if (ci4_has_opaque_pixels(t, keyed[fa].pal)) ep[fa] = { keyed[fa].pal, std::move(t) };
                }
            }
        }
        if (!ep.empty()) {
            pb.build_layer_part(src, cat, make_label("Elbow"), sid, ep, out_parts, seen_hashes, skipped_stock_dups);
        }
    }

    // ---- 6) WRIST BANDS / TAPE (bottom of forearm 11 with bare skin above) ----
    if (keyed.count(11) && keyed[11].w == 32 && keyed[11].h == 64) {
        const auto rc = limb_row_counts(keyed[11].tex);
        int gs = 0, ge = 0;
        if (find_bare_gap(rc, 6, 46, 12, gs, ge)) {
            int bot = 0;
            for (int y = ge + 1; y < 64; y++) if (rc[size_t(y)] >= 5) bot++;
            if (bot >= 4) {
                Bytes t = crop_ci4_32x64_rows(keyed[11].tex, ge + 1, 63);
                if (ci4_has_opaque_pixels(t, keyed[11].pal)) {
                    std::map<int, std::pair<Bytes, Bytes>> wr;
                    wr[11] = { keyed[11].pal, std::move(t) };
                    pb.build_layer_part(src, C::Wrist, make_label("Wrist"), sid, wr, out_parts, seen_hashes, skipped_stock_dups);
                }
            }
        }
    }
}

// Emits a standalone 32x64 CI8 Face part from raw (tex, pal) bytes.
void emit_standalone_face(PackBuilder& pb,
                          CawSource src,
                          const std::string& disp_name,
                          const std::string& sid,
                          int costume,
                          const Bytes& raw_tex,
                          const Bytes& raw_pal,
                          std::vector<CawExtPart>& out_parts,
                          std::unordered_set<std::string>& seen_hashes,
                          std::map<std::pair<CawSource, std::string>, int>& name_counts) {
    if (raw_tex.size() < 2056 || raw_tex[0] != 31 || raw_tex[1] != 63 || raw_tex[2] != 1 || raw_pal.empty()) return;
    Bytes tex(raw_tex.begin(), raw_tex.begin() + 2056);
    tex[0] = 31; tex[1] = 63; tex[2] = 1; tex[3] = 0;
    tex[4] = 1;  tex[5] = 1;  tex[6] = 5; tex[7] = 6;
    if (needs_half_face_mirror(src, sid)) {
        mirror_half_face_ci8(tex);
    }

    Bytes pal = raw_pal;
    if (pal.size() < 512) pal.resize(512, 0);
    else if (pal.size() > 512) pal.resize(512);

    CawExtPart p;
    p.category = C::Face;
    p.source = src;
    p.skeleton = CawSkeleton::NoMercy;
    p.wrestler = sid;
    p.costume = costume;
    p.fallback = 0;
    p.recolor = kRecolorNone;
    p.attach_bone = 20;

    const uint32_t b_pal = pb.add_blob(p, pal, CawBlobKind::Palette);
    const uint32_t b_tex = pb.add_blob(p, tex, CawBlobKind::Picture);

    CawRawField rf;
    rf.offset = 0xA4;
    rf.file = { CawFileRef::Blob, b_pal, 0 };
    rf.paired_pic = { CawFileRef::Blob, b_tex, 0 };
    rf.pic_offset = 0xA2;
    p.raw_fields.push_back(rf);

    Bytes flag_bytes(4, 0);
    put_be32(flag_bytes, 0, kSkelFlagKeepFacePal);
    p.raw.push_back({ uint16_t(kDescSkelFlags), std::move(flag_bytes) });

    p.content_hash = part_content_hash(p);
    if (pb.stock_hashes.count(p.content_hash)) return;
    if (!seen_hashes.insert(p.content_hash).second) return;
    p.uid = "face." + p.content_hash.substr(0, 12);

    const std::string base = clean_label(disp_name) + " Face";
    const int n = ++name_counts[{ src, base }];
    p.label = (n > 1) ? (base + " " + std::to_string(n)) : base;
    out_parts.push_back(std::move(p));
}

// Extracts mix-and-match attire parts from all imported Revenge, VPW64, World Tour, and Badd Blood
// wrestler folders under wrestlers_root.
void extract_baked_aki_folders(PackBuilder& pb,
                               const fs::path& wrestlers_root,
                               const std::array<uint8_t, 64 * 32>& trunks_pelvis_mask,
                               const std::array<uint8_t, 64 * 32>& shorts_pelvis_mask,
                               const std::array<uint8_t, 64 * 32>& chest_neck_mask,
                               std::map<CawSource, std::vector<CawExtPart>>& by_source,
                               std::unordered_set<std::string>& seen_hashes,
                               std::map<std::pair<CawSource, std::string>, int>& name_counts,
                               int& skipped_stock_dups) {
    std::error_code ec;
    if (!fs::is_directory(wrestlers_root, ec)) return;

    std::vector<fs::path> todo = { wrestlers_root };
    while (!todo.empty()) {
        const fs::path dir = todo.back();
        todo.pop_back();
        std::vector<fs::path> subs;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code e2;
            if (!it->is_directory(e2)) continue;
            const std::string fn = it->path().filename().generic_string();
            if (fn.empty() || fn[0] == '_' || fn[0] == '.' || fn == "model" || fn == "moves") continue;
            subs.push_back(it->path());
        }
        std::sort(subs.begin(), subs.end(), std::greater<>());
        todo.insert(todo.end(), subs.begin(), subs.end());

        if (!fs::is_regular_file(dir / "wrestler.json", ec) || !fs::is_regular_file(dir / "model" / "model.json", ec)) continue;

        Bytes wj_bytes;
        if (!read_file(dir / "wrestler.json", wj_bytes)) continue;
        ri::ojson wj;
        try { wj = ri::ojson::parse(std::string(wj_bytes.begin(), wj_bytes.end())); } catch (...) { continue; }
        if (!wj.is_object()) continue;

        CawSource src = CawSource::Custom;
        if (wj.contains("source") && wj["source"].is_object()) {
            const auto& so = wj["source"];
            std::string game;
            if (so.contains("game") && so["game"].is_string()) game = so["game"].get<std::string>();
            else if (so.contains("looks_and_model") && so["looks_and_model"].is_object() &&
                     so["looks_and_model"].contains("game") && so["looks_and_model"]["game"].is_string()) {
                game = so["looks_and_model"]["game"].get<std::string>();
            }
            src = source_from_game_name(game);
        }
        // Only run baked-model extraction on the remaining AKI games (WM2000 & VPW2 already have native ROM tables).
        if (src != CawSource::Revenge && src != CawSource::VPW64 &&
            src != CawSource::WorldTour && src != CawSource::BaddBlood) continue;

        std::string sid = wj.contains("string_id") && wj["string_id"].is_string()
            ? wj["string_id"].get<std::string>() : dir.filename().generic_string();
        std::string name;
        if (wj.contains("short_name") && wj["short_name"].is_string()) name = wj["short_name"].get<std::string>();
        if (name.empty() && wj.contains("name") && wj["name"].is_string()) name = wj["name"].get<std::string>();
        if (name.empty()) name = sid;

        const fs::path mdir = dir / "model";
        Bytes mj_bytes;
        if (!read_file(mdir / "model.json", mj_bytes)) continue;
        ri::ojson mj;
        try { mj = ri::ojson::parse(std::string(mj_bytes.begin(), mj_bytes.end())); } catch (...) { continue; }
        if (!mj.is_object() || !mj.contains("files") || !mj["files"].is_array() ||
            !mj.contains("costumes") || !mj["costumes"].is_array()) continue;
        const auto& mfiles = mj["files"];
        const auto& mcostumes = mj["costumes"];

        std::map<int, Bytes> file_cache;
        auto read_mfile = [&](int idx) -> const Bytes* {
            if (idx < 0 || size_t(idx) >= mfiles.size() || !mfiles[size_t(idx)].is_string()) return nullptr;
            auto it = file_cache.find(idx);
            if (it != file_cache.end()) return &it->second;
            const std::string rel = mfiles[size_t(idx)].get<std::string>();
            if (rel.empty() || rel.find("..") != std::string::npos || rel.find(':') != std::string::npos || rel[0] == '/' || rel[0] == '\\') return nullptr;
            Bytes b;
            if (!read_file(mdir / fs::path(rel), b)) return nullptr;
            return &file_cache.emplace(idx, std::move(b)).first->second;
        };

        for (size_t c = 0; c < mcostumes.size() && c < 4; c++) {
            const auto& co = mcostumes[c];
            if (!co.is_object() || !co.contains("fields") || !co["fields"].is_array()) continue;
            std::map<int, int> fmap;
            for (const auto& f : co["fields"]) {
                if (f.is_array() && f.size() == 2) fmap[f[0].get<int>()] = f[1].get<int>();
            }
            std::map<int, BakedBone> bones;
            for (int part : { 1, 2, 3, 4, 5, 6, 7, 8, 11, 12, 13, 14, 15, 16, 19, 20 }) {
                const int base = 8 + (part - 1) * 8;
                auto it_t = fmap.find(base + 2);
                auto it_p = fmap.find(base + 4);
                if (it_t == fmap.end() || it_p == fmap.end()) continue;
                BakedBone bb;
                bb.tex = read_mfile(it_t->second);
                bb.pal = read_mfile(it_p->second);
                auto it_m = fmap.find(base);
                if (it_m != fmap.end()) bb.mesh = read_mfile(it_m->second);
                if (bb.tex && bb.pal) bones[part] = bb;
            }
            extract_baked_aki_costume(pb, src, name, sid, bones,
                                      trunks_pelvis_mask, shorts_pelvis_mask, chest_neck_mask,
                                      by_source[src], seen_hashes, name_counts, skipped_stock_dups);
        }
    }
}

// Extracts faces and mix-and-match attire parts for the 18 built-in WCW/nWo Revenge legends
// (Hogan, Nash, Hall, Sting, Goldberg, Bret Hart, Savage, Rey Mysterio, Steiners, Booker T, etc.)
// directly from the player's Revenge ROM via ri::rev_port_models.
void extract_builtin_revenge_legends(PackBuilder& pb,
                                     ri::Roms& roms,
                                     const fs::path& data_dir,
                                     const std::array<uint8_t, 64 * 32>& trunks_pelvis_mask,
                                     const std::array<uint8_t, 64 * 32>& shorts_pelvis_mask,
                                     const std::array<uint8_t, 64 * 32>& chest_neck_mask,
                                     std::vector<CawExtPart>& out_parts,
                                     std::unordered_set<std::string>& seen_hashes,
                                     std::map<std::pair<CawSource, std::string>, int>& name_counts,
                                     int& skipped_stock_dups) {
    if (!roms.rom("revenge") || !roms.files("revenge") || data_dir.empty()) return;
    std::error_code ec;
    if (!fs::is_regular_file(data_dir / "frozen" / "revenge_caps.json", ec)) return;

    struct LegendEntry {
        const char* sid;
        const char* disp;
        const char* tags[4];
        int slot;
    };
    static const LegendEntry kLegends[] = {
        { "hollywood_hogan", "Hollywood Hogan", { "hh_c0", "at_hh1", "at_hh2", "at_hh3" }, 0 },
        { "kevin_nash",      "Kevin Nash",      { "hh_c0", "at_hh1", "at_hh2", "at_hh3" }, 1 },
        { "scott_hall",      "Scott Hall",      { "ho_c0", "at_ho1", "at_ho2", "at_ho3" }, 0 },
        { "randy_savage",    "Randy Savage",    { "sv_c0", "at_sv1", "at_sv2", "at_sv3" }, 0 },
        { "mr_perfect",      "Mr Perfect",      { "sv_c0", "at_sv1", "at_sv2", "at_sv3" }, 1 },
        { "the_giant",       "The Giant",       { "gi_c0", "at_gi1", "at_gi2", "at_gi3" }, 0 },
        { "sting",           "Sting",           { "sl_c0", "at_sl1", "at_sl2", "at_sl3" }, 0 },
        { "lex_luger",       "Lex Luger",       { "sl_c0", "at_sl1", "at_sl2", "at_sl3" }, 1 },
        { "goldberg",        "Goldberg",        { "gp_c0", "at_gp1", "at_gp2", "at_gp3" }, 0 },
        { "roddy_piper",     "Roddy Piper",     { "gp_c0", "at_gp1", "at_gp2", "at_gp3" }, 1 },
        { "rick_steiner",    "Rick Steiner",    { "st_c0", "at_st1", "at_st2", "at_st3" }, 0 },
        { "scott_steiner",   "Scott Steiner",   { "st_c0", "at_st1", "at_st2", "at_st3" }, 1 },
        { "booker_t",        "Booker T",        { "hz_c0", "at_hz1", "at_hz2", "at_hz3" }, 0 },
        { "stevie_ray",      "Stevie Ray",      { "hz_c0", "at_hz1", "at_hz2", "at_hz3" }, 1 },
        { "rey_mysterio",    "Rey Mysterio",    { "rb_c0", "at_rb1", "at_rb2", "at_rb3" }, 0 },
        { "eric_bischoff",   "Eric Bischoff",   { "rb_c0", "at_rb1", "at_rb2", "at_rb3" }, 1 },
        { "bret_hart",       "Bret Hart",       { "L12",   "at_bn1", "at_bn2", "at_bn3" }, 0 },
        { "jim_neidhart",    "Jim Neidhart",    { "L12",   "at_bn1", "at_bn2", "at_bn3" }, 1 },
    };

    const ri::RomFiles& rf = *roms.files("revenge");
    std::map<std::string, std::array<std::map<int, ri::RevPart>, 2>> caps_by_tag;
    try {
        ri::rev_port_models(roms, ri::RiData{ data_dir }, [&](const std::string& rel, const ri::RevLoad& load) {
            // rel ends with "<tag>_ram.bin"
            std::string fn = fs::path(rel).filename().string();
            const std::string suf = "_ram.bin";
            if (fn.size() <= suf.size() || fn.compare(fn.size() - suf.size(), suf.size(), suf) != 0) return;
            const std::string tag = fn.substr(0, fn.size() - suf.size());
            auto& entry = caps_by_tag[tag];
            entry[0] = ri::rev_capture(load.ram, load.calls, 0);
            entry[1] = ri::rev_capture(load.ram, load.calls, 1);
        });
    } catch (...) {
        return;
    }

    for (const LegendEntry& leg : kLegends) {
        for (int c = 0; c < 4; c++) {
            const auto it = caps_by_tag.find(leg.tags[c]);
            if (it == caps_by_tag.end()) continue;
            const auto& cap = it->second[size_t(leg.slot)];
            if (cap.empty()) continue;

            std::map<int, BakedBone> bones;
            for (const auto& [k, rp] : cap) {
                if (!rp.tex || !rp.pal) continue;
                BakedBone bb;
                bb.tex = &(*rp.tex);
                bb.pal = &(*rp.pal);
                if (rp.mesh_bytes) bb.mesh = &(*rp.mesh_bytes);
                else if (rp.mesh)  bb.mesh = rf.get(rp.mesh);
                bones[k] = bb;
            }

            // Face (part 5 in Revenge)
            if (bones.count(5) && bones[5].tex && bones[5].pal) {
                emit_standalone_face(pb, CawSource::Revenge, leg.disp, leg.sid, c,
                                     *bones[5].tex, *bones[5].pal, out_parts, seen_hashes, name_counts);
            }

            extract_baked_aki_costume(pb, CawSource::Revenge, leg.disp, leg.sid, bones,
                                      trunks_pelvis_mask, shorts_pelvis_mask, chest_neck_mask,
                                      out_parts, seen_hashes, name_counts, skipped_stock_dups);
        }
    }
}

// ---- Load VPW2 English display aliases (from data_dir or imported wrestlers/VPW2/*/wrestler.json) ----
std::map<uint16_t, std::string> load_vpw2_aliases(const fs::path& data_dir, const fs::path& wrestlers_root) {
    std::map<uint16_t, std::string> out;
    auto parse_aliases_file = [&](const fs::path& p) {
        Bytes b;
        if (!read_file(p, b)) return;
        try {
            const ri::ojson j = ri::ojson::parse(std::string(b.begin(), b.end()));
            if (!j.is_object()) return;
            for (auto it = j.begin(); it != j.end(); ++it) {
                if (!it.value().is_object()) continue;
                unsigned gid = 0;
                if (std::sscanf(it.key().c_str(), "0x%x", &gid) != 1 && std::sscanf(it.key().c_str(), "%u", &gid) != 1) continue;
                std::string nm;
                if (it.value().contains("short_name") && it.value()["short_name"].is_string()) nm = it.value()["short_name"].get<std::string>();
                else if (it.value().contains("name") && it.value()["name"].is_string()) nm = it.value()["name"].get<std::string>();
                if (!nm.empty()) out[uint16_t(gid)] = nm;
            }
        } catch (...) {}
    };
    if (!data_dir.empty()) {
        parse_aliases_file(data_dir / "vpw2_aliases.json");
        parse_aliases_file(data_dir / "handlers" / "vpw2" / "aliases.json");
    }
    std::error_code ec;
    const fs::path vdir = wrestlers_root / "VPW2";
    if (out.empty() && fs::is_directory(vdir, ec)) {
        for (const auto& ent : fs::directory_iterator(vdir, ec)) {
            if (!ent.is_directory(ec)) continue;
            Bytes b;
            if (!read_file(ent.path() / "wrestler.json", b)) continue;
            try {
                const ri::ojson j = ri::ojson::parse(std::string(b.begin(), b.end()));
                if (!j.is_object() || !j.contains("source") || !j["source"].is_object()) continue;
                const auto& so = j["source"];
                unsigned gid = 0;
                if (so.contains("game_id") && so["game_id"].is_string()) {
                    const std::string gs = so["game_id"].get<std::string>();
                    if (std::sscanf(gs.c_str(), "0x%x", &gid) != 1) std::sscanf(gs.c_str(), "%u", &gid);
                }
                if (!gid && so.contains("roster_index") && so["roster_index"].is_number()) {
                    gid = unsigned(so["roster_index"].get<int>());
                }
                std::string nm;
                if (j.contains("short_name") && j["short_name"].is_string()) nm = j["short_name"].get<std::string>();
                if (nm.empty() && j.contains("name") && j["name"].is_string()) nm = j["name"].get<std::string>();
                if (gid && !nm.empty()) out[uint16_t(gid)] = nm;
            } catch (...) {}
        }
    }
    return out;
}

// ---- Remaining AKI CAW / Edit-Mode extractors (Front Hair, Facial Hair, Masks/Face Paints,
//      WM2000/VPW2 ROM Base Faces, Revenge & VPW64 Unused Edit Attires/Masks, No Mercy Plus V3) ----

inline uint16_t pack_rgb5551(int r, int g, int b) {
    r = std::clamp(r, 0, 255);
    g = std::clamp(g, 0, 255);
    b = std::clamp(b, 0, 255);
    return uint16_t(((r >> 3) << 11) | ((g >> 3) << 6) | ((b >> 3) << 1) | 1);
}

inline uint16_t shaded_rgb5551(int r, int g, int b, double shade) {
    return pack_rgb5551(int(std::lround(r * shade)), int(std::lround(g * shade)), int(std::lround(b * shade)));
}

// Emits a C::FrontHair part (32x64 CI4 stamped via desc.head_tex = 0x24C using No Mercy's native head_pal).
// When remap_wm_indices is true, converts WM2000/VPW2 CI4 indices (0=transparent, 1..7=hair, 8..10/14=skin blend)
// to No Mercy's head_pal layout (9=transparent, 0..8=hair bright..dark, 10..14=skin-hair blend) so every
// imported front hair automatically recolors with No Mercy's Hair Colour!
void emit_front_hair_part(PackBuilder& pb,
                          CawSource src,
                          const std::string& label,
                          const std::string& sid,
                          const Bytes& raw_tex,
                          bool remap_wm_indices,
                          std::vector<CawExtPart>& out_parts,
                          std::unordered_set<std::string>& seen_hashes,
                          int& skipped_stock_dups) {
    if (raw_tex.size() < 1032 || raw_tex[0] != 31 || raw_tex[1] != 63 || raw_tex[2] != 0) return;

    static constexpr uint8_t kWmFrontHairToNm[16] = {
        9,  // 0: transparent -> NM 9
        0,  // 1: hair brightest -> NM 0
        1,  // 2: hair -> NM 1
        2,  // 3: hair -> NM 2
        3,  // 4: hair -> NM 3
        4,  // 5: hair -> NM 4
        5,  // 6: hair -> NM 5
        7,  // 7: hair dark -> NM 7
        11, // 8: skin-hair blend -> NM 11
        12, // 9: skin-hair blend -> NM 12
        13, // 10: skin-hair blend -> NM 13
        10, // 11: skin blend -> NM 10
        11, // 12: skin blend -> NM 11
        12, // 13: skin blend -> NM 12
        14, // 14: hairline edge -> NM 14
        9,  // 15: unused -> transparent
    };

    Bytes tex(1032, 0);
    tex[0] = 31; tex[1] = 63; tex[2] = 0; tex[3] = 16;
    tex[4] = 0;  tex[5] = 0;  tex[6] = 5; tex[7] = 6;
    int opaque_px = 0;
    for (size_t i = 0; i < 1024; i++) {
        const uint8_t b = raw_tex[8 + i];
        uint8_t hi = (b >> 4) & 0x0Fu;
        uint8_t lo = b & 0x0Fu;
        if (remap_wm_indices) {
            hi = kWmFrontHairToNm[hi];
            lo = kWmFrontHairToNm[lo];
        }
        if (hi != 9) opaque_px++;
        if (lo != 9) opaque_px++;
        tex[8 + i] = uint8_t((hi << 4) | lo);
    }
    if (opaque_px < 12) return;

    CawExtPart p;
    p.category = C::FrontHair;
    p.source = src;
    p.skeleton = CawSkeleton::NoMercy;
    p.label = label;
    p.wrestler = sid;
    p.fallback = 0;
    p.recolor = kRecolorNone;
    p.attach_bone = 20;

    const uint32_t b_tex = pb.add_blob(p, tex, CawBlobKind::Picture);
    CawRawField rf;
    rf.offset = 0x24Cu;
    rf.file = { CawFileRef::Blob, b_tex, 0 };
    p.raw_fields.push_back(rf);

    p.content_hash = part_content_hash(p);
    if (pb.stock_hashes.count(p.content_hash)) { skipped_stock_dups++; return; }
    if (!seen_hashes.insert(p.content_hash).second) return;
    p.uid = "front_hair." + p.content_hash.substr(0, 12);
    out_parts.push_back(std::move(p));
}

// Emits a C::FacialHair part (32x64 CI4 stamped via desc.face_tex = 0x250 using No Mercy's beard-1 hair-colored
// palettes where index 7 is transparent and 0..6 is the brightest..darkest hair ramp).
// Accepts either WM2000/VPW2 32x32 CI8 (placed into bottom half y=32..63) or native NM 32x64 CI4.
void emit_facial_hair_part(PackBuilder& pb,
                           CawSource src,
                           const std::string& label,
                           const std::string& sid,
                           const Bytes& raw_tex,
                           bool is_wm_ci8_32x32,
                           std::vector<CawExtPart>& out_parts,
                           std::unordered_set<std::string>& seen_hashes,
                           int& skipped_stock_dups) {
    Bytes tex(1032, 0x77);  // filled with NM fh_pal transparent index 7
    tex[0] = 31; tex[1] = 63; tex[2] = 0; tex[3] = 16;
    tex[4] = 0;  tex[5] = 0;  tex[6] = 5; tex[7] = 6;

    int opaque_px = 0;
    if (is_wm_ci8_32x32) {
        if (raw_tex.size() < 1032 || raw_tex[0] != 31 || raw_tex[1] != 31 || raw_tex[2] != 1) return;
        for (int y = 0; y < 32; y++) {
            for (int x = 0; x < 32; x++) {
                const uint8_t v = raw_tex[8 + size_t(y) * 32u + size_t(x)];
                if (v == 0u || v == 255u) continue;
                // WM2000/VPW2 1..31 is brightest..darkest -> NM 0..6 brightest..darkest
                const int shade = std::clamp(int((int(v) - 1) * 7 / 31), 0, 6);
                set_ci4(tex, 32, x, 32 + y, uint8_t(shade));
                opaque_px++;
            }
        }
    } else {
        if (raw_tex.size() < 1032 || raw_tex[0] != 31 || raw_tex[1] != 63 || raw_tex[2] != 0) return;
        for (size_t i = 0; i < 1024; i++) {
            const uint8_t b = raw_tex[8 + i];
            const uint8_t hi = (b >> 4) & 0x0Fu;
            const uint8_t lo = b & 0x0Fu;
            if (hi != 7) opaque_px++;
            if (lo != 7) opaque_px++;
            tex[8 + i] = b;
        }
    }
    if (opaque_px < 10) return;

    CawExtPart p;
    p.category = C::FacialHair;
    p.source = src;
    p.skeleton = CawSkeleton::NoMercy;
    p.label = label;
    p.wrestler = sid;
    p.fallback = 1;  // stock beard 1 supplies hair-colored face_pal (0x1F70..0x1F72) with index 7 transparent
    p.recolor = kRecolorNone;
    p.attach_bone = 20;

    const uint32_t b_tex = pb.add_blob(p, tex, CawBlobKind::Picture);
    CawRawField rf;
    rf.offset = 0x250u;
    rf.file = { CawFileRef::Blob, b_tex, 0 };
    p.raw_fields.push_back(rf);
    p.raw.push_back({ 0x26Cu, Bytes{ 0u } });  // face_tint = 0

    p.content_hash = part_content_hash(p);
    if (pb.stock_hashes.count(p.content_hash)) { skipped_stock_dups++; return; }
    if (!seen_hashes.insert(p.content_hash).second) return;
    p.uid = "facial_hair." + p.content_hash.substr(0, 12);
    out_parts.push_back(std::move(p));
}

// Converts a WM2000/VPW2 CI8 mask or facepaint texture into a clean CI4 texture + 64B RGBA5551 palette
// (index 0 = transparent 0x0000). Handles both single-band (1..31) and VPW2 multi-band (1..31, 32..63,
// 64..95, 96..159) masks cleanly.
bool ci8_mask_to_ci4(const Bytes& raw_tex, int expect_w, int expect_h, int scheme_idx,
                     Bytes& out_pal, Bytes& out_tex) {
    const size_t npix = size_t(expect_w) * size_t(expect_h);
    if (raw_tex.size() < 8 + npix || raw_tex[0] != uint8_t(expect_w - 1) ||
        raw_tex[1] != uint8_t(expect_h - 1) || raw_tex[2] != 1) return false;

    bool has_multi = false;
    int opaque_px = 0;
    for (size_t i = 0; i < npix; i++) {
        const uint8_t v = raw_tex[8 + i];
        if (v == 0u || v == 255u) continue;
        opaque_px++;
        if (v >= 32u) has_multi = true;
    }
    if (opaque_px < 12) return false;

    struct Scheme { int r1, g1, b1, r2, g2, b2, r3, g3, b3; };
    static constexpr Scheme kSchemes[] = {
        { 210,  36,  36, 240, 200,  48, 242, 242, 246 }, // Crimson / Gold / White
        {  40,  42,  48, 242, 242, 246, 210,  36,  36 }, // Black / White / Crimson
        {  36,  86, 208, 232, 236, 244, 240, 200,  48 }, // Royal Blue / Silver / Gold
        { 238, 238, 242,  44,  46,  52, 210,  36,  36 }, // White / Charcoal / Red
        {  28, 148,  68, 240, 200,  48, 242, 242, 246 }, // Emerald / Gold / White
        { 232, 184,  40,  42,  44,  48, 210,  36,  36 }, // Gold / Black / Crimson
        { 138,  42, 188, 234, 236, 244, 240, 200,  48 }, // Purple / Silver / Gold
        { 228, 112,  32,  42,  44,  48, 242, 242, 246 }, // Orange / Black / White
    };
    const Scheme& sc = kSchemes[size_t(scheme_idx) % std::size(kSchemes)];

    out_pal.assign(64, 0);
    // Index 0 = 0x0000 (transparent)
    if (!has_multi) {
        // Single-band 1..31 -> CI4 1..15 (brightest -> darkest)
        for (int i = 1; i <= 15; i++) {
            const double shade = 1.0 - double(i - 1) * (0.76 / 14.0);
            put_be16(out_pal, size_t(i) * 2u, shaded_rgb5551(sc.r1, sc.g1, sc.b1, shade));
        }
    } else {
        // Multi-band VPW2 luchador/puroresu mask:
        // 1..5: band 0 (1..31 primary), 6..10: band 1 (32..63 secondary),
        // 11..13: band 2 (64..95 accent), 14..15: band 3 (96..254 dark outline/trim)
        for (int i = 0; i < 5; i++) {
            const double shade = 1.0 - double(i) * 0.17;
            put_be16(out_pal, size_t(1 + i) * 2u, shaded_rgb5551(sc.r1, sc.g1, sc.b1, shade));
            put_be16(out_pal, size_t(6 + i) * 2u, shaded_rgb5551(sc.r2, sc.g2, sc.b2, shade));
        }
        for (int i = 0; i < 3; i++) {
            const double shade = 1.0 - double(i) * 0.22;
            put_be16(out_pal, size_t(11 + i) * 2u, shaded_rgb5551(sc.r3, sc.g3, sc.b3, shade));
        }
        put_be16(out_pal, 14 * 2u, pack_rgb5551(72, 72, 78));
        put_be16(out_pal, 15 * 2u, pack_rgb5551(24, 24, 28));
    }

    out_tex.assign(8 + npix / 2u, 0);
    out_tex[0] = uint8_t(expect_w - 1);
    out_tex[1] = uint8_t(expect_h - 1);
    out_tex[2] = 0;   // CI4
    out_tex[3] = 16;
    out_tex[4] = 0;
    out_tex[5] = 0;
    out_tex[6] = log2_pow2(expect_w);
    out_tex[7] = log2_pow2(expect_h);

    for (int y = 0; y < expect_h; y++) {
        for (int x = 0; x < expect_w; x++) {
            const uint8_t v = raw_tex[8 + size_t(y) * size_t(expect_w) + size_t(x)];
            if (v == 0u || v == 255u) continue;
            uint8_t ci = 0;
            if (!has_multi) {
                ci = uint8_t(1 + std::clamp((int(v) - 1) * 15 / 31, 0, 14));
            } else if (v < 32u) {
                ci = uint8_t(1 + std::clamp((int(v) - 1) * 5 / 31, 0, 4));
            } else if (v < 64u) {
                ci = uint8_t(6 + std::clamp((int(v) - 32) * 5 / 32, 0, 4));
            } else if (v < 96u) {
                ci = uint8_t(11 + std::clamp((int(v) - 64) * 3 / 32, 0, 2));
            } else {
                ci = (v < 128u) ? uint8_t(14) : uint8_t(15);
            }
            set_ci4(out_tex, expect_w, x, y, ci);
        }
    }
    return true;
}

void extract_wm2k_edit_head_parts(PackBuilder& pb,
                                  const ri::RomFiles& wmf,
                                  const std::map<std::pair<C, int>, std::pair<std::string, std::string>>& wm_names,
                                  std::vector<CawExtPart>& out_parts,
                                  std::unordered_set<std::string>& seen_hashes,
                                  int& skipped_stock_dups) {
    std::map<std::pair<CawSource, std::string>, int> face_counts;
    const auto name_for = [&](C cat, int idx, const char* noun) -> std::pair<std::string, std::string> {
        auto it = wm_names.find({ cat, idx });
        if (it != wm_names.end() && !it->second.first.empty()) {
            return { clean_label(it->second.first) + " " + noun, it->second.second };
        }
        return { std::string(noun) + " " + std::to_string(idx), std::string("wm2k_") + std::to_string(idx) };
    };

    // 1) ROM Base Faces (0x114F..0x1181, 51 entries) + base face palette 0x112D
    if (const Bytes* fpal = wmf.get(0x112Du)) {
        for (int i = 0; i < 51; i++) {
            const Bytes* ftex = wmf.get(uint32_t(0x114F + i));
            if (!ftex) continue;
            auto it = wm_names.find({ C::Face, i });
            const std::string disp = (it != wm_names.end() && !it->second.first.empty())
                ? it->second.first : ("Edit " + std::to_string(i + 1));
            const std::string sid = (it != wm_names.end() && !it->second.second.empty())
                ? it->second.second : ("wm2k_face_" + std::to_string(i + 1));
            emit_standalone_face(pb, CawSource::WM2000, disp, sid, 0, *ftex, *fpal, out_parts, seen_hashes, face_counts);
        }
    }
    // 2) Front Hair (0x1182..0x11B4, 51 entries)
    std::map<std::string, int> fh_names;
    for (int i = 0; i < 51; i++) {
        const Bytes* tex = wmf.get(uint32_t(0x1182 + i));
        if (!tex) continue;
        auto [base, sid] = name_for(C::FrontHair, i, "Fringe");
        const int n = ++fh_names[base];
        const std::string label = (n > 1) ? (base + " " + std::to_string(n)) : base;
        emit_front_hair_part(pb, CawSource::WM2000, label, sid, *tex, true, out_parts, seen_hashes, skipped_stock_dups);
    }
    // 3) Facial Hair (0x11B5..0x11D3, 31 entries)
    std::map<std::string, int> beard_names;
    for (int i = 0; i < 31; i++) {
        const Bytes* tex = wmf.get(uint32_t(0x11B5 + i));
        if (!tex) continue;
        auto [base, sid] = name_for(C::FacialHair, i + 1, "Beard");
        const int n = ++beard_names[base];
        const std::string label = (n > 1) ? (base + " " + std::to_string(n)) : base;
        emit_facial_hair_part(pb, CawSource::WM2000, label, sid, *tex, true, out_parts, seen_hashes, skipped_stock_dups);
    }
    // 4) Masks / Face Paints (0x11D4..0x11F2, 31 entries)
    std::map<std::string, int> mask_names;
    for (int i = 0; i < 31; i++) {
        const Bytes* tex = wmf.get(uint32_t(0x11D4 + i));
        if (!tex) continue;
        Bytes pal, ci4;
        if (!ci8_mask_to_ci4(*tex, 32, 64, i, pal, ci4)) continue;
        auto [base, sid] = name_for(C::Mask, i + 1, "Mask");
        const int n = ++mask_names[base];
        const std::string label = (n > 1) ? (base + " " + std::to_string(n)) : base;
        std::map<int, std::pair<Bytes, Bytes>> bones;
        bones[20] = { std::move(pal), std::move(ci4) };
        pb.build_layer_part(CawSource::WM2000, C::Mask, label, sid, bones, out_parts, seen_hashes, skipped_stock_dups);
    }
}

void extract_vpw2_edit_head_parts(PackBuilder& pb,
                                  const ri::Bytes& vpw2_rom,
                                  const ri::RomFiles& vf,
                                  const std::map<std::pair<C, int>, std::pair<std::string, std::string>>& vpw2_names,
                                  std::vector<CawExtPart>& out_parts,
                                  std::unordered_set<std::string>& seen_hashes,
                                  int& skipped_stock_dups) {
    std::map<std::pair<CawSource, std::string>, int> face_counts;
    const auto name_for = [&](C cat, int idx, const char* noun) -> std::pair<std::string, std::string> {
        auto it = vpw2_names.find({ cat, idx });
        if (it != vpw2_names.end() && !it->second.first.empty()) {
            return { clean_label(it->second.first) + " " + noun, it->second.second };
        }
        return { std::string(noun) + " " + std::to_string(idx), std::string("vpw2_") + std::to_string(idx) };
    };

    // 1) ROM Base Faces (0x17F0..0x185D, 110 entries -> +42 Edit-only faces!) + palette 0x17EE
    if (const Bytes* fpal = vf.get(0x17EEu)) {
        for (int i = 0; i < 110; i++) {
            const Bytes* ftex = vf.get(uint32_t(0x17F0 + i));
            if (!ftex) continue;
            auto it = vpw2_names.find({ C::Face, i });
            const std::string disp = (it != vpw2_names.end() && !it->second.first.empty())
                ? it->second.first : ("Edit " + std::to_string(i + 1));
            const std::string sid = (it != vpw2_names.end() && !it->second.second.empty())
                ? it->second.second : ("vpw2_face_" + std::to_string(i + 1));
            emit_standalone_face(pb, CawSource::VPW2, disp, sid, 0, *ftex, *fpal, out_parts, seen_hashes, face_counts);
        }
    }
    // 2) Front Hair (0x185E..0x18CB, 110 entries -> +51 Edit-only!)
    std::map<std::string, int> fh_names;
    for (int i = 0; i < 110; i++) {
        const Bytes* tex = vf.get(uint32_t(0x185E + i));
        if (!tex) continue;
        auto [base, sid] = name_for(C::FrontHair, i, "Fringe");
        const int n = ++fh_names[base];
        const std::string label = (n > 1) ? (base + " " + std::to_string(n)) : base;
        emit_front_hair_part(pb, CawSource::VPW2, label, sid, *tex, true, out_parts, seen_hashes, skipped_stock_dups);
    }
    // 3) Facial Hair (0x18CC..0x18EA, 31 entries -> +13 Edit-only!)
    std::map<std::string, int> beard_names;
    for (int i = 0; i < 31; i++) {
        const Bytes* tex = vf.get(uint32_t(0x18CC + i));
        if (!tex) continue;
        auto [base, sid] = name_for(C::FacialHair, i + 1, "Beard");
        const int n = ++beard_names[base];
        const std::string label = (n > 1) ? (base + " " + std::to_string(n)) : base;
        emit_facial_hair_part(pb, CawSource::VPW2, label, sid, *tex, true, out_parts, seen_hashes, skipped_stock_dups);
    }
    // 4) Face Paints (0x18EB..0x1928, 62 entries) -> C::Mask bone 20
    std::map<std::string, int> mask_names;
    for (int i = 0; i < 62; i++) {
        const Bytes* tex = vf.get(uint32_t(0x18EB + i));
        if (!tex) continue;
        Bytes pal, ci4;
        if (!ci8_mask_to_ci4(*tex, 32, 64, i, pal, ci4)) continue;
        auto [base, sid] = name_for(C::Mask, i + 1, "Paint");
        const int n = ++mask_names[base];
        const std::string label = (n > 1) ? (base + " " + std::to_string(n)) : base;
        std::map<int, std::pair<Bytes, Bytes>> bones;
        bones[20] = { std::move(pal), std::move(ci4) };
        pb.build_layer_part(CawSource::VPW2, C::Mask, label, sid, bones, out_parts, seen_hashes, skipped_stock_dups);
    }
    // 5) Edit-Mode Masks (0x80046778: 22 entries of {front, extra, back, 0}) -> C::Mask bones 20 (front) + 5 (back)
    for (int k = 0; k < 22; k++) {
        const uint32_t va = 0x80046778u + uint32_t(k) * 8u;
        if (!valid_va(vpw2_rom, va, 8)) break;
        const uint16_t front_id = r16(vpw2_rom, va + 0);
        const uint16_t back_id  = r16(vpw2_rom, va + 4);
        std::map<int, std::pair<Bytes, Bytes>> bones;
        if (front_id) {
            if (const Bytes* ftex = vf.get(front_id)) {
                Bytes pal, ci4;
                if (ci8_mask_to_ci4(*ftex, 32, 64, k, pal, ci4)) bones[20] = { std::move(pal), std::move(ci4) };
            }
        }
        if (back_id) {
            if (const Bytes* btex = vf.get(back_id)) {
                Bytes pal, ci4;
                if (ci8_mask_to_ci4(*btex, 64, 32, k, pal, ci4)) bones[5] = { std::move(pal), std::move(ci4) };
            }
        }
        if (!bones.empty()) {
            const std::string label = "Mask " + std::to_string(k + 1);
            pb.build_layer_part(CawSource::VPW2, C::Mask, label, "vpw2_mask_" + std::to_string(k + 1),
                                bones, out_parts, seen_hashes, skipped_stock_dups);
        }
    }
    // 6) Edit-Mode Mask Pattern Overlays (0x19E4..0x19F9, 22 entries) -> C::Mask bone 20
    for (int k = 0; k < 22; k++) {
        const Bytes* ptex = vf.get(uint32_t(0x19E4 + k));
        if (!ptex) continue;
        Bytes pal, ci4;
        if (!ci8_mask_to_ci4(*ptex, 32, 64, k + 2, pal, ci4)) continue;
        std::map<int, std::pair<Bytes, Bytes>> bones;
        bones[20] = { std::move(pal), std::move(ci4) };
        pb.build_layer_part(CawSource::VPW2, C::Mask, "Mask Trim " + std::to_string(k + 1),
                            "vpw2_mtrim_" + std::to_string(k + 1), bones, out_parts, seen_hashes, skipped_stock_dups);
    }
}

// Extracts WCW/nWo Revenge's 33 unused Costume-Edit-only attires across body frames 0..4.
void extract_revenge_unused_attires(PackBuilder& pb,
                                    ri::Roms& roms,
                                    const fs::path& data_dir,
                                    const std::array<uint8_t, 64 * 32>& trunks_pelvis_mask,
                                    const std::array<uint8_t, 64 * 32>& shorts_pelvis_mask,
                                    const std::array<uint8_t, 64 * 32>& chest_neck_mask,
                                    std::vector<CawExtPart>& out_parts,
                                    std::unordered_set<std::string>& seen_hashes,
                                    std::map<std::pair<CawSource, std::string>, int>& name_counts,
                                    int& skipped_stock_dups) {
    if (!roms.rom("revenge") || !roms.files("revenge") || data_dir.empty()) return;
    std::error_code ec;
    if (!fs::is_regular_file(data_dir / "loadmaps" / "rev_bm.json", ec)) return;
    const ri::RomFiles& rf = *roms.files("revenge");

    try {
        const ri::Bytes img = ri::rev_match_image(roms, ri::RiData{ data_dir });
        auto img_r16 = [&](uint32_t a) { return ri::be16(img, a & 0x7FFFFFu); };
        auto img_r32 = [&](uint32_t a) { return ri::be32(img, a & 0x7FFFFFu); };

        int frame_counts[5] = {};
        for (int f = 0; f < 5; f++) frame_counts[f] = int(int16_t(img_r16(0x8003673Cu + uint32_t(f) * 2u)));

        uint32_t rep_code[5] = {};
        std::set<std::pair<int, int>> used_fa;
        const uint32_t ctab = img_r32(0x8003A594u);
        for (uint32_t g = 0; g < 10; g++) {
            const uint32_t p = img_r32(0x8003A4F8u + 8u * g);
            const uint32_t n = img_r16(0x8003A4FCu + 8u * g);
            for (uint32_t i = 0; i < n; i++) {
                const uint32_t rec = img_r32(p + 4u * i);
                const uint32_t code = img_r16(rec);
                const uint32_t idx = img[(rec & 0x7FFFFFu) + 2u];
                const int frame = int(img_r16(0x80031998u + 2u * idx) & 0x7Fu);
                if (frame < 0 || frame >= 5) continue;
                if (!rep_code[frame]) rep_code[frame] = code;
                for (uint32_t c = 0; c < 4; c++) {
                    const size_t o = (ctab & 0x7FFFFFu) + 42u * (4u * idx + c);
                    if (o + 38 < img.size()) used_fa.insert({ frame, int(img[o + 36]) });
                }
            }
        }

        for (int f = 0; f < 5; f++) {
            if (!rep_code[f] || frame_counts[f] <= 0) continue;
            for (int att = 0; att < frame_counts[f]; att++) {
                if (used_fa.count({ f, att })) continue;
                const ri::RevLoad L = ri::rev_load(img, rf, { { rep_code[f], 0u, uint32_t(att), 0u } });
                const auto cap = ri::rev_capture(L.ram, L.calls, 0);
                if (cap.empty()) continue;
                std::map<int, BakedBone> bones;
                for (const auto& [k, rp] : cap) {
                    if (!rp.tex || !rp.pal) continue;
                    BakedBone bb;
                    bb.tex = &(*rp.tex);
                    bb.pal = &(*rp.pal);
                    if (rp.mesh_bytes) bb.mesh = &(*rp.mesh_bytes);
                    else if (rp.mesh)  bb.mesh = rf.get(rp.mesh);
                    bones[k] = bb;
                }
                const std::string disp = "Edit F" + std::to_string(f + 1) + " #" + std::to_string(att + 1);
                const std::string sid  = "rev_edit_f" + std::to_string(f) + "_" + std::to_string(att);
                extract_baked_aki_costume(pb, CawSource::Revenge, disp, sid, bones,
                                          trunks_pelvis_mask, shorts_pelvis_mask, chest_neck_mask,
                                          out_parts, seen_hashes, name_counts, skipped_stock_dups);
            }
        }
    } catch (...) {}
}

// Extracts Virtual Pro Wrestling 64's unused Costume-Edit attires (6 unused) and Edit-Mode masks (1..20).
void extract_vpw64_unused_parts(PackBuilder& pb,
                                ri::Roms& roms,
                                const std::array<uint8_t, 64 * 32>& trunks_pelvis_mask,
                                const std::array<uint8_t, 64 * 32>& shorts_pelvis_mask,
                                const std::array<uint8_t, 64 * 32>& chest_neck_mask,
                                std::vector<CawExtPart>& out_parts,
                                std::unordered_set<std::string>& seen_hashes,
                                std::map<std::pair<CawSource, std::string>, int>& name_counts,
                                int& skipped_stock_dups) {
    auto vrom = roms.rom("vpw64");
    const ri::RomFiles* vf = roms.files("vpw64");
    if (!vrom || !vf) return;

    try {
        const auto recs = ri::aki97_roster(*vrom, "vpw64");
        if (recs.empty()) return;
        const uint32_t rep_code = uint32_t(recs[0].code);
        const ri::Bytes img = ri::vpw64_match_image(*vrom);

        auto capture_vpw64 = [&](const ri::WtLoad& L) -> std::map<int, ri::RevPart> {
            constexpr uint32_t kParts = 0x80061FA0u;
            std::map<int, uint32_t> mesh;
            for (const ri::WtCall& c : L.calls) {
                if (!c.mesh) continue;
                const int64_t o = int64_t(c.part) - int64_t(kParts);
                if (o > 0 && o < 23 * 0x28 && o % 0x28 == 0) mesh[int(o / 0x28)] = c.a;
            }
            std::map<int, ri::RevPart> out;
            for (const auto& [k, m] : mesh) {
                const uint32_t ps = kParts + 0x28u * uint32_t(k);
                const uint32_t ta = ri::be32(L.ram, (ps + 0x18u) & 0x7FFFFFu);
                const uint32_t pa = ri::be32(L.ram, (ps + 0x1Cu) & 0x7FFFFFu);
                ri::RevPart rp{ m, std::nullopt, std::nullopt };
                if (ta) {
                    const size_t t_at = ta & 0x7FFFFFu;
                    if (t_at + 8 <= L.ram.size()) {
                        const uint32_t tsz = ri::tex_size(&L.ram[t_at]);
                        if (t_at + tsz <= L.ram.size()) rp.tex = Bytes(L.ram.begin() + ptrdiff_t(t_at), L.ram.begin() + ptrdiff_t(t_at + tsz));
                    }
                }
                if (rp.tex && pa) {
                    const size_t p_at = pa & 0x7FFFFFu;
                    const uint32_t psz = ri::pal_size(rp.tex->data());
                    if (p_at + psz <= L.ram.size()) rp.pal = Bytes(L.ram.begin() + ptrdiff_t(p_at), L.ram.begin() + ptrdiff_t(p_at + psz));
                }
                out[k] = std::move(rp);
            }
            return out;
        };

        // Sweep all 126 attires (seen_hashes deduplicates the 120 already extracted from roster folders -> emits the 6 unused!)
        for (uint32_t att = 0; att < 126; att++) {
            ri::Vpw64Costume ovr{ att, 0u, { 1, 2, 3 } };
            const auto cap = capture_vpw64(ri::vpw64_load(img, *vf, rep_code, 0, &ovr));
            if (cap.empty()) continue;
            std::map<int, BakedBone> bones;
            for (const auto& [k, rp] : cap) {
                if (!rp.tex || !rp.pal) continue;
                BakedBone bb;
                bb.tex = &(*rp.tex);
                bb.pal = &(*rp.pal);
                if (rp.mesh) bb.mesh = vf->get(rp.mesh);
                bones[k] = bb;
            }
            extract_baked_aki_costume(pb, CawSource::VPW64, "Edit #" + std::to_string(att + 1),
                                      "vpw64_edit_" + std::to_string(att + 1), bones,
                                      trunks_pelvis_mask, shorts_pelvis_mask, chest_neck_mask,
                                      out_parts, seen_hashes, name_counts, skipped_stock_dups);
        }
        // Sweep VPW64's 21 Edit-Mode masks (1..20) -> standalone masked heads/faces
        std::map<std::pair<CawSource, std::string>, int> mask_face_counts;
        for (uint32_t m = 1; m <= 20; m++) {
            ri::Vpw64Costume ovr{ 0u, m, { 1, 2, 3 } };
            const auto cap = capture_vpw64(ri::vpw64_load(img, *vf, rep_code, 0, &ovr));
            auto it = cap.find(5);
            if (it == cap.end() || !it->second.tex || !it->second.pal) continue;
            emit_standalone_face(pb, CawSource::VPW64, "Mask " + std::to_string(m),
                                 "vpw64_mask_" + std::to_string(m), 0, *it->second.tex, *it->second.pal,
                                 out_parts, seen_hashes, mask_face_counts);
        }
    } catch (...) {}
}

// Extracts all new native No Mercy CAW parts added by No Mercy Plus V3 (zero UV conversion needed!).
// Deduplicates every item against stock No Mercy Rev 1 hashes so ONLY genuinely new NM+ V3 parts are emitted.
void extract_nmplus_v3_caw_parts(PackBuilder& pb,
                                 ri::Roms& roms,
                                 const fs::path& data_dir,
                                 std::vector<CawExtPart>& out_parts,
                                 std::unordered_set<std::string>& seen_hashes,
                                 int& skipped_stock_dups) {
    auto np_rom = roms.rom("nmplus_v3");
    const ri::RomFiles* npf = roms.files("nmplus_v3");
    if (!np_rom || !npf) return;

    // Build RAM image covering main segment (0x80000400) + NM+ V3 expansion tables (0x80400FF0).
    Bytes img;
    std::error_code ec;
    if (!data_dir.empty() && fs::is_regular_file(data_dir / "loadmaps" / "nm_pick.json", ec)) {
        try { img = ri::make_image("nm_pick", data_dir / "loadmaps", roms); } catch (...) {}
    }
    if (img.size() != ri::IMAGE_SIZE) {
        img.assign(ri::IMAGE_SIZE, 0);
        const size_t main_len = std::min<size_t>(353040u, np_rom->size() > 0x1000u ? np_rom->size() - 0x1000u : 0u);
        if (main_len) std::memcpy(&img[0x000400u], np_rom->data() + 0x1000u, main_len);
        if (np_rom->size() > 0x1BD1D0u) {
            const size_t exp_len = std::min<size_t>(651280u, np_rom->size() - 0x1BD1D0u);
            std::memcpy(&img[0x400FF0u], np_rom->data() + 0x1BD1D0u, exp_len);
        }
    }

    auto ok_va = [&](uint32_t va, size_t need = 4) -> bool {
        if ((va & 0xFF000000u) != 0x80000000u) return false;
        const uint32_t o = va & 0x7FFFFFu;
        return o >= 0x400u && size_t(o) + need <= img.size();
    };
    auto ir16 = [&](uint32_t va) { return ri::be16(img, va & 0x7FFFFFu); };
    auto ir32 = [&](uint32_t va) { return ri::be32(img, va & 0x7FFFFFu); };

    auto extract_layer_table = [&](C cat, uint32_t table_va, int max_count, const char* noun) {
        const NmLayerLayout& lay = nm_layout_for(cat);
        for (int i = 0; i < max_count; i++) {
            if (!ok_va(table_va + uint32_t(i) * 4u, 4)) break;
            const uint32_t desc_va = ir32(table_va + uint32_t(i) * 4u);
            if (!ok_va(desc_va, lay.nm_bones.size() * 2u)) continue;

            std::map<int, std::pair<Bytes, Bytes>> bones;
            for (size_t j = 0; j < lay.nm_bones.size(); j++) {
                const uint16_t pal_id = ir16(desc_va + uint32_t(j) * 2u);
                if (!pal_id || pal_id >= 0x6000u) continue;
                const Bytes* pal_p = npf->get(pal_id);
                const Bytes* tex_p = npf->get(uint32_t(pal_id) + 1u);
                if (!pal_p || !tex_p || pal_p->empty() || tex_p->size() < 8) continue;

                const int bone = lay.nm_bones[j];
                int ew = 64, eh = 32;
                nm_expected_dims(bone, ew, eh);
                const Bytes npal = normalize_layer_pal(*pal_p);
                const Bytes ntex = normalize_ci4_tex(*tex_p, ew, eh);
                if (ntex.empty() || !ci4_has_opaque_pixels(ntex, npal)) continue;
                bones[bone] = { npal, ntex };
            }
            if (bones.empty()) continue;
            pb.build_layer_part(CawSource::NoMercyPlus, cat,
                                std::string(noun) + " " + std::to_string(i + 1),
                                "nmplus_" + std::string(category_info(cat).key) + "_" + std::to_string(i),
                                bones, out_parts, seen_hashes, skipped_stock_dups);
        }
    };

    // Widened No Mercy Plus V3 descriptor tables (from ri_ports_parts.inc + stock addresses)
    extract_layer_table(C::RingAttire,     0x8040BE00u, 220, "Attire");
    extract_layer_table(C::UpperBody,      0x8040E850u, 200, "Top");
    extract_layer_table(C::EntranceAttire, 0x8004F89Cu,  64, "Entrance");
    extract_layer_table(C::Boots,          0x8004F2C8u,  80, "Boots");
    extract_layer_table(C::ElbowLeft,      0x8004D234u,  16, "Elbow");
    extract_layer_table(C::ElbowRight,     0x8004D234u,  16, "Elbow");
    extract_layer_table(C::KneeLeft,       0x8004EE4Cu,  24, "Knee");
    extract_layer_table(C::KneeRight,      0x8004EE4Cu,  24, "Knee");
    extract_layer_table(C::Wrist,          0x8004FCDCu,  16, "Wrist");
    extract_layer_table(C::Mask,           0x8004E2C0u,  64, "Mask");

    // Faces (0x8004BF00, u16 pal_id, tex = pal_id + 1)
    std::map<std::pair<CawSource, std::string>, int> face_counts;
    for (int i = 0; i < 180; i++) {
        if (!ok_va(0x8004BF00u + uint32_t(i) * 2u, 2)) break;
        const uint16_t pid = ir16(0x8004BF00u + uint32_t(i) * 2u);
        if (!pid || pid >= 0x6000u) continue;
        const Bytes* pal_p = npf->get(pid);
        const Bytes* tex_p = npf->get(uint32_t(pid) + 1u);
        if (!pal_p || !tex_p || tex_p->size() < 2056 || (*tex_p)[0] != 31 || (*tex_p)[1] != 63 || (*tex_p)[2] != 1) continue;
        emit_standalone_face(pb, CawSource::NoMercyPlus, "Plus " + std::to_string(i + 1),
                             "nmplus_face_" + std::to_string(i + 1), 0, *tex_p, *pal_p,
                             out_parts, seen_hashes, face_counts);
    }
    // Facial Hair (0x8004C340, u16 tex_id -> native 32x64 CI4)
    for (int i = 0; i < 64; i++) {
        if (!ok_va(0x8004C340u + uint32_t(i) * 2u, 2)) break;
        const uint16_t tid = ir16(0x8004C340u + uint32_t(i) * 2u);
        if (!tid || tid >= 0x6000u) continue;
        const Bytes* tp = npf->get(tid);
        if (!tp) continue;
        emit_facial_hair_part(pb, CawSource::NoMercyPlus, "Beard " + std::to_string(i + 1),
                              "nmplus_fh_" + std::to_string(i + 1), *tp, false,
                              out_parts, seen_hashes, skipped_stock_dups);
    }
    // Front Hair (0x800490AC, u16 tex_id -> native 32x64 CI4)
    for (int i = 0; i < 80; i++) {
        if (!ok_va(0x800490ACu + uint32_t(i) * 2u, 2)) break;
        const uint16_t tid = ir16(0x800490ACu + uint32_t(i) * 2u);
        if (!tid || tid >= 0x6000u) continue;
        const Bytes* tp = npf->get(tid);
        if (!tp) continue;
        emit_front_hair_part(pb, CawSource::NoMercyPlus, "Fringe " + std::to_string(i + 1),
                             "nmplus_fringe_" + std::to_string(i + 1), *tp, false,
                             out_parts, seen_hashes, skipped_stock_dups);
    }
}

}  // namespace

RomPartsReport extract_nm_rom_caw_parts(const fs::path& caw_root,
                                        const fs::path& roms_dir,
                                        const fs::path& wrestlers_root,
                                        const fs::path& data_dir) {
    RomPartsReport rep;
    PackBuilder pb;
    pb.caw_root = caw_root;

    // Locate ROMs from roms_dir (with fast non-recursive top-level check for No Mercy Rev 1 in parent folder).
    ri::Roms roms(roms_dir);
    auto nm_rom = roms.rom("nomercy");
    const ri::RomFiles* nm_files = roms.files("nomercy");
    std::unique_ptr<ri::RomFiles> fallback_nm_files;
    if (!nm_rom || !nm_files) {
        const ri::GameInfo* nmg = ri::game_info("nomercy");
        if (nmg) {
            std::error_code ec;
            for (const auto& ent : fs::directory_iterator(roms_dir.parent_path(), ec)) {
                if (!ent.is_regular_file(ec)) continue;
                std::string ext = ent.path().extension().string();
                for (char& ch : ext) ch = char(std::tolower(static_cast<unsigned char>(ch)));
                if (ext != ".z64" && ext != ".v64" && ext != ".n64") continue;
                Bytes b = ri::read_rom_file(ent.path());
                if (!b.empty() && sha1_hex(b) == nmg->sha1) {
                    nm_rom = std::make_shared<const Bytes>(std::move(b));
                    fallback_nm_files = std::make_unique<ri::RomFiles>(nm_rom, *nmg);
                    nm_files = fallback_nm_files.get();
                    break;
                }
            }
        }
    }
    if (nm_rom && nm_files) {
        collect_nm_stock_hashes(*nm_rom, *nm_files, pb.stock_hashes);
        rep.log.push_back("indexed " + std::to_string(pb.stock_hashes.size()) + " stock No Mercy CAW items for deduplication");
    }
    // Use No Mercy's actual stock cutouts:
    // - Trunks (0x1806) & Half Tights (0x1814) pelvis masks: keep crotch solid, trim inner-thigh flaps
    // - Base-mesh Crewneck T-Shirt b3 (0x2015) neck mask: clears NM's side-of-neck & collar-hole triangles
    const auto trunks_pelvis_mask = build_nm_stock_pelvis_mask(nm_files, 0x1806u);
    const auto shorts_pelvis_mask = build_nm_stock_pelvis_mask(nm_files, 0x1814u);
    const auto chest_neck_mask    = build_nm_stock_pelvis_mask(nm_files, 0x2015u);

    std::unordered_set<std::string> seen_hashes;
    std::map<CawSource, std::vector<CawExtPart>> by_source;

    // 1) WWF WrestleMania 2000 native CAW part tables
    if (auto wm_rom = roms.rom("wm2000"); wm_rom && roms.files("wm2000")) {
        const ri::RomFiles& wmf = *roms.files("wm2000");
        std::map<std::pair<C, int>, std::pair<std::string, std::string>> wm_names_map;
        try {
            const ri::Bytes ram = ri::wm_main_ram(*wm_rom);
            for (const ri::WmRecord& e : ri::wm_roster(ram)) {
                std::string full, shrt;
                ri::wm_names(e.raw_name, full, shrt);
                const std::string disp = !shrt.empty() ? shrt : full;
                if (disp.empty()) continue;
                std::string sid = disp;
                for (char& ch : sid) ch = (ch == ' ' || ch == '-') ? '_' : char(std::tolower(static_cast<unsigned char>(ch)));
                for (int c = 0; c < 4; c++) {
                    if (e.looks[c].size() < 32) continue;
                    const auto reg = [&](C cat, int id) {
                        if (id > 0) wm_names_map.emplace(std::make_pair(cat, id), std::make_pair(disp, sid));
                    };
                    reg(C::RingAttire,     e.looks[c][10]);
                    reg(C::UpperBody,      e.looks[c][13]);
                    if (e.looks[c].size() > 16) reg(C::EntranceAttire, e.looks[c][16]);
                    reg(C::Wrist,          e.looks[c][21]);
                    reg(C::ElbowLeft,      e.looks[c][23]);
                    reg(C::ElbowRight,     e.looks[c][25]);
                    reg(C::KneeLeft,       e.looks[c][27]);
                    reg(C::KneeRight,      e.looks[c][29]);
                    reg(C::Boots,          e.looks[c][31]);
                }
            }
        } catch (...) {}

        const std::vector<int> kBody17 = { 1, 2, 3, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19 };
        const std::vector<SrcCategorySpec> wm_specs = {
            { C::UpperBody,      0x80045914u, 0x80045004u, 58, kBody17,          "Top",      "Top" },
            { C::RingAttire,     0x80044E60u, 0x80044D04u, 87, kBody17,          "Attire",   "Attire" },
            { C::EntranceAttire, 0x80045BB8u, 0x80045B64u, 21, kBody17,          "Entrance", "Entrance" },
            { C::Boots,          0x80045F68u, 0u,          32, { 6, 8, 13, 15 }, "Boots",    "Boots" },
            { C::ElbowLeft,      0x80045CF8u, 0u,           6, { 12, 11 },       "Elbow",    "Elbow" },
            { C::ElbowRight,     0x80045CF8u, 0u,           6, { 12, 11 },       "Elbow",    "Elbow" },
            { C::KneeLeft,       0x80045D8Cu, 0u,          19, { 7, 6 },         "Knee",     "Knee" },
            { C::KneeRight,      0x80045D8Cu, 0u,          19, { 7, 6 },         "Knee",     "Knee" },
            { C::Wrist,          0x80045D28u, 0u,           7, { 11 },           "Wrist",    "Wrist" },
        };
        const size_t before = by_source[CawSource::WM2000].size();
        extract_source_rom(pb, CawSource::WM2000, *wm_rom, wmf, wm_specs, wm_names_map,
                           trunks_pelvis_mask, shorts_pelvis_mask, chest_neck_mask,
                           by_source[CawSource::WM2000], seen_hashes, rep.skipped_stock_dups);
        extract_wm2k_edit_head_parts(pb, wmf, wm_names_map,
                                     by_source[CawSource::WM2000], seen_hashes, rep.skipped_stock_dups);
        rep.log.push_back("WM2000 ROM: extracted " + std::to_string(by_source[CawSource::WM2000].size() - before) + " standalone mix-and-match + CAW-mode parts");
    }

    // 2) Virtual Pro Wrestling 2 native CAW part tables
    if (auto vpw2_rom = roms.rom("vpw2"); vpw2_rom && roms.files("vpw2")) {
        const ri::RomFiles& vf = *roms.files("vpw2");
        std::map<std::pair<C, int>, std::pair<std::string, std::string>> vpw2_names_map;
        const auto aliases = load_vpw2_aliases(data_dir, wrestlers_root);
        const Bytes* f6b = vf.get(0x6B);
        if (f6b && f6b->size() >= 49) {
            constexpr uint32_t kVpw2Roster = 0x8003FAB0u;
            for (int k = 1; k <= 98; k++) {
                if (!valid_va(*vpw2_rom, kVpw2Roster + uint32_t(k) * 4u)) continue;
                const uint32_t rec = r32(*vpw2_rom, kVpw2Roster + uint32_t(k) * 4u);
                if (!valid_va(*vpw2_rom, rec, 0x10)) continue;
                const uint16_t gid = r16(*vpw2_rom, rec);
                const uint16_t app0 = r16(*vpw2_rom, rec + 0x0Eu);
                auto ait = aliases.find(gid);
                if (ait == aliases.end()) ait = aliases.find(uint16_t(k));
                if (ait == aliases.end() || ait->second.empty()) continue;
                const std::string& disp = ait->second;
                std::string sid = disp;
                for (char& ch : sid) ch = (ch == ' ' || ch == '-') ? '_' : char(std::tolower(static_cast<unsigned char>(ch)));
                for (int c = 0; c < 4; c++) {
                    const size_t base = size_t(app0 + c) * 49u;
                    if (base + 36 > f6b->size()) continue;
                    const auto reg = [&](C cat, int id) {
                        if (id > 0) vpw2_names_map.emplace(std::make_pair(cat, id), std::make_pair(disp, sid));
                    };
                    reg(C::RingAttire,     (*f6b)[base + 2]);
                    reg(C::UpperBody,      (*f6b)[base + 5]);
                    reg(C::EntranceAttire, (*f6b)[base + 8]);
                    reg(C::Wrist,          (*f6b)[base + 16]);
                    reg(C::ElbowLeft,      (*f6b)[base + 18]);
                    reg(C::ElbowRight,     (*f6b)[base + 20]);
                    reg(C::KneeLeft,       (*f6b)[base + 22]);
                    reg(C::KneeRight,      (*f6b)[base + 24]);
                    reg(C::Boots,          (*f6b)[base + 26]);
                }
            }
        }

        const std::vector<int> kBody17 = { 1, 2, 3, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19 };
        const std::vector<SrcCategorySpec> vpw2_specs = {
            { C::UpperBody,      0x80044BACu, 0x8004438Cu,  52, kBody17,          "Top",      "Top" },
            { C::RingAttire,     0x80044160u, 0x80043F7Cu, 121, kBody17,          "Attire",   "Attire" },
            { C::EntranceAttire, 0x800451C0u, 0x80045140u,  32, kBody17,          "Entrance", "Entrance" },
            { C::Boots,          0x80045794u, 0u,           52, { 6, 8, 13, 15 }, "Boots",    "Boots" },
            { C::ElbowLeft,      0x800453D0u, 0u,            4, { 12, 11 },       "Elbow",    "Elbow" },
            { C::ElbowRight,     0x800453D0u, 0u,            4, { 12, 11 },       "Elbow",    "Elbow" },
            { C::KneeLeft,       0x800454A4u, 0u,           16, { 7, 6 },         "Knee",     "Knee" },
            { C::KneeRight,      0x800454A4u, 0u,           16, { 7, 6 },         "Knee",     "Knee" },
            { C::Wrist,          0x80045414u, 0u,           14, { 11 },           "Wrist",    "Wrist" },
        };
        const size_t before = by_source[CawSource::VPW2].size();
        extract_source_rom(pb, CawSource::VPW2, *vpw2_rom, vf, vpw2_specs, vpw2_names_map,
                           trunks_pelvis_mask, shorts_pelvis_mask, chest_neck_mask,
                           by_source[CawSource::VPW2], seen_hashes, rep.skipped_stock_dups);
        extract_vpw2_edit_head_parts(pb, *vpw2_rom, vf, vpw2_names_map,
                                     by_source[CawSource::VPW2], seen_hashes, rep.skipped_stock_dups);
        rep.log.push_back("VPW2 ROM: extracted " + std::to_string(by_source[CawSource::VPW2].size() - before) + " standalone mix-and-match + Edit-mode parts");
    }

    // 3) Standalone 32x64 CI8 Faces from all imported wrestler folders (WM2000, VPW2, Revenge, WT, VPW64, BaddBlood)
    extract_standalone_faces(pb, wrestlers_root, by_source, seen_hashes);

    // 4) Mix-and-match attire parts from remaining AKI games (Revenge folders + 18 built-in Revenge legends +
    //    33 unused Costume-Edit attires, VPW64 folders + 6 unused attires + 21 masks, World Tour, Badd Blood)
    {
        std::map<std::pair<CawSource, std::string>, int> aki_name_counts;
        const size_t rev_before = by_source[CawSource::Revenge].size();
        const size_t vpw64_before = by_source[CawSource::VPW64].size();
        const size_t wt_before = by_source[CawSource::WorldTour].size();
        const size_t bb_before = by_source[CawSource::BaddBlood].size();

        extract_builtin_revenge_legends(pb, roms, data_dir,
                                        trunks_pelvis_mask, shorts_pelvis_mask, chest_neck_mask,
                                        by_source[CawSource::Revenge], seen_hashes, aki_name_counts, rep.skipped_stock_dups);
        extract_baked_aki_folders(pb, wrestlers_root,
                                  trunks_pelvis_mask, shorts_pelvis_mask, chest_neck_mask,
                                  by_source, seen_hashes, aki_name_counts, rep.skipped_stock_dups);
        extract_revenge_unused_attires(pb, roms, data_dir,
                                       trunks_pelvis_mask, shorts_pelvis_mask, chest_neck_mask,
                                       by_source[CawSource::Revenge], seen_hashes, aki_name_counts, rep.skipped_stock_dups);
        extract_vpw64_unused_parts(pb, roms,
                                   trunks_pelvis_mask, shorts_pelvis_mask, chest_neck_mask,
                                   by_source[CawSource::VPW64], seen_hashes, aki_name_counts, rep.skipped_stock_dups);

        rep.log.push_back("Revenge (ROM legends + folders + edit-only): extracted " + std::to_string(by_source[CawSource::Revenge].size() - rev_before) + " mix-and-match parts");
        rep.log.push_back("VPW64 (folders + edit-only): extracted " + std::to_string(by_source[CawSource::VPW64].size() - vpw64_before) + " mix-and-match parts");
        rep.log.push_back("World Tour folders: extracted " + std::to_string(by_source[CawSource::WorldTour].size() - wt_before) + " mix-and-match parts");
        rep.log.push_back("Badd Blood folders: extracted " + std::to_string(by_source[CawSource::BaddBlood].size() - bb_before) + " mix-and-match parts");
    }

    // 4b) No Mercy Plus V3 native CAW parts (deduplicated against stock No Mercy Rev 1)
    {
        const size_t nmp_before = by_source[CawSource::NoMercyPlus].size();
        extract_nmplus_v3_caw_parts(pb, roms, data_dir, by_source[CawSource::NoMercyPlus], seen_hashes, rep.skipped_stock_dups);
        if (by_source[CawSource::NoMercyPlus].size() > nmp_before) {
            rep.log.push_back("No Mercy Plus V3 ROM: extracted " + std::to_string(by_source[CawSource::NoMercyPlus].size() - nmp_before) + " native CAW parts");
        }
    }

    // 5) Write deduplicated blobs + per-source CawSkeleton::NoMercy manifests under content/caw_parts/<src>_nm/
    if (!pb.write_blobs()) {
        rep.log.push_back("error: failed to write CAW blob files");
        return rep;
    }

    const std::vector<CawSkeletonBase> no_bases;
    for (auto& [src, parts] : by_source) {
        if (parts.empty()) continue;
        const std::string pack_name = std::string(source_key(src)) + "_nm";
        const std::string json = manifest_json(pack_name, src, parts, no_bases,
            "Standalone mix-and-match No Mercy CAW parts extracted directly from the player's ROMs.");
        const fs::path mpath = caw_root / pack_name / "caw_parts.json";
        try {
            ri::write_file(mpath, Bytes(json.begin(), json.end()));
            rep.packs_written++;
            rep.parts_written += int(parts.size());
        } catch (...) {}
    }

    // Write marker so startup knows v11 (all AKI games + WM2000/VPW2/Revenge/VPW64/NM+ CAW-mode parts) is complete.
    const std::string mark = "nm_mixmatch_v11\n";
    try { ri::write_file(caw_root / ".nm_mixmatch_v11", Bytes(mark.begin(), mark.end())); } catch (...) {}
    return rep;
}


}  // namespace caw
