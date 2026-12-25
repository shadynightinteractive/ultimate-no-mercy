// native_teams.cpp -- native team / Survivor Series overrides migrated from mod/src/teams.c:
//   1. teams_slots_in_play_mask (func_800EE594): leaves eliminated team slots out of camera framing.
//   2. teams_rope_rebound       (func_8010F624): spares own waiting teammates on the apron (>3/side).
//   3. teams_dive_over_ropes    (func_8013BB78): spares own waiting teammates on the apron (>3/side).
//   4. teams_outside_dive       (func_8013B0B4): spares own waiting teammates on the apron (>3/side).
//   5. teams_tagged_in          (func_8013874C): preserves active hold/move pairs during tag handover.
//
// All five override plain converted functions in lifted.cpp (tools/lift/native_overrides.json),
// delegating straight to game::orig::* and eliminating 8 RECOMP_HOOK entries from hooks_recomp.c.
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include "librecomp/helpers.hpp"
#include "native_direct_call.h"
#include "nm_globals.h"
#include "nm_constants.h"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "nm_views.h"
#include "nm_fields.h"
#include "native_slots.h"
#include "native_belts.h"
#include "native_roster.h"
#include "../arcade_hd_overlay.h"
#include "../arcade_pack_logos.h"

extern void arcade_removal_text_native(const char* text);

namespace {

constexpr int MAX_SLOTS  = nm::consts::Slots::kMaxWideSlots;
constexpr u32 RDRAM_MIN  = nm::consts::Memory::kRdramMin;
constexpr u32 RDRAM_MAX  = nm::consts::Memory::kReadableEnd;  // 512 MB extended KSEG0 (arcade.h GAME_RAM_TOP)
constexpr u32 REC_BASE   = nm::addr::wrestler_records;  // SIXA_80159990
static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler);
constexpr u8  MS_LEGAL      = 0u;
constexpr u8  MS_WAITING    = 1u;
constexpr u8  MS_ELIMINATED = 2u;
constexpr u8  T_EXIT_RING   = 1u;
constexpr u32 T_SECOND      = 30u;

std::atomic<int> g_focus_nearest_4{0};

struct TeamsShare {
    u32 live_addr;
    u32 per_side_addr;
    u32 slots_addr;
    u32 team_arr_addr;
    u32 dbg_rb_calls_addr;
    u32 dbg_rb_spared_addr;
    u32 dbg_ho_steps_addr;
    u32 dbg_ho_kept_addr;
    u32 elim_addr;
    u32 over_addr;
    u32 winner_addr;
    u32 co_final_addr;
    u32 last_out_addr;
    u32 legal_addr;
    u32 left_addr;
    u32 state_addr;
    u32 since_addr;
    u32 exit_addr;
    u32 leg_addr;
    u32 exit_t_addr;
    u32 steps_addr;
    u32 q_elims_addr;
    u32 q_elim_mask_addr;
    u32 q_next_legal_addr;
    u32 q_legal_seen_addr;
    u32 q_picks_addr;
    u32 q_takeovers_addr;
    u32 q_player_slot_addr;
    u32 q_player_acts_addr;
    u32 q_player_steps_addr;
    u32 sv_sole_addr;
    u32 sv_result_addr;
    u32 sv_caption_text_addr;
    u32 sv_sole_name_addr;
    u32 dbg_rt_calls_addr;
    u32 dbg_tl_calls_addr;
    u32 dbg_tl_dropped_addr;
    u32 dbg_tl_partner_addr;
    u32 sv_panel_args_fn;
};

// Maps a roster portrait index p to its compressed texture file ID across stock and extended portrait banks.
inline u16 photo_tex_file(u32 p) {
    if (p < 100u) return static_cast<u16>(0x45B3u + p);
    if (static_cast<u32>(p + 0x45B3u) < 0x45B3u + 128u) return static_cast<u16>(0x4C03u + (p - 100u));
    return static_cast<u16>(0x7C00u + (p - 128u));
}

std::atomic<u32> g_elim_mask{0};
TeamsShare g_share{};
std::atomic<bool> g_shared{false};

// Returns true if address a falls within the extended KSEG0 N64 RDRAM address range.
inline bool is_rdram_ptr(u32 a) { return a >= RDRAM_MIN && a < RDRAM_MAX; }
// Returns a typed view of wrestler slot s in the six-man wrestler record array.
inline nm::view::WrestlerView wrestler_of(int s) { return nm::view::WrestlerView(REC_BASE)[s]; }
// Returns true if wrestler slot s is occupied by an active superstar (superstar ID != -1).
inline bool is_present(int s) { return static_cast<s16>(wrestler_of(s).superstar_s()) != -1; }

// Increments a 32-bit diagnostic counter in shared RDRAM at addr if the pointer is valid.
inline void inc_counter(u32 addr) {
    if (is_rdram_ptr(addr)) {
        nm::ref<u32>(addr) += 1u;
    }
}

// Computes the horizontal XZ Euclidean distance between wrestler slots a and b.
inline f32 dist_xz(int a, int b) {
    const auto wa = wrestler_of(a);
    const auto wb = wrestler_of(b);
    const f32 dx = wa.x() - wb.x();
    const f32 dz = wa.z() - wb.z();
    return std::sqrt(dx * dx + dz * dz);
}

// Temporarily marks same-team apron partners busy before rope rebounds or dives in >3-per-side team matches.
// Prevents knock_men_off_apron from sweeping waiting teammates off the apron and returns a bitmask of marked slots.
u32 rebound_pre(u32 step) {
    if (!g_shared.load(std::memory_order_acquire)) return 0u;
    inc_counter(g_share.dbg_rb_calls_addr);

    const s32 live = nm::ref<s32>(g_share.live_addr);
    const s32 per_side = nm::ref<s32>(g_share.per_side_addr);
    if (!live || per_side <= 3) return 0u;
    if (!is_rdram_ptr(step)) return 0u;

    const nm::view::WrestlerView me(nm::view::StepContextView(step).his_record());
    if (!is_rdram_ptr(me.addr())) return 0u;

    const s32 slots = nm::ref<s32>(g_share.slots_addr);
    const int limit = (slots > 0 && slots <= MAX_SLOTS) ? slots : 0;
    const int s = static_cast<s16>(me.slot());
    if (s < 0 || s >= limit) return 0u;

    const u8 my_team = nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(s));
    if (my_team == 0xFFu) return 0u;

    u32 marked = 0u;
    for (int o = 0; o < limit; o++) {
        if (o == s || nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(o)) != my_team || !is_present(o)) continue;
        const auto w = wrestler_of(o);
        if ((w.area_bits() & 3u) != 2u || (w.flags_80() & 1u) != 0u) continue;
        w.flags_80() |= 1u;
        marked |= (1u << static_cast<u32>(o));
        if (me.state() == static_cast<s32>(nm::consts::WrestlerStateId::kRopeRebound) && dist_xz(s, o) <= 66.0f) {
            inc_counter(g_share.dbg_rb_spared_addr);
        }
    }
    return marked;
}

