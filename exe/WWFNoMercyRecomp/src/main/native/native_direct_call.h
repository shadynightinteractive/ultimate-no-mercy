// native_direct_call.h -- Zero-overhead typed argument/return adaptation for direct
// native-to-native C++ calls (replacing N64 register/stack lift_call marshalling).
//
// OVERVIEW
// The original game code passes arguments and results through emulated MIPS
// registers held in a recomp_context. Once both the caller and the callee are
// native C++, that round trip is wasted work. The helpers here let native code
// call native code with ordinary typed arguments, while still keeping the
// register image correct for any not-yet-converted code that reads it.
//
// REGISTER CONTRACT (MIPS o32, as stored in recomp_context)
//   r4..r7   ($a0..$a3)  first four integer / pointer arguments
//   r29+0x10 (stack)     fifth argument and onward, 4 bytes each
//   r2       ($v0)       integer / pointer return value (sign-extended 32-bit)
//   f0                   floating-point return value (.fl = f32, .d = f64)
//   r28      ($gp)       active wrestler slot count (see nm_slot_count)
//
// WHICH HELPER TO USE
//   nm_arg<T>(v)          convert one value to the parameter type a callee wants
//   nm_call_r2 / _f0      call a native function, read its result from $v0 / f0
//   nm_lookup_void / _r2  call a function known only by its RDRAM address
//   nm_tail_r2 / _f0      publish a native result into $v0 / f0 for register readers
//   nm_ret_r2 / _f0       publish the result AND return it typed (one-line return)
//   Scoped*Regs           save / restore registers around a call that clobbers them
#pragma once
#include <cstring>
#include <type_traits>
#include <utility>
#include "lift_call.h"
#include "nm_native_state.h"

