// caw_ext_parts.h -- the Extended CAW Part Library: imported wrestler parts (faces, masks, attires, boots, gear) made
// selectable in Edit Superstar beside No Mercy's own parts, without touching a stock part number.
//
// What this module is
//   * the 38 looks fields of a costume and the UI categories they belong to (CawSlot, CawCategory);
//   * CawExtPart: one imported part -- a 16-bit ID above every stock number, its category, source game, skeleton family,
//     label, the model-descriptor bytes it owns and the files (meshes, pictures, palettes) those bytes name;
//   * CawPartRegistry: reads the part manifests under content/caw_parts/ (and folders dropped beside them), drops
//     duplicates by content hash, answers the menus (count, label, jump to a source game) and turns a costume's extended
//     choices into one overlay for the game's 0x270-byte model descriptor;
//   * CawBindings: which extended parts a costume wears, keyed by the costume's own 38 looks values, with a text form
//     (wrestler.json, the save's sidecar) and a checksummed binary form;
//   * CawEditSession: what the editor needs while a part list is on screen.
//
// Clean room: nothing here holds a byte of any game. Parts are named by the SHA-1 of files the importers made on the
// player's PC from the player's own ROMs; the tables below are field offsets, bit widths and names.
//
// Stock is untouched by construction: a costume's 38 looks bytes are never widened or renumbered. An extended choice
// lives beside them (CawExtLooks, zero = "the looks byte decides"), and the looks byte under an extended choice keeps
// a stock value (the part's fallback), so every unhooked path and every build without this module draws a valid
// stock part.
//
// C++20, no dependencies beyond the standard library.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace caw {

using Bytes = std::vector<uint8_t>;
namespace fs = std::filesystem;

// ---- the game's own sizes (see CAW_ENGINE_AUDIT.md for where each is read) -------------------------------------------
inline constexpr int kLooksFields = 38;            // fields of a costume's looks
inline constexpr int kLooksStructBytes = 0x3F;     // the unpacked looks struct
inline constexpr int kAppearanceBytes = 0x26;      // an appearance entry (the game's file 1)
inline constexpr int kPackedLooksBytes = 0x17;     // the packed looks in a costume record (183 bits + the key bit)
inline constexpr int kPackedLooksBits = 183;
inline constexpr int kDescBytes = 0x270;           // a model descriptor
inline constexpr int kDescParts = 27;              // parts 1..27, 8 bytes each: mesh, picture, palette, 2 more
inline constexpr int kDescKeepFirst = 0x254;       // 0x254..0x257: the game's own state bytes, never written
inline constexpr int kDescKeepEnd = 0x258;
inline constexpr int kDescHandsKind = 0x262;       // the importers' hands' kind byte
inline constexpr int kDescSkelFlags = 0x264;       // the importers' flags word
inline constexpr int kDescSkelMagic = 0x268;       // the importers' magic word
inline constexpr uint32_t kSkelMagicWm = 0x574D324B;      // "WM2K": joined WrestleMania 2000's way
inline constexpr uint32_t kSkelFlagRev = 0x80000000u;     // Revenge's kind of model
inline constexpr uint32_t kSkelFlagNmHands = 0x40000000u; // No Mercy's hands put on an imported model
inline constexpr uint32_t kSkelFlagOwnHands = 0x10000000u;
inline constexpr uint32_t kSkelFlagKeepFacePal = 0x00000001u; // NoMercy-family descriptor: preserve imported CI8 face palette across skin tones

// Where part k's 8 bytes sit in a descriptor (8 * k up to part 20; from 0xA8 for part 21 on).
constexpr int part_offset(int k) { return k <= 20 ? 8 * k : 0xA8 + 8 * (k - 21); }
// The part whose 8 bytes hold descriptor offset `at`, or 0 if it is outside parts 1..27.
int part_of_offset(int at);

// ---- extended part IDs -------------------------------------------------------------------------------------------------
// 0x0000-0x00FF: the looks byte itself (stock numbers, and the mod's own additions that fit a byte).
// 0x0100-0xFFFE: extended parts, numbered per category. 0xFFFF: none / invalid.
using CawPartId = uint16_t;
inline constexpr CawPartId kExtFirstId = 0x0100;
inline constexpr CawPartId kExtLastId = 0xFFFE;
inline constexpr CawPartId kExtInvalid = 0xFFFF;
constexpr bool is_ext_id(CawPartId id) { return id >= kExtFirstId && id <= kExtLastId; }

