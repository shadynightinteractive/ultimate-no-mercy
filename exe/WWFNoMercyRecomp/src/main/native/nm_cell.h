// nm_cell.h -- Source-compatible proxy bridge (Cell<T, Mode>) and shadow verification registry
// for migrating game state from big-endian N64 RDRAM to native host memory (Step A1).
//
// Three compile-time modes select where a cell reads and writes:
//   * Legacy : reads and writes RDRAM through lift_load<T> / lift_store<T> (identical to Ref<T>).
//   * Mirror : reads from native host storage; writes update host storage and immediately mirror
//              to the legacy RDRAM address so external host boundaries still see current values.
//   * Native : reads and writes native host storage directly with zero RDRAM traffic; taking a
//              guest address via operator&() is deleted to catch stale address dependencies at
//              compile time.
#pragma once

#include <array>
#include <bit>
#include <cstddef>
#include <cstring>
#include <type_traits>

#include "lift_mem.h"

namespace nm {

enum class CellMode {
    Legacy,
    Mirror,
    Native,
};

namespace detail {

template <class T>
struct IsGuestPtr : std::false_type {};

template <class U>
struct IsGuestPtr<P<U>> : std::true_type {
    using pointee = U;
};

template <class T>
struct IsDerefGuestPtr : std::false_type {};

template <class U>
struct IsDerefGuestPtr<P<U>> : std::bool_constant<!std::is_void_v<U>> {};

template <class T>
inline constexpr bool kIsNumericCell = std::is_arithmetic_v<T> && !std::is_same_v<T, bool>;

template <class T>
inline constexpr bool kIsIntegralCell = std::is_integral_v<T> && !std::is_same_v<T, bool>;

template <class T, CellMode Mode>
struct CellStorage;

template <class T>
struct CellStorage<T, CellMode::Legacy> {
    u32 addr;

    explicit constexpr CellStorage(u32 address) noexcept : addr(address) {}

    T load() const { return lift_load<T>(addr); }
    void store(T v) const { lift_store<T>(addr, v); }
    u32 guest_addr() const noexcept { return addr; }
};

template <class T>
struct CellStorage<T, CellMode::Mirror> {
    T* storage;
    u32 legacy_addr;

    constexpr CellStorage(T* ptr, u32 address) noexcept : storage(ptr), legacy_addr(address) {}

    T load() const { return *storage; }
    void store(T v) const {
        *storage = v;
        lift_store<T>(legacy_addr, v);
    }
    u32 guest_addr() const noexcept { return legacy_addr; }
};

template <class T>
struct CellStorage<T, CellMode::Native> {
    T* storage;

    explicit constexpr CellStorage(T* ptr) noexcept : storage(ptr) {}

    T load() const { return *storage; }
    void store(T v) const { *storage = v; }
};

}  // namespace detail

template <class T, CellMode Mode = CellMode::Legacy>
struct Cell : detail::CellStorage<T, Mode> {
    static_assert(std::is_trivially_copyable_v<T>, "Cell<T> requires a trivially copyable type");

    using value_type = T;
    static constexpr CellMode mode = Mode;

private:
    using Base = detail::CellStorage<T, Mode>;

public:
    explicit constexpr Cell(u32 address) noexcept
        requires(Mode == CellMode::Legacy)
        : Base(address) {}

    constexpr Cell(T* ptr, u32 address) noexcept
        requires(Mode == CellMode::Mirror)
        : Base(ptr, address) {}

    explicit constexpr Cell(T* ptr) noexcept
        requires(Mode == CellMode::Native)
        : Base(ptr) {}

    constexpr Cell(const Cell&) noexcept = default;

    // Guest address-of operator: available in Legacy and Mirror modes; deleted in Native mode
    // so any remaining guest-address dependency fails to compile.
    P<T> operator&() const noexcept
        requires(Mode == CellMode::Legacy)
    {
        return P<T>(this->addr);
    }

    P<T> operator&() const noexcept
        requires(Mode == CellMode::Mirror)
    {
        return P<T>(this->legacy_addr);
    }

    P<T> operator&() const
        requires(Mode == CellMode::Native)
    = delete;

    // Mirror synchronization and bit-exact RDRAM comparison helpers.
    void pull_from_rdram() const
        requires(Mode == CellMode::Mirror)
    {
        *this->storage = lift_load<T>(this->legacy_addr);
    }

    void push_to_rdram() const
        requires(Mode == CellMode::Mirror)
    {
        lift_store<T>(this->legacy_addr, *this->storage);
    }

    bool matches_rdram() const
        requires(Mode == CellMode::Mirror)
    {
        const T rdram_val = lift_load<T>(this->legacy_addr);
        return std::memcmp(this->storage, &rdram_val, sizeof(T)) == 0;
    }

    T* native_ptr() const noexcept
        requires(Mode != CellMode::Legacy)
    {
        return this->storage;
    }

    u32 legacy_address() const noexcept
        requires(Mode != CellMode::Native)
    {
        return this->guest_addr();
    }

    // Value conversion and assignments.
    operator T() const { return this->load(); }

    const Cell& operator=(T v) const {
        this->store(v);
        return *this;
    }

    const Cell& operator=(const Cell& other) const {
        this->store(other.load());
        return *this;
    }

    template <CellMode OtherMode>
    const Cell& operator=(const Cell<T, OtherMode>& other) const
        requires(OtherMode != Mode)
    {
        this->store(static_cast<T>(other));
        return *this;
    }

    const Cell& operator=(const Ref<T>& other) const {
        this->store(static_cast<T>(other));
        return *this;
    }

    // Guest address stored into an integral cell, matching Ref<T> semantics in lift_mem.h.
    template <class U>
    const Cell& operator=(P<U> v) const
        requires(std::is_integral_v<T>)
    {
        this->store(static_cast<T>(v.a));
        return *this;
    }

