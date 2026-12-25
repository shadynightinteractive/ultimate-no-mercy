// ri_caw_export.cpp -- see ri_caw_export.h.
#include "ri_caw_export.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace caw {

namespace {
using C = CawCategory;

// Descriptor bytes outside the 27 part slots and outside the game's own state bytes: an imported model's own words.
constexpr std::pair<int, int> kBaseRanges[] = { { 0, 8 }, { 0xE0, kDescKeepFirst }, { kDescKeepEnd, kDescBytes } };

// The stock number each category's looks byte keeps under an imported part (what the importers' "tame" looks use: the
// game's first ring attire, no upper body, its plain boots, its first face; nothing on elsewhere).
uint8_t fallback_of(C c) {
    switch (c) {
    case C::UpperBody: return 0x7D;
    case C::Boots: return 1;
    default: return 0;
    }
}

struct Hsv { double h, s, v; };
Hsv hsv_of(Rgb c) {
    const double r = c.r / 255.0, g = c.g / 255.0, b = c.b / 255.0;
    const double mx = std::max({ r, g, b }), mn = std::min({ r, g, b });
    Hsv o{ 0, 0, mx };
    if (mx <= 0 || mx == mn) return o;
    o.s = (mx - mn) / mx;
    if (r == mx) o.h = (g - b) / (mx - mn);
    else if (g == mx) o.h = 2.0 + (b - r) / (mx - mn);
    else o.h = 4.0 + (r - g) / (mx - mn);
    o.h *= 60.0;
    if (o.h < 0) o.h += 360.0;
    return o;
}

std::string text_of(const Bytes& b) { return std::string(b.begin(), b.end()); }
}  // namespace

// =============================================================================================================================
// Pictures
// =============================================================================================================================
bool picture_decode(std::span<const uint8_t> tex, CawPicture& out) {
    out = CawPicture{};
    if (tex.size() < 8) return false;
    out.width = tex[0] + 1;
    out.height = tex[1] + 1;
    out.ci8 = tex[2] == 1;
    const size_t n = size_t(out.width) * size_t(out.height);
    out.index.reserve(n);
    if (out.ci8) {
        for (size_t i = 0; i < n && 8 + i < tex.size(); i++) out.index.push_back(tex[8 + i]);
    } else {
        for (size_t i = 0; i < n / 2 && 8 + i < tex.size(); i++) { out.index.push_back(uint8_t(tex[8 + i] >> 4)); out.index.push_back(uint8_t(tex[8 + i] & 15)); }
    }
    return !out.index.empty();
}

Rgb palette_colour(std::span<const uint8_t> pal, size_t index, bool* opaque) {
    if (2 * index + 1 >= pal.size()) { if (opaque) *opaque = false; return { 0, 0, 0 }; }
    const uint32_t v = be16(pal, 2 * index);
    if (opaque) *opaque = (v & 1) != 0;
    return { uint8_t((v >> 11 & 31) << 3), uint8_t((v >> 6 & 31) << 3), uint8_t((v >> 1 & 31) << 3) };
}

double picture_skin_fraction(std::span<const uint8_t> tex, std::span<const uint8_t> pal) {
    CawPicture pic;
    if (!picture_decode(tex, pic)) return 1.0;
    std::array<uint8_t, 256> skin{};
    for (size_t i = 0; i < 256; i++) { bool opaque = false; const Rgb c = palette_colour(pal, i, &opaque); skin[i] = opaque && colour_is_skin(c); }
    size_t n = 0;
    for (uint8_t i : pic.index) n += skin[i];
    return double(n) / double(pic.index.size());
}

uint8_t classify_recolor(const std::vector<std::pair<const Bytes*, const Bytes*>>& pictures_and_palettes) {
    size_t total = 0, grey = 0, chroma = 0;
    std::array<size_t, 12> bins{};
    for (const auto& [tex, pal] : pictures_and_palettes) {
        CawPicture pic;
        if (!tex || !pal || !picture_decode(*tex, pic)) continue;
        // (each palette entry judged once, then counted by how many pixels use it)
        std::array<int8_t, 256> kind;       // -1: not cloth; 12: grey; 0..11: a hue bin
        for (size_t i = 0; i < 256; i++) {
            bool opaque = false;
            const Rgb c = palette_colour(*pal, i, &opaque);
            if (!opaque || colour_is_skin(c)) { kind[i] = -1; continue; }
            const Hsv h = hsv_of(c);
            kind[i] = (h.s < 0.20 || h.v < 0.15) ? int8_t(12) : int8_t(int(h.h / 30.0) % 12);
        }
        for (uint8_t i : pic.index) {
            total++;
            if (kind[i] < 0) continue;
            if (kind[i] == 12) grey++;
            else { chroma++; bins[size_t(kind[i])]++; }
        }
    }
    const size_t cloth = grey + chroma;
    if (!total || cloth * 10 < total) return kRecolorNone;           // (skin: nothing to tint)
    if (grey * 10 >= cloth * 7) return kRecolorTint;                 // (mostly grey, white or black cloth)
    size_t best = 0;
    for (size_t b = 0; b < 12; b++) best = std::max(best, bins[b] + bins[(b + 1) % 12] + bins[(b + 11) % 12]);
    if (best * 10 >= chroma * 8 && (grey + best) * 100 >= cloth * 85) return kRecolorTint;      // (one colour and its shades)
    return kRecolorNone;
}