// Clears the temporary busy flag on all apron teammates previously marked by rebound_pre.
void rebound_post(u32 marked) {
    if (!marked) return;
    for (int o = 0; o < MAX_SLOTS; o++) {
        if ((marked & (1u << static_cast<u32>(o))) != 0u) {
            wrestler_of(o).flags_80() &= static_cast<u16>(~1u);
        }
    }
}

// Returns true if wrestler slot s is currently CPU-controlled (role bit 0x08 set).
inline bool is_cpu(int s) { return (wrestler_of(s).control_flags() & 8u) != 0u; }
// Returns true if wrestler slot s is currently positioned on the ring apron (area == 2).
inline bool on_apron(int s) { return (wrestler_of(s).area_bits() & 7u) == 2u; }
// Updates wrestler slot s's tag-partner link field in RDRAM to slot p when it differs.
inline void set_partner(int s, int p) {
    const auto w = wrestler_of(s);
    if (w.partner_slot_c() != p) w.partner_slot_c() = p;
}

// Selects the next waiting teammate on team t to link or promote as legal, preferring apron partners.
// Picks the nearest waiting partner for a human-controlled legal wrestler, or the longest-waiting partner for a CPU.
int pick_next_native(int t) {
    const s32 L = nm::ref<s32>(g_share.legal_addr + 4u * static_cast<u32>(t));
    const s32 slots = nm::ref<s32>(g_share.slots_addr);
    const int limit = (slots > 0 && slots <= MAX_SLOTS) ? slots : 0;
    int best = -1, near_best = -1;
    u32 since = 0xFFFFFFFFu;
    f32 nd = 1e9f;
    for (int pass = 0; pass < 2 && best < 0; pass++) {
        for (int s = 0; s < limit; s++) {
            if (static_cast<int>(static_cast<u8>(nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(s)))) != t ||
                nm::ref<u8>(g_share.state_addr + static_cast<u32>(s)) != MS_WAITING ||
                !is_present(s)) {
                continue;
            }
            if (pass == 0 && !on_apron(s)) continue;
            const u32 st = nm::ref<u32>(g_share.since_addr + 4u * static_cast<u32>(s));
            if (st < since) { since = st; best = s; }
            const f32 d = (L >= 0) ? dist_xz(L, s) : 0.0f;
            if (d < nd) { nd = d; near_best = s; }
        }
    }
    if (L >= 0 && !is_cpu(L) && near_best >= 0) return near_best;
    return best;
}

// Rewires tag-partner links on team t so the legal wrestler pairs with the next waiting partner and others self-link.
void relink_native(int t) {
    const s32 L = nm::ref<s32>(g_share.legal_addr + 4u * static_cast<u32>(t));
    const int p = (L >= 0) ? pick_next_native(t) : -1;
    const s32 slots = nm::ref<s32>(g_share.slots_addr);
    const int limit = (slots > 0 && slots <= MAX_SLOTS) ? slots : 0;
    for (int s = 0; s < limit; s++) {
        if (static_cast<int>(static_cast<u8>(nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(s)))) != t ||
            !is_present(s) || s == L) {
            continue;
        }
        if (nm::ref<u8>(g_share.state_addr + static_cast<u32>(s)) == MS_ELIMINATED || s != p) {
            set_partner(s, s);
        } else {
            set_partner(s, L);
        }
    }
    if (L < 0) return;
    if (p >= 0 && wrestler_of(L).partner_slot_c() != p) {
        inc_counter(g_share.q_picks_addr);
    }
    set_partner(L, p >= 0 ? p : L);
}

// Aims an active, non-eliminated CPU wrestler in slot s toward the opposing team's current legal wrestler when idle.
void aim_native(int s) {
    if (s < 0 || !is_cpu(s) || nm::ref<u8>(g_share.state_addr + static_cast<u32>(s)) == MS_ELIMINATED) return;
    const int ot = static_cast<int>(static_cast<u8>(nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(s)))) ^ 1;
    const s32 o = nm::ref<s32>(g_share.legal_addr + 4u * static_cast<u32>(ot));
    const auto w = wrestler_of(s);
    if (o >= 0 && w.target_slot() != o) {
        const s32 st = w.state();
        if (st <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) w.target_slot() = o;
    }
}

// Refreshes target lock-on for every active CPU wrestler in the team match to face the opposing legal wrestler.
void aim_all_native() {
    const s32 slots = nm::ref<s32>(g_share.slots_addr);
    const int limit = (slots > 0 && slots <= MAX_SLOTS) ? slots : 0;
    for (int s = 0; s < limit; s++) {
        if (nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(s)) != 0xFFu && is_present(s)) {
            aim_native(s);
        }
    }
}

// Promotes wrestler slot s to be team t's legal competitor, resetting legal timers, tag stamina, and role flags.
void make_legal_native(int t, int s) {
    const auto w = wrestler_of(s);
    nm::ref<s32>(g_share.legal_addr + 4u * static_cast<u32>(t)) = s;
    nm::ref<u8>(g_share.state_addr + static_cast<u32>(s)) = MS_LEGAL;
    w.control_flags() |= nm::consts::WrestlerFlags::ControlFlags::kInPlay;
    w.legal_time() = 0;
    w.tag_stamina() = static_cast<s16>(w.stamina());
    nm::ref<u32>(g_share.q_legal_seen_addr) |= (1u << static_cast<u32>(s));
}

// Transfers the player's controller assignment from eliminated slot s to team t's next surviving CPU teammate.
void take_over_native(int t, int s) {
    s32 n = nm::ref<s32>(g_share.legal_addr + 4u * static_cast<u32>(t));
    const s32 slots = nm::ref<s32>(g_share.slots_addr);
    const int limit = (slots > 0 && slots <= MAX_SLOTS) ? slots : 0;
    if (n < 0 || n == s) {
        for (int k = 0; k < limit; k++) {
            if (static_cast<int>(static_cast<u8>(nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(k)))) == t &&
                nm::ref<u8>(g_share.state_addr + static_cast<u32>(k)) != MS_ELIMINATED &&
                is_present(k)) {
                n = k;
                break;
            }
        }
    }
    if (n < 0 || !is_cpu(n)) return;
    aim_native(n);
    const s32 ctrl = nm::ptr<s32>(nm::addr::slot_controllers_in_match)[s];
    const s32 pad = nm::ptr<s32>(nm::addr::match_slot_controllers)[s];
    nm::ptr<s32>(nm::addr::slot_controllers_in_match)[n] = ctrl;
    nm::ptr<s32>(nm::addr::match_slot_controllers)[n] = pad;
    wrestler_of(n).control_flags() &= static_cast<u8>(~8u);
    wrestler_of(s).control_flags() |= 8u;
    inc_counter(g_share.q_takeovers_addr);
    nm::ref<u8>(g_share.q_player_slot_addr) = static_cast<u8>(n);
    nm::ref<u32>(g_share.q_player_acts_addr) = 0u;
    nm::ref<u32>(g_share.q_player_steps_addr) = 0u;
    char msg[160];
    std::snprintf(msg, sizeof msg,
                  "teams: TAKE-OVER: the player's slot %d out -> he plays slot %d (controller %d)",
                  s, n, static_cast<int>(ctrl));
    arcade_removal_text_native(msg);
}