    template <class U>
    const Cell& operator=(const Ref<P<U>>& v) const
        requires(std::is_integral_v<T>)
    {
        this->store(static_cast<T>(lift_read32(v.a)));
        return *this;
    }

    template <class U, CellMode OtherMode>
    const Cell& operator=(const Cell<P<U>, OtherMode>& v) const
        requires(std::is_integral_v<T>)
    {
        this->store(static_cast<T>(static_cast<P<U>>(v).a));
        return *this;
    }

    // Arithmetic compound assignments (integral and floating-point).
    const Cell& operator+=(T v) const
        requires(detail::kIsNumericCell<T>)
    {
        this->store(static_cast<T>(this->load() + v));
        return *this;
    }

    const Cell& operator-=(T v) const
        requires(detail::kIsNumericCell<T>)
    {
        this->store(static_cast<T>(this->load() - v));
        return *this;
    }

    const Cell& operator*=(T v) const
        requires(detail::kIsNumericCell<T>)
    {
        this->store(static_cast<T>(this->load() * v));
        return *this;
    }

    const Cell& operator/=(T v) const
        requires(detail::kIsNumericCell<T>)
    {
        this->store(static_cast<T>(this->load() / v));
        return *this;
    }

    // Integral-only compound assignments.
    const Cell& operator%=(T v) const
        requires(detail::kIsIntegralCell<T>)
    {
        this->store(static_cast<T>(this->load() % v));
        return *this;
    }

    const Cell& operator|=(T v) const
        requires(detail::kIsIntegralCell<T>)
    {
        this->store(static_cast<T>(this->load() | v));
        return *this;
    }

    const Cell& operator&=(T v) const
        requires(detail::kIsIntegralCell<T>)
    {
        this->store(static_cast<T>(this->load() & v));
        return *this;
    }

    const Cell& operator^=(T v) const
        requires(detail::kIsIntegralCell<T>)
    {
        this->store(static_cast<T>(this->load() ^ v));
        return *this;
    }

    const Cell& operator<<=(s32 n) const
        requires(detail::kIsIntegralCell<T>)
    {
        this->store(static_cast<T>(this->load() << n));
        return *this;
    }

    const Cell& operator>>=(s32 n) const
        requires(detail::kIsIntegralCell<T>)
    {
        this->store(static_cast<T>(this->load() >> n));
        return *this;
    }

    // Pre- and post-increment / decrement.
    T operator++() const
        requires(detail::kIsNumericCell<T>)
    {
        const T next = static_cast<T>(this->load() + static_cast<T>(1));
        this->store(next);
        return next;
    }

    T operator--() const
        requires(detail::kIsNumericCell<T>)
    {
        const T next = static_cast<T>(this->load() - static_cast<T>(1));
        this->store(next);
        return next;
    }

    T operator++(int) const
        requires(detail::kIsNumericCell<T>)
    {
        const T old = this->load();
        this->store(static_cast<T>(old + static_cast<T>(1)));
        return old;
    }

    T operator--(int) const
        requires(detail::kIsNumericCell<T>)
    {
        const T old = this->load();
        this->store(static_cast<T>(old - static_cast<T>(1)));
        return old;
    }

    // Pointer-typed cell parity with Ref<P<U>> in lift_mem.h.
    auto operator*() const
        requires(detail::IsDerefGuestPtr<T>::value)
    {
        return *this->load();
    }

    auto operator[](s32 i) const
        requires(detail::IsDerefGuestPtr<T>::value)
    {
        return this->load()[i];
    }

    T operator+(s32 n) const
        requires(detail::IsGuestPtr<T>::value)
    {
        return this->load() + n;
    }

    T operator-(s32 n) const
        requires(detail::IsGuestPtr<T>::value)
    {
        return this->load() - n;
    }

    const Cell& operator+=(s32 n) const
        requires(detail::IsGuestPtr<T>::value)
    {
        this->store(this->load() + n);
        return *this;
    }

    const Cell& operator-=(s32 n) const
        requires(detail::IsGuestPtr<T>::value)
    {
        this->store(this->load() - n);
        return *this;
    }

    explicit operator bool() const
        requires(detail::IsGuestPtr<T>::value)
    {
        return this->load().a != 0u;
    }

    template <class I>
    explicit operator I() const
        requires(detail::IsGuestPtr<T>::value && std::is_integral_v<I>)
    {
        return static_cast<I>(this->load().a);
    }
};

template <class T>
inline constexpr Cell<T, CellMode::Legacy> legacy_cell(u32 addr) noexcept {
    return Cell<T, CellMode::Legacy>(addr);
}

template <class T>
inline constexpr Cell<T, CellMode::Mirror> mirror_cell(T* storage, u32 legacy_addr) noexcept {
    return Cell<T, CellMode::Mirror>(storage, legacy_addr);
}

template <class T>
inline constexpr Cell<T, CellMode::Native> native_cell(T* storage) noexcept {
    return Cell<T, CellMode::Native>(storage);
}

namespace shadow {

struct MirrorEntry {
    const char* name;
    u32 addr;
    u32 size;
    bool (*check_fn)(const void*, u32);
    void (*pull_fn)(void*, u32);
    void* storage;
};

struct ShadowRegistry {
    static constexpr std::size_t kMaxEntries = 512u;

    MirrorEntry entries[kMaxEntries]{};
    std::size_t count = 0u;

