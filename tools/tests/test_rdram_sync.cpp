// test_rdram_sync.cpp -- stand-alone runtime self-test for nm_rdram_sync_draft.h.
//
// Build and run:
//   g++ -std=c++20 -Wall -Wextra -Iref -Ioutput output/test_rdram_sync.cpp -o /tmp/test_rdram_sync
//   /tmp/test_rdram_sync          (exit code 0 = every check passed)
//
// What is proved, for each of the twelve records (Wrestler, MatchInfo, StepContext, AiRecord,
// MenuRow, MenuScreen, HudSprite, TitleRecord, SceneActor, MatchObject, WallRecord, RopePush):
//
//   A. HAND-WRITTEN LAYOUT CHECK (independent of the header's field lists)
//      A few fields per record are set to awkward values (negative numbers, -0.0f, NaN payloads,
//      0x80000000-based addresses, 0xFF bytes). The expected big-endian bytes and their record
//      offsets are typed in by hand below, straight from ref/nm_native_structs_draft.h.
//        - push() must put exactly those bytes at those N64 addresses, and zero everywhere else in
//          the record, when read back with a local copy of ref/lift_mem.h's lift_read8 rule;
//        - the same image written with a local copy of lift_write8 must pull() into a struct that
//          is memcmp-equal to the one that was pushed.
//
//   B. FULL-RECORD ROUND TRIP
//      Every member (all widths: s8, u8, s16, u16, s32, u32, f32, GuestPtr, gap arrays) is filled
//      with pseudo-random bits, then:
//        - every offset in the header's field list is compared with the member's real address;
//        - push() is checked byte by byte against a big-endian image built by a separate encoder,
//          and halfword / word fields are re-read with local copies of lift_read16 / lift_read32;
//        - bytes outside the record must be untouched (guard pattern);
//        - pull() into a zeroed struct must be memcmp-equal to the source, and matches() true;
//        - the 0xA0000000 mirror of the same address must behave identically.
//
//   C. EXHAUSTIVE ONE-BIT SENSITIVITY
//      Each single bit of the record in mock game memory is flipped in turn: matches() must turn
//      false for every one of them and true again when the bit is restored. Bits just outside the
//      record must not affect matches(). This proves no byte of a record is skipped.
//
//   D. BIT-EXACT FLOAT COMPARISON
//      -0.0f in memory does not match +0.0f in the struct, and a NaN matches only the same payload.
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include "nm_native_structs_draft.h"
#include "nm_rdram_sync_draft.h"

namespace {

namespace nd = nm::native_data;

// -------------------------------------------------------------------------------------------------
// Test bookkeeping
// -------------------------------------------------------------------------------------------------
int g_failures = 0;
long g_checks = 0;

void check_at(bool ok, const char* what, const char* record, int line) {
    ++g_checks;
    if (ok) return;
    ++g_failures;
    if (g_failures <= 40) std::printf("FAIL %s: %s (test line %d)\n", record, what, line);
}
#define CHECK(cond, record) check_at((cond), #cond, (record), __LINE__)

// -------------------------------------------------------------------------------------------------
// Mock game memory: 64 KB standing in for the start of RDRAM (address 0x80000000 = byte 0).
// -------------------------------------------------------------------------------------------------
constexpr std::size_t kMockBytes = 0x10000u;
constexpr std::uint32_t kBase = 0x80000000u;

// Local, independent copies of the plain-build accessors in ref/lift_mem.h:
//     lift_read8(a)   = rdram[(a ^ 3) - 0x80000000u]
//     lift_read16(a)  = *(u16*)(rdram + ((a ^ 2) - 0x80000000u))
//     lift_read32(a)  = *(u32*)(rdram + (a - 0x80000000u))
// lift_mem.h is written for a little-endian host. On a big-endian host a host-order word already
// is N64 order, so the flips vanish; kRef3 / kRef2 carry that single difference.
constexpr std::uint32_t kRef3 = (std::endian::native == std::endian::little) ? 3u : 0u;
constexpr std::uint32_t kRef2 = (std::endian::native == std::endian::little) ? 2u : 0u;

std::uint8_t ref_read8(const std::uint8_t* rdram, std::uint32_t a) { return rdram[(a ^ kRef3) - kBase]; }
void ref_write8(std::uint8_t* rdram, std::uint32_t a, std::uint8_t v) { rdram[(a ^ kRef3) - kBase] = v; }
std::uint16_t ref_read16(const std::uint8_t* rdram, std::uint32_t a) {
    std::uint16_t v;
    std::memcpy(&v, rdram + ((a ^ kRef2) - kBase), 2);
    return v;
}
std::uint32_t ref_read32(const std::uint8_t* rdram, std::uint32_t a) {
    std::uint32_t v;
    std::memcpy(&v, rdram + (a - kBase), 4);
    return v;
}

// Guard pattern for memory around a record: never 0, differs from byte to byte.
std::uint8_t guard_byte(std::size_t i) { return static_cast<std::uint8_t>(0xA5u ^ (i * 7u) ^ (i >> 8)); }
void fill_guard(std::vector<std::uint8_t>& mem) {
    for (std::size_t i = 0; i < mem.size(); ++i) mem[i] = guard_byte(i);
}

float f32_from_bits(std::uint32_t bits) {
    float v;
    std::memcpy(&v, &bits, 4);
    return v;
}
std::uint32_t bits_of(float v) {
    std::uint32_t bits;
    std::memcpy(&bits, &v, 4);
    return bits;
}

// Small deterministic generator (xorshift32); never returns 0.
struct Rng {
    std::uint32_t s;
    std::uint32_t next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
};

// -------------------------------------------------------------------------------------------------
// Operations run over the header's field lists (part B)
// -------------------------------------------------------------------------------------------------

// Fills every member with pseudo-random bits. Scalars get their sign bit set on alternate fields so
// negative values of every signed width are exercised; game pointers stay 0x80000000-based and word
// aligned, like real ones.
struct FillOp {
    Rng rng;
    unsigned n = 0;

