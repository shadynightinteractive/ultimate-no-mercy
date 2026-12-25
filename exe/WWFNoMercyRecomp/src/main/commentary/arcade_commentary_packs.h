// On-demand commentary pack store: indexes pack headers and clip tables at startup
// while keeping audio payloads on disk until played.
#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace comm_packs {

// A commentary pack on disk, possibly split across "<name>.pak", "<name>.pak.1", ...
// Open file handles are cached lazily per part for fast on-demand clip reads and
// closed on destruction or close().
struct PackSource {
    std::vector<std::filesystem::path> part_paths;
    std::vector<uint64_t> part_sizes;
    std::vector<uint64_t> part_offsets;   // cumulative byte start of each part
    uint64_t total_size = 0;
    std::vector<std::FILE*> part_files;   // cached open handles, aligned with part_paths

    PackSource() = default;
    ~PackSource();
    PackSource(const PackSource&) = delete;
    PackSource& operator=(const PackSource&) = delete;
    PackSource(PackSource&& other) noexcept;
    PackSource& operator=(PackSource&& other) noexcept;

    void close();

    // Reads [offset, offset + len) across part boundaries into dst.
    // Returns false if out of bounds or a read fails.
    bool read_range(uint64_t offset, size_t len, uint8_t* dst);
};

// Byte span of one Ogg Vorbis clip payload inside a PackSource.
struct ClipSpan {
    uint32_t source_idx = 0;
    uint64_t byte_offset = 0;
    uint32_t byte_len = 0;
};

// Lightweight on-demand pack store holding file metadata, cached handles, and
// per-clip byte spans. Audio payloads remain on disk until played.
struct PackStore {
    std::vector<PackSource> sources;
    std::vector<ClipSpan> clips;

    bool empty() const { return sources.empty() || clips.empty(); }
    void close_all();
    void clear();

    // Reads clip `clip_idx` into `out` (reusing its capacity). Returns false on error.
    bool read_clip(int clip_idx, std::vector<uint8_t>& out);
};

}  // namespace comm_packs

// Returns the lower-case filenames of packs built by the game (recorded in content\firstrun.json).
std::vector<std::string> arcade_commentary_built_packs();

// Discovers and indexes commentary packs (header, index, and clip table only; audio stays on disk).
// Populates `store` with the pack sources and merged clip spans, writes the compact header/index/table
// image for comm::Director::load() into `director_pak`, and appends discovery messages to `log`.
// Returns false if no valid commentary pack was found.
bool arcade_commentary_find_packs(comm_packs::PackStore& store,
                                  std::vector<uint8_t>& director_pak,
                                  std::vector<std::string>& log);