    template <class T>
    bool register_mirror(const char* name, T* storage, u32 addr) noexcept {
        static_assert(std::is_trivially_copyable_v<T>,
                      "shadow::register_mirror requires a trivially copyable type");
        if (storage == nullptr) {
            return false;
        }
        for (std::size_t i = 0u; i < count; ++i) {
            if (entries[i].storage == static_cast<void*>(storage) && entries[i].addr == addr) {
                return true;
            }
        }
        if (count >= kMaxEntries) {
            return false;
        }
        entries[count++] = MirrorEntry{
            name,
            addr,
            static_cast<u32>(sizeof(T)),
            [](const void* ptr, u32 legacy_addr) -> bool {
                const T rdram_val = lift_load<T>(legacy_addr);
                return std::memcmp(ptr, &rdram_val, sizeof(T)) == 0;
            },
            [](void* ptr, u32 legacy_addr) -> void {
                const T rdram_val = lift_load<T>(legacy_addr);
                std::memcpy(ptr, &rdram_val, sizeof(T));
            },
            static_cast<void*>(storage),
        };
        return true;
    }

    void pull_all() const {
        for (std::size_t i = 0u; i < count; ++i) {
            entries[i].pull_fn(entries[i].storage, entries[i].addr);
        }
    }

    std::size_t verify_all(void (*on_mismatch)(const char* name, u32 addr) = nullptr) const {
        std::size_t mismatches = 0u;
        for (std::size_t i = 0u; i < count; ++i) {
            if (!entries[i].check_fn(entries[i].storage, entries[i].addr)) {
                ++mismatches;
                if (on_mismatch != nullptr) {
                    on_mismatch(entries[i].name, entries[i].addr);
                }
            }
        }
        return mismatches;
    }

    void clear() noexcept { count = 0u; }
};

inline ShadowRegistry& registry() noexcept {
    static ShadowRegistry instance{};
    return instance;
}

template <class T>
inline bool register_mirror(const char* name, T* storage, u32 addr) noexcept {
    return registry().register_mirror<T>(name, storage, addr);
}

inline void pull_all() { registry().pull_all(); }

inline std::size_t verify_all(void (*on_mismatch)(const char* name, u32 addr) = nullptr) {
    return registry().verify_all(on_mismatch);
}

inline std::size_t entry_count() noexcept { return registry().count; }

inline void clear() noexcept { registry().clear(); }

}  // namespace shadow

// Strict-aliasing-safe bit-cast proxy over a native storage member of the same size
// (for overlapping alias accessors such as RopePush::place (s32) / place_f (f32)).
template <class AsT, class StorageT>
struct BitCastCell {
    static_assert(sizeof(AsT) == sizeof(StorageT), "BitCastCell requires equal-sized types");
    static_assert(std::is_trivially_copyable_v<AsT> && std::is_trivially_copyable_v<StorageT>);

    using value_type = AsT;
    StorageT* storage;

    explicit constexpr BitCastCell(StorageT* ptr) noexcept : storage(ptr) {}

    AsT load() const noexcept { return std::bit_cast<AsT>(*storage); }
    void store(AsT v) const noexcept { *storage = std::bit_cast<StorageT>(v); }

    operator AsT() const noexcept { return load(); }
    const BitCastCell& operator=(AsT v) const noexcept {
        store(v);
        return *this;
    }
    const BitCastCell& operator=(const BitCastCell& other) const noexcept {
        store(other.load());
        return *this;
    }
};

// Record-view proxy that serves a native host struct member when `native_ptr` is non-null
// (mirroring writes to legacy RDRAM at `guest_addr`) and transparently falls back to legacy
// RDRAM when `native_ptr` is null (for heap-allocated or unmigrated instances of the same view).
template <class T, bool Mirror = true>
struct HybridMirrorCell {
    static_assert(std::is_trivially_copyable_v<T>);

    using value_type = T;
    T* native_ptr;
    u32 guest_addr;

    constexpr HybridMirrorCell(T* ptr, u32 addr) noexcept : native_ptr(ptr), guest_addr(addr) {}

    T load() const { return native_ptr ? *native_ptr : lift_load<T>(guest_addr); }
    void store(T v) const {
        if (native_ptr) {
            *native_ptr = v;
            if constexpr (Mirror) lift_store<T>(guest_addr, v);
        } else {
            lift_store<T>(guest_addr, v);
        }
    }

    P<T> operator&() const noexcept { return P<T>(guest_addr); }
    operator T() const { return load(); }

    const HybridMirrorCell& operator=(T v) const {
        store(v);
        return *this;
    }
    const HybridMirrorCell& operator=(const HybridMirrorCell& other) const {
        store(other.load());
        return *this;
    }

    template <class U>
    const HybridMirrorCell& operator|=(U v) const requires(detail::kIsIntegralCell<T>) {
        store(static_cast<T>(load() | static_cast<T>(v)));
        return *this;
    }
    template <class U>
    const HybridMirrorCell& operator&=(U v) const requires(detail::kIsIntegralCell<T>) {
        store(static_cast<T>(load() & static_cast<T>(v)));
        return *this;
    }
    template <class U>
    const HybridMirrorCell& operator^=(U v) const requires(detail::kIsIntegralCell<T>) {
        store(static_cast<T>(load() ^ static_cast<T>(v)));
        return *this;
    }
    template <class U>
    const HybridMirrorCell& operator+=(U v) const requires(detail::kIsNumericCell<T>) {
        store(static_cast<T>(load() + v));
        return *this;
    }
    template <class U>
    const HybridMirrorCell& operator-=(U v) const requires(detail::kIsNumericCell<T>) {
        store(static_cast<T>(load() - v));
        return *this;
    }
};

// Strict-aliasing-safe bit-cast variant of HybridMirrorCell for signed/unsigned or s32/f32
// alias fields (e.g. MatchInfo::move_variant_table_s (s8) aliasing u8 move_variant_table).
template <class AsT, class StorageT, bool Mirror = true>
struct HybridBitCastMirrorCell {
    static_assert(sizeof(AsT) == sizeof(StorageT));
    static_assert(std::is_trivially_copyable_v<AsT> && std::is_trivially_copyable_v<StorageT>);

