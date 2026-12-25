// native_rrcam.cpp -- the Royal Rumble's camera options (F2 > ROYAL RUMBLE > ENTRANT CAMERA, RING CAMERA), as native
// overrides of converted game functions (tools/lift/native_overrides.json; docs/DEVELOPING.md "Changing the game
// natively"). New feature (Ultimate No Mercy), rrcam 2026-11-28; rewritten natively without post-fixes (auditfix 2026-12-03).
//
// ENTRANT CAMERA: ZOOM (the game's) / MATCH VIEW -- native::rrcam_walk_in, in place of state 163's step (func_8011D848,
// wrestler_state_163_rumble_entrant_walk_in; reached through the state table 0x80144CF0).
//   - ZOOM (default) or non-Rumble: delegates straight to native::orig_wrestler_state_163_rumble_entrant_walk_in.
//   - MATCH VIEW in a Royal Rumble: runs our own native walk-in step (copy-as-base of the game's 17-phase state machine)
//     that never writes the walk-in camera shot (0x801594D2) and never sets the play-hold lock bit (0x800 in 0x8016B650),
//     so ring gameplay continues seamlessly without pausing while the entrant loads and walks out. Nothing is written and
//     then undone afterwards.
//
// RING CAMERA: ALL MEN (the game's) / FOLLOW PLAYERS -- native::rrcam_framing_set_a3 / _a0, in place of the six-man engine's
// framing-set stubs rw_cam_sel_a3 (match_camera_keep_all_in_view, func_800E28C0) and rw_cam_sel_a0 (frame_camera_on_men,
// func_800E30D8).
//   - When FOLLOW PLAYERS is on in a Rumble and yields a smaller player-focused set, writes that set directly without calling
//     game::orig; otherwise delegates directly to game::orig.
//
// F2 settings refresh whenever match_frames changes (once per 30 Hz match frame, or outside a match), with no polling lag.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <variant>
#include "librecomp/mods.hpp"
#include "lifted_overrides.h"
#include "native_direct_call.h"
#include "native_hiac.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_libultra.h"
#include "nm_views.h"

bool arcade_arenas_no_stage();

namespace native {
int outside_focus_cam_enabled();
}  // namespace native

namespace {

static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler,
              "WrestlerView stride must match RecordSize::kWrestler");

constexpr s32 WALK_IN      = static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn);
constexpr s32 PHASE_SHOT   = 7;
constexpr s32 PHASE_SET_UP = nm::consts::kWalkInLatePhase;
constexpr s32 PHASE_WALK   = 13;

constexpr int CAP = nm::consts::Slots::kMaxWideSlots;
constexpr float CLOSE_TO = 140.0f;
constexpr float AISLE_NEAR = 900.0f;
constexpr u32 QA_WORDS = nm::addr::qa_state + 0x268u;    // state.csv lj_j .. lj_n

// Returns a typed view of wrestler record slot `s`.
nm::view::WrestlerView wrestler_of(int s) {
    return nm::view::WrestlerView(nm::addr::wrestler_records)[s];
}

// Returns the active match wrestler slot count (1..32), defaulting to 4 if out of range.
int slots() {
    const int n = static_cast<int>(static_cast<u8>(nm::hud_player_count()));
    return (n < 1 || n > CAP) ? nm::consts::Slots::kStockSlotCount : n;
}

// Returns true when an active Royal Rumble match (excluding run-in matches) is currently underway.
bool rumble_now() {
    const u32 f = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    return (f & nm::consts::MatchFlags::kEntrantRotation) != 0u &&
           (f & nm::consts::MatchFlags::kSinglesOrTeamHigh) == 0u &&
           static_cast<u16>(nm::match_frames()) != 0xFFFFu;
}

// Returns true if wrestler slot `s` holds an active, uneliminated entrant currently in the match.
bool in_play(int s) {
    const nm::view::WrestlerView w = wrestler_of(s);
    return static_cast<u16>(w.superstar()) != nm::consts::Slots::kEmptySuperstar &&
           (static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) == 0u &&
           static_cast<s16>(nm::ref<s16>(nm::addr::match_slot_entrants + 2u * static_cast<u32>(s))) >= 0;
}

// Queries an F2 mod configuration toggle under `nomercy_arcade` and normalizes numeric, boolean, or string values to bool.
bool setting(const char* key) {
    const recomp::config::ConfigValueVariant v = recomp::mods::get_mod_config_value("nomercy_arcade", key);
    if (const uint32_t* u = std::get_if<uint32_t>(&v)) return *u != 0;
    if (const double* d = std::get_if<double>(&v)) return *d != 0.0;
    if (const bool* b = std::get_if<bool>(&v)) return *b;
    if (const std::string* s = std::get_if<std::string>(&v)) return *s == "1" || *s == "On" || *s == "ON" || *s == "on";
    return false;
}

