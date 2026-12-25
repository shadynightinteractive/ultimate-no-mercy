// caw_ext_parts.cpp -- see caw_ext_parts.h.
#include "caw_ext_parts.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>

namespace caw {

// =============================================================================================================================
// The 38 looks fields and the categories
// =============================================================================================================================
namespace {
using S = CawSlot;
using C = CawCategory;

// In the order of the unpacked struct's offsets. Offsets and widths: the game's packer (pack_looks); appearance bytes:
// pack_looks_into_record; names: the appearance format's field names.
constexpr std::array<CawSlotInfo, kLooksFields> kSlots = { {
    { S::BodyType,              0x00, 0x00, 5, C::Body,           0, "body_type" },
    { S::Skin,                  0x01, 0x01, 3, C::Skin,           0, "skin" },
    { S::RingAttire,            0x03, 0x02, 7, C::RingAttire,     0, "ring_attire" },
    { S::RingAttireColour1,     0x04, 0x03, 5, C::RingAttire,     1, "ring_attire_colour_1" },
    { S::RingAttireColour2,     0x05, 0x04, 5, C::RingAttire,     2, "ring_attire_colour_2" },
    { S::UpperBody,             0x06, 0x05, 7, C::UpperBody,      0, "upper_body" },
    { S::UpperBodyColour1,      0x07, 0x06, 5, C::UpperBody,      1, "upper_body_colour_1" },
    { S::UpperBodyColour2,      0x08, 0x07, 5, C::UpperBody,      2, "upper_body_colour_2" },
    { S::EntranceAttire,        0x09, 0x08, 5, C::EntranceAttire, 0, "entrance_attire" },
    { S::EntranceAttireColour1, 0x0A, 0x09, 5, C::EntranceAttire, 1, "entrance_attire_colour_1" },
    { S::EntranceAttireColour2, 0x0B, 0x0A, 5, C::EntranceAttire, 2, "entrance_attire_colour_2" },
    { S::Head,                  0x0C, 0x1C, 4, C::Head,           0, "head" },
    { S::Face,                  0x0F, 0x1D, 7, C::Face,           0, "face" },
    { S::Hair,                  0x12, 0x1E, 5, C::Hair,           0, "hair" },
    { S::HairColour,            0x13, 0x1F, 3, C::Hair,           1, "hair_colour" },
    { S::FrontHair,             0x15, 0x20, 6, C::FrontHair,      0, "front_hair" },
    { S::FacialHair,            0x18, 0x21, 5, C::FacialHair,     0, "facial_hair" },
    { S::Mask,                  0x1B, 0x22, 5, C::Mask,           0, "mask" },
    { S::Gloves,                0x1E, 0x0C, 3, C::Gloves,         0, "gloves" },
    { S::GlovesColour,          0x1F, 0x0D, 5, C::Gloves,         1, "gloves_colour" },
    { S::LeftElbow,             0x21, 0x11, 3, C::ElbowLeft,      0, "left_elbow" },
    { S::LeftElbowColour,       0x22, 0x12, 5, C::ElbowLeft,      1, "left_elbow_colour" },
    { S::RightElbow,            0x24, 0x13, 3, C::ElbowRight,     0, "right_elbow" },
    { S::RightElbowColour,      0x25, 0x14, 5, C::ElbowRight,     1, "right_elbow_colour" },
    { S::Wrist,                 0x27, 0x0F, 3, C::Wrist,          0, "wrist" },
    { S::WristColour,           0x28, 0x10, 5, C::Wrist,          1, "wrist_colour" },
    { S::LeftKnee,              0x2A, 0x15, 4, C::KneeLeft,       0, "left_knee" },
    { S::LeftKneeColour,        0x2B, 0x16, 5, C::KneeLeft,       1, "left_knee_colour" },
    { S::RightKnee,             0x2D, 0x17, 4, C::KneeRight,      0, "right_knee" },
    { S::RightKneeColour,       0x2E, 0x18, 5, C::KneeRight,      1, "right_knee_colour" },
    { S::Boots,                 0x30, 0x19, 6, C::Boots,          0, "boots" },
    { S::BootsColour1,          0x31, 0x1A, 5, C::Boots,          1, "boots_colour_1" },
    { S::BootsColour2,          0x32, 0x1B, 5, C::Boots,          2, "boots_colour_2" },
    { S::Tattoo,                0x33, 0x0E, 5, C::Tattoo,         0, "tattoo" },
    { S::Hat,                   0x36, 0x23, 3, C::Hat,            0, "hat" },
    { S::HatColour,             0x37, 0x24, 5, C::Hat,            1, "hat_colour" },
    { S::Weapon,                0x39, 0x0B, 5, C::Weapon,         0, "weapon" },
    { S::Photo,                 0x3C, 0x25, 7, C::Photo,          0, "photo" },
} };

constexpr int sl(S s) { return static_cast<int>(s); }

constexpr std::array<CawCategoryInfo, kCategories> kCats = { {
    { C::Body,           "body_type",       "Body",            "Body",     sl(S::BodyType),       { -1, -1 }, 5, false, 0 },
    { C::Skin,           "skin",            "Skin",            "Skin",     sl(S::Skin),           { -1, -1 }, 3, false, 0 },
    { C::RingAttire,     "ring_attire",     "Ring Attire",     "Attire",   sl(S::RingAttire),     { sl(S::RingAttireColour1), sl(S::RingAttireColour2) }, 7, true, 1 },
    { C::UpperBody,      "upper_body",      "Upper Body",      "Top",      sl(S::UpperBody),      { sl(S::UpperBodyColour1), sl(S::UpperBodyColour2) }, 7, true, 2 },
    { C::EntranceAttire, "entrance_attire", "Entrance Attire", "Entrance", sl(S::EntranceAttire), { sl(S::EntranceAttireColour1), sl(S::EntranceAttireColour2) }, 5, true, 3 },
    { C::Head,           "head",            "Head",            "Head",     sl(S::Head),           { -1, -1 }, 4, false, 4 },
    { C::Face,           "face",            "Face",            "Face",     sl(S::Face),           { -1, -1 }, 7, true, 10 },
    { C::Hair,           "hair",            "Hair",            "Hair",     sl(S::Hair),           { sl(S::HairColour), -1 }, 5, true, 11 },
    { C::FrontHair,      "front_hair",      "Front Hair",      "Fringe",   sl(S::FrontHair),      { -1, -1 }, 6, true, 12 },
    { C::FacialHair,     "facial_hair",     "Facial Hair",     "Beard",    sl(S::FacialHair),     { -1, -1 }, 5, true, 13 },
    { C::Mask,           "mask",            "Mask",            "Mask",     sl(S::Mask),           { -1, -1 }, 5, true, 14 },
    { C::Gloves,         "gloves",          "Gloves",          "Hands",    sl(S::Gloves),         { sl(S::GlovesColour), -1 }, 3, true, 7 },
    { C::ElbowLeft,      "left_elbow",      "Left Elbow",      "Elbow",    sl(S::LeftElbow),      { sl(S::LeftElbowColour), -1 }, 3, true, 8 },
    { C::ElbowRight,     "right_elbow",     "Right Elbow",     "Elbow",    sl(S::RightElbow),     { sl(S::RightElbowColour), -1 }, 3, true, 8 },
    { C::Wrist,          "wrist",           "Wrist",           "Wrist",    sl(S::Wrist),          { sl(S::WristColour), -1 }, 3, true, 9 },
    { C::KneeLeft,       "left_knee",       "Left Knee",       "Knee",     sl(S::LeftKnee),       { sl(S::LeftKneeColour), -1 }, 4, true, 5 },
    { C::KneeRight,      "right_knee",      "Right Knee",      "Knee",     sl(S::RightKnee),      { sl(S::RightKneeColour), -1 }, 4, true, 5 },
    { C::Boots,          "boots",           "Boots",           "Boots",    sl(S::Boots),          { sl(S::BootsColour1), sl(S::BootsColour2) }, 6, true, 6 },
    { C::Tattoo,         "tattoo",          "Tattoo",          "Tattoo",   sl(S::Tattoo),         { -1, -1 }, 5, false, 15 },
    { C::Hat,            "hat",             "Hat",             "Hat",      sl(S::Hat),            { sl(S::HatColour), -1 }, 3, true, 16 },
    { C::Weapon,         "weapon",          "Weapon",          "Weapon",   sl(S::Weapon),         { -1, -1 }, 5, false, 0 },
    { C::Photo,          "photo",           "Photo",           "Photo",    sl(S::Photo),          { -1, -1 }, 7, false, 0 },
    { C::Accessory1,     "accessory_1",     "Accessory 1",     "Gear",     -1,                    { -1, -1 }, 0, true, 17 },
    { C::Accessory2,     "accessory_2",     "Accessory 2",     "Gear",     -1,                    { -1, -1 }, 0, true, 18 },
} };

// The categories an imported body is made of: without each of them a model of an imported family has a hole.
constexpr C kStructural[] = { C::RingAttire, C::UpperBody, C::Boots, C::Gloves };

std::string lower(std::string_view s) {
    std::string o(s);
    for (char& ch : o) ch = char(std::tolower(static_cast<unsigned char>(ch)));
    return o;
}
}  // namespace

int part_of_offset(int at) {
    if (at >= 8 && at < 8 * 21) return at / 8;
    if (at >= 0xA8 && at < 0xA8 + 8 * 7) return 21 + (at - 0xA8) / 8;
    return 0;
}

const std::array<CawSlotInfo, kLooksFields>& slot_table() { return kSlots; }
const CawSlotInfo& slot_info(CawSlot s) { return kSlots[static_cast<size_t>(s)]; }
const std::array<CawCategoryInfo, kCategories>& category_table() { return kCats; }
const CawCategoryInfo& category_info(CawCategory c) { return kCats[static_cast<size_t>(c)]; }
CawCategory category_of_slot(CawSlot s) { return kSlots[static_cast<size_t>(s)].category; }

std::optional<CawCategory> category_from_key(std::string_view key) {
    const std::string k = lower(key);
    for (const CawCategoryInfo& c : kCats) if (k == c.key) return c.category;
    // (the appearance format's short names, as the importers' notes write them)
    static const std::pair<const char*, C> kAlso[] = {
        { "body", C::Body }, { "ring", C::RingAttire }, { "upper", C::UpperBody }, { "entr", C::EntranceAttire },
        { "lelbow", C::ElbowLeft }, { "relbow", C::ElbowRight }, { "lknee", C::KneeLeft }, { "rknee", C::KneeRight },
        { "accessory", C::Accessory1 },
    };
    for (const auto& [name, c] : kAlso) if (k == name) return c;
    return std::nullopt;
}

std::optional<CawCategory> category_from_looks_offset(int looks_offset) {
    for (const CawSlotInfo& s : kSlots) if (s.looks_offset == looks_offset && s.colour_no == 0) return s.category;
    return std::nullopt;
}

// =============================================================================================================================
// Looks
// =============================================================================================================================
CawLooks looks_from_unpacked(std::span<const uint8_t> un) {
    CawLooks l;
    for (int i = 0; i < kLooksFields; i++) l.v[size_t(i)] = kSlots[size_t(i)].looks_offset < un.size() ? un[kSlots[size_t(i)].looks_offset] : 0;
    return l;
}
void looks_to_unpacked(const CawLooks& l, std::span<uint8_t> un) {
    for (int i = 0; i < kLooksFields; i++) if (kSlots[size_t(i)].looks_offset < un.size()) un[kSlots[size_t(i)].looks_offset] = l.v[size_t(i)];
}
CawLooks looks_from_appearance(std::span<const uint8_t> app) {
    CawLooks l;
    for (int i = 0; i < kLooksFields; i++) l.v[size_t(i)] = kSlots[size_t(i)].app_index < app.size() ? app[kSlots[size_t(i)].app_index] : 0;
    return l;
}
void looks_to_appearance(const CawLooks& l, std::span<uint8_t> app) {
    for (int i = 0; i < kLooksFields; i++) if (kSlots[size_t(i)].app_index < app.size()) app[kSlots[size_t(i)].app_index] = l.v[size_t(i)];
}

std::array<uint8_t, kPackedLooksBytes> pack_looks(const CawLooks& l) {
    std::array<uint8_t, kPackedLooksBytes> out{};
    unsigned bit = 0;                                    // the next free bit, counted from bit 0 of byte 0
    for (int i = 0; i < kLooksFields; i++) {
        const unsigned width = kSlots[size_t(i)].bits;
        const uint32_t value = l.v[size_t(i)] & ((1u << width) - 1u);
        for (unsigned k = 0; k < width; k++)
            if (value >> k & 1u) out[(bit + k) >> 3] = uint8_t(out[(bit + k) >> 3] | (1u << ((bit + k) & 7)));
        bit += width;
    }
    return out;
}
CawLooks unpack_looks(std::span<const uint8_t> packed) {
    CawLooks l;
    unsigned bit = 0;
    for (int i = 0; i < kLooksFields; i++) {
        const unsigned width = kSlots[size_t(i)].bits;
        uint32_t value = 0;
        for (unsigned k = 0; k < width; k++) {
            const size_t byte = (bit + k) >> 3;
            if (byte < packed.size() && (packed[byte] >> ((bit + k) & 7) & 1u)) value |= 1u << k;
        }
        l.v[size_t(i)] = uint8_t(value);
        bit += width;
    }
    return l;
}
bool fits_packed(const CawLooks& l, int* first_bad_slot) {
    for (int i = 0; i < kLooksFields; i++)
        if (l.v[size_t(i)] > pack_max_of_bits(kSlots[size_t(i)].bits)) { if (first_bad_slot) *first_bad_slot = i; return false; }
    return true;
}
bool packed_is_key(std::span<const uint8_t> packed) {
    return packed.size() >= size_t(kPackedLooksBytes) && (packed[kPackedLooksBytes - 1] & 0x80) != 0;
}

// =============================================================================================================================
// Sources, families
// =============================================================================================================================
namespace {
struct SourceRow { const char* tag; const char* key; const char* name; };
constexpr SourceRow kSourceRows[kSources] = {
    { "NM",      "nomercy",    "WWF No Mercy" },
    { "WM2K",    "wm2000",     "WWF WrestleMania 2000" },
    { "REV",     "revenge",    "WCW/nWo Revenge" },
    { "VPW2",    "vpw2",       "Virtual Pro Wrestling 2" },
    { "WT",      "worldtour",  "WCW vs. nWo: World Tour" },
    { "VPW64",   "vpw64",      "Virtual Pro Wrestling 64" },
    { "NM+",     "nmplus",     "No Mercy Plus V3" },
    { "BB",      "baddblood",  "WWF WarZone - Badd Blood" },
    { "Custom",  "custom",     "Custom" },
};
constexpr const char* kSkeletonKeys[] = { "nm", "wm2k", "aki97" };
}  // namespace

const char* source_tag(CawSource s) { return kSourceRows[static_cast<size_t>(s) < size_t(kSources) ? static_cast<size_t>(s) : size_t(kSources) - 1].tag; }
const char* source_key(CawSource s) { return kSourceRows[static_cast<size_t>(s) < size_t(kSources) ? static_cast<size_t>(s) : size_t(kSources) - 1].key; }
const char* source_name(CawSource s) { return kSourceRows[static_cast<size_t>(s) < size_t(kSources) ? static_cast<size_t>(s) : size_t(kSources) - 1].name; }
std::optional<CawSource> source_from_key(std::string_view key) {
    const std::string k = lower(key);
    for (int i = 0; i < kSources; i++) if (k == kSourceRows[i].key) return static_cast<CawSource>(i);
    return std::nullopt;
}
CawSource source_from_game_name(std::string_view game) {
    const std::string g = lower(game);
    const auto has = [&](const char* w) { return g.find(w) != std::string::npos; };
    if (has("wrestlemania 2000")) return has("badd blood") ? CawSource::BaddBlood : CawSource::WM2000;
    if (has("badd blood")) return CawSource::BaddBlood;
    if (has("revenge")) return CawSource::Revenge;
    if (has("virtual pro wrestling 64")) return CawSource::VPW64;
    if (has("virtual pro wrestling 2")) return CawSource::VPW2;
    if (has("world tour")) return CawSource::WorldTour;
    if (has("no mercy plus")) return CawSource::NoMercyPlus;
    if (has("no mercy")) return CawSource::NoMercy;
    return CawSource::Custom;
}
const char* skeleton_key(CawSkeleton s) { return kSkeletonKeys[static_cast<size_t>(s) < 3 ? static_cast<size_t>(s) : 0]; }
std::optional<CawSkeleton> skeleton_from_key(std::string_view key) {
    const std::string k = lower(key);
    for (int i = 0; i < 3; i++) if (k == kSkeletonKeys[i]) return static_cast<CawSkeleton>(i);
    return std::nullopt;
}
CawSkeleton skeleton_of_descriptor(std::span<const uint8_t> desc) {
    if (desc.size() < size_t(kDescBytes) || be32(desc, kDescSkelMagic) != kSkelMagicWm) return CawSkeleton::NoMercy;
    return (be32(desc, kDescSkelFlags) & kSkelFlagRev) ? CawSkeleton::Aki97 : CawSkeleton::Wm2k;
}

// =============================================================================================================================
// Tints
// =============================================================================================================================
namespace {
struct TintRow { const char* name; Rgb c; };
constexpr TintRow kTintRows[kTints] = {
    { "As imported", { 128, 128, 128 } },
    { "White", { 248, 248, 248 } },   { "Silver", { 192, 196, 204 } },  { "Grey", { 128, 128, 136 } },   { "Charcoal", { 72, 72, 80 } },
    { "Black", { 40, 40, 44 } },      { "Red", { 216, 32, 32 } },       { "Crimson", { 152, 16, 32 } },  { "Maroon", { 104, 24, 40 } },
    { "Orange", { 240, 128, 24 } },   { "Gold", { 232, 184, 48 } },     { "Yellow", { 248, 232, 56 } },  { "Lime", { 152, 216, 40 } },
    { "Green", { 40, 160, 56 } },     { "Forest", { 24, 96, 48 } },     { "Teal", { 24, 144, 136 } },    { "Cyan", { 56, 208, 224 } },
    { "Sky", { 96, 168, 240 } },      { "Blue", { 40, 88, 216 } },      { "Navy", { 24, 40, 120 } },     { "Indigo", { 72, 48, 168 } },
    { "Purple", { 128, 48, 176 } },   { "Violet", { 176, 104, 224 } },  { "Magenta", { 216, 40, 176 } }, { "Pink", { 248, 152, 192 } },
    { "Hot Pink", { 240, 72, 136 } }, { "Brown", { 120, 72, 40 } },     { "Tan", { 200, 160, 112 } },    { "Olive", { 120, 128, 48 } },
    { "Bronze", { 176, 120, 56 } },   { "Cream", { 240, 228, 196 } },   { "Steel", { 96, 120, 152 } },
};
}  // namespace

Rgb tint_colour(int index) { return kTintRows[index >= 0 && index < kTints ? index : 0].c; }
const char* tint_name(int index) { return kTintRows[index >= 0 && index < kTints ? index : 0].name; }

bool colour_is_skin(Rgb c) {
    const double r = c.r / 255.0, g = c.g / 255.0, b = c.b / 255.0;
    const double mx = std::max({ r, g, b }), mn = std::min({ r, g, b });
    if (mx <= 0.0 || mx == mn) return false;
    const double sat = (mx - mn) / mx;
    double hue;
    if (r == mx) hue = (g - b) / (mx - mn);
    else if (g == mx) hue = 2.0 + (b - r) / (mx - mn);
    else hue = 4.0 + (r - g) / (mx - mn);
    hue *= 60.0;
    if (hue < 0) hue += 360.0;
    return (hue < 50.0 || hue > 345.0) && sat >= 0.15 && sat <= 0.78 && mx >= 0.22 && c.r > c.b + 25;
}

Bytes tint_palette(std::span<const uint8_t> pal, int index) {
    Bytes out(pal.begin(), pal.end());
    if (index <= 0 || index >= kTints) return out;
    const Rgb t = tint_colour(index);
    const size_t n = pal.size() / 2;
    const auto rgb_of = [](uint32_t v) { return Rgb{ uint8_t((v >> 11 & 31) << 3), uint8_t((v >> 6 & 31) << 3), uint8_t((v >> 1 & 31) << 3) }; };
    const auto lum_of = [](Rgb c) { return (77 * c.r + 150 * c.g + 29 * c.b) >> 8; };
    // The brightest cloth colour: the tint's full strength is given to it, the others in proportion.
    int top = 0;
    std::vector<uint8_t> cloth(n, 0);
    for (size_t i = 0; i < n; i++) {
        const uint32_t v = be16(pal, 2 * i);
        if (v == 0 || !(v & 1)) continue;                 // a padding entry, or a clear one
        const Rgb c = rgb_of(v);
        if (colour_is_skin(c)) continue;
        cloth[i] = 1;
        top = std::max(top, lum_of(c));
    }
    if (top <= 0) top = 1;
    for (size_t i = 0; i < n; i++) {
        if (!cloth[i]) continue;
        const uint32_t v = be16(pal, 2 * i);
        const int s256 = std::min(256, lum_of(rgb_of(v)) * 256 / top);
        const int k = 51 + (205 * s256 >> 8);               // 20% of the tint in the darkest folds, all of it at the top
        const auto ch = [&](int tc) { return uint32_t(std::min(255, tc * k >> 8)) >> 3; };
        put_be16(out, 2 * i, ch(t.r) << 11 | ch(t.g) << 6 | ch(t.b) << 1 | 1u);
    }
    return out;
}

// =============================================================================================================================
// Labels
// =============================================================================================================================
std::string tagged_label(CawSource s, std::string_view label) {
    std::string o = "[";
    o += source_tag(s);
    o += "] ";
    o += label;
    return o;
}
std::string menu_label(std::string_view label, size_t max_chars) {
    std::string o;
    for (size_t i = 0; i < label.size();) {
        const unsigned char ch = static_cast<unsigned char>(label[i]);
        if (ch < 0x80) { o += (ch >= 0x20 && ch != 0x7F) ? char(ch) : ' '; i++; continue; }
        // one '?' for each character past ASCII (its UTF-8 bytes skipped together)
        size_t n = (ch & 0xE0) == 0xC0 ? 2 : (ch & 0xF0) == 0xE0 ? 3 : (ch & 0xF8) == 0xF0 ? 4 : 1;
        o += '?';
        i += std::min(n, label.size() - i);
    }
    if (o.size() > max_chars) o.resize(max_chars);
    while (!o.empty() && o.back() == ' ') o.pop_back();
    return o;
}

bool CawResolved::empty() const {
    if (!fields.empty()) return false;
    for (uint8_t o : own) if (o) return false;
    return true;
}

// =============================================================================================================================
// SHA-1, CRC-32, FNV, hex, files
// =============================================================================================================================
std::string sha1_hex(std::span<const uint8_t> data) {
    uint32_t h[5] = { 0x67452301u, 0xEFCDAB89u, 0x98BADCFEu, 0x10325476u, 0xC3D2E1F0u };
    const uint64_t bits = uint64_t(data.size()) * 8;
    Bytes msg(data.begin(), data.end());
    msg.push_back(0x80);
    while (msg.size() % 64 != 56) msg.push_back(0);
    for (int i = 7; i >= 0; i--) msg.push_back(uint8_t(bits >> (8 * i)));
    const auto rol = [](uint32_t v, int n) { return v << n | v >> (32 - n); };
    for (size_t at = 0; at < msg.size(); at += 64) {
        uint32_t w[80];
        for (int i = 0; i < 16; i++) w[i] = be32(msg, at + 4 * size_t(i));
        for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999u; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1u; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDCu; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6u; }
            const uint32_t t = rol(a, 5) + f + e + k + w[i];
            e = d; d = c; c = rol(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    char buf[41];
    snprintf(buf, sizeof buf, "%08x%08x%08x%08x%08x", h[0], h[1], h[2], h[3], h[4]);
    return buf;
}

uint32_t crc32(std::span<const uint8_t> data) {
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t c = i;
            for (int k = 0; k < 8; k++) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    uint32_t c = 0xFFFFFFFFu;
    for (uint8_t b : data) c = table[(c ^ b) & 0xFF] ^ (c >> 8);
    return c ^ 0xFFFFFFFFu;
}

uint64_t fnv1a64(std::span<const uint8_t> data, uint64_t seed) {
    uint64_t h = seed;
    for (uint8_t b : data) { h ^= b; h *= 0x100000001B3ull; }
    return h;
}

std::string to_hex(std::span<const uint8_t> data) {
    static const char* d = "0123456789abcdef";
    std::string s;
    s.reserve(data.size() * 2);
    for (uint8_t b : data) { s += d[b >> 4]; s += d[b & 15]; }
    return s;
}
bool from_hex(std::string_view hex, Bytes& out) {
    out.clear();
    if (hex.size() % 2) return false;
    const auto val = [](char ch) -> int {
        if (ch >= '0' && ch <= '9') return ch - '0';
        if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
        if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < hex.size(); i += 2) {
        const int a = val(hex[i]), b = val(hex[i + 1]);
        if (a < 0 || b < 0) { out.clear(); return false; }
        out.push_back(uint8_t(a << 4 | b));
    }
    return true;
}

bool read_file(const fs::path& p, Bytes& out) {
    out.clear();
    std::ifstream f(p, std::ios::binary | std::ios::ate);
    if (!f.good()) return false;
    const std::streamoff size = f.tellg();
    if (size < 0) return false;
    out.resize(static_cast<size_t>(size));
    f.seekg(0, std::ios::beg);
    if (size > 0) f.read(reinterpret_cast<char*>(out.data()), size);
    if (f.gcount() != size) { out.clear(); return false; }
    return true;
}
bool write_file_atomic(const fs::path& p, std::span<const uint8_t> data) {
    std::error_code ec;
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    fs::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream o(tmp, std::ios::binary | std::ios::trunc);
        if (!o) return false;
        o.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
        if (!o) return false;
    }
    fs::rename(tmp, p, ec);
    if (ec) { fs::remove(tmp, ec); return false; }
    return true;
}
bool write_text_atomic(const fs::path& p, std::string_view text) {
    return write_file_atomic(p, std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(text.data()), text.size()));
}