// ---- the 38 looks fields, in the order of their offsets in the unpacked struct (wrestler.json "looks" order) ---------
enum class CawSlot : uint8_t {
    BodyType = 0, Skin, RingAttire, RingAttireColour1, RingAttireColour2, UpperBody, UpperBodyColour1, UpperBodyColour2,
    EntranceAttire, EntranceAttireColour1, EntranceAttireColour2, Head, Face, Hair, HairColour, FrontHair, FacialHair, Mask,
    Gloves, GlovesColour, LeftElbow, LeftElbowColour, RightElbow, RightElbowColour, Wrist, WristColour, LeftKnee,
    LeftKneeColour, RightKnee, RightKneeColour, Boots, BootsColour1, BootsColour2, Tattoo, Hat, HatColour, Weapon, Photo,
    Count
};

// ---- the UI categories ---------------------------------------------------------------------------------------------------
// 22 are a looks field that names a part; Accessory1 / Accessory2 exist only as extended parts (an imported model's
// extra parts have no looks field in No Mercy).
enum class CawCategory : uint8_t {
    Body = 0, Skin, RingAttire, UpperBody, EntranceAttire, Head, Face, Hair, FrontHair, FacialHair, Mask, Gloves,
    ElbowLeft, ElbowRight, Wrist, KneeLeft, KneeRight, Boots, Tattoo, Hat, Weapon, Photo, Accessory1, Accessory2,
    Count
};
inline constexpr int kCategories = static_cast<int>(CawCategory::Count);
constexpr uint32_t cat_bit(CawCategory c) { return 1u << static_cast<unsigned>(c); }

struct CawSlotInfo {
    CawSlot slot;
    uint8_t looks_offset;      // its byte in the 0x3F-byte unpacked struct
    uint8_t app_index;         // its byte in the 0x26-byte appearance entry
    uint8_t bits;              // its width in the packed looks
    CawCategory category;      // the category it belongs to
    uint8_t colour_no;         // 0: it names the part; 1 / 2: the category's first / second colour
    const char* key;           // its name ("ring_attire_colour_1")
};
struct CawCategoryInfo {
    CawCategory category;
    const char* key;           // "ring_attire": the manifests' and the JSON's word for it
    const char* label;         // "Ring Attire"
    const char* noun;          // the word a part's label ends in ("Attire", "Mask", "Face")
    int part_slot;             // CawSlot that names its part; -1: extended parts only
    int colour_slot[2];        // CawSlot of its colours; -1: none
    uint8_t bits;              // the part field's packed width (0: none)
    bool ext_allowed;          // extended parts are offered in this category
    uint8_t layer;             // overlay order: higher is laid on later and wins a shared byte
};
const std::array<CawSlotInfo, kLooksFields>& slot_table();
const CawSlotInfo& slot_info(CawSlot s);
const std::array<CawCategoryInfo, kCategories>& category_table();
const CawCategoryInfo& category_info(CawCategory c);
CawCategory category_of_slot(CawSlot s);
std::optional<CawCategory> category_from_key(std::string_view key);
// The category a part page's looks offset belongs to (0x1B -> Mask); nullopt for a colour or an unknown offset.
std::optional<CawCategory> category_from_looks_offset(int looks_offset);
// The largest value a category's part field holds in the packed looks ((1 << bits) - 1).
constexpr int pack_max_of_bits(int bits) { return bits ? (1 << bits) - 1 : 0; }