// Checks whether the winning Survivor Series team has exactly one surviving wrestler and formats the Sole Survivor caption.
void note_sole_survivor_native() {
    nm::ref<u32>(g_share.sv_sole_addr) = 0u;
    nm::ref<u32>(g_share.sv_result_addr) = 1u;
    const int wt = static_cast<int>(static_cast<s32>(nm::ref<s32>(g_share.winner_addr))) - 1;
    if (wt < 0) return;
    const s32 slots = nm::ref<s32>(g_share.slots_addr);
    const int limit = (slots > 0 && slots <= MAX_SLOTS) ? slots : 0;
    int n = 0, who = -1;
    for (int s = 0; s < limit; s++) {
        if (static_cast<int>(static_cast<u8>(nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(s)))) == wt &&
            nm::ref<u8>(g_share.state_addr + static_cast<u32>(s)) != MS_ELIMINATED &&
            is_present(s)) {
            n++;
            who = s;
        }
    }
    if (n != 1) return;
    const char* head = "Survivor Series: Sole Survivor ";
    char cap[64]{};
    int k = 0;
    while (head[k] && k < 40) {
        cap[k] = head[k];
        nm::ref<u8>(g_share.sv_caption_text_addr + static_cast<u32>(k)) = static_cast<u8>(head[k]);
        k++;
    }
    const u32 name = nm::addr::entrant_match_records + 0x114u * static_cast<u32>(who) + 0xDCu;
    int nk = 0;
    for (int i = 0; i < 20 && k < 62; i++) {
        const char c = static_cast<char>(static_cast<u8>(nm::ref<u8>(name + static_cast<u32>(i))));
        if (!c) break;
        cap[k] = c;
        nm::ref<u8>(g_share.sv_caption_text_addr + static_cast<u32>(k)) = static_cast<u8>(c);
        k++;
        if (nk < 22) {
            nm::ref<u8>(g_share.sv_sole_name_addr + static_cast<u32>(nk)) = static_cast<u8>(c);
            nk++;
        }
    }
    cap[k] = 0;
    nm::ref<u8>(g_share.sv_caption_text_addr + static_cast<u32>(k)) = 0u;
    nm::ref<u8>(g_share.sv_sole_name_addr + static_cast<u32>(nk)) = 0u;
    nm::ref<u32>(g_share.sv_sole_addr) = 1u;
    char msg[160];
    std::snprintf(msg, sizeof msg, "teams: the sole survivor: slot %d -- %s", who, cap);
    arcade_removal_text_native(msg);
}

// Eliminates wrestler slot s in a Survivor Series / elimination team match, updating remaining counts and exit state.
// Ends the match if a team is wiped out, or promotes the next legal wrestler, transfers player control, and relinks partners.
void eliminate_native(int s, const char* how) {
    if (!g_shared.load(std::memory_order_acquire) || s < 0 || s >= MAX_SLOTS) return;
    const u8 t_u8 = nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(s));
    if (t_u8 == 0xFFu || nm::ref<u8>(g_share.state_addr + static_cast<u32>(s)) == MS_ELIMINATED) return;
    const int t = static_cast<int>(t_u8);
    const bool was_legal = (nm::ref<u8>(g_share.state_addr + static_cast<u32>(s)) == MS_LEGAL);
    const bool was_player = !is_cpu(s);
    nm::ref<u8>(g_share.state_addr + static_cast<u32>(s)) = MS_ELIMINATED;
    nm::ref<u8>(g_share.exit_addr + static_cast<u32>(s)) = T_EXIT_RING;
    nm::ref<u16>(g_share.exit_t_addr + 2u * static_cast<u32>(s)) = 0u;
    nm::ref<u8>(g_share.leg_addr + static_cast<u32>(s)) = 0u;

    const s32 new_left = nm::ref<s32>(g_share.left_addr + 4u * static_cast<u32>(t)) - 1;
    nm::ref<s32>(g_share.left_addr + 4u * static_cast<u32>(t)) = new_left;
    inc_counter(g_share.q_elims_addr);
    const u32 mask = nm::ref<u32>(g_share.q_elim_mask_addr) | (1u << static_cast<u32>(s));
    nm::ref<u32>(g_share.q_elim_mask_addr) = mask;
    g_elim_mask.store(mask, std::memory_order_relaxed);
    nm::ref<s32>(g_share.last_out_addr) = s;
    wrestler_of(s).control_flags() &= static_cast<u8>(~nm::consts::WrestlerFlags::ControlFlags::kInPlay);

    const s32 secs = static_cast<s32>(nm::ref<u32>(g_share.steps_addr) / T_SECOND);
    const s32 left0 = nm::ref<s32>(g_share.left_addr);
    const s32 left1 = nm::ref<s32>(g_share.left_addr + 4u);
    char msg[180];
    std::snprintf(msg, sizeof msg,
                  "teams: ELIMINATED slot %d (team %d, %s) at %d s; left %d - %d",
                  s, t, how, secs, left0, left1);
    arcade_removal_text_native(msg);

    if (new_left <= 0) {
        const int ot = t ^ 1;
        nm::ref<u32>(g_share.over_addr) = 1u;
        nm::ref<s32>(g_share.winner_addr) = ot + 1;
        nm::ref<s32>(g_share.legal_addr + 4u * static_cast<u32>(t)) = -1;
        std::snprintf(msg, sizeof msg, "teams: the match is over: team %d wins", ot);
        arcade_removal_text_native(msg);
        note_sole_survivor_native();
        return;
    }
    if (was_legal || nm::ref<s32>(g_share.legal_addr + 4u * static_cast<u32>(t)) == s) {
        nm::ref<s32>(g_share.legal_addr + 4u * static_cast<u32>(t)) = -1;
        const int n = pick_next_native(t);
        if (n >= 0) {
            make_legal_native(t, n);
            inc_counter(g_share.q_next_legal_addr);
            std::snprintf(msg, sizeof msg, "teams: next legal man: slot %d", n);
            arcade_removal_text_native(msg);
        }
    }
    if (was_player) take_over_native(t, s);
    relink_native(t);
    relink_native(t ^ 1);
    aim_all_native();
}

