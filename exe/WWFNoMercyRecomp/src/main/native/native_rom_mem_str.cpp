// native_rom_mem_str.cpp -- Clean native C++ core memory, heap allocator, LZSS decompressor,
// string routines, checksums, and utility helpers (Batch 57: 21 functions).
//
// Everything here operates on emulated console RAM addresses (typed views and nm::ref<T>
// accessors), so the routines behave exactly like the original ROM code:
//   - byte/word copy, fill, and string primitives
//   - the game's best-fit heap (16-byte headers, circular free list)
//   - the LZSS unpacker used for compressed assets
//   - save/controller-pak checksums and a few small table-clearing helpers

#include <cstddef>
#include <cstdint>
#include <cstring>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "nm_globals.h"
#include "nm_views.h"

namespace {

// Size of the heap region wiped on first use, and its length in 16-byte units.
constexpr u32 kHeapInitClearBytes = 0x221800u;
constexpr u32 kHeapInitUnits = 0x31A00u;
// Guard tags stored in the 4th header word: free block, live allocation, and a header
// that was swallowed when two neighbouring free blocks were merged.
constexpr u32 kTagFree = 0xBABEFACEu;
constexpr u32 kTagAlloc = 0xCAFE4ABEu;
constexpr u32 kTagMerged = 0xBABEBACAu;

// Zeroes `length` bytes of emulated RAM starting at `addr`. Writes single bytes until the
// address is word aligned, then whole words, then any trailing bytes.
inline void zero_rdram_range(u32 addr, s32 length) {
    if (length <= 0) return;
    u32 cur = addr;
    u32 rem = static_cast<u32>(length);
    while (rem > 0u && (cur & 3u) != 0u) {
        nm::ref<u8>(cur) = 0u;
        ++cur;
        --rem;
    }
    while (rem >= 4u) {
        nm::ref<u32>(cur) = 0u;
        cur += 4u;
        rem -= 4u;
    }
    while (rem > 0u) {
        nm::ref<u8>(cur) = 0u;
        ++cur;
        --rem;
    }
}

// Copies `len` bytes front-to-back. Uses word copies when source and destination share
// the same alignment, otherwise falls back to a plain byte loop.
inline void copy_rdram_forward(u32 src, u32 dst, u32 len) {
    if ((src & 3u) == (dst & 3u)) {
        while (len > 0u && (src & 3u) != 0u) {
            nm::ref<u8>(dst++) = nm::ref<u8>(src++);
            --len;
        }
        while (len >= 4u) {
            nm::ref<u32>(dst) = nm::ref<u32>(src);
            src += 4u;
            dst += 4u;
            len -= 4u;
        }
    }
    while (len > 0u) {
        nm::ref<u8>(dst++) = nm::ref<u8>(src++);
        --len;
    }
}
// Copies `len` bytes back-to-front (last byte first), so it is safe when the destination
// overlaps the source at a higher address.

inline void copy_rdram_backward(u32 src, u32 dst, u32 len) {
    u32 s = src + len;
    u32 d = dst + len;
    if ((s & 3u) == (d & 3u)) {
        while (len > 0u && (s & 3u) != 0u) {
            --s;
            --d;
            nm::ref<u8>(d) = nm::ref<u8>(s);
            --len;
        }
        while (len >= 4u) {
            s -= 4u;
            d -= 4u;
            nm::ref<u32>(d) = nm::ref<u32>(s);
            len -= 4u;
        }
    }
    while (len > 0u) {
        --s;
        --d;
        nm::ref<u8>(d) = nm::ref<u8>(s);
        --len;
    }
}

// Save-data checksum: each byte is shifted left by (index & 15) and added together with
// its index. Returns the running sum.
inline s32 calc_save_checksum(u32 data_addr, s32 length) {
    s32 sum = 0;
    for (s32 i = 0; i < length; ++i) {
        const u32 b = nm::ref<u8>(data_addr + static_cast<u32>(i));
        sum += static_cast<s32>(b << (i & 0xF)) + i;
    }
    return sum;
}

}  // namespace

