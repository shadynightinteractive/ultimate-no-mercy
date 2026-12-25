// native_files.cpp -- native ROM and extended file loader migrated from mod/src/files.c:
//   files_read (func_80003C94): load ROM files (with LZSS unpack and stock folder photo overlays),
//                               extended files (folder wrestlers, folder arenas, announcers, menu labels,
//                               custom photos, WM2000 port pack, body parts), and Titantron carrier frame swaps.
//
// Registered in tools/lift/native_overrides.json ("tier": "native").
#include <atomic>
#include <cstdio>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <string>
#include <utility>
#include <vector>
#include "librecomp/helpers.hpp"
#include "native_belts.h"
#include "native_hiac.h"
#include "native_weapons.h"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_vfile_ranges.h"
#include "nm_views.h"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"

#include "native_rom_direct.h"
extern "C" {
void func_800007D4(uint8_t* rdram, recomp_context* ctx);
}

uint32_t arcade_packs_address(uint8_t* rdram, int32_t which);
uint32_t arcade_wrestler_file_native(uint8_t* rdram, uint32_t file, uint32_t dest);
uint32_t arcade_choice_file_native(uint8_t* rdram, uint32_t file, uint32_t dest);
uint32_t arcade_arena_rom_override_native(uint8_t* rdram, uint32_t file, uint32_t dest);
uint32_t arcade_arena_rom_override_host(uint32_t file, uint8_t* dst, size_t cap);
uint32_t arcade_wrestler_rom_override_native(uint8_t* rdram, uint32_t file, uint32_t dest);
uint32_t arcade_wrestler_rom_override_host(uint32_t file, uint8_t* dst, size_t cap);
u32 arcade_announce_file_native(uint8_t* rdram, u32 file, u32 dest);
int arcade_stock_photo_native(int32_t i, int32_t c, uint8_t* dst);
bool arcade_any_animated_portraits_native();
const uint8_t* arcade_wrestler_photo_anim_frame_native(int32_t folder_i, uint32_t tick, int32_t* out_frame_idx);
const uint8_t* arcade_stock_photo_anim_frame_native(int32_t exe_i, int32_t costume, uint32_t tick, int32_t* out_frame_idx);
void arcade_stock_note_native(int32_t i, int32_t what, int32_t c, int32_t a, uint32_t b);
uint32_t arcade_anim_rom_native(uint32_t file);
void arcade_wrestler_file_pool_native(const std::vector<std::pair<uint32_t, uint32_t>>& ranges);

namespace native {
void sls_read_from_rom_host(s32 rom_address, u8* destination, s32 length);
void mem_unpack_lzss_host(const u8* source, u8* destination, size_t dst_cap);
int logic_label_text_render_host(uint8_t* dst, const char* text);
}

