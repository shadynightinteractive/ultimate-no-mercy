// wwe13_motion -- WWE '13's (Wii) crowd motions read as the game reads them (wwe13crowd step 3, 2026-11-30).
//
// The audience's motions are the bank /MOT/M3DA of the disc's m2.pac (a "YMKs" bank: a little-endian table of motions,
// each a stream of key blocks). WWE '13 plays a motion by frame: 80736260 walks the motion's bytes to the block of frame / 2
// (a byte under 0x60 skips that many indexes; 0x60 + n, or 0x60 then a length byte, is a block of n bytes), and the
// audience's decoder (CMotionData mode 1, 8073E034) reads each block's commands: one, four or two header bytes (every slot,
// a slot mask, or one slot), the frames the move takes, then a little-endian bit stream: the root's place (three signed
// values) and each named slot's turn (one, two or three 16-bit angles, packed as the slot's type says: 808D5610, set for the
// audience at 8073AE48). The bit widths are the audience's (8073D9B4); the table and the widths are read from the player's
// own sys/main.dol, the motions from the disc. Nothing of the disc is in this file or in git.
//
// The playback (Player): the keys played frame by frame into each slot's turn and the root's place (CMotionData 8073C5CC,
// CMotionHokan 8073B8AC), then each bone's local matrix, its world and its skin matrix (the model's three arrays +0x9C /
// +0xA0 / +0xA4), with the Wii's own single-precision arithmetic step for step: products of two floats, fused multiply-adds
// as the double a x c + b rounded to a float, its series sine (806CCE6C) for the turns, its table sine / atan2 (80778710 /
// 80778950) for the full-turn slots, its cofactor inverse (806CCBA8) for the inverse binds. Proved bit for bit against
// WWE '13's own state, all six bodies over sixty updates with motion ends and changes (docs/WWE13.md "Step 3").
//
// Proved against WWE '13's own motion state (an emulator's memory in a Raw '98 match, docs/WWE13.md "The crowd"): every
// slot's target and the root's place, for all six bodies; and against the developer twin tools/wwe13/motion.py (the same
// JSON, number for number: test/wwe13_motion_test.cpp). Playing the keys (CMotionHokan, 8073B8AC) is the next part.
#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include "json/json.hpp"
#include "wwe13_body.h"