// Refresh F2 settings once per match frame (30 Hz) or whenever outside a match so F2 changes apply immediately.
struct Settings {
    bool match_view = false;
    bool follow = false;
    bool outside_focus = true;
    u32 last_frame = 0xFFFFFFFFu;
} opt;

// Reloads cached camera options from F2 config once per 30 Hz match frame or outside a match.
void refresh() {
    const u32 f = static_cast<u32>(static_cast<u16>(nm::match_frames()));
    if (f == 0xFFFFu || f != opt.last_frame) {
        opt.last_frame = f;
        opt.match_view = setting("rumble_entrant_cam") || arcade_arenas_no_stage();
        opt.follow = setting("rumble_ring_cam");
        opt.outside_focus = native::outside_focus_cam_enabled() != 0;
    }
}

// ---- QA telemetry (WCW_QA_STATE: lj_j .. lj_n) ----
const bool qa = std::getenv("WCW_QA_STATE") != nullptr;
struct Walk { u32 steps, shots, back, held, lifted, moved; bool set_up; } walk[CAP];
s32 last_state[CAP];
u32 t_shots, t_back, t_held, t_lifted, t_moved, t_framed_calls, last_step, last_framed, t_framing_calls, last_players, last_play;

// Writes Royal Rumble camera step, shot, lock-hold, and framing telemetry counters into QA state RAM.
void qa_words() {
    if (!qa) return;
    nm::ref<u32>(QA_WORDS + 0x0u) = (last_step & 0x00FFFFFFu) | (last_framed & 0xFFu) << 24;
    nm::ref<u32>(QA_WORDS + 0x4u) = (t_shots & 0xFFFFu) | t_back << 16;
    nm::ref<u32>(QA_WORDS + 0x8u) = (t_held & 0xFFFFu) | t_lifted << 16;
    nm::ref<u32>(QA_WORDS + 0xCu) = (t_moved & 0xFFFFu) | (t_framed_calls > 0xFFFFu ? 0xFFFFu : t_framed_calls) << 16;
    nm::ref<u32>(QA_WORDS + 0x10u) = (t_framing_calls > 0xFFFFu ? 0xFFFFu : t_framing_calls) | (last_players & 0xFFu) << 16 | (last_play & 0xFFu) << 24;
}

// Logs an entrant's completed walk-in QA summary to stderr and clears per-slot walk-in counters.
void walk_end(int slot) {
    Walk& w = walk[slot];
    if (qa && w.set_up)
        std::fprintf(stderr, "[rrcam] entrant slot %d %s: steps %u, walk-in shots %u (skipped %u), play held %u, walk unheld %u, "
                     "other men's moves while unheld %u\n", slot, opt.match_view ? "MATCH VIEW" : "ZOOM", w.steps, w.shots, w.back,
                     w.held, w.lifted, w.moved);
    w = Walk{};
}

// Counts wrestler state transitions among other active participants while an entrant walks in unheld (QA telemetry).
void track_other_moves(int slot, Walk& w) {
    if (!qa) return;
    for (int s = 0, n = slots(); s < n; s++) {
        if (s == slot || !in_play(s)) { last_state[s] = -1; continue; }
        const s32 st = wrestler_of(s).state();
        if (last_state[s] >= 0 && st != last_state[s]) { w.moved++; t_moved++; }
        last_state[s] = st;
    }
}

// Computes the squared horizontal XZ distance between two wrestler slots in arena world space.
float d2(int a, int b) {
    const nm::view::WrestlerView wa = wrestler_of(a);
    const nm::view::WrestlerView wb = wrestler_of(b);
    const float dx = static_cast<f32>(wa.x()) - static_cast<f32>(wb.x());
    const float dz = static_cast<f32>(wa.z()) - static_cast<f32>(wb.z());
    return dx * dx + dz * dz;
}

