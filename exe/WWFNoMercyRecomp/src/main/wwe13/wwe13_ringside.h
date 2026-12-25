// wwe13_ringside -- WWE '13's (Wii) ringside 3D audience, ported from the game's own code (wwe13crowd, the ringside fans,
// 2026-11-30).
//
// Besides the bowl's cards, WWE '13's CStageAudienceManager seats the front rows round the ring with whole 3D people: the same six
// audience bodies the bowl's 18 pictures are made from (the stage's parts 20000-20005), drawn in full at each seat, posed as the
// body is posed this update (every seat of a body moves together, as in WWE '13). The seats are a stage's text part 21100 (the
// "Haich" -- placement -- file; 21101 / 21102 at WWE '13's thinner crowd levels, not taken: the full crowd always):
//
//   { rows: "%c(%f,%f,%f,%f)" -- a row letter, its first seat's x and z and the step from seat to seat (x, z); ';' a comment }
//   [g] n { the people of body g: "C02" (row C, seat 2) or "C02(b07)" (holding sign 7 when cheering) ...: 3 n of them, the
//           first n wearing picture a, the next n b, the last n c }
//
// What the game does, by address (main.dol, USA):
//   80119928  the file read (its own tokenizer: spaces and tabs dropped, ';' to the line's end a comment), the rows (A-Z, a-z),
//             each group's 3 n members (group 6: 2 n): a member's place is the row's first seat + the seat number x the row's
//             step, at the floor (y 0); "(b NN)" gives it sign NN; any other "(...)" takes it out of the group's draw (WWE '13's
//             WiseAudience, none in these stages); a member listed beyond 3 n is not taken.
//   80102F58  (after the read) each member of groups 0-5 turned to face the ring's centre, its word its distance shade in all
//             three colour bytes (80104024 -> 80102648 -> 801024C4, the bowl's) and the facing (a 12-bit angle >> 5) in its
//             top byte.
//   80104C60  each update, while the match has set a point to face (8011A9D8, +0x2A0): every member of groups 0-11 turned
//             toward it. A match sets it from its presentation: in play none (WWE '13's match keeps the ring's centre, measured);
//             at an entrance the entrant (803210B4): not ported -- No Mercy's entrance is its own, not WWE '13's presentation.
//   801051A0 / 80104950  the draw (the arena's stands' draw, arcade_view.cpp): groups 0-5, picture by the member's third,
//             each member body g posed at its place turned by its facing (806CD47C, a turn about y; 806CC880's angle), unlit:
//             its colour each channel's shade byte x the stage's light tint >> 8, doubled (80102B58), depth tested and written,
//             alpha kept from 1 up (806F672C(1), 806F6648(5): GX's greater-or-equal).
// Every number comes from the player's disc (the seats from the stage's part 21100; the shade's and the angle's constants from
// sys/main.dol, wwe13_crowd::Constants). Nothing of the disc is in this file or in git.
//
// The signs the fans hold (80102BD4): wwe13_signs.h (step 12). Not ported, said in docs/WWE13.md: the per-group frustum cull (8010402C: a draw saving with no visible effect;
// the graphics card clips), the crowd levels' thinner files.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "wwe13_crowd.h"

namespace wwe13_ringside {

constexpr int MAX_GROUP = 6;          // (80119928: "[g]" up to 6; groups 0-5 the six bodies, 6 a smaller one)
constexpr int DRAWN = 6;              // (801051A0: groups 0-5 drawn, 801030BC: and turned at the read)
constexpr int MAX_PER_ROW = 30;       // (80119928: n up to 30)
constexpr float EMPTY_Y = -1000.0f;   // (a member out of the group's draw)

// One group of the ringside fans.
struct Group {
    int n = 0;                                  // the per-picture count: the group's members are 3 n (group 6: 2 n)
    std::vector<wwe13_crowd::Member> members;   // WWE '13's units, y down; word: facing << 24 | shade x 3 (after setup)
    std::vector<uint8_t> signs;                 // 0xFF none (groups 0-5)
    std::vector<uint8_t> no_sign;               // optional per-member flag: 1 suppresses signs near guardrails
};

// The seat file: a stage's part 21100 (nested in its PACHes, BPE unpacked).
bool seat_file(const std::vector<uint8_t>& bg, const std::string& stage, std::vector<uint8_t>& text, std::string& why);

// 80119928 on the file: the groups (index = g; a group the file doesn't list is empty). False (with why): not a seat file.
bool parse(const std::vector<uint8_t>& text, std::vector<Group>& groups, std::string& why);

// 80102F58's turn after the read: groups 0-5's members (all but the empty) face the point (the ring's centre, 0 0 0), their
// words their shade (x 3) and facing.
void setup(const wwe13_crowd::Constants& k, std::vector<Group>& groups);

// 80104C60's turn toward a point the match has set (8011A9D8): groups 0-11's members (all but the empty), the shade kept.
void turn(const wwe13_crowd::Constants& k, std::vector<Group>& groups, const double point[3]);

}  // namespace wwe13_ringside