// ---- looks: the 38 values of one costume -----------------------------------------------------------------------------------
struct CawLooks {
    std::array<uint8_t, kLooksFields> v{};
    uint8_t& operator[](CawSlot s) { return v[static_cast<size_t>(s)]; }
    uint8_t operator[](CawSlot s) const { return v[static_cast<size_t>(s)]; }
    bool operator==(const CawLooks&) const = default;
};
CawLooks looks_from_unpacked(std::span<const uint8_t> un);                // from the 0x3F-byte struct (0x40 buffers too)
void looks_to_unpacked(const CawLooks& l, std::span<uint8_t> un);         // writes the 38 bytes, leaves the rest
CawLooks looks_from_appearance(std::span<const uint8_t> app);            // from a 0x26-byte appearance entry
void looks_to_appearance(const CawLooks& l, std::span<uint8_t> app);
// The game's packing of the 38 fields into 0x17 bytes (each field its width, low bits first). A value wider than its
// field is cut to the field (the game's own packer would spill it into the next: fits_packed says so beforehand).
std::array<uint8_t, kPackedLooksBytes> pack_looks(const CawLooks& l);
CawLooks unpack_looks(std::span<const uint8_t> packed);
bool fits_packed(const CawLooks& l, int* first_bad_slot = nullptr);
// A packed block that is not looks but a key (bit 183 set: the ports' and folders' markers).
bool packed_is_key(std::span<const uint8_t> packed);

// ---- sources and skeleton families -------------------------------------------------------------------------------------------
enum class CawSource : uint8_t { NoMercy = 0, WM2000, Revenge, VPW2, WorldTour, VPW64, NoMercyPlus, BaddBlood, Custom, Count };
inline constexpr int kSources = static_cast<int>(CawSource::Count);
const char* source_tag(CawSource s);       // "WM2000": what a label shows in brackets
const char* source_key(CawSource s);       // "wm2000": the manifests' word, and the pack's folder
const char* source_name(CawSource s);      // "WWF WrestleMania 2000"
std::optional<CawSource> source_from_key(std::string_view key);
// wrestler.json's "source"."game" text, as each importer writes it -> the source (Custom for any other text).
CawSource source_from_game_name(std::string_view game);

// How a part's meshes are joined: parts of one family fit one another; parts of different families do not.
enum class CawSkeleton : uint8_t { NoMercy = 0, Wm2k = 1, Aki97 = 2, Count };
const char* skeleton_key(CawSkeleton s);   // "nm", "wm2k", "aki97"
std::optional<CawSkeleton> skeleton_from_key(std::string_view key);
// The family a descriptor's own words say it is (its magic at 0x268 and flags at 0x264).
CawSkeleton skeleton_of_descriptor(std::span<const uint8_t> desc);

// ---- recolouring -----------------------------------------------------------------------------------------------------------------
enum CawRecolor : uint8_t {
    kRecolorNone = 0,
    kRecolorTint = 1,          // its cloth can be tinted: the category's first colour (or the part's own tint) picks one of 32
    kRecolorStockParams = 2,   // a No Mercy-family part that uses the game's own colour parameters: the looks' colours as ever
    kRecolorSkinRow = 4,       // its palette has the game's skin rows: it follows the costume's skin
};
struct Rgb { uint8_t r, g, b; };
inline constexpr int kTints = 32;
Rgb tint_colour(int index);                       // 0: "as imported" (returned as mid grey; never applied)
const char* tint_name(int index);
// A palette (big-endian RGBA5551) with its cloth colours turned to tint `index`, shading kept; skin-coloured entries,
// clear entries and (index 0) everything are left as they are.
Bytes tint_palette(std::span<const uint8_t> pal, int index);
bool colour_is_skin(Rgb c);                       // the hue / saturation / brightness test used to leave skin alone