namespace {

constexpr u32 RDRAM_MIN      = nm::consts::Memory::kRdramMin;
constexpr u32 RDRAM_MAX      = nm::consts::Memory::kReadableEnd;
constexpr u32 FILES_N        = 0x4C03u;
constexpr u32 PHOTO_EXT0     = 100u;
constexpr u32 PHOTO_EXT_N    = 28u;
constexpr u32 PHOTO_EXT2     = 128u;
constexpr u32 PHOTO_EXT2_N   = 128u;
constexpr int32_t PACK_CONTENT = 0;
constexpr int32_t PACK_WMPORT  = 1;

constexpr u8 TEX_HEADER[16] = {
    'T', 'E', 'X', 0, 0x00, 0x40, 0x00, 0x40, 0x04, 0x02, 0x00, 0x10, 0, 0, 0, 0
};
constexpr u8 CI4_HEADER[8] = {
    0x3F, 0x3F, 0x00, 0x20, 0x00, 0x00, 0x06, 0x06
};

struct FilesShare {
    // files.c
    u32 ext_photos_addr;
    u32 ext_photos_n;
    u32 ext_photo_stride;
    u32 nm_photos_addr;
    u32 nm_photos_n;
    u32 nm_photo_stride;
    u32 wmp_file0;
    u32 wmp_files_n;
    u32 wmp_files_addr;
    u32 pool_blocks_addr;
    u32 pool_blocks_n;
    // parts.c
    u32 ovr_files_addr;
    u32 ovr_files_n;
    u32 ovr_file_stride;
    u32 part_files_addr;
    u32 part_files_n;
    u32 part_file_stride;
    // logic.c storylist_file
    u32 file_label_custom;
    u32 label_custom_addr;
    u32 label_custom_size;
    u32 file_label_versus;
    u32 label_versus_addr;
    u32 label_versus_size;
    u32 file_story_label0;
    u32 story_labels_n;
    u32 story_tex_addr;
    u32 file_np_cap0;
    u32 file_np_cap_num;
    u32 np_cap_tex_addr;
    u32 file_lj_label;
    u32 lj_label_ram_addr;
    u32 label_lumberjack_addr;
    u32 lj_label_size;
    u32 dbg_lj_label_reads_addr;
    u32 dbg_lj_label_sizes_addr;
    u32 file_sv_label;
    u32 label_survivor_addr;
    u32 label_survivor_size;
    u32 file_menu_values0;
    u32 menu_values_n;
    u32 label_sv_size_addr;
    u32 label_sv_pick_addr;
    u32 label_lj_count_addr;
    u32 label_lj_pick_addr;
    // roster.c
    u32 folder_w_addr;
    u32 folder_n_addr;
    u32 seat_folder_addr;
    u32 rtw_bytes;
    u32 rtw_flags;
    u32 rtw_photo;
    u32 stock_w_addr;
    u32 stock_n_addr;
    u32 stock_exe_i_addr;
    u32 stock_photo_no_addr;
    u32 stock_twin_addr;
    u32 stock_photo_said_addr;
    u32 stk_bytes;
    u32 stk_costume;
    u32 stk_c_size;
    u32 stk_c_photo_off;
    // media.c
    u32 active_video_addr;
    u32 tv_carrier_addr;
    u32 tv_carriers_n;
    u32 tv_carrier_sig_addr;
    u32 ct_frame_size;
    u32 content_frames;
    u32 ct_video_addr;
    u32 ct_video_frames;
    u32 wmp_video0;
    u32 wmp_videos_n;
    u32 wmp_video_frames;
    u32 wmp_video_frames_addr;
    u32 folder_video0;
    u32 folder_videos_addr;
    u32 folder_videos_read_addr;
    u32 folder_videos_max;
    u32 dbg_tv_swaps_addr;
    u32 dbg_tv_dest_addr;
    u32 dbg_tv_frame_addr;
    u32 rma_first;
    u32 rma_files_n;
    u32 dbg_pool_taken_addr;
};

FilesShare g_share{};
std::atomic<bool> g_shared{false};

constexpr int PENDING_MAX = 8;
struct PendingFrame {
    u32 dest;
    u32 age;
    s32 video;
    s32 frame;
};
PendingFrame g_pend[PENDING_MAX]{};
int g_n_pend = 0;

// True if address a lies in the guest RAM range.
inline bool is_game_ptr(u32 a) { return a >= RDRAM_MIN && a < RDRAM_MAX; }

// Copies len bytes from one guest address to another, byte by byte.
inline void copy_rdram(u32 dst, u32 src, u32 len) {
    const auto dst_p = nm::ptr<u8>(dst);
    const auto src_p = nm::ptr<u8>(src);
    for (u32 k = 0; k < len; k++) {
        dst_p[static_cast<s32>(k)] = src_p[static_cast<s32>(k)];
    }
}

// Copies len bytes from a host buffer into guest memory.
inline void copy_host_to_rdram(u32 dst, const u8* src, u32 len) {
    const auto dst_p = nm::ptr<u8>(dst);
    for (u32 k = 0; k < len; k++) {
        dst_p[static_cast<s32>(k)] = src[k];
    }
}

// Copies up to cap bytes from guest memory into a host buffer at dst + offset.
inline void copy_rdram_to_host(u8* dst, size_t cap, size_t dst_off, u32 src, u32 len) {
    if (dst == nullptr || dst_off >= cap) return;
    const size_t avail = cap - dst_off;
    const size_t n = (static_cast<size_t>(len) < avail) ? static_cast<size_t>(len) : avail;
    const auto src_p = nm::ptr<u8>(src);
    for (size_t k = 0; k < n; k++) {
        dst[dst_off + k] = src_p[static_cast<s32>(k)];
    }
}

// Copies up to cap bytes from one host buffer into another at dst + offset.
inline void copy_host_to_host(u8* dst, size_t cap, size_t dst_off, const u8* src, u32 len) {
    if (dst == nullptr || dst_off >= cap) return;
    const size_t avail = cap - dst_off;
    const size_t n = (static_cast<size_t>(len) < avail) ? static_cast<size_t>(len) : avail;
    std::memcpy(dst + dst_off, src, n);
}

// Reserved 15-bit virtual ID range for scoped per-arena extended ROM-hack files (e.g. NMPlus V3).
constexpr u32 ARENA_EXT_FILE0   = nm::vfile::kArenaExtBegin;
constexpr u32 ARENA_EXT_FILE_END = nm::vfile::kArenaExtEnd;

// True if the file number falls inside one of the shared wrestler-file pool blocks.
inline bool files_in_pool_native(u32 file) {
    if (nm::vfile::is_reserved_non_pool_vfile(file)) return false;
    for (u32 b = 0; b < g_share.pool_blocks_n; b++) {
        const auto blk = nm::view::U32PairView(g_share.pool_blocks_addr + 8u * b);
        const u32 lo = blk.first();
        const u32 hi = blk.second();
        if (file >= lo && file < hi) return true;
    }
    return false;
}

// Photo number used by stock folder wrestler k in costume c: taken from the costume record when
// its flag 0x80 is set, otherwise from the stock photo-number table. Returns -1 for "no photo".
inline s32 stock_photo_of_native(s32 k, s32 c) {
    const u32 base = g_share.stock_w_addr + static_cast<u32>(k) * g_share.stk_bytes +
                     g_share.stk_costume + static_cast<u32>(c) * g_share.stk_c_size;
    const u32 flags = (static_cast<u32>(static_cast<u8>(nm::ref<u8>(base))) << 8) |
                      static_cast<u32>(static_cast<u8>(nm::ref<u8>(base + 1u)));
    if (flags & 0x80u) {
        return static_cast<s32>(static_cast<u8>(nm::ref<u8>(base + g_share.stk_c_photo_off)));
    }
    const u8 no = nm::ref<u8>(g_share.stock_photo_no_addr + static_cast<u32>(k * 4 + c));
    return (no == 0xFFu) ? -1 : static_cast<s32>(no);
}

struct PhotoSource {
    bool found;
    bool host;
    u32 tlut_addr;
    u32 ci4_addr;
    u8 host_buf[32 + 2048];
};

// Finds the image data for extended photo number p. Sources are tried in order: a folder
// wrestler's own photo, a stock folder photo (decoded into out.host_buf), the built-in ext_photos
u32 g_portrait_anim_tick = 0u;
u32 g_portrait_last_vi = 0xFFFFFFFFu;
u16 g_wcache_last_file[80]{};
u32 g_wcache_last_ptr[80]{};
s32 g_wcache_last_frame[80]{};
s32 g_scache_last_file[128]{};
u32 g_scache_last_ptr[128]{};
s32 g_scache_last_frame[128]{};

// Maps a portrait CI4 file ID back to its photo index p (0..255), or -1 if not a portrait CI4 file.
inline s32 photo_index_from_ci4_file(u32 file) {
    if (file >= 0x4AAEu && file < 0x4AAEu + 200u && ((file - 0x4AAEu) & 1u) == 0u) {
        return static_cast<s32>((file - 0x4AAEu) >> 1);
    }
    if (file >= 0x4C20u && file < 0x4C20u + 56u && ((file - 0x4C20u) & 1u) == 0u) {
        return 100 + static_cast<s32>((file - 0x4C20u) >> 1);
    }
    if (file >= 0x7C81u && file < 0x7C81u + 256u && ((file - 0x7C81u) & 1u) == 0u) {
        return 128 + static_cast<s32>((file - 0x7C81u) >> 1);
    }
    return -1;
}

// Maps a portrait TEX file ID back to its photo index p (0..255), or -1 if not a portrait TEX file.
inline s32 photo_index_from_tex_file(u32 file) {
    if (file >= 0x45B3u && file < 0x45B3u + 100u) return static_cast<s32>(file - 0x45B3u);
    if (file >= 0x4C03u && file < 0x4C03u + 28u)  return 100 + static_cast<s32>(file - 0x4C03u);
    if (file >= 0x7C00u && file < 0x7C00u + 128u) return 128 + static_cast<s32>(file - 0x7C00u);
    return -1;
}

// Returns the current animation frame bytes (32B TLUT + 2048B CI4) for photo index `p`, or nullptr if static.
const uint8_t* animated_photo_bytes_for(s32 p, u32 tick, s32& out_frame_idx) {
    out_frame_idx = -1;
    if (p < 0 || p > 255) return nullptr;
    // 1. Folder wrestler seat photo (p = 255 - fi)
    const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
    const s32 fi = 255 - p;
    if (fi >= 0 && fi < fn) {
        const s32 folder_i = nm::ptr<s32>(g_share.seat_folder_addr)[fi];
        if (folder_i >= 0) {
            int32_t fidx = -1;
            const uint8_t* ptr = arcade_wrestler_photo_anim_frame_native(folder_i, tick, &fidx);
            if (ptr) { out_frame_idx = fidx; return ptr; }
        }
    }
    // 2. Stock folder photo (stock_photo_of_native(k, c) == p)
    const s32 sn = nm::ref<s32>(g_share.stock_n_addr);
    if (sn > 0) {
        const auto exe_ids = nm::ptr<u8>(g_share.stock_exe_i_addr);
        for (s32 k = 0; k < sn; k++) {
            const s32 exe_i = static_cast<s32>(static_cast<u8>(exe_ids[k]));
            for (s32 c = 0; c < 4; c++) {
                if (stock_photo_of_native(k, c) != p) continue;
                int32_t fidx = -1;
                const uint8_t* ptr = arcade_stock_photo_anim_frame_native(exe_i, c, tick, &fidx);
                if (ptr) { out_frame_idx = fidx; return ptr; }
            }
        }
    }
    return nullptr;
}

// table, then the nm_photos table. Returns false if no source has it.
bool resolve_photo(s32 p, PhotoSource& out) {
    out.found = false;
    out.host = false;
    // 1. Folder wrestler's photo (roster_folder_photo)
    const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
    const s32 fi = 255 - p;
    if (fi >= 0 && fi < fn) {
        const s32 folder_i = nm::ptr<s32>(g_share.seat_folder_addr)[fi];
        if (folder_i >= 0) {
            if (arcade_any_animated_portraits_native()) {
                int32_t fidx = -1;
                const uint8_t* aptr = arcade_wrestler_photo_anim_frame_native(folder_i, g_portrait_anim_tick, &fidx);
                if (aptr) {
                    std::memcpy(out.host_buf, aptr, 32u + 2048u);
                    out.found = true;
                    out.host = true;
                    return true;
                }
            }
            const u32 row = g_share.folder_w_addr + static_cast<u32>(fi) * g_share.rtw_bytes;
            if ((nm::ref<u8>(row + g_share.rtw_flags) & 4u) != 0u) {
                out.found = true;
                out.host = false;
                out.tlut_addr = row + g_share.rtw_photo;
                out.ci4_addr = out.tlut_addr + 32u;
                return true;
            }
        }
    }
    // 2. Built-in folder photo (roster_stock_photo_pic)
    if (p >= 100 && p <= 255) {
        const s32 sn = nm::ref<s32>(g_share.stock_n_addr);
        if (sn > 0) {
            const auto exe_ids = nm::ptr<u8>(g_share.stock_exe_i_addr);
            for (s32 k = 0; k < sn; k++) {
                const s32 exe_i = static_cast<s32>(static_cast<u8>(exe_ids[k]));
                for (s32 c = 0; c < 4; c++) {
                    if (stock_photo_of_native(k, c) != p) continue;
                    if (arcade_any_animated_portraits_native()) {
                        int32_t fidx = -1;
                        const uint8_t* aptr = arcade_stock_photo_anim_frame_native(exe_i, c, g_portrait_anim_tick, &fidx);
                        if (aptr) {
                            std::memcpy(out.host_buf, aptr, 32u + 2048u);
                            out.found = true;
                            out.host = true;
                            return true;
                        }
                    }
                    if (arcade_stock_photo_native(exe_i, c, out.host_buf)) {
                        out.found = true;
                        out.host = true;
                        return true;
                    }
                }
            }
        }
    }
    // 3. Built-in ext_photos table
    for (u32 i = 0; i < g_share.ext_photos_n; i++) {
        const u32 rec = g_share.ext_photos_addr + i * g_share.ext_photo_stride;
        if (nm::ref<s32>(rec) == p) {
            out.found = true;
            out.host = false;
            out.tlut_addr = nm::ref<u32>(rec + 4u);
            out.ci4_addr = nm::ref<u32>(rec + 8u);
            return true;
        }
    }
    // 4. Built-in nm_photos table
    for (u32 i = 0; i < g_share.nm_photos_n; i++) {
        const u32 rec = g_share.nm_photos_addr + i * g_share.nm_photo_stride;
        if (static_cast<s32>(static_cast<u8>(nm::ref<u8>(rec))) == p) {
            out.found = true;
            out.host = false;
            out.tlut_addr = rec + 1u;
            out.ci4_addr = rec + 33u;
            return true;
        }
    }
    return false;
}

// Serves the menu-label files held in the mod's memory (custom/versus labels, story labels,
constexpr u32 FILE_LABEL_CAREER = nm::vfile::kMenuLabelCareer;
constexpr u32 FILE_LABEL_ROSTER_GROUPS = nm::vfile::kMenuLabelGroups;
constexpr u32 FILE_LABEL_HIAC = nm::vfile::kMenuLabelHiac;
constexpr u32 FILE_LABEL_CUSTOM_STORIES = nm::vfile::kMenuLabelCustomStories;

const u8* career_label_picture() {
    static u8 buf[2096]{};
    static bool built = false;
    if (!built) {
        if (native::logic_label_text_render_host(buf, "Career Mode")) {
            built = true;
        }
    }
    return built ? buf : nullptr;
}

const u8* custom_stories_label_picture() {
    static u8 buf[2096]{};
    static bool built = false;
    if (!built) {
        if (native::logic_label_text_render_host(buf, "Custom Stories")) {
            built = true;
        }
    }
    return built ? buf : nullptr;
}

const u8* roster_groups_label_picture() {
    static u8 buf[2096]{};
    static bool built = false;
    if (!built) {
        if (native::logic_label_text_render_host(buf, "Roster Groups")) {
            built = true;
        }
    }
    return built ? buf : nullptr;
}

// Serves custom menu label pictures (Custom Story, Versus, Career Mode, Custom Stories, Roster Groups,
// story list titles, number-page caption textures, Lumberjack and Survivor labels and value textures).
u32 storylist_file_native(u32 file, u32 dest) {
    if (file == FILE_LABEL_CAREER) {
        if (dest) {
            if (const u8* pic = career_label_picture()) copy_host_to_rdram(dest, pic, 2096u);
        }
        return 2096u;
    }
    if (file == FILE_LABEL_CUSTOM_STORIES) {
        if (dest) {
            if (const u8* pic = custom_stories_label_picture()) copy_host_to_rdram(dest, pic, 2096u);
        }
        return 2096u;
    }
    if (file == FILE_LABEL_ROSTER_GROUPS) {
        if (dest) {
            if (const u8* pic = roster_groups_label_picture()) copy_host_to_rdram(dest, pic, 2096u);
        }
        return 2096u;
    }
    if (file == FILE_LABEL_HIAC) {
        if (dest) {
            if (const u8* pic = native::hiac_label_picture()) copy_host_to_rdram(dest, pic, 2096u);
        }
        return 2096u;
    }
    if (file >= nm::vfile::kBeltBegin && file < nm::vfile::kBeltEnd) {
        const u8* ptr = nullptr;
        u32 sz = 0u;
        if (native::belts_virtual_file(file, ptr, sz)) {
            if (dest && ptr && sz > 0u) copy_host_to_rdram(dest, ptr, sz);
            return sz;
        }
    }
    if (file >= nm::vfile::kWeaponBegin && file < nm::vfile::kWeaponEnd) {
        const u8* ptr = nullptr;
        size_t sz = 0u;
        if (native::weapons_virtual_file(file, ptr, sz)) {
            if (dest && ptr && sz > 0u) copy_host_to_rdram(dest, ptr, static_cast<u32>(sz));
            return static_cast<u32>(sz);
        }
    }
    if (file == g_share.file_label_custom) {
        if (dest) copy_rdram(dest, g_share.label_custom_addr, g_share.label_custom_size);
        return g_share.label_custom_size;
    }
    if (file == g_share.file_label_versus) {
        if (dest) copy_rdram(dest, g_share.label_versus_addr, g_share.label_versus_size);
        return g_share.label_versus_size;
    }
    if (file >= g_share.file_story_label0 && file < g_share.file_story_label0 + g_share.story_labels_n) {
        const u32 i = file - g_share.file_story_label0;
        if (dest) copy_rdram(dest, g_share.story_tex_addr + i * 2096u, 2096u);
        return 2096u;
    }
    if (file >= g_share.file_np_cap0 && file < g_share.file_np_cap0 + 3u) {
        const u32 i = file - g_share.file_np_cap0;
        if (dest) copy_rdram(dest, g_share.np_cap_tex_addr + i * 2096u, 2096u);
        return 2096u;
    }
    if (file == g_share.file_np_cap_num) {
        if (dest) copy_rdram(dest, g_share.np_cap_tex_addr + 3u * 2096u, 2096u);
        return 2096u;
    }
    // The Lumberjack label is staged into its own RAM copy on first use; reads and size queries are counted for debugging.
    if (file == g_share.file_lj_label) {
        if (nm::ref<u8>(g_share.lj_label_ram_addr) == 0u) {
            copy_rdram(g_share.lj_label_ram_addr, g_share.label_lumberjack_addr, g_share.lj_label_size);
        }
        if (dest) {
            copy_rdram(dest, g_share.lj_label_ram_addr, g_share.lj_label_size);
            nm::ref<u32>(g_share.dbg_lj_label_reads_addr) += 1u;
        } else {
            nm::ref<u32>(g_share.dbg_lj_label_sizes_addr) += 1u;
        }
        return g_share.lj_label_size;
    }
    if (file == g_share.file_sv_label) {
        if (dest) copy_rdram(dest, g_share.label_survivor_addr, g_share.label_survivor_size);
        return g_share.label_survivor_size;
    }
    // Menu value textures: the index selects one of four consecutive 2096-byte texture tables.
    if (file >= g_share.file_menu_values0 && file < g_share.file_menu_values0 + g_share.menu_values_n) {
        const u32 i = file - g_share.file_menu_values0;
        u32 src = 0u;
        if (i < 7u) src = g_share.label_sv_size_addr + 2096u * i;
        else if (i < 11u) src = g_share.label_sv_pick_addr + 2096u * (i - 7u);
        else if (i < 40u) src = g_share.label_lj_count_addr + 2096u * (i - 11u);
        else src = g_share.label_lj_pick_addr + 2096u * (i - 40u);
        if (dest) copy_rdram(dest, src, 2096u);
        return 2096u;
    }
    return 0u;
}

// Serves body-part files: looks the file up in the override table first, then the parts table.
// Copies to dest when non-zero and returns the size, or 0 if not found.
u32 parts_file_native(u32 file, u32 dest) {
    for (u32 i = 0; i < g_share.ovr_files_n; i++) {
        const u32 rec = g_share.ovr_files_addr + i * g_share.ovr_file_stride;
        if (nm::ref<u16>(rec) != static_cast<u16>(file)) continue;
        const u32 sz = nm::ref<u16>(rec + 2u);
        if (dest) copy_rdram(dest, nm::ref<u32>(rec + 4u), sz);
        return sz;
    }
    for (u32 i = 0; i < g_share.part_files_n; i++) {
        const u32 rec = g_share.part_files_addr + i * g_share.part_file_stride;
        if (nm::ref<u16>(rec) != static_cast<u16>(file)) continue;
        const u32 sz = nm::ref<u16>(rec + 2u);
        if (dest) copy_rdram(dest, nm::ref<u32>(rec + 4u), sz);
        return sz;
    }
    return 0u;
}

// Serves every extended file this module owns: announcer files, menu labels, extended photos
// (as full texture, palette-only or pixels-only parts), WM2000 port pack files and body parts.
// Returns the size (copying to dest when non-zero), or 0 if the file is unknown.
u32 ext_file_own_native(u32 file, u32 dest) {
    if (const u32 n = arcade_announce_file_native(lift_rdram, file, dest)) return n;
    // CAW / No Mercy Plus body parts ALWAYS take precedence over synthetic menu/belt/weapon virtual files.
    if (const u32 n = parts_file_native(file, dest)) return n;
    if (const u32 n = storylist_file_native(file, dest)) return n;
    {
        // Map the file number to a photo number and part (0 = whole texture, 1 = palette, 2 = CI4 pixels).
        s32 p = -1;
        s32 part = 0;
        if (file >= 0x4C03u && file < 0x4C03u + PHOTO_EXT_N) {
            p = static_cast<s32>(PHOTO_EXT0 + (file - 0x4C03u));
        } else if (file >= 0x4C1Fu && file < 0x4C1Fu + 2u * PHOTO_EXT_N) {
            const u32 k = file - 0x4C1Fu;
            p = static_cast<s32>(PHOTO_EXT0 + (k >> 1));
            part = 1 + static_cast<s32>(k & 1u);
        } else if (file >= 0x7C00u && file < 0x7C00u + PHOTO_EXT2_N) {
            p = static_cast<s32>(PHOTO_EXT2 + (file - 0x7C00u));
        } else if (file >= 0x7C80u && file < 0x7C80u + 2u * PHOTO_EXT2_N) {
            const u32 k = file - 0x7C80u;
            p = static_cast<s32>(PHOTO_EXT2 + (k >> 1));
            part = 1 + static_cast<s32>(k & 1u);
        }
        // Emit the requested part, adding the TEX or CI4 header where that part carries one.
        if (p >= 0) {
            PhotoSource ps{};
            if (!resolve_photo(p, ps)) return 0u;
            if (part == 0) {
                if (dest) {
                    copy_host_to_rdram(dest, TEX_HEADER, 16u);
                    if (ps.host) {
                        copy_host_to_rdram(dest + 16u, ps.host_buf, 32u + 2048u);
                    } else {
                        copy_rdram(dest + 16u, ps.tlut_addr, 32u);
                        copy_rdram(dest + 48u, ps.ci4_addr, 2048u);
                    }
                }
                return 2096u;
            }
            if (part == 1) {
                if (dest) {
                    if (ps.host) copy_host_to_rdram(dest, ps.host_buf, 32u);
                    else copy_rdram(dest, ps.tlut_addr, 32u);
                }
                return 32u;
            }
            if (dest) {
                copy_host_to_rdram(dest, CI4_HEADER, 8u);
                if (ps.host) copy_host_to_rdram(dest + 8u, ps.host_buf + 32u, 2048u);
                else copy_rdram(dest + 8u, ps.ci4_addr, 2048u);
            }
            return 2056u;
        }
    }
    // WM2000 port pack: copy the file's bytes out of the pack by its offset/length table entry.
    if (file >= g_share.wmp_file0 && file < g_share.wmp_file0 + g_share.wmp_files_n) {
        const u32 idx = file - g_share.wmp_file0;
        const auto entry = nm::view::U32PairView(g_share.wmp_files_addr + 8u * idx);
        const u32 off = entry.first();
        const u32 len = entry.second();
        if (dest) {
            const u32 pack = arcade_packs_address(lift_rdram, PACK_WMPORT);
            copy_rdram(dest, pack + off, len);
        }
        return len;
    }
    return 0u;
}

// Extended file lookup in priority order: scoped extended arena files (0x7D80..0x7F7F),
// folder wrestler files (pool numbers only), choice files, then this module's own files.
// Returns the size, or 0 if nobody provides the file.
u32 ext_file_native(u32 file, u32 dest) {
    if (file >= ARENA_EXT_FILE0 && file < ARENA_EXT_FILE_END) {
        return arcade_arena_rom_override_native(lift_rdram, file, dest);
    }
    if (files_in_pool_native(file)) {
        if (const u32 n = arcade_wrestler_file_native(lift_rdram, file, dest)) return n;
    }
    if (const u32 n = arcade_choice_file_native(lift_rdram, file, dest)) return n;
    return ext_file_own_native(file, dest);
}

// Host-buffer twin of storylist_file_native.
u32 storylist_file_host(u32 file, u8* dst, size_t cap) {
    if (file == FILE_LABEL_CAREER) {
        if (dst != nullptr) {
            if (const u8* pic = career_label_picture()) copy_host_to_host(dst, cap, 0u, pic, 2096u);
        }
        return 2096u;
    }
    if (file == FILE_LABEL_CUSTOM_STORIES) {
        if (dst != nullptr) {
            if (const u8* pic = custom_stories_label_picture()) copy_host_to_host(dst, cap, 0u, pic, 2096u);
        }
        return 2096u;
    }
    if (file == FILE_LABEL_ROSTER_GROUPS) {
        if (dst != nullptr) {
            if (const u8* pic = roster_groups_label_picture()) copy_host_to_host(dst, cap, 0u, pic, 2096u);
        }
        return 2096u;
    }
    if (file == FILE_LABEL_HIAC) {
        if (dst != nullptr) {
            if (const u8* pic = native::hiac_label_picture()) copy_host_to_host(dst, cap, 0u, pic, 2096u);
        }
        return 2096u;
    }
    if (file >= nm::vfile::kBeltBegin && file < nm::vfile::kBeltEnd) {
        const u8* ptr = nullptr;
        u32 sz = 0u;
        if (native::belts_virtual_file(file, ptr, sz)) {
            if (dst != nullptr && ptr && sz > 0u) copy_host_to_host(dst, cap, 0u, ptr, sz);
            return sz;
        }
    }
    if (file >= nm::vfile::kWeaponBegin && file < nm::vfile::kWeaponEnd) {
        const u8* ptr = nullptr;
        size_t sz = 0u;
        if (native::weapons_virtual_file(file, ptr, sz)) {
            if (dst != nullptr && ptr && sz > 0u) copy_host_to_host(dst, cap, 0u, ptr, static_cast<u32>(sz));
            return static_cast<u32>(sz);
        }
    }
    if (file == g_share.file_label_custom) {
        copy_rdram_to_host(dst, cap, 0u, g_share.label_custom_addr, g_share.label_custom_size);
        return g_share.label_custom_size;
    }
    if (file == g_share.file_label_versus) {
        copy_rdram_to_host(dst, cap, 0u, g_share.label_versus_addr, g_share.label_versus_size);
        return g_share.label_versus_size;
    }
    if (file >= g_share.file_story_label0 && file < g_share.file_story_label0 + g_share.story_labels_n) {
        const u32 i = file - g_share.file_story_label0;
        copy_rdram_to_host(dst, cap, 0u, g_share.story_tex_addr + i * 2096u, 2096u);
        return 2096u;
    }
    if (file >= g_share.file_np_cap0 && file < g_share.file_np_cap0 + 3u) {
        const u32 i = file - g_share.file_np_cap0;
        copy_rdram_to_host(dst, cap, 0u, g_share.np_cap_tex_addr + i * 2096u, 2096u);
        return 2096u;
    }
    if (file == g_share.file_np_cap_num) {
        copy_rdram_to_host(dst, cap, 0u, g_share.np_cap_tex_addr + 3u * 2096u, 2096u);
        return 2096u;
    }
    if (file == g_share.file_lj_label) {
        if (nm::ref<u8>(g_share.lj_label_ram_addr) == 0u) {
            copy_rdram(g_share.lj_label_ram_addr, g_share.label_lumberjack_addr, g_share.lj_label_size);
        }
        if (dst != nullptr) {
            copy_rdram_to_host(dst, cap, 0u, g_share.lj_label_ram_addr, g_share.lj_label_size);
            nm::ref<u32>(g_share.dbg_lj_label_reads_addr) += 1u;
        } else {
            nm::ref<u32>(g_share.dbg_lj_label_sizes_addr) += 1u;
        }
        return g_share.lj_label_size;
    }
    if (file == g_share.file_sv_label) {
        copy_rdram_to_host(dst, cap, 0u, g_share.label_survivor_addr, g_share.label_survivor_size);
        return g_share.label_survivor_size;
    }
    if (file >= g_share.file_menu_values0 && file < g_share.file_menu_values0 + g_share.menu_values_n) {
        const u32 i = file - g_share.file_menu_values0;
        u32 src = 0u;
        if (i < 7u) src = g_share.label_sv_size_addr + 2096u * i;
        else if (i < 11u) src = g_share.label_sv_pick_addr + 2096u * (i - 7u);
        else if (i < 40u) src = g_share.label_lj_count_addr + 2096u * (i - 11u);
        else src = g_share.label_lj_pick_addr + 2096u * (i - 40u);
        copy_rdram_to_host(dst, cap, 0u, src, 2096u);
        return 2096u;
    }
    return 0u;
}

// Host-buffer twin of parts_file_native.
u32 parts_file_host(u32 file, u8* dst, size_t cap) {
    for (u32 i = 0; i < g_share.ovr_files_n; i++) {
        const u32 rec = g_share.ovr_files_addr + i * g_share.ovr_file_stride;
        if (nm::ref<u16>(rec) != static_cast<u16>(file)) continue;
        const u32 sz = nm::ref<u16>(rec + 2u);
        copy_rdram_to_host(dst, cap, 0u, nm::ref<u32>(rec + 4u), sz);
        return sz;
    }
    for (u32 i = 0; i < g_share.part_files_n; i++) {
        const u32 rec = g_share.part_files_addr + i * g_share.part_file_stride;
        if (nm::ref<u16>(rec) != static_cast<u16>(file)) continue;
        const u32 sz = nm::ref<u16>(rec + 2u);
        copy_rdram_to_host(dst, cap, 0u, nm::ref<u32>(rec + 4u), sz);
        return sz;
    }
    return 0u;
}

// Host-buffer twin of ext_file_own_native for mod-owned extended files.
u32 ext_file_own_host(u32 file, u8* dst, size_t cap) {
    if (file >= ARENA_EXT_FILE0 && file < ARENA_EXT_FILE_END) {
        return arcade_arena_rom_override_host(file, dst, cap);
    }
    // CAW / No Mercy Plus body parts ALWAYS take precedence over synthetic menu/belt/weapon virtual files.
    if (const u32 n = parts_file_host(file, dst, cap)) return n;
    if (const u32 n = storylist_file_host(file, dst, cap)) return n;
    {
        s32 p = -1;
        s32 part = 0;
        if (file >= 0x4C03u && file < 0x4C03u + PHOTO_EXT_N) {
            p = static_cast<s32>(PHOTO_EXT0 + (file - 0x4C03u));
        } else if (file >= 0x4C1Fu && file < 0x4C1Fu + 2u * PHOTO_EXT_N) {
            const u32 k = file - 0x4C1Fu;
            p = static_cast<s32>(PHOTO_EXT0 + (k >> 1));
            part = 1 + static_cast<s32>(k & 1u);
        } else if (file >= 0x7C00u && file < 0x7C00u + PHOTO_EXT2_N) {
            p = static_cast<s32>(PHOTO_EXT2 + (file - 0x7C00u));
        } else if (file >= 0x7C80u && file < 0x7C80u + 2u * PHOTO_EXT2_N) {
            const u32 k = file - 0x7C80u;
            p = static_cast<s32>(PHOTO_EXT2 + (k >> 1));
            part = 1 + static_cast<s32>(k & 1u);
        }
        if (p >= 0) {
            PhotoSource ps{};
            if (!resolve_photo(p, ps)) return 0u;
            if (part == 0) {
                copy_host_to_host(dst, cap, 0u, TEX_HEADER, 16u);
                if (ps.host) {
                    copy_host_to_host(dst, cap, 16u, ps.host_buf, 32u + 2048u);
                } else {
                    copy_rdram_to_host(dst, cap, 16u, ps.tlut_addr, 32u);
                    copy_rdram_to_host(dst, cap, 48u, ps.ci4_addr, 2048u);
                }
                return 2096u;
            }
            if (part == 1) {
                if (ps.host) copy_host_to_host(dst, cap, 0u, ps.host_buf, 32u);
                else copy_rdram_to_host(dst, cap, 0u, ps.tlut_addr, 32u);
                return 32u;
            }
            copy_host_to_host(dst, cap, 0u, CI4_HEADER, 8u);
            if (ps.host) copy_host_to_host(dst, cap, 8u, ps.host_buf + 32u, 2048u);
            else copy_rdram_to_host(dst, cap, 8u, ps.ci4_addr, 2048u);
            return 2056u;
        }
    }
    if (file >= g_share.wmp_file0 && file < g_share.wmp_file0 + g_share.wmp_files_n) {
        const u32 idx = file - g_share.wmp_file0;
        const auto entry = nm::view::U32PairView(g_share.wmp_files_addr + 8u * idx);
        const u32 off = entry.first();
        const u32 len = entry.second();
        if (dst != nullptr) {
            const u32 pack = arcade_packs_address(lift_rdram, PACK_WMPORT);
            copy_rdram_to_host(dst, cap, 0u, pack + off, len);
        }
        return len;
    }
    return 0u;
}

// Host-buffer twin of stock_photo_file_native.
void stock_photo_file_host(u32 file, u8* dest, size_t cap) {
    if (dest == nullptr) return;
    const s32 sn = nm::ref<s32>(g_share.stock_n_addr);
    if (sn <= 0 || file < 0x45B3u || file >= 0x4AADu + 2u * 100u) return;
    s32 p = -1;
    s32 part = 0;
    if (file < 0x45B3u + 100u) {
        p = static_cast<s32>(file - 0x45B3u);
        part = 0;
    } else if (file >= 0x4AADu) {
        p = static_cast<s32>((file - 0x4AADu) >> 1);
        part = 1 + static_cast<s32>((file - 0x4AADu) & 1u);
    } else {
        return;
    }
    u8 buf[32 + 2048];
    const s32 twin = nm::ref<s32>(g_share.stock_twin_addr);
    const auto exe_ids = nm::ptr<u8>(g_share.stock_exe_i_addr);
    for (s32 k = 0; k < sn; k++) {
        const s32 exe_i = static_cast<s32>(static_cast<u8>(exe_ids[k]));
        for (s32 c = 0; c < 4; c++) {
            if (stock_photo_of_native(k, c) != p) continue;
            bool got_stock = false;
            if (arcade_any_animated_portraits_native()) {
                int32_t fidx = -1;
                const uint8_t* aptr = arcade_stock_photo_anim_frame_native(exe_i, c, g_portrait_anim_tick, &fidx);
                if (aptr) { std::memcpy(buf, aptr, 32u + 2048u); got_stock = true; }
            }
            if (!got_stock && !arcade_stock_photo_native(exe_i, c, buf)) continue;
            const u8* head = (part == 0) ? TEX_HEADER : (part == 2) ? CI4_HEADER : nullptr;
            const u32 nh = (part == 0) ? 16u : (part == 2) ? 8u : 0u;
            const u32 from = (part == 2) ? 32u : 0u;
            const u32 len = (part == 0) ? 2080u : (part == 1) ? 32u : 2048u;
            s32 diff = 0;
            for (u32 i = 0; i < nh && static_cast<size_t>(i) < cap; i++) {
                if (dest[i] != head[i]) diff++;
                dest[i] = head[i];
            }
            for (u32 i = 0; i < len && static_cast<size_t>(nh + i) < cap; i++) {
                if (dest[nh + i] != buf[from + i]) diff++;
                dest[nh + i] = buf[from + i];
            }
            if (twin && p < 128) {
                const auto said_ref = nm::ref<u8>(g_share.stock_photo_said_addr + static_cast<u32>(p));
                const u8 said = said_ref;
                if ((said & (1u << static_cast<u32>(part))) == 0u) {
                    said_ref = static_cast<u8>(said | (1u << static_cast<u32>(part)));
                    arcade_stock_note_native(exe_i, 4, p, diff, static_cast<u32>(part));
                }
            }
            return;
        }
    }
}

// After a ROM photo file has been read into dest, overwrites it with the stock folder photo that
// uses that photo number, if any. With the twin check enabled it reports once per photo part how
// many bytes differed from the ROM data.
void stock_photo_file_native(u32 file, u32 dest) {
    const s32 sn = nm::ref<s32>(g_share.stock_n_addr);
    if (sn <= 0 || file < 0x45B3u || file >= 0x4AADu + 2u * 100u) return;
    s32 p = -1;
    s32 part = 0;
    // Whole-texture files start at 0x45B3; palette/pixel part pairs start at 0x4AAD.
    if (file < 0x45B3u + 100u) {
        p = static_cast<s32>(file - 0x45B3u);
        part = 0;
    } else if (file >= 0x4AADu) {
        p = static_cast<s32>((file - 0x4AADu) >> 1);
        part = 1 + static_cast<s32>((file - 0x4AADu) & 1u);
    } else {
        return;
    }
    u8 buf[32 + 2048];
    const s32 twin = nm::ref<s32>(g_share.stock_twin_addr);
    const auto exe_ids = nm::ptr<u8>(g_share.stock_exe_i_addr);
    for (s32 k = 0; k < sn; k++) {
        const s32 exe_i = static_cast<s32>(static_cast<u8>(exe_ids[k]));
        for (s32 c = 0; c < 4; c++) {
            if (stock_photo_of_native(k, c) != p) continue;
            bool got_stock = false;
            if (arcade_any_animated_portraits_native()) {
                int32_t fidx = -1;
                const uint8_t* aptr = arcade_stock_photo_anim_frame_native(exe_i, c, g_portrait_anim_tick, &fidx);
                if (aptr) { std::memcpy(buf, aptr, 32u + 2048u); got_stock = true; }
            }
            if (!got_stock && !arcade_stock_photo_native(exe_i, c, buf)) continue;
            // Choose the header, source offset and length for the requested part, then overwrite and count differences.
            const u8* head = (part == 0) ? TEX_HEADER : (part == 2) ? CI4_HEADER : nullptr;
            const u32 nh = (part == 0) ? 16u : (part == 2) ? 8u : 0u;
            const u32 from = (part == 2) ? 32u : 0u;
            const u32 len = (part == 0) ? 2080u : (part == 1) ? 32u : 2048u;
            const auto dst_p = nm::ptr<u8>(dest);
            s32 diff = 0;
            for (u32 i = 0; i < nh; i++) {
                if (dst_p[static_cast<s32>(i)] != head[i]) diff++;
                dst_p[static_cast<s32>(i)] = head[i];
            }
            for (u32 i = 0; i < len; i++) {
                if (dst_p[static_cast<s32>(nh + i)] != buf[from + i]) diff++;
                dst_p[static_cast<s32>(nh + i)] = buf[from + i];
            }
            if (twin && p < 128) {
                const auto said_ref = nm::ref<u8>(g_share.stock_photo_said_addr + static_cast<u32>(p));
                const u8 said = said_ref;
                if ((said & (1u << static_cast<u32>(part))) == 0u) {
                    said_ref = static_cast<u8>(said | (1u << static_cast<u32>(part)));
                    arcade_stock_note_native(exe_i, 4, p, diff, static_cast<u32>(part));
                }
            }
            return;
        }
    }
}

// Called before a file read: if a Titantron video is active and this file is one of the carrier
// frames, queues the destination so the frame can be swapped once it has loaded (oldest entry dropped when full).
void media_file_pre_native(u32 file, u32 dest) {
    const s32 active = nm::ref<s32>(g_share.active_video_addr);
    if (!active || !is_game_ptr(dest) || !is_game_ptr(dest + g_share.ct_frame_size)) return;
    s32 k = -1;
    const auto carriers = nm::ptr<u16>(g_share.tv_carrier_addr);
    for (u32 i = 0; i < g_share.tv_carriers_n; i++) {
        if (carriers[static_cast<s32>(i)] == static_cast<u16>(file)) {
            k = static_cast<s32>(i);
            break;
        }
    }
    if (k < 0) return;
    if (g_n_pend == PENDING_MAX) {
        for (int i = 1; i < g_n_pend; i++) g_pend[i - 1] = g_pend[i];
        g_n_pend--;
    }
    g_pend[g_n_pend].dest = dest;
    g_pend[g_n_pend].age = 0u;
    g_pend[g_n_pend].video = active;
    g_pend[g_n_pend].frame = k;
    g_n_pend++;
}

// True if the 32 bytes at d+16 match the carrier signature at sig_addr, i.e. the carrier frame has landed there.
inline bool holds_sig(u32 d, u32 sig_addr) {
    const auto dst_p = nm::ptr<u8>(d + 16u);
    const auto sig_p = nm::ptr<u8>(sig_addr);
    for (u32 i = 0; i < 32u; i++) {
        if (dst_p[static_cast<s32>(i)] != sig_p[static_cast<s32>(i)]) return false;
    }
    return true;
}

// Called after file reads: for each queued carrier frame whose signature is now present, copies
// the matching frame of the active video over it (folder video, WM2000 port video or content pack
// video). Entries are dropped once swapped or after 64 attempts.
void media_file_post_native() {
    for (int i = 0; i < g_n_pend; ) {
        bool done = false;
        const u32 sig_addr = g_share.tv_carrier_sig_addr + static_cast<u32>(g_pend[i].frame) * 32u;
        if (holds_sig(g_pend[i].dest, sig_addr)) {
            const s32 v = g_pend[i].video;
            const s32 k = g_pend[i].frame;
            s32 fvr = nm::ref<s32>(g_share.folder_videos_read_addr);
            if (fvr < 0) fvr = 0;
            if (static_cast<u32>(fvr) > g_share.folder_videos_max) fvr = static_cast<s32>(g_share.folder_videos_max);
            const bool is_fv = (v >= static_cast<s32>(g_share.folder_video0) &&
                                v < static_cast<s32>(g_share.folder_video0) + fvr);
            const bool is_pv = (v >= static_cast<s32>(g_share.wmp_video0) &&
                                v < static_cast<s32>(g_share.wmp_video0 + g_share.wmp_videos_n));
            // Folder video: frames are stored back to back in that video's own pack.
            if (is_fv) {
                const u32 fv_rec = g_share.folder_videos_addr +
                                   static_cast<u32>(v - static_cast<s32>(g_share.folder_video0)) * 12u;
                const s32 pack_idx = nm::ref<s32>(fv_rec + 4u);
                const u32 from = arcade_packs_address(lift_rdram, pack_idx) +
                                 static_cast<u32>(k) * g_share.ct_frame_size;
                copy_rdram(g_pend[i].dest, from, g_share.ct_frame_size);
            } else if (is_pv) {
                // WM2000 port video: the frame table gives a pack file number per carrier frame.
                const u32 f = (k >= 0 && static_cast<u32>(k) < g_share.wmp_video_frames)
                    ? static_cast<u32>(static_cast<u16>(nm::ptr<u16>(g_share.wmp_video_frames_addr)[
                        static_cast<s32>(static_cast<u32>(v - static_cast<s32>(g_share.wmp_video0)) * g_share.wmp_video_frames +
                                         static_cast<u32>(k))]))
                    : 0u;
                if (f) {
                    const u32 off = nm::view::U32PairView(g_share.wmp_files_addr + 8u * (f - g_share.wmp_file0)).first();
                    const u32 pack = arcade_packs_address(lift_rdram, PACK_WMPORT);
                    copy_rdram(g_pend[i].dest, pack + off, g_share.ct_frame_size);
                }
            } else if (v >= 1) {
                // Content pack video: the frame table indexes into the pack's frame area.
                const u32 f = nm::ptr<u16>(g_share.ct_video_addr)[
                    static_cast<s32>(static_cast<u32>(v - 1) * g_share.ct_video_frames + static_cast<u32>(k))];
                const u32 pack = arcade_packs_address(lift_rdram, PACK_CONTENT);
                copy_rdram(g_pend[i].dest, pack + g_share.content_frames + f * g_share.ct_frame_size,
                           g_share.ct_frame_size);
            }
            // Debug counters: swaps done, last destination and last video/frame.
            nm::ref<u32>(g_share.dbg_tv_swaps_addr) += 1u;
            nm::ref<u32>(g_share.dbg_tv_dest_addr) = g_pend[i].dest;
            nm::ref<u32>(g_share.dbg_tv_frame_addr) = static_cast<u32>((v << 8) | k);
            done = true;
        }
        if (done || ++g_pend[i].age > 64u) {
            for (int m = i + 1; m < g_n_pend; m++) g_pend[m - 1] = g_pend[m];
            g_n_pend--;
        } else {
            i++;
        }
    }
}

// Export: receives the mod's share table (82 words of table addresses, counts, strides and file
// numbers). It is accepted only if the key table addresses point into guest RAM.
void files_bind_impl(const u32* table) {
    auto rd = [&](u32 idx) -> u32 { return table[idx]; };
    FilesShare s{};
    s.ext_photos_addr         = rd(0);
    s.ext_photos_n            = rd(1);
    s.ext_photo_stride        = rd(2);
    s.nm_photos_addr          = rd(3);
    s.nm_photos_n             = rd(4);
    s.nm_photo_stride         = rd(5);
    s.wmp_file0               = rd(6);
    s.wmp_files_n             = rd(7);
    s.wmp_files_addr          = rd(8);
    s.pool_blocks_addr        = rd(9);
    s.pool_blocks_n           = rd(10);
    s.ovr_files_addr          = rd(11);
    s.ovr_files_n             = rd(12);
    s.ovr_file_stride         = rd(13);
    s.part_files_addr         = rd(14);
    s.part_files_n            = rd(15);
    s.part_file_stride        = rd(16);
    s.file_label_custom       = rd(17);
    s.label_custom_addr       = rd(18);
    s.label_custom_size       = rd(19);
    s.file_label_versus       = rd(20);
    s.label_versus_addr       = rd(21);
    s.label_versus_size       = rd(22);
    s.file_story_label0       = rd(23);
    s.story_labels_n          = rd(24);
    s.story_tex_addr          = rd(25);
    s.file_np_cap0            = rd(26);
    s.file_np_cap_num         = rd(27);
    s.np_cap_tex_addr         = rd(28);
    s.file_lj_label           = rd(29);
    s.lj_label_ram_addr       = rd(30);
    s.label_lumberjack_addr   = rd(31);
    s.lj_label_size           = rd(32);
    s.dbg_lj_label_reads_addr = rd(33);
    s.dbg_lj_label_sizes_addr = rd(34);
    s.file_sv_label           = rd(35);
    s.label_survivor_addr     = rd(36);
    s.label_survivor_size     = rd(37);
    s.file_menu_values0       = rd(38);
    s.menu_values_n           = rd(39);
    s.label_sv_size_addr      = rd(40);
    s.label_sv_pick_addr      = rd(41);
    s.label_lj_count_addr     = rd(42);
    s.label_lj_pick_addr      = rd(43);
    s.folder_w_addr           = rd(44);
    s.folder_n_addr           = rd(45);
    s.seat_folder_addr        = rd(46);
    s.rtw_bytes               = rd(47);
    s.rtw_flags               = rd(48);
    s.rtw_photo               = rd(49);
    s.stock_w_addr            = rd(50);
    s.stock_n_addr            = rd(51);
    s.stock_exe_i_addr        = rd(52);
    s.stock_photo_no_addr     = rd(53);
    s.stock_twin_addr         = rd(54);
    s.stock_photo_said_addr   = rd(55);
    s.stk_bytes               = rd(56);
    s.stk_costume             = rd(57);
    s.stk_c_size              = rd(58);
    s.stk_c_photo_off         = rd(59);
    s.active_video_addr       = rd(60);
    s.tv_carrier_addr         = rd(61);
    s.tv_carriers_n           = rd(62);
    s.tv_carrier_sig_addr     = rd(63);
    s.ct_frame_size           = rd(64);
    s.content_frames          = rd(65);
    s.ct_video_addr           = rd(66);
    s.ct_video_frames         = rd(67);
    s.wmp_video0              = rd(68);
    s.wmp_videos_n            = rd(69);
    s.wmp_video_frames        = rd(70);
    s.wmp_video_frames_addr   = rd(71);
    s.folder_video0           = rd(72);
    s.folder_videos_addr      = rd(73);
    s.folder_videos_read_addr = rd(74);
    s.folder_videos_max       = rd(75);
    s.dbg_tv_swaps_addr       = rd(76);
    s.dbg_tv_dest_addr        = rd(77);
    s.dbg_tv_frame_addr       = rd(78);
    s.rma_first               = rd(79);
    s.rma_files_n             = rd(80);
    s.dbg_pool_taken_addr     = rd(81);

    if (!is_game_ptr(s.ext_photos_addr) || !is_game_ptr(s.nm_photos_addr) ||
        !is_game_ptr(s.wmp_files_addr) || !is_game_ptr(s.pool_blocks_addr) ||
        !is_game_ptr(s.ovr_files_addr) || !is_game_ptr(s.part_files_addr) ||
        !is_game_ptr(s.active_video_addr) || !is_game_ptr(s.tv_carrier_addr)) {
        return;
    }
    // If modextra.bin updated wmp_files[0 .. K-1] for a grown wmport.bin while plan.bin retained
    // older base-pack offsets for the trailing stock-arena stage-set files [K .. wmp_files_n - 1],
    // relocate [K .. wmp_files_n - 1] so every stage-set file aligns to its exact byte offset in wmport.bin.
    if (s.wmp_files_n > 2u) {
        u32 split = 0u;
        u32 actual_off = 0u;
        for (u32 i = 1u; i < s.wmp_files_n; i++) {
            const auto prev = nm::view::U32PairView(s.wmp_files_addr + 8u * (i - 1u));
            const auto cur = nm::view::U32PairView(s.wmp_files_addr + 8u * i);
            const u32 expected = (prev.first() + prev.second() + 7u) & ~7u;
            if (cur.second() > 0u && cur.first() < expected) {
                split = i;
                actual_off = expected;
                break;
            }
        }
        if (split > 0u) {
            const u32 old_start = nm::view::U32PairView(s.wmp_files_addr + 8u * split).first();
            if (actual_off > old_start) {
                const u32 delta = actual_off - old_start;
                for (u32 i = split; i < s.wmp_files_n; i++) {
                    auto entry = nm::view::U32PairView(s.wmp_files_addr + 8u * i);
                    entry.first() = entry.first() + delta;
                }
            }
        }
    }
    g_share = s;
    g_shared.store(true, std::memory_order_release);
}

// Export: runs the pending Titantron frame swaps (no-op until the share table has arrived).
void files_media_post_export(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    lift_set_rdram(rdram);
    if (g_shared.load(std::memory_order_acquire)) {
        media_file_post_native();
    }
}

// Works out which file numbers in the pool blocks are still free (not claimed by this module's
// own files or choice files) and hands up to 64 free ranges to the wrestler-file pool.
// The number of claimed files is written to a debug counter.
void files_pool_send_impl() {
    if (!g_shared.load(std::memory_order_acquire)) return;
    constexpr u32 POOL_RANGES_MAX = 64u;
    std::vector<std::pair<uint32_t, uint32_t>> ranges;
    u32 taken = 0u;
    for (u32 b = 0; b < g_share.pool_blocks_n; b++) {
        const auto blk = nm::view::U32PairView(g_share.pool_blocks_addr + 8u * b);
        u32 at = blk.first();
        const u32 end = blk.second();
        while (at < end) {
            auto is_taken = [&](u32 fid) -> bool {
                return nm::vfile::is_reserved_non_pool_vfile(fid) ||
                       ext_file_own_native(fid, 0u) != 0u ||
                       arcade_choice_file_native(lift_rdram, fid, 0u) != 0u;
            };
            while (at < end && is_taken(at)) {
                at++;
                taken++;
            }
            u32 to = at;
            while (to < end && !is_taken(to)) to++;
            if (to > at && ranges.size() < POOL_RANGES_MAX) {
                ranges.push_back({ at, to });
            }
            at = to;
        }
    }
    if (is_game_ptr(g_share.dbg_pool_taken_addr)) {
        nm::ref<u32>(g_share.dbg_pool_taken_addr) = taken;
    }
    arcade_wrestler_file_pool_native(ranges);
}

// Preserves positive 32-bit wide virtual host file IDs [0x10000, 0x3FFFFFFF] while keeping
// legacy 16-bit masking for ROM / mod 16-bit IDs (and sign-extended s16 values).
inline u32 normalize_file_id(u32 raw) {
    if (raw >= 0x10000u && raw < 0x40000000u) return raw;
    return raw & 0xFFFFu;
}

inline bool is_valid_pic_file_id(s32 file) {
    if (file <= 0) return false;
    return (file < 0x7FFF) || (file >= 0x10000 && file < 0x40000000);
}

// Reads extended file `file` to dest; returns its size, or 0 for ROM file numbers or before sharing.
u32 files_ext_read_impl(u32 file, u32 dest) {
    const u32 f = normalize_file_id(file);
    if (!g_shared.load(std::memory_order_acquire) || f < FILES_N) return 0u;
    return ext_file_native(f, dest);
}

// Export: sends the free pool ranges.
void files_pool_send_export(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    lift_set_rdram(rdram);
    files_pool_send_impl();
}

// Export: extended file read (file number, destination) returning the size.
void files_ext_read_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const u32 file = _arg<0, u32>(rdram, ctx);
    const u32 dest = _arg<1, u32>(rdram, ctx);
    _return<u32>(ctx, files_ext_read_impl(file, dest));
}

}  // namespace

