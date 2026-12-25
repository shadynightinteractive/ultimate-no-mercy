// native_parts.cpp -- native wrestler costume looks unpacker migrated from mod/src/parts.c:
//   parts_unpack (func_8001AC44): unpacks a 0x17-byte packed looks block (or folder/builtin looks
//   marker or extended costume key) into the game's 0x3F-byte looks struct.
//
// Reads extras-patched ext_looks_key / ext_looks and mod folder/stock RDRAM tables shared once
// via recomp_arcade_parts_share (parts_share in mod/src/parts.c). Zero ROM data embedded here.
//
// Registered in tools/lift/native_overrides.json ("tier": "native").
// Groups: packed-looks unpackers (game RAM and host-buffer variants) with their folder, built-in and
// extended-key lookups; folder queries by photo number; the post-build model hook (override rows, HD
// flag, folder models and the QA twin check); and the native:: overrides parts_unpack,
// parts_param_colours and parts_build_model.
#include <atomic>
#include <cstdint>
#include <utility>
#include <vector>
#include "librecomp/helpers.hpp"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"

void native_skel_set_slot_size(s32 slot, s32 size_plus_one);
void native_files_pool_send();
u32 native_files_ext_read(u32 file, u32 dest);
int32_t arcade_wrestler_model_native(uint8_t* rdram, int32_t i, int32_t c, uint32_t model);
void arcade_wrestler_model_note_native(int32_t i, int32_t c, int32_t bytes, uint32_t files);
void arcade_wrestler_model_where_native(uint32_t slots, uint32_t slot_count, uint32_t shared_list);
uint32_t arcade_wrestler_model_check_native(uint8_t* rdram, int32_t i, int32_t c, uint32_t model);
bool arcade_wrestlers_part_overrides_for_folder(int folder, std::vector<std::pair<uint32_t, uint16_t>>& out);
bool arcade_wrestlers_part_overrides_for_id(int roster_id, std::vector<std::pair<uint32_t, uint16_t>>& out);

