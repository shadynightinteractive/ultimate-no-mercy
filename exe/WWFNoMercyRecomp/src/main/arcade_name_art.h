// arcade_name_art.h -- Custom full-color PNG art for entrance captions, supplementary lines,
// VS screen names, and universal menu long/short wrestler names.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>

struct ArcadeMenuNameTag {
    uint16_t sup = 0;
    int32_t costume = 0;
    bool is_short = false;
};

// Active arena choice index (picked arena if >= 0, otherwise stock venue byte 0..9).
int32_t arcade_name_art_active_arena_choice(int32_t venue_byte);

// True when the active viewport aspect ratio is wider than 4:3 (e.g. 16:9 / 21:9).
bool arcade_name_art_widescreen();

// Per-arena entrance caption full-screen PNG for (sup, costume).
// Sets *out_is_16x9 = true when a *_16x9.png widescreen asset was matched.
std::filesystem::path arcade_name_art_entrance(uint16_t sup, int32_t costume, int32_t arena_choice,
                                               bool widescreen, bool* out_is_16x9);

// Per-arena entrance supplementary PNG for manager ("WITH ...") or tag partner.
std::filesystem::path arcade_name_art_entrance_partner(uint16_t partner_sup, int32_t partner_costume,
                                                       int32_t arena_choice, bool is_tag,
                                                       bool widescreen, bool* out_is_16x9);

// Per-arena entrance supplementary PNG for carried championship belt (0..6).
std::filesystem::path arcade_name_art_entrance_title(int32_t belt_idx, int32_t arena_choice,
                                                     bool widescreen, bool* out_is_16x9);

// Per-arena entrance supplementary PNG for Special Guest Referee (text 0xF0EF, flag 0x200).
std::filesystem::path arcade_name_art_entrance_special_ref(int32_t arena_choice,
                                                           bool widescreen, bool* out_is_16x9);

// Per-arena VS screen name PNG (falls back to universal long menu name PNG if present).
std::filesystem::path arcade_name_art_vs(uint16_t sup, int32_t costume, int32_t arena_choice);

// Per-arena VS screen Special Guest Referee PNG.
std::filesystem::path arcade_name_art_vs_special_ref(int32_t arena_choice);

// Universal menu wrestler name PNG (names/menu/long/<key>.png or names/menu/short/<key>.png).
std::filesystem::path arcade_name_art_menu(uint16_t sup, int32_t costume, bool is_short);

// Cached PNG width/height aspect ratio read from the 24-byte IHDR header (returns 0 if unreadable).
float arcade_name_art_png_aspect(const std::filesystem::path& path);

// Fits a PNG of aspect `png_aspect` into [box_x0, box_x1] x [box_y0, box_y1] without stretching.
// align_mode: -1 = left, 0 = center, +1 = right. Preserves box_y0..box_y1 direction.
void arcade_name_art_fit_rect(float box_x0, float box_x1, float box_y0, float box_y1,
                              float png_aspect, int align_mode,
                              float* out_x0, float* out_x1, float* out_y0, float* out_y1);

// Lightweight menu text/picture tagging so all menu name draw calls automatically resolve custom PNGs.
void arcade_name_art_note_text(int32_t text_ptr, uint16_t sup, int32_t costume, bool is_short);
bool arcade_name_art_lookup_text(int32_t text_ptr, ArcadeMenuNameTag* out);
void arcade_name_art_propagate_pic(int32_t text_ptr, int32_t pic_ptr);
bool arcade_name_art_lookup_pic(int32_t pic_ptr, ArcadeMenuNameTag* out);
