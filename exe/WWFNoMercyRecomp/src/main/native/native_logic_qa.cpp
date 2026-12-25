// native_logic_qa.cpp -- native QA state publisher, scenario benches, and menu/match drivers
// migrated from mod/src/logic.c.
// Main groups: small memory/config helpers, the scripted menu walkers (regular, versus, story,
// rumble), the per-frame QA state block written for the external test harness, and the
// attract-demo match setup used by the automated benches.
#include "native_logic_core.h"
#include "native_logic_menus.h"
#include "native_qa_cli.h"
#include "native_logic_rt.h"
#include "native_logic_rumble.h"
#include "native_logic_settings.h"
#include "native_roster.h"
#include "native_slots.h"
#include "native_story_rt.h"
#include "native_tron.h"
#include "native_variants.h"
#include "native_weapons.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <variant>

#include "librecomp/mods.hpp"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_log.h"
#include "nm_views.h"

// Host C++ helpers in src/main/arcade_*.cpp
int32_t arcade_choice_count_native();
int32_t arcade_choice_random_native(uint32_t r);
int32_t arcade_choice_venue_native(int32_t a);
int32_t arcade_choice_current_native(uint8_t venue_byte);
int32_t arcade_choice_find_native(const char* query);
void arcade_quit_native();
uint32_t arcade_announce_listed_native();
uint32_t arcade_announce_owner_native(uint32_t node);
void arcade_announce_qa_native(uint32_t out);
void arcade_announce_table_qa_native(uint32_t out);
void native_ringstage_qa_direct(uint32_t q, int32_t mode);

namespace native {
bool bigshow_is_on();
void arena_choose_direct(int32_t a);
int arena_page_at_arenas_direct();
void arena_ring_qa_direct(uint32_t q);
}  // namespace native

namespace {

using namespace native::logic_core_detail;

// Address held in core pointer slot i.
inline u32 A(CIdx i) { return g_core_ptrs[i]; }
// Signed 32-bit read of the core variable behind pointer slot i.
inline s32 rS32(CIdx i) { return nm::ref<s32>(g_core_ptrs[i]); }
// Signed 32-bit write of the core variable behind pointer slot i.
inline void wS32(CIdx i, s32 v) { nm::ref<s32>(g_core_ptrs[i]) = v; }
// Unsigned 32-bit read of the core variable behind pointer slot i.
inline u32 rU32(CIdx i) { return nm::ref<u32>(g_core_ptrs[i]); }
// Unsigned 32-bit write of the core variable behind pointer slot i.
inline void wU32(CIdx i, u32 v) { nm::ref<u32>(g_core_ptrs[i]) = v; }

// True when p lies inside the game's RAM window.
inline bool GAME_PTR(u32 p) { return p >= nm::consts::Memory::kRdramMin && p < nm::consts::Memory::kReadableEnd; }
// Same test, used for menu row definition pointers.
inline bool def_ptr(u32 p) { return GAME_PTR(p); }

constexpr u32 QA_STATE        = nm::addr::qa_state;
constexpr u32 FLIGHT          = nm::addr::flight;

constexpr u32 NM_SEL_REC_SIZE     = 12u;
constexpr u32 NM_MENU_STRIDE      = 0x138u;
constexpr u32 NM_FLAG_DEMO        = 0x03000000u;
constexpr u32 NM_TITLE_IDLE_LIMIT = 900u;
constexpr u32 SPR_PRESS_START     = 0x1000000Fu;
constexpr u8  CONTEXT_CHAMPIONSHIP = static_cast<u8>(nm::consts::MenuContext::kMultiEntrantList);

static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler);
static_assert(nm::view::MenuRowView::kStride == nm::consts::RecordSize::kMenuRow);
static_assert(nm::view::Vec3fView::kStride == nm::consts::RecordSize::kVec3f);

constexpr int SCR_TITLE         = 0;
constexpr int SCR_MULTIPLAY     = 2;
constexpr int SCR_SINGLEPLAY    = 3;
constexpr int SCR_COMMISSIONER  = 4;
constexpr int SCR_ARENA         = static_cast<int>(nm::consts::MenuScreenId::kArena);
constexpr int SCR_PLAYERS       = static_cast<int>(nm::consts::MenuScreenId::kPlayer);
constexpr int SCR_EXHIBITION    = static_cast<int>(nm::consts::MenuScreenId::kMatchType);
constexpr int SCR_NUMBER        = static_cast<int>(nm::consts::MenuScreenId::kNumber);
constexpr int SCR_TITLE_BELT    = static_cast<int>(nm::consts::MenuScreenId::kTitle);
constexpr int SCR_RULES         = static_cast<int>(nm::consts::MenuScreenId::kRules);
constexpr int SCR_CHAMPIONSHIP  = 22;
constexpr int SCR_STORY_CARD    = 23;
constexpr int SCR_VS            = 25;
constexpr int SCR_MATCH_RESULTS = 28;
constexpr int SCR_RESULTS       = 29;
constexpr int SCR_MATCH         = static_cast<int>(nm::consts::MenuScreenId::kEntrance);

constexpr u16 ACT_RESULTS_NEXT = 0x0464u;
constexpr int ACT_SAVE_EXIT    = 0;
constexpr int ACT_EXIT         = 1;
constexpr int ACT_QUIT_MATCH   = 7;
constexpr int ACT_RESET        = 8;

constexpr int PG_GAME       = 1;
constexpr int PG_CONTROLS   = 5;
constexpr int PG_PICTURE    = 8;
constexpr int PG_KEYS       = 10;
constexpr int PG_PADKEYS    = 11;
constexpr int PG_P1KEYS     = 12;
constexpr int PG_SURVIVOR   = 17;
constexpr int BIND_ROWS     = 19;

constexpr int ATTRACT  = 0;
constexpr int PLAY     = 1;
constexpr int GM_STORY = 1;
constexpr int G_NONE   = 0;
constexpr int G_STORY  = 1;
constexpr int RR_OFF   = 0;
constexpr int RR_SELECT = 1;

constexpr int CHAMP_FREE_ROW   = 7;
constexpr u16 LABEL_ROYAL_RUMBLE = 0x8502u;
constexpr int CHAMP_CUSTOM_ROW = 8;
constexpr u16 LABEL_CUSTOM     = 0x8517u;
constexpr int CHAMP_SURV_ROW   = 9;
constexpr u16 LABEL_SURVIVAL   = 0x850Au;
constexpr int CHAMP_VERSUS_ROW = 10;
constexpr int EXH_LADDER_ROW   = 5;
constexpr u32 EXH_LJ_ROW       = 6u;
constexpr u32 EXH_SV_ROW       = 7u;
constexpr int LIST_ROWS        = 8;
constexpr int LIST_LABEL0      = 0x8525;
constexpr int PLAYER_ROWS      = 8;
constexpr int ROSTER_N         = 24;
constexpr int NM_SLOTS_MAX     = nm::consts::Slots::kMaxEngineSlotCount;
constexpr int NM_SLOTS_CAP     = nm::consts::Slots::kMaxWideSlots;
constexpr int RO_BIG_SHOW      = 0;

constexpr u16 BTN_A     = 0x8000u;
constexpr u16 BTN_B     = 0x4000u;
constexpr u16 BTN_START = 0x1000u;
constexpr u16 BTN_DU    = 0x0800u;
constexpr u16 BTN_DD    = 0x0400u;
constexpr u16 BTN_DL    = 0x0200u;
constexpr u16 BTN_DR    = 0x0100u;
constexpr u16 BTN_L     = 0x0020u;
constexpr u16 BTN_R     = 0x0010u;
constexpr u16 BTN_CU    = 0x0008u;

enum { QA_TITLE, QA_DEMO, QA_MATCH };
enum {
    QV_TITLE, QV_LIST, QV_DOWN, QV_ROW, QV_MATCH, QV_ARENA, QV_RULES,
    QV_PICK1, QV_PICK2, QV_FIGHT, QV_AFTER, QV_BACK, QV_LIST2, QV_DONE
};
enum {
    QR_BOOT, QR_TITLE, QR_MAIN, QR_F2, QR_MULTI, QR_MATCHPAGE, QR_PLAYERS, QR_ARENA,
    QR_RULES, QR_PICK1, QR_PICK2, QR_FIGHT, QR_AFTER, QR_DONE,
    QR_SP_PAGE, QR_SP_LIST, QR_SP_OPEN, QR_SP_PICK, QR_SP_SELECT, QR_SP_PAGES,
    QR_RESET, QR_RR_PAGES, QR_OPT_PAGE, QR_OPT_WAIT, QR_CAW_PAGE, QR_CAW_WAIT
};

constexpr u8 kQaSetFirst[9] = { 0, 3, 11, 16, 17, 18, 19, 27, 30 };
constexpr u8 kQaSetEnd[9]   = { 3, 11, 16, 17, 18, 19, 27, 30, 33 };
constexpr u8 kQaSetMen[9]   = { 4, 2, 2, 2, 3, 0, 4, 3, 3 };

// Host-only QA driver state
int g_qa_special_done = 0, g_qa_last_frames = 0, g_qa_quit_in = 0, g_qa_over_frames = 0;
u16 g_qa_a = 0, g_qa_b = 0;
u16 g_qa_men[4]{};
u32 g_qa_rr_outs = 0;
int g_qv_step = 0, g_qv_wait = 0, g_qv_cursor_down = -1, g_qv_round = 0;
int g_qr_step = 0, g_qr_wait = 0;
int g_qa_number_way = 0;
int g_qa_st_matches = 0;
u32 g_qa_st_end = 0;
int g_qa_m7_wk = 0, g_qa_m7_n = 0;
u32 g_dbg_m7_walk = 0;

// Small line builder for the same-person diagnostic log.
nm::RemovalLog g_log;

// Typed view of wrestler record s.
inline nm::view::WrestlerView wrestler(int s) { return nm::view::WrestlerView(nm::addr::wrestler_records)[s]; }
// Typed view of the menu screen record for a screen number.
inline nm::view::MenuScreenView menu_screen(int screen) {
    return nm::view::MenuScreenView(nm::addr::menu_records + static_cast<u32>(screen) * NM_MENU_STRIDE);
}
// Typed view of a screen's entry in the row-definition page table.
inline nm::view::PageEntryView page_entry(int s) {
    return nm::view::PageEntryView(nm::addr::menu_screen_row_definitions + 8u * static_cast<u32>(s));
}
// Address of a row label's entry in the label picture table (low byte of the label).
inline u32 label_entry(int l) { return nm::addr::menu_row_picture_table + 4u * (static_cast<u32>(l) & 0xFFu); }
// Typed pointers to the per-slot controller, elimination-second, and costume arrays.
inline P<s32> slot_controllers() { return nm::ptr<s32>(nm::addr::match_slot_controllers); }
inline P<s32> slot_elim_seconds() { return nm::ptr<s32>(nm::addr::slot_elimination_seconds); }
inline P<u32> slot_costumes() { return nm::ptr<u32>(nm::addr::match_slot_costumes); }
// Number of wrestler slots in play from the HUD player count (4 if the byte is out of range).
inline int nm_slots() {
    const int n = static_cast<int>(static_cast<u8>(nm::hud_player_count()));
    return (n < 1 || n > NM_SLOTS_CAP) ? nm::consts::Slots::kStockSlotCount : n;
}
// Index of the arena currently selected, derived from the game's venue byte.
inline int arena_current_now() { return static_cast<int>(arcade_choice_current_native(static_cast<u8>(nm::match_venue()))); }

// Reads one mod configuration value as an unsigned number (numbers truncated, booleans 0/1, else 0).
inline u32 plat_config_u32(const char* key) {
    const recomp::config::ConfigValueVariant val = recomp::mods::get_mod_config_value("nomercy_arcade", key);
    if (const auto* u = std::get_if<uint32_t>(&val)) return *u;
    if (const auto* d = std::get_if<double>(&val)) return static_cast<u32>(static_cast<s32>(*d));
    if (const auto* b = std::get_if<bool>(&val)) return *b ? 1u : 0u;
    return 0u;
}

// Ring size requested by the QA rumble settings (a separate first-match value before any match
// is done); 0 unless it is between 4 and the slot cap.
inline int qa_ring() {
    const int n = (rS32(C_QA_DONE) == 0 && rS32(C_QA_RR_RING_FIRST)) ? rS32(C_QA_RR_RING_FIRST) : rS32(C_QA_RR_RING);
    return (n >= 4 && n <= NM_SLOTS_CAP) ? n : 0;
}

// Button the QA script uses to confirm a match-type row: A, R, L or START by the low bits of the key setting.
inline u16 qa_m7_btn() {
    static constexpr u16 kB[4] = { BTN_A, BTN_R, BTN_L, BTN_START };
    return kB[rS32(C_QA_M7_KEY) & 3];
}

// Wrestler id for QA seat k: the configured id when one is set, otherwise a random roster id different
// from `other`.
u16 qa_pick(int k, u16 other) {
    const s32 wk = nm::ptr<s32>(A(C_QA_W))[k];
    if (wk > 0 && wk < 0x1000) return static_cast<u16>(wk);
    const P<u16> rid = nm::ptr<u16>(A(C_ROSTER_ID));
    u16 id;
    do {
        id = rid[static_cast<s32>(native::logic_rng() % static_cast<u32>(ROSTER_N))];
    } while (id == other);
    return id;
}

// Returns 1 if the float stored at address a is NaN or infinite.
int qa_fbad(u32 a) {
    const u32 bits = static_cast<u32>(static_cast<s32>(nm::view::Vec3iView(a).x()));
    return (bits & 0x7F800000u) == 0x7F800000u ? 1 : 0;
}

// Returns 1 if wrestler record w is free to be moved by a QA script: standing or running
// (optionally dazed states 34/35), with a valid position inside the ring square and not at the origin.
int qa_bs_free(nm::view::WrestlerView w, int dazed_ok) {
    const u32 st = static_cast<u32>(static_cast<s32>(w.prev_state())) & 0xFFFFu;
    if (qa_fbad(w.addr() + static_cast<u32>(nm::field::Wrestler::x)) ||
        qa_fbad(w.addr() + static_cast<u32>(nm::field::Wrestler::z))) return 0;
    const float x = w.x();
    const float z = w.z();
    const int ok = (st == static_cast<u32>(nm::consts::WrestlerStateId::kIdle) ||
                    st == static_cast<u32>(nm::consts::WrestlerStateId::kRunning) ||
                    (dazed_ok && (st == 34u || st == 35u))) ? 1 : 0;
    return (ok && x > -205.0f && x < 205.0f && z > -205.0f && z < 205.0f && (x != 0.0f || z != 0.0f)) ? 1 : 0;
}

// QA: after the configured number of seconds, drops each human player's wrestler outside the ring
// (z = +/-330 at floor level, flag 4 set) once per match so that a rumble elimination can be tested.
void qa_players_out_step() {
    static int done[2]{};
    static u16 last_fr = 0;
    const P<s32> out_p = nm::ptr<s32>(A(C_QA_OUT_P));
    const s32 op0 = out_p[0];
    const s32 op1 = out_p[1];
    if (!(op0 || op1) || !match_running() || !native::logic_rr_live()) return;
    const u16 fr = nm::match_frames();
    if (fr == 0xFFFFu) return;
    if (fr < last_fr) done[0] = done[1] = 0;
    last_fr = fr;
    const P<s32> ctl = slot_controllers();
    const P<s32> elim = slot_elim_seconds();
    for (int p = 0; p < 2; p++) {
        const s32 opp = p == 0 ? op0 : op1;
        if (!opp || done[p] || fr < static_cast<u32>(opp) * 60u) continue;
        for (int v = 0; v < nm_slots(); v++) {
            const nm::view::WrestlerView vw = wrestler(v);
            if (static_cast<s32>(ctl[v]) != p + 1 ||
                native::logic_rr_absent(v) ||
                static_cast<s32>(elim[v]) != nm::consts::Slots::kNoSlot ||
                !qa_bs_free(vw, 0)) continue;
            const float z = static_cast<float>(vw.z()) < 0.0f ? -330.0f : 330.0f;
            vw.z() = z; vw.body_z() = z;
            vw.y() = 0.0f; vw.body_y() = 0.0f;
            const nm::view::Vec3fView hist(vw.addr() + static_cast<u32>(nm::field::Wrestler::body_x));
            for (int i = 1; i < 6; i++) {
                hist[i].z() = z;
                hist[i].y() = 0.0f;
            }
            vw.area_bits() = nm::consts::WrestlerFlags::AreaBits::kBit2;
            done[p] = 1;
            break;
        }
    }
}

// Counts select-screen pick records that hold a real wrestler id.
int sel_picked() {
    int n = 0;
    for (u32 i = 0; i < 50u; i++) {
        const u16 id = nm::ref<u16>(nm::addr::select_picks + i * NM_SEL_REC_SIZE);
        if (id && id < 0x1000u) n++;
    }
    return n;
}

// QA: makes the remaining picks on the select screen after the first one: the second competitor,
// then any extra competitors and lumberjacks from the QA lists. While nothing is wanted it nudges
// the screen with D-right / A presses. Always returns 1 (still on the select screen).
int qr_pick_more(void) {
    static int stage = 0, tries = 0, had = 0;
    const P<s32> qa_w = nm::ptr<s32>(A(C_QA_W));
    if (stage == 0) {
        const u16 w1 = static_cast<u16>(static_cast<s32>(qa_w[1]));
        if (auto_pick(w1) == 1) { stage = 1; tries = 0; had = -1; g_qr_wait = 60; }
        return 1;
    }
    int made = static_cast<int>(static_cast<s32>(nm::picks_placed()));
    if (made < 0 || made > 50) made = sel_picked();
    if (made != had) { had = made; tries = 0; g_pick_steps = 0; }
    int e = made - 2;
    int want = 0;
    const int comp_extra = native::lumberjack_armed_direct() ? native::lumberjack_competitors_direct() - 2
                         : native::survivor_armed_direct() ? 2 : 0;
    if (e < 0) e = 0;
    if (e < comp_extra) want = static_cast<int>(static_cast<s32>(qa_w[2 + e]));
    else if (e - comp_extra < 4) want = static_cast<int>(static_cast<s32>(nm::ptr<s32>(A(C_QA_LJ_W))[e - comp_extra]));
    if (want > 0) {
        const int r = auto_pick(static_cast<u16>(want));
        if (r >= 0) return 1;
    }
    if (native::roster_sel_in_pack_grid()) {
        if (++tries % 40 == 1) inject_press(BTN_A);
        return 1;
    }
    if (++tries % 60 == 1) inject_press(BTN_DR);
    else if (tries % 60 == 30) inject_press(BTN_A);
    return 1;
}

