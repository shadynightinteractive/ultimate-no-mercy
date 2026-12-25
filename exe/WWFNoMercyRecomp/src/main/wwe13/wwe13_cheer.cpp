// wwe13_cheer -- see wwe13_cheer.h. Its developer twin is tools/wwe13/cheer.py.
#include "wwe13_cheer.h"
#include <algorithm>

namespace wwe13_cheer {

namespace {
constexpr float kBaseHeat = 10.0f;
constexpr float kTier1 = 28.0f;   // Engaged (a few fans clap, 1 sign group)
constexpr float kTier2 = 56.0f;   // Hyped (half arena standing/cheering, 2 sign groups)
constexpr float kTier3 = 82.0f;   // Peak eruption (everyone up, 4 sign groups)
}  // namespace

// The tier of a star rating: 0 below 12, 1 from 12, 2 from 16.
int tier(int star) { return star >= 16 ? 2 : star >= 12 ? 1 : 0; }

// The crowd level that goes with a star rating: its tier plus one.
int crowd_level(int star) { return tier(star) + 1; }

int Cheer::tier_for(float h) {
    if (h >= kTier3) return 3;
    if (h >= kTier2) return 2;
    if (h >= kTier1) return 1;
    return 0;
}

// Starts a match afresh in Calm watching mode (tier 0, signs down) so the crowd
// only erupts when entrances or big match moments call for it.
void Cheer::reset() {
    q_.clear();
    clock_ = 0;
    spot_ = -1;
    last_level_ = 0;
    heat_ = kBaseHeat;
    tier_ = 0;
    hold_ticks_ = 0;
    drop_cool_ = 0;
    last_near_fall_ = -1000;
    last_end_ = -1000;
    last_big_move_ = -1000;
    last_finisher_ = -1000;
    last_audio_cheer_ = -1000;
    at(0, HEAT, 0, 1);  // immediate Calm tier 0 (mostly seated watching + occasional seated sign)
}

void Cheer::match_start() {
    // After entrances finish and the opening bell rings, let any lingering entrance
    // hype taper off quickly into calm match watching.
    if (hold_ticks_ > 45) hold_ticks_ = 45;
}

// Queues a call to the crowd (an operation and up to three arguments) for
// "delay" ticks from now.
void Cheer::at(int delay, int op, int a, int b, int c) { q_.push_back({ clock_ + delay, Call{ op, a, b, c } }); }

void Cheer::sync_tier(bool immediate) {
    const int want = tier_for(heat_);
    if (want > tier_) {
        tier_ = want;
        drop_cool_ = 60;  // hold at least ~2s before stepping down a tier
        at(0, HEAT, tier_, 1);
        last_level_ = clock_;
    } else if (want < tier_ && (immediate || drop_cool_ <= 0)) {
        tier_ = want;
        drop_cool_ = 45;
        at(0, HEAT, tier_, immediate ? 1 : 0);
        last_level_ = clock_;
    }
}

void Cheer::boost(float delta, float floor_val, int hold_ticks) {
    heat_ = std::min(100.0f, std::max(heat_ + delta, floor_val));
    if (hold_ticks > hold_ticks_) hold_ticks_ = hold_ticks;
    sync_tier(false);
}

// A crowd sound cue from an animation: only the entrance pop (0x4F) erupts the crowd.
// Ordinary animation cues (0x45..0x4A) fire during routine lockups/punches and must not
// keep a quiet match permanently hyped.
void Cheer::cue(int cue) {
    if (cue == 0x4F) {
        entrance();
    }
}

// Fired directly whenever an audible crowd cheer/pop plays in the soundtrack (orig_play_crowd_cue,
// gce_play_wrestler_sound pin counts/kickout pops, Rumble buzzer), keeping visual reactions 1:1 with audio.
void Cheer::audio_cheer(int level) {
    if (level <= 0) return;
    if (level < 3 && (clock_ - last_audio_cheer_) < 18) return;
    last_audio_cheer_ = clock_;
    if (level >= 3) {
        boost(40.0f, 86.0f, 75);
        at(0, BURST, 1);
        at(0, REACTION, 3, 2, 95);
    } else if (level == 2) {
        // Moderate soundtrack cheer pop: seated fans clap/react cleanly in place without forcing
        // the entire arena into standing wild eruptions on routine slams.
        boost(12.0f, 30.0f, 35);
        at(0, REACTION, 1, 1, 50);
    } else {
        // Mild audio cheer/gasp: brief seated clap in sync with the soundtrack while remaining calm.
        boost(5.0f, 16.0f, 20);
        at(0, REACTION, 1, 1, 35);
    }
}

// Kick-out at 2 / near fall: massive peak pop!
void Cheer::near_fall() {
    if (clock_ - last_near_fall_ < 45) return;
    last_near_fall_ = clock_;
    boost(45.0f, 92.0f, 95);
    at(0, BURST, 1);
    at(0, REACTION, 3, 2, 85);
}

// Referee counts 2 during a pin: crowd rises in suspense!
void Cheer::pin_two() {
    boost(26.0f, 64.0f, 60);
    at(0, REACTION, 2, 1, 50);
}

// A landed move from No Mercy's spirit table:
//   - ordinary strikes/grapples (e < 8): tiny nudge only (no burst, no signs, stays calm!)
//   - big moves (8..10): hyped reaction
//   - finishers / SPECIAL-ready heavy moves (e >= 11 or special_ready && e >= 8): peak eruption
void Cheer::move(int e, bool special_ready) {
    if (e >= 11 || (special_ready && e >= 8)) {
        finisher();
    } else if (e >= 8) {
        big_move();
    } else if (e >= 5) {
        boost(4.0f, 0.0f, 0);
    } else if (e > 0) {
        boost(2.0f, 0.0f, 0);
    }
}

void Cheer::big_move() {
    if (clock_ - last_big_move_ < 25) return;
    last_big_move_ = clock_;
    boost(28.0f, 60.0f, 70);
    at(0, REACTION, 2, 1, 45);
}

void Cheer::finisher() {
    if (clock_ - last_finisher_ < 30) return;
    last_finisher_ = clock_;
    boost(50.0f, 95.0f, 110);
    at(0, BURST, 1);
    at(0, REACTION, 3, 2, 100);
}

// SPECIAL meter lit: crowd gets hyped waiting for the finisher!
void Cheer::special() {
    boost(34.0f, 68.0f, 80);
    at(0, REACTION, 2, 1, 60);
}

void Cheer::top_rope() {
    boost(20.0f, 58.0f, 55);
    at(0, REACTION, 1, 1, 40);
}

void Cheer::aerial() {
    boost(36.0f, 76.0f, 80);
    at(0, REACTION, 2, 1, 70);
}

void Cheer::weapon_hit(bool heavy) {
    if (heavy) {
        boost(42.0f, 86.0f, 90);
        at(0, BURST, 1);
        at(0, REACTION, 3, 2, 85);
    } else {
        boost(32.0f, 68.0f, 75);
        at(0, REACTION, 2, 1, 65);
    }
}

void Cheer::table_break() {
    boost(55.0f, 96.0f, 130);
    at(0, BURST, 1);
    at(0, REACTION, 3, 2, 100);
}

void Cheer::taunt() {
    boost(16.0f, 34.0f, 45);
    at(0, REACTION, 1, 1, 30);
}

void Cheer::reversal() {
    boost(18.0f, 36.0f, 45);
    at(0, REACTION, 1, 1, 35);
}

void Cheer::comeback() {
    boost(30.0f, 64.0f, 75);
    at(0, REACTION, 2, 1, 55);
}

void Cheer::rope_break() {
    boost(14.0f, 32.0f, 35);
    at(0, REACTION, 1, 1, 25);
}

void Cheer::run_in() {
    boost(48.0f, 90.0f, 135);
    at(0, BURST, 1);
    at(0, REACTION, 3, 2, 90);
}

void Cheer::elimination() {
    boost(46.0f, 88.0f, 110);
    at(0, BURST, 1);
    at(0, REACTION, 3, 2, 90);
}

// Match end: huge celebration sustained through the victory pose.
void Cheer::end(bool winner) {
    if (clock_ - last_end_ < 60) return;
    last_end_ = clock_;
    if (winner) {
        boost(60.0f, 98.0f, 450);
        at(0, BURST, 1);
        at(0, REACTION, 3, 2, 100);
    } else {
        boost(30.0f, 62.0f, 180);
        at(0, REACTION, 2, 1, 60);
    }
}

// Entrance: crowd rises, cheers, and raises signs for the superstar walking out!
void Cheer::entrance() {
    boost(55.0f, 92.0f, 180);
    at(0, BURST, 1);
    at(0, REACTION, 3, 2, 85);
}

// Synchronized peak arm-raise & sign pop (triggered once per turnbuckle corner gesture, e.g. Stone Cold's 4 corners).
void Cheer::corner_salute() {
    boost(45.0f, 98.0f, 75);
    at(0, SALUTE, 1);
}

// Advances the broadcast heat meter, cools down during lulls, returns calls due now, and advances clock.
std::vector<Call> Cheer::due() {
    if (hold_ticks_ > 0) {
        hold_ticks_--;
    } else if (heat_ > kBaseHeat) {
        float decay = 0.24f;
        if (heat_ >= kTier3) decay = 0.38f;
        else if (heat_ >= kTier2) decay = 0.32f;
        else if (heat_ >= kTier1) decay = 0.28f;
        heat_ = std::max(kBaseHeat, heat_ - decay);
    }
    if (drop_cool_ > 0) drop_cool_--;
    sync_tier(false);

    std::vector<Call> out;
    std::vector<Q> rest;
    for (const Q& x : q_) (x.due <= clock_ ? out.push_back(x.call) : rest.push_back(x));
    q_.swap(rest);
    clock_++;
    return out;
}

}  // namespace wwe13_cheer
