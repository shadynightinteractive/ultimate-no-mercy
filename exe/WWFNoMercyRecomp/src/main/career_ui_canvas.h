// career_ui_canvas.h -- Backend-agnostic 1280x720 2D UI canvas for Career Mode & Show Opening.
// Consumed by arcade_view.cpp right before Frame submission (works identically on D3D12, Vulkan, and QA screenshots).
// Supports authentic WWF No Mercy N64 ROM bitmap font (0x4477), 64x64 CI4 wrestler portraits,
// 128x32 ROM Championship Belt graphics (0x461F..0x4627), slanted tabs, and No Mercy green glow highlights.
#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace career_ui {

constexpr float kCanvasW = 1280.0f;
constexpr float kCanvasH = 720.0f;

struct Cmd {
    enum Kind : uint8_t { RECT, IMAGE, TEXT, PORTRAIT, ROM_TEX };
    Kind kind = RECT;
    float x = 0.0f, y = 0.0f, w = 0.0f, h = 0.0f;
    float skew_x = 0.0f;            // top-edge horizontal shift (for No Mercy slanted tabs & italic ROM titles)
    uint32_t col_top = 0xFFFFFFFFu; // 0xRRGGBBAA
    uint32_t col_bot = 0xFFFFFFFFu; // 0xRRGGBBAA
    float size_px = 20.0f;
    float max_w = 0.0f;
    uint8_t align = 0;      // 0=left, 1=center, 2=right
    bool shadow = true;
    bool use_nm_font = false;       // true = real WWF No Mercy N64 ROM bitmap font (0x4477) with black outline
    bool cover_crop = false;
    bool full_viewport = false;
    uint16_t rom_file_id = 0u;      // for ROM_TEX (e.g. 0x461F..0x4627 WWF Championship belts)
    std::string text;               // TEXT string or PORTRAIT wrestler sid
    std::filesystem::path image_path;
};

struct Canvas {
    std::vector<Cmd> cmds;

    void clear() { cmds.clear(); }

    void fill_rect(float x, float y, float w, float h, uint32_t rgba, float skew_x = 0.0f) {
        Cmd c; c.kind = Cmd::RECT; c.x = x; c.y = y; c.w = w; c.h = h; c.skew_x = skew_x;
        c.col_top = rgba; c.col_bot = rgba;
        cmds.push_back(std::move(c));
    }

    void grad_rect(float x, float y, float w, float h, uint32_t rgba_top, uint32_t rgba_bot, float skew_x = 0.0f) {
        Cmd c; c.kind = Cmd::RECT; c.x = x; c.y = y; c.w = w; c.h = h; c.skew_x = skew_x;
        c.col_top = rgba_top; c.col_bot = rgba_bot;
        cmds.push_back(std::move(c));
    }

    void outline_rect(float x, float y, float w, float h, float t, uint32_t rgba) {
        fill_rect(x, y, w, t, rgba);
        fill_rect(x, y + h - t, w, t, rgba);
        fill_rect(x, y + t, t, h - 2.0f * t, rgba);
        fill_rect(x + w - t, y + t, t, h - 2.0f * t, rgba);
    }

    void image(const std::filesystem::path& path, float x, float y, float w, float h,
               float alpha = 1.0f, bool cover_crop = false, bool full_viewport = false) {
        if (path.empty()) return;
        Cmd c; c.kind = Cmd::IMAGE; c.x = x; c.y = y; c.w = w; c.h = h;
        uint8_t a = static_cast<uint8_t>(alpha <= 0.0f ? 0 : (alpha >= 1.0f ? 255 : int(alpha * 255.0f + 0.5f)));
        c.col_top = 0xFFFFFF00u | a;
        c.image_path = path;
        c.cover_crop = cover_crop;
        c.full_viewport = full_viewport;
        cmds.push_back(std::move(c));
    }

    void text(const std::string& s, float x, float y, float size_px, uint32_t rgba,
              uint8_t align = 0, float max_w = 0.0f, bool shadow = true) {
        if (s.empty()) return;
        Cmd c; c.kind = Cmd::TEXT; c.x = x; c.y = y; c.size_px = size_px;
        c.col_top = rgba; c.align = align; c.max_w = max_w; c.shadow = shadow;
        c.use_nm_font = false;
        c.text = s;
        cmds.push_back(std::move(c));
    }

    // Authentic WWF No Mercy N64 ROM proportional bitmap font (0x4477) with crisp 1px black outline.
    void nm_text(const std::string& s, float x, float y, float size_px, uint32_t rgba,
                 uint8_t align = 0, float max_w = 0.0f, bool italic = false) {
        if (s.empty()) return;
        Cmd c; c.kind = Cmd::TEXT; c.x = x; c.y = y; c.size_px = size_px;
        c.col_top = rgba; c.align = align; c.max_w = max_w; c.shadow = true;
        c.use_nm_font = true;
        c.skew_x = italic ? (size_px * 0.16f) : 0.0f;
        c.text = s;
        cmds.push_back(std::move(c));
    }

