// wwe13_cheer -- the WWE '13 crowd's reactions to No Mercy's own match events (wwe13crowd step 5, 2026-11-30).
//
// WWE '13's crowd is driven by four calls into its CAudienceExciteManager (ported in wwe13_excite): the start of a match (the
// two sides' star values), the crowd level (whom the crowd is on, 1..7), a reaction (kind, repeats, share of the crowd) and a
// burst (on / off). WWE '13 makes those calls from its own data, keyed to its own moves and presentation, so they cannot be
// ported as they are. No Mercy decides for itself when its crowd reacts -- its animations' crowd cues, each landed move's
// excitement (the spirit it gives), SPECIAL lit, the near fall, the rope break, the match's end, each man's entrance -- and the
// game's own functions at those points are taken over natively (native/native_crowd.cpp: each runs the game's original first,
// unchanged, and writes nothing of the game's). This module turns each such event into the WWE '13 call(s) below. Where a value
// is WWE '13's it says PORT and the address (main.dol); where it is ours it says DESIGN.
//
//   event (No Mercy's own point)                  WWE '13 call(s)
//   crowd cue > 0 (an animation's crowd moment,   a "spot": burst(0) now, burst(1) 9 updates later (WWE '13's own spacing, seen
//     the entrance pop 0x4F; play_crowd_cue)        in its traced exhibition). DESIGN: a cue while a spot's burst(1) is still to
//                                                   come joins that spot (its burst(0) would undo the spot's own burst(1))
//   near fall (the HUD's kick-out message)        reaction(3, 2, 40): WWE '13's commonest big reaction in its trace
//   landed move, excitement 5-7                   reaction(1, 0, 30)
//   landed move, excitement 8-10                  reaction(2, 1, 40)
//   landed move, 11-15, or 8+ with SPECIAL!       burst(1) + reaction(3, 2, 100): the whole crowd (No Mercy's SPECIAL! state is
//     ready (the finisher window)                   its own finisher window: the special moves need it)
//   SPECIAL lit for a man                         reaction(2, 1, 40) + the crowd level of that man
//   rope break                                    reaction(1, 0, 20)
//   the match's end                               burst(1) + reaction(3, 2, 100) + the crowd level of the winner (none: 2,
//                                                   WWE '13's calm constant, 803214EC)
//   a man's entrance                              the crowd level of that man (803214EC at a presentation change, he the focus)
// The values (kinds 1-3, repeats 0-2, shares 20-40 / 100) are the ranges WWE '13 itself sends (its exhibition trace and its
// AUDE/CTRL rule records); nothing here is tuned to a look.
//
// Every man has the same star value for now, NEUTRAL_STAR (70: the mean WWE '13 computed for its traced exhibition, 8011474C).
// Per-wrestler star values (and faces / heels) are a later item. So:
//   - the start (Stands::built) is WWE '13's start (80113DA8) with both sides' values 70;
//   - a man's crowd level is PORT of 80321448(-1): his tier by 803210D4 (2 at a value of 16 or more, 1 at 12 or more) + 1 --
//     for 70, level 3, the hot crowd WWE '13 itself gives every man of its (its thresholds sit below its whole 0-100 scale).
#pragma once
#include <vector>

namespace wwe13_cheer {

constexpr int SPOT_DELAY = 9;          // a spot's burst(1), this many updates after its burst(0) (WWE '13's trace)
constexpr int LEVEL_COOLDOWN = 360;    // minimum updates (~12s at 30 Hz) between event-driven crowd_level rotations
constexpr int NEUTRAL_STAR = 70;       // every man's star value for now (above)

int tier(int star);                    // PORT 803210D4
int crowd_level(int star);             // PORT 80321448(-1): tier + 1 (no heels for now: 8032116C's flip not taken)

// One of WWE '13's calls as the crowd's chooser takes it (wwe13_excite::Excite).
enum Op : int { REACTION = 1, BURST = 2, LEVEL = 3, HEAT = 4, SALUTE = 5 };
// One call: its op and up to three arguments.
struct Call { int op = 0, a = 0, b = 0, c = 0; };

// Dynamic TV-broadcast crowd excitement controller.
// Tracks a 0..100 heat meter mapped to 4 tiers (0 = Calm watching / signs down, 1 = Engaged / 1 sign group,
// 2 = Hyped / 2 sign groups, 3 = Peak eruption / 4 sign groups). Ordinary strikes keep the crowd relaxed;
// big moments (entrances, run-ins, big moves, specials, finishers, weapons, table breaks, aerials, near falls,
// eliminations, match finishes) spike the crowd and raise signs, then naturally cool back down over lulls.
class Cheer {
public:
    void reset();                               // the crowd started again (Stands::built) -> Calm tier 0
    void match_start();                         // opening bell: trim any lingering entrance hold so calm settles
    // Match events in:
    void cue(int cue);
    void audio_cheer(int level);                // synced directly to audible soundtrack crowd cheers (1=mild, 2=strong, 3=roar)
    void near_fall();
    void pin_two();
    void move(int excitement, bool special_ready);
    void big_move();
    void finisher();
    void special();
    void aerial();
    void top_rope();
    void weapon_hit(bool heavy);
    void table_break();
    void taunt();
    void reversal();
    void comeback();
    void rope_break();
    void run_in();
    void elimination();
    void end(bool winner);                      // false: no winner (a draw, a stopped match)
    void entrance();
    void corner_salute();                       // synchronized peak crowd/sign arm-raise pop (e.g. Austin 4-corner salute)
    std::vector<Call> due();                    // one update (30 Hz): decay heat, emit tier/reaction calls, advance clock
    int clock() const { return clock_; }
    int heat_tier() const { return tier_; }
    float heat() const { return heat_; }
private:
    void at(int delay, int op, int a, int b = 0, int c = 0);
    void boost(float delta, float floor_val, int hold_ticks);
    void sync_tier(bool immediate);
    static int tier_for(float h);
    struct Q { int due; Call call; };
    std::vector<Q> q_;
    int clock_ = 0;
    int spot_ = -1;                             // the clock a pending spot's burst(1) is due at (-1: none)
    int last_level_ = 0;                        // the clock the last LEVEL/HEAT call was queued at
    float heat_ = 10.0f;
    int tier_ = 0;
    int hold_ticks_ = 0;
    int drop_cool_ = 0;
    int last_near_fall_ = -1000;
    int last_end_ = -1000;
    int last_big_move_ = -1000;
    int last_finisher_ = -1000;
    int last_audio_cheer_ = -1000;
};

}  // namespace wwe13_cheer