namespace native {

// ---- Memory & String Primitives ----

// Overlap-safe memory move of `length` bytes from `source` to `destination` (copies
// backwards when the destination starts inside the source range). Returns `destination`.
s32 mem_copy_memory(s32 source, s32 destination, s32 length) {
    if (length > 0 && source != destination) {
        const u32 src = static_cast<u32>(source);
        const u32 dst = static_cast<u32>(destination);
        const u32 len = static_cast<u32>(length);
        nm::state::on_rdram_pre_access_range(src, len);
        nm::state::on_rdram_pre_access_range(dst, len);
        if (destination >= source && destination < source + length) {
            copy_rdram_backward(src, dst, len);
        } else {
            copy_rdram_forward(src, dst, len);
        }
        nm::state::on_rdram_write_range(dst, len);
    }
    return destination;
}

// Clears `length` bytes at `address` to zero.
void mem_zero_bytes(s32 address, s32 length) {
    if (length > 0) {
        nm::state::on_rdram_pre_access_range(static_cast<u32>(address), static_cast<u32>(length));
    }
    zero_rdram_range(static_cast<u32>(address), length);
    if (length > 0) {
        nm::state::on_rdram_write_range(static_cast<u32>(address), static_cast<u32>(length));
    }
}

// Forward copy of `count` bytes from `source` to `destination`; returns `destination`.
// No overlap handling.
P<u8> mem_copy_bytes(P<u8> destination, P<u8> source, s32 count) {
    if (count > 0) {
        nm::state::on_rdram_pre_access_range(source.a, static_cast<u32>(count));
        nm::state::on_rdram_pre_access_range(destination.a, static_cast<u32>(count));
        copy_rdram_forward(source.a, destination.a, static_cast<u32>(count));
        nm::state::on_rdram_write_range(destination.a, static_cast<u32>(count));
    }
    return destination;
}

// Fills `count` bytes at `destination` with the low byte of `value`.
void mem_fill_bytes(P<s8> destination, s32 value, s32 count) {
    if (count <= 0) return;
    const u8 b = static_cast<u8>(value);
    u32 dst = destination.a;
    nm::state::on_rdram_pre_access_range(dst, static_cast<u32>(count));
    for (s32 i = 0; i < count; ++i) {
        nm::ref<u8>(dst + static_cast<u32>(i)) = b;
    }
    nm::state::on_rdram_write_range(dst, static_cast<u32>(count));
}

// Returns the number of bytes before the terminating NUL of `text`.
s32 str_length(P<s8> text) {
    u32 p = text.a;
    while (static_cast<u8>(nm::ref<u8>(p)) != 0u) {
        ++p;
    }
    return static_cast<s32>(p - text.a);
}

// Copies a NUL-terminated string including its terminator. Returns a pointer to the
// terminator written in the destination (handy for chaining appends).
P<u8> str_copy(P<u8> destination, P<u8> source) {
    u32 dst = destination.a;
    u32 src = source.a;
    for (;;) {
        const u8 ch = nm::ref<u8>(src++);
        nm::ref<u8>(dst) = ch;
        if (ch == 0u) break;
        ++dst;
    }
    return nm::ptr<u8>(dst);
}

// Appends the string at `source` to the end of `destination`. Returns the position where
// the appended text starts (the old terminator).
P<u8> str_append(P<u8> destination, s32 source) {
    u32 end = destination.a;
    while (static_cast<u8>(nm::ref<u8>(end)) != 0u) {
        ++end;
    }
    (void)str_copy(nm::ptr<u8>(end), nm::ptr<u8>(static_cast<u32>(source)));
    return nm::ptr<u8>(end);
}

// ---- Heap Allocators ----

// Allocates `size` bytes from the game heap and returns a pointer just past the 16-byte
// block header (or null when nothing fits). Block header words: next-free link, size in
// 16-byte units, a zero word, and a guard tag.
P<s32> mem_heap_alloc(s32 size) {
    // First call: wipe the heap area and set it up as one big free block linked to itself.
    u32 prev = static_cast<u32>(nm::heap_free_list());
    if (prev == 0u) {
        prev = nm::addr::heap_base;
        zero_rdram_range(nm::addr::heap_base, static_cast<s32>(kHeapInitClearBytes));
        const auto init_blk = nm::view::FreeBlockView(nm::addr::heap_base);
        init_blk.next() = nm::ptr<void>(nm::addr::heap_base);
        init_blk.units() = static_cast<s32>(kHeapInitUnits);
        init_blk.at<u32>(0x08) = 0u;
        init_blk.tag() = static_cast<s32>(kTagFree);
        nm::heap_free_list() = nm::ptr<void>(nm::addr::heap_base);
        nm::heap_blocks_in_use() = 0;
    }

    // Round the request up to 16-byte units plus one unit for the header, then walk the whole
    // circular free list looking for the smallest block that is still big enough.
    const u32 units = (static_cast<u32>(size + 0xF) >> 4) + 1u;
    const u32 head = static_cast<u32>(nm::heap_free_list());
    u32 best = 0u;
    u32 before_best = prev;
    u32 best_units = 0xFFFFFFFFu;
    u32 walk = static_cast<u32>(nm::view::FreeBlockView(prev).next());

    for (;;) {
        const auto walk_blk = nm::view::FreeBlockView(walk);
        const u32 walk_units = static_cast<u32>(static_cast<s32>(walk_blk.units()));
        if (walk_units >= units && walk_units < best_units) {
            best = walk;
            before_best = prev;
            best_units = walk_units;
        }
        if (walk == head) break;
        prev = walk;
        walk = static_cast<u32>(walk_blk.next());
    }

    if (best == 0u) {
        return nm::ptr<s32>(0u);
    }

    // Exact fit: unlink the block. Otherwise carve the allocation off the tail of the free
    // block and leave the shrunken remainder in the list.
    u32 block = best;
    const auto best_blk = nm::view::FreeBlockView(block);
    const auto before_blk = nm::view::FreeBlockView(before_best);
    const u32 free_units = static_cast<u32>(static_cast<s32>(best_blk.units()));
    if (free_units == units) {
        before_blk.next() = best_blk.next();
        best_blk.next() = nm::ptr<void>(0u);
    } else {
        const u32 left = free_units - units;
        best_blk.units() = static_cast<s32>(left);
        block += left * 0x10u;
        const auto carved_blk = nm::view::FreeBlockView(block);
        carved_blk.units() = static_cast<s32>(units);
        carved_blk.next() = before_blk.next();
    }

    // Stamp the header as allocated and bump the in-use counter.
    const auto alloc_blk = nm::view::FreeBlockView(block);
    alloc_blk.at<u32>(0x08) = 0u;
    alloc_blk.tag() = static_cast<s32>(kTagAlloc);
    nm::heap_free_list() = nm::ptr<void>(before_best);
    nm::heap_blocks_in_use() = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::heap_blocks_in_use())) + 1u);
    return nm::ptr<s32>(block + 0x10u);
}