namespace {

constexpr u32 RDRAM_MIN        = nm::consts::Memory::kRdramMin;
constexpr u32 RDRAM_MAX        = nm::consts::Memory::kReadableEnd;  // 512 MB extended KSEG0 (arcade.h GAME_RAM_TOP)

constexpr u8 FOLDER_KEY_MARK0  = 0xF0u;
constexpr u8 FOLDER_KEY_MARK1  = 0x46u;
constexpr u8 FOLDER_KEY_LAST   = 0x80u;
constexpr u8 BUILTIN_KEY_ROW   = 0x80u;
constexpr u32 KEY_BYTE         = 0x16u;
constexpr u8 KEY_BIT           = 0x80u;

constexpr u32 RTW_FLAGS        = 0x09u;
constexpr u32 RTW_HD           = 0x0Au;
constexpr u32 LOOK_FIELDS      = 38u;
constexpr u32 STK_COSTUME      = 0x04u;
constexpr u32 STK_C_SIZE       = 0x60u;
constexpr u32 PHOTO_OFFSET     = static_cast<u32>(nm::field::Looks::photo);

constexpr u32 SIXA_800A8980        = nm::addr::model_slot_records;
constexpr u32 NM_SLOTS_CAP         = static_cast<u32>(nm::consts::Slots::kMaxWideSlots);
constexpr u32 SKEL_WM_FLAGS        = 0x264u;
constexpr u32 SKEL_MAGIC_AT        = 0x268u;
constexpr u32 SKEL_MAGIC_WM        = 0x574D324Bu;
constexpr u32 SKEL_WM_REV          = 0x80000000u;
constexpr u32 SKEL_WM_HD           = 0x20000000u;
constexpr u32 SKEL_WM_HD_MODEL     = 0x0F000000u;
constexpr u32 SKEL_WM_HD_MODEL_AT  = 24u;

// func_8001AC44 field layout: (offset in unpacked 0x3F struct, bit width), LSB-first from bit 0.
constexpr u8 kFields[38][2] = {
    { 0x00, 5 }, { 0x01, 3 }, { 0x03, 7 }, { 0x04, 5 }, { 0x05, 5 }, { 0x06, 7 }, { 0x07, 5 }, { 0x08, 5 },
    { 0x09, 5 }, { 0x0A, 5 }, { 0x0B, 5 }, { 0x0C, 4 }, { 0x0F, 7 }, { 0x12, 5 }, { 0x13, 3 }, { 0x15, 6 },
    { 0x18, 5 }, { 0x1B, 5 }, { 0x1E, 3 }, { 0x1F, 5 }, { 0x21, 3 }, { 0x22, 5 }, { 0x24, 3 }, { 0x25, 5 },
    { 0x27, 3 }, { 0x28, 5 }, { 0x2A, 4 }, { 0x2B, 5 }, { 0x2D, 4 }, { 0x2E, 5 }, { 0x30, 6 }, { 0x31, 5 },
    { 0x32, 5 }, { 0x33, 5 }, { 0x36, 3 }, { 0x37, 5 }, { 0x39, 5 }, { 0x3C, 7 },
};

struct PartsShare {
    u32 ext_looks_key_addr;
    u32 ext_looks_addr;
    u32 ext_costumes;
    u32 ext_looks_stride;
    u32 folder_w_addr;
    u32 folder_n_addr;
    u32 seat_folder_addr;
    u32 folder_real_key_addr;
    u32 stock_w_addr;
    u32 stock_n_addr;
    u32 rtw_bytes;
    u32 rtw_looks;
    u32 stk_bytes;
    u32 stk_c_looks;
    u32 parts_param_kind_addr;
    u32 parts_param_files_addr;
    u32 parts_lower_fem_addr;
    u32 parts_face_tex_addr;
    u32 parts_lower_kind_addr;
    u32 parts_lower_desc_addr;
    u32 parts_upper_kind_addr;
    u32 parts_upper_desc_addr;
    u32 parts_fh_tex_addr;
    u32 parts_face_b1_addr;
    u32 parts_fh_b_addr;
    u32 parts_mask_desc_addr;
    u32 parts_mask_b_addr;
    u32 parts_face_b2_addr;
    u32 parts_face_tv_addr;
    u32 parts_model_post_fn;
    u32 ovr_n;
    u32 ovr_costume_addr;
    u32 ovr_entr_addr;
    u32 ovr_mask_addr;
    u32 ovr_model_addr;
    u32 ovr_mask_stride;
    s32 qa_model_twin;
};

PartsShare g_share{};
std::atomic<bool> g_shared{false};
bool g_where_said = false;
u8 g_twin_before[0x270]{};

// True when the address lies inside the emulated game RAM window.
inline bool is_game_ptr(u32 a) { return a >= RDRAM_MIN && a < RDRAM_MAX; }
// True when a face number is one of the game's own (below game_n) or one of the three extra faces
// 0x80..0x82.
inline bool face_ok(u32 v, u32 game_n) { return v < game_n || (v - 0x80u) < 3u; }
// Reads a signed-byte Looks field without sign extension (values 0..255).
inline u8 looks_u8(Ref<s8> field) { return static_cast<u8>(static_cast<s8>(field)); }
// Writes an unsigned byte into a signed-byte Looks field.
inline void looks_set_u8(Ref<s8> field, u8 v) { field = static_cast<s8>(v); }

// Scatters 38 unpacked field values (one byte each at values_addr) into their offsets in the looks
// struct at dst.
inline void fields_put_from_rdram(u32 values_addr, u32 dst) {
    for (u32 i = 0; i < LOOK_FIELDS; i++) {
        nm::ref<u8>(dst + kFields[i][0]) = nm::ref<u8>(values_addr + i);
    }
}

// True when a packed looks block is really a folder marker (0xF0, 0x46 ... 0x80) rather than packed
// bits.
inline bool is_folder_marker(u32 src) {
    return nm::ref<u8>(src) == FOLDER_KEY_MARK0 &&
           nm::ref<u8>(src + 1u) == FOLDER_KEY_MARK1 &&
           nm::ref<u8>(src + 0x16u) == FOLDER_KEY_LAST;
}

// True when wrestler folder i exists, has a seat, and carries its own looks values (flag 0x10).
inline bool folder_has_looks(s32 i, s32 folder_n) {
    if (i < 0 || i >= folder_n) return false;
    if (static_cast<s32>(nm::ref<s32>(g_share.seat_folder_addr + 4u * static_cast<u32>(i))) < 0) return false;
    const u32 w = g_share.folder_w_addr + static_cast<u32>(i) * g_share.rtw_bytes;
    return (nm::ref<u8>(w + RTW_FLAGS) & 0x10u) != 0u;
}

// If src is a folder marker for a folder with its own looks, writes that costume's looks to dst (plus
// the folder's photo number when it has a photo) and returns true.
bool try_folder_looks(u32 src, u32 dst) {
    if (!is_folder_marker(src)) return false;
    const s32 folder_n = nm::ref<s32>(g_share.folder_n_addr);
    const s32 i = static_cast<s32>(static_cast<u8>(nm::ref<u8>(src + 2u)));
    const u32 c = static_cast<u32>(static_cast<u8>(nm::ref<u8>(src + 3u)) & 3u);
    if (!folder_has_looks(i, folder_n)) return false;
    const u32 w = g_share.folder_w_addr + static_cast<u32>(i) * g_share.rtw_bytes;
    fields_put_from_rdram(w + g_share.rtw_looks + c * LOOK_FIELDS, dst);
    if ((nm::ref<u8>(w + RTW_FLAGS) & 4u) != 0u) {
        looks_set_u8(nm::view::LooksView(dst).photo(), static_cast<u8>(255 - i));
    }
    return true;
}

// If src is a marker for a built-in (stock) row whose costume has looks, writes them to dst and
// returns true.
bool try_builtin_looks(u32 src, u32 dst) {
    if (!is_folder_marker(src)) return false;
    const u32 b = nm::ref<u8>(src + 2u);
    if ((b & BUILTIN_KEY_ROW) == 0u) return false;
    const s32 stock_n = nm::ref<s32>(g_share.stock_n_addr);
    const s32 k = static_cast<s32>(b & 0x7Fu);
    const u32 c = static_cast<u32>(static_cast<u8>(nm::ref<u8>(src + 3u)) & 3u);
    if (k >= stock_n) return false;
    const u32 s = g_share.stock_w_addr + static_cast<u32>(k) * g_share.stk_bytes + STK_COSTUME + c * STK_C_SIZE;
    const u32 flags = (static_cast<u32>(static_cast<u8>(nm::ref<u8>(s))) << 8) |
                      static_cast<u32>(static_cast<u8>(nm::ref<u8>(s + 1u)));
    if ((flags & 0x80u) == 0u) return false;
    fields_put_from_rdram(s + g_share.stk_c_looks, dst);
    return true;
}

// For a folder marker whose folder has no looks of its own: returns the address of the folder's real
// packed key for that costume and sets photo_out to the folder's photo number; 0 otherwise.
u32 try_folder_key(u32 src, int& photo_out) {
    if (!is_folder_marker(src)) return 0u;
    const s32 folder_n = nm::ref<s32>(g_share.folder_n_addr);
    const s32 i = static_cast<s32>(static_cast<u8>(nm::ref<u8>(src + 2u)));
    const u32 c = static_cast<u32>(static_cast<u8>(nm::ref<u8>(src + 3u)) & 3u);
    if (i >= folder_n) return 0u;
    if (static_cast<s32>(nm::ref<s32>(g_share.seat_folder_addr + 4u * static_cast<u32>(i))) < 0) return 0u;
    if (folder_has_looks(i, folder_n)) return 0u;
    photo_out = 255 - i;
    return g_share.folder_real_key_addr + (static_cast<u32>(i) * 4u + c) * 0x17u;
}

// Looks up a packed block with the extended-key bit set in the extended costume key table; returns its
// row index or -1.
s32 find_ext_key(u32 src) {
    if ((nm::ref<u8>(src + KEY_BYTE) & KEY_BIT) == 0u) return -1;
    for (u32 i = 0; i < g_share.ext_costumes; i++) {
        const u32 key_row = g_share.ext_looks_key_addr + i * 0x17u;
        u32 j = 0;
        while (j < 0x17u && nm::ref<u8>(src + j) == nm::ref<u8>(key_row + j)) j++;
        if (j == 0x17u) return static_cast<s32>(i);
    }
    return -1;
}

// Unpacks looks from src into the looks struct in game RAM at dst. Tries folder looks, built-in looks,
// a folder's real key (one level of recursion) and an extended costume row before falling back to the
// game's own bit-field unpack.
void unpack_impl(u32 src, u32 dst, int depth) {
    if (g_shared.load(std::memory_order_acquire) && depth < 2) {
        if (try_folder_looks(src, dst)) return;
        if (try_builtin_looks(src, dst)) return;
        int photo = 0;
        const u32 real_key = try_folder_key(src, photo);
        if (real_key != 0u) {
            unpack_impl(real_key, dst, depth + 1);
            looks_set_u8(nm::view::LooksView(dst).photo(), static_cast<u8>(photo));
            return;
        }
        const s32 k = find_ext_key(src);
        if (k >= 0) {
            const u32 row = g_share.ext_looks_addr + static_cast<u32>(k) * g_share.ext_looks_stride;
            for (u32 i = 0; i < LOOK_FIELDS; i++) {
                const u32 off = kFields[i][0];
                nm::ref<u8>(dst + off) = nm::ref<u8>(row + off);
            }
            return;
        }
    }
    // Stock path: read each field LSB-first from the packed bit stream.
    u32 bit = 0;
    for (u32 i = 0; i < LOOK_FIELDS; i++) {
        u32 v = 0;
        const u32 width = kFields[i][1];
        for (u32 b = 0; b < width; b++, bit++) {
            v |= static_cast<u32>((static_cast<u8>(nm::ref<u8>(src + (bit >> 3))) >> (bit & 7u)) & 1u) << b;
        }
        nm::ref<u8>(dst + kFields[i][0]) = static_cast<u8>(v);
    }
}

// Export called by the mod with a pointer table; caches all shared table addresses and counts, and
// marks the share ready once the core looks tables validate.
void parts_bind_impl(const u32* ptrs) {
    g_share.ext_looks_key_addr     = ptrs[0];
    g_share.ext_looks_addr         = ptrs[1];
    g_share.ext_costumes           = ptrs[2];
    g_share.ext_looks_stride       = ptrs[3];
    g_share.folder_w_addr          = ptrs[4];
    g_share.folder_n_addr          = ptrs[5];
    g_share.seat_folder_addr       = ptrs[6];
    g_share.folder_real_key_addr   = ptrs[7];
    g_share.stock_w_addr           = ptrs[8];
    g_share.stock_n_addr           = ptrs[9];
    g_share.rtw_bytes              = ptrs[10];
    g_share.rtw_looks              = ptrs[11];
    g_share.stk_bytes              = ptrs[12];
    g_share.stk_c_looks            = ptrs[13];
    g_share.parts_param_kind_addr  = ptrs[14];
    g_share.parts_param_files_addr = ptrs[15];
    g_share.parts_lower_fem_addr   = ptrs[16];
    g_share.parts_face_tex_addr    = ptrs[17];
    g_share.parts_lower_kind_addr  = ptrs[18];
    g_share.parts_lower_desc_addr  = ptrs[19];
    g_share.parts_upper_kind_addr  = ptrs[20];
    g_share.parts_upper_desc_addr  = ptrs[21];
    g_share.parts_fh_tex_addr      = ptrs[22];
    g_share.parts_face_b1_addr     = ptrs[23];
    g_share.parts_fh_b_addr        = ptrs[24];
    g_share.parts_mask_desc_addr   = ptrs[25];
    g_share.parts_mask_b_addr      = ptrs[26];
    g_share.parts_face_b2_addr     = ptrs[27];
    g_share.parts_face_tv_addr     = ptrs[28];
    g_share.parts_model_post_fn    = ptrs[29];
    g_share.ovr_n                  = ptrs[30];
    g_share.ovr_costume_addr       = ptrs[31];
    g_share.ovr_entr_addr          = ptrs[32];
    g_share.ovr_mask_addr          = ptrs[33];
    g_share.ovr_model_addr         = ptrs[34];
    g_share.ovr_mask_stride        = ptrs[35];
    g_share.qa_model_twin          = static_cast<s32>(ptrs[36]);
    if (is_game_ptr(g_share.ext_looks_key_addr) && is_game_ptr(g_share.ext_looks_addr) &&
        is_game_ptr(g_share.folder_w_addr) && is_game_ptr(g_share.folder_n_addr) &&
        is_game_ptr(g_share.seat_folder_addr) && is_game_ptr(g_share.folder_real_key_addr) &&
        is_game_ptr(g_share.stock_w_addr) && is_game_ptr(g_share.stock_n_addr)) {
        g_shared.store(true, std::memory_order_release);
    }
}

// Same unpack as unpack_impl but into a host-side 0x40-byte buffer instead of game RAM.
void unpack_to_host(u32 src, u8 dst[0x40], int depth) {
    if (g_shared.load(std::memory_order_acquire) && depth < 2) {
        if (is_folder_marker(src)) {
            const s32 folder_n = nm::ref<s32>(g_share.folder_n_addr);
            const s32 i = static_cast<s32>(static_cast<u8>(nm::ref<u8>(src + 2u)));
            const u32 c = static_cast<u32>(static_cast<u8>(nm::ref<u8>(src + 3u)) & 3u);
            if (folder_has_looks(i, folder_n)) {
                const u32 w = g_share.folder_w_addr + static_cast<u32>(i) * g_share.rtw_bytes;
                const u32 vals = w + g_share.rtw_looks + c * LOOK_FIELDS;
                for (u32 k = 0; k < LOOK_FIELDS; k++) dst[kFields[k][0]] = nm::ref<u8>(vals + k);
                if ((nm::ref<u8>(w + RTW_FLAGS) & 4u) != 0u) dst[PHOTO_OFFSET] = static_cast<u8>(255 - i);
                return;
            }
            const u32 b = nm::ref<u8>(src + 2u);
            if ((b & BUILTIN_KEY_ROW) != 0u) {
                const s32 stock_n = nm::ref<s32>(g_share.stock_n_addr);
                const s32 k = static_cast<s32>(b & 0x7Fu);
                if (k < stock_n) {
                    const u32 s = g_share.stock_w_addr + static_cast<u32>(k) * g_share.stk_bytes + STK_COSTUME + c * STK_C_SIZE;
                    const u32 flags = (static_cast<u32>(static_cast<u8>(nm::ref<u8>(s))) << 8) |
                                      static_cast<u32>(static_cast<u8>(nm::ref<u8>(s + 1u)));
                    if ((flags & 0x80u) != 0u) {
                        const u32 vals = s + g_share.stk_c_looks;
                        for (u32 j = 0; j < LOOK_FIELDS; j++) dst[kFields[j][0]] = nm::ref<u8>(vals + j);
                        return;
                    }
                }
            }
            int photo = 0;
            const u32 real_key = try_folder_key(src, photo);
            if (real_key != 0u) {
                unpack_to_host(real_key, dst, depth + 1);
                dst[PHOTO_OFFSET] = static_cast<u8>(photo);
                return;
            }
        }
        const s32 k = find_ext_key(src);
        if (k >= 0) {
            const u32 row = g_share.ext_looks_addr + static_cast<u32>(k) * g_share.ext_looks_stride;
            for (u32 j = 0; j < LOOK_FIELDS; j++) {
                const u32 off = kFields[j][0];
                dst[off] = nm::ref<u8>(row + off);
            }
            return;
        }
    }
    // Stock path: read each field LSB-first from the packed bit stream.
    u32 bit = 0;
    for (u32 j = 0; j < LOOK_FIELDS; j++) {
        u32 v = 0;
        const u32 width = kFields[j][1];
        for (u32 b = 0; b < width; b++, bit++) {
            v |= static_cast<u32>((static_cast<u8>(nm::ref<u8>(src + (bit >> 3))) >> (bit & 7u)) & 1u) << b;
        }
        dst[kFields[j][0]] = static_cast<u8>(v);
    }
}

// Maps a photo number (255 - folder index) back to its folder index, or -1 if that folder is missing,
// unseated or has no photo.
s32 folder_of_photo_native(s32 photo) {
    const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
    const s32 i = 255 - photo;
    if (i < 0 || i >= fn) return -1;
    if (static_cast<s32>(nm::ref<s32>(g_share.seat_folder_addr + 4u * static_cast<u32>(i))) < 0) return -1;
    const u32 w = g_share.folder_w_addr + static_cast<u32>(i) * g_share.rtw_bytes;
    return (nm::ref<u8>(w + RTW_FLAGS) & 4u) ? i : -1;
}

// Maps a model record in the model slot table back to its seated folder slot index (0..folder_n-1)
// by matching model_slot_superstars[slot] against each seated folder's RTW_ID, even when the folder
// has no photo.bin (RTW_FLAGS & 4 == 0).
s32 folder_of_model_slot_native(u32 model) {
    if (model < SIXA_800A8980) return -1;
    const u32 off = model - SIXA_800A8980;
    if ((off % 0x270u) != 0u) return -1;
    const u32 slot = off / 0x270u;
    if (slot >= NM_SLOTS_CAP) return -1;
    const s16 wid = nm::ref<s16>(nm::addr::model_slot_superstars + slot * 2u);
    if (wid <= 0) return -1;
    const u16 target_id = static_cast<u16>(wid & 0x0FFF);
    const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
    for (s32 i = 0; i < fn; i++) {
        if (static_cast<s32>(nm::ref<s32>(g_share.seat_folder_addr + 4u * static_cast<u32>(i))) < 0) continue;
        const u32 w = g_share.folder_w_addr + static_cast<u32>(i) * g_share.rtw_bytes;
        const u16 fid = static_cast<u16>((static_cast<u32>(static_cast<u8>(nm::ref<u8>(w))) << 8) |
                                         static_cast<u8>(nm::ref<u8>(w + 1u)));
        if (fid == target_id) return i;
    }
    return -1;
}

// HD model number of the folder behind a photo number, or -1 if the folder has no HD flag.
s32 folder_hd_of_photo_native(s32 photo) {
    const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
    const s32 i = 255 - photo;
    if (i < 0 || i >= fn) return -1;
    if (static_cast<s32>(nm::ref<s32>(g_share.seat_folder_addr + 4u * static_cast<u32>(i))) < 0) return -1;
    const u32 w = g_share.folder_w_addr + static_cast<u32>(i) * g_share.rtw_bytes;
    if ((nm::ref<u8>(w + RTW_FLAGS) & 8u) == 0u) return -1;
    return static_cast<s32>(static_cast<u8>(nm::ref<u8>(w + RTW_HD)));
}

// Size value stored for folder i, or -1 when the folder is missing or has no size set.
s32 folder_size_native(s32 i) {
    const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
    if (i < 0 || i >= fn) return -1;
    if (static_cast<s32>(nm::ref<s32>(g_share.seat_folder_addr + 4u * static_cast<u32>(i))) < 0) return -1;
    const u32 rtw_size = g_share.rtw_looks + 4u * LOOK_FIELDS;
    const u32 w = g_share.folder_w_addr + static_cast<u32>(i) * g_share.rtw_bytes;
    return nm::ref<u8>(w + rtw_size) ? static_cast<s32>(static_cast<u8>(nm::ref<u8>(w + rtw_size + 1u))) : -1;
}

// Fetches the base looks of folder i, costume c into a host buffer: its own looks values if it has
// them, else its real key unpacked.
void folder_base_looks_host(s32 i, s32 c, u8 dst[0x40]) {
    const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
    if (folder_has_looks(i, fn)) {
        const u32 w = g_share.folder_w_addr + static_cast<u32>(i) * g_share.rtw_bytes;
        const u32 vals = w + g_share.rtw_looks + static_cast<u32>(c & 3) * LOOK_FIELDS;
        for (u32 k = 0; k < LOOK_FIELDS; k++) dst[kFields[k][0]] = nm::ref<u8>(vals + k);
    } else {
        const u32 key = g_share.folder_real_key_addr + (static_cast<u32>(i) * 4u + static_cast<u32>(c & 3)) * 0x17u;
        unpack_to_host(key, dst, 0);
    }
}

// Finds which of a folder's four costumes the unpacked looks in `un` belong to (ignoring the outfit
// and photo fields); needs at least 34 of 38 fields to match, else -1.
s32 folder_costume_host(s32 f, const u8 un[0x40]) {
    s32 best = -1, best_n = 0;
    for (s32 c = 0; c < 4; c++) {
        u8 l[0x40]{};
        folder_base_looks_host(f, c, l);
        s32 n = 0;
        for (u32 i = 0; i < LOOK_FIELDS; i++) {
            const u32 o = kFields[i][0];
            if (o == static_cast<u32>(nm::field::Looks::entrance_attire) || o == PHOTO_OFFSET || un[o] == l[o]) n++;
        }
        if (n > best_n) { best_n = n; best = c; }
    }
    return best_n >= 34 ? best : -1;
}

// True when two file numbers hold the same data: identical numbers, or two extension files of equal
// size and identical bytes (read into temporary heap blocks).
bool twin_same_file_native(u32 a, u32 b) {
    if (a == b) return true;
    if (a < 0x4C03u || b < 0x4C03u) return false;
    const u32 na = native_files_ext_read(a, 0u);
    const u32 nb = native_files_ext_read(b, 0u);
    if (!na || na != nb) return false;
    const u32 ba = native::mem_heap_alloc(na).a;
    const u32 bb = native::mem_heap_alloc(nb).a;
    bool same = (ba != 0u && bb != 0u);
    if (same) {
        native_files_ext_read(a, ba);
        native_files_ext_read(b, bb);
        for (u32 i = 0; i < na && same; i++) same = (nm::ref<u8>(ba + i) == nm::ref<u8>(bb + i));
    }
    if (ba) native::mem_heap_free(ba);
    if (bb) native::mem_heap_free(bb);
    return same;
}

// QA twin check: compares the model built before the folder model was applied (g_twin_before) with the
// model now, counting changed plain bytes and changed file slots that are the same file versus a
// different one, and reports the tallies.
void parts_twin_native(s32 f, s32 c, u32 model) {
    u8 field[0x270]{};
    // Mark which byte ranges of the model are file-number slots.
    for (u32 k = 1; k < 28u; k++) {
        const u32 o = (k <= 20u) ? 8u * k : 0xA8u + 8u * (k - 21u);
        for (u32 j = 0; j < 6u; j++) field[o + j] = 1u;
    }
    s32 bytes = 0, same = 0, differ = 0;
    for (u32 i = 0; i < 0x270u; i++) {
        if (i == static_cast<u32>(nm::field::CostumeDescriptor::skin_color)) continue;
        if (!field[i]) {
            if (g_twin_before[i] != nm::ref<u8>(model + i)) bytes++;
            continue;
        }
        if (i & 1u) continue;
        const u32 a = (static_cast<u32>(g_twin_before[i]) << 8) | g_twin_before[i + 1u];
        const u32 b = nm::ref<u16>(model + i);
        if (a == b) continue;
        if (twin_same_file_native(a, b)) same++; else differ++;
    }
    arcade_wrestler_model_note_native(f, c, bytes, (static_cast<u32>(same) << 16) | static_cast<u32>(differ));
}

// Applies a wrestler folder's own model to the freshly built model record, when the looks match one of
// the folder's costumes. With the QA twin switch on it also reports how the result differs.
void parts_model_folder_host(s32 f, const u8 un[0x40], u32 model, s32 built_in) {
    if (!g_where_said) {
        g_where_said = true;
        arcade_wrestler_model_where_native(SIXA_800A8980, NM_SLOTS_CAP, nm::addr::shared_files);
        native_files_pool_send();
    }
    const s32 c = folder_costume_host(f, un);
    if (c < 0) return;
    const s32 fn = nm::ref<s32>(g_share.folder_n_addr);
    const s32 fx = (f >= 0 && f < fn) ? static_cast<s32>(nm::ref<s32>(g_share.seat_folder_addr + 4u * static_cast<u32>(f))) : -1;
    if (fx < 0) return;
    if (g_share.qa_model_twin) {
        for (u32 i = 0; i < 0x270u; i++) g_twin_before[i] = nm::ref<u8>(model + i);
    }
    if (!arcade_wrestler_model_native(lift_rdram, fx, c, model)) return;
    if (!g_share.qa_model_twin) return;
    if (built_in) {
        parts_twin_native(fx, c, model);
    } else {
        const u32 r = arcade_wrestler_model_check_native(lift_rdram, fx, c, model);
        arcade_wrestler_model_note_native(fx, c, -1, r);
    }
}

// Applies a per-costume model override: finds the override row whose extended looks best match `un`
// (same photo, matching outfit when the row names one, at least 34 fields equal) and copies its masked
// bytes into the model. Returns 1 if a row was applied.
s32 parts_model_ovr_host(const u8 un[0x40], u32 model) {
    if (!is_game_ptr(g_share.ovr_costume_addr) || !is_game_ptr(g_share.ovr_model_addr)) return 0;
    s32 best = -1, best_n = 0;
    const u8 un_photo = un[PHOTO_OFFSET];
    const u8 un_entr = un[nm::field::Looks::entrance_attire];
    for (u32 k = 0; k < g_share.ovr_n; k++) {
        const u32 cos_idx = nm::ref<u8>(g_share.ovr_costume_addr + k);
        const u32 l = g_share.ext_looks_addr + cos_idx * g_share.ext_looks_stride;
        if (un_photo != looks_u8(nm::view::LooksView(l).photo())) continue;
        const u8 entr = nm::ref<u8>(g_share.ovr_entr_addr + k);
        if (entr != 0xFFu && un_entr != entr) continue;
        s32 n = 0;
        for (u32 i = 0; i < LOOK_FIELDS; i++) {
            const u32 off = kFields[i][0];
            if (off == static_cast<u32>(nm::field::Looks::entrance_attire) || un[off] == nm::ref<u8>(l + off)) n++;
        }
        if (n > best_n) { best_n = n; best = static_cast<s32>(k); }
    }
    // Copy only the model bytes the row's bit mask selects.
    if (best >= 0 && best_n >= 34) {
        const u32 mask_row = g_share.ovr_mask_addr + static_cast<u32>(best) * g_share.ovr_mask_stride;
        const u32 model_row = g_share.ovr_model_addr + static_cast<u32>(best) * 0x270u;
        const u32 cos_idx = nm::ref<u8>(g_share.ovr_costume_addr + static_cast<u32>(best));
        const u32 orig_l = g_share.ext_looks_addr + cos_idx * g_share.ext_looks_stride;
        const bool is_wm2k = (nm::ref<u32>(model_row + SKEL_MAGIC_AT) == SKEL_MAGIC_WM);

        // For native No Mercy-skeleton built-in overrides (e.g. No Mercy Plus V3), do not clobber
        // any appearance category that the player has edited away from the built-in's original looks.
        auto cat_changed = [&](u32 off, int n_bytes) -> bool {
            for (int j = 0; j < n_bytes; j++) {
                if (un[off + static_cast<u32>(j)] != nm::ref<u8>(orig_l + off + static_cast<u32>(j))) return true;
            }
            return false;
        };
        const bool chg_ring  = !is_wm2k && cat_changed(nm::field::Looks::ring_attire, 3);
        const bool chg_upper = !is_wm2k && cat_changed(nm::field::Looks::upper_body, 3);
        const bool chg_entr  = !is_wm2k && cat_changed(nm::field::Looks::entrance_attire, 3);
        const bool chg_face  = !is_wm2k && cat_changed(nm::field::Looks::face, 1);
        const bool chg_fh    = !is_wm2k && cat_changed(nm::field::Looks::facial_hair, 1);
        const bool chg_frh   = !is_wm2k && cat_changed(nm::field::Looks::front_hair, 1);
        const bool chg_mask  = !is_wm2k && cat_changed(nm::field::Looks::mask, 1);
        const bool chg_boots = !is_wm2k && cat_changed(nm::field::Looks::boots, 3);

        for (u32 i = 0; i < 0x270u; i++) {
            if ((nm::ref<u8>(mask_row + (i >> 3)) & (1u << (i & 7u))) == 0u) continue;
            if (chg_ring  && i >= 0x0E0u && i < 0x124u) continue;
            if (chg_upper && i >= 0x124u && i < 0x150u) continue;
            if (chg_entr  && i >= 0x150u && i < 0x194u) continue;
            if (chg_boots && i >= 0x1CCu && i < 0x1DCu) continue;
            if (chg_mask  && ((i >= 0x22Cu && i < 0x23Cu) || i == 0x26Du)) continue;
            if (chg_frh   && i >= 0x24Cu && i < 0x250u) continue;
            if (chg_fh    && ((i >= 0x250u && i < 0x254u) || i == 0x26Cu)) continue;
            if (chg_face  && i >= 0x0A0u && i < 0x0A8u) continue;
            nm::ref<u8>(model + i) = nm::ref<u8>(model_row + i);
        }
        return 1;
    }
    return 0;
}

// Post-build hook run after the game builds a model record (host looks buffer variant): sets the
// slot's skeleton size from the folder, applies override rows (matched against the folder's base
// photo), flags HD models and finally applies the folder's own model.
void parts_model_post_host(const u8 un_in[0x40], u32 model) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    // Always clear any stale WWE '13 native 3D model stamp before rebuilding this slot,
    // so a stock/N64 entrant reusing slot 0 after a WWE '13 entrant never inherits their 3D model.
    if (is_game_ptr(model)) {
        nm::ref<u32>(model + 0x268u) = 0u;
        nm::ref<u32>(model + 0x264u) = 0u;
    }
    u8 un[0x40];
    for (u32 i = 0; i < 0x40u; i++) un[i] = un_in[i];
    const s32 own_photo = static_cast<s32>(un[PHOTO_OFFSET]);
    s32 folder = folder_of_photo_native(own_photo);
    if (folder < 0) {
        folder = folder_of_model_slot_native(model);
    }
    // Only for records in the model slot table: tell the skeleton code the folder's size.
    {
        const u32 slot = (model - SIXA_800A8980) / 0x270u;
        if (model >= SIXA_800A8980 && slot < NM_SLOTS_CAP && model == SIXA_800A8980 + slot * 0x270u) {
            const s32 sz = (folder >= 0 ? folder_size_native(folder) : -1) + 1;
            native_skel_set_slot_size(static_cast<s32>(slot), sz);
        }
    }
    // Match overrides against the folder's base photo, then put the wrestler's own photo number back.
    if (folder >= 0) {
        u8 base_looks[0x40]{};
        folder_base_looks_host(folder, 0, base_looks);
        un[PHOTO_OFFSET] = base_looks[PHOTO_OFFSET];
    }
    const s32 built_in = parts_model_ovr_host(un, model);
    un[PHOTO_OFFSET] = static_cast<u8>(own_photo);
    // Folder has an HD model and the record carries the reversible skeleton mark: set the HD bit and
    // model number.
    s32 hd = folder_hd_of_photo_native(static_cast<s32>(un[PHOTO_OFFSET]));
    if (hd < 0 && folder >= 0) {
        const u32 w = g_share.folder_w_addr + static_cast<u32>(folder) * g_share.rtw_bytes;
        if ((nm::ref<u8>(w + RTW_FLAGS) & 8u) != 0u) {
            hd = static_cast<s32>(static_cast<u8>(nm::ref<u8>(w + RTW_HD)));
        }
    }
    if (hd >= 0 && nm::ref<u32>(model + SKEL_MAGIC_AT) == SKEL_MAGIC_WM &&
        (nm::ref<u32>(model + SKEL_WM_FLAGS) & SKEL_WM_REV) != 0u) {
        const u32 flags = nm::ref<u32>(model + SKEL_WM_FLAGS) & ~SKEL_WM_HD_MODEL;
        nm::ref<u32>(model + SKEL_WM_FLAGS) = flags | SKEL_WM_HD | (static_cast<u32>(hd) << SKEL_WM_HD_MODEL_AT);
    }
    if (folder >= 0) {
        parts_model_folder_host(folder, un, model, built_in);
    } else {
        // Clear any stale per-slot ROM override pack left by a previous folder entrant in this slot.
        (void)arcade_wrestler_model_native(lift_rdram, -1, 0, model);
    }
}

