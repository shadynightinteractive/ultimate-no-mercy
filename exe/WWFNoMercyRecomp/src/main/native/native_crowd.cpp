// native_crowd.cpp -- No Mercy's own match events for the WWE '13 crowd's reactions (wwe13crowd step 5, 2026-11-30): native
// overrides of the game's functions at those events (tools/lift/native_overrides.json; docs/DEVELOPING.md "Changing the game
// natively"). New feature (Ultimate No Mercy).
//
// An arena made from the player's WWE '13 disc has WWE '13's crowd in its stands (src/main/wwe13/wwe13_stands.h), and that
// crowd reacts as WWE '13's does: through WWE '13's own calls (crowd level, reaction, burst). No Mercy decides for itself when
// its crowd reacts; these are the game's own functions at those moments. Each override runs the game's original first, with the
// same arguments, unchanged, then tells the crowd (src/main/wwe13/wwe13_cheer.h has what each event becomes). It reads the
// game's memory and writes none of it, and changes nothing the original does or returns; with no stands running (every No Mercy
// arena) it does nothing more than the original.
//
//   play_crowd_cue (func_80017568)          a crowd cue: the animations' crowd moments (their sound events 0x45-0x58 through
//                                           play_wrestler_sound), the entrance pop (0x4F, the entrance scene), 0 the ambient
//                                           loop only
//   award_move_spirit (func_8011CF9C)       a landed move or taunt: its excitement, the move record's byte 7 as the holder's
//                                           copy has it (+0x327, the spirit it gives the attacker -- No Mercy's own "how big
//                                           was that"), and whether the attacker's SPECIAL! is ready (+0xEE bit 2: No Mercy's
//                                           finisher window, the state its special moves need)
//   add_to_spirit (func_8011D05C)           SPECIAL lit: the man's +0xEE bit 1 set by this call (spirit reaching 100)
//   show_hud_message_801448E4 (func_800E14C8)  the near fall: the HUD's message at a kick-out at two (run_pin_count) or a
//                                           partner's save (state 166), when the game puts it up (the HUD's message 0x80158E90
//                                           was free and is now 0x801448E4)
//   show_rope_break_message (func_800E14A8) the rope break, when the game puts its message up (0x801448BC)
//   eliminate_wrestlers (rw_80118A20)       the match's end: the result put up by this call (0x801594D0 0 -> set: the match
//                                           over bit 0x800A10EC & 0x400, note_match_end_reason); a winner when the first
//                                           slot of its winners list isn't -1
//   play_entrance_music (func_8010B5BC)     a man's entrance: the entrance's step 0x800A872C reaching his song's start (steps 3,
//                                           9, 15, 21); (step 12) the entrant 0x80133B94 (0-3) and his Superstar from the
//                                           entrants' table (0x8053BCA0 in the six-man layout): his crowd sign put up
//   unpack_match_movesets (func_80114348)   (step 12) the match's men set up (set_up_match_memory): each slot's Superstar
//                                           (0x80187CF0, s16, -1 none; the slot count the six-man engine keeps in gp, as the
//                                           original reads it), who he is (arcade_wrestlers_identity): the crowd's signs chosen
//                                           for them (wwe13_signs.h); the match's end puts the winner's sign up
// (Not a cue: the near fall's own sound 0x49 from run_pin_count is played straight (play_wrestler_sound under 0x100), not
//  through play_crowd_cue; the animations' cue 0x49 is an ordinary crowd moment -- tools/wwe13/nm_cues.py, the census.)
//
// The events, with WCW_QA_STATE, go to the log as "[crowd] event <clock> <name> <values>" (tools/wwe13/cheer.py --log replays
// them through the twin and checks the calls and the motions the game made).
#include <cstdio>
#include <cstdlib>
#include "lifted_overrides.h"
#include "native_direct_call.h"
#include "native_logic_rumble.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"

bool arcade_arenas_no_stage();
#include "nm_views.h"
#include <string>
#include <vector>
#include "../wwe13/wwe13_cheer.h"
#include "../wwe13/wwe13_signs.h"

