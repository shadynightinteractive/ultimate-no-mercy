// wwe13_stands -- WWE '13's (Wii) bowl crowd in our game (wwe13crowd step 4, 2026-11-30): the arena's crowd data made from the
// player's own disc at the first start, and the crowd running in a match as WWE '13's CStageAudienceManager runs it.
//
// The crowd data (the arena folder's "stands" file, "W13D"; made by make_file when the game makes the arena, from the recipe
// assets\wwe13\arenas.json): everything the stands need at run time, read from the player's disc -- nothing of it is in the
// source or in git:
//   - the stand quads (the stage's part 21201, level 0: the full crowd always) and the seat grid's constants (main.dol);
//   - the six 3D audience bodies (the stage's parts 20000-20005) and their 18 pictures (aud3d_NN a / b / c, the stage's
//     texture list, decoded);
//   - the motion bank (m2.pac /MOT/M3DA), its format and the playback's tables (main.dol);
//   - the motion chooser's tables (main.dol and audience.pac AUDE/CTRL);
//   - the arena's scale (the recipe's): WWE '13's units onto No Mercy's world, as the arena's pieces (a half turn about z);
//   - (version 3, the ringside fans) the stage's seat file, part 21100: the front rows' 3D people (wwe13_ringside).
//
// At run time (Stands), each step is WWE '13's, ported and proved apart (docs/WWE13.md "The crowd"):
//   - built(): the stands loaded (WWE '13 801034C8, at every stage load; ours at every build of the arena's crowd): the seats
//     filled from the two running counters, then the match's crowd started (80113DA8: the chooser's random tables seeded from
//     the running counter; the two sides' values wwe13_cheer::NEUTRAL_STAR for now -- step 5);
//   - update(): one game update -- each body's motion block (80104C60 -> 80102778: wwe13_motion::Player), the chooser
//     (wwe13_excite: its block walk and its exhibition update), then the match's calls due (step 5, wwe13_cheer: No Mercy's own
//     match events, from native/native_crowd.cpp, as WWE '13's reaction / burst / crowd level calls);
//   - face(): 80104C60's facing step -- six groups an update turned to face the camera;
//   - the ringside fans (wwe13_ringside): read with the file (80119928), seated and turned to the ring's centre at every build
//     (80102F58), drawn by the native view as whole bodies posed as their body is this update (801051A0 -> 80104950);
//   - the 18 pictures (80105DAC) and the cards (801047CC) are drawn by the native view (arcade_view.cpp) from posed() / the
//     groups;
//   - (step 12) the crowd's signs (wwe13_signs.h, the arena's signs file): the match's 16 sign slots chosen for its men when
//     both the stands are built and the men are known (80107560 at WWE '13's stage load, once a match), a man's sign put up in
//     the presentation (sign_focus, 8032126C), and what the ringside draw needs to hold them up: whether a body is cheering
//     (holding()), its hand's bone as posed this update (hand()), a sign's colour.
//
// The two running counters (where they live and how they're seeded): WWE '13 keeps two bytes that run for the whole time the
// game is on -- the jitter table's index (0x808EAE81, 80103DA8: the seat fill's jitter) and the library's running counter
// (0x808EAE80, 80017F88: the groups' shuffle, the chooser's seed byte and the game's other users of its random table). Ours are
// the same two, kept by this module for as long as the game runs (counters() below), both 0 at power-on as WWE '13's are; the
// library's counter is the ONE counter both the shuffle and the chooser's seed take from, in WWE '13's order (fill and shuffle,
// then the seed). (WWE '13's had reached 27 at its first fill through its own earlier users -- menus, other random draws --
// which our game doesn't have.)
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <functional>
#include <vector>
#include "wwe13_cheer.h"
#include "wwe13_motion.h"
#include "wwe13_ringside.h"
#include "wwe13_signs.h"

