// native_media.cpp -- native entrance song, entrance effects, Rumble entrant song, and music bank
// sound playback overrides migrated from mod/src/roster.c, mod/src/media.c, and mod/src/tron.c:
//   media_entrance_song (func_8000AAF4): resolve Superstar entrance song (custom/folder/slot/native)
//   media_entrance_fx   (func_8000AB64): resolve Superstar entrance effects with arena light rule
//   media_entrant_song  (func_800E22D8): resolve and record Royal Rumble run-in entrant song
//   media_play_sound    (func_800037EC): play music bank sound with native theme/video & extended bank
//
// Reads extras-patched tables and mod state directly from RDRAM shared once via
// recomp_arcade_media_share (media_share in mod/src/media.c). Zero ROM data embedded here.
//
// Registered in tools/lift/native_overrides.json ("tier": "native").
#include <atomic>
#include <cstdint>
#include <filesystem>
#include "librecomp/helpers.hpp"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_show_opening.h"
#include "native_fullent_plan.h"
#include "nm_views.h"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"

#include "native_rom_direct.h"
int32_t arcade_entrance_media_native(int32_t id, int32_t variant, int32_t on);
int32_t arcade_choice_current_native(uint8_t venue_byte);
uint32_t arcade_packs_address(uint8_t* rdram, int32_t which);
void native_files_media_post();
s32 native_story_tron_video();
bool arcade_media_has_song_override(int song_id);
bool arcade_media_play_song_override(int song_id, float vol_scale);
bool arcade_media_play_bgm_file(const std::filesystem::path& file, float vol_scale, float gain, bool loop);
void arcade_media_stop_song_override(int fade_ticks);
bool arcade_media_song_override_playing();
void arcade_media_set_bgm_volume_scale(float scale);
bool arcade_media_pre_entrance_active();
bool arcade_wrestler_uses_neutral_music_native(uint32_t id);
bool arcade_arenas_in_match_music(std::filesystem::path& out_path, float& out_vol, bool& out_loop, int match_song_hint);