// Mod export (recomp_arcade_teams_elim_mask): updates the cached bitmask of eliminated slots for camera framing.
void teams_elim_mask_export(uint8_t* rdram, recomp_context* ctx) {
    g_elim_mask.store(static_cast<u32>(_arg<0, uint32_t>(rdram, ctx)), std::memory_order_relaxed);
}

// Mod export (recomp_arcade_teams_eliminate): eliminates a wrestler slot by fall, count-out, or removal from the match.
void teams_eliminate_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 s = _arg<0, int32_t>(rdram, ctx);
    const u32 how_kind = _arg<1, uint32_t>(rdram, ctx);
    const char* how = (how_kind == 1u) ? "count-out" : (how_kind == 2u) ? "out of the match" : "a fall";
    eliminate_native(s, how);
}

// Mod export (recomp_arcade_teams_share): binds shared RDRAM addresses for team state, Survivor Series status, and QA counters.
void teams_bind_impl(const u32* table) {
    g_share.live_addr            = table[0];
    g_share.per_side_addr        = table[1];
    g_share.slots_addr           = table[2];
    g_share.team_arr_addr        = table[3];
    g_share.dbg_rb_calls_addr    = table[4];
    g_share.dbg_rb_spared_addr   = table[5];
    g_share.dbg_ho_steps_addr    = table[6];
    g_share.dbg_ho_kept_addr     = table[7];
    g_share.elim_addr            = table[8];
    g_share.over_addr            = table[9];
    g_share.winner_addr          = table[10];
    g_share.co_final_addr        = table[11];
    g_share.last_out_addr        = table[12];
    g_share.legal_addr           = table[13];
    g_share.left_addr            = table[14];
    g_share.state_addr           = table[15];
    g_share.since_addr           = table[16];
    g_share.exit_addr            = table[17];
    g_share.leg_addr             = table[18];
    g_share.exit_t_addr          = table[19];
    g_share.steps_addr           = table[20];
    g_share.q_elims_addr         = table[21];
    g_share.q_elim_mask_addr     = table[22];
    g_share.q_next_legal_addr    = table[23];
    g_share.q_legal_seen_addr    = table[24];
    g_share.q_picks_addr         = table[25];
    g_share.q_takeovers_addr     = table[26];
    g_share.q_player_slot_addr   = table[27];
    g_share.q_player_acts_addr   = table[28];
    g_share.q_player_steps_addr  = table[29];
    g_share.sv_sole_addr         = table[30];
    g_share.sv_result_addr       = table[31];
    g_share.sv_caption_text_addr = table[32];
    g_share.sv_sole_name_addr    = table[33];
    g_share.dbg_rt_calls_addr    = table[34];
    g_share.dbg_tl_calls_addr    = table[35];
    g_share.dbg_tl_dropped_addr  = table[36];
    g_share.dbg_tl_partner_addr  = table[37];
    g_share.sv_panel_args_fn     = table[38];
    g_shared.store(true, std::memory_order_release);
}

}  // namespace

// Direct C++ elimination callback invoked when a wrestler is pinned, submitted, or counted out in an elimination team match.
// Returns -1 if elimination teams are inactive, 1 if the match is now over, or 0 if play continues.
s32 native_teams_on_elim(s32 slot) {
    const u32 mf = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    if ((mf & nm::consts::MatchFlags::kTeamLow) == 0u || (mf & nm::consts::MatchFlags::kEntrantRotation) != 0u) return -1;
    if (!g_shared.load(std::memory_order_acquire)) return -1;
    if (nm::ref<u32>(g_share.live_addr) == 0u || nm::ref<u32>(g_share.elim_addr) == 0u) return -1;
    const s32 slots = nm::ref<s32>(g_share.slots_addr);
    if (slot < 0 || slot >= slots || slot >= MAX_SLOTS) return -1;
    if (nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(slot)) == 0xFFu) return -1;
    if (nm::ref<u32>(g_share.over_addr) != 0u) return 1;
    const s32 co_final = nm::ref<s32>(g_share.co_final_addr);
    eliminate_native(slot, (slot == co_final) ? "count-out" : "a fall");
    return (nm::ref<u32>(g_share.over_addr) != 0u) ? 1 : 0;
}

// Updates the atomic bitmask of eliminated team slots excluded from match camera framing.
void native_teams_set_elim_mask(u32 mask) {
    g_elim_mask.store(mask, std::memory_order_relaxed);
}

// Direct C++ entry point to eliminate a team-match wrestler slot with a coded elimination reason (fall, count-out, or exit).
void native_teams_eliminate_direct(s32 slot, u32 how) {
    const char* how_str = (how == 1u) ? "count-out" : (how == 2u) ? "out of the match" : "a fall";
    eliminate_native(slot, how_str);
}

// Registers the team-match base exports (elimination mask, shared-state handoff, and elimination trigger) with the overlay runtime.
void arcade_teams_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_teams_elim_mask", teams_elim_mask_export);
    recomp::overlays::register_base_export("recomp_arcade_teams_eliminate", teams_eliminate_export);
}

