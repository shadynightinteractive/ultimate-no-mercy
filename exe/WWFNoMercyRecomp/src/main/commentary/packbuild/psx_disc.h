// Clean-room PS1 ISO9660 + EA BIGF reader for WCW Mayhem (PS1) commentary extraction.
// Supports raw 2352-byte Mode-2/Mode-1 .bin images, cooked 2048-byte .iso images,
// or an extracted disc folder containing ZZSPEECH.BIG.
#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace comm_build {

class PsxBigfSource {
public:
    struct Entry {
        uint32_t offset = 0;
        uint32_t size = 0;
    };

    // Opens a PS1 .bin/.iso image (or extracted disc folder) containing `bigf_name`
    // (e.g. "ZZSPEECH.BIG") with a valid EA "BIGF" archive header.
    // Returns nullptr (with `why`) if the path is not that disc.
    static std::unique_ptr<PsxBigfSource> open(const std::filesystem::path& source,
                                               const std::string& bigf_name,
                                               std::string& why);

    ~PsxBigfSource() = default;

    size_t entry_count() const { return entries_.size(); }
    const std::string& volume_id() const { return volume_id_; }
    const std::string& format_desc() const { return format_desc_; }

    // Thread-safe read of one BIGF entry by index.
    bool read_entry(uint32_t entry_idx, std::vector<uint8_t>& out, std::string& why) const;

private:
    enum class Mode { RawBin2352Mode2, RawBin2352Mode1, Iso2048, DirectFile };

    bool read_bigf_bytes(uint64_t off, uint8_t* dst, size_t n, std::string& why) const;

    std::filesystem::path file_path_;
    Mode mode_ = Mode::Iso2048;
    uint32_t bigf_lba_ = 0;
    uint64_t bigf_size_ = 0;
    std::string volume_id_;
    std::string format_desc_;
    std::vector<Entry> entries_;
};

}  // namespace comm_build
