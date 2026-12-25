// native_save.cpp -- native save sanitizer, sidecar champion manager, and removed-wrestler save rules migrated from mod/src/save.c.
//
// Three jobs live here:
//   - Sanitize/restore: just before the save image is written, strip every title reign,
//     exhibition preset and story record that names an added (non-original) wrestler so
//     the stored save stays valid for the unmodified game, then put the live data back.
//   - Sidecar: champions that are added wrestlers are written to a small side file
//     ("SC" records) and re-applied to the title records after a save is loaded.
//   - Removed wrestlers: titles they hold are vacated, presets get a stand-in, and a
//     plain-text report of what was kept or changed is logged.
#include "native_save.h"
#include "native_save_store.h"
#include "native_story_rt.h"

#include <cstdint>
#include <cstring>

#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_log.h"
#include "nm_views.h"
#include "native_roster.h"

// Host-side storage for the champion sidecar blob.
void arcade_sidecar_put_native(const uint8_t* buf, int len);
int arcade_sidecar_get_native(uint8_t* buf, int max);
bool arcade_defaults_has_titles_native();
bool arcade_defaults_title_native(int title_idx, uint16_t* holder_id, uint8_t* holder_cos,
                                  uint16_t* partner_id, uint8_t* partner_cos,
                                  std::string* holder_sid = nullptr, std::string* partner_sid = nullptr);

extern "C" {
void func_800E37D4(uint8_t* rdram, recomp_context* ctx);
void func_800E40B8(uint8_t* rdram, recomp_context* ctx);
void func_800E430C(uint8_t* rdram, recomp_context* ctx);
}