namespace native {

void bind_teams_share(const unsigned int* ptrs) {
    teams_bind_impl(ptrs);
}

// Native override for slots_in_play_mask (func_800EE594): omits eliminated team-match slots from the camera framing bitmask.
s32 teams_slots_in_play_mask(void) {
    const u32 elim = g_elim_mask.load(std::memory_order_relaxed);
    if (elim == 0u) return native::orig_slots_in_play_mask();

    const s32 count = nm_slot_count();
    const s32 limit = count < 32 ? count : 32;
    u32 mask = 0u;
    for (s32 i = 0; i < limit; i++) {
        if ((elim >> static_cast<u32>(i)) & 1u) continue;
        if (!is_present(i)) continue;
        mask |= 1u << static_cast<u32>(i);
    }
    return static_cast<s32>(mask);
}

// Native override for wrestler state 4 (func_8010F624): shields waiting apron teammates from being knocked down on rope rebounds.
void teams_rope_rebound(P<void> step) {
    const u32 marked = rebound_pre(step.a);
    native::orig_wrestler_state_4_rope_rebound(step);
    rebound_post(marked);
}

// Native override for wrestler state 113 (func_8013BB78): shields waiting apron teammates during over-the-top-rope dives.
void teams_dive_over_ropes(P<void> step, s32 radius) {
    const u32 marked = rebound_pre(step.a);
    native::orig_wrestler_state_113_dive_over_ropes(step, radius);
    rebound_post(marked);
}

// Native override for wrestler state 114 (func_8013B0B4): shields waiting apron teammates during dives to the outside floor.
void teams_outside_dive(P<void> step, s32 radius) {
    const u32 marked = rebound_pre(step.a);
    native::orig_wrestler_state_114_outside_dive(step, radius);
    rebound_post(marked);
}

// Native override for corner tag-in state 147 (func_8013874C): snapshots active grapple/move pairs before tag handover.
// Restores any disrupted mid-move target link so bystanders engaged in holds are not retargeted by the incoming legal wrestler.
void teams_tagged_in(P<void> step) {
    s32 ho_in = -1;
    s32 ho_out = -1;
    int limit = 0;
    std::array<s32, MAX_SLOTS> ho_tg{};
    std::array<s32, MAX_SLOTS> ho_st{};

    if (g_shared.load(std::memory_order_acquire) &&
        nm::ref<s32>(g_share.live_addr) != 0 &&
        is_rdram_ptr(step.a)) {
        const nm::view::WrestlerView me(nm::view::StepContextView(step).his_record());
        if (is_rdram_ptr(me.addr())) {
            ho_in  = static_cast<s16>(me.slot());
            ho_out = me.partner_slot_c();
            const s32 slots = nm::ref<s32>(g_share.slots_addr);
            limit = (slots > 0 && slots <= MAX_SLOTS) ? slots : 0;
            for (int s = 0; s < limit; s++) {
                ho_tg[static_cast<size_t>(s)] = is_present(s) ? static_cast<s32>(wrestler_of(s).target_slot()) : -1;
                ho_st[static_cast<size_t>(s)] = is_present(s) ? static_cast<s32>(wrestler_of(s).state()) : -1;
            }
            inc_counter(g_share.dbg_ho_steps_addr);
        }
    }

    native::orig_wrestler_state_147_tagged_in_at_corner(step);

    if (ho_in < 0 || !g_shared.load(std::memory_order_acquire) ||
        nm::ref<s32>(g_share.live_addr) == 0) {
        return;
    }

    for (int s = 0; s < limit; s++) {
        if (!is_present(s) || s == ho_in || s == ho_out) continue;
        const s32 p = ho_tg[static_cast<size_t>(s)];
        const s32 now = wrestler_of(s).target_slot();
        if (now == p) continue;
        if (p < 0 || p >= limit || p == s || p == ho_in || p == ho_out || !is_present(p)) continue;
        if (ho_tg[static_cast<size_t>(p)] != s ||
            ho_st[static_cast<size_t>(s)] <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning) ||
            ho_st[static_cast<size_t>(p)] <= static_cast<s32>(nm::consts::WrestlerStateId::kRunning)) {
            continue;
        }
        wrestler_of(s).target_slot() = p;
        inc_counter(g_share.dbg_ho_kept_addr);
        std::fprintf(stderr,
            "teams: the hand-over (slot %d in) aimed slot %d at %d in state %d: his pair's man %d kept\n",
            ho_in, s, now, ho_st[static_cast<size_t>(s)], p);
        std::fflush(stderr);
    }
}

// Cycles or selects a wrestler's locked-on target by XZ distance, skipping teammates and eliminated slots in live team matches.
void teams_set_focus_nearest_4(int on) {
    g_focus_nearest_4.store(on ? 1 : 0, std::memory_order_release);
}

bool teams_focus_nearest_4_enabled() {
    return g_focus_nearest_4.load(std::memory_order_acquire) != 0;
}

s32 teams_retarget(u32 self, u32 flags) {
    s32 n = nm_slot_count();
    const bool shared = g_shared.load(std::memory_order_acquire);
    if (shared) inc_counter(g_share.dbg_rt_calls_addr);
    if ((flags & 1u) == 0u) {
        return 0;
    }
    if (n > MAX_SLOTS) n = MAX_SLOTS;
    if (n < 0) n = 0;

    const u32 cur_mf = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    const bool team_match_ok = ((cur_mf & nm::consts::MatchFlags::kTeamLow) != 0u) &&
                               ((cur_mf & nm::consts::MatchFlags::kEntrantRotation) == 0u);
    const bool live = shared && team_match_ok && (nm::ref<u32>(g_share.live_addr) != 0u);
    const s32 tm_slots = live ? static_cast<s32>(nm::ref<s32>(g_share.slots_addr)) : 0;
    const nm::view::WrestlerView self_w(self);
    const s32 me = static_cast<s16>(self_w.slot());
    const u8 my_team = (live && me >= 0 && me < tm_slots) ? static_cast<u8>(nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(me))) : 0xFFu;

    struct Entry { s32 slot; f32 d; };
    Entry e[MAX_SLOTS];
    for (s32 i = 0; i < n; i++) e[i] = { -1, 0.0f };
    s32 k = 0;
    for (s32 i = 0; i < n; i++) {
        if (!is_present(i) || i == me) continue;
        if (live && me >= 0 && me < tm_slots && i < tm_slots && my_team != 0xFFu) {
            const u8 ti = nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(i));
            if (ti != 0xFFu && (ti == my_team || nm::ref<u8>(g_share.state_addr + static_cast<u32>(i)) == MS_ELIMINATED)) {
                continue;
            }
        }
        e[k].slot = i;
        e[k].d = native::math_distance_xz(
                                          self_w.field_ptr<void>(nm::field::Wrestler::body_x).a,
                                          static_cast<s32>(wrestler_of(i).field_ptr<void>(nm::field::Wrestler::body_x).a));
        k++;
    }
    for (s32 i = 0; i < k - 1; i++) {
        for (s32 j = i + 1; j < k; j++) {
            if (e[j].d < e[i].d) {
                const Entry tmp = e[i];
                e[i] = e[j];
                e[j] = tmp;
            }
        }
    }
    const s32 cur = self_w.target_slot();
    s32 partner = self_w.partner_slot_c();
    // In non-team matches (Singles / HIAC), a run-in interference slot (kRunIn) is a free-agent
    // combatant, NOT a protected tag-team partner — players must be able to focus them immediately!
    if (!team_match_ok && partner >= 0 && partner < n && is_present(partner) &&
        ((static_cast<u8>(wrestler_of(partner).control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kRunIn) != 0u ||
         (static_cast<u8>(wrestler_of(partner).run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kRunIn) != 0u)) {
        partner = -1;
    }
    if (n > 4) {
        s32 cand[MAX_SLOTS];
        s32 cand_n = 0;
        for (s32 i = 0; i < k; i++) {
            if (e[i].slot == partner) continue;
            cand[cand_n++] = e[i].slot;
        }
        if (cand_n <= 0) return 0;
        const bool limit_4 = (g_focus_nearest_4.load(std::memory_order_acquire) != 0);
        const s32 pool_n = (limit_4 && cand_n > 4) ? 4 : cand_n;
        s32 at = -1;
        for (s32 i = 0; i < pool_n; i++) {
            if (cand[i] == cur) { at = i; break; }
        }
        for (s32 j = 1; j <= pool_n; j++) {
            const s32 i = (at < 0) ? (j - 1) : ((at + j) % pool_n);
            if (cand[i] == cur) continue;
            self_w.target_slot() = cand[i];
            return 1;
        }
        return 0;
    }
    for (s32 i = 0; i < n; i++) {
        if (e[i].slot == partner) e[i].slot = -1;
        if (e[i].slot == cur) e[i].slot = -1;
    }
    for (s32 i = 0; i < n; i++) {
        if (e[i].slot != -1) {
            self_w.target_slot() = e[i].slot;
            return 1;
        }
    }
    return 0;
}

// Wraps gce_build_action_target_list to initialize extended slots and strip non-partner teammates from attack target lists.
void teams_target_list(u32 w, s32 arg1, u32 kind, u32 list) {
    const s32 n = nm_slot_count();
    const P<s32> list_p(list);
    if (n >= 12) {
        for (s32 i = 11; i < n && i < 64; i++) {
            list_p[i] = -1;
        }
    }
    native::gce_build_action_target_list(w, arg1, kind, list);

    const nm::view::WrestlerView w_view(w);
    const bool shared = g_shared.load(std::memory_order_acquire);
    if (shared) inc_counter(g_share.dbg_tl_calls_addr);
    if (kind != 0u && shared) {
        const s32 pt = w_view.partner_slot_c();
        const s32 me0 = static_cast<s16>(w_view.slot());
        if (pt >= 0 && pt != me0) {
            for (int i = 0; i < 32; i++) {
                const s32 s = list_p[i];
                if (s == -1) break;
                if (s == pt) {
                    inc_counter(g_share.dbg_tl_partner_addr);
                    break;
                }
            }
        }
    }
    const u32 cur_mf = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    if (!shared || nm::ref<u32>(g_share.live_addr) == 0u ||
        (cur_mf & nm::consts::MatchFlags::kTeamLow) == 0u ||
        (cur_mf & nm::consts::MatchFlags::kEntrantRotation) != 0u) return;
    const s32 tm_slots = nm::ref<s32>(g_share.slots_addr);
    const s32 me = static_cast<s16>(w_view.slot());
    if (me < 0 || me >= tm_slots || me >= MAX_SLOTS) return;
    const u8 my_team = nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(me));
    if (my_team == 0xFFu) return;

    const s32 partner = w_view.partner_slot_c();
    const s32 lim = (n > 11) ? n : 11;
    s32 o = 0, len = 0;
    for (; len < lim && len < 64; len++) {
        const s32 s = list_p[len];
        if (s == -1) break;
        const bool drop = (s >= 0 && s < tm_slots && s != me &&
                           nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(s)) == my_team &&
                           (kind == 0u || s != partner));
        if (drop) {
            inc_counter(g_share.dbg_tl_dropped_addr);
            continue;
        }
        list_p[o] = s;
        o++;
    }
    for (s32 i = o; i < len; i++) {
        list_p[i] = -1;
    }
}