// =============================================================================================================================
// Regions
// =============================================================================================================================
CawRegionTable CawRegionTable::defaults(CawSkeleton family) {
    CawRegionTable t;
    if (family == CawSkeleton::NoMercy) return t;      // (No Mercy's own are measured: regions_from_footprints)
    t.regions = {
        { C::Face, { 4, 5, 20 }, true, "the head: its skin is kept apart from the body's (parts 4, 5, 20), the face is part 5" },
        { C::Gloves, { 9, 10, 17, 18 }, true, "the hands: right palm and fingers 9, 10; left 17, 18" },
        { C::Boots, { 8, 15 }, true, "the feet (World Tour's soles are merged into them)" },
        { C::UpperBody, { 2, 3, 11, 12, 16, 19 }, false, "forearms 11 and 16 are the importers' own; 2, 3, 12, 19 (trunk, upper arms) by the skeleton's order" },
        { C::RingAttire, { 1, 6, 7, 13, 14 }, false, "pelvis and legs by the skeleton's order (the feet 8 and 15 end the two leg runs)" },
        { C::Accessory1, { 21, 22, 23, 24, 25, 26, 27 }, true, "the source model's extra parts (its parts past 21 are put at 25-27)" },
    };
    return t;
}

CawCategory CawRegionTable::owner_of(int part) const {
    for (const CawRegion& r : regions) if (std::find(r.parts.begin(), r.parts.end(), uint8_t(part)) != r.parts.end()) return r.category;
    return C::Accessory2;
}

std::string CawRegionTable::to_json() const {
    json::Value j = json::Value::make_object();
    j.set("format", 1);
    json::Value list = json::Value::make_array();
    for (const CawRegion& r : regions) {
        json::Value o = json::Value::make_object();
        o.set("category", category_info(r.category).key);
        json::Value ps = json::Value::make_array();
        for (uint8_t k : r.parts) ps.push(int(k));
        o.set("parts", std::move(ps));
        o.set("verified", r.verified);
        if (!r.note.empty()) o.set("note", r.note);
        list.push(std::move(o));
    }
    j.set("regions", std::move(list));
    return json::dump(j, 1) + "\n";
}

bool CawRegionTable::from_json(std::string_view text, CawRegionTable& out, std::string* error) {
    out = CawRegionTable{};
    json::Value j;
    std::string err;
    if (!json::parse(text, j, &err) || !j.get("regions") || !j.get("regions")->is_array()) { if (error) *error = err.empty() ? "no \"regions\" list" : err; return false; }
    std::set<int> seen;
    for (const json::Value& o : j.get("regions")->array) {
        const auto cat = category_from_key(o.get("category") ? o.get("category")->as_string() : "");
        const json::Value* ps = o.get("parts");
        if (!cat || !category_info(*cat).ext_allowed || !ps || !ps->is_array()) { if (error) *error = "a region without a category that takes parts, or without \"parts\""; return false; }
        CawRegion r;
        r.category = *cat;
        for (const json::Value& k : ps->array) {
            const long long v = k.as_int(0);
            if (v < 1 || v > kDescParts || !seen.insert(int(v)).second) { if (error) *error = "a part outside 1-27, or in two regions"; return false; }
            r.parts.push_back(uint8_t(v));
        }
        r.verified = o.get("verified") && o.get("verified")->is_bool() && o.get("verified")->boolean;
        r.note = o.get("note") ? o.get("note")->as_string() : "";
        out.regions.push_back(std::move(r));
    }
    return true;
}

