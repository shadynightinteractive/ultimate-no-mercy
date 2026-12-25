// [commentary2 2026-11-18] Which commentary packs the game loads -- automatically, whatever is there:
//   <game>\commentary\*.pak   every pack in the commentary folder (with its parts .pak.1, .pak.2, ... read after it)
//   <game>\commentary.pak     the old place (still works: a pack of source "wwe13")
// A pack's SOURCE is its file name up to the first '.' or '_' (wwe13.pak, wwe13_built.pak -> "wwe13"). One pack per
// source is loaded; the player's own pack always beats one the game built (project rule: existing content wins) --
// the game's own are the ones content\firstrun.json's "commentary" record names. Among the player's own of one source:
// the commentary folder's before the old place, then by name. Packs of different sources are all loaded, their
// indexes merged in memory with each clip renumbered while audio payloads stay on disk until played.
#include "arcade_commentary_packs.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "../arcade_host.h"
#include "json/json.hpp"

namespace fs = std::filesystem;

namespace {

std::FILE* open_part_readonly(const fs::path& p) {
#if defined(_MSC_VER)
    std::FILE* f = nullptr;
    if (_wfopen_s(&f, p.c_str(), L"rb") != 0) return nullptr;
    return f;
#elif defined(_WIN32)
    return _wfopen(p.c_str(), L"rb");
#else
    return std::fopen(p.c_str(), "rb");
#endif
}

bool seek_part(std::FILE* f, uint64_t offset) {
#ifdef _WIN32
    return _fseeki64(f, static_cast<long long>(offset), SEEK_SET) == 0;
#else
    return fseeko(f, static_cast<off_t>(offset), SEEK_SET) == 0;
#endif
}

// Reads a little-endian 32-bit value.
uint32_t le32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

// Writes a little-endian 32-bit value into `out` at byte offset `at`.
void put32(std::vector<uint8_t>& out, size_t at, uint32_t v) {
    for (size_t i = 0; i < 4; i++) out[at + i] = static_cast<uint8_t>(v >> (8 * i));
}

// A copy of a string in lower case.
std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

// The source a pack file belongs to: its file name in lower case, up to the
// first dot or underscore.
std::string source_of(const std::string& file_name) {
    const std::string n = lower(file_name);
    return n.substr(0, n.find_first_of("._"));
}

// Parsed 28-byte NMCP header together with its multi-part file source.
struct PackHeader {
    comm_packs::PackSource src;
    uint8_t raw_hdr[28]{};
    uint32_t ver = 0;
    uint32_t nd = 0;
    uint32_t nl = 0;
    uint32_t io = 0;
    uint32_t il = 0;
    uint32_t to = 0;
};

// Discovers all parts of a pack ("<name>.pak", "<name>.pak.1", ...) and reads only
// its 28-byte header to verify the "NMCP" signature and version (2..4).
bool probe_pack(const fs::path& first, PackHeader& out) {
    out.src.close();
    out.src.part_paths.clear();
    out.src.part_sizes.clear();
    out.src.part_offsets.clear();
    out.src.part_files.clear();
    out.src.total_size = 0;

    for (int k = 0;; k++) {
        fs::path p = first;
        if (k) p += "." + std::to_string(k);
        std::error_code ec;
        if (!fs::is_regular_file(p, ec)) break;
        const auto size = fs::file_size(p, ec);
        if (ec) break;
        out.src.part_paths.push_back(std::move(p));
        out.src.part_sizes.push_back(static_cast<uint64_t>(size));
        out.src.part_offsets.push_back(out.src.total_size);
        out.src.part_files.push_back(nullptr);
        out.src.total_size += static_cast<uint64_t>(size);
    }
    if (out.src.total_size < 28) return false;
    if (!out.src.read_range(0, 28, out.raw_hdr)) return false;
    if (std::memcmp(out.raw_hdr, "NMCP", 4) != 0) return false;
    const uint32_t ver = le32(out.raw_hdr + 4);
    if (ver < 2 || ver > 4) return false;

    out.ver = ver;
    out.nd = le32(out.raw_hdr + 8);
    out.nl = le32(out.raw_hdr + 12);
    out.io = le32(out.raw_hdr + 16);
    out.il = le32(out.raw_hdr + 20);
    out.to = le32(out.raw_hdr + 24);
    return true;
}

// Indexes a single pack: reads only its index and clip table, records on-disk byte spans
// in `store`, and writes a compact header+index+table image for comm::Director::load().
void build_single(PackHeader& p, comm_packs::PackStore& store, std::vector<uint8_t>& director_pak) {
    if (static_cast<uint64_t>(p.io) + p.il > p.src.total_size ||
        static_cast<uint64_t>(p.to) + 8ull * p.nd > p.src.total_size) {
        // Return the 28-byte header so Director::load() reports a bad pack as before.
        director_pak.assign(p.raw_hdr, p.raw_hdr + 28);
        return;
    }
    std::vector<uint8_t> index_bytes(p.il);
    std::vector<uint8_t> table_bytes(static_cast<size_t>(p.nd) * 8u);
    if ((p.il > 0 && !p.src.read_range(p.io, p.il, index_bytes.data())) ||
        (!table_bytes.empty() && !p.src.read_range(p.to, table_bytes.size(), table_bytes.data()))) {
        director_pak.assign(p.raw_hdr, p.raw_hdr + 28);
        return;
    }

    uint64_t toff64 = 28ull + p.il;
    toff64 += (4ull - toff64 % 4ull) % 4ull;
    if (toff64 > 0xFFFFFFFFull) {
        director_pak.assign(p.raw_hdr, p.raw_hdr + 28);
        return;
    }
    const uint32_t toff = static_cast<uint32_t>(toff64);

    const uint64_t total_size = p.src.total_size;
    store.sources.push_back(std::move(p.src));
    store.clips.reserve(p.nd);
    for (uint32_t i = 0; i < p.nd; i++) {
        uint32_t off = le32(table_bytes.data() + static_cast<size_t>(i) * 8u);
        uint32_t len = le32(table_bytes.data() + static_cast<size_t>(i) * 8u + 4u);
        if (static_cast<uint64_t>(off) + len > total_size) { off = 0; len = 0; }
        store.clips.push_back({ 0u, static_cast<uint64_t>(off), len });
    }

    director_pak.assign(static_cast<size_t>(toff) + static_cast<size_t>(p.nd) * 8u, 0);
    std::memcpy(director_pak.data(), "NMCP", 4);
    put32(director_pak, 4, p.ver);
    put32(director_pak, 8, p.nd);
    put32(director_pak, 12, p.nl);
    put32(director_pak, 16, 28u);
    put32(director_pak, 20, p.il);
    put32(director_pak, 24, toff);
    if (p.il > 0) std::memcpy(director_pak.data() + 28, index_bytes.data(), p.il);
    for (uint32_t i = 0; i < p.nd; i++) {
        // Director::load() checks (off + len <= size) and (len != 0) to validate clip entries.
        put32(director_pak, static_cast<size_t>(toff) + static_cast<size_t>(i) * 8u, 0u);
        put32(director_pak, static_cast<size_t>(toff) + static_cast<size_t>(i) * 8u + 4u,
              store.clips[i].byte_len ? 1u : 0u);
    }
}

// Merges several packs' indexes and clip tables without reading audio payloads (each pack's
// rows renumbered past the clips before it; the first pack's moves table). Only packs of the
// same version merge; otherwise the first alone.
void build_merged(std::vector<PackHeader>& packs, comm_packs::PackStore& store, std::vector<uint8_t>& director_pak) {
    const uint32_t ver = packs[0].ver;
    std::string rows, moves;
    for (PackHeader& p : packs) {
        if (p.ver != ver) continue;
        if (static_cast<uint64_t>(p.io) + p.il > p.src.total_size ||
            static_cast<uint64_t>(p.to) + 8ull * p.nd > p.src.total_size) {
            continue;
        }
        std::string idx(p.il, '\0');
        std::vector<uint8_t> table_bytes(static_cast<size_t>(p.nd) * 8u);
        if ((p.il > 0 && !p.src.read_range(p.io, p.il, reinterpret_cast<uint8_t*>(idx.data()))) ||
            (!table_bytes.empty() && !p.src.read_range(p.to, table_bytes.size(), table_bytes.data()))) {
            continue;
        }
        const uint64_t total_size = p.src.total_size;
        const uint32_t source_idx = static_cast<uint32_t>(store.sources.size());
        store.sources.push_back(std::move(p.src));

        const size_t mv = idx.find("#moves\n");
        const std::string part = idx.substr(0, mv == std::string::npos ? idx.size() : mv);
        if (moves.empty() && mv != std::string::npos) moves = idx.substr(mv + 7);
        const size_t base = store.clips.size();
        rows.reserve(rows.size() + part.size());
        size_t pos = 0;
        while (pos < part.size()) {
            size_t e = part.find('\n', pos);
            if (e == std::string::npos) e = part.size();
            const std::string line = part.substr(pos, e - pos);
            pos = e + 1;
            const size_t t = line.find('\t');
            if (t == std::string::npos || line.empty() || line[0] == '#') continue;
            rows += std::to_string(base + static_cast<size_t>(std::atoi(line.substr(0, t).c_str()))) + line.substr(t) + "\n";
        }
        store.clips.reserve(store.clips.size() + p.nd);
        for (uint32_t i = 0; i < p.nd; i++) {
            uint32_t off = le32(table_bytes.data() + static_cast<size_t>(i) * 8u);
            uint32_t len = le32(table_bytes.data() + static_cast<size_t>(i) * 8u + 4u);
            if (static_cast<uint64_t>(off) + len > total_size) { off = 0; len = 0; }
            store.clips.push_back({ source_idx, static_cast<uint64_t>(off), len });
        }
    }

    // (the pack layout of tools\commentary\compak_build.py / packbuild\comm_pack.cpp)
    const std::string index = rows + "#moves\n" + moves;
    uint32_t nrows = 0;
    for (char ch : rows) nrows += ch == '\n';
    uint64_t toff64 = 28ull + index.size();
    toff64 += (4ull - toff64 % 4ull) % 4ull;
    if (toff64 > 0xFFFFFFFFull || index.size() > 0xFFFFFFFFull || store.clips.size() > 0xFFFFFFFFull) {
        store.clear();
        director_pak.clear();
        return;
    }
    const uint32_t toff = static_cast<uint32_t>(toff64);
    director_pak.assign(static_cast<size_t>(toff) + store.clips.size() * 8u, 0);
    std::memcpy(director_pak.data(), "NMCP", 4);
    put32(director_pak, 4, ver);
    put32(director_pak, 8, static_cast<uint32_t>(store.clips.size()));
    put32(director_pak, 12, nrows);
    put32(director_pak, 16, 28u);
    put32(director_pak, 20, static_cast<uint32_t>(index.size()));
    put32(director_pak, 24, toff);
    std::memcpy(director_pak.data() + 28, index.data(), index.size());
    for (size_t i = 0; i < store.clips.size(); i++) {
        put32(director_pak, static_cast<size_t>(toff) + i * 8u, 0u);
        put32(director_pak, static_cast<size_t>(toff) + i * 8u + 4u, store.clips[i].byte_len ? 1u : 0u);
    }
}

}  // namespace