// Host-array mirror of teams_target_list: builds the target list into out_list[0..max_entries-1]
// and strips non-partner teammates when team mode is active.
void teams_target_list_host(u32 w, s32 arg1, u32 kind, s32* out_list, s32 max_entries) {
    if (out_list == nullptr || max_entries <= 0) return;
    const s32 n = nm_slot_count();
    native::gce_build_action_target_list_host(P<void>(w), arg1, kind, out_list, max_entries);

    const nm::view::WrestlerView w_view(w);
    const bool shared = g_shared.load(std::memory_order_acquire);
    if (shared) inc_counter(g_share.dbg_tl_calls_addr);
    if (kind != 0u && shared) {
        const s32 pt = w_view.partner_slot_c();
        const s32 me0 = static_cast<s16>(w_view.slot());
        if (pt >= 0 && pt != me0) {
            for (s32 i = 0; i < 32 && i < max_entries; i++) {
                const s32 s = out_list[i];
                if (s == -1) break;
                if (s == pt) {
                    inc_counter(g_share.dbg_tl_partner_addr);
                    break;
                }
            }
        }
    }
    const u32 cur_mf = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    if (!shared || nm::ref<u32>(g_share.live_addr) == 0u ||
        (cur_mf & nm::consts::MatchFlags::kTeamLow) == 0u ||
        (cur_mf & nm::consts::MatchFlags::kEntrantRotation) != 0u) return;
    const s32 tm_slots = nm::ref<s32>(g_share.slots_addr);
    const s32 me = static_cast<s16>(w_view.slot());
    if (me < 0 || me >= tm_slots || me >= MAX_SLOTS) return;
    const u8 my_team = nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(me));
    if (my_team == 0xFFu) return;

    const s32 partner = w_view.partner_slot_c();
    const s32 lim = (n > 11) ? n : 11;
    s32 o = 0, len = 0;
    for (; len < lim && len < 64 && len < max_entries; len++) {
        const s32 s = out_list[len];
        if (s == -1) break;
        const bool drop = (s >= 0 && s < tm_slots && s != me &&
                           nm::ref<u8>(g_share.team_arr_addr + static_cast<u32>(s)) == my_team &&
                           (kind == 0u || s != partner));
        if (drop) {
            inc_counter(g_share.dbg_tl_dropped_addr);
            continue;
        }
        out_list[o] = s;
        o++;
    }
    for (s32 i = o; i < len; i++) {
        out_list[i] = -1;
    }
}