    using value_type = AsT;
    StorageT* native_ptr;
    u32 guest_addr;

    constexpr HybridBitCastMirrorCell(StorageT* ptr, u32 addr) noexcept
        : native_ptr(ptr), guest_addr(addr) {}

    AsT load() const {
        return native_ptr ? std::bit_cast<AsT>(*native_ptr) : lift_load<AsT>(guest_addr);
    }
    void store(AsT v) const {
        if (native_ptr) {
            *native_ptr = std::bit_cast<StorageT>(v);
            if constexpr (Mirror) lift_store<AsT>(guest_addr, v);
        } else {
            lift_store<AsT>(guest_addr, v);
        }
    }

    P<AsT> operator&() const noexcept { return P<AsT>(guest_addr); }
    operator AsT() const { return load(); }
    const HybridBitCastMirrorCell& operator=(AsT v) const {
        store(v);
        return *this;
    }
    template <class U>
    const HybridBitCastMirrorCell& operator=(P<U> p) const
        requires(std::is_same_v<AsT, s32> || std::is_same_v<AsT, u32>)
    {
        store(static_cast<AsT>(p.a));
        return *this;
    }
};

// Strict-aliasing-safe mirror proxy for a scalar overlaid on a std::array<u8, N> gap member
// (e.g. AiRecord::idle_timer_58 at +0x58 over gap_058).
template <class AsT, std::size_t N, bool Mirror = true>
struct HybridArrayBitCastMirrorCell {
    static_assert(sizeof(AsT) == N);
    static_assert(std::is_trivially_copyable_v<AsT>);
    using value_type = AsT;
    std::array<u8, N>* native_ptr;
    u32 guest_addr;

    constexpr HybridArrayBitCastMirrorCell(std::array<u8, N>* ptr, u32 addr) noexcept
        : native_ptr(ptr), guest_addr(addr) {}

    AsT load() const {
        return native_ptr ? std::bit_cast<AsT>(*native_ptr) : lift_load<AsT>(guest_addr);
    }
    void store(AsT v) const {
        if (native_ptr) {
            *native_ptr = std::bit_cast<std::array<u8, N>> (v);
            if constexpr (Mirror) lift_store<AsT>(guest_addr, v);
        } else {
            lift_store<AsT>(guest_addr, v);
        }
    }
    P<AsT> operator&() const noexcept { return P<AsT>(guest_addr); }
    operator AsT() const { return load(); }
    const HybridArrayBitCastMirrorCell& operator=(AsT v) const {
        store(v);
        return *this;
    }
};

// Big-endian low-byte sub-field proxy (e.g. u8 at +0x43 inside big-endian s16 at +0x42).
template <class StorageT, bool Mirror = true>
struct HybridBeLowByteMirrorCell {
    static_assert(sizeof(StorageT) == 2);
    using value_type = u8;
    StorageT* native_ptr;
    u32 guest_addr;

    constexpr HybridBeLowByteMirrorCell(StorageT* ptr, u32 addr) noexcept
        : native_ptr(ptr), guest_addr(addr) {}

    u8 load() const {
        return native_ptr
            ? static_cast<u8>(static_cast<u16>(*native_ptr) & 0xFFu)
            : lift_load<u8>(guest_addr);
    }
    void store(u8 v) const {
        if (native_ptr) {
            *native_ptr = static_cast<StorageT>((static_cast<u16>(*native_ptr) & 0xFF00u) | static_cast<u16>(v));
            if constexpr (Mirror) lift_store<u8>(guest_addr, v);
        } else {
            lift_store<u8>(guest_addr, v);
        }
    }
    P<u8> operator&() const noexcept { return P<u8>(guest_addr); }
    operator u8() const { return load(); }
    const HybridBeLowByteMirrorCell& operator=(u8 v) const {
        store(v);
        return *this;
    }
};

// Big-endian low-halfword sub-field proxy (e.g. s16/u16 at +2 inside big-endian s32 at +0).
template <class AsT, class StorageT, bool Mirror = true>
struct HybridBeLowHalfMirrorCell {
    static_assert(sizeof(AsT) == 2 && sizeof(StorageT) == 4);
    using value_type = AsT;
    StorageT* native_ptr;
    u32 guest_addr;

    constexpr HybridBeLowHalfMirrorCell(StorageT* ptr, u32 addr) noexcept
        : native_ptr(ptr), guest_addr(addr) {}

    AsT load() const {
        return native_ptr
            ? static_cast<AsT>(static_cast<u32>(*native_ptr) & 0xFFFFu)
            : lift_load<AsT>(guest_addr);
    }
    void store(AsT v) const {
        if (native_ptr) {
            *native_ptr = static_cast<StorageT>(
                (static_cast<u32>(*native_ptr) & 0xFFFF0000u) | static_cast<u32>(static_cast<u16>(v)));
            if constexpr (Mirror) lift_store<AsT>(guest_addr, v);
        } else {
            lift_store<AsT>(guest_addr, v);
        }
    }
    P<AsT> operator&() const noexcept { return P<AsT>(guest_addr); }
    operator AsT() const { return load(); }
    const HybridBeLowHalfMirrorCell& operator=(AsT v) const {
        store(v);
        return *this;
    }
};

// Big-endian high-halfword sub-field proxy (e.g. u16 at +0 inside big-endian s32 at +0).
template <class AsT, class StorageT, bool Mirror = true>
struct HybridBeHighHalfMirrorCell {
    static_assert(sizeof(AsT) == 2 && sizeof(StorageT) == 4);
    using value_type = AsT;
    StorageT* native_ptr;
    u32 guest_addr;

