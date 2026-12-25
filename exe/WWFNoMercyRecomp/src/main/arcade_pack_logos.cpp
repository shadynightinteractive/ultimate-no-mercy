// arcade_pack_logos.cpp -- Automated Game/Pack logo sourcing & native mock-logo badge generator.
#include "arcade_pack_logos.h"
#include "arcade_host.h"
#include "lodepng/lodepng.h"
#include "../romimport/ri_roms.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>

namespace fs = std::filesystem;

namespace {

constexpr int LOGO_SIZE = 256;

std::mutex g_logo_mu;
std::unordered_map<std::string, fs::path> g_logo_cache;
std::unique_ptr<ri::Roms> g_roms;

std::string to_lower_ascii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string to_upper_ascii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

std::string normalize_key(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (std::isalnum(c)) out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

std::string make_slug(const std::string& s) {
    std::string out;
    bool prev_us = false;
    for (unsigned char c : s) {
        if (std::isalnum(c)) {
            out.push_back(static_cast<char>(std::tolower(c)));
            prev_us = false;
        } else if (!prev_us && !out.empty()) {
            out.push_back('_');
            prev_us = true;
        }
    }
    while (!out.empty() && out.back() == '_') out.pop_back();
    if (out.empty()) out = "pack";
    if (out.size() > 48) out.resize(48);
    return out;
}

uint32_t fnv1a_hash(const std::string& s) {
    uint32_t h = 2166136261u;
    for (unsigned char c : s) {
        h ^= c;
        h *= 16777619u;
    }
    return h;
}

inline uint16_t read_be16(const uint8_t* p) {
    return static_cast<uint16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

// Decodes an AKI inline-palette "TEX\0" CI4/CI8 file to RGBA8.
bool decode_aki_tex_rgba(const ri::Bytes& d, std::vector<uint8_t>& out_rgba, int& out_w, int& out_h) {
    if (d.size() < 16 || d[0] != 'T' || d[1] != 'E' || d[2] != 'X' || d[3] != 0) return false;
    const int w = read_be16(d.data() + 4);
    const int h = read_be16(d.data() + 6);
    const int bpp = d[8];
    const int n_pal = read_be16(d.data() + 10);
    if (w < 16 || h < 16 || w > 1024 || h > 1024 || n_pal <= 0 || n_pal > 256) return false;
    const size_t px_off = 16u + 2u * static_cast<size_t>(n_pal);
    const size_t px_bytes = (static_cast<size_t>(w) * static_cast<size_t>(h) * static_cast<size_t>(bpp)) / 8u;
    if (px_off + px_bytes > d.size()) return false;

    uint8_t pal[256][4]{};
    for (int i = 0; i < n_pal; ++i) {
        const uint16_t v = read_be16(d.data() + 16u + 2u * static_cast<size_t>(i));
        pal[i][0] = static_cast<uint8_t>(((v >> 11) & 31) * 255 / 31);
        pal[i][1] = static_cast<uint8_t>(((v >> 6) & 31) * 255 / 31);
        pal[i][2] = static_cast<uint8_t>(((v >> 1) & 31) * 255 / 31);
        pal[i][3] = (v & 1) ? 255 : 0;
    }

    out_w = w;
    out_h = h;
    out_rgba.assign(static_cast<size_t>(w) * static_cast<size_t>(h) * 4u, 0);
    if (bpp == 8) {
        for (int i = 0; i < w * h; ++i) {
            const int idx = d[px_off + static_cast<size_t>(i)];
            if (idx < n_pal) std::memcpy(&out_rgba[static_cast<size_t>(i) * 4u], pal[idx], 4);
        }
        return true;
    }
    if (bpp == 4) {
        for (int i = 0; i < w * h; ++i) {
            const uint8_t b = d[px_off + static_cast<size_t>(i >> 1)];
            const int idx = (i & 1) ? (b & 0x0F) : (b >> 4);
            if (idx < n_pal) std::memcpy(&out_rgba[static_cast<size_t>(i) * 4u], pal[idx], 4);
        }
        return true;
    }
    return false;
}

// Trims dark/transparent borders and composites an RGBA logo centered onto a 256x256 dark metallic tile.
bool compose_logo_tile_png(const std::vector<uint8_t>& src, int sw, int sh, const fs::path& dst) {
    if (sw < 8 || sh < 8 || src.size() < static_cast<size_t>(sw) * static_cast<size_t>(sh) * 4u) return false;
    int x0 = sw, y0 = sh, x1 = -1, y1 = -1;
    for (int y = 0; y < sh; ++y) {
        for (int x = 0; x < sw; ++x) {
            const uint8_t* p = &src[(static_cast<size_t>(y) * static_cast<size_t>(sw) + static_cast<size_t>(x)) * 4u];
            if (p[3] >= 20 && (int(p[0]) + int(p[1]) + int(p[2])) >= 24) {
                if (x < x0) x0 = x;
                if (y < y0) y0 = y;
                if (x > x1) x1 = x;
                if (y > y1) y1 = y;
            }
        }
    }
    if (x1 < x0 || y1 < y0) return false;
    const int pad_x = std::max(2, (x1 - x0) / 24);
    const int pad_y = std::max(2, (y1 - y0) / 24);
    x0 = std::max(0, x0 - pad_x);
    y0 = std::max(0, y0 - pad_y);
    x1 = std::min(sw - 1, x1 + pad_x);
    y1 = std::min(sh - 1, y1 + pad_y);
    const int cw = x1 - x0 + 1;
    const int ch = y1 - y0 + 1;
    if (cw < 4 || ch < 4) return false;

    std::vector<uint8_t> out(static_cast<size_t>(LOGO_SIZE) * static_cast<size_t>(LOGO_SIZE) * 4u, 0);
    // Dark charcoal-navy vertical gradient plate matching No Mercy's Superstar Select tiles
    for (int y = 0; y < LOGO_SIZE; ++y) {
        const float t = float(y) / float(LOGO_SIZE - 1);
        const uint8_t r = static_cast<uint8_t>(16.0f + (8.0f - 16.0f) * t);
        const uint8_t g = static_cast<uint8_t>(20.0f + (10.0f - 20.0f) * t);
        const uint8_t b = static_cast<uint8_t>(32.0f + (16.0f - 32.0f) * t);
        for (int x = 0; x < LOGO_SIZE; ++x) {
            uint8_t* p = &out[(static_cast<size_t>(y) * LOGO_SIZE + static_cast<size_t>(x)) * 4u];
            p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
        }
    }

    const float inner = float(LOGO_SIZE) * 0.88f;
    const float scale = std::min(inner / float(cw), inner / float(ch));
    const int nw = std::max(1, static_cast<int>(std::round(float(cw) * scale)));
    const int nh = std::max(1, static_cast<int>(std::round(float(ch) * scale)));
    const int ox = (LOGO_SIZE - nw) / 2;
    const int oy = (LOGO_SIZE - nh) / 2;

    // Bilinear resample + alpha composite
    for (int dy = 0; dy < nh; ++dy) {
        const float fy = float(y0) + (float(dy) + 0.5f) * (float(ch) / float(nh)) - 0.5f;
        const int iy0 = std::clamp(static_cast<int>(std::floor(fy)), y0, y1);
        const int iy1 = std::clamp(iy0 + 1, y0, y1);
        const float wy = std::clamp(fy - float(iy0), 0.0f, 1.0f);
        for (int dx = 0; dx < nw; ++dx) {
            const float fx = float(x0) + (float(dx) + 0.5f) * (float(cw) / float(nw)) - 0.5f;
            const int ix0 = std::clamp(static_cast<int>(std::floor(fx)), x0, x1);
            const int ix1 = std::clamp(ix0 + 1, x0, x1);
            const float wx = std::clamp(fx - float(ix0), 0.0f, 1.0f);

            const uint8_t* p00 = &src[(static_cast<size_t>(iy0) * sw + ix0) * 4u];
            const uint8_t* p10 = &src[(static_cast<size_t>(iy0) * sw + ix1) * 4u];
            const uint8_t* p01 = &src[(static_cast<size_t>(iy1) * sw + ix0) * 4u];
            const uint8_t* p11 = &src[(static_cast<size_t>(iy1) * sw + ix1) * 4u];

            float rgba[4];
            for (int c = 0; c < 4; ++c) {
                const float top = float(p00[c]) * (1.0f - wx) + float(p10[c]) * wx;
                const float bot = float(p01[c]) * (1.0f - wx) + float(p11[c]) * wx;
                rgba[c] = top * (1.0f - wy) + bot * wy;
            }
            const float a = rgba[3] / 255.0f;
            uint8_t* dp = &out[(static_cast<size_t>(oy + dy) * LOGO_SIZE + static_cast<size_t>(ox + dx)) * 4u];
            for (int c = 0; c < 3; ++c) {
                const float v = rgba[c] * a + float(dp[c]) * (1.0f - a);
                dp[c] = static_cast<uint8_t>(std::clamp(std::round(v), 0.0f, 255.0f));
            }
            dp[3] = 255;
        }
    }

    std::error_code ec;
    fs::create_directories(dst.parent_path(), ec);
    return lodepng::encode(dst.string(), out, LOGO_SIZE, LOGO_SIZE) == 0;
}

// Compact crisp 5x7 uppercase/numeric/punctuation bitmap font for automated mock logos.
const uint8_t* glyph_5x7(char c) {
    static const uint8_t BLANK[7] = { 0, 0, 0, 0, 0, 0, 0 };
    static const struct { char ch; uint8_t r[7]; } FONT[] = {
        { 'A', { 0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
        { 'B', { 0x1E, 0x11, 0x11, 0x1E, 0x11, 0x11, 0x1E } },
        { 'C', { 0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E } },
        { 'D', { 0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C } },
        { 'E', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F } },
        { 'F', { 0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10 } },
        { 'G', { 0x0E, 0x11, 0x10, 0x17, 0x11, 0x11, 0x0F } },
        { 'H', { 0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11 } },
        { 'I', { 0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E } },
        { 'J', { 0x07, 0x02, 0x02, 0x02, 0x12, 0x12, 0x0C } },
        { 'K', { 0x11, 0x12, 0x14, 0x18, 0x14, 0x12, 0x11 } },
        { 'L', { 0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F } },
        { 'M', { 0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11 } },
        { 'N', { 0x11, 0x19, 0x15, 0x13, 0x11, 0x11, 0x11 } },
        { 'O', { 0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
        { 'P', { 0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10 } },
        { 'Q', { 0x0E, 0x11, 0x11, 0x11, 0x15, 0x12, 0x0D } },
        { 'R', { 0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11 } },
        { 'S', { 0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E } },
        { 'T', { 0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04 } },
        { 'U', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E } },
        { 'V', { 0x11, 0x11, 0x11, 0x11, 0x11, 0x0A, 0x04 } },
        { 'W', { 0x11, 0x11, 0x11, 0x15, 0x15, 0x1B, 0x11 } },
        { 'X', { 0x11, 0x11, 0x0A, 0x04, 0x0A, 0x11, 0x11 } },
        { 'Y', { 0x11, 0x11, 0x0A, 0x04, 0x04, 0x04, 0x04 } },
        { 'Z', { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F } },
        { '0', { 0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E } },
        { '1', { 0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E } },
        { '2', { 0x0E, 0x11, 0x01, 0x06, 0x08, 0x10, 0x1F } },
        { '3', { 0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E } },
        { '4', { 0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02 } },
        { '5', { 0x1F, 0x10, 0x1E, 0x01, 0x01, 0x11, 0x0E } },
        { '6', { 0x0E, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x0E } },
        { '7', { 0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08 } },
        { '8', { 0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E } },
        { '9', { 0x0E, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x0E } },
        { '\'', { 0x04, 0x04, 0x08, 0x00, 0x00, 0x00, 0x00 } },
        { '-', { 0x00, 0x00, 0x00, 0x1F, 0x00, 0x00, 0x00 } },
        { '&', { 0x0C, 0x12, 0x14, 0x08, 0x15, 0x12, 0x0D } },
        { '/', { 0x01, 0x02, 0x02, 0x04, 0x08, 0x08, 0x10 } },
        { '.', { 0x00, 0x00, 0x00, 0x00, 0x00, 0x0C, 0x0C } },
        { ':', { 0x00, 0x0C, 0x0C, 0x00, 0x0C, 0x0C, 0x00 } },
        { '!', { 0x04, 0x04, 0x04, 0x04, 0x04, 0x00, 0x04 } },
        { '+', { 0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00 } },
        { '(', { 0x02, 0x04, 0x08, 0x08, 0x08, 0x04, 0x02 } },
        { ')', { 0x08, 0x04, 0x02, 0x02, 0x02, 0x04, 0x08 } },
    };
    const char uc = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    for (const auto& e : FONT) {
        if (e.ch == uc) return e.r;
    }
    return BLANK;
}

void blend_px(std::vector<uint8_t>& buf, int W, int H, int x, int y, uint8_t r, uint8_t g, uint8_t b, float a) {
    if (x < 0 || y < 0 || x >= W || y >= H || a <= 0.0f) return;
    uint8_t* p = &buf[(static_cast<size_t>(y) * static_cast<size_t>(W) + static_cast<size_t>(x)) * 4u];
    const float aa = std::clamp(a, 0.0f, 1.0f);
    p[0] = static_cast<uint8_t>(std::clamp(std::round(float(r) * aa + float(p[0]) * (1.0f - aa)), 0.0f, 255.0f));
    p[1] = static_cast<uint8_t>(std::clamp(std::round(float(g) * aa + float(p[1]) * (1.0f - aa)), 0.0f, 255.0f));
    p[2] = static_cast<uint8_t>(std::clamp(std::round(float(b) * aa + float(p[2]) * (1.0f - aa)), 0.0f, 255.0f));
    p[3] = 255;
}

void draw_text_line(std::vector<uint8_t>& buf, int W, int H, const std::string& text,
                    int cx, int top_y, int scale, bool bold,
                    uint8_t top_r, uint8_t top_g, uint8_t top_b,
                    uint8_t bot_r, uint8_t bot_g, uint8_t bot_b) {
    if (text.empty() || scale <= 0) return;
    const int char_w = 5 * scale;
    const int gap = std::max(scale, static_cast<int>(std::round(scale * 1.4f)));
    const int total_w = static_cast<int>(text.size()) * (char_w + gap) - gap;
    const int start_x = cx - total_w / 2;
    const int shadow_d = std::max(2, scale / 2 + 1);
    const int extra = bold ? std::max(1, scale / 3) : 0;

    // Drop shadow pass
    for (size_t idx = 0; idx < text.size(); ++idx) {
        const uint8_t* g = glyph_5x7(text[idx]);
        const int gx = start_x + static_cast<int>(idx) * (char_w + gap);
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if (!((g[row] >> (4 - col)) & 1)) continue;
                for (int sy = 0; sy < scale; ++sy) {
                    for (int sx = 0; sx < scale + extra; ++sx) {
                        blend_px(buf, W, H, gx + col * scale + sx + shadow_d, top_y + row * scale + sy + shadow_d, 0, 0, 0, 0.72f);
                    }
                }
            }
        }
    }
    // Main metallic vertical-gradient fill pass
    for (size_t idx = 0; idx < text.size(); ++idx) {
        const uint8_t* g = glyph_5x7(text[idx]);
        const int gx = start_x + static_cast<int>(idx) * (char_w + gap);
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if (!((g[row] >> (4 - col)) & 1)) continue;
                for (int sy = 0; sy < scale; ++sy) {
                    const float t = float(row * scale + sy) / float(std::max(1, 7 * scale - 1));
                    const uint8_t cr = static_cast<uint8_t>(std::round(float(top_r) * (1.0f - t) + float(bot_r) * t));
                    const uint8_t cg = static_cast<uint8_t>(std::round(float(top_g) * (1.0f - t) + float(bot_g) * t));
                    const uint8_t cb = static_cast<uint8_t>(std::round(float(top_b) * (1.0f - t) + float(bot_b) * t));
                    for (int sx = 0; sx < scale + extra; ++sx) {
                        blend_px(buf, W, H, gx + col * scale + sx, top_y + row * scale + sy, cr, cg, cb, 1.0f);
                    }
                }
            }
        }
    }
}

std::vector<std::string> wrap_title_words(const std::string& raw_name, size_t max_chars_per_line) {
    std::string cleaned;
    cleaned.reserve(raw_name.size());
    for (char c : raw_name) {
        if (c == '_') cleaned.push_back(' ');
        else cleaned.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    }
    std::istringstream iss(cleaned);
    std::vector<std::string> words;
    std::string w;
    while (iss >> w) {
        // Trim author/version suffixes if title already has enough words
        if ((w == "BY" || w == "OPEN" || w == "BETA" || w == "PUBLIC") && words.size() >= 2) break;
        if (w.size() > max_chars_per_line) {
            w.resize(max_chars_per_line);
        }
        words.push_back(w);
        if (words.size() >= 6) break;
    }
    if (words.empty()) words.push_back("PACK");

    std::vector<std::string> lines;
    std::string cur;
    for (const auto& wd : words) {
        if (cur.empty()) {
            cur = wd;
        } else if (cur.size() + 1 + wd.size() <= max_chars_per_line) {
            cur.push_back(' ');
            cur += wd;
        } else {
            lines.push_back(cur);
            cur = wd;
            if (lines.size() >= 3) break;
        }
    }
    if (!cur.empty() && lines.size() < 4) lines.push_back(cur);
    return lines;
}

// Point-in-5-pointed-star test centered at (cx, cy) with outer radius R and inner radius r.
bool point_in_star5(float x, float y, float cx, float cy, float R, float r) {
    constexpr float kPi = 3.14159265358979323846f;
    float vx[10], vy[10];
    for (int i = 0; i < 10; ++i) {
        const float ang = -kPi * 0.5f + float(i) * (kPi / 5.0f);
        const float rad = (i % 2 == 0) ? R : r;
        vx[i] = cx + std::cos(ang) * rad;
        vy[i] = cy + std::sin(ang) * rad;
    }
    bool inside = false;
    for (int i = 0, j = 9; i < 10; j = i++) {
        const bool cond = ((vy[i] > y) != (vy[j] > y)) &&
                          (x < (vx[j] - vx[i]) * (y - vy[i]) / ((vy[j] - vy[i]) + 1e-6f) + vx[i]);
        if (cond) inside = !inside;
    }
    return inside;
}

bool generate_favorites_logo_png(const fs::path& dst) {
    constexpr int S = LOGO_SIZE * 2;
    std::vector<uint8_t> hi(static_cast<size_t>(S) * static_cast<size_t>(S) * 4u, 0);
    // Deep royal-navy & gold starburst backdrop
    for (int y = 0; y < S; ++y) {
        const float ty = float(y) / float(S - 1);
        for (int x = 0; x < S; ++x) {
            const float tx = float(x) / float(S - 1);
            const float dx = tx - 0.5f;
            const float dy = ty - 0.40f;
            const float rad = std::max(0.0f, 1.0f - std::sqrt(dx * dx + dy * dy) * 1.35f);
            const float r = 18.0f + 16.0f * (1.0f - ty) + 120.0f * rad * rad;
            const float g = 22.0f + 18.0f * (1.0f - ty) + 90.0f * rad * rad;
            const float b = 46.0f + 26.0f * (1.0f - ty) + 22.0f * rad * rad;
            uint8_t* p = &hi[(static_cast<size_t>(y) * S + static_cast<size_t>(x)) * 4u];
            p[0] = static_cast<uint8_t>(std::clamp(std::round(r), 0.0f, 255.0f));
            p[1] = static_cast<uint8_t>(std::clamp(std::round(g), 0.0f, 255.0f));
            p[2] = static_cast<uint8_t>(std::clamp(std::round(b), 0.0f, 255.0f));
            p[3] = 255;
        }
    }
    // Gold border + accent bars
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            const bool bar = ((y >= 18 && y < 30) || (y >= S - 30 && y < S - 18)) && (x >= 24 && x < S - 24);
            if (bar) blend_px(hi, S, S, x, y, 245, 198, 48, 0.94f);
            const bool frame = ((x >= 10 && x < 14) || (x >= S - 14 && x < S - 10) ||
                                (y >= 10 && y < 14) || (y >= S - 14 && y < S - 10)) &&
                               (x >= 10 && x < S - 10 && y >= 10 && y < S - 10);
            if (frame) blend_px(hi, S, S, x, y, 255, 224, 110, 0.65f);
        }
    }
    // Large championship gold 5-pointed star emblem with drop shadow & metallic highlight
    const float scx = S * 0.5f;
    const float scy = S * 0.39f;
    const float star_R = 132.0f;
    const float star_r = 54.0f;
    for (int y = 40; y < S - 140; ++y) {
        for (int x = 80; x < S - 80; ++x) {
            if (point_in_star5(float(x) - 6.0f, float(y) - 8.0f, scx, scy, star_R + 4.0f, star_r + 3.0f)) {
                blend_px(hi, S, S, x, y, 0, 0, 0, 0.55f);
            }
            if (point_in_star5(float(x), float(y), scx, scy, star_R + 4.0f, star_r + 3.0f)) {
                blend_px(hi, S, S, x, y, 128, 76, 10, 1.0f);
            }
            if (point_in_star5(float(x), float(y), scx, scy, star_R - 2.0f, star_r - 2.0f)) {
                const float shade = std::clamp((float(y) - (scy - star_R)) / (2.0f * star_R), 0.0f, 1.0f);
                const uint8_t cr = static_cast<uint8_t>(255.0f - 28.0f * shade);
                const uint8_t cg = static_cast<uint8_t>(236.0f - 84.0f * shade);
                const uint8_t cb = static_cast<uint8_t>(112.0f - 88.0f * shade);
                blend_px(hi, S, S, x, y, cr, cg, cb, 1.0f);
            }
        }
    }
    draw_text_line(hi, S, S, "FAVORITES", S / 2, S - 146, 9, true, 255, 246, 175, 242, 182, 34);
    draw_text_line(hi, S, S, "TOP PICKS", S / 2, S - 72, 4, false, 232, 238, 255, 170, 186, 224);

    std::vector<uint8_t> out(static_cast<size_t>(LOGO_SIZE) * static_cast<size_t>(LOGO_SIZE) * 4u, 255);
    for (int y = 0; y < LOGO_SIZE; ++y) {
        for (int x = 0; x < LOGO_SIZE; ++x) {
            const uint8_t* a = &hi[(static_cast<size_t>(y * 2) * S + static_cast<size_t>(x * 2)) * 4u];
            const uint8_t* b = &hi[(static_cast<size_t>(y * 2) * S + static_cast<size_t>(x * 2 + 1)) * 4u];
            const uint8_t* c = &hi[(static_cast<size_t>(y * 2 + 1) * S + static_cast<size_t>(x * 2)) * 4u];
            const uint8_t* d = &hi[(static_cast<size_t>(y * 2 + 1) * S + static_cast<size_t>(x * 2 + 1)) * 4u];
            uint8_t* dp = &out[(static_cast<size_t>(y) * LOGO_SIZE + static_cast<size_t>(x)) * 4u];
            for (int k = 0; k < 3; ++k) dp[k] = static_cast<uint8_t>((int(a[k]) + int(b[k]) + int(c[k]) + int(d[k]) + 2) / 4);
            dp[3] = 255;
        }
    }
    std::error_code ec;
    fs::create_directories(dst.parent_path(), ec);
    return lodepng::encode(dst.string(), out, LOGO_SIZE, LOGO_SIZE) == 0;
}