// QA script for a regular (menu-driven) Royal Rumble: multiplayer page, the rumble row, the
// number-of-entrants page, optional player option, wrestler pick, then in-match steps that take
// the players out or hand their slots to the CPU.
void qa_regular_rumble(void) {
    static int rs = 0, presses = 0, picked = 0;
    const s16 scr = in_menus() ? static_cast<s16>(nm::menu_screen()) : static_cast<s16>(-1);
    const int still = !menus_loading();
    const s32 qreg = rS32(C_QA_REG);
    switch (rs) {
    // Step 0: navigate to Multi Play from any starting main tab, then open Royal Rumble (row 1).
    case 0:
        if (scr == SCR_MULTIPLAY && still && rS32(C_SCR_STABLE) > 60) {
            menu_screen(SCR_MULTIPLAY).cursor() = 1;
            inject_press(BTN_A);
            rs = 1;
            g_qr_wait = 90;
        } else if ((scr == SCR_SINGLEPLAY || scr == SCR_COMMISSIONER) && still && rS32(C_SCR_STABLE) > 60) {
            qa_pad(BTN_DL);
            g_qr_wait = 90;
        }
        break;
    // Step 1: on the match-type page, put the cursor on the rumble row (or the configured visible row).
    case 1: {
        if (scr != SCR_EXHIBITION || !still || rS32(C_SCR_STABLE) < 120) break;
        const nm::view::MenuScreenView rec = menu_screen(SCR_EXHIBITION);
        const nm::view::MenuRowView items(rec.rows());
        const s32 order = rS32(C_QA_REG_ORDER);
        for (int i = 0, shown = 0; i < static_cast<int>(nm::consts::kMatchTypePageLastRow) && GAME_PTR(items.addr()); i++) {
            if (static_cast<u8>(items[i].flags_hi())) continue;
            shown++;
            if (order > 0 ? shown == order : static_cast<u16>(items[i].label()) == static_cast<u16>(nm::consts::MatchTypeLabel::kMultiPlayA)) {
                rec.cursor() = static_cast<s16>(i);
            }
        }
        inject_press(BTN_A);
        rs = 2;
        g_qr_wait = 90;
        break;
    }
    // Step 2: on the entrants-number page (screen 9), press the configured D-pad sequence.
    case 2:
        if (scr != SCR_NUMBER || !still || rS32(C_SCR_STABLE) < 120) break;
        if (presses < rS32(C_QA_REG_RIGHT)) { qa_pad(BTN_DU); presses++; g_qa_number_way = presses; g_qr_wait = 40; break; }
        if (qreg & 2048) {
            static constexpr u16 kSeq[] = { BTN_DU, BTN_DU, BTN_DU, BTN_DR, BTN_DU, BTN_DU, BTN_DR, BTN_DD, BTN_DD, BTN_DR, BTN_DU };
            static int k = 0;
            if (k < static_cast<int>(sizeof(kSeq) / sizeof(kSeq[0]))) {
                qa_pad(kSeq[k++]); g_qa_number_way = k; g_qr_wait = 40; break;
            }
        }
        if (qreg & 65536) {
            static constexpr u16 kSeq2[] = { BTN_DU, BTN_DR, BTN_DU, BTN_DU, BTN_DR, BTN_DR, BTN_DR, BTN_DL, BTN_DR };
            static int k2 = 0, first = 0;
            if (!first) { first = 1; g_qr_wait = 120; break; }
            if (k2 < static_cast<int>(sizeof(kSeq2) / sizeof(kSeq2[0]))) {
                qa_pad(kSeq2[k2++]); g_qa_number_way = k2; g_qr_wait = 120; break;
            }
        }
        g_qr_wait = 120;
        rs = 3;
        break;
    // Step 3: confirm the number page.
    case 3:
        if (scr == SCR_NUMBER && still) { inject_press(BTN_A); rs = 4; g_qr_wait = 90; }
        break;
    // Step 4: advance through the following pages (choosing the player option if asked) until a select screen.
    case 4:
        if (qreg & 65536) {
            if (scr == SCR_RULES) { rs = 7; break; }
            if (in_menus() && still && rS32(C_SCR_STABLE) > 120 && scr != SCR_NUMBER) { inject_press(BTN_A); g_qr_wait = 90; }
            break;
        }
        if (is_select(scr)) { rs = 5; break; }
        if (rS32(C_QA_REG_PLAYER) && scr == SCR_PLAYERS && still && rS32(C_SCR_STABLE) > 120) {
            static int chosen = 0;
            if (!chosen) {
                const nm::view::MenuScreenView rec = menu_screen(SCR_PLAYERS);
                const nm::view::MenuRowView items(rec.rows());
                const s32 rp = rS32(C_QA_REG_PLAYER);
                const u32 want = rp == 2 ? 0x00000201u : rp == 3 ? 0x00000001u : 0u;
                for (int i = 0; i < PLAYER_ROWS && GAME_PTR(items.addr()); i++) {
                    const u16 lab = items[i].label();
                    if (lab == 0xFFFFu || (static_cast<u16>(items[i].flags()) & 8u)) continue;
                    const P<u8> opt = nm::ptr<u8>(nm::addr::player_option_controllers_needed + 6u * static_cast<u32>(lab & 0xFFu));
                    const u32 got = static_cast<u32>(static_cast<u8>(opt[2])) | (static_cast<u32>(static_cast<u8>(opt[3])) << 8) |
                                    (static_cast<u32>(static_cast<u8>(opt[4])) << 16) | (static_cast<u32>(static_cast<u8>(opt[5])) << 24);
                    if (got != want) continue;
                    rec.cursor() = static_cast<s16>(i);
                    chosen = 1;
                    break;
                }
                if (chosen) { inject_press(BTN_A); g_qr_wait = 90; break; }
            }
        }
        if (in_menus() && still && rS32(C_SCR_STABLE) > 120 && scr != SCR_NUMBER) { inject_press(BTN_START); g_qr_wait = 90; }
        break;
    // Step 5: pick the wrestler, then keep confirming until the match starts.
    case 5:
        if (scr == SCR_VS && still && rS32(C_SCR_STABLE) > 180) { inject_press(BTN_A); g_qr_wait = 120; break; }
        if (!is_select(scr)) { if (match_running() || (!in_menus() && static_cast<s32>(nm::front_end_mode()) == 0)) rs = 6; break; }
        if (!still || rS32(C_SCR_STABLE) < 60) break;
        if (!picked) {
            if (auto_pick(static_cast<u16>(static_cast<s32>(nm::ref<s32>(A(C_QA_W))))) == 1) picked = 1;
            g_qr_wait = 30;
        } else {
            static int k = 0;
            if (++k & 1) { qa_pad(BTN_DR); if (rS32(C_QA_REG_PLAYER) == 2) qa_pad2(BTN_DR); }
            else { inject_press(BTN_A); if (rS32(C_QA_REG_PLAYER) == 2) qa_pad2(BTN_A); }
            g_qr_wait = 60;
        }
        break;
    // Step 6: in the match - force players out, or switch their slots to CPU control after 10 seconds.
    case 6: {
        const P<s32> out_p = nm::ptr<s32>(A(C_QA_OUT_P));
        if (static_cast<s32>(out_p[0]) || static_cast<s32>(out_p[1])) {
            qa_players_out_step();
            if (qreg & 8192) {
                static int t2 = 0;
                if (rS32(C_RR_PLAYER_OUT) && match_running() && ++t2 % 120 == 0) qa_pad(BTN_START);
            }
            break;
        }
        const P<s32> ctl = slot_controllers();
        const P<s32> elim = slot_elim_seconds();
        if (qreg & 8192) {
            static int t = 0, my_slot = -1, my_pad = 0;
            const u16 mf = nm::match_frames();
            if (match_running() && mf != 0xFFFFu && mf > 10u * 60u && my_slot < 0) {
                for (int sl = 0; sl < nm_slots(); sl++) {
                    const s32 pad = ctl[sl];
                    if (pad >= 1 && pad <= 4) {
                        my_slot = sl; my_pad = pad;
                        ctl[sl] = 0;
                        wrestler(sl).control_flags() |= nm::consts::WrestlerFlags::ControlFlags::kBit08;
                        break;
                    }
                }
            }
            if (my_slot >= 0 && static_cast<s32>(ctl[my_slot]) == 0 && static_cast<s32>(elim[my_slot]) >= 0) {
                ctl[my_slot] = my_pad;
                wrestler(my_slot).control_flags() &= static_cast<u8>(~nm::consts::WrestlerFlags::ControlFlags::kBit08);
                wU32(C_QA_PUT_OUTS, rU32(C_QA_PUT_OUTS) + 1u);
            }
            if (rS32(C_RR_PLAYER_OUT) && match_running() && ++t % 120 == 0) qa_pad(BTN_START);
            break;
        }
        const u16 mf = nm::match_frames();
        const bool cli_interactive = !native::qa_cli().scenario.empty() && !native::qa_cli().cpu_all;
        const u16 handoff_frame = native::qa_cli().cpu_all ? 1u : (10u * 60u);
        if (!cli_interactive && match_running() && mf != 0xFFFFu && mf > handoff_frame) {
            for (int sl = 0; sl < nm_slots(); sl++) {
                const s32 pad = ctl[sl];
                if (pad >= 1 && pad <= 4) {
                    ctl[sl] = 0;
                    wrestler(sl).control_flags() |= nm::consts::WrestlerFlags::ControlFlags::kBit08;
                }
            }
        }
        break;
    }
    }
}

// QA: once the match has run the configured number of seconds, opens the operator menu on a
// chosen page or fires one menu action, then clears the request.
void qa_op_frame(void) {
    const s32 qop = rS32(C_QA_OP);
    if (qop > 0 && match_running()) {
        const u16 mf = nm::match_frames();
        if (mf != 0xFFFFu && mf > static_cast<u32>(rS32(C_QA_OP_AT)) * 60u) {
            if (qop == 20) {
                native::logic_menu_open();
                wS32(C_MENU_PAGE, PG_PICTURE);
                wS32(C_MENU_SEL, 1);
                wS32(C_QA_PIC_WALK, 1);
            } else if (qop == 21) {
                native::logic_menu_open();
                wS32(C_MENU_PAGE, PG_CONTROLS);
                wS32(C_MENU_SEL, 9);
            } else if (qop >= 22 && qop <= 27) {
                native::logic_menu_open();
                const int pg = qop == 22 ? PG_PADKEYS : qop == 23 ? PG_KEYS : PG_P1KEYS + qop - 24;
                wS32(C_MENU_PAGE, pg);
                wS32(C_MENU_SEL, 0);
                const s32 br = rS32(C_QA_BIND_ROW);
                if (br > 0 && br <= BIND_ROWS + 1) {
                    wS32(C_MENU_SEL, native::logic_bind_pos(br - 1));
                    native::logic_bind_begin(pg - PG_KEYS, br - 1);
                }
            } else if (qop == 28) {
                native::logic_menu_open();
                wS32(C_MENU_PAGE, PG_SURVIVOR);
                wS32(C_MENU_SEL, 0);
            } else {
                native::logic_menu_open();
                native::logic_menu_action(qop - 1);
            }
            wS32(C_QA_OP, 0);
        }
    }
}

}  // namespace

namespace native {
namespace logic_core_detail {

// QA hook for the attract demo: overrides the match type with the configured setup flags and,
// for the special setups, rewrites the match flag bits to match.
void qa_hook_demo_flags() {
    static const bool kCleanArenaShot = []() {
        const char* e = std::getenv("WCW_QA_CLEAN_ARENA");
        return e && e[0] && e[0] != '0';
    }();
    if (kCleanArenaShot) {
        // Plain singles exhibition (no ladder / briefcase / cage) for clean offline arena thumbnail capture.
        nm::match_type() = 0;
        nm::match_flags() = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::match_flags())) & ~0x00500000u);
        return;
    }
    if (rS32(C_QA_ON) == 1 && rU32(C_QA_SETUP_FLAGS)) nm::match_type() = static_cast<s32>(rU32(C_QA_SETUP_FLAGS));
    const u32 sf = rU32(C_QA_SETUP_FLAGS);
    if (rS32(C_QA_ON) == 1 && (sf & 0x80u)) {
        u32 f = static_cast<u32>(static_cast<s32>(nm::match_flags())) & 0xFF00000Fu;
        f |= nm::consts::MatchFlags::kBit80000 | ((sf & 1u) ? 0x1400u : (sf & 4u) ? 0x8800u : (sf & 8u) ? 0x20840u : 0u);
        nm::match_flags() = static_cast<s32>(f);
    } else if (rS32(C_QA_ON) == 1 && (sf & 0x40u) && (sf & 5u)) {
        u32 f = static_cast<u32>(static_cast<s32>(nm::match_flags())) & 0xFF00000Fu;
        f |= nm::consts::MatchFlags::kExtraRingPiece |
             ((sf & 1u) ? nm::consts::MatchFlags::kSingles : nm::consts::MatchFlags::kFreeForAll);
        nm::match_flags() = static_cast<s32>(f);
    }
}

// QA: prepares an attract-demo match as a test bench. Assigns controllers or CPU to the men,
// selects the arena, marks which players are active, and arms optional extras (additional
// entrants, lumberjacks, survivor teams) from the QA settings.
void qa_demo_setup(void) {
    const int dset = rS32(C_QA_DEMO_SET);
    const int men = (dset >= 0 && dset < 9) ? kQaSetMen[dset] : 2;
    u32 flags = static_cast<u32>(static_cast<s32>(nm::match_flags())) & ~(NM_FLAG_DEMO | ((1u << men) - 1u) | 3u);
    int ctl[4]{};
    const P<s32> qa_ctl = nm::ptr<s32>(A(C_QA_CTL));
    for (int s = 0; s < 4; s++) ctl[s] = static_cast<int>(static_cast<s32>(qa_ctl[s]));
    // Controller per slot: pads 1/2 stay human, everything else becomes CPU (flag bit set).
    const P<s32> slot_pad = slot_controllers();
    for (int s = 0; s < men; s++) {
        const int c = (ctl[s] == 1 || ctl[s] == 2) ? ctl[s] : 0;
        slot_pad[s] = c;
        if (!c) flags |= 1u << s;
    }
    nm::match_flags() = static_cast<s32>(flags);
    // Arena: the configured one (a second choice after the first match) or a random one.
    const char* qa_bs_env = std::getenv("WCW_QA_START_AREA");
    const int qa_bs_area = (qa_bs_env && qa_bs_env[0]) ? std::atoi(qa_bs_env) : -1;
    const int qa_ar_n = (rS32(C_QA_DONE) >= 1 && rS32(C_QA_ARENA2) >= 1) ? rS32(C_QA_ARENA2) : rS32(C_QA_ARENA);
    if (qa_bs_area >= 20 && qa_bs_area <= 25) {
        arena_choose_direct(-1);
        nm::match_venue() = static_cast<u8>(qa_bs_area);
    } else if (qa_ar_n >= 1 && qa_ar_n <= arcade_choice_count_native()) {
        arena_choose_direct(qa_ar_n - 1);
        nm::match_venue() = static_cast<u8>(arcade_choice_venue_native(qa_ar_n - 1));
    } else {
        const int a = static_cast<int>(arcade_choice_random_native(logic_rng()));
        arena_choose_direct(a);
        nm::match_venue() = static_cast<u8>(arcade_choice_venue_native(a));
    }
    const P<s32> active = nm::ptr<s32>(A(C_ACTIVE));
    active[0] = (ctl[0] == 1 || ctl[1] == 1 || ctl[2] == 1 || ctl[3] == 1) ? 1 : 0;
    active[1] = (ctl[0] == 2 || ctl[1] == 2 || ctl[2] == 2 || ctl[3] == 2) ? 1 : 0;
    const P<s32> port_player = nm::ptr<s32>(A(C_PORT_PLAYER));
    port_player[0] = 0;
    port_player[1] = 1;
    wS32(C_QA_STAGE, QA_MATCH);
    g_qa_special_done = 0;

    // Extra entrants drawn from the roster, skipping wrestlers already in the match.
    const P<u16> rid = nm::ptr<u16>(A(C_ROSTER_ID));
    const s32 qex = rS32(C_QA_EXTRAS);
    if (qex > 0) {
        u16 ids[NM_SLOTS_CAP]{};
        u8 looks[NM_SLOTS_CAP]{};
        int n = 0;
        for (int k = 0; k < 4 * ROSTER_N && n < qex && n < NM_SLOTS_CAP; k++) {
            const u16 id = rid[k % ROSTER_N];
            int used = 0;
            for (int j = 0; j < 4; j++) {
                if (k < ROSTER_N && j < men && g_qa_men[j] == id) used = 1;
            }
            if (used) continue;
            ids[n] = id;
            looks[n] = static_cast<u8>(k / ROSTER_N);
            n++;
        }
        slots_add_direct(n, ids, looks, rS32(C_QA_EXTRAS_RULE), rS32(C_QA_EXTRAS_WAIT) * 30);
    }
    if (rS32(C_QA_LUMBERJACKS) > 0) {
        lumberjack_arm_qa_direct(rS32(C_QA_LUMBERJACKS));
        lumberjack_on_records_direct();
    }
    // Survivor teams: configured ids first, then roster fill; armed only if the full count was found.
    const s32 qsv = rS32(C_QA_SURVIVOR);
    if (qsv >= 2 && (static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kTeamLow)) {
        u16 ids[NM_SLOTS_CAP]{};
        u8 looks[NM_SLOTS_CAP]{};
        int n = 0;
        const int want = 2 * (qsv - 2);
        static const char* const kXk[4] = { "qa_sv_x1", "qa_sv_x2", "qa_sv_x3", "qa_sv_x4" };
        for (int i = 0; i < 4 && n < want; i++) {
            const u32 id = plat_config_u32(kXk[i]);
            if (id > 0u && id < 0x1000u) { ids[n] = static_cast<u16>(id); looks[n] = 0; n++; }
        }
        for (int k = 0; k < 4 * ROSTER_N && n < want && n < NM_SLOTS_CAP; k++) {
            const u16 id = rid[k % ROSTER_N];
            int used = 0;
            for (int j = 0; j < 4; j++) {
                if (k < ROSTER_N && j < men && g_qa_men[j] == id) used = 1;
            }
            if (used || logic_not_a_wrestler(id)) continue;
            ids[n] = id;
            looks[n] = static_cast<u8>(k / ROSTER_N);
            n++;
        }
        if (n == want) teams_arm_direct(qsv, rS32(C_QA_SV_ELIM), ids, looks);
    }
}