namespace native {

// nm_arg<To>(v) -- Converts one argument to the type the callee expects.
// Accepts plain integers, floats, and the lifted wrapper types (anything with an
// address member .a). Rules, all resolved at compile time:
//   - same type after lift_plain(): passed through unchanged;
//   - to a wrapper / view type: built from the source address or 32-bit value;
//   - f32 <-> integer or wrapper: the 32 raw bits are copied (a register image),
//     NOT a numeric conversion;
//   - float <-> float, and anything to or from f64: ordinary numeric cast;
//   - integer <-> integer: ordinary cast.
// Use it at every call boundary where the two sides disagree on a parameter type.
template <class To, class From>
inline To nm_arg(From v) {
    auto p = lift_plain(v);
    using P0 = decltype(p);
    if constexpr (std::is_same_v<To, P0>) {
        return p;
    } else if constexpr (std::is_class_v<To>) {
        if constexpr (std::is_class_v<P0>) {
            return To(p.a);
        } else if constexpr (std::is_floating_point_v<P0> && sizeof(P0) == 4) {
            u32 w = 0;
            std::memcpy(&w, &p, 4);
            return To(w);
        } else {
            return To((u32)p);
        }
    } else if constexpr (std::is_floating_point_v<To>) {
        if constexpr (std::is_floating_point_v<P0>) {
            return (To)p;
        } else if constexpr (std::is_same_v<To, f32>) {
            u32 w = 0;
            if constexpr (std::is_class_v<P0>) {
                w = p.a;
            } else {
                w = (u32)p;
            }
            f32 out = 0.0f;
            std::memcpy(&out, &w, 4);
            return out;
        } else {
            return (To)p;
        }
    } else {
        if constexpr (std::is_class_v<P0>) {
            return (To)p.a;
        } else if constexpr (std::is_same_v<P0, f32>) {
            u32 w = 0;
            std::memcpy(&w, &p, 4);
            return (To)w;
        } else {
            return (To)p;
        }
    }
}

// nm_call_r2<R>(fn, ctx, args...) -- Calls fn(ctx, args...) and returns the
// integer / pointer result the callee left in $v0 (ctx->r2), typed as R.
// Use when the callee is native but still reports its result through the register.
template <class R, class Fn, class... Args>
inline R nm_call_r2(Fn&& fn, recomp_context* ctx, Args&&... args) {
    fn(ctx, std::forward<Args>(args)...);
    if constexpr (std::is_class_v<R>) {
        return R((u32)ctx->r2);
    } else {
        return (R)(u32)ctx->r2;
    }
}

// nm_call_f0<R>(fn, ctx, args...) -- Same as nm_call_r2 for floating-point results:
// reads f0 as f32 or f64, or reinterprets the f32 bits for any other R.
template <class R, class Fn, class... Args>
inline R nm_call_f0(Fn&& fn, recomp_context* ctx, Args&&... args) {
    fn(ctx, std::forward<Args>(args)...);
    if constexpr (std::is_same_v<R, f32>) {
        return ctx->f0.fl;
    } else if constexpr (std::is_same_v<R, f64>) {
        return ctx->f0.d;
    } else {
        return nm_arg<R>(ctx->f0.fl);
    }
}

// nm_lookup_void(ctx, fn_addr, a0..a4) -- Calls the function registered for the
// RDRAM address fn_addr (overlay code, function pointers, mod-hooked entries).
// Overloads take zero to five arguments: the first four are sign-extended into
// $a0..$a3, the fifth is written to the caller stack slot at $sp+0x10.
// No registers are saved; wrap the call in a Scoped*Regs guard if the caller
// still needs its own argument or return registers afterwards.
inline void nm_lookup_void(recomp_context* ctx, u32 fn_addr) {
    LOOKUP_FUNC(fn_addr)(lift_rdram, ctx);
}
template <class A0>
inline void nm_lookup_void(recomp_context* ctx, u32 fn_addr, A0 a0) {
    ctx->r4 = (gpr)(int64_t)nm_arg<s32>(a0);
    LOOKUP_FUNC(fn_addr)(lift_rdram, ctx);
}
template <class A0, class A1>
inline void nm_lookup_void(recomp_context* ctx, u32 fn_addr, A0 a0, A1 a1) {
    ctx->r4 = (gpr)(int64_t)nm_arg<s32>(a0);
    ctx->r5 = (gpr)(int64_t)nm_arg<s32>(a1);
    LOOKUP_FUNC(fn_addr)(lift_rdram, ctx);
}
template <class A0, class A1, class A2>
inline void nm_lookup_void(recomp_context* ctx, u32 fn_addr, A0 a0, A1 a1, A2 a2) {
    ctx->r4 = (gpr)(int64_t)nm_arg<s32>(a0);
    ctx->r5 = (gpr)(int64_t)nm_arg<s32>(a1);
    ctx->r6 = (gpr)(int64_t)nm_arg<s32>(a2);
    LOOKUP_FUNC(fn_addr)(lift_rdram, ctx);
}
template <class A0, class A1, class A2, class A3>
inline void nm_lookup_void(recomp_context* ctx, u32 fn_addr, A0 a0, A1 a1, A2 a2, A3 a3) {
    ctx->r4 = (gpr)(int64_t)nm_arg<s32>(a0);
    ctx->r5 = (gpr)(int64_t)nm_arg<s32>(a1);
    ctx->r6 = (gpr)(int64_t)nm_arg<s32>(a2);
    ctx->r7 = (gpr)(int64_t)nm_arg<s32>(a3);
    LOOKUP_FUNC(fn_addr)(lift_rdram, ctx);
}
template <class A0, class A1, class A2, class A3, class A4>
inline void nm_lookup_void(recomp_context* ctx, u32 fn_addr, A0 a0, A1 a1, A2 a2, A3 a3, A4 a4) {
    ctx->r4 = (gpr)(int64_t)nm_arg<s32>(a0);
    ctx->r5 = (gpr)(int64_t)nm_arg<s32>(a1);
    ctx->r6 = (gpr)(int64_t)nm_arg<s32>(a2);
    ctx->r7 = (gpr)(int64_t)nm_arg<s32>(a3);
    lift_write32((u32)ctx->r29 + 0x10u, nm_arg<u32>(a4));
    LOOKUP_FUNC(fn_addr)(lift_rdram, ctx);
}

// nm_lookup_r2(ctx, fn_addr, args...) -- nm_lookup_void plus the callee's $v0
// result returned as s32.
template <class... Args>
inline s32 nm_lookup_r2(recomp_context* ctx, u32 fn_addr, Args... args) {
    nm_lookup_void(ctx, fn_addr, args...);
    return (s32)(u32)ctx->r2;
}

// nm_tail_r2(ctx, v) -- Stores a native result into $v0 (sign-extended 32-bit;
// wrappers store their address, f32 stores its raw bits). Call it last in a
// native function whose callers may still read the result from the register.
template <class T>
inline void nm_tail_r2(recomp_context* ctx, T v) {
    auto p = lift_plain(v);
    using P0 = decltype(p);
    if constexpr (std::is_class_v<P0>) {
        ctx->r2 = (gpr)(int64_t)(s32)p.a;
    } else if constexpr (std::is_floating_point_v<P0> && sizeof(P0) == 4) {
        u32 w = 0;
        std::memcpy(&w, &p, 4);
        ctx->r2 = (gpr)(int64_t)(s32)w;
    } else {
        ctx->r2 = (gpr)(int64_t)(s32)(u32)p;
    }
}

// nm_tail_f0(ctx, v) -- Floating-point counterpart of nm_tail_r2: stores f32 into
// f0.fl, f64 into f0.d, and any other type as reinterpreted f32 bits.
template <class T>
inline void nm_tail_f0(recomp_context* ctx, T v) {
    auto p = lift_plain(v);
    if constexpr (std::is_same_v<decltype(p), f32>) {
        ctx->f0.fl = p;
    } else if constexpr (std::is_same_v<decltype(p), f64>) {
        ctx->f0.d = p;
    } else {
        ctx->f0.fl = nm_arg<f32>(p);
    }
}

// nm_ret_r2<R>(ctx, v) -- Publishes v into $v0 and also returns it as R, so a
// converted function can end with: return nm_ret_r2<R>(ctx, value);
template <class R, class T>
inline R nm_ret_r2(recomp_context* ctx, T v) {
    nm_tail_r2(ctx, v);
    return nm_arg<R>(v);
}

// nm_ret_f0<R>(ctx, v) -- Publishes v into f0 and also returns it as R.
template <class R, class T>
inline R nm_ret_f0(recomp_context* ctx, T v) {
    nm_tail_f0(ctx, v);
    return nm_arg<R>(v);
}

// --- Scoped register guards -------------------------------------------------
// Each guard copies a set of registers when constructed and writes them back when
// it goes out of scope. Declare one before a nested call that overwrites registers
// the surrounding code (or its register-reading caller) still depends on.

// ScopedArgRegs -- preserves $v0, $v1 and $a0..$a3 (results and all four arguments).
struct ScopedArgRegs {
    recomp_context* c;
    gpr r2, r3, r4, r5, r6, r7;
    explicit ScopedArgRegs(recomp_context* ctx)
        : c(ctx), r2(ctx->r2), r3(ctx->r3), r4(ctx->r4), r5(ctx->r5), r6(ctx->r6), r7(ctx->r7) {}
    ~ScopedArgRegs() {
        c->r2 = r2; c->r3 = r3; c->r4 = r4; c->r5 = r5; c->r6 = r6; c->r7 = r7;
    }
};

// ScopedRetArgRegs -- preserves $v0, $v1, $a0 and $a1.
struct ScopedRetArgRegs {
    recomp_context* c;
    gpr r2, r3, r4, r5;
    explicit ScopedRetArgRegs(recomp_context* ctx)
        : c(ctx), r2(ctx->r2), r3(ctx->r3), r4(ctx->r4), r5(ctx->r5) {}
    ~ScopedRetArgRegs() {
        c->r2 = r2; c->r3 = r3; c->r4 = r4; c->r5 = r5;
    }
};

// ScopedRetRegs -- preserves the two result registers $v0 and $v1 only.
struct ScopedRetRegs {
    recomp_context* c;
    gpr r2, r3;
    explicit ScopedRetRegs(recomp_context* ctx) : c(ctx), r2(ctx->r2), r3(ctx->r3) {}
    ~ScopedRetRegs() { c->r2 = r2; c->r3 = r3; }
};

// ScopedA0A1Regs -- preserves the first two argument registers $a0 and $a1 only.
struct ScopedA0A1Regs {
    recomp_context* c;
    gpr r4, r5;
    explicit ScopedA0A1Regs(recomp_context* ctx) : c(ctx), r4(ctx->r4), r5(ctx->r5) {}
    ~ScopedA0A1Regs() { c->r4 = r4; c->r5 = r5; }
};

// Reads the active match wrestler slot count (4, 5, or 6) set by six_rw_run_overlay.
inline s32 nm_slot_count() noexcept {
    return nm::state::tier1().six_man.active_slot_count;
}

} // namespace native

// The helpers are exported to the global namespace so call sites can use the
// short names without a native:: prefix.
using native::nm_arg;
using native::nm_call_r2;
using native::nm_call_f0;
using native::nm_lookup_void;
using native::nm_lookup_r2;
using native::nm_tail_r2;
using native::nm_tail_f0;
using native::nm_ret_r2;
using native::nm_ret_f0;
using native::nm_slot_count;

// Included last on purpose: the libultra wrappers are built on nm_arg above.
#include "nm_libultra.h"