// =============================================================================================================================
// Footprints
// =============================================================================================================================
CawFootprint probe_footprint(const CawModelBuilder& build, const CawLooks& base, CawSlot slot, const std::vector<int>& values) {
    CawFootprint fp;
    Bytes un(kLooksStructBytes, 0);
    looks_to_unpacked(base, un);
    const Bytes first = build(un);
    if (first.size() < size_t(kDescBytes)) return fp;
    for (int v : values) {
        if (v == base[slot]) continue;
        Bytes u = un;
        u[slot_info(slot).looks_offset] = uint8_t(v);
        const Bytes d = build(u);
        if (d.size() < size_t(kDescBytes)) continue;
        for (int i = 0; i < kDescBytes; i++) {
            if (i >= kDescKeepFirst && i < kDescKeepEnd) continue;
            if (d[size_t(i)] == first[size_t(i)]) continue;
            fp.offsets.insert(i);
            if (const int k = part_of_offset(i)) fp.parts.insert(k);
            else fp.outside.insert(i);
        }
    }
    return fp;
}

std::array<CawFootprint, kCategories> probe_all(const CawModelBuilder& build, const CawLooks& base, int cap) {
    std::array<CawFootprint, kCategories> out;
    for (const CawCategoryInfo& ci : category_table()) {
        if (ci.part_slot < 0) continue;
        std::vector<int> values;
        const int top = std::min(cap, pack_max_of_bits(ci.bits));
        for (int v = 0; v <= top; v++) values.push_back(v);
        out[static_cast<size_t>(ci.category)] = probe_footprint(build, base, static_cast<CawSlot>(ci.part_slot), values);
    }
    return out;
}

CawRegionTable regions_from_footprints(const std::array<CawFootprint, kCategories>& fp) {
    // Laid on later wins: the categories from the last layer down each take the parts they change that nobody above took.
    std::vector<const CawCategoryInfo*> order;
    for (const CawCategoryInfo& ci : category_table()) if (ci.ext_allowed && ci.part_slot >= 0) order.push_back(&ci);
    std::stable_sort(order.begin(), order.end(), [](const CawCategoryInfo* a, const CawCategoryInfo* b) { return a->layer > b->layer; });
    CawRegionTable t;
    std::set<int> taken;
    for (const CawCategoryInfo* ci : order) {
        CawRegion r;
        r.category = ci->category;
        r.verified = true;
        r.note = "measured: the parts the game's own builder changes with this field";
        for (int k : fp[static_cast<size_t>(ci->category)].parts) if (taken.insert(k).second) r.parts.push_back(uint8_t(k));
        if (!r.parts.empty()) t.regions.push_back(std::move(r));
    }
    return t;
}

std::string footprints_json(const std::array<CawFootprint, kCategories>& fp) {
    json::Value j = json::Value::make_object();
    j.set("format", 1);
    j.set("about", "What each looks field changes in the model the game's own builder makes (descriptor offsets and part numbers; "
                   "measured on the player's PC, no game data).");
    json::Value cats = json::Value::make_object();
    for (const CawCategoryInfo& ci : category_table()) {
        const CawFootprint& f = fp[static_cast<size_t>(ci.category)];
        if (f.offsets.empty()) continue;
        json::Value o = json::Value::make_object(), ps = json::Value::make_array(), os = json::Value::make_array();
        for (int k : f.parts) ps.push(k);
        for (int i : f.outside) os.push(i);
        o.set("parts", std::move(ps));
        o.set("outside", std::move(os));
        o.set("bytes", int(f.offsets.size()));
        cats.set(ci.key, std::move(o));
    }
    j.set("categories", std::move(cats));
    return json::dump(j, 1) + "\n";
}

// =============================================================================================================================
// The exporter
// =============================================================================================================================
std::string title_case(std::string_view name) {
    std::string o;
    bool start = true;
    for (const char ch : name) {
        const unsigned char u = static_cast<unsigned char>(ch);
        if (std::isalpha(u)) { o += char(start ? std::toupper(u) : std::tolower(u)); start = false; }
        else { o += ch; start = !(std::isdigit(u) || ch == '\''); }
    }
    while (!o.empty() && o.back() == ' ') o.pop_back();
    return o;
}

CawExporter::CawExporter(fs::path root) : root_(std::move(root)) {
    for (int f = 0; f < 3; f++) regions_[size_t(f)] = CawRegionTable::defaults(static_cast<CawSkeleton>(f));
}
void CawExporter::set_regions(CawSkeleton family, CawRegionTable table) { regions_[static_cast<size_t>(family) % 3] = std::move(table); }
const CawRegionTable& CawExporter::regions(CawSkeleton family) const { return regions_[static_cast<size_t>(family) % 3]; }