// Returns a heap block to the free list, merging it with adjacent free neighbours.
// Ignores null pointers and blocks whose header is not tagged as a live allocation.
// Returns the remaining in-use block count (0 when the free was rejected).
s32 mem_heap_free(P<void> block) {
    if (block == NULL) return 0;
    const u32 hdr = block.a - 0x10u;
    const auto hdr_blk = nm::view::FreeBlockView(hdr);
    const s32 w8 = hdr_blk.at<s32>(0x08);
    if (w8 != 0) return 0;

    const u32 tag = static_cast<u32>(static_cast<s32>(hdr_blk.tag()));
    if (tag != kTagAlloc) return 0;

    // Find the free block that sits just before this one in address order (the list is
    // circular, so also handle the wrap-around point).
    u32 free_blk = static_cast<u32>(nm::heap_free_list());
    for (;;) {
        const u32 next_free = static_cast<u32>(nm::view::FreeBlockView(free_blk).next());
        if (free_blk < hdr && hdr < next_free) {
            break;
        }
        if (free_blk >= next_free && (free_blk < hdr || hdr < next_free)) {
            break;
        }
        free_blk = next_free;
    }

    // Merge with the following free block if the two are contiguous, else just link to it.
    const auto fb_view = nm::view::FreeBlockView(free_blk);
    const u32 units = static_cast<u32>(static_cast<s32>(hdr_blk.units()));
    const u32 after = static_cast<u32>(fb_view.next());
    if (hdr + units * 0x10u == after) {
        const auto after_blk = nm::view::FreeBlockView(after);
        hdr_blk.units() = static_cast<s32>(units + static_cast<u32>(static_cast<s32>(after_blk.units())));
        hdr_blk.next() = after_blk.next();
        after_blk.next() = nm::ptr<void>(0u);
        after_blk.units() = 0;
        after_blk.at<u32>(0x08) = 0u;
        after_blk.tag() = static_cast<s32>(kTagMerged);
    } else {
        hdr_blk.next() = nm::ptr<void>(after);
    }

    // Merge into the preceding free block if contiguous, else link it to this block.
    const u32 fb_units = static_cast<u32>(static_cast<s32>(fb_view.units()));
    u32 new_tag;
    if (free_blk + fb_units * 0x10u == hdr) {
        fb_view.units() = static_cast<s32>(fb_units + static_cast<u32>(static_cast<s32>(hdr_blk.units())));
        fb_view.next() = hdr_blk.next();
        hdr_blk.next() = nm::ptr<void>(0u);
        hdr_blk.units() = 0;
        new_tag = kTagMerged;
    } else {
        fb_view.next() = nm::ptr<void>(hdr);
        new_tag = kTagFree;
    }

    // Retag the header and update the free-list head and in-use counter.
    hdr_blk.at<u32>(0x08) = 0u;
    hdr_blk.tag() = static_cast<s32>(new_tag);
    nm::heap_free_list() = nm::ptr<void>(free_blk);
    const s32 in_use = static_cast<s32>(nm::heap_blocks_in_use()) - 1;
    nm::heap_blocks_in_use() = in_use;
    return in_use;
}