wwe13_cheer::Cheer* arcade_view_cheer();                                 // (arcade_view.cpp: null with no stands running)
void arcade_view_signs_men(const std::vector<wwe13_signs::Man>& men, bool partial, bool stage_load = false);   // ([step 12] arcade_view.cpp: the crowd's signs)
void arcade_view_signs_focus(int slot);
bool arcade_wrestlers_identity(uint32_t id, std::string& person, std::string& sid, std::string& game);   // (arcade_wrestlers.cpp)

namespace {

constexpr u32 REC_BASE = nm::addr::wrestler_records;
constexpr u32 REC_SIZE = nm::consts::RecordSize::kWrestler;
constexpr u32 CAP = static_cast<u32>(nm::consts::Slots::kMaxWideSlots);
static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler);
constexpr int EXCITEMENT = 0x327;
constexpr u8 SPECIAL_LIT = 2u;
constexpr u8 SPECIAL_READY = nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04;
std::vector<std::pair<s32, u32>> men_ids;      // ([step 12] the match's men as set up: slot, Superstar)

const bool qa = std::getenv("WCW_QA_STATE") != nullptr;
s32 last_step = -1;

// Returns true if `r` points to the start of a valid aligned wrestler record slot in RDRAM.
bool is_record(u32 r) { return r >= REC_BASE && r < REC_BASE + REC_SIZE * CAP && (r - REC_BASE) % REC_SIZE == 0; }

// Logs a timestamped crowd reaction event to stderr when QA diagnostic logging is enabled.
void say(wwe13_cheer::Cheer* c, const char* name, int a = 0, int b = 0) {
    if (qa) std::fprintf(stderr, "[crowd] event %d %s %d %d\n", c->clock(), name, a, b);
}

}  // namespace