// Publishes the QA state block read by the external test harness: a magic word, per-slot wrestler
// state and a large set of feature-specific debug words chosen by the active QA switches.
// Purely observational apart from the block itself and a few watch-address slots.
void qa_state(void) {
    // Only the external QA harness (WCW_QA_STATE), active QA modes (C_QA_ON), or same-person
    // diagnostics consume this block; crash/freeze reports read FLIGHT instead.
    static const bool s_qa_env = (std::getenv("WCW_QA_STATE") != nullptr);
    if (!s_qa_env && !rS32(C_QA_ON) && !rS32(C_QA_SAMEPERSON)) return;
    if (rS32(C_QA_ON)) logic_qa_move_log();
    nm::ref<u32>(QA_STATE) = 0x51415354u;
    nm::ref<u32>(QA_STATE + 0x1C0u) = rU32(C_QA_FORCED);
    // Watch addresses: up to two configured ones, then palette addresses of wrestlers in the match.
    if (rS32(C_QA_ON)) {
        u32 at[4] = { 0u, 0u, 0u, 0u }, k = 0u;
        const P<u32> qa_watch = nm::ptr<u32>(A(C_QA_WATCH));
        for (int q = 0; q < 2; q++) {
            const u32 qw = qa_watch[q];
            if (qw >= 0x400u && qw < 0x800000u) at[k++] = (nm::consts::Memory::kRdramBase | qw) & ~3u;
        }
        const u16 mf = nm::match_frames();
        if (mf != 0xFFFFu && mf > 120u) {
            for (int pass = 0; pass < 2; pass++) {
                for (int s = 0; s < nm_slots() && k < 4u; s++) {
                    const nm::view::ModelPartView part(nm::addr::model_slot_parts + static_cast<u32>(s) * 0x5B0u +
                                                       nm::consts::RecordSize::kModelPart);
                    const u32 pal  = part.palette_u();
                    const u32 geom = static_cast<u32>(static_cast<s32>(part.triangle_commands()));
                    const u16 id   = wrestler(s).superstar();
                    if (id == 0x0001u || id == nm::consts::Slots::kEmptySuperstar || id == 0u) continue;
                    if (pal < nm::consts::Memory::kRdramMin || pal >= 0x807F0000u) continue;
                    const int packed = (geom > pal && geom - pal < 0x100u) ? 1 : 0;
                    if (packed != (pass == 0)) continue;
                    at[k++] = pal + 0xE0u;
                }
            }
        }
        nm::ref<u32>(nm::addr::qa_watch_magic) = 0x57544348u;
        const P<u32> watch_slots = nm::ptr<u32>(nm::addr::qa_watch_slots);
        for (s32 i = 0; i < 4; i++) watch_slots[i] = at[i];
    }
    nm::ref<u32>(QA_STATE + 0x22Cu) = (rU32(C_DBG_PAL_WM) & 0xFFu) | ((rU32(C_DBG_PAL_ROOM) & 0xFFu) << 8) | (rU32(C_DBG_PAL_CALLS) << 16);
    nm::ref<u32>(QA_STATE + 0x230u) = g_qa_rr_outs | (rU32(C_DBG_RR_KEPT_OUT) << 16);
    const int lj_live = rS32(C_LJ_LIVE);
    const int qa_sv_menu = rS32(C_QA_SV_MENU);
    const int qa_reg = rS32(C_QA_REG);
    if (lj_live) nm::ref<u32>(QA_STATE + 0x230u) = lumberjack_qa_word_direct();
    else if (qa_sv_menu) nm::ref<u32>(QA_STATE + 0x230u) = (rU32(C_DBG_SV_REG) & 0xFFFFu) | ((rU32(C_DBG_SV_NAV) & 0xFFFFu) << 16);
    // Remember which screen followed the match-type page and what was armed when leaving it.
    {
        static int prev = -1, row7 = 0, left = 0;
        static u32 conf = 0u;
        const int s = in_menus() ? static_cast<int>(static_cast<s16>(nm::menu_screen())) : -1;
        if (s == SCR_EXHIBITION && !menus_loading()) {
            row7 = static_cast<int>(static_cast<u8>(static_cast<s16>(menu_screen(SCR_EXHIBITION).cursor())) & 0xFu);
        }
        if (s >= 0 && s != prev && prev == SCR_EXHIBITION) {
            if (left < 3) left++;
            conf = (static_cast<u32>(static_cast<s32>(nm::match_type())) & 0xFFFFu) | (static_cast<u32>(s & 0xFF) << 16) |
                   (static_cast<u32>(survivor_armed_direct() & 1) << 24) |
                   (static_cast<u32>(lumberjack_armed_direct() & 1) << 25) |
                   (static_cast<u32>(left) << 26) | (static_cast<u32>(row7) << 28);
        }
        if (s >= 0) prev = s;
        nm::ref<u32>(QA_STATE + 0x2C8u) = conf;
        nm::ref<u32>(QA_STATE + 0x2CCu) = g_dbg_m7_walk;
    }
    if (qa_sv_menu && !teams_qa_on_direct()) {
        nm::ref<u32>(QA_STATE + 0x278u) = (rU32(C_DBG_SV_BOXES) & 0xFFFFFFu) |
                                          (static_cast<u32>(rS32(C_SV_MP) & 3) << 28) |
                                          (static_cast<u32>(rS32(C_SV_MC) & 0xF) << 24);
        nm::ref<u32>(QA_STATE + 0x27Cu) = (rU32(C_DBG_SV_PANEL_CALLS) & 0xFFFFu) |
                                          ((rU32(C_DBG_SV_PANEL_LAST) & 0xFFFFu) << 16);
    } else if ((qa_reg & 16384) && !logic_nm_arcade()) {
        nm::ref<u32>(QA_STATE + 0x230u) = (rU32(C_DBG_LJ_NAV) & 0xFFFFu) |
                                          (((rU32(C_DBG_LJ_REG) & 0x7FFFu) | (static_cast<u32>(lumberjack_armed_direct() & 1) << 15)) << 16);
    } else if (qa_reg & 16384) {
        nm::ref<u32>(QA_STATE + 0x230u) = rU32(C_DBG_LJ_NAV) | (static_cast<u32>(rS32(C_LJ_ROW_SHOWN)) << 12) |
                                          (static_cast<u32>(lumberjack_armed_direct()) << 13) |
                                          ((in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_EXHIBITION
                                            ? static_cast<u32>(static_cast<u8>(static_cast<s16>(menu_screen(SCR_EXHIBITION).cursor()))) : 0xFFu) << 16);
    }
    // Count wrestlers present and how many of them are still in the ring.
    {
        u32 present = 0u, in_ring = 0u;
        for (int s = 0; s < nm_slots(); s++) {
            const nm::view::WrestlerView w = wrestler(s);
            const u16 id = w.superstar();
            if (id == nm::consts::Slots::kEmptySuperstar || id == 0u) continue;
            present++;
            if (!(static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) &&
                !(static_cast<u16>(w.area_bits()) & nm::consts::WrestlerFlags::AreaBits::kBit2)) in_ring++;
        }
        nm::ref<u32>(QA_STATE + 0x238u) = present | (in_ring << 8);
    }
    nm::ref<u32>(QA_STATE + 0x23Cu) = arcade_announce_listed_native();
    nm::ref<u32>(QA_STATE + 0x240u) = rU32(C_DBG_RR_NEXT);
    if (!(lj_live || lumberjack_armed_direct()) && !((rS32(C_QA_SURVIVOR) || qa_sv_menu) && teams_qa_on_direct())) {
        const P<u32> dt = nm::ptr<u32>(A(C_DBG_TRON));
        const P<u32> dst = nm::ptr<u32>(QA_STATE + 0x280u);
        for (s32 i = 0; i < 16; i++) dst[i] = dt[i];
    }
    // Feature words at +0x220..: each enabled QA topic overwrites them with its own readings.
    const int qa_modes = rS32(C_QA_MODES);
    const int qa_ctlmode = rS32(C_QA_CTLMODE);
    if (!qa_modes && !qa_ctlmode) {
        nm::ref<u32>(QA_STATE + 0x220u) = rU32(C_QA_BS_TRIES);
        nm::ref<u32>(QA_STATE + 0x224u) = rU32(C_QA_BS_GRABS);
        nm::ref<u32>(QA_STATE + 0x228u) = static_cast<u32>(rS32(C_QA_BS_HELD));
    }
    if (rS32(C_QA_STORY)) story_qa_direct(QA_STATE + 0x220u);
    if ((rS32(C_QA_FSUB) || (rS32(C_QA_FSLOT) > 0 && rS32(C_QA_ANIMCOLS))) && nm_slots() >= 2) {
        nm::ref<u32>(QA_STATE + 0x220u) = static_cast<u32>(static_cast<u16>(static_cast<s16>(wrestler(0).anim_file())));
        nm::ref<u32>(QA_STATE + 0x224u) = static_cast<u32>(static_cast<u16>(static_cast<s16>(wrestler(1).anim_file())));
    }
    if (rS32(C_QA_SPECIAL) && !rS32(C_QA_TABLE) && !rS32(C_QA_BS)) {
        float h[2] = { 0.0f, 0.0f };
        for (int s = 0; s < 2; s++) {
            const nm::view::WrestlerView w = wrestler(s);
            for (u32 k = 0u; k < 5u; k++) {
                const float v = w.body_part_health_at(k);
                if (v == v && v > -1e6f && v < 1e6f) h[s] += v;
            }
        }
        nm::ref<u32>(QA_STATE + 0x220u) = static_cast<u32>(static_cast<s32>(h[1] * 10.0f));
        nm::ref<u32>(QA_STATE + 0x224u) = static_cast<u32>(static_cast<s32>(h[0] * 10.0f));
        nm::ref<u32>(QA_STATE + 0x228u) = rS32(C_QA_HEADGRAB) ? rU32(C_QA_LAST_ENTRY) : rU32(C_DBG_LEGDROPS);
    }
    if (rS32(C_QA_PSPECIAL) && nm_slots() >= 2) logic_qa_pspecial_state();
    if (rS32(C_QA_EXTRAS) && slots_is_live()) slots_qa_direct(QA_STATE + 0x220u);
    if (rS32(C_QA_LUMBERJACKS) && lj_live) lumberjack_qa_direct(QA_STATE + 0x220u);
    if (lj_live || lumberjack_armed_direct()) lumberjack_qa2_direct(QA_STATE + 0x244u);
    else if (rS32(C_QA_SURVIVOR) || qa_sv_menu) {
        if (teams_qa_on_direct()) {
            teams_qa_direct(QA_STATE + 0x244u);
            teams_qa_more_direct(QA_STATE + 0x264u);
        }
    } else if (rS32(C_QA_CAMPROBE) || rS32(C_QA_ST_P1)) {
        logic_qa_camera_probe(QA_STATE + 0x244u);
    }
    if (rS32(C_QA_RINGSTAGE)) native_ringstage_qa_direct(QA_STATE + 0x220u, rS32(C_QA_RINGSTAGE));
    if (rS32(C_QA_WALLS)) arena_ring_qa_direct(QA_STATE + 0x220u);
    if (rS32(C_QA_TABLE)) {
        arcade_announce_table_qa_native(QA_STATE + 0x220u);
        if (rS32(C_QA_TABLE) == 4) {
            const s32 md = nm::front_end_mode();
            const u16 mf = nm::match_frames();
            nm::ref<u32>(QA_STATE + 0x228u) = ((md == -2 || md == -6) && mf != 0xFFFFu && mf >= 120u)
                ? (static_cast<u32>(static_cast<u8>(nm::backstage_intact_bits())) | 0x100u) : 0u;
        }
    }
    if (rS32(C_QA_VERSUS)) {
        const P<s32> active = nm::ptr<s32>(A(C_ACTIVE));
        nm::ref<u32>(QA_STATE + 0x220u) = static_cast<u32>(static_cast<u8>(static_cast<s16>(menu_screen(SCR_CHAMPIONSHIP).cursor()))) +
                                          100u * static_cast<u32>(static_cast<u8>(page_entry(SCR_CHAMPIONSHIP).count()));
        nm::ref<u32>(QA_STATE + 0x224u) = static_cast<u32>(rS32(C_SP_VERSUS)) | (static_cast<u32>(rS32(C_GAME_MODE)) << 4) |
                                          (static_cast<u32>(rS32(C_GOAL)) << 8) | (static_cast<u32>(rS32(C_CHALLENGE_ON)) << 12);
        nm::ref<u32>(QA_STATE + 0x228u) = static_cast<u32>(g_qv_step) | (static_cast<u32>(g_qv_cursor_down & 0xFF) << 8) |
                                          (static_cast<u32>(g_qv_round) << 16) |
                                          (static_cast<u32>((static_cast<s32>(active[0]) ? 1 : 0) | ((static_cast<s32>(active[1]) ? 1 : 0) << 1)) << 20);
    }
    const s32 qvar = rS32(C_QA_VARIANT);
    if (qvar) {
        const s16 scr = nm::menu_screen();
        const int sel = in_menus() && is_select(scr) && !menus_loading();
        nm::ref<u32>(QA_STATE + 0x220u) = sel ? (static_cast<u32>(sel_hover()) |
                                                 (static_cast<u32>(static_cast<s16>(nm::select_costume()) & 0xFF) << 16) | (1u << 24)) : 0u;
        nm::ref<u32>(QA_STATE + 0x224u) = static_cast<u32>(static_cast<u16>(nm::select_picks())) |
                                          (static_cast<u32>(static_cast<u8>(nm::ref<u8>(nm::addr::select_picks + 2u))) << 16);
        nm::ref<u32>(QA_STATE + 0x1C0u) = (g_dbg_pick_presses & 0xFFFFFFu) |
                                          (static_cast<u32>(static_cast<s16>(menu_screen(scr).cursor()) & 0xFF) << 24);
        nm::ref<u32>(QA_STATE + 0x228u) = static_cast<u32>(static_cast<u16>(nm::ref<u16>(nm::addr::select_picks + NM_SEL_REC_SIZE))) |
                                          (static_cast<u32>(static_cast<u8>(nm::ref<u8>(nm::addr::select_picks + NM_SEL_REC_SIZE + 2u))) << 16) |
                                          ((static_cast<u32>(static_cast<s32>(nm::select_state())) & 0xFFu) << 24);
        if (qvar & 4) {
            const s32 n = nm::entrant_list_count();
            const P<u16> rr_list = nm::ptr<u16>(nm::addr::entrant_ids);
            u32 at_a = 0u, at_3 = 0u;
            for (s32 i = 0; i < n && i < 100; i++) {
                const u16 id = static_cast<u16>(static_cast<u16>(rr_list[i]) & 0x0FFFu);
                if (id == 0x00Au && !at_a) at_a = static_cast<u32>(i) + 1u;
                if (id == 0x003u && !at_3) at_3 = static_cast<u32>(i) + 1u;
            }
            nm::ref<u32>(QA_STATE + 0x228u) = at_a | (at_3 << 8) | (static_cast<u32>(n & 0xFF) << 16);
        }
    }
    // Game-mode QA: mode/settings flags, menu page data, rule choices, rumble and title readings.
    if (qa_modes) {
        const u32 cfg_mode = plat_config_u32("game_mode") & 1u;
        const u32 cfg_sv = plat_config_u32("settings_version") & 0xFFu;
        nm::ref<u32>(QA_STATE + 0x220u) = static_cast<u32>(logic_nm_mode()) | (static_cast<u32>(rS32(C_MODE_NEXT)) << 1) |
                                          (cfg_mode << 2) | (static_cast<u32>(rS32(C_MODE_MIGRATED)) << 4) |
                                          ((static_cast<u32>(rS32(C_MODE_SV_SEEN)) & 0xFFu) << 8) | (cfg_sv << 16) |
                                          (static_cast<u32>(rS32(C_OP_OPEN)) << 24) | (static_cast<u32>(rS32(C_PHASE)) << 28);
        nm::ref<u32>(QA_STATE + 0x224u) = static_cast<u32>(g_qr_step) | (static_cast<u32>(rS32(C_MENU_PAGE)) << 8) |
                                          (static_cast<u32>(static_cast<s16>(nm::match_paused()) & 0xFF) << 16) |
                                          (static_cast<u32>(rS32(C_BIND_LAST) & 0x7F) << 24);
        u32 w4 = 0u;
        if (title_loaded()) {
            w4 = (1u << 15) | static_cast<u32>(static_cast<u8>(page_entry(SCR_CHAMPIONSHIP).count()));
            for (u32 a = nm::addr::nm_tab_table; a < nm::addr::nm_tab_table_end; a += 4u) {
                if (static_cast<u32>(nm::ref<u32>(a)) == 0x42454C54u && static_cast<u8>(nm::ref<u8>(a + 4u)) == 0 &&
                    static_cast<s32>(nm::ref<s32>(a + 0x24u)) == 12 && static_cast<s32>(nm::ref<s32>(a + 0x20u)) == 0x400) {
                    w4 |= 1u << 8;
                }
            }
            if (static_cast<u16>(nm::view::MenuRowDefView(nm::addr::champ_survival_mode_def).label()) == LABEL_SURVIVAL) w4 |= 1u << 9;
            if (static_cast<u16>(nm::view::MenuRowDefView(nm::addr::champ_custom_mode_def).label()) == LABEL_CUSTOM) w4 |= 1u << 10;
            if (static_cast<u16>(nm::view::MenuRowDefView(nm::addr::champ_free_mode_def).label()) == LABEL_ROYAL_RUMBLE) w4 |= 1u << 11;
            if (((static_cast<u32>(nm::ref<u32>(QA_STATE + 0x2DCu)) >> 25) & 3u) == 3u) w4 |= 1u << 12;
        }
        nm::ref<u32>(QA_STATE + 0x228u) = w4;
        if (in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_NUMBER) {
            const nm::view::MenuScreenView rec9 = menu_screen(SCR_NUMBER);
            const nm::view::MenuRowView items(rec9.rows());
            if (GAME_PTR(items.addr())) {
                nm::ref<u32>(QA_STATE + 0x228u) = static_cast<u32>(static_cast<u8>(static_cast<s8>(items[0].choice()))) |
                                                  (static_cast<u32>(static_cast<u8>(static_cast<s8>(items[0].value()))) << 8) |
                                                  (static_cast<u32>(static_cast<u8>(items[0].stored_choice())) << 16) |
                                                  (static_cast<u32>(g_qa_number_way & 0xF) << 24) |
                                                  ((rU32(C_DBG_NUMBER_SETUPS) & 0xFu) << 28);
                nm::ref<u32>(QA_STATE + 0x240u) = static_cast<u32>(static_cast<u8>(static_cast<s16>(rec9.cursor()))) |
                                                  (static_cast<u32>(static_cast<u8>(items[2].stored_choice())) << 8) |
                                                  (static_cast<u32>(static_cast<u8>(items[4].stored_choice())) << 16) |
                                                  (static_cast<u32>(static_cast<u8>(items[6].stored_choice())) << 24);
                if (qa_reg & 2048) {
                    nm::ref<u32>(QA_STATE + 0x220u) = (static_cast<u32>(static_cast<u16>(static_cast<s16>(items[0].list_top()))) & 0xFFu) |
                                                      ((static_cast<u32>(static_cast<u16>(items[0].help_text())) & 0xFFu) << 8) |
                                                      ((static_cast<u32>(static_cast<u16>(static_cast<s16>(items[2].list_top()))) & 0xFFu) << 16) |
                                                      ((static_cast<u32>(static_cast<u16>(items[2].help_text())) & 0xFFu) << 24);
                } else if (rS32(C_NP_ROWS_UP)) {
                    nm::ref<u32>(QA_STATE + 0x220u) = static_cast<u32>(static_cast<u8>(items[8].unlit())) |
                                                      (static_cast<u32>(static_cast<u8>(items[3].unlit())) << 8) |
                                                      (static_cast<u32>(static_cast<u8>(items[5].unlit())) << 16) |
                                                      (static_cast<u32>(static_cast<u8>(items[7].unlit())) << 24);
                }
            }
        }
        if (in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_RULES) {
            const P<u8> rc = nm::ptr<u8>(nm::addr::rule_choices);
            u32 w = 0u;
            for (s32 i = 0; i < 8; i++) w |= static_cast<u32>(static_cast<u8>(rc[2 + i]) & 0xFu) << (4u * static_cast<u32>(i));
            nm::ref<u32>(QA_STATE + 0x228u) = w;
            nm::ref<u32>(QA_STATE + 0x240u) = static_cast<u32>(static_cast<u8>(rc[10]) & 0xFu) |
                                              (static_cast<u32>(static_cast<u8>(rc[11]) & 0xFu) << 4) |
                                              ((rU32(C_DBG_RUMBLE_RULES_DEFAULT) & 0xFFu) << 8);
            const nm::view::MenuRowView pr(nm::rules_page_rows());
            u32 sh = 0u;
            if (GAME_PTR(pr.addr())) {
                for (s32 i = 0; i < 8; i++) sh |= static_cast<u32>(static_cast<u8>(pr[i].stored_choice()) & 0xFu) << (4u * static_cast<u32>(i));
            }
            nm::ref<u32>(QA_STATE + 0x220u) = sh;
        }
        if (static_cast<s32>(nm::front_end_mode()) == -2) {
            const u32 ring = static_cast<u32>(static_cast<u8>(nm::six_rumble_ring()));
            nm::ref<u32>(QA_STATE + 0x228u) = (static_cast<u32>(static_cast<s32>(nm::rumble_entrant_count())) & 0xFFu) | (ring << 8) |
                                              ((static_cast<u32>(logic_rr_interval()) & 0xFFu) << 16) |
                                              (static_cast<u32>(rS32(C_GM_LIVE)) << 24) | (static_cast<u32>(rS32(C_RR_MODE)) << 28);
        }
        nm::ref<u32>(QA_STATE + 0x224u) = (static_cast<u32>(nm::ref<u32>(QA_STATE + 0x224u)) & 0xFF00FFFFu) |
                                          ((plat_config_u32("rumble_entrants") & 0xFFu) << 16);
        if (on_title()) {
            nm::ref<u32>(QA_STATE + 0x224u) = (static_cast<u32>(nm::ref<u32>(QA_STATE + 0x224u)) & 0xFF00FFFFu) |
                                              ((static_cast<u32>(static_cast<s16>(nm::return_screen()) + 1) & 0xFFu) << 16);
            const u32 t = static_cast<u32>(static_cast<s32>(nm::sprite_fades()));
            u32 found = 0u, alpha = 0u;
            if (GAME_PTR(t)) {
                for (int i = 0; i < 0x60; i++) {
                    const u32 e = t + static_cast<u32>(i) * 12u;
                    const u32 r = nm::ref<u32>(e);
                    if (!GAME_PTR(r)) continue;
                    if (static_cast<u32>(nm::ref<u32>(r + 8u)) == SPR_PRESS_START) {
                        found = 1u;
                        alpha = static_cast<u32>(static_cast<s16>(nm::ref<s16>(e + 4u))) & 0xFFu;
                    }
                }
            }
            nm::ref<u32>(QA_STATE + 0x240u) = found | (alpha << 8) | ((static_cast<u32>(static_cast<s32>(nm::title_idle())) & 0xFFFFu) << 16);
            if (rS32(C_QA_PRESS_START_OK)) nm::ref<u32>(QA_STATE + 0x240u) = rU32(C_QA_PS_SHOWN);
        } else if (logic_nm_arcade()) {
            nm::ref<u32>(QA_STATE + 0x240u) = static_cast<u32>(rS32(C_MENU_IDLE_FRAMES)) | (rU32(C_DBG_MENU_IDLE) << 24);
        } else if (rS32(C_GM_LIVE) == 1 && static_cast<s32>(nm::front_end_mode()) == -2) {
            nm::ref<u32>(QA_STATE + 0x240u) = (rU32(C_DBG_BACK_IN) & 0xFFu) | (static_cast<u32>(rS32(C_RR_PLAYER_OUT)) << 8) |
                                              ((rU32(C_QA_PUT_OUTS) & 0xFFu) << 16) | (0xC0u << 24);
        } else if (static_cast<s32>(nm::front_end_mode()) == 0 && static_cast<s16>(nm::menu_screen()) == SCR_STORY_CARD) {
            nm::ref<u32>(QA_STATE + 0x240u) = static_cast<u32>(rS32(C_SHORT_MENUS)) |
                                              (static_cast<u32>(story_active_direct() != 0) << 1) |
                                              (static_cast<u32>(rS32(C_CARD_CONFIRMED)) << 2) |
                                              (static_cast<u32>(title_loaded()) << 3) |
                                              (static_cast<u32>(static_cast<u8>(static_cast<s8>(nm::menu_context()))) << 8) |
                                              ((static_cast<u32>(static_cast<u16>(nm::story_phase())) & 0xFFu) << 16) | (0xCAu << 24);
        } else if (!(in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_NUMBER)) {
            nm::ref<u32>(QA_STATE + 0x240u) = static_cast<u32>(logic_arcade_roster_opt(RO_BIG_SHOW)) |
                                              (static_cast<u32>(bigshow_is_on() ? 1 : 0) << 8) | (0xB5u << 24);
        }
    }
    // Control-mode QA: how far wrestler 0 moved and how many frames had any input.
    if (qa_ctlmode) {
        static float x0 = 0.0f, z0 = 0.0f;
        static int have0 = 0;
        static u32 went = 0u, pressed = 0u;
        const u16 mf = nm::match_frames();
        if (match_running() && mf != 0xFFFFu && mf > 60u && nm_slots() >= 1) {
            const nm::view::WrestlerView w0 = wrestler(0);
            const float x = w0.x();
            const float z = w0.z();
            if (x == x && z == z) {
                if (!have0) { x0 = x; z0 = z; have0 = 1; }
                const float dx = x > x0 ? x - x0 : x0 - x;
                const float dz = z > z0 ? z - z0 : z0 - z;
                const float d = dx > dz ? dx : dz;
                if (d < 65535.0f && static_cast<u32>(d) > went) went = static_cast<u32>(d);
            }
            const nm::view::OSContPadView pad(nm::addr::controller_read_pads +
                                              6u * static_cast<u32>(static_cast<s32>(nm::ref<s32>(A(C_PORT_PLAYER)))));
            const s8 sx = static_cast<s8>(static_cast<u8>(pad.stick_x()));
            const s8 sy = static_cast<s8>(static_cast<u8>(pad.stick_y()));
            if (static_cast<u16>(pad.button()) || sx > 20 || sx < -20 || sy > 20 || sy < -20) pressed++;
        }
        nm::ref<u32>(QA_STATE + 0x220u) = static_cast<u32>(rS32(C_ARC_CONTROLS)) | (static_cast<u32>(rS32(C_OP_OPEN)) << 1) |
                                          (static_cast<u32>(rS32(C_SETTINGS_LOADED)) << 2) | (static_cast<u32>(rS32(C_CTL_MIGRATED)) << 3) |
                                          ((static_cast<u32>(rS32(C_MENU_PAGE)) & 0xFFu) << 8) |
                                          ((static_cast<u32>(rS32(C_MENU_SEL)) & 0xFFu) << 16);
        nm::ref<u32>(QA_STATE + 0x224u) = (rU32(C_DBG_CTL_LOADED) & 0xFFu) | ((rU32(C_DBG_CTL_SAVED) & 0xFFu) << 8) |
                                          ((rU32(C_DBG_CTL_SAVES) & 0xFFFFu) << 16);
        nm::ref<u32>(QA_STATE + 0x228u) = (went & 0xFFFFu) | ((pressed > 0xFFFFu ? 0xFFFFu : pressed) << 16);
    }
    // Control-mapping QA: binding wizard state plus counts of A, stick and D-pad frames.
    if (rS32(C_QA_CTLMAP)) {
        static float x0 = 0.0f, z0 = 0.0f;
        static int have0 = 0;
        static u32 went = 0u, a_frames = 0u, stick_frames = 0u, dpad_frames = 0u;
        static u16 mf_last = 0;
        static u32 a_each[4]{};
        const u16 mf = nm::match_frames();
        const s32 md = nm::front_end_mode();
        if ((md == -2 || md == -6) && mf != 0xFFFFu && mf > 60u && mf != mf_last && nm_slots() >= 1) {
            mf_last = mf;
            const nm::view::WrestlerView w0 = wrestler(0);
            const float x = w0.x();
            const float z = w0.z();
            if (x == x && z == z) {
                if (!have0) { x0 = x; z0 = z; have0 = 1; }
                const float dx = x > x0 ? x - x0 : x0 - x;
                const float dz = z > z0 ? z - z0 : z0 - z;
                const float d = dx > dz ? dx : dz;
                if (d < 65535.0f && static_cast<u32>(d) > went) went = static_cast<u32>(d);
            }
            const P<s32> port_player = nm::ptr<s32>(A(C_PORT_PLAYER));
            const nm::view::OSContPadView pad(nm::addr::controller_read_pads + 6u * static_cast<u32>(static_cast<s32>(port_player[0])));
            const u16 btn = pad.button();
            const s8 sx = static_cast<s8>(static_cast<u8>(pad.stick_x()));
            const s8 sy = static_cast<s8>(static_cast<u8>(pad.stick_y()));
            if (btn & BTN_A) a_frames++;
            if (sx > 40 || sx < -40 || sy > 40 || sy < -40) stick_frames++;
            if (btn & (BTN_DU | BTN_DD | BTN_DL | BTN_DR)) dpad_frames++;
            const P<u16> pad_prev = nm::ptr<u16>(A(C_PAD_PREV));
            for (int q = 0; q < 4; q++) {
                const s32 idx = q < 2 ? static_cast<s32>(port_player[q]) : q;
                if (static_cast<u16>(pad_prev[idx]) & BTN_A) a_each[q]++;
            }
        }
        nm::ref<u32>(QA_STATE + 0x220u) = static_cast<u32>(rS32(C_OP_OPEN)) | ((static_cast<u32>(rS32(C_WIZ_PLAYER)) & 7u) << 1) |
                                          ((static_cast<u32>(rS32(C_MENU_PAGE)) & 0xFFu) << 8) |
                                          ((static_cast<u32>(rS32(C_MENU_SEL)) & 0xFFu) << 16) |
                                          (static_cast<u32>(rS32(C_BIND_ON) & 1) << 24) |
                                          (static_cast<u32>(rS32(C_BIND_DRAIN) & 1) << 25) |
                                          ((static_cast<u32>(rS32(C_WIZ_PLAYER)) & 3u) << 26) |
                                          ((static_cast<u32>(rS32(C_WIZ_SUB)) & 0xFu) << 28);
        nm::ref<u32>(QA_STATE + 0x224u) = (static_cast<u32>(rS32(C_BIND_BEGINS)) & 0xFFu) |
                                          ((static_cast<u32>(rS32(C_BIND_SETS)) & 0xFFu) << 8) |
                                          ((static_cast<u32>(rS32(C_BIND_LAST)) & 0xFu) << 16) |
                                          ((static_cast<u32>(rS32(C_WIZ_STARTS)) & 0xFu) << 20) |
                                          ((static_cast<u32>(rS32(C_WIZ_RESULT)) & 7u) << 24) |
                                          ((static_cast<u32>(rS32(C_WIZ_STEP)) & 0x1Fu) << 27);
        nm::ref<u32>(QA_STATE + 0x228u) = (a_frames > 0xFFFu ? 0xFFFu : a_frames) |
                                          ((stick_frames > 0xFFFu ? 0xFFFu : stick_frames) << 12) |
                                          ((dpad_frames > 0xFFu ? 0xFFu : dpad_frames) << 24);
        nm::ref<u32>(QA_STATE + 0x240u) = (a_each[0] > 0xFFu ? 0xFFu : a_each[0]) |
                                          ((a_each[1] > 0xFFu ? 0xFFu : a_each[1]) << 8) |
                                          ((a_each[2] > 0xFFu ? 0xFFu : a_each[2]) << 16) |
                                          ((a_each[3] > 0xFFu ? 0xFFu : a_each[3]) << 24);
        (void)went;
    }
    // Announcer, flight-node, championship list and goal/leave bookkeeping words.
    arcade_announce_qa_native(QA_STATE + 0x1C4u);
    {
        const u32 n = nm::ref<u32>(FLIGHT + 0x70u);
        nm::ref<u32>(QA_STATE + 0x1E4u) = n;
        nm::ref<u32>(QA_STATE + 0x1E8u) = GAME_PTR(n) ? static_cast<u32>(nm::ref<u32>(n)) : 0u;
    }
    {
        const nm::view::MenuRowView items(menu_screen(SCR_CHAMPIONSHIP).rows());
        nm::ref<u32>(QA_STATE + 0x300u) = static_cast<u32>(rS32(C_LIST_ON)) | (static_cast<u32>(rS32(C_LIST_TOP)) << 8) |
                                          (static_cast<u32>(story_count_direct()) << 16);
        nm::ref<u32>(QA_STATE + 0x304u) = items.addr();
        nm::ref<u32>(QA_STATE + 0x308u) = rU32(C_DBG_STORY_TEX);
        for (u32 k = 0; k < 11u && GAME_PTR(items.addr()); k++) {
            const nm::view::MenuRowView row = items[k];
            nm::ref<u32>(QA_STATE + 0x30Cu + 8u * k) = (static_cast<u32>(static_cast<u16>(row.label())) << 16) |
                                                       static_cast<u32>(static_cast<u16>(row.flags()));
            nm::ref<u32>(QA_STATE + 0x310u + 8u * k) = (static_cast<u32>(static_cast<u8>(row.alpha())) << 24) |
                                                       (static_cast<u32>(static_cast<u8>(row.unlit())) << 16) |
                                                       static_cast<u32>(static_cast<u16>(nm::ref<u16>(label_entry(LIST_LABEL0 + static_cast<int>(k)))));
        }
    }
    nm::ref<u32>(QA_STATE + 0x380u) = static_cast<u32>(rS32(C_GOAL)) | (static_cast<u32>(rS32(C_LEAVE_FAST)) << 8) |
                                      (static_cast<u32>(rS32(C_LEAVE_ASKED)) << 16) | (static_cast<u32>(rS32(C_GAME_MODE)) << 24);
    nm::ref<u32>(QA_STATE + 0x384u) = static_cast<u32>(rS32(C_GOAL_WAIT));
    nm::ref<u32>(QA_STATE + 0x388u) = static_cast<u32>(rS32(C_GOAL_FRAMES));
    nm::ref<u32>(QA_STATE + 0x38Cu) = static_cast<u32>(static_cast<u8>(static_cast<s8>(nm::match_quit()))) |
                                      (static_cast<u32>(static_cast<u8>(static_cast<s8>(nm::match_done()))) << 8) |
                                      (static_cast<u32>(static_cast<u8>(static_cast<s8>(nm::match_fading_in()))) << 16) |
                                      (static_cast<u32>(rS32(C_CONT_PLAYER) & 0xFF) << 24);
    nm::ref<u32>(QA_STATE + 0x390u) = static_cast<u32>(static_cast<u16>(static_cast<s16>(nm::match_leave_frames()))) |
                                      (static_cast<u32>(static_cast<u16>(static_cast<s16>(nm::match_paused()))) << 16);
    {
        const P<s32> lost_pending = nm::ptr<s32>(A(C_LOST_PENDING));
        nm::ref<u32>(QA_STATE + 0x394u) = static_cast<u32>(rS32(C_PHASE)) | (static_cast<u32>(rS32(C_RR_MODE)) << 8) |
                                          (static_cast<u32>(static_cast<s32>(lost_pending[0])) << 16) |
                                          (static_cast<u32>(static_cast<s32>(lost_pending[1])) << 24);
    }
    nm::ref<u32>(QA_STATE + 0x398u) = static_cast<u32>(nm::match_phase_counter());
    nm::ref<u32>(QA_STATE + 0x39Cu) = static_cast<u32>(static_cast<s32>(nm::scene_word()));
    nm::ref<u32>(QA_STATE + 0x3A0u) = rU32(C_DBG_LEAVE_RETRIES);
    nm::ref<u32>(QA_STATE + 0x3A4u) = rU32(C_DBG_MENU_CAM);
    nm::ref<u32>(QA_STATE + 0x3A8u) = rU32(C_DBG_ZFILL);
    nm::ref<u32>(QA_STATE + 0x340u) = rU32(C_DBG_JK_SOUNDS);
    nm::ref<u32>(QA_STATE + 0x3E0u) = static_cast<u32>(rS32(C_ROSTER_PAGES_N));
    nm::ref<u32>(QA_STATE + 0x3E4u) = A(C_ROSTER_PAGES_TAB);
    nm::ref<u32>(QA_STATE + 0x3E8u) = A(C_ROSTER_PAGES_FLAGS);
    nm::ref<u32>(QA_STATE + 0x04u) = rU32(C_FRAME_NO);
    nm::ref<u32>(QA_STATE + 0x08u) = static_cast<u32>(rS32(C_QA_STAGE));
    nm::ref<u32>(QA_STATE + 0x0Cu) = static_cast<u32>(rS32(C_QA_DONE));
    if (rS32(C_QA_STORY)) {
        nm::ref<u32>(QA_STATE + 0x0Cu) = story_active_direct()
            ? (10000u + static_cast<u32>(static_cast<u16>(nm::story_node())) * 100u + (static_cast<u32>(static_cast<u16>(nm::story_phase())) & 0xFFu)) : 0u;
    }
    nm::ref<u32>(QA_STATE + 0x10u) = static_cast<u32>(static_cast<s32>(nm::front_end_mode()));
    nm::ref<u32>(QA_STATE + 0x14u) = static_cast<u32>(static_cast<s32>(static_cast<s16>(nm::menu_screen())));
    nm::ref<u32>(QA_STATE + 0x18u) = static_cast<u32>(static_cast<u16>(nm::match_frames()));
    nm::ref<u32>(QA_STATE + 0x1Cu) = static_cast<u32>(nm::match_phase_counter());
    nm::ref<u32>(QA_STATE + 0x20u) = static_cast<u32>(static_cast<s32>(nm::front_end_sequence()));
    nm::ref<u32>(QA_STATE + 0x24u) = static_cast<u32>(arena_current_now());
    nm::ref<u32>(QA_STATE + 0x28u) = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    nm::ref<u32>(QA_STATE + 0x2Cu) = static_cast<u32>(logic_rr_clock());
    if (!rS32(C_QA_STORY) && static_cast<s16>(nm::menu_screen()) == SCR_MATCH &&
        static_cast<s32>(nm::front_end_sequence()) >= 1 && static_cast<s32>(nm::front_end_sequence()) <= 29) {
        nm::ref<u32>(QA_STATE + 0x230u) = tron_qa_direct();
    }
    if (rS32(C_QA_STORY) && rS32(C_RR_MODE) == RR_OFF) {
        nm::ref<u32>(QA_STATE + 0x2Cu) = rU32(C_DBG_STORY_BRANCH);
    }
    if (rS32(C_QA_ST_RESULT) && !story_active_direct()) {
        nm::ref<u32>(QA_STATE + 0x0Cu) = 20000u + static_cast<u32>(static_cast<u16>(nm::story_node())) * 100u +
                                         (static_cast<u32>(static_cast<u16>(nm::story_phase())) & 0xFFu);
        nm::ref<u32>(QA_STATE + 0x2Cu) = static_cast<u32>(g_qa_st_matches) | ((rU32(C_DBG_QA_ST_LOST) & 0xFFu) << 8) |
                                         (static_cast<u32>(static_cast<u8>(nm::story_retries_used())) << 16) | ((g_qa_st_end & 0x3Fu) << 24);
    }
    // Per-slot records: id, costume, controller, position, animation, state and elimination time.
    const int n = nm_slots();
    nm::ref<u32>(QA_STATE + 0x30u) = static_cast<u32>(n);
    nm::ref<u32>(QA_STATE + 0x34u) = nm::ref<u32>(FLIGHT + 0x6Cu);
    nm::ref<u32>(QA_STATE + 0x38u) = arcade_announce_owner_native(nm::ref<u32>(FLIGHT + 0x70u));
    nm::ref<u32>(QA_STATE + 0x3Cu) = nm::ref<u32>(FLIGHT + 0x74u);
    const P<u32> costumes = slot_costumes();
    const P<s32> ctl = slot_controllers();
    const P<s32> elim = slot_elim_seconds();
    for (int s = 0; s < NM_SLOTS_MAX; s++) {
        const P<u32> q = nm::ptr<u32>(QA_STATE + 0x40u + 0x40u * static_cast<u32>(s));
        if (s >= n) { for (s32 k = 0; k < 16; k++) q[k] = 0u; continue; }
        const nm::view::WrestlerView w = wrestler(s);
        q[0]  = static_cast<u32>(static_cast<u16>(w.superstar())) | ((static_cast<u32>(costumes[s]) & 0xFu) << 16);
        q[1]  = static_cast<u32>(static_cast<s32>(ctl[s]));
        q[2]  = static_cast<u32>(static_cast<s32>(w.x_bits()));
        q[3]  = static_cast<u32>(static_cast<s32>(w.y_bits()));
        q[4]  = static_cast<u32>(static_cast<s32>(w.z_bits()));
        q[5]  = static_cast<u32>(static_cast<u16>(static_cast<s16>(w.spirit()))) |
                (static_cast<u32>(static_cast<u16>(static_cast<s16>(w.stamina()))) << 16);
        q[6]  = (static_cast<u32>(static_cast<u16>(static_cast<s16>(w.move()))) << 16) |
                (static_cast<u32>(static_cast<s32>(w.prev_state())) & 0xFFFFu);
        q[7]  = static_cast<u32>(static_cast<s32>(w.state()));
        q[8]  = static_cast<u32>(static_cast<u16>(w.match_flags())) |
                (static_cast<u32>(static_cast<u8>(w.control_flags())) << 16) |
                ((static_cast<u32>(static_cast<u16>(w.area_bits())) >> 8) << 24);
        q[9]  = static_cast<u32>(static_cast<s32>(elim[s]));
        q[10] = static_cast<u32>(static_cast<s32>(w.facing()));
    }
    if (rS32(C_QA_TL_STATE)) {
        nm::ref<u32>(QA_STATE + 0x284u) = (rU32(C_DBG_TL_CALLS) & 0xFFFFu) | ((rU32(C_DBG_TL_DROPPED) & 0xFFFFu) << 16);
        nm::ref<u32>(QA_STATE + 0x288u) = rU32(C_DBG_TL_PARTNER);
    }
    if (rS32(C_QA_APRON)) apron_audit_qa_direct(QA_STATE);
    // Same-person check: once a second, count pairs of entrants that are the same person.
    const s32 qsp = rS32(C_QA_SAMEPERSON);
    if (qsp > 0) {
        static u32 sp_pairs = 0u, sp_men = 0u;
        const u16 mf = nm::match_frames();
        if (mf != 0xFFFFu && mf % 60u == 30u) {
            static u16 ids[101]{};
            int m = 0;
            const int rumble = ((static_cast<u32>(static_cast<s32>(nm::match_type())) & nm::consts::MatchType::kRoyalRumble) ||
                                rS32(C_RR_MODE) != RR_OFF) ? 1 : 0;
            if (rumble) {
                const P<u16> rr_list = nm::ptr<u16>(nm::addr::entrant_ids);
                for (int i = 0; i < 101; i++) {
                    const u16 raw = rr_list[i];
                    if (raw == nm::consts::Slots::kEmptySuperstar) break;
                    const u16 id = static_cast<u16>(raw & 0x0FFFu);
                    if (id) ids[m++] = id;
                }
            } else {
                for (int s = 0; s < NM_SLOTS_CAP; s++) {
                    const s16 id = wrestler(s).superstar_s();
                    if (id > 0 && id < 0x1000) ids[m++] = static_cast<u16>(id);
                }
            }
            u32 pairs = 0u;
            for (int j = qsp - 1; j < m; j++) {
                for (int i = 0; i < j; i++) {
                    if (same_person(ids[i], ids[j])) {
                        pairs++;
                        static int said = 0;
                        if (said < 6) {
                            said++;
                            g_log.s("sameperson QA: one person twice -- ");
                            g_log.who(ids[i]);
                            g_log.s(" and ");
                            g_log.who(ids[j]);
                            g_log.say();
                        }
                    }
                }
            }
            sp_pairs = pairs;
            sp_men = static_cast<u32>(m);
        }
        nm::ref<u32>(QA_STATE + 0x2A4u) = (rU32(C_SP_CAUGHT) & 0xFFFFu) | ((sp_pairs & 0xFFFFu) << 16);
        nm::ref<u32>(QA_STATE + 0x2A8u) = (sp_men & 0xFFFFu) | (static_cast<u32>(qsp - 1) << 16);
    }
}