namespace {

constexpr u32 RDRAM_MIN         = nm::consts::Memory::kRdramMin;
constexpr u32 RDRAM_MAX         = nm::consts::Memory::kReadableEnd;  // 512 MB extended KSEG0 (arcade.h GAME_RAM_TOP)

// Game RAM table bases (mod/src/arcade.h, media.c, roster.c, tron.c, six_addrs.h)
constexpr u32 NM_ENTRANCES      = nm::addr::nm_entrances;
constexpr u32 MATCH_RECS        = nm::addr::entrant_match_records;
constexpr u32 MATCH_IDS         = nm::addr::entrant_ids;

constexpr int BANK_MAPS         = 0x08;
constexpr int REC_MUSIC         = 0x4B;
constexpr u32 WAVE_SIZE         = 0xD0u;
constexpr u32 THEME_WAVE_RAM    = 0x80810000u;
constexpr u32 THEME_ROM         = 0x04000000u;
constexpr u32 SILENT_ROM        = 0x0F000000u;
constexpr u32 FOLDER_THEME_ROM  = 0x10000000u;
constexpr u32 MAX_INSTRUMENTS   = 256u;
constexpr u32 SONG_FIRST        = static_cast<u32>(nm::consts::ResultMusic::kFirstEntranceTheme);
constexpr u32 STOCK_SONGS_END   = static_cast<u32>(nm::consts::ResultMusic::kLastEntranceTheme + 1);
constexpr u32 SILENT_WAVE_LEN   = 0x10002u;
constexpr u32 SILENT_TUNE       = 0xC2400000u;
constexpr u32 THEME_SCRIPT_LEN  = 17u;
constexpr u32 THEME_SCRIPT_AT   = 9u;
constexpr u8  kThemeScript[THEME_SCRIPT_LEN] = {
    0x84, 0x01, 0x00, 0x01, 0xFF, 0x01, 0xFF, 0x0F,
    0x81, 0x00,
    0xA3, 0x00, 0x00,
    0x1F,
    0xFF, 0xFF,
    0x80,
};
constexpr u32 BANK_SOUNDS_GAME  = 200u;
constexpr u32 THEME_PRIO_SOUND  = 0u;
constexpr u32 SLOT_BIG_SHOW     = 2u;
constexpr u32 BIG_SHOW_FX       = 0x405u;
constexpr u32 VIDEO_BIG_SHOW    = 5u;
constexpr u32 VIDEO_NMPLUS0     = 44u;
constexpr u32 EXTRAS_NMPLUS     = 4u;
constexpr u32 FX_COLOUR         = 0xFF00u;
constexpr u32 FOLDER_THEMES     = 64u;
constexpr u32 ID_BENOIT         = 0x201u;
constexpr u32 ID_BENOIT_NEW     = 0x205u;

constexpr s32 NATIVE_THEME      = 1;
constexpr s32 NATIVE_VIDEO_SND  = 4;

struct MediaShare {
    u32 media_songs_addr;
    u32 media_songs_len;
    u32 folder_themes_addr;
    u32 folder_theme_stride;
    u32 folder_themes_read_addr;
    u32 folder_themes_on_addr;
    u32 user_music_addr;
    u32 user_music_n;
    u32 ext_slot_fx_addr;
    u32 ext_slot0;
    u32 ext_slots_n;
    u32 song_ext0;
    u32 sound_ext0;
    u32 songs_n;
    u32 ct_songs;
    u32 ct_song_ext0;
    u32 ct_videos;
    u32 want_bs_addr;
    u32 want_media_addr;
    u32 orig_fx_addr;
    u32 tv_orig_addr;
    u32 tv_list_addr;
    u32 tv_list_stride;
    u32 extras_in_addr;
    u32 bs_on_addr;
    u32 asked_id_addr;
    u32 asked_song_addr;
    u32 silent_on_addr;
    u32 inst_bank_addr;
    u32 inst_ctl_addr;
    u32 waves_addr;
    u32 ext_bank_addr;
    u32 scripts_addr;
    u32 dbg_last_snd_addr;
    u32 dbg_last_snd_h_addr;
    u32 dbg_silent_songs_addr;
    u32 tron_v_addr;
    u32 vid_k_addr;
    u32 vid_left_addr;
    u32 vid_ready_addr;
    u32 music_on_addr;
    u32 native_bits_addr;
    u32 ring_song_bits_addr;
    u32 active_video_addr;
    u32 tv_carrier_addr;
    u32 tv_carriers_n;
    u32 wmp_video0;
    u32 wmp_videos_n;
    u32 wmp_video_len;
    u32 pv_list_addr;
    u32 wmp_video_addr;
    u32 folder_video0;
    u32 folder_videos_max;
    u32 folder_videos_addr;
    u32 folder_videos_read_addr;
    u32 fv_list_addr;
    u32 lvl_addr;
    u32 tune_addr;
    u32 map_addr;
    u32 ct_inst_addr;
    u32 ct_instruments;
    u32 ct_song_addr;
    u32 ct_song_late0;
    u32 ct_song_late_n;
    u32 want_late_addr;
    u32 dbg_theme_installs_addr;
    u32 ct_video_frames;
    u32 ct_frame_size;
    u32 content_frames;
    u32 ct_video_addr;
    u32 wmp_file0;
    u32 wmp_files_addr;
    u32 wmp_video_frames;
    u32 wmp_video_frames_addr;
    u32 orig_sound_addr;
    u32 orig_song_addr;
};

MediaShare g_share{};
std::atomic<bool> g_shared{false};
u32 g_orig_count = 0, g_orig_level = 0, g_orig_tune = 0, g_orig_waves = 0, g_orig_maps = 0, g_orig_map = 0;

// Dirty-check state for per-frame entrance-table and music-bank refreshes.
bool g_ent_tab_valid = false;
bool g_ent_tab_want_bs = false;
bool g_ent_tab_want_media = false;
bool g_ent_tab_has_nmplus = false;
u32  g_ent_tab_probe_v = 0u;
u32  g_ent_tab_probe_fx = 0u;
u32  g_ent_tab_probe_list = 0u;
u32  g_snd_last_bank = 0u;
s32  g_snd_last_bs = -1;
s32  g_snd_last_media = -1;
u32  g_snd_last_late = 0u;

// True if a lies in the guest RAM range.
inline bool is_game_ptr(u32 a) { return a >= RDRAM_MIN && a < RDRAM_MAX; }
// Address of the game's frame-list pointer for entrance video v.
inline u32 nm_video_list(u32 v) { return nm::addr::editor_preview_video_list + 12u * v; }

// Maps the original Benoit id to his replacement id unless the bs_on setting is set; other ids pass through.
inline u32 roster_folder_number_native(u32 id) {
    const bool bs_on = nm::ref<u32>(g_share.bs_on_addr) != 0u;
    if ((id & 0x0FFFu) == ID_BENOIT && !bs_on) {
        return (id & ~0x0FFFu) | ID_BENOIT_NEW;
    }
    return id;
}

// True if the installed extras include the complete NM+ content set.
inline bool extras_has_nmplus() {
    const u32 in = nm::ref<u32>(g_share.extras_in_addr);
    return in != 0u && (in & EXTRAS_NMPLUS) == EXTRAS_NMPLUS;
}

// True if the game's entrance table is present in RAM (its first four entries carry the expected signature).
inline bool entrance_table_loaded_native() {
    for (u32 i = 0; i < 4u; i++) {
        if (nm::ref<u16>(NM_ENTRANCES + 12u * i) != static_cast<u16>(0x16u + i) ||
            nm::ref<u16>(NM_ENTRANCES + 12u * i + 2u) != 0xF1F0u) {
            return false;
        }
    }
    return true;
}

// Patches the game's entrance tables to match the current wishes: swaps the Big Show slot's
// entrance effects in or out, and points each content video's frame list at the mod's list or back
// at the saved original.
void media_entrance_tables_native() {
    if (!entrance_table_loaded_native()) {
        g_ent_tab_valid = false;
        return;
    }
    const bool want_bs = nm::ref<u32>(g_share.want_bs_addr) != 0u;
    const bool want_media = nm::ref<u32>(g_share.want_media_addr) != 0u;
    const bool has_nmplus = extras_has_nmplus();
    const u32 slot = NM_ENTRANCES + 12u * SLOT_BIG_SHOW;
    if (g_ent_tab_valid &&
        want_bs == g_ent_tab_want_bs &&
        want_media == g_ent_tab_want_media &&
        has_nmplus == g_ent_tab_has_nmplus &&
        static_cast<u32>(nm::ref<u32>(slot + 4u)) == g_ent_tab_probe_fx &&
        (g_ent_tab_probe_v == 0u ||
         static_cast<u32>(nm::ref<u32>(nm_video_list(g_ent_tab_probe_v))) == g_ent_tab_probe_list)) {
        return;
    }
    if (want_bs && nm::ref<u32>(slot + 4u) != BIG_SHOW_FX) {
        nm::ref<u32>(g_share.orig_fx_addr) = nm::ref<u32>(slot + 4u);
        nm::ref<u32>(slot + 4u) = BIG_SHOW_FX;
    } else if (!want_bs && nm::ref<u32>(slot + 4u) == BIG_SHOW_FX) {
        nm::ref<u32>(slot + 4u) = nm::ref<u32>(g_share.orig_fx_addr);
    }
    u32 probe_v = 0u;
    u32 probe_list = 0u;
    for (u32 v = 1u; v <= g_share.ct_videos; v++) {
        const u32 at = nm_video_list(v);
        const u32 ours = g_share.tv_list_addr + v * g_share.tv_list_stride;
        const bool wanted = want_media || (want_bs && v == VIDEO_BIG_SHOW) || (v >= VIDEO_NMPLUS0 && has_nmplus);
        if (wanted) {
            if (nm::ref<u32>(at) != ours) {
                nm::ref<u32>(g_share.tv_orig_addr + 4u * v) = nm::ref<u32>(at);
                nm::ref<u32>(at) = ours;
            }
            if (!probe_v) {
                probe_v = v;
                probe_list = ours;
            }
        } else if (nm::ref<u32>(at) == ours) {
            nm::ref<u32>(at) = nm::ref<u32>(g_share.tv_orig_addr + 4u * v);
        }
    }
    g_ent_tab_want_bs = want_bs;
    g_ent_tab_want_media = want_media;
    g_ent_tab_has_nmplus = has_nmplus;
    g_ent_tab_probe_v = probe_v;
    g_ent_tab_probe_fx = static_cast<u32>(nm::ref<u32>(slot + 4u));
    g_ent_tab_probe_list = probe_list;
    g_ent_tab_valid = true;
}

// Returns the extended song number for an extended entrance slot, or -1 for a stock slot.
inline s32 media_slot_song_native(u32 slot) {
    if (slot >= g_share.ext_slot0 && slot < g_share.ext_slot0 + g_share.ext_slots_n) {
        return static_cast<s32>(g_share.song_ext0 + (slot - g_share.ext_slot0));
    }
    return -1;
}

// Returns a custom entrance song for Superstar id: an enabled folder theme first, then an entry
// in the custom music table. Returns -1 if the Superstar has neither.
s32 media_user_song_native(u32 id) {
    s32 read_n = nm::ref<s32>(g_share.folder_themes_read_addr);
    if (read_n < 0) read_n = 0;
    if (static_cast<u32>(read_n) > FOLDER_THEMES) read_n = static_cast<s32>(FOLDER_THEMES);
    const s32 themes_on = nm::ref<s32>(g_share.folder_themes_on_addr);
    for (s32 i = 0; i < read_n && i < static_cast<s32>(FOLDER_THEMES); i++) {
        const u32 ft_id = nm::ref<u32>(g_share.folder_themes_addr + static_cast<u32>(i) * g_share.folder_theme_stride);
        if (ft_id == id && i < themes_on) {
            return static_cast<s32>(g_share.songs_n) + i;
        }
    }
    const u16 id16 = static_cast<u16>(id);
    for (u32 i = 0; i < g_share.user_music_n; i++) {
        if (nm::ref<u16>(g_share.user_music_addr + 4u * i) == id16) {
            return media_slot_song_native(static_cast<u16>(nm::ref<u16>(g_share.user_music_addr + 4u * i + 2u)));
        }
    }
    return -1;
}

// True if song s is played through the music bank (its table entry is a bank sound below 0x2C0).
inline bool song_by_bank_native(s32 s) {
    if (s < 0 || static_cast<u32>(s) >= g_share.media_songs_len) return false;
    const s16 snd = nm::ref<s16>(g_share.media_songs_addr + 2u * static_cast<u32>(s));
    return snd >= 0 && snd < 0x2C0;
}

// For a folder wrestler whose song s does not play from the bank: if natively played media (theme
// or video sound) exists for the id, routes the song to the reserved "media" song/sound pair instead.
s32 media_song_for_folder_native(u32 id, s32 s) {
    const s32 themes_on = nm::ref<s32>(g_share.folder_themes_on_addr);
    if (song_by_bank_native(s) || themes_on >= static_cast<s32>(FOLDER_THEMES)) return s;
    const s32 bits = arcade_entrance_media_native(static_cast<int32_t>(roster_folder_number_native(id & 0xFFFFu)), 0, 2);
    if ((bits & (NATIVE_THEME | NATIVE_VIDEO_SND)) == 0) return s;
    const u32 media_song = g_share.songs_n + FOLDER_THEMES - 1u;
    const u32 media_sound = g_share.sound_ext0 + g_share.ext_slots_n + FOLDER_THEMES + 1u;
    nm::ref<u16>(g_share.media_songs_addr + 2u * media_song) = static_cast<u16>(media_sound);
    return static_cast<s32>(media_song);
}

// Returns the entrant index holding the match record of Superstar id (costume c): the record
// finder's answer if the id matches there, otherwise the first entrant with that id.
u32 match_entry_native(u32 id, s32 c) {
    const u32 i = static_cast<u32>(native::sls_find_superstar_record(id, static_cast<u32>(c)));
    const u16 id16 = static_cast<u16>(id);
    const P<u16> ids = nm::ptr<u16>(MATCH_IDS);
    if (ids[static_cast<s32>(i)] == id16) return i;
    for (u32 k = 0; k < 0x65u; k++) {
        if (ids[static_cast<s32>(k)] == id16) return k;
    }
    return i;
}

// True if `bank` is the music bank this module extended and its instrument tables are still ours.
inline bool bank_ours_native(u32 bank) {
    const u32 inst_bank = nm::ref<u32>(g_share.inst_bank_addr);
    const u32 inst_ctl = nm::ref<u32>(g_share.inst_ctl_addr);
    return inst_bank != 0u && bank == inst_bank &&
           static_cast<u32>(static_cast<s32>(nm::view::SoundEffectBankView(inst_bank).wave_data())) == inst_ctl &&
           static_cast<u32>(static_cast<s32>(nm::view::SampleBankView(inst_ctl).table_2c())) == g_share.waves_addr;
}

// True specifically during entrance sub-step 0 (pre-entrance countdown / custom pre_entrance video:
// steps 2, 8, 14, 20). During sub-step 0, the wrestler's main theme & Titantron must NOT preempt
// Jericho's Millennium Countdown (song 0x41) or an active custom pre_entrance.mp4.
inline bool is_pre_entrance_substep_native() {
    const s16 scr = static_cast<s16>(nm::menu_screen());
    s32 seq = static_cast<s32>(nm::front_end_sequence());
    if (scr == static_cast<s16>(nm::consts::MenuScreenId::kEntrance)) {
        return seq == 2 || seq == 8 || seq == 14 || seq == 20;
    }
    if (scr == 23 && static_cast<s32>(nm::front_end_actor_mode()) == 1) {
        if (seq == 0x2B) seq = static_cast<s32>(nm::scene_entrance_sequence());
        return seq == 2 || seq == 8 || seq == 14 || seq == 20;
    }
    return false;
}

// True during a match entrance (screen 42, steps 1-29) OR a Championship/Story cutscene entrance
// (screen 23, case 43 = 0x2B, front_end_actor_mode == 1; during run_entrance_step() front_end_sequence
// is temporarily set to scene_entrance_sequence 1-29).
inline bool is_entrance_active_native() {
    // Once a live match is running (venue_mode == 1 or front_end_mode == -2), never treat stale
    // menu_screen==42 / front_end_sequence<=29 (e.g. after skipping an entrance with START) as an entrance!
    if (nm::venue_mode() == 1u || static_cast<s32>(nm::front_end_mode()) == -2) return false;
    const s16 scr = static_cast<s16>(nm::menu_screen());
    const s32 seq = static_cast<s32>(nm::front_end_sequence());
    if (scr == static_cast<s16>(nm::consts::MenuScreenId::kEntrance)) {
        return seq >= 1 && seq <= 29;
    }
    if (scr == 23 && static_cast<s32>(nm::front_end_actor_mode()) == 1) {
        const s32 sseq = (seq == 0x2B) ? static_cast<s32>(nm::scene_entrance_sequence()) : seq;
        return sseq >= 1 && sseq <= 29;
    }
    return false;
}

// Called when a sound starts: during an entrance (match or Championship cutscene) records the entering
// Superstar's Titantron video, resets the video playback state and asks for natively played
// entrance media. Returns the native media bits (0 outside an entrance).
s32 tron_music_on_native(void) {
    if (!is_entrance_active_native()) return 0;
    if (fullent::career_stage_rush_active()) return 0;
    const s32 who = nm::entering_entrant();
    s32 v = -1;
    if (who >= 0 && who < nm::consts::Slots::kStockSlotCount) {
        const u32 wid = nm::ptr<u32>(nm::addr::match_slot_superstars)[who];
        const u32 wcos = nm::ptr<u32>(nm::addr::match_slot_costumes)[who];
        v = static_cast<s32>(native::misc_entrance_video(wid, wcos));
    }
    nm::ref<u32>(g_share.tron_v_addr) = static_cast<u32>(v > 0 ? v : 0);
    nm::ref<u32>(g_share.music_on_addr) = 1u;
    nm::ref<u32>(g_share.vid_k_addr) = static_cast<u32>(-1);
    nm::ref<u32>(g_share.vid_left_addr) = 0u;
    nm::ref<u32>(g_share.vid_ready_addr) = 0u;
    s32 nb = 0;
    if (who >= 0 && who < nm::consts::Slots::kStockSlotCount) {
        const u32 wid = static_cast<u32>(nm::ptr<u32>(nm::addr::match_slot_superstars)[who]) & 0xFFFFu;
        nb = arcade_entrance_media_native(static_cast<int32_t>(roster_folder_number_native(wid)), 0, 1);
    }
    nm::ref<u32>(g_share.native_bits_addr) = static_cast<u32>(nb);
    return nb;
}

// Asks for natively played ring-song media for Superstar id; returns and records the theme bit.
s32 tron_ring_song_native(u32 id) {
    const s32 bits = arcade_entrance_media_native(static_cast<int32_t>(roster_folder_number_native(id & 0xFFFFu)), 1, 1) & NATIVE_THEME;
    nm::ref<u32>(g_share.ring_song_bits_addr) = static_cast<u32>(bits);
    return bits;
}

// Cancels any natively played entrance or ring-song media and clears both recorded bit sets.
void tron_native_cancel_native() {
    const s32 nb = nm::ref<s32>(g_share.native_bits_addr);
    const s32 rb = nm::ref<s32>(g_share.ring_song_bits_addr);
    if (nb != 0 || rb != 0) {
        arcade_entrance_media_native(0, 0, 0);
        nm::ref<u32>(g_share.native_bits_addr) = 0u;
        nm::ref<u32>(g_share.ring_song_bits_addr) = 0u;
    }
}

// Export: receives the mod's share table (76 words); accepted only if the key addresses lie in guest RAM.
void media_bind_impl(const u32* p) {
    MediaShare s{};
    s.media_songs_addr        = p[0];
    s.media_songs_len         = p[1];
    s.folder_themes_addr      = p[2];
    s.folder_theme_stride     = p[3];
    s.folder_themes_read_addr = p[4];
    s.folder_themes_on_addr   = p[5];
    s.user_music_addr         = p[6];
    s.user_music_n            = p[7];
    s.ext_slot_fx_addr        = p[8];
    s.ext_slot0               = p[9];
    s.ext_slots_n             = p[10];
    s.song_ext0               = p[11];
    s.sound_ext0              = p[12];
    s.songs_n                 = p[13];
    s.ct_songs                = p[14];
    s.ct_song_ext0            = p[15];
    s.ct_videos               = p[16];
    s.want_bs_addr            = p[17];
    s.want_media_addr         = p[18];
    s.orig_fx_addr            = p[19];
    s.tv_orig_addr            = p[20];
    s.tv_list_addr            = p[21];
    s.tv_list_stride          = p[22];
    s.extras_in_addr          = p[23];
    s.bs_on_addr              = p[24];
    s.asked_id_addr           = p[25];
    s.asked_song_addr         = p[26];
    s.silent_on_addr          = p[27];
    s.inst_bank_addr          = p[28];
    s.inst_ctl_addr           = p[29];
    s.waves_addr              = p[30];
    s.ext_bank_addr           = p[31];
    s.scripts_addr            = p[32];
    s.dbg_last_snd_addr       = p[33];
    s.dbg_last_snd_h_addr     = p[34];
    s.dbg_silent_songs_addr   = p[35];
    s.tron_v_addr             = p[36];
    s.vid_k_addr              = p[37];
    s.vid_left_addr           = p[38];
    s.vid_ready_addr          = p[39];
    s.music_on_addr           = p[40];
    s.native_bits_addr        = p[41];
    s.ring_song_bits_addr     = p[42];
    s.active_video_addr       = p[43];
    s.tv_carrier_addr         = p[44];
    s.tv_carriers_n           = p[45];
    s.wmp_video0              = p[46];
    s.wmp_videos_n            = p[47];
    s.wmp_video_len           = p[48];
    s.pv_list_addr            = p[49];
    s.wmp_video_addr          = p[50];
    s.folder_video0           = p[51];
    s.folder_videos_max       = p[52];
    s.folder_videos_addr      = p[53];
    s.folder_videos_read_addr = p[54];
    s.fv_list_addr            = p[55];
    s.lvl_addr                = p[56];
    s.tune_addr               = p[57];
    s.map_addr                = p[58];
    s.ct_inst_addr            = p[59];
    s.ct_instruments          = p[60];
    s.ct_song_addr            = p[61];
    s.ct_song_late0           = p[62];
    s.ct_song_late_n          = p[63];
    s.want_late_addr          = p[64];
    s.dbg_theme_installs_addr = p[65];
    s.ct_video_frames         = p[66];
    s.ct_frame_size           = p[67];
    s.content_frames          = p[68];
    s.ct_video_addr           = p[69];
    s.wmp_file0               = p[70];
    s.wmp_files_addr          = p[71];
    s.wmp_video_frames        = p[72];
    s.wmp_video_frames_addr   = p[73];
    s.orig_sound_addr         = p[74];
    s.orig_song_addr          = p[75];
    if (!is_game_ptr(s.media_songs_addr) || !is_game_ptr(s.folder_themes_addr) ||
        !is_game_ptr(s.user_music_addr) || !is_game_ptr(s.ext_slot_fx_addr) ||
        !is_game_ptr(s.tv_list_addr) || !is_game_ptr(s.scripts_addr) ||
        !is_game_ptr(s.ext_bank_addr) || !is_game_ptr(s.tron_v_addr)) {
        return;
    }
    g_share = s;
    g_ent_tab_valid = false;
    g_snd_last_bank = 0u;
    g_shared.store(true, std::memory_order_release);
}

// True if v is one of the WM2000 port videos.
inline bool port_video_native(s32 v) {
    return v >= static_cast<s32>(g_share.wmp_video0) &&
           v < static_cast<s32>(g_share.wmp_video0 + g_share.wmp_videos_n);
}

// True if v is one of the loaded folder videos.
inline bool is_folder_video_native(s32 v) {
    s32 n = nm::ref<s32>(g_share.folder_videos_read_addr);
    if (n < 0) n = 0;
    if (static_cast<u32>(n) > g_share.folder_videos_max) n = static_cast<s32>(g_share.folder_videos_max);
    return v >= static_cast<s32>(g_share.folder_video0) &&
           v < static_cast<s32>(g_share.folder_video0) + n;
}

// Records Titantron video v as picked: resets playback state when it changes, refreshes the entrance
// tables and marks v as the active carrier video if it is one of ours (releasing the cached carrier
// sprites on a change); otherwise clears the active video.
void media_video_picked_native(s32 v) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    if (v >= 0 && v != static_cast<s32>(nm::ref<s32>(g_share.tron_v_addr))) {
        nm::ref<u32>(g_share.tron_v_addr) = static_cast<u32>(v);
        nm::ref<u32>(g_share.vid_k_addr) = static_cast<u32>(-1);
        nm::ref<u32>(g_share.vid_left_addr) = 0u;
        nm::ref<u32>(g_share.vid_ready_addr) = 0u;
    }
    media_entrance_tables_native();
    const bool ok_ct = (v >= 1 && v <= static_cast<s32>(g_share.ct_videos) &&
                        entrance_table_loaded_native() &&
                        nm::ref<u32>(nm_video_list(static_cast<u32>(v))) ==
                            g_share.tv_list_addr + static_cast<u32>(v) * g_share.tv_list_stride);
    if (!port_video_native(v) && !is_folder_video_native(v) && !ok_ct) {
        nm::ref<u32>(g_share.active_video_addr) = 0u;
        return;
    }
    if (static_cast<s32>(nm::ref<s32>(g_share.active_video_addr)) != v) {
        for (u32 i = 0; i < g_share.tv_carriers_n; i++) {
            const u32 c = nm::ref<u16>(g_share.tv_carrier_addr + 2u * i);
            native::ui_release_sprite_file(c);
        }
    }
    nm::ref<u32>(g_share.active_video_addr) = static_cast<u32>(v);
}