    template <class T, std::enable_if_t<std::is_arithmetic_v<T>, int> = 0>
    void operator()(std::uint32_t, T& field) {
        std::uint32_t r = rng.next();
        if ((n++ & 1u) != 0u) r |= 0x80808080u;
        std::memcpy(&field, &r, sizeof(T));
    }
    template <class T>
    void operator()(std::uint32_t, nd::GuestPtr<T>& field) {
        field.addr = 0x80000000u | (rng.next() & 0x007FFFFCu);
        ++n;
    }
    template <std::size_t N>
    void operator()(std::uint32_t, std::array<std::uint8_t, N>& gap) {
        for (std::size_t i = 0; i < N; ++i) gap[i] = static_cast<std::uint8_t>(rng.next() >> 11);
        ++n;
    }
};

// Builds the big-endian (N64 order) image of a struct: most significant byte first for every scalar,
// gap bytes in order. Deliberately written without any helper from the header under test.
struct ImageOp {
    std::vector<std::uint8_t>& image;

    void put(std::uint32_t off, std::uint32_t raw, unsigned bytes) {
        for (unsigned i = 0; i < bytes; ++i)
            image[off + i] = static_cast<std::uint8_t>(raw >> (8u * (bytes - 1u - i)));
    }
    template <class T, std::enable_if_t<std::is_arithmetic_v<T>, int> = 0>
    void operator()(std::uint32_t off, const T& field) {
        std::uint32_t raw = 0;
        if (sizeof(T) == 1) {
            std::uint8_t b;
            std::memcpy(&b, &field, 1);
            raw = b;
        } else if (sizeof(T) == 2) {
            std::uint16_t h;
            std::memcpy(&h, &field, 2);
            raw = h;
        } else {
            std::memcpy(&raw, &field, 4);
        }
        put(off, raw, static_cast<unsigned>(sizeof(T)));
    }
    template <class T>
    void operator()(std::uint32_t off, const nd::GuestPtr<T>& field) { put(off, field.addr, 4); }
    template <std::size_t N>
    void operator()(std::uint32_t off, const std::array<std::uint8_t, N>& gap) {
        for (std::size_t i = 0; i < N; ++i) image[off + i] = gap[i];
    }
};

// Checks each listed offset against the member's real address inside the struct, and re-reads
// halfword and word members from mock memory with the local lift_read16 / lift_read32 copies.
struct OffsetOp {
    const unsigned char* record_start;
    const std::uint8_t* rdram;
    std::uint32_t base;
    const char* name;