// Bump allocator for the audio-library style heap record {base, current, length}.
// Reserves count*size bytes rounded up to 16 and returns the old cursor, or 0 if the
// request would run past the end of the heap.
s32 mem_al_heap_alloc(P<void> heap, s32 count, s32 size) {
    const auto hp = nm::view::ALHeapView(heap);
    const u32 base = static_cast<u32>(static_cast<s32>(hp.base()));
    const u32 cur = hp.cur();
    const u32 len = static_cast<u32>(static_cast<s32>(hp.len()));
    const s32 rounded = ((count * size) + 0xF) & ~0xF;
    const u32 new_cur = cur + static_cast<u32>(rounded);
    u32 block = 0u;
    if (new_cur <= base + len) {
        block = cur;
        hp.cur() = new_cur;
    }
    return static_cast<s32>(block);
}

// ---- LZSS Decompressor ----

// Decompresses an LZSS stream. The first source word is the unpacked length; after it,
// each flag byte controls eight items (bit set = literal byte, bit clear = two-byte
// back-reference of 3..18 bytes into a 4096-byte window).
void mem_unpack_lzss(P<s32> source, P<u8> destination) {
    const s32 out_len = *source;
    // Pre-clear up to one window of output so early back-references read zeroes.
    const s32 clear_len = (out_len < 0x1000) ? out_len : 0x1000;
    zero_rdram_range(destination.a, clear_len);
    if (out_len <= 0) return;

    u32 src = source.a + 4u;
    const u32 dst_base = destination.a;
    s32 i = 0;
    u32 flags = 0u;

    // Bit 8 of `flags` is a sentinel: once it shifts out, fetch the next flag byte.
    while (i < out_len) {
        if ((flags & 0x100u) == 0u) {
            flags = static_cast<u32>(static_cast<u8>(nm::ref<u8>(src++))) | 0xFF00u;
        }
        if ((flags & 1u) != 0u) {
            nm::ref<u8>(dst_base + static_cast<u32>(i)) = nm::ref<u8>(src++);
            ++i;
        } else {
            // Back-reference: 12-bit window position (biased by 0x12) and 4-bit length. Convert
            // the window position into a negative offset from the current output index.
            const u32 b0 = nm::ref<u8>(src++);
            const u32 b1 = nm::ref<u8>(src++);
            const s32 count = static_cast<s32>(b1 & 0xFu) + 3;
            s32 rel = static_cast<s32>(((b0 | ((b1 & 0xF0u) << 4)) + 0x12u) & 0xFFFu) - (i & 0xFFF);
            if (rel >= 0) {
                rel -= 0x1000;
            }
            for (s32 j = 0; j < count; ++j) {
                const s32 ref_idx = i + rel;
                const u8 val = (ref_idx >= 0) ? static_cast<u8>(nm::ref<u8>(dst_base + static_cast<u32>(ref_idx))) : 0u;
                nm::ref<u8>(dst_base + static_cast<u32>(i)) = val;
                ++i;
            }
        }
        flags >>= 1;
    }
}

