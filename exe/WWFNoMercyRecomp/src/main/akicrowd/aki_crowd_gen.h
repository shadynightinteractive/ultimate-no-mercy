// aki_crowd_gen -- the ROM-built AKI ringside crowd: 18 everyday fans made from the player's own WWF No Mercy ROM, to stand
// in a WWE '13 arena's front rows in place of WWE '13's own low-detail audience bodies, moved by WWE '13's own crowd motions.
//
// A fan is a Create-a-Wrestler person the game itself builds: his looks (body type, skin, head, face, hair, shirt, trousers,
// shoes) handed to the game's own model builder (func_80018A3C, run from the ROM -- tools/nomercy_game.py Code.model,
// ri_goldust.cpp nm_model), whose descriptor names every part's mesh, picture and palette among the ROM's files. Nothing is
// captured from a running game: no display list, no fighting stance, no missing face pass (PACK_README lesson 1).
//
//   audit()      the roster read from the ROM: every face a stock costume wears (64 Superstars x 4 costumes), so the crowd
//                wears none of them -- the configured Create-a-Wrestler-only faces are checked against THIS ROM and any a
//                stock costume wears is dropped; the women's faces are the Create-a-Wrestler-only faces left over; the
//                everyday head shapes, hair, hair colours, skin tones and shoes are the ones the roster itself wears; the
//                women's slimmest body type is found by building each and measuring it.
//   generate()   18 fans, 3 for each of WWE '13's six crowd groups (fan group x 3 + picture: the same numbering as the
//                stands' 18 pictures), each on its own group's skeleton: looks drawn (seeded: the same ROM gives the same
//                crowd), the model built, its parts read (extract_parts), their pictures packed into ONE 256 x 256 RGBA
//                atlas, every texel's alpha 255 (pack_atlas: No Mercy's opaque pictures often have the RGBA5551 alpha bit
//                clear, and a plain textured draw would cut holes in the faces), then bound (aki_crowd_rig assemble). One
//                mesh, one picture: one draw a fan archetype.
//   save / load  the pool as a file, so the game builds it once for a ROM, a skeleton set and a configuration (pool_key).
//
// The ROM is reached through Source, so this file and its tests build without the rest of the game. The real one,
// rom_source() (the bottom of this header), is compiled when AKI_CROWD_WITH_ROMIMPORT is defined, on ri_roms / ri_mips.
#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <set>
#include <string>
#include <vector>
#include "aki_crowd_rig.h"