    constexpr HybridBeHighHalfMirrorCell(StorageT* ptr, u32 addr) noexcept
        : native_ptr(ptr), guest_addr(addr) {}

    AsT load() const {
        return native_ptr
            ? static_cast<AsT>((static_cast<u32>(*native_ptr) >> 16) & 0xFFFFu)
            : lift_load<AsT>(guest_addr);
    }
    void store(AsT v) const {
        if (native_ptr) {
            *native_ptr = static_cast<StorageT>(
                (static_cast<u32>(*native_ptr) & 0x0000FFFFu) | (static_cast<u32>(static_cast<u16>(v)) << 16));
            if constexpr (Mirror) lift_store<AsT>(guest_addr, v);
        } else {
            lift_store<AsT>(guest_addr, v);
        }
    }
    P<AsT> operator&() const noexcept { return P<AsT>(guest_addr); }
    operator AsT() const { return load(); }
    const HybridBeHighHalfMirrorCell& operator=(AsT v) const {
        store(v);
        return *this;
    }
};

// Hybrid mirror/native proxy over a raw 32-bit guest-pointer slot (P<void>) stored as u32.
template <bool Mirror = true>
struct HybridGuestPtrCell {
    using value_type = P<void>;
    u32* native_raw;
    u32 guest_addr;

    constexpr HybridGuestPtrCell(u32* ptr, u32 addr) noexcept
        : native_raw(ptr), guest_addr(addr) {}

    P<void> load() const {
        return native_raw ? P<void>(*native_raw) : lift_load<P<void>>(guest_addr);
    }
    void store(P<void> v) const {
        if (native_raw) {
            *native_raw = v.a;
            if constexpr (Mirror) lift_store<P<void>>(guest_addr, v);
        } else {
            lift_store<P<void>>(guest_addr, v);
        }
    }

    P<P<void>> operator&() const noexcept { return P<P<void>>(guest_addr); }
    operator P<void>() const { return load(); }
    explicit operator u32() const { return load().a; }
    explicit operator s32() const { return static_cast<s32>(load().a); }
    explicit operator bool() const { return load().a != 0u; }
    P<void> operator+(s32 n) const { return load() + n; }
    P<void> operator-(s32 n) const { return load() - n; }
    P<void> operator+(u32 n) const { return P<void>(load().a + n); }
    P<void> operator-(u32 n) const { return P<void>(load().a - n); }
    bool operator==(P<void> o) const { return load().a == o.a; }
    bool operator!=(P<void> o) const { return load().a != o.a; }

    const HybridGuestPtrCell& operator=(P<void> v) const {
        store(v);
        return *this;
    }
    template <class U>
    const HybridGuestPtrCell& operator=(P<U> v) const {
        store(P<void>(v.a));
        return *this;
    }
    const HybridGuestPtrCell& operator=(u32 v) const {
        store(P<void>(v));
        return *this;
    }
    const HybridGuestPtrCell& operator=(s32 v) const {
        store(P<void>(static_cast<u32>(v)));
        return *this;
    }
    const HybridGuestPtrCell& operator=(const HybridGuestPtrCell& other) const {
        store(other.load());
        return *this;
    }
};
using HybridGuestPtrMirrorCell = HybridGuestPtrCell<true>;

// Phase E pure-native aliases (Mirror == false: zero RDRAM reads or writes when native_ptr != nullptr).
template <class T>
using HybridNativeCell = HybridMirrorCell<T, false>;
template <class AsT, class StorageT>
using HybridNativeBitCastCell = HybridBitCastMirrorCell<AsT, StorageT, false>;
template <class AsT, std::size_t N>
using HybridNativeArrayBitCastCell = HybridArrayBitCastMirrorCell<AsT, N, false>;
template <class StorageT>
using HybridNativeBeLowByteCell = HybridBeLowByteMirrorCell<StorageT, false>;
template <class AsT, class StorageT>
using HybridNativeBeLowHalfCell = HybridBeLowHalfMirrorCell<AsT, StorageT, false>;
template <class AsT, class StorageT>
using HybridNativeBeHighHalfCell = HybridBeHighHalfMirrorCell<AsT, StorageT, false>;
using HybridNativeGuestPtrCell = HybridGuestPtrCell<false>;

// Hybrid mirror proxy over a big-endian 32-bit word split across a u16 high-half
// and a 2-byte trailing gap (e.g. MatchObject::flags_w at +0x20..+0x23).
template <bool Mirror = true>
struct HybridBeHalfAndBytesCell {
    using value_type = s32;
    u16* native_hi;
    std::array<u8, 2>* native_lo;
    u32 guest_addr;

    constexpr HybridBeHalfAndBytesCell(u16* hi, std::array<u8, 2>* lo, u32 addr) noexcept
        : native_hi(hi), native_lo(lo), guest_addr(addr) {}