// Host-buffer overload of mem_unpack_lzss: decompresses a big-endian LZSS stream from
// host buffer `source` into host buffer `destination` (bounded by `dst_cap`).
void mem_unpack_lzss_host(const u8* source, u8* destination, size_t dst_cap) {
    if (source == nullptr || destination == nullptr || dst_cap == 0u) return;
    const s32 out_len = static_cast<s32>(
        (static_cast<u32>(source[0]) << 24) |
        (static_cast<u32>(source[1]) << 16) |
        (static_cast<u32>(source[2]) << 8) |
        static_cast<u32>(source[3]));
    if (out_len <= 0) return;
    const size_t limit = (static_cast<size_t>(out_len) < dst_cap) ? static_cast<size_t>(out_len) : dst_cap;
    const size_t clear_len = (limit < 0x1000u) ? limit : 0x1000u;
    std::memset(destination, 0, clear_len);

    const u8* src = source + 4;
    s32 i = 0;
    u32 flags = 0u;

    while (i < out_len) {
        if ((flags & 0x100u) == 0u) {
            flags = static_cast<u32>(*src++) | 0xFF00u;
        }
        if ((flags & 1u) != 0u) {
            const u8 lit = *src++;
            if (static_cast<size_t>(i) < dst_cap) {
                destination[i] = lit;
            }
            ++i;
        } else {
            const u32 b0 = *src++;
            const u32 b1 = *src++;
            const s32 count = static_cast<s32>(b1 & 0xFu) + 3;
            s32 rel = static_cast<s32>(((b0 | ((b1 & 0xF0u) << 4)) + 0x12u) & 0xFFFu) - (i & 0xFFF);
            if (rel >= 0) {
                rel -= 0x1000;
            }
            for (s32 j = 0; j < count; ++j) {
                const s32 ref_idx = i + rel;
                const u8 val = (ref_idx >= 0 && static_cast<size_t>(ref_idx) < dst_cap) ? destination[ref_idx] : 0u;
                if (static_cast<size_t>(i) < dst_cap) {
                    destination[i] = val;
                }
                ++i;
            }
        }
        flags >>= 1;
    }
}