// Address of sound entry i in a sound bank (8 bytes per entry after a 0x18-byte header).
inline u32 bank_sound_addr(u32 b, u32 i) { return b + 0x18u + 8u * i; }

// True if content song i should replace its bank sound now: it must have a script, late-added
// songs follow their own wish bits (and displace an earlier song of the same number), and the rest
// follow the media wish or the Big Show wish for song 0x18.
bool song_wanted_native(u32 i) {
    const u32 cs = g_share.ct_song_addr + i * 28u;
    if (nm::ref<u8>(cs + 3u) == 0u) return false;
    const u8 s = nm::ref<u8>(cs + 0u);
    const u32 want_late = nm::ref<u32>(g_share.want_late_addr);
    // Reserve song 0x41 (65, bank sound 42) exclusively for Chris Jericho's Millennium Countdown
    // in inst_bank[42]; Mideon's late song (which also targeted 65 in content.bin) is routed
    // dynamically on Mideon's own entrance without clobbering Jericho's countdown!
    if (i >= g_share.ct_song_late0) {
        if (s == 0x41u) return false;
        return ((want_late >> (i - g_share.ct_song_late0)) & 1u) != 0u;
    }
    for (u32 k = 0; k < g_share.ct_song_late_n; k++) {
        const u8 ls = nm::ref<u8>(g_share.ct_song_addr + (g_share.ct_song_late0 + k) * 28u);
        if (ls == 0x41u) continue;
        if (((want_late >> k) & 1u) != 0u && ls == s) {
            return false;
        }
    }
    const bool want_media = nm::ref<u32>(g_share.want_media_addr) != 0u;
    const bool want_bs = nm::ref<u32>(g_share.want_bs_addr) != 0u;
    return want_media || (want_bs && s == 0x18u) || (s == 68u && extras_has_nmplus());
}

// Saved Jericho countdown script pointer in inst_bank[42] so Mideon's late 0x41 theme can play
// on Mideon's entrance without permanently overwriting Jericho's Millennium Countdown.
u32 g_jericho_countdown_scr = 0u;
// Saved stock ROM RAW IS WAR script pointer in inst_bank[18] (song 0x29, slot 19) so neutral-fallback
// folder wrestlers always play the authentic stock No Mercy theme even when NM+ V3 media replaces bank sound 18.
u32 g_stock_raw_theme_scr = 0u;

void ensure_song29_bank_script(u32 inst_bank, bool use_stock_raw) {
    if (!inst_bank) return;
    const u32 at = bank_sound_addr(inst_bank, 0x29u - SONG_FIRST);
    u32 nmplus_scr = 0u;
    u32 saved_orig = 0u;
    bool nmplus_wanted = false;
    for (u32 i = 0; i < g_share.ct_song_ext0; i++) {
        if (nm::ref<u8>(g_share.ct_song_addr + i * 28u) == 0x29u) {
            nmplus_scr = g_share.scripts_addr + i * 24u;
            saved_orig = nm::ref<u32>(g_share.orig_sound_addr + 4u * i);
            nmplus_wanted = song_wanted_native(i);
            break;
        }
    }
    if (saved_orig != 0u) g_stock_raw_theme_scr = saved_orig;
    const u32 cur = nm::ref<u32>(at);
    if (g_stock_raw_theme_scr == 0u && cur != 0u && cur != nmplus_scr) {
        g_stock_raw_theme_scr = cur;
    }
    if (use_stock_raw) {
        if (g_stock_raw_theme_scr != 0u && cur != g_stock_raw_theme_scr) {
            nm::ref<u32>(at) = g_stock_raw_theme_scr;
        }
    } else if (nmplus_wanted && nmplus_scr != 0u && cur != nmplus_scr) {
        nm::ref<u32>(at) = nmplus_scr;
    }
}

void ensure_song41_bank_script(u32 inst_bank, bool for_mideon) {
    if (!inst_bank) return;
    const u32 at = bank_sound_addr(inst_bank, 0x41u - SONG_FIRST);
    u32 mideon_scr = 0u;
    const u32 want_late = nm::ref<u32>(g_share.want_late_addr);
    for (u32 k = 0; k < g_share.ct_song_late_n; k++) {
        const u32 idx = g_share.ct_song_late0 + k;
        const u32 cs = g_share.ct_song_addr + idx * 28u;
        if (nm::ref<u8>(cs + 0u) == 0x41u && nm::ref<u8>(cs + 3u) != 0u && ((want_late >> k) & 1u) != 0u) {
            mideon_scr = g_share.scripts_addr + idx * 24u;
            break;
        }
    }
    if (!mideon_scr) return;
    const u32 cur = nm::ref<u32>(at);
    if (cur != mideon_scr) g_jericho_countdown_scr = cur;
    if (for_mideon) {
        nm::ref<u32>(at) = mideon_scr;
    } else if (g_jericho_countdown_scr != 0u && cur == mideon_scr) {
        nm::ref<u32>(at) = g_jericho_countdown_scr;
    }
}

// Builds a silent wave record at `wave`: zeroed, with a fixed length, a one-entry book and a loop over the whole wave.
void silent_wave_native(u32 wave) {
    for (u32 i = 0; i < WAVE_SIZE; i++) nm::ref<u8>(wave + i) = 0u;
    const nm::view::ALWaveTableView wt(wave);
    wt.len() = static_cast<s32>(SILENT_WAVE_LEN);
    wt.flags() = 1u;
    wt.at<u32>(0x18) = 2u;
    wt.at<u32>(0x1C) = 1u;
    const nm::view::ALADPCMloopView loop(wave + 0xA0u);
    loop.start() = 0;
    loop.end_u() = SILENT_WAVE_LEN / 9u * 16u;
    loop.count() = -1;
}

// Puts back every replaced bank sound and song table entry for the stock-numbered content songs.
void sounds_restore_native() {
    const u32 inst_bank = nm::ref<u32>(g_share.inst_bank_addr);
    for (u32 i = 0; i < g_share.ct_song_ext0; i++) {
        const u32 orig = nm::ref<u32>(g_share.orig_sound_addr + 4u * i);
        if (!orig) continue;
        const u32 s = nm::ref<u8>(g_share.ct_song_addr + i * 28u);
        const u32 at = bank_sound_addr(inst_bank, s - SONG_FIRST);
        const u32 scr = g_share.scripts_addr + i * 24u;
        if (nm::ref<u32>(at) == scr) nm::ref<u32>(at) = orig;
        nm::ref<u32>(g_share.orig_sound_addr + 4u * i) = 0u;
        nm::ref<u16>(g_share.media_songs_addr + 2u * s) = nm::ref<u16>(g_share.orig_song_addr + 2u * i);
    }
}

// Undoes the music bank extension: restores sounds, instrument tables and counts if the bank is
// still ours, then forgets the bank.
void uninstall_native() {
    const u32 inst_bank = nm::ref<u32>(g_share.inst_bank_addr);
    if (!inst_bank) return;
    if (bank_ours_native(static_cast<u32>(static_cast<s32>(nm::music_bank())))) {
        const nm::view::SampleBankView ctl(nm::ref<u32>(g_share.inst_ctl_addr));
        const nm::view::SoundEffectBankView bank_v(inst_bank);
        sounds_restore_native();
        ctl.instrument_count() = static_cast<s32>(g_orig_count);
        ctl.table_24() = static_cast<s32>(g_orig_level);
        ctl.word_28() = static_cast<s32>(g_orig_tune);
        ctl.table_2c() = static_cast<s32>(g_orig_waves);
        bank_v.at<u32>(BANK_MAPS) = g_orig_maps;
        bank_v.entries() = P<void>(g_orig_map);
    }
    for (u32 i = 0; i < g_share.ct_songs; i++) nm::ref<u32>(g_share.orig_sound_addr + 4u * i) = 0u;
    nm::ref<u32>(g_share.inst_bank_addr) = 0u;
    g_snd_last_bank = 0u;
}

