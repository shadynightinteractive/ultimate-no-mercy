// ri_caw_export.h -- the Extended CAW Part Library's maker: an imported wrestler's model, cut into the parts a
// Create-a-Wrestler costume is made of, written once each (by content) under content/caw_parts/.
//
// Three ways in, one way out:
//   * add_wrestler: the four model descriptors an importer has just built (ri_wmimport, ri_revimport, ri_vpw2import,
//     ri_wtimport -- IMPORTED_PARTS_CATALOG_DESIGN.md has each hook), their files reached through a lookup;
//   * export_folder / export_tree: a wrestler folder already on disk (model\model.json, c0.bin .. c3.bin, files\) -- the
//     folders the importers made earlier, and the player's own custom wrestlers -- with no ROM at hand;
//   * add_built_part: one part of a game that builds its models from looks (No Mercy Plus), as the difference between
//     two descriptors its own builder made.
//   finish() writes the files (blobs/<2>/<16>.bin, named by SHA-1) and one manifest a source game
//   (<source>/caw_parts.json) in the form caw::CawPartRegistry reads.
//
// Clean room: the exporter moves bytes that the importers produced on the player's PC from the player's ROMs. Nothing
// in this file or in what it writes at build time holds game data; the regions below are part numbers.
//
// C++20, standard library only (and caw_ext_parts.h).
#pragma once

#include "caw_ext_parts.h"

#include <set>

namespace caw {

// ---- pictures and palettes, as the AKI games keep them --------------------------------------------------------------------
// A picture: byte 0 its width - 1, byte 1 its height - 1, byte 2 1 for 8 bits a pixel (else 4), its pixels from byte 8.
// A palette: big-endian RGBA5551 colours.
struct CawPicture {
    int width = 0, height = 0;
    bool ci8 = false;
    std::vector<uint8_t> index;        // one palette index a pixel
};
bool picture_decode(std::span<const uint8_t> tex, CawPicture& out);
Rgb palette_colour(std::span<const uint8_t> pal, size_t index, bool* opaque = nullptr);
// The share of a picture's pixels that are skin-coloured (1.0 for a picture with no pixels).
double picture_skin_fraction(std::span<const uint8_t> tex, std::span<const uint8_t> pal);
// kRecolorTint if the pictures' cloth is plain enough to tint (mostly grey, or mostly one hue); else kRecolorNone.
uint8_t classify_recolor(const std::vector<std::pair<const Bytes*, const Bytes*>>& pictures_and_palettes);

// ---- regions: which model parts make up which category, per skeleton family ------------------------------------------------
struct CawRegion {
    CawCategory category = CawCategory::Count;
    std::vector<uint8_t> parts;        // AKI part numbers, 1..27
    bool verified = false;             // read off the importers' own code (true) or inferred from the skeleton's symmetry
    std::string note;
};
struct CawRegionTable {
    std::vector<CawRegion> regions;
    // The built-in table for a family (CAW_ENGINE_AUDIT.md section 6 says where each number comes from).
    static CawRegionTable defaults(CawSkeleton family);
    std::string to_json() const;
    static bool from_json(std::string_view text, CawRegionTable& out, std::string* error = nullptr);
    // The category that owns part k (Accessory2 for a part no region names).
    CawCategory owner_of(int part) const;
};

// ---- footprints: what a looks field changes in the model the game's own builder makes --------------------------------------
// The builder: the 0x3F-byte looks struct in, the 0x270-byte descriptor out (the game's func_80018A3C run on the
// player's ROM by the importer's emulator; a test double in the unit tests).
using CawModelBuilder = std::function<Bytes(const Bytes& unpacked_looks)>;
struct CawFootprint {
    std::set<int> offsets;             // every descriptor byte that changed
    std::set<int> parts;               // the part slots those bytes are in
    std::set<int> outside;             // the changed bytes outside the 27 part slots
};
CawFootprint probe_footprint(const CawModelBuilder& build, const CawLooks& base, CawSlot slot, const std::vector<int>& values);
// Every part-naming field, each tried over 0 .. the largest value its packed width holds (capped at `cap`).
std::array<CawFootprint, kCategories> probe_all(const CawModelBuilder& build, const CawLooks& base, int cap = 127);
// A No Mercy-family region table from measured footprints (a part two categories change goes to the one laid on later).
CawRegionTable regions_from_footprints(const std::array<CawFootprint, kCategories>& fp);
std::string footprints_json(const std::array<CawFootprint, kCategories>& fp);

// ---- what the exporter is told about a model ----------------------------------------------------------------------------------
struct CawExportWho {
    CawSource source = CawSource::Custom;
    std::string sid;                   // his string ID (his folder's name)
    std::string name;                  // his name as shown ("KANE"); the labels use it in title case
    bool woman = false;
    // Per costume: 1 the source game says he is masked, 0 it says he is not, -1 unknown (the picture decides).
    std::array<int, 4> masked = { -1, -1, -1, -1 };
};
// The file a descriptor's 16-bit field names.
struct CawFieldFile {
    enum Kind : uint8_t { None = 0, Own = 1, Stock = 2 } kind = None;
    const Bytes* bytes = nullptr;      // Own: the file (must outlive the call that asked)
    uint16_t stock = 0;                // Stock: a file of the No Mercy cartridge, by its number
};
// (which costume, descriptor offset of the field, the value there) -> its file.
using CawFieldLookup = std::function<CawFieldFile(int costume, int offset, uint16_t value)>;

struct CawExportResult {
    int parts = 0, duplicates = 0, bases = 0, blobs_written = 0, blobs_kept = 0, manifests = 0;
    std::vector<std::string> log;
};

class CawExporter {
public:
    // root: content/caw_parts (made if it is not there).
    explicit CawExporter(fs::path root);
    void set_regions(CawSkeleton family, CawRegionTable table);
    const CawRegionTable& regions(CawSkeleton family) const;
    // labels.json: {"<source key>/<string ID>": {"name": "Kane", "head": "mask" | "face"}}: the player's or the project's
    // word where the pictures alone would name a part wrongly.
    bool set_overrides(std::string_view labels_json, std::string* error = nullptr);

