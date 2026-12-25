// wwe13_excite -- WWE '13's (Wii) crowd motion chooser, ported (wwe13crowd step 4a, 2026-11-30).
//
// Which motion each of the six audience bodies plays is chosen by WWE '13's CAudienceExciteManager (main.dol 80113518 ..
// 80115C70). This is that code, function for function, with WWE '13's own random numbers (its four 256-byte tables made by
// its linear congruential generator from one seed byte, 80113518, and the generator itself where the game calls it):
//   - a body replays its motion past its end; the motion's blocks count the plays (command 7, 80735E58) and loop (command 1,
//     807348C8: see wwe13_motion); bodies() is that walk, one block a body an update (80104C60 -> 80102778);
//   - update() is the manager's exhibition update (mode 1, 80115098): a body that has played its motion past the limit
//     (8011363C / 80113F84) moves on -- a pending reaction starts, a repeated one plays again until its count runs out,
//     then the idle motion comes back;
//   - the match calls in: reaction() (8011AC14 / 8011AB78 -> 80115628), burst() (8011AB24 -> 80115480), crowd_level()
//     (80321448 -> 80115268); start() is the start of a match (80113DA8: the tables made again, the idle categories by the
//     excitement level of the two sides' values, 801145A0 with the disc's AUDE/CTRL table).
// The game's data -- the AUDE/CTRL table (audience.pac), the crowd-level table 80876B7C and the seed table 80862E30
// (main.dol) -- is read from the player's own disc; nothing of it is in this file or in git.
// Proved against WWE '13 itself: a whole Raw '98 exhibition traced in an emulator (every call in, every motion set, every play
// counted) gives the same 99 motion sets and 123 plays (tools/wwe13/excite.py --trace), and the four random tables equal WWE
// '13's; this C++ equals the twin tools/wwe13/excite.py (test/wwe13_excite_test.cpp).
#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "wwe13_motion.h"

namespace wwe13_excite {

// The tables the manager reads; read_tables fills them.
struct Tables {
    std::array<int, 4> thr_a{}, thr_b{};        // AUDE/CTRL chunk 0 (the manager's +0x4C): the sides' value thresholds
    std::array<uint8_t, 16> level{};            // +0x54: the excitement level by the two thresholds' places
    std::vector<uint8_t> cats;                  // +0x64: the idle categories' counts, 5 a level
    std::array<uint8_t, 35> crowd{};            // 80876B7C: 80115268's categories per crowd level, 5 a level
    std::array<uint8_t, 256> seed{};            // 80862E30: the table 80017F88 reads the seed byte from
};
// From the player's main.dol and the disc's audience.pac. False (with why) when they aren't WWE '13 USA's.
bool read_tables(const std::vector<uint8_t>& dol, const std::vector<uint8_t>& audience_pac, Tables& t, std::string& why);

struct Rng {                                    // 80113518 .. 801136C4
    uint32_t seed = 1;                          // 0x808E5BF8
    std::array<std::array<uint8_t, 256>, 4> t{};    // 0x808F8E20 / 8F20 / 9020 / 9120
    std::array<uint8_t, 4> c{};                 // their byte counters 0x808E96D4..D7
    int32_t lcg();                              // 801134B4
    int32_t lcg256();                           // 801134E8
    void make(uint8_t seed_byte);               // 80113518
    uint8_t next(int k);                        // 80115CC8 (1), 801136A8 (2), 801136C4 (3)
};

struct Body {                                   // an audience entry's motion fields
    int id = 0, sub = 0, a = 0;
    int count = 0;                              // +0x160 plays of the motion
    int frame = 0;                              // +0xE0 (2 an update)
    int r460 = 0;                               // +0x460 (the sub of a repeated reaction, 801197E4)
    const wwe13_motion::Motion* motion = nullptr;
};

struct Ctl {                                    // the controller of a body (the stage manager's +0x40 + 4i)
    int st = 0, idle = 0, react = 0, saved = 0, n = 0;   // +0x26 state, +0x2C, +0x2E, +0x30, +0x34
    int x28 = 0;
};

// A motion set, noted: at which tick, for which body, which motion (id, sub).
struct Set { int tick, body, id, sub; };

// The manager, ported: WWE '13's four calls in, each body's motion out.
class Excite {
public:
    // find: the bank's motion of (id, sub, a), or null.
    Excite(const Tables& t, std::function<const wwe13_motion::Motion*(int, int, int)> find);
    int start(int seed_counter, int side_a, int side_b);   // returns the seed counter after it
    // The manager's own steps (bodies, update), then three of the four calls (start is the first).
    void bodies();
    void update();
    void reaction(int kind, int param, int pct);
    void burst(int flag);
    void crowd_level(int lv);
    // TV-broadcast dynamic heat tier (0 = calm watching / signs down, 1 = engaged / 1 sign group,
    // 2 = hyped / 2 sign groups, 3 = peak eruption / 4 sign groups). When immediate is false (cooling
    // down), bodies currently holding a sign finish their current cheer loop before settling down.
    void heat_level(int tier, bool immediate);
    // Synchronized peak crowd eruption: immediately triggers all 6 bodies (hands raised 14005 + sign groups 14007)
    // from frame 0, then lets each body settle naturally back into normal crowd behavior.
    void salute_pop();

    std::array<Body, 6> body;
    std::array<Ctl, 6> ctl;
    Rng rng;
    int tick = 0, game_mode = 5;
    // Optional sign-group targeting (0 = pure WWE '13 chooser): bit i set => ringside group i has sign holders;
    // crowd_level() keeps sign categories (3/4 -> 14007/14006) on sign-bearing groups and raises active sign groups to min_sign_groups.
    uint8_t sign_mask = 0;
    int min_sign_groups = 0;
    std::vector<Set> sets;                                     // every motion set (the game restarts that body's Player)
    std::vector<std::pair<int, int>> plays;                    // (tick, body) every play counted
    std::function<void(int body)> on_set;                     // the game's hook: body i's motion was set (from frame 0)

private:
    void set(int i, int id, int sub);
    bool played(Body& b);
    int level(int a, int b);
    void fill_cats(int k);
    void start_body(int i, int cat, bool x28);
    uint8_t& eb(int off) { return mem_[size_t(off - 0x98)]; }  // the manager's bytes +0x98..+0x103
    const Tables& t_;
    std::function<const wwe13_motion::Motion*(int, int, int)> find_;
    std::array<uint8_t, 0x6C> mem_{};
    int x24_ = -1;
    // Dynamic broadcast heat state (used only when heat_level() drives the crowd):
    // - monotonic sign promotion (never strips already-held signs when escalating)
    // - staggered per-body transition queue (breaks lockstep sign raises/lowers)
    // - minimum sign hold time (~4.5s) so signs never flash/clip out prematurely
    bool heat_mode_ = false;
    std::array<int, 6> sign_age_{};
    std::array<int, 6> pend_id_{};
    std::array<int, 6> pend_delay_{};
    std::array<int, 6> lower_id_{};
};

}  // namespace wwe13_excite