// Extends the music bank: copies its instrument level/tune/wave/map tables into the mod's larger
// tables, appends the content instruments, the folder themes and (if room) a silent instrument,
// builds their play scripts and repoints the bank at the new tables.
void install_native(u32 bank) {
    const nm::view::SoundEffectBankView bank_v(bank);
    const u32 ctl_addr = static_cast<u32>(static_cast<s32>(bank_v.wave_data()));
    if (!is_game_ptr(ctl_addr)) return;
    const nm::view::SampleBankView ctl(ctl_addr);
    const u32 n = static_cast<u32>(static_cast<s32>(ctl.instrument_count()));
    const u32 n_maps = bank_v.at<u32>(BANK_MAPS);
    const u32 l = static_cast<u32>(static_cast<s32>(ctl.table_24()));
    const u32 t = static_cast<u32>(static_cast<s32>(ctl.word_28()));
    const u32 w = static_cast<u32>(static_cast<s32>(ctl.table_2c()));
    const u32 m = static_cast<u32>(bank_v.entries());
    // Work out how many folder themes and whether the silent instrument fit under the instrument limit.
    const u32 ct_inst_n = g_share.ct_instruments;
    if (n == 0u || n + ct_inst_n > MAX_INSTRUMENTS || n_maps == 0u || n_maps + ct_inst_n > MAX_INSTRUMENTS) return;
    s32 nf = nm::ref<s32>(g_share.folder_themes_read_addr);
    if (nf < 0) nf = 0;
    if (static_cast<u32>(nf) > FOLDER_THEMES) nf = static_cast<s32>(FOLDER_THEMES);
    if (nf > static_cast<s32>(MAX_INSTRUMENTS - (n + ct_inst_n))) nf = static_cast<s32>(MAX_INSTRUMENTS - (n + ct_inst_n));
    if (nf > static_cast<s32>(MAX_INSTRUMENTS - (n_maps + ct_inst_n))) nf = static_cast<s32>(MAX_INSTRUMENTS - (n_maps + ct_inst_n));
    nm::ref<u32>(g_share.folder_themes_on_addr) = static_cast<u32>(nf);
    const u32 ns = (n + ct_inst_n + static_cast<u32>(nf) < MAX_INSTRUMENTS &&
                    n_maps + ct_inst_n + static_cast<u32>(nf) < MAX_INSTRUMENTS) ? 1u : 0u;
    nm::ref<u32>(g_share.silent_on_addr) = 0u;
    if (!is_game_ptr(l) || !is_game_ptr(t) || !is_game_ptr(w) || !is_game_ptr(m)) return;
    // Copy the bank's existing instrument tables.
    for (u32 i = 0; i < n; i++) {
        nm::ref<u8>(g_share.lvl_addr + i) = nm::ref<u8>(l + i);
        nm::ref<u32>(g_share.tune_addr + 4u * i) = nm::ref<u32>(t + 4u * i);
        nm::ref<u32>(g_share.waves_addr + 4u * i) = nm::ref<u32>(w + 4u * i);
    }
    for (u32 i = 0; i < n_maps; i++) nm::ref<u16>(g_share.map_addr + 2u * i) = nm::ref<u16>(m + 2u * i);
    // Content instruments: wave record pointing into the theme ROM area, with level, tune and map entry.
    for (u32 j = 0; j < ct_inst_n; j++) {
        const u32 ci = g_share.ct_inst_addr + j * 0xE4u;
        const u32 wave = THEME_WAVE_RAM + WAVE_SIZE * j;
        for (u32 i = 0; i < WAVE_SIZE; i++) nm::ref<u8>(wave + i) = nm::ref<u8>(ci + 8u + i);
        const nm::view::ALWaveTableView wt(wave);
        wt.base() = static_cast<s32>(THEME_ROM + static_cast<u32>(nm::ref<u32>(ci + 0u)));
        wt.loop_u32() = (nm::ref<u8>(ci + 0xE0u) != 0u) ? (wave + 0xA0u) : 0u;
        wt.book_u32() = wave + 0x18u;
        nm::ref<u8>(g_share.lvl_addr + n + j) = nm::ref<u8>(ci + 0xD8u);
        nm::ref<u32>(g_share.tune_addr + 4u * (n + j)) = nm::ref<u32>(ci + 0xDCu);
        nm::ref<u32>(g_share.waves_addr + 4u * (n + j)) = wave;
        nm::ref<u16>(g_share.map_addr + 2u * (n_maps + j)) = static_cast<u16>(n + j);
    }
    // Content song scripts, with the instrument byte patched to the new map index.
    for (u32 i = 0; i < g_share.ct_songs; i++) {
        const u32 cs = g_share.ct_song_addr + i * 28u;
        const u32 scr = g_share.scripts_addr + i * 24u;
        const u8 len = nm::ref<u8>(cs + 3u);
        for (u32 k = 0; k < len; k++) nm::ref<u8>(scr + k) = nm::ref<u8>(cs + 4u + k);
        if (len) nm::ref<u8>(scr + static_cast<u8>(nm::ref<u8>(cs + 2u))) = static_cast<u8>(n_maps + static_cast<u8>(nm::ref<u8>(cs + 1u)));
        nm::ref<u32>(g_share.orig_sound_addr + 4u * i) = 0u;
    }
    // Helper: write kThemeScript into a 24-byte slot with proper 1-byte (< 0x80) or 2-byte varint
    // (>= 0x80) encoding for opcode 0x81 (eng_script_set_instrument). Prevents indices >= 0x80
    // (folder_themes[17..63] and silent_sound) from consuming the following 0xA3 opcode as low byte!
    auto write_theme_script = [](u32 scr, u32 inst_idx) {
        u32 out = 0u;
        for (u32 k = 0u; k < THEME_SCRIPT_LEN; k++) {
            if (k == THEME_SCRIPT_AT) {
                if (inst_idx >= 0x80u) {
                    nm::ref<u8>(scr + out++) = static_cast<u8>(0x80u | ((inst_idx >> 8) & 0x7Fu));
                    nm::ref<u8>(scr + out++) = static_cast<u8>(inst_idx & 0xFFu);
                } else {
                    nm::ref<u8>(scr + out++) = static_cast<u8>(inst_idx);
                }
            } else {
                nm::ref<u8>(scr + out++) = kThemeScript[k];
            }
        }
    };
    // Folder themes: one instrument, wave and script each, plus their song table entries.
    const u32 folder_song0 = g_share.songs_n;
    const u32 folder_sound0 = g_share.sound_ext0 + g_share.ext_slots_n;
    for (s32 j = 0; j < nf; j++) {
        const u32 ft = g_share.folder_themes_addr + static_cast<u32>(j) * g_share.folder_theme_stride;
        const u32 at = ct_inst_n + static_cast<u32>(j);
        const u32 wave = THEME_WAVE_RAM + WAVE_SIZE * at;
        for (u32 i = 0; i < WAVE_SIZE; i++) nm::ref<u8>(wave + i) = nm::ref<u8>(ft + 8u + i);
        const nm::view::ALWaveTableView wt(wave);
        wt.base() = static_cast<s32>(FOLDER_THEME_ROM + (static_cast<u32>(j) << 24));
        wt.loop_u32() = (nm::ref<u8>(ft + 0xD9u) != 0u) ? (wave + 0xA0u) : 0u;
        wt.book_u32() = wave + 0x18u;
        nm::ref<u8>(g_share.lvl_addr + n + at) = nm::ref<u8>(ft + 0xD8u);
        nm::ref<u32>(g_share.tune_addr + 4u * (n + at)) = nm::ref<u32>(ft + 0xDCu);
        nm::ref<u32>(g_share.waves_addr + 4u * (n + at)) = wave;
        nm::ref<u16>(g_share.map_addr + 2u * (n_maps + at)) = static_cast<u16>(n + at);
        const u32 scr = g_share.scripts_addr + (g_share.ct_songs + static_cast<u32>(j)) * 24u;
        write_theme_script(scr, n_maps + at);
        nm::ref<u16>(g_share.media_songs_addr + 2u * (folder_song0 + static_cast<u32>(j))) =
            static_cast<u16>(folder_sound0 + static_cast<u32>(j));
    }
    // Silent instrument: borrows the first content wave if it has data, else a generated silent wave.
    if (ns) {
        const u32 at = ct_inst_n + static_cast<u32>(nf);
        const u32 wave = THEME_WAVE_RAM + WAVE_SIZE * at;
        const u32 ci0 = g_share.ct_inst_addr;
        const bool lend = (nm::ref<u32>(ci0 + 4u) != 0u);
        if (lend) {
            for (u32 i = 0; i < WAVE_SIZE; i++) nm::ref<u8>(wave + i) = nm::ref<u8>(ci0 + 8u + i);
        } else {
            silent_wave_native(wave);
        }
        const nm::view::ALWaveTableView wt(wave);
        wt.base() = static_cast<s32>(SILENT_ROM);
        wt.loop_u32() = (!lend || nm::ref<u8>(ci0 + 0xE0u) != 0u) ? (wave + 0xA0u) : 0u;
        wt.book_u32() = wave + 0x18u;
        nm::ref<u8>(g_share.lvl_addr + n + at) = 0u;
        nm::ref<u32>(g_share.tune_addr + 4u * (n + at)) = lend ? static_cast<u32>(nm::ref<u32>(ci0 + 0xDCu)) : SILENT_TUNE;
        nm::ref<u32>(g_share.waves_addr + 4u * (n + at)) = wave;
        nm::ref<u16>(g_share.map_addr + 2u * (n_maps + at)) = static_cast<u16>(n + at);
        const u32 scr = g_share.scripts_addr + (g_share.ct_songs + FOLDER_THEMES) * 24u;
        write_theme_script(scr, n_maps + at);
        nm::ref<u32>(g_share.silent_on_addr) = 1u;
    }
    // Remember the original tables, then switch the bank over.
    g_orig_count = n;
    g_orig_level = l;
    g_orig_tune = t;
    g_orig_waves = w;
    g_orig_maps = n_maps;
    g_orig_map = m;
    ctl.table_24() = static_cast<s32>(g_share.lvl_addr);
    ctl.word_28() = static_cast<s32>(g_share.tune_addr);
    ctl.table_2c() = static_cast<s32>(g_share.waves_addr);
    ctl.instrument_count() = static_cast<s32>(n + ct_inst_n + static_cast<u32>(nf) + ns);
    bank_v.entries() = P<void>(g_share.map_addr);
    bank_v.at<u32>(BANK_MAPS) = n_maps + ct_inst_n + static_cast<u32>(nf) + ns;
    nm::ref<u32>(g_share.inst_bank_addr) = bank;
    nm::ref<u32>(g_share.inst_ctl_addr) = ctl_addr;
    nm::ref<u32>(g_share.dbg_theme_installs_addr) += 1u;
    g_snd_last_bank = 0u;
}