// =============================================================================================================================
// JSON
// =============================================================================================================================
namespace json {

const Value* Value::get(std::string_view key) const {
    if (type != Type::Object) return nullptr;
    for (const auto& kv : object) if (kv.first == key) return &kv.second;
    return nullptr;
}
Value& Value::set(std::string key, Value v) {
    if (type != Type::Object) { *this = make_object(); }
    for (auto& kv : object) if (kv.first == key) { kv.second = std::move(v); return kv.second; }
    object.emplace_back(std::move(key), std::move(v));
    return object.back().second;
}
Value& Value::push(Value v) {
    if (type != Type::Array) { *this = make_array(); }
    array.push_back(std::move(v));
    return array.back();
}
long long Value::as_int(long long fallback) const {
    if (type == Type::Number) return static_cast<long long>(std::llround(number));
    if (type == Type::Bool) return boolean ? 1 : 0;
    if (type == Type::String && !string.empty()) {
        char* end = nullptr;
        const long long v = std::strtoll(string.c_str(), &end, 0);
        if (end && *end == 0) return v;
    }
    return fallback;
}
std::string Value::as_string(std::string fallback) const { return type == Type::String ? string : fallback; }

namespace {
struct Parser {
    std::string_view s;
    size_t at = 0;
    std::string err;
    int depth = 0;