bool generate_favorite_star_icon_png(const fs::path& dst) {
    constexpr int OUT_S = 64;
    constexpr int S = OUT_S * 2;
    std::vector<uint8_t> hi(static_cast<size_t>(S) * static_cast<size_t>(S) * 4u, 0);
    const float cx = S * 0.5f;
    const float cy = S * 0.52f;
    const float R = S * 0.44f;
    const float r = S * 0.19f;
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            uint8_t* p = &hi[(static_cast<size_t>(y) * S + static_cast<size_t>(x)) * 4u];
            if (point_in_star5(float(x), float(y), cx, cy, R - 4.0f, r - 2.0f)) {
                const float shade = std::clamp((float(y) - (cy - R)) / (2.0f * R), 0.0f, 1.0f);
                p[0] = static_cast<uint8_t>(255.0f - 22.0f * shade);
                p[1] = static_cast<uint8_t>(238.0f - 78.0f * shade);
                p[2] = static_cast<uint8_t>(96.0f - 72.0f * shade);
                p[3] = 255;
            } else if (point_in_star5(float(x), float(y), cx, cy, R + 2.0f, r + 2.0f)) {
                p[0] = 36; p[1] = 22; p[2] = 6; p[3] = 245;
            } else if (point_in_star5(float(x) - 3.0f, float(y) - 4.0f, cx, cy, R + 2.0f, r + 2.0f)) {
                p[0] = 0; p[1] = 0; p[2] = 0; p[3] = 140;
            }
        }
    }
    std::vector<uint8_t> out(static_cast<size_t>(OUT_S) * static_cast<size_t>(OUT_S) * 4u, 0);
    for (int y = 0; y < OUT_S; ++y) {
        for (int x = 0; x < OUT_S; ++x) {
            const uint8_t* q[4] = {
                &hi[(static_cast<size_t>(y * 2) * S + static_cast<size_t>(x * 2)) * 4u],
                &hi[(static_cast<size_t>(y * 2) * S + static_cast<size_t>(x * 2 + 1)) * 4u],
                &hi[(static_cast<size_t>(y * 2 + 1) * S + static_cast<size_t>(x * 2)) * 4u],
                &hi[(static_cast<size_t>(y * 2 + 1) * S + static_cast<size_t>(x * 2 + 1)) * 4u],
            };
            uint8_t* dp = &out[(static_cast<size_t>(y) * OUT_S + static_cast<size_t>(x)) * 4u];
            int asum = 0, rsum = 0, gsum = 0, bsum = 0;
            for (int k = 0; k < 4; ++k) {
                asum += q[k][3];
                rsum += int(q[k][0]) * int(q[k][3]);
                gsum += int(q[k][1]) * int(q[k][3]);
                bsum += int(q[k][2]) * int(q[k][3]);
            }
            dp[3] = static_cast<uint8_t>((asum + 2) / 4);
            if (asum > 0) {
                dp[0] = static_cast<uint8_t>(std::min(255, rsum / asum));
                dp[1] = static_cast<uint8_t>(std::min(255, gsum / asum));
                dp[2] = static_cast<uint8_t>(std::min(255, bsum / asum));
            }
        }
    }
    std::error_code ec;
    fs::create_directories(dst.parent_path(), ec);
    return lodepng::encode(dst.string(), out, OUT_S, OUT_S) == 0;
}

