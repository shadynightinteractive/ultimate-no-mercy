// aki_crowd_rig -- an AKI (WWF No Mercy) Create-a-Wrestler fan put on WWE '13's audience skeleton.
//
// The ringside fans of a WWE '13 arena are whole 3D people posed each update by WWE '13's own crowd motions
// (wwe13_stands / wwe13_motion: six audience bodies, one skeleton each, 18 bones). This module takes a fan built from the
// player's No Mercy ROM (aki_crowd_gen: its parts as the ROM has them, in the model's own rest pose) and makes of it ONE
// skinned mesh bound to that skeleton, so the same crowd motions move it:
//
//   classify()   which body segment each AKI part is. The part numbers this project's own code names are taken as they are
//                (ri_akimodel.cpp: 1 the pelvis -- the live bone the native view calls the pelvis --, 5 the head, 9 / 10 the
//                right palm and fingers, 11 the right forearm, 16 the left forearm, 17 / 18 the left palm and fingers, 20 on
//                the head's own extra passes); every other part is told by where it is: below the pelvis a leg (thigh, shin,
//                foot from the top down), beside the trunk an upper arm, on the middle line the trunk.
//   assemble()   the clean T-pose and the weights. The fan's own joints are found on its parts (each limb part's ring
//                toward the body); every bone of the skeleton gets the rigid placement that carries its stretch of the fan
//                onto the bone as WWE '13 binds it (README's body 0 table, or the body's own bind as the stands file has
//                it), lengthwise exactly, crosswise by the slim proportions; and every point gets two bones and a share,
//                blended by its distance along the limb from the joint (shoulder, elbow, wrist, neck, waist, hip, knee).
//                A point's weights are a function of where it is alone, so the points two parts share at a seam get the
//                same weights and the same place: no cracks at the shoulder or the collar, at bind or posed.
//   skin()       WWE '13's skinning (wwe13_body::skin: a row vector times each bone's skin matrix, weighted) for the two
//                bones of each point.
//
// Units and axes. The AKI side: the model's own units, x to the model's left, y up, z to its front (the select photo's
// camera, ri_akimodel.cpp photo_from_model, stands at +z and takes the head's top as its largest y). The WWE '13 side:
// y down, -z to the front, +x its left (PACK_README), so the turn between them is a half turn about x: no mirror.
//
// Nothing here reads a ROM or a disc, and nothing here depends on the rest of the game: the unit tests build it alone.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace aki_crowd {

using Vec3 = std::array<float, 3>;
using Mat4 = std::array<float, 16>;      // 4x4, row vectors, the translation in the last row (wwe13_motion::Mat)

// ---- WWE '13's audience skeleton ------------------------------------------------------------------------------------------
// The bones the fan is bound to, by WWE '13's own names. A body's bones are found by name, so its own order is kept and
// its skin matrices (wwe13_motion::Player::pose) are used as they come. The two collar bones carry no points of their own
// (PACK_README: the shoulder blends chest and upper arm); they are named because the arms hang from them.
enum Bone : int {
    ROOT = 0, R_MOMO, R_SUNE, L_MOMO, L_SUNE, KOSHI, MUNE, R_SAKOTSU, R_NINOUDE, R_KOTE, R_TE,
    L_SAKOTSU, L_NINOUDE, L_KOTE, L_TE, KUBI, ATAMA, NAMED_BONES
};
const char* bone_name(Bone b);
// (PACK_README calls the rig 18-bone and lists these 17, 0..16. The body's bone the table doesn't list is never weighted,
//  and a body of any bone count is taken: see Skeleton::make.)
constexpr int README_RIG_BONES = 18;

struct RigBone { std::string name; int parent = -1; Vec3 bind{}; };     // bind: its place in the bind pose, the body's world

struct Skeleton {
    std::vector<RigBone> bones;                  // the body's own bones, in its order
    std::array<int, NAMED_BONES> at{};           // each named bone's index in bones
    float foot_y = 93.0f, head_y = -93.0f;       // the body standing: its soles and the top of its head (y down)
    const Vec3& pos(Bone b) const { return bones[size_t(at[size_t(b)])].bind; }
    // PACK_README's exact body 0 T-pose bind table.
    static Skeleton reference();
    // A body's own bones (its names, parents and bind places, e.g. from the stands file). False, and why, if a named bone
    // is missing or the skeleton isn't a standing T-pose the fan can be put on.
    static bool make(std::vector<RigBone> bones, float foot_y, float head_y, Skeleton& out, std::string& why);
};

// ---- the fan as its parts, in the AKI model's own space --------------------------------------------------------------------
enum class Seg : uint8_t {
    Unknown = 0, Pelvis, Torso, Neck, Head,
    UpperArmR, ForearmR, HandR, UpperArmL, ForearmL, HandL,
    ThighR, ShinR, FootR, ThighL, ShinL, FootL
};
const char* seg_name(Seg s);