    bool fail(const char* what) {
        if (err.empty()) { err = what; err += " at byte " + std::to_string(at); }
        return false;
    }
    void ws() { while (at < s.size() && (s[at] == ' ' || s[at] == '\t' || s[at] == '\r' || s[at] == '\n')) at++; }
    bool lit(std::string_view word) {
        if (s.substr(at, word.size()) != word) return false;
        at += word.size();
        return true;
    }
    static void utf8(std::string& o, uint32_t c) {
        if (c < 0x80) o += char(c);
        else if (c < 0x800) { o += char(0xC0 | c >> 6); o += char(0x80 | (c & 0x3F)); }
        else if (c < 0x10000) { o += char(0xE0 | c >> 12); o += char(0x80 | (c >> 6 & 0x3F)); o += char(0x80 | (c & 0x3F)); }
        else { o += char(0xF0 | c >> 18); o += char(0x80 | (c >> 12 & 0x3F)); o += char(0x80 | (c >> 6 & 0x3F)); o += char(0x80 | (c & 0x3F)); }
    }
    bool hex4(uint32_t& v) {
        if (at + 4 > s.size()) return fail("a short \\u escape");
        v = 0;
        for (int i = 0; i < 4; i++) {
            const char ch = s[at++];
            v <<= 4;
            if (ch >= '0' && ch <= '9') v |= uint32_t(ch - '0');
            else if (ch >= 'a' && ch <= 'f') v |= uint32_t(ch - 'a' + 10);
            else if (ch >= 'A' && ch <= 'F') v |= uint32_t(ch - 'A' + 10);
            else return fail("a bad \\u escape");
        }
        return true;
    }
    bool str(std::string& out) {
        if (at >= s.size() || s[at] != '"') return fail("a string was expected");
        at++;
        out.clear();
        while (at < s.size()) {
            const char ch = s[at++];
            if (ch == '"') return true;
            if (ch != '\\') { out += ch; continue; }
            if (at >= s.size()) break;
            const char e = s[at++];
            switch (e) {
            case '"': out += '"'; break;
            case '\\': out += '\\'; break;
            case '/': out += '/'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                uint32_t c = 0;
                if (!hex4(c)) return false;
                if (c >= 0xD800 && c < 0xDC00 && at + 1 < s.size() && s[at] == '\\' && s[at + 1] == 'u') {
                    at += 2;
                    uint32_t lo = 0;
                    if (!hex4(lo)) return false;
                    if (lo >= 0xDC00 && lo < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
                }
                utf8(out, c);
                break;
            }
            default: return fail("an unknown escape");
            }
        }
        return fail("a string with no end");
    }
    bool value(Value& out) {
        if (++depth > 64) return fail("nested too deep");
        ws();
        if (at >= s.size()) return fail("a value was expected");
        const char ch = s[at];
        bool ok = true;
        if (ch == '{') {
            at++;
            out = Value::make_object();
            ws();
            if (at < s.size() && s[at] == '}') at++;
            else for (;;) {
                ws();
                std::string key;
                if (!str(key)) { ok = false; break; }
                ws();
                if (at >= s.size() || s[at] != ':') { ok = fail("a ':' was expected"); break; }
                at++;
                Value v;
                if (!value(v)) { ok = false; break; }
                out.object.emplace_back(std::move(key), std::move(v));
                ws();
                if (at < s.size() && s[at] == ',') { at++; continue; }
                if (at < s.size() && s[at] == '}') { at++; break; }
                ok = fail("a ',' or '}' was expected");
                break;
            }
        } else if (ch == '[') {
            at++;
            out = Value::make_array();
            ws();
            if (at < s.size() && s[at] == ']') at++;
            else for (;;) {
                Value v;
                if (!value(v)) { ok = false; break; }
                out.array.push_back(std::move(v));
                ws();
                if (at < s.size() && s[at] == ',') { at++; continue; }
                if (at < s.size() && s[at] == ']') { at++; break; }
                ok = fail("a ',' or ']' was expected");
                break;
            }
        } else if (ch == '"') {
            out = Value();
            out.type = Value::Type::String;
            ok = str(out.string);
        } else if (lit("true")) out = Value(true);
        else if (lit("false")) out = Value(false);
        else if (lit("null")) out = Value();
        else {
            const size_t b = at;
            if (at < s.size() && (s[at] == '-' || s[at] == '+')) at++;
            while (at < s.size() && (std::isdigit(static_cast<unsigned char>(s[at])) || s[at] == '.' || s[at] == 'e' || s[at] == 'E' || s[at] == '-' || s[at] == '+')) at++;
            if (at == b) ok = fail("a value was expected");
            else {
                const std::string num(s.substr(b, at - b));
                char* end = nullptr;
                const double d = std::strtod(num.c_str(), &end);
                if (!end || *end) ok = fail("a bad number");
                else out = Value(d);
            }
        }
        depth--;
        return ok;
    }
};

void dump_string(std::string& o, std::string_view s) {
    o += '"';
    for (const char ch : s) {
        const unsigned char u = static_cast<unsigned char>(ch);
        switch (ch) {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        case '\t': o += "\\t"; break;
        default:
            if (u < 0x20) { char b[8]; snprintf(b, sizeof b, "\\u%04x", u); o += b; }
            else o += ch;
        }
    }
    o += '"';
}
void dump_value(std::string& o, const Value& v, int indent, int level) {
    const auto nl = [&](int lv) {
        if (indent < 0) return;
        o += '\n';
        o.append(size_t(indent) * size_t(lv), ' ');
    };
    switch (v.type) {
    case Value::Type::Null: o += "null"; break;
    case Value::Type::Bool: o += v.boolean ? "true" : "false"; break;
    case Value::Type::Number: {
        char b[40];
        if (std::isfinite(v.number) && v.number == std::floor(v.number) && std::fabs(v.number) < 9.0e15) snprintf(b, sizeof b, "%lld", static_cast<long long>(v.number));
        else if (std::isfinite(v.number)) snprintf(b, sizeof b, "%.17g", v.number);
        else snprintf(b, sizeof b, "null");
        o += b;
        break;
    }
    case Value::Type::String: dump_string(o, v.string); break;
    case Value::Type::Array: {
        // (a list of plain numbers stays on one line: the 38 looks values, a part's file fields)
        bool plain = true;
        for (const Value& e : v.array) if (!e.is_number()) { plain = false; break; }
        o += '[';
        for (size_t i = 0; i < v.array.size(); i++) {
            if (i) o += (indent < 0 || plain) ? ", " : ",";
            if (!plain) nl(level + 1);
            dump_value(o, v.array[i], indent, level + 1);
        }
        if (!plain && !v.array.empty()) nl(level);
        o += ']';
        break;
    }
    case Value::Type::Object:
        o += '{';
        for (size_t i = 0; i < v.object.size(); i++) {
            if (i) o += indent < 0 ? ", " : ",";
            nl(level + 1);
            dump_string(o, v.object[i].first);
            o += ": ";
            dump_value(o, v.object[i].second, indent, level + 1);
        }
        if (!v.object.empty()) nl(level);
        o += '}';
        break;
    }
}
}  // namespace

bool parse(std::string_view text, Value& out, std::string* error) {
    Parser p;
    p.s = text;
    if (text.size() >= 3 && static_cast<unsigned char>(text[0]) == 0xEF && static_cast<unsigned char>(text[1]) == 0xBB &&
        static_cast<unsigned char>(text[2]) == 0xBF) p.at = 3;            // (a byte order mark: Windows editors add one)
    bool ok = p.value(out);
    if (ok) {
        p.ws();
        if (p.at != text.size()) ok = p.fail("text after the value");
    }
    if (!ok) { out = Value(); if (error) *error = p.err; }
    return ok;
}
std::string dump(const Value& v, int indent) {
    std::string o;
    dump_value(o, v, indent, 0);
    return o;
}

}  // namespace json