// Host-buffer overload of maf_read_bits_msb_first: reads `count` MSB-first bits from host
// byte buffer `buffer` using the shared game bit-reader state; go == 0 resets the reader.
u64 mem_read_bits_msb_first_host(const u8* buffer, s32 count, s32 go) {
    if (go == 0) {
        nm::bit_reader_byte() = 0;
        nm::bit_reader_bit() = 0;
        return 0ULL;
    }

    s32 left = count;
    s32 val_hi = 0;
    u32 val_lo = 0;

    while (left > 0) {
        const u16 bit_pos = nm::bit_reader_bit();
        const s32 rem_in_byte = 8 - static_cast<s32>(bit_pos);
        if (static_cast<s32>(static_cast<s16>(bit_pos)) + left < 9) {
            s32 sh_hi;
            u32 sh_lo;
            if (left & 0x20) {
                sh_hi = static_cast<s32>(val_lo << (left & 31));
                sh_lo = 0;
            } else {
                sh_hi = static_cast<s32>(static_cast<u32>(val_hi) << (left & 31));
                if ((left << 26) != 0) {
                    sh_hi |= static_cast<s32>(val_lo >> ((-left) & 31));
                }
                sh_lo = val_lo << (left & 31);
            }
            s32 mask_hi = 0;
            u32 mask_lo = 0;
            const u8 byte_val = buffer[static_cast<s32>(nm::bit_reader_byte())];
            const s32 extracted = static_cast<s32>(byte_val) >> ((static_cast<s32>(static_cast<s16>(rem_in_byte)) - left) & 31);
            for (s16 c = 0; static_cast<s32>(c) < left; ++c) {
                mask_hi = (mask_hi * 2) | static_cast<s32>(mask_lo >> 31);
                mask_lo = (mask_lo * 2u) | 1u;
            }
            val_hi = sh_hi | ((extracted >> 31) & mask_hi);
            val_lo = sh_lo | (static_cast<u32>(extracted) & mask_lo);
            nm::bit_reader_bit() = static_cast<u16>(static_cast<s32>(nm::bit_reader_bit()) + left);
            left = 0;
        } else {
            const s32 take = static_cast<s32>(static_cast<s16>(rem_in_byte));
            s32 sh_hi;
            u32 sh_lo;
            if (take & 0x20) {
                sh_hi = static_cast<s32>(val_lo << (take & 31));
                sh_lo = 0;
            } else {
                sh_hi = static_cast<s32>(static_cast<u32>(val_hi) << (take & 31));
                if ((take << 26) != 0) {
                    sh_hi |= static_cast<s32>(val_lo >> ((-take) & 31));
                }
                sh_lo = val_lo << (take & 31);
            }
            u32 mask_lo = 0;
            const u8 byte_val = buffer[static_cast<s32>(nm::bit_reader_byte())];
            for (s16 c = 0; static_cast<s32>(c) < take; ++c) {
                mask_lo = (mask_lo * 2u) | 1u;
            }
            val_hi = sh_hi;
            val_lo = sh_lo | (static_cast<u32>(byte_val) & mask_lo);
            left -= take;
            nm::bit_reader_bit() = static_cast<u16>(static_cast<s32>(nm::bit_reader_bit()) + rem_in_byte);
        }

        const s16 cur_bit = static_cast<s16>(nm::bit_reader_bit());
        if (cur_bit >= 8) {
            nm::bit_reader_bit() = static_cast<u16>(cur_bit - 8);
            nm::bit_reader_byte() = static_cast<s16>(nm::bit_reader_byte() + 1);
        }
    }
    return (static_cast<u64>(static_cast<u32>(val_hi)) << 32) | static_cast<u64>(val_lo);
}

// ---- Checksums & Utility Helpers ----

// XORs the 32 words of a 128-byte block together (seeded with all ones), treating word 1
// as zero while summing so the block's own stored checksum does not affect the result.
s32 mem_block_checksum(P<s32> block) {
    const u32 base = block.a;
    const u32 saved_w1 = nm::ref<u32>(base + 4u);
    nm::ref<u32>(base + 4u) = 0u;
    u32 sum = 0xFFFFFFFFu;
    for (u32 i = 0; i < 32u; ++i) {
        sum ^= static_cast<u32>(nm::ref<u32>(base + i * 4u));
    }
    nm::ref<u32>(base + 4u) = saved_w1;
    return static_cast<s32>(sum);
}

// Controller-pak ID block check: sums the first 14 halfwords into `checksum`
// and the sum of their bitwise complements into `inverted`. Always returns 0.
s32 mem_pfs_id_checksum(P<u16> id_block, P<u16> checksum, P<u16> inverted) {
    u16 cs = 0u;
    u16 inv = 0u;
    for (u32 off = 0u; off < 0x1Cu; off += 2u) {
        const u16 w = nm::ref<u16>(id_block.a + off);
        cs = static_cast<u16>(cs + w);
        inv = static_cast<u16>(inv + static_cast<u16>(~w));
    }
    *checksum = cs;
    *inverted = inv;
    return 0;
}