// QA driver for the arcade Royal Rumble: starts play from the title, opens the rumble from the
// championship screen, auto-picks, counts finished matches (quitting after the configured
// number), and during the match can hand the player's slot to the CPU or push CPU men out.
void qa_rumble(void) {
    const s32 qrc = rS32(C_QA_RR_CREDITS);
    wS32(C_FREE_PLAY, qrc ? 0 : 1);
    if (qa_ring()) nm::six_rumble_ring() = static_cast<u8>(qa_ring());
    // From the title screen: activate player 1 and enter play mode.
    if (rS32(C_PHASE) == ATTRACT && rS32(C_BOOTED) && on_title()) {
        const P<s32> active = nm::ptr<s32>(A(C_ACTIVE));
        const P<s32> port_player = nm::ptr<s32>(A(C_PORT_PLAYER));
        active[0] = 1; active[1] = 0;
        port_player[0] = 0; port_player[1] = 1;
        if (qrc) wS32(C_CREDITS, qrc);
        wS32(C_GAME_MODE, GM_STORY);
        wS32(C_MATCH_ARMED, 0);
        logic_set_goal(G_STORY, 0);
        set_phase(PLAY);
        return;
    }
    if (rS32(C_PHASE) != PLAY) return;
    { static int t = 0; if (qrc && rS32(C_CONT_PLAYER) == 0 && ++t % 120 == 0) qa_pad(BTN_START); }
    const s16 scr = in_menus() ? static_cast<s16>(nm::menu_screen()) : static_cast<s16>(-1);
    // Back on the championship screen: count the finished match and reopen the rumble.
    if (scr == SCR_CHAMPIONSHIP && rS32(C_GOAL) == G_NONE && !menus_loading() && rS32(C_SCR_STABLE) > 30 &&
        rS32(C_RR_MODE) == RR_OFF && !rS32(C_RR_OPEN_PENDING)) {
        if (g_qa_last_frames > 0) {
            const s32 qd = rS32(C_QA_DONE) + 1;
            wS32(C_QA_DONE, qd);
            g_qa_last_frames = 0; wS32(C_QA_STAGE, QA_TITLE);
            if (rS32(C_QA_MATCHES) > 0 && qd >= rS32(C_QA_MATCHES)) {
                if (!g_qa_quit_in) g_qa_quit_in = 900;
                return;
            }
        }
        wS32(C_RR_OPEN_PENDING, 1);
    }
    const s32 w0 = nm::ref<s32>(A(C_QA_W));
    if (is_select(scr) && rS32(C_RR_MODE) == RR_SELECT && w0 > 0 && w0 < 0x1000) auto_pick(static_cast<u16>(w0));
    if (scr == SCR_MATCH_RESULTS && g_qa_last_frames > 0 && rS32(C_SCR_STABLE) > 120 &&
        rS32(C_INJECT_FRAMES) == 0 && (rU32(C_FRAME_NO) % 60u) == 0u) {
        inject_press(BTN_A);
    }
    // During the match: optional forced eliminations and CPU takeover of the player's slot.
    if (match_running() && logic_rr_live()) {
        const u16 fr = nm::match_frames();
        if (fr != 0xFFFFu) g_qa_last_frames = fr;
        wS32(C_QA_STAGE, QA_MATCH);
        qa_players_out_step();
        const s32 ctl0 = nm::ref<s32>(A(C_QA_CTL));
        const s32 rrout = rS32(C_QA_RR_OUT);
        if ((ctl0 == 0 || rrout > 0) && fr != 0xFFFFu && fr > 60u) {
            const P<s32> ctl = slot_controllers();
            const P<s32> elim = slot_elim_seconds();
            static int qa_pslot = -1;
            int s = -1;
            if (ctl0 == 0) {
                s = logic_rr_player_slot();
                if (s >= 0) qa_pslot = s; else s = qa_pslot;
                if (s >= 0) {
                    ctl[s] = 0;
                    wrestler(s).control_flags() |= nm::consts::WrestlerFlags::ControlFlags::kBit08;
                }
                if (s >= 0 && rS32(C_QA_BS)) logic_qa_bs_frame(s);
            }
            static int qa_out_wait = 0;
            if (rrout > 0 && fr >= static_cast<u32>(rS32(C_QA_RR_OUT_AFTER)) * 60u && ++qa_out_wait >= rrout * 60) {
                for (int v = 0; v < nm_slots(); v++) {
                    const nm::view::WrestlerView vw = wrestler(v);
                    if (v == s || static_cast<s32>(ctl[v]) != 0 ||
                        static_cast<s32>(elim[v]) != nm::consts::Slots::kNoSlot ||
                        !qa_bs_free(vw, 0)) continue;
                    const float z = static_cast<float>(vw.z()) < 0.0f ? -330.0f : 330.0f;
                    vw.z() = z; vw.body_z() = z;
                    vw.y() = 0.0f; vw.body_y() = 0.0f;
                    const nm::view::Vec3fView hist(vw.addr() + static_cast<u32>(nm::field::Wrestler::body_x));
                    for (int i = 1; i < 6; i++) {
                        hist[i].z() = z;
                        hist[i].y() = 0.0f;
                    }
                    vw.area_bits() = nm::consts::WrestlerFlags::AreaBits::kBit2;
                    qa_out_wait = 0;
                    g_qa_rr_outs++;
                    break;
                }
            }
        }
    }
}