// Draws the character-select match-mode panel (portraits, championship belts, player badges, VS graphic, and team overlays).
// Applies Survivor Series panel argument overrides via sv_panel_args_host before building the menu display list.
void teams_draw_match_mode_panel(P<s32> arg0, s32 arg1, u32 arg2, u32 arg3, P<s32> arg4, P<s32> arg5, P<s32> arg6, P<void> arg7) {
    {
        u32 area[8] = {
            arg0.a,
            static_cast<u32>(arg1),
            arg2,
            arg3,
            arg4.a,
            arg5.a,
            arg6.a,
            arg7.a,
        };
        native::sv_panel_args_host(area);
        arg0 = P<s32>(area[0]);
        arg1 = static_cast<s32>(area[1]);
        arg2 = area[2];
        arg3 = area[3];
        arg4 = P<s32>(area[4]);
        arg5 = P<s32>(area[5]);
        arg6 = P<s32>(area[6]);
        arg7 = P<void>(area[7]);
    }
    u32 dl_cursor = static_cast<u32>(*arg0);
    P<s32> dl_ptr_out = arg0;
    u8 layout_style = static_cast<u8>(arg2);
    u8 slot_count_u8 = static_cast<u8>(arg3);
    s32 menu_screen_idx = nm::menu_screen();
    P<s32> bg_rect_x0 = arg4;
    P<void> menu_record = (menu_screen_idx * 0x138) + nm::addr::menu_records;
    s32 selected_row_idx = nm::view::MenuScreenView(menu_record).cursor();
    s32 vtx_cursor = arg1;
    s32 bg_slot_idx = 0;
    s32 slot_count = (s32)(s8)arg3;
    P<void> active_menu_row = (static_cast<s32>(P<void>(nm::view::MenuScreenView(menu_record).rows()).a)) + (selected_row_idx * static_cast<s32>(nm::consts::RecordSize::kMenuRow));
    if (slot_count > 0) {
        P<void> bg_rect_y1 = bg_rect_x0 + 0xC;
        do {
            const s32 rx0 = *bg_rect_x0;
            const s32 ry0 = *P<s32>(P<void>(bg_rect_y1) + (-8));
            const s32 rx1 = *P<s32>(P<void>(bg_rect_y1) + (-4));
            const s32 ry1 = *P<s32>(bg_rect_y1);
            const s32 colour = (((s32)(arg2 << 0x18) > 0x04000000) & (bg_slot_idx == 0)) ? 6 : 2;
            bg_rect_y1 += 0x10;
            native::htm_draw_tinted_picture_tiles_dl(dl_cursor, vtx_cursor, 0x459A, 3, rx0, ry0, rx1, ry1, colour, 0x80);
            bg_rect_x0 += 0x10;
            bg_slot_idx += 1;
            vtx_cursor += 0x40;
        } while (bg_slot_idx < slot_count);
    }
    P<s32> portrait_rect_x0 = arg5;
    u32 slot_count_check = slot_count_u8;
    P<s32> name_rect_x0 = arg6;
    s32 pick_slot_idx = 0;
    if ((s32)(slot_count_check << 0x18) > 0) {
        P<void> name_rect_y1 = name_rect_x0 + 0xC;
        P<void> portrait_rect_y0 = portrait_rect_x0 + 4;
        P<void> badge_rect = arg7;
        s32 pick_offset = -0xC;
        do {
            s32 pick_wrestler_id = (*P<s16>(P<void>(nm::addr::select_pick_1) + (pick_offset)));
            u8 pick_costume_u8 = (*P<u8>(P<void>(nm::addr::select_pick_costume_1) + (pick_offset)));
            if (pick_wrestler_id > 0) {
                u32 pick_costume = pick_costume_u8;
                s32 pick_photo_id = native::roster_photo_unsigned((s32)pick_wrestler_id, (s32)pick_costume);
                native::gea_draw_screen_picture_dl(dl_cursor, static_cast<s32>(photo_tex_file(static_cast<u32>(pick_photo_id) & 0xFFu)), static_cast<s32>(*portrait_rect_x0), (*P<s32>(portrait_rect_y0)), (nm::view::MenuFrameRectView(portrait_rect_y0).bottom()), (nm::view::MenuFrameRectView(portrait_rect_y0).left()), 0xFF);
                s32 title_index = nm::title_on_the_line();
                s32 name_wrestler_id = (s32)(s16)pick_wrestler_id;
                if (title_index >= 0) {
                    u16 ch1_id = 0u, ch2_id = 0u;
                    u8 ch1_cos = 0u, ch2_cos = 0u;
                    if (native::belts_get_holder(title_index, ch1_id, ch1_cos, ch2_id, ch2_cos)) {
                        const bool is_champ1 = (static_cast<s32>(ch1_id) == pick_wrestler_id && ch1_cos == pick_costume);
                        const bool is_champ2 = (ch2_id != 0u && static_cast<s32>(ch2_id) == pick_wrestler_id && ch2_cos == pick_costume);
                        if (is_champ1 || is_champ2) {
                            native::gea_draw_screen_picture_dl(dl_cursor, 0x45B1, static_cast<s32>(*portrait_rect_x0), (*P<s32>(portrait_rect_y0)) + 9, (nm::view::MenuFrameRectView(portrait_rect_y0).bottom()), (nm::view::MenuFrameRectView(portrait_rect_y0).left()) + 9, 0xFF);
                        }
                    }
                }
                s32 name_left = *name_rect_x0;
                s32 name_right = (*P<s32>(P<void>(name_rect_y1) + (-4)));
                vtx_cursor += 0x40;
                s32 name_top = (*P<s32>(P<void>(name_rect_y1) + (-8)));
                s32 name_bottom = (*P<s32>(name_rect_y1));
                s32 portrait_right = (nm::view::MenuFrameRectView(portrait_rect_y0).bottom());
                s32 name_center_x = (s32)(name_left + name_right) / 2;
                u32 name_y_sum = name_top + name_bottom;
                s32 portrait_left = *portrait_rect_x0;
                native::ssd_draw_text_centred_scaled_dl(dl_cursor, native::menu_superstar_short_name(name_wrestler_id, (s32)pick_costume_u8), name_center_x, (s32)(name_y_sum + (name_y_sum >> 0x1F)) >> 1, 0xFF, 0x30, portrait_right - portrait_left, 0xC);
            } else {
                s32 menu_ctx = native::ovl_menu_context();
                u32 player_badge_idx;
                if ((menu_ctx == 2) || ((menu_ctx >= 2) && (menu_ctx < 9) && (menu_ctx >= 7))) {
                    player_badge_idx = pick_slot_idx + 1;
                } else {
                    player_badge_idx = (*P<u8>(P<void>(nm::addr::select_pick_controller_1) + (pick_offset)));
                    if (pick_slot_idx & 1) {
                        player_badge_idx &= -(player_badge_idx != (*P<u8>(P<void>(nm::addr::select_pick_controller) + (pick_offset))));
                    }
                }
                if (pick_slot_idx == nm::picks_placed()) {
                    const u32 active_kd = static_cast<u32>(static_cast<u16>(nm::view::MenuRowView(active_menu_row).kind_data()));
                    const s32 px0 = static_cast<s32>(*portrait_rect_x0);
                    const s32 py0 = (*P<s32>(portrait_rect_y0));
                    const s32 px1 = (nm::view::MenuFrameRectView(portrait_rect_y0).bottom());
                    const s32 py1 = (nm::view::MenuFrameRectView(portrait_rect_y0).left());
                    if ((active_kd & 0xF000u) == 0xF000u) {
                        std::string pname;
                        bool is_mod = false;
                        s32 wcnt = 0;
                        if (native::roster_sel_pack_info(static_cast<s32>(active_kd & 0x0FFFu), pname, is_mod, wcnt)) {
                            const std::filesystem::path logo_p = arcade_pack_logo_path(pname, is_mod);
                            if (!logo_p.empty()) {
                                arcade_hd::OverlayCmd c;
                                c.path = logo_p;
                                c.x0 = float(px0);
                                c.y0 = float(py0);
                                c.x1 = float(px1);
                                c.y1 = float(py1);
                                c.alpha = 1.0f;
                                c.rgb = 1.0f;
                                c.flags = arcade_hd::NONE;
                                nm::view::GfxView(dl_cursor).w0_u() = arcade_hd::G_EX_HD_OVERLAY;
                                nm::view::GfxView(dl_cursor).w1_u() = arcade_view_queue_hd_overlay(c);
                                dl_cursor += 8u;
                            }
                        }
                    } else {
                        s32 hover_photo_id = native::roster_photo_unsigned((s32)(nm::view::MenuRowView(active_menu_row).kind_data()), (nm::view::MenuRowView(active_menu_row).label()) & 3);
                        native::gea_draw_screen_picture_dl(dl_cursor, static_cast<s32>(photo_tex_file(static_cast<u32>(hover_photo_id) & 0xFFu)), px0, py0, px1, py1, 0xFF);
                    }
                    native::htm_draw_tinted_picture_tiles_dl(dl_cursor, vtx_cursor, 0x459D, 0, static_cast<s32>(*portrait_rect_x0 - 9), (*P<s32>(portrait_rect_y0)) - 6, (nm::view::MenuFrameRectView(portrait_rect_y0).bottom()) + 9, (nm::view::MenuFrameRectView(portrait_rect_y0).left()) + 6, 4, static_cast<u8>(((nm::mode_header_pulse() * 5) - 0x80) & 0xFF));
                    native::gea_draw_screen_picture_dl(dl_cursor, 0x459C, static_cast<s32>(*portrait_rect_x0 - 9), (*P<s32>(portrait_rect_y0)) - 6, (nm::view::MenuFrameRectView(portrait_rect_y0).bottom()) + 9, (nm::view::MenuFrameRectView(portrait_rect_y0).left()) + 6, 0xFF);
                    s32 badge_tex_off = player_badge_idx * 2;
                    native::gea_draw_screen_picture_dl(dl_cursor, (s32)(*P<u16>((nm::addr::team_select_badge_pics + badge_tex_off))), static_cast<s32>(*name_rect_x0), (*P<s32>(P<void>(name_rect_y1) + (-8))), (*P<s32>(P<void>(name_rect_y1) + (-4))), (*P<s32>(name_rect_y1)), 0xFF);
                    s32 hover_vtx_buf = vtx_cursor;
                    vtx_cursor += 0x40;
                    native::htm_draw_tinted_picture_tiles_dl(dl_cursor, hover_vtx_buf, (s32)(*P<u16>(P<void>(nm::addr::match_mode_hover_pics + static_cast<u32>(badge_tex_off)))), player_badge_idx + 4, static_cast<s32>(*name_rect_x0), (*P<s32>(P<void>(name_rect_y1) + (-8))), (*P<s32>(P<void>(name_rect_y1) + (-4))), (*P<s32>(name_rect_y1)), 4, static_cast<u8>(((nm::mode_header_pulse() * 5) - 0x80) & 0xFF));
                } else {
                    native::gea_draw_screen_picture_dl(dl_cursor, (s32)(*P<u16>((nm::addr::team_select_badge_pics + (player_badge_idx * 2)))), (*P<s32>(badge_rect)), (nm::view::EffectSegmentLinkView(badge_rect).prev()), (nm::view::EffectSegmentLinkView(badge_rect).next()), (nm::view::EffectSegmentLinkView(badge_rect).parent()), 0xFF);
                    native::gea_draw_screen_picture_dl(dl_cursor, 0x459C, static_cast<s32>(*portrait_rect_x0), (*P<s32>(portrait_rect_y0)), (nm::view::MenuFrameRectView(portrait_rect_y0).bottom()), (nm::view::MenuFrameRectView(portrait_rect_y0).left()), 0xFF);
                }
            }
            portrait_rect_y0 += 0x10;
            badge_rect += 0x10;
            portrait_rect_x0 += 0x10;
            name_rect_y1 += 0x10;
            pick_offset += 0xC;
            pick_slot_idx += 1;
            name_rect_x0 += 0x10;
        } while (pick_slot_idx < (s32)(s8)slot_count_u8);
    }
    s32 style_idx = (s32)(s8)layout_style;
    s32 vs_rect_off = style_idx * 0x10;
    if (style_idx >= 0) {
        P<void> vs_rect_ptr = vs_rect_off + nm::addr::vs_screen_rect_table;
        native::gea_draw_screen_picture_dl(dl_cursor, 0x459E, (*P<s32>((nm::addr::vs_screen_rect_table + vs_rect_off))), (nm::view::EffectSegmentLinkView(vs_rect_ptr).prev()), (nm::view::EffectSegmentLinkView(vs_rect_ptr).next()), (nm::view::EffectSegmentLinkView(vs_rect_ptr).parent()), 0xFF);
        s32 overlay_kind = (s32)(s8)(layout_style - 1);
        switch (overlay_kind) {
        case 0:
            if (nm::match_type() & 2) {
                native::gea_draw_screen_picture_dl(dl_cursor, 0x45AE, 0x174, 0x46, 0x18E, 0x50, 0xFF);
                native::gea_draw_screen_picture_dl(dl_cursor, 0x45AE, 0x174, 0x7D, 0x18E, 0x87, 0xFF);
            }
            break;
        case 2:
            native::gea_draw_screen_picture_dl(dl_cursor, 0x45AE, 0x174, 0x46, 0x18E, 0x50, 0xFF);
            break;
        case 4:
            native::gea_draw_screen_picture_dl(dl_cursor, 0x45AF, 0x131, 0x78, 0x186, 0x87, 0xFF);
            native::htm_draw_tinted_picture_tiles_dl(dl_cursor, vtx_cursor, 0x45B0, 5, 0x131, 0x78, 0x186, 0x87, 6, 0x80);
            break;
        case 5:
            native::gea_draw_screen_picture_dl(dl_cursor, 0x45AF, 0x131, 0x52, 0x186, 0x61, 0xFF);
            native::htm_draw_tinted_picture_tiles_dl(dl_cursor, vtx_cursor, 0x45B0, 5, 0x131, 0x52, 0x186, 0x61, 6, 0x80);
            break;
        case 6:
            native::gea_draw_screen_picture_dl(dl_cursor, 0x45AE, 0x174, 0x46, 0x18E, 0x50, 0xFF);
            native::gea_draw_screen_picture_dl(dl_cursor, 0x45AF, 0x17C, 0x73, 0x1D1, 0x82, 0xFF);
            native::htm_draw_tinted_picture_tiles_dl(dl_cursor, vtx_cursor, 0x45B0, 5, 0x17C, 0x73, 0x1D1, 0x82, 6, 0x80);
            break;
        }
    }
    *dl_ptr_out = static_cast<s32>(dl_cursor);
}

}  // namespace native