// =============================================================================================================================
// A part's content hash and its manifest form
// =============================================================================================================================
namespace {

void hash_ref(Bytes& b, const CawExtPart& p, const CawFileRef& r) {
    b.push_back(uint8_t(r.kind));
    if (r.kind == CawFileRef::Blob && r.blob < p.blobs.size()) b.insert(b.end(), p.blobs[r.blob].sha.begin(), p.blobs[r.blob].sha.end());
    else if (r.kind == CawFileRef::Stock) { b.push_back(uint8_t(r.stock >> 8)); b.push_back(uint8_t(r.stock)); }
    b.push_back(0xFF);
}

// What a part draws, whatever it is called: the same content from two wrestlers (or two games) hashes alike.
std::string content_hash_of(const CawExtPart& p) {
    Bytes b;
    const std::string head = std::string(category_info(p.category).key) + "|" + skeleton_key(p.skeleton) + "|" + p.base + "|";
    b.insert(b.end(), head.begin(), head.end());
    std::vector<const CawPartSlotPatch*> slots;
    for (const CawPartSlotPatch& s : p.slots) slots.push_back(&s);
    std::sort(slots.begin(), slots.end(), [](const CawPartSlotPatch* a, const CawPartSlotPatch* c) { return a->part < c->part; });
    for (const CawPartSlotPatch* s : slots) {
        b.push_back('S'); b.push_back(s->part);
        hash_ref(b, p, s->mesh); hash_ref(b, p, s->picture); hash_ref(b, p, s->palette);
        b.push_back(s->tail[0]); b.push_back(s->tail[1]);
    }
    std::vector<const CawRawPatch*> raws;
    for (const CawRawPatch& r : p.raw) raws.push_back(&r);
    std::sort(raws.begin(), raws.end(), [](const CawRawPatch* a, const CawRawPatch* c) { return a->offset < c->offset; });
    for (const CawRawPatch* r : raws) {
        b.push_back('R'); b.push_back(uint8_t(r->offset >> 8)); b.push_back(uint8_t(r->offset));
        b.push_back(uint8_t(r->bytes.size() >> 8)); b.push_back(uint8_t(r->bytes.size()));
        b.insert(b.end(), r->bytes.begin(), r->bytes.end());
    }
    std::vector<const CawRawField*> fields;
    for (const CawRawField& f : p.raw_fields) fields.push_back(&f);
    std::sort(fields.begin(), fields.end(), [](const CawRawField* a, const CawRawField* c) { return a->offset < c->offset; });
    for (const CawRawField* f : fields) {
        b.push_back('F'); b.push_back(uint8_t(f->offset >> 8)); b.push_back(uint8_t(f->offset));
        hash_ref(b, p, f->file);
        if (f->paired_pic.kind != CawFileRef::None) {
            b.push_back('P');
            hash_ref(b, p, f->paired_pic);
        }
        if (f->pic_offset) {
            b.push_back('O'); b.push_back(uint8_t(f->pic_offset >> 8)); b.push_back(uint8_t(f->pic_offset));
        }
        if (f->stock_colours) b.push_back('C');
    }
    return sha1_hex(b);
}

const char* blob_kind_key_impl(CawBlobKind k) {
    switch (k) {
    case CawBlobKind::Mesh: return "mesh";
    case CawBlobKind::Picture: return "picture";
    case CawBlobKind::Palette: return "palette";
    default: return "other";
    }
}
CawBlobKind blob_kind_from(std::string_view k) {
    if (k == "mesh") return CawBlobKind::Mesh;
    if (k == "picture") return CawBlobKind::Picture;
    if (k == "palette") return CawBlobKind::Palette;
    return CawBlobKind::Other;
}

// A file field in a manifest: null, a number (the index of one of the part's blobs), or "0x1112" (a cartridge file).
bool ref_from_json(const json::Value* v, size_t blobs, CawFileRef& out) {
    out = CawFileRef{};
    if (!v || v->is_null()) return true;
    if (v->is_number()) {
        const long long i = v->as_int(-1);
        if (i < 0 || size_t(i) >= blobs) return false;
        out.kind = CawFileRef::Blob; out.blob = uint32_t(i);
        return true;
    }
    if (v->is_string()) {
        const long long n = v->as_int(-1);
        if (n <= 0 || n > 0xFFFF) return false;
        out.kind = CawFileRef::Stock; out.stock = uint16_t(n);
        return true;
    }
    return false;
}

bool raw_from_json(const json::Value& list, std::vector<CawRawPatch>& out) {
    if (!list.is_array()) return false;
    for (const json::Value& r : list.array) {
        const json::Value* off = r.get("offset");
        const json::Value* hex = r.get("hex");
        CawRawPatch p;
        if (!off || !hex || !hex->is_string() || !from_hex(hex->string, p.bytes)) return false;
        const long long o = off->as_int(-1);
        if (o < 0 || o + static_cast<long long>(p.bytes.size()) > kDescBytes) return false;
        p.offset = uint16_t(o);
        out.push_back(std::move(p));
    }
    return true;
}

// A file field as a manifest writes it.
json::Value ref_to_json(const CawFileRef& r) {
    if (r.kind == CawFileRef::Blob) return json::Value(int(r.blob));
    if (r.kind == CawFileRef::Stock) { char b[16]; snprintf(b, sizeof b, "0x%04X", unsigned(r.stock)); return json::Value(b); }
    return json::Value();
}
json::Value raw_to_json(const std::vector<CawRawPatch>& raw) {
    json::Value list = json::Value::make_array();
    for (const CawRawPatch& r : raw) {
        json::Value o = json::Value::make_object();
        o.set("offset", int(r.offset));
        o.set("hex", to_hex(r.bytes));
        list.push(std::move(o));
    }
    return list;
}

}  // namespace

const char* blob_kind_key(CawBlobKind k) { return blob_kind_key_impl(k); }
std::string part_content_hash(const CawExtPart& p) { return content_hash_of(p); }

std::string manifest_json(std::string_view pack, CawSource source, const std::vector<CawExtPart>& parts,
                          const std::vector<CawSkeletonBase>& bases, std::string_view about) {
    json::Value j = json::Value::make_object();
    j.set("format", 1);
    j.set("pack", std::string(pack));
    j.set("source", source_key(source));
    if (!about.empty()) j.set("about", std::string(about));
    json::Value bl = json::Value::make_array();
    for (const CawSkeletonBase& b : bases) {
        json::Value o = json::Value::make_object();
        o.set("uid", b.uid);
        o.set("skeleton", skeleton_key(b.skeleton));
        o.set("raw", raw_to_json(b.raw));
        bl.push(std::move(o));
    }
    j.set("bases", std::move(bl));
    json::Value pl = json::Value::make_array();
    for (const CawExtPart& p : parts) {
        json::Value o = json::Value::make_object();
        o.set("uid", p.uid);
        o.set("category", category_info(p.category).key);
        if (p.source != source) o.set("source", source_key(p.source));
        o.set("skeleton", skeleton_key(p.skeleton));
        o.set("label", p.label);
        if (!p.wrestler.empty()) o.set("wrestler", p.wrestler);
        o.set("costume", p.costume);
        o.set("fallback", int(p.fallback));
        o.set("bone", int(p.attach_bone));
        json::Value rc = json::Value::make_array();
        if (p.recolor & kRecolorTint) rc.push("tint");
        if (p.recolor & kRecolorStockParams) rc.push("stock_params");
        if (p.recolor & kRecolorSkinRow) rc.push("skin_row");
        o.set("recolor", std::move(rc));
        json::Value cv = json::Value::make_array();
        for (int c = 0; c < kCategories; c++) if (p.covers & cat_bit(static_cast<CawCategory>(c))) cv.push(kCats[size_t(c)].key);
        o.set("covers", std::move(cv));
        if (!p.base.empty()) o.set("base", p.base);
        json::Value bs = json::Value::make_array();
        for (const CawBlob& b : p.blobs) {
            json::Value bo = json::Value::make_object();
            bo.set("sha", b.sha);
            bo.set("kind", blob_kind_key(b.kind));
            bs.push(std::move(bo));
        }
        o.set("blobs", std::move(bs));
        json::Value ss = json::Value::make_array();
        for (const CawPartSlotPatch& s : p.slots) {
            json::Value so = json::Value::make_object();
            so.set("part", int(s.part));
            so.set("mesh", ref_to_json(s.mesh));
            so.set("picture", ref_to_json(s.picture));
            so.set("palette", ref_to_json(s.palette));
            so.set("tail", to_hex(std::span<const uint8_t>(s.tail, 2)));
            ss.push(std::move(so));
        }
        o.set("slots", std::move(ss));
        if (!p.raw.empty()) o.set("raw", raw_to_json(p.raw));
        if (!p.raw_fields.empty()) {
            json::Value rf = json::Value::make_array();
            for (const CawRawField& f : p.raw_fields) {
                json::Value fo = json::Value::make_object();
                fo.set("offset", int(f.offset));
                fo.set("file", ref_to_json(f.file));
                if (f.paired_pic.kind != CawFileRef::None) fo.set("picture", ref_to_json(f.paired_pic));
                if (f.pic_offset) fo.set("pic_offset", int(f.pic_offset));
                if (f.stock_colours) fo.set("stock_colours", true);
                rf.push(std::move(fo));
            }
            o.set("raw_fields", std::move(rf));
        }
        json::Value pr = json::Value::make_array();
        for (const std::string& u : p.paired) pr.push(u);
        o.set("paired", std::move(pr));
        if (!p.aliases.empty()) {
            json::Value al = json::Value::make_array();
            for (const std::string& a : p.aliases) al.push(a);
            o.set("aliases", std::move(al));
        }
        pl.push(std::move(o));
    }
    j.set("parts", std::move(pl));
    return json::dump(j, 1) + "\n";
}

// =============================================================================================================================
// The registry
// =============================================================================================================================
void CawPartRegistry::clear() {
    parts_.clear(); part_dirs_.clear(); by_uid_.clear(); by_hash_.clear(); by_id_.clear(); bases_.clear();
    for (auto& f : frozen_) f.clear();
    next_id_.fill(0);
    ids_dirty_ = false;
    for (auto& o : order_) o.clear();
    order_ok_ = false;
}

CawPartId CawPartRegistry::take_id(CawCategory c, const std::string& uid) {
    auto& frozen = frozen_[static_cast<size_t>(c)];
    const auto it = frozen.find(uid);
    if (it != frozen.end()) return it->second;
    CawPartId& next = next_id_[static_cast<size_t>(c)];
    if (next < kExtFirstId) {
        next = kExtFirstId;
        for (const auto& kv : frozen) if (kv.second >= next && kv.second < kExtLastId) next = CawPartId(kv.second + 1);
    }
    // (an ID is never given twice, even to a part whose pack is not here today: its number is in ids.json)
    std::set<CawPartId> used;
    for (const auto& kv : frozen) used.insert(kv.second);
    while (next <= kExtLastId && used.count(next)) next++;
    if (next > kExtLastId) return kExtInvalid;
    const CawPartId id = next++;
    frozen[uid] = id;
    ids_dirty_ = true;
    return id;
}

CawPartId CawPartRegistry::add_part(CawExtPart part, CawLoadReport* report) {
    if (part.category >= CawCategory::Count || !category_info(part.category).ext_allowed) {
        if (report) { report->errors++; report->log.push_back("a part of a category that takes no extended parts: " + part.label); }
        return kExtInvalid;
    }
    part.content_hash = content_hash_of(part);
    // Its lasting name is its content's, not its source's: the same part keeps its uid (and so its number, and every
    // costume that wears it) whichever of the player's games brings it.
    if (part.uid.empty()) part.uid = std::string(category_info(part.category).key) + "." + part.content_hash.substr(0, 12);
    if (part.attach_bone == 0 && !part.slots.empty()) part.attach_bone = part.slots.front().part;
    // The same content already in the library (another wrestler's, another game's, another pack's): one part, more names.
    const std::string hkey = std::string(category_info(part.category).key) + ":" + part.content_hash;
    // (A uid already taken by other content is the first one's too: a uid names one part, the first to come.)
    uint32_t dup_index = UINT32_MAX;
    if (const auto h = by_hash_.find(hkey); h != by_hash_.end()) dup_index = h->second;
    else if (const auto u = by_uid_.find(part.uid); u != by_uid_.end()) {
        dup_index = u->second;
        if (report) report->log.push_back("uid " + part.uid + " is already another part's (" + parts_[dup_index].label + "): " + part.label + " folded into it");
    }
    if (dup_index != UINT32_MAX) {
        CawExtPart& first = parts_[dup_index];
        const std::string also = tagged_label(part.source, part.label);
        if (also != tagged_label(first.source, first.label) && std::find(first.aliases.begin(), first.aliases.end(), also) == first.aliases.end())
            first.aliases.push_back(also);
        for (const std::string& a : part.aliases) if (std::find(first.aliases.begin(), first.aliases.end(), a) == first.aliases.end()) first.aliases.push_back(a);
        for (const std::string& u : part.paired) if (std::find(first.paired.begin(), first.paired.end(), u) == first.paired.end()) first.paired.push_back(u);
        if (part.uid != first.uid) by_uid_.emplace(part.uid, dup_index);        // (its other name still finds it)
        if (report) report->duplicates++;
        return first.id;
    }
    part.id = take_id(part.category, part.uid);
    if (part.id == kExtInvalid) {
        if (report) { report->errors++; report->log.push_back(std::string("no extended ID left in ") + category_info(part.category).key); }
        return kExtInvalid;
    }
    const uint32_t index = uint32_t(parts_.size());
    by_uid_[part.uid] = index;
    by_hash_[hkey] = index;
    by_id_[Key{ uint8_t(part.category), part.id }] = index;
    const CawPartId id = part.id;
    parts_.push_back(std::move(part));
    part_dirs_.emplace_back();
    order_ok_ = false;
    if (report) report->parts++;
    return id;
}

void CawPartRegistry::add_base(CawSkeletonBase base) { bases_[base.uid] = std::move(base); }