// Post-build hook run after the game builds a model record (RDRAM looks pointer variant).
void parts_model_post_native(u32 un, u32 model) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    u8 un_buf[0x40]{};
    for (u32 i = 0; i < 0x3Fu; i++) un_buf[i] = nm::ref<u8>(un + i);
    parts_model_post_host(un_buf, model);
}

// Host-colour variant of brc_fill_part_picture_entries.
void fill_part_picture_entries_host(u8 col_a, u8 col_b, u32 ent, u32 pic, u32 prt) {
    if (ent == 0u || pic == 0u) {
        return;
    }
    while (nm::ref<s8>(prt) != 0) {
        const s16 pval = nm::ref<s16>(pic);
        if (pval != 0) {
            nm::ref<s16>(ent) = pval;
            nm::view::PartByte23View(ent).b2() = col_a;
            nm::view::PartByte23View(ent).b3() = col_b;
        } else {
            nm::ref<s16>(ent) = 0;
        }
        prt += 1u;
        pic += 2u;
        ent += 4u;
    }
}

// Host-colour variant of hfs_set_descriptor_head_parts.
void set_descriptor_head_parts_host(u8 col_a, u8 col_b, u32 descriptor, u32 meshes, u32 palettes) {
    if (descriptor == 0u) {
        return;
    }
    if (meshes != 0u) {
        u32 m = meshes;
        for (u32 i = 0; i < 0x14u; i++) {
            const s16 mv = nm::ref<s16>(m);
            if (mv != 0) {
                const s32 idx = static_cast<s32>(nm::ref<s8>(nm::addr::descriptor_head_part_map + i));
                nm::ref<s16>(descriptor + static_cast<u32>(idx * 8)) = mv;
            }
            m += 2u;
        }
    }
    if (palettes != 0u) {
        u32 map = nm::addr::descriptor_head_part_map;
        u32 p = palettes;
        while (map < nm::addr::descriptor_head_part_map_end) {
            const s16 pv = nm::ref<s16>(p);
            if (pv != 0) {
                const s32 idx = static_cast<s32>(nm::ref<s8>(map));
                const u32 slot = descriptor + static_cast<u32>(idx * 8);
                nm::view::PartPicTripleView(slot).p2_s() = pv;
                nm::view::PartPicTripleView(slot).p1_s() = static_cast<s16>(static_cast<u16>(pv) + 1u);
                nm::ref<u8>(slot + 6u) = col_a;
                nm::ref<u8>(slot + 7u) = col_b;
            }
            map += 1u;
            p += 2u;
        }
    }
}

