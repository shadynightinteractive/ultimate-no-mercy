// Clean-room PS1 ISO9660 + EA BIGF reader. See psx_disc.h.
#include "psx_disc.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <fstream>

namespace fs = std::filesystem;

namespace comm_build {

namespace {

uint32_t be32(const uint8_t* p) {
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | (uint32_t)p[3];
}

uint32_t le32(const uint8_t* p) {
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

std::string upper_ascii(std::string s) {
    for (char& c : s) c = (char)std::toupper((unsigned char)c);
    return s;
}

std::string trim_spaces(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\0')) s.pop_back();
    size_t i = 0;
    while (i < s.size() && s[i] == ' ') i++;
    return s.substr(i);
}

bool read_sector(std::ifstream& in, uint32_t lba, uint32_t stride, uint32_t data_off, uint8_t out[2048]) {
    const uint64_t pos = (uint64_t)lba * stride + data_off;
    in.clear();
    in.seekg((std::streamoff)pos, std::ios::beg);
    if (!in) return false;
    in.read(reinterpret_cast<char*>(out), 2048);
    return in.gcount() == 2048;
}

// Walks an ISO9660 directory extent looking for `want_upper` (version suffix ";1" stripped).
bool find_in_iso_dir(std::ifstream& in, uint32_t stride, uint32_t data_off,
                     uint32_t dir_lba, uint32_t dir_size, const std::string& want_upper,
                     uint32_t& out_lba, uint32_t& out_size) {
    if (dir_size == 0 || dir_size > (16u << 20)) return false;
    const uint32_t nsec = (dir_size + 2047u) / 2048u;
    uint8_t sec[2048];
    for (uint32_t s = 0; s < nsec; s++) {
        if (!read_sector(in, dir_lba + s, stride, data_off, sec)) return false;
        size_t p = 0;
        while (p < 2048) {
            const uint8_t rec_len = sec[p];
            if (rec_len == 0) break;
            if (p + rec_len > 2048 || rec_len < 34) break;
            const uint8_t name_len = sec[p + 32];
            if (33u + name_len <= rec_len) {
                std::string name(reinterpret_cast<const char*>(sec + p + 33), name_len);
                const size_t semi = name.find(';');
                if (semi != std::string::npos) name.resize(semi);
                if (upper_ascii(name) == want_upper) {
                    out_lba = le32(sec + p + 2);
                    out_size = le32(sec + p + 10);
                    return true;
                }
            }
            p += rec_len;
        }
    }
    return false;
}

}  // namespace

std::unique_ptr<PsxBigfSource> PsxBigfSource::open(const fs::path& source,
                                                   const std::string& bigf_name,
                                                   std::string& why) {
    std::error_code ec;
    const std::string want = upper_ascii(bigf_name);
    auto out = std::make_unique<PsxBigfSource>();

    if (fs::is_directory(source, ec)) {
        // Look for ZZSPEECH.BIG in the folder (case-insensitive).
        fs::path found;
        for (const auto& e : fs::directory_iterator(source, ec)) {
            if (e.is_regular_file(ec) && upper_ascii(e.path().filename().string()) == want) {
                found = e.path();
                break;
            }
        }
        if (found.empty()) {
            why = "no " + bigf_name + " in folder";
            return nullptr;
        }
        out->file_path_ = found;
        out->mode_ = Mode::DirectFile;
        out->bigf_lba_ = 0;
        out->bigf_size_ = (uint64_t)fs::file_size(found, ec);
        out->format_desc_ = "extracted PS1 folder";
    } else if (fs::is_regular_file(source, ec)) {
        const uint64_t fsz = (uint64_t)fs::file_size(source, ec);
        if (fsz < 17ull * 2048ull) {
            why = "file is too small to be a PS1 disc image";
            return nullptr;
        }
        std::ifstream in(source, std::ios::binary);
        if (!in) {
            why = "cannot open file";
            return nullptr;
        }

        // Detect raw 2352-byte Mode-2/Mode-1 .bin vs cooked 2048-byte .iso by probing ISO9660 PVD at LBA 16.
        uint8_t pvd[2048] = {};
        uint32_t stride = 0, data_off = 0;
        static const uint8_t kSync[12] = {0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00};

        // Try raw 2352-byte sectors first if file is large enough.
        bool matched = false;
        if (fsz >= 17ull * 2352ull) {
            uint8_t hdr16[24] = {};
            in.seekg((std::streamoff)(16ull * 2352ull), std::ios::beg);
            if (in.read(reinterpret_cast<char*>(hdr16), 24) && std::memcmp(hdr16, kSync, 12) == 0) {
                const uint32_t off = (hdr16[15] == 1) ? 16u : 24u;
                if (read_sector(in, 16, 2352, off, pvd) && pvd[0] == 1 && std::memcmp(pvd + 1, "CD001", 5) == 0) {
                    stride = 2352;
                    data_off = off;
                    out->mode_ = (off == 16u) ? Mode::RawBin2352Mode1 : Mode::RawBin2352Mode2;
                    out->format_desc_ = (off == 16u) ? "PS1 BIN (2352 Mode-1)" : "PS1 BIN (2352 Mode-2/XA)";
                    matched = true;
                }
            }
        }
        // Fallback: cooked 2048-byte .iso.
        if (!matched && read_sector(in, 16, 2048, 0, pvd) && pvd[0] == 1 && std::memcmp(pvd + 1, "CD001", 5) == 0) {
            stride = 2048;
            data_off = 0;
            out->mode_ = Mode::Iso2048;
            out->format_desc_ = "PS1 ISO (2048)";
            matched = true;
        }
        if (!matched) {
            why = "not an ISO9660 PS1 disc image";
            return nullptr;
        }

        out->volume_id_ = trim_spaces(std::string(reinterpret_cast<const char*>(pvd + 40), 32));
        // Root directory record is at PVD byte 156 (length 34).
        const uint32_t root_lba = le32(pvd + 156 + 2);
        const uint32_t root_size = le32(pvd + 156 + 10);
        uint32_t file_lba = 0, file_size = 0;
        if (!find_in_iso_dir(in, stride, data_off, root_lba, root_size, want, file_lba, file_size)) {
            why = "ISO9660 disc does not contain " + bigf_name;
            return nullptr;
        }
        out->file_path_ = source;
        out->bigf_lba_ = file_lba;
        out->bigf_size_ = file_size;
    } else {
        why = "path does not exist";
        return nullptr;
    }

    // Read & validate BIGF header and TOC.
    uint8_t bhdr[16] = {};
    if (!out->read_bigf_bytes(0, bhdr, 16, why)) return nullptr;
    if (std::memcmp(bhdr, "BIGF", 4) != 0) {
        why = bigf_name + " does not start with BIGF header";
        return nullptr;
    }
    const uint32_t total_sz = be32(bhdr + 4);
    const uint32_t nfiles = be32(bhdr + 8);
    const uint32_t first_off = be32(bhdr + 12);
    if (nfiles == 0 || nfiles > 100000u || first_off <= 16u || first_off > out->bigf_size_ || total_sz == 0) {
        why = bigf_name + " has an invalid BIGF table";
        return nullptr;
    }
    std::vector<uint8_t> toc(first_off - 16u);
    if (!out->read_bigf_bytes(16, toc.data(), toc.size(), why)) return nullptr;

    out->entries_.reserve(nfiles);
    size_t pos = 0;
    for (uint32_t i = 0; i < nfiles; i++) {
        if (pos + 9 > toc.size()) {
            why = bigf_name + " BIGF table truncated";
            return nullptr;
        }
        Entry e;
        e.offset = be32(toc.data() + pos);
        e.size = be32(toc.data() + pos + 4);
        pos += 8;
        const void* nul = std::memchr(toc.data() + pos, 0, toc.size() - pos);
        if (!nul) {
            why = bigf_name + " BIGF entry missing name terminator";
            return nullptr;
        }
        pos = (size_t)((const uint8_t*)nul - toc.data()) + 1;
        out->entries_.push_back(e);
    }
    return out;
}

bool PsxBigfSource::read_bigf_bytes(uint64_t off, uint8_t* dst, size_t n, std::string& why) const {
    if (n == 0) return true;
    if (off + n > bigf_size_) {
        why = "read past end of ZZSPEECH.BIG";
        return false;
    }
    std::ifstream in(file_path_, std::ios::binary);
    if (!in) {
        why = "cannot reopen PS1 source";
        return false;
    }
    if (mode_ == Mode::DirectFile) {
        in.seekg((std::streamoff)off, std::ios::beg);
        in.read(reinterpret_cast<char*>(dst), (std::streamsize)n);
        if ((size_t)in.gcount() != n) {
            why = "short read from ZZSPEECH.BIG";
            return false;
        }
        return true;
    }
    const uint32_t stride = (mode_ == Mode::Iso2048) ? 2048u : 2352u;
    const uint32_t data_off = (mode_ == Mode::Iso2048) ? 0u : (mode_ == Mode::RawBin2352Mode1 ? 16u : 24u);
    size_t written = 0;
    while (written < n) {
        const uint64_t cur = off + written;
        const uint32_t sec = (uint32_t)(cur / 2048ull);
        const uint32_t in_sec = (uint32_t)(cur % 2048ull);
        const size_t take = std::min<size_t>(n - written, 2048u - in_sec);
        const uint64_t file_pos = (uint64_t)(bigf_lba_ + sec) * stride + data_off + in_sec;
        in.seekg((std::streamoff)file_pos, std::ios::beg);
        in.read(reinterpret_cast<char*>(dst + written), (std::streamsize)take);
        if ((size_t)in.gcount() != take) {
            why = "short sector read from PS1 disc image";
            return false;
        }
        written += take;
    }
    return true;
}

bool PsxBigfSource::read_entry(uint32_t entry_idx, std::vector<uint8_t>& out, std::string& why) const {
    if (entry_idx >= entries_.size()) {
        why = "BIGF entry index out of range";
        return false;
    }
    const Entry& e = entries_[entry_idx];
    out.resize(e.size);
    return read_bigf_bytes(e.offset, out.data(), e.size, why);
}

}  // namespace comm_build