namespace native {

// [step 12] the match's men: the original first, unchanged; then who each slot's man is, for the crowd's signs
void crowd_unpack_match_movesets(void) {
    const s32 count = nm_slot_count();               // (the six-man engine's slot count, in gp: what the original reads)
    native::orig_unpack_match_movesets();
    men_ids.clear();
    std::vector<wwe13_signs::Man> men;
    for (s32 s = 0; s < count && s < (s32)CAP; s++) {
        const u16 id = nm::ptr<u16>(nm::addr::match_memory_slot_superstars)[s];
        if (id == nm::consts::Slots::kEmptySuperstar) continue;
        men_ids.push_back({ s, id });
        wwe13_signs::Man m;
        m.slot = s;
        (void)arcade_wrestlers_identity(id, m.person, m.sid, m.game);
        men.push_back(m);
    }
    if (qa) {
        std::fprintf(stderr, "[crowd] the match's men:");
        for (const auto& m : men) std::fprintf(stderr, " slot %d %s (%s, %s);", m.slot, m.sid.c_str(), m.person.c_str(), m.game.c_str());
        std::fprintf(stderr, "\n");
    }
    arcade_view_signs_men(men, false);
}

// [step 12] the match's men before No Mercy sets the match up (its entrances come first): the match slots' Superstars as the menus
// put them (match_slot_superstars 0x8053BCA0, slots 0-3, -1 empty), read when the arena's crowd is built
// (native_arena_build.cpp), so the signs are chosen at the stage's load as WWE '13 chooses them and the entrances can put theirs
// up; the match's set-up (above) completes them where it has more men. stage_load: the crowd's build at the arena's load (a new
// match: chosen again, whoever the men are); not at its rebuild in place (the same match: the entrances' end)
void crowd_men_from_slots(bool stage_load) {
    std::vector<wwe13_signs::Man> men;
    for (u32 s = 0; s < 4; s++) {
        const u32 id = nm::ptr<u32>(nm::addr::match_slot_superstars)[static_cast<s32>(s)] & 0xFFFFu;
        if (id == nm::consts::Slots::kEmptySuperstar || id == 0) continue;
        wwe13_signs::Man m;
        m.slot = (int)s;
        (void)arcade_wrestlers_identity(id, m.person, m.sid, m.game);
        men.push_back(m);
    }
    if (qa) {
        std::fprintf(stderr, "[crowd] the match slots' men:");
        for (const auto& m : men) std::fprintf(stderr, " slot %d %s;", m.slot, m.sid.c_str());
        std::fprintf(stderr, "\n");
    }
    men_ids.clear();
    for (const auto& m : men) men_ids.push_back({ m.slot, nm::ptr<u32>(nm::addr::match_slot_superstars)[m.slot] & 0xFFFFu });
    arcade_view_signs_men(men, true, stage_load);
}

// Runs WWF No Mercy's crowd sound cue and forwards positive cue IDs to the interactive stands cheer controller.
void crowd_cue(s32 cue) {
    native::orig_play_crowd_cue(cue);
    if (wwe13_cheer::Cheer* c = arcade_view_cheer(); c && (s16)cue > 0) { say(c, "cue", (s16)cue); c->cue((s16)cue); }
}

// Called directly when an audible soundtrack crowd cheer/pop plays so visual reactions sync 1:1 with audio.
void crowd_audio_cheer(int level, int sound_id) {
    if (wwe13_cheer::Cheer* c = arcade_view_cheer()) {
        say(c, "audio_cheer", level, sound_id);
        c->audio_cheer(level);
    }
}

// Samples a landed move's spirit excitement and attacker SPECIAL-ready state, awards stock spirit, and notifies the crowd controller.
void crowd_move(P<void> attacker, P<void> man, P<void> holder) {
    wwe13_cheer::Cheer* c = arcade_view_cheer();
    int e = 0, ready = 0;
    if (c) {                                       // (what the original reads, as it reads it)
        e = static_cast<s8>(static_cast<u8>(nm::view::WrestlerView(holder).taken_rec_byte(static_cast<u32>(EXCITEMENT - 0x320))));
        ready = is_record(attacker.a) && (static_cast<u8>(nm::view::WrestlerView(attacker).meter_flags()) & SPECIAL_READY) ? 1 : 0;
    }
    native::orig_award_move_spirit(attacker, man, holder);
    if (is_record(attacker.a) && is_record(man.a)) {
        const nm::view::WrestlerView atk(attacker);
        const nm::view::WrestlerView vic(man);
        const bool spec_active = (static_cast<u8>(atk.meter_flags()) & SPECIAL_READY) != 0u;
        const s16 mv_idx = static_cast<s16>(atk.move_index());
        const u16 f8c = static_cast<u16>(atk.flags_8c());
        const bool is_spec_idx =
            (mv_idx == 0x5E || mv_idx == 0x5F || mv_idx == 0x93 || mv_idx == 0x97 ||
             mv_idx == 0x101 || mv_idx == 0x106 || mv_idx == 0x113);
        const bool is_spec_move =
            ((f8c & 4u) != 0u) ||
            ((f8c & 2u) != 0u) ||
            (spec_active && is_spec_idx);
        native::logic_rr_on_move_hit(static_cast<s32>(atk.slot()), static_cast<s32>(vic.slot()), is_spec_move ? 1 : 0);
    }
    if (c) { say(c, "move", e, ready); c->move(e, ready != 0); }
}

// Adjusts a wrestler's spirit meter and triggers a crowd SPECIAL cheer whenever the call lights the SPECIAL flag.
void crowd_add_to_spirit(P<void> wrestler, s32 amount) {
    wwe13_cheer::Cheer* c = is_record(wrestler.a) ? arcade_view_cheer() : nullptr;
    const nm::view::WrestlerView wv(wrestler);
    const u8 before = c ? static_cast<u8>(wv.meter_flags()) : 0u;
    native::orig_add_to_spirit(wrestler, amount);
    if (c && !(before & SPECIAL_LIT) && (static_cast<u8>(wv.meter_flags()) & SPECIAL_LIT)) { say(c, "special"); c->special(); }
}

// Queues the HUD near-fall banner and triggers a crowd near-fall reaction when the banner newly appears.
void crowd_near_fall(void) {
    const u32 before = static_cast<u32>(static_cast<s32>(nm::hud_message()));
    native::orig_show_hud_message_801448E4();
    wwe13_cheer::Cheer* c = arcade_view_cheer();
    if (c && before == 0u && static_cast<u32>(static_cast<s32>(nm::hud_message())) == nm::addr::hud_message_near_fall) { say(c, "near_fall"); c->near_fall(); }
}

// Queues the HUD rope-break banner and triggers a crowd rope-break reaction when the banner newly appears.
void crowd_rope_break(void) {
    const u32 before = static_cast<u32>(static_cast<s32>(nm::hud_message()));
    native::orig_show_rope_break_message();
    wwe13_cheer::Cheer* c = arcade_view_cheer();
    if (c && before == 0u && static_cast<u32>(static_cast<s32>(nm::hud_message())) == nm::addr::hud_rope_break_message) { say(c, "rope_break"); c->rope_break(); }
}

// Runs wrestler elimination and, when the match result flag transitions to set, triggers the match-end crowd reaction and winner's crowd sign.
void crowd_match_end_native(const s32* winners, const s32* losers, s32 how, s32 tally) {
    const s16 up = nm::result_up();
    const s32 first = winners ? winners[0] : nm::consts::Slots::kNoSlot;
    native::orig_eliminate_wrestlers_native(winners, losers, how, tally);
    wwe13_cheer::Cheer* c = arcade_view_cheer();
    if (!c || up != 0 || static_cast<s16>(nm::result_up()) == 0) return;
    const bool w = first >= 0 && first < (s32)CAP;
    say(c, "end", w ? 1 : 0);
    c->end(w);
    if (w) arcade_view_signs_focus(first);           // ([step 12] 8032126C at the match's end: the winner's sign)
}

// Runs wrestler elimination and, when the match result flag transitions to set, triggers the match-end crowd reaction and winner's crowd sign.
void crowd_match_end(s32 winners, s32 losers, s32 how, s32 tally) {
    const s16 up = nm::result_up();
    const s32 first = winners ? static_cast<s32>(nm::ref<s32>(static_cast<u32>(winners))) : nm::consts::Slots::kNoSlot;      // (the original reads it too)
    native::orig_eliminate_wrestlers(winners, losers, how, tally);
    wwe13_cheer::Cheer* c = arcade_view_cheer();
    if (!c || up != 0 || static_cast<s16>(nm::result_up()) == 0) return;
    const bool w = first >= 0 && first < (s32)CAP;
    say(c, "end", w ? 1 : 0);
    c->end(w);
    if (w) arcade_view_signs_focus(first);           // ([step 12] 8032126C at the match's end: the winner's sign)
}

// Plays entrance music and, on entrant music-start sequence steps (3, 9, 15, 21), triggers the crowd entrance pop and raises the entrant's sign.
void crowd_entrance_music(void) {
    native::orig_play_entrance_music();
    const s32 step = nm::front_end_sequence();
    if (step == last_step) return;
    last_step = step;
    wwe13_cheer::Cheer* c = arcade_view_cheer();
    const bool is_music_step = (step == 3 || step == 9 || step == 15 || step == 21);
    const bool is_nostage_walk_step = arcade_arenas_no_stage() && (step == 6 || step == 12 || step == 18 || step == 24);
    if (!c || (!is_music_step && !is_nostage_walk_step)) return;
    say(c, "entrance", step);
    c->entrance();
    // ([step 12] 8032126C at his entrance: his sign put up, by his match slot)
    const s32 who = nm::entering_entrant();
    if (who < 0 || who > 3) return;
    const u32 id = nm::ptr<u32>(nm::addr::match_slot_superstars)[who] & 0xFFFFu;
    for (const auto& [slot, sid] : men_ids) if (sid == id) { arcade_view_signs_focus(slot); break; }
}

// Synchronized peak crowd & sign eruption for a turnbuckle arm-raise gesture (e.g. Stone Cold's 4 corners).
void crowd_2d_salute_pop(s32 ticks);
void crowd_corner_salute(void) {
    if (wwe13_cheer::Cheer* c = arcade_view_cheer()) {
        say(c, "salute", 1);
        c->corner_salute();
    }
    crowd_2d_salute_pop(45);
    native::orig_play_crowd_cue(0x4F);
}

}  // namespace native