bool CawPartRegistry::add_manifest(std::string_view json_text, const fs::path& pack_dir, CawLoadReport& report) {
    json::Value j;
    std::string err;
    const std::string where = pack_dir.empty() ? std::string("(text)") : pack_dir.generic_string();
    if (!json::parse(json_text, j, &err) || !j.is_object()) {
        report.errors++;
        report.log.push_back(where + ": caw_parts.json isn't valid JSON (" + err + "): not used");
        return false;
    }
    if (const json::Value* f = j.get("format"); !f || f->as_int() != 1) {
        report.errors++;
        report.log.push_back(where + ": caw_parts.json has no \"format\": 1: not used");
        return false;
    }
    const std::string pack = j.get("pack") ? j.get("pack")->as_string() : pack_dir.filename().generic_string();
    const CawSource pack_source = source_from_key(j.get("source") ? j.get("source")->as_string() : "").value_or(CawSource::Custom);
    if (const json::Value* bases = j.get("bases"); bases && bases->is_array())
        for (const json::Value& b : bases->array) {
            CawSkeletonBase base;
            base.uid = b.get("uid") ? b.get("uid")->as_string() : "";
            base.skeleton = skeleton_from_key(b.get("skeleton") ? b.get("skeleton")->as_string() : "").value_or(CawSkeleton::Wm2k);
            if (base.uid.empty() || !b.get("raw") || !raw_from_json(*b.get("raw"), base.raw)) {
                report.errors++;
                report.log.push_back(where + ": a skeleton base without a uid or with bad bytes: left out");
                continue;
            }
            add_base(std::move(base));
            report.bases++;
        }
    const json::Value* parts = j.get("parts");
    if (!parts || !parts->is_array()) { report.packs++; return true; }
    for (const json::Value& pj : parts->array) {
        CawExtPart p;
        const auto text = [&](const char* k) { const json::Value* v = pj.get(k); return v ? v->as_string() : std::string(); };
        const std::string shown = text("label").empty() ? text("uid") : text("label");
        const auto bad = [&](const std::string& why) {
            report.errors++;
            report.log.push_back(where + ": part " + shown + ": " + why + ": left out");
        };
        const auto cat = category_from_key(text("category"));
        if (!cat) { bad("an unknown category \"" + text("category") + "\""); continue; }
        p.category = *cat;
        p.source = pj.get("source") ? source_from_key(text("source")).value_or(pack_source) : pack_source;
        p.skeleton = skeleton_from_key(text("skeleton")).value_or(CawSkeleton::NoMercy);
        p.uid = text("uid"); p.label = text("label"); p.wrestler = text("wrestler"); p.base = text("base"); p.pack = pack;
        if (p.label.empty()) { bad("no label"); continue; }
        if (const json::Value* v = pj.get("costume")) p.costume = int(v->as_int());
        if (const json::Value* v = pj.get("fallback")) p.fallback = uint8_t(std::clamp<long long>(v->as_int(), 0, 255));
        if (const json::Value* v = pj.get("bone")) p.attach_bone = uint8_t(std::clamp<long long>(v->as_int(), 0, kDescParts));
        if (const json::Value* v = pj.get("recolor"); v && v->is_array())
            for (const json::Value& r : v->array) {
                if (r.as_string() == "tint") p.recolor |= kRecolorTint;
                else if (r.as_string() == "stock_params") p.recolor |= kRecolorStockParams;
                else if (r.as_string() == "skin_row") p.recolor |= kRecolorSkinRow;
            }
        if (const json::Value* v = pj.get("covers"); v && v->is_array())
            for (const json::Value& c : v->array) if (const auto cc = category_from_key(c.as_string())) p.covers |= cat_bit(*cc);
        if (const json::Value* v = pj.get("aliases"); v && v->is_array()) for (const json::Value& a : v->array) if (a.is_string()) p.aliases.push_back(a.string);
        if (const json::Value* v = pj.get("paired"); v && v->is_array()) for (const json::Value& a : v->array) if (a.is_string()) p.paired.push_back(a.string);
        bool ok = true;
        if (const json::Value* v = pj.get("blobs"); v && v->is_array())
            for (const json::Value& b : v->array) {
                CawBlob blob;
                blob.sha = lower(b.get("sha") ? b.get("sha")->as_string() : "");
                blob.kind = blob_kind_from(b.get("kind") ? b.get("kind")->as_string() : "");
                Bytes raw;
                if (blob.sha.size() != 40 || !from_hex(blob.sha, raw)) { ok = false; break; }
                p.blobs.push_back(std::move(blob));
            }
        if (!ok) { bad("a file without a 40-digit SHA-1"); continue; }
        if (const json::Value* v = pj.get("slots"); v && v->is_array())
            for (const json::Value& s : v->array) {
                CawPartSlotPatch sp;
                const long long k = s.get("part") ? s.get("part")->as_int(0) : 0;
                Bytes tail;
                if (k < 1 || k > kDescParts || !ref_from_json(s.get("mesh"), p.blobs.size(), sp.mesh) ||
                    !ref_from_json(s.get("picture"), p.blobs.size(), sp.picture) || !ref_from_json(s.get("palette"), p.blobs.size(), sp.palette)) { ok = false; break; }
                sp.part = uint8_t(k);
                if (const json::Value* t = s.get("tail"); t && t->is_string() && from_hex(t->string, tail) && tail.size() == 2) { sp.tail[0] = tail[0]; sp.tail[1] = tail[1]; }
                p.slots.push_back(sp);
            }
        if (!ok) { bad("a model part outside 1-27 or a file field that names no file"); continue; }
        if (const json::Value* v = pj.get("raw"); v && !raw_from_json(*v, p.raw)) { bad("bad descriptor bytes"); continue; }
        if (const json::Value* v = pj.get("raw_fields"); v && v->is_array())
            for (const json::Value& f : v->array) {
                CawRawField rf;
                const long long o = f.get("offset") ? f.get("offset")->as_int(-1) : -1;
                if (o < 0 || o + 2 > kDescBytes || !ref_from_json(f.get("file"), p.blobs.size(), rf.file)) { ok = false; break; }
                if (const json::Value* pv = f.get("picture"); pv && !ref_from_json(pv, p.blobs.size(), rf.paired_pic)) { ok = false; break; }
                if (const json::Value* po = f.get("pic_offset")) {
                    const long long pvo = po->as_int(-1);
                    if (pvo < 0 || pvo + 2 > kDescBytes) { ok = false; break; }
                    rf.pic_offset = uint16_t(pvo);
                }
                if (const json::Value* sc = f.get("stock_colours"); sc && sc->is_bool()) rf.stock_colours = sc->boolean;
                rf.offset = uint16_t(o);
                p.raw_fields.push_back(rf);
            }
        if (!ok) { bad("a file field outside the descriptor"); continue; }
        if (p.slots.empty() && p.raw.empty() && p.raw_fields.empty()) { bad("it draws nothing"); continue; }
        const size_t before = parts_.size();
        const CawPartId id = add_part(std::move(p), &report);
        if (id != kExtInvalid && parts_.size() > before) part_dirs_.back() = pack_dir;
    }
    report.packs++;
    return true;
}

CawLoadReport CawPartRegistry::load(const fs::path& root, const std::vector<fs::path>& extra) {
    CawLoadReport report;
    root_ = root;
    std::string err;
    std::error_code ec;
    if (fs::exists(root / "ids.json", ec) && !load_ids(root / "ids.json", &err)) {
        report.errors++;
        report.log.push_back("ids.json: " + err + " -- new numbers are given (costumes that name a part by its uid keep it)");
    }
    // Manifests in a set order (a folder listing's order is the file system's): the first to bring a part names it.
    std::vector<fs::path> manifests;
    const auto look = [&](const fs::path& dir) {
        std::error_code e2;
        if (!fs::is_directory(dir, e2)) return;
        if (fs::is_regular_file(dir / "caw_parts.json", e2)) manifests.push_back(dir / "caw_parts.json");
        std::vector<fs::path> subs;
        for (fs::directory_iterator it(dir, e2), end; !e2 && it != end; it.increment(e2)) {
            const std::string name = it->path().filename().generic_string();
            if (name.empty() || name[0] == '_' || name[0] == '.' || name == "blobs") continue;      // (as the wrestlers folder: skipped)
            std::error_code e3;
            if (it->is_directory(e3) && fs::is_regular_file(it->path() / "caw_parts.json", e3)) subs.push_back(it->path() / "caw_parts.json");
        }
        // The source games' own packs first, in the sources' order (the first pack to bring a part names it), then any
        // other folder by name.
        const auto rank = [](const fs::path& m) {
            const auto s = source_from_key(m.parent_path().filename().generic_string());
            return s ? static_cast<int>(*s) : kSources;
        };
        std::sort(subs.begin(), subs.end(), [&](const fs::path& a, const fs::path& b) {
            const int ra = rank(a), rb = rank(b);
            return ra != rb ? ra < rb : a < b;
        });
        manifests.insert(manifests.end(), subs.begin(), subs.end());
    };
    look(root);
    for (const fs::path& d : extra) look(d);
    for (const fs::path& m : manifests) {
        Bytes b;
        if (!read_file(m, b)) { report.errors++; report.log.push_back(m.generic_string() + ": can't be read"); continue; }
        add_manifest(std::string_view(reinterpret_cast<const char*>(b.data()), b.size()), m.parent_path(), report);
    }
    if (ids_dirty_) {
        if (save_ids(root / "ids.json", &err)) ids_dirty_ = false;
        else { report.errors++; report.log.push_back("ids.json can't be written (" + err + "): the new parts' numbers last this run only"); }
    }
    report.log.push_back("extended CAW parts: " + std::to_string(report.parts) + " from " + std::to_string(report.packs) + " pack(s), " +
                         std::to_string(report.duplicates) + " duplicate(s) folded, " + std::to_string(report.errors) + " problem(s)");
    return report;
}

std::string CawPartRegistry::ids_json() const {
    json::Value j = json::Value::make_object();
    j.set("format", 1);
    j.set("about", "Extended CAW part numbers, frozen: a part keeps its number whatever is imported later. Made by the game; "
                   "safe to delete only if no save or wrestler.json names a part by number alone.");
    json::Value ids = json::Value::make_object();
    for (int c = 0; c < kCategories; c++) {
        if (frozen_[size_t(c)].empty()) continue;
        json::Value m = json::Value::make_object();
        for (const auto& [uid, id] : frozen_[size_t(c)]) m.set(uid, int(id));
        ids.set(kCats[size_t(c)].key, std::move(m));
    }
    j.set("ids", std::move(ids));
    return json::dump(j, 1) + "\n";
}
bool CawPartRegistry::ids_from_json(std::string_view text, std::string* error) {
    json::Value j;
    std::string err;
    if (!json::parse(text, j, &err) || !j.is_object() || !j.get("ids") || !j.get("ids")->is_object()) {
        if (error) *error = err.empty() ? "no \"ids\" object" : err;
        return false;
    }
    for (const auto& [ckey, m] : j.get("ids")->object) {
        const auto cat = category_from_key(ckey);
        if (!cat || !m.is_object()) continue;
        for (const auto& [uid, v] : m.object) {
            const long long id = v.as_int(0);
            if (id >= kExtFirstId && id <= kExtLastId) frozen_[static_cast<size_t>(*cat)][uid] = CawPartId(id);
        }
    }
    next_id_.fill(0);
    return true;
}
bool CawPartRegistry::load_ids(const fs::path& file, std::string* error) {
    Bytes b;
    if (!read_file(file, b)) { if (error) *error = "can't be read"; return false; }
    return ids_from_json(std::string_view(reinterpret_cast<const char*>(b.data()), b.size()), error);
}
bool CawPartRegistry::save_ids(const fs::path& file, std::string* error) const {
    if (write_text_atomic(file, ids_json())) return true;
    if (error) *error = "can't be written";
    return false;
}

void CawPartRegistry::rebuild_order() const {
    for (auto& o : order_) o.clear();
    for (uint32_t i = 0; i < parts_.size(); i++) order_[static_cast<size_t>(parts_[i].category)].push_back(i);
    for (auto& o : order_)
        std::sort(o.begin(), o.end(), [&](uint32_t a, uint32_t b) {
            const CawExtPart &x = parts_[a], &y = parts_[b];
            if (x.source != y.source) return x.source < y.source;
            const std::string lx = lower(x.label), ly = lower(y.label);
            if (lx != ly) return lx < ly;
            return x.uid < y.uid;
        });
    order_ok_ = true;
}
const std::vector<uint32_t>& CawPartRegistry::order(CawCategory c) const {
    if (!order_ok_) rebuild_order();
    return order_[static_cast<size_t>(c) < size_t(kCategories) ? static_cast<size_t>(c) : 0];
}

namespace {
bool passes(const CawExtPart& p, const CawMenuFilter& f) {
    if (f.source && p.source != *f.source) return false;
    if (f.skeleton && p.skeleton != *f.skeleton) return false;
    return true;
}
}  // namespace