bool CawExporter::set_overrides(std::string_view labels_json, std::string* error) {
    json::Value j;
    std::string err;
    if (!json::parse(labels_json, j, &err) || !j.is_object()) { if (error) *error = err.empty() ? "not a JSON object" : err; return false; }
    for (const auto& [key, v] : j.object) {
        if (!v.is_object()) continue;
        Override o;
        if (const json::Value* n = v.get("name")) o.name = n->as_string();
        if (const json::Value* h = v.get("head")) o.head = h->as_string() == "mask" ? 1 : h->as_string() == "face" ? 0 : -1;
        overrides_[key] = std::move(o);
    }
    return true;
}

uint32_t CawExporter::blob_of(CawExtPart& part, const Bytes& bytes, CawBlobKind kind) {
    const std::string sha = sha1_hex(bytes);
    blob_bytes_.emplace(sha, bytes);
    for (uint32_t i = 0; i < part.blobs.size(); i++) if (part.blobs[i].sha == sha && part.blobs[i].kind == kind) return i;
    part.blobs.push_back({ sha, kind });
    return uint32_t(part.blobs.size() - 1);
}
CawFileRef CawExporter::ref_of(CawExtPart& part, const CawFieldFile& f, CawBlobKind kind) {
    CawFileRef r;
    if (f.kind == CawFieldFile::Own && f.bytes) { r.kind = CawFileRef::Blob; r.blob = blob_of(part, *f.bytes, kind); }
    else if (f.kind == CawFieldFile::Stock && f.stock) { r.kind = CawFileRef::Stock; r.stock = f.stock; }
    return r;
}

int CawExporter::add_part(CawExtPart part, const std::string& tagged) {
    part.content_hash = part_content_hash(part);
    part.uid = std::string(category_info(part.category).key) + "." + part.content_hash.substr(0, 12);
    // Within one source game a part is written once; the same content from another game stays in that game's manifest
    // too (a player may have either ROM), and the registry folds the two when both are there.
    const std::string key = std::string(source_key(part.source)) + ":" + category_info(part.category).key + ":" + part.content_hash;
    const auto it = by_hash_.find(key);
    if (it != by_hash_.end()) {
        CawExtPart& first = parts_[it->second];
        if (tagged != tagged_label(first.source, first.label) && std::find(first.aliases.begin(), first.aliases.end(), tagged) == first.aliases.end())
            first.aliases.push_back(tagged);
        duplicates_++;
        return int(it->second);
    }
    by_hash_[key] = parts_.size();
    parts_.push_back(std::move(part));
    return int(parts_.size() - 1);
}

std::string CawExporter::base_of(CawSource source, std::span<const uint8_t> desc, CawSkeleton family) {
    (void)source;
    CawSkeletonBase b;
    b.skeleton = family;
    Bytes all;
    for (const auto& [from, to] : kBaseRanges) {
        CawRawPatch r;
        r.offset = uint16_t(from);
        r.bytes.assign(desc.begin() + from, desc.begin() + to);
        all.insert(all.end(), r.bytes.begin(), r.bytes.end());
        b.raw.push_back(std::move(r));
    }
    all.push_back(uint8_t(family));
    b.uid = "base." + sha1_hex(all).substr(0, 12);
    for (const CawSkeletonBase& have : bases_) if (have.uid == b.uid) return b.uid;
    bases_.push_back(b);
    return b.uid;
}