// Registers the file-loader exports so the mod can call them by name.
void arcade_files_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_files_media_post", files_media_post_export);
    recomp::overlays::register_base_export("recomp_arcade_files_pool_send", files_pool_send_export);
    recomp::overlays::register_base_export("recomp_arcade_files_ext_read", files_ext_read_export);
}

namespace native {
void bind_files_share(const unsigned int* ptrs) {
    files_bind_impl(ptrs);
}
}  // namespace native

// Native entry: sends the free pool ranges.
void native_files_pool_send() {
    files_pool_send_impl();
}

// Native entry: runs the pending Titantron frame swaps once the share table has arrived.
void native_files_media_post() {
    if (g_shared.load(std::memory_order_acquire)) {
        media_file_post_native();
    }
}

// Native entry: extended file read; returns the size.
u32 native_files_ext_read(u32 file, u32 dest) {
    return files_ext_read_impl(file, dest);
}

// Returns the video number of the folder video with the given id, or -1 if it is not loaded.
s32 native_files_media_folder_video(u32 id) {
    if (!g_shared.load(std::memory_order_acquire)) return -1;
    s32 n = nm::ref<s32>(g_share.folder_videos_read_addr);
    if (n < 0) n = 0;
    if (static_cast<u32>(n) > g_share.folder_videos_max) n = static_cast<s32>(g_share.folder_videos_max);
    for (s32 i = 0; i < n; i++) {
        if (nm::ref<u32>(g_share.folder_videos_addr + static_cast<u32>(i) * 12u) == id) {
            return static_cast<s32>(g_share.folder_video0) + i;
        }
    }
    return -1;
}