// Host-looks variant of tfs_set_descriptor_body_pictures.
void set_descriptor_body_pictures_host(u32 d, const u8 looks_buf[0x40], s32 variant, s32 kind) {
    const s8 k_idx = static_cast<s8>(nm::ref<u8>(nm::addr::body_picture_kind_map + static_cast<u32>(static_cast<s32>(static_cast<s16>(kind)))));
    const s8 head = static_cast<s8>(looks_buf[nm::field::Looks::head]);
    const s8 hair = static_cast<s8>(looks_buf[nm::field::Looks::hair]);
    s8 h_idx;
    s8 hr_idx;
    if (static_cast<s32>(static_cast<s16>(variant)) < 6) {
        h_idx = static_cast<s8>(nm::ref<u8>(nm::addr::body_picture_head_map + static_cast<u32>(static_cast<s32>(head))));
        hr_idx = static_cast<s8>(nm::ref<u8>(nm::addr::body_picture_hair_map + static_cast<u32>(static_cast<s32>(hair))));
    } else {
        h_idx = static_cast<s8>(nm::ref<u8>(nm::addr::body_picture_head_map_alt + static_cast<u32>(static_cast<s32>(head))));
        hr_idx = static_cast<s8>(nm::ref<u8>(nm::addr::body_picture_hair_map_alt + static_cast<u32>(static_cast<s32>(hair))));
    }
    const u32 tbl0 = nm::ref<u32>(nm::addr::body_picture_tables + static_cast<u32>(static_cast<s32>(k_idx) * 4));
    const u32 tbl1 = nm::ref<u32>(tbl0 + static_cast<u32>(static_cast<s32>(h_idx) * 4));
    const u32 pic_rec = nm::ref<u32>(tbl1 + static_cast<u32>(static_cast<s32>(hr_idx) * 4));

    nm::view::CostumeDescriptorView(d).part_slot_a8_u() = nm::view::PartPicTripleView(pic_rec).p0();
    nm::view::CostumeDescriptorView(d).mesh_slot_28() = nm::view::PartPicTripleView(pic_rec).p1();
    nm::view::CostumeDescriptorView(d).part_slot_a0() = nm::view::PartPicTripleView(pic_rec).p2();

    const u32 col_off = (nm::view::CostumeDescriptorView(d).skin_color() & 0x40u) ? 0x36u : 0x09u;
    const u32 part_list = nm::ref<u32>(nm::addr::body_part_picture_lists + static_cast<u32>(static_cast<s32>(static_cast<s16>(kind)) * 4));
    fill_part_picture_entries_host(
        looks_buf[col_off + 1u], looks_buf[col_off + 2u],
        d + 0x240u, part_list, nm::addr::descriptor_body_picture_parts);
}