int CawExporter::add_wrestler(const CawExportWho& who, const std::vector<Bytes>& descs, const CawFieldLookup& file) {
    const std::string who_key = std::string(source_key(who.source)) + "/" + who.sid;
    const auto ov = overrides_.find(who_key);
    const std::string name = (ov != overrides_.end() && !ov->second.name.empty()) ? ov->second.name : title_case(who.name.empty() ? who.sid : who.name);

    // Every costume's parts first (labels and pairs need all of them), then into the library.
    struct Made { CawExtPart part; std::string noun; size_t costume; };
    std::vector<Made> made;
    for (size_t c = 0; c < descs.size() && c < 4; c++) {
        const Bytes& d = descs[c];
        if (d.size() != size_t(kDescBytes)) { log_.push_back(who_key + " costume " + std::to_string(c) + ": a descriptor that isn't 0x270 bytes: left out"); continue; }
        const CawSkeleton family = skeleton_of_descriptor(d);
        const CawRegionTable& table = regions_[static_cast<size_t>(family)];
        if (table.regions.empty()) {
            log_.push_back(who_key + " costume " + std::to_string(c) + ": a model the game builds from looks (No Mercy's family) and no measured regions: "
                           "left out (give set_regions the probe's table, or use add_built_part)");
            continue;
        }
        const std::string base = family == CawSkeleton::NoMercy ? std::string() : base_of(who.source, d, family);
        // The parts present, each to the category that owns it.
        std::map<C, std::vector<int>> by_cat;
        for (int k = 1; k <= kDescParts; k++) {
            const size_t at = size_t(part_offset(k));
            if (!be16(d, at) && !be16(d, at + 2) && !be16(d, at + 4)) continue;
            by_cat[table.owner_of(k)].push_back(k);
        }
        for (auto& [cat, ks] : by_cat) {
            Made m;
            m.costume = c;
            CawExtPart& p = m.part;
            p.category = cat; p.source = who.source; p.skeleton = family; p.wrestler = who.sid; p.costume = int(c);
            p.base = base; p.fallback = fallback_of(cat); p.attach_bone = uint8_t(ks.front());
            std::vector<std::pair<const Bytes*, const Bytes*>> pics;
            const Bytes *face_tex = nullptr, *face_pal = nullptr, *palm_tex = nullptr, *palm_pal = nullptr;
            for (int k : ks) {
                const size_t at = size_t(part_offset(k));
                CawPartSlotPatch s;
                s.part = uint8_t(k);
                const CawFieldFile fm = file(int(c), int(at), be16(d, at)), ft = file(int(c), int(at + 2), be16(d, at + 2)), fp = file(int(c), int(at + 4), be16(d, at + 4));
                s.mesh = ref_of(p, fm, CawBlobKind::Mesh);
                s.picture = ref_of(p, ft, CawBlobKind::Picture);
                s.palette = ref_of(p, fp, CawBlobKind::Palette);
                s.tail[0] = d[at + 6]; s.tail[1] = d[at + 7];
                p.slots.push_back(s);
                if (ft.kind == CawFieldFile::Own && fp.kind == CawFieldFile::Own) {
                    pics.push_back({ ft.bytes, fp.bytes });
                    if (k == 5) { face_tex = ft.bytes; face_pal = fp.bytes; }
                    if ((k == 9 || k == 17) && !palm_tex) { palm_tex = ft.bytes; palm_pal = fp.bytes; }
                }
            }
            m.noun = category_info(cat).noun;
            if (cat == C::Face) {
                // A head: a face, or a mask when the source game says so or its face has next to no skin showing.
                int masked = who.masked[c];
                if (ov != overrides_.end() && ov->second.head >= 0) masked = ov->second.head;
                if (masked < 0) masked = (face_tex && picture_skin_fraction(*face_tex, *face_pal) < 0.30) ? 1 : 0;
                if (masked) { p.category = C::Mask; m.noun = "Mask"; }
                p.covers = cat_bit(C::Face) | cat_bit(C::Mask) | cat_bit(C::Hair) | cat_bit(C::FrontHair) | cat_bit(C::FacialHair) | cat_bit(C::Hat);
                p.covers &= ~cat_bit(p.category);
                p.fallback = 0;
            } else if (cat == C::Gloves) {
                const bool nm_hands = (be32(d, kDescSkelFlags) & kSkelFlagNmHands) != 0;
                const bool gloved = !nm_hands && palm_tex && picture_skin_fraction(*palm_tex, *palm_pal) < 0.85;
                m.noun = gloved ? "Gloves" : "Hands";
                p.covers = cat_bit(C::Wrist);
                if (gloved) p.recolor = classify_recolor(pics);
            } else {
                p.recolor = classify_recolor(pics);
                if (cat == C::UpperBody) p.covers = cat_bit(C::ElbowLeft) | cat_bit(C::ElbowRight) | cat_bit(C::Tattoo);
                if (cat == C::RingAttire) p.covers = cat_bit(C::KneeLeft) | cat_bit(C::KneeRight);
            }
            made.push_back(std::move(m));
        }
    }

    // Labels: "Kane Mask" when all his costumes share it, "Sting Face 1", "Sting Face 2" when they differ.
    std::map<std::string, std::vector<std::string>> distinct;      // noun -> content hashes in costume order
    for (Made& m : made) {
        m.part.content_hash = part_content_hash(m.part);
        auto& v = distinct[m.noun];
        if (std::find(v.begin(), v.end(), m.part.content_hash) == v.end()) v.push_back(m.part.content_hash);
    }
    int added = 0;
    std::vector<std::pair<size_t, int>> placed;                    // (costume, index in parts_)
    for (Made& m : made) {
        const auto& v = distinct[m.noun];
        m.part.label = name + " " + m.noun;
        if (v.size() > 1) m.part.label += " " + std::to_string(std::find(v.begin(), v.end(), m.part.content_hash) - v.begin() + 1);
        const size_t before = parts_.size();
        const std::string tagged = tagged_label(m.part.source, m.part.label);
        const int index = add_part(std::move(m.part), tagged);
        if (parts_.size() > before) added++;
        placed.push_back({ m.costume, index });
    }
    // Pairs: the parts of one costume name one another, so a whole imported body can be put on at once.
    for (const auto& [costume, index] : placed)
        for (const auto& [other_costume, other] : placed) {
            if (other_costume != costume || other == index) continue;
            auto& pr = parts_[size_t(index)].paired;
            const std::string& uid = parts_[size_t(other)].uid;
            if (std::find(pr.begin(), pr.end(), uid) == pr.end()) pr.push_back(uid);
        }
    return added;
}