namespace {

// True when `p` looks like a valid pointer into game RAM.
inline bool game_ptr(u32 p) { return p >= nm::consts::Memory::kRdramMin && p < nm::consts::Memory::kReadableEnd; }

// Byte offsets/sizes of the sections inside the save image (title histories, exhibition
// presets, story progress). KEPT0..KEPT_END is the span of the image that is backed up
// while a sanitized copy is being written. RT_* are the unpacked run-time copies of the
// titles and presets.
constexpr u32 TITLES         = static_cast<u32>(nm::field::SaveImage::titles);
constexpr u32 TITLE_SIZE     = 0x26u;
constexpr u32 PRESETS        = static_cast<u32>(nm::field::SaveImage::presets);
constexpr u32 PRESET_SIZE    = 0xEu;
constexpr u32 STORY          = static_cast<u32>(nm::field::SaveImage::story);
constexpr u32 KEPT0          = static_cast<u32>(nm::field::SaveImage::presets);
constexpr u32 KEPT_END       = TITLES + 7u * TITLE_SIZE;
constexpr u32 RT_TITLE_SIZE  = 0x34u;
constexpr u32 RT_PRESET_SIZE = 0x22u;
// Sidecar capacity (7 titles x 2 holders) and how many frames after a load it keeps
// being re-applied.
constexpr int SC_MAX         = 14;
constexpr int SC_FRAMES      = 120;

inline u32 flash_save_img_addr() { return static_cast<u32>(static_cast<s32>(nm::flash_save_image())); }
inline u32 ovl_save_img_addr() { return static_cast<P<void>>(nm::save_image()).a; }
inline nm::view::TitleRecordView title_rec(u32 t) { return nm::view::TitleRecordView(nm::addr::title_records + RT_TITLE_SIZE * t); }
inline nm::view::TitleRecordView title_entry(u32 t, u32 i) { return nm::view::TitleRecordView(nm::addr::title_records + RT_TITLE_SIZE * t + 8u * i); }
inline nm::view::PresetRecordView rt_preset(u32 p) { return nm::view::PresetRecordView(nm::addr::card_entries + p * RT_PRESET_SIZE); }

// Addresses handed over by the mod side: debug counters, a scratch name buffer and
// (legacy) function slots.
struct SaveShare {
    u32 dbg_save_writes_addr;
    u32 dbg_save_cleaned_addr;
    u32 dbg_sidecar_out_addr;
    u32 dbg_sidecar_in_addr;
    u32 qa_names_addr;  // 0x40 bytes in RDRAM for func_800E430C
    u32 fn_roster_ord_is_new;
    u32 fn_roster_folder_of_ord;
    u32 fn_roster_ord_of_folder;
    u32 fn_roster_ord_to_id;
    u32 fn_roster_id_to_ord;
    u32 fn_roster_removed_n;
    u32 fn_roster_removed_qa;
    u32 fn_roster_id_removed;
    u32 fn_roster_stand_in;
    u32 fn_story_save_swap;
};

// Shared state: the mod-supplied addresses, the CPU context of the current call (set
// only while one of the entry points below is running) and the removal report logger.
SaveShare g_sh{};
bool g_sh_ready = false;
nm::RemovalLog g_log;

// True when `a` is a plausible RAM address supplied by the mod.
inline bool is_mod_ptr(u32 a) { return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd; }

// Thin wrappers over the roster module follow. The ones that need a CPU context return
// 0 when called outside an entry point. This one: is roster ordinal `ord` an added wrestler?
int call_roster_ord_is_new(s32 ord) {
    return native::roster_ord_is_new(ord);
}

// Folder number of a roster ordinal's files (negative when it has none).
int call_roster_folder_of_ord(u32 ord) {
    return native::roster_folder_of_ord(ord);
}

// Roster ordinal for a folder number.
s32 call_roster_ord_of_folder(int f) {
    return native::roster_ord_of_folder(f);
}

// Wrestler ID for a roster ordinal.
u32 call_roster_ord_to_id(s32 ord) {
    return native::roster_ord_to_id(ord);
}

// Roster ordinal for a wrestler ID.
s32 call_roster_id_to_ord(u32 id) {
    return native::roster_id_to_ord(static_cast<s32>(id));
}

// Number of wrestlers currently removed from the game.
int call_roster_removed_n() {
    return native::roster_removed_n();
}

// QA flags for the removal feature (bit 0 = run the set-up scenario, bit 1 = verbose dumps).
int call_roster_removed_qa() {
    return native::roster_removed_qa();
}

// True if wrestler `id` has been removed.
int call_roster_id_removed(u32 id) {
    return native::roster_id_removed(id);
}

// The `nth` stand-in choice for removed wrestler `id` (0 when there are no more).
u16 call_roster_stand_in(u32 id, int nth) {
    return native::roster_stand_in(id, nth);
}

// Swaps the story-mode block for saving (1) or back again (0).
void call_story_save_swap(int out) {
    native::story_save_swap(out);
}

// Wrappers for the game's own routines: write titles and save, pack one preset into
// the save image, and load the presets (with names) from the save.
void call_func_800E37D4() { native::ssd_write_titles_to_save(); }
void call_func_800E40B8(u32 dst, u32 src) { native::ssd_pack_preset(static_cast<s32>(dst), P<void>(src)); }
void call_func_800E430C(u32 names) { native::tfs_load_presets_from_save(static_cast<s32>(names)); }

// Removal-report log helpers: append text, a wrestler's name, a number; then flush.
inline void removal_s(const char* s) { g_log.s(s); }
inline void removal_who(u32 id) { g_log.who(id); }
inline void removal_num(s32 v) { g_log.num(v); }
inline void removal_say() { g_log.say(); }

// g_kept: backup of the save-image span while it is sanitized (g_kept_image = which image).
// g_ours_now: per title, bit 0/1 set if the current holder / partner is an added wrestler.
// g_title_out: the sanitized title blocks as written, re-applied by save_restore_impl.
// g_sc_*: sidecar buffer, countdown, length, and vacate bookkeeping.
u8 g_kept[KEPT_END - KEPT0]{};
u32 g_kept_image = 0u;
u8 g_ours_now[7]{};
u8 g_title_out[7][TITLE_SIZE]{};
u8 g_sc_buf[4 + 12 * SC_MAX]{};
int g_sc_due = 0;
int g_sc_read = 0;
int g_sc_len = 0;
u8 g_sc_vacated = 0u;
int g_menus_frames = 0;
int g_sc_vacate_write = 0;

// For each preset slot where a removed wrestler was swapped for a stand-in: who was
// there, who replaced him, and a snapshot of the preset right after the swap.
struct RmPreset { u8 used; u16 was, now; u8 after[RT_PRESET_SIZE]; };
RmPreset g_rm_preset[15][4]{};

const char g_title_name[7][18] = {
    "World Heavyweight", "Tag Team", "Intercontinental", "European", "Hardcore", "Light Heavyweight", "Women's"
};

// True if roster ordinal `ord` is an added wrestler.
int is_new(u32 ord) { return call_roster_ord_is_new(static_cast<s32>(ord)); }
// True if `ord` lies in the ordinal range used for added wrestlers (0x66..0xFF).
int ours(u32 ord) { return (ord >= 0x66u && ord <= 0xFFu) ? 1 : 0; }
// Converts a roster ordinal to a wrestler ID (0 stays 0).
u32 ord_id(u32 ord) { return ord ? call_roster_ord_to_id(static_cast<s32>(ord)) : 0u; }
// True if `ord` names a wrestler that has been removed from the game.
int named_removed(u32 ord) { return (ord && call_roster_id_removed(ord_id(ord))) ? 1 : 0; }
// Hash of one title block in the save image; ties a sidecar record to the exact save
// it was written with.
u32 title_check(u32 tb) { u32 c = 0x5343u; for (u32 j = 0; j < TITLE_SIZE; j++) c = c * 31u + static_cast<u32>(static_cast<u8>(nm::ref<u8>(tb + j))); return c; }

// Reads `n` bits (least significant first) from the bit stream at `src`, advancing `*pos`.
u32 bits(u32 src, u32* pos, u32 n) {
    u32 v = 0u;
    for (u32 i = 0; i < n; i++, (*pos)++) v |= static_cast<u32>((static_cast<u8>(nm::ref<u8>(src + (*pos >> 3))) >> (*pos & 7u)) & 1u) << i;
    return v;
}

// Writes the low `n` bits of `v` into the bit stream at `src`, starting at bit `pos`.
void put_bits(u32 src, u32 pos, u32 n, u32 v) {
    for (u32 i = 0; i < n; i++, pos++) {
        const u32 at = src + (pos >> 3);
        const u8 m = static_cast<u8>(1u << (pos & 7u));
        const u8 cur = nm::ref<u8>(at);
        nm::ref<u8>(at) = ((v >> i) & 1u) ? static_cast<u8>(cur | m) : static_cast<u8>(cur & static_cast<u8>(~m));
    }
}

// Bumps the "entries cleaned" debug counter.
inline void inc_cleaned() { if (g_sh_ready) nm::ref<u32>(g_sh.dbg_save_cleaned_addr) += 1u; }

// Rewrites each title's six packed reign entries in the save image, dropping reigns
// that involve an added wrestler (and the current reign when the holder is one), then
// closing the gaps and zero-filling the tail.
void clean_titles(u32 img) {
    for (u32 t = 0; t < 7u; t++) {
        const u32 tb = img + TITLES + t * TITLE_SIZE;
        u8 e[6][6];
        int n = 0;
        for (u32 i = 0; i < 6u; i++) {
            const u32 src = tb + 6u * i;
            u32 pos = 0u;
            const u32 a = bits(src, &pos, 7u);
            bits(src, &pos, 2u);
            const u32 b = bits(src, &pos, 7u);
            if (i == 0u && g_ours_now[t]) { inc_cleaned(); continue; }
            if (is_new(a) || is_new(b)) { inc_cleaned(); continue; }
            for (u32 j = 0; j < 6u; j++) e[n][j] = nm::ref<u8>(src + j);
            n++;
        }
        for (int i = 0; i < 6; i++)
            for (u32 j = 0; j < 6u; j++) nm::ref<u8>(tb + 6u * static_cast<u32>(i) + j) = (i < n) ? e[i][j] : 0u;
    }
}

// Marks as empty any saved exhibition preset that references an added wrestler in one
// of its four slots (or, for match type 2, in its extra last-entrant field).
void clean_presets(u32 img) {
    for (u32 p = 0; p < 15u; p++) {
        const u32 pb = img + PRESETS + p * PRESET_SIZE;
        if (static_cast<u8>(nm::ref<u8>(pb)) == 0xFFu) continue;
        const u32 src = pb + 1u;
        u32 pos = 0u, any = 0u;
        const u32 type = bits(src, &pos, 5u);
        for (int i = 0; i < 4; i++) {
            if (is_new(bits(src, &pos, 7u))) any = 1u;
            bits(src, &pos, 2u);
        }
        bits(src, &pos, 6u);
        bits(src, &pos, 6u);
        const u32 f = bits(src, &pos, 4u);
        const u32 last = bits(src, &pos, 8u);
        if (type == 2u && f != 5u && is_new(last)) any = 1u;
        if (!any) continue;
        nm::ref<u8>(pb) = 0xFFu;
        for (u32 j = 1u; j < PRESET_SIZE; j++) nm::ref<u8>(pb + j) = 0u;
        inc_cleaned();
    }
}

// Wipes the saved story-mode block if any of its 16 match pairs names an added wrestler.
void clean_story(u32 img) {
    const nm::view::SaveImageView sv(img);
    const u32 sb = img + STORY;
    if (static_cast<u8>(sv.saved_progress_kind()) == 0xFFu) return;
    int any = 0;
    for (u32 i = 0; i < 16u; i++)
        if (is_new(nm::ref<u8>(sb + 8u + 3u * i)) || is_new(nm::ref<u8>(sb + 9u + 3u * i))) any = 1;
    if (!any) return;
    for (u32 j = 0; j < 0x88u; j++) nm::ref<u8>(sb + j) = 0u;
    sv.saved_progress_kind() = 0xFFu;
    inc_cleaned();
}

// Code-signature checks: the menu overlay is loaded, and the game's title-save and
// preset pack/load routines are present at their expected addresses.
int menus_running() { return static_cast<u32>(nm::ref<u32>(nm::addr::title_screen_sig_addr)) == 0x27BDFFB8u ? 1 : 0; }
int titles_code_here() { return (static_cast<u32>(nm::ref<u32>(nm::addr::fn_write_titles_to_save)) == 0x3C02800Fu && static_cast<u32>(nm::ref<u32>(nm::addr::fn_write_titles_to_save + 4u)) == 0x8C426134u) ? 1 : 0; }
int preset_code_here() {
    return (static_cast<u32>(nm::ref<u32>(nm::addr::fn_pack_preset)) == 0x27BDFFC8u && static_cast<u32>(nm::ref<u32>(nm::addr::fn_pack_preset + 4u)) == 0xAFB30024u &&
            static_cast<u32>(nm::ref<u32>(nm::addr::fn_load_presets_from_save)) == 0x27BDFFD8u && static_cast<u32>(nm::ref<u32>(nm::addr::fn_load_presets_from_save + 4u)) == 0xAFB10014u) ? 1 : 0;
}

// For each title currently held by a removed wrestler: pushes the reign down into the
// former-champions list, leaves the title vacant and logs it. Returns how many titles
// were vacated.
int vacate_titles() {
    int n = 0;
    for (u32 t = 0; t < 7u; t++) {
        const nm::view::TitleRecordView e = title_entry(t, 0u);
        const u32 a = e.holder();
        const u32 b = e.partner();
        if (!named_removed(a) && !named_removed(b)) continue;
        for (int i = 5; i > 0; i--)
            nm::state::copy_title_entry(t, static_cast<u32>(i), static_cast<u32>(i - 1));
        nm::state::zero_title_entry(t, 0u);
        removal_s("save: the "); removal_s(g_title_name[t]); removal_s(" title: "); removal_who(ord_id(a));
        if (b) { removal_s(" & "); removal_who(ord_id(b)); }
        removal_s(" held it -- VACATED: no champion until someone wins it (his reign kept among the former ones)");
        removal_say();
        n++;
    }
    return n;
}

// Replaces removed wrestlers in the run-time exhibition presets with the first stand-in
// not already in that preset, remembering the swap so the save can keep the original.
void presets_stand_in() {
    for (u32 p = 0; p < 15u; p++) {
        const nm::view::PresetRecordView pb = rt_preset(p);
        if (static_cast<u8>(pb.title_slot_u()) == 0xFFu) continue;
        for (u32 k = 0; k < 4u; k++) {
            const u16 id = pb.superstar_u(k);
            if (!id || id >= 0x1000u || !call_roster_id_removed(id)) continue;
            u16 s = 0u;
            for (int nth = 0; nth < 8 && !s; nth++) {
                const u16 c = call_roster_stand_in(id, nth);
                if (!c) break;
                int there = 0;
                for (u32 j = 0; j < 4u; j++) if (static_cast<u16>(pb.superstar_u(j)) == c) there = 1;
                if (!there) s = c;
            }
            if (!s) continue;
            pb.superstar_u(k) = s;
            g_rm_preset[p][k].used = 1u; g_rm_preset[p][k].was = id; g_rm_preset[p][k].now = s;
            for (u32 j = 0; j < 4u; j++)
                if (g_rm_preset[p][j].used)
                    nm::state::serialize_preset_bytes(p, g_rm_preset[p][j].after);
            removal_s("save: exhibition preset "); removal_num(static_cast<s32>(p + 1u)); removal_s(": "); removal_who(id); removal_s(" is removed -- ");
            removal_who(s); removal_s(" stands in (place "); removal_num(static_cast<s32>(k + 1u)); removal_s("; the save keeps "); removal_who(id); removal_s(")");
            removal_say();
        }
    }
}

// Before saving: where a preset still matches the post-swap snapshot, writes the
// original (removed) wrestler back into the packed save image so the stand-in is
// never stored. Presets the player has changed since are left alone.
void presets_back_out(u32 img) {
    for (u32 p = 0; p < 15u; p++) {
        for (u32 k = 0; k < 4u; k++) {
            if (!g_rm_preset[p][k].used) continue;
            u8 cur[RT_PRESET_SIZE];
            nm::state::serialize_preset_bytes(p, cur);
            int same = (std::memcmp(cur, g_rm_preset[p][k].after, RT_PRESET_SIZE) == 0) ? 1 : 0;
            if (!same) { g_rm_preset[p][k].used = 0u; continue; }
            const u32 src = img + PRESETS + p * PRESET_SIZE + 1u;
            const u32 pos = 5u + 9u * k;
            u32 at = pos;
            if (bits(src, &at, 7u) == static_cast<u32>(call_roster_id_to_ord(g_rm_preset[p][k].now)))
                put_bits(src, pos, 7u, static_cast<u32>(call_roster_id_to_ord(g_rm_preset[p][k].was)));
        }
    }
}

// Logs how the save relates to removed wrestlers: former champions that are kept,
// QA dumps of titles/presets when enabled, and whether the story in progress names one.
void save_removal_report_impl() {
    const u32 img = flash_save_img_addr();
    if (!game_ptr(img) || (call_roster_removed_n() <= 0 && !call_roster_removed_qa())) return;
    for (u32 t = 0; t < 7u; t++) {
        if (call_roster_removed_qa() & 2) {
            removal_s("qa titles "); removal_s(g_title_name[t]); removal_s(":");
            for (u32 i = 0; i < 6u; i++) {
                const nm::view::TitleRecordView e = title_entry(t, i);
                const u32 a = e.holder();
                const u32 b = e.partner();
                removal_s(" "); removal_who(ord_id(a));
                if (b) { removal_s("&"); removal_who(ord_id(b)); }
            }
            removal_say();
        }
        for (u32 i = 1u; i < 6u; i++) {
            const nm::view::TitleRecordView e = title_entry(t, i);
            for (u32 k = 0; k < 2u; k++) {
                const u32 o = (k == 0u) ? static_cast<u32>(e.holder()) : static_cast<u32>(e.partner());
                if (!named_removed(o)) continue;
                removal_s("save: the "); removal_s(g_title_name[t]); removal_s(" title: "); removal_who(ord_id(o));
                removal_s(" is among its former champions -- kept"); removal_say();
            }
        }
    }
    if (call_roster_removed_qa() & 2) {
        for (u32 p = 0; p < 15u; p++) {
            const nm::view::PresetRecordView pb = rt_preset(p);
            if (static_cast<u8>(pb.title_slot_u()) == 0xFFu) continue;
            removal_s("qa preset "); removal_num(static_cast<s32>(p + 1u)); removal_s(":");
            for (u32 k = 0; k < 4u; k++) { removal_s(" "); removal_who(pb.superstar_u(k)); }
            const u32 src = img + PRESETS + p * PRESET_SIZE + 1u;
            u32 pos = 5u;
            removal_s(" (the save image:");
            for (u32 k = 0; k < 4u; k++) { const u32 o = bits(src, &pos, 7u); bits(src, &pos, 2u); removal_s(" "); removal_who(ord_id(o)); }
            removal_s(")"); removal_say();
        }
    }
    const nm::view::SaveImageView sv(img);
    const u32 sb = img + STORY;
    if (static_cast<u8>(sv.saved_progress_kind()) != 0xFFu) {
        for (u32 i = 0; i < 16u; i++) {
            for (u32 k = 0; k < 2u; k++) {
                const u8 ord = nm::ref<u8>(sb + 8u + 3u * i + k);
                if (named_removed(ord)) {
                    removal_s("save: the Story Mode story in progress names "); removal_who(ord_id(ord));
                    removal_s(" -- kept (its matches cast stand-ins)"); removal_say();
                    i = 16u; break;
                }
            }
        }
    }
}

// QA helper: installs a new champion (and optional partner) for title `t`, pushing the
// existing reigns down one place.
void qa_new_champion(u32 t, u32 a, u32 b) {
    for (int i = 5; i > 0; i--)
        nm::state::copy_title_entry(t, static_cast<u32>(i), static_cast<u32>(i - 1));
    nm::state::zero_title_entry(t, 0u);
    const nm::view::TitleRecordView e0 = title_entry(t, 0u);
    e0.holder() = static_cast<u8>(a);
    e0.partner() = static_cast<u8>(b);
}

// QA scenario set-up: gives two titles a short history, builds a known preset 1,
// writes the save and prints the report.
void qa_setup() {
    const u32 img = ovl_save_img_addr();
    qa_new_champion(0u, static_cast<u32>(call_roster_id_to_ord(0x0004u)), 0u);
    qa_new_champion(0u, static_cast<u32>(call_roster_id_to_ord(0x0001u)), 0u);
    qa_new_champion(1u, static_cast<u32>(call_roster_id_to_ord(0x0504u)), static_cast<u32>(call_roster_id_to_ord(0x0503u)));
    qa_new_champion(1u, static_cast<u32>(call_roster_id_to_ord(0x0001u)), static_cast<u32>(call_roster_id_to_ord(0x0006u)));
    const nm::view::PresetRecordView pb = rt_preset(0u);
    nm::state::zero_presets(1u);
    pb.title_slot_u() = 1u; pb.superstar_u(0u) = 0x0001u; pb.superstar_u(1u) = 0x0002u;
    nm::view::SaveImageView(img).presets() = 1u;
    call_func_800E40B8(img + PRESETS + 1u, pb.addr());
    removal_s("qa set-up: THE ROCK the World Heavyweight champion (after KANE), THE ROCK & MANKIND the Tag Team champions"
              " (after the DUDLEYS), preset 1 THE ROCK vs STEVE AUSTIN; the save written");
    removal_say();
    call_func_800E37D4();
    save_removal_report_impl();
}

// Per-frame removed-wrestler handling. Waits until the menus have been up with a valid
// save image for 120 frames, then applies stand-ins, vacates titles (saving if any
// changed) and prints the report once.
void save_removal_frame_impl() {
    const u16 frames = nm::match_frames();
    const u32 ovl_img = ovl_save_img_addr();
    const u32 flash_img = flash_save_img_addr();
    // "Menus" means: front-end mode, menu code loaded, and the overlay's save image is the
    // same one the flash routine uses.
    const int menus = (static_cast<s32>(nm::front_end_mode()) == 0 && menus_running() && titles_code_here() && preset_code_here() &&
                       game_ptr(ovl_img) && ovl_img == flash_img) ? 1 : 0;
    static int qa_done = 0, said = 0, diag = 0;
    if (call_roster_removed_qa() && !said && !qa_done && ++diag % 600 == 0) {
        removal_s("qa waiting for the menus' code: mode "); removal_num(nm::front_end_mode()); removal_s(", match frames "); removal_num(frames);
        removal_s(", menus "); removal_num(menus_running()); removal_s(", titles code "); removal_num(titles_code_here()); removal_s(", preset code "); removal_num(preset_code_here());
        removal_s(", the save image "); removal_num((game_ptr(ovl_img) && ovl_img == flash_img) ? 1 : 0);
        removal_s(", menus frames "); removal_num(g_menus_frames); removal_say();
    }
    // Reset the settle counter whenever the menus are not up.
    if (!menus) { g_menus_frames = 0; return; }
    if (++g_menus_frames < 120) return;
    if ((call_roster_removed_qa() & 1) && !qa_done && call_roster_removed_n() <= 0) { qa_done = 1; qa_setup(); return; }
    if ((call_roster_removed_qa() & 2) && !said && g_sh_ready && is_mod_ptr(g_sh.qa_names_addr)) call_func_800E430C(g_sh.qa_names_addr);
    if (call_roster_removed_n() > 0) {
        presets_stand_in();
        if (vacate_titles()) {
            removal_s("save: written with the titles vacated (the game's own titles-and-save function)"); removal_say();
            call_func_800E37D4();
        }
    }
    if (g_sc_vacate_write) {
        g_sc_vacate_write = 0;
        removal_s("save: written with the titles vacated (the game's own titles-and-save function)"); removal_say();
        call_func_800E37D4();
    }
    if (!said) { said = 1; save_removal_report_impl(); }
}

// Prepares the save image for writing: backs up the title/preset/story span, undoes
// preset stand-ins, strips everything that names an added wrestler, and writes the
// sidecar describing champions that are added wrestlers.
void save_sanitize_impl() {
    const u32 img = flash_save_img_addr();
    g_kept_image = img;
    if (!img) return;
    u32 writes = 0u;
    if (g_sh_ready) {
        writes = static_cast<u32>(nm::ref<u32>(g_sh.dbg_save_writes_addr)) + 1u;
        nm::ref<u32>(g_sh.dbg_save_writes_addr) = writes;
    }
    if (call_roster_removed_n() > 0 || (call_roster_removed_qa() & 2)) {
        removal_s("save: written (write "); removal_num(static_cast<s32>(writes)); removal_s(")"); removal_say();
        save_removal_report_impl();
    }
    for (u32 i = 0; i < sizeof(g_kept); i++) g_kept[i] = nm::ref<u8>(img + KEPT0 + i);
    if (call_roster_removed_n() > 0) presets_back_out(img);
    // Snapshot authoritative career state (unbounded title histories, folder-wrestler presets,
    // int64 money) to <save>.career.json BEFORE FlashRAM sanitization strips added wrestlers.
    native::save_store_capture_live_state();
    // Note which current title holders are added wrestlers.
    for (u32 t = 0; t < 7u; t++) {
        const nm::view::TitleRecordView rec = title_rec(t);
        g_ours_now[t] = static_cast<u8>((ours(rec.holder()) ? 1 : 0) | (ours(rec.partner()) ? 2 : 0));
    }
    clean_titles(img);
    // Build one 12-byte sidecar record per added-wrestler champion: marker, title, holder
    // slot, a byte copied from the title record, the wrestler's folder number (or 0xFFFE +
    // wrestler ID when it has no folder) and the title block hash.
    {
        int n = 0;
        for (u32 t = 0; t < 7u; t++) {
            const nm::view::TitleRecordView rec = title_rec(t);
            for (u32 r = 0; r < 2u; r++) {
                if (!(g_ours_now[t] & (1u << r))) continue;
                const u32 ord = (r == 0u) ? static_cast<u32>(rec.holder()) : static_cast<u32>(rec.partner());
                u8* e = g_sc_buf + 4 + 12 * n++;
                const int f = call_roster_folder_of_ord(ord);
                const u32 id = call_roster_ord_to_id(static_cast<s32>(ord));
                const u32 chk = title_check(img + TITLES + t * TITLE_SIZE);
                e[0] = 1u; e[1] = static_cast<u8>(t); e[2] = static_cast<u8>(r);
                e[3] = (r == 0u) ? static_cast<u8>(rec.holder_costume()) : static_cast<u8>(rec.partner_costume());
                e[4] = static_cast<u8>(static_cast<u32>(f) >> 24); e[5] = static_cast<u8>(static_cast<u32>(f) >> 16);
                e[6] = static_cast<u8>(static_cast<u32>(f) >> 8);  e[7] = static_cast<u8>(f);
                e[8] = static_cast<u8>(chk >> 24); e[9] = static_cast<u8>(chk >> 16);
                e[10] = static_cast<u8>(chk >> 8); e[11] = static_cast<u8>(chk);
                if (f < 0) { e[4] = 0xFFu; e[5] = 0xFEu; e[6] = static_cast<u8>(id >> 8); e[7] = static_cast<u8>(id); }
            }
        }
        // Remember the sanitized title blocks and hand the sidecar ("SC", version 1, count) over.
        for (u32 t = 0; t < 7u; t++)
            if (g_ours_now[t])
                for (u32 j = 0; j < TITLE_SIZE; j++) g_title_out[t][j] = nm::ref<u8>(img + TITLES + t * TITLE_SIZE + j);
        g_sc_buf[0] = 'S'; g_sc_buf[1] = 'C'; g_sc_buf[2] = 1u; g_sc_buf[3] = static_cast<u8>(n);
        arcade_sidecar_put_native(g_sc_buf, 4 + 12 * n);
        if (g_sh_ready) nm::ref<u32>(g_sh.dbg_sidecar_out_addr) += static_cast<u32>(n);
    }
    clean_presets(img);
    clean_story(img);
    native::story_save_swap(1);
}

// Undoes save_sanitize_impl after the write: restores the backed-up span, then
// re-applies the sanitized title blocks for titles held by added wrestlers.
void save_restore_impl() {
    native::story_save_swap(0);
    const u32 img = g_kept_image;
    if (!img) return;
    for (u32 i = 0; i < sizeof(g_kept); i++) nm::ref<u8>(img + KEPT0 + i) = g_kept[i];
    for (u32 t = 0; t < 7u; t++)
        if (g_ours_now[t])
            for (u32 j = 0; j < TITLE_SIZE; j++) nm::ref<u8>(img + TITLES + t * TITLE_SIZE + j) = g_title_out[t][j];
    g_kept_image = 0u;
}

// Sidecar says the holder of title `t` was taken out of the game: push any current
// reign down, leave the title vacant, flag that a save is needed and log it once.
void sidecar_vacate(u32 t, u32 id) {
    const nm::view::TitleRecordView rec = title_rec(t);
    if (static_cast<u8>(rec.holder()) || static_cast<u8>(rec.partner())) {
        for (int i = 5; i > 0; i--)
            nm::state::copy_title_entry(t, static_cast<u32>(i), static_cast<u32>(i - 1));
        nm::state::zero_title_entry(t, 0u);
        g_sc_vacate_write = 1;
    }
    if (g_sc_vacated & (1u << t)) return;
    g_sc_vacated |= static_cast<u8>(1u << t);
    g_sc_vacate_write = 1;
    removal_s("save: the "); removal_s(g_title_name[t]); removal_s(" title: "); removal_who(id);
    removal_s(" held it (the sidecar) and is taken out of the game -- VACATED: no champion until someone wins it");
    removal_say();
}

// Applies the champion sidecar to the run-time title records. Reads the blob on the
// first frame after a load, then keeps re-applying for SC_FRAMES frames; a record is
// used only if its hash matches the title block in the current save image.
void save_sidecar_frame_impl() {
    // First frame after a load: fetch and validate the blob, start the countdown.
    if (g_sc_due == 1) {
        g_sc_due = 2 + SC_FRAMES;
        native::save_store_load();
        native::save_store_apply_to_live_state();
        g_sc_len = arcade_sidecar_get_native(g_sc_buf, static_cast<int>(sizeof(g_sc_buf)));
        if (g_sc_len < 4 || g_sc_buf[0] != 'S' || g_sc_buf[1] != 'C' || g_sc_buf[2] != 1u) g_sc_len = 0;
        // Total-conversion defaults.json: on a fresh vacant save with no sidecar titles yet,
        // seed any configured default title holders once roster/seats are live.
        static bool s_tc_seeded = false;
        if (!s_tc_seeded && g_sc_len == 0 && ::arcade_defaults_has_titles_native()) {
            bool any_held = false;
            for (u32 t = 0; t < 7u; t++) {
                if (static_cast<u8>(title_rec(t).holder()) != 0u) { any_held = true; break; }
            }
            if (!any_held) {
                s_tc_seeded = true;
                for (int t = 0; t < 7; t++) {
                    uint16_t hid = 0u, pid = 0u;
                    uint8_t hcos = 0u, pcos = 0u;
                    if (!::arcade_defaults_title_native(t, &hid, &hcos, &pid, &pcos)) continue;
                    const s32 hord = call_roster_id_to_ord(hid);
                    if (hord <= 0) continue;
                    const nm::view::TitleRecordView rec = title_rec(static_cast<u32>(t));
                    rec.holder() = static_cast<u8>(hord);
                    rec.holder_costume() = hcos;
                    if (t == 1 && pid != 0u) {
                        const s32 pord = call_roster_id_to_ord(pid);
                        if (pord > 0) {
                            rec.partner() = static_cast<u8>(pord);
                            rec.partner_costume() = pcos;
                        }
                    }
                }
            }
        }
    }
    if (g_sc_due < 2) return;
    if (--g_sc_due == 1) g_sc_due = 0;
    const u32 img = flash_save_img_addr();
    if (!img || !g_sc_len) return;
    for (int k = 0; k < g_sc_buf[3] && 4 + 12 * k + 12 <= g_sc_len; k++) {
        const u8* e = g_sc_buf + 4 + 12 * k;
        if (e[0] != 1u || e[1] >= 7u || e[2] >= 2u) continue;
        const u32 chk = static_cast<u32>(e[8]) << 24 | static_cast<u32>(e[9]) << 16 | static_cast<u32>(e[10]) << 8 | e[11];
        if (title_check(img + TITLES + e[1] * TITLE_SIZE) != chk) continue;
        // 0xFFFD marks a champion who was removed: vacate instead of restoring.
        if (e[4] == 0xFFu && e[5] == 0xFDu) {
            sidecar_vacate(e[1], static_cast<u32>(e[6]) << 8 | e[7]);
            continue;
        }
        // Resolve the wrestler by ID (0xFFFE form) or by folder number, then patch the title
        // record if it does not already show this holder.
        s32 ord = 0;
        if (e[4] == 0xFFu && e[5] == 0xFEu) ord = call_roster_id_to_ord(static_cast<u32>(e[6]) << 8 | e[7]);
        else ord = call_roster_ord_of_folder(static_cast<int>(static_cast<u32>(e[4]) << 24 | static_cast<u32>(e[5]) << 16 | static_cast<u32>(e[6]) << 8 | e[7]));
        if (ord <= 0) continue;
        const nm::view::TitleRecordView rec = title_rec(e[1]);
        const auto holder_ref = (e[2] == 0u) ? rec.holder() : rec.partner();
        const auto costume_ref = (e[2] == 0u) ? rec.holder_costume() : rec.partner_costume();
        if (static_cast<u8>(holder_ref) == static_cast<u8>(ord) && static_cast<u8>(costume_ref) == e[3]) continue;
        holder_ref = static_cast<u8>(ord);
        costume_ref = e[3];
        if (g_sh_ready) nm::ref<u32>(g_sh.dbg_sidecar_in_addr) += 1u;
    }
}

// ---- Mod-callable exports ----

// Export: receives a table of addresses from the mod side (debug counters, scratch
// buffer, legacy function slots) and marks the shared state ready.
void save_bind_impl(const u32* tbl) {
    g_sh.dbg_save_writes_addr    = tbl[0];
    g_sh.dbg_save_cleaned_addr   = tbl[1];
    g_sh.dbg_sidecar_out_addr    = tbl[2];
    g_sh.dbg_sidecar_in_addr     = tbl[3];
    g_sh.qa_names_addr           = tbl[4];
    g_sh.fn_roster_ord_is_new    = tbl[5];
    g_sh.fn_roster_folder_of_ord = tbl[6];
    g_sh.fn_roster_ord_of_folder = tbl[7];
    g_sh.fn_roster_ord_to_id     = tbl[8];
    g_sh.fn_roster_id_to_ord     = tbl[9];
    g_sh.fn_roster_removed_n     = tbl[10];
    g_sh.fn_roster_removed_qa    = tbl[11];
    g_sh.fn_roster_id_removed    = tbl[12];
    g_sh.fn_roster_stand_in      = tbl[13];
    g_sh.fn_story_save_swap      = tbl[14];
    g_sh_ready = true;
}

// Exports callable from the mod: each sets up RAM and runs the matching
// routine above. The sidecar_loaded/read/vacate_due ones just set or report flags.
void exp_save_removal_report(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); save_removal_report_impl(); }
void exp_save_removal_frame(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); save_removal_frame_impl(); }
void exp_save_sanitize(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); save_sanitize_impl(); }
void exp_save_restore(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); save_restore_impl(); }
// Flag-only exports: note that a save was loaded, report that flag, report a pending
// vacate save; the last one runs a frame of sidecar application.
void exp_save_sidecar_loaded(uint8_t*, recomp_context*) { g_sc_due = 1; g_sc_read = 1; }
void exp_save_sidecar_read(uint8_t*, recomp_context* ctx) { _return<s32>(ctx, g_sc_read); }
void exp_save_vacate_due(uint8_t*, recomp_context* ctx) { _return<s32>(ctx, g_sc_vacate_write); }
void exp_save_sidecar_frame(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); save_sidecar_frame_impl(); }

}  // namespace