namespace aki_crowd {

using Bytes = std::vector<uint8_t>;

constexpr int GROUPS = 6;                            // WWE '13's crowd groups, a body each (wwe13_stands::BODIES)
constexpr int RINGSIDE_VARIANTS = 8;                 // 8 distinct ringside 3D fan archetypes per crowd group (48 total)
constexpr int BOWL_VARIANTS = 8;                     // 8 separate distinct upper-bowl fan archetypes per group (48 total)
constexpr int VARIANTS = RINGSIDE_VARIANTS + BOWL_VARIANTS; // 16 distinct fan archetypes per group
constexpr int RINGSIDE_ARCHETYPES = GROUPS * RINGSIDE_VARIANTS; // 48 ringside fans
constexpr int BOWL_ARCHETYPES = GROUPS * BOWL_VARIANTS;         // 48 separate upper-bowl fans
constexpr int ARCHETYPES = GROUPS * VARIANTS;        // 96 total distinct ROM-built AKI crowd archetypes
constexpr int ATLAS = 256;                           // a fan's one picture, ATLAS x ATLAS RGBA8
constexpr int APP_SIZE = 0x26;                       // an appearance entry (the ROM's file 1)
constexpr int LOOKS_SIZE = 0x3F;                     // the looks struct the model builder reads
constexpr uint32_t DESC_SIZE = 0x270;                // a model descriptor (ri_akimodel.h)
constexpr uint32_t POOL_VERSION = 13;                // v13: eliminate white/split hair (front/back recolor parity, long-hair overlays, alpha-edge RGB bleed, drop stark-white young hair)

// An appearance entry's fields by index (ri_goldust.cpp APP_FIELDS).
enum App : int {
    BODY = 0, SKIN, RING, RING_C1, RING_C2, UPPER, UPPER_C1, UPPER_C2, ENTR, ENTR_C1, ENTR_C2, WEAPON, GLOVES, GLOVES_C, TATTOO,
    WRIST, WRIST_C, LELBOW, LELBOW_C, RELBOW, RELBOW_C, LKNEE, LKNEE_C, RKNEE, RKNEE_C, BOOTS, BOOTS_C1, BOOTS_C2, HEAD, FACE, HAIR,
    HAIR_C, FRONT_HAIR, FACIAL_HAIR, MASK, HAT, HAT_C, PHOTO
};

struct Looks {
    std::array<uint8_t, APP_SIZE> app{};
    uint8_t& operator[](App f) { return app[size_t(f)]; }
    uint8_t operator[](App f) const { return app[size_t(f)]; }
    Bytes unpacked() const;                  // the 0x3F-byte looks struct (tools/nomercy_game.py APP_TO_LOOKS)
    bool operator==(const Looks& o) const { return app == o.app; }
};

enum class Sex : uint8_t { Male = 0, Female = 1 };

// The player's No Mercy ROM, as much of it as the crowd needs.
class Source {
public:
    virtual ~Source() = default;
    // One of the ROM's files, unpacked, by its number. Null: none.
    virtual const Bytes* file(uint32_t number) const = 0;
    // The game's own model builder on a person's looks: the 0x270-byte descriptor. False, and why, if it stops.
    virtual bool build_model(const Looks& looks, Bytes& desc, std::string& why) const = 0;
    // Every stock costume's appearance entry (ordinals 1-64, four costumes each).
    virtual bool stock_appearances(std::vector<Looks>& out, std::string& why) const = 0;
    // A number that changes with the ROM (the pool file's key).
    virtual uint64_t fingerprint() const = 0;
};

// A piece of the fans' wardrobe: a garment by No Mercy's own CAW id, optional curated 0x10F5 recolour palettes
// (empty = keep garment's original colours), and relative weight.
struct Wear {
    uint8_t id = 0;
    uint8_t weight = 1;
    std::vector<uint8_t> c1;
    std::vector<uint8_t> c2;
};

struct GenConfig {
    uint64_t seed = 202604;
    // Visually verified generic CAW-only men's faces (zero stock wrestlers, zero hidden/cut WWF wrestlers
    // such as Big Show, Gangrel, Mean Street Posse, Headbangers, or Mideon).
    std::vector<uint8_t> male_faces = {
        86, 87, 88, 90, 91, 92, 93, 94, 96, 97, 98, 99, 100, 101,
        102, 103, 104, 105, 106, 107, 109, 110, 111, 112, 113, 114, 115
    };
    // Visually verified generic CAW-only women's faces (Female 14, 16, 19, 20).
    std::vector<uint8_t> female_faces = { 73, 75, 116, 117 };
    int face_scan_max = 0x76;
    int male_body = 0;                       // fallback male body ("Skinny 1")
    int female_body = -1;                    // fallback female body (-1: slimmest women's body the ROM builds)
    int body_scan_max = 22;                  // scan through all male (0..12) and female (13..21) No Mercy bodies
    // Varied body types for natural crowd build diversity (male: Skinny/Medium/Thick/Heavy; female: Petit/Fit).
    std::vector<uint8_t> male_bodies = { 0, 1, 2, 3, 4, 5, 6 };
    std::vector<uint8_t> female_bodies = { 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21 };
    // Curated civilian fan wardrobes (male + female) using No Mercy's 0x10F5 key-colour recolouring
    // alongside varied Attitude Era fan merch, jeans, khakis, slacks, shorts, skirts, and sneakers.
    std::vector<Wear> uppers = {
        // Everyday casual tees, hoodies, sweatshirts, button-downs, flannels, jackets, jerseys
        { 36,  4, { 1, 2, 3, 4, 5, 6, 7, 11, 14, 15, 21, 23, 24, 25, 27 }, {} },       // Plain Tee
        { 96,  3, { 1, 3, 4, 11, 21, 23, 24, 25, 28 }, {} },                            // Hooded Sweatshirt
        { 86,  2, { 1, 2, 3, 4, 11, 14, 23, 24, 25 }, {} },                             // Sweatshirt
        { 100, 2, { 1, 2, 4, 11, 14, 21, 23, 24, 26 }, {} },                            // Casual Long-Sleeve
        { 102, 2, { 1, 11, 21, 23, 24, 25, 26, 28 }, {} },                              // Sweater
        { 56,  1, { 2, 4, 11, 14, 23, 24, 25, 30 }, {} },                               // Plain Button-Down
        { 109, 2, { 1, 2, 3, 4, 23, 24 }, { 2, 11, 14, 6, 1 } },                        // 2 Layers Tee
        { 34,  2, {}, {} },                                                             // Cactus Flannel
        { 52,  1, {}, {} },                                                             // Flannel Vest
        { 59,  2, { 1, 24, 26 }, {} },                                                  // Biker Jacket
        { 123, 1, { 1, 11, 21, 24, 26 }, {} },                                          // Coat/Jacket
        { 1,   1, { 1, 2, 3, 4, 11, 23, 24 }, {} },                                     // Tanktop
        { 118, 1, { 3, 4, 5, 6, 14, 15 }, {} },                                         // Hawaii Shirt
        { 114, 2, { 3, 4, 5, 6, 8, 23, 24 }, { 2, 6, 1 } },                             // Basketball Jersey
        { 117, 1, { 2, 3, 4, 5, 6, 24 }, { 1, 2, 3, 4 } },                              // Soccer Jersey
        // Attitude Era WWF wrestling fan merch (prominent across ringside & stands)
        { 38,  5, {}, {} },                                                             // Austin 3:16 Tee
        { 39,  4, {}, {} },                                                             // WWF Attitude Tee
        { 5,   5, {}, {} },                                                             // The Rock Tee
        { 41,  3, {}, {} },                                                             // Rock Jersey
        { 42,  4, {}, {} },                                                             // DX Jersey
        { 43,  3, {}, {} },                                                             // Austin Jersey
        { 47,  4, {}, {} },                                                             // Y2J Tee
        { 103, 3, {}, {} },                                                             // The Game Tee
        { 46,  2, {}, {} },                                                             // Dudleyz Tee
        { 37,  3, {}, {} },                                                             // Hardyz Tee
        { 17,  2, {}, {} },                                                             // DX Sleeveless
    };
    std::vector<Wear> female_uppers = {
        { 72,  4, { 1, 2, 3, 4, 8, 9, 13, 14, 15, 23, 24, 29 }, {} },                   // Tight T
        { 75,  4, { 1, 2, 3, 8, 9, 13, 14, 18, 23, 24, 28, 29 }, {} },                  // Female Sweater
        { 24,  2, { 1, 2, 3, 4, 8, 9, 13, 14, 15, 19, 29 }, {} },                       // Tank Top F 1
        { 120, 2, { 1, 2, 3, 4, 8, 9, 13, 14, 19, 24, 29 }, {} },                       // Female Top
        { 74,  2, { 1, 2, 3, 8, 9, 14, 23, 24 }, {} },                                  // Casual Top
        { 36,  3, { 1, 2, 3, 4, 8, 9, 13, 14, 15, 23, 24 }, {} },                       // Plain Tee
        { 96,  2, { 1, 3, 8, 9, 11, 14, 23, 24 }, {} },                                 // Hooded Sweatshirt
        { 100, 2, { 1, 2, 3, 4, 14, 23, 24 }, {} },                                     // Casual Long-Sleeve
        { 102, 1, { 1, 2, 11, 23, 24, 28 }, {} },                                       // Sweater
        { 5,   3, {}, {} },                                                             // Rock Tee
        { 38,  3, {}, {} },                                                             // Austin 3:16 Tee
        { 42,  3, {}, {} },                                                             // DX Jersey
        { 39,  2, {}, {} },                                                             // WWF Attitude Tee
        { 47,  2, {}, {} },                                                             // Y2J Tee
        { 37,  2, {}, {} },                                                             // Hardyz Tee
    };
    std::vector<Wear> legs = {
        { 63,  5, {}, {} },                                                             // Blue Jeans 1
        { 64,  3, {}, {} },                                                             // Jeans 2
        { 65,  3, {}, {} },                                                             // Jeans 3
        { 66,  2, {}, {} },                                                             // Jeans 4
        { 78,  4, { 1, 10, 11, 21, 24, 26, 30 }, {} },                                  // Khakis / Chinos / Slacks
        { 56,  3, {}, {} },                                                             // Black Pants
        { 20,  2, {}, {} },                                                             // Denim Shorts 1 (occasional)
        { 116, 1, {}, {} },                                                             // Denim Shorts 2
        { 111, 1, { 1, 3, 4, 11, 23, 24 }, { 2, 6, 1 } },                               // Basketball Shorts
    };
    std::vector<Wear> female_legs = {
        { 63,  5, {}, {} },                                                             // Blue Jeans 1
        { 64,  3, {}, {} },                                                             // Jeans 2
        { 78,  3, { 1, 10, 11, 24, 26, 30 }, {} },                                      // Casual Pants / Khakis
        { 56,  3, {}, {} },                                                             // Black Pants
        { 99,  3, { 1, 3, 4, 8, 11, 23, 24, 28, 30 }, {} },                             // Skirt
        { 93,  2, { 1, 3, 4, 11, 23, 24, 28 }, {} },                                    // Tight Skirt 1
        { 103, 2, { 1, 4, 8, 23, 24, 29 }, {} },                                        // Tight Skirt 2
        { 20,  2, {}, {} },                                                             // Denim Shorts
    };
    std::vector<uint8_t> hair_colours = { 5, 5, 5, 4, 4, 4, 3, 3, 2, 1, 7 };            // natural hair tones (no neon-blue 6, no stark white 0)
    std::vector<uint8_t> male_boots = { 33, 34, 35, 36, 37 };                           // Athletic sneakers 1-5
    std::vector<uint8_t> female_boots = { 33, 34, 35, 54, 55 };                         // Sneakers + Heels 1-2
    // Natural, occasional No Mercy civilian caps/bandanas & eyewear (never excessive; only intact full-neck hats,
    // excluding hat=2 whose No Mercy mesh omits the lower neck cylinder and bakes a flat visor onto part 20).
    std::vector<uint8_t> male_hats = { 4, 5, 6 };                                       // Bandana 1, Backwards Cap, Bandana 2
    std::vector<uint8_t> female_hats = { 4, 6 };                                        // Bandana 1, Bandana 2
    std::vector<uint8_t> hat_colours = { 1, 2, 3, 4, 5, 11, 21, 23, 24, 25 };           // natural cap/bandana colours
    std::vector<uint8_t> glasses = { 20, 19, 4, 18, 15, 16 };                           // Eye Glasses + classic 90s shades
    float hat_chance = 0.14f;                                                           // ~14% of men (~7% of women) wear a cap/hat/bandana
    float glasses_chance = 0.10f;                                                       // ~10% of fans wear glasses/sunglasses
    int boots = -1;                          // -1: use male_boots / female_boots sneaker pools
    int women_of_five = 3;                   // 3 of each group's 8 archetypes are women (~37% women, ~63% men)
    float facial_hair = 0.25f;               // share of men with facial hair
    int max_tries = 8;                       // looks drawn again when a model won't build or bind
    RigConfig rig;
};

// What the roster audit found (see the top of this file).
struct Audit {
    int stock_costumes = 0;
    std::set<uint8_t> stock_faces;                           // every face a stock costume wears: never a fan's
    std::vector<uint8_t> male_faces, female_faces;           // the crowd's faces, after the audit
    std::vector<uint8_t> dropped_faces;                      // configured faces a stock costume of this ROM wears
    bool female_faces_audited = false;                       // the women's faces are the audit's own (not configured)
    int male_body = 0, female_body = -1;                     // (-1: the ROM builds no women's body: an all-male crowd)
    std::vector<uint8_t> male_body_pool, female_body_pool;   // verified varied body builds for each sex
    std::set<uint8_t> female_bodies;
    std::vector<uint8_t> heads[2];                           // by sex: the head shapes the roster wears, most worn first
    std::vector<std::array<uint8_t, 2>> hair[2];             // by sex: (hair, front hair), most worn first
    std::vector<uint8_t> skins, hair_colours, facial_hairs;  // the skin tones, hair colours and (men's) facial hair it wears
    uint8_t boots = 0;
    std::string text() const;                                // for the log
};
bool audit(const Source& src, const GenConfig& cfg, Audit& out, std::string& why);

// A picture's place in a fan's atlas (without its one-texel gutter); shrunk: how many times it was halved to fit.
struct Tile { int x = 0, y = 0, w = 0, h = 0, shrunk = 0; };

struct Archetype {
    int group = 0, variant = 0;
    Sex sex = Sex::Male;
    Looks looks;
    RigMesh mesh;                            // full-detail 3D fan mesh (ringside + lower stands)
    RigMesh lod_mesh;                        // simplified ~220-tri 3D LOD mesh (upper deck)
    std::vector<uint8_t> atlas;              // ATLAS x ATLAS RGBA8 (alpha 255 = untinted, 128 = recolorable fabric/hair)
    std::vector<Tile> tiles;
};

struct Pool {
    uint64_t key = 0;
    std::array<Archetype, ARCHETYPES> fans;
    const Archetype& fan(int group, int variant) const { return fans[size_t(group * VARIANTS + variant)]; }
    const Archetype& ringside_fan(int group, int v) const { return fan(group, v); }
    const Archetype& bowl_fan(int group, int v) const { return fan(group, RINGSIDE_VARIANTS + v); }
};

// The 18 fans (see the top of this file). skeletons: each group's own body. False, and why, when the ROM can't give a
// crowd (the caller keeps WWE '13's own fans). report: the audit and each fan's looks and sizes, for the log.
bool generate(const Source& src, const GenConfig& cfg, const std::array<Skeleton, GROUPS>& skeletons, Pool& out, std::string& why,
              std::string* report = nullptr);
// The pool checked as the game needs it: every fan standing inside its skeleton's height, soles on the floor, wrists on the
// hands' bones, every point's two shares summing to one on bones that carry points, every atlas whole and opaque, and --
// when stock_faces is given -- no fan wearing a stock wrestler's face.
bool validate(const Pool& pool, const std::array<Skeleton, GROUPS>& skeletons, const std::set<uint8_t>* stock_faces, std::string& why);
// What a pool is made from, as one number: the ROM, the configuration, the skeletons.
uint64_t pool_key(const Source& src, const GenConfig& cfg, const std::array<Skeleton, GROUPS>& skeletons);
bool save(const Pool& pool, const std::filesystem::path& path, std::string& why);
bool load(const std::filesystem::path& path, Pool& out, std::string& why);
// The pool to look at outside the game: each fan as fan_G_P.obj (the bind pose, turned y-up) with fan_G_P.mtl and its
// atlas fan_G_P.tga, in folder. For checking a real ROM's crowd by eye.
bool dump(const Pool& pool, const std::filesystem::path& folder, std::string& why);

// ---- the steps, one by one (generate uses them; the tests check each) -------------------------------------------------------
// A model's part as the ROM has it: its points in the model's own space, its picture places in texels, its triangles, and
// its picture decoded -- RGBA8, the palette row of the model's skin applied, every alpha 255.
struct RawPart {
    int k = 0;
    std::vector<Vec3> pos;
    std::vector<std::array<float, 2>> st;
    std::vector<std::array<uint16_t, 3>> tris;
    int tw = 0, th = 0;
    int wrap_s = 0, wrap_t = 0;              // 0 repeated, 1 mirrored, 2 held at its edge
    std::vector<uint8_t> rgba;
    uint64_t tex_id = 0;                     // the same for the same picture and palette
};
bool extract_parts(const Source& src, const Bytes& desc, std::vector<RawPart>& out, std::string& why,
                   bool recolor_upper = false, bool recolor_lower = false, bool recolor_hair_mesh = false);
// The parts' pictures into one atlas (the same picture once; a repeated or mirrored one laid out as far as its part's
// points reach; the largest halved until all fit, the head's and face's last), and the parts with their places in it.
bool pack_atlas(const std::vector<RawPart>& raw, std::vector<SrcPart>& parts, std::vector<uint8_t>& atlas, std::vector<Tile>& tiles, std::string& why);
// Whether a built model is a woman's: its palms wear No Mercy's women's hand picture (ri_akimodel.cpp woman_kit).
bool is_female(const Bytes& desc);

}  // namespace aki_crowd

#ifdef AKI_CROWD_WITH_ROMIMPORT
#include "ri_roms.h"
namespace aki_crowd {
// The player's own No Mercy ROM (USA): rom its bytes, files its files (ri::Roms rom("nomercy") / files("nomercy")). Both
// must outlive the source. Throws what ri::fail throws when the ROM is too short to be No Mercy.
std::unique_ptr<Source> rom_source(const ri::Bytes& rom, const ri::RomFiles& files);
}
#endif
