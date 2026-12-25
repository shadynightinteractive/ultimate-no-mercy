// wwe13_crowd -- WWE '13's (Wii) bowl audience, ported from the game's own code (wwe13crowd, 2026-11-30).
//
// Step 1, the seat grid: the stand sections of a stage (its text part 21201: one quad a row) filled with seated members as
// WWE '13's own loader fills them (main.dol 801034C8, called from CStageAudienceManager slot 3, 80102F58): a staggered,
// jittered grid in each quad, each member's facing, section and distance shade (80102648 -> 801024C4), the list split into 18
// groups and the groups shuffled (80017F88). Every number the loader uses -- spacings, thresholds, the 256-byte jitter table, the
// atan table, the float constants, the shade's immediates -- is read from the player's own sys/main.dol at the addresses below;
// the quads from the disc's arena pack. Nothing of the disc is in this file or in git.
//
// The arithmetic is the Wii CPU's (Gekko) as the loader runs it: single precision, fused multiply-adds (the exact a*c+b rounded
// to double, then to single), the hardware's reciprocal square root estimate (frsqrte) and the game's one Newton step, the
// paired-single quantise to u16 in its atan. So the members come out bit for bit as WWE '13 makes them: proved against WWE '13's
// own member array (an emulator's memory in a Raw '98 match, docs/WWE13.md "The crowd"), and against the developer twin
// tools/wwe13/crowd_fill.py (byte for byte; its test test/wwe13_crowd_test.cpp).
//
// The level: WWE '13 thins the crowd for 3+ / 5+ wrestler matches (a Wii performance choice); here the full crowd always
// (level 0, the project's decision 2026-11-30).
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace wwe13_crowd {

constexpr int GROUPS = 18;            // (801034C8: 0x12 groups; at level 2, 12 drawn)
constexpr int MAX_MEMBERS = 0x13B0;   // (its buffer: 5040 records of 16 bytes)
constexpr int GROUP_CAP = 0x1180 / 16;
constexpr int MAX_MEMBERS_FAR = 4 * MAX_MEMBERS;   // (step 7.2: the stage's quads and the far crowd's)
constexpr int MAX_MEMBERS_DENSE = 20000;           // dense bilinear 3D stands fill cap (eliminates Wii spacing gaps)

struct Member { float x, y, z; uint32_t word; };   // WWE '13's units (x10 of the quads, y down): bits 24-30 the facing (a 12-bit
                                                    // angle >> 5), 8-15 the section, 0-7 the shade; bit 31 the frame's cull
struct Section { float cx, cy, cz, radius; };      // (80118B2C: the quad's centre and its reach to the first corner)

// The fill's result: the sections, and the members in their groups.
struct Grid {
    int level = 0;
    uint32_t total = 0;                  // members the fill made (the split keeps total / 18 per group, the rest dropped)
    uint8_t jitter_start = 0, shuffle_start = 0;
    std::vector<Section> sections;
    std::vector<std::vector<Member>> groups;   // GROUPS x (total / GROUPS), after the shuffle
};

// The loader's numbers, from the player's main.dol (WWE '13 USA, S3XE78). False (with why) when the file isn't that program.
struct Constants;
bool read_constants(const std::vector<uint8_t>& dol, Constants& k, std::string& why);

// The stand quads: a stage's part 21201 + 2 * level of the arena pack (nested in its PACHes; BPE unpacked).
// [step 4] A part nested in one of the stage's parts (the last one found, BPE unpacked): the stand quads, the audience bodies
// (20000-20005 in the stage's part 20000).
bool nested_part(const std::vector<uint8_t>& bg, const std::string& stage, uint32_t id, std::vector<uint8_t>& out, std::string& why);
bool stand_quads(const std::vector<uint8_t>& bg, const std::string& stage, int level, std::vector<uint8_t>& text, std::string& why);

// 801034C8 on those quads. jitter_start / shuffle_start: WWE '13's two running byte counters (0x808EAE81: the jitter table's
// index, 80103DA8; 0x808EAE80: 80017F88's) as they stand when the stage loads -- the recipe's numbers.
bool fill(const Constants& k, const std::vector<uint8_t>& quad_text, int level, uint8_t jitter_start, uint8_t shuffle_start,
          Grid& out, std::string& why);

// Dense bilinear stadium stand fill: eliminates Wii-throttled spacing gaps and trapezoidal quad edge drift
// for true 3D instanced AKI stands while keeping original fill() bit-exact for parity tests.
bool fill_dense(const Constants& k, const std::vector<uint8_t>& quad_text, uint8_t jitter_start, uint8_t shuffle_start,
                Grid& out, std::string& why, bool skip_floor_quads = false);

// The "W13C" file the arena's folder holds (little-endian): "W13C", u32 version 1, level, groups, per group, sections, total,
// jitter start, shuffle start; the sections (4 floats); the groups' members (3 floats, u32), group by group.
std::vector<uint8_t> write_w13c(const Grid& g);

// The whole step, as the arena maker runs it: dol + bg -> the file.
bool make_grid_file(const std::vector<uint8_t>& dol, const std::vector<uint8_t>& bg, const std::string& stage, int level,
                    uint8_t jitter_start, uint8_t shuffle_start, std::vector<uint8_t>& out, std::string& why, size_t* members = nullptr);

// [step 4] 80104C60's facing step: the groups [cursor, cursor + 6) (to the last, 18) turned to face the point (WWE '13's units:
// the camera's place, the inverse of the view's translation) -- each member not culled (bit 31) gets the angle from it to the
// point as its facing byte (bits 24-30) -- and cursor moved on (0 once it has passed the last group: the manager's +0x2B8).
void face(const Constants& k, std::vector<std::vector<Member>>& groups, int& cursor, const double point[3]);
// [ringside] The two steps face() and the fill take for one member, for the ringside fans (wwe13_ringside): its distance shade
// (80102648 -> 801024C4, one colour byte's value) and its facing toward a point (806CC880 -> 80797B40 -> 800167D8: the angle in
// 4096ths of a turn, 12 bits; the word keeps its top seven, << 19).
int shade(const Constants& k, const Member& m);
uint32_t facing(const Constants& k, const Member& m, const double point[3]);
// [step 4] A float of the program at a WWE '13 address (false: not in it).
bool dol_float(const std::vector<uint8_t>& dol, uint32_t addr, float& v);
bool dol_bytes(const std::vector<uint8_t>& dol, uint32_t addr, size_t n, std::vector<uint8_t>& out);
// The numbers read_constants takes from the game's program.
struct Constants {
    uint8_t jitter[256];                        // 0x80862E30: the 256-byte table both counters read
    float atan[33][2];                          // 0x808D7668 (80778950's table: value, slope)
    float sp0[2], sp_add[2];                    // 0x808E5AB0.. (along-row / between-row; at level > 0 added)
    float L0[9], L1[12];                        // level 0 / level > 0 thresholds and spacings
    float ten, quad_unit, one, half, j_mul, j_sub, stagger, quarter, twopi, ang_unit, turn256, at32, at64, at128;
    float rs_half, rs_three, nz_half, nz_three, ln_half, ln_three, pct, c255;
    int shade[4];                               // 80102648's immediates: near, far, near %, far %
    // [step 4] 80104C60's facing (806CC880 -> 806CE084, 8000F3BC): the quarter turn taken off the angle to the point, and the
    // wrap to +-pi
    float face_q, wrap_pi, wrap_2pi, wrap_npi;
};

}  // namespace wwe13_crowd
