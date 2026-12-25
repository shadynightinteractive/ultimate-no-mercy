// Native C++ bootstrap for nomercy_arcade data tables and shared state.
// Replaces the boot-time MIPS arcade_on_share_cb callback so zero MIPS instructions
// are linked, JIT-compiled, or executed.
//
// Zero ROM data is embedded here: every table offset points into the player's own
// firstrun-built data section loaded into RDRAM by librecomp, and all folder/stock
// tables are populated directly from arcade_wrestlers.cpp.

#include "native_mod_bootstrap.h"
#include "native_logic_settings.h"
#include "native_roster.h"
#include "nm_globals.h"

#include "librecomp/mods.hpp"

#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <variant>
#include <vector>

// Native wrappers in arcade_wrestlers.cpp (zero MIPS trampolines).
int32_t arcade_wrestler_count_native();
size_t arcade_wrestler_get_native(int32_t i, uint8_t* dst, size_t cap);
int32_t arcade_wrestler_find_native(uint32_t id);
void arcade_seat_note_native(int32_t kind, int32_t seat, int32_t folder, int32_t other);
int32_t arcade_stock_count_native();
void arcade_stock_get_native(uint8_t* rdram, int32_t i, uint32_t dst_in);
int32_t arcade_stock_slots_native(uint8_t* rdram, int32_t i, uint32_t dst_in);
void arcade_stock_note_native(int32_t i, int32_t what, int32_t c, int32_t a, uint32_t b);
int32_t arcade_wrestler_theme_count_native();
void arcade_wrestler_theme_get_native(uint8_t* rdram, int32_t i, uint32_t dst_in);
int32_t arcade_wrestler_video_count_native();
void arcade_wrestler_video_get_native(uint8_t* rdram, int32_t i, uint32_t dst_in);

