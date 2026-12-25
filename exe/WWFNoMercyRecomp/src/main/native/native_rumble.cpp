// native_rumble.cpp -- native Royal Rumble next-entrant slot manager migrated from mod/src/logic.c:
//   rumble_next_entrant (func_801199F0): assigns the next entrant to an open Royal Rumble slot,
//   enforcing the arcade/F2 clock (`rr_due`), keeping player slots reserved, and keeping eliminated
//   CPU slots out of play until the clock calls their replacement.
//
// Registered in tools/lift/native_overrides.json ("tier": "native").
// Groups: slot/state helpers for the arcade Rumble clock, the flight-recorder event writer, the
// shared-address export, and the two native overrides (rumble_next_entrant and rumble_elim_check).
#include <atomic>
#include <cstdint>
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "native_logic_rumble.h"
#include "native_logic_settings.h"

extern s32 native_teams_on_elim(s32 slot);

namespace {

static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler,
              "WrestlerView stride must match RecordSize::kWrestler");

constexpr u32 FLIGHT_EVENTS = 64u;
constexpr u32 FL_ELIM       = 5u;
constexpr u32 FL_MATCH_OVER = 6u;
constexpr s32 RR_LIVE       = 3;
constexpr s32 MODE_ARCADE   = 1;
constexpr s32 GM_STORY      = 1;
constexpr s32 SP_RUMBLE     = 2;

struct RumbleShare {
    u32 rr_mode_addr;
    u32 rr_due_addr;
    u32 dbg_kept_out_addr;
    u32 rr_cont_on_addr;
    u32 mode_running_addr;
    u32 active_addr;
    u32 game_mode_addr;
    u32 sp_kind_addr;
    u32 reg_cont_addr;
    u32 rr_reelim_slot_addr;
    u32 rr_reelim_time_addr;
    u32 rr_players_over_addr;
    u32 flight_n_addr;
    u32 frame_no_addr;
    u32 rr_match_setup_fn;
};

RumbleShare g_share{};
std::atomic<bool> g_shared{false};
// Custom Story Royal Rumble explicit player entry index (0-based entrant index, -1 = default slot 0)
// and currently occupied player match slot (-1 if the player hasn't entered the ring yet).
std::atomic<int> g_story_rr_player_entry{-1};
std::atomic<int> g_story_rr_player_slot{-1};

// True when the address lies inside the emulated game RAM window.
inline bool is_game_ptr(u32 a) {
    return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd;
}
// Typed view of the wrestler record that belongs to match slot s.
inline nm::view::WrestlerView wrestler_of(s32 s) {
    return nm::view::WrestlerView(nm::addr::wrestler_records)[s];
}
// True when the slot has no controller assigned, i.e. it is CPU-driven.
inline bool rr_cpu(s32 s) {
    return static_cast<s32>(nm::ref<s32>(nm::addr::match_slot_controllers + 4u * static_cast<u32>(s))) == 0;
}
// True when the slot's wrestler record has an empty superstar ID (nobody occupies the slot).
inline bool rr_absent(s32 s) {
    return static_cast<u16>(wrestler_of(s).superstar()) == nm::consts::Slots::kEmptySuperstar;
}
// Number of match slots, read from the HUD player-count byte; falls back to 4 when the byte is outside
// 1..32.
inline s32 nm_slots_native() {
    const s32 n = static_cast<s32>(static_cast<u8>(nm::hud_player_count()));
    return (n < 1 || n > nm::consts::Slots::kMaxWideSlots) ? nm::consts::Slots::kStockSlotCount : n;
}

// True while the arcade Rumble clock is running: the shared mode says RR_LIVE, the front end is in a
// match (-2) and the Royal Rumble match flag is set.
bool rr_live() {
    if (!g_shared.load(std::memory_order_acquire) || !is_game_ptr(g_share.rr_mode_addr)) return false;
    return static_cast<s32>(nm::ref<s32>(g_share.rr_mode_addr)) == RR_LIVE &&
           static_cast<s32>(nm::front_end_mode()) == -2 &&
           (static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kEntrantRotation) != 0u;
}