// Real WWF No Mercy ROM part indices (verified directly from ROM: 9/10/11/12 are +X left arm, 16/17/18/19 are -X right arm).
constexpr int PART_PELVIS = 1, PART_HEAD = 5, PART_R_PALM = 17, PART_R_FINGERS = 18, PART_R_FOREARM = 16,
              PART_L_FOREARM = 11, PART_L_PALM = 9, PART_L_FINGERS = 10, PART_FIRST_EXTRA = 20, PART_LAST = 27;

struct SrcPart {
    int k = 0;                                           // the AKI part's number, 1..27
    Seg seg = Seg::Unknown;                              // (classify fills it)
    std::vector<Vec3> pos;                               // every point is used by a triangle
    std::vector<std::array<float, 2>> uv;                // 0..1 of the fan's one picture
    std::vector<std::array<uint16_t, 3>> tris;
};

// Which segment each part is. False, and why, when the parts aren't a whole standing person in one shared space (then the
// caller keeps WWE '13's own fans).
bool classify(std::vector<SrcPart>& parts, std::string& why);

// ---- the proportions and the blends ----------------------------------------------------------------------------------------
// Everyday slim people (PACK_README lesson 3): the trunk's and the arms' thickness about their own bones, as shares of the
// fan's overall scale. Lengths are never slimmed: every joint lands on its bone.
struct Proportions { float torso_xz = 0.86f, arm_cross = 0.72f, leg_cross = 1.0f, hand = 0.90f; };
// How far each joint's blend reaches, as a share of the shorter limb beside it.
struct Blend { float waist = 0.30f, neck = 0.45f, shoulder = 0.34f, elbow = 0.24f, wrist = 0.20f, hip = 0.24f, knee = 0.22f; };
// The baked shade (the ringside fans are drawn unlit: picture x colour): the darkest a point gets, and the key and fill
// lights' shares. The lights stand above and in front of the fan.
struct Shade { float ambient = 0.62f, key = 0.34f, fill = 0.10f; };
struct RigConfig { Proportions prop; Blend blend; Shade shade; };

// ---- the fan bound ---------------------------------------------------------------------------------------------------------
constexpr int WEIGHT_ONE = 4096;         // a share is n / 4096, as WWE '13's own bodies keep theirs (wwe13_body.cpp)

struct RigVertex {
    Vec3 p{};                            // the bind pose, WWE '13's units (y down)
    Vec3 n{};                            // its normal there
    float u = 0, v = 0;
    uint8_t bone[2] = { 0, 0 };          // the body's own bone indices
    uint16_t w1 = 0;                     // bone[1]'s share, of WEIGHT_ONE; bone[0] has the rest
    uint8_t shade = 255;                 // the baked shade, 255 full
    uint8_t part = 0;                    // the AKI part it came from
    Seg seg = Seg::Unknown;
    uint8_t region = 0;                  // 0 untinted, 1 shirt/upper, 2 hair, 3 pants/lower
};
inline float weight1(const RigVertex& v) { return float(v.w1) / float(WEIGHT_ONE); }
inline float weight0(const RigVertex& v) { return float(WEIGHT_ONE - v.w1) / float(WEIGHT_ONE); }

struct RigMesh {
    std::vector<RigVertex> v;
    std::vector<uint32_t> idx;                           // triangles: one draw
    Vec3 lo{}, hi{};                                     // the bind pose's bounds
    float skull_top = 0;                                 // the head part's own top (hair and hats may stand above it)
    std::vector<uint32_t> wrist_r, wrist_l;              // the points of each hand's ring at the wrist
    std::vector<uint32_t> seam_of;                       // per point: the first point at the same place in the fan (itself if none)
    int welded = 0;                                      // points that share their place with an earlier one
    int hidden = 0;                                      // body triangles left out: an extra pass (the face) lies exactly on them
    int weld_fixed = 0;                                  // points whose weights were settled by another at their place (where three parts meet)
};

// The clean T-pose and its weights (see the top of this file). parts are taken by value: classify() runs on them.
bool assemble(std::vector<SrcPart> parts, const Skeleton& sk, const RigConfig& cfg, RigMesh& out, std::string& why);

// WWE '13's skinning for the fan: mats are the body's skin matrices, one a bone, as wwe13_motion::Player::pose gives them
// (the bone's world turned by the inverse of its bind). out: one place a point, WWE '13's units.
void skin(const RigMesh& m, const Mat4* mats, size_t count, std::vector<Vec3>& out);

// Generates a clean ~220-triangle upper-deck LOD mesh from a full-detail AKI fan mesh, preserving
// silhouette, UVs, bone weights, baked shade, and recolor region tags.
void simplify_lod(const RigMesh& full, RigMesh& lod, float cell_size = 12.0f);

}  // namespace aki_crowd