// Generates a crisp, legible 256x256 stylized mock-logo PNG for any pack without custom artwork.
bool generate_mock_logo_png(const std::string& pack_name, bool is_mod, const fs::path& dst) {
    if (normalize_key(pack_name) == "favorites") {
        return generate_favorites_logo_png(dst);
    }
    // Render at 2x (512x512) and box-downsample to 256x256 for crisp anti-aliased typography!
    constexpr int S = LOGO_SIZE * 2;
    std::vector<uint8_t> hi(static_cast<size_t>(S) * static_cast<size_t>(S) * 4u, 0);

    // Choose rich signature accent color (deterministic by pack name, with iconic overrides)
    struct Theme { uint8_t ar, ag, ab; uint8_t br, bg, bb; };
    static const Theme PALETTE[] = {
        { 225, 42, 48,   34, 14, 20 },  // Attitude crimson
        {  48, 132, 232, 14, 24, 46 },  // Electric steel blue
        { 232, 178, 38,  38, 28, 12 },  // Championship gold
        {  46, 188, 118, 12, 34, 24 },  // Emerald ring
        { 176, 78, 235,  30, 16, 44 },  // Royal purple
        { 235, 112, 36,  40, 22, 12 },  // Hardcore amber
    };
    const std::string key = normalize_key(pack_name);
    Theme th = PALETTE[fnv1a_hash(key) % (sizeof(PALETTE) / sizeof(PALETTE[0]))];
    if (key.find("wwe13") != std::string::npos)      th = PALETTE[0];
    else if (key.find("nomercyplus") != std::string::npos) th = PALETTE[2];
    else if (key.find("streetfighter") != std::string::npos) th = PALETTE[5];

    // Background radial + vertical metallic sheen
    for (int y = 0; y < S; ++y) {
        const float ty = float(y) / float(S - 1);
        for (int x = 0; x < S; ++x) {
            const float tx = float(x) / float(S - 1);
            const float dx = tx - 0.5f;
            const float dy = ty - 0.45f;
            const float rad = std::max(0.0f, 1.0f - std::sqrt(dx * dx + dy * dy) * 1.45f);
            const float diag = std::max(0.0f, 1.0f - std::fabs((tx * 0.8f + ty * 0.5f) - 0.62f) * 3.2f) * 0.25f;
            const float r = float(th.br) * (0.65f + 0.55f * (1.0f - ty)) + float(th.ar) * (0.20f * rad + diag * 0.45f);
            const float g = float(th.bg) * (0.65f + 0.55f * (1.0f - ty)) + float(th.ag) * (0.20f * rad + diag * 0.45f);
            const float b = float(th.bb) * (0.65f + 0.55f * (1.0f - ty)) + float(th.ab) * (0.20f * rad + diag * 0.45f);
            uint8_t* p = &hi[(static_cast<size_t>(y) * S + static_cast<size_t>(x)) * 4u];
            p[0] = static_cast<uint8_t>(std::clamp(std::round(r), 0.0f, 255.0f));
            p[1] = static_cast<uint8_t>(std::clamp(std::round(g), 0.0f, 255.0f));
            p[2] = static_cast<uint8_t>(std::clamp(std::round(b), 0.0f, 255.0f));
            p[3] = 255;
        }
    }

    // Crisp accent stripes top & bottom + inner frame border
    for (int y = 0; y < S; ++y) {
        for (int x = 0; x < S; ++x) {
            const bool top_bar = (y >= 18 && y < 30 && x >= 24 && x < S - 24);
            const bool bot_bar = (y >= S - 30 && y < S - 18 && x >= 24 && x < S - 24);
            if (top_bar || bot_bar) {
                blend_px(hi, S, S, x, y, th.ar, th.ag, th.ab, 0.92f);
            }
            const bool frame = ((x >= 10 && x < 14) || (x >= S - 14 && x < S - 10) ||
                                (y >= 10 && y < 14) || (y >= S - 14 && y < S - 10)) &&
                               (x >= 10 && x < S - 10 && y >= 10 && y < S - 10);
            if (frame) {
                blend_px(hi, S, S, x, y, 220, 228, 242, 0.35f);
            }
        }
    }

    // Wrap title and pick largest clean font scale that fits comfortably inside 84% width & vertical budget
    std::vector<std::string> lines = wrap_title_words(pack_name, 11);
    size_t max_len = 1;
    for (const auto& l : lines) max_len = std::max(max_len, l.size());

    const int max_w_px = static_cast<int>(S * 0.84f);
    const int max_h_px = static_cast<int>(S * 0.56f);
    int scale = 16;
    while (scale > 4) {
        const int cw = 5 * scale;
        const int gap = std::max(scale, static_cast<int>(std::round(scale * 1.4f)));
        const int line_w = static_cast<int>(max_len) * (cw + gap) - gap;
        const int line_h = 7 * scale;
        const int vgap = static_cast<int>(std::round(scale * 2.6f));
        const int total_h = static_cast<int>(lines.size()) * line_h + std::max(0, static_cast<int>(lines.size()) - 1) * vgap;
        if (line_w <= max_w_px && total_h <= max_h_px) break;
        --scale;
    }

    const int line_h = 7 * scale;
    const int vgap = static_cast<int>(std::round(scale * 2.6f));
    const int total_h = static_cast<int>(lines.size()) * line_h + std::max(0, static_cast<int>(lines.size()) - 1) * vgap;
    const int start_y = (S - 36 - total_h) / 2 + 8;

    for (size_t i = 0; i < lines.size(); ++i) {
        const int ly = start_y + static_cast<int>(i) * (line_h + vgap);
        draw_text_line(hi, S, S, lines[i], S / 2, ly, scale, true,
                       255, 255, 255, 210, 218, 232);
    }

    // Subtle sub-tag at bottom
    const std::string sub = (key.find("wwe13") != std::string::npos) ? "ROSTER PACK"
                          : (is_mod ? "MOD PACK" : "GAME ROSTER");
    draw_text_line(hi, S, S, sub, S / 2, S - 76, 4, false,
                   static_cast<uint8_t>(std::min(255, int(th.ar) + 45)),
                   static_cast<uint8_t>(std::min(255, int(th.ag) + 45)),
                   static_cast<uint8_t>(std::min(255, int(th.ab) + 45)),
                   th.ar, th.ag, th.ab);

    // 2x2 box downsample to 256x256
    std::vector<uint8_t> out(static_cast<size_t>(LOGO_SIZE) * static_cast<size_t>(LOGO_SIZE) * 4u, 255);
    for (int y = 0; y < LOGO_SIZE; ++y) {
        for (int x = 0; x < LOGO_SIZE; ++x) {
            const uint8_t* a = &hi[(static_cast<size_t>(y * 2) * S + static_cast<size_t>(x * 2)) * 4u];
            const uint8_t* b = &hi[(static_cast<size_t>(y * 2) * S + static_cast<size_t>(x * 2 + 1)) * 4u];
            const uint8_t* c = &hi[(static_cast<size_t>(y * 2 + 1) * S + static_cast<size_t>(x * 2)) * 4u];
            const uint8_t* d = &hi[(static_cast<size_t>(y * 2 + 1) * S + static_cast<size_t>(x * 2 + 1)) * 4u];
            uint8_t* dp = &out[(static_cast<size_t>(y) * LOGO_SIZE + static_cast<size_t>(x)) * 4u];
            for (int k = 0; k < 3; ++k) {
                dp[k] = static_cast<uint8_t>((int(a[k]) + int(b[k]) + int(c[k]) + int(d[k]) + 2) / 4);
            }
            dp[3] = 255;
        }
    }

    std::error_code ec;
    fs::create_directories(dst.parent_path(), ec);
    return lodepng::encode(dst.string(), out, LOGO_SIZE, LOGO_SIZE) == 0;
}