// True when a human slot is being held open for a continue. Needs continues switched on and a present,
// human slot; in arcade mode it also needs an active player in a Story Mode Rumble, otherwise the
// slot's regular continue counter must be non-negative.
bool rr_cont_held_native(s32 s) {
    if (!g_shared.load(std::memory_order_acquire)) return false;
    if (nm::ref<u32>(g_share.rr_cont_on_addr) == 0u || rr_absent(s) || rr_cpu(s)) return false;
    if (static_cast<s32>(nm::ref<s32>(g_share.mode_running_addr)) == MODE_ARCADE) {
        const bool active_any = (nm::ref<u32>(g_share.active_addr) != 0u) ||
                                (nm::ref<u32>(g_share.active_addr + 4u) != 0u);
        return active_any &&
               static_cast<s32>(nm::ref<s32>(g_share.game_mode_addr)) == GM_STORY &&
               static_cast<s32>(nm::ref<s32>(g_share.sp_kind_addr)) == SP_RUMBLE;
    }
    // In Regular mode, Continue only holds open when BOTH ON ELIMINATION == CONTINUE (3) AND global RUMBLE CONTINUE is ON.
    if (native::logic_rumble_elim_mode() != 3) return false;
    return s >= 0 && s < nm::consts::Slots::kMaxWideSlots &&
           static_cast<s32>(nm::ref<s32>(g_share.reg_cont_addr + 4u * static_cast<u32>(s))) >= 0;
}

// True if any human-controlled slot other than not_this is still in the Rumble: not eliminated,
// queued for a replacement entrant, or held for a continue.
bool rr_players_in_native(s32 slots, s32 not_this) {
    for (s32 s = 0; s < slots; s++) {
        const s32 pad = nm::ref<s32>(nm::addr::match_slot_controllers + 4u * static_cast<u32>(s));
        if (s == not_this || pad < 1 || pad > 4 || rr_absent(s)) continue;
        const nm::view::WrestlerView w = wrestler_of(s);
        if ((static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) == 0u ||
            (static_cast<u8>(w.run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kReplacementQueued) != 0u ||
            rr_cont_held_native(s)) {
            return true;
        }
    }
    return false;
}

// Appends one event (frame number, code, a, b) to the 64-entry flight-recorder ring and bumps both
// event counters.
void flight_event_native(u32 code, u32 a, u32 b) {
    if (!g_shared.load(std::memory_order_acquire)) return;
    u32 fn = nm::ref<u32>(g_share.flight_n_addr);
    const u32 fno = nm::ref<u32>(g_share.frame_no_addr);
    const u32 e = nm::addr::flight + 0x80u + (fn % FLIGHT_EVENTS) * 16u;
    nm::ref<u32>(e) = fno;
    nm::ref<u32>(e + 4u) = code;
    nm::ref<u32>(e + 8u) = a;
    nm::ref<u32>(e + 12u) = b;
    fn++;
    nm::ref<u32>(g_share.flight_n_addr) = fn;
    nm::ref<u32>(nm::addr::flight + 0x7Cu) = fn;
}

// Export called by the mod with a table of 15 pointers; caches the shared-state addresses and marks
// the share as ready.
void rumble_bind_impl(const u32* ptrs) {
    g_share.rr_mode_addr         = ptrs[0];
    g_share.rr_due_addr          = ptrs[1];
    g_share.dbg_kept_out_addr    = ptrs[2];
    g_share.rr_cont_on_addr      = ptrs[3];
    g_share.mode_running_addr    = ptrs[4];
    g_share.active_addr          = ptrs[5];
    g_share.game_mode_addr       = ptrs[6];
    g_share.sp_kind_addr         = ptrs[7];
    g_share.reg_cont_addr        = ptrs[8];
    g_share.rr_reelim_slot_addr  = ptrs[9];
    g_share.rr_reelim_time_addr  = ptrs[10];
    g_share.rr_players_over_addr = ptrs[11];
    g_share.flight_n_addr        = ptrs[12];
    g_share.frame_no_addr        = ptrs[13];
    g_share.rr_match_setup_fn    = ptrs[14];
    g_shared.store(true, std::memory_order_release);
}

}  // namespace

namespace native {
void bind_rumble_share(const unsigned int* ptrs) {
    rumble_bind_impl(ptrs);
}
}  // namespace native

void arcade_rumble_register_exports() {}