    s32 load() const {
        if (native_hi && native_lo) {
            const u32 w = (static_cast<u32>(*native_hi) << 16)
                        | (static_cast<u32>((*native_lo)[0]) << 8)
                        | static_cast<u32>((*native_lo)[1]);
            return static_cast<s32>(w);
        }
        return lift_load<s32>(guest_addr);
    }
    void store(s32 v) const {
        if (native_hi && native_lo) {
            const u32 w = static_cast<u32>(v);
            *native_hi = static_cast<u16>((w >> 16) & 0xFFFFu);
            (*native_lo)[0] = static_cast<u8>((w >> 8) & 0xFFu);
            (*native_lo)[1] = static_cast<u8>(w & 0xFFu);
            if constexpr (Mirror) {
                lift_store<s32>(guest_addr, v);
            }
        } else {
            lift_store<s32>(guest_addr, v);
        }
    }
    P<s32> operator&() const noexcept { return P<s32>(guest_addr); }
    operator s32() const { return load(); }
    const HybridBeHalfAndBytesCell& operator=(s32 v) const {
        store(v);
        return *this;
    }
    const HybridBeHalfAndBytesCell& operator=(const HybridBeHalfAndBytesCell& other) const {
        store(other.load());
        return *this;
    }
};
using HybridBeHalfAndBytesMirrorCell = HybridBeHalfAndBytesCell<true>;
using HybridNativeBeHalfAndBytesCell = HybridBeHalfAndBytesCell<false>;

// Hybrid mirror proxy over a big-endian 32-bit word split across two 16-bit fields
// (e.g. MenuRow::label_w spanning u16 label @ +0x60 and u16 kind_data @ +0x62).
template <class AsT, class HiT, class LoT, bool Mirror = true>
struct HybridBeTwoHalvesMirrorCell {
    static_assert(sizeof(AsT) == 4 && sizeof(HiT) == 2 && sizeof(LoT) == 2);
    using value_type = AsT;
    HiT* native_hi;
    LoT* native_lo;
    u32 guest_addr;

    constexpr HybridBeTwoHalvesMirrorCell(HiT* hi, LoT* lo, u32 addr) noexcept
        : native_hi(hi), native_lo(lo), guest_addr(addr) {}

    AsT load() const {
        if (native_hi && native_lo) {
            const u32 w = (static_cast<u32>(static_cast<u16>(*native_hi)) << 16)
                        | static_cast<u32>(static_cast<u16>(*native_lo));
            return static_cast<AsT>(w);
        }
        return lift_load<AsT>(guest_addr);
    }
    void store(AsT v) const {
        if (native_hi && native_lo) {
            const u32 w = static_cast<u32>(v);
            *native_hi = static_cast<HiT>((w >> 16) & 0xFFFFu);
            *native_lo = static_cast<LoT>(w & 0xFFFFu);
            if constexpr (Mirror) {
                lift_store<AsT>(guest_addr, v);
            }
        } else {
            lift_store<AsT>(guest_addr, v);
        }
    }
    P<AsT> operator&() const noexcept { return P<AsT>(guest_addr); }
    operator AsT() const { return load(); }
    const HybridBeTwoHalvesMirrorCell& operator=(AsT v) const {
        store(v);
        return *this;
    }
};
template <class AsT, class HiT, class LoT>
using HybridNativeBeTwoHalvesCell = HybridBeTwoHalvesMirrorCell<AsT, HiT, LoT, false>;

// Hybrid mirror proxy over a big-endian 16-bit halfword split across two 8-bit fields
// (e.g. MenuRow::alpha @ +0x56 and u8 unlit @ +0x57 read together as u16).
template <class AsT, class HiT, class LoT, bool Mirror = true>
struct HybridBeTwoBytesMirrorCell {
    static_assert(sizeof(AsT) == 2 && sizeof(HiT) == 1 && sizeof(LoT) == 1);
    using value_type = AsT;
    HiT* native_hi;
    LoT* native_lo;
    u32 guest_addr;

    constexpr HybridBeTwoBytesMirrorCell(HiT* hi, LoT* lo, u32 addr) noexcept
        : native_hi(hi), native_lo(lo), guest_addr(addr) {}

    AsT load() const {
        if (native_hi && native_lo) {
            const u16 h = static_cast<u16>((static_cast<u16>(static_cast<u8>(*native_hi)) << 8)
                        | static_cast<u16>(static_cast<u8>(*native_lo)));
            return static_cast<AsT>(h);
        }
        return lift_load<AsT>(guest_addr);
    }
    void store(AsT v) const {
        if (native_hi && native_lo) {
            const u16 h = static_cast<u16>(v);
            *native_hi = static_cast<HiT>((h >> 8) & 0xFFu);
            *native_lo = static_cast<LoT>(h & 0xFFu);
            if constexpr (Mirror) {
                lift_store<AsT>(guest_addr, v);
            }
        } else {
            lift_store<AsT>(guest_addr, v);
        }
    }
    P<AsT> operator&() const noexcept { return P<AsT>(guest_addr); }
    operator AsT() const { return load(); }
    const HybridBeTwoBytesMirrorCell& operator=(AsT v) const {
        store(v);
        return *this;
    }
};
template <class AsT, class HiT, class LoT>
using HybridNativeBeTwoBytesCell = HybridBeTwoBytesMirrorCell<AsT, HiT, LoT, false>;

// Hybrid mirror proxy over a big-endian 16-bit halfword stored in N64 byte order
// inside a std::array<u8, 2> gap field.
template <class AsT, bool Mirror = true>
struct HybridBeGapHalfMirrorCell {
    static_assert(sizeof(AsT) == 2);
    using value_type = AsT;
    std::array<u8, 2>* native_bytes;
    u32 guest_addr;

    constexpr HybridBeGapHalfMirrorCell(std::array<u8, 2>* ptr, u32 addr) noexcept
        : native_bytes(ptr), guest_addr(addr) {}