// QA: forces the result of a championship (non-story) match after 15 seconds by marking one
// wrestler as beaten by the other; a bit mask chooses win or loss per match. Also presses A on
// the finished-match state.
void qa_st_force_frame() {
    static int live = 0, done = 0, ps = -1, over = 0;
    const s32 qsr = rS32(C_QA_ST_RESULT);
    if (!qsr || story_active_direct() || static_cast<u8>(static_cast<s8>(nm::menu_context())) != CONTEXT_CHAMPIONSHIP) { live = 0; return; }
    const s32 md = nm::front_end_mode();
    const u16 mf = nm::match_frames();
    if ((md != -2 && md != -9) || mf == 0xFFFFu) { live = 0; return; }
    if (!live) { live = 1; done = 0; ps = -1; }
    const P<s32> ctl = slot_controllers();
    if (ps < 0 && mf <= 30u) {
        for (int s = 0; s < nm_slots() && s < 4; s++) {
            if (static_cast<s32>(ctl[s]) == 1) { ps = s; break; }
        }
    }
    const s32 mstate = static_cast<s32>(nm::match_phase_counter());
    if (mstate == static_cast<s32>(nm::consts::MatchPhase::kPostMatch)) {
        if (++over >= 120 && over % 60 == 0 && rS32(C_INJECT_FRAMES) == 0) inject_press(BTN_A);
    } else over = 0;
    if (done || mf < 15u * 60u || mstate != static_cast<s32>(nm::consts::MatchPhase::kLive)) return;
    const int lose = (qsr >> (1 + (g_qa_st_matches & 15))) & 1;
    const int me = ps < 0 ? 0 : ps;
    int opp = -1;
    for (int s = 0; s < nm_slots() && s < 4 && opp < 0; s++) {
        if (s != me && !(nm_slots() >= 4 && (s >> 1) == (me >> 1))) opp = s;
    }
    if (opp < 0) opp = me == 0 ? 1 : 0;
    const int ls = lose ? me : opp;
    const int ws = lose ? opp : me;
    const nm::view::WrestlerView loser = wrestler(ls);
    loser.link_slot() = ws;
    loser.match_flags() = static_cast<u16>(static_cast<u16>(loser.match_flags()) | 0x0008u);
    if (lose) wU32(C_DBG_QA_ST_LOST, rU32(C_DBG_QA_ST_LOST) | (1u << (g_qa_st_matches & 31)));
    g_qa_st_matches++;
    done = 1;
}

// QA: tracks story card progress (phase 11 visits, the ending scene) and, when asked to answer
// "no", presses D-down on the phase 6 card once no text box is open.
void qa_st_card_frame() {
    static int t = 0, on11 = 0;
    if (!rS32(C_QA_ST_RESULT) || story_active_direct()) { t = 0; on11 = 0; return; }
    const int card = in_menus() && static_cast<s16>(nm::menu_screen()) == SCR_STORY_CARD;
    const u16 ph = nm::story_phase();
    if (card && ph == 11u) { if (!on11 && (g_qa_st_end & 15u) < 15u) g_qa_st_end++; on11 = 1; }
    else if (!card) on11 = 0;
    if (ph == 11u && static_cast<s32>(nm::front_end_sequence()) == 0x6D) g_qa_st_end |= 0x10u;
    if (!rS32(C_QA_ST_NO) || !card || ph != 6u) { t = 0; return; }
    if (static_cast<u32>(nm::ref<u32>(nm::addr::text_box_state)) != 0u) { g_qa_st_end |= 0x20u; return; }
    if (++t >= 120 && t % 30 == 0 && g_qa_pad_frames[0] == 0) qa_pad(BTN_DD);
}

// QA driver for story/championship play: enters play from the title, opens the wanted
// championship row or custom story, auto-picks, switches the players' slots to CPU in matches,
// presses A through pages, and quits when the run returns to the list.
void qa_story_frame() {
    static int opened = 0, left = 0, wait = 0, over = 0, page_a = 0, again = 0, lw = 0;
    qa_st_force_frame();
    qa_st_card_frame();
    const s32 qst = rS32(C_QA_STORY);
    if (!qst) return;
    if ((qst & 2) && rS32(C_QA_P2_AFTER_OP) && rU32(C_DBG_OP_DONE) && !again &&
        rS32(C_PHASE) == ATTRACT && rS32(C_BOOTED) && on_title()) {
        opened = 0; again = 1;
    }
    if (again && opened) return;
    // From the title: activate player 1 and enter play mode.
    if ((qst & 2) && rS32(C_PHASE) == ATTRACT && rS32(C_BOOTED) && on_title() && !opened) {
        const P<s32> active = nm::ptr<s32>(A(C_ACTIVE));
        const P<s32> port_player = nm::ptr<s32>(A(C_PORT_PLAYER));
        active[0] = 1; active[1] = 0;
        port_player[0] = 0; port_player[1] = 1;
        wS32(C_GAME_MODE, GM_STORY);
        wS32(C_MATCH_ARMED, 0);
        logic_set_goal(G_STORY, 0);
        set_phase(PLAY);
        if (again) opened = 1;
        return;
    }
    if (rS32(C_PHASE) != PLAY) return;
    const s16 scr = in_menus() ? static_cast<s16>(nm::menu_screen()) : static_cast<s16>(-1);
    if (opened && scr != SCR_CHAMPIONSHIP) left = 1;
    // On the championship screen: move the cursor to the wanted row and open it once stable.
    if ((qst & 2) && scr == SCR_CHAMPIONSHIP && rS32(C_GOAL) == G_NONE && !menus_loading() &&
        !rS32(C_CUSTOM_LAUNCH) && !story_active_direct()) {
        if (opened) {
            if (left && rS32(C_SCR_STABLE) > 120 && !g_qa_quit_in && !rS32(C_QA_P2_AFTER_OP)) g_qa_quit_in = 120;
        } else if (rS32(C_SCR_STABLE) > 90 && ((qst & 4) || logic_custom_row_on())) {
            menu_screen(SCR_CHAMPIONSHIP).cursor() = static_cast<s16>((qst & 4) ? rS32(C_QA_ST_ROW) : CHAMP_CUSTOM_ROW);
            if (++wait > 120) {
                opened = 1;
                if (qst & 4) inject_press(BTN_A);
                else wS32(C_CUSTOM_OPEN_PENDING, 1);
            }
        }
    }
    if ((qst & 2) && scr == SCR_CHAMPIONSHIP && rS32(C_LIST_ON) && !menus_loading()) {
        if (++lw == 150 && !(qst & 8)) wS32(C_LIST_PICK_PENDING, rS32(C_LIST_TOP));
    } else lw = 0;
    const s32 w0 = nm::ref<s32>(A(C_QA_W));
    if ((qst & 2) && is_select(scr) && (story_active_direct() || (qst & 4)) && w0 > 0 && w0 < 0x1000) {
        auto_pick(static_cast<u16>(w0));
    }
    const int ours = story_active_direct() || (qst & 4);
    // In our match: hand pad 1/2 slots to the CPU after 30 frames.
    const u16 mf = nm::match_frames();
    if ((qst & 1) && !rS32(C_QA_ST_P1) && ours && match_running() && mf != 0xFFFFu && mf > 30u) {
        const P<s32> ctl = slot_controllers();
        for (int sl = 0; sl < 4; sl++) {
            const s32 pad = ctl[sl];
            if (pad == 1 || pad == 2) {
                ctl[sl] = 0;
                wrestler(sl).control_flags() |= nm::consts::WrestlerFlags::ControlFlags::kBit08;
            }
        }
    }
    // Keep pressing A on the finished match and on idle pages to move along.
    if ((qst & 1) && ours && match_running() &&
        static_cast<s32>(nm::match_phase_counter()) == static_cast<s32>(nm::consts::MatchPhase::kPostMatch)) {
        if (++over >= 120 && over % 60 == 0 && rS32(C_INJECT_FRAMES) == 0) inject_press(BTN_A);
    } else over = 0;
    if ((qst & 1) && ours && in_menus() && !menus_loading() && scr != SCR_RULES &&
        scr != SCR_VS && !is_select(scr) && scr != SCR_CHAMPIONSHIP && scr != SCR_MATCH &&
        rS32(C_SCR_STABLE) > (scr == SCR_RESULTS ? 180 : 600)) {
        if (++page_a % 40 == 0 && rS32(C_INJECT_FRAMES) == 0) inject_press(BTN_A);
    } else page_a = 0;
    qa_op_frame();
    if (g_qa_quit_in > 0 && --g_qa_quit_in == 0) arcade_quit_native();
}