fs::path find_folder_logo(const fs::path& root, const std::string& pack_name) {
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return {};
    const std::string want_norm = normalize_key(pack_name);
    for (const auto& ent : fs::directory_iterator(root, ec)) {
        if (!ent.is_directory(ec)) continue;
        const std::string dir_norm = normalize_key(ent.path().filename().string());
        if (dir_norm != want_norm) continue;
        for (const char* fn : { "pack_logo.png", "logo.png" }) {
            const fs::path p = ent.path() / fn;
            if (fs::is_regular_file(p, ec)) return p;
        }
    }
    return {};
}

bool extract_official_rom_logo(const std::string& pack_name, const fs::path& dst) {
    const std::string key = normalize_key(pack_name);
    const char* rom_key = nullptr;
    uint32_t fid = 0;
    uint32_t fid_alt = 0;

    if (key == "wwfnomercy" || key == "nomercy") {
        rom_key = "nomercy"; fid = 0x458Au;
    } else if (key == "nomercyplus" || key == "wwfnomercyplus") {
        rom_key = "nmplus_v3"; fid = 0x458Au;
    } else if (key == "wm2000" || key == "wrestlemania2000" || key == "wwfwrestlemania2000") {
        rom_key = "wm2000"; fid = 0x0012u;
    } else if (key == "revenge" || key == "wcwnworevenge") {
        rom_key = "revenge"; fid = 0x0009u;
    } else if (key == "worldtour" || key == "wcwnwoworldtour" || key == "wcwvsnwoworldtour") {
        rom_key = "worldtour"; fid = 0x007Du;
    } else if (key == "vpw64" || key == "virtualprowrestling64") {
        rom_key = "vpw64"; fid = 0x003Du;
    } else if (key == "vpw2" || key == "virtualprowrestling2") {
        rom_key = "vpw2"; fid = 0x0015u;
    } else if (key.find("baddblood") != std::string::npos) {
        rom_key = "baddblood"; fid = 0x0012u;
    } else {
        return false;
    }

    const fs::path prog = arcade::program_folder();
    if (!g_roms) {
        g_roms = std::make_unique<ri::Roms>(prog / "roms");
    }

    const ri::RomFiles* rf = g_roms->files(rom_key);
    std::unique_ptr<ri::RomFiles> fallback_rf;
    if (!rf && std::strcmp(rom_key, "nomercy") == 0) {
        // Fallback: use wwf.nomercy.us.z64 sitting beside the executable if roms/ has no copy.
        std::error_code ec;
        const fs::path root_rom = prog / "wwf.nomercy.us.z64";
        if (fs::is_regular_file(root_rom, ec)) {
            if (const ri::GameInfo* gi = ri::game_info("nomercy")) {
                ri::Bytes b = ri::read_rom_file(root_rom);
                if (!b.empty()) {
                    fallback_rf = std::make_unique<ri::RomFiles>(std::make_shared<ri::Bytes>(std::move(b)), *gi);
                    rf = fallback_rf.get();
                }
            }
        }
    }
    if (!rf) return false;

    for (uint32_t try_fid : { fid, fid_alt }) {
        if (try_fid == 0) continue;
        const ri::Bytes* d = rf->get(try_fid);
        if (!d) continue;
        std::vector<uint8_t> rgba;
        int w = 0, h = 0;
        if (decode_aki_tex_rgba(*d, rgba, w, h) && compose_logo_tile_png(rgba, w, h, dst)) {
            return true;
        }
    }
    return false;
}

}  // namespace