// Builds the bitmask of wrestlers framed by FOLLOW PLAYERS (human players, their targets, nearby opponents, and
// approaching entrants in MATCH VIEW), or returns 0 to fall back to the game's default all-wrestlers framing set.
u32 follow_set() {
    int n = slots();
    u32 play = 0, players = 0;
    for (int s = 0; s < n; s++) if (in_play(s)) play |= 1u << s;
    for (int s = 0; s < n; s++) {
        if ((play >> s & 1u) &&
            static_cast<u8>(nm::ref<u8>(nm::addr::slot_human_flags + static_cast<u32>(s))) != 0u &&
            (static_cast<u8>(wrestler_of(s).control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kBit08) == 0u) {
            players |= 1u << s;
        }
    }
    last_players = (u32)__builtin_popcount(players);
    last_play = (u32)__builtin_popcount(play);
    if (!players) return 0;
    u32 set = players;
    for (int s = 0; s < n; s++) {
        if (!(players >> s & 1u)) continue;
        const s32 t = wrestler_of(s).target_slot();
        if (t >= 0 && t < n && (play >> t & 1u)) set |= 1u << t;
        for (int o = 0; o < n; o++)
            if ((play >> o & 1u) && !(set >> o & 1u) && d2(s, o) < CLOSE_TO * CLOSE_TO) set |= 1u << o;
    }
    if (opt.match_view) {
        for (int s = 0; s < n; s++) {
            const nm::view::WrestlerView w = wrestler_of(s);
            if (!(play >> s & 1u) || static_cast<s32>(w.state()) != WALK_IN || static_cast<s32>(w.phase()) < PHASE_WALK) continue;
            const float x = w.x();
            const float z = w.z();
            if (x * x + z * z < AISLE_NEAR * AISLE_NEAR) set |= 1u << s;
        }
    }
    if ((set & (set - 1u)) == 0) {
        int me = __builtin_ctz(set), o = -1;
        float best = 0.0f;
        for (int s = 0; s < n; s++)
            if (s != me && (play >> s & 1u) && (o < 0 || d2(me, s) < best)) { o = s; best = d2(me, s); }
        if (o < 0) return 0;
        set |= 1u << o;
    }
    return set == play ? 0 : set;
}

// Native sequence-lock helpers matching take_sequence_lock_any_count / release_sequence_lock_any_count (0x80784CD4)
// without depending on the six-engine stubs' hidden MIPS register ABI (s1/v0/v1).
u32 take_sequence_lock(s16 wslot, u16 his_bit, u16 lock_word) {
    if ((his_bit & nm::consts::MatchWords::kLockWideSlot) == 0u) return (u32)lock_word & ((u32)his_bit ^ 0x300Fu);
    const u32 wide_bit = 1u << (wslot & 31);
    const u32 wide_word = ((lock_word & nm::consts::MatchWords::kLockWideSlot) != 0u)
        ? static_cast<u32>(static_cast<s32>(nm::rw_seq_lock())) : 0u;
    const u32 holders = (wide_word & ~wide_bit) | ((u32)lock_word & 0x200Fu);
    if (holders == 0u) nm::rw_seq_lock() = static_cast<s32>(wide_word | wide_bit);
    return holders;
}

// Releases the per-slot sequence lock bit (including the 32-slot wide lock for slots 4+) and returns the updated lock word.
u16 release_sequence_lock(s16 wslot, u16 his_bit, u16 lock_word) {
    if ((his_bit & nm::consts::MatchWords::kLockWideSlot) == 0u) return (u16)(lock_word & ~his_bit);
    const u32 wide_word = static_cast<u32>(static_cast<s32>(nm::rw_seq_lock())) & ~(1u << (wslot & 31));
    nm::rw_seq_lock() = static_cast<s32>(wide_word);
    return wide_word == 0u ? (u16)(lock_word & ~his_bit) : lock_word;
}

// Native walk-in step for ENTRANT CAMERA: MATCH VIEW (copy-as-base of wrestler_state_163_rumble_entrant_walk_in).
// Never writes camera_shot and never holds play (match_lock_bits never gets kLockLatePhase), so gameplay continues
// seamlessly while the incoming entrant loads off-screen and walks down the ramp.
void walk_in_match_view(P<void> step, int slot, Walk& w, u32& did) {
    const nm::view::StepContextView step_ctx(step);
    const P<void> his_ptr = step_ctx.his_record();
    const nm::view::WrestlerView wrestler(his_ptr);
    const u8 fade_flags = nm::match_fade_flags();
    wrestler.flags_80() |= nm::consts::WrestlerFlags::Flags80::kWalkInStepping;

    const s32 init_phase = wrestler.phase();
    if ((fade_flags & nm::consts::MatchWords::kFadeBit40) != 0u && init_phase < PHASE_SET_UP) {
        nm::match_lock_bits() = 0u;
        return;
    }

    const s16 wslot = wrestler.slot();
    const u16 slot_bit = nm::ref<u16>(nm::addr::rw_slot_sequence_lock_bits + 2u * static_cast<u32>(wslot));
    const u16 lock_word = nm::match_lock_bits();
    if (take_sequence_lock(wslot, slot_bit, lock_word) != 0u) {
        wrestler.flags_90() &= static_cast<u16>(0xFFEFu);
        return;
    }
    const u16 lock_bits = static_cast<u16>(lock_word | slot_bit);

    const s32 phase = wrestler.phase();
    // Never hold play in MATCH VIEW: ring gameplay continues seamlessly while the hidden entrant sets up and walks out.
    nm::match_lock_bits() = static_cast<u16>(lock_bits & static_cast<u16>(~nm::consts::MatchWords::kLockLatePhase));

    if (phase >= PHASE_SET_UP) {
        w.lifted++; t_lifted++; did |= 8u;
        track_other_moves(slot, w);
    }

    // Track whether the stock walk-in would have taken the camera (MATCH VIEW skips that write natively).
    if ((static_cast<u8>(nm::match_fade_flags()) & nm::consts::MatchWords::kFadeBit40) == 0u &&
        (static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSinglesOrTeamHigh) == 0u &&
        static_cast<s32>(nm::match_area()) < nm::consts::Area::kFirstBackstageArea && phase >= PHASE_SHOT) {
        w.shots++; t_shots++; w.back++; t_back++; did |= 3u;
    }

    auto advance_phase = [&]() {
        wrestler.phase() += 1;
    };

    const s32 cur_phase = wrestler.phase();
    switch (cur_phase) {
    case 0:
        if ((static_cast<u16>(wrestler.flags_90()) & 0x10u) != 0u) {
            wrestler.flight_frames() = 0x55;
            advance_phase();
        } else {
            wrestler.phase() = 2;
        }
        break;

    case 1: {
        const u16 rem = static_cast<u16>(static_cast<u16>(static_cast<s16>(wrestler.flight_frames())) - 1u);
        wrestler.flight_frames() = static_cast<s16>(rem);
        if ((rem & 0x8000u) != 0u) advance_phase();
        break;
    }

    case 2:
        native::wr_show_rumble_countdown(0xA);
        native::sh_set_clock(P<void>(nm::addr::rumble_walk_in_clock), 0, 0);
        advance_phase();
        break;

    case 3:
        if (native::gta_tick_clock(P<void>(nm::addr::rumble_walk_in_clock), 0x1E) != 0) {
            const s32 count = nm::rumble_entrance_count();
            native::wr_show_rumble_countdown(static_cast<s32>(static_cast<s16>(0xA - count)));
            if (static_cast<s32>(nm::rumble_entrance_count()) == 0xA) advance_phase();
        }
        break;

    case 4:
        if (static_cast<s16>(wrestler.anim_frames_left()) <= 0) advance_phase();
        break;

    case 5: {
        const s16 entrant = static_cast<s16>(static_cast<u16>(wrestler.rumble_entrant()));
        const s8 costume = wrestler.unknown_e8();
        const s32 song = native::media_entrant_song(static_cast<s32>(entrant), static_cast<s32>(costume) & 0xFFFF);
        if ((song << 16) != 0) {
            native::sh_set_clock(P<void>(nm::addr::rumble_walk_in_clock), 0, 0);
            advance_phase();
        } else {
            native::sh_set_clock(P<void>(nm::addr::rumble_walk_in_clock), 0, 3);
            wrestler.phase() = 7;
        }
        break;
    }

    case 6:
        if (native::gta_tick_clock(P<void>(nm::addr::rumble_walk_in_clock), 0x1E) != 0 &&
            static_cast<s32>(nm::rumble_entrance_count()) == 3) {
            if (static_cast<s32>(nm::match_area()) < nm::consts::Area::kFirstBackstageArea) wrestler.phase() = 8;
            else advance_phase();
        }
        break;

    case 7:
        if (native::gta_tick_clock(P<void>(nm::addr::rumble_walk_in_clock), 0x1E) != 0 &&
            static_cast<s32>(nm::rumble_entrance_count()) == 6) {
            wrestler.state_counter() |= 1u;
            native::awa_set_name_box_superstar(-1, 0);
            advance_phase();
        } else {
            native::awa_set_name_box_superstar(static_cast<s32>(static_cast<s16>(static_cast<u16>(wrestler.rumble_entrant()))),
                                               static_cast<s32>(static_cast<s8>(wrestler.unknown_e8())));
        }
        break;

    case 8: {
        const s16 s = wrestler.slot();
        (void)native::gta_show_model(static_cast<s32>(s), 0);
        const u8 ridx = wrestler.rumble_index();
        const s16 s2 = wrestler.slot();
        native::wh_unpack_moveset_entry(static_cast<s32>(s2),
                                        static_cast<s32>(nm::addr::entrant_record_movesets + static_cast<u32>(ridx) * 0x114u));
        advance_phase();
        break;
    }

    case 9: {
        const u8 ridx = wrestler.rumble_index();
        const s16 s = wrestler.slot();
        const u32 abilities = nm::addr::unpacked_movesets + (static_cast<u32>(static_cast<s32>(s)) << 6);
        native::hooks_match_moves_unpack(static_cast<s32>(s),
                                         static_cast<s32>(nm::addr::slot_moveset_source_records + static_cast<u32>(ridx) * 0x114u),
                                         P<void>(abilities));
        advance_phase();
        break;
    }

    case 10: {
        const s16 s = wrestler.slot();
        const s16 entrant = static_cast<s16>(static_cast<u16>(wrestler.rumble_entrant()));
        native::gea_set_up_wrestler_slot(static_cast<s32>(s), static_cast<s32>(entrant), 1);
        advance_phase();
        break;
    }

    case 11: {
        const s32 done = native::rom_measure_move_reach_step(static_cast<s32>(static_cast<s16>(wrestler.slot())));
        // rom_measure_move_reach_step temporarily parks this slot at (0,0) with area_bits=1 (inside ring);
        // keep the hidden incoming entrant out of ring collision while live play continues unpaused.
        wrestler.area_bits() = 0u;
        wrestler.x() = 0.0f;
        wrestler.z() = 2000.0f;
        if (done != 0) advance_phase();
        break;
    }

    case 12: {
        const s16 s = wrestler.slot();
        const s16 id = static_cast<s16>(static_cast<u16>(wrestler.rumble_entrant()));
        const s8 costume = wrestler.unknown_e8();
        const s32 busy = static_cast<s32>(native::wrs_request_slot_superstar(static_cast<s32>(s),
                                                                             static_cast<s32>(id), static_cast<s32>(costume)));
        if ((busy << 16) == 0) {
            native::mn_set_up_entrant_name_plate(static_cast<s32>(static_cast<s16>(wrestler.slot())));
            advance_phase();
        }
        break;
    }

    case 13: {
        native::wr_clear_rumble_countdown();
        (void)native::gta_show_model(static_cast<s32>(static_cast<s16>(wrestler.slot())), 1);
        const s32 partner = wrestler.partner_slot_c();
        const s16 s = wrestler.slot();
        wrestler_of(partner).partner_slot_c() = static_cast<s32>(s);
        if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSinglesOrTeamHigh) != 0u) {
            native::crowd_add_to_spirit(his_ptr, 0x64);
            (void)native::gea_update_spirit_meter(his_ptr, 5u);
            wrestler.run_in_bits() |= nm::consts::WrestlerFlags::RunInBits::kRunIn;
            if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kBit400000) == 0u)
                wrestler.control_flags() |= nm::consts::WrestlerFlags::ControlFlags::kBit08;
        }
        const s32 area = nm::match_area();
        if (area < nm::consts::Area::kFirstBackstageArea) {
            wrestler.x() = 0.0f;
            const s16 spawn_z = nm::ref<s16>(nm::addr::walk_in_ring_area_z + 2u * static_cast<u32>(area));
            wrestler.facing() = 0x800;
            wrestler.z() = static_cast<f32>(spawn_z);
        } else {
            const s32 idx = area < nm::consts::Area::kWalkInTableSplitArea
                ? area + 1
                : (area < (nm::consts::Area::kWalkInTableSplitArea + 1) ? nm::consts::Area::kWalkInTableArea14Index : area);
            const u32 entry_off = 6u * static_cast<u32>(idx);
            const s16 bx = nm::ref<s16>(nm::addr::walk_in_area_start_x + entry_off);
            const s16 bz = nm::ref<s16>(nm::addr::walk_in_area_start_z + entry_off);
            const s16 bf = nm::ref<s16>(nm::addr::walk_in_area_start_facing + entry_off);
            wrestler.x() = static_cast<f32>(bx);
            wrestler.z() = static_cast<f32>(bz);
            wrestler.facing() = static_cast<s32>(bf);
            const s32 opp = native::math_add_angles(static_cast<s32>(bf), 0x800);
            const nm::Vec3f step_vec = native::math_vector_from_angle_native(opp, 30.0f);
            const u32 pos_addr = wrestler.field_ptr<void>(nm::field::Wrestler::x).a;
            native::math_write_vec3(pos_addr, native::math_vec3_add_native(native::math_read_vec3(pos_addr), step_vec));
        }
        wrestler.area_bits() = nm::consts::WrestlerFlags::AreaBits::kBit2;
        const f32 fy = native::ringstage_floor_height(static_cast<s32>(static_cast<s16>(wrestler.slot())));
        wrestler.y() = fy;
        const s32 anim = native::cfg_pick_movement_file(step, 5, 0);
        native::ama_start_animation(his_ptr, static_cast<u32>(anim), 0);
        const f32 step_len = native::caa_walk_step_length(his_ptr, 8);
        const f32 speed = static_cast<f32>(static_cast<f64>(step_len) * nm::f64_1p25_4());
        const s32 facing = wrestler.facing();
        native::math_vector_from_angle(facing, speed, wrestler.field_ptr<void>(nm::field::Wrestler::slide_x));
        wrestler.slide_steps() = 0;
        advance_phase();
        break;
    }

    case 14: {
        native::qcs_move_wrestler_by(static_cast<s32>(his_ptr.a),
                                     static_cast<s32>(wrestler.field_ptr<void>(nm::field::Wrestler::slide_x).a));
        const f32 fy = native::ringstage_floor_height(static_cast<s32>(static_cast<s16>(wrestler.slot())));
        wrestler.y() = fy;
        const u16 steps = static_cast<u16>(static_cast<u16>(static_cast<s16>(wrestler.slide_steps())) + 1u);
        wrestler.slide_steps() = static_cast<s16>(steps);
        if (static_cast<s16>(steps) == 5) {
            native::brc_compute_body_part_radii(his_ptr);
            if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSinglesOrTeamHigh) == 0u) {
                const s16 s1 = wrestler.slot();
                nm::ref<u16>(nm::addr::match_slot_entrants + 2u * static_cast<u32>(s1)) = static_cast<u16>(wrestler.rumble_entrant());
                const s8 costume = wrestler.unknown_e8();
                const s16 s2 = wrestler.slot();
                nm::ref<s16>(nm::addr::match_slot_model_costumes + 2u * static_cast<u32>(s2)) = static_cast<s16>(costume);
                native::pmc_set_weight_class(his_ptr,
                                             static_cast<s32>(static_cast<s16>(static_cast<u16>(wrestler.rumble_entrant()))),
                                             static_cast<s32>(static_cast<s8>(wrestler.unknown_e8())));
            }
            advance_phase();
        }
        break;
    }

    case 15: {
        const u16 prev_steps = static_cast<u16>(static_cast<s16>(wrestler.slide_steps()));
        wrestler.slide_steps() = static_cast<s16>(static_cast<u16>(prev_steps + 1u));
        if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSinglesOrTeamHigh) == 0u &&
            (static_cast<u16>(wrestler.state_counter()) & 1u) == 0u) {
            if (static_cast<u32>(prev_steps - 5u) < 0x59u) {
                native::awa_set_name_box_superstar(
                                                   static_cast<s32>(static_cast<s16>(static_cast<u16>(wrestler.rumble_entrant()))),
                                                   static_cast<s32>(static_cast<s8>(wrestler.unknown_e8())));
            }
            if (static_cast<s16>(wrestler.slide_steps()) >= 0x5F) {
                native::awa_set_name_box_superstar(-1, 0);
                wrestler.state_counter() |= 1u;
            }
        }
        native::qcs_move_wrestler_by(static_cast<s32>(his_ptr.a),
                                     static_cast<s32>(wrestler.field_ptr<void>(nm::field::Wrestler::slide_x).a));
        const f32 fy = native::ringstage_floor_height(static_cast<s32>(static_cast<s16>(wrestler.slot())));
        wrestler.y() = fy;
        if (static_cast<s32>(nm::match_area()) < nm::consts::Area::kFirstBackstageArea) {
            bool stop_now = false;
            if ((static_cast<u32>(static_cast<s32>(nm::match_rules())) & nm::consts::MatchRules::kBit400) == 0u) {
                if (native::wh_find_touching_wrestler(static_cast<s32>(his_ptr.a), 0x40800000) != -1) stop_now = true;
            }
            if (stop_now) {
                const s32 anim = native::cfg_pick_movement_file(step, 6, 0);
                native::ama_start_animation(his_ptr, static_cast<u32>(anim), 3);
                advance_phase();
            } else if (static_cast<f64>(static_cast<f32>(wrestler.z())) < nm::f64_320()) {
                wrestler.area_bits() = nm::consts::WrestlerFlags::AreaBits::kBit0;
                native::ama_start_animation(his_ptr, 0x2E4Du, 3);
                advance_phase();
            }
        } else {
            bool stop_now = (~native::wh_find_touching_wrestler(static_cast<s32>(his_ptr.a), 0x40800000)) != 0;
            if ((native::eng_push_out_of_walls(static_cast<s32>(his_ptr.a), 0x3F800000, 0, 2) & 0xFFFF) != 0) stop_now = true;
            const s32 diff = native::math_angle_difference(static_cast<s32>(wrestler.facing()),
                                                           static_cast<s32>(wrestler.travel_angle()));
            if (native::math_iabs(diff) >= 0xAB) stop_now = true;
            if (static_cast<f64>(static_cast<f32>(wrestler.target_distance())) < nm::f64_400_3()) stop_now = true;
            if (stop_now) {
                const s32 anim = native::cfg_pick_movement_file(step, 6, 0);
                native::ama_start_animation(his_ptr, static_cast<u32>(anim), 3);
                advance_phase();
            }
        }
        break;
    }

    case 16:
        if (native::maf_on_animation_ending(step, 0) != 0) {
            (void)native::media_entrant_song(-1, 0);
            const s16 s = wrestler.slot();
            const u16 slot_bit = nm::ref<u16>(nm::addr::rw_slot_sequence_lock_bits + 2u * static_cast<u32>(s));
            const u16 released = release_sequence_lock(s, slot_bit, static_cast<u16>(nm::match_lock_bits()));
            nm::match_lock_bits() = static_cast<u16>(released & static_cast<u16>(~nm::consts::MatchWords::kLockLatePhase));
            if ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kEntrantRotation) != 0u)
                wrestler.run_in_bits() |= nm::consts::WrestlerFlags::RunInBits::kWalkInDone;
        }
        break;

    default:
        break;
    }
}