// ---- a part -----------------------------------------------------------------------------------------------------------------------
inline constexpr uint32_t kNoBlob = 0xFFFFFFFFu;
enum class CawBlobKind : uint8_t { Mesh = 0, Picture = 1, Palette = 2, Other = 3 };
struct CawBlob {
    std::string sha;           // SHA-1 of the file, 40 hex digits; its file is blobs/<2>/<16>.bin under the library root
    CawBlobKind kind = CawBlobKind::Other;
};
// One file field of a descriptor: nothing, one of the part's blobs, or a number of the cartridge's own file table.
struct CawFileRef {
    enum Kind : uint8_t { None = 0, Blob = 1, Stock = 2 } kind = None;
    uint32_t blob = kNoBlob;   // index into CawExtPart::blobs
    uint16_t stock = 0;        // a No Mercy file number, written as it is
    bool operator==(const CawFileRef&) const = default;
};
// One model part (bone) the extended part owns: its 8 descriptor bytes.
struct CawPartSlotPatch {
    uint8_t part = 0;          // the AKI part / bone number, 1..27
    CawFileRef mesh, picture, palette;
    uint8_t tail[2] = { 0, 0 };// the slot's last two bytes, as the source model has them
};
// Descriptor bytes outside the 27 part slots that the part owns.
struct CawRawPatch { uint16_t offset = 0; Bytes bytes; };
struct CawRawField {
    uint16_t offset = 0;
    CawFileRef file;
    CawFileRef paired_pic;        // optional: when set with file (palette), allocates consecutive (pal, pic) pair
    uint16_t pic_offset = 0;      // optional: when non-zero, also writes (pal + 1) at pic_offset (e.g. Face 0xA2 + 0xA4)
    bool stock_colours = false;   // when true, writes category's looks colour_1/colour_2 into offset+2 / offset+3
};

struct CawExtPart {
    CawPartId id = kExtInvalid;            // given by the registry (frozen in ids.json)
    CawCategory category = CawCategory::Count;
    CawSource source = CawSource::Custom;
    CawSkeleton skeleton = CawSkeleton::NoMercy;
    std::string uid;                       // "<category>.<12 hex of its content hash>": its lasting name, whatever game brings it
    std::string content_hash;              // SHA-1 over what it draws (not over its label)
    std::string label;                     // "Kane Mask" (the source tag is added when shown)
    std::string wrestler;                  // the string ID of the wrestler it first came from
    int costume = 0;                       // and which of his costumes
    std::vector<std::string> aliases;      // other labels the same content came with
    std::string pack;                      // the manifest's pack name
    uint8_t fallback = 0;                  // the stock number the looks byte keeps under it
    uint8_t recolor = kRecolorNone;
    uint32_t covers = 0;                   // cat_bit()s of other categories it also draws (an imported head has its hair)
    uint8_t attach_bone = 0;               // its first part: the bone it hangs on
    std::vector<CawPartSlotPatch> slots;
    std::vector<CawRawPatch> raw;
    std::vector<CawRawField> raw_fields;
    std::vector<CawBlob> blobs;
    std::vector<std::string> paired;       // uids of the parts of the same costume (its matching attire, boots, hands)
    std::string base;                      // uid of its skeleton base (imported families), or empty
};
// The descriptor bytes outside the part slots that an imported model needs as a whole (its family's words, its hands'
// kind): shared by every part of that model.
struct CawSkeletonBase {
    std::string uid;                       // "base.<12 hex of its bytes' hash>"
    CawSkeleton skeleton = CawSkeleton::Wm2k;
    std::vector<CawRawPatch> raw;
};
// "[WM2000] Kane Mask"
std::string tagged_label(CawSource s, std::string_view label);
const char* blob_kind_key(CawBlobKind k);          // "mesh", "picture", "palette", "other"
// SHA-1 over what a part draws (its category, family, slots, bytes and files): not over its label or uid.
std::string part_content_hash(const CawExtPart& p);
// A manifest's text (caw_parts.json) for these parts and bases: the form CawPartRegistry::add_manifest reads.
std::string manifest_json(std::string_view pack, CawSource source, const std::vector<CawExtPart>& parts,
                          const std::vector<CawSkeletonBase>& bases, std::string_view about = {});
// A label as the game's menus can show it: ASCII, at most max_chars.
std::string menu_label(std::string_view label, size_t max_chars);

// ---- a costume's extended choices -------------------------------------------------------------------------------------------------
struct CawExtLooks {
    std::array<CawPartId, kCategories> part{};     // 0: the looks byte decides
    std::array<uint8_t, kCategories> tint{};       // 0: the category's own colour field decides
    bool any() const { for (CawPartId p : part) if (p) return true; return false; }
    CawPartId& operator[](CawCategory c) { return part[static_cast<size_t>(c)]; }
    CawPartId operator[](CawCategory c) const { return part[static_cast<size_t>(c)]; }
    bool operator==(const CawExtLooks&) const = default;
};