    template <class T>
    void where(std::uint32_t off, const T& field) {
        const auto* p = reinterpret_cast<const unsigned char*>(&field);
        CHECK(static_cast<std::size_t>(p - record_start) == off, name);
    }
    template <class T, std::enable_if_t<std::is_arithmetic_v<T>, int> = 0>
    void operator()(std::uint32_t off, const T& field) {
        where(off, field);
        if (sizeof(T) == 2) {
            CHECK((off & 1u) == 0u, name);
            const std::uint16_t raw = ref_read16(rdram, base + off);
            CHECK(std::memcmp(&raw, &field, 2) == 0, name);
        } else if (sizeof(T) == 4) {
            CHECK((off & 3u) == 0u, name);
            const std::uint32_t raw = ref_read32(rdram, base + off);
            CHECK(std::memcmp(&raw, &field, 4) == 0, name);
        }
    }
    template <class T>
    void operator()(std::uint32_t off, const nd::GuestPtr<T>& field) {
        where(off, field);
        CHECK((off & 3u) == 0u, name);
        CHECK(ref_read32(rdram, base + off) == field.addr, name);
    }
    template <std::size_t N>
    void operator()(std::uint32_t off, const std::array<std::uint8_t, N>& gap) { where(off, gap); }
};

// Counts members by width so the test can prove every width was exercised.
struct Tally {
    long s8 = 0, u8 = 0, s16 = 0, u16 = 0, s32 = 0, u32 = 0, f32 = 0, ptr = 0, gap = 0, gap_bytes = 0;
    long fields() const { return s8 + u8 + s16 + u16 + s32 + u32 + f32 + ptr + gap; }
};
Tally g_tally;

struct TallyOp {
    void operator()(std::uint32_t, const nd::s8&) { ++g_tally.s8; }
    void operator()(std::uint32_t, const nd::u8&) { ++g_tally.u8; }
    void operator()(std::uint32_t, const nd::s16&) { ++g_tally.s16; }
    void operator()(std::uint32_t, const nd::u16&) { ++g_tally.u16; }
    void operator()(std::uint32_t, const nd::s32&) { ++g_tally.s32; }
    void operator()(std::uint32_t, const nd::u32&) { ++g_tally.u32; }
    void operator()(std::uint32_t, const nd::f32&) { ++g_tally.f32; }
    template <class T>
    void operator()(std::uint32_t, const nd::GuestPtr<T>&) { ++g_tally.ptr; }
    template <std::size_t N>
    void operator()(std::uint32_t, const std::array<std::uint8_t, N>&) {
        ++g_tally.gap;
        g_tally.gap_bytes += static_cast<long>(N);
    }
};

// -------------------------------------------------------------------------------------------------
// Part A data: hand-typed big-endian bytes at hand-typed record offsets
// -------------------------------------------------------------------------------------------------
struct Spot {
    std::uint32_t off;
    unsigned bytes;
    std::uint8_t be[4];
};

template <class Record, std::size_t N>
void hand_check(const char* name, std::vector<std::uint8_t>& mem, std::uint32_t base, const Record& want,
                const Spot (&spots)[N]) {
    const std::uint32_t size = static_cast<std::uint32_t>(sizeof(Record));

    // The image the record must have in N64 byte order: zero except the hand-typed spots.
    std::vector<std::uint8_t> image(size, 0u);
    for (const Spot& s : spots) {
        CHECK(s.off + s.bytes <= size, name);
        for (unsigned i = 0; i < s.bytes; ++i) image[s.off + i] = s.be[i];
    }

    // push: the exact bytes must appear at the exact addresses.
    fill_guard(mem);
    nm::sync::push(mem.data(), base, want);
    for (std::uint32_t i = 0; i < size; ++i) CHECK(ref_read8(mem.data(), base + i) == image[i], name);
    CHECK(nm::sync::matches(mem.data(), base, want), name);

    // pull: the same image written with the local lift_write8 copy must come back as `want`.
    fill_guard(mem);
    for (std::uint32_t i = 0; i < size; ++i) ref_write8(mem.data(), base + i, image[i]);
    Record got;
    std::memset(&got, 0xEE, sizeof got);
    nm::sync::pull(mem.data(), base, got);
    CHECK(std::memcmp(&got, &want, sizeof(Record)) == 0, name);
    CHECK(nm::sync::matches(mem.data(), base, got), name);
}

// A zero-filled record (every byte, so memcmp on whole structs is meaningful).
template <class Record>
Record zeroed() {
    Record r;
    std::memset(&r, 0, sizeof r);
    return r;
}

// -------------------------------------------------------------------------------------------------
// Parts B and C: full-record round trip and one-bit sensitivity
// -------------------------------------------------------------------------------------------------
template <class Record>
void round_trip(const char* name, std::vector<std::uint8_t>& mem, std::uint32_t base, std::uint32_t seed,
                long& bit_flips) {
    const std::uint32_t size = static_cast<std::uint32_t>(sizeof(Record));
    const std::size_t lo = base - kBase;
    const std::size_t hi = lo + size;
    CHECK((base & 3u) == 0u && (size & 3u) == 0u, name);
    CHECK(nm::sync::record_fits(mem.size(), base, size), name);
    CHECK(!nm::sync::record_fits(lo + size - 1u, base, size), name);
    CHECK(nm::sync::kBytes<Record> == size, name);

    // Source struct: every member non-trivial.
    Record src = zeroed<Record>();
    FillOp fill{Rng{seed}};
    nm::sync::for_each_field(fill, src);
    TallyOp tally;
    nm::sync::for_each_field(tally, src);

    // The struct must not already look like the guard pattern.
    fill_guard(mem);
    CHECK(!nm::sync::matches(mem.data(), base, src), name);

    // push, then compare with the independently built big-endian image.
    nm::sync::push(mem.data(), base, src);
    std::vector<std::uint8_t> image(size, 0u);
    ImageOp image_op{image};
    nm::sync::for_each_field(image_op, src);
    for (std::uint32_t i = 0; i < size; ++i) CHECK(ref_read8(mem.data(), base + i) == image[i], name);

    // Nothing outside the record may have been written.
    for (std::size_t i = 0; i < mem.size(); ++i) {
        if (i >= lo && i < hi) continue;
        if (mem[i] != guard_byte(i)) {
            CHECK(mem[i] == guard_byte(i), name);
            break;
        }
    }

    // Offsets in the field list == real member offsets; halfwords and words via the local readers.
    OffsetOp offsets{reinterpret_cast<const unsigned char*>(&src), mem.data(), base, name};
    nm::sync::for_each_field(offsets, src);

    // pull into a fresh zeroed struct: bit-exact.
    Record dst = zeroed<Record>();
    nm::sync::pull(mem.data(), base, dst);
    CHECK(std::memcmp(&dst, &src, sizeof(Record)) == 0, name);
    CHECK(nm::sync::matches(mem.data(), base, dst), name);
    CHECK(nm::sync::matches(mem.data(), base, src), name);

    // The 0xA0000000 mirror names the same bytes.
    const std::uint32_t mirror = (base & 0x1FFFFFFFu) | 0xA0000000u;
    Record via_mirror = zeroed<Record>();
    nm::sync::pull(mem.data(), mirror, via_mirror);
    CHECK(std::memcmp(&via_mirror, &src, sizeof(Record)) == 0, name);
    CHECK(nm::sync::matches(mem.data(), mirror, src), name);

    // A second push of the pulled copy must leave memory unchanged (push is idempotent).
    const std::vector<std::uint8_t> before = mem;
    nm::sync::push(mem.data(), base, dst);
    CHECK(mem == before, name);

    // C. Flip every single bit of the record in memory: matches() must notice each one.
    bool every_flip_seen = true;
    bool every_restore_seen = true;
    for (std::size_t i = lo; i < hi; ++i) {
        for (unsigned bit = 0; bit < 8; ++bit) {
            mem[i] = static_cast<std::uint8_t>(mem[i] ^ (1u << bit));
            every_flip_seen = every_flip_seen && !nm::sync::matches(mem.data(), base, src);
            mem[i] = static_cast<std::uint8_t>(mem[i] ^ (1u << bit));
            every_restore_seen = every_restore_seen && nm::sync::matches(mem.data(), base, src);
            ++bit_flips;
        }
    }
    CHECK(every_flip_seen, name);
    CHECK(every_restore_seen, name);

    // The explicit single flip asked for: one bit, first byte of the record.
    mem[lo] = static_cast<std::uint8_t>(mem[lo] ^ 0x01u);
    CHECK(nm::sync::matches(mem.data(), base, src) == false, name);
    mem[lo] = static_cast<std::uint8_t>(mem[lo] ^ 0x01u);
    CHECK(nm::sync::matches(mem.data(), base, src) == true, name);

    // Bits just outside the record are not part of it.
    for (std::size_t i : {lo - 4, lo - 1, hi, hi + 3}) {
        if (i >= mem.size()) continue;   // the last record ends exactly at the end of mock memory
        mem[i] = static_cast<std::uint8_t>(mem[i] ^ 0x80u);
        CHECK(nm::sync::matches(mem.data(), base, src), name);
        mem[i] = static_cast<std::uint8_t>(mem[i] ^ 0x80u);
    }

    // And a change on the native side is seen too.
    Record changed = src;
    auto* raw = reinterpret_cast<unsigned char*>(&changed);
    raw[sizeof(Record) - 1] = static_cast<unsigned char>(raw[sizeof(Record) - 1] ^ 0x10u);
    CHECK(!nm::sync::matches(mem.data(), base, changed), name);
}

// -------------------------------------------------------------------------------------------------
// Part A, record by record. Offsets and types are those of ref/nm_native_structs_draft.h.
// -------------------------------------------------------------------------------------------------
constexpr std::uint32_t kQuietNanPayload = 0x7FC12345u;
constexpr std::uint32_t kNegativeNanPayload = 0xFFC00001u;
constexpr std::int32_t kInt32Min = std::numeric_limits<std::int32_t>::min();

void hand_checks(std::vector<std::uint8_t>& mem) {
    {   // Wrestler (0x358)
        auto w = zeroed<nd::Wrestler>();
        w.state = -2;                                   // +0x014 s32
        w.touching = 0xDEADBEEFu;                       // +0x068 u32
        w.flags_80 = 0xBEEFu;                           // +0x080 u16
        w.stamina = -12345;                             // +0x0AA s16  (0xCFC7)
        w.ended_pose = -128;                            // +0x0E2 s8
        w.x = -0.0f;                                    // +0x0FC f32  (sign bit only)
        w.move_record.addr = 0x80123454u;               // +0x310 GuestPtr
        w.pull_wall.addr = 0x801FFFFCu;                 // +0x354 GuestPtr (last word of the record)
        const Spot spots[] = {
            {0x014, 4, {0xFF, 0xFF, 0xFF, 0xFE}}, {0x068, 4, {0xDE, 0xAD, 0xBE, 0xEF}},
            {0x080, 2, {0xBE, 0xEF, 0, 0}},       {0x0AA, 2, {0xCF, 0xC7, 0, 0}},
            {0x0E2, 1, {0x80, 0, 0, 0}},          {0x0FC, 4, {0x80, 0x00, 0x00, 0x00}},
            {0x310, 4, {0x80, 0x12, 0x34, 0x54}}, {0x354, 4, {0x80, 0x1F, 0xFF, 0xFC}},
        };
        hand_check("Wrestler", mem, 0x80001000u, w, spots);
    }
    {   // MatchInfo (0x40)
        auto m = zeroed<nd::MatchInfo>();
        m.walk_row = 0xFEu;                             // +0x00 u8
        m.weapon_plan_chance = -1;                      // +0x06 s8
        m.gap_00b = {0x11, 0x22, 0x33, 0x44};           // +0x0B gap bytes, kept in N64 order
        m.ability_bits = kInt32Min;                     // +0x34 s32
        m.special_move_bits = 0x8001u;                  // +0x3C u16
        const Spot spots[] = {
            {0x00, 1, {0xFE, 0, 0, 0}},          {0x06, 1, {0xFF, 0, 0, 0}},
            {0x0B, 4, {0x11, 0x22, 0x33, 0x44}}, {0x34, 4, {0x80, 0x00, 0x00, 0x00}},
            {0x3C, 2, {0x80, 0x01, 0, 0}},
        };
        hand_check("MatchInfo", mem, 0x80001400u, m, spots);
    }
    {   // StepContext (named extent 0x40)
        auto c = zeroed<nd::StepContext>();
        c.slot = -3;                                    // +0x00 s32
        c.controls_held = 0xA55Au;                      // +0x20 u16
        c.controls_pressed = 0x0001u;                   // +0x22 u16
        c.his_record.addr = 0x800F6358u;                // +0x2C GuestPtr
        c.other_record_3.addr = 0x800F6D08u;            // +0x3C GuestPtr
        const Spot spots[] = {
            {0x00, 4, {0xFF, 0xFF, 0xFF, 0xFD}}, {0x20, 2, {0xA5, 0x5A, 0, 0}},
            {0x22, 2, {0x00, 0x01, 0, 0}},       {0x2C, 4, {0x80, 0x0F, 0x63, 0x58}},
            {0x3C, 4, {0x80, 0x0F, 0x6D, 0x08}},
        };
        hand_check("StepContext", mem, 0x80001500u, c, spots);
    }
    {   // AiRecord (0xB0)
        auto a = zeroed<nd::AiRecord>();
        a.plan = -117;                                  // +0x00 s32
        a.special_byte_13 = -7;                         // +0x13 s8
        a.own_stamina_estimate = -32768;                // +0x3C s16
        a.target_distance = f32_from_bits(kQuietNanPayload);   // +0x68 f32, NaN with a payload
        a.reach_distance = -0.0f;                       // +0x7C f32
        a.ai_flags = 0x81u;                             // +0x80 u8
        a.plan_point_z = 1.0f;                          // +0xAC f32 (0x3F800000)
        const Spot spots[] = {
            {0x00, 4, {0xFF, 0xFF, 0xFF, 0x8B}}, {0x13, 1, {0xF9, 0, 0, 0}},
            {0x3C, 2, {0x80, 0x00, 0, 0}},       {0x68, 4, {0x7F, 0xC1, 0x23, 0x45}},
            {0x7C, 4, {0x80, 0x00, 0x00, 0x00}}, {0x80, 1, {0x81, 0, 0, 0}},
            {0xAC, 4, {0x3F, 0x80, 0x00, 0x00}},
        };
        hand_check("AiRecord", mem, 0x80001600u, a, spots);
    }
    {   // MenuRow (0x88)
        auto r = zeroed<nd::MenuRow>();
        r.x = -1.5f;                                    // +0x40 f32 (0xBFC00000)
        r.flags = 0xFEDCu;                              // +0x4A u16
        r.choice = -5;                                  // +0x4C s8
        r.stored_choice = 0xFFu;                        // +0x4E u8
        r.def.addr = 0x80200040u;                       // +0x64 GuestPtr
        r.word_7a = -2;                                 // +0x7A s16
        const Spot spots[] = {
            {0x40, 4, {0xBF, 0xC0, 0x00, 0x00}}, {0x4A, 2, {0xFE, 0xDC, 0, 0}},
            {0x4C, 1, {0xFB, 0, 0, 0}},          {0x4E, 1, {0xFF, 0, 0, 0}},
            {0x64, 4, {0x80, 0x20, 0x00, 0x40}}, {0x7A, 2, {0xFF, 0xFE, 0, 0}},
        };
        hand_check("MenuRow", mem, 0x80001700u, r, spots);
    }
    {   // MenuScreen (0x138)
        auto s = zeroed<nd::MenuScreen>();
        s.page_entry.addr = 0x80300008u;                // +0x000 GuestPtr
        s.cursor = -1;                                  // +0x004 s16
        s.moving = 0x8000u;                             // +0x00A u16
        s.rows.addr = 0x80345678u;                      // +0x014 GuestPtr
        s.bone = 0xC3u;                                 // +0x058 u8
        s.draw_state_134 = static_cast<nd::s32>(0xDEADBEEFu);  // +0x134 s32
        const Spot spots[] = {
            {0x000, 4, {0x80, 0x30, 0x00, 0x08}}, {0x004, 2, {0xFF, 0xFF, 0, 0}},
            {0x00A, 2, {0x80, 0x00, 0, 0}},       {0x014, 4, {0x80, 0x34, 0x56, 0x78}},
            {0x058, 1, {0xC3, 0, 0, 0}},          {0x134, 4, {0xDE, 0xAD, 0xBE, 0xEF}},
        };
        hand_check("MenuScreen", mem, 0x80001800u, s, spots);
    }
    {   // HudSprite (0x18)
        auto h = zeroed<nd::HudSprite>();
        h.x = -320;                                     // +0x00 s16 (0xFEC0)
        h.y = 239;                                      // +0x02 s16 (0x00EF)
        h.anchor_x = -0.0f;                             // +0x04 f32
        h.scale_y = 2.5f;                               // +0x10 f32 (0x40200000)
        h.red = 0x01u;                                  // +0x14 u8
        h.alpha = 0xFFu;                                // +0x17 u8
        const Spot spots[] = {
            {0x00, 2, {0xFE, 0xC0, 0, 0}},       {0x02, 2, {0x00, 0xEF, 0, 0}},
            {0x04, 4, {0x80, 0x00, 0x00, 0x00}}, {0x10, 4, {0x40, 0x20, 0x00, 0x00}},
            {0x14, 1, {0x01, 0, 0, 0}},          {0x17, 1, {0xFF, 0, 0, 0}},
        };
        hand_check("HudSprite", mem, 0x80001A00u, h, spots);
    }
    {   // TitleRecord (0x34)
        auto t = zeroed<nd::TitleRecord>();
        t.gap_000 = {0x7E, 0x81};                       // +0x00 gap bytes
        t.holder = 0x9Au;                               // +0x02 u8
        t.partner_costume = 0x03u;                      // +0x05 u8
        t.save_byte_24 = 0x80u;                         // +0x24 u8
        t.holder_u = 0x1234u;                           // +0x30 u16
        t.state = 0xFFFEu;                              // +0x32 u16
        const Spot spots[] = {
            {0x00, 2, {0x7E, 0x81, 0, 0}}, {0x02, 1, {0x9A, 0, 0, 0}}, {0x05, 1, {0x03, 0, 0, 0}},
            {0x24, 1, {0x80, 0, 0, 0}},    {0x30, 2, {0x12, 0x34, 0, 0}}, {0x32, 2, {0xFF, 0xFE, 0, 0}},
        };
        hand_check("TitleRecord", mem, 0x80001A40u, t, spots);
    }
    {   // SceneActor (0x318)
        auto a = zeroed<nd::SceneActor>();
        a.moveset_flags = -1;                           // +0x000 s32
        a.x = -0.0f;                                    // +0x254 f32
        a.facing = -32768;                              // +0x260 s32 (0xFFFF8000)
        a.built_weapon = -100;                          // +0x2A9 s8 (0x9C)
        a.last_file = 0xCAFEu;                          // +0x302 u16
        a.light_direction = -1;                         // +0x312 s8
        const Spot spots[] = {
            {0x000, 4, {0xFF, 0xFF, 0xFF, 0xFF}}, {0x254, 4, {0x80, 0x00, 0x00, 0x00}},
            {0x260, 4, {0xFF, 0xFF, 0x80, 0x00}}, {0x2A9, 1, {0x9C, 0, 0, 0}},
            {0x302, 2, {0xCA, 0xFE, 0, 0}},       {0x312, 1, {0xFF, 0, 0, 0}},
        };
        hand_check("SceneActor", mem, 0x80001B00u, a, spots);
    }
    {   // MatchObject (0xB4)
        auto o = zeroed<nd::MatchObject>();
        o.kind = -1;                                    // +0x04 s32
        o.flags = 0x8421u;                              // +0x20 u16
        o.y = 100.0f;                                   // +0x48 f32 (0x42C80000)
        o.gravity = -2.0f;                              // +0x7C f32 (0xC0000000)
        o.kept_z = f32_from_bits(kNegativeNanPayload);  // +0xB0 f32, negative NaN with a payload
        const Spot spots[] = {
            {0x04, 4, {0xFF, 0xFF, 0xFF, 0xFF}}, {0x20, 2, {0x84, 0x21, 0, 0}},
            {0x48, 4, {0x42, 0xC8, 0x00, 0x00}}, {0x7C, 4, {0xC0, 0x00, 0x00, 0x00}},
            {0xB0, 4, {0xFF, 0xC0, 0x00, 0x01}},
        };
        hand_check("MatchObject", mem, 0x80002000u, o, spots);
    }
    {   // WallRecord (0x30)
        auto w = zeroed<nd::WallRecord>();
        w.corner_x = -600;                              // +0x00 s16 (0xFDA8)
        w.corner3_y = 0xFFFFu;                          // +0x14 u16
        w.normal_y = -0.0f;                             // +0x1C f32
        w.wall_number = 86u;                            // +0x24 u16
        w.flags = 0x0200u;                              // +0x28 u16
        w.next = static_cast<nd::s32>(0x80ABCDE0u);     // +0x2C s32 holding an N64 address
        const Spot spots[] = {
            {0x00, 2, {0xFD, 0xA8, 0, 0}},       {0x14, 2, {0xFF, 0xFF, 0, 0}},
            {0x1C, 4, {0x80, 0x00, 0x00, 0x00}}, {0x24, 2, {0x00, 0x56, 0, 0}},
            {0x28, 2, {0x02, 0x00, 0, 0}},       {0x2C, 4, {0x80, 0xAB, 0xCD, 0xE0}},
        };
        hand_check("WallRecord", mem, 0x80002100u, w, spots);
    }
    {   // RopePush (0x28)
        auto r = zeroed<nd::RopePush>();
        r.kind = -2;                                    // +0x00 s16
        r.frames = -1;                                  // +0x02 s16
        r.place = -123456;                              // +0x04 s32 (0xFFFE1DC0)
        r.current_y = 0.5f;                             // +0x08 f32 (0x3F000000)
        r.step_z = -0.0f;                               // +0x24 f32
        const Spot spots[] = {
            {0x00, 2, {0xFF, 0xFE, 0, 0}},       {0x02, 2, {0xFF, 0xFF, 0, 0}},
            {0x04, 4, {0xFF, 0xFE, 0x1D, 0xC0}}, {0x08, 4, {0x3F, 0x00, 0x00, 0x00}},
            {0x24, 4, {0x80, 0x00, 0x00, 0x00}},
        };
        hand_check("RopePush", mem, 0x80002200u, r, spots);
    }
}

// -------------------------------------------------------------------------------------------------
// Part D: floats are compared as bits, never as numbers
// -------------------------------------------------------------------------------------------------
void float_bit_checks(std::vector<std::uint8_t>& mem) {
    const char* name = "float bits";
    const std::uint32_t base = 0x80003000u;
    fill_guard(mem);

    auto sprite = zeroed<nd::HudSprite>();
    sprite.anchor_x = -0.0f;
    sprite.anchor_y = f32_from_bits(kQuietNanPayload);
    nm::sync::push(mem.data(), base, sprite);
    CHECK(nm::sync::matches(mem.data(), base, sprite), name);
    CHECK(nm::sync::read32(mem.data(), base + 0x4u) == 0x80000000u, name);
    CHECK(bits_of(nm::sync::read_f32(mem.data(), base + 0x8u)) == kQuietNanPayload, name);

    // -0.0f == +0.0f as numbers, but they are different bits: no match.
    auto positive_zero = sprite;
    positive_zero.anchor_x = 0.0f;
    CHECK(sprite.anchor_x == positive_zero.anchor_x, name);
    CHECK(!nm::sync::matches(mem.data(), base, positive_zero), name);

    // A NaN never equals itself as a number, yet identical payloads match and others do not.
    auto pulled = zeroed<nd::HudSprite>();
    nm::sync::pull(mem.data(), base, pulled);
    CHECK(pulled.anchor_y != pulled.anchor_y, name);
    CHECK(bits_of(pulled.anchor_y) == kQuietNanPayload, name);
    CHECK(bits_of(pulled.anchor_x) == 0x80000000u, name);
    CHECK(nm::sync::matches(mem.data(), base, pulled), name);
    auto other_nan = sprite;
    other_nan.anchor_y = f32_from_bits(kQuietNanPayload ^ 1u);
    CHECK(!nm::sync::matches(mem.data(), base, other_nan), name);

    // The helper pairs agree with the local lift_mem.h copies for every width.
    nm::sync::write8(mem.data(), 0x80003101u, 0x5Au);
    CHECK(ref_read8(mem.data(), 0x80003101u) == 0x5Au, name);
    CHECK(nm::sync::read8(mem.data(), 0x80003101u) == 0x5Au, name);
    nm::sync::write16(mem.data(), 0x80003106u, 0xBEEFu);
    CHECK(ref_read16(mem.data(), 0x80003106u) == 0xBEEFu, name);
    CHECK(ref_read8(mem.data(), 0x80003106u) == 0xBEu && ref_read8(mem.data(), 0x80003107u) == 0xEFu, name);
    CHECK(nm::sync::read16(mem.data(), 0x80003106u) == 0xBEEFu, name);
    nm::sync::write32(mem.data(), 0x80003108u, 0x12345678u);
    CHECK(ref_read32(mem.data(), 0x80003108u) == 0x12345678u, name);
    CHECK(ref_read8(mem.data(), 0x80003108u) == 0x12u && ref_read8(mem.data(), 0x8000310Bu) == 0x78u, name);
    CHECK(ref_read16(mem.data(), 0x80003108u) == 0x1234u && ref_read16(mem.data(), 0x8000310Au) == 0x5678u, name);
    nm::sync::write_f32(mem.data(), 0x8000310Cu, -0.0f);
    CHECK(ref_read32(mem.data(), 0x8000310Cu) == 0x80000000u, name);
    CHECK(ref_read8(mem.data(), 0x8000310Cu) == 0x80u, name);
}

}  // namespace