bool CawExporter::add_built_part(const CawExportWho& who, CawCategory category, std::string_view label, uint8_t fallback,
                                 std::span<const uint8_t> without, std::span<const uint8_t> with, const std::set<int>& file_fields,
                                 const CawFieldLookup& file) {
    if (without.size() != size_t(kDescBytes) || with.size() != size_t(kDescBytes) || category >= C::Count || !category_info(category).ext_allowed) return false;
    CawExtPart p;
    p.category = category; p.source = who.source; p.skeleton = CawSkeleton::NoMercy; p.wrestler = who.sid;
    p.label = std::string(label); p.fallback = fallback;
    std::vector<std::pair<const Bytes*, const Bytes*>> pics;
    // Part slots: a slot with any byte changed is the part's, whole.
    for (int k = 1; k <= kDescParts; k++) {
        const size_t at = size_t(part_offset(k));
        if (std::equal(with.begin() + at, with.begin() + at + 8, without.begin() + at)) continue;
        CawPartSlotPatch s;
        s.part = uint8_t(k);
        const CawFieldFile fm = file(0, int(at), be16(with, at)), ft = file(0, int(at + 2), be16(with, at + 2)), fp = file(0, int(at + 4), be16(with, at + 4));
        s.mesh = ref_of(p, fm, CawBlobKind::Mesh);
        s.picture = ref_of(p, ft, CawBlobKind::Picture);
        s.palette = ref_of(p, fp, CawBlobKind::Palette);
        s.tail[0] = with[at + 6]; s.tail[1] = with[at + 7];
        p.slots.push_back(s);
        if (ft.kind == CawFieldFile::Own && fp.kind == CawFieldFile::Own) pics.push_back({ ft.bytes, fp.bytes });
    }
    // Outside the slots: a changed file field by its file, any other changed bytes as they are (in runs).
    std::set<int> field_bytes;
    for (int at : file_fields) {
        if (part_of_offset(at) || at < 0 || at + 2 > kDescBytes || (at >= kDescKeepFirst && at < kDescKeepEnd)) continue;
        field_bytes.insert(at); field_bytes.insert(at + 1);
        if (be16(with, size_t(at)) == be16(without, size_t(at))) continue;
        p.raw_fields.push_back({ uint16_t(at), ref_of(p, file(0, at, be16(with, size_t(at))), CawBlobKind::Other) });
    }
    for (int i = 0; i < kDescBytes;) {
        const bool skip = part_of_offset(i) || (i >= kDescKeepFirst && i < kDescKeepEnd) || field_bytes.count(i) || with[size_t(i)] == without[size_t(i)];
        if (skip) { i++; continue; }
        CawRawPatch r;
        r.offset = uint16_t(i);
        while (i < kDescBytes && !part_of_offset(i) && !(i >= kDescKeepFirst && i < kDescKeepEnd) && !field_bytes.count(i) && with[size_t(i)] != without[size_t(i)])
            r.bytes.push_back(with[size_t(i++)]);
        p.raw.push_back(std::move(r));
    }
    if (p.slots.empty() && p.raw.empty() && p.raw_fields.empty()) return false;      // (the part changes nothing: not a part)
    p.attach_bone = p.slots.empty() ? uint8_t(0) : p.slots.front().part;
    p.recolor = classify_recolor(pics);
    const size_t before = parts_.size();
    const std::string tagged = tagged_label(p.source, p.label);
    add_part(std::move(p), tagged);
    return parts_.size() > before;
}