// Returns the mod's Rumble match-setup function address, or 0 if nothing valid has been shared yet.
u32 native_rumble_match_setup_fn() {
    if (!g_shared.load(std::memory_order_acquire)) return 0u;
    return is_game_ptr(g_share.rr_match_setup_fn) ? g_share.rr_match_setup_fn : 0u;
}

namespace native {

// Internal implementation of func_801199F0 (rumble_next_entrant).
// During a live managed Rumble, direct calls from orig_eliminate_wrestlers (`from_clock == false`)
// defer slot reuse so every eliminated wrestler stays on the floor to stumble up and walk up the
// entrance ramp; rr_frame_impl (`from_clock == true`) assigns queued entrants to open slots.
static s32 rumble_next_entrant_impl(s32 slot, bool from_clock) {
    const u32 flags = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    const nm::view::WrestlerView w = wrestler_of(slot);

    // Royal Rumble only: skip the refill once the match is decided (player slot eliminated under the
    // story-rumble rule; supports custom-story explicit player_entry > 1 by waiting until P1 enters).
    if ((flags & nm::consts::MatchFlags::kEntrantRotation) != 0u) {
        bool over = false;
        const int custom_pe = g_story_rr_player_entry.load(std::memory_order_acquire);
        const int custom_ps = g_story_rr_player_slot.load(std::memory_order_acquire);
        if ((((static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kRule100000) != 0u) ||
             ((flags & nm::consts::MatchFlags::kBit400000) != 0u))) {
            if (custom_pe >= 0) {
                if (custom_ps >= 0 &&
                    ((static_cast<u16>(wrestler_of(custom_ps).match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) != 0u)) {
                    over = true;
                }
            } else if ((static_cast<u16>(wrestler_of(0).match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) != 0u) {
                over = true;
            }
        }
        if (!over) {
            // Per-slot entrant range (flag 0x04000000): step this slot's own index, flagging its last
            // entrant.
            if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kTeamSizesActive) != 0u) {
                const int i = static_cast<int>(static_cast<u8>(w.rumble_index())) + 1;
                const int end = static_cast<int>(static_cast<u8>(w.byte_f9()));
                if (!(i < end)) return 0;
                if (i == end - 1) w.run_in_bits() |= 4u;
                w.rumble_index() = static_cast<u8>(i);
                w.rumble_entrant() = nm::ref<u16>(nm::addr::entrant_ids + 2u * static_cast<u32>(i));
                w.unknown_e8() = static_cast<s8>(static_cast<u8>(nm::ref<u8>(nm::addr::entrant_costumes + static_cast<u32>(i))));
                nm::ref<s32>(nm::addr::slot_result_entrant + nm::consts::RecordSize::kResultsColumn * static_cast<u32>(slot)) =
                    static_cast<s32>(i);
                return 1;
            }

            // Shared entrant queue: in a live managed Rumble, only clock-driven refills from
            // rr_frame_impl consume an owed entrant so eliminated wrestlers finish walking out.
            const s32 next = nm::rumble_next_entrant();
            const bool arcade = rr_live();
            const s32 due = (arcade && is_game_ptr(g_share.rr_due_addr))
                ? static_cast<s32>(nm::ref<s32>(g_share.rr_due_addr)) : 0;

            if (next < static_cast<s32>(nm::rumble_entrant_count()) &&
                (!arcade || (from_clock && due > 0 && rr_cpu(slot)))) {
                w.rumble_index() = static_cast<u8>(next);
                w.rumble_entrant() = nm::ref<u16>(nm::addr::entrant_ids + 2u * static_cast<u32>(next));
                w.unknown_e8() = static_cast<s8>(static_cast<u8>(nm::ref<u8>(nm::addr::entrant_costumes + static_cast<u32>(next))));
                nm::rumble_next_entrant() = next + 1;
                nm::ref<s16>(nm::addr::slot_difficulty + 2u * static_cast<u32>(slot)) =
                    static_cast<s16>(static_cast<u8>(nm::ref<u8>(nm::addr::entrant_difficulty + static_cast<u32>(next))));
                nm::ref<s32>(nm::addr::slot_result_entrant + nm::consts::RecordSize::kResultsColumn * static_cast<u32>(slot)) = next;
                // Custom Story late-entry player handoff: when the configured player entrant arrives, assign P1 controller.
                if (custom_pe >= 0 && next == custom_pe && custom_ps < 0) {
                    nm::ref<s32>(nm::addr::match_slot_controllers + 4u * static_cast<u32>(slot)) = 1;
                    g_story_rr_player_slot.store(slot, std::memory_order_release);
                }
                // Arcade: consume one owed entrant and mark the slot as back in (no elimination time).
                if (arcade) {
                    if (is_game_ptr(g_share.rr_due_addr)) {
                        nm::ref<s32>(g_share.rr_due_addr) = due - 1;
                    }
                    nm::ref<s32>(nm::addr::slot_elimination_seconds + 4u * static_cast<u32>(slot)) = -1;
                }
                return 1;
            }
        }
    }

    // Nobody comes in: clear the slot's entrant index, wrestler id and costume.
    w.rumble_index() = 0u;
    w.rumble_entrant() = 0u;
    w.unknown_e8() = 0;

    // Arcade: an eliminated CPU slot stays out until the clock calls its replacement; re-mark it
    // eliminated and count it.
    if (rr_live() && rr_cpu(slot) &&
        static_cast<s32>(nm::ref<s32>(nm::addr::slot_elimination_seconds + 4u * static_cast<u32>(slot))) >= 0) {
        w.control_flags() &= static_cast<u8>(~nm::consts::WrestlerFlags::ControlFlags::kInPlay);
        w.match_flags() |= nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated;
        if (is_game_ptr(g_share.dbg_kept_out_addr)) {
            nm::ref<u32>(g_share.dbg_kept_out_addr) += 1u;
        }
    }
    return 0;
}

// func_801199F0 replacement: called by orig_eliminate_wrestlers on elimination.
s32 rumble_next_entrant(s32 slot) {
    return rumble_next_entrant_impl(slot, false);
}

// Clock-driven entrant assignment called by rr_frame_impl when assigning a due entrant to an open slot.
s32 rumble_next_entrant_from_clock(s32 slot) {
    return rumble_next_entrant_impl(slot, true);
}

void story_rumble_set_player_entry(int entry_idx, int active_player_slot) {
    g_story_rr_player_entry.store(entry_idx, std::memory_order_release);
    g_story_rr_player_slot.store(active_player_slot, std::memory_order_release);
}

// Marks `slot` eliminated, logs it to the flight recorder and decides whether the match ends. Returns
// 1 when the match is over, 0 to keep going (team matches return native_teams_on_elim's verdict).
s32 rumble_elim_check(s32 slot) {
    const u32 flags = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    const s32 slots = nm_slots_native();
    const bool live = rr_live();
    const bool hold = live && rr_cont_held_native(slot);
    const nm::view::WrestlerView ws = wrestler_of(slot);
    // Flag the wrestler eliminated and log the event with the continue-hold state and his superstar ID.
    ws.match_flags() |= nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated;
    flight_event_native(FL_ELIM, static_cast<u32>(slot),
                        (hold ? 1u : 0u) | (static_cast<u32>(static_cast<u16>(ws.superstar())) << 16));
    // A slot that was put back in only to be re-eliminated gets its original elimination time
    // restored.
    if (g_shared.load(std::memory_order_acquire)) {
        if (slot == static_cast<s32>(nm::ref<s32>(g_share.rr_reelim_slot_addr))) {
            nm::ref<s32>(nm::addr::slot_elimination_seconds + 4u * static_cast<u32>(slot)) =
                nm::ref<s32>(g_share.rr_reelim_time_addr);
            nm::ref<s32>(g_share.rr_reelim_slot_addr) = -1;
        }
    }
    // Team rules get first say; then any match type in mask 0x3B000 ends on one elimination, and
    // non-Rumble matches carry on.
    const s32 tr = native_teams_on_elim(slot);
    if (tr >= 0) return tr;
    if ((flags & 0x3B000u) != 0u) return 1;
    if ((flags & nm::consts::MatchFlags::kEntrantRotation) == 0u) return 0;
    // Managed Rumble player elimination behavior (0=End Match, 1=Spectate, 2=Take Over Next Entrant, 3=Continue).
    // Preserves scripted Story Mode / Arcade behavior while honoring the player's configured Regular Rumble option.
    if (live && !rr_cpu(slot) && !rr_absent(slot) && !hold &&
        nm::ref<u32>(g_share.rr_players_over_addr) == 0u) {
        const bool is_story_or_arcade =
            (static_cast<s32>(nm::ref<s32>(g_share.mode_running_addr)) == MODE_ARCADE) ||
            (static_cast<s32>(nm::ref<s32>(g_share.game_mode_addr)) == GM_STORY);
        const int elim_mode = is_story_or_arcade ? 0 : native::logic_rumble_elim_mode();
        if (elim_mode == 1) {
            // SPECTATE: let CPU wrestlers finish the Rumble without transferring player control.
        } else if (elim_mode == 2) {
            // TAKE OVER NEXT ENTRANT: queue controller for the next eligible entrant; safe fallback to End Match if none remain.
            const bool queued = native::logic_rr_queue_takeover(slot);
            if (!queued && !rr_players_in_native(slots, slot) && !native::logic_rr_has_pending_takeover()) {
                nm::ref<u32>(g_share.rr_players_over_addr) = 1u;
                flight_event_native(FL_MATCH_OVER, static_cast<u32>(slot), 0xFFu);
                return 1;
            }
        } else {
            // END MATCH (0) or CONTINUE (3) with global continues disabled/exhausted (safe fallback -> End Match).
            if (!rr_players_in_native(slots, slot) && !native::logic_rr_has_pending_takeover()) {
                nm::ref<u32>(g_share.rr_players_over_addr) = 1u;
                flight_event_native(FL_MATCH_OVER, static_cast<u32>(slot), 0xFFu);
                return 1;
            }
        }
    }
    // Slot-0 rule: eliminating slot 0 ends the match.
    const bool b = ((static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kRule100000) != 0u) ||
                   ((flags & nm::consts::MatchFlags::kBit400000) != 0u);
    if (b && slot == 0) return 1;
    // Count who is still in (skip empty slots, valets/managers, and run-in interferers).
    s32 in = 0;
    auto is_non_competitor = [&](const nm::view::WrestlerView& w) -> bool {
        if (w.superstar() == nm::consts::Slots::kEmptySuperstar) return true;
        const u8 cf = static_cast<u8>(w.control_flags());
        return (cf & (nm::consts::WrestlerFlags::ControlFlags::kManager |
                      nm::consts::WrestlerFlags::ControlFlags::kRunIn)) != 0u;
    };
    // Shared queue: never over while entrants are still to come.
    if ((flags & nm::consts::MatchFlags::kTeamSizesActive) == 0u) {
        if (static_cast<s32>(nm::rumble_next_entrant()) < static_cast<s32>(nm::rumble_entrant_count())) return 0;
        for (s32 s = 0; s < slots; s++) {
            const nm::view::WrestlerView w = wrestler_of(s);
            if (is_non_competitor(w)) continue;
            if ((static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) == 0u ||
                (live && rr_cont_held_native(s))) {
                in++;
            }
        }
    // Per-slot ranges: only once all but one slot are on their last entrant, and this slot was on its
    // last one too.
    } else {
        s32 k = 0;
        s32 active_slots = 0;
        for (s32 s = 0; s < slots; s++) {
            const nm::view::WrestlerView w = wrestler_of(s);
            if (is_non_competitor(w)) continue;
            active_slots++;
            if ((static_cast<u8>(w.run_in_bits()) & 4u) != 0u) k++;
        }
        if (k < active_slots - 1) return 0;
        for (s32 s = 0; s < slots; s++) {
            const nm::view::WrestlerView w = wrestler_of(s);
            if (is_non_competitor(w)) continue;
            if ((static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) == 0u ||
                (static_cast<u8>(w.run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kReplacementQueued) != 0u ||
                static_cast<s32>(w.state()) == static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn) ||
                (live && rr_cont_held_native(s))) {
                in++;
            }
        }
        if ((static_cast<u8>(ws.run_in_bits()) & 4u) == 0u) return 0;
    }
    // Fewer than two left means the match is over.
    if (in < 2) flight_event_native(FL_MATCH_OVER, static_cast<u32>(slot), static_cast<u32>(in));
    return (in < 2) ? 1 : 0;
}

}  // namespace native