// Returns the save-data checksum of `length` bytes at `data`.
s32 mem_save_checksum(P<u8> data, s32 length) {
    return calc_save_checksum(data.a, length);
}

// Computes the save-data checksum of `length` bytes at `data` and stores it at
// `destination` as four bytes, most significant first.
void mem_store_save_checksum(P<void> destination, s32 data, s32 length) {
    const u32 sum = static_cast<u32>(calc_save_checksum(static_cast<u32>(data), length));
    const auto out = nm::view::Bytes4View(destination);
    out.b0() = static_cast<u8>(sum >> 24);
    out.b1() = static_cast<u8>(sum >> 16);
    out.b2() = static_cast<u8>(sum >> 8);
    out.b3() = static_cast<u8>(sum);
}

// Resets a model-part record: clears its first seven bytes, the texture width/height
// fields, and the words from offset 0x0C through 0x2C.
void mem_clear_part(P<void> part) {
    const auto mp = nm::view::ModelPartView(part);
    mp.loaded() = 0u;
    mp.triangle_count() = 0;
    mp.point_count() = 0;
    mp.first_point() = 0;
    mp.first_group_size() = 0;
    mp.second_group_size() = 0;
    mp.flag_6() = 0u;
    mp.texture_width() = 0;
    mp.texture_height() = 0;
    mp.picture_size() = 0;
    mp.block() = 0;
    mp.points() = 0;
    mp.commands() = 0;
    mp.triangle_commands() = 0;
    mp.picture() = 0;
    mp.palette() = 0;
    mp.group_a() = 0;
    mp.group_b() = 0;
}

// Adds `amount` to every non-zero word in a list of `count` words (zero entries stay
// zero). Used to rebase tables of offsets into real addresses.
void mem_add_to_nonzero_words(P<s32> list, s32 amount, s32 count) {
    const u32 base = list.a;
    for (s32 i = 0; i < count; ++i) {
        const u32 addr = base + static_cast<u32>(i) * 4u;
        const s32 v = nm::ref<s32>(addr);
        if (v != 0) {
            nm::ref<s32>(addr) = static_cast<s32>(static_cast<u32>(v) + static_cast<u32>(amount));
        }
    }
}

// Clears one bit in the game's flag bitfield. Flag numbers of 0xAF and above are ignored.
void util_clear_flag_bit(u32 flag) {
    if (flag < 0xAFu) {
        const u32 byte_idx = flag >> 3;
        const u32 bit = flag & 7u;
        const u32 addr = nm::addr::flag_bits + byte_idx;
        nm::ref<u8>(addr) = static_cast<u8>(static_cast<u8>(nm::ref<u8>(addr)) & ~(1u << bit));
    }
}

// Clears the whole flag bitfield (25 bytes).
void util_clear_flag_bits(void) {
    for (u32 i = 0; i <= 0x18u; ++i) {
        nm::ref<u8>(nm::addr::flag_bits + i) = 0u;
    }
}

// Copies the 8-byte default button layout to `destination` and sets the following
// count byte to 10.
void util_copy_default_button_layout(P<u8> destination) {
    for (u32 i = 0; i < 8u; ++i) {
        nm::ref<u8>(destination.a + i) = nm::ref<u8>(nm::addr::default_button_layout + i);
    }
    nm::view::DataTableHeaderView(destination).count_byte() = 0x0Au;
}

// Empties the match entrant list: zeroes the count plus all 101 wrestler-ID and
// costume slots.
void util_clear_entrant_list(void) {
    nm::entrant_list_count() = 0;
    for (u32 i = 0; i < 0x65u; ++i) {
        nm::ref<s16>(nm::addr::entrant_ids + i * 2u) = 0;
        nm::ref<u8>(nm::addr::entrant_costumes + i) = 0u;
    }
}

}  // namespace native