int main() {
    std::vector<std::uint8_t> mem(kMockBytes);

    hand_checks(mem);

    long bit_flips = 0;
    round_trip<nd::Wrestler>("Wrestler", mem, 0x80004000u, 0x1234ABCDu, bit_flips);
    round_trip<nd::MatchInfo>("MatchInfo", mem, 0x80004400u, 0x2468ACE1u, bit_flips);
    round_trip<nd::StepContext>("StepContext", mem, 0x80004500u, 0x0BADF00Du, bit_flips);
    round_trip<nd::AiRecord>("AiRecord", mem, 0x80004600u, 0x13579BDFu, bit_flips);
    round_trip<nd::MenuRow>("MenuRow", mem, 0x80004700u, 0x600DCAFEu, bit_flips);
    round_trip<nd::MenuScreen>("MenuScreen", mem, 0x80004800u, 0x0C0FFEE1u, bit_flips);
    round_trip<nd::HudSprite>("HudSprite", mem, 0x80004A00u, 0x5EED0007u, bit_flips);
    round_trip<nd::TitleRecord>("TitleRecord", mem, 0x80004A40u, 0x5EED0008u, bit_flips);
    round_trip<nd::SceneActor>("SceneActor", mem, 0x80005000u, 0x5EED0009u, bit_flips);
    round_trip<nd::MatchObject>("MatchObject", mem, 0x80005400u, 0x5EED000Au, bit_flips);
    round_trip<nd::WallRecord>("WallRecord", mem, 0x80005500u, 0x5EED000Bu, bit_flips);
    round_trip<nd::RopePush>("RopePush", mem, 0x8000FFD8u, 0x5EED000Cu, bit_flips);   // ends at the last byte

    float_bit_checks(mem);

    // Every width must have been exercised by the round trips.
    const char* name = "width tally";
    CHECK(g_tally.s8 > 0 && g_tally.u8 > 0, name);
    CHECK(g_tally.s16 > 0 && g_tally.u16 > 0, name);
    CHECK(g_tally.s32 > 0 && g_tally.u32 > 0, name);
    CHECK(g_tally.f32 > 0 && g_tally.ptr > 0 && g_tally.gap > 0, name);

    if (g_failures != 0) {
        std::printf("test_rdram_sync: %d FAILED of %ld checks\n", g_failures, g_checks);
        return 1;
    }
    std::printf("test_rdram_sync: 12 records, %ld members (s8 %ld, u8 %ld, s16 %ld, u16 %ld, s32 %ld, u32 %ld, "
                "f32 %ld, GuestPtr %ld, gaps %ld = %ld bytes), %ld one-bit flips, %ld checks: all passed\n",
                g_tally.fields(), g_tally.s8, g_tally.u8, g_tally.s16, g_tally.u16, g_tally.s32, g_tally.u32,
                g_tally.f32, g_tally.ptr, g_tally.gap, g_tally.gap_bytes, bit_flips, g_checks);
    return 0;
}