namespace wwe13_stands {

constexpr uint32_t FILE_VERSION = 3;     // 2: the cards' tint from the stage's light model (chunk LITE); 3: the ringside fans (SEAT)
constexpr int BODIES = 6;            // the audience bodies (the stage's parts 20000-20005; the manager's +0x2E0)
constexpr int MOTION_PHASES = 8;     // 8 staggered frame phases per body -> 48 desynced crowd animation groups (zero lockstep)
constexpr int MOTION_HIST = 48;      // 48-update (~1.6s) history ring buffer (phases sample 0 .. -42 updates)
constexpr int TARGETS = 18;          // the card object's render targets (80105B00: 18 at level 0), body t / 3, picture variant t % 3
constexpr int TW = 64, TH = 128;     // each target's size (806F7FD4)

// The maker (the arena's first start, arcade_wwe13_media.cpp): the stands file from the player's disc. dol: sys/main.dol; bg:
// pac/bg/bg.pac; m2: pac/m2.pac; audience: pac/audience.pac; stage: the arena's ("0030"); scale: the recipe's. False (with why)
// when the stage has no stands or the files aren't WWE '13 USA's. summary: a line for the report. far_rows (step 7.2): the far
// crowd's places as stand quads (wwe13_arena::make_picture's), filled after the stage's own quads as more of the card crowd.
bool make_file(const std::vector<uint8_t>& dol, const std::vector<uint8_t>& bg, const std::vector<uint8_t>& m2,
               const std::vector<uint8_t>& audience, const std::string& stage, double scale, std::vector<uint8_t>& out,
               std::string& why, std::string* summary = nullptr, const std::string& far_rows = std::string());

// One card as the draw needs it: the member's place (WWE '13's units, y down), its facing and section word.
struct Seat { float x, y, z; uint32_t word; };
// Exact floor folding-chair placement (e.g. Halftime Heat seating layout mapped 1:1 onto RAW '98).
struct FloorChair { float x, y, z; float yaw; uint32_t word; bool is_front; bool allow_sign = true; };
// One arena structure triangle in WWE '13 stands units (x, h = height up = -y, z) for 3D crowd fitting.
struct MeshTri { float p[3][3]; };

struct Data;     // (the file, read)

// The match's crowd as it runs: the stands file loaded, moved on once a game update, and read by the draw.
class Stands {
public:
    Stands();
    ~Stands();
    // Reads the stands file. False, and why, if it can't. When stock_shell is true, builds the
    // unified stock No Mercy floor seating (tight behind No Mercy's square guardrail + full ramp
    // flanks tailored to stock_venue's stage footprint).
    bool load(const std::filesystem::path& p, std::string& why, bool stock_shell = false, int stock_venue = -1);
    bool ok() const { return data_ != nullptr; }
    void built();                                   // the stands loaded: the seats filled, the match's crowd started
    // Fits elevated stand seats to the loaded 3D arena bowl mesh: snaps rows onto real riser floors,
    // replaces borrowed mid-tier corner stands on flat-suite arenas with 2-row VIP luxury box seating
    // strictly inside each box, and removes any seat clipping a wall, ceiling, or overhanging an open ledge.
    void fit_to_arena_mesh(const std::vector<MeshTri>& tris);
    bool mesh_fitted() const { return mesh_fitted_; }
    wwe13_cheer::Cheer& cheer() { return cheer_; }  // the match's events in (wwe13_cheer): made into calls at the next update
    // (a line for the QA log: the start, every call made and every motion set, for tools/wwe13/cheer.py --log; null: none)
    std::function<void(const std::string&)> trace;
    bool live() const { return live_; }
    void update();                                  // one game update
    void face(const float eye[3]);                  // 80104C60's facing: eye, the camera's place in No Mercy's world
    // drawing
    double scale() const;                           // WWE '13's units onto No Mercy's (a half turn about z: x, y -> -x, -y)
    // The seats, group by group (original Wii layout + dense bilinear 3D layout).
    const std::vector<std::vector<Seat>>& groups() const { return groups_; }
    const std::vector<std::vector<Seat>>& dense_groups() const { return dense_groups_.empty() ? groups_ : dense_groups_; }
    const std::vector<FloorChair>& floor_chairs() const { return floor_chairs_; }
    bool has_halftime_floor() const { return !floor_chairs_.empty(); }
    struct Tri { int v[3]; float s[3], t[3]; };
    const std::vector<Tri>& triangles(int body) const;                       // the body's triangles (its vertices, its uvs)
    const std::vector<std::array<float, 3>>& posed(int body) const { return posed_[size_t(body)]; }    // this update's pose
    // [akicrowd] an AKI fan's skeleton and motion: body `body`'s bones, their bind pose (world matrices), its
    // standing height in the bind pose (y down: the soles' y and the head's top), and this update's skin matrices
    const std::vector<wwe13_body::Bone>& bones(int body) const;
    std::vector<wwe13_motion::Mat> bind(int body) const;
    void body_height(int body, float& foot_y, float& head_y) const;
    const std::vector<wwe13_motion::Mat>& skin_mats(int body) const { return skin_mats_[size_t(body)]; } // current skinning matrices
    const std::vector<wwe13_motion::Mat>& skin_mats_phase(int body, int phase) const;
    const std::vector<wwe13_motion::Mat>& non_sign_skin_mats_phase(int body, int phase) const;
    const wwe13_motion::Mat& hand_phase(int body, int phase) const;
    const wwe13_motion::Mat& hand_prev_phase(int body, int phase) const;
    bool holding_phase(int body, int phase) const;
    float sign_weight_phase(int body, int phase) const;
    float sit_weight_phase(int body, int phase) const;
    const std::vector<uint8_t>& picture(int target) const;                   // RGBA8, its size below (aud3d_NN a / b / c)
    uint32_t picture_w(int target) const;
    uint32_t picture_h(int target) const;
    float impostor_top(bool wide) const;           // the targets' frustum (806F8F0C, 806F8DF8): tan of the half height at 1
    float impostor_right(bool wide) const;
    float impostor_near() const;
    float impostor_far() const;
    std::array<float, 3> impostor_eye() const;
    void card(int k, float& x, float& y, float& s, float& t) const;    // a card's corner (80104304's tables)
    std::array<uint8_t, 3> card_colour(uint32_t word) const;             // a card's colour, r g b (unlit)
    // the ringside fans (wwe13_ringside.h): their groups as this build seated them (empty: the stage has none), a fan's colour
    // (80104950: each channel's byte of the word x the tint >> 8, doubled), and each body's mesh as points the draw can share --
    // the distinct (vertex, picture place) corners of its strips and its triangles over them
    const std::vector<wwe13_ringside::Group>& ringside() const { return ring_; }
    std::array<uint8_t, 3> ringside_colour(uint32_t word) const;
    struct Corner { int v; float s, t; };
    const std::vector<Corner>& corners(int body) const;
    const std::vector<uint32_t>& corner_tris(int body) const;
    static void counters(uint32_t& jitter, uint32_t& running);               // the two running counters (above), for the log
    // [step 12] the crowd's signs: the arena's signs file ("" none), the match's men (in match-slot order; the signs are chosen
    // once a match, when the stands are built and the men known, whichever comes last), a man's sign put up (his match slot),
    // the signs as chosen, whether body `body`'s fans hold theirs up this update (its motion's number ends in 6 or 7: 14006 /
    // 14007, 801054EC), its hand's bone as posed this update (4x4, row vectors, WWE '13's units) and a held sign's colour
    bool load_signs(const std::filesystem::path& p, std::string& why);
    // (partial: the match's first slots only, as the match slots hold them before No Mercy sets the match up -- taken when they
    //  aren't the men already chosen for; whole: the match as set up. The same men again change nothing within a match.
    //  stage_load: a new match's stage load (WWE '13 chooses at each one, 80107560): the signs are chosen again whoever the men
    //  are -- a rematch of the same men on the same arena gets its own draw; chosen when the stands are built next.)
    void set_men(const std::vector<wwe13_signs::Man>& men, bool partial = false, bool stage_load = false);
    void sign_focus(int slot);
    const wwe13_signs::Signs& signs() const { return signs_; }
    bool holding(int body) const;
    bool sitting(int body) const;
    void encourage_standing();
    void set_action_standing(bool active, bool is_entrance);
    const wwe13_motion::Mat& hand(int body) const { return hand_[size_t(body)]; }
    std::array<uint8_t, 3> sign_colour(uint32_t word) const;
    static uint32_t c_rand_state();                                          // (the C library's rand() state the signs draw from)
    std::string state() const;                      // a line for the log: the bodies' motions

private:
    void pose_all();
    void trace_sets();
    void find_hands();
    void pick_signs();
    std::unique_ptr<Data> data_;
    std::vector<std::vector<Seat>> groups_;
    std::vector<std::vector<Seat>> dense_groups_;
    std::vector<std::vector<Seat>> raw_groups_;
    std::vector<std::vector<Seat>> raw_dense_groups_;
    bool mesh_fitted_ = false;
    std::vector<FloorChair> floor_chairs_;
    std::vector<wwe13_ringside::Group> ring_;
    std::array<std::vector<std::array<float, 3>>, BODIES> posed_;
    std::array<std::vector<wwe13_motion::Mat>, BODIES> skin_mats_;
    std::array<std::array<std::vector<wwe13_motion::Mat>, MOTION_HIST>, BODIES> skin_hist_;
    std::array<std::vector<wwe13_motion::Mat>, BODIES> non_sign_skin_mats_;
    std::array<std::array<std::vector<wwe13_motion::Mat>, MOTION_HIST>, BODIES> non_sign_skin_hist_;
    std::array<std::array<wwe13_motion::Mat, MOTION_HIST>, BODIES> hand_hist_{};
    std::array<std::array<uint8_t, MOTION_HIST>, BODIES> hold_hist_{};
    std::array<std::array<float, MOTION_HIST>, BODIES> sign_w_hist_{};
    std::array<float, BODIES> sign_w_{};
    std::array<std::array<float, MOTION_HIST>, BODIES> sit_w_hist_{};
    std::array<float, BODIES> sit_w_{};
    bool action_standing_ = false;
    bool action_was_entrance_ = false;
    int salute_wave_ticks_ = 0;
    int phase_lag(int phase) const;
    int hist_head_ = 0;
    wwe13_cheer::Cheer cheer_;
    bool live_ = false;
    int facing_at_ = 0;                             // (the manager's +0x2B8: the next group to face)
    wwe13_signs::Signs signs_;                      // [step 12]
    std::vector<wwe13_signs::Man> men_;
    bool men_fresh_ = false;                        // (men not yet chosen for)
    std::array<int, BODIES> hand_bone_{ -1, -1, -1, -1, -1, -1 };
    std::array<wwe13_motion::Mat, BODIES> hand_{};
};

}  // namespace wwe13_stands