size_t CawPartRegistry::count(CawCategory c, const CawMenuFilter& f) const {
    if (c >= CawCategory::Count) return 0;
    const auto& o = order(c);
    if (!f.source && !f.skeleton) return o.size();
    size_t n = 0;
    for (uint32_t i : o) if (passes(parts_[i], f)) n++;
    return n;
}
const CawExtPart* CawPartRegistry::at(CawCategory c, size_t index, const CawMenuFilter& f) const {
    if (c >= CawCategory::Count) return nullptr;
    const auto& o = order(c);
    if (!f.source && !f.skeleton) return index < o.size() ? &parts_[o[index]] : nullptr;
    for (uint32_t i : o) if (passes(parts_[i], f)) { if (!index) return &parts_[i]; index--; }
    return nullptr;
}
size_t CawPartRegistry::first_of_source(CawCategory c, CawSource source, const CawMenuFilter& f) const {
    const size_t n = count(c, f);
    for (size_t i = 0; i < n; i++) if (at(c, i, f)->source == source) return i;
    return n;
}
size_t CawPartRegistry::next_source_index(CawCategory c, size_t index, const CawMenuFilter& f) const {
    const size_t n = count(c, f);
    if (!n) return 0;
    if (index >= n) return 0;
    const CawSource here = at(c, index, f)->source;
    for (size_t i = index + 1; i < n; i++) if (at(c, i, f)->source != here) return i;
    return 0;
}
std::optional<size_t> CawPartRegistry::index_of(CawCategory c, CawPartId id, const CawMenuFilter& f) const {
    const size_t n = count(c, f);
    for (size_t i = 0; i < n; i++) if (at(c, i, f)->id == id) return i;
    return std::nullopt;
}
const CawExtPart* CawPartRegistry::find(CawCategory c, CawPartId id) const {
    const auto it = by_id_.find(Key{ uint8_t(c), id });
    return it == by_id_.end() ? nullptr : &parts_[it->second];
}
const CawExtPart* CawPartRegistry::find_uid(std::string_view uid) const {
    const auto it = by_uid_.find(std::string(uid));
    return it == by_uid_.end() ? nullptr : &parts_[it->second];
}
const CawSkeletonBase* CawPartRegistry::find_base(std::string_view uid) const {
    const auto it = bases_.find(std::string(uid));
    return it == bases_.end() ? nullptr : &it->second;
}
std::string CawPartRegistry::display_label(CawCategory c, CawPartId id) const {
    const CawExtPart* p = find(c, id);
    return p ? tagged_label(p->source, p->label) : std::string();
}
std::array<size_t, kSources> CawPartRegistry::counts_by_source(CawCategory c) const {
    std::array<size_t, kSources> n{};
    if (c < CawCategory::Count) for (uint32_t i : order(c)) n[static_cast<size_t>(parts_[i].source)]++;
    return n;
}

// ---- what fits what ---------------------------------------------------------------------------------------------------------
CawSkeleton CawPartRegistry::skeleton_of(const CawExtLooks& ext) const {
    for (int c = 0; c < kCategories; c++) {
        if (!ext.part[size_t(c)]) continue;
        const CawExtPart* p = find(static_cast<CawCategory>(c), ext.part[size_t(c)]);
        if (p && p->skeleton != CawSkeleton::NoMercy) return p->skeleton;
    }
    return CawSkeleton::NoMercy;
}

bool CawPartRegistry::compatible(const CawExtLooks& ext, const CawExtPart& part, std::string* why) const {
    CawExtLooks others = ext;
    others[part.category] = 0;
    for (int c = 0; c < kCategories; c++) {
        if (!others.part[size_t(c)]) continue;
        const CawExtPart* p = find(static_cast<CawCategory>(c), others.part[size_t(c)]);
        if (!p || p->skeleton == part.skeleton) continue;
        if (why) *why = tagged_label(part.source, part.label) + " is built for another skeleton than " + tagged_label(p->source, p->label);
        return false;
    }
    return true;
}

uint32_t CawPartRegistry::complete_set(CawExtLooks& ext, CawCategory changed) const {
    uint32_t touched = 0;
    const auto put = [&](CawCategory c, CawPartId id) {
        if (ext[c] == id) return;
        ext[c] = id;
        if (!id) ext.tint[static_cast<size_t>(c)] = 0;
        touched |= cat_bit(c);
    };
    const auto drop_imported = [&] {
        for (int c = 0; c < kCategories; c++) {
            const CawExtPart* q = ext.part[size_t(c)] ? find(static_cast<CawCategory>(c), ext.part[size_t(c)]) : nullptr;
            if (q && q->skeleton != CawSkeleton::NoMercy) put(static_cast<CawCategory>(c), 0);
        }
    };
    // Whether a remaining imported part's own costume has a part of category `c` (so an empty `c` would be a hole).
    const auto costume_has = [&](CawCategory c) {
        for (int k = 0; k < kCategories; k++) {
            const CawExtPart* q = ext.part[size_t(k)] ? find(static_cast<CawCategory>(k), ext.part[size_t(k)]) : nullptr;
            if (!q || q->skeleton == CawSkeleton::NoMercy) continue;
            for (const std::string& u : q->paired) { const CawExtPart* r = find_uid(u); if (r && r->category == c) return true; }
        }
        return false;
    };
    const CawExtPart* p = ext[changed] ? find(changed, ext[changed]) : nullptr;
    if (!p) {
        // A stock entry was chosen. On an imported body that leaves a hole where a body part must be: the body goes back
        // to No Mercy's own.
        if (skeleton_of(ext) == CawSkeleton::NoMercy) return 0;
        bool hole = false;
        for (C c : kStructural) if (!ext[c] && costume_has(c)) hole = true;
        if (!ext[C::Face] && !ext[C::Mask]) hole = true;
        if (hole) drop_imported();
        return touched;
    }
    if (p->skeleton == CawSkeleton::NoMercy) {
        // A No Mercy-family part is worn on the body the game builds: imported bodies' parts come off.
        drop_imported();
        return touched;
    }
    // An imported-family part. Was the body of this family before?
    bool switching = true;
    for (int c = 0; c < kCategories; c++) {
        if (static_cast<CawCategory>(c) == changed || !ext.part[size_t(c)]) continue;
        const CawExtPart* q = find(static_cast<CawCategory>(c), ext.part[size_t(c)]);
        if (q && q->skeleton == p->skeleton) switching = false;
    }
    for (int c = 0; c < kCategories; c++) {
        const CawCategory cc = static_cast<CawCategory>(c);
        if (cc == changed || !ext.part[size_t(c)]) continue;
        const CawExtPart* q = find(cc, ext.part[size_t(c)]);
        if (!q || q->skeleton != p->skeleton || (p->covers & cat_bit(cc))) put(cc, 0);     // another family's, or under this one
    }
    const auto paired_of = [&](CawCategory c) -> const CawExtPart* {
        for (const std::string& u : p->paired) { const CawExtPart* r = find_uid(u); if (r && r->category == c && r->skeleton == p->skeleton) return r; }
        return nullptr;
    };
    for (C c : kStructural) if (c != changed && !ext[c]) if (const CawExtPart* r = paired_of(c)) put(c, r->id);
    if (changed != C::Face && changed != C::Mask && !ext[C::Face] && !ext[C::Mask]) {
        if (const CawExtPart* r = paired_of(C::Face)) put(C::Face, r->id);
        else if (const CawExtPart* r2 = paired_of(C::Mask)) put(C::Mask, r2->id);
    }
    if (switching)
        for (C c : { C::Accessory1, C::Accessory2 }) if (c != changed && !ext[c]) if (const CawExtPart* r = paired_of(c)) put(c, r->id);
    return touched;
}

// ---- the overlay --------------------------------------------------------------------------------------------------------------
fs::path CawPartRegistry::blob_path(const std::string& sha, const fs::path& pack_dir) const {
    const fs::path rel = fs::path("blobs") / sha.substr(0, 2) / (sha.substr(0, 16) + ".bin");
    if (!pack_dir.empty() && pack_dir != root_) {
        std::error_code ec;
        if (fs::is_regular_file(pack_dir / rel, ec)) return pack_dir / rel;
    }
    return root_ / rel;
}