// QA script for the versus (challenge) flow: from the title to the championship list, the
// versus row, match type, arena, rules, both picks, the fight, the result pages, an optional
// second round, and back to the list before quitting.
void qa_versus_frame(void) {
    static int over = 0, quit_in = 0;
    const s32 qv = rS32(C_QA_VERSUS);
    if (!qv) return;
    wS32(C_FREE_PLAY, 1);
    if (quit_in > 0 && --quit_in == 0) arcade_quit_native();
    // Start: from the title, activate player 1 and enter play mode.
    if (g_qv_step == QV_TITLE) {
        if (rS32(C_PHASE) == ATTRACT && rS32(C_BOOTED) && on_title()) {
            const P<s32> active = nm::ptr<s32>(A(C_ACTIVE));
            const P<s32> port_player = nm::ptr<s32>(A(C_PORT_PLAYER));
            active[0] = 1; active[1] = 0;
            port_player[0] = 0; port_player[1] = 1;
            wS32(C_GAME_MODE, GM_STORY);
            wS32(C_MATCH_ARMED, 0);
            logic_set_goal(G_STORY, 0);
            set_phase(PLAY);
            g_qv_step = QV_LIST;
        }
        return;
    }
    if (rS32(C_PHASE) != PLAY || g_qa_pad_frames[0] > 0 || g_qa_pad_frames[1] > 0 || rS32(C_INJECT_FRAMES) > 0) return;
    if (g_qv_wait > 0) { g_qv_wait--; return; }
    const s16 scr = in_menus() ? static_cast<s16>(nm::menu_screen()) : static_cast<s16>(-1);
    const int still = (rS32(C_GOAL) == G_NONE && !menus_loading()) ? 1 : 0;
    const nm::view::MenuScreenView champ = menu_screen(SCR_CHAMPIONSHIP);
    switch (g_qv_step) {
    // Championship list: park on the row above versus, press down, then confirm the versus row.
    case QV_LIST:
        if (scr == SCR_CHAMPIONSHIP && still && rS32(C_SCR_STABLE) > 150) {
            champ.cursor() = CHAMP_SURV_ROW; g_qv_step = QV_DOWN; g_qv_wait = 60;
        }
        break;
    case QV_DOWN:
        qa_pad(BTN_DD); g_qv_step = QV_ROW; g_qv_wait = 90;
        break;
    case QV_ROW:
        if (g_qv_cursor_down < 0) g_qv_cursor_down = static_cast<int>(static_cast<u8>(static_cast<s16>(champ.cursor())));
        if (static_cast<u8>(static_cast<s16>(champ.cursor())) != CHAMP_VERSUS_ROW) champ.cursor() = CHAMP_VERSUS_ROW;
        qa_pad(BTN_A); g_qv_step = QV_MATCH; g_qv_wait = 60;
        break;
    // Match-type page: choose the row under test (survivor, lumberjack, ladder or the first row).
    case QV_MATCH:
        if (rS32(C_QA_SV_MENU) == 2 && scr == SCR_EXHIBITION && still && exh_rows_in() && rS32(C_SCR_STABLE) > 180 && rS32(C_SV_ROW_SHOWN)) {
            static int ak = 0;
            const nm::view::MenuScreenView rec = menu_screen(SCR_EXHIBITION);
            if (ak == 0) { rec.cursor() = static_cast<s16>(EXH_LJ_ROW); ak = 1; g_qv_wait = 60; }
            else if (ak == 1) { qa_pad(BTN_DD); ak = 2; g_qv_wait = 40; }
            else if (ak == 2) { wU32(C_DBG_SV_NAV, (rU32(C_DBG_SV_NAV) & ~0xF000u) | (static_cast<u32>(static_cast<u8>(static_cast<s16>(rec.cursor())) & 0xFu) << 12)); ak = 3; g_qv_wait = 150; }
            else { rec.cursor() = static_cast<s16>(EXH_SV_ROW); qa_pad(qa_m7_btn()); ak = 0; g_qv_step = QV_ARENA; g_qv_wait = 60; }
            break;
        }
        if ((rS32(C_QA_REG) & 16384) && scr == SCR_EXHIBITION && still && exh_rows_in() && rS32(C_SCR_STABLE) > 180 && rS32(C_LJ_ROW_SHOWN)) {
            static int lk = 0;
            const nm::view::MenuScreenView rec = menu_screen(SCR_EXHIBITION);
            if (lk == 0) { rec.cursor() = EXH_LADDER_ROW; lk = 1; g_qv_wait = 30; }
            else if (lk == 1) { qa_pad(BTN_DD); lk = 2; g_qv_wait = 40; }
            else if (lk == 2) { wU32(C_DBG_LJ_NAV, rU32(C_DBG_LJ_NAV) | (static_cast<u32>(static_cast<u8>(static_cast<s16>(rec.cursor())) & 0xFu) << 8)); lk = 3; g_qv_wait = 120; }
            else { rec.cursor() = static_cast<s16>(EXH_LJ_ROW); qa_pad(qa_m7_btn()); lk = 0; g_qv_step = QV_ARENA; g_qv_wait = 60; }
            break;
        }
        if (rS32(C_QA_M7_ROW) == 3 && scr == SCR_EXHIBITION && still && exh_rows_in() && rS32(C_SCR_STABLE) > 180 && exh_is_exhibition()) {
            menu_screen(SCR_EXHIBITION).cursor() = EXH_LADDER_ROW; qa_pad(qa_m7_btn()); g_qv_step = QV_ARENA; g_qv_wait = 60; break;
        }
        if (scr == SCR_EXHIBITION && still && exh_rows_in() && rS32(C_SCR_STABLE) > 180) {
            menu_screen(SCR_EXHIBITION).cursor() = 0; qa_pad(BTN_A); g_qv_step = QV_ARENA; g_qv_wait = 60;
        }
        break;
    // Arena page (and any sub-page) until the rules page shows.
    case QV_ARENA:
        if (scr == SCR_EXHIBITION && still && exh_rows_in() && rS32(C_SCR_STABLE) > 180 && !exh_is_exhibition()) {
            menu_screen(SCR_EXHIBITION).cursor() = 0; qa_pad(BTN_A); g_qv_wait = 60; break;
        }
        if ((scr == SCR_RULES || scr == SCR_TITLE_BELT) && still && rS32(C_SCR_STABLE) > 120) { g_qv_step = QV_RULES; break; }
        if (scr == SCR_ARENA && still && rS32(C_SCR_STABLE) > 120) {
            const int sub = arena_page_at_arenas_direct();
            qa_pad(BTN_A);
            if (sub) g_qv_step = QV_RULES;
            g_qv_wait = 60;
        }
        break;
    // Rules page: START to continue.
    case QV_RULES:
        if ((scr == SCR_RULES || (rS32(C_QA_M7_KEY) == 2 && scr == SCR_TITLE_BELT)) && still && rS32(C_SCR_STABLE) > 120) {
            qa_pad(BTN_START); g_qv_step = QV_PICK1; g_qv_wait = 60;
        }
        break;
    // First pick (skipped in round 2), with optional random-pick presses.
    case QV_PICK1:
        if (g_qv_round == 1) { g_qv_step = QV_PICK2; break; }
        if (is_select(scr) && still && rS32(C_SCR_STABLE) > 60 && rS32(C_QV_RANDOM) > 0) {
            qa_pad(BTN_CU); wS32(C_QV_RANDOM, rS32(C_QV_RANDOM) - 1); g_qv_wait = 90; break;
        }
        if (is_select(scr) && still && rS32(C_SCR_STABLE) > 60 &&
            auto_pick_c(static_cast<u16>(static_cast<s32>(nm::ref<s32>(A(C_QA_W)))),
                        rS32(C_QA_VARIANT) ? static_cast<int>(static_cast<s32>(nm::ref<s32>(A(C_QA_C)))) : -1, -1) == 1) {
            g_qv_step = QV_PICK2; g_qv_wait = 60;
        }
        break;
    // Second pick(s), the VS screen, then wait for the match.
    case QV_PICK2: {
        const P<s32> qa_w = nm::ptr<s32>(A(C_QA_W));
        const P<s32> qa_c = nm::ptr<s32>(A(C_QA_C));
        if (is_select(scr) && still && g_qv_round == 1 && (rS32(C_QA_VARIANT) & 2)) {
            static int r1_pl = 0;
            if (r1_pl < 2 && auto_pick_c(static_cast<u16>(static_cast<s32>(qa_w[r1_pl])),
                                         static_cast<int>(static_cast<s32>(qa_c[r1_pl])), r1_pl) == 1) {
                r1_pl++;
            }
        } else if (is_select(scr) && still && g_qv_round == 1) {
            static int t = 0;
            if (++t % 2) qa_pad(BTN_A); else qa_pad2(BTN_A);
            g_qv_wait = 45;
        } else if (is_select(scr) && still) {
            const int made = static_cast<int>(static_cast<s32>(nm::picks_placed()));
            const int k = (survivor_armed_direct() && made >= 1 && made <= 3) ? made : 1;
            auto_pick_c(static_cast<u16>(static_cast<s32>(qa_w[k])),
                        rS32(C_QA_VARIANT) ? static_cast<int>(static_cast<s32>(qa_c[k & 1])) : -1, -1);
        } else if (scr == SCR_VS && still && rS32(C_SCR_STABLE) > 180) {
            inject_press(BTN_A);
        } else if (match_running()) {
            g_qv_step = QV_FIGHT; over = 0;
        }
        break;
    }
    // Fight: optionally let player 2 join, then hand the slots to the CPU and press A when it ends.
    case QV_FIGHT: {
        const u16 mf = nm::match_frames();
        if (rS32(C_QA_VERSUS_P2) && g_qv_round == 0 && !static_cast<s32>(nm::ptr<s32>(A(C_ACTIVE))[1]) &&
            match_running() && mf != 0xFFFFu && mf > 600u) {
            g_qv_p2_start = 1;
        }
        if (!rS32(C_QA_SV_P1) && match_running() && mf != 0xFFFFu && mf > static_cast<u32>(qv) * 60u &&
            !(rS32(C_QA_VERSUS_P2) && g_qv_round == 0)) {
            const P<s32> ctl = slot_controllers();
            for (int sl = 0; sl < 4; sl++) {
                const s32 pad = ctl[sl];
                if (pad == 1 || pad == 2) {
                    ctl[sl] = 0;
                    wrestler(sl).control_flags() |= nm::consts::WrestlerFlags::ControlFlags::kBit08;
                }
            }
        }
        if (match_running() &&
            static_cast<s32>(nm::match_phase_counter()) == static_cast<s32>(nm::consts::MatchPhase::kPostMatch)) {
            if (++over >= 120 && over % 60 == 0) qa_pad(BTN_A);
        } else over = 0;
        if (in_menus() && scr != SCR_MATCH && !match_running()) g_qv_step = QV_AFTER;
        break;
    }
    // After the match: choose "next" on the results page, start round 2 or back out.
    case QV_AFTER:
        if ((scr == SCR_MATCH_RESULTS || scr == SCR_RESULTS) && still && rS32(C_SCR_STABLE) > 180) {
            const nm::view::MenuScreenView rec = menu_screen(scr);
            const nm::view::MenuRowView items(rec.rows());
            for (int i = 0; i < 8 && GAME_PTR(items.addr()); i++) {
                const nm::view::MenuRowDefView def(items[i].def());
                if (def_ptr(def.addr()) && static_cast<u16>(static_cast<s16>(def.action())) == ACT_RESULTS_NEXT) {
                    rec.cursor() = static_cast<s16>(i);
                }
            }
            qa_pad(BTN_A); g_qv_wait = 120;
        } else if (scr == SCR_EXHIBITION && still && rS32(C_CHALLENGE_ON) && g_qv_round == 0 && rS32(C_SCR_STABLE) > 120) {
            g_qv_round = 1; g_qv_step = QV_MATCH;
        } else if (scr == SCR_EXHIBITION && still && !rS32(C_CHALLENGE_ON) && rS32(C_SCR_STABLE) > 600) {
            qa_pad(BTN_B); g_qv_step = QV_BACK; g_qv_wait = 60;
        } else if (match_running() &&
                   static_cast<s32>(nm::match_phase_counter()) == static_cast<s32>(nm::consts::MatchPhase::kPostMatch) &&
                   rS32(C_SCR_STABLE) > 120) {
            qa_pad(BTN_A);
        }
        break;
    // Back on the championship list: wait, then schedule the quit.
    case QV_BACK:
        if (scr == SCR_CHAMPIONSHIP && still) g_qv_step = QV_LIST2;
        break;
    case QV_LIST2:
        if (scr == SCR_CHAMPIONSHIP && still && rS32(C_SCR_STABLE) > 600) { g_qv_step = QV_DONE; quit_in = 60; }
        break;
    }
}