    AsT load() const {
        if (native_bytes) {
            const u16 h = static_cast<u16>((static_cast<u16>((*native_bytes)[0]) << 8)
                        | static_cast<u16>((*native_bytes)[1]));
            return static_cast<AsT>(h);
        }
        return lift_load<AsT>(guest_addr);
    }
    void store(AsT v) const {
        if (native_bytes) {
            const u16 h = static_cast<u16>(v);
            (*native_bytes)[0] = static_cast<u8>((h >> 8) & 0xFFu);
            (*native_bytes)[1] = static_cast<u8>(h & 0xFFu);
            if constexpr (Mirror) {
                lift_store<AsT>(guest_addr, v);
            }
        } else {
            lift_store<AsT>(guest_addr, v);
        }
    }
    P<AsT> operator&() const noexcept { return P<AsT>(guest_addr); }
    operator AsT() const { return load(); }
    const HybridBeGapHalfMirrorCell& operator=(AsT v) const {
        store(v);
        return *this;
    }
};
template <class AsT>
using HybridNativeBeGapHalfCell = HybridBeGapHalfMirrorCell<AsT, false>;

// Hybrid mirror proxy over a big-endian 32-bit word/guest-pointer stored in N64 byte order
// inside a std::array<u8, 4> gap field (e.g. MenuRow linked_row at +0x70).
template <bool Mirror = true>
struct HybridBeGapGuestPtrCell {
    using value_type = P<void>;
    std::array<u8, 4>* native_bytes;
    u32 guest_addr;

    constexpr HybridBeGapGuestPtrCell(std::array<u8, 4>* ptr, u32 addr) noexcept
        : native_bytes(ptr), guest_addr(addr) {}

    P<void> load() const {
        if (native_bytes) {
            const u32 w = (static_cast<u32>((*native_bytes)[0]) << 24)
                        | (static_cast<u32>((*native_bytes)[1]) << 16)
                        | (static_cast<u32>((*native_bytes)[2]) << 8)
                        | static_cast<u32>((*native_bytes)[3]);
            return P<void>(w);
        }
        return lift_load<P<void>>(guest_addr);
    }
    void store(P<void> v) const {
        if (native_bytes) {
            const u32 w = v.a;
            (*native_bytes)[0] = static_cast<u8>((w >> 24) & 0xFFu);
            (*native_bytes)[1] = static_cast<u8>((w >> 16) & 0xFFu);
            (*native_bytes)[2] = static_cast<u8>((w >> 8) & 0xFFu);
            (*native_bytes)[3] = static_cast<u8>(w & 0xFFu);
            if constexpr (Mirror) {
                lift_store<P<void>>(guest_addr, v);
            }
        } else {
            lift_store<P<void>>(guest_addr, v);
        }
    }
    P<P<void>> operator&() const noexcept { return P<P<void>>(guest_addr); }
    operator P<void>() const { return load(); }
    explicit operator u32() const { return load().a; }
    explicit operator s32() const { return static_cast<s32>(load().a); }
    const HybridBeGapGuestPtrCell& operator=(P<void> v) const {
        store(v);
        return *this;
    }
    const HybridBeGapGuestPtrCell& operator=(s32 v) const {
        store(P<void>(static_cast<u32>(v)));
        return *this;
    }
    const HybridBeGapGuestPtrCell& operator=(u32 v) const {
        store(P<void>(v));
        return *this;
    }
};
using HybridBeGapGuestPtrMirrorCell = HybridBeGapGuestPtrCell<true>;
using HybridNativeBeGapGuestPtrCell = HybridBeGapGuestPtrCell<false>;

// Big-endian high-byte sub-field proxy inside a 16-bit field (e.g. s8 at +0x94 inside u16 match_flags).
template <class AsT, class StorageT, bool Mirror = true>
struct HybridBeHighByteMirrorCell {
    static_assert(sizeof(AsT) == 1 && sizeof(StorageT) == 2);
    using value_type = AsT;
    StorageT* native_ptr;
    u32 guest_addr;

    constexpr HybridBeHighByteMirrorCell(StorageT* ptr, u32 addr) noexcept
        : native_ptr(ptr), guest_addr(addr) {}

    AsT load() const {
        return native_ptr
            ? static_cast<AsT>((static_cast<u16>(*native_ptr) >> 8) & 0xFFu)
            : lift_load<AsT>(guest_addr);
    }
    void store(AsT v) const {
        if (native_ptr) {
            *native_ptr = static_cast<StorageT>(
                (static_cast<u16>(*native_ptr) & 0x00FFu) | (static_cast<u16>(static_cast<u8>(v)) << 8));
            if constexpr (Mirror) {
                lift_store<AsT>(guest_addr, v);
            }
        } else {
            lift_store<AsT>(guest_addr, v);
        }
    }
    P<AsT> operator&() const noexcept { return P<AsT>(guest_addr); }
    operator AsT() const { return load(); }
    const HybridBeHighByteMirrorCell& operator=(AsT v) const {
        store(v);
        return *this;
    }
};
template <class AsT, class StorageT>
using HybridNativeBeHighByteCell = HybridBeHighByteMirrorCell<AsT, StorageT, false>;

// Big-endian byte sub-field proxy at ByteIdx (0=MSB..3=LSB) inside a 32-bit int/float field.
template <class AsT, class StorageT, unsigned ByteIdx, bool Mirror = true>
struct HybridBeWordByteMirrorCell {
    static_assert(sizeof(AsT) == 1 && sizeof(StorageT) == 4 && ByteIdx < 4u);
    static constexpr unsigned kShift = (3u - ByteIdx) * 8u;
    using value_type = AsT;
    StorageT* native_ptr;
    u32 guest_addr;

    constexpr HybridBeWordByteMirrorCell(StorageT* ptr, u32 addr) noexcept
        : native_ptr(ptr), guest_addr(addr) {}

