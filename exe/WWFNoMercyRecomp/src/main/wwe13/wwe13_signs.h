// wwe13_signs -- WWE '13's (Wii) crowd signs, ported from the game's own code (wwe13crowd step 12, 2026-12-02): the signs the
// ringside fans hold up, chosen per match for the wrestlers in it, from WWE '13's own sign pictures on the player's own disc.
//
// What WWE '13 does, by address (main.dol, USA; measured in Dolphin with the player's disc, docs/WWE13.md "The crowd's signs"):
//   80107560  at the stage's load, the match's signs (the sign manager [0x808E9600], 80106AD8): the match's men (slots 0..8 with
//             a superstar, up to 6) each get k of their four signs (the superstar record's +0xFE: four sign numbers, NNN1..NNN4
//             for superstar NNN) in an order of their own (0..3 shuffled: five swaps of two C-library rand() draws, % 256 % 4,
//             801078B8); k = 4, 3 with five men, 2 with six (an exhibition; its other mode's k is not taken).
//   80107228  the 16 sign slots: the men's signs first, in that order, then the stage's pool -- 16 sign numbers, the modern pool
//             (0x8082EFE0) or the Attitude Era one (0x8082F020) for stages 0x1C..0x31 (8013E7D4) -- shuffled (16 swaps, each
//             with the running counter's draw, 80017F88), slot i of the rest = pool[i - n] x 10 + 1. 80107380 loads them, the
//             slot shows its own.
//   8032126C  in the match's presentation (each entrant's entrance; the winner at the end): the man in match slot s puts the
//             last of his record's four signs that is loaded into slot (4 s) % 16.
//   801051A0  the ringside fans' draw: a fan of group g holding sign slot NN (the seat file's "(bNN)", wwe13_ringside) holds it
//             up while body g plays a motion whose number ends in 6 or 7 (14006 / 14007, its cheering): 80102BD4 draws the sign
//             board (the stage's part 40000, a two-sided quad) at the body's bone "r_te" (its right hand) as posed this update,
//             placed with the fan (the bone's world x the fan's turn and place: row vectors), unlit, its colour the fan's
//             shade bytes x (1 - (1 - light) x play / 256) each, cut to an integer, doubled (80102B58), times the picture. The
//             bowl's cards hold none (their pictures are the bodies only).
//
// Ours: the same steps, with No Mercy's match (its men, its entrances, its winner) in place of WWE '13's. What is ours, said
// where it is done (DESIGN): which of WWE '13's sign pictures may be held for whom -- the recipe assets\wwe13\signs.json, by
// identity and era (a superstar set's sign naming someone only when he is in the match as a version of a fitting year: his own
// set); the pool's signs show in any match, the ones naming someone too, as WWE '13 has them (the owner, 2026-12-02); a match
// whose men have no signs still fills its 16 slots from the pool (WWE '13 takes that path in its other mode, 80107228 with no
// men's signs).
//
// The file (the arena folder's "signs" file, "W13G", made by make_file at the arena's first start from the player's disc and
// the recipe; nothing of the disc is in the source or in git): the pool, the rules' numbers, the board, the bone's name, the
// colour's constants, the recipe's signs that can be held, and their pictures decoded.
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "json/json.hpp"

namespace wwe13_arena { struct WwfLogos; }