    // One wrestler: his costumes' descriptors (No Mercy's layout, 0x270 bytes each), their files through `file`.
    // Returns how many new parts he brought.
    int add_wrestler(const CawExportWho& who, const std::vector<Bytes>& descs, const CawFieldLookup& file);
    // One part of a game that builds its models from looks: `with` is the model with the part on, `without` the same
    // looks with the category's plain value; `file_fields`: every descriptor offset that can name a file.
    bool add_built_part(const CawExportWho& who, CawCategory category, std::string_view label, uint8_t fallback,
                        std::span<const uint8_t> without, std::span<const uint8_t> with, const std::set<int>& file_fields,
                        const CawFieldLookup& file);
    // Writes the files not yet there and one manifest a source game. The parts stay in the exporter (finish may be
    // called again after more wrestlers).
    CawExportResult finish();

    const std::vector<CawExtPart>& parts() const { return parts_; }
    const std::vector<CawSkeletonBase>& bases() const { return bases_; }
    const fs::path& root() const { return root_; }

private:
    struct Override { std::string name; int head = -1; };       // head: 1 mask, 0 face, -1 not said
    uint32_t blob_of(CawExtPart& part, const Bytes& bytes, CawBlobKind kind);
    CawFileRef ref_of(CawExtPart& part, const CawFieldFile& f, CawBlobKind kind);
    int add_part(CawExtPart part, const std::string& tagged);
    std::string base_of(CawSource source, std::span<const uint8_t> desc, CawSkeleton family);

    fs::path root_;
    std::array<CawRegionTable, 3> regions_;
    std::map<std::string, Override> overrides_;
    std::vector<CawExtPart> parts_;
    std::vector<CawSkeletonBase> bases_;
    std::map<std::string, size_t> by_hash_;                     // category + content hash -> parts_
    std::map<std::string, Bytes> blob_bytes_;                   // sha -> the file, until finish() writes it
    int duplicates_ = 0;
    std::vector<std::string> log_;
};

// ---- a wrestler folder on disk --------------------------------------------------------------------------------------------------
// model\model.json as the importers write it: "files" (names under model\), and per costume its descriptor file and the
// [offset, file index] pairs of its file fields.
struct CawFolderModel {
    std::vector<Bytes> descs;                                   // each 0x270 bytes, file fields 0
    std::vector<Bytes> files;
    std::vector<std::map<int, int>> fields;                     // per costume: descriptor offset -> index in `files`
    // A field the model lists is the folder's own file; any other field's number is the No Mercy cartridge's (the hands
    // the importers put on him). The model must outlive the lookup.
    CawFieldLookup lookup() const;
};
bool read_folder_model(const fs::path& wrestler_folder, CawFolderModel& out, std::string* error = nullptr);
// Reads the folder's wrestler.json (his name, string ID, source game, and Revenge's own mask numbers when it has them)
// and its model, and adds him. Returns the new parts, or -1 with `error` when the folder has no model of its own.
int export_folder(CawExporter& exporter, const fs::path& wrestler_folder, std::string* error = nullptr);
// Every wrestler folder under `wrestlers_root` (any depth; a folder starting with '_' or '.' is skipped with all it
// holds, as the game skips it). Returns how many folders had a model.
int export_tree(CawExporter& exporter, const fs::path& wrestlers_root, std::vector<std::string>* log = nullptr);

// ---- for the importers: their pool of files as a lookup ---------------------------------------------------------------------------
// Pool: ri::Pool (ours(v), get(v)); NmFiles: ri::RomFiles (get(v) -> const Bytes*, null when the cartridge has no such
// file). A field that names one of the pool's files is the part's own; any other number is the No Mercy cartridge's.
template <class Pool, class NmFiles>
CawFieldLookup pool_lookup(const Pool& pool, const NmFiles& nm) {
    return [&pool, &nm](int, int, uint16_t value) -> CawFieldFile {
        if (!value) return {};
        if (pool.ours(value)) return { CawFieldFile::Own, &pool.get(value), 0 };
        return nm.get(value) ? CawFieldFile{ CawFieldFile::Stock, nullptr, value } : CawFieldFile{};
    };
}

// "KANE" -> "Kane", "THE ROCK" -> "The Rock", "nWo sting" -> "Nwo Sting".
std::string title_case(std::string_view name);

}  // namespace caw