// ---- the overlay a costume's extended choices make on a model descriptor -----------------------------------------------------
struct CawResolvedBlob {
    std::string sha;           // the file's own SHA-1 (before any tint)
    fs::path path;             // where it is on disk
    Bytes bytes;               // filled instead of read from `path` when the file is made in memory (a tinted palette)
    CawBlobKind kind = CawBlobKind::Other;
};
struct CawResolvedField { uint16_t offset; uint32_t blob; };
struct CawResolved {
    std::array<uint8_t, kDescBytes> bytes{};   // what to write ...
    std::array<uint8_t, kDescBytes> own{};     // ... where own[i] is 1 (file fields are 0 in `bytes`: the host numbers them)
    std::vector<CawResolvedField> fields;      // each 16-bit file field and the blob it names
    std::vector<CawResolvedBlob> blobs;        // in an order where a palette is followed at once by its picture
    CawSkeleton skeleton = CawSkeleton::NoMercy;
    uint64_t hash = 0;                         // of everything above: two equal overlays share their files' numbers
    std::vector<std::string> notes;            // what was left out and why (a part not in the library, a family clash)
    bool empty() const;
};

// ---- the registry -----------------------------------------------------------------------------------------------------------------
struct CawLoadReport {
    int packs = 0, parts = 0, duplicates = 0, bases = 0, errors = 0;
    std::vector<std::string> log;
};
struct CawMenuFilter {
    std::optional<CawSource> source;       // only this source game's parts
    std::optional<CawSkeleton> skeleton;   // only parts that fit this family
};

class CawPartRegistry {
public:
    // Reads every manifest (caw_parts.json) under `root` -- content/caw_parts/<pack>/ -- and under each extra folder
    // (the player's own drops), then the frozen IDs (root/ids.json), gives each new part the next free ID of its
    // category and writes ids.json back if any was given. Nothing of a part's files is opened here.
    CawLoadReport load(const fs::path& root, const std::vector<fs::path>& extra = {});
    // One manifest's text; `pack_dir` is where it was read (its blobs are looked for there first, then under the root).
    bool add_manifest(std::string_view json_text, const fs::path& pack_dir, CawLoadReport& report);
    // A part made in memory (the exporter, tests). Returns its ID, or the ID of the part it duplicates.
    CawPartId add_part(CawExtPart part, CawLoadReport* report = nullptr);
    void add_base(CawSkeletonBase base);
    void clear();
    const fs::path& root() const { return root_; }
    void set_root(const fs::path& root) { root_ = root; }

    // The frozen IDs: uid -> ID per category, so a part keeps its number whatever is imported later.
    bool load_ids(const fs::path& file, std::string* error = nullptr);
    bool save_ids(const fs::path& file, std::string* error = nullptr) const;
    std::string ids_json() const;
    bool ids_from_json(std::string_view text, std::string* error = nullptr);

    // ---- for the menus ----
    size_t count(CawCategory c, const CawMenuFilter& f = {}) const;
    const CawExtPart* at(CawCategory c, size_t index, const CawMenuFilter& f = {}) const;   // in menu order
    // Where the first part of `source` is in the (filtered) list, or count() if it has none: the "jump to a game" key.
    size_t first_of_source(CawCategory c, CawSource source, const CawMenuFilter& f = {}) const;
    // The source game of the next group after the entry at `index` (wraps): the list index to jump to.
    size_t next_source_index(CawCategory c, size_t index, const CawMenuFilter& f = {}) const;
    std::optional<size_t> index_of(CawCategory c, CawPartId id, const CawMenuFilter& f = {}) const;
    const CawExtPart* find(CawCategory c, CawPartId id) const;
    const CawExtPart* find_uid(std::string_view uid) const;
    const CawSkeletonBase* find_base(std::string_view uid) const;
    // "[WM2000] Kane Mask" for an extended ID; empty for a stock number (the game has its own name for it).
    std::string display_label(CawCategory c, CawPartId id) const;
    size_t total_parts() const { return parts_.size(); }
    std::array<size_t, kSources> counts_by_source(CawCategory c) const;

