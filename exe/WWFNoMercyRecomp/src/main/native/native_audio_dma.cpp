// native_audio_dma.cpp -- native audio DMA callback override migrated from mod/src/media.c:
//   themes_audio_dma (func_8002B0C0): libultra audio DMA callback returning physical RDRAM address
//   of sample data from cartridge ROM (via func_8002B12C), content.bin theme pack (PACK_CONTENT),
//   per-wrestler folder theme packs, or the silent song stream (SILENT_ROM).
//
// Calls directly into arcade_packs.cpp (arcade_packs_address) and game's func_8002B12C, eliminating
// thousands of MIPS trampoline round-trips per second on the audio thread.
// Registered in tools/lift/native_overrides.json ("tier": "native").
#include <atomic>
#include <cstdint>
#include "librecomp/helpers.hpp"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"

// Direct C++ pack address accessor in src/main/arcade_packs.cpp.
uint32_t arcade_packs_address(uint8_t* rdram, int32_t which);

namespace {

constexpr int PACK_CONTENT     = 0;
constexpr u32 RDRAM_MIN        = nm::consts::Memory::kRdramMin;
constexpr u32 RDRAM_MAX        = nm::consts::Memory::kReadableEnd;  // 512 MB extended KSEG0 (arcade.h GAME_RAM_TOP)

// AudioDmaRecordView offset checks: in the game's DMA buffer list, offset 0x00 (next_s) holds the
// back-link and offset 0x04 (prev_s) holds the forward-link.
static_assert(nm::field::AudioDmaRecord::next_s == 0x00, "AudioDmaRecord offset 0x00 is back-link");
static_assert(nm::field::AudioDmaRecord::prev_s == 0x04, "AudioDmaRecord offset 0x04 is forward-link");
static_assert(nm::field::AudioDmaRecord::frames_left == 0x08, "AudioDmaRecord frames_left offset");
static_assert(nm::field::AudioDmaRecord::rom_start == 0x0C, "AudioDmaRecord rom_start offset");
static_assert(nm::field::AudioDmaRecord::buffer == 0x10, "AudioDmaRecord buffer offset");

// Virtual ROM address ranges for added themes
constexpr u32 THEME_ROM        = 0x04000000u;
constexpr u32 SILENT_ROM       = 0x0F000000u;
constexpr u32 FOLDER_THEME_ROM = 0x10000000u;

// FolderTheme struct offsets (mod/src/media.c: u32 id, u32 pack, u8 wave[0xD0], ...)
constexpr u32 FT_PACK_OFF      = 0x04u;
constexpr u32 FT_WAVE_LEN_OFF  = 0x0Cu;  // wave[4..7] big-endian u32 sample length

// Addresses and sizes published by the mod side (via recomp_arcade_audio_dma_share) so the
// native callback can find the theme tables without calling back into MIPS code.
struct AudioShare {
    u32 folder_themes_on_addr;
    u32 silent_on_addr;
    u32 folder_themes_addr;
    u32 folder_theme_stride;
    u32 content_themes_size;
    u32 dbg_last_off_addr;
    u32 dbg_reads_addr;
};

AudioShare g_share{};
std::atomic<bool> g_shared{false};

// True when the address lies inside the game's (extended) RDRAM window.
inline bool is_game_ptr(u32 a) { return a >= RDRAM_MIN && a < RDRAM_MAX; }
// Converts a KSEG0/KSEG1 virtual address to its physical address; other values pass through.
inline u32 phys(u32 a) {
    return (a >= nm::consts::Memory::kRdramBase && a < 0xC0000000u)
        ? (a & nm::consts::Memory::kPhysicalMask)
        : a;
}

// Export handler: copies the seven shared words (theme-enable flags, folder theme table,
// stride, content pack size, debug counters) out of the mod's pointer block into g_share.
// Ignores the call if the pointer block is not a valid game address.
void audio_dma_bind_impl(const u32* words) {
    g_share.folder_themes_on_addr = words[0];
    g_share.silent_on_addr        = words[1];
    g_share.folder_themes_addr    = words[2];
    g_share.folder_theme_stride   = words[3];
    g_share.content_themes_size   = words[4];
    g_share.dbg_last_off_addr     = words[5];
    g_share.dbg_reads_addr        = words[6];
    g_shared.store(true, std::memory_order_release);
}

// Core of the audio DMA callback. Returns the physical address of `len` bytes of sample data
// at virtual ROM address `addr`. Plain cartridge addresses go through the game's own DMA cache;
// added-theme ranges are served from pack data (or zeros for the silent stream) through a
// buffer taken from the game's DMA free list and linked into the sorted used list.
u32 themes_audio_dma_impl(u32 addr, s32 len) {
    // Snapshot the shared configuration and classify the address range.
    const bool shared = g_shared.load(std::memory_order_acquire);
    const s32 folder_themes_on = (shared && is_game_ptr(g_share.folder_themes_on_addr))
        ? static_cast<s32>(nm::ref<s32>(g_share.folder_themes_on_addr)) : 0;
    const s32 silent_on = (shared && is_game_ptr(g_share.silent_on_addr))
        ? static_cast<s32>(nm::ref<s32>(g_share.silent_on_addr)) : 0;
    const u32 themes_size = shared ? g_share.content_themes_size : 0u;

    const int folder_theme = (folder_themes_on > 0 &&
                              addr >= FOLDER_THEME_ROM &&
                              addr < FOLDER_THEME_ROM + (static_cast<u32>(folder_themes_on) << 24))
        ? static_cast<int>((addr - FOLDER_THEME_ROM) >> 24)
        : -1;
    const bool silent = (silent_on != 0) && addr >= SILENT_ROM && addr < SILENT_ROM + 0x01000000u;
    const bool content_theme = shared && themes_size != 0u &&
                               addr >= THEME_ROM && addr < THEME_ROM + themes_size + 0x1000u;

    // Ordinary cartridge sample: let the game's cache find the buffer and rebase into it.
    if (folder_theme < 0 && !silent && !content_theme) {
        const u32 b = native::gam_audio_dma_cache_get(addr, len).a;
        if (!b) return phys(addr);
        if ((addr & 0xFF000000u) == 0xFF000000u) {
            addr = (addr & nm::consts::Memory::kAudioAddressMask) + 0x140000u;
        }
        const nm::view::AudioDmaRecordView rec(b);
        return phys(static_cast<u32>(static_cast<s32>(rec.buffer())) + addr -
                    static_cast<u32>(static_cast<s32>(rec.rom_start())));
    }

    // Added-theme path. Bail out if audio DMA reads are currently disabled.
    if ((static_cast<u32>(nm::ref<u32>(nm::addr::aud_dma_off)) & 1u) != 0u) return 0u;

    // Reuse a used buffer that already covers the requested span (list is sorted by address).
    const u32 dlen = static_cast<u32>(static_cast<s32>(nm::audio_dma_length()));
    const u32 end = addr + static_cast<u32>(len);
    u32 prev = 0u;
    u32 b = static_cast<u32>(static_cast<s32>(nm::audio_dma_used()));
    for (; b != 0u; b = static_cast<u32>(static_cast<s32>(nm::view::AudioDmaRecordView(b).prev_s()))) {
        const nm::view::AudioDmaRecordView rec(b);
        const u32 start = static_cast<u32>(static_cast<s32>(rec.rom_start()));
        if (addr < start) break;
        if (start + dlen >= end) {
            rec.frames_left() = 2;
            return phys(static_cast<u32>(static_cast<s32>(rec.buffer())) + addr - start);
        }
        prev = b;
    }

    // Otherwise claim a free buffer; if none is left, fall back to the first used buffer.
    b = static_cast<u32>(static_cast<s32>(nm::audio_dma_free()));
    if (!b) {
        b = static_cast<u32>(static_cast<s32>(nm::audio_dma_used()));
        return b ? phys(static_cast<u32>(static_cast<s32>(nm::view::AudioDmaRecordView(b).buffer()))) : 0u;
    }
    const nm::view::AudioDmaRecordView rec(b);
    nm::audio_dma_free() = static_cast<s32>(rec.prev_s());
    // Link the new buffer after `prev`, or at the head of the used list.
    if (prev != 0u) {
        const nm::view::AudioDmaRecordView prev_rec(prev);
        const u32 nx = static_cast<u32>(static_cast<s32>(prev_rec.prev_s()));
        rec.prev_s() = static_cast<s32>(nx);
        if (nx != 0u) nm::view::AudioDmaRecordView(nx).next_s() = static_cast<s32>(b);
        rec.next_s() = static_cast<s32>(prev);
        prev_rec.prev_s() = static_cast<s32>(b);
    } else {
        const u32 first = static_cast<u32>(static_cast<s32>(nm::audio_dma_used()));
        rec.next_s() = 0;
        rec.prev_s() = static_cast<s32>(first);
        if (first != 0u) nm::view::AudioDmaRecordView(first).next_s() = static_cast<s32>(b);
        nm::audio_dma_used() = static_cast<s32>(b);
    }

    // Work out the offset inside the theme pack and how many real bytes are available.
    const u32 start = addr & ~1u;
    const u32 off = start - (folder_theme >= 0
        ? FOLDER_THEME_ROM + (static_cast<u32>(folder_theme) << 24)
        : THEME_ROM);
    rec.rom_start() = static_cast<s32>(start);
    rec.frames_left() = 2;
    const u32 buf = static_cast<u32>(static_cast<s32>(rec.buffer()));

    u32 size = themes_size;
    u32 ft_entry = 0u;
    if (folder_theme >= 0) {
        ft_entry = g_share.folder_themes_addr + static_cast<u32>(folder_theme) * g_share.folder_theme_stride;
        size = nm::ref<u32>(ft_entry + FT_WAVE_LEN_OFF);
    }

    const u32 have = off < size ? size - off : 0u;
    u32 n = dlen < have ? dlen : have;
    if (silent) n = 0u;

    // Copy sample bytes from the pack, zero-fill the remainder, and bump the debug counters.
    const P<u8> buf_bytes = nm::ptr<u8>(buf);
    if (n != 0u) {
        const int32_t pack_idx = (folder_theme >= 0)
            ? static_cast<int32_t>(static_cast<s32>(nm::ref<s32>(ft_entry + FT_PACK_OFF)))
            : PACK_CONTENT;
        const P<u8> src_bytes = nm::ptr<u8>(arcade_packs_address(lift_rdram, pack_idx) + off);
        for (u32 i = 0; i < n; i++) {
            buf_bytes[static_cast<s32>(i)] = src_bytes[static_cast<s32>(i)];
        }
    }
    if (is_game_ptr(g_share.dbg_last_off_addr)) {
        nm::ref<u32>(g_share.dbg_last_off_addr) = off;
    }
    for (u32 i = n; i < dlen; i++) {
        buf_bytes[static_cast<s32>(i)] = 0u;
    }
    if (is_game_ptr(g_share.dbg_reads_addr)) {
        nm::ref<u32>(g_share.dbg_reads_addr) += 1u;
    }
    return phys(buf + addr - start);
}

}  // namespace

// Registers the share export so the mod can hand over its theme table addresses at startup.
void arcade_audio_dma_register_exports() {}

namespace native {

void bind_audio_dma_share(const unsigned int* ptrs) {
    audio_dma_bind_impl(ptrs);
}

// func_8002B0C0 (themes_audio_dma)
// Native entry for the libultra audio DMA callback: arg0 is the sample address, arg1 the
// length; returns the physical RDRAM address of the buffered data.
s32 themes_audio_dma(s32 arg0, s32 arg1) {
    return static_cast<s32>(themes_audio_dma_impl(static_cast<u32>(arg0), arg1));
}

}  // namespace native