namespace native {
namespace {

struct ShareEntry {
    enum Kind : uint8_t { Off, Val, Cfg };
    Kind kind;
    uint32_t value;
    const char* cfg_key;
};

constexpr ShareEntry SOff(uint32_t off) { return { ShareEntry::Off, off, nullptr }; }
constexpr ShareEntry SVal(uint32_t val) { return { ShareEntry::Val, val, nullptr }; }
constexpr ShareEntry SCfg(const char* key, uint32_t def) { return { ShareEntry::Cfg, def, key }; }

uint32_t arcade_config_u32(const char* key, uint32_t fallback) {
    const recomp::config::ConfigValueVariant v = recomp::mods::get_mod_config_value("nomercy_arcade", key);
    if (const auto* u = std::get_if<uint32_t>(&v)) return *u;
    if (const auto* d = std::get_if<double>(&v)) return static_cast<uint32_t>(static_cast<int32_t>(*d));
    if (const auto* b = std::get_if<bool>(&v)) return *b ? 1u : 0u;
    return fallback;
}

template <size_t N>
void resolve_and_bind(uint32_t base, const ShareEntry (&spec)[N], void (*binder)(const unsigned int*)) {
    unsigned int resolved[N];
    for (size_t i = 0; i < N; i++) {
        switch (spec[i].kind) {
            case ShareEntry::Off: resolved[i] = base + spec[i].value; break;
            case ShareEntry::Val: resolved[i] = spec[i].value; break;
            case ShareEntry::Cfg: resolved[i] = arcade_config_u32(spec[i].cfg_key, spec[i].value); break;
        }
    }
    binder(resolved);
}

// ---- Boot-time data initializers (replacing media_share / roster_share init loops) ----

constexpr uint32_t OFF_TV_CARRIER         = 0x017F68u;
constexpr uint32_t OFF_EXT_WRESTLERS      = 0x0280DCu;
constexpr uint32_t OFF_EXT_LATE           = 0x02813Cu;
constexpr uint32_t OFF_FOLDER_VIDEOS_READ = 0x0A98D4u;
constexpr uint32_t OFF_FOLDER_THEMES_READ = 0x0A98DCu;
constexpr uint32_t OFF_STOCK_N            = 0x0A98F8u;
constexpr uint32_t OFF_STOCK_TWIN         = 0x0A98FCu;
constexpr uint32_t OFF_STOCK_BIG          = 0x0A9908u;
constexpr uint32_t OFF_FOLDER_VIDEOS      = 0x0E7F70u;
constexpr uint32_t OFF_FOLDER_THEMES      = 0x0E83B8u;
constexpr uint32_t OFF_TV_LIST            = 0x0EBCB0u;
constexpr uint32_t OFF_STAGING            = 0x0F6E70u;
constexpr uint32_t OFF_FOLDER_W           = 0x0F6FC0u;
constexpr uint32_t OFF_FOLDER_N           = 0x13F674u;
constexpr uint32_t OFF_SEAT_FOLDER        = 0x13F678u;
constexpr uint32_t OFF_STOCK_W            = 0x142138u;
constexpr uint32_t OFF_STOCK_EXE_I        = 0x154CDCu;
constexpr uint32_t OFF_STOCK_PHOTO_NO     = 0x154D5Bu;
constexpr uint32_t OFF_EXT_BUILTIN_IDS    = 0x154FDCu;
constexpr uint32_t OFF_EXT_REP            = 0x169660u;
constexpr uint32_t OFF_SEAT_USED          = 0x16968Cu;
constexpr uint32_t OFF_SEAT_TICK          = 0x169854u;
constexpr uint32_t OFF_STOCK_OF_ORD       = 0x169C8Cu;
constexpr uint32_t OFF_STOCK_OF_EXT       = 0x169CE0u;
constexpr uint32_t OFF_STOCK_LIST         = 0x169E06u;
constexpr uint32_t OFF_FOLDER_READ        = 0x1719A4u;
constexpr uint32_t OFF_FOLDER_TOTAL       = 0x1719A8u;

constexpr int32_t  FOLDER_THEMES_MAX   = 128;
constexpr uint32_t FOLDER_THEME_BYTES  = 0x70u;
constexpr int32_t  FOLDER_VIDEOS_MAX   = 64;
constexpr uint32_t FOLDER_VIDEO_BYTES  = 12u;
constexpr int32_t  CT_VIDEOS           = 57;
constexpr int32_t  CT_VIDEO_FRAMES     = 72;
constexpr uint32_t TV_LIST_STRIDE      = (CT_VIDEO_FRAMES + 1) * 4u;

constexpr int32_t  EXT_N               = 4;
constexpr int32_t  EXT_BENOIT          = 4;
constexpr int32_t  EXT_LATE0           = 5;
constexpr int32_t  EXT_LATE_N          = 35;
constexpr int32_t  EXT_ALL             = 40;
constexpr uint32_t EXT_WRESTLER_BYTES  = 0x18u;
constexpr uint16_t ID_BENOIT           = 0x0201u;
constexpr uint16_t ID_BENOIT_NEW       = 0x0205u;
constexpr int32_t  ORD_BENOIT          = 14;

constexpr int32_t  SEATS               = 114;
constexpr uint32_t RTW_BYTES           = 2602u;
constexpr int32_t  SEAT_NOTE_STAGING   = 1;

constexpr int32_t  STOCK_ORDS          = 0x54;
constexpr int32_t  STOCK_MAX           = 0x7F;
constexpr uint32_t STK_BYTES           = 604u;
constexpr int32_t  STOCK_T_EXT         = 0x100;
constexpr int32_t  STOCK_T_BIG         = 0x200;
constexpr uint32_t ROSTER_TABLE_ADDR   = 0x80047124u;

uint16_t read_ext_id(uint32_t base, int32_t k) {
    if (k == EXT_BENOIT) return ID_BENOIT_NEW;
    const uint32_t addr = (k >= EXT_LATE0)
        ? (base + OFF_EXT_LATE + static_cast<uint32_t>(k - EXT_LATE0) * EXT_WRESTLER_BYTES)
        : (base + OFF_EXT_WRESTLERS + static_cast<uint32_t>(k) * EXT_WRESTLER_BYTES);
    return nm::ref<u16>(addr);
}

void init_folder_media(uint32_t base) {
    // folder_theme_count()
    if (nm::ref<s32>(base + OFF_FOLDER_THEMES_READ) < 0) {
        int32_t n = arcade_wrestler_theme_count_native();
        if (n > FOLDER_THEMES_MAX) n = FOLDER_THEMES_MAX;
        for (int32_t i = 0; i < n; i++) {
            arcade_wrestler_theme_get_native(lift_rdram, i, base + OFF_FOLDER_THEMES + static_cast<uint32_t>(i) * FOLDER_THEME_BYTES);
        }
        nm::ref<s32>(base + OFF_FOLDER_THEMES_READ) = n;
    }
    // folder_video_count()
    if (nm::ref<s32>(base + OFF_FOLDER_VIDEOS_READ) < 0) {
        int32_t n = arcade_wrestler_video_count_native();
        if (n > FOLDER_VIDEOS_MAX) n = FOLDER_VIDEOS_MAX;
        for (int32_t i = 0; i < n; i++) {
            arcade_wrestler_video_get_native(lift_rdram, i, base + OFF_FOLDER_VIDEOS + static_cast<uint32_t>(i) * FOLDER_VIDEO_BYTES);
        }
        nm::ref<s32>(base + OFF_FOLDER_VIDEOS_READ) = n;
    }
    // lists_init()
    const uint32_t tv1_addr = base + OFF_TV_LIST + TV_LIST_STRIDE;
    if (nm::ref<u16>(tv1_addr) == 0u) {
        for (int32_t v = 1; v <= CT_VIDEOS; v++) {
            const uint32_t row = base + OFF_TV_LIST + static_cast<uint32_t>(v) * TV_LIST_STRIDE;
            for (int32_t i = 0; i < CT_VIDEO_FRAMES; i++) {
                const uint16_t carrier = nm::ref<u16>(base + OFF_TV_CARRIER + static_cast<uint32_t>(i) * 2u);
                nm::ref<u16>(row + static_cast<uint32_t>(i) * 4u)      = carrier;
                nm::ref<u16>(row + static_cast<uint32_t>(i) * 4u + 2u) = (i == 1) ? 0x0004u : 0x8004u;
            }
            nm::ref<u16>(row + static_cast<uint32_t>(CT_VIDEO_FRAMES) * 4u)      = 0xFFFFu;
            nm::ref<u16>(row + static_cast<uint32_t>(CT_VIDEO_FRAMES) * 4u + 2u) = 0u;
        }
    }
}

void init_folder_roster(uint32_t base) {
    // ext_total()
    if (nm::ref<s32>(base + OFF_FOLDER_READ) == 0) {
        nm::ref<s32>(base + OFF_FOLDER_READ) = 1;
        const int32_t raw_n = arcade_wrestler_count_native();
        const int32_t total = raw_n > 0 ? raw_n : 0;
        const int32_t stg = total > SEATS ? 1 : 0;
        nm::ref<s32>(base + OFF_FOLDER_TOTAL) = total;
        nm::ref<s32>(base + OFF_STAGING) = stg;
        for (int32_t s = 0; s < SEATS; s++) {
            nm::ref<s32>(base + OFF_SEAT_FOLDER + static_cast<uint32_t>(s) * 4u) = -1;
        }
        const int32_t fn = stg ? SEATS : total;
        nm::ref<s32>(base + OFF_FOLDER_N) = fn;
        const uint32_t tick = nm::ref<u32>(base + OFF_SEAT_TICK);
        uint8_t buf[RTW_BYTES];
        for (int32_t i = 0; i < fn; i++) {
            nm::ref<s32>(base + OFF_SEAT_FOLDER + static_cast<uint32_t>(i) * 4u) = i;
            nm::ref<u32>(base + OFF_SEAT_USED + static_cast<uint32_t>(i) * 4u) = tick;
            const size_t got = arcade_wrestler_get_native(i, buf, sizeof(buf));
            const uint32_t dst = base + OFF_FOLDER_W + static_cast<uint32_t>(i) * RTW_BYTES;
            for (size_t k = 0; k < got; k++) {
                nm::ref<u8>(dst + static_cast<uint32_t>(k)) = buf[k];
            }
        }
        if (stg) {
            arcade_seat_note_native(SEAT_NOTE_STAGING, SEATS, total, 0);
        }
    }
}

int32_t stock_target(uint32_t base, uint32_t id) {
    if (id == ID_BENOIT) return STOCK_T_BIG;
    if (id == ID_BENOIT_NEW) return ORD_BENOIT;
    for (int32_t o = 1; o < STOCK_ORDS; o++) {
        const uint32_t t = nm::ref<u32>(ROSTER_TABLE_ADDR + 16u * static_cast<uint32_t>(o));
        if (t >= 0x80000000u && t < 0x88000000u && nm::ref<u16>(t) == id) return o;
    }
    for (int32_t k = 0; k < EXT_ALL; k++) {
        if (k != EXT_BENOIT && read_ext_id(base, k) == id) return STOCK_T_EXT + k;
    }
    return 0;
}

void init_stock_folders(uint32_t base) {
    // stock_read()
    if (nm::ref<s32>(base + OFF_STOCK_N) >= 0) return;
    int32_t sn = 0;
    nm::ref<s32>(base + OFF_STOCK_N) = 0;
    for (int32_t o = 0; o < STOCK_ORDS; o++) {
        nm::ref<s8>(base + OFF_STOCK_OF_ORD + static_cast<uint32_t>(o)) = -1;
    }
    for (int32_t k = 0; k < EXT_ALL; k++) {
        nm::ref<s8>(base + OFF_STOCK_OF_EXT + static_cast<uint32_t>(k)) = -1;
    }
    nm::ref<s8>(base + OFF_STOCK_BIG) = -1;
    const int32_t n = arcade_stock_count_native();
    for (int32_t i = 0; i < n && sn < STOCK_MAX; i++) {
        const uint32_t w = base + OFF_STOCK_W + static_cast<uint32_t>(sn) * STK_BYTES;
        arcade_stock_get_native(lift_rdram, i, w);
        const uint32_t id = (static_cast<uint32_t>(nm::ref<u8>(w)) << 8) | static_cast<uint32_t>(nm::ref<u8>(w + 1u));
        const int32_t t = stock_target(base, id);
        uint32_t at_addr = 0u;
        if (t >= STOCK_T_BIG) at_addr = base + OFF_STOCK_BIG;
        else if (t >= STOCK_T_EXT) at_addr = base + OFF_STOCK_OF_EXT + static_cast<uint32_t>(t - STOCK_T_EXT);
        else if (t > 0) at_addr = base + OFF_STOCK_OF_ORD + static_cast<uint32_t>(t);
        if (!at_addr || nm::ref<s8>(at_addr) >= 0) {
            arcade_stock_note_native(i, 6, 0, 0, id);
            continue;
        }
        nm::ref<s8>(at_addr) = static_cast<s8>(sn);
        nm::ref<u8>(base + OFF_STOCK_EXE_I + static_cast<uint32_t>(sn)) = static_cast<u8>(i);
        nm::ref<u8>(base + OFF_STOCK_LIST + static_cast<uint32_t>(sn)) = arcade_stock_slots_native(lift_rdram, i, 0u) ? 1u : 0u;
        for (uint32_t c = 0; c < 4u; c++) {
            nm::ref<u8>(base + OFF_STOCK_PHOTO_NO + static_cast<uint32_t>(sn) * 4u + c) = 0xFFu;
        }
        sn++;
        nm::ref<s32>(base + OFF_STOCK_N) = sn;
    }
    nm::ref<s32>(base + OFF_STOCK_TWIN) = static_cast<s32>(arcade_config_u32("qa_stock_twin", 0u));
}

void init_builtin_ext_ids(uint32_t base) {
    for (int32_t k = 0; k < EXT_ALL; k++) {
        const uint16_t id = read_ext_id(base, k);
        nm::ref<u16>(base + OFF_EXT_BUILTIN_IDS + static_cast<uint32_t>(k) * 2u) = id;
        if (nm::ref<s8>(base + OFF_EXT_REP + static_cast<uint32_t>(k)) == 0) {
            nm::ref<s8>(base + OFF_EXT_REP + static_cast<uint32_t>(k)) = (id != 0u && arcade_wrestler_find_native(id) >= 0) ? 1 : -1;
        }
    }
}

// ---- Exact symbol-offset tables for all 25 native share modules ----

constexpr ShareEntry k_logic_settings_share[217] = {
    SOff(0x0E67BCu), // [  0] mode_latched
    SOff(0x0E5DFCu), // [  1] mode_running
    SOff(0x0E67C0u), // [  2] mode_next
    SOff(0x0A96FCu), // [  3] mode_sv_seen
    SOff(0x0E67C4u), // [  4] mode_migrated
    SOff(0x0E67C8u), // [  5] free_play
    SOff(0x0E67CCu), // [  6] continue_secs
    SOff(0x0E67D0u), // [  7] attract_demos
    SOff(0x0E5EA0u), // [  8] fast_getup
    SOff(0x0E67D4u), // [  9] titantron
    SOff(0x0A9700u), // [ 10] full_entrances
    SOff(0x0E67D8u), // [ 11] selftest
    SOff(0x0A9704u), // [ 12] unlock_all
    SOff(0x0A96BCu), // [ 13] rumble_ai
    SOff(0x0A9708u), // [ 14] coin_sound
    SOff(0x0A9688u), // [ 15] ann_on
    SOff(0x0D2DC0u), // [ 16] pic_window
    SOff(0x0D2DC4u), // [ 17] pic_shape
    SOff(0x0A968Cu), // [ 18] pic_smooth
    SOff(0x0D2DC8u), // [ 19] pic_limit
    SOff(0x0D2DCCu), // [ 20] pic_crt
    SOff(0x0D2DD0u), // [ 21] pic_hdr
    SOff(0x0A9690u), // [ 22] host_volume
    SOff(0x0A9694u), // [ 23] host_rumble
    SOff(0x0A9698u), // [ 24] host_deadzone
    SOff(0x0A969Cu), // [ 25] comm_on
    SOff(0x0A96A0u), // [ 26] comm_volume
    SOff(0x0A96A4u), // [ 27] comm_talk
    SOff(0x0D2DD4u), // [ 28] comm_lines
    SOff(0x0A96A8u), // [ 29] comm_splice
    SOff(0x0A9944u), // [ 30] tron_screens
    SOff(0x0A9940u), // [ 31] tron_live
    SOff(0x0A96F4u), // [ 32] rumble_no_women
    SOff(0x0E67DCu), // [ 33] rumble_entrant_cam
    SOff(0x0E67E0u), // [ 34] rumble_ring_cam
    SOff(0x0A970Cu), // [ 35] rumble_one_each
    SOff(0x0E67E4u), // [ 36] pad_swap
    SOff(0x0A9710u), // [ 37] custom_story
    SOff(0x0E67E8u), // [ 38] merge_next
    SOff(0x0A9714u), // [ 39] merge_running
    SOff(0x0A96E8u), // [ 40] rumble_size
    SOff(0x0A96ECu), // [ 41] rumble_interval
    SOff(0x0A96F0u), // [ 42] rumble_ring
    SOff(0x0E62C0u), // [ 43] rumble_start4
    SOff(0x0A9718u), // [ 44] menu_idle_secs
    SOff(0x0A971Cu), // [ 45] arcade_speed
    SOff(0x0A9720u), // [ 46] speed_boost
    SOff(0x0E67ECu), // [ 47] settings_loaded
    SOff(0x0A96ACu), // [ 48] rr_cont_on
    SOff(0x0A9724u), // [ 49] short_menus
    SOff(0x0A9728u), // [ 50] splash_on
    SOff(0x0A972Cu), // [ 51] attract_on
    SOff(0x0A96F8u), // [ 52] rules_preset_on
    SOff(0x1816D0u), // [ 53] arc_controls
    SOff(0x0E67F0u), // [ 54] ctl_migrated
    SOff(0x0E67F4u), // [ 55] dbg_ctl_loaded
    SOff(0x0E67F8u), // [ 56] dbg_ctl_saved
    SOff(0x0E67FCu), // [ 57] dbg_ctl_saves
    SOff(0x0E6800u), // [ 58] roster_opt
    SOff(0x0E68A8u), // [ 59] roster_live
    SOff(0x0E6950u), // [ 60] roster_opt_loaded
    SOff(0x0D2DB0u), // [ 61] arcade_extras_in
    SOff(0x0D2D80u), // [ 62] lj_count
    SOff(0x2C97A4u), // [ 63] lj_pick
    SOff(0x2C979Cu), // [ 64] lj_variant
    SOff(0x0D2DA0u), // [ 65] sv_size
    SOff(0x2C9D44u), // [ 66] sv_pick
    SOff(0x2C9D48u), // [ 67] sv_pick_b
    SOff(0x2C9D4Cu), // [ 68] sv_rules_word
    SOff(0x2C9D50u), // [ 69] sv_rules_set
    SOff(0x0E6954u), // [ 70] qa_ctlmode
    SOff(0x0E6958u), // [ 71] qa_ctlmap
    SOff(0x0E62D4u), // [ 72] qa_on
    SOff(0x0E695Cu), // [ 73] qa_w
    SOff(0x0E696Cu), // [ 74] qa_rules
    SOff(0x0E6970u), // [ 75] qa_setup_flags
    SOff(0x0A9730u), // [ 76] qa_demo_set
    SOff(0x0E6974u), // [ 77] qa_c
    SOff(0x0E62D8u), // [ 78] qa_arena
    SOff(0x0E6984u), // [ 79] qa_arena2
    SOff(0x0E5F50u), // [ 80] qa_ringstage
    SOff(0x0E6988u), // [ 81] qa_walls
    SOff(0x0E698Cu), // [ 82] qa_ctl
    SOff(0x0E699Cu), // [ 83] qa_special
    SOff(0x0A9734u), // [ 84] qa_over_wait
    SOff(0x0E69A0u), // [ 85] qa_matches
    SOff(0x0E5F58u), // [ 86] qa_fslot
    SOff(0x0E5F54u), // [ 87] qa_bs
    SOff(0x0E62E4u), // [ 88] qa_rr_ports
    SOff(0x0E62E0u), // [ 89] qa_rr_folders
    SOff(0x0E62DCu), // [ 90] qa_rr_first
    SOff(0x0E69A4u), // [ 91] qa_rr_out
    SOff(0x0E69A8u), // [ 92] qa_rr_out_after
    SOff(0x0E62E8u), // [ 93] qa_rr_ring
    SOff(0x0E69ACu), // [ 94] qa_extras
    SOff(0x0E69B0u), // [ 95] qa_extras_rule
    SOff(0x0E69B4u), // [ 96] qa_extras_wait
    SOff(0x0E69B8u), // [ 97] qa_lumberjacks
    SOff(0x0E69BCu), // [ 98] qa_survivor
    SOff(0x0E69C0u), // [ 99] qa_sv_elim
    SOff(0x2C9D40u), // [100] teams_trace
    SOff(0x2C9D78u), // [101] qa_sv_p1
    SOff(0x0E69C4u), // [102] qa_sv_menu
    SOff(0x0E69C8u), // [103] qa_sv_size
    SOff(0x0E69CCu), // [104] qa_sv_mask
    SOff(0x0E69D0u), // [105] qa_m7_walk
    SOff(0x0E69D4u), // [106] qa_m7_key
    SOff(0x0E69D8u), // [107] qa_m7_row
    SOff(0x0E69DCu), // [108] qa_sv_rules_co
    SOff(0x2C9D84u), // [109] qa_sv_taunt_stock
    SOff(0x2C9D7Cu), // [110] qa_tag_reach
    SOff(0x0E69E0u), // [111] qa_sameperson
    SOff(0x2C9D80u), // [112] qa_apron
    SOff(0x0E69E4u), // [113] qa_tl_state
    SOff(0x2C97ACu), // [114] qa_lj_out
    SOff(0x2C97B0u), // [115] qa_lj_esc
    SOff(0x0D2D90u), // [116] qa_lj_brawl
    SOff(0x2C97B4u), // [117] qa_lj_p1
    SOff(0x0E69E8u), // [118] qa_lj_menu
    SOff(0x2C97B8u), // [119] qa_lj_trace
    SOff(0x2C97BCu), // [120] qa_lj_behind
    SOff(0x2C97C0u), // [121] qa_lj_set
    SOff(0x2C97C4u), // [122] qa_lj_cam
    SOff(0x0E69ECu), // [123] qa_camprobe
    SOff(0x2C9900u), // [124] qa_gr_p1
    SOff(0x2C9904u), // [125] qa_gr_taunt
    SOff(0x0E69F0u), // [126] qa_lj_w
    SOff(0x0E5F3Cu), // [127] qa_void_off
    SOff(0x0E5F28u), // [128] qa_area_trace
    SOff(0x0E5F2Cu), // [129] qa_outfight
    SOff(0x0E5F30u), // [130] qa_of_a
    SOff(0x0A96C0u), // [131] qa_of_b
    SOff(0x0E5F38u), // [132] qa_of_stage
    SOff(0x0E5F34u), // [133] qa_of_wx
    SOff(0x0E62ECu), // [134] qa_rr_ring_first
    SOff(0x0E6A00u), // [135] qa_watch
    SOff(0x0E5F44u), // [136] qa_table
    SOff(0x0E5F48u), // [137] qa_headgrab
    SOff(0x0E5F4Cu), // [138] qa_pspecial
    SOff(0x0E6A08u), // [139] qa_p2
    SOff(0x0E6A0Cu), // [140] qa_p2_after_op
    SOff(0x0E6A10u), // [141] qa_story
    SOff(0x0E6A14u), // [142] qa_versus
    SOff(0x0E6A18u), // [143] qa_versus_p2
    SOff(0x0E6A1Cu), // [144] qa_variant
    SOff(0x0E6A20u), // [145] qv_tour
    SOff(0x0E6A24u), // [146] qv_random
    SOff(0x17365Cu), // [147] variant_qa_random
    SOff(0x2A0B60u), // [148] dbg_tron_any
    SOff(0x1816B0u), // [149] qa_cam
    SOff(0x0E6A28u), // [150] qa_cam_from
    SOff(0x0E6A2Cu), // [151] qa_op
    SOff(0x0E6A30u), // [152] qa_op_at
    SOff(0x0E6A34u), // [153] qa_bind_row
    SOff(0x0E6A38u), // [154] dbg_list_label
    SOff(0x0E5F5Cu), // [155] qa_ffrom
    SOff(0x0E5F60u), // [156] qa_fto
    SOff(0x0E5F64u), // [157] qa_fas
    SOff(0x0E5F68u), // [158] qa_fcycle
    SOff(0x0E5F6Cu), // [159] qa_fsub
    SOff(0x0E6A3Cu), // [160] qa_animcols
    SOff(0x0E6A40u), // [161] qa_modes
    SOff(0x0E6A44u), // [162] qa_reg
    SOff(0x0E6A48u), // [163] qa_reg_right
    SOff(0x0E6A4Cu), // [164] qa_reg_order
    SOff(0x0E6A50u), // [165] qa_reg_player
    SOff(0x0E6A54u), // [166] qa_out_p
    SOff(0x0E6A5Cu), // [167] qa_rr_credits
    SOff(0x0E6A60u), // [168] qa_st_own
    SOff(0x0E6A64u), // [169] qa_st_result
    SOff(0x0E6A68u), // [170] qa_st_no
    SOff(0x0E6A6Cu), // [171] qa_st_p1
    SOff(0x0E6A70u), // [172] qa_st_row
    SOff(0x0E6A74u), // [173] op_open
    SOff(0x0E6A78u), // [174] op_paused
    SOff(0x0E6A7Cu), // [175] menu_page
    SOff(0x0E6A80u), // [176] menu_sel
    SOff(0x0E6A84u), // [177] menu_top
    SOff(0x0E6A88u), // [178] speed_pct
    SOff(0x0E6A8Cu), // [179] wiz_player
    SOff(0x0E6A90u), // [180] wiz_step
    SOff(0x0E6A94u), // [181] wiz_sub
    SOff(0x0E6A98u), // [182] wiz_starts
    SOff(0x0E6A9Cu), // [183] wiz_result
    SOff(0x0E6AA0u), // [184] bind_on
    SOff(0x0E6AA4u), // [185] bind_dev
    SOff(0x0E6AA8u), // [186] bind_row
    SOff(0x0E6AACu), // [187] bind_drain
    SOff(0x0E6AB0u), // [188] bind_last
    SOff(0x0E6AB4u), // [189] bind_begins
    SOff(0x0E6AB8u), // [190] bind_sets
    SOff(0x0E6ABCu), // [191] qa_pic_walk
    SOff(0x0E6AC0u), // [192] quiet_over
    SOff(0x0E6AC4u), // [193] reg_goal
    SOff(0x0E6AC8u), // [194] reg_pressed
    SOff(0x0E6ACCu), // [195] phase
    SOff(0x0E6AD0u), // [196] goal
    SOff(0x0E5E00u), // [197] active
    SOff(0x0E5E08u), // [198] game_mode
    SOff(0x0E6AD4u), // [199] sp_versus
    SOff(0x0E5E0Cu), // [200] sp_kind
    SOff(0x0E6AD8u), // [201] sp_custom
    SOff(0x0E6ADCu), // [202] custom_launch
    SOff(0x0E6AE0u), // [203] challenge_on
    SOff(0x0E6AE4u), // [204] challenge_played
    SOff(0x0A9738u), // [205] challenger
    SOff(0x0E6AE8u), // [206] resume_pending
    SOff(0x0E629Cu), // [207] rr_player_out
    SOff(0x0E62A0u), // [208] rr_restore_due
    SOff(0x0E6AECu), // [209] leave_fast
    SOff(0x0A973Cu), // [210] sfx_pending
    SOff(0x0E6AF0u), // [211] dbg_op_done
    SOff(0x0E6AF4u), // [212] pad_prev
    SOff(0x0E6AFCu), // [213] pad_stick
    SOff(0x0E6B00u), // [214] key_latch
    SVal(0x00000000u), // [215] const
    SVal(0x00000000u), // [216] const
};

constexpr ShareEntry k_roster_share[100] = {
    SOff(0x155030u), // [  0] roster_pages_tab
    SOff(0x0A98F0u), // [  1] roster_pages_n
    SVal(0x00000066u), // [  2] const
    SVal(0x00000100u), // [  3] const
    SVal(0x00000004u), // [  4] const
    SVal(0x00000004u), // [  5] const
    SVal(0x00000005u), // [  6] const
    SVal(0x00000028u), // [  7] const
    SVal(0x00000072u), // [  8] const
    SOff(0x1558C0u), // [  9] ext_rec
    SOff(0x161470u), // [ 10] ext_moves
    SOff(0x154FDCu), // [ 11] ext_builtin_ids
    SOff(0x169660u), // [ 12] ext_rep
    SOff(0x0A9900u), // [ 13] ext_mask
    SOff(0x0E7F0Cu), // [ 14] bs_on
    SOff(0x169688u), // [ 15] benoit_built
    SOff(0x0F6FC0u), // [ 16] folder_w
    SOff(0x13F674u), // [ 17] folder_n
    SOff(0x13F678u), // [ 18] seat_folder
    SOff(0x16968Cu), // [ 19] seat_used
    SOff(0x169854u), // [ 20] seat_tick
    SVal(0x00000A2Au), // [ 21] const
    SOff(0x169858u), // [ 22] jp_on
    SOff(0x169860u), // [ 23] base_tab
    SOff(0x169B00u), // [ 24] rm_box
    SOff(0x169C80u), // [ 25] rm_boxes
    SVal(0x00000006u), // [ 26] const
    SOff(0x169C84u), // [ 27] pages_built
    SOff(0x0280DCu), // [ 28] ext_wrestlers
    SOff(0x02813Cu), // [ 29] ext_late
    SVal(0x00000018u), // [ 30] const
    SOff(0x169C88u), // [ 31] ext_media
    SOff(0x028484u), // [ 32] moveset_key
    SVal(0x00000005u), // [ 33] const
    SOff(0x142138u), // [ 34] stock_w
    SOff(0x0A98F8u), // [ 35] stock_n
    SOff(0x169C8Cu), // [ 36] stock_of_ord
    SOff(0x169CE0u), // [ 37] stock_of_ext
    SOff(0x154CDCu), // [ 38] stock_exe_i
    SOff(0x0A98FCu), // [ 39] stock_twin
    SOff(0x169D08u), // [ 40] stock_said
    SOff(0x169D87u), // [ 41] stock_looks_said
    SOff(0x169E06u), // [ 42] stock_list
    SOff(0x154D5Bu), // [ 43] stock_photo_no
    SOff(0x169E88u), // [ 44] stock_built_moves
    SVal(0x0000025Cu), // [ 45] const
    SVal(0x00000004u), // [ 46] const
    SVal(0x00000060u), // [ 47] const
    SVal(0x00000184u), // [ 48] const
    SOff(0x02A644u), // [ 49] stock_app_of_field
    SOff(0x043A6Cu), // [ 50] ext_looks_key
    SOff(0x044870u), // [ 51] fields
    SOff(0x1709B0u), // [ 52] stock_rom_rec
    SOff(0x170A00u), // [ 53] stock_model_a
    SOff(0x170C70u), // [ 54] stock_model_b
    SOff(0x170EE0u), // [ 55] stock_un_a
    SOff(0x170F20u), // [ 56] stock_un_b
    SOff(0x170F60u), // [ 57] ext_built
    SOff(0x13F840u), // [ 58] folder_real_key
    SOff(0x170F64u), // [ 59] folder_whose
    SOff(0x170FD8u), // [ 60] folder_list
    SOff(0x02A66Au), // [ 61] ext_late_moveset
    SVal(0x00000004u), // [ 62] const
    SOff(0x0A9908u), // [ 63] stock_big
    SOff(0x154F57u), // [ 64] stock_photo_said
    SOff(0x1711A0u), // [ 65] rv_id
    SOff(0x1713A0u), // [ 66] rv_of
    SOff(0x1719A0u), // [ 67] rv_n
    SVal(0x0000009Au), // [ 68] const
    SVal(0x0000005Du), // [ 69] const
    SOff(0x1719A4u), // [ 70] folder_read
    SOff(0x1719A8u), // [ 71] folder_total
    SOff(0x0F6E70u), // [ 72] staging
    SOff(0x0A990Cu), // [ 73] seat_busy
    SOff(0x0F6E74u), // [ 74] seat_probe
    SOff(0x1719ACu), // [ 75] seats_taken
    SOff(0x1719B0u), // [ 76] seats_given_back
    SOff(0x1719B4u), // [ 77] seats_refused
    SOff(0x1719B8u), // [ 78] seat_photo_dirty
    SVal(0x00000020u), // [ 79] const
    SVal(0x8053BCA0u), // [ 80] const
    SVal(0x00000020u), // [ 81] const
    SOff(0x02A68Eu), // [ 82] moveset_cells
    SOff(0x02A90Eu), // [ 83] moveset_ncells
    SVal(0x00000028u), // [ 84] const
    SVal(0x00000004u), // [ 85] const
    SOff(0x171A30u), // [ 86] list_buf
    SOff(0x172350u), // [ 87] dbg_whose
    SOff(0x172358u), // [ 88] dbg_moves_list
    SOff(0x17365Cu), // [ 89] variant_qa_random
    SOff(0x172368u), // [ 90] rm_id
    SOff(0x0A9910u), // [ 91] rm_n
    SOff(0x0A98F4u), // [ 92] rm_qa
    SOff(0x172568u), // [ 93] twin_list
    SOff(0x172E88u), // [ 94] twin_slots
    SOff(0x173560u), // [ 95] twin_bits
    SOff(0x1735A0u), // [ 96] twin_kind
    SOff(0x1735A8u), // [ 97] sweep_bits
    SOff(0x173628u), // [ 98] roster_pages_flags
    SVal(0x00000000u), // [ 99] const
};

constexpr ShareEntry k_parts_share[37] = {
    SOff(0x043A6Cu), // [  0] ext_looks_key
    SOff(0x0448BCu), // [  1] ext_looks
    SVal(0x0000009Cu), // [  2] const
    SVal(0x0000003Fu), // [  3] const
    SOff(0x0F6FC0u), // [  4] folder_w
    SOff(0x13F674u), // [  5] folder_n
    SOff(0x13F678u), // [  6] seat_folder
    SOff(0x13F840u), // [  7] folder_real_key
    SOff(0x142138u), // [  8] stock_w
    SOff(0x0A98F8u), // [  9] stock_n
    SVal(0x00000A2Au), // [ 10] const
    SVal(0x00000990u), // [ 11] const
    SVal(0x0000025Cu), // [ 12] const
    SVal(0x00000038u), // [ 13] const
    SOff(0x0437E0u), // [ 14] parts_param_kind
    SOff(0x043868u), // [ 15] parts_param_files
    SOff(0x042E04u), // [ 16] parts_lower_fem
    SOff(0x0433A4u), // [ 17] parts_face_tex
    SOff(0x042D80u), // [ 18] parts_lower_kind
    SOff(0x042EF4u), // [ 19] parts_lower_desc
    SOff(0x043104u), // [ 20] parts_upper_kind
    SOff(0x0431A0u), // [ 21] parts_upper_desc
    SOff(0x0436BCu), // [ 22] parts_fh_tex
    SOff(0x0434ACu), // [ 23] parts_face_b1
    SOff(0x043700u), // [ 24] parts_fh_b
    SOff(0x043734u), // [ 25] parts_mask_desc
    SOff(0x0437BCu), // [ 26] parts_mask_b
    SOff(0x043530u), // [ 27] parts_face_b2
    SOff(0x0435B4u), // [ 28] parts_face_tv
    SVal(0x00000000u), // [ 29] const
    SVal(0x00000093u), // [ 30] const
    SOff(0x046F20u), // [ 31] ovr_costume
    SOff(0x046FB3u), // [ 32] ovr_entr
    SOff(0x047046u), // [ 33] ovr_mask
    SOff(0x04A644u), // [ 34] ovr_model
    SVal(0x0000004Eu), // [ 35] const
    SCfg("qa_model_twin", 0u), // [ 36] config
};

constexpr ShareEntry k_media_share[76] = {
    SOff(0x0A9760u), // [  0] media_songs
    SVal(0x000000B9u), // [  1] const
    SOff(0x0E83B8u), // [  2] folder_themes
    SVal(0x000000E0u), // [  3] const
    SOff(0x0A98DCu), // [  4] folder_themes_read
    SOff(0x0EBBB8u), // [  5] folder_themes_on
    SOff(0x01A930u), // [  6] user_music
    SVal(0x00000018u), // [  7] const
    SOff(0x01A990u), // [  8] ext_slot_fx
    SVal(0x0000003Au), // [  9] const
    SVal(0x00000029u), // [ 10] const
    SVal(0x00000050u), // [ 11] const
    SVal(0x000000C8u), // [ 12] const
    SVal(0x00000079u), // [ 13] const
    SVal(0x0000005Au), // [ 14] const
    SVal(0x00000031u), // [ 15] const
    SVal(0x00000039u), // [ 16] const
    SOff(0x0EBBBCu), // [ 17] want_bs
    SOff(0x0EBBC0u), // [ 18] want_media
    SOff(0x0EBBC4u), // [ 19] orig_fx
    SOff(0x0EBBC8u), // [ 20] tv_orig
    SOff(0x0EBCB0u), // [ 21] tv_list
    SVal(0x00000124u), // [ 22] const
    SOff(0x0D2DB0u), // [ 23] arcade_extras_in
    SOff(0x0E7F0Cu), // [ 24] bs_on
    SOff(0x0A98E0u), // [ 25] asked_id
    SOff(0x0A98E4u), // [ 26] asked_song
    SOff(0x0EFED8u), // [ 27] silent_on
    SOff(0x0EFEDCu), // [ 28] inst_bank
    SOff(0x0EFEE0u), // [ 29] inst_ctl
    SOff(0x0EFEE4u), // [ 30] waves
    SOff(0x0F02E8u), // [ 31] ext_bank
    SOff(0x0F0C90u), // [ 32] scripts
    SOff(0x0A98D8u), // [ 33] dbg_last_snd
    SOff(0x0F1B18u), // [ 34] dbg_last_snd_h
    SOff(0x0F1B1Cu), // [ 35] dbg_silent_songs
    SOff(0x2A0B00u), // [ 36] tron_v
    SOff(0x2A0B04u), // [ 37] vid_k
    SOff(0x2A0B08u), // [ 38] vid_left
    SOff(0x2A0B0Cu), // [ 39] vid_ready
    SOff(0x2A0B10u), // [ 40] music_on
    SOff(0x2A0B14u), // [ 41] native_bits
    SOff(0x2A0B18u), // [ 42] ring_song_bits
    SOff(0x0E8270u), // [ 43] active_video
    SOff(0x017F68u), // [ 44] tv_carrier
    SVal(0x00000048u), // [ 45] const
    SVal(0x0000003Au), // [ 46] const
    SVal(0x00000002u), // [ 47] const
    SVal(0x0000001Fu), // [ 48] const
    SOff(0x0F1B20u), // [ 49] pv_list
    SOff(0x02434Cu), // [ 50] wmp_video
    SVal(0x0000003Cu), // [ 51] const
    SVal(0x00000040u), // [ 52] const
    SOff(0x0E7F70u), // [ 53] folder_videos
    SOff(0x0A98D4u), // [ 54] folder_videos_read
    SOff(0x0F1C18u), // [ 55] fv_list
    SOff(0x0F6518u), // [ 56] lvl
    SOff(0x0F6618u), // [ 57] tune
    SOff(0x0F6A18u), // [ 58] map
    SOff(0x024444u), // [ 59] ct_inst
    SVal(0x00000044u), // [ 60] const
    SOff(0x01AA34u), // [ 61] ct_song
    SVal(0x0000002Du), // [ 62] const
    SVal(0x00000004u), // [ 63] const
    SOff(0x0F6C18u), // [ 64] want_late
    SOff(0x0F6C1Cu), // [ 65] dbg_theme_installs
    SVal(0x00000048u), // [ 66] const
    SVal(0x00001210u), // [ 67] const
    SVal(0x00F3A2E0u), // [ 68] const
    SOff(0x0188F8u), // [ 69] ct_video
    SVal(0x00005000u), // [ 70] const
    SOff(0x01B40Cu), // [ 71] wmp_files
    SVal(0x0000000Au), // [ 72] const
    SOff(0x01A908u), // [ 73] wmp_video_frames
    SOff(0x0F6C20u), // [ 74] orig_sound
    SOff(0x0F6D88u), // [ 75] orig_song
};

constexpr ShareEntry k_audio_dma_share[7] = {
    SOff(0x0EBBB8u), // [  0] folder_themes_on
    SOff(0x0EFED8u), // [  1] silent_on
    SOff(0x0E83B8u), // [  2] folder_themes
    SVal(0x000000E0u), // [  3] const
    SVal(0x00F3A2E0u), // [  4] const
    SOff(0x0F6E5Cu), // [  5] dbg_theme_last_off
    SOff(0x0F6E60u), // [  6] dbg_theme_reads
};

constexpr ShareEntry k_files_share[82] = {
    SOff(0x02A938u), // [  0] ext_photos
    SVal(0x00000017u), // [  1] const
    SVal(0x0000000Cu), // [  2] const
    SOff(0x02AA4Cu), // [  3] nm_photos
    SVal(0x00000007u), // [  4] const
    SVal(0x00000821u), // [  5] const
    SVal(0x00005000u), // [  6] const
    SVal(0x000011E8u), // [  7] const
    SOff(0x02E334u), // [  8] wmp_files
    SOff(0x037274u), // [  9] pool_blocks
    SVal(0x00000005u), // [ 10] const
    SOff(0x049D10u), // [ 11] ovr_files
    SVal(0x000000E7u), // [ 12] const
    SVal(0x00000008u), // [ 13] const
    SOff(0x04A448u), // [ 14] part_files
    SVal(0x0000003Bu), // [ 15] const
    SVal(0x00000008u), // [ 16] const
    SVal(0x00004C57u), // [ 17] const
    SOff(0x000030u), // [ 18] label_custom_story
    SVal(0x00000830u), // [ 19] const
    SVal(0x00004C58u), // [ 20] const
    SOff(0x000860u), // [ 21] label_versus
    SVal(0x00000830u), // [ 22] const
    SVal(0x00004E00u), // [ 23] const
    SVal(0x00000020u), // [ 24] const
    SOff(0x0D2DD8u), // [ 25] story_tex
    SVal(0x00004E20u), // [ 26] const
    SVal(0x00004E26u), // [ 27] const
    SOff(0x0E33D8u), // [ 28] np_cap_tex
    SVal(0x00004E23u), // [ 29] const
    SOff(0x0E5498u), // [ 30] lj_label_ram
    SOff(0x001090u), // [ 31] label_lumberjack
    SVal(0x00000830u), // [ 32] const
    SOff(0x0E5CC8u), // [ 33] dbg_lj_label_reads
    SOff(0x0E5CCCu), // [ 34] dbg_lj_label_sizes
    SVal(0x00004E27u), // [ 35] const
    SOff(0x0018C0u), // [ 36] label_survivor
    SVal(0x00000830u), // [ 37] const
    SVal(0x00004E28u), // [ 38] const
    SVal(0x0000002Au), // [ 39] const
    SOff(0x0020F0u), // [ 40] label_sv_size
    SOff(0x005A40u), // [ 41] label_sv_pick
    SOff(0x007B00u), // [ 42] label_lj_count
    SOff(0x016870u), // [ 43] label_lj_pick
    SOff(0x0F6FC0u), // [ 44] folder_w
    SOff(0x13F674u), // [ 45] folder_n
    SOff(0x13F678u), // [ 46] seat_folder
    SVal(0x00000A2Au), // [ 47] const
    SVal(0x00000009u), // [ 48] const
    SVal(0x00000170u), // [ 49] const
    SOff(0x142138u), // [ 50] stock_w
    SOff(0x0A98F8u), // [ 51] stock_n
    SOff(0x154CDCu), // [ 52] stock_exe_i
    SOff(0x154D5Bu), // [ 53] stock_photo_no
    SOff(0x0A98FCu), // [ 54] stock_twin
    SOff(0x154F57u), // [ 55] stock_photo_said
    SVal(0x0000025Cu), // [ 56] const
    SVal(0x00000004u), // [ 57] const
    SVal(0x00000060u), // [ 58] const
    SVal(0x0000005Du), // [ 59] const
    SOff(0x0E8270u), // [ 60] active_video
    SOff(0x017F68u), // [ 61] tv_carrier
    SVal(0x00000048u), // [ 62] const
    SOff(0x017FF8u), // [ 63] tv_carrier_sig
    SVal(0x00001210u), // [ 64] const
    SVal(0x00F3A2E0u), // [ 65] const
    SOff(0x0188F8u), // [ 66] ct_video
    SVal(0x00000048u), // [ 67] const
    SVal(0x0000003Au), // [ 68] const
    SVal(0x00000002u), // [ 69] const
    SVal(0x0000000Au), // [ 70] const
    SOff(0x01A908u), // [ 71] wmp_video_frames
    SVal(0x0000003Cu), // [ 72] const
    SOff(0x0E7F70u), // [ 73] folder_videos
    SOff(0x0A98D4u), // [ 74] folder_videos_read
    SVal(0x00000040u), // [ 75] const
    SOff(0x0E8274u), // [ 76] dbg_tv_swaps
    SOff(0x0E8278u), // [ 77] dbg_tv_dest
    SOff(0x0E827Cu), // [ 78] dbg_tv_frame
    SVal(0x0000574Bu), // [ 79] const
    SVal(0x00000344u), // [ 80] const
    SOff(0x173860u), // [ 81] dbg_pool_taken
};

constexpr ShareEntry k_bigshow_share[15] = {
    SOff(0x0E7F0Cu), // [  0] bs_on
    SOff(0x0E7F54u), // [  1] dbg_bs_story
    SOff(0x017ED0u), // [  2] bs_look
    SOff(0x0E7CF8u), // [  3] benoit_rec
    SOff(0x0E7E30u), // [  4] benoit_moves
    SOff(0x0E7CF0u), // [  5] have_rec
    SOff(0x0E7CF4u), // [  6] have_moves
    SOff(0x0E7F08u), // [  7] benoit_ver
    SOff(0x0E7F58u), // [  8] dbg_bs_applied
    SOff(0x0E7F5Cu), // [  9] dbg_bs_restored
    SOff(0x0E7F60u), // [ 10] dbg_bs_packs
    SOff(0x0E7F64u), // [ 11] dbg_bs_pack_calls
    SVal(0x00000000u), // [ 12] const
    SVal(0x00000000u), // [ 13] const
    SVal(0x00000000u), // [ 14] const
};

constexpr ShareEntry k_hands_share[13] = {
    SOff(0x08C9C0u), // [  0] wmh_odd_files
    SOff(0x08C9ECu), // [  1] wmh_even_files
    SOff(0x08CA1Cu), // [  2] wmh_pic_files
    SOff(0x08CA2Cu), // [  3] wmh_special_files
    SOff(0x08CA3Cu), // [  4] wmh_decal_files
    SOff(0x08CA40u), // [  5] wmh_pose
    SOff(0x173970u), // [  6] wmh_pool
    SOff(0x173980u), // [  7] wmh_odd
    SOff(0x173AE0u), // [  8] wmh_even
    SOff(0x173C60u), // [  9] wmh_pics
    SOff(0x174660u), // [ 10] wmh_special
    SOff(0x0D2DB0u), // [ 11] arcade_extras_in
    SCfg("qa_hands", 0u), // [ 12] config
};

constexpr ShareEntry k_movex_share[24] = {
    SOff(0x1746B0u), // [  0] mx_file
    SOff(0x17D018u), // [  1] mx_n
    SOff(0x181498u), // [  2] mx_any
    SOff(0x1814B8u), // [  3] own_meta
    SOff(0x1815F8u), // [  4] jk_file
    SOff(0x1815FCu), // [  5] dbg_jk_sounds
    SOff(0x181600u), // [  6] dbg_place_kept
    SOff(0x181604u), // [  7] dbg_as
    SCfg("qa_place_keep_off", 0u), // [  8] config
    SOff(0x08CA90u), // [  9] move_hand
    SVal(0x00000001u), // [ 10] const
    SVal(0x0000031Cu), // [ 11] const
    SVal(0x3AF17F83u), // [ 12] const
    SVal(0x0000001Eu), // [ 13] const
    SOff(0x08CA98u), // [ 14] port_moves
    SOff(0x08D5BAu), // [ 15] port_moves_at
    SVal(0x00000023u), // [ 16] const
    SOff(0x181624u), // [ 17] dbg_movex
    SOff(0x181634u), // [ 18] dbg_chain
    SOff(0x0A9920u), // [ 19] movex_list_folder
    SCfg("qa_moves_twin", 0u), // [ 20] config
    SOff(0x181648u), // [ 21] own_row
    SOff(0x181650u), // [ 22] edit_buf
    SVal(0x00000001u), // [ 23] const
};

constexpr ShareEntry k_skel_pal_share[3] = {
    SOff(0x173914u), // [  0] dbg_pal_skipped
    SOff(0x173924u), // [  1] dbg_pal_calls
    SOff(0x173928u), // [  2] dbg_pal_room
};

constexpr ShareEntry k_arena_rt_share[114] = {
    SOff(0x0A9950u), // [  0] arena_lists
    SOff(0x0A9954u), // [  1] arena_close
    SOff(0x2A2E40u), // [  2] arena_set_mesh
    SOff(0x2A2E44u), // [  3] arena_set_pal
    SOff(0x0A9958u), // [  4] arena_set_z
    SOff(0x2A2E48u), // [  5] arena_set_n
    SOff(0x2A2E4Cu), // [  6] arena_set_built
    SOff(0x2A2E50u), // [  7] arena_no_table
    SOff(0x2A2E60u), // [  8] arena_set_parts
    SOff(0x2A3B60u), // [  9] arena_zone_q
    SOff(0x2A3B64u), // [ 10] arena_floor_zones
    SOff(0x2A3B68u), // [ 11] arena_zone_look
    SOff(0x2A3B6Cu), // [ 12] look_list
    SOff(0x0A995Cu), // [ 13] arena_zone_top
    SOff(0x0A9960u), // [ 14] arena_zone_t28
    SOff(0x0A9964u), // [ 15] arena_zone_t30
    SOff(0x0A9968u), // [ 16] arena_zone_aisle
    SOff(0x0A996Cu), // [ 17] arena_zone_plane
    SOff(0x0A9970u), // [ 18] arena_rec_top
    SOff(0x0A9974u), // [ 19] arena_brk_at
    SOff(0x0A9978u), // [ 20] arena_brk_val
    SOff(0x0A997Cu), // [ 21] arena_brk_zone
    SOff(0x2A3BECu), // [ 22] brk_dummy
    SOff(0x0A9980u), // [ 23] arena_zone_fix
    SOff(0x2A3BF0u), // [ 24] dbg_arena_builds
    SOff(0x0A99A0u), // [ 25] arena_font_tab
    SOff(0x0A99A4u), // [ 26] arena_close_tab
    SOff(0x0A99A8u), // [ 27] arena_table
    SOff(0x0A99ACu), // [ 28] arena_fx_tab
    SOff(0x0A99B0u), // [ 29] arena_vs_ptrs
    SOff(0x0A99B4u), // [ 30] arena_vs_a
    SOff(0x0A99B8u), // [ 31] arena_vs_b
    SOff(0x0A99BCu), // [ 32] arena_arrive
    SOff(0x092DF8u), // [ 33] walls_vars
    SOff(0x092E30u), // [ 34] build_vars
    SOff(0x092E7Cu), // [ 35] ringstage_maps
    SOff(0x2A3BF4u), // [ 36] xfont10
    SOff(0x2A3CF8u), // [ 37] xclose30
    SOff(0x2A3E80u), // [ 38] xvs_ptr10
    SOff(0x2A4088u), // [ 39] xvs_own
    SOff(0x2A425Cu), // [ 40] xvs_a70
    SOff(0x2A5094u), // [ 41] xvs_b70
    SOff(0x2A5ED0u), // [ 42] xblock
    SOff(0x2C6E20u), // [ 43] gclose5
    SVal(0x0000000Du), // [ 44] const
    SVal(0x00000007u), // [ 45] const
    SOff(0x092E90u), // [ 46] xarena_page_order
    SOff(0x092E9Eu), // [ 47] xarena_truss_pal
    SOff(0x092F20u), // [ 48] xarena_label_file
    SOff(0x092F3Au), // [ 49] xarena_preview_file
    SOff(0x092F54u), // [ 50] xarena_backdrop_file
    SOff(0x092F6Eu), // [ 51] xraw_set_mesh
    SOff(0x092FB8u), // [ 52] xraw_set_pal
    SVal(0x00000025u), // [ 53] const
    SVal(0x0000000Fu), // [ 54] const
    SVal(0x00000010u), // [ 55] const
    SOff(0x093002u), // [ 56] xraw_fist_tex
    SOff(0x09D53Eu), // [ 57] xraw_fist_pal
    SVal(0x0000000Au), // [ 58] const
    SOff(0x095044u), // [ 59] xstage_mesh
    SOff(0x09506Cu), // [ 60] xstage_pal
    SOff(0x095094u), // [ 61] xstage_n
    SOff(0x0950A8u), // [ 62] xstage5_close_mesh
    SOff(0x0950ACu), // [ 63] xstage5_close_pal
    SVal(0x00000002u), // [ 64] const
    SOff(0x0950B0u), // [ 65] xarena_font
    SOff(0x0950CAu), // [ 66] xarena_close_bytes
    SOff(0x09DA88u), // [ 67] xtable_block
    SOff(0x0950F4u), // [ 68] xfx_tab
    SOff(0x09F188u), // [ 69] xvs_struct
    SOff(0x095128u), // [ 70] xvs_rows_a
    SOff(0x095144u), // [ 71] xvs_rows_b
    SVal(0x00000017u), // [ 72] const
    SOff(0x095160u), // [ 73] xwalls
    SVal(0x0000000Du), // [ 74] const
    SOff(0x0A04F8u), // [ 75] xring_logo
    SOff(0x0A0546u), // [ 76] xring_apron_mesh
    SOff(0x0A0616u), // [ 77] xring_apron_mesh_cage
    SOff(0x0A06E6u), // [ 78] xring_apron_pal
    SOff(0x0A07B6u), // [ 79] xring_floor_mesh
    SOff(0x0A081Eu), // [ 80] xring_floor_pal
    SOff(0x0A0852u), // [ 81] xring_barricade_mesh
    SOff(0x0A0956u), // [ 82] xring_barricade_pal
    SOff(0x0A0A5Au), // [ 83] xring_corner_mesh
    SOff(0x0A0AF6u), // [ 84] xring_corner_pal
    SOff(0x0A0B44u), // [ 85] xring_stands_mesh
    SOff(0x0A0CCAu), // [ 86] xring_stands_pal_a
    SOff(0x0A0E50u), // [ 87] xring_g1_mesh
    SOff(0x0A0E9Eu), // [ 88] xring_g1_pal_a
    SOff(0x0A0EECu), // [ 89] xring_g1_pal_b
    SOff(0x0A0F3Au), // [ 90] xring_g2_mesh
    SOff(0x0A1024u), // [ 91] xring_g2_pal_a
    SOff(0x0A110Eu), // [ 92] xring_g2_pal_b
    SOff(0x0A11F8u), // [ 93] xring_g3_mesh
    SOff(0x0A1434u), // [ 94] xring_g3_pal_a
    SOff(0x0A1670u), // [ 95] xring_g3_pal_b
    SOff(0x0A18ACu), // [ 96] xring_g4_mesh
    SOff(0x0A1AE8u), // [ 97] xring_g4_pal_a
    SOff(0x0A1D24u), // [ 98] xring_g4_pal_b
    SOff(0x0A1F60u), // [ 99] xring_upper_mesh
    SOff(0x0A1F7Au), // [100] xring_upper_pal
    SOff(0x0A1F94u), // [101] xring_truss_mesh
    SOff(0x0A2016u), // [102] xring_rope_rgb
    SOff(0x0A20B2u), // [103] xring_table
    SOff(0x0A20C0u), // [104] xring_set_n
    SOff(0x0A20DAu), // [105] xring_set_mesh
    SOff(0x0A234Au), // [106] xring_set_pal
    SVal(0x00000030u), // [107] const
    SOff(0x09FB38u), // [108] xclose_mesh
    SOff(0x0A0018u), // [109] xclose_pal
    SOff(0x09FA4Cu), // [110] xclose_n
    SOff(0x09FA68u), // [111] xclose_place
    SVal(0x00000060u), // [112] const
    SOff(0x0951BCu), // [113] game_preview0
};

constexpr ShareEntry k_tron_share[27] = {
    SOff(0x0A9940u), // [  0] tron_live
    SOff(0x0A9944u), // [  1] tron_screens
    SOff(0x2A0B20u), // [  2] dbg_tron
    SOff(0x2A0B60u), // [  3] dbg_tron_any
    SOff(0x2A0B64u), // [  4] dbg_zclears
    SOff(0x2A0B68u), // [  5] dbg_zfill
    SOff(0x2A0B00u), // [  6] tron_v
    SOff(0x2A0B04u), // [  7] vid_k
    SOff(0x2A0B08u), // [  8] vid_left
    SOff(0x2A0B0Cu), // [  9] vid_ready
    SOff(0x2A0B10u), // [ 10] music_on
    SOff(0x2A0B14u), // [ 11] native_bits
    SOff(0x2A0B18u), // [ 12] ring_song_bits
    SOff(0x2A0B6Cu), // [ 13] tron_stop_fade
    SOff(0x2A0B1Cu), // [ 14] story_v
    SOff(0x0A9948u), // [ 15] story_a
    SOff(0x2A0BE8u), // [ 16] hc_vp_all
    SOff(0x2A0C28u), // [ 17] hc_vp_in
    SOff(0x2A0C68u), // [ 18] hc_item_of
    SOff(0x0929C0u), // [ 19] tron_panels
    SVal(0x0000002Du), // [ 20] const
    SOff(0x2A2C68u), // [ 21] tron_scratch_t
    SVal(0x00000000u), // [ 22] const
    SVal(0x00000000u), // [ 23] const
    SVal(0x00000000u), // [ 24] const
    SVal(0x00000000u), // [ 25] const
    SVal(0x00000000u), // [ 26] const
};

constexpr ShareEntry k_teams_share[39] = {
    SOff(0x2C9C40u), // [  0] tm+0x280
    SOff(0x2C9C48u), // [  1] tm+0x288
    SOff(0x2C9C50u), // [  2] tm+0x290
    SOff(0x2C99C0u), // [  3] tm
    SOff(0x2C9D68u), // [  4] dbg_rb_calls
    SOff(0x2C9D6Cu), // [  5] dbg_rb_spared
    SOff(0x2C9D70u), // [  6] dbg_ho_steps
    SOff(0x2C9D74u), // [  7] dbg_ho_kept
    SOff(0x2C9C4Cu), // [  8] tm+0x28C
    SOff(0x2C9C68u), // [  9] tm+0x2A8
    SOff(0x2C9C64u), // [ 10] tm+0x2A4
    SOff(0x2C9CE0u), // [ 11] tm+0x320
    SOff(0x2C9CDCu), // [ 12] tm+0x31C
    SOff(0x2C9C54u), // [ 13] tm+0x294
    SOff(0x2C9C5Cu), // [ 14] tm+0x29C
    SOff(0x2C99E0u), // [ 15] tm+0x20
    SOff(0x2C9A00u), // [ 16] tm+0x40
    SOff(0x2C9A80u), // [ 17] tm+0xC0
    SOff(0x2C9AA0u), // [ 18] tm+0xE0
    SOff(0x2C9AC0u), // [ 19] tm+0x100
    SOff(0x2C9C6Cu), // [ 20] tm+0x2AC
    SOff(0x2C9C78u), // [ 21] tm+0x2B8
    SOff(0x2C9C80u), // [ 22] tm+0x2C0
    SOff(0x2C9C94u), // [ 23] tm+0x2D4
    SOff(0x2C9C7Cu), // [ 24] tm+0x2BC
    SOff(0x2C9C9Cu), // [ 25] tm+0x2DC
    SOff(0x2C9CC8u), // [ 26] tm+0x308
    SOff(0x2C9CD8u), // [ 27] tm+0x318
    SOff(0x2C9CCCu), // [ 28] tm+0x30C
    SOff(0x2C9CD0u), // [ 29] tm+0x310
    SOff(0x2C9924u), // [ 30] sv_sole
    SOff(0x2C9920u), // [ 31] sv_result
    SOff(0x2C9928u), // [ 32] sv_caption_text
    SOff(0x2C9968u), // [ 33] sv_sole_name
    SOff(0x2C9D90u), // [ 34] dbg_rt_calls
    SOff(0x2C9D98u), // [ 35] dbg_tl_calls
    SOff(0x2C9D9Cu), // [ 36] dbg_tl_dropped
    SOff(0x2C9DA0u), // [ 37] dbg_tl_partner
    SVal(0x00000000u), // [ 38] const
};

constexpr ShareEntry k_tm_rt_share[63] = {
    SOff(0x2C9C40u), // [  0] tm+0x280
    SOff(0x2C9C48u), // [  1] tm+0x288
    SOff(0x2C9C50u), // [  2] tm+0x290
    SOff(0x2C99C0u), // [  3] tm
    SOff(0x2C9D68u), // [  4] dbg_rb_calls
    SOff(0x2C9D6Cu), // [  5] dbg_rb_spared
    SOff(0x2C9D70u), // [  6] dbg_ho_steps
    SOff(0x2C9D74u), // [  7] dbg_ho_kept
    SOff(0x2C9C4Cu), // [  8] tm+0x28C
    SOff(0x2C9C68u), // [  9] tm+0x2A8
    SOff(0x2C9C64u), // [ 10] tm+0x2A4
    SOff(0x2C9CE0u), // [ 11] tm+0x320
    SOff(0x2C9CDCu), // [ 12] tm+0x31C
    SOff(0x2C9C54u), // [ 13] tm+0x294
    SOff(0x2C9C5Cu), // [ 14] tm+0x29C
    SOff(0x2C99E0u), // [ 15] tm+0x20
    SOff(0x2C9A00u), // [ 16] tm+0x40
    SOff(0x2C9A80u), // [ 17] tm+0xC0
    SOff(0x2C9AA0u), // [ 18] tm+0xE0
    SOff(0x2C9AC0u), // [ 19] tm+0x100
    SOff(0x2C9C6Cu), // [ 20] tm+0x2AC
    SOff(0x2C9C78u), // [ 21] tm+0x2B8
    SOff(0x2C9C80u), // [ 22] tm+0x2C0
    SOff(0x2C9C94u), // [ 23] tm+0x2D4
    SOff(0x2C9C7Cu), // [ 24] tm+0x2BC
    SOff(0x2C9C9Cu), // [ 25] tm+0x2DC
    SOff(0x2C9CC8u), // [ 26] tm+0x308
    SOff(0x2C9CD8u), // [ 27] tm+0x318
    SOff(0x2C9CCCu), // [ 28] tm+0x30C
    SOff(0x2C9CD0u), // [ 29] tm+0x310
    SOff(0x2C9924u), // [ 30] sv_sole
    SOff(0x2C9920u), // [ 31] sv_result
    SOff(0x2C9D90u), // [ 32] dbg_rt_calls
    SOff(0x2C9D98u), // [ 33] dbg_tl_calls
    SOff(0x2C9D9Cu), // [ 34] dbg_tl_dropped
    SOff(0x2C9CB0u), // [ 35] tm+0x2F0
    SOff(0x2C9D38u), // [ 36] tm_pending_n
    SOff(0x2C9D3Cu), // [ 37] tm_pending_elim
    SOff(0x2C9D40u), // [ 38] teams_trace
    SOff(0x2C9D78u), // [ 39] qa_sv_p1
    SOff(0x2C9D7Cu), // [ 40] qa_tag_reach
    SOff(0x2C9D80u), // [ 41] qa_apron
    SOff(0x2C9D88u), // [ 42] dbg_taunt_kept
    SOff(0x2C9D8Cu), // [ 43] dbg_taunt_dropped
    SOff(0x2C9D84u), // [ 44] qa_sv_taunt_stock
    SOff(0x2C9F48u), // [ 45] tm_rt_scratch
    SOff(0x0D2DA0u), // [ 46] sv_size
    SOff(0x2C9D44u), // [ 47] sv_pick
    SOff(0x2C9D48u), // [ 48] sv_pick_b
    SOff(0x2C9D34u), // [ 49] sv_armed
    SOff(0x2C9D4Cu), // [ 50] sv_rules_word
    SOff(0x2C9D50u), // [ 51] sv_rules_set
    SOff(0x2C9D54u), // [ 52] dbg_sv_rules
    SOff(0x2C9D58u), // [ 53] dbg_sv_rules_qa
    SOff(0x2C9D5Cu), // [ 54] dbg_sv_boxes
    SOff(0x2C9D60u), // [ 55] dbg_sv_panel_calls
    SOff(0x2C9D64u), // [ 56] dbg_sv_panel_last
    SOff(0x2CA008u), // [ 57] sv_box_frame
    SOff(0x2CA108u), // [ 58] sv_box_photo
    SOff(0x2CA208u), // [ 59] sv_box_mark
    SOff(0x2CA308u), // [ 60] sv_box_idle
    SVal(0x00000000u), // [ 61] const
    SOff(0x2C9D94u), // [ 62] dbg_pm_calls
};

constexpr ShareEntry k_lj_share[30] = {
    SOff(0x2C97A8u), // [  0] lj_live
    SOff(0x2C97D4u), // [  1] lumberjack_cam
    SOff(0x2C9870u), // [  2] lj_kind
    SOff(0x2C9798u), // [  3] lj_c
    SOff(0x2C9874u), // [  4] q_drawn_bad
    SOff(0x2C97A0u), // [  5] q_caption
    SOff(0x2C97ACu), // [  6] qa_lj_out
    SOff(0x2C97B0u), // [  7] qa_lj_esc
    SOff(0x0D2D90u), // [  8] qa_lj_brawl
    SOff(0x2C97B4u), // [  9] qa_lj_p1
    SOff(0x2C97B8u), // [ 10] qa_lj_trace
    SOff(0x2C97BCu), // [ 11] qa_lj_behind
    SOff(0x2C97C4u), // [ 12] qa_lj_cam
    SVal(0x00000000u), // [ 13] const
    SVal(0x00000000u), // [ 14] const
    SVal(0x00000000u), // [ 15] const
    SVal(0x00000000u), // [ 16] const
    SVal(0x00000000u), // [ 17] const
    SOff(0x2C9878u), // [ 18] lj_n
    SOff(0x2C9794u), // [ 19] lj_qa_n
    SOff(0x2C9790u), // [ 20] lj_armed
    SOff(0x0D2D80u), // [ 21] lj_count
    SOff(0x2C97A4u), // [ 22] lj_pick
    SOff(0x2C979Cu), // [ 23] lj_variant
    SOff(0x0D2D84u), // [ 24] lj_m_count
    SOff(0x0D2D88u), // [ 25] lj_m_pick
    SOff(0x0D2D8Cu), // [ 26] lj_m_variant
    SOff(0x2C97C0u), // [ 27] qa_lj_set
    SVal(0x00000000u), // [ 28] const
    SOff(0x2C9880u), // [ 29] lj_scratch
};

constexpr ShareEntry k_story_share[69] = {
    SOff(0x181730u), // [  0] st_label
    SOff(0x18184Cu), // [  1] pk
    SOff(0x181850u), // [  2] ph
    SOff(0x181854u), // [  3] pk_strings
    SOff(0x181858u), // [  4] pk_x
    SOff(0x181878u), // [  5] pk_xn
    SOff(0x181898u), // [  6] exp_id
    SOff(0x1818C8u), // [  7] exp_buf
    SOff(0x1836C8u), // [  8] exp_next
    SOff(0x1836CCu), // [  9] st_vseed
    SOff(0x08D610u), // [ 10] off_0x08D610
    SVal(0x00000018u), // [ 11] const
    SVal(0x00000140u), // [ 12] const
    SVal(0x00000018u), // [ 13] const
    SOff(0x2C9790u), // [ 14] lj_armed
    SOff(0x2C9794u), // [ 15] lj_qa_n
    SOff(0x2C9798u), // [ 16] lj_c
    SOff(0x0D2D8Cu), // [ 17] lj_m_variant
    SOff(0x2C979Cu), // [ 18] lj_variant
    SOff(0x2C97A0u), // [ 19] q_caption
    SOff(0x0A25BAu), // [ 20] lj_cap_single
    SOff(0x0A25CBu), // [ 21] lj_cap_triple
    SOff(0x0A25E4u), // [ 22] lj_cap_tag
    SOff(0x2C9920u), // [ 23] sv_result
    SOff(0x2C9924u), // [ 24] sv_sole
    SOff(0x2C9928u), // [ 25] sv_caption_text
    SOff(0x2C9968u), // [ 26] sv_sole_name
    SOff(0x2C9980u), // [ 27] sv_result_text
    SOff(0x2C9C40u), // [ 28] tm+0x280
    SOff(0x2C9C4Cu), // [ 29] tm+0x28C
    SOff(0x2C9D34u), // [ 30] sv_armed
    SOff(0x2C9D38u), // [ 31] tm_pending_n
    SOff(0x2C9D3Cu), // [ 32] tm_pending_elim
    SOff(0x0A25FBu), // [ 33] sv_cap_default
    SOff(0x0E7F0Cu), // [ 34] bs_on
    SOff(0x0F6E74u), // [ 35] seat_probe
    SOff(0x1836D0u), // [ 36] st_tron_v
    SOff(0x1836D4u), // [ 37] pk_nodes
    SOff(0x1836D8u), // [ 38] pk_parts
    SOff(0x1836DCu), // [ 39] pk_scenes
    SOff(0x1836E0u), // [ 40] pk_cmds
    SOff(0x1836E4u), // [ 41] pk_branches
    SOff(0x1836E8u), // [ 42] pk_conds
    SOff(0x1836ECu), // [ 43] pk_sets
    SOff(0x1836F0u), // [ 44] pk_vars
    SOff(0x1836F4u), // [ 45] pk_roles
    SOff(0x1836F8u), // [ 46] pk_xarena
    SOff(0x1836FCu), // [ 47] st_armed
    SOff(0x183700u), // [ 48] st_launch_vi
    SOff(0x183704u), // [ 49] st_var
    SOff(0x0A9934u), // [ 50] st_seed
    SOff(0x183784u), // [ 51] dbg_story_cast
    SOff(0x0A9930u), // [ 52] dbg_story_branch
    SOff(0x18378Cu), // [ 53] dbg_story_scene
    SOff(0x183790u), // [ 54] st_res
    SOff(0x183794u), // [ 55] st_how
    SOff(0x183795u), // [ 56] so_latch
    SOff(0x183998u), // [ 57] st_rec (4-byte aligned for StoryBranchView u16 reads)
    SOff(0x1839A0u), // [ 58] st_retry_node
    SOff(0x1839A2u), // [ 59] st_retries
    SVal(0x00000014u), // [ 60] const
    SOff(0x0A98F4u), // [ 61] rm_qa
    SOff(0x2A0B1Cu), // [ 62] story_v
    SOff(0x0A9948u), // [ 63] story_a
    SOff(0x2A0B00u), // [ 64] tron_v
    SOff(0x2A0B04u), // [ 65] vid_k
    SOff(0x2A0B08u), // [ 66] vid_left
    SOff(0x2A0B0Cu), // [ 67] vid_ready
    SVal(0x00000000u), // [ 68] const
};

constexpr ShareEntry k_story_rt_share[32] = {
    SOff(0x18184Cu), // [  0] pk
    SOff(0x181850u), // [  1] ph
    SOff(0x1836D4u), // [  2] pk_nodes
    SOff(0x1836D8u), // [  3] pk_parts
    SOff(0x1836DCu), // [  4] pk_scenes
    SOff(0x1836E0u), // [  5] pk_cmds
    SOff(0x1836E4u), // [  6] pk_branches
    SOff(0x1836E8u), // [  7] pk_conds
    SOff(0x1836ECu), // [  8] pk_sets
    SOff(0x1836F0u), // [  9] pk_vars
    SOff(0x1836F4u), // [ 10] pk_roles
    SOff(0x1836F8u), // [ 11] pk_xarena
    SOff(0x181854u), // [ 12] pk_strings
    SOff(0x181858u), // [ 13] pk_x
    SOff(0x181878u), // [ 14] pk_xn
    SOff(0x181898u), // [ 15] exp_id
    SOff(0x1836CCu), // [ 16] st_vseed
    SOff(0x1836FCu), // [ 17] st_armed
    SOff(0x183700u), // [ 18] st_launch_vi
    SOff(0x183704u), // [ 19] st_var
    SOff(0x0A9934u), // [ 20] st_seed
    SOff(0x183784u), // [ 21] dbg_story_cast
    SOff(0x18378Cu), // [ 22] dbg_story_scene
    SOff(0x183794u), // [ 23] st_how
    SOff(0x2A09B0u), // [ 24] dbg_story_installs
    SOff(0x2A09B4u), // [ 25] dbg_story_ninst
    SOff(0x2A09B8u), // [ 26] dbg_story_ms
    SOff(0x2A0A40u), // [ 27] story_rt_scratch_wl
    SOff(0x1A09B0u), // [ 28] rt_pack_shared
    SVal(0x00100000u), // [ 29] const
    SOff(0x08D614u), // [ 30] story_packs
    SVal(0x00000004u), // [ 31] const
};

constexpr ShareEntry k_var_share[9] = {
    SOff(0x173650u), // [  0] dbg_variant_rows
    SOff(0x173654u), // [  1] dbg_variant_random
    SOff(0x173658u), // [  2] dbg_variant_landed
    SOff(0x173690u), // [  3] fn_text_buf
    SVal(0x00000000u), // [  4] const
    SVal(0x00000000u), // [  5] const
    SVal(0x00000000u), // [  6] const
    SVal(0x00000000u), // [  7] const
    SVal(0x00000000u), // [  8] const
};

constexpr ShareEntry k_save_share[15] = {
    SOff(0x2A0A60u), // [  0] dbg_save_writes
    SOff(0x2A0A64u), // [  1] dbg_save_cleaned
    SOff(0x2A0A68u), // [  2] dbg_sidecar_out
    SOff(0x2A0A6Cu), // [  3] dbg_sidecar_in
    SOff(0x2A0AB8u), // [  4] save_qa_names
    SVal(0x00000000u), // [  5] const
    SVal(0x00000000u), // [  6] const
    SVal(0x00000000u), // [  7] const
    SVal(0x00000000u), // [  8] const
    SVal(0x00000000u), // [  9] const
    SVal(0x00000000u), // [ 10] const
    SVal(0x00000000u), // [ 11] const
    SVal(0x00000000u), // [ 12] const
    SVal(0x00000000u), // [ 13] const
    SVal(0x00000000u), // [ 14] const
};

constexpr ShareEntry k_slots_share[8] = {
    SOff(0x2C9760u), // [  0] ms_live
    SVal(0x00000000u), // [  1] const
    SVal(0x00000000u), // [  2] const
    SVal(0x00000000u), // [  3] const
    SVal(0x00000000u), // [  4] const
    SVal(0x00000000u), // [  5] const
    SVal(0x00000000u), // [  6] const
    SVal(0x00000000u), // [  7] const
};

constexpr ShareEntry k_rumble_share[15] = {
    SOff(0x0E5DB0u), // [  0] rr_mode
    SOff(0x0E5DF4u), // [  1] rr_due
    SOff(0x0E5DF8u), // [  2] dbg_rr_kept_out
    SOff(0x0A96ACu), // [  3] rr_cont_on
    SOff(0x0E5DFCu), // [  4] mode_running
    SOff(0x0E5E00u), // [  5] active
    SOff(0x0E5E08u), // [  6] game_mode
    SOff(0x0E5E0Cu), // [  7] sp_kind
    SOff(0x0E5E10u), // [  8] reg_cont
    SOff(0x0A96B0u), // [  9] rr_reelim_slot
    SOff(0x0E5E90u), // [ 10] rr_reelim_time
    SOff(0x0E5E94u), // [ 11] rr_players_over
    SOff(0x0E5E98u), // [ 12] flight_n
    SOff(0x0E5E9Cu), // [ 13] frame_no
    SVal(0x00000000u), // [ 14] const
};

constexpr ShareEntry k_logic_rt_share[32] = {
    SOff(0x0E5DB0u), // [  0] rr_mode
    SOff(0x0E5F28u), // [  1] qa_area_trace
    SOff(0x0E5F2Cu), // [  2] qa_outfight
    SOff(0x0E5F30u), // [  3] qa_of_a
    SOff(0x0A96C0u), // [  4] qa_of_b
    SOff(0x0E5F34u), // [  5] qa_of_wx
    SOff(0x0E5F38u), // [  6] qa_of_stage
    SOff(0x0E5F3Cu), // [  7] qa_void_off
    SOff(0x0E5F40u), // [  8] dbg_void_drops
    SOff(0x181600u), // [  9] dbg_place_kept
    SOff(0x0E5F44u), // [ 10] qa_table
    SOff(0x0E5F48u), // [ 11] qa_headgrab
    SOff(0x0E5F4Cu), // [ 12] qa_pspecial
    SOff(0x0E5F50u), // [ 13] qa_ringstage
    SOff(0x0E5F54u), // [ 14] qa_bs
    SOff(0x0E5F58u), // [ 15] qa_fslot
    SOff(0x0E5F5Cu), // [ 16] qa_ffrom
    SOff(0x0E5F60u), // [ 17] qa_fto
    SOff(0x0E5F64u), // [ 18] qa_fas
    SOff(0x0E5F68u), // [ 19] qa_fcycle
    SOff(0x0E5F6Cu), // [ 20] qa_fsub
    SOff(0x0E5F70u), // [ 21] qa_forced
    SOff(0x0E5F74u), // [ 22] qa_last_entry
    SOff(0x0E5F78u), // [ 23] dbg_legdrops
    SOff(0x0E5F7Cu), // [ 24] qa_bs_tries
    SOff(0x0E5F80u), // [ 25] qa_bs_grabs
    SOff(0x0E5F84u), // [ 26] qa_bs_held
    SOff(0x0E5F88u), // [ 27] qa_stage
    SOff(0x0A96C4u), // [ 28] port_player
    SOff(0x1816B0u), // [ 29] qa_cam
    SOff(0x0E5F90u), // [ 30] logic_rt_scratch
    SOff(0x2C9908u), // [ 31] qa_gr_words
};

constexpr ShareEntry k_logic_menus_share[67] = {
    SOff(0x0E6C34u), // [  0] dbg_no_load_route
    SOff(0x0A973Cu), // [  1] sfx_pending
    SOff(0x0E6C38u), // [  2] list_on
    SOff(0x0E6C3Cu), // [  3] list_top
    SOff(0x0A9740u), // [  4] list_pick_pending
    SOff(0x0E6C40u), // [  5] list_back_pending
    SOff(0x0A9744u), // [  6] list_why
    SOff(0x0A9710u), // [  7] custom_story
    SOff(0x0E6ADCu), // [  8] custom_launch
    SOff(0x0E6AD8u), // [  9] sp_custom
    SOff(0x0D2DD8u), // [ 10] story_tex
    SOff(0x0E6C44u), // [ 11] story_tex_ok
    SOff(0x000030u), // [ 12] label_custom_story
    SOff(0x0018C0u), // [ 13] label_survivor
    SOff(0x007B00u), // [ 14] label_lj_count
    SOff(0x0E6A38u), // [ 15] dbg_list_label
    SOff(0x0E6C64u), // [ 16] card_defs
    SOff(0x0E6CA8u), // [ 17] dbg_passive
    SOff(0x0E6CB0u), // [ 18] menus_block
    SOff(0x0D2DA0u), // [ 19] sv_size
    SOff(0x2C9D44u), // [ 20] sv_pick
    SOff(0x2C9D48u), // [ 21] sv_pick_b
    SOff(0x0D2D80u), // [ 22] lj_count
    SOff(0x2C97A4u), // [ 23] lj_pick
    SOff(0x2C979Cu), // [ 24] lj_variant
    SOff(0x0E5EA0u), // [ 25] fast_getup
    SOff(0x0E6EB0u), // [ 26] sv_menu
    SOff(0x0E6EB4u), // [ 27] lj_menu
    SOff(0x0A9748u), // [ 28] mp_lj_row
    SOff(0x0A974Cu), // [ 29] mp_sv_row
    SOff(0x0E6EB8u), // [ 30] lj_row_shown
    SOff(0x0E6EBCu), // [ 31] sv_row_shown
    SOff(0x0A9750u), // [ 32] sv_mc
    SOff(0x0E6EC0u), // [ 33] sv_mp
    SOff(0x0A9754u), // [ 34] lj_mc
    SOff(0x0E6EC4u), // [ 35] lj_mp
    SOff(0x0E6EC8u), // [ 36] dbg_lj_reg
    SOff(0x0E6ECCu), // [ 37] dbg_sv_reg
    SOff(0x0A9704u), // [ 38] unlock_all
    SOff(0x0E6ED0u), // [ 39] card_confirmed
    SOff(0x0E6ED4u), // [ 40] scr_stable
    SOff(0x0E6ED8u), // [ 41] card_tally
    SOff(0x0A9680u), // [ 42] dbg_card_next
    SOff(0x0E6EDCu), // [ 43] inject_bits
    SOff(0x0E6EE0u), // [ 44] inject_frames
    SOff(0x0A971Cu), // [ 45] arcade_speed
    SOff(0x0A9720u), // [ 46] speed_boost
    SOff(0x0E6EE4u), // [ 47] dbg_match_steps
    SOff(0x0E6EE8u), // [ 48] dbg_match_extra
    SOff(0x0E6AD0u), // [ 49] goal
    SOff(0x0E6AECu), // [ 50] leave_fast
    SOff(0x0E6EECu), // [ 51] goal_wait
    SOff(0x0A9724u), // [ 52] short_menus
    SOff(0x0E6ACCu), // [ 53] phase
    SOff(0x0E5E08u), // [ 54] game_mode
    SOff(0x0A9758u), // [ 55] cont_player
    SOff(0x0E5E9Cu), // [ 56] frame_no
    SOff(0x0E6A40u), // [ 57] qa_modes
    SOff(0x0E6EF0u), // [ 58] qa_press_start_ok
    SOff(0x0E6EF4u), // [ 59] qa_ps_shown
    SOff(0x0E6EF8u), // [ 60] says
    SOff(0x0E6F40u), // [ 61] n_says
    SOff(0x0E62D4u), // [ 62] qa_on
    SOff(0x0E696Cu), // [ 63] qa_rules
    SOff(0x0E6F44u), // [ 64] dbg_rumble_rules_default
    SOff(0x0E7CC0u), // [ 65] dbg_no_rumble_ai
    SOff(0x0E6F48u), // [ 66] logic_menus_scratch
};

constexpr ShareEntry k_logic_rumble_share[73] = {
    SOff(0x0A96CCu), // [  0] rng_state
    SOff(0x0E5E9Cu), // [  1] frame_no
    SOff(0x0E5E98u), // [  2] flight_n
    SOff(0x0E5DB0u), // [  3] rr_mode
    SOff(0x0E617Cu), // [  4] rr_called
    SOff(0x0E5DF4u), // [  5] rr_due
    SOff(0x0E6180u), // [  6] rr_last_call
    SOff(0x0E6184u), // [  7] rr_model
    SOff(0x0E61C4u), // [  8] rr_rebuild
    SOff(0x0E61C8u), // [  9] rr_rest
    SOff(0x0E6228u), // [ 10] rr_rest_a
    SOff(0x0E6258u), // [ 11] rr_rest_b
    SOff(0x0E6288u), // [ 12] rr_rest_n
    SOff(0x0E628Cu), // [ 13] rr_kept
    SOff(0x0E6290u), // [ 14] rr_next_cap
    SOff(0x0E6294u), // [ 15] rr_num_offset
    SOff(0x0E6298u), // [ 16] rr_time0
    SOff(0x0E629Cu), // [ 17] rr_player_out
    SOff(0x0E5E10u), // [ 18] reg_cont
    SOff(0x0E5E94u), // [ 19] rr_players_over
    SOff(0x0A96B0u), // [ 20] rr_reelim_slot
    SOff(0x0E5E90u), // [ 21] rr_reelim_time
    SOff(0x0E62A0u), // [ 22] rr_restore_due
    SOff(0x0E62A4u), // [ 23] rr_walk_in
    SOff(0x0A96D0u), // [ 24] rr_walk_slot
    SOff(0x0E62A8u), // [ 25] rr_walk_rule
    SOff(0x0A96D4u), // [ 26] rr_back_slot
    SOff(0x0E62ACu), // [ 27] dbg_rr_interval
    SOff(0x0E62B0u), // [ 28] dbg_back_in
    SOff(0x0E62B4u), // [ 29] gm_on
    SOff(0x0E62B8u), // [ 30] gm_live
    SOff(0x0A96D8u), // [ 31] gm_size
    SOff(0x0A96DCu), // [ 32] gm_ring
    SOff(0x0A96E0u), // [ 33] gm_interval
    SOff(0x0E62BCu), // [ 34] gm_start4
    SOff(0x0A96E4u), // [ 35] gm_page_index
    SOff(0x0A96E8u), // [ 36] rumble_size
    SOff(0x0A96ECu), // [ 37] rumble_interval
    SOff(0x0A96F0u), // [ 38] rumble_ring
    SOff(0x0E62C0u), // [ 39] rumble_start4
    SOff(0x0A96F4u), // [ 40] rumble_no_women
    SOff(0x0A96F8u), // [ 41] rules_preset_on
    SOff(0x0A96ACu), // [ 42] rr_cont_on
    SOff(0x0E5DFCu), // [ 43] mode_running
    SOff(0x0E5E00u), // [ 44] active
    SOff(0x0E5E08u), // [ 45] game_mode
    SOff(0x0E5E0Cu), // [ 46] sp_kind
    SOff(0x0E62C4u), // [ 47] sp_pick
    SOff(0x0E62C6u), // [ 48] sp_costume
    SOff(0x0E62C8u), // [ 49] match_lost
    SOff(0x0E62D0u), // [ 50] sp_caught
    SOff(0x0E62D4u), // [ 51] qa_on
    SOff(0x0E62D8u), // [ 52] qa_arena
    SOff(0x0E62DCu), // [ 53] qa_rr_first
    SOff(0x0E62E0u), // [ 54] qa_rr_folders
    SOff(0x0E62E4u), // [ 55] qa_rr_ports
    SOff(0x0E62E8u), // [ 56] qa_rr_ring
    SOff(0x0E62ECu), // [ 57] qa_rr_ring_first
    SOff(0x0E62F0u), // [ 58] qa_done
    SOff(0x155030u), // [ 59] roster_pages_tab
    SOff(0x0A98F0u), // [ 60] roster_pages_n
    SOff(0x173628u), // [ 61] roster_pages_flags
    SOff(0x000000u), // [ 62] roster_id
    SOff(0x0E62F4u), // [ 63] number_by_one
    SOff(0x0E62F8u), // [ 64] np_rows_on
    SOff(0x0E62FCu), // [ 65] np_rows_up
    SOff(0x0E6300u), // [ 66] np_defs
    SOff(0x0E33D8u), // [ 67] np_cap_tex
    SOff(0x000030u), // [ 68] label_custom_story
    SOff(0x0E63C8u), // [ 69] dbg_number_setups
    SOff(0x0E63CCu), // [ 70] dbg_story_tex
    SVal(0x00000000u), // [ 71] const
    SOff(0x0E63D0u), // [ 72] logic_rumble_scratch
};

constexpr ShareEntry k_logic_core_share[273] = {
    SOff(0x0E6ACCu), // [  0] phase
    SOff(0x0E73D4u), // [  1] phase_frames
    SOff(0x0E5E9Cu), // [  2] frame_no
    SOff(0x0E73D8u), // [  3] credits
    SOff(0x0E73DCu), // [  4] booted
    SOff(0x0E73E0u), // [  5] last_vi
    SOff(0x0E73E4u), // [  6] credit_flash
    SOff(0x0E5E00u), // [  7] active
    SOff(0x0A96C4u), // [  8] port_player
    SOff(0x0E5E08u), // [  9] game_mode
    SOff(0x0E73E8u), // [ 10] challenger_frames
    SOff(0x0A9758u), // [ 11] cont_player
    SOff(0x0E73ECu), // [ 12] cont_frames
    SOff(0x0E73F0u), // [ 13] lost_pending
    SOff(0x0E73F8u), // [ 14] slot_owner
    SOff(0x0E73FCu), // [ 15] match_armed
    SOff(0x0E62C8u), // [ 16] match_lost
    SOff(0x0E6AD0u), // [ 17] goal
    SOff(0x0E7400u), // [ 18] goal_frames
    SOff(0x0E6EECu), // [ 19] goal_wait
    SOff(0x0E7404u), // [ 20] leave_asked
    SOff(0x0E7408u), // [ 21] leave_asked_at
    SOff(0x0E740Cu), // [ 22] banner_paused
    SOff(0x0E6AECu), // [ 23] leave_fast
    SOff(0x0A973Cu), // [ 24] sfx_pending
    SOff(0x0E7410u), // [ 25] scr_prev
    SOff(0x0E6ED4u), // [ 26] scr_stable
    SOff(0x0E6ED0u), // [ 27] card_confirmed
    SOff(0x0E6ED8u), // [ 28] card_tally
    SOff(0x0E7414u), // [ 29] dbg_no_card_skip
    SOff(0x0E7418u), // [ 30] dbg_no_rules_skip
    SOff(0x0A9684u), // [ 31] dbg_rules_wait
    SOff(0x0E6C34u), // [ 32] dbg_no_load_route
    SOff(0x0E6A74u), // [ 33] op_open
    SOff(0x0E6A78u), // [ 34] op_paused
    SOff(0x0E6AC0u), // [ 35] quiet_over
    SOff(0x0E6AC4u), // [ 36] reg_goal
    SOff(0x0E6AC8u), // [ 37] reg_pressed
    SOff(0x0E741Cu), // [ 38] title_seen
    SOff(0x0E7420u), // [ 39] menu_idle_frames
    SOff(0x0E67ECu), // [ 40] settings_loaded
    SOff(0x0E67C8u), // [ 41] free_play
    SOff(0x0E67CCu), // [ 42] continue_secs
    SOff(0x0E67D0u), // [ 43] attract_demos
    SOff(0x0E67D4u), // [ 44] titantron
    SOff(0x0E67D8u), // [ 45] selftest
    SOff(0x0E7424u), // [ 46] selftest_done
    SOff(0x0A9708u), // [ 47] coin_sound
    SOff(0x0A969Cu), // [ 48] comm_on
    SOff(0x0A96A0u), // [ 49] comm_volume
    SOff(0x0A96A4u), // [ 50] comm_talk
    SOff(0x0D2DD4u), // [ 51] comm_lines
    SOff(0x0A96A8u), // [ 52] comm_splice
    SOff(0x0A9718u), // [ 53] menu_idle_secs
    SOff(0x0A96ACu), // [ 54] rr_cont_on
    SOff(0x0A9724u), // [ 55] short_menus
    SOff(0x0A9728u), // [ 56] splash_on
    SOff(0x0A972Cu), // [ 57] attract_on
    SOff(0x1816D0u), // [ 58] arc_controls
    SOff(0x0E67C0u), // [ 59] mode_next
    SOff(0x0E67C4u), // [ 60] mode_migrated
    SOff(0x0A96FCu), // [ 61] mode_sv_seen
    SOff(0x0E67F0u), // [ 62] ctl_migrated
    SOff(0x0E67F4u), // [ 63] dbg_ctl_loaded
    SOff(0x0E67F8u), // [ 64] dbg_ctl_saved
    SOff(0x0E67FCu), // [ 65] dbg_ctl_saves
    SOff(0x0E6A7Cu), // [ 66] menu_page
    SOff(0x0E6A80u), // [ 67] menu_sel
    SOff(0x0E6A84u), // [ 68] menu_top
    SOff(0x0E6ABCu), // [ 69] qa_pic_walk
    SOff(0x0E6A8Cu), // [ 70] wiz_player
    SOff(0x0E6A90u), // [ 71] wiz_step
    SOff(0x0E6A94u), // [ 72] wiz_sub
    SOff(0x0E6A98u), // [ 73] wiz_starts
    SOff(0x0E6A9Cu), // [ 74] wiz_result
    SOff(0x0E6AA0u), // [ 75] bind_on
    SOff(0x0E6AACu), // [ 76] bind_drain
    SOff(0x0E6AB0u), // [ 77] bind_last
    SOff(0x0E6AB4u), // [ 78] bind_begins
    SOff(0x0E6AB8u), // [ 79] bind_sets
    SOff(0x0E6AF4u), // [ 80] pad_prev
    SOff(0x0E7428u), // [ 81] pad_latch
    SOff(0x0E6AFCu), // [ 82] pad_stick
    SOff(0x0E6B00u), // [ 83] key_latch
    SOff(0x0E6C38u), // [ 84] list_on
    SOff(0x0E6C3Cu), // [ 85] list_top
    SOff(0x0A9740u), // [ 86] list_pick_pending
    SOff(0x0E6C40u), // [ 87] list_back_pending
    SOff(0x0A9744u), // [ 88] list_why
    SOff(0x0E6ADCu), // [ 89] custom_launch
    SOff(0x0E7430u), // [ 90] custom_open_pending
    SOff(0x0E6AD8u), // [ 91] sp_custom
    SOff(0x0E6AD4u), // [ 92] sp_versus
    SOff(0x0E7434u), // [ 93] vs_open_pending
    SOff(0x0E7438u), // [ 94] vs_back_pending
    SOff(0x0E743Cu), // [ 95] vs_cursor_pending
    SOff(0x0E7440u), // [ 96] sv_open_pending
    SOff(0x0E7444u), // [ 97] sv_setup
    SOff(0x0E6EB0u), // [ 98] sv_menu
    SOff(0x0E6EB4u), // [ 99] lj_menu
    SOff(0x0A9748u), // [100] mp_lj_row
    SOff(0x0A974Cu), // [101] mp_sv_row
    SOff(0x0E6EB8u), // [102] lj_row_shown
    SOff(0x0E6EBCu), // [103] sv_row_shown
    SOff(0x0A9750u), // [104] sv_mc
    SOff(0x0E6EC0u), // [105] sv_mp
    SOff(0x0A9754u), // [106] lj_mc
    SOff(0x0E6EC4u), // [107] lj_mp
    SOff(0x0E7448u), // [108] dbg_lj_nav
    SOff(0x0E6EC8u), // [109] dbg_lj_reg
    SOff(0x0E6ECCu), // [110] dbg_sv_reg
    SOff(0x0E744Cu), // [111] dbg_sv_nav
    SOff(0x0E5DB0u), // [112] rr_mode
    SOff(0x0E7450u), // [113] rr_open_pending
    SOff(0x0E61C4u), // [114] rr_rebuild
    SOff(0x0E6294u), // [115] rr_num_offset
    SOff(0x0E629Cu), // [116] rr_player_out
    SOff(0x0E5E10u), // [117] reg_cont
    SOff(0x0E62A0u), // [118] rr_restore_due
    SOff(0x0E62A4u), // [119] rr_walk_in
    SOff(0x0A96D4u), // [120] rr_back_slot
    SOff(0x0E62B4u), // [121] gm_on
    SOff(0x0E62B8u), // [122] gm_live
    SOff(0x0E62FCu), // [123] np_rows_up
    SOff(0x0E5E0Cu), // [124] sp_kind
    SOff(0x0E7454u), // [125] sp_belt
    SOff(0x0E62C4u), // [126] sp_pick
    SOff(0x0E62C6u), // [127] sp_costume
    SOff(0x0E6AE0u), // [128] challenge_on
    SOff(0x0E6AE4u), // [129] challenge_played
    SOff(0x0A9738u), // [130] challenger
    SOff(0x0E7458u), // [131] challenge_old
    SOff(0x0E6AE8u), // [132] resume_pending
    SOff(0x0E6EDCu), // [133] inject_bits
    SOff(0x0E6EE0u), // [134] inject_frames
    SOff(0x0E6EF8u), // [135] says
    SOff(0x0E6F40u), // [136] n_says
    SOff(0x0E6EF0u), // [137] qa_press_start_ok
    SOff(0x0E6EF4u), // [138] qa_ps_shown
    SOff(0x0E745Cu), // [139] dbg_sel_screen
    SOff(0x0E7460u), // [140] dbg_sel_item
    SOff(0x0E7464u), // [141] dbg_sel_action
    SOff(0x0E7468u), // [142] dbg_sel_result
    SOff(0x0E746Cu), // [143] dbg_keep_voice
    SOff(0x0E7470u), // [144] dbg_no_players
    SOff(0x0A96B8u), // [145] dbg_demo_venue
    SOff(0x0A96B4u), // [146] dbg_sfx
    SOff(0x0E7474u), // [147] dbg_inject
    SOff(0x0E7478u), // [148] dbg_inject_frames
    SOff(0x0E6CA8u), // [149] dbg_passive
    SOff(0x0E747Cu), // [150] dbg_power_fills
    SOff(0x0E7480u), // [151] dbg_menu_idle
    SOff(0x0E7484u), // [152] dbg_leave_retries
    SOff(0x0E7488u), // [153] dbg_menu_cam
    SOff(0x0E6AF0u), // [154] dbg_op_done
    SOff(0x0E63CCu), // [155] dbg_story_tex
    SOff(0x0E63C8u), // [156] dbg_number_setups
    SOff(0x0E6F44u), // [157] dbg_rumble_rules_default
    SOff(0x0E62B0u), // [158] dbg_back_in
    SOff(0x0E748Cu), // [159] dbg_rr_next
    SOff(0x0E5DF8u), // [160] dbg_rr_kept_out
    SOff(0x0E5F78u), // [161] dbg_legdrops
    SOff(0x0E7490u), // [162] qa_put_outs
    SOff(0x0E62D0u), // [163] sp_caught
    SOff(0x0E62D4u), // [164] qa_on
    SOff(0x0E695Cu), // [165] qa_w
    SOff(0x0E6974u), // [166] qa_c
    SOff(0x0E62D8u), // [167] qa_arena
    SOff(0x0E6984u), // [168] qa_arena2
    SOff(0x0E698Cu), // [169] qa_ctl
    SOff(0x0E699Cu), // [170] qa_special
    SOff(0x0E69A0u), // [171] qa_matches
    SOff(0x0A9730u), // [172] qa_demo_set
    SOff(0x0E696Cu), // [173] qa_rules
    SOff(0x0E6970u), // [174] qa_setup_flags
    SOff(0x0E69ECu), // [175] qa_camprobe
    SOff(0x0E6988u), // [176] qa_walls
    SOff(0x0E5F50u), // [177] qa_ringstage
    SOff(0x0E5F58u), // [178] qa_fslot
    SOff(0x0E5F6Cu), // [179] qa_fsub
    SOff(0x0E6A3Cu), // [180] qa_animcols
    SOff(0x0A9734u), // [181] qa_over_wait
    SOff(0x0E5F70u), // [182] qa_forced
    SOff(0x0E5F74u), // [183] qa_last_entry
    SOff(0x0E5F54u), // [184] qa_bs
    SOff(0x0E5F7Cu), // [185] qa_bs_tries
    SOff(0x0E5F80u), // [186] qa_bs_grabs
    SOff(0x0E5F84u), // [187] qa_bs_held
    SOff(0x0E6A10u), // [188] qa_story
    SOff(0x0E6A14u), // [189] qa_versus
    SOff(0x0E6A18u), // [190] qa_versus_p2
    SOff(0x0E6A1Cu), // [191] qa_variant
    SOff(0x0E6A20u), // [192] qv_tour
    SOff(0x0E6A24u), // [193] qv_random
    SOff(0x0E5F44u), // [194] qa_table
    SOff(0x0E5F48u), // [195] qa_headgrab
    SOff(0x0E5F4Cu), // [196] qa_pspecial
    SOff(0x0E6A08u), // [197] qa_p2
    SOff(0x0E6A0Cu), // [198] qa_p2_after_op
    SOff(0x0E69A4u), // [199] qa_rr_out
    SOff(0x0E69A8u), // [200] qa_rr_out_after
    SOff(0x0E62E8u), // [201] qa_rr_ring
    SOff(0x0E62ECu), // [202] qa_rr_ring_first
    SOff(0x0E6A5Cu), // [203] qa_rr_credits
    SOff(0x0E69ACu), // [204] qa_extras
    SOff(0x0E69B0u), // [205] qa_extras_rule
    SOff(0x0E69B4u), // [206] qa_extras_wait
    SOff(0x0E69B8u), // [207] qa_lumberjacks
    SOff(0x0E69F0u), // [208] qa_lj_w
    SOff(0x0E69E8u), // [209] qa_lj_menu
    SOff(0x0E7494u), // [210] qa_lj_walk
    SOff(0x2C97B4u), // [211] qa_lj_p1
    SOff(0x0E69BCu), // [212] qa_survivor
    SOff(0x0E69C0u), // [213] qa_sv_elim
    SOff(0x2C9D78u), // [214] qa_sv_p1
    SOff(0x0E69C4u), // [215] qa_sv_menu
    SOff(0x0E69DCu), // [216] qa_sv_rules_co
    SOff(0x0E69C8u), // [217] qa_sv_size
    SOff(0x0E69CCu), // [218] qa_sv_mask
    SOff(0x0E69D0u), // [219] qa_m7_walk
    SOff(0x0E69D4u), // [220] qa_m7_key
    SOff(0x0E69D8u), // [221] qa_m7_row
    SOff(0x0E69E0u), // [222] qa_sameperson
    SOff(0x0E69E4u), // [223] qa_tl_state
    SOff(0x2C9D80u), // [224] qa_apron
    SOff(0x2C9900u), // [225] qa_gr_p1
    SOff(0x2C9904u), // [226] qa_gr_taunt
    SOff(0x2C9908u), // [227] qa_gr_words
    SOff(0x0E6A00u), // [228] qa_watch
    SOff(0x0E6A40u), // [229] qa_modes
    SOff(0x0E6954u), // [230] qa_ctlmode
    SOff(0x0E6958u), // [231] qa_ctlmap
    SOff(0x0E6A44u), // [232] qa_reg
    SOff(0x0E6A48u), // [233] qa_reg_right
    SOff(0x0E6A50u), // [234] qa_reg_player
    SOff(0x0E6A4Cu), // [235] qa_reg_order
    SOff(0x0E6A54u), // [236] qa_out_p
    SOff(0x0E6A60u), // [237] qa_st_own
    SOff(0x0E6A64u), // [238] qa_st_result
    SOff(0x0E6A68u), // [239] qa_st_no
    SOff(0x0E6A6Cu), // [240] qa_st_p1
    SOff(0x0E6A70u), // [241] qa_st_row
    SOff(0x0E6A2Cu), // [242] qa_op
    SOff(0x0E6A30u), // [243] qa_op_at
    SOff(0x0E6A34u), // [244] qa_bind_row
    SOff(0x0E6A28u), // [245] qa_cam_from
    SOff(0x1816B0u), // [246] qa_cam
    SOff(0x0E5F88u), // [247] qa_stage
    SOff(0x0E62F0u), // [248] qa_done
    SOff(0x0E7498u), // [249] dbg_qa_st_lost
    SOff(0x000000u), // [250] roster_id
    SOff(0x155030u), // [251] roster_pages_tab
    SOff(0x0A98F0u), // [252] roster_pages_n
    SOff(0x173628u), // [253] roster_pages_flags
    SOff(0x0178D0u), // [254] hdr_exhibition
    SOff(0x017BD0u), // [255] hdr_versus
    SVal(0x00000300u), // [256] const
    SOff(0x0E749Cu), // [257] logic_str_pool
    SOff(0x2C97A8u), // [258] lj_live
    SOff(0x17392Cu), // [259] dbg_pal_wm
    SOff(0x173928u), // [260] dbg_pal_room
    SOff(0x173924u), // [261] dbg_pal_calls
    SOff(0x2C9D5Cu), // [262] dbg_sv_boxes
    SOff(0x2C9D60u), // [263] dbg_sv_panel_calls
    SOff(0x2C9D64u), // [264] dbg_sv_panel_last
    SOff(0x2C9D58u), // [265] dbg_sv_rules_qa
    SOff(0x2C9D98u), // [266] dbg_tl_calls
    SOff(0x2C9D9Cu), // [267] dbg_tl_dropped
    SOff(0x2C9DA0u), // [268] dbg_tl_partner
    SOff(0x2A0B20u), // [269] dbg_tron
    SOff(0x2A0B68u), // [270] dbg_zfill
    SOff(0x1815FCu), // [271] dbg_jk_sounds
    SOff(0x0A9930u), // [272] dbg_story_branch
};


std::atomic<bool> g_bootstrapped{ false };
std::mutex g_bootstrap_mtx;

} // namespace

void bootstrap_arcade_data() {
    if (g_bootstrapped.load(std::memory_order_acquire)) return;
    std::lock_guard<std::mutex> lk(g_bootstrap_mtx);
    if (g_bootstrapped.load(std::memory_order_acquire)) return;

    const uint32_t base = recomp::mods::get_mod_section_address("nomercy_arcade", 0);
    if (base == 0u) {
        std::fprintf(stderr, "[native] WARNING: nomercy_arcade data section not loaded; skipping bootstrap\n");
        g_bootstrapped.store(true, std::memory_order_release);
        return;
    }

    // 1. Populate dynamic folder/stock/video tables in the loaded data section.
    init_folder_media(base);
    init_folder_roster(base);
    init_stock_folders(base);
    init_builtin_ext_ids(base);

    // 2. Bind all 25 native module share tables directly in C++ (zero MIPS calls).

    resolve_and_bind(base, k_logic_settings_share, bind_logic_settings_share);
    resolve_and_bind(base, k_roster_share, bind_roster_share);
    resolve_and_bind(base, k_parts_share, bind_parts_share);
    resolve_and_bind(base, k_media_share, bind_media_share);
    resolve_and_bind(base, k_audio_dma_share, bind_audio_dma_share);
    resolve_and_bind(base, k_files_share, bind_files_share);
    resolve_and_bind(base, k_bigshow_share, bind_bigshow_share);
    resolve_and_bind(base, k_hands_share, bind_hands_share);
    resolve_and_bind(base, k_movex_share, bind_movex_share);
    resolve_and_bind(base, k_skel_pal_share, bind_skel_pal_share);
    resolve_and_bind(base, k_arena_rt_share, bind_arena_rt_share);
    resolve_and_bind(base, k_tron_share, bind_tron_share);
    resolve_and_bind(base, k_teams_share, bind_teams_share);
    resolve_and_bind(base, k_tm_rt_share, bind_tm_rt_share);
    resolve_and_bind(base, k_lj_share, bind_lj_share);
    resolve_and_bind(base, k_story_share, bind_story_share);
    resolve_and_bind(base, k_story_rt_share, bind_story_rt_share);
    resolve_and_bind(base, k_var_share, bind_var_share);
    resolve_and_bind(base, k_save_share, bind_save_share);
    resolve_and_bind(base, k_slots_share, bind_slots_share);
    resolve_and_bind(base, k_rumble_share, bind_rumble_share);
    resolve_and_bind(base, k_logic_rt_share, bind_logic_rt_share);
    resolve_and_bind(base, k_logic_menus_share, bind_logic_menus_share);
    resolve_and_bind(base, k_logic_rumble_share, bind_logic_rumble_share);
    resolve_and_bind(base, k_logic_core_share, bind_logic_core_share);

    // 3. Latch initial mode, removed-roster table, and shared flag.
    (void)native::logic_nm_mode();
    (void)native::roster_removed_n();
    gameplay_mark_shared();

    g_bootstrapped.store(true, std::memory_order_release);
}

} // namespace native