// Brings the bank's sound entries in line with the wishes, in two passes: first restore songs no
// longer wanted, then install the scripts of wanted songs (saving the originals on first use).
void sounds_update_native() {
    const u32 inst_bank = nm::ref<u32>(g_share.inst_bank_addr);
    for (int pass = 0; pass < 2; pass++) {
        for (u32 i = 0; i < g_share.ct_song_ext0; i++) {
            const u32 s = nm::ref<u8>(g_share.ct_song_addr + i * 28u);
            const u32 at = bank_sound_addr(inst_bank, s - SONG_FIRST);
            const u32 song = g_share.media_songs_addr + 2u * s;
            const u32 scr = g_share.scripts_addr + i * 24u;
            const u32 orig = nm::ref<u32>(g_share.orig_sound_addr + 4u * i);
            if (song_wanted_native(i)) {
                if (!pass) continue;
                if (!orig) {
                    nm::ref<u32>(g_share.orig_sound_addr + 4u * i) = nm::ref<u32>(at);
                    nm::ref<u16>(g_share.orig_song_addr + 2u * i) = nm::ref<u16>(song);
                }
                if (nm::ref<u32>(at) != scr) nm::ref<u32>(at) = scr;
                if (nm::ref<u16>(song) != static_cast<u16>(s - SONG_FIRST)) nm::ref<u16>(song) = static_cast<u16>(s - SONG_FIRST);
            } else if (orig && !pass) {
                if (nm::ref<u32>(at) == scr) nm::ref<u32>(at) = orig;
                nm::ref<u16>(song) = nm::ref<u16>(g_share.orig_song_addr + 2u * i);
                nm::ref<u32>(g_share.orig_sound_addr + 4u * i) = 0u;
            }
        }
    }
}

// True if there is anything of ours to play: an extended content song with a script, or a folder theme.
bool ours_to_play_native() {
    for (u32 i = g_share.ct_song_ext0; i < g_share.ct_songs; i++) {
        if (nm::ref<u8>(g_share.ct_song_addr + i * 28u + 3u) != 0u) return true;
    }
    return static_cast<s32>(nm::ref<s32>(g_share.folder_themes_read_addr)) > 0;
}

// Per-frame media upkeep: stores the wishes (Big Show, media, late songs), installs, updates or
// removes the bank extension accordingly, refreshes the entrance tables and runs pending video frame swaps.
void media_frame_impl(s32 on, s32 bs, s32 media, u32 late) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    if (!extras_has_nmplus()) { bs = 0; media = 0; }
    nm::ref<u32>(g_share.want_bs_addr) = static_cast<u32>(bs);
    nm::ref<u32>(g_share.want_media_addr) = static_cast<u32>(media);
    nm::ref<u32>(g_share.want_late_addr) = late;
    const u32 bank = static_cast<u32>(static_cast<s32>(nm::music_bank()));
    if (bs || media || late || (on && ours_to_play_native())) {
        const u32 inst_bank = nm::ref<u32>(g_share.inst_bank_addr);
        if (inst_bank && !bank_ours_native(bank)) {
            nm::ref<u32>(g_share.inst_bank_addr) = 0u;
            g_snd_last_bank = 0u;
            for (u32 i = 0; i < g_share.ct_songs; i++) nm::ref<u32>(g_share.orig_sound_addr + 4u * i) = 0u;
        }
        if (nm::ref<u32>(g_share.inst_bank_addr) == 0u && is_game_ptr(bank)) install_native(bank);
        const u32 cur_inst_bank = nm::ref<u32>(g_share.inst_bank_addr);
        if (cur_inst_bank != 0u &&
            (cur_inst_bank != g_snd_last_bank || bs != g_snd_last_bs || media != g_snd_last_media || late != g_snd_last_late)) {
            sounds_update_native();
            g_snd_last_bank = cur_inst_bank;
            g_snd_last_bs = bs;
            g_snd_last_media = media;
            g_snd_last_late = late;
        }
    } else {
        uninstall_native();
    }
    media_entrance_tables_native();
    native_files_media_post();
}

// Converts a loaded 64x64 CI4 "TEX" frame in place to CI8 with a 256-entry palette area, working backwards.
void frame_make_ci8_native(u32 d) {
    const nm::view::PictureFileView pic(d);
    if (nm::ref<u32>(d) != 0x54455800u || pic.width() != 64u || pic.height() != 64u ||
        pic.bits() != 4u || pic.colour_count() != 16u) return;
    const u32 from = d + 16u + 16u * 2u;
    const u32 to = d + 16u + 256u * 2u;
    for (u32 i = (64u * 64u) / 2u; i-- > 0u; ) {
        const u8 b = nm::ref<u8>(from + i);
        nm::ref<u8>(to + 2u * i) = static_cast<u8>(b >> 4);
        nm::ref<u8>(to + 2u * i + 1u) = static_cast<u8>(b & 0x0Fu);
    }
    for (u32 a = from; a < to; a++) nm::ref<u8>(a) = 0u;
    pic.bits() = 8u;
    pic.colour_count() = 256u;
}

// Supplies frame k of Titantron video v at dest. Returns 1 when the frame was written, 2 when it is a
// ROM frame and `rom` is 0 (not loaded), 0 when there is no such frame. *time_out gets the frame time.
s32 media_tron_frame_impl(s32 v, s32 k, u32 dest, s32 rom, s32* time_out) {
    if (!g_shared.load(std::memory_order_acquire) || k < 0) return 0;
    const u32 fsz = g_share.ct_frame_size;
    // Folder video: frames lie back to back in the video's pack.
    if (is_folder_video_native(v)) {
        const u32 idx = static_cast<u32>(v) - g_share.folder_video0;
        const u32 fv = g_share.folder_videos_addr + idx * 12u;
        const u32 frames = nm::ref<u32>(fv + 8u);
        if (static_cast<u32>(k) >= frames) return 0;
        const u32 pack_addr = arcade_packs_address(lift_rdram, static_cast<int32_t>(nm::ref<s32>(fv + 4u)));
        if (!is_game_ptr(pack_addr)) return 0;
        const u32 from = pack_addr + static_cast<u32>(k) * fsz;
        for (u32 i = 0; i < fsz; i++) nm::ref<u8>(dest + i) = nm::ref<u8>(from + i);
        *time_out = 4;
        return 1;
    }
    // WM2000 port video: the video table gives a frame index and time; the frame comes from the port pack.
    if (port_video_native(v)) {
        const u32 idx = static_cast<u32>(v) - g_share.wmp_video0;
        if (static_cast<u32>(k) >= g_share.wmp_video_len) return 0;
        const u32 w = g_share.wmp_video_addr + (idx * g_share.wmp_video_len + static_cast<u32>(k)) * 4u;
        const u16 w0 = nm::ref<u16>(w);
        const u16 w1 = nm::ref<u16>(w + 2u);
        if (w0 == 0xFFFFu || w0 >= g_share.wmp_video_frames) return 0;
        const u32 f = nm::ref<u16>(g_share.wmp_video_frames_addr + (idx * g_share.wmp_video_frames + w0) * 2u);
        if (!f) return 0;
        const u32 pack_addr = arcade_packs_address(lift_rdram, 1 /* PACK_WMPORT */);
        if (!is_game_ptr(pack_addr)) return 0;
        const u32 off = nm::ref<u32>(g_share.wmp_files_addr + 8u * (f - g_share.wmp_file0));
        for (u32 i = 0; i < fsz; i++) nm::ref<u8>(dest + i) = nm::ref<u8>(pack_addr + off + i);
        *time_out = static_cast<s32>(w1 & 0xFFFu);
        return 1;
    }
    // Content video that is wanted: frame from the content pack.
    if (v < 1 || static_cast<u32>(v) > g_share.ct_videos) return 0;
    const bool want_media = nm::ref<u32>(g_share.want_media_addr) != 0u;
    const bool want_bs = nm::ref<u32>(g_share.want_bs_addr) != 0u;
    const bool v_wanted = want_media || (want_bs && static_cast<u32>(v) == VIDEO_BIG_SHOW) ||
                          (static_cast<u32>(v) >= VIDEO_NMPLUS0 && extras_has_nmplus());
    if (v_wanted) {
        if (static_cast<u32>(k) >= g_share.ct_video_frames) return 0;
        const u32 f = nm::ref<u16>(g_share.ct_video_addr + (static_cast<u32>(v - 1) * g_share.ct_video_frames + static_cast<u32>(k)) * 2u);
        const u32 pack_addr = arcade_packs_address(lift_rdram, 0 /* PACK_CONTENT */);
        if (!is_game_ptr(pack_addr)) return 0;
        const u32 off = g_share.content_frames + f * fsz;
        for (u32 i = 0; i < fsz; i++) nm::ref<u8>(dest + i) = nm::ref<u8>(pack_addr + off + i);
        *time_out = 4;
        return 1;
    }
    // Otherwise a stock video: read the frame file from ROM through the game's own list and convert it to CI8.
    if (!entrance_table_loaded_native()) return 0;
    const u32 list = nm::ref<u32>(nm_video_list(static_cast<u32>(v)));
    const u32 ours = g_share.tv_list_addr + static_cast<u32>(v) * g_share.tv_list_stride;
    if (!is_game_ptr(list) || list == ours) return 0;
    const s32 file = nm::ref<s16>(list + 4u * static_cast<u32>(k));
    if (file <= 0) return 0;
    *time_out = static_cast<s32>(static_cast<u16>(nm::ref<u16>(list + 4u * static_cast<u32>(k) + 2u)) & 0xFFFu);
    if (!rom) return 2;
    native::files_read_native(file, static_cast<s32>(dest));
    frame_make_ci8_native(dest);
    return 1;
}

// Export: records the picked Titantron video.
void media_video_picked_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 v = _arg<0, int32_t>(rdram, ctx);
    media_video_picked_native(v);
}

// Export: per-frame media upkeep (on, Big Show wish, media wish, late song bits).
void media_frame_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    media_frame_impl(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx),
                     _arg<2, s32>(rdram, ctx), _arg<3, u32>(rdram, ctx));
}

// Export: supplies a Titantron frame; the time output address is the fifth argument, on the guest stack.
void media_tron_frame_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 v = _arg<0, s32>(rdram, ctx);
    const s32 k = _arg<1, s32>(rdram, ctx);
    const u32 dest = _arg<2, u32>(rdram, ctx);
    const s32 rom = _arg<3, s32>(rdram, ctx);
    const u32 time_ptr = nm::ref<u32>(static_cast<u32>(ctx->r29) + 0x10u);
    s32 t = 0;
    const s32 r = media_tron_frame_impl(v, k, dest, rom, &t);
    if (is_game_ptr(time_ptr)) nm::ref<u32>(time_ptr) = static_cast<u32>(t);
    _return<s32>(ctx, r);
}

// Export: refreshes the entrance tables once the share table has arrived.
void media_entrance_tables_export(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    lift_set_rdram(rdram);
    if (g_shared.load(std::memory_order_acquire)) media_entrance_tables_native();
}

}  // namespace

// Registers the media exports so the mod can call them by name.
void arcade_media_native_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_media_video_picked", media_video_picked_export);
    recomp::overlays::register_base_export("recomp_arcade_media_frame", media_frame_export);
    recomp::overlays::register_base_export("recomp_arcade_media_tron_frame", media_tron_frame_export);
    recomp::overlays::register_base_export("recomp_arcade_media_entrance_tables", media_entrance_tables_export);
}