namespace native {

void bind_save_share(const unsigned int* ptrs) {
    save_bind_impl(ptrs);
}

// Sanitizes the save image for writing (see save_sanitize_impl).
void save_sanitize(void) {
    save_sanitize_impl();
}

// Restores the live save image after a sanitized write (see save_restore_impl).
void save_restore(void) {
    save_restore_impl();
}

// Logs the removed-wrestler save report.
void save_removal_report(void) {
    save_removal_report_impl();
}

// Runs one frame of removed-wrestler save handling.
void save_removal_frame(void) {
    save_removal_frame_impl();
}

// Call when a save has just been loaded: schedules the sidecar to be read and applied.
void save_sidecar_loaded() {
    g_sc_due = 1;
    g_sc_read = 1;
}

// Returns non-zero once a sidecar load has been requested.
int save_sidecar_read() {
    return g_sc_read;
}

// Returns non-zero while a title-vacating save is still waiting to be written.
int save_vacate_due() {
    return g_sc_vacate_write;
}

// Runs one frame of sidecar application.
void save_sidecar_frame(void) {
    save_sidecar_frame_impl();
}

}  // namespace native

// Registers the save exports under their mod-visible names.
void arcade_save_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_save_removal_report", exp_save_removal_report);
    recomp::overlays::register_base_export("recomp_arcade_save_removal_frame", exp_save_removal_frame);
    recomp::overlays::register_base_export("recomp_arcade_save_sanitize", exp_save_sanitize);
    recomp::overlays::register_base_export("recomp_arcade_save_restore", exp_save_restore);
    recomp::overlays::register_base_export("recomp_arcade_save_sidecar_loaded", exp_save_sidecar_loaded);
    recomp::overlays::register_base_export("recomp_arcade_save_sidecar_read", exp_save_sidecar_read);
    recomp::overlays::register_base_export("recomp_arcade_save_vacate_due", exp_save_vacate_due);
    recomp::overlays::register_base_export("recomp_arcade_save_sidecar_frame", exp_save_sidecar_frame);
}
