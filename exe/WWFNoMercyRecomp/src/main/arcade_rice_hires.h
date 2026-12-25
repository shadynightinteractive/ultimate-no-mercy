// Scoped per-wrestler and per-arena Rice/GlideN64 & Jabo Direct3D8 1.7 hi-res texture replacement.
//
// Unlike global Project64 texture packs (where two modded wrestlers sharing a stock No Mercy part
// overwrite each other), every imported wrestler folder (`wrestlers/<pack>/<wrestler>/hires/`) and
// every imported arena folder (`arenas/<pack>_<arena>/hires/`) gets its own isolated Rice CRC and
// Jabo 1.7 MD5 tables. Matching is strictly scoped to the active wrestler's roster_id or the active
// folder arena index, costing zero work for stock/AKI/WWE '13 wrestlers and arenas without `hires/`.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace arcade_rice {

// 128-bit MD5 digest used by Jabo's Direct3D8 1.7 texture packs (`<32HEX>.png`).
// Stored in standard big-endian hex word order so hi/lo formatting matches MD5 hex strings directly.
struct JaboMd5 {
    uint64_t hi = 0;
    uint64_t lo = 0;
    bool operator==(const JaboMd5& o) const { return hi == o.hi && lo == o.lo; }
    bool empty() const { return hi == 0 && lo == 0; }
};

// RFC 1321 MD5 over raw bytes (used for Jabo Direct3D8 1.7 D3DFMT_A1R5G5B5 / A4R4G4B4 / A8R8G8B8 surfaces).
JaboMd5 calc_jabo_md5(const void* data, size_t len);

// Exact Rice Video / Mupen64Plus-video-rice CalculateRDRAMCRC over big-endian N64 texture bytes
// (read via big-endian byte getter `read_u8(offset)` so alignment and lift_rdram XOR^3 are exact).
template <class ReadU8>
inline uint32_t calc_tex_crc(ReadU8&& read_u8, uint32_t width, uint32_t height, uint32_t siz, uint32_t pitch_bytes) {
    if (width == 0 || height == 0 || pitch_bytes == 0) return 0u;
    const uint32_t bpl = ((width << siz) + 1u) / 2u;
    const uint32_t bpl4 = bpl & ~3u;
    if (bpl4 < 4u) return 0u;
    uint32_t crc = 0u;
    int y = static_cast<int>(height) - 1;
    uint32_t row_off = 0u;
    while (y >= 0) {
        uint32_t esi = 0u;
        int x = static_cast<int>(bpl4) - 4;
        while (x >= 0) {
            const uint32_t o = row_off + static_cast<uint32_t>(x);
            esi = (static_cast<uint32_t>(read_u8(o + 0u)) << 24)
                | (static_cast<uint32_t>(read_u8(o + 1u)) << 16)
                | (static_cast<uint32_t>(read_u8(o + 2u)) << 8)
                |  static_cast<uint32_t>(read_u8(o + 3u));
            esi ^= static_cast<uint32_t>(x);
            crc = ((crc << 4) | (crc >> 28)) + esi;
            x -= 4;
        }
        esi ^= static_cast<uint32_t>(y);
        crc += esi;
        row_off += pitch_bytes;
        y--;
    }
    return crc;
}

// Exact Rice Video / Glide64 palette CRC over `entry_count` 16-bit RGBA5551 TLUT entries.
// Project64's RiceVideo executes `mov esi, [eax + ebx]` on 32-bit byte-swapped N64 RDRAM
// (`rdram[o] = be[o ^ 3]`) starting at `ebx = bpl - 4` stepping down by 4.
// For 4-byte-aligned `bpl` (odd max_ci or full 16/256), this equals big-endian u32.
// For `bpl % 4 == 2` (even max_ci), this reproduces the exact unaligned x86 dword read
// across two 32-bit byte-swapped words, matching 100% of Rice/Glide64 palette CRCs bit-for-bit.
inline uint32_t calc_pal_crc(const uint16_t* pal_mem, uint32_t pal_at, uint32_t entry_count) {
    if (!pal_mem || entry_count < 2u) return 0u;
    const uint32_t bpl = entry_count * 2u;
    if (bpl < 4u) return 0u;
    auto rdram_byte = [&](uint32_t o) -> uint8_t {
        const uint32_t be_o = o ^ 3u;
        const uint16_t e = pal_mem[(pal_at + (be_o >> 1)) & 255u];
        return (be_o & 1u) ? static_cast<uint8_t>(e & 0xFFu) : static_cast<uint8_t>(e >> 8);
    };
    uint32_t crc = 0u;
    uint32_t esi = 0u;
    for (int x = static_cast<int>(bpl) - 4; x >= 0; x -= 4) {
        const uint32_t o = static_cast<uint32_t>(x);
        esi =  static_cast<uint32_t>(rdram_byte(o + 0u))
            | (static_cast<uint32_t>(rdram_byte(o + 1u)) << 8)
            | (static_cast<uint32_t>(rdram_byte(o + 2u)) << 16)
            | (static_cast<uint32_t>(rdram_byte(o + 3u)) << 24);
        esi ^= o;
        crc = ((crc << 4) | (crc >> 28)) + esi;
    }
    // y = 0 -> esi ^= 0
    crc += esi;
    return crc;
}

// Fast O(1) checks so stock/AKI/WWE '13 wrestlers and arenas pay zero Rice CRC / Jabo MD5 cost.
bool wrestler_has_hires(int roster_id);
bool arena_has_hires(int arena_idx);
bool wrestler_has_jabo(int roster_id);
bool arena_has_jabo(int arena_idx);

// Looks up and decodes a scoped Rice hi-res PNG into w, h, rgba (RGBA8). Returns true on hit.
// When `costume` is 0..3, optional per-costume subfolders (`hires/c0..c3/`, `costume1..4/`,
// `attire1..4/`) take precedence over the wrestler's shared `hires/` folder.
bool wrestler_apply_hires(int roster_id, int costume, uint32_t tex_crc, uint32_t fmt, uint32_t siz,
                          uint32_t pal_crc, uint32_t pal_crc_full,
                          uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba);

bool arena_apply_hires(int arena_idx, uint32_t tex_crc, uint32_t fmt, uint32_t siz,
                       uint32_t pal_crc, uint32_t pal_crc_full,
                       uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba);

// Looks up and decodes a scoped Jabo Direct3D8 1.7 MD5 PNG into w, h, rgba (RGBA8). Returns true on hit.
bool wrestler_apply_jabo(int roster_id, int costume, const JaboMd5& md5,
                         uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba);

bool arena_apply_jabo(int arena_idx, const JaboMd5& md5,
                      uint32_t& w, uint32_t& h, std::vector<uint8_t>& rgba);

// Pre-scans wrestler and arena hires/ folders (safe to run on a background worker thread).
void warmup_index();

// Pre-decodes & alpha-bleeds the scoped hi-res PNGs for `roster_id` (costume 0..3, or -1 for
// shared/default) into the bounded decoded-RGBA LRU cache. Calls `should_stop(user)` between
// files so stale page-flip jobs cancel immediately.
void prefetch_wrestler(int roster_id, int costume, bool (*should_stop)(void*), void* user);

// Invalidates cached directory scans (call if new mod folders are imported at runtime).
void reload();

// Re-indexes arena hires/ folders (call after startup arena builders finish).
void reload_arenas();

}  // namespace arcade_rice