    // ---- what fits what ----
    // The family the extended choices need: NoMercy unless a part of an imported family is among them.
    CawSkeleton skeleton_of(const CawExtLooks& ext) const;
    // Whether `part` can be worn with the other choices of `ext` (one family at a time).
    bool compatible(const CawExtLooks& ext, const CawExtPart& part, std::string* why = nullptr) const;
    // After `changed` was set in `ext`: on an imported family, the categories a whole body needs (lower, upper, boots,
    // hands, head) that are empty or of another family are filled from the changed part's own costume; a category the
    // changed part covers is cleared. On the No Mercy family, parts of another family are taken off. Returns the
    // categories it changed.
    uint32_t complete_set(CawExtLooks& ext, CawCategory changed) const;

    // ---- the overlay ----
    // `looks`: the costume's 38 values (its colours pick tints). Returns false, with `out` empty, when `ext` has no
    // part the library knows.
    bool resolve(const CawLooks& looks, const CawExtLooks& ext, CawResolved& out) const;
    fs::path blob_path(const std::string& sha, const fs::path& pack_dir = {}) const;

    // ---- text forms of a costume's choices ----
    // {"mask": {"uid": "mask.3fa9c1d2e4b7", "id": 261, "label": "[WM2000] Kane Mask", "tint": 3}, ...}
    std::string ext_to_json(const CawExtLooks& ext, int indent = -1) const;
    // Reads it back: a part is found by its uid, else by its ID when that part's uid was not given. Parts the library
    // does not have are listed in `missing` (their uids) and left out.
    bool ext_from_json(std::string_view text, CawExtLooks& ext, std::vector<std::string>* missing = nullptr,
                       std::string* error = nullptr) const;

private:
    struct Key { uint8_t cat; CawPartId id; bool operator==(const Key&) const = default; };
    struct KeyHash { size_t operator()(const Key& k) const { return (size_t(k.cat) << 16) ^ k.id; } };
    void rebuild_order() const;
    const std::vector<uint32_t>& order(CawCategory c) const;
    CawPartId take_id(CawCategory c, const std::string& uid);

    fs::path root_;
    std::vector<CawExtPart> parts_;
    std::vector<fs::path> part_dirs_;                               // each part's pack folder
    std::unordered_map<std::string, uint32_t> by_uid_;
    std::unordered_map<std::string, uint32_t> by_hash_;             // category + content hash -> part
    std::unordered_map<Key, uint32_t, KeyHash> by_id_;
    std::map<std::string, CawSkeletonBase> bases_;
    std::array<std::map<std::string, CawPartId>, kCategories> frozen_;   // uid -> ID
    std::array<CawPartId, kCategories> next_id_{};
    bool ids_dirty_ = false;
    mutable std::array<std::vector<uint32_t>, kCategories> order_;
    mutable bool order_ok_ = false;
};

// ---- which extended parts a costume wears -----------------------------------------------------------------------------------------
// The key is the costume's own 38 looks values: wherever the game copies a costume (a record, a match, the Controller
// Pak), its extended parts go with it, and a costume changed by code that knows nothing of them simply stops matching.
struct CawBinding {
    CawLooks looks;                                    // the key
    CawExtLooks ext;                                   // what the library has of it now
    std::array<std::string, kCategories> uid;          // each choice's lasting name (kept even while its pack is absent)
    uint16_t owner = 0;                                // the wrestler's game number, for the log (0: unknown)
    uint8_t costume = 0;
};
class CawBindings {
public:
    // The extended parts of the costume with these looks, or null.
    const CawExtLooks* find(const CawLooks& looks) const;
    const CawBinding* find_binding(const CawLooks& looks) const;
    // Binds `ext` to `looks`. If other extended parts are already bound to the very same looks (another costume's, or
    // this costume's own as last saved: an edit that is abandoned must leave those as they were), or `taken` says
    // another costume of the game has exactly these looks (a stock wrestler's, another created superstar's: it would
    // be drawn with these parts too), a colour of an absent accessory in `looks` is changed until the key is its own
    // (see discriminator_slots); the caller writes `looks` back to the costume before it is packed. Returns false
    // when no such colour is free (the binding is then made all the same, replacing an older one of the same looks).
    // `owner` and `costume` are kept with the binding (for release() and the log).
    using Taken = std::function<bool(const CawLooks&)>;
    bool bind_unique(CawLooks& looks, const CawExtLooks& ext, const CawPartRegistry& reg, uint16_t owner = 0, uint8_t costume = 0,
                     const Taken& taken = {});
    // A costume with no extended parts is saved. Its own binding of these looks (or anyone's, when `owner` is 0) is
    // dropped; if the looks are the key of another costume's binding, a colour of an absent accessory in `looks` is
    // changed until they are not, so that it does not put on the other's parts. Returns false when no colour is free.
    bool release(CawLooks& looks, uint16_t owner = 0, uint8_t costume = 0);
    // Binds as given (reading a file back): replaces a binding of the same looks.
    void bind(const CawBinding& b);
    bool erase(const CawLooks& looks);
    // Keeps only the bindings whose looks `still_used` says some costume still has.
    size_t prune(const std::function<bool(const CawLooks&)>& still_used);
    // Looks up every binding's uids again (after packs were added or removed).
    void refresh(const CawPartRegistry& reg);
    size_t size() const { return list_.size(); }
    const std::vector<CawBinding>& all() const { return list_; }
    void clear() { list_.clear(); index_.clear(); }