    AsT load() const {
        if (native_ptr) {
            const u32 bits = std::bit_cast<u32>(*native_ptr);
            return static_cast<AsT>((bits >> kShift) & 0xFFu);
        }
        return lift_load<AsT>(guest_addr);
    }
    void store(AsT v) const {
        if (native_ptr) {
            const u32 mask = ~(0xFFu << kShift);
            const u32 bits = (std::bit_cast<u32>(*native_ptr) & mask)
                           | (static_cast<u32>(static_cast<u8>(v)) << kShift);
            *native_ptr = std::bit_cast<StorageT>(bits);
            if constexpr (Mirror) {
                lift_store<AsT>(guest_addr, v);
            }
        } else {
            lift_store<AsT>(guest_addr, v);
        }
    }
    P<AsT> operator&() const noexcept { return P<AsT>(guest_addr); }
    operator AsT() const { return load(); }
    const HybridBeWordByteMirrorCell& operator=(AsT v) const {
        store(v);
        return *this;
    }
};
template <class AsT, class StorageT, unsigned ByteIdx>
using HybridNativeBeWordByteCell = HybridBeWordByteMirrorCell<AsT, StorageT, ByteIdx, false>;

// Big-endian 32-bit word split across a leading u8 field and a 3-byte trailing gap
// (e.g. Wrestler::anim_record_w at +0x2E8..+0x2EB).
template <bool Mirror = true>
struct HybridBeByteAnd3BytesCell {
    using value_type = s32;
    u8* native_b0;
    std::array<u8, 3>* native_tail;
    u32 guest_addr;

    constexpr HybridBeByteAnd3BytesCell(u8* b0, std::array<u8, 3>* tail, u32 addr) noexcept
        : native_b0(b0), native_tail(tail), guest_addr(addr) {}

    s32 load() const {
        if (native_b0 && native_tail) {
            const u32 w = (static_cast<u32>(*native_b0) << 24)
                        | (static_cast<u32>((*native_tail)[0]) << 16)
                        | (static_cast<u32>((*native_tail)[1]) << 8)
                        | static_cast<u32>((*native_tail)[2]);
            return static_cast<s32>(w);
        }
        return lift_load<s32>(guest_addr);
    }
    void store(s32 v) const {
        if (native_b0 && native_tail) {
            const u32 w = static_cast<u32>(v);
            *native_b0 = static_cast<u8>((w >> 24) & 0xFFu);
            (*native_tail)[0] = static_cast<u8>((w >> 16) & 0xFFu);
            (*native_tail)[1] = static_cast<u8>((w >> 8) & 0xFFu);
            (*native_tail)[2] = static_cast<u8>(w & 0xFFu);
            if constexpr (Mirror) {
                lift_store<s32>(guest_addr, v);
            }
        } else {
            lift_store<s32>(guest_addr, v);
        }
    }
    P<s32> operator&() const noexcept { return P<s32>(guest_addr); }
    operator s32() const { return load(); }
    const HybridBeByteAnd3BytesCell& operator=(s32 v) const {
        store(v);
        return *this;
    }
};
using HybridBeByteAnd3BytesMirrorCell = HybridBeByteAnd3BytesCell<true>;
using HybridNativeBeByteAnd3BytesCell = HybridBeByteAnd3BytesCell<false>;

// Unwrap any Cell / Hybrid*MirrorCell proxy to its underlying value type (found via ADL
// by lift_plain(v) in lift_call.h and native_direct_call.h).
template <class T, CellMode Mode>
inline T lift_plain(const Cell<T, Mode>& c) { return c.load(); }
template <class AsT, class StorageT>
inline AsT lift_plain(const BitCastCell<AsT, StorageT>& c) { return c.load(); }
template <class T, bool Mirror>
inline T lift_plain(const HybridMirrorCell<T, Mirror>& c) { return c.load(); }
template <class AsT, class StorageT, bool Mirror>
inline AsT lift_plain(const HybridBitCastMirrorCell<AsT, StorageT, Mirror>& c) { return c.load(); }
template <class AsT, std::size_t N, bool Mirror>
inline AsT lift_plain(const HybridArrayBitCastMirrorCell<AsT, N, Mirror>& c) { return c.load(); }
template <class StorageT, bool Mirror>
inline u8 lift_plain(const HybridBeLowByteMirrorCell<StorageT, Mirror>& c) { return c.load(); }
template <class AsT, class StorageT, bool Mirror>
inline AsT lift_plain(const HybridBeLowHalfMirrorCell<AsT, StorageT, Mirror>& c) { return c.load(); }
template <class AsT, class StorageT, bool Mirror>
inline AsT lift_plain(const HybridBeHighHalfMirrorCell<AsT, StorageT, Mirror>& c) { return c.load(); }
template <bool Mirror>
inline P<void> lift_plain(const HybridGuestPtrCell<Mirror>& c) { return c.load(); }
template <bool Mirror>
inline s32 lift_plain(const HybridBeHalfAndBytesCell<Mirror>& c) { return c.load(); }
template <class AsT, class HiT, class LoT, bool Mirror>
inline AsT lift_plain(const HybridBeTwoHalvesMirrorCell<AsT, HiT, LoT, Mirror>& c) { return c.load(); }
template <class AsT, class HiT, class LoT, bool Mirror>
inline AsT lift_plain(const HybridBeTwoBytesMirrorCell<AsT, HiT, LoT, Mirror>& c) { return c.load(); }
template <class AsT, bool Mirror>
inline AsT lift_plain(const HybridBeGapHalfMirrorCell<AsT, Mirror>& c) { return c.load(); }
template <bool Mirror>
inline P<void> lift_plain(const HybridBeGapGuestPtrCell<Mirror>& c) { return c.load(); }
template <class AsT, class StorageT, bool Mirror>
inline AsT lift_plain(const HybridBeHighByteMirrorCell<AsT, StorageT, Mirror>& c) { return c.load(); }
template <class AsT, class StorageT, unsigned ByteIdx, bool Mirror>
inline AsT lift_plain(const HybridBeWordByteMirrorCell<AsT, StorageT, ByteIdx, Mirror>& c) { return c.load(); }
template <bool Mirror>
inline s32 lift_plain(const HybridBeByteAnd3BytesCell<Mirror>& c) { return c.load(); }

}  // namespace nm