// QA script for the regular menus: boots past the title, optionally opens the operator menu,
// then walks one of several paths (exhibition match, single play story, rumble pages, options
// reset) through match type, players, arena, rules, picks, the fight and the result pages.
void qa_regular_frame() {
    static int over = 0, quit_in = 0, f2_frames = 0;
    if (quit_in > 0 && --quit_in == 0) arcade_quit_native();
    if (g_qa_pad_frames[0] > 0 || rS32(C_INJECT_FRAMES) > 0) return;
    if (g_qr_wait > 0) { g_qr_wait--; return; }
    const s16 scr = in_menus() ? static_cast<s16>(nm::menu_screen()) : static_cast<s16>(-1);
    const int still = !menus_loading();
    const int main_page = (scr == SCR_MULTIPLAY || scr == SCR_SINGLEPLAY || scr == SCR_COMMISSIONER) ? 1 : 0;
    const s32 qreg = rS32(C_QA_REG);
    // Exit the boot intro / locker-room attract sequence immediately so CLI scenarios reach the title & menus cleanly.
    if (intro_running()) {
        nm::front_end_mode() = 1;
        return;
    }
    switch (g_qr_step) {
    // Boot and title: press START until a main page appears (or jump straight to QR_MAIN if title was skipped).
    case QR_BOOT:
        if (main_page) { g_qr_step = QR_MAIN; break; }
        if (on_title() && rS32(C_SCR_STABLE) > 120) { inject_press(BTN_START); g_qr_step = QR_TITLE; g_qr_wait = 60; }
        break;
    case QR_TITLE:
        if (main_page) g_qr_step = QR_MAIN;
        else if (on_title() && rS32(C_SCR_STABLE) > 300) { inject_press(BTN_START); g_qr_wait = 60; }
        break;
    // Main page: optionally show the operator menu for a while first.
    case QR_MAIN:
        if (!main_page || !still || rS32(C_SCR_STABLE) < 180) break;
        if (qreg & 2) {
            logic_menu_open(); wS32(C_MENU_PAGE, PG_GAME); wS32(C_MENU_SEL, 0); wS32(C_MENU_TOP, 0);
            f2_frames = 0; g_qr_step = QR_F2;
        } else g_qr_step = QR_MULTI;
        break;
    case QR_F2:
        if (!rS32(C_OP_OPEN)) { g_qr_step = QR_MULTI; break; }
        if (++f2_frames >= 300) { logic_menu_action(ACT_EXIT); g_qr_step = QR_MULTI; g_qr_wait = 120; }
        break;
    // Pick the path, then open the wanted multiplayer row (survivor/lumberjack rows get a cursor walk test).
    case QR_MULTI:
        if (native::qa_cli().scenario == "caw" || native::qa_cli().scenario == "roster_groups" || !native::qa_cli().caw_spec.empty()) { g_qr_step = QR_CAW_PAGE; break; }
        if (qreg & 1024) { g_qr_step = QR_OPT_PAGE; break; }
        if (qreg & 16) { g_qr_step = QR_SP_PAGE; break; }
        if (qreg & 256) { g_qr_step = QR_RR_PAGES; break; }
        if (!(qreg & 4)) { g_qr_step = QR_DONE; break; }
        if (rS32(C_QA_SV_MENU) == 1 && scr == SCR_MULTIPLAY && still && rS32(C_SCR_STABLE) > 60 && rS32(C_MP_SV_ROW) >= 0) {
            static int sk = 0;
            const nm::view::MenuScreenView rec = menu_screen(SCR_MULTIPLAY);
            switch (sk) {
            case 0: rec.cursor() = static_cast<s16>(rS32(C_MP_LJ_ROW)); sk = 1; g_qr_wait = 150; break;
            case 1: qa_pad(BTN_DD); sk = 2; g_qr_wait = 60; break;
            case 2: wU32(C_DBG_SV_NAV, (rU32(C_DBG_SV_NAV) & ~0xFu) | (static_cast<u8>(static_cast<s16>(rec.cursor())) & 0xFu)); sk = 3; g_qr_wait = 150; break;
            default: sk = 0; rec.cursor() = static_cast<s16>(rS32(C_MP_SV_ROW)); qa_pad(BTN_A); g_qr_step = QR_MATCHPAGE; g_qr_wait = 60; break;
            }
            break;
        }
        if ((qreg & 16384) && scr == SCR_MULTIPLAY && still && rS32(C_SCR_STABLE) > 60 && rS32(C_MP_LJ_ROW) >= 0) {
            static int mk = 0;
            const nm::view::MenuScreenView rec = menu_screen(SCR_MULTIPLAY);
            switch (mk) {
            case 0: rec.cursor() = static_cast<s16>(rS32(C_MP_LJ_ROW) - 1); mk = 1; g_qr_wait = 200; break;
            case 1: qa_pad(BTN_DD); mk = 2; g_qr_wait = 60; break;
            case 2: wU32(C_DBG_LJ_NAV, (rU32(C_DBG_LJ_NAV) & ~0xFu) | (static_cast<u8>(static_cast<s16>(rec.cursor())) & 0xFu)); mk = 3; g_qr_wait = 200; break;
            default: mk = 0; qa_pad(BTN_A); g_qr_step = QR_MATCHPAGE; g_qr_wait = 60; break;
            }
            break;
        }
        if (scr == SCR_MULTIPLAY && still && rS32(C_SCR_STABLE) > 60) {
            const std::string& sc = native::qa_cli().scenario;
            s16 mp_row = (qreg & 32768) ? 4 : 0;
            if (sc == "ppv") mp_row = 2;
            else if (sc == "kotr") mp_row = 3;
            else if (sc == "ladder") mp_row = 5;
            else if (sc == "ironman") mp_row = 6;
            menu_screen(SCR_MULTIPLAY).cursor() = mp_row;
            inject_press(BTN_A);
            g_qr_step = (sc == "ppv" || sc == "kotr") ? QR_PLAYERS : QR_MATCHPAGE;
            g_qr_wait = 60;
        } else if ((scr == SCR_SINGLEPLAY || scr == SCR_COMMISSIONER) && still && rS32(C_SCR_STABLE) > 60) {
            inject_press(BTN_L); g_qr_wait = 90;
        }
        break;
    // Match-type page: optional cursor walks and option changes, then confirm the row under test.
    case QR_MATCHPAGE:
        if ((qreg & 16384) && (rS32(C_QA_LJ_MENU) & 16) && rS32(C_QA_LJ_WALK) < 13) {
            if (!still) break;
            const s32 walk = rS32(C_QA_LJ_WALK);
            switch (walk) {
            case 0: if (scr == SCR_EXHIBITION && rS32(C_LJ_MENU) && rS32(C_SCR_STABLE) > 60) { menu_screen(SCR_EXHIBITION).cursor() = 0; wS32(C_QA_LJ_WALK, 1); g_qr_wait = 30; } break;
            case 1: case 2: case 3: case 4: qa_pad(BTN_DD); wS32(C_QA_LJ_WALK, walk + 1); g_qr_wait = 30; break;
            case 5: case 6: case 7: case 8: qa_pad(BTN_DU); wS32(C_QA_LJ_WALK, walk + 1); g_qr_wait = 30; break;
            case 9: qa_pad(BTN_B); wS32(C_QA_LJ_WALK, 10); g_qr_wait = 60; break;
            case 10: if (scr == SCR_MULTIPLAY && rS32(C_SCR_STABLE) > 60) { menu_screen(SCR_MULTIPLAY).cursor() = 0; qa_pad(BTN_A); wS32(C_QA_LJ_WALK, 11); g_qr_wait = 60; } break;
            case 11: if (scr == SCR_EXHIBITION && rS32(C_SCR_STABLE) > 90) { qa_pad(BTN_B); wS32(C_QA_LJ_WALK, 12); g_qr_wait = 60; } break;
            default: if (scr == SCR_MULTIPLAY && rS32(C_SCR_STABLE) > 60) { menu_screen(SCR_MULTIPLAY).cursor() = static_cast<s16>(rS32(C_MP_LJ_ROW)); qa_pad(BTN_A); wS32(C_QA_LJ_WALK, 13); g_qr_wait = 60; } break;
            }
            break;
        }
        if (rS32(C_QA_M7_WALK) && g_qa_m7_wk >= 10 && scr != SCR_EXHIBITION && still) {
            if (scr == SCR_PLAYERS) { g_qr_step = QR_PLAYERS; g_qa_m7_wk = 0; break; }
            if (scr == SCR_RULES || scr == SCR_TITLE_BELT) { g_qr_step = QR_RULES; g_qa_m7_wk = 0; break; }
        }
        if (rS32(C_QA_M7_WALK) && scr == SCR_EXHIBITION && still && rS32(C_SCR_STABLE) > 120 &&
            ((rS32(C_QA_SV_MENU) == 1 && rS32(C_SV_MENU)) || ((qreg & 16384) && rS32(C_LJ_MENU)))) {
            const int cur = static_cast<int>(static_cast<u8>(static_cast<s16>(menu_screen(SCR_EXHIBITION).cursor())));
            const int sv = rS32(C_QA_SV_MENU) == 1;
            const s32 sv_sz = rS32(C_QA_SV_SIZE), sv_mk = rS32(C_QA_SV_MASK), m7_row = rS32(C_QA_M7_ROW);
            if (++g_qa_m7_n > 120 && g_qa_m7_wk < 8) g_qa_m7_wk = 8;
            switch (g_qa_m7_wk) {
            case 0: g_dbg_m7_walk = static_cast<u32>(cur & 0xF); g_qa_m7_wk = 1; g_qr_wait = 30; break;
            case 1: if (cur > 0) { qa_pad(BTN_DU); g_qr_wait = 40; } else g_qa_m7_wk = sv ? 2 : 7; break;
            case 2: qa_pad(BTN_DD); g_qa_m7_wk = 3; g_qr_wait = 40; break;
            case 3: g_dbg_m7_walk |= static_cast<u32>(cur & 0xF) << 4; g_qa_m7_wk = 4; break;
            case 4: if (cur == 1 && sv_sz >= 2 && rS32(C_SV_MC) != sv_sz) { qa_pad(BTN_DR); g_qr_wait = 40; } else g_qa_m7_wk = (sv_mk & 4) ? 5 : 7; break;
            case 5: if (cur < 2) { qa_pad(BTN_DD); g_qr_wait = 40; } else if (cur == 2 && (rS32(C_SV_MP) & 1) != (sv_mk & 1)) { qa_pad(BTN_DR); g_qr_wait = 40; } else g_qa_m7_wk = 6; break;
            case 6: if (cur < 3) { qa_pad(BTN_DD); g_qr_wait = 40; } else if (((rS32(C_SV_MP) >> 1) & 1) != ((sv_mk >> 1) & 1)) { qa_pad(BTN_DR); g_qr_wait = 40; } else g_qa_m7_wk = 7; break;
            case 7: if (cur > m7_row) { qa_pad(BTN_DU); g_qr_wait = 40; } else if (cur < m7_row) { qa_pad(BTN_DD); g_qr_wait = 40; } else { g_qa_m7_wk = 8; g_qr_wait = 90; } break;
            case 8: g_dbg_m7_walk = (g_dbg_m7_walk & ~0xFFFF0F00u) | (static_cast<u32>(cur & 0xF) << 8) | (static_cast<u32>(g_qa_m7_n & 0xFF) << 16);
                    qa_pad(qa_m7_btn()); g_qa_m7_wk = 10; g_qr_wait = 120; break;
            case 10: g_dbg_m7_walk |= 1u << 24; g_qa_m7_wk = 11; break;
            case 11: if (cur > 0) { qa_pad(BTN_DU); g_qr_wait = 40; } else { qa_pad(BTN_A); g_qa_m7_wk = 12; g_qr_wait = 120; } break;
            default: break;
            }
            break;
        }
        if (rS32(C_QA_SV_MENU) == 1 && scr == SCR_EXHIBITION && still && rS32(C_SCR_STABLE) > 120 && rS32(C_SV_MENU)) {
            static int pk = 0;
            const nm::view::MenuScreenView rec = menu_screen(SCR_EXHIBITION);
            const s32 sv_sz = rS32(C_QA_SV_SIZE), sv_mk = rS32(C_QA_SV_MASK);
            switch (pk) {
            case 0: rec.cursor() = 1; pk = 1; g_qr_wait = 90; break;
            case 1: qa_pad(BTN_DR); pk = 2; g_qr_wait = 60; break;
            case 2: wU32(C_DBG_SV_NAV, (rU32(C_DBG_SV_NAV) & ~0xF0u) | (static_cast<u32>(rS32(C_SV_MC) & 0xF) << 4)); pk = 3; g_qr_wait = 60; break;
            case 3: qa_pad(BTN_DL); pk = 4; g_qr_wait = 60; break;
            case 4: wU32(C_DBG_SV_NAV, (rU32(C_DBG_SV_NAV) & ~0xF00u) | (static_cast<u32>(rS32(C_SV_MC) & 0xF) << 8)); rec.cursor() = 2; pk = 5; g_qr_wait = 60; break;
            case 5: qa_pad(BTN_DR); pk = 6; g_qr_wait = 150; break;
            case 6: qa_pad(BTN_A); pk = 7; g_qr_wait = 90; break;
            case 7: rec.cursor() = 1; pk = 8; g_qr_wait = 60; break;
            case 8: if (sv_sz >= 2 && rS32(C_SV_MC) != sv_sz) { qa_pad(BTN_DR); g_qr_wait = 40; } else { rec.cursor() = 2; pk = 9; g_qr_wait = 60; } break;
            case 9: if ((sv_mk & 4) && (rS32(C_SV_MP) & 1) != (sv_mk & 1)) { qa_pad(BTN_DR); g_qr_wait = 60; } else { rec.cursor() = 3; pk = 10; g_qr_wait = 60; } break;
            case 10: if ((sv_mk & 4) && ((rS32(C_SV_MP) >> 1) & 1) != ((sv_mk >> 1) & 1)) { qa_pad(BTN_DR); g_qr_wait = 60; } else { pk = 11; g_qr_wait = 150; } break;
            case 11: rec.cursor() = 0; pk = 12; g_qr_wait = 120; break;
            default: qa_pad(BTN_A); pk = 0; g_qr_step = QR_PLAYERS; g_qr_wait = 60; break;
            }
            break;
        }
        if ((qreg & 16384) && scr == SCR_EXHIBITION && still && rS32(C_SCR_STABLE) > 120 && rS32(C_LJ_MENU)) {
            static int lk = 0;
            const nm::view::MenuScreenView rec = menu_screen(SCR_EXHIBITION);
            switch (lk) {
            case 0: rec.cursor() = 3; lk = 1; g_qr_wait = 90; break;
            case 1: qa_pad(BTN_DR); lk = 2; g_qr_wait = 40; break;
            case 2: wU32(C_DBG_LJ_NAV, (rU32(C_DBG_LJ_NAV) & ~0x3F0u) | (static_cast<u32>(rS32(C_LJ_MC) & 0x3F) << 4)); lk = 3; g_qr_wait = 60; break;
            case 3: qa_pad(BTN_DL); lk = 4; g_qr_wait = 40; break;
            case 4: wU32(C_DBG_LJ_NAV, (rU32(C_DBG_LJ_NAV) & ~0xFC00u) | (static_cast<u32>(rS32(C_LJ_MC) & 0x3F) << 10)); rec.cursor() = 4; lk = 5; g_qr_wait = 40; break;
            case 5: qa_pad(BTN_DR); lk = 6; g_qr_wait = 150; break;
            case 6: qa_pad(BTN_A); lk = 7; g_qr_wait = 90; break;
            default: {
                const int m = rS32(C_QA_LJ_MENU) & 15;
                rec.cursor() = static_cast<s16>(m > 2 ? 0 : m);
                lk = 8; g_qr_wait = 90;
                break;
            }
            case 8: qa_pad(BTN_A); lk = 0; g_qr_step = QR_PLAYERS; g_qr_wait = 60; break;
            }
            break;
        }
        if (scr == SCR_EXHIBITION && still && rS32(C_SCR_STABLE) > 120) {
            static bool tag_opts_opened = false;
            const std::string& sc = native::qa_cli().scenario;
            s16 want_row = static_cast<s16>(rS32(C_QA_M7_ROW));
            if (sc == "hiac" || sc == "hell_in_a_cell") want_row = 5;
            const s16 cur_row = static_cast<s16>(static_cast<u8>(static_cast<s16>(menu_screen(SCR_EXHIBITION).cursor())));
            if (sc == "tag" && tag_opts_opened) {
                // Exhibition -> Tag Match opens native Tag Team options page; row 0 ("Start Match") advances to Players.
                if (cur_row > 0) { inject_press(BTN_DU); g_qr_wait = 25; }
                else {
                    inject_press(BTN_A);
                    tag_opts_opened = false;
                    g_qr_step = QR_PLAYERS;
                    g_qr_wait = 60;
                }
            } else if (cur_row < want_row) {
                // Step with real D-pad presses so Exhibition updates match_type properly.
                inject_press(BTN_DD);
                g_qr_wait = 20;
            } else if (cur_row > want_row) {
                inject_press(BTN_DU);
                g_qr_wait = 20;
            } else {
                inject_press(BTN_A);
                if (sc == "tag") {
                    tag_opts_opened = true;
                    g_qr_wait = 90;
                } else {
                    g_qr_step = QR_PLAYERS;
                    g_qr_wait = 60;
                }
            }
        } else if (scr == SCR_PLAYERS && still) {
            g_qr_step = QR_PLAYERS;
        }
        break;
    // Players page: choose the wanted player option.
    case QR_PLAYERS:
        if (scr == SCR_PLAYERS && still && rS32(C_SCR_STABLE) > 120) {
            const nm::view::MenuScreenView rec = menu_screen(SCR_PLAYERS);
            const nm::view::MenuRowView items(rec.rows());
            for (int i = 0; i < PLAYER_ROWS && GAME_PTR(items.addr()); i++) {
                if (!static_cast<u8>(items[i].flags_hi()) && static_cast<u8>(items[i].label_index()) == 1) {
                    rec.cursor() = static_cast<s16>(i);
                }
            }
            if (survivor_armed_direct() && GAME_PTR(items.addr()) && !static_cast<u8>(items[5].flags_hi())) rec.cursor() = 5;
            if (native::qa_cli().scenario == "handicap") {
                rec.cursor() = 0;  // Row 0 on Handicap Players page is 1P vs CPU & CPU (all picks on Pad 1).
            } else if ((qreg & 32768) || native::qa_cli().scenario == "triple") {
                for (int i = 0; i < PLAYER_ROWS && GAME_PTR(items.addr()); i++) {
                    if (static_cast<u8>(items[i].flags_hi())) continue;
                    const P<u8> e = nm::ptr<u8>(nm::addr::player_option_controllers_needed +
                                                6u * static_cast<u32>(static_cast<u8>(items[i].label_index())));
                    if (static_cast<u8>(e[3]) == 1 && static_cast<u8>(e[4]) == 0 && static_cast<u8>(e[2]) == 0) {
                        rec.cursor() = static_cast<s16>(i);
                        break;
                    }
                }
            }
            inject_press(BTN_A); g_qr_step = QR_ARENA; g_qr_wait = 60;
        } else if ((native::qa_cli().scenario == "kotr" || native::qa_cli().scenario == "ppv") &&
                   scr != SCR_MULTIPLAY && scr != SCR_PLAYERS && still && rS32(C_SCR_STABLE) > 90) {
            // KOTR / PPV have intermediate setup / bracket / card screens before Superstar Select or match.
            if (is_select(scr)) { g_qr_step = QR_PICK1; }
            else if (scr == SCR_ARENA) { g_qr_step = QR_ARENA; }
            else if (scr == SCR_RULES || scr == SCR_TITLE_BELT) { g_qr_step = QR_RULES; }
            else if (match_running()) { g_qr_step = QR_FIGHT; over = 0; }
            else { inject_press(BTN_A); g_qr_wait = 90; }
        }
        break;
    // Arena page: confirm through to Rules (CLI --arena / --hiac-qa applies directly and quick-starts to Select).
    case QR_ARENA: {
        static int downs = 0;
        if (scr == SCR_ARENA && still && rS32(C_SCR_STABLE) > 120) {
            const std::string& aq = native::qa_cli().arena;
            if (!aq.empty()) {
                const int32_t idx = arcade_choice_find_native(aq.c_str());
                if (idx >= 0) {
                    arena_choose_direct(idx);
                    const u8 vb = static_cast<u8>(arcade_choice_venue_native(idx));
                    nm::select_arena() = vb;
                    nm::venue() = vb;
                    nm::match_venue() = vb;
                }
                inject_press(BTN_START); g_qr_step = QR_PICK1; g_qr_wait = 60;
                break;
            }
            if (!arena_page_at_arenas_direct()) { qa_pad(BTN_A); g_qr_wait = 40; break; }
            if ((qreg & 128) && downs < 12) { qa_pad(BTN_DD); downs++; g_qr_wait = 40; break; }
            qa_pad(BTN_A); g_qr_step = QR_RULES; g_qr_wait = 60;
        } else if (scr == SCR_RULES || scr == SCR_TITLE_BELT) {
            g_qr_step = QR_RULES;
        } else if (is_select(scr)) {
            g_qr_step = QR_PICK1;
        }
        break;
    }
    // Rules page: optionally find and set the count-out rule, then START.
    case QR_RULES:
        if (rS32(C_QA_SV_RULES_CO) > 0 && scr == SCR_RULES && still && rS32(C_SCR_STABLE) > 120) {
            static int row = -1, tried = 0, was = -1, presses = 0;
            const nm::view::MenuScreenView rec = menu_screen(SCR_RULES);
            const int want = rS32(C_QA_SV_RULES_CO) - 1;
            const int now = static_cast<int>(static_cast<u8>(nm::ptr<u8>(nm::addr::rule_choices)[2]));
            if (row < 0) {
                if (was >= 0 && now != was) { row = tried - 1; was = -1; g_qr_wait = 60; }
                else if (tried < 12) { rec.cursor() = static_cast<s16>(tried); tried++; was = now; qa_pad(BTN_DR); g_qr_wait = 60; }
                else row = 99;
                wU32(C_DBG_SV_RULES_QA, static_cast<u32>(tried) | (static_cast<u32>(row & 0xFF) << 8) | (static_cast<u32>(presses) << 16));
                if (row != 99) break;
            }
            if (row != 99 && now != want && presses < 12) {
                rec.cursor() = static_cast<s16>(row); qa_pad(BTN_DR); presses++; g_qr_wait = 60;
                wU32(C_DBG_SV_RULES_QA, static_cast<u32>(tried) | (static_cast<u32>(row & 0xFF) << 8) | (static_cast<u32>(presses) << 16));
                break;
            }
            wU32(C_DBG_SV_RULES_QA, static_cast<u32>(tried) | (static_cast<u32>(row & 0xFF) << 8) |
                                    (static_cast<u32>(presses) << 16) | (static_cast<u32>(now == want) << 24));
        }
        if ((scr == SCR_RULES || scr == SCR_TITLE_BELT) && still && rS32(C_SCR_STABLE) > 120) {
            static bool cli_arena_rules_applied = false;
            const std::string& aq = native::qa_cli().arena;
            if (!aq.empty() && !cli_arena_rules_applied) {
                cli_arena_rules_applied = true;
                const int32_t idx = arcade_choice_find_native(aq.c_str());
                if (idx >= 0) {
                    arena_choose_direct(idx);
                    const u8 vb = static_cast<u8>(arcade_choice_venue_native(idx));
                    nm::select_arena() = vb;
                    nm::venue() = vb;
                    nm::match_venue() = vb;
                    fprintf(stderr, "[qa-cli] selected arena '%s' -> choice=%d venue=%d\n",
                            aq.c_str(), (int)idx, (int)vb);
                    fflush(stderr);
                } else {
                    fprintf(stderr, "[qa-cli] WARNING: arena '%s' not found; using default\n", aq.c_str());
                }
            }
            if (native::qa_cli().scenario == "hardcore") {
                // Set Count Out = Hardcore (2) for Hardcore Match QA scenario.
                nm::ptr<u8>(nm::addr::rule_choices)[2] = 2u;
            }
            inject_press(BTN_START); g_qr_wait = 90;
        }
        else if (is_select(scr)) g_qr_step = QR_PICK1;
        break;
    // First pick (optionally after a save-and-exit through the operator menu).
    case QR_PICK1: {
        static int roster_done = 0;
        if ((qreg & 4096) && !roster_done && is_select(scr) && still && rS32(C_SCR_STABLE) > 60) {
            roster_done = 1; logic_menu_open(); logic_menu_action(ACT_SAVE_EXIT); g_qr_wait = 120; break;
        }
        if (is_select(scr) && still && rS32(C_SCR_STABLE) > 60 &&
            auto_pick(static_cast<u16>(static_cast<s32>(nm::ref<s32>(A(C_QA_W))))) == 1) {
            g_qr_step = QR_PICK2; g_qr_wait = 60;
        }
        break;
    }
    // Remaining picks, the KOTR bracket / VS screen, then wait for the match.
    case QR_PICK2:
        if (is_select(scr) && still) { if (qr_pick_more()) break; }
        else if (scr == 10 && still && rS32(C_SCR_STABLE) > 90) { inject_press(BTN_A); g_qr_wait = 90; }
        else if (scr == SCR_VS && still && rS32(C_SCR_STABLE) > 180) {
            const std::string& aq = native::qa_cli().arena;
            if (!aq.empty()) {
                const int32_t idx = arcade_choice_find_native(aq.c_str());
                if (idx >= 0) {
                    arena_choose_direct(idx);
                    const u8 vb = static_cast<u8>(arcade_choice_venue_native(idx));
                    nm::select_arena() = vb;
                    nm::venue() = vb;
                    nm::match_venue() = vb;
                }
            }
            inject_press(BTN_A);
        }
        else if (match_running()) { g_qr_step = QR_FIGHT; over = 0; }
        break;
    // Fight: quit through the menu if asked, otherwise hand slots to the CPU after 20 seconds.
    case QR_FIGHT: {
        static int quit_asked = 0;
        const u16 mf = nm::match_frames();
        if ((qreg & 32) && !quit_asked && match_running() && mf != 0xFFFFu && mf > 20u * 60u) {
            quit_asked = 1; logic_menu_open(); logic_menu_action(ACT_QUIT_MATCH);
        }
        const bool cli_interactive = !native::qa_cli().scenario.empty() && !native::qa_cli().cpu_all;
        if (!cli_interactive && !(qreg & 32) && !rS32(C_QA_SV_P1) && match_running() && mf != 0xFFFFu && mf > 20u * 60u) {
            const P<s32> ctl = slot_controllers();
            for (int sl = 0; sl < 4; sl++) {
                const s32 pad = ctl[sl];
                if (pad == 1 || pad == 2) {
                    ctl[sl] = 0;
                    wrestler(sl).control_flags() |= nm::consts::WrestlerFlags::ControlFlags::kBit08;
                }
            }
        }
        if (match_running() &&
            static_cast<s32>(nm::match_phase_counter()) == static_cast<s32>(nm::consts::MatchPhase::kPostMatch)) {
            if (++over >= 120 && over % 60 == 0) inject_press(BTN_A);
        } else over = 0;
        if (in_menus() && scr != SCR_MATCH && !match_running()) g_qr_step = QR_AFTER;
        break;
    }
    // Result pages: choose "next" until back in the menus.
    case QR_AFTER:
        if ((scr == SCR_MATCH_RESULTS || scr == SCR_RESULTS) && still && rS32(C_SCR_STABLE) > 180) {
            const nm::view::MenuScreenView rec = menu_screen(scr);
            const nm::view::MenuRowView items(rec.rows());
            for (int i = 0; i < 8 && GAME_PTR(items.addr()); i++) {
                const nm::view::MenuRowDefView def(items[i].def());
                if (def_ptr(def.addr()) && static_cast<u16>(static_cast<s16>(def.action())) == ACT_RESULTS_NEXT) {
                    rec.cursor() = static_cast<s16>(i);
                }
            }
            inject_press(BTN_A); g_qr_wait = 120;
        } else if (in_menus() && scr != SCR_MATCH_RESULTS && scr != SCR_RESULTS && scr != SCR_MATCH && still && rS32(C_SCR_STABLE) > 600) {
            g_qr_step = QR_DONE;
        } else if (match_running() &&
                   static_cast<s32>(nm::match_phase_counter()) == static_cast<s32>(nm::consts::MatchPhase::kPostMatch) &&
                   rS32(C_SCR_STABLE) > 120) {
            inject_press(BTN_A);
        }
        break;
    // Done: optional reset to the title and/or scheduled quit.
    case QR_DONE: {
        static int reset_done = 0;
        if ((qreg & 64) && !reset_done && in_menus() && still && rS32(C_SCR_STABLE) > 180) {
            reset_done = 1; logic_menu_open(); logic_menu_action(ACT_RESET); g_qr_step = QR_RESET; break;
        }
        if ((qreg & 8) && !quit_in) quit_in = 600;
        break;
    }
    case QR_RESET:
        if (on_title() && rS32(C_SCR_STABLE) > ((qreg & 1024) ? 1200 : 60)) g_qr_step = QR_DONE;
        break;
    // Single-play path: open Championship (0), Survival (1), or Career Mode (2).
    case QR_SP_PAGE:
        if (scr == SCR_MULTIPLAY && still && rS32(C_SCR_STABLE) > 60) { qa_pad(BTN_DR); g_qr_wait = 90; }
        else if (scr == SCR_COMMISSIONER && still && rS32(C_SCR_STABLE) > 60) { qa_pad(BTN_DL); g_qr_wait = 90; }
        else if (scr == SCR_SINGLEPLAY && still && rS32(C_SCR_STABLE) > 60) {
            const std::string& sc = native::qa_cli().scenario;
            s16 sp_row = 0;
            if (sc == "survival") sp_row = 1;
            else if (sc == "career") sp_row = 2;
            menu_screen(SCR_SINGLEPLAY).cursor() = sp_row;
            inject_press(BTN_A);
            g_qr_step = (sc == "survival") ? QR_ARENA : (sc == "career" ? QR_CAW_WAIT : QR_SP_LIST);
            g_qr_wait = 60;
        }
        break;
    case QR_SP_LIST:
        if (scr == SCR_CHAMPIONSHIP && still && rS32(C_SCR_STABLE) > 120) {
            if (rS32(C_QA_ST_OWN)) { menu_screen(SCR_CHAMPIONSHIP).cursor() = 0; qa_pad(BTN_A); g_qr_step = QR_SP_SELECT; g_qr_wait = 90; break; }
            menu_screen(SCR_CHAMPIONSHIP).cursor() = 0; qa_pad(BTN_DU); g_qr_step = QR_SP_OPEN; g_qr_wait = 90;
        }
        break;
    case QR_SP_OPEN:
        if (scr == SCR_CHAMPIONSHIP && still) { qa_pad(BTN_A); g_qr_step = QR_SP_PICK; g_qr_wait = 150; }
        break;
    case QR_SP_PICK:
        if (scr == SCR_CHAMPIONSHIP && rS32(C_LIST_ON) && still) {
            if (qreg & 512) {
                for (int i = 0; i < list_count(); i++) {
                    const char* t = story_title_direct(i);
                    if (t && t[0] == 'R' && t[1] == 'e' && t[2] == 't' && t[3] == 'r' && t[4] == 'y') {
                        const int lt = (i / LIST_ROWS) * LIST_ROWS;
                        wS32(C_LIST_TOP, lt);
                        logic_list_rows();
                        menu_screen(SCR_CHAMPIONSHIP).cursor() = static_cast<s16>(i - lt);
                    }
                }
            }
            qa_pad(BTN_A); g_qr_step = QR_SP_SELECT; g_qr_wait = 60;
        }
        break;
    case QR_SP_SELECT:
        if (is_select(scr) && still && rS32(C_SCR_STABLE) > 60 &&
            auto_pick(static_cast<u16>(static_cast<s32>(nm::ref<s32>(A(C_QA_W))))) == 1) {
            g_qr_step = QR_SP_PAGES; g_qr_wait = 60;
        }
        break;
    case QR_SP_PAGES:
        if ((qreg & 512) || rS32(C_QA_ST_OWN)) {
            static int t2 = 0;
            if (on_title() && !story_active_direct()) { g_qr_step = QR_DONE; break; }
            if (rS32(C_QA_ST_OWN) && g_qa_st_matches > 0 && in_menus() && still && rS32(C_SCR_STABLE) > 120 &&
                (is_main_page(scr) || scr == SCR_CHAMPIONSHIP)) { g_qr_step = QR_DONE; break; }
            if (match_running() &&
                static_cast<s32>(nm::match_phase_counter()) == static_cast<s32>(nm::consts::MatchPhase::kPostMatch)) {
                if (++t2 % 60 == 0) inject_press(BTN_A);
                break;
            }
            if (rS32(C_QA_ST_OWN) && static_cast<s32>(nm::front_end_mode()) == -9 && static_cast<u16>(nm::match_frames()) != 0xFFFFu) break;
            if (!match_running() && !is_select(scr) && scr != SCR_CHAMPIONSHIP && ++t2 % 300 == 0) {
                inject_press(((t2 / 300) & 1) ? BTN_A : BTN_START);
            }
            break;
        }
        if (match_running()) { g_qr_step = QR_FIGHT; over = 0; break; }
        {
            static int t = 0;
            if (!is_select(scr) && scr != SCR_CHAMPIONSHIP && ++t % 300 == 0) {
                inject_press(((t / 300) & 1) ? BTN_A : BTN_START);
            }
        }
        break;
    // Regular rumble path runs its own script.
    case QR_RR_PAGES:
        qa_regular_rumble();
        break;
    // Options path: open the options page from the commissioner tab, then reset.
    case QR_OPT_PAGE:
        if ((scr == SCR_MULTIPLAY || scr == SCR_SINGLEPLAY) && still && rS32(C_SCR_STABLE) > 60) { qa_pad(BTN_DR); g_qr_wait = 90; }
        else if (scr == SCR_COMMISSIONER && still && rS32(C_SCR_STABLE) > 60) {
            menu_screen(SCR_COMMISSIONER).cursor() = 1; inject_press(BTN_A); g_qr_step = QR_OPT_WAIT; g_qr_wait = 60;
        }
        break;
    case QR_OPT_WAIT:
        if (scr == 18 && still && rS32(C_SCR_STABLE) > 180) {
            logic_menu_open(); logic_menu_action(ACT_RESET); g_qr_step = QR_RESET;
        }
        break;
    // CAW / SmackDown Mall or Roster Groups path: navigate to Commissioner tab -> row 0 (CAW) or row 2 (Roster Groups).
    case QR_CAW_PAGE:
        if ((scr == SCR_MULTIPLAY || scr == SCR_SINGLEPLAY) && still && rS32(C_SCR_STABLE) > 45) {
            qa_pad(BTN_DR); g_qr_wait = 60;
        } else if (scr == SCR_COMMISSIONER && still && rS32(C_SCR_STABLE) > 45) {
            menu_screen(SCR_COMMISSIONER).cursor() = (native::qa_cli().scenario == "roster_groups") ? 2 : 0;
            inject_press(BTN_A);
            g_qr_step = QR_CAW_WAIT;
            g_qr_wait = 60;
        }
        break;
    case QR_CAW_WAIT:
        // Handed off to interactive user (--caw) or native::caw_qa_sweep_frame() inside gce_run_editor_frame (--qa-caw).
        break;
    }
}