// Host-looks variant of gta_set_descriptor_extra_meshes.
void set_descriptor_extra_meshes_host(u32 descriptor, s32 tattoo) {
    u32 part_at = nm::addr::descriptor_extra_mesh_parts;
    u32 dst = descriptor + 0x1E0u;
    u32 src = nm::ref<u32>(nm::addr::tattoo_mesh_lists + static_cast<u32>(tattoo * 4));
    if (dst != 0u && src != 0u && nm::ref<s8>(part_at) != 0) {
        do {
            nm::ref<s16>(dst) = nm::ref<s16>(src);
            part_at += 1u;
            src += 2u;
            dst += 4u;
        } while (nm::ref<s8>(part_at) != 0);
    }
}

// Host-colour variant of parts_param_colours.
void parts_param_colours_host(P<void> arg0, u8 col_1, u8 col_2, s32 arg2, s32 arg3) {
    const u32 p = static_cast<u32>(arg3) & 0xFFu;
    if (p == 0u || (p >= 0x48u && p != 0x80u)) return;
    const bool ready = g_shared.load(std::memory_order_acquire);
    const u32 kind_tab = (ready && is_game_ptr(g_share.parts_param_kind_addr))
        ? g_share.parts_param_kind_addr : nm::addr::parts_param_kind_stock;
    const u32 files_tab = (ready && is_game_ptr(g_share.parts_param_files_addr))
        ? g_share.parts_param_files_addr : nm::addr::parts_param_files_stock;

    // Resolve the kind's entry list, the body-type variant list and the part's file list.
    const u32 kind = nm::ref<u8>(kind_tab + p);
    const u32 kind4 = kind * 4u;
    const u32 t5 = nm::ref<u32>(nm::addr::part_colour_kind_entries + kind4);
    const u32 t4_base = nm::ref<u32>(nm::addr::part_colour_kind_variants + kind4);
    const u32 t4 = nm::ref<u32>(t4_base + (static_cast<u32>(arg2) & 0xFFu) * 4u);
    const s32 count = static_cast<s32>(static_cast<s8>(nm::ref<s8>(nm::addr::part_colour_kind_counts + kind)));
    const u32 t3 = nm::ref<u32>(files_tab + p * 4u);
    const nm::view::CostumeDescriptorView desc(arg0);

    // One pass per colour entry; the top four bits of the tag word pick the destination slot.
    for (s32 i = 0; static_cast<s8>(i) < count; i++) {
        const u32 off2 = static_cast<u32>(static_cast<s32>(static_cast<s8>(i)) * 2);
        const u16 v1_2 = nm::ref<u16>(t5 + off2);
        const s32 a2 = static_cast<s32>(static_cast<s16>(v1_2)) >> 12;
        nm::ref<u16>(desc.addr() + 0x25Au + static_cast<u32>(a2 * 2)) = v1_2;
        if ((desc.skin_color() & 0x80u) == 0u || a2 != 0) {
            const u32 slot = desc.addr() + static_cast<u32>((a2 + 0x19) * 8);
            const u16 f_b = nm::ref<u16>(t3 + off2);
            nm::ref<u16>(slot + 0u) = nm::ref<u16>(t4 + off2);
            nm::ref<u16>(slot + 4u) = f_b;
            nm::ref<u16>(slot + 2u) = static_cast<u16>(f_b + 1u);
            nm::ref<u8>(slot + 6u) = col_1;
            nm::ref<u8>(slot + 7u) = col_2;
        }
    }
}

// Export wrapper: bind RDRAM and run the post-build hook (looks, model).
void parts_model_post_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    parts_model_post_native(_arg<0, u32>(rdram, ctx), _arg<1, u32>(rdram, ctx));
}

}  // namespace

// Registers the share and post-build exports with the overlay system.
void arcade_parts_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_parts_model_post", parts_model_post_export);
}