    // The sidecar's text: {"format": 1, "costumes": [{"looks": [38 numbers], "owner": "0x0B01", "costume": 0, "parts": {...}}]}
    std::string to_json(const CawPartRegistry& reg, int indent = 1) const;
    bool from_json(std::string_view text, const CawPartRegistry& reg, std::string* error = nullptr);
    // The same as a checksummed block ("CAWX", version 1) for a native save record.
    Bytes to_binary() const;
    bool from_binary(std::span<const uint8_t> data, const CawPartRegistry& reg, std::string* error = nullptr);

private:
    void reindex();
    std::vector<CawBinding> list_;
    std::map<std::array<uint8_t, kLooksFields>, size_t> index_;
};
// The looks fields that can tell two otherwise equal costumes apart without changing what is drawn: the colour of an
// accessory the costume does not wear (its part field is 0), in the order they are tried.
std::vector<CawSlot> discriminator_slots(const CawLooks& looks);

// ---- the editor's side -----------------------------------------------------------------------------------------------------------
// One part list on screen: the game's own entries first (their count is the game's), then the library's.
class CawEditSession {
public:
    void open(const CawPartRegistry* reg, uint16_t owner, uint8_t costume, const CawLooks& looks, const CawExtLooks* bound);
    void close();
    bool is_open() const { return reg_ != nullptr; }
    uint16_t owner() const { return owner_; }
    uint8_t costume() const { return costume_; }
    // The list now on screen: its category and how many entries of it are the game's own.
    void set_list(CawCategory c, size_t stock_count);
    void clear_list() { list_on_ = false; }
    bool list_on() const { return list_on_; }
    CawCategory list_category() const { return list_cat_; }
    size_t stock_count() const { return stock_count_; }
    size_t list_count() const;                         // stock + the library's (filtered)
    CawMenuFilter& filter() { return filter_; }
    // The library entry at a list index (null for the game's own entries and past the end).
    const CawExtPart* entry(size_t list_index) const;
    // The cursor is on `list_index`: the category's extended choice becomes that entry's (or none, on a stock
    // entry). Returns the looks byte the game should hold there: the part's fallback, or -1 to leave the game's own.
    int on_cursor(size_t list_index);
    // B was pressed on the list: the category's choice goes back to what it was when the list opened.
    void cancel_list();
    // A was pressed: the choice stays; the rest of the body is completed for it (CawPartRegistry::complete_set).
    uint32_t confirm_list();
    // The list index the cursor should start on (the current extended choice, if it is in the list).
    std::optional<size_t> start_index() const;
    const CawExtLooks& ext() const { return ext_; }
    CawExtLooks& ext() { return ext_; }
    // Whether a model being built from `looks` is this session's costume: every extended choice still has its
    // fallback in `looks`.
    bool matches(const CawLooks& looks) const;
    // The costume is saved: binds the choices, or with none releases the looks (see CawBindings::bind_unique and
    // release; `looks` may be changed, and the caller writes it back before the costume is packed).
    bool commit(CawBindings& bindings, CawLooks& looks, const CawBindings::Taken& taken = {}) const;

private:
    const CawPartRegistry* reg_ = nullptr;
    uint16_t owner_ = 0;
    uint8_t costume_ = 0;
    CawExtLooks ext_{};
    bool list_on_ = false;
    CawCategory list_cat_ = CawCategory::Count;
    size_t stock_count_ = 0;
    CawPartId list_was_ = 0;
    uint8_t tint_was_ = 0;
    CawMenuFilter filter_{};
};