CawExportResult CawExporter::finish() {
    CawExportResult res;
    res.log = log_;
    res.parts = int(parts_.size());
    res.duplicates = duplicates_;
    res.bases = int(bases_.size());
    std::error_code ec;
    fs::create_directories(root_, ec);
    for (const auto& [sha, bytes] : blob_bytes_) {
        const fs::path p = root_ / "blobs" / sha.substr(0, 2) / (sha.substr(0, 16) + ".bin");
        if (fs::is_regular_file(p, ec)) { res.blobs_kept++; continue; }
        if (write_file_atomic(p, bytes)) res.blobs_written++;
        else res.log.push_back("can't write " + p.generic_string());
    }
    // One manifest a source game, with the bases its parts stand on.
    for (int s = 0; s < kSources; s++) {
        const CawSource source = static_cast<CawSource>(s);
        std::vector<CawExtPart> mine;
        std::set<std::string> base_uids;
        for (const CawExtPart& p : parts_) if (p.source == source) { mine.push_back(p); if (!p.base.empty()) base_uids.insert(p.base); }
        if (mine.empty()) continue;
        std::vector<CawSkeletonBase> my_bases;
        for (const CawSkeletonBase& b : bases_) if (base_uids.count(b.uid)) my_bases.push_back(b);
        const std::string about = std::string("Extended CAW parts made from the player's own ") + source_name(source) +
                                  " on this PC: each part is the model bytes it owns and the SHA-1 names of its files under blobs\\. "
                                  "Made by the importer; a re-import writes it again.";
        const fs::path file = root_ / source_key(source) / "caw_parts.json";
        if (write_text_atomic(file, manifest_json(source_key(source), source, mine, my_bases, about))) res.manifests++;
        else res.log.push_back("can't write " + file.generic_string());
    }
    char line[160];
    snprintf(line, sizeof line, "extended CAW parts written: %d part(s), %d duplicate(s) folded, %d base(s), %d file(s) new, %d already there, %d manifest(s)",
             res.parts, res.duplicates, res.bases, res.blobs_written, res.blobs_kept, res.manifests);
    res.log.push_back(line);
    return res;
}

// =============================================================================================================================
// A wrestler folder on disk
// =============================================================================================================================
CawFieldLookup CawFolderModel::lookup() const {
    return [this](int costume, int offset, uint16_t value) -> CawFieldFile {
        if (costume >= 0 && size_t(costume) < fields.size()) {
            const auto it = fields[size_t(costume)].find(offset);
            if (it != fields[size_t(costume)].end() && it->second >= 0 && size_t(it->second) < files.size())
                return { CawFieldFile::Own, &files[size_t(it->second)], 0 };
        }
        return value ? CawFieldFile{ CawFieldFile::Stock, nullptr, value } : CawFieldFile{};
    };
}

bool read_folder_model(const fs::path& wrestler_folder, CawFolderModel& out, std::string* error) {
    out = CawFolderModel{};
    const auto fail = [&](const std::string& why) { if (error) *error = why; return false; };
    const fs::path dir = wrestler_folder / "model";
    Bytes text;
    if (!read_file(dir / "model.json", text)) return fail("no model\\model.json");
    json::Value j;
    std::string err;
    if (!json::parse(text_of(text), j, &err) || !j.is_object()) return fail("model.json isn't valid JSON: " + err);
    const json::Value* files = j.get("files");
    const json::Value* costumes = j.get("costumes");
    if (!files || !files->is_array() || !costumes || !costumes->is_array()) return fail("model.json needs \"files\" and \"costumes\"");
    for (const json::Value& f : files->array) {
        Bytes b;
        // (a name is a plain relative path under model\: nothing that climbs out of it is read)
        const std::string name = f.as_string();
        if (name.empty() || name.find("..") != std::string::npos || name.find(':') != std::string::npos || name[0] == '/' || name[0] == '\\')
            return fail("model.json names a file outside its folder: " + name);
        if (!read_file(dir / fs::path(name), b)) return fail("model.json names a file that isn't there: " + name);
        out.files.push_back(std::move(b));
    }
    for (const json::Value& c : costumes->array) {
        const json::Value* desc = c.get("descriptor");
        const json::Value* fields = c.get("fields");
        Bytes d;
        if (!desc || !desc->is_string() || desc->string.find("..") != std::string::npos || !read_file(dir / fs::path(desc->string), d) || d.size() != size_t(kDescBytes))
            return fail("a costume's descriptor isn't 0x270 bytes");
        std::map<int, int> map;
        if (fields && fields->is_array())
            for (const json::Value& f : fields->array) {
                if (!f.is_array() || f.array.size() != 2) return fail("a file field must be [offset, file index]");
                const long long at = f.array[0].as_int(-1), k = f.array[1].as_int(-1);
                if (at < 0 || at + 2 > kDescBytes || k < 0 || size_t(k) >= out.files.size()) return fail("a file field is out of range");
                map[int(at)] = int(k);
            }
        out.descs.push_back(std::move(d));
        out.fields.push_back(std::move(map));
    }
    if (out.descs.empty()) return fail("model.json has no costume");
    return true;
}