namespace native {

void bind_parts_share(const unsigned int* ptrs) {
    parts_bind_impl(ptrs);
}

// func_8001AC44 replacement: unpacks the looks at src into the game's looks struct at dst.
void parts_unpack(s32 src_arg, P<void> dst_arg) {
    const u32 src = static_cast<u32>(src_arg);
    const u32 dst = static_cast<u32>(dst_arg.a);
    unpack_impl(src, dst, 0);
    // Sync Tier 2 mirrors (e.g. SceneActor::wanted_photo at +0x2EB when dst == actor + 0x2AF).
    nm::state::on_rdram_write_range(dst, 0x3Fu);
}

// Host-buffer variant of parts_unpack: unpacks the looks at src into a host 0x40-byte buffer.
void parts_unpack_host(s32 src, u8 dst[0x40]) {
    unpack_to_host(static_cast<u32>(src), dst, 0);
}

// Sets the colour-parameterised picture slots of a model for part parameter `arg3`: looks up the
// part's colour kind, then for each entry writes its tag word and (unless the model is locked for slot
// 0) the picture/palette file pair and the two colour bytes from arg1.
void parts_param_colours(P<void> arg0, s32 arg1, s32 arg2, s32 arg3) {
    const u32 p = static_cast<u32>(arg3) & 0xFFu;
    if (p == 0u || (p >= 0x48u && p != 0x80u)) return;
    parts_param_colours_host(
        arg0,
        nm::ref<u8>(static_cast<u32>(arg1)),
        nm::ref<u8>(static_cast<u32>(arg1 + 1)),
        arg2,
        arg3);
}

// Builds the 0x270-byte model/costume descriptor at arg1 from a host-side unpacked looks buffer:
// body and head meshes, lower and upper attire, outfit, accessories, boots, face, facial hair,
// mask, front hair and the clipping flags, then runs the post-build hook.
void parts_build_model_host(const u8 looks_buf[0x40], P<void> arg1) {
    // Scoped per-wrestler 16-bit part-table overrides (e.g. Ch64/Summerslam hair/hat/attire mesh hacks):
    // applied strictly for this wrestler's descriptor build and restored on scope exit so stock tables stay untouched.
    struct ScopedPartOverrides {
        std::vector<std::pair<u32, u16>> saved;
        ScopedPartOverrides(const u8 looks[0x40], P<void> desc_ptr) {
            std::vector<std::pair<uint32_t, uint16_t>> ovr;
            bool found = false;
            // 1. Authoritative slot-based lookup: works even when a mod wrestler has no custom photo.bin
            //    (or shares a stock photo index) across Select, VS, CAW, Entrance, and Match.
            if (desc_ptr.a >= SIXA_800A8980) {
                const u32 off = desc_ptr.a - SIXA_800A8980;
                if ((off % 0x270u) == 0u) {
                    const u32 slot = off / 0x270u;
                    if (slot < NM_SLOTS_CAP) {
                        const s16 wid = nm::ref<s16>(nm::addr::model_slot_superstars + slot * 2u);
                        if (wid > 0) {
                            found = arcade_wrestlers_part_overrides_for_id(static_cast<int>(wid & 0x0FFF), ovr);
                        }
                    }
                }
            }
            // 2. Fallback by unique folder photo index (covers scratch/stock descriptor builds outside model slots).
            if (!found && g_shared.load(std::memory_order_acquire)) {
                const s32 seat = folder_of_photo_native(static_cast<s32>(looks[PHOTO_OFFSET]));
                if (seat >= 0) {
                    const s32 folder = static_cast<s32>(nm::ref<s32>(g_share.seat_folder_addr + 4u * static_cast<u32>(seat)));
                    if (folder >= 0) {
                        found = arcade_wrestlers_part_overrides_for_folder(folder, ovr);
                    }
                }
            }
            if (!found || ovr.empty()) return;
            saved.reserve(ovr.size());
            for (const auto& [addr, val] : ovr) {
                if (addr >= 0x80040000u && addr <= 0x8005FFFEu && (addr & 1u) == 0u) {
                    saved.emplace_back(addr, static_cast<u16>(nm::ref<u16>(addr)));
                    nm::ref<u16>(addr) = val;
                }
            }
        }
        ~ScopedPartOverrides() {
            for (auto it = saved.rbegin(); it != saved.rend(); ++it) {
                nm::ref<u16>(it->first) = it->second;
            }
        }
    } scoped_part_ovr(looks_buf, arg1);

    u16 lower_kind = 0;
    u16 upper_kind = 0;
    const nm::view::CostumeDescriptorView desc(arg1);
    auto looks_b = [&](int off) -> u8 { return looks_buf[off]; };
    auto looks_s = [&](int off) -> s8 { return static_cast<s8>(looks_buf[off]); };

    // Use the mod's extended part tables when shared, otherwise the game's stock ones.
    const bool ready = g_shared.load(std::memory_order_acquire);
    auto tab = [&](u32 shared_addr, u32 stock_addr) -> u32 {
        return (ready && is_game_ptr(shared_addr)) ? shared_addr : stock_addr;
    };
    const u32 lower_fem_tab  = tab(g_share.parts_lower_fem_addr,  nm::addr::parts_lower_fem_stock);
    const u32 face_tex_tab   = tab(g_share.parts_face_tex_addr,   nm::addr::parts_face_tex_stock);
    const u32 lower_kind_tab = tab(g_share.parts_lower_kind_addr, nm::addr::parts_lower_kind_stock);
    const u32 lower_desc_tab = tab(g_share.parts_lower_desc_addr, nm::addr::parts_lower_desc_stock);
    const u32 upper_kind_tab = tab(g_share.parts_upper_kind_addr, nm::addr::parts_upper_kind_stock);
    const u32 upper_desc_tab = tab(g_share.parts_upper_desc_addr, nm::addr::parts_upper_desc_stock);
    const u32 fh_tex_tab     = tab(g_share.parts_fh_tex_addr,     nm::addr::parts_fh_tex_stock);
    const u32 face_b1_tab    = tab(g_share.parts_face_b1_addr,    nm::addr::parts_face_b1_stock);
    const u32 fh_b_tab       = tab(g_share.parts_fh_b_addr,       nm::addr::parts_fh_b_stock);
    const u32 mask_desc_tab  = tab(g_share.parts_mask_desc_addr,  nm::addr::parts_mask_desc_stock);
    const u32 mask_b_tab     = tab(g_share.parts_mask_b_addr,     nm::addr::parts_mask_b_stock);
    const u32 face_b2_tab    = tab(g_share.parts_face_b2_addr,    nm::addr::parts_face_b2_stock);
    const u32 face_tv_tab    = tab(g_share.parts_face_tv_addr,    nm::addr::parts_face_tv_stock);

    s32 outfit_body_pic;
    s32 body_type;
    s32 neck_mesh_id;
    s32 jaw_mesh_id;
    s32 outfit_id;
    s32 lower_id;
    s32 head_mesh_desc;
    s32 body_mesh_desc;
    s32 raw_outfit_id;
    s32 body_type_idx;
    s32 lower_idx;
    s32 lower_word_off;
    s32 upper_idx;
    s32 upper_word_off;
    s32 outfit_word_off;
    s32 raw_upper_id;
    s32 raw_lower_id;
    s32 body_type_byte;
    s32 outfit_idx;
    s32 body_word_off;
    s32 outfit_body_idx;
    s32 body_idx;
    s32 clamped_upper_id;
    s32 clamped_outfit_id;
    s32 lower_id_s16;
    s32 upper_id;
    s32 body_type_hi;
    s32 outfit_id_hi;
    s32 is_male_body;
    s32 male_check_hi;
    s32 outfit_xor_1c;
    s32 fh_tex_offset;
    s32 fh_face_id;
    s32 mask_face_id;
    s32 front_hair_id;
    s32 mask_blend_adj;
    s32 front_hair_color;
    s32 fh_hair_color;
    s32 fh_id;
    s32 mask_id_s8;
    u32 clear_idx;
    s32 body_pic_id;
    s32 lower_kind_val;
    s32 upper_kind_val;
    u32 hair_color_idx;
    u32 skin_color_idx;
    s32 elbow_l_id;
    s32 elbow_r_id;
    s32 boots_id;
    s32 boots_mesh_kind;
    s32 mask_id;
    s32 attire_clip_flags;
    s32 hair_style_id;
    s32 face_id;
    s32 gloves_id;
    s32 wrist_l_id;
    s32 wrist_r_id;
    s32 extra_part_id;
    s32 tattoo_id;
    u32 saved_area_flag;
    u32 model_flags;

    // Clear the descriptor (keeping the area-change flag bit) and set the two clamped colour
    // indices.
    if (nm::model_build_area_change() != 0) {
        saved_area_flag = desc.skin_color() & 0x20u;
    } else {
        saved_area_flag = 0u;
    }
    native::mem_zero_bytes((s32)arg1, 0x270);
    desc.skin_color() = static_cast<u8>(saved_area_flag);
    hair_color_idx = looks_b(nm::field::Looks::skin);
    desc.hair_color() = static_cast<u8>(hair_color_idx);
    if (hair_color_idx >= 8U) {
        desc.hair_color() = 0U;
    }
    skin_color_idx = looks_b(nm::field::Looks::hair_colour);
    desc.facial_color() = static_cast<u8>(skin_color_idx);
    if (skin_color_idx >= 8U) {
        desc.facial_color() = 0U;
    }
    for (clear_idx = 0; clear_idx < 3U; clear_idx++) {
        desc.at<s16>(0x25A + static_cast<int>(clear_idx) * 2) = 0;
    }
    // Clamp the lower and upper attire ids; female body types with no upper attire get a default top
    // unless the lower attire covers it.
    raw_lower_id = static_cast<s32>(looks_b(nm::field::Looks::ring_attire));
    lower_id = (static_cast<u32>(raw_lower_id) < 0x84u) ? raw_lower_id : 0;
    raw_upper_id = static_cast<s32>(looks_b(nm::field::Looks::upper_body));
    body_type = static_cast<s32>(static_cast<s16>(nm::ref<s16>(nm::addr::looks_body_type_entries + static_cast<u32>(static_cast<s32>(looks_s(nm::field::Looks::body_type)) * 2))));
    clamped_upper_id = (static_cast<u32>(raw_upper_id) < 0x7Du || static_cast<u32>(raw_upper_id) == 0x80u) ? raw_upper_id : 0;
    upper_id = clamped_upper_id;
    if (((body_type >= 6) & ((clamped_upper_id << 0x10) == 0)) && ((lower_id_s16 = (s32)(s16)lower_id, ((lower_id_s16 < 0x46) != 0)) || (nm::ref<u8>(lower_fem_tab + static_cast<u32>(lower_id_s16)) == 0u))) {
        upper_id = 0x4E;
    }
    // Outfit id and its hat flags.
    raw_outfit_id = static_cast<s32>(looks_s(nm::field::Looks::entrance_attire));
    clamped_outfit_id = raw_outfit_id & -((u32)raw_outfit_id < 0x20U);
    outfit_id = (s32)(s16)clamped_outfit_id;
    if (nm::ref<u8>(nm::addr::outfit_hat_disable_flags + static_cast<u32>(outfit_id)) != 0u) {
        desc.skin_color() |= 0x40u;
    }
    if ((nm::ref<u8>(nm::addr::outfit_hat_remove_flags + static_cast<u32>(outfit_id)) != 0u) && (nm::hats_off() != 0)) {
        desc.skin_color() |= 0x80u;
    }
    // Hair style pictures, then the head and body meshes for this body type.
    hair_style_id = static_cast<s32>(looks_b(nm::field::Looks::hair));
    if (hair_style_id < 0x20U) {
        fill_part_picture_entries_host(
            looks_b(nm::field::Looks::hair + 1),
            looks_b(nm::field::Looks::hair + 2),
            arg1.a + 0x218u,
            nm::ref<u32>(nm::addr::slot_flag_record_ptrs + static_cast<u32>((s32)(hair_style_id << 0x18) >> 0x16)),
            nm::addr::descriptor_accessory_part_map);
    }
    body_type_idx = (s32)(s16)body_type;
    head_mesh_desc = nm::ref<s32>(nm::addr::body_type_head_mesh_descs + static_cast<u32>(body_type_idx * 4));
    const s32 body_mesh_idx = static_cast<s32>(static_cast<s16>(nm::ref<s16>(nm::addr::body_type_mesh_index_table + static_cast<u32>(static_cast<s32>(looks_s(nm::field::Looks::body_type)) * 2))));
    body_mesh_desc = nm::ref<s32>(nm::addr::body_type_body_mesh_descs + static_cast<u32>(body_mesh_idx * 4));
    set_descriptor_head_parts_host(
        looks_b(1), looks_b(2),
        arg1.a, static_cast<u32>(head_mesh_desc), static_cast<u32>(body_mesh_desc));
    // Fixed mesh slots; neck and jaw meshes differ between the male (below 6) and female body types.
    desc.at<s16>(0x20) = 0x14FF;
    desc.mesh_slot_22() = 0x1F6A;
    if (body_type_idx < 6) {
        neck_mesh_id = 0x1F6B;
    } else {
        neck_mesh_id = 0x1F6D;
    }
    desc.mesh_slot_24() = static_cast<s16>(neck_mesh_id);
    if ((s32)(s16)body_type < 6) {
        desc.mesh_slot_2c() = 0x1F6B;
        jaw_mesh_id = 0x1F6C;
    } else {
        desc.mesh_slot_2c() = 0x1F6D;
        jaw_mesh_id = 0x1F6E;
    }
    desc.mesh_slot_2a() = static_cast<s16>(jaw_mesh_id);
    // Body pictures: a special body picture set when one is selected and allowed, otherwise the
    // standard skin pictures for this body type.
    body_pic_id = static_cast<s32>(looks_b(nm::field::Looks::hat));
    body_type_hi = body_type << 0x10;
    if (((u32)(body_pic_id - 1) < 9U) && ((desc.skin_color() & 0x40u) != 0u)) {
        set_descriptor_body_pictures_host(arg1.a, looks_buf, (s32)(s16)body_type, (s32)(s16)((s32)(s8)body_pic_id - 1));
    } else {
        const u32 head_off = static_cast<u32>(static_cast<s32>(looks_s(nm::field::Looks::head)) * 4);
        const u32 hair_off = static_cast<u32>(static_cast<s32>(looks_s(nm::field::Looks::hair)) * 4);
        if ((body_type_hi >> 0x10) < 6) {
            const u32 pair_ptr = nm::ref<u32>(hair_off + nm::ref<u32>(nm::addr::part_mesh_slot_28_table + head_off));
            desc.mesh_slot_28() = nm::ref<u16>(pair_ptr);
            desc.part_slot_a0() = nm::ref<u16>(pair_ptr + 2u);
        } else {
            const u32 pair_ptr = nm::ref<u32>(hair_off + nm::ref<u32>(nm::addr::part_mesh_slot_a0_table + head_off) - 0x58u);
            desc.mesh_slot_28() = nm::ref<u16>(pair_ptr);
            desc.part_slot_a0() = nm::ref<u16>(pair_ptr + 2u);
        }
        desc.part_slot_a8() = 0;
        desc.part_slot_ac() = 0;
        desc.part_slot_aa() = 0;
    }
    // Face texture and palette files.
    face_id = static_cast<s32>(looks_b(nm::field::Looks::face));
    if (face_ok(static_cast<u32>(face_id), 0x7Fu)) {
        desc.part_slot_a2() = static_cast<s16>(static_cast<u16>(nm::ref<u16>(face_tex_tab + static_cast<u32>(face_id) * 2u)) + 1u);
        desc.part_slot_a4() = nm::ref<u16>(face_tex_tab + static_cast<u32>(looks_b(nm::field::Looks::face)) * 2u);
    }
    // Lower attire: meshes, pictures and colours.
    lower_idx = (s32)(s16)lower_id;
    lower_kind_val = static_cast<s32>(static_cast<u8>(nm::ref<u8>(lower_kind_tab + static_cast<u32>(lower_idx))));
    lower_kind = (u16)lower_kind_val;
    body_idx = (s32)(s16)body_type;
    body_word_off = body_idx * 4;
    native::chs_set_descriptor_meshes(
        (s32)arg1,
        P<s16>(nm::ref<s32>(static_cast<u32>(body_word_off) + nm::ref<u32>(nm::addr::part_lower_mesh_table + static_cast<u32>(lower_kind_val * 4)))),
        nm::addr::parts_lower_body_mesh_ptrs);
    lower_word_off = lower_idx * 4;
    const u32 lower_desc = nm::ref<u32>(lower_desc_tab + static_cast<u32>(lower_word_off));
    if (is_game_ptr(lower_desc)) {
        fill_part_picture_entries_host(
            looks_b(nm::field::Looks::ring_attire + 1),
            looks_b(nm::field::Looks::ring_attire + 2),
            arg1.a + 0xE0u,
            lower_desc,
            nm::addr::descriptor_face_part_map);
        body_type_byte = body_type & 0xFF;
        parts_param_colours_host(
            arg1,
            looks_b(nm::field::Looks::ring_attire_colour_1),
            looks_b(nm::field::Looks::ring_attire_colour_1 + 1),
            body_type_byte,
            static_cast<s32>(static_cast<u8>(nm::ref<u8>(lower_desc + 0x23u))));
    } else {
        body_type_byte = body_type & 0xFF;
    }
    // Upper attire (suppressed by outfit 0xC): meshes, pictures and colours.
    upper_idx = (s32)(s16)(upper_id & -(outfit_id != 0xC));
    upper_kind_val = static_cast<s32>(static_cast<u8>(nm::ref<u8>(upper_kind_tab + static_cast<u32>(upper_idx))));
    upper_kind = (u16)upper_kind_val;
    if (upper_idx != 0) {
        native::chs_set_descriptor_meshes(
            (s32)arg1,
            P<s16>(nm::ref<s32>(static_cast<u32>(body_word_off) + nm::ref<u32>(nm::addr::part_upper_mesh_table + static_cast<u32>(upper_kind_val * 4)))),
            nm::addr::parts_upper_body_mesh_ptrs);
        upper_word_off = upper_idx * 4;
        const u32 upper_desc = nm::ref<u32>(upper_desc_tab + static_cast<u32>(upper_word_off));
        if (is_game_ptr(upper_desc)) {
            fill_part_picture_entries_host(
                looks_b(nm::field::Looks::upper_body + 1),
                looks_b(nm::field::Looks::upper_body + 2),
                arg1.a + 0x124u,
                upper_desc,
                nm::addr::descriptor_torso_part_map);
            parts_param_colours_host(
                arg1,
                looks_b(nm::field::Looks::upper_body_colour_1),
                looks_b(nm::field::Looks::upper_body_colour_1 + 1),
                body_type_byte,
                static_cast<s32>(static_cast<u8>(nm::ref<u8>(upper_desc + 0x17u))));
        }
    }
    // Looks byte 0x1E part (ids 1..7): meshes and pictures; id 7 sets descriptor flag 8.
    gloves_id = static_cast<s32>(looks_b(nm::field::Looks::gloves));
    if ((u32)(gloves_id - 1) < 7U) {
        const u32 body_mesh_kind_off = static_cast<u32>(static_cast<s32>(static_cast<s8>(nm::ref<s8>(nm::addr::part_body_mesh_kind_table + static_cast<u32>(body_idx)))) * 4);
        const u32 body_mesh_ptr = nm::ref<u32>(nm::addr::part_body_mesh_ptr_table + static_cast<u32>((s32)(gloves_id << 0x18) >> 0x16));
        native::chs_set_descriptor_meshes((s32)arg1, P<s16>(nm::ref<s32>(body_mesh_kind_off + body_mesh_ptr)), nm::addr::parts_body_mesh_ptrs);
        fill_part_picture_entries_host(
            looks_b(nm::field::Looks::gloves + 1),
            looks_b(nm::field::Looks::gloves + 2),
            arg1.a + 0x194u,
            nm::ref<u32>(nm::addr::part_body_picture_table + static_cast<u32>(static_cast<s32>(looks_s(nm::field::Looks::gloves)) * 4)),
            nm::addr::descriptor_extra_part_map);
        outfit_id_hi = clamped_outfit_id << 0x10;
        if (looks_s(nm::field::Looks::gloves) == 7) {
            desc.skin_color() |= 8u;
            outfit_id_hi = clamped_outfit_id << 0x10;
        }
    } else {
        outfit_id_hi = clamped_outfit_id << 0x10;
    }
    // Full outfit: meshes, pictures, colours and, for some outfits, a body picture set or a hair
    // texture fix-up.
    outfit_idx = outfit_id_hi >> 0x10;
    if (outfit_idx != 0) {
        outfit_body_idx = (s32)(s16)body_type;
        const s32 outfit_mesh_idx = static_cast<s32>(static_cast<s16>(nm::ref<s16>(nm::addr::part_outfit_body_mesh_b + static_cast<u32>(outfit_idx * 2))));
        const u32 outfit_mesh_ptr = nm::ref<u32>(nm::addr::part_outfit_body_mesh_a + static_cast<u32>(outfit_mesh_idx * 4));
        native::chs_set_descriptor_meshes((s32)arg1, P<s16>(nm::ref<s32>(static_cast<u32>(outfit_body_idx * 4) + outfit_mesh_ptr)), nm::addr::descriptor_body_mesh_table);
        outfit_word_off = outfit_idx * 4;
        const u32 outfit_desc = nm::ref<u32>(nm::addr::descriptor_body_colour_table + static_cast<u32>(outfit_word_off));
        fill_part_picture_entries_host(
            looks_b(nm::field::Looks::entrance_attire + 1),
            looks_b(nm::field::Looks::entrance_attire + 2),
            arg1.a + 0x150u,
            outfit_desc,
            nm::addr::descriptor_body_mesh_table);
        parts_param_colours_host(
            arg1,
            looks_b(nm::field::Looks::entrance_attire_colour_1),
            looks_b(nm::field::Looks::entrance_attire_colour_1 + 1),
            body_type & 0xFF,
            static_cast<s32>(static_cast<u8>(nm::ref<u8>(outfit_desc + 0x23u))));
        outfit_body_pic = static_cast<s32>(static_cast<s16>(nm::ref<s16>(outfit_desc + 0x22u)));
        outfit_xor_1c = outfit_idx ^ 0x1C;
        if (outfit_body_pic >= 0x48) {
            set_descriptor_body_pictures_host(arg1.a, looks_buf, outfit_body_idx, (s32)(s16)(outfit_body_pic - 0x41));
            outfit_xor_1c = outfit_idx ^ 0x1C;
        }
        is_male_body = outfit_body_idx < 6;
        if ((((outfit_xor_1c == 0) | (outfit_idx == 0x1E)) != 0) || (is_male_body = outfit_body_idx < 6, (outfit_idx == 0x1F))) {
            const u32 head_off = static_cast<u32>(static_cast<s32>(looks_s(nm::field::Looks::head)) * 4);
            const u32 hair_tex_addr = (is_male_body != 0)
                ? nm::ref<u32>(nm::addr::part_mesh_slot_28_table + head_off)
                : nm::ref<u32>(nm::addr::part_mesh_slot_a0_table + head_off);
            const u32 hair_tex_pair = nm::ref<u32>(hair_tex_addr);
            desc.part_slot_a0() = nm::ref<u16>(hair_tex_pair + 2u);
        }
    }
    // Optional picture-only parts at looks bytes 0x21, 0x24, 0x33, 0x27, 0x2A and 0x2D.
    wrist_l_id = static_cast<s32>(looks_b(nm::field::Looks::left_elbow));
    if ((u32)(wrist_l_id - 1) < 7U) {
        fill_part_picture_entries_host(
            looks_b(nm::field::Looks::left_elbow + 1),
            looks_b(nm::field::Looks::left_elbow + 2),
            arg1.a + 0x1ACu,
            nm::ref<u32>(nm::addr::part_picture_table_lower + static_cast<u32>((s32)(wrist_l_id << 0x18) >> 0x16)),
            nm::addr::descriptor_arm_part_map_a);
    }
    wrist_r_id = static_cast<s32>(looks_b(nm::field::Looks::right_elbow));
    if ((u32)(wrist_r_id - 1) < 7U) {
        fill_part_picture_entries_host(
            looks_b(nm::field::Looks::right_elbow + 1),
            looks_b(nm::field::Looks::right_elbow + 2),
            arg1.a + 0x1B4u,
            nm::ref<u32>(nm::addr::part_picture_table_lower + static_cast<u32>((s32)(wrist_r_id << 0x18) >> 0x16)),
            nm::addr::descriptor_arm_part_map_b);
    }
    extra_part_id = static_cast<s32>(looks_b(nm::field::Looks::tattoo));
    if (((u32)(extra_part_id - 1) < 0x1DU) && (nm::ref<s32>(nm::addr::tattoo_mesh_lists + static_cast<u32>((s32)(extra_part_id << 0x18) >> 0x16)) != 0)) {
        set_descriptor_extra_meshes_host(arg1.a, static_cast<s32>(looks_s(nm::field::Looks::tattoo)));
    }
    tattoo_id = static_cast<s32>(looks_b(nm::field::Looks::wrist));
    if ((u32)(tattoo_id - 1) < 7U) {
        fill_part_picture_entries_host(
            looks_b(nm::field::Looks::wrist + 1),
            looks_b(nm::field::Looks::wrist + 2),
            arg1.a + 0x1DCu,
            nm::ref<u32>(nm::addr::part_attire_picture_table + static_cast<u32>((s32)(tattoo_id << 0x18) >> 0x16)),
            nm::addr::descriptor_layer_part_map);
    }
    elbow_l_id = static_cast<s32>(looks_b(nm::field::Looks::left_knee));
    if ((u32)(elbow_l_id - 1) < 0xFU) {
        fill_part_picture_entries_host(
            looks_b(nm::field::Looks::left_knee + 1),
            looks_b(nm::field::Looks::left_knee + 2),
            arg1.a + 0x1BCu,
            nm::ref<u32>(nm::addr::part_picture_table_upper + static_cast<u32>((s32)(elbow_l_id << 0x18) >> 0x16)),
            nm::addr::descriptor_leg_part_map_a);
    }
    elbow_r_id = static_cast<s32>(looks_b(nm::field::Looks::right_knee));
    if ((u32)(elbow_r_id - 1) < 0xFU) {
        fill_part_picture_entries_host(
            looks_b(nm::field::Looks::right_knee + 1),
            looks_b(nm::field::Looks::right_knee + 2),
            arg1.a + 0x1C4u,
            nm::ref<u32>(nm::addr::part_picture_table_upper + static_cast<u32>((s32)(elbow_r_id << 0x18) >> 0x16)),
            nm::addr::descriptor_leg_part_map_b);
    }
    // Boots: meshes (when the style has any) and pictures.
    boots_id = static_cast<s32>(looks_b(nm::field::Looks::boots));
    if (boots_id < 0x40U) {
        boots_mesh_kind = static_cast<s32>(static_cast<u8>(nm::ref<u8>(nm::addr::part_boots_style_table + static_cast<u32>((s32)(s8)boots_id))));
        if (boots_mesh_kind != 0) {
            const u32 boots_mesh_kind_off = static_cast<u32>(static_cast<s32>(static_cast<s8>(nm::ref<s8>(nm::addr::part_boots_mesh_kind_table + static_cast<u32>((s32)(s16)body_type)))) * 4);
            const u32 boots_mesh_ptr = nm::ref<u32>(nm::addr::part_boots_mesh_ptr_table + static_cast<u32>(boots_mesh_kind * 4));
            native::chs_set_descriptor_meshes((s32)arg1, P<s16>(nm::ref<s32>(boots_mesh_kind_off + boots_mesh_ptr)), nm::addr::parts_boots_mesh_ptrs);
        }
        fill_part_picture_entries_host(
            looks_b(nm::field::Looks::boots + 1),
            looks_b(nm::field::Looks::boots + 2),
            arg1.a + 0x1CCu,
            nm::ref<u32>(nm::addr::part_boots_picture_table + static_cast<u32>(static_cast<s32>(looks_s(nm::field::Looks::boots)) * 4)),
            nm::addr::descriptor_foot_part_map);
    }
    // Facial hair: texture and palette by hair colour, plus a tint offset between face and facial
    // hair.
    if ((u32)(looks_b(nm::field::Looks::facial_hair) - 1u) >= 0x21U) {
        desc.face_tex() = 0;
    } else {
        fh_hair_color = static_cast<s8>(static_cast<u8>(desc.hair_color()));
        if (fh_hair_color < 4) {
            fh_tex_offset = 1;
        } else {
            fh_tex_offset = (-(fh_hair_color >= 6) & 3) | 2;
        }
        const u32 fh_off = static_cast<u32>(static_cast<s32>(looks_s(nm::field::Looks::facial_hair)) * 2);
        const u16 fh_tex = nm::ref<u16>(fh_tex_tab + fh_off);
        desc.face_tex() = static_cast<s16>(fh_tex);
        desc.face_pal() = static_cast<s16>(fh_tex + fh_tex_offset);
        fh_face_id = static_cast<s32>(looks_b(nm::field::Looks::face));
        if (face_ok(static_cast<u32>(fh_face_id), 0x76u)) {
            fh_id = looks_s(nm::field::Looks::facial_hair);
            if (fh_id < 0x22) {
                desc.face_tint() = static_cast<s8>(
                    static_cast<u8>(nm::ref<u8>(face_b1_tab + static_cast<u32>(fh_face_id))) -
                    static_cast<u8>(nm::ref<u8>(fh_b_tab + static_cast<u32>(fh_id))));
            }
        }
    }
    // Mask: pictures and a tint offset against the face.
    mask_id = static_cast<s32>(looks_b(nm::field::Looks::mask));
    if ((u32)(mask_id - 1) < 0x21U) {
        fill_part_picture_entries_host(
            looks_b(nm::field::Looks::mask + 1),
            looks_b(nm::field::Looks::mask + 2),
            arg1.a + 0x22Cu,
            nm::ref<u32>(mask_desc_tab + static_cast<u32>((s32)(mask_id << 0x18) >> 0x16)),
            nm::addr::part_picture_table_face);
        mask_face_id = static_cast<s32>(looks_b(nm::field::Looks::face));
        if (face_ok(static_cast<u32>(mask_face_id), 0x76u)) {
            mask_id_s8 = looks_s(nm::field::Looks::mask);
            if (mask_id_s8 < 0x22) {
                mask_blend_adj = static_cast<s8>(nm::ref<s8>(mask_b_tab + static_cast<u32>(mask_id_s8)));
                if (mask_blend_adj >= 0) {
                    desc.mask_tint() = static_cast<s8>(
                        static_cast<u8>(nm::ref<u8>(face_b2_tab + static_cast<u32>(mask_face_id))) - mask_blend_adj);
                }
            }
        }
    }
    // Front hair texture and palette, when the index is valid for this hair style.
    front_hair_id = static_cast<s32>(looks_s(nm::field::Looks::front_hair));
    male_check_hi = body_type << 0x10;
    if (front_hair_id >= 0) {
        const s32 max_front_hair = native::wh_slot_record_flag_40(static_cast<s32>(looks_s(nm::field::Looks::hair)));
        male_check_hi = body_type << 0x10;
        if (front_hair_id < max_front_hair) {
            front_hair_color = static_cast<s8>(static_cast<u8>(desc.facial_color()));
            desc.head_tex() = nm::ref<u16>(nm::addr::part_head_tex_table + static_cast<u32>(static_cast<s32>(looks_s(nm::field::Looks::front_hair)) * 2));
            desc.head_pal() = nm::ref<u16>(nm::addr::part_head_pal_table + static_cast<u32>(front_hair_color * 2));
            male_check_hi = body_type << 0x10;
        }
    }
    // Male body flag, TV-screen face picture for venue mode 3, and the attire clipping flags.
    if ((male_check_hi >> 0x10) < 6) {
        model_flags = desc.skin_color() | 0x10u;
    } else {
        model_flags = desc.skin_color() & 0xEFu;
    }
    desc.skin_color() = static_cast<u8>(model_flags);
    if (nm::venue_mode() != 3) {
        desc.at<u16>(0x258) = 0U;
    } else {
        desc.at<u16>(0x258) = nm::ref<u16>(face_tv_tab + static_cast<u32>(looks_b(nm::field::Looks::face)) * 2u);
    }
    const u32 upper_clip_idx = nm::ref<u8>(nm::addr::part_upper_clip_index_table + static_cast<u32>(static_cast<u16>(upper_kind)));
    const u32 lower_clip_idx = nm::ref<u8>(nm::addr::part_attire_clip_flags_table + static_cast<u32>(static_cast<u16>(lower_kind)));
    attire_clip_flags = static_cast<s32>(static_cast<u8>(nm::ref<u8>(nm::addr::parts_attire_clip_table + upper_clip_idx * 6u + lower_clip_idx)));
    desc.layer_order() = static_cast<u8>(attire_clip_flags);
    if (nm::ref<u8>(nm::addr::part_outfit_clip_flags_table + static_cast<u32>((s32)(s16)clamped_outfit_id)) != 0u) {
        desc.layer_order() = static_cast<u8>(attire_clip_flags | 0x80);
    }
    // Finally let the post-build hook apply folder and override models.
    if (ready) {
        parts_model_post_host(looks_buf, static_cast<u32>(arg1));
    }
}

// Builds the 0x270-byte model/costume descriptor at arg1 from the unpacked looks at arg0.
void parts_build_model(s32 arg0, P<void> arg1) {
    u8 looks_buf[0x40]{};
    const u32 base = static_cast<u32>(arg0);
    for (u32 i = 0; i < 0x3Fu; i++) looks_buf[i] = nm::ref<u8>(base + i);
    parts_build_model_host(looks_buf, arg1);
}

}  // namespace native