bool CawPartRegistry::resolve(const CawLooks& looks, const CawExtLooks& ext, CawResolved& out) const {
    out = CawResolved{};
    struct Pick { const CawExtPart* part; uint32_t index; int tint; };
    std::vector<Pick> picks;
    for (int c = 0; c < kCategories; c++) {
        const CawPartId id = ext.part[size_t(c)];
        if (!id) continue;
        const auto it = by_id_.find(Key{ uint8_t(c), id });
        if (it == by_id_.end()) {
            char b[96];
            snprintf(b, sizeof b, "%s 0x%04X isn't in the library: the game's own part is drawn", kCats[size_t(c)].key, unsigned(id));
            out.notes.push_back(b);
            continue;
        }
        const CawExtPart& p = parts_[it->second];
        int tint = 0;
        if (p.recolor & kRecolorTint) {
            tint = ext.tint[size_t(c)];
            const int cs = kCats[size_t(c)].colour_slot[0];
            if (!tint && cs >= 0) tint = looks.v[size_t(cs)];
            if (tint < 0 || tint >= kTints) tint = 0;
        }
        picks.push_back({ &p, it->second, tint });
    }
    if (picks.empty()) return false;
    // One family at a time: the first imported part's, else No Mercy's.
    out.skeleton = CawSkeleton::NoMercy;
    for (const Pick& k : picks) if (k.part->skeleton != CawSkeleton::NoMercy) { out.skeleton = k.part->skeleton; break; }
    for (size_t i = 0; i < picks.size();) {
        if (picks[i].part->skeleton == out.skeleton) { i++; continue; }
        out.notes.push_back(tagged_label(picks[i].part->source, picks[i].part->label) + " is built for another skeleton: left off");
        picks.erase(picks.begin() + std::ptrdiff_t(i));
    }
    if (picks.empty()) return false;
    std::stable_sort(picks.begin(), picks.end(), [](const Pick& a, const Pick& b) { return category_info(a.part->category).layer < category_info(b.part->category).layer; });

    // Files as they are gathered: a single file by its hash; a palette and its picture as a pair (the palette first).
    struct Entry { std::string key; CawResolvedBlob blob; bool pair_head; };
    std::vector<Entry> files;
    const auto add_file = [&](std::string key, CawResolvedBlob blob) -> uint32_t {
        for (uint32_t i = 0; i < files.size(); i++) if (files[i].key == key) return i;
        files.push_back({ std::move(key), std::move(blob), false });
        return uint32_t(files.size() - 1);
    };
    std::map<uint16_t, uint32_t> field_at;                 // descriptor offset -> index in `files` (a later layer replaces)
    const auto own_bytes = [&](size_t at, size_t n) { for (size_t i = 0; i < n; i++) if (at + i < size_t(kDescKeepFirst) || at + i >= size_t(kDescKeepEnd)) out.own[at + i] = 1; };
    const auto put_raw = [&](const std::vector<CawRawPatch>& raw) {
        for (const CawRawPatch& r : raw)
            for (size_t i = 0; i < r.bytes.size() && r.offset + i < size_t(kDescBytes); i++) {
                const size_t at = r.offset + i;
                if (at >= size_t(kDescKeepFirst) && at < size_t(kDescKeepEnd)) continue;
                out.bytes[at] = r.bytes[i];
                out.own[at] = 1;
                field_at.erase(uint16_t(at & ~size_t(1)));
            }
    };

    if (out.skeleton != CawSkeleton::NoMercy) {
        // An imported body: nothing of the game's own model shows through. Every part slot is taken (empty until a part
        // fills it), then the model's own words (its family, its hands' kind) from the body's base.
        for (int k = 1; k <= kDescParts; k++) own_bytes(size_t(part_offset(k)), 8);
        const CawSkeletonBase* base = nullptr;
        for (C want : { C::RingAttire, C::UpperBody, C::Face, C::Mask, C::Boots, C::Gloves }) {
            for (const Pick& k : picks) if (k.part->category == want && !k.part->base.empty()) { base = find_base(k.part->base); if (base) break; }
            if (base) break;
        }
        if (!base) for (const Pick& k : picks) if (!k.part->base.empty() && (base = find_base(k.part->base))) break;
        if (base) put_raw(base->raw);
        else {
            // No base in the library: the family's words alone, so the model is still joined its family's way.
            put_be32(out.bytes, kDescSkelMagic, kSkelMagicWm);
            put_be32(out.bytes, kDescSkelFlags, out.skeleton == CawSkeleton::Aki97 ? kSkelFlagRev : 0u);
            own_bytes(kDescSkelMagic, 4); own_bytes(kDescSkelFlags, 4);
            out.notes.push_back("no skeleton base in the library for this body: its family's words alone");
        }
    }

    for (const Pick& k : picks) {
        const CawExtPart& p = *k.part;
        const fs::path& dir = part_dirs_[k.index];
        const auto single = [&](uint32_t b) -> uint32_t {
            const CawBlob& blob = p.blobs[b];
            return add_file("f:" + blob.sha, CawResolvedBlob{ blob.sha, blob_path(blob.sha, dir), {}, blob.kind });
        };
        const auto set_field = [&](size_t at, const CawFileRef& r) {
            field_at.erase(uint16_t(at));
            out.bytes[at] = out.bytes[at + 1] = 0;
            if (r.kind == CawFileRef::Stock) put_be16(out.bytes, at, r.stock);
            else if (r.kind == CawFileRef::Blob && r.blob < p.blobs.size()) field_at[uint16_t(at)] = single(r.blob);
        };
        for (const CawPartSlotPatch& s : p.slots) {
            if (s.part < 1 || s.part > kDescParts) continue;
            const size_t at = size_t(part_offset(s.part));
            own_bytes(at, 8);
            out.bytes[at + 6] = s.tail[0]; out.bytes[at + 7] = s.tail[1];
            set_field(at, s.mesh);
            if (s.picture.kind == CawFileRef::Blob && s.palette.kind == CawFileRef::Blob && s.picture.blob < p.blobs.size() && s.palette.blob < p.blobs.size()) {
                // The pair: the palette's number, then the picture's is the one after it.
                const CawBlob &pal = p.blobs[s.palette.blob], &pic = p.blobs[s.picture.blob];
                const std::string key = "p:" + pal.sha + ":" + pic.sha + ":" + std::to_string(k.tint);
                uint32_t at_pal = UINT32_MAX;
                for (uint32_t i = 0; i < files.size(); i++) if (files[i].key == key) { at_pal = i; break; }
                if (at_pal == UINT32_MAX) {
                    CawResolvedBlob rp{ pal.sha, blob_path(pal.sha, dir), {}, CawBlobKind::Palette };
                    if (k.tint) {
                        Bytes raw;
                        if (read_file(rp.path, raw)) rp.bytes = tint_palette(raw, k.tint);
                        else out.notes.push_back(tagged_label(p.source, p.label) + ": its palette can't be read: not tinted");
                    }
                    files.push_back({ key, std::move(rp), true });
                    at_pal = uint32_t(files.size() - 1);
                    files.push_back({ key + ":pic", CawResolvedBlob{ pic.sha, blob_path(pic.sha, dir), {}, CawBlobKind::Picture }, false });
                }
                field_at.erase(uint16_t(at + 2)); field_at.erase(uint16_t(at + 4));
                out.bytes[at + 2] = out.bytes[at + 3] = out.bytes[at + 4] = out.bytes[at + 5] = 0;
                field_at[uint16_t(at + 2)] = at_pal + 1;
                field_at[uint16_t(at + 4)] = at_pal;
            } else {
                set_field(at + 2, s.picture);
                set_field(at + 4, s.palette);
            }
        }
        put_raw(p.raw);
        const auto& cat_info = kCats[static_cast<size_t>(p.category)];
        const uint8_t stock_c1 = cat_info.colour_slot[0] >= 0 ? looks.v[size_t(cat_info.colour_slot[0])] : uint8_t(0);
        const uint8_t stock_c2 = cat_info.colour_slot[1] >= 0 ? looks.v[size_t(cat_info.colour_slot[1])] : uint8_t(0);
        for (const CawRawField& f : p.raw_fields) {
            if (f.offset + 2 > kDescBytes || (f.offset >= kDescKeepFirst && f.offset < kDescKeepEnd)) continue;
            own_bytes(f.offset, 2);
            if (f.file.kind == CawFileRef::Blob && f.paired_pic.kind == CawFileRef::Blob &&
                f.file.blob < p.blobs.size() && f.paired_pic.blob < p.blobs.size()) {
                // Consecutive (palette, picture) pair so No Mercy's stamper loads pal=N and pic=N+1.
                const CawBlob& pal = p.blobs[f.file.blob];
                const CawBlob& pic = p.blobs[f.paired_pic.blob];
                const std::string key = "p:" + pal.sha + ":" + pic.sha + ":" + std::to_string(k.tint);
                uint32_t at_pal = UINT32_MAX;
                for (uint32_t i = 0; i < files.size(); i++) if (files[i].key == key) { at_pal = i; break; }
                if (at_pal == UINT32_MAX) {
                    CawResolvedBlob rp{ pal.sha, blob_path(pal.sha, dir), {}, CawBlobKind::Palette };
                    if (k.tint) {
                        Bytes raw;
                        if (read_file(rp.path, raw)) rp.bytes = tint_palette(raw, k.tint);
                        else out.notes.push_back(tagged_label(p.source, p.label) + ": its palette can't be read: not tinted");
                    }
                    files.push_back({ key, std::move(rp), true });
                    at_pal = uint32_t(files.size() - 1);
                    files.push_back({ key + ":pic", CawResolvedBlob{ pic.sha, blob_path(pic.sha, dir), {}, CawBlobKind::Picture }, false });
                }
                field_at.erase(f.offset);
                out.bytes[f.offset] = out.bytes[f.offset + 1] = 0;
                field_at[f.offset] = at_pal;
                if (f.pic_offset && f.pic_offset + 2 <= kDescBytes && (f.pic_offset < kDescKeepFirst || f.pic_offset >= kDescKeepEnd)) {
                    own_bytes(f.pic_offset, 2);
                    field_at.erase(f.pic_offset);
                    out.bytes[f.pic_offset] = out.bytes[f.pic_offset + 1] = 0;
                    field_at[f.pic_offset] = at_pal + 1;
                }
                if (f.stock_colours && f.offset + 4 <= kDescBytes && (f.offset + 2 < kDescKeepFirst || f.offset + 2 >= kDescKeepEnd)) {
                    own_bytes(size_t(f.offset) + 2, 2);
                    const uint8_t eff_c1 = stock_c1 ? stock_c1 : uint8_t(1);   // swatch 1 (charcoal/black) instead of raw green key colour
                    const uint8_t eff_c2 = stock_c2 ? stock_c2 : uint8_t(2);   // swatch 2 (white) instead of raw blue key colour
                    out.bytes[size_t(f.offset) + 2] = (p.recolor & kRecolorStockParams) ? eff_c1 : uint8_t(0);
                    out.bytes[size_t(f.offset) + 3] = (p.recolor & kRecolorStockParams) ? eff_c2 : uint8_t(0);
                }
            } else {
                set_field(f.offset, f.file);
            }
        }
    }

    // Only the files still named, a palette still followed at once by its picture.
    std::vector<uint32_t> new_index(files.size(), UINT32_MAX);
    std::vector<uint8_t> used(files.size(), 0);
    for (const auto& [at, f] : field_at) used[f] = 1;
    for (uint32_t i = 0; i + 1 < files.size(); i++)
        if (files[i].pair_head && (used[i] || used[i + 1])) used[i] = used[i + 1] = 1;
    for (uint32_t i = 0; i < files.size(); i++)
        if (used[i]) { new_index[i] = uint32_t(out.blobs.size()); out.blobs.push_back(std::move(files[i].blob)); }
    for (const auto& [at, f] : field_at) out.fields.push_back({ at, new_index[f] });

    uint64_t h = fnv1a64(out.bytes);
    h = fnv1a64(out.own, h);
    for (const CawResolvedField& f : out.fields) { const uint8_t b[4] = { uint8_t(f.offset >> 8), uint8_t(f.offset), uint8_t(f.blob >> 8), uint8_t(f.blob) }; h = fnv1a64(b, h); }
    for (const CawResolvedBlob& b : out.blobs) {
        h = fnv1a64(std::span<const uint8_t>(reinterpret_cast<const uint8_t*>(b.sha.data()), b.sha.size()), h);
        if (!b.bytes.empty()) h = fnv1a64(b.bytes, h);
    }
    out.hash = h;
    return !out.empty();
}

// ---- text forms -----------------------------------------------------------------------------------------------------------------
namespace {
json::Value choice_json(const CawPartRegistry& reg, CawCategory c, CawPartId id, const std::string& uid, int tint) {
    json::Value o = json::Value::make_object();
    const CawExtPart* p = id ? reg.find(c, id) : nullptr;
    o.set("uid", p ? p->uid : uid);
    if (p) { o.set("id", int(p->id)); o.set("label", tagged_label(p->source, p->label)); }
    if (tint) o.set("tint", tint);
    return o;
}
}  // namespace

std::string CawPartRegistry::ext_to_json(const CawExtLooks& ext, int indent) const {
    json::Value o = json::Value::make_object();
    for (int c = 0; c < kCategories; c++)
        if (ext.part[size_t(c)]) o.set(kCats[size_t(c)].key, choice_json(*this, static_cast<CawCategory>(c), ext.part[size_t(c)], {}, ext.tint[size_t(c)]));
    return json::dump(o, indent);
}

bool CawPartRegistry::ext_from_json(std::string_view text, CawExtLooks& ext, std::vector<std::string>* missing, std::string* error) const {
    ext = CawExtLooks{};
    json::Value j;
    std::string err;
    if (!json::parse(text, j, &err) || !j.is_object()) { if (error) *error = err.empty() ? "not a JSON object" : err; return false; }
    for (const auto& [key, v] : j.object) {
        const auto cat = category_from_key(key);
        if (!cat) { if (missing) missing->push_back(key + " (no such category)"); continue; }
        std::string uid;
        long long id = 0, tint = 0;
        if (v.is_string()) uid = v.string;
        else if (v.is_number()) id = v.as_int();
        else if (v.is_object()) {
            if (const json::Value* u = v.get("uid")) uid = u->as_string();
            if (const json::Value* i = v.get("id")) id = i->as_int();
            if (const json::Value* t = v.get("tint")) tint = t->as_int();
        }
        const CawExtPart* p = uid.empty() ? nullptr : find_uid(uid);
        if (!p && uid.empty() && id >= kExtFirstId && id <= kExtLastId) p = find(*cat, CawPartId(id));
        if (!p || p->category != *cat) { if (missing) missing->push_back(uid.empty() ? key + " " + std::to_string(id) : uid); continue; }
        ext[*cat] = p->id;
        ext.tint[static_cast<size_t>(*cat)] = uint8_t(tint >= 0 && tint < kTints ? tint : 0);
    }
    return true;
}

// =============================================================================================================================
// Bindings
// =============================================================================================================================
std::vector<CawSlot> discriminator_slots(const CawLooks& looks) {
    static constexpr std::pair<CawSlot, CawSlot> kPairs[] = {
        { S::Gloves, S::GlovesColour }, { S::Wrist, S::WristColour }, { S::LeftElbow, S::LeftElbowColour },
        { S::RightElbow, S::RightElbowColour }, { S::LeftKnee, S::LeftKneeColour }, { S::RightKnee, S::RightKneeColour },
        { S::Hat, S::HatColour },
    };
    std::vector<CawSlot> out;
    for (const auto& [part, colour] : kPairs) if (looks[part] == 0) out.push_back(colour);
    return out;
}

void CawBindings::reindex() {
    index_.clear();
    for (size_t i = 0; i < list_.size(); i++) index_[list_[i].looks.v] = i;
}
const CawBinding* CawBindings::find_binding(const CawLooks& looks) const {
    const auto it = index_.find(looks.v);
    return it == index_.end() ? nullptr : &list_[it->second];
}
const CawExtLooks* CawBindings::find(const CawLooks& looks) const {
    const CawBinding* b = find_binding(looks);
    return b && b->ext.any() ? &b->ext : nullptr;
}
void CawBindings::bind(const CawBinding& b) {
    const auto it = index_.find(b.looks.v);
    if (it != index_.end()) { list_[it->second] = b; return; }
    index_[b.looks.v] = list_.size();
    list_.push_back(b);
}
bool CawBindings::erase(const CawLooks& looks) {
    const auto it = index_.find(looks.v);
    if (it == index_.end()) return false;
    list_.erase(list_.begin() + std::ptrdiff_t(it->second));
    reindex();
    return true;
}
size_t CawBindings::prune(const std::function<bool(const CawLooks&)>& still_used) {
    const size_t before = list_.size();
    list_.erase(std::remove_if(list_.begin(), list_.end(), [&](const CawBinding& b) { return !still_used(b.looks); }), list_.end());
    reindex();
    return before - list_.size();
}
void CawBindings::refresh(const CawPartRegistry& reg) {
    for (CawBinding& b : list_)
        for (int c = 0; c < kCategories; c++) {
            if (b.uid[size_t(c)].empty()) { b.ext.part[size_t(c)] = 0; continue; }
            const CawExtPart* p = reg.find_uid(b.uid[size_t(c)]);
            b.ext.part[size_t(c)] = (p && p->category == static_cast<CawCategory>(c)) ? p->id : CawPartId(0);
        }
}