std::filesystem::path arcade_pack_logo_path(const std::string& pack_name, bool is_mod) {
    std::lock_guard<std::mutex> lk(g_logo_mu);
    const std::string cache_key = (is_mod ? "m:" : "g:") + normalize_key(pack_name);
    auto it = g_logo_cache.find(cache_key);
    if (it != g_logo_cache.end()) return it->second;

    const fs::path prog = arcade::program_folder();
    std::error_code ec;

    // 1. Check explicit/imported pack_logo.png or logo.png inside wrestlers/Groups/, wrestlers/Custom/, wrestlers/Mods/, or wrestlers/
    for (const fs::path& base_dir : {
             prog / "wrestlers" / "Groups",
             prog / "wrestlers" / "Custom",
             is_mod ? (prog / "wrestlers" / "Mods") : (prog / "wrestlers"),
             is_mod ? (prog / "wrestlers") : (prog / "wrestlers" / "Mods"),
         }) {
        fs::path p = find_folder_logo(base_dir, pack_name);
        if (!p.empty()) {
            g_logo_cache[cache_key] = p;
            return p;
        }
    }
    {
        const fs::path cg_png = prog / "content" / "custom_groups" / (make_slug(pack_name) + ".png");
        if (fs::is_regular_file(cg_png, ec)) {
            g_logo_cache[cache_key] = cg_png;
            return cg_png;
        }
    }

    // 2. Check cached PNG in content/pack_logos/
    const fs::path cache_dir = prog / "content" / "pack_logos";
    const fs::path cached = cache_dir / ("v1_" + make_slug(pack_name) + ".png");
    if (fs::is_regular_file(cached, ec)) {
        g_logo_cache[cache_key] = cached;
        return cached;
    }

    // 3. Extract native ROM title logo TEX\0 from the player's own ROMs
    if (extract_official_rom_logo(pack_name, cached)) {
        g_logo_cache[cache_key] = cached;
        return cached;
    }

    // 4. Automatically generate crisp stylized mock-logo PNG (for any unsupported pack/mod)
    if (generate_mock_logo_png(pack_name, is_mod, cached)) {
        g_logo_cache[cache_key] = cached;
        return cached;
    }

    g_logo_cache[cache_key] = fs::path();
    return fs::path();
}

std::filesystem::path arcade_favorite_star_icon_path() {
    std::lock_guard<std::mutex> lk(g_logo_mu);
    auto it = g_logo_cache.find("_fav_star_icon");
    if (it != g_logo_cache.end()) return it->second;
    const fs::path cached = arcade::program_folder() / "content" / "pack_logos" / "v1_fav_star.png";
    std::error_code ec;
    if (!fs::is_regular_file(cached, ec)) {
        if (!generate_favorite_star_icon_png(cached)) {
            g_logo_cache["_fav_star_icon"] = fs::path();
            return fs::path();
        }
    }
    g_logo_cache["_fav_star_icon"] = cached;
    return cached;
}