namespace native {

// Fills the 4-word info block for a file: ROM start, ROM end, unpacked size and packed size.
// Extended files report only a size, plus a virtual ROM range for animation files; file 0 hangs,
// as the original does.
nm::FileInfo files_info_native(u32 file_arg) {
    nm::FileInfo out{};
    const u32 file = normalize_file_id(file_arg);
    const bool shared = g_shared.load(std::memory_order_acquire);
    // Extended file: size only, plus a ROM range for WM2000 animation files and pooled animation files.
    if (file >= FILES_N) {
        const u32 n = shared ? ext_file_native(file, 0u) : 0u;
        out.size = static_cast<s32>(n);
        if (shared && g_share.rma_files_n != 0u &&
            file >= g_share.rma_first && file < g_share.rma_first + g_share.rma_files_n) {
            constexpr u32 ANIM_ROM = 0x7E000000u;
            const u32 start = ANIM_ROM + nm::view::U32PairView(g_share.wmp_files_addr + 8u * (file - g_share.wmp_file0)).first();
            out.rom_start = static_cast<s32>(start);
            out.rom_end = static_cast<s32>(start + n);
        }
        if (shared && n != 0u && files_in_pool_native(file)) {
            const u32 rom = arcade_anim_rom_native(file);
            if (rom != 0u) {
                out.rom_start = static_cast<s32>(rom);
                out.rom_end = static_cast<s32>(rom + n);
            }
        }
        return out;
    }
    if (file == 0u) {
        static u32 s_zero_warns = 0u;
        if (s_zero_warns < 16u) {
            std::fprintf(stderr, "[files] WARNING: files_info_native(0) called (raw file_arg=0x%X); returning empty FileInfo instead of hanging\n",
                         (unsigned)file_arg);
            s_zero_warns++;
        }
        return out;
    }
    // Scoped hybrid-ROM arena or wrestler pack ROM-file overrides (zero cost / no-op when inactive).
    if (const u32 n = arcade_wrestler_rom_override_native(lift_rdram, file, 0u)) {
        out.size = static_cast<s32>(n);
        return out;
    }
    if (const u32 n = arcade_arena_rom_override_native(lift_rdram, file, 0u)) {
        out.size = static_cast<s32>(n);
        return out;
    }
    // ROM file: look up its table entry; bit 0 of the start offset marks an LZSS-packed file.
    const auto entry = nm::ptr<u32>(static_cast<u32>(static_cast<s32>(nm::rom_file_table())) + 4u * (file - 1u));
    const u32 start = entry[0];
    const u32 end = entry[1];
    const u32 size = nm::ptr<u32>(static_cast<u32>(static_cast<s32>(nm::rom_file_sizes())))[static_cast<s32>(file - 1u)];
    const u32 rom_start = (start & ~1u) + 0x1BD150u;
    const u32 rom_end = (end & ~1u) + 0x1BD150u;
    out.rom_start = static_cast<s32>(rom_start);
    out.rom_end = static_cast<s32>(rom_end);
    out.size = static_cast<s32>(size);
    out.packed_size = (start & 1u) ? (rom_end - rom_start) : 0u;
    return out;
}

void files_info(P<void> info_p, u32 file_arg) {
    const nm::FileInfo out = files_info_native(file_arg);
    const u32 info = info_p.a;
    const auto info_v = nm::view::FileInfoRecView(info);
    info_v.rom_start() = out.rom_start;
    info_v.rom_end() = out.rom_end;
    info_v.size() = out.size;
    nm::ref<u32>(info + 12u) = out.packed_size;
}

// func_80003C94: loads file `file_arg` to `dest_arg` and returns its info block. ROM files are read
// directly or unpacked from LZSS via a temporary heap buffer; extended files come from the mod.
// Titantron carrier swaps are queued before and applied after the read.
nm::FileInfo files_read_native(s32 file_arg, s32 dest_arg) {
    const u32 file = normalize_file_id(static_cast<u32>(file_arg));
    const u32 dest = static_cast<u32>(dest_arg);
    const bool shared = g_shared.load(std::memory_order_acquire);

    if (shared) media_file_pre_native(file, dest);

    u32 i[4] = { 0u, 0u, 0u, 0u };
    bool file_is_rom = false;
    // Extended file: provided by the mod; only the size field is meaningful.
    if (file >= FILES_N) {
        const u32 n = shared ? ext_file_native(file, dest) : 0u;
        i[0] = 0u;
        i[1] = 0u;
        i[2] = n;
        i[3] = 0u;
    } else if (file != 0u) {
        if (const u32 n = arcade_wrestler_rom_override_native(lift_rdram, file, dest)) {
            i[0] = 0u;
            i[1] = 0u;
            i[2] = n;
            i[3] = 0u;
        } else if (const u32 n = arcade_arena_rom_override_native(lift_rdram, file, dest)) {
            i[0] = 0u;
            i[1] = 0u;
            i[2] = n;
            i[3] = 0u;
        } else {
            // ROM file: locate it, then either read it straight to dest or read the packed data to a heap buffer and unpack.
            const auto entry = nm::ptr<u32>(static_cast<u32>(static_cast<s32>(nm::rom_file_table())) + 4u * (file - 1u));
            const u32 start = entry[0];
            const u32 end = entry[1];
            const u32 size = nm::ptr<u32>(static_cast<u32>(static_cast<s32>(nm::rom_file_sizes())))[static_cast<s32>(file - 1u)];
            i[0] = (start & ~1u) + 0x1BD150u;
            i[1] = (end & ~1u) + 0x1BD150u;
            i[2] = size;
            i[3] = (start & 1u) ? (i[1] - i[0]) : 0u;
            file_is_rom = true;
            if (i[3] > 0u) {
                const u32 buf = native::mem_heap_alloc(static_cast<s32>(i[3])).a;
                if (!buf) {
                    i[0] = 0u;
                    i[1] = 0u;
                    i[2] = 0u;
                    i[3] = 0u;
                } else {
                    native::sls_read_from_rom(static_cast<s32>(i[0]), (s32)buf, static_cast<s32>(i[3]));
                    native::mem_unpack_lzss(P<s32>(buf), P<u8>(dest));
                    native::mem_heap_free(P<void>(buf));
                }
            } else {
                native::sls_read_from_rom(static_cast<s32>(i[0]), (s32)dest, static_cast<s32>(i[2]));
            }
        }
    }

    // Stock folder photos replace the ROM photo that was just loaded.
    if (file_is_rom && shared) {
        stock_photo_file_native(file, dest);
    }

    if (shared) media_file_post_native();
    return nm::FileInfo{ static_cast<s32>(i[0]), static_cast<s32>(i[1]), static_cast<s32>(i[2]), i[3] };
}

// Host-buffer overload of files_read_native: loads ROM or mod-owned extended files directly into
// host buffer `dst` (up to `cap` bytes) with zero RDRAM heap allocations.
nm::FileInfo files_read_host(s32 file_arg, u8* dst, size_t cap) {
    const u32 file = normalize_file_id(static_cast<u32>(file_arg));
    const bool shared = g_shared.load(std::memory_order_acquire);

    u32 i[4] = { 0u, 0u, 0u, 0u };
    bool file_is_rom = false;
    if (file >= FILES_N) {
        const u32 n = shared ? ext_file_own_host(file, dst, cap) : 0u;
        i[0] = 0u;
        i[1] = 0u;
        i[2] = n;
        i[3] = 0u;
    } else if (file != 0u) {
        if (const u32 n = arcade_wrestler_rom_override_host(file, dst, cap)) {
            i[0] = 0u;
            i[1] = 0u;
            i[2] = n;
            i[3] = 0u;
        } else if (const u32 n = arcade_arena_rom_override_host(file, dst, cap)) {
            i[0] = 0u;
            i[1] = 0u;
            i[2] = n;
            i[3] = 0u;
        } else {
            const auto entry = nm::ptr<u32>(static_cast<u32>(static_cast<s32>(nm::rom_file_table())) + 4u * (file - 1u));
            const u32 start = entry[0];
            const u32 end = entry[1];
            const u32 size = nm::ptr<u32>(static_cast<u32>(static_cast<s32>(nm::rom_file_sizes())))[static_cast<s32>(file - 1u)];
            i[0] = (start & ~1u) + 0x1BD150u;
            i[1] = (end & ~1u) + 0x1BD150u;
            i[2] = size;
            i[3] = (start & 1u) ? (i[1] - i[0]) : 0u;
            file_is_rom = true;
            if (i[3] > 0u) {
                u8 stack_packed[0x400];
                std::vector<u8> vec_packed;
                u8* packed_ptr = stack_packed;
                if (i[3] > sizeof(stack_packed)) {
                    vec_packed.resize(i[3]);
                    packed_ptr = vec_packed.data();
                }
                native::sls_read_from_rom_host(static_cast<s32>(i[0]), packed_ptr, static_cast<s32>(i[3]));
                native::mem_unpack_lzss_host(packed_ptr, dst, cap);
            } else {
                const size_t to_read = (static_cast<size_t>(i[2]) < cap) ? static_cast<size_t>(i[2]) : cap;
                native::sls_read_from_rom_host(static_cast<s32>(i[0]), dst, static_cast<s32>(to_read));
            }
        }
    }

    if (file_is_rom && shared) {
        stock_photo_file_host(file, dst, cap);
    }

    if (shared) media_file_post_native();
    return nm::FileInfo{ static_cast<s32>(i[0]), static_cast<s32>(i[1]), static_cast<s32>(i[2]), i[3] };
}

P<void> files_read(P<void> info, s32 file_arg, s32 dest_arg) {
    const nm::FileInfo out = files_read_native(file_arg, dest_arg);
    const auto info_v = nm::view::FileInfoRecView(info);
    info_v.rom_start() = out.rom_start;
    info_v.rom_end() = out.rom_end;
    info_v.size() = out.size;
    nm::ref<u32>(info.a + 12u) = out.packed_size;
    return info;
}

// Loads a picture file through the cache suited to its size: files of 0x1831 bytes or more go to
// the menu text picture loader, others to the cached picture loader (kind 1 from 0x831 bytes).
// Supports both legacy 15-bit IDs (1..0x7FFE) and 32-bit wide virtual host IDs (0x10000..0x3FFFFFFF).
s32 files_ovlb_pic_load(s32 file) {
    if (!is_valid_pic_file_id(file)) return 0;
    const u32 f = normalize_file_id(static_cast<u32>(file));
    s32 sz = 0;
    if (f >= FILES_N) {
        sz = static_cast<s32>(g_shared.load(std::memory_order_acquire) ? ext_file_native(f, 0u) : 0u);
    } else if (f == 0u) {
        for (;;) {}
    } else {
        sz = static_cast<s32>(nm::ptr<u32>(static_cast<u32>(static_cast<s32>(nm::rom_file_sizes())))[static_cast<s32>(f - 1u)]);
    }
    s32 kind = 0;
    if (sz >= 0x831) {
        kind = 1;
        if (sz >= 0x1831) {
            return native::tfs_menu_text_picture(file, 0);
        }
    }
    return native::ama_cached_picture_file(file, kind);
}

// Returns the sprite cache entry holding `file`, claiming a free entry (key -1) for it if needed:
// the entry gets the file number, state 2 and flag bit 0. Returns 0 if the file is invalid or the cache is full.
s32 files_sprite_cache_slot(u32 file) {
    if (file == 0u || file == 0xFFFFFFFFu) return 0;
    if (file >= 0x7FFFu && (file < 0x10000u || file >= 0x40000000u)) return 0;
    s32 slot = native::ui_find_sprite_cache_entry(static_cast<s32>(file));
    if (slot != 0) return slot;
    slot = native::ui_find_sprite_cache_entry(-1);
    if (slot != 0) {
        const auto entry = nm::view::SpriteCacheEntryView(slot);
        const s32 flags = entry.flags();
        entry.file() = static_cast<s32>(file);
        entry.keep() = 2;
        entry.flags() = flags | 1;
        return slot;
    }
    return 0;
}

// Advances animated select/HUD portraits in place inside widget_picture_cache (80 entries) and
// sprite_cache_entries (128 entries) with zero widget rebuilds or flicker. Zero-cost when unused.
void files_animate_portraits_frame() {
    const u32 vi = static_cast<u32>(nm::vi_count());
    if (vi != g_portrait_last_vi) {
        g_portrait_last_vi = vi;
        g_portrait_anim_tick += 1u;
    }
    if (!g_shared.load(std::memory_order_acquire) || !arcade_any_animated_portraits_native()) return;

    // 1. Widget picture cache (Select grid, Large preview, CAW grid/preview, Roster screens).
    for (u32 i = 0; i < 80u; i++) {
        const auto slot = nm::view::WidgetPictureSlotView(nm::addr::widget_picture_cache + i * 0x10u);
        if (static_cast<u8>(slot.ref_count()) == 0u) {
            g_wcache_last_file[i] = 0u;
            g_wcache_last_ptr[i] = 0u;
            g_wcache_last_frame[i] = -1;
            continue;
        }
        const u16 pic_id = static_cast<u16>(slot.pic_id());
        const s32 p = photo_index_from_ci4_file(pic_id);
        if (p < 0) continue;
        s32 fidx = -1;
        const uint8_t* bytes = animated_photo_bytes_for(p, g_portrait_anim_tick, fidx);
        if (!bytes) continue;
        const u32 pic_ptr = P<void>(slot.picture()).a;
        const u32 pal_ptr = P<void>(slot.palette()).a;
        if (!is_game_ptr(pic_ptr) || !is_game_ptr(pal_ptr)) continue;
        if (g_wcache_last_file[i] == pic_id && g_wcache_last_ptr[i] == pic_ptr && g_wcache_last_frame[i] == fidx) continue;
        const auto pal_dst = nm::ptr<u8>(pal_ptr);
        for (u32 k = 0; k < 32u; k++) pal_dst[static_cast<s32>(k)] = bytes[k];
        const auto ci4_dst = nm::ptr<u8>(pic_ptr + 8u);
        for (u32 k = 0; k < 2048u; k++) ci4_dst[static_cast<s32>(k)] = bytes[32u + k];
        g_wcache_last_file[i] = pic_id;
        g_wcache_last_ptr[i] = pic_ptr;
        g_wcache_last_frame[i] = fidx;
    }

    // 2. Sprite cache (Story HUD, Team Select, VS / Championship cards).
    for (u32 i = 0; i < 128u; i++) {
        const auto entry = nm::view::SpriteCacheEntryView(nm::addr::sprite_cache_entries + i * 0x10u);
        const s32 f = static_cast<s32>(entry.file());
        const u32 pic_ptr = P<void>(entry.picture()).a;
        if (f < 0 || !is_game_ptr(pic_ptr)) {
            g_scache_last_file[i] = -1;
            g_scache_last_ptr[i] = 0u;
            g_scache_last_frame[i] = -1;
            continue;
        }
        const s32 p = photo_index_from_tex_file(static_cast<u32>(f));
        if (p < 0) continue;
        s32 fidx = -1;
        const uint8_t* bytes = animated_photo_bytes_for(p, g_portrait_anim_tick, fidx);
        if (!bytes) continue;
        if (g_scache_last_file[i] == f && g_scache_last_ptr[i] == pic_ptr && g_scache_last_frame[i] == fidx) continue;
        const auto dst = nm::ptr<u8>(pic_ptr + 16u);
        for (u32 k = 0; k < 32u + 2048u; k++) dst[static_cast<s32>(k)] = bytes[k];
        g_scache_last_file[i] = f;
        g_scache_last_ptr[i] = pic_ptr;
        g_scache_last_frame[i] = fidx;
    }
}

bool files_portrait_ci4_by_id(uint16_t id, uint8_t out_2080[2080]) {
    if (!g_shared.load(std::memory_order_acquire) || !lift_rdram || !out_2080 || id == 0u) return false;
    const u32 p = static_cast<u32>(native::roster_photo_unsigned(static_cast<s32>(id), 0)) & 0xFFu;
    PhotoSource src{};
    if (resolve_photo(static_cast<s32>(p), src)) {
        if (src.host) {
            std::memcpy(out_2080, src.host_buf, 2080u);
        } else {
            copy_rdram_to_host(out_2080, 2080u, 0u, src.tlut_addr, 32u);
            copy_rdram_to_host(out_2080, 2080u, 32u, src.ci4_addr, 2048u);
        }
        return true;
    }
    if (p < 100u && static_cast<u32>(static_cast<s32>(nm::rom_file_table())) >= 0x80000000u) {
        uint8_t tex[2096]{};
        const nm::FileInfo fi = native::files_read_host(static_cast<s32>(0x45B3u + p), tex, sizeof(tex));
        if (fi.size >= 2096) {
            std::memcpy(out_2080, tex + 16u, 2080u);
            return true;
        }
    }
    return false;
}

}  // namespace native