namespace comm_packs {

PackSource::~PackSource() {
    close();
}

PackSource::PackSource(PackSource&& other) noexcept
    : part_paths(std::move(other.part_paths)),
      part_sizes(std::move(other.part_sizes)),
      part_offsets(std::move(other.part_offsets)),
      total_size(other.total_size),
      part_files(std::move(other.part_files)) {
    other.total_size = 0;
    other.part_files.clear();
}

PackSource& PackSource::operator=(PackSource&& other) noexcept {
    if (this != &other) {
        close();
        part_paths = std::move(other.part_paths);
        part_sizes = std::move(other.part_sizes);
        part_offsets = std::move(other.part_offsets);
        total_size = other.total_size;
        part_files = std::move(other.part_files);
        other.total_size = 0;
        other.part_files.clear();
    }
    return *this;
}

void PackSource::close() {
    for (std::FILE*& f : part_files) {
        if (f) {
            std::fclose(f);
            f = nullptr;
        }
    }
}

bool PackSource::read_range(uint64_t offset, size_t len, uint8_t* dst) {
    if (len == 0) return true;
    if (offset > total_size || len > total_size - offset) return false;
    size_t part = 0;
    while (part + 1 < part_paths.size() && part_offsets[part] + part_sizes[part] <= offset) {
        part++;
    }
    uint64_t cur = offset;
    size_t rem = len;
    uint8_t* out = dst;
    while (rem > 0) {
        if (part >= part_paths.size()) return false;
        const uint64_t pstart = part_offsets[part];
        const uint64_t psize = part_sizes[part];
        if (cur < pstart || cur >= pstart + psize) {
            part++;
            continue;
        }
        const uint64_t local_off = cur - pstart;
        const size_t chunk = static_cast<size_t>(std::min<uint64_t>(rem, psize - local_off));
        std::FILE* f = part_files[part];
        if (!f) {
            f = open_part_readonly(part_paths[part]);
            if (!f) return false;
            part_files[part] = f;
        }
        if (!seek_part(f, local_off)) return false;
        if (std::fread(out, 1, chunk, f) != chunk) return false;
        cur += chunk;
        out += chunk;
        rem -= chunk;
        part++;
    }
    return true;
}

void PackStore::close_all() {
    for (PackSource& s : sources) s.close();
}

void PackStore::clear() {
    close_all();
    sources.clear();
    clips.clear();
}

bool PackStore::read_clip(int clip_idx, std::vector<uint8_t>& out) {
    if (clip_idx < 0 || static_cast<size_t>(clip_idx) >= clips.size()) return false;
    const ClipSpan& span = clips[static_cast<size_t>(clip_idx)];
    if (span.byte_len == 0 || span.byte_len > 0x7FFFFFFFu || span.source_idx >= sources.size()) return false;
    out.resize(span.byte_len);
    if (!sources[span.source_idx].read_range(span.byte_offset, span.byte_len, out.data())) {
        out.clear();
        return false;
    }
    return true;
}

}  // namespace comm_packs