// Top-level QA frame. Skips the intro, runs timed operator-menu requests, watches an attract
// demo used as a bench match (clears the demo flags, powers up specials, presses A when over,
// counts matches and quits), and at the title seeds the demo table with the chosen wrestlers
// and makes the demo start at once.
void qa_frame() {
    qa_op_frame();
    if (rS32(C_QA_CAM_FROM) > 0) {
        const u16 mf = nm::match_frames();
        nm::ref<f32>(A(C_QA_CAM)) = (mf != 0xFFFFu && mf > static_cast<u32>(rS32(C_QA_CAM_FROM)) * 60u) ? 1.0f : 0.0f;
    }
    const s32 qa_on = rS32(C_QA_ON);
    // Intro: skip it outright in bench mode, otherwise tap START.
    if (intro_running()) {
        if (qa_on == 1 || static_cast<u32>(static_cast<s32>(nm::intro_entry_now())) != nm::addr::intro_first_flag) nm::front_end_mode() = 1;
        else if (rS32(C_INJECT_FRAMES) == 0 && (rU32(C_FRAME_NO) % 30u) == 0u) inject_press(BTN_START);
    }
    if (qa_on == 2 && rS32(C_QA_STAGE) != QA_MATCH && on_title()) nm::title_idle() = 0;
    const s32 mode = nm::front_end_mode();
    // Bench match running as an attract demo.
    if (rS32(C_QA_STAGE) == QA_MATCH) {
        if (mode == -6) {
            static const bool kCleanArenaShot = []() {
                const char* e = std::getenv("WCW_QA_CLEAN_ARENA");
                return e && e[0] && e[0] != '0';
            }();
            if (kCleanArenaShot) {
                nm::hud_panels_enabled() = 0;
                nm::time_limit() = 7;
                for (s32 s = 0; s < 4; ++s) {
                    native::skel_show(s, 0x80);
                }
                static constexpr u32 kClockBones[5] = {
                    nm::addr::hud_extra_bones,
                    nm::addr::match_clock_glyph_1,
                    nm::addr::match_clock_glyph_2,
                    nm::addr::match_clock_glyph_3,
                    nm::addr::match_clock_glyph_4,
                };
                for (u32 cb : kClockBones) {
                    const u32 dobj = static_cast<P<void>>(nm::view::BoneView(cb).draw_object()).a;
                    if (dobj) nm::ref<s32>(dobj) |= static_cast<s32>(nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
                }
                static const int kWeapBatch = []() {
                    const char* e = std::getenv("WCW_QA_WEAPON_BATCH");
                    return (e && e[0]) ? std::atoi(e) : -1;
                }();
                if (kWeapBatch >= 0) {
                    static bool s_spawned = false;
                    std::vector<int32_t> custom_ids;
                    const auto& all_w = native::weapons_entries_mut();
                    for (size_t i = 0; i < all_w.size(); ++i) {
                        if (all_w[i] && all_w[i]->custom_model && all_w[i]->source != "nomercy_alt" && all_w[i]->rdram_pool != 0u) {
                            custom_ids.push_back(static_cast<int32_t>(i));
                        }
                    }
                    const int start = kWeapBatch * 6;
                    const f32 spin = static_cast<f32>(nm::match_frames() == 0xFFFFu ? 0u : nm::match_frames()) * 1.5f;
                    for (int slot = 0; slot < 6; ++slot) {
                        const u32 bone = nm::addr::match_object_bones + static_cast<u32>(slot) * 0xDCu;
                        const u32 dobj = static_cast<P<void>>(nm::view::BoneView(bone).draw_object()).a;
                        const int idx = start + slot;
                        if (idx >= static_cast<int>(custom_ids.size())) {
                            if (dobj) nm::ref<s32>(dobj) |= 0x80;
                            continue;
                        }
                        const int32_t eidx = custom_ids[static_cast<size_t>(idx)];
                        const native::WeaponEntry* we = all_w[static_cast<size_t>(eidx)];
                        if (!s_spawned) {
                            native::weapons_set_slot(slot, eidx);
                            native::weapons_on_set_model(slot, we->base_kind, bone);
                            if (dobj) nm::ref<s32>(dobj) &= ~0x80;
                            std::fprintf(stderr, "[qa_weapons] batch=%d slot=%d id=%s (%s)\n",
                                         kWeapBatch, slot, we->id.c_str(), we->name.c_str());
                        }
                        const f32 rad_y = (25.0f + spin) * 0.0174532925f;
                        const f32 rad_x = -65.0f * 0.0174532925f;
                        const f32 cy = std::cos(rad_y), sy = std::sin(rad_y);
                        const f32 cx = std::cos(rad_x), sx = std::sin(rad_x);
                        f32 m[4][4] = {
                            {  cy,       0.0f, -sy,      0.0f },
                            {  sy * sx,  cx,    cy * sx, 0.0f },
                            {  sy * cx, -sx,    cy * cx, 0.0f },
                            {  -150.0f + static_cast<f32>(slot) * 60.0f, 138.0f, 0.0f, 1.0f },
                        };
                        const u32 mat = bone + 0x1Cu;
                        native::math_mtx_write_f(mat, m);
                        native::gameplay_scene_world_matrices(static_cast<s32>(bone));
                    }
                    s_spawned = true;
                }
            }
            const u32 f = static_cast<u32>(static_cast<s32>(nm::match_flags()));
            if (f & NM_FLAG_DEMO) nm::match_flags() = static_cast<s32>(f & ~NM_FLAG_DEMO);
            if (!kCleanArenaShot && static_cast<s8>(nm::time_limit()) == 7) nm::time_limit() = 0;
            const u16 fr = nm::match_frames();
            if (fr != 0xFFFFu) g_qa_last_frames = fr;
            const s32 qsp = rS32(C_QA_SPECIAL);
            if (fr != 0xFFFFu && fr >= 10u && (!g_qa_special_done || ((qsp & 4) && fr % 300u == 0u))) {
                for (int s = 0; s < 2; s++) if (qsp & (1 << s)) logic_full_power(s);
                g_qa_special_done = 1;
            }
            if (static_cast<s32>(nm::match_phase_counter()) == static_cast<s32>(nm::consts::MatchPhase::kPostMatch)) {
                if (++g_qa_over_frames >= 60 * rS32(C_QA_OVER_WAIT) && g_qa_over_frames >= 120 &&
                    g_qa_over_frames % 60 == 0 && rS32(C_INJECT_FRAMES) == 0) {
                    inject_press(BTN_A);
                }
            } else g_qa_over_frames = 0;
        } else if (on_title() && g_qa_last_frames > 0) {
            const s32 qd = rS32(C_QA_DONE) + 1;
            wS32(C_QA_DONE, qd);
            g_qa_last_frames = 0; wS32(C_QA_STAGE, QA_TITLE);
            if (rS32(C_QA_MATCHES) > 0 && qd >= rS32(C_QA_MATCHES)) g_qa_quit_in = 60;
        }
    }
    if (g_qa_quit_in > 0 && --g_qa_quit_in == 0) arcade_quit_native();
    if (qa_on != 1) return;
    // At the title in bench mode: choose the men once, write them into the demo records and
    // shorten the idle wait.
    if (rS32(C_QA_STAGE) != QA_MATCH && on_title()) {
        const int dset = rS32(C_QA_DEMO_SET);
        const int men = (dset >= 0 && dset < 9) ? kQaSetMen[dset] : 2;
        if (rS32(C_QA_STAGE) == QA_TITLE) {
            const P<s32> qa_w = nm::ptr<s32>(A(C_QA_W));
            for (int k = 0; k < 4; k++) {
                u16 id = 0u;
                const s32 wk = qa_w[k];
                if (k < men) {
                    for (int tries = 0; tries < 50; tries++) {
                        id = qa_pick(k, 0u);
                        int dup = 0;
                        for (int j = 0; j < k; j++) if (g_qa_men[j] == id) dup = 1;
                        if (!dup || (wk > 0 && wk < 0x1000)) break;
                    }
                }
                g_qa_men[k] = id;
            }
            g_qa_a = g_qa_men[0]; g_qa_b = g_qa_men[1];
            wS32(C_QA_STAGE, QA_DEMO);
        }
        const P<s32> qa_c = nm::ptr<s32>(A(C_QA_C));
        for (int r = kQaSetFirst[dset]; r < kQaSetEnd[dset]; r++) {
            const P<u16> rec = nm::ptr<u16>(nm::addr::demo_match_records + 10u * static_cast<u32>(r));
            for (int k = 0; k < 4; k++) {
                const s32 ck = qa_c[k];
                rec[k] = k < men ? static_cast<u16>(g_qa_men[k] | (ck << 12)) : 0u;
            }
        }
        nm::attract_counter() = static_cast<u8>(dset * 2);
        const s32 idle = nm::title_idle();
        if (idle >= 0 && idle < static_cast<s32>(NM_TITLE_IDLE_LIMIT) - 2) {
            nm::title_idle() = static_cast<s32>(NM_TITLE_IDLE_LIMIT) - 2;
        }
    }
}

}  // namespace logic_core_detail
}  // namespace native