namespace wwe13_signs {

// The signs file's version.
constexpr uint32_t FILE_VERSION = 1;
constexpr int SLOTS = 16;              // (the manager's 16 slots, 80106C34 / 80107228)
constexpr int MAX_SLOTS = 128;         // (expanded match pool: wrestler signs + full Attitude Era / Modern disc pools)
constexpr int RECORD = 4;              // (a superstar's four signs, +0xFE)

// Optional additional sign source (e.g. WWE '12 pac/audience.pac + assets/wwe12/signs.json) merged with strict era filtering.
struct ExtraSigns {
    const std::vector<uint8_t>* audience = nullptr;
    const nlohmann::json* recipe = nullptr;
    std::string era_override; // "", "attitude", "wcw", or "modern"
};

// The maker: the signs file for the stage. dol: sys/main.dol; bg: pac/bg/bg.pac; audience: pac/audience.pac; recipe: signs.json
// as read. False (with why) when a piece isn't WWE '13 USA's or the recipe isn't one. summary: a line for the report.
bool make_file(const std::vector<uint8_t>& dol, const std::vector<uint8_t>& bg, const std::vector<uint8_t>& audience,
               const std::string& stage, const nlohmann::json& recipe, std::vector<uint8_t>& out, std::string& why,
               std::string* summary = nullptr, const wwe13_arena::WwfLogos* wwf_logos = nullptr,
               const ExtraSigns* extra = nullptr);

// One of the match's men: his match slot, his identity key (the same-person list's: a character key or his name's match key),
// his string ID and the game he comes from.
struct Man { int slot = 0; std::string person, sid, game; };

// The sign board: its points and its textured triangles.
struct Board { std::vector<std::array<float, 3>> points; struct Tri { int v[3]; float s[3], t[3]; }; std::vector<Tri> tris; };

struct Data;

// A match's signs: the file loaded, the signs chosen for the men, and what each slot shows.
class Signs {
public:
    Signs();
    ~Signs();
    // Reads the signs file. False, and why, if it can't.
    bool load(const std::filesystem::path& p, std::string& why);
    void clear();                                                          // (no file: nothing held)
    bool ok() const { return data_ != nullptr; }
    // 80107560 + 80107228: the match's 16 slots from its men (in match-slot order) -- the men's own order from the C library's
    // rand() (crand: its state, WWE '13's [r13 - 0x4068]), the pool's shuffle from the running counter (running, 80017F88's
    // byte; table its 256 bytes, 0x80862E30). Both moved on as WWE '13 moves them.
    void choose(const std::vector<Man>& men, uint32_t& crand, uint8_t& running, const uint8_t table[256]);
    // 8032126C: the man in match slot `slot` (one of choose's men): his last loaded sign into slot (4 slot) % 16
    void focus(int slot);
    // Whether choose() has run.
    bool chosen() const { return chosen_; }
    int shown(int slot) const { return slot >= 0 && slot < SLOTS ? shown_[size_t(slot)] : 0; }     // a slot's sign number, 0 none
    int expanded_count() const;                                             // total distinct signs available this match (16..MAX_SLOTS)
    int shown_expanded(int slot) const;                                     // 0..15 live slots (with focus swaps) + 16..expanded_count-1 bonus pool
    const std::array<int, SLOTS>& loaded() const { return loaded_; }
    // the drawing's pieces
    const Board& board() const;
    const std::string& bone() const;                                       // (the hand's bone name, "r_te")
    std::array<uint8_t, 3> colour(uint32_t word, const float light[3], float play) const;   // (80102BD4 + 80102B58)
    // The pictures: how many, a sign's picture, and a picture's id, size and pixels.
    int pictures() const;
    int picture_of(int sign) const;                                         // (its index, -1 none)
    int picture_id(int i) const;
    uint32_t picture_w(int i) const;
    uint32_t picture_h(int i) const;
    const std::vector<uint8_t>& picture(int i) const;                      // RGBA8
    // the men's records as choose made them (for the log): each man's allowed signs, up to four, in the recipe's order
    const std::vector<std::pair<int, std::vector<int>>>& records() const { return records_; }
    std::string state() const;                                              // (a line for the log: the 16 slots)

private:
    std::unique_ptr<Data> data_;
    std::array<int, SLOTS> loaded_{}, shown_{};
    std::vector<int> expanded_shown_;                                       // 0..15 mirror loaded_, 16..N extra era-appropriate pool signs
    int pool_count_ = SLOTS;                                                // count of pool entries loaded from the W13G file
    std::vector<std::pair<int, std::vector<int>>> records_;               // (match slot, his signs)
    bool chosen_ = false;
};

// 80102BD4's place of a board point held up (the board's point x the hand's bone as posed (its world, 4x4 row vectors, the
// translation in the last row) x the fan's turn and place, as 801051A0 makes the matrix): in WWE '13's units, y down, as the
// ringside fans' points are before the arena's half turn and scale. word: the fan's (its facing in bits 24-30).
std::array<float, 3> held_point(const std::array<float, 3>& p, const std::array<float, 16>& bone, float x, float y, float z, uint32_t word);

// An identity key as the recipe and the same-person list are compared: lower case, letters and digits only, a leading "auto:"
// dropped.
std::string key_of(const std::string& s);

}  // namespace wwe13_signs