    // Authentic WWF No Mercy 64x64 N64 CI4 wrestler portrait (from folder photo.bin or stock ROM 0x45B3+idx).
    void portrait(const std::string& sid, float x, float y, float w, float h, float alpha = 1.0f) {
        if (sid.empty()) return;
        Cmd c; c.kind = Cmd::PORTRAIT; c.x = x; c.y = y; c.w = w; c.h = h;
        uint8_t a = static_cast<uint8_t>(alpha <= 0.0f ? 0 : (alpha >= 1.0f ? 255 : int(alpha * 255.0f + 0.5f)));
        c.col_top = 0xFFFFFF00u | a;
        c.text = sid;
        cmds.push_back(std::move(c));
    }

    // Authentic WWF No Mercy ROM "TEX\0" CI4 sprite (e.g. 0x461F..0x4627 Championship Belts).
    void rom_tex(uint16_t rom_file_id, float x, float y, float w, float h, float alpha = 1.0f) {
        if (rom_file_id == 0u) return;
        Cmd c; c.kind = Cmd::ROM_TEX; c.x = x; c.y = y; c.w = w; c.h = h;
        uint8_t a = static_cast<uint8_t>(alpha <= 0.0f ? 0 : (alpha >= 1.0f ? 255 : int(alpha * 255.0f + 0.5f)));
        c.col_top = 0xFFFFFF00u | a;
        c.rom_file_id = rom_file_id;
        cmds.push_back(std::move(c));
    }

    // Authentic No Mercy translucent indigo/purple beveled menu panel (lets live 3D locker room show through!).
    void nm_panel(float x, float y, float w, float h, bool active_border = false) {
        grad_rect(x, y, w, h, 0x221952C8u, 0x100C2ED8u);
        // Subtle metallic steel-blue top/left bevel and dark bottom/right frame
        fill_rect(x, y, w, 2.0f, active_border ? 0x62E862D8u : 0x6E78B8B0u);
        fill_rect(x, y + h - 2.0f, w, 2.0f, active_border ? 0x35B835D0u : 0x262848D0u);
        fill_rect(x, y, 2.0f, h, active_border ? 0x52D852C8u : 0x5A64A0A0u);
        fill_rect(x + w - 2.0f, y, 2.0f, h, active_border ? 0x35B835C8u : 0x2A2E54C0u);
    }

    // Authentic No Mercy neon-green glowing horizontal selection highlight (Single Play / Multi Play / Exhibition).
    void nm_glow_bar(float x, float y, float w, float h) {
        // Outer soft green aura
        fill_rect(x - 4.0f, y - 3.0f, w + 8.0f, h + 6.0f, 0x18B0283Cu);
        fill_rect(x - 2.0f, y - 1.5f, w + 4.0f, h + 3.0f, 0x20D03066u);
        // Inner bright green core gradient
        grad_rect(x, y, w, h * 0.5f, 0x1EA82898u, 0x42F042C8u);
        grad_rect(x, y + h * 0.5f, w, h * 0.5f, 0x42F042C8u, 0x18902090u);
        // Crisp light-green highlight line across center
        fill_rect(x + 2.0f, y + h * 0.5f - 1.0f, w - 4.0f, 2.0f, 0x98FF8088u);
    }

    // Authentic No Mercy Superstar Select portrait frame (green glow when active, steel grey otherwise).
    void nm_portrait_box(const std::string& sid, float x, float y, float size, bool active = false) {
        fill_rect(x - 3.0f, y - 3.0f, size + 6.0f, size + 6.0f, active ? 0x38E03860u : 0x0A0A14C0u);
        fill_rect(x, y, size, size, 0x10101CE0u);
        portrait(sid, x + 2.0f, y + 2.0f, size - 4.0f, size - 4.0f, 1.0f);
        outline_rect(x, y, size, size, 2.5f, active ? 0x62FF58FFu : 0x8A94A8D8u);
    }

    // Authentic No Mercy N64 button badge (e.g. L, R, Z, A, B, START).
    void nm_badge(const std::string& btn, float x, float y, float w, float h, uint32_t bg_col, uint32_t fg_col = 0xFFFFFFFFu) {
        grad_rect(x, y, w, h, bg_col, (bg_col & 0xFFFFFF00u) | 0xE0u);
        outline_rect(x, y, w, h, 1.5f, 0xD8E0F0C8u);
        nm_text(btn, x + w * 0.5f, y + (h - 14.0f) * 0.5f - 1.0f, 14.0f, fg_col, 1, w - 4.0f, false);
    }
};

// Implemented by nm_career_ui.cpp / nm_groups_ui.cpp; populates `out` whenever active.
void career_ui_collect(Canvas& out);
void groups_ui_collect(Canvas& out);

} // namespace career_ui