// Compute FOLLOW PLAYERS framing set directly when active; returns true if written to `out`.
bool try_follow_framing(gpr& out) {
    refresh();
    const bool in_rumble = rumble_now();
    const u32 set = opt.follow && in_rumble &&
                    (static_cast<u32>(static_cast<s32>(nm::match_flags())) & 0x01C82000u) == 0u
        ? follow_set() : 0u;
    if (in_rumble) t_framing_calls++;
    last_framed = (u32)__builtin_popcount(set);
    if (set) {
        out = (gpr)(int64_t)(s32)set;
        t_framed_calls++;
        qa_words();
        return true;
    }
    qa_words();
    return false;
}

// Ramp / beyond-the-ring player-focus framing (F2 > GAME SETTINGS > OUTSIDE FOCUS CAMERA, default ON).
// When human player(s) move outside the ring (ringside floor, ramp, stage) to fight and ONLY CPU
// wrestlers remain inside the ring, exclude those distant CPU-only fighters so the camera stays tight
// on the player's outside/ramp brawl instead of zooming way out across the arena.
// Exception: if ONLY a single human player is far away alone (nobody else outside or fighting near
// them), fall back to normal full framing so the ring action stays visible.
bool s_outside_focus_on = false;

u32 outside_focus_set(u32 base_mask) {
    refresh();
    const u16 mf = static_cast<u16>(nm::match_frames());
    if (!opt.outside_focus || mf == 0xFFFFu || mf < 2u ||
        native::hiac_is_active() ||
        static_cast<s32>(nm::match_area()) >= nm::consts::Area::kFirstBackstageArea ||
        (static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kSteelCage) != 0u) {
        s_outside_focus_on = false;
        return 0u;
    }

    const int n = slots();
    u32 play = 0u, players = 0u;
    for (int s = 0; s < n; s++) {
        if (((base_mask >> s) & 1u) == 0u || !in_play(s)) continue;
        play |= 1u << s;
        if (static_cast<u8>(nm::ref<u8>(nm::addr::slot_human_flags + static_cast<u32>(s))) != 0u &&
            (static_cast<u8>(wrestler_of(s).control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kBit08) == 0u) {
            players |= 1u << s;
        }
    }
    if (!players || __builtin_popcount(play) < 3) {
        s_outside_focus_on = false;
        return 0u;
    }

    // Ring + apron bounds match phys_inside_area_bounds (+/-280), with 25-unit exit hysteresis to prevent chatter.
    const float ring_thresh = s_outside_focus_on ? 255.0f : 280.0f;
    auto is_outside = [](int s, float thresh) -> bool {
        const nm::view::WrestlerView w = wrestler_of(s);
        return std::fabs(static_cast<f32>(w.x())) >= thresh || std::fabs(static_cast<f32>(w.z())) >= thresh;
    };

    // Only engage when EVERY active human player is outside the ring (only CPUs left inside the ring).
    for (int s = 0; s < n; s++) {
        if ((players >> s & 1u) && !is_outside(s, ring_thresh)) {
            s_outside_focus_on = false;
            return 0u;
        }
    }

    // Build the outside-fight group: all human players plus any wrestler fighting with or near them.
    constexpr float NEAR_RING_EDGE_D2 = 220.0f * 220.0f;
    constexpr float OUTSIDE_BRAWL_D2  = 500.0f * 500.0f;
    u32 set = players;
    for (int o = 0; o < n; o++) {
        if (((play >> o) & 1u) == 0u || ((set >> o) & 1u) != 0u) continue;
        const bool o_outside = is_outside(o, 265.0f);
        const s32 o_tgt = wrestler_of(o).target_slot();
        for (int p = 0; p < n; p++) {
            if (((players >> p) & 1u) == 0u) continue;
            const float dist2 = d2(p, o);
            const bool linked = (wrestler_of(p).target_slot() == o || o_tgt == p);
            if (dist2 < NEAR_RING_EDGE_D2 || (o_outside && (dist2 < OUTSIDE_BRAWL_D2 || linked))) {
                set |= 1u << o;
                break;
            }
        }
    }

    // Exception: if ONLY a single player is far away alone (nobody else outside/near them), keep normal camera.
    if (__builtin_popcount(set) < 2) {
        s_outside_focus_on = false;
        return 0u;
    }

    s_outside_focus_on = true;
    return (set == play) ? 0u : set;
}

}  // namespace