namespace wwe13_motion {

constexpr int SLOTS = 25;                  // the motion skeleton's slots (the audience's bodies use 0..20)

struct Entry { int a = 0, sub = 0, id = 0; uint32_t off = 0, frames = 0; };   // (the bank's key: id << 16 | sub << 8 | a)

// One key of a motion: which slots it sets, to what, and how long the move to it takes.
struct Key {
    int index = 0;                         // the block's index (frame / 2)
    int frames = 0;                        // the frames the move takes ((count + 1) x 2)
    uint32_t mask = 0;                     // the slots it sets
    bool has_root = false;
    std::array<int, 3> root{};             // the root's place, raw (x 0.02 at 12 bits, else x 0.01; x10 in the model)
    std::vector<std::pair<int, std::array<int, 3>>> slots;   // slot -> its three 16-bit angles (65536 = a turn; unset = 0)
};

// A decoded motion: its bank entry, its keys, its commands.
struct Motion {
    Entry entry;
    std::vector<Key> keys;
    std::vector<std::array<int, 3>> cmds;  // the blocks' commands the crowd acts on: (block, 7, 0) a play, (block, 1, n) play on from n
};

// How the bank packs a key: each slot's type, and the w_* widths.
struct Format {
    std::array<uint8_t, SLOTS> types{};    // per slot: bits 1/2/4 = x/y/z turned, 8 = packed to a byte, 0x10; 7 = the full turn
    int w_root = 12, w_rot = 12, w_y = 8, w_x = 7;
};

// The audience's format from main.dol: the type table 808D5610 as 8073AE48 sets it for mode 3 (the audience), and the widths
// 8073D9B4 sets (not small: 12, 12, 8, 7). False (with why) when the program isn't WWE '13 USA.
bool audience_format(const std::vector<uint8_t>& dol, Format& f, std::string& why);

// The bank (the M3DA entry of m2.pac): its motions, and where their data starts.
bool read_bank(const std::vector<uint8_t>& bank, std::vector<Entry>& out, size_t& data_at, std::string& why);

// One motion's keys (80736260 + 8073E034).
bool decode(const std::vector<uint8_t>& bank, size_t data_at, const Entry& e, const Format& f, Motion& out, std::string& why);

// m2.pac (an EPAC) -> its MOT / M3DA bank.
bool bank_from_pac(const std::vector<uint8_t>& pac, std::vector<uint8_t>& bank, std::string& why);

// The canonical JSON (motion.py's).
nlohmann::json to_json(const Motion& m);

// ---- playback ----
using Mat = std::array<float, 16>;                       // 4x4, row vectors, the translation in the last row

constexpr int PLAY_SLOTS = 21;                           // the audience's slots (8073A9A8 sets 0x15 bases)

// What the playback reads from main.dol (play_tables): the series' coefficients, the slots' base turns (808D5630), the
// slots' names (808D5780), the turn unit, the library's sine table (256 x sin, cos, d sin, d cos) and atan table (33 x atan,
// d atan) and its two unit factors (2pi / 256, 256 / 2pi).
struct PlayTables {
    std::array<float, 6> sin_k{}, cos_k{};
    std::array<std::array<float, 3>, PLAY_SLOTS> base{};
    std::array<std::string, PLAY_SLOTS> names;
    float unit = 0, to_rad = 0, to_idx = 0;
    std::vector<float> tab, atan;
};
bool play_tables(const std::vector<uint8_t>& dol, PlayTables& t, std::string& why);

// One record of the motion skeleton (0x180 bytes in WWE '13: the offsets are its).
struct Slot {
    int type = 0;
    std::array<float, 4> cur{ 0, 0, 0, 1 }, rcur{ 0, 0, 0, 1 };      // +0x00 the turn now, +0x10 the place now
    float el = 0, el2 = 0;                                          // +0x20 / +0x24 frames played of the turn / place
    std::array<float, 4> tgt{ 0, 0, 0, 1 }, rtgt{ 0, 0, 0, 1 };      // +0x30 the key's turn, +0x40 the key's place
    float fr = 0, fr2 = 0;                                          // +0x50 / +0x54 the frames the turn / place takes
    std::array<float, 4> start{ 0, 0, 0, 1 }, rstart{ 0, 0, 0, 1 };  // +0x90 / +0xA0 where the key starts from
    Mat mcur{}, mtgt{};                                             // +0xB0 / +0xF0 a full-turn slot's matrix now / key
};

// One audience body's motion: its slots, its model's local matrices, its inverse binds.
class Player {
public:
    Player(const PlayTables& t, const Format& f, const std::vector<wwe13_body::Bone>& bones);
    void play(const Motion* m, float frame = 0.0f);      // the entry's choice (80102778: a motion, from frame 0)
    int update(float step = 2.0f);                       // one WWE '13 update (30 a second); 1 when the motion began again
    void pose(std::vector<Mat>& world, std::vector<Mat>& skin) const;    // the model's update (8073A090)
    // The bones' local matrices, the frame playing, and the motion playing.
    const std::vector<Mat>& locals() const { return local_; }
    float frame() const { return frame_; }
    const Motion* motion() const { return motion_; }
    // [akicrowd] the bind pose's world matrices, one a bone: where each bone stands before any motion
    const std::vector<Mat>& binds() const { return bind_; }
    std::array<Slot, PLAY_SLOTS> slots;
    int plays = 0;                                       // plays counted by the motion's command 7 (the chooser reads them)
private:
    int step_keys(float step);
    void step_pose(float step);
    const PlayTables& t_;
    std::vector<wwe13_body::Bone> bones_;
    std::array<int, PLAY_SLOTS> bone_{};
    std::array<Mat, PLAY_SLOTS> base_{};
    std::vector<Mat> local_, inv_, bind_;
    const Motion* motion_ = nullptr;
    std::vector<std::vector<const Key*>> blocks_;
    std::vector<std::vector<std::pair<int, int>>> cmds_;
    float frame_ = 0, speed_ = 1.0f;
    int snap_ = 0, snap_count_ = 0;
};

}  // namespace wwe13_motion