bool CawBindings::bind_unique(CawLooks& looks, const CawExtLooks& ext, const CawPartRegistry& reg, uint16_t owner, uint8_t costume,
                              const Taken& taken) {
    CawBinding b;
    b.ext = ext; b.owner = owner; b.costume = costume;
    for (int c = 0; c < kCategories; c++)
        if (ext.part[size_t(c)]) if (const CawExtPart* p = reg.find(static_cast<CawCategory>(c), ext.part[size_t(c)])) b.uid[size_t(c)] = p->uid;
    const auto free_key = [&](const CawLooks& l) {
        const CawBinding* other = find_binding(l);
        // (another costume of the game with these very looks would be drawn with these parts too)
        if (taken && taken(l) && !(other && other->ext == ext)) return false;
        // free: nobody's, or bound to the very same choices (two costumes may share them). A key bound to other
        // choices is not free even when it is this costume's own older binding: the costume record on disk still has
        // those looks until the game saves, and keeps its old parts if the edit is abandoned.
        return !other || other->ext == ext;
    };
    bool unique = free_key(looks);
    if (!unique) {
        for (const CawSlot s : discriminator_slots(looks)) {
            const uint8_t was = looks[s];
            for (int v = 0; v < 32 && !unique; v++) {
                if (v == was) continue;
                looks[s] = uint8_t(v);
                unique = free_key(looks);
            }
            if (unique) break;
            looks[s] = was;
        }
    }
    b.looks = looks;
    bind(b);
    return unique;
}

bool CawBindings::release(CawLooks& looks, uint16_t owner, uint8_t costume) {
    const CawBinding* b = find_binding(looks);
    if (!b) return true;
    if (owner == 0 || (b->owner == owner && b->costume == costume)) { erase(looks); return true; }
    for (const CawSlot s : discriminator_slots(looks)) {
        const uint8_t was = looks[s];
        for (int v = 0; v < 32; v++) {
            if (v == was) continue;
            looks[s] = uint8_t(v);
            if (!find_binding(looks)) return true;
        }
        looks[s] = was;
    }
    return false;
}

std::string CawBindings::to_json(const CawPartRegistry& reg, int indent) const {
    json::Value j = json::Value::make_object();
    j.set("format", 1);
    j.set("about", "Ultimate No Mercy: the extended parts each created costume wears, beside the save (which keeps the costume "
                   "itself, with a stock part under each). A costume is found by its 38 looks values; a part by its uid.");
    json::Value list = json::Value::make_array();
    for (const CawBinding& b : list_) {
        json::Value parts = json::Value::make_object();
        for (int c = 0; c < kCategories; c++) {
            if (b.uid[size_t(c)].empty() && !b.ext.part[size_t(c)]) continue;
            parts.set(kCats[size_t(c)].key, choice_json(reg, static_cast<CawCategory>(c), b.ext.part[size_t(c)], b.uid[size_t(c)], b.ext.tint[size_t(c)]));
        }
        if (parts.object.empty()) continue;
        json::Value o = json::Value::make_object();
        json::Value looks = json::Value::make_array();
        for (uint8_t v : b.looks.v) looks.push(int(v));
        o.set("looks", std::move(looks));
        char h[16];
        snprintf(h, sizeof h, "0x%04X", unsigned(b.owner));
        o.set("owner", h);
        o.set("costume", int(b.costume));
        o.set("parts", std::move(parts));
        list.push(std::move(o));
    }
    j.set("costumes", std::move(list));
    return json::dump(j, indent) + "\n";
}

bool CawBindings::from_json(std::string_view text, const CawPartRegistry& reg, std::string* error) {
    json::Value j;
    std::string err;
    if (!json::parse(text, j, &err) || !j.is_object() || !j.get("costumes") || !j.get("costumes")->is_array()) {
        if (error) *error = err.empty() ? "no \"costumes\" list" : err;
        return false;
    }
    clear();
    for (const json::Value& o : j.get("costumes")->array) {
        const json::Value* looks = o.get("looks");
        const json::Value* parts = o.get("parts");
        if (!looks || !looks->is_array() || looks->array.size() != size_t(kLooksFields) || !parts || !parts->is_object()) continue;
        CawBinding b;
        bool ok = true;
        for (int i = 0; i < kLooksFields; i++) {
            const long long v = looks->array[size_t(i)].as_int(-1);
            if (v < 0 || v > 255) { ok = false; break; }
            b.looks.v[size_t(i)] = uint8_t(v);
        }
        if (!ok) continue;
        if (const json::Value* v = o.get("owner")) b.owner = uint16_t(v->as_int(0));
        if (const json::Value* v = o.get("costume")) b.costume = uint8_t(v->as_int(0) & 3);
        for (const auto& [key, v] : parts->object) {
            const auto cat = category_from_key(key);
            if (!cat) continue;
            const size_t c = static_cast<size_t>(*cat);
            std::string uid = v.is_string() ? v.string : (v.get("uid") ? v.get("uid")->as_string() : std::string());
            const long long id = v.is_object() && v.get("id") ? v.get("id")->as_int() : 0;
            const long long tint = v.is_object() && v.get("tint") ? v.get("tint")->as_int() : 0;
            const CawExtPart* p = uid.empty() ? nullptr : reg.find_uid(uid);
            if (!p && uid.empty() && id >= kExtFirstId) p = reg.find(*cat, CawPartId(id));
            if (p && p->category == *cat) { b.ext.part[c] = p->id; uid = p->uid; }
            b.uid[c] = uid;                                 // (kept while its pack is absent: written back as it was)
            b.ext.tint[c] = uint8_t(tint >= 0 && tint < kTints ? tint : 0);
        }
        bind(b);
    }
    return true;
}

Bytes CawBindings::to_binary() const {
    Bytes o = { 'C', 'A', 'W', 'X', 1 };
    const auto p16 = [&](uint32_t v) { o.push_back(uint8_t(v >> 8)); o.push_back(uint8_t(v)); };
    p16(uint32_t(std::min<size_t>(list_.size(), 0xFFFF)));
    size_t written = 0;
    for (const CawBinding& b : list_) {
        if (written++ >= 0xFFFF) break;
        o.insert(o.end(), b.looks.v.begin(), b.looks.v.end());
        p16(b.owner);
        o.push_back(b.costume);
        uint8_t n = 0;
        for (int c = 0; c < kCategories; c++) if (!b.uid[size_t(c)].empty()) n++;
        o.push_back(n);
        for (int c = 0; c < kCategories; c++) {
            const std::string& uid = b.uid[size_t(c)];
            if (uid.empty()) continue;
            o.push_back(uint8_t(c));
            o.push_back(b.ext.tint[size_t(c)]);
            p16(b.ext.part[size_t(c)]);
            const size_t len = std::min<size_t>(uid.size(), 255);
            o.push_back(uint8_t(len));
            o.insert(o.end(), uid.begin(), uid.begin() + std::ptrdiff_t(len));
        }
    }
    const uint32_t crc = crc32(o);
    o.push_back(uint8_t(crc >> 24)); o.push_back(uint8_t(crc >> 16)); o.push_back(uint8_t(crc >> 8)); o.push_back(uint8_t(crc));
    return o;
}

bool CawBindings::from_binary(std::span<const uint8_t> data, const CawPartRegistry& reg, std::string* error) {
    const auto bad = [&](const char* why) { if (error) *error = why; return false; };
    if (data.size() < 11 || data[0] != 'C' || data[1] != 'A' || data[2] != 'W' || data[3] != 'X') return bad("not a CAWX block");
    if (data[4] != 1) return bad("a CAWX block of another version");
    if (crc32(data.first(data.size() - 4)) != be32(data, data.size() - 4)) return bad("the CAWX block's checksum is wrong");
    const size_t end = data.size() - 4;
    size_t at = 5;
    const size_t count = be16(data, at);
    at += 2;
    std::vector<CawBinding> list;
    for (size_t i = 0; i < count; i++) {
        if (at + kLooksFields + 4 > end) return bad("a CAWX block cut short");
        CawBinding b;
        std::copy_n(data.begin() + std::ptrdiff_t(at), kLooksFields, b.looks.v.begin());
        at += kLooksFields;
        b.owner = be16(data, at); b.costume = data[at + 2];
        const uint8_t n = data[at + 3];
        at += 4;
        for (uint8_t k = 0; k < n; k++) {
            if (at + 5 > end) return bad("a CAWX block cut short");
            const uint8_t c = data[at], tint = data[at + 1], len = data[at + 4];
            at += 5;
            if (at + len > end) return bad("a CAWX block cut short");
            if (c < kCategories) {
                b.uid[c].assign(reinterpret_cast<const char*>(data.data()) + at, len);
                b.ext.tint[c] = tint < kTints ? tint : 0;
            }
            at += len;
        }
        list.push_back(std::move(b));
    }
    list_.clear();
    index_.clear();
    for (const CawBinding& b : list) bind(b);
    refresh(reg);
    return true;
}

// =============================================================================================================================
// The editor's side
// =============================================================================================================================
void CawEditSession::open(const CawPartRegistry* reg, uint16_t owner, uint8_t costume, const CawLooks& looks, const CawExtLooks* bound) {
    reg_ = reg; owner_ = owner; costume_ = costume;
    ext_ = bound ? *bound : CawExtLooks{};
    list_on_ = false;
    filter_ = CawMenuFilter{};
    (void)looks;
}
void CawEditSession::close() { reg_ = nullptr; list_on_ = false; ext_ = CawExtLooks{}; }
void CawEditSession::set_list(CawCategory c, size_t stock_count) {
    list_on_ = c < CawCategory::Count && category_info(c).ext_allowed;
    list_cat_ = c;
    stock_count_ = stock_count;
    if (list_on_) { list_was_ = ext_[c]; tint_was_ = ext_.tint[static_cast<size_t>(c)]; }
}
size_t CawEditSession::list_count() const { return stock_count_ + ((reg_ && list_on_) ? reg_->count(list_cat_, filter_) : 0); }
const CawExtPart* CawEditSession::entry(size_t list_index) const {
    if (!reg_ || !list_on_ || list_index < stock_count_) return nullptr;
    return reg_->at(list_cat_, list_index - stock_count_, filter_);
}
int CawEditSession::on_cursor(size_t list_index) {
    if (!reg_ || !list_on_) return -1;
    const CawExtPart* e = entry(list_index);
    ext_[list_cat_] = e ? e->id : CawPartId(0);
    return e ? int(e->fallback) : -1;
}
void CawEditSession::cancel_list() {
    if (!list_on_) return;
    ext_[list_cat_] = list_was_;
    ext_.tint[static_cast<size_t>(list_cat_)] = tint_was_;
    list_on_ = false;
}
uint32_t CawEditSession::confirm_list() {
    if (!reg_ || !list_on_) return 0;
    list_on_ = false;
    return reg_->complete_set(ext_, list_cat_);
}
std::optional<size_t> CawEditSession::start_index() const {
    if (!reg_ || !list_on_ || !ext_[list_cat_]) return std::nullopt;
    const auto i = reg_->index_of(list_cat_, ext_[list_cat_], filter_);
    return i ? std::optional<size_t>(stock_count_ + *i) : std::nullopt;
}
bool CawEditSession::matches(const CawLooks& looks) const {
    if (!reg_ || !ext_.any()) return false;
    for (int c = 0; c < kCategories; c++) {
        if (!ext_.part[size_t(c)] || kCats[size_t(c)].part_slot < 0) continue;
        const CawExtPart* p = reg_->find(static_cast<CawCategory>(c), ext_.part[size_t(c)]);
        if (p && looks.v[size_t(kCats[size_t(c)].part_slot)] != p->fallback) return false;
    }
    return true;
}
bool CawEditSession::commit(CawBindings& bindings, CawLooks& looks, const CawBindings::Taken& taken) const {
    if (!reg_) return false;
    if (!ext_.any()) return bindings.release(looks, owner_, costume_);
    return bindings.bind_unique(looks, ext_, *reg_, owner_, costume_, taken);
}

}  // namespace caw
