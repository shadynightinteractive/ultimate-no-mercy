// arcade_hd_overlay.h -- Native full-color RGBA8 2D overlay display-list extension (Phase 1).
// Bypasses N64's 4 KB TMEM / CI4 / CI8 / 320x240 menu constraints with arbitrary-resolution
// true-color PNG quads drawn in exact display-list Z-order across both D3D12 and Vulkan
// (Classic RT64 and Enhanced Native modes).
#pragma once
#include <cstdint>
#include <filesystem>

namespace arcade_hd {

constexpr uint32_t G_EX_HD_OVERLAY = 0x64000103u;

enum Flags : uint32_t {
    NONE          = 0u,
    FULL_VIEWPORT = 1u << 0,  // Fill full viewport edge-to-edge regardless of 4:3 / 16:9 / 21:9 aspect
    COVER_CROP    = 1u << 1,  // Aspect-preserving center crop when FULL_VIEWPORT is set
    USE_RSP_MTX   = 1u << 2,  // Transform (x0,y0)..(x1,y1) by the current RSP matrix + viewport (menu quads)
};

struct OverlayCmd {
    std::filesystem::path path;
    float x0 = 0.0f, y0 = 0.0f, x1 = 480.0f, y1 = 240.0f;  // N64 virtual 480x240 coords (ignored when FULL_VIEWPORT)
    float u0 = 0.0f, v0 = 0.0f, u1 = 1.0f, v1 = 1.0f;
    float alpha = 1.0f;
    float rgb = 1.0f;  // Brightness multiplier (1.0 = full bright; <1.0 = dimmed unselected tile)
    uint32_t flags = NONE;
};

}  // namespace arcade_hd

// Queues an HD overlay command into the host ring buffer and returns its slot index (placed in GBI word 1).
uint32_t arcade_view_queue_hd_overlay(const arcade_hd::OverlayCmd& cmd);
// Asynchronously pre-decodes an HD overlay PNG on a background worker so scrolling never stalls the game thread.
void arcade_view_prefetch_hd_overlay(const std::filesystem::path& path);

// Per-arena HD PNG asset paths (empty path if unavailable -> graceful fallback to CI4/CI8 .bin).
std::filesystem::path arcade_choice_hd_preview_path(int32_t choice);
std::filesystem::path arcade_choice_hd_backdrop_path(int32_t choice);
std::filesystem::path arcade_choice_hd_nameplate_bar_path(int32_t choice);
std::filesystem::path arcade_choice_hd_nameplate_logo_path(int32_t choice);
std::filesystem::path arcade_choice_hd_show_banner_path(int32_t choice);
std::filesystem::path arcade_choice_hd_show_bug_path(int32_t choice);