// Host-facing read-only ROM asset helpers (for authentic No Mercy ROM fonts, belts, and stock portraits).
size_t arcade_rom_read_file_host(uint16_t file_id, uint8_t* dst, size_t cap) {
    if (!lift_rdram || !dst || cap == 0u || file_id == 0u) return 0u;
    if (static_cast<u32>(static_cast<s32>(nm::rom_file_table())) < 0x80000000u) return 0u;
    const nm::FileInfo fi = native::files_read_host(static_cast<s32>(file_id), dst, cap);
    if (fi.size <= 0) return 0u;
    return static_cast<size_t>(fi.size) < cap ? static_cast<size_t>(fi.size) : cap;
}

bool arcade_rom_font_data(std::vector<uint8_t>& out_glyphs_4477, std::string& out_char_order) {
    static std::mutex mu;
    static bool cached = false;
    static std::vector<uint8_t> s_glyphs;
    static std::string s_order;
    std::lock_guard<std::mutex> lk(mu);
    if (!cached) {
        if (!lift_rdram || static_cast<u32>(static_cast<s32>(nm::rom_file_table())) < 0x80000000u) return false;
        std::vector<uint8_t> buf(8192u, 0u);
        const size_t n = arcade_rom_read_file_host(0x4477u, buf.data(), buf.size());
        if (n < 0x45u * 64u) return false;
        buf.resize(n);
        std::string ord;
        for (u32 i = 0; i < 128u; i++) {
            const u8 ch = nm::ref<u8>(nm::addr::font_character_order + i);
            if (ch == 0u) break;
            ord.push_back(static_cast<char>(ch));
        }
        if (ord.size() < 40u) return false;
        s_glyphs = std::move(buf);
        s_order = std::move(ord);
        cached = true;
    }
    out_glyphs_4477 = s_glyphs;
    out_char_order = s_order;
    return true;
}