// ---- small tools shared with the exporter and the tests ---------------------------------------------------------------------------
std::string sha1_hex(std::span<const uint8_t> data);
uint32_t crc32(std::span<const uint8_t> data);
uint64_t fnv1a64(std::span<const uint8_t> data, uint64_t seed = 0xCBF29CE484222325ull);
inline uint16_t be16(std::span<const uint8_t> b, size_t at) { return uint16_t(b[at] << 8 | b[at + 1]); }
inline uint32_t be32(std::span<const uint8_t> b, size_t at) {
    return uint32_t(b[at]) << 24 | uint32_t(b[at + 1]) << 16 | uint32_t(b[at + 2]) << 8 | b[at + 3];
}
inline void put_be16(std::span<uint8_t> b, size_t at, uint32_t v) { b[at] = uint8_t(v >> 8); b[at + 1] = uint8_t(v); }
inline void put_be32(std::span<uint8_t> b, size_t at, uint32_t v) {
    b[at] = uint8_t(v >> 24); b[at + 1] = uint8_t(v >> 16); b[at + 2] = uint8_t(v >> 8); b[at + 3] = uint8_t(v);
}
std::string to_hex(std::span<const uint8_t> data);
bool from_hex(std::string_view hex, Bytes& out);
bool read_file(const fs::path& p, Bytes& out);
bool write_file_atomic(const fs::path& p, std::span<const uint8_t> data);     // a .tmp beside it, then renamed over
bool write_text_atomic(const fs::path& p, std::string_view text);

// A small JSON value, enough for the manifests and the text forms above (objects keep their keys' order).
namespace json {
struct Value {
    enum class Type : uint8_t { Null, Bool, Number, String, Array, Object };
    Type type = Type::Null;
    bool boolean = false;
    double number = 0;
    std::string string;
    std::vector<Value> array;
    std::vector<std::pair<std::string, Value>> object;

    Value() = default;
    Value(bool b) : type(Type::Bool), boolean(b) {}
    Value(int v) : type(Type::Number), number(v) {}
    Value(unsigned v) : type(Type::Number), number(v) {}
    Value(long long v) : type(Type::Number), number(double(v)) {}
    Value(unsigned long long v) : type(Type::Number), number(double(v)) {}
    Value(unsigned long v) : type(Type::Number), number(double(v)) {}
    Value(long v) : type(Type::Number), number(double(v)) {}
    Value(double v) : type(Type::Number), number(v) {}
    Value(const char* s) : type(Type::String), string(s) {}
    Value(std::string s) : type(Type::String), string(std::move(s)) {}
    Value(std::string_view s) : type(Type::String), string(s) {}
    static Value make_array() { Value v; v.type = Type::Array; return v; }
    static Value make_object() { Value v; v.type = Type::Object; return v; }

    bool is_null() const { return type == Type::Null; }
    bool is_bool() const { return type == Type::Bool; }
    bool is_number() const { return type == Type::Number; }
    bool is_string() const { return type == Type::String; }
    bool is_array() const { return type == Type::Array; }
    bool is_object() const { return type == Type::Object; }
    const Value* get(std::string_view key) const;        // an object's member, or null
    Value& set(std::string key, Value v);                // adds or replaces a member (makes this an object)
    Value& push(Value v);                                // appends (makes this an array)
    long long as_int(long long fallback = 0) const;      // a number, or a string holding one ("0x1F", "31")
    std::string as_string(std::string fallback = {}) const;
};
bool parse(std::string_view text, Value& out, std::string* error = nullptr);
std::string dump(const Value& v, int indent = -1);       // indent < 0: one line
}  // namespace json

}  // namespace caw