// the packs the game itself built (content\firstrun.json "commentary": { <source>: { "pack": "<file name>" } })
std::vector<std::string> arcade_commentary_built_packs() {
    std::vector<std::string> out;
    std::ifstream in(arcade::program_folder() / "content" / "firstrun.json", std::ios::binary);
    if (!in) return out;
    try {
        const nlohmann::json rec = nlohmann::json::parse(in);
        if (rec.is_object() && rec.contains("commentary") && rec["commentary"].is_object())
            for (const auto& item : rec["commentary"].items())
                if (item.value().is_object() && item.value().contains("pack")) out.push_back(lower(item.value().value("pack", std::string())));
    } catch (const nlohmann::json::exception&) {
    }
    return out;
}

// Discovers and indexes the commentary packs to load, and reports what was chosen in `log`.
bool arcade_commentary_find_packs(comm_packs::PackStore& store,
                                  std::vector<uint8_t>& director_pak,
                                  std::vector<std::string>& log) {
    store.clear();
    director_pak.clear();
    struct Cand { fs::path path; std::string name, source; int rank; };   // rank: 0 player's in commentary\, 1 old place, 2 built
    std::vector<Cand> cands;
    const std::vector<std::string> built = arcade_commentary_built_packs();
    const fs::path top = arcade::program_folder(), dir = top / "commentary";
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        if (!e.is_regular_file(ec) || lower(e.path().extension().string()) != ".pak") continue;
        const std::string name = e.path().filename().string();
        const bool ours = std::find(built.begin(), built.end(), lower(name)) != built.end();
        cands.push_back({ e.path(), "commentary\\" + name, source_of(name), ours ? 2 : 0 });
    }
    if (fs::is_regular_file(top / "commentary.pak", ec)) cands.push_back({ top / "commentary.pak", "commentary.pak", "wwe13", 1 });
    std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) {
        return a.source != b.source ? a.source < b.source : a.rank != b.rank ? a.rank < b.rank : lower(a.name) < lower(b.name);
    });
    std::vector<PackHeader> packs;
    std::string last_source = "\x01";
    for (const Cand& c : cands) {
        if (c.source == last_source) { log.push_back(c.name + ": not loaded (" + c.source + "'s lines come from the pack above)"); continue; }
        PackHeader ph;
        if (!probe_pack(c.path, ph)) { log.push_back(c.name + ": not a commentary pack, left out"); continue; }
        last_source = c.source;
        log.push_back(c.name + ": loaded (source " + c.source + (c.rank == 2 ? ", built by the game from the disc" : "") + ")");
        packs.push_back(std::move(ph));
    }
    if (packs.empty()) return false;
    if (packs.size() == 1) build_single(packs[0], store, director_pak);
    else build_merged(packs, store, director_pak);
    return !director_pak.empty();
}