int export_folder(CawExporter& exporter, const fs::path& wrestler_folder, std::string* error) {
    CawFolderModel model;
    if (!read_folder_model(wrestler_folder, model, error)) return -1;
    CawExportWho who;
    who.sid = wrestler_folder.filename().generic_string();
    for (char& ch : who.sid) ch = (ch == ' ' || ch == '-') ? '_' : char(std::tolower(static_cast<unsigned char>(ch)));
    Bytes text;
    json::Value j;
    if (read_file(wrestler_folder / "wrestler.json", text) && json::parse(text_of(text), j) && j.is_object()) {
        if (const json::Value* v = j.get("string_id"); v && v->is_string() && !v->string.empty()) who.sid = v->string;
        if (const json::Value* v = j.get("short_name"); v && v->is_string()) who.name = v->string;
        if (who.name.empty()) if (const json::Value* v = j.get("name"); v && v->is_string()) who.name = v->string;
        if (const json::Value* v = j.get("class"); v && v->as_string() == "woman") who.woman = true;
        if (const json::Value* src = j.get("source"); src && src->is_object()) {
            std::string game = src->get("game") ? src->get("game")->as_string() : "";
            if (game.empty()) if (const json::Value* lm = src->get("looks_and_model")) game = lm->get("game") ? lm->get("game")->as_string() : "";
            who.source = source_from_game_name(game);
            // (Revenge's own word on each costume's mask: its number, 0 for none)
            if (const json::Value* cs = src->get("costumes"); cs && cs->is_array())
                for (size_t c = 0; c < cs->array.size() && c < 4; c++)
                    if (const json::Value* m = cs->array[c].get("mask"); m && m->is_number()) who.masked[c] = m->as_int() != 0 ? 1 : 0;
        }
    }
    // All his costumes in one call (the labels are numbered and the parts paired across them). A field the folder lists
    // is 0 on disk and found by its place; add_wrestler skips a part whose three fields are all 0, so each listed field
    // is given a mark first (the lookup goes by the field's place, never by this value).
    std::vector<Bytes> descs(model.descs.begin(), model.descs.begin() + std::ptrdiff_t(std::min<size_t>(model.descs.size(), 4)));
    for (size_t c = 0; c < descs.size(); c++)
        for (const auto& [off, k] : model.fields[c]) { (void)k; put_be16(descs[c], size_t(off), 0xFFFF); }
    return exporter.add_wrestler(who, descs, model.lookup());
}

int export_tree(CawExporter& exporter, const fs::path& wrestlers_root, std::vector<std::string>* log) {
    int folders = 0;
    std::error_code ec;
    std::vector<fs::path> todo = { wrestlers_root };
    while (!todo.empty()) {
        const fs::path dir = todo.back();
        todo.pop_back();
        std::vector<fs::path> subs;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
            std::error_code e2;
            if (!it->is_directory(e2)) continue;
            const std::string name = it->path().filename().generic_string();
            if (name.empty() || name[0] == '_' || name[0] == '.' || name == "model" || name == "moves") continue;
            subs.push_back(it->path());
        }
        std::sort(subs.begin(), subs.end(), std::greater<>());       // (popped from the back: handled in name order)
        todo.insert(todo.end(), subs.begin(), subs.end());
        if (!fs::is_regular_file(dir / "wrestler.json", ec) || !fs::is_regular_file(dir / "model" / "model.json", ec)) continue;
        std::string err;
        const int n = export_folder(exporter, dir, &err);
        if (n < 0) { if (log) log->push_back(dir.generic_string() + ": " + err + ": no parts from him"); continue; }
        folders++;
        if (log) log->push_back(dir.generic_string() + ": " + std::to_string(n) + " new part(s)");
    }
    return folders;
}

}  // namespace caw