namespace native {

void bind_media_share(const unsigned int* ptrs) {
    media_bind_impl(ptrs);
}

// Direct native per-frame media upkeep.
void media_frame_direct(int32_t on, int32_t bs, int32_t media, uint32_t late) {
    media_frame_impl(on, bs, media, late);
}

// Direct native "video picked".
void media_video_picked_direct(s32 v) {
    media_video_picked_native(v);
}

// Direct native Titantron frame supply.
s32 media_tron_frame_direct(s32 v, s32 k, u32 dest, s32 rom, s32* time_out) {
    return media_tron_frame_impl(v, k, dest, rom, time_out);
}

// 1 if the Superstar's entrance song is one played through the music bank.
s32 media_entrance_song_plays_direct(u32 id, s32 c) {
    const s32 s = media_entrance_song(static_cast<s32>(id), c);
    return song_by_bank_native(s) ? 1 : 0;
}

// func_8000AAF4: returns the entrance song of Superstar id in costume c. Order: a custom song, then
// the match record's song (when no roster records are loaded) or the roster record's entrance slot
// song, with folder wrestlers routed to natively played media when available.
s32 media_entrance_song(s32 id_arg, s32 c) {
    const u32 id = static_cast<u32>(id_arg);
    const bool ready = g_shared.load(std::memory_order_acquire);
    if (ready) {
        const s32 us = media_user_song_native(id);
        if (us >= 0) return us;
    }
    if (static_cast<s32>(nm::costume_records()) == 0) {
        const s32 s = static_cast<s32>(nm::ref<u8>(MATCH_RECS + 0x114u * match_entry_native(id, c)));
        return ready ? media_song_for_folder_native(id, s) : s;
    }
    const s32 ord = native::roster_id_to_ord(id);
    const u32 rec = static_cast<u32>(native::roster_record(ord, c));
    const u32 slot = nm::view::RosterRecordView::from(rec).at<u8>(REC_MUSIC);
    const s32 ms = ready ? media_slot_song_native(slot) : -1;
    const s32 s = (ms >= 0) ? ms
                : (slot < 80u ? static_cast<s32>(static_cast<s16>(nm::ref<s16>(NM_ENTRANCES + 12u * slot))) : 0x29);
    return ready ? media_song_for_folder_native(id, s) : s;
}

// func_8000AB64: returns the entrance effects word for the Superstar's entrance slot (extended slots
// use the mod's table). In an added arena (choice 10+) the light colour bits are removed.
s32 media_entrance_fx(s32 id_arg, s32 c) {
    const u32 id = static_cast<u32>(id_arg);
    const bool ready = g_shared.load(std::memory_order_acquire);
    if (ready) media_entrance_tables_native();
    const s32 ord = native::roster_id_to_ord(id);
    const u32 rec = static_cast<u32>(native::roster_record(ord, c));
    const u32 slot = nm::view::RosterRecordView::from(rec).at<u8>(REC_MUSIC);
    if (arcade_wrestler_uses_neutral_music_native(id) || slot == 19u) {
        return 0; // Neutral stock fallback never triggers wrestler-specific pyro or lighting FX.
    }
    u32 fx = 0u;
    if (ready && slot >= g_share.ext_slot0 && slot < g_share.ext_slot0 + g_share.ext_slots_n) {
        fx = nm::ref<u32>(g_share.ext_slot_fx_addr + 4u * (slot - g_share.ext_slot0));
    } else if (slot < 80u) {
        fx = nm::ref<u32>(NM_ENTRANCES + 4u + 12u * slot);
    }
    const int32_t cur_arena = arcade_choice_current_native(static_cast<u8>(nm::match_venue()));
    return static_cast<s32>(cur_arena >= 10 ? (fx & ~FX_COLOUR) : fx);
}

// func_800E22D8: resolves the song for a Royal Rumble run-in entrant, records the id and song for the
// game (and for the ring-song check) and returns 1 if there is a song to play.
s32 media_entrant_song(s32 id_arg, s32 c) {
    const s32 id = static_cast<s16>(id_arg);
    nm::ref<u16>(nm::addr::media_entrant_song_id) = static_cast<u16>(id);
    s32 s = (id >= 0) ? media_entrance_song(id, static_cast<s32>(static_cast<u32>(c) & 0xFFFFu)) : -1;
    const u32 songs_end = g_shared.load(std::memory_order_acquire)
                              ? (g_share.song_ext0 + g_share.ext_slots_n + FOLDER_THEMES)
                              : STOCK_SONGS_END;
    if (static_cast<u16>(s) >= songs_end) s = -1;
    if (s > 0 && g_shared.load(std::memory_order_acquire)) {
        nm::ref<u32>(g_share.asked_id_addr) = static_cast<u32>(id);
        nm::ref<u32>(g_share.asked_song_addr) = static_cast<u32>(s);
    }
    nm::rumble_entrant_song_id() = static_cast<s16>(s);
    return static_cast<s16>(s) > 0 ? 1 : 0;
}

// func_800037EC: plays sound `snd_arg` from the music bank and returns its handle (0 if sound is
// locked or it cannot play). Logs the request, stops the music, lets natively played entrance media
// replace the sound with the silent one, and builds an extended bank copy for sounds past the game's 200.
s32 media_play_sound(s32 snd_arg) {
    const bool ready = g_shared.load(std::memory_order_acquire);
    if (ready) nm::ref<u32>(g_share.dbg_last_snd_addr) = static_cast<u32>(static_cast<s32>(static_cast<s16>(snd_arg)));
    {
        const u32 n = nm::ref<u32>(nm::addr::media_ring_count);
        nm::ptr<u32>(nm::addr::media_sound_log_ring)[static_cast<s32>(n & 7u)] = static_cast<u32>(static_cast<u16>(snd_arg));
        nm::ref<u32>(nm::addr::media_ring_count) = n + 1u;
    }
    if (static_cast<s16>(nm::sound_off()) != 0) return 0;
    native::hooks_music_stop(0u);
    u32 bank = static_cast<u32>(static_cast<s32>(nm::music_bank()));
    s32 snd = static_cast<s16>(snd_arg);
    if (ready) {
        const bool in_pre = is_pre_entrance_substep_native();
        // Keep inst_bank[18] (song 0x29, slot 19) playing authentic stock RAW IS WAR for neutral-fallback wrestlers
        // even when NM+ V3 media replaces bank sound 18 for stock Undertaker.
        if (snd == static_cast<s32>(0x29u - SONG_FIRST) && bank_ours_native(bank)) {
            u32 wid = 0u;
            const s32 who = nm::entering_entrant();
            if (is_entrance_active_native() && who >= 0 && who < nm::consts::Slots::kStockSlotCount) {
                wid = nm::ptr<u32>(nm::addr::match_slot_superstars)[who] & 0xFFFFu;
            } else {
                const s32 asked = nm::ref<s32>(g_share.asked_id_addr);
                if (asked > 0) wid = static_cast<u32>(asked) & 0xFFFFu;
            }
            const bool use_stock_raw = (wid != 0u && arcade_wrestler_uses_neutral_music_native(wid));
            ensure_song29_bank_script(bank, use_stock_raw);
        }
        // Keep inst_bank[42] (song 0x41) cleanly routed: Jericho countdown during sub-step 0, Mideon theme only for Mideon.
        if (snd == static_cast<s32>(0x41u - SONG_FIRST) && bank_ours_native(bank)) {
            bool for_mideon = false;
            if (!in_pre) {
                const s32 who = nm::entering_entrant();
                if (is_entrance_active_native() && who >= 0 && who < nm::consts::Slots::kStockSlotCount) {
                    const u32 wid = nm::ptr<u32>(nm::addr::match_slot_superstars)[who] & 0xFFFFu;
                    if (wid == 0x050Au) for_mideon = true;
                } else if (static_cast<u32>(nm::ref<s32>(g_share.asked_id_addr)) == 0x050Au) {
                    for_mideon = true;
                }
            }
            ensure_song41_bank_script(bank, for_mideon);
        }
        // Never let main entrance theme/Titantron hijack sub-step 0 (Jericho's Millennium Countdown or custom pre_entrance.mp4)!
        s32 native_bits = (in_pre || arcade_media_pre_entrance_active()) ? 0 : tron_music_on_native();
        // A ring song asked for earlier (outside an entrance) may also be played natively.
        {
            const s32 asked_id = nm::ref<s32>(g_share.asked_id_addr);
            const s32 asked_song = nm::ref<s32>(g_share.asked_song_addr);
            const u32 songs_end = g_share.song_ext0 + g_share.ext_slots_n + FOLDER_THEMES;
            const bool in_ent = is_entrance_active_native();
            const bool asked = asked_id > 0 && asked_song > 0 && static_cast<u32>(asked_song) < songs_end &&
                               !in_ent &&
                               static_cast<s16>(nm::ref<s16>(g_share.media_songs_addr + 2u * static_cast<u32>(asked_song))) == snd;
            if (native_bits == 0 && asked) {
                native_bits = tron_ring_song_native(static_cast<u32>(asked_id));
            }
            nm::ref<u32>(g_share.asked_id_addr) = static_cast<u32>(-1);
        }
        // When native media is playing, substitute the silent sound; without a silent sound the native media is cancelled.
        const s32 silent_on = nm::ref<s32>(g_share.silent_on_addr);
        const s32 themes_on = nm::ref<s32>(g_share.folder_themes_on_addr);
        const u32 folder_sound0 = g_share.sound_ext0 + g_share.ext_slots_n;
        const s32 silent_sound = static_cast<s32>(folder_sound0) + themes_on;
        const s32 media_sound = static_cast<s32>(folder_sound0 + FOLDER_THEMES + 1u);
        const bool silent_ok = silent_on != 0 && nm::ref<u32>(g_share.inst_bank_addr) != 0u &&
                               bank_ours_native(bank) &&
                               static_cast<u32>(static_cast<s32>(nm::view::SoundEffectBankView(bank).entry_count())) == BANK_SOUNDS_GAME;
        if (snd == media_sound) {
            if ((native_bits & (NATIVE_THEME | NATIVE_VIDEO_SND)) == 0 || !silent_ok) return 0;
            snd = silent_sound;
            nm::ref<u32>(g_share.dbg_silent_songs_addr) += 1u;
        } else if ((native_bits & (NATIVE_THEME | NATIVE_VIDEO_SND)) != 0) {
            if (silent_ok) {
                snd = silent_sound;
                nm::ref<u32>(g_share.dbg_silent_songs_addr) += 1u;
            } else {
                tron_native_cancel_native();
            }
        }
        // Extended sound: copy the bank header and sounds, then append the extended slots, folder themes and silent sound.
        if (snd >= static_cast<s32>(g_share.sound_ext0)) {
            if (nm::ref<u32>(g_share.inst_bank_addr) == 0u || !bank_ours_native(bank) ||
                static_cast<u32>(static_cast<s32>(nm::view::SoundEffectBankView(bank).entry_count())) != BANK_SOUNDS_GAME) {
                return 0;
            }
            const u32 b = g_share.ext_bank_addr;
            for (u32 i = 0; i < 0x18u + 8u * BANK_SOUNDS_GAME; i += 4u) {
                nm::ref<u32>(b + i) = nm::ref<u32>(bank + i);
            }
            const u32 prio = nm::ref<u32>(bank + 0x1Cu + 8u * THEME_PRIO_SOUND);
            for (u32 k = 0; k < g_share.ext_slots_n; k++) {
                const u32 idx = g_share.ct_song_ext0 + k;
                nm::ref<u32>(b + 0x18u + 8u * (g_share.sound_ext0 + k)) = g_share.scripts_addr + idx * 24u;
                nm::ref<u32>(b + 0x1Cu + 8u * (g_share.sound_ext0 + k)) = prio;
            }
            for (s32 k = 0; k < themes_on; k++) {
                const u32 idx = g_share.ct_songs + static_cast<u32>(k);
                nm::ref<u32>(b + 0x18u + 8u * (folder_sound0 + static_cast<u32>(k))) = g_share.scripts_addr + idx * 24u;
                nm::ref<u32>(b + 0x1Cu + 8u * (folder_sound0 + static_cast<u32>(k))) = prio;
            }
            if (silent_on != 0) {
                const u32 idx = g_share.ct_songs + FOLDER_THEMES;
                nm::ref<u32>(b + 0x18u + 8u * static_cast<u32>(silent_sound)) = g_share.scripts_addr + idx * 24u;
                nm::ref<u32>(b + 0x1Cu + 8u * static_cast<u32>(silent_sound)) = prio;
            }
            nm::view::SoundEffectBankView(b).entry_count() =
                static_cast<s32>(BANK_SOUNDS_GAME + g_share.ext_slots_n + static_cast<u32>(themes_on) + (silent_on ? 1u : 0u));
            bank = b;
        }
    }
    native::aud_set_next_sound_bank(bank);
    const s32 h = static_cast<s32>(static_cast<u32>(native::chs_start_sound_from_bank(snd)));
    nm::sound_handle() = h;
    if (ready) nm::ref<u32>(g_share.dbg_last_snd_h_addr) = static_cast<u32>(h);
    return h;
}

// Returns the winner's entrance song for the after-match music: 0xA when the rules flag 0x100000 is
// set and slot 0 did not win, 0x16 as the default, otherwise the song of the highest-numbered
// winning slot (recorded as "asked" for the ring-song check).
s32 media_winner_song(void) {
    const s32 n = nm_slot_count();
    const u32 f = static_cast<u32>(static_cast<s32>(nm::match_result_bits()));
    const u32 more = static_cast<u32>(static_cast<s32>(nm::rw_wide_winner_bits()));
    if ((static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kRule100000) != 0u &&
        (f & nm::consts::MatchResultBits::kWinnerSlot0) == 0u) {
        return nm::consts::ResultMusic::kRule100000Slot0Lost;
    }
    if (n <= 0) return nm::consts::ResultMusic::kDefaultTrack;
    s32 w = (f & nm::consts::MatchResultBits::kWinnerSlot0) ? 0 : nm::consts::Slots::kNoSlot;
    for (s32 i = 1; i < n && i < nm::consts::Slots::kFirstWideSlot; i++) {
        if (f & (1u << static_cast<u32>(i))) w = i;
    }
    for (s32 i = nm::consts::Slots::kFirstWideSlot;
         i < n && i < nm::consts::Slots::kFirstWideSlot + nm::consts::Slots::kMaxWideSlots; i++) {
        if ((more >> static_cast<u32>(i - nm::consts::Slots::kFirstWideSlot)) & 1u) w = i;
    }
    if (w < 0) return nm::consts::ResultMusic::kDefaultTrack;
    const s32 id = static_cast<s16>(nm::ptr<s16>(nm::addr::model_slot_superstars)[w]);
    const s32 c = static_cast<s32>(static_cast<u8>(nm::ptr<u8>(nm::addr::model_slot_costumes)[w]));
    if (id <= 0) return nm::consts::ResultMusic::kDefaultTrack;
    const s32 s = media_entrance_song(id, c);
    const bool ready = g_shared.load(std::memory_order_acquire);
    const u32 songs_end = ready ? (g_share.song_ext0 + g_share.ext_slots_n + FOLDER_THEMES) : STOCK_SONGS_END;
    if (static_cast<u16>(s - static_cast<s32>(SONG_FIRST)) < songs_end - SONG_FIRST) {
        if (ready) {
            nm::ref<u32>(g_share.asked_id_addr) = static_cast<u32>(id);
            nm::ref<u32>(g_share.asked_song_addr) = static_cast<u32>(s);
        }
        return static_cast<s32>(static_cast<s16>(s));
    }
    return nm::consts::ResultMusic::kDefaultTrack;
}

// Selects Titantron video v for playback and returns the frame list. A negative v only advances
// the bookkeeping of the current list (frame file, next file and fade alpha). Stock videos use the
// game's lists; port and folder videos get a list built from the carrier frames.
s32 media_video_select(s32 v) {
    const bool ready = g_shared.load(std::memory_order_acquire);
    if (v == 0x20) {
        const s32 t = native_story_tron_video();
        if (t > 0) v = t;
    }
    if (ready) {
        if (v >= 0) media_video_picked_native(v);
        else media_entrance_tables_native();
    }
    // v < 0: publish the current entry's file, the next entry's file (following a jump) and the fade alpha.
    if (v < 0) {
        const u32 list = static_cast<u32>(static_cast<s32>(nm::video_list()));
        if (!list) return 0;
        const u32 e = list + static_cast<u32>(static_cast<s32>(nm::video_entry())) * 2u;
        nm::video_frame_file() = static_cast<s32>(static_cast<s16>(nm::ref<s16>(e)));
        s32 n = nm::ref<s16>(e + 4u);
        if (n < 0) {
            const s32 jump = nm::ref<s16>(e + 6u);
            n = nm::ref<s16>(list + static_cast<u32>(jump * 4));
        }
        nm::video_next_file() = n;
        const s32 t = nm::ref<s16>(e + 2u);
        s32 alpha = 0xFF;
        const s32 at = nm::video_time();
        if ((t & 0x8000) != 0 && at != 0 && (t & 0xFFF) != 0) {
            alpha = 0xFF - (at * 0xFF) / (t & 0xFFF);
        }
        nm::video_alpha() = alpha;
        return nm::video_list();
    }
    // Pick the frame list by video kind, building it for port and folder videos; unknown videos clear the list.
    if (v >= 1 && v < 0x3A) {
        nm::ref<u32>(nm::addr::vid_num) = static_cast<u32>(v);
        nm::video_list() = static_cast<s32>(nm::ref<u32>(nm_video_list(static_cast<u32>(v))));
    } else if (ready && port_video_native(v)) {
        const u32 idx = static_cast<u32>(v) - g_share.wmp_video0;
        const u32 l = g_share.pv_list_addr + idx * g_share.wmp_video_len * 4u;
        const u32 w = g_share.wmp_video_addr + idx * g_share.wmp_video_len * 4u;
        for (u32 i = 0; i < g_share.wmp_video_len; i++) {
            const u16 w0 = nm::ref<u16>(w + 4u * i);
            const u16 w1 = nm::ref<u16>(w + 4u * i + 2u);
            nm::ref<u16>(l + 4u * i) = (w0 == 0xFFFFu) ? static_cast<u16>(0xFFFFu) : static_cast<u16>(nm::ref<u16>(g_share.tv_carrier_addr + 2u * w0));
            nm::ref<u16>(l + 4u * i + 2u) = w1;
            if (w0 == 0xFFFFu) break;
        }
        nm::ref<u32>(nm::addr::vid_num) = static_cast<u32>(v);
        nm::video_list() = static_cast<s32>(l);
    } else if (ready && is_folder_video_native(v)) {
        const u32 idx = static_cast<u32>(v) - g_share.folder_video0;
        const u32 l = g_share.fv_list_addr + idx * (g_share.tv_carriers_n + 1u) * 4u;
        const u32 frames = nm::ref<u32>(g_share.folder_videos_addr + idx * 12u + 8u);
        const u32 shown = (frames < g_share.tv_carriers_n) ? frames : g_share.tv_carriers_n;
        for (u32 i = 0; i < shown; i++) {
            nm::ref<u16>(l + 4u * i) = nm::ref<u16>(g_share.tv_carrier_addr + 2u * i);
            nm::ref<u16>(l + 4u * i + 2u) = 0x8004u;
        }
        nm::ref<u16>(l + 4u * shown) = 0xFFFFu;
        nm::ref<u16>(l + 4u * shown + 2u) = 0u;
        nm::ref<u32>(nm::addr::vid_num) = static_cast<u32>(v);
        nm::video_list() = static_cast<s32>(l);
    } else {
        nm::video_list() = 0;
        nm::effects_flag() = 0;
        nm::ref<u32>(nm::addr::vid_num) = 0u;
    }
    nm::video_time() = 0;
    nm::video_entry() = 0;
    return nm::video_list();
}

// Background music driver: starts song arg0 with fade time arg1 (arg2 == 0 selects song 0).
// Multi-track songs (table entry with bit 0x4000) load up to four sequence tracks and cross-fade
// between them; other songs stop what is playing and start either a sequence file or a bank sound.
void media_play_song(s32 arg0, s32 arg1, s32 arg2) {
    const bool ready = g_shared.load(std::memory_order_acquire);
    const u32 songs_limit = ready ? (g_share.songs_n + FOLDER_THEMES) : STOCK_SONGS_END;
    const u32 songs_tab = ready ? g_share.media_songs_addr : nm::addr::media_song_table_stock;

    // Tick the two countdown timers, then ignore out-of-range songs and the song already playing.
    const s32 cnt_a = nm::crowd_cue_repeat_timer();
    s32 fade = arg1;
    if (cnt_a >= 0) nm::crowd_cue_repeat_timer() = cnt_a - 1;
    const s16 cnt_b = nm::ref<s16>(nm::addr::bgm_fade_counter);
    if (cnt_b >= 0) nm::ref<s16>(nm::addr::bgm_fade_counter) = static_cast<s16>(cnt_b - 1);

    if ((static_cast<u32>(arg0) & 0xFFFFu) >= songs_limit) return;

    const s32 song_masked = arg0 & -((arg2 << 24) != 0);
    if (static_cast<s16>(arg1) < 2) fade = 2;
    const s32 song_s16 = static_cast<s16>(song_masked);
    const s32 song_off = song_s16 * 2;
    if (song_s16 == static_cast<s16>(nm::ref<s16>(nm::addr::bgm_current_song))) return;

    // Generic per-song host audio override (<game>/music/<song_id>.* or music/songs.json)
    // OR per-arena in-match BGM (<arena>/bgm.mp3 or arena.json["music"]).
    // Yields cleanly to entrance themes, Rumble run-ins, victory music, and stops when leaving a match.
    // QA-21: Restrict arena / source-game in-match BGM strictly to active match gameplay BGM
    // (match_base_song) with no result screen, no show opening, and no entrance/Rumble/winner song!
    std::filesystem::path arena_bgm_path;
    float arena_bgm_gain = 1.0f;
    bool arena_bgm_loop = true;
    const s32 base_match_song = static_cast<s32>(static_cast<s16>(nm::match_base_song()));
    // Live match overlay (ovl_e / gce_run_match) runs with venue_mode == 1 (venue_mode == 3 is entrances/scenes!).
    const bool in_match_now = (nm::venue_mode() == 1u) &&
                              (nm::result_up() == 0) &&
                              !native::show_opening_is_active() &&
                              !is_entrance_active_native() &&
                              !arcade_media_pre_entrance_active();
    const bool has_asked_ring_song = ready && (nm::ref<s32>(g_share.asked_id_addr) > 0) &&
                                     (nm::ref<s32>(g_share.asked_song_addr) == song_s16);
    const bool is_gameplay_bgm_song = (base_match_song > 0 && song_s16 == base_match_song);
    const bool use_arena_bgm = (song_s16 > 0 && in_match_now && is_gameplay_bgm_song && !has_asked_ring_song &&
                                arcade_arenas_in_match_music(arena_bgm_path, arena_bgm_gain, arena_bgm_loop, base_match_song));
    if (use_arena_bgm) {
        std::fprintf(stderr, "[media] arena/game in-match BGM active: song=%d -> %s\n",
                     song_s16, arena_bgm_path.string().c_str());
    }
    if (song_s16 > 0 && (use_arena_bgm || arcade_media_has_song_override(song_s16))) {
        for (u32 i = 0; i < 4u; i++) {
            const u32 slot_addr = nm::addr::bgm_track_handles + i * 4u;
            const s32 h = nm::ref<s32>(slot_addr);
            if (h != 0) {
                if (native::gta_sound_channel_count(h) == 0) {
                    nm::ref<u32>(slot_addr) = 0u;
                } else {
                    native::brc_stop_sound_over(h, static_cast<s32>(static_cast<s16>(fade)));
                }
            }
        }
        if ((native::aud_music_is_playing() << 16) != 0) {
            native::orig_stop_music(static_cast<s32>(static_cast<s16>(fade)));
        }
        // Let entrance Titantron video / wrestler-folder theme (or winner/run-in ring song) win if active,
        // EXCEPT during sub-step 0 (Jericho's countdown / custom pre_entrance.mp4).
        s32 ent_bits = 0;
        if (ready && is_entrance_active_native() && !is_pre_entrance_substep_native() && !arcade_media_pre_entrance_active()) {
            ent_bits = tron_music_on_native();
        } else if (ready) {
            const s32 asked_id = nm::ref<s32>(g_share.asked_id_addr);
            const s32 asked_song = nm::ref<s32>(g_share.asked_song_addr);
            if (asked_id > 0 && asked_song == song_s16) {
                ent_bits = tron_ring_song_native(static_cast<u32>(asked_id));
                nm::ref<u32>(g_share.asked_id_addr) = static_cast<u32>(-1);
            }
        }
        if ((ent_bits & (NATIVE_THEME | NATIVE_VIDEO_SND)) != 0) {
            arcade_media_stop_song_override(0);
            nm::ref<u16>(nm::addr::bgm_current_song) = static_cast<u16>(song_masked);
            nm::ref<u16>(nm::addr::bgm_current_group) = 0xFFFFu;
            nm::ref<u32>(nm::addr::bgm_player_busy) = 0u;
            nm::ref<s16>(nm::addr::bgm_fade_counter) = -1;
            return;
        }
        if (static_cast<s16>(nm::sound_off()) == 0) {
            s32 vol = nm::ref<s16>(nm::addr::bgm_song_volume_table + static_cast<u32>(song_off));
            if (vol == -1) vol = native::aud_music_volume_for_option();
            // N64 music_volume_levels[0..3] = { 96 (Low), 128 (Med), 144 (High), 0 (Off) } out of 255 full-scale
            // (with ~0.707 stereo pan). Scale proportionally against 255 so Low/Med/High all work and match stock N64 BGM!
            const float raw_s = (vol <= 0) ? 0.0f : (static_cast<float>(vol) / 255.0f) * 0.78f;
            const float scale = (raw_s < 0.0f) ? 0.0f : ((raw_s > 1.0f) ? 1.0f : raw_s);
            nm::music_level() = static_cast<s16>(vol);
            if (use_arena_bgm) {
                arcade_media_play_bgm_file(arena_bgm_path, scale, arena_bgm_gain, arena_bgm_loop);
            } else {
                arcade_media_play_song_override(song_s16, scale);
            }
        } else {
            arcade_media_stop_song_override(0);
        }
        nm::ref<u16>(nm::addr::bgm_current_song) = static_cast<u16>(song_masked);
        nm::ref<u16>(nm::addr::bgm_current_group) = 0xFFFFu;
        nm::ref<u32>(nm::addr::bgm_player_busy) = 0u;
        nm::ref<s16>(nm::addr::bgm_fade_counter) = -1;
        return;
    }
    if (arcade_media_song_override_playing()) {
        arcade_media_stop_song_override(static_cast<s32>(static_cast<s16>(fade)));
    }

    const s16 entry = nm::ref<s16>(songs_tab + static_cast<u32>(song_off));
    // Multi-track song: the entry encodes a track group and a track number.
    if (entry > 0 && (entry & 0x4000) != 0) {
        const u32 entry_u = static_cast<u16>(entry);
        nm::ref<u16>(nm::addr::bgm_current_song) = 0u;
        const s32 group = static_cast<s32>((entry_u & 0xBFFFu) << 16) >> 24;
        const s32 track = static_cast<s32>(entry_u & 3u);
        // Different group (or player busy): fade out the old tracks, then load and start all tracks of the group muted except track 0.
        if (nm::ref<u32>(nm::addr::bgm_player_busy) != 0u || group != static_cast<s16>(nm::ref<s16>(nm::addr::bgm_current_group))) {
            nm::ref<u16>(nm::addr::bgm_current_group) = 0xFFFFu;
            for (u32 i = 0; i < 4u; i++) {
                const u32 slot_addr = nm::addr::bgm_track_handles + i * 4u;
                const s32 h = nm::ref<s32>(slot_addr);
                if (h != 0) {
                    if (native::gta_sound_channel_count(h) == 0) {
                        nm::ref<u32>(slot_addr) = 0u;
                    } else {
                        native::brc_stop_sound_over(static_cast<s32>(nm::ref<s32>(slot_addr)), static_cast<s32>(static_cast<s16>(fade)));
                    }
                    nm::ref<u16>(nm::addr::bgm_fade_counter) = 0xFu;
                }
            }
            if ((native::aud_music_is_playing() << 16) == 0) {
                if (static_cast<s16>(nm::ref<s16>(nm::addr::bgm_fade_counter)) < 0) {
                    native::hooks_music_stop(0);
                    u32 dst = nm::addr::audio_rom_copy_buf;
                    u32 seq_ptr = nm::ref<u32>(nm::addr::media_song_group_ptrs + static_cast<u32>((group << 16) >> 14));
                    for (u32 i = 0; i < 4u; i++, seq_ptr += 2u) {
                        const s16 fid = nm::ref<s16>(seq_ptr);
                        if (fid > 0) {
                            nm::ptr<u32>(nm::addr::bgm_track_buffers)[static_cast<s32>(i)] = dst;
                            const s32 fid_u = static_cast<s32>(static_cast<u16>(fid));
                            native::files_read_native(fid_u, static_cast<s32>(dst));
                            const nm::FileInfo fi = native::files_info_native(static_cast<u32>(fid_u));
                            dst += ((static_cast<u32>(fi.size) + 0xFu) >> 4) * 0x10u;
                        } else {
                            nm::ptr<u32>(nm::addr::bgm_track_buffers)[static_cast<s32>(i)] = 0u;
                        }
                    }
                    for (u32 i = 0; i < 4u; i++) {
                        const s32 buf = nm::ptr<s32>(nm::addr::bgm_track_buffers)[static_cast<s32>(i)];
                        if (buf != 0) {
                            const s32 h = native::aud_play_song(buf);
                            nm::ptr<u32>(nm::addr::bgm_track_handles)[static_cast<s32>(i)] = static_cast<u32>(h);
                            native::chs_set_sound_volume(h, 0);
                        }
                    }
                    const s32 vol = nm::ref<s16>(nm::addr::bgm_song_volume_table + static_cast<u32>((song_masked << 16) >> 15));
                    native::chs_set_sound_volume(static_cast<s32>(nm::ref<s32>(nm::addr::bgm_track_handles)), vol);
                    nm::ref<u8>(nm::addr::bgm_track_active_mask) = 1u;
                    nm::ref<u16>(nm::addr::bgm_current_group) = static_cast<u16>(group);
                    nm::ref<u32>(nm::addr::bgm_player_busy) = 0u;
                }
            } else {
                nm::ref<u16>(nm::addr::bgm_fade_counter) = 0xFu;
                native::hooks_music_stop(static_cast<s32>(static_cast<s16>(fade)));
            }
        } else {
            // Same group: cross-fade towards the wanted track over 16 steps, then mark the song current.
            if (static_cast<s8>(nm::ref<s8>(nm::addr::bgm_track_fade_flags)) < 0) {
                nm::ref<u8>(nm::addr::bgm_track_fade_flags) = 0xFu;
                return;
            }
            nm::ref<u8>(nm::addr::bgm_track_active_mask) = static_cast<u8>(static_cast<u8>(nm::ref<u8>(nm::addr::bgm_track_active_mask)) | (1u << (track & 31)));
            for (u32 i = 1u; i < 4u; i++) {
                const u32 slot_addr = nm::addr::bgm_track_handles + i * 4u;
                const s16 base_vol = nm::ref<s16>(nm::addr::bgm_song_volume_table + static_cast<u32>(song_off));
                const s8 step = nm::ref<s8>(nm::addr::bgm_track_fade_flags);
                if (static_cast<s32>(i) == track) {
                    s32 v = base_vol * (0x10 - step);
                    if (v < 0) v += 0xF;
                    native::chs_set_sound_volume(static_cast<s32>(nm::ref<s32>(slot_addr)), v >> 4);
                } else if (((static_cast<s8>(nm::ref<s8>(nm::addr::bgm_track_active_mask)) >> (i & 31u)) & 1) != 0) {
                    s32 v = base_vol * step;
                    if (v < 0) v += 0xF;
                    native::chs_set_sound_volume(static_cast<s32>(nm::ref<s32>(slot_addr)), v >> 4);
                }
            }
            const u32 next_step = static_cast<u32>(static_cast<u8>(nm::ref<u8>(nm::addr::bgm_track_fade_flags))) - 1u;
            nm::ref<u8>(nm::addr::bgm_track_fade_flags) = static_cast<u8>(next_step);
            if ((next_step & 0x80u) != 0u) {
                nm::ref<u8>(nm::addr::bgm_track_active_mask) = static_cast<u8>((1u << (track & 31)) | 1u);
                nm::ref<u16>(nm::addr::bgm_current_song) = static_cast<u16>(song_masked);
            }
        }
        return;
    }

    // Single-track song: fade out any group tracks first.
    for (u32 i = 0; i < 4u; i++) {
        const u32 slot_addr = nm::addr::bgm_track_handles + i * 4u;
        const s32 h = nm::ref<s32>(slot_addr);
        if (h != 0) {
            if (native::gta_sound_channel_count(h) == 0) {
                nm::ref<u32>(slot_addr) = 0u;
            } else {
                native::brc_stop_sound_over(static_cast<s32>(nm::ref<s32>(slot_addr)), static_cast<s32>(static_cast<s16>(fade)));
            }
            nm::ref<u16>(nm::addr::bgm_current_song) = 0xFFFFu;
            nm::ref<u16>(nm::addr::bgm_fade_counter) = 0xFu;
        }
    }
    // Once the music has stopped, start the new song: a sequence file (entry 0x2C0 and up) or a bank sound.
    if ((native::aud_music_is_playing() << 16) == 0) {
        const s32 off = (song_masked << 16) >> 15;
        const s16 snd = nm::ref<s16>(songs_tab + static_cast<u32>(off));
        nm::ref<u16>(nm::addr::bgm_current_song) = static_cast<u16>(song_masked);
        if (snd >= 0) {
            const s16 wait_t = nm::ref<s16>(nm::addr::bgm_fade_counter);
            nm::ref<u32>(nm::addr::bgm_player_busy) = nm::addr::audio_rom_copy_buf;
            if (wait_t < 0) {
                const s16 snd2 = nm::ref<s16>(songs_tab + static_cast<u32>(off));
                if (snd2 >= 0x2C0) {
                    native::files_info_native(static_cast<u32>(static_cast<s32>(static_cast<u16>(snd2))));
                    native::files_read_native(
                                              static_cast<s32>(static_cast<u16>(nm::ref<u16>(songs_tab + static_cast<u32>(off)))),
                                              static_cast<s32>(nm::ref<s32>(nm::addr::bgm_player_busy)));
                    native::aud_start_music(static_cast<s32>(nm::ref<s32>(nm::addr::bgm_player_busy)));
                    s32 vol = nm::ref<s16>(nm::addr::bgm_song_volume_table + static_cast<u32>(off));
                    if (vol == -1) vol = native::aud_music_volume_for_option();
                    native::chs_set_music_volume(static_cast<s32>(static_cast<s16>(vol)));
                    return;
                }
                native::media_play_sound(static_cast<s32>(snd2));
                return;
            }
            nm::ref<u16>(nm::addr::bgm_current_song) = 0u;
            return;
        }
        nm::ref<u16>(nm::addr::bgm_current_group) = 0xFFFFu;
        return;
    }
    nm::ref<u16>(nm::addr::bgm_current_song) = 0xFFFFu;
    nm::ref<u16>(nm::addr::bgm_fade_counter) = 0xFu;
    native::hooks_music_stop(static_cast<s32>(static_cast<s16>(fade)));
}

}  // namespace native