namespace native {

// Native override of wrestler_state_163_rumble_entrant_walk_in (func_8011D848): runs the camera-preserving
// MATCH VIEW walk-in step when enabled or in stage-less arenas, or delegates to the stock ZOOM walk-in with QA telemetry.
void rrcam_walk_in(P<void> step) {
    refresh();
    const u32 r_addr = static_cast<u32>(static_cast<s32>(nm::step_his_record()));
    const nm::view::WrestlerView wrestler(r_addr);
    const s32 slot = (r_addr >= nm::consts::Memory::kRdramMin && r_addr < nm::consts::Memory::kReadableEnd)
        ? static_cast<s32>(static_cast<s16>(wrestler.slot())) : nm::consts::Slots::kNoSlot;
    const bool no_stage_runin = arcade_arenas_no_stage() && static_cast<u16>(nm::match_frames()) != 0xFFFFu;
    if (slot < 0 || slot >= CAP || (!rumble_now() && !no_stage_runin)) {
        native::orig_wrestler_state_163_rumble_entrant_walk_in(step);
        return;
    }

    Walk& w = walk[slot];
    const s32 phase = wrestler.phase();
    u32 did = 0;
    w.steps++;
    if (phase >= PHASE_SET_UP) w.set_up = true;

    if (opt.match_view) {
        walk_in_match_view(step, slot, w, did);
    } else {
        const s16 shot_before = nm::camera_shot();
        native::orig_wrestler_state_163_rumble_entrant_walk_in(step);
        if (static_cast<s16>(nm::camera_shot()) != shot_before) { w.shots++; t_shots++; did |= 1u; }
        if (phase >= PHASE_SET_UP && (static_cast<u16>(nm::match_lock_bits()) & nm::consts::MatchWords::kLockLatePhase) != 0u) {
            w.held++; t_held++; did |= 4u;
        }
    }

    last_step = (u32)(slot + 1) | (u32)(phase & 0xFF) << 8 | did << 16;
    qa_words();
    if (static_cast<s32>(wrestler.state()) != WALK_IN) walk_end(slot);
}

// Returns the FOLLOW PLAYERS (Royal Rumble) or OUTSIDE FOCUS CAMERA framing bitmask when active,
// or falls back to the stock all-wrestlers framing set.
s32 rrcam_framing_mask(s32 arg0) {
    gpr out = 0;
    if (try_follow_framing(out)) {
        return static_cast<s32>(out);
    }
    const s32 stock = native::orig_camera_framing_mask(arg0);
    if (const u32 focused = outside_focus_set(static_cast<u32>(stock)); focused != 0u) {
        return static_cast<s32>(focused);
    }
    return stock;
}

// Filters special-shot cue eligibility when OUTSIDE FOCUS CAMERA is active so distant CPUs in the ring
// cannot hijack the camera away from the player's ramp/outside fight.
s32 rrcam_outside_focus_mask(s32 base_mask) {
    const u32 focused = outside_focus_set(static_cast<u32>(base_mask));
    return focused != 0u ? static_cast<s32>(focused) : base_mask;
}

// Native override of match_camera_keep_all_in_view (func_800E28C0): writes the FOLLOW PLAYERS framing bitmask
// into guest register a3 (r7) during Royal Rumbles, or falls back to the stock all-wrestlers framing set.
void rrcam_framing_set_a3(recomp_context* ctx, s32 arg0) {
    ctx->r7 = static_cast<gpr>(static_cast<int64_t>(rrcam_framing_mask(arg0)));
}

// Native override of frame_camera_on_men (func_800E30D8): writes the FOLLOW PLAYERS framing bitmask into
// guest register a0 (r4) during Royal Rumbles, or falls back to the stock all-wrestlers framing set.
void rrcam_framing_set_a0(recomp_context* ctx, s32 arg0) {
    ctx->r4 = static_cast<gpr>(static_cast<int64_t>(rrcam_framing_mask(arg0)));
}

}  // namespace native
