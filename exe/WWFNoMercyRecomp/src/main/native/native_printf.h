// native_printf.h -- Host-side N64 C library printf engine (namespace native::fmt).
// Implements the exact formatting, padding, integer, and floating-point layout rules
// of the original N64 printf cluster without requiring guest stack frames or recomp_context.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include "lift_call.h"
#include "lift_mem.h"
#include "lifted_overrides.h"
#include "nm_globals.h"
#include "nm_views.h"

namespace native::fmt {

// Host copy of the _Pft print-field record.
struct Field {
    union {
        s64 ll;
        f64 ld;
        u64 bits;
    } v{};
    u8 ac[0x20]{};       // prefix + digits (replaces guest frame +0x48)
    u8* s = nullptr;     // body text inside ac, or nullptr when body is a guest string
    u32 s_guest = 0;     // %s argument (guest address) when s == nullptr
    s32 n0 = 0, nz0 = 0, n1 = 0, nz1 = 0, n2 = 0, nz2 = 0;
    s32 prec = -1, width = 0, nchar = 0;
    u32 flags = 0;
    s8 qual = 0;
};

// Output destination. Return false to stop early (matching a 0 return from the guest callback).
struct Sink {
    virtual bool put_guest(u32 text, s32 count) = 0;
    virtual bool put_host(const u8* text, s32 count) = 0;
protected:
    ~Sink() = default;
};

// Argument source following N64 o32 va_list alignment rules.
struct Args {
    virtual u32 next_word() = 0;
    virtual u64 next_dword() = 0;
protected:
    ~Args() = default;
};

// Sinks

struct GuestBufferSink final : Sink {
    u32 cursor;
    explicit GuestBufferSink(u32 dst) : cursor(dst) {}
    bool put_guest(u32 text, s32 count) override {
        native::mem_copy_bytes(P<u8>(cursor), P<u8>(text), count);
        cursor += static_cast<u32>(count);
        return cursor != 0u;
    }
    bool put_host(const u8* text, s32 count) override {
        for (s32 i = 0; i < count; ++i) {
            *P<u8>(cursor + static_cast<u32>(i)) = text[i];
        }
        cursor += static_cast<u32>(count);
        return cursor != 0u;
    }
};

struct HostBufferSink final : Sink {
    char* dst;
    size_t cap;
    size_t pos = 0;
    HostBufferSink(char* buf, size_t capacity) : dst(buf), cap(capacity) {}
    bool put_guest(u32 text, s32 count) override {
        for (s32 i = 0; i < count; ++i) {
            const u8 ch = *P<u8>(text + static_cast<u32>(i));
            if (pos + 1 < cap) {
                dst[pos] = static_cast<char>(ch);
            }
            ++pos;
        }
        return true;
    }
    bool put_host(const u8* text, s32 count) override {
        for (s32 i = 0; i < count; ++i) {
            if (pos + 1 < cap) {
                dst[pos] = static_cast<char>(text[i]);
            }
            ++pos;
        }
        return true;
    }
    void terminate() {
        if (cap > 0) {
            dst[(pos < cap) ? pos : (cap - 1)] = '\0';
        }
    }
};

struct GuestCallbackSink final : Sink {
    recomp_context* ctx;
    u32 fn_addr;
    s32 state;
    u32 scratch;
    GuestCallbackSink(recomp_context* c, u32 fn, s32 st, u32 scratch_addr)
        : ctx(c), fn_addr(fn), state(st), scratch(scratch_addr) {}
    bool put_guest(u32 text, s32 count) override {
        state = native::dispatch_printf_output(ctx, fn_addr, state, static_cast<s32>(text), count);
        return state != 0;
    }
    bool put_host(const u8* text, s32 count) override {
        s32 off = 0;
        while (off < count) {
            const s32 chunk = (count - off > 0x20) ? 0x20 : (count - off);
            for (s32 i = 0; i < chunk; ++i) {
                *P<u8>(scratch + static_cast<u32>(i)) = text[off + i];
            }
            state = native::dispatch_printf_output(ctx, fn_addr, state, static_cast<s32>(scratch), chunk);
            if (state == 0) {
                return false;
            }
            off += chunk;
        }
        return true;
    }
};

// Argument sources

struct WordArgs final : Args {
    u32 w[2];
    u32 i = 0;
    WordArgs(u32 a2, u32 a3) : w{a2, a3} {}
    u32 next_word() override {
        return (i < 2u) ? w[i++] : (++i, 0u);
    }
    u64 next_dword() override {
        i = (i + 1u) & ~1u;
        const u64 hi = next_word();
        const u64 lo = next_word();
        return (hi << 32) | lo;
    }
};

struct GuestVaList final : Args {
    u32 ap;
    explicit GuestVaList(u32 p) : ap(p) {}
    u32 next_word() override {
        ap = (ap + 3u) & ~3u;
        const u32 v = *P<u32>(ap);
        ap += 4u;
        return v;
    }
    u64 next_dword() override {
        ap = (ap + 7u) & ~7u;
        const u64 hi = *P<u32>(ap);
        const u64 lo = *P<u32>(ap + 4u);
        ap += 8u;
        return (hi << 32) | lo;
    }
};

// ABI adapter helpers for converting between guest _Pft records and host Field.

inline void field_load_from_pft(u32 pft, Field& f) {
    const auto fmt = nm::view::PftView(pft);
    f = Field{};
    const u32 hi = static_cast<u32>(static_cast<s32>(fmt.value()));
    const u32 lo = static_cast<u32>(static_cast<s32>(fmt.value_low()));
    f.v.bits = (static_cast<u64>(hi) << 32) | static_cast<u64>(lo);
    f.s = f.ac;
    f.s_guest = static_cast<u32>(static_cast<s32>(fmt.s()));
    f.n0 = fmt.n0();
    f.nz0 = fmt.nz0();
    f.n1 = fmt.n1();
    f.nz1 = fmt.nz1();
    f.n2 = fmt.n2();
    f.nz2 = fmt.nz2();
    f.prec = fmt.precision();
    f.width = fmt.width();
    f.nchar = fmt.nchar();
    f.flags = static_cast<u32>(static_cast<s32>(fmt.flags()));
    f.qual = fmt.qualifier();
}

inline void field_store_to_pft(u32 pft, const Field& f, s32 copy_start, s32 copy_count) {
    const auto fmt = nm::view::PftView(pft);
    fmt.value() = static_cast<s32>(static_cast<u32>(f.v.bits >> 32));
    fmt.value_low() = static_cast<s32>(static_cast<u32>(f.v.bits & 0xFFFFFFFFu));
    fmt.n0() = f.n0;
    fmt.nz0() = f.nz0;
    fmt.n1() = f.n1;
    fmt.nz1() = f.nz1;
    fmt.n2() = f.n2;
    fmt.nz2() = f.nz2;
    fmt.precision() = f.prec;
    fmt.width() = f.width;
    fmt.nchar() = f.nchar;
    fmt.flags() = static_cast<s32>(f.flags);
    fmt.qualifier() = f.qual;
    if (copy_count > 0) {
        const u32 dst = f.s_guest + static_cast<u32>(copy_start);
        for (s32 i = 0; i < copy_count; ++i) {
            *P<u8>(dst + static_cast<u32>(i)) = f.ac[copy_start + i];
        }
    }
}

// Formats a 64-bit integer into f.s (host port of rom_printf_integer_to_text / _Litob).
inline void integer_to_text(Field& f, s8 type) {
    const u32 digits_addr = (type == 'X') ? nm::addr::printf_hex_digits_upper : nm::addr::printf_hex_digits_lower;
    u32 base;
    if (type == 'o') {
        base = 8u;
    } else if (type == 'x' || type == 'X') {
        base = 16u;
    } else {
        base = 10u;
    }

    u64 uval = f.v.bits;
    if ((type == 'd' || type == 'i') && (uval & 0x8000000000000000ULL) != 0ULL) {
        uval = 0ULL - uval;
    }

    u8 buf[24]{};
    s32 i = 24;
    if (uval != 0u || f.prec != 0) {
        i = 23;
        const u32 rem = static_cast<u32>(uval % base);
        buf[23] = *P<u8>(digits_addr + rem);
    }
    uval /= base;

    while (uval > 0u && i > 0) {
        const u32 rem = static_cast<u32>(uval % base);
        uval /= base;
        --i;
        buf[i] = *P<u8>(digits_addr + rem);
    }

    f.v.bits = uval;

    const s32 len = 24 - i;
    f.n1 = len;
    if (len > 0) {
        std::memcpy(f.s, buf + i, static_cast<size_t>(len));
    }

    if (f.n1 < f.prec) {
        f.nz0 = f.prec - f.n1;
    }
    if (f.prec < 0 && (f.flags & 0x14u) == 0x10u) {
        const s32 pad = f.width - f.n0 - f.nz0 - f.n1;
        if (pad > 0) {
            f.nz0 += pad;
        }
    }
}

// Lays out floating-point digits for %e, %f, %g (host port of gwm_printf_gen_ld / _Genld).
inline void gen_ld(Field& f, s8 code, const u8* digits, s16 count, s16 exponent) {
    const u8 zero_byte = *P<u8>(nm::addr::printf_zero_text);
    const u8* digit_ptr = digits;
    s32 fmt_code = static_cast<s32>(code);
    s32 digit_count = static_cast<s32>(count);
    s32 exp_val = static_cast<s32>(exponent);

    if ((digit_count << 16) <= 0) {
        digit_count = 1;
        digit_ptr = &zero_byte;
    }

    const s32 code_2 = static_cast<s32>(code);
    bool use_fixed = (code_2 == 0x66);
    if (!use_fixed && ((code_2 == 0x67) | (code_2 == 0x47)) != 0) {
        const s32 exp2 = static_cast<s32>(static_cast<s16>(exponent));
        if (exp2 >= -4 && exp2 < f.prec) {
            use_fixed = true;
        } else {
            const s32 tv0 = static_cast<s32>(static_cast<s8>(fmt_code));
            const s32 is_g = (tv0 == 0x67) ? 1 : 0;
            if ((is_g | (tv0 == 0x47)) != 0) {
                const s32 c16 = static_cast<s32>(static_cast<s16>(digit_count));
                if (c16 < f.prec) {
                    f.prec = c16;
                }
                const s32 pm1 = f.prec - 1;
                f.prec = (pm1 < 0) ? 0 : pm1;
                fmt_code = ((-is_g) & 0x65) | 0x45;
            }
        }
    }

    if (!use_fixed) {
        f.s[f.n1++] = digit_ptr[0];
        if (f.prec > 0 || (f.flags & 8u) != 0u) {
            f.s[f.n1++] = static_cast<u8>(0x2E);
        }
        const s32 rem = digit_count - 1;
        if (f.prec > 0) {
            const s32 cnt = (f.prec < static_cast<s32>(static_cast<s16>(rem))) ? f.prec : rem;
            const s32 ts0 = static_cast<s32>(static_cast<s16>(cnt));
            if (ts0 > 0) {
                std::memcpy(f.s + f.n1, digit_ptr + 1, static_cast<size_t>(ts0));
            }
            f.n1 += ts0;
            f.nz1 = f.prec - ts0;
        }
        u8* const ts2 = f.s + f.n1;
        ts2[0] = static_cast<u8>(fmt_code);
        u8* p = ts2 + 2;
        if ((exp_val & 0x8000) == 0) {
            ts2[1] = static_cast<u8>(0x2B);
        } else {
            ts2[1] = static_cast<u8>(0x2D);
            exp_val = -exp_val;
        }
        const s32 e16 = static_cast<s32>(static_cast<s16>(exp_val));
        if (e16 >= 0x64) {
            if (e16 >= 0x3E8) {
                *p++ = static_cast<u8>((static_cast<s32>(static_cast<s16>(exp_val)) / 1000) + 0x30);
                exp_val = static_cast<s32>(static_cast<s16>(exp_val)) % 1000;
            }
            *p++ = static_cast<u8>((static_cast<s32>(static_cast<s16>(exp_val)) / 100) + 0x30);
            exp_val = static_cast<s32>(static_cast<s16>(exp_val)) % 100;
        }
        p[0] = static_cast<u8>((static_cast<s32>(static_cast<s16>(exp_val)) / 10) + 0x30);
        p[1] = static_cast<u8>((static_cast<s32>(static_cast<s16>(exp_val)) % 10) + 0x30);
        f.n2 = static_cast<s32>((p + 2) - ts2);
    } else {
        s32 int_digits = static_cast<s32>(exponent) + 1;
        if (code_2 != 0x66) {
            if ((f.flags & 8u) == 0u) {
                const s32 c16 = static_cast<s32>(static_cast<s16>(digit_count));
                if (c16 < f.prec) {
                    f.prec = c16;
                }
            }
            const s32 np = f.prec - static_cast<s32>(static_cast<s16>(int_digits));
            f.prec = (np < 0) ? 0 : np;
        }
        const s32 ts3 = static_cast<s32>(static_cast<s16>(int_digits));
        if (ts3 <= 0) {
            f.s[f.n1++] = static_cast<u8>(0x30);
            if (f.prec > 0 || (f.flags & 8u) != 0u) {
                f.s[f.n1++] = static_cast<u8>(0x2E);
            }
            if (f.prec < -static_cast<s32>(static_cast<s16>(int_digits))) {
                int_digits = -f.prec;
            }
            const s32 tv0_5 = static_cast<s32>(static_cast<s16>(int_digits));
            f.nz1 = -tv0_5;
            const s32 ta0_9 = f.prec + tv0_5;
            f.prec = ta0_9;
            if (ta0_9 < static_cast<s32>(static_cast<s16>(digit_count))) {
                digit_count = ta0_9;
            }
            const s32 ts0_2 = static_cast<s32>(static_cast<s16>(digit_count));
            f.n2 = ts0_2;
            if (ts0_2 > 0) {
                std::memcpy(f.s + f.n1, digit_ptr, static_cast<size_t>(ts0_2));
            }
            f.nz2 = f.prec - ts0_2;
        } else {
            const s32 ts0_3 = static_cast<s32>(static_cast<s16>(digit_count));
            if (ts0_3 < ts3) {
                if (ts0_3 > 0) {
                    std::memcpy(f.s + f.n1, digit_ptr, static_cast<size_t>(ts0_3));
                }
                f.nz1 = ts3 - ts0_3;
                f.n1 += ts0_3;
                if (f.prec > 0 || (f.flags & 8u) != 0u) {
                    f.s[f.n1] = static_cast<u8>(0x2E);
                    f.n2 += 1;
                }
                f.nz2 = f.prec;
            } else {
                if (ts3 > 0) {
                    std::memcpy(f.s + f.n1, digit_ptr, static_cast<size_t>(ts3));
                }
                s32 frac_digits = digit_count - int_digits;
                f.n1 += ts3;
                if (f.prec > 0 || (f.flags & 8u) != 0u) {
                    f.s[f.n1++] = static_cast<u8>(0x2E);
                }
                if (f.prec < static_cast<s32>(static_cast<s16>(frac_digits))) {
                    frac_digits = f.prec;
                }
                const s32 ts0_4 = static_cast<s32>(static_cast<s16>(frac_digits));
                if (ts0_4 > 0) {
                    std::memcpy(f.s + f.n1, digit_ptr + static_cast<s32>(static_cast<s16>(int_digits)), static_cast<size_t>(ts0_4));
                }
                f.n1 += ts0_4;
                f.nz1 = f.prec - ts0_4;
            }
        }
    }

    if ((f.flags & 0x14u) == 0x10u) {
        const s32 total = f.n0 + f.n1 + f.nz1 + f.n2 + f.nz2;
        if (total < f.width) {
            f.nz0 = f.width - total;
        }
    }
}

// Formats a double into f.s (host port of gwm_format_double_for_printf / _Ldtob).
inline void double_to_text(Field& f, s8 conversion) {
    u8 digits[0x20]{};
    s16 exp_out = 0;

    f64 abs_val = 0.0;
    std::memcpy(&abs_val, &f.v.bits, sizeof(abs_val));

    if (f.prec < 0) {
        f.prec = 6;
    } else if (f.prec == 0) {
        const s32 c2 = static_cast<s32>(conversion);
        if (c2 == 0x67 || c2 == 0x47) {
            f.prec = 1;
        }
    }

    f64 split_val = abs_val;
    const s32 split_res = static_cast<s32>(static_cast<s16>(native::chs_split_double_exponent_native(exp_out, split_val)));
    if (split_res == -1) {
        std::memcpy(&f.v.bits, &split_val, sizeof(split_val));
    }
    if (split_res > 0) {
        const u32 txt = (split_res == 2) ? nm::addr::printf_inf_text : nm::addr::printf_nan_text;
        f.n1 = 3;
        f.s[0] = *P<u8>(txt);
        f.s[1] = *P<u8>(txt + 1u);
        f.s[2] = *P<u8>(txt + 2u);
        return;
    }

    if (split_res == 0) {
        exp_out = 0;
        gen_ld(f, conversion, digits, 0, exp_out);
        return;
    }

    if (abs_val < 0.0) {
        abs_val = -abs_val;
    }

    const s32 tv1_4 = static_cast<s32>(exp_out);
    const s32 tv1_5 = ((tv1_4 * 0x7597) / 100000) - 4;
    const s32 tv0_2 = static_cast<s32>(static_cast<s16>(tv1_5));
    exp_out = static_cast<s16>(tv1_5);
    if (tv0_2 < 0) {
        s32 v1 = (-tv0_2 + 3) & ~3;
        exp_out = static_cast<s16>(-v1);
        if (v1 > 0) {
            u32 rec = nm::addr::printf_powers_of_ten;
            do {
                const s32 bit = v1 & 1;
                v1 >>= 1;
                if (bit != 0) {
                    abs_val *= *P<f64>(rec);
                }
                rec += 8u;
            } while (v1 > 0);
        }
    } else if (tv0_2 > 0) {
        f64 scale = nm::f64_1_20();
        const s32 tv0_4 = tv1_5 & ~3;
        s32 v1 = static_cast<s32>(static_cast<s16>(tv0_4));
        exp_out = static_cast<s16>(tv0_4);
        if (v1 > 0) {
            u32 rec = nm::addr::printf_powers_of_ten;
            do {
                const s32 bit = v1 & 1;
                v1 >>= 1;
                if (bit != 0) {
                    scale *= *P<f64>(rec);
                }
                rec += 8u;
            } while (v1 > 0);
        }
        abs_val /= scale;
    }

    s32 digits_wanted = (static_cast<s32>(conversion) == 0x66)
        ? (f.prec + 0xA + static_cast<s32>(exp_out))
        : (f.prec + 6);
    if (digits_wanted >= 0x14) {
        digits_wanted = 0x13;
    }

    digits[0] = static_cast<u8>(0x30);
    s32 chunk_write_idx = 1;
    const f64 d_1e8 = nm::f64_100000000();
    for (;;) {
        const s32 pos_s2 = (digits_wanted > 0) ? 1 : 0;
        const s32 pos_f = (abs_val > 0.0) ? 1 : 0;
        digits_wanted -= 8;
        if ((pos_s2 & pos_f) == 0) {
            break;
        }
        s32 chunk_val = LIFT_TRUNC_W_D(abs_val);
        s32 digit_write_idx = chunk_write_idx + 8;
        if (digits_wanted > 0) {
            abs_val = (abs_val - static_cast<f64>(chunk_val)) * d_1e8;
        }
        s32 chunk_idx = 7;
        if (chunk_val > 0) {
            do {
                if (chunk_idx < 0) {
                    break;
                }
                const s32 rem = chunk_val % 10;
                chunk_val /= 10;
                digit_write_idx -= 1;
                digits[digit_write_idx] = static_cast<u8>(rem + 0x30);
                chunk_idx -= 1;
            } while (chunk_val > 0);
        }
        while (chunk_idx >= 0) {
            digit_write_idx -= 1;
            digits[digit_write_idx] = static_cast<u8>(0x30);
            chunk_idx -= 1;
        }
        chunk_write_idx = digit_write_idx + 8;
    }

    s32 total_digits = chunk_write_idx - 1;
    exp_out = static_cast<s16>(static_cast<u16>(exp_out) + 7u);
    s32 digit_head_idx = 1;
    if (digits[1] == static_cast<u8>(0x30)) {
        do {
            digit_head_idx += 1;
            exp_out = static_cast<s16>(static_cast<u16>(exp_out) - 1u);
            total_digits -= 1;
        } while (digits[digit_head_idx] == static_cast<u8>(0x30));
    }

    const s32 conv3 = static_cast<s32>(conversion);
    s32 sig_digits = (conv3 == 0x66)
        ? (f.prec + 1 + static_cast<s32>(exp_out))
        : (f.prec + ((conv3 == 0x65) | (conv3 == 0x45)));
    if (total_digits < static_cast<s32>(static_cast<s16>(sig_digits))) {
        sig_digits = total_digits;
    }
    const s32 ta0_4 = static_cast<s32>(static_cast<s16>(sig_digits));
    if (ta0_4 <= 0) {
        gen_ld(f, conversion, digits + digit_head_idx, static_cast<s16>(ta0_4), exp_out);
        return;
    }

    u8 round_ch = static_cast<u8>(0x30);
    if (ta0_4 < total_digits) {
        round_ch = (digits[digit_head_idx + ta0_4] >= static_cast<u8>(0x35)) ? static_cast<u8>(0x39) : static_cast<u8>(0x30);
    }
    s32 round_idx = ta0_4 - 1;
    s32 round_pos = digit_head_idx + ta0_4 - 1;
    const u8 tv0_7 = digits[round_pos];
    if (tv0_7 == round_ch) {
        do {
            round_pos -= 1;
            sig_digits -= 1;
            round_idx -= 1;
        } while (digits[round_pos] == tv0_7);
    }
    const s32 tv1_7 = digit_head_idx + round_idx;
    if (round_ch == static_cast<u8>(0x39)) {
        digits[tv1_7] = static_cast<u8>(digits[tv1_7] + 1u);
    }
    if (round_idx < 0) {
        digit_head_idx -= 1;
        sig_digits += 1;
        exp_out = static_cast<s16>(static_cast<u16>(exp_out) + 1u);
    }
    gen_ld(f, conversion, digits + digit_head_idx, static_cast<s16>(sig_digits), exp_out);
}

// Converts one specifier (host port of gce_printf_put_field / _Putfld).
inline void put_field(Field& f, Args& args, s8 code) {
    const s32 code_offset = static_cast<s32>(static_cast<s8>(static_cast<s32>(code) - 0x25));
    f.nz2 = 0;
    f.n2 = 0;
    f.nz1 = 0;
    f.n1 = 0;
    f.nz0 = 0;
    f.n0 = 0;
    f.s = f.ac;
    f.s_guest = 0u;

    switch (code_offset) {
    case 0x3E: {  // 'c'
        f.ac[f.n0++] = static_cast<u8>(args.next_word());
        return;
    }
    case 0x3F:    // 'd'
    case 0x44: {  // 'i'
        if (f.qual == 0x4C) {
            f.v.bits = args.next_dword();
        } else {
            const s32 v = static_cast<s32>(args.next_word());
            f.v.ll = static_cast<s64>(v);
        }
        if (f.qual == 0x68) {
            const s16 lo16 = static_cast<s16>(static_cast<u32>(f.v.bits));
            f.v.ll = static_cast<s64>(lo16);
        }
        if (static_cast<s32>(f.v.bits >> 32) < 0) {
            f.ac[f.n0++] = static_cast<u8>(0x2D);
        } else if ((f.flags & 2u) != 0u) {
            f.ac[f.n0++] = static_cast<u8>(0x2B);
        } else if ((f.flags & 1u) != 0u) {
            f.ac[f.n0++] = static_cast<u8>(0x20);
        }
        f.s = f.ac + f.n0;
        integer_to_text(f, code);
        return;
    }
    case 0x33:    // 'X'
    case 0x4A:    // 'o'
    case 0x50:    // 'u'
    case 0x53: {  // 'x'
        if (f.qual == 0x4C) {
            f.v.bits = args.next_dword();
        } else {
            const s32 v = static_cast<s32>(args.next_word());
            f.v.ll = static_cast<s64>(v);
        }
        if (f.qual == 0x68) {
            f.v.bits = static_cast<u64>(static_cast<u16>(f.v.bits));
        } else if (f.qual == 0) {
            f.v.bits = static_cast<u64>(static_cast<u32>(f.v.bits));
        }
        if ((f.flags & 8u) != 0u) {
            f.ac[f.n0++] = static_cast<u8>(0x30);
            if (code == 0x78 || code == 0x58) {
                f.ac[f.n0++] = static_cast<u8>(code);
            }
        }
        f.s = f.ac + f.n0;
        integer_to_text(f, code);
        return;
    }
    case 0x20:    // 'E'
    case 0x22:    // 'G'
    case 0x40:    // 'e'
    case 0x41:    // 'f'
    case 0x42: {  // 'g'
        f.v.bits = args.next_dword();
        if ((f.v.bits & 0x8000000000000000ULL) != 0ULL) {
            f.ac[f.n0++] = static_cast<u8>(0x2D);
        } else if ((f.flags & 2u) != 0u) {
            f.ac[f.n0++] = static_cast<u8>(0x2B);
        } else if ((f.flags & 1u) != 0u) {
            f.ac[f.n0++] = static_cast<u8>(0x20);
        }
        f.s = f.ac + f.n0;
        double_to_text(f, code);
        return;
    }
    case 0x49: {  // 'n'
        const u32 dst = args.next_word();
        if (f.qual == 0x68) {
            *P<s16>(dst) = static_cast<s16>(f.nchar);
        } else if (f.qual == 0x4C) {
            *P<s32>(dst) = 0;
            *P<s32>(dst + 4u) = f.nchar;
        } else {
            *P<s32>(dst) = f.nchar;
        }
        return;
    }
    case 0x4B: {  // 'p'
        const s32 val = static_cast<s32>(args.next_word());
        f.v.ll = static_cast<s64>(val);
        f.s = f.ac + f.n0;
        integer_to_text(f, static_cast<s8>(0x78));
        return;
    }
    case 0x4E: {  // 's'
        const u32 str = args.next_word();
        f.s = nullptr;
        f.s_guest = str;
        const s32 len = native::str_length(P<s8>(str));
        f.n1 = (f.prec >= 0 && f.prec < len) ? f.prec : len;
        return;
    }
    case 0x00: {  // '%'
        f.ac[f.n0++] = static_cast<u8>(0x25);
        return;
    }
    default: {
        f.ac[f.n0++] = static_cast<u8>(code);
        return;
    }
    }
}

// Main printf engine (host port of glb_printf_engine / _Printf).
inline s32 run(Sink& out, u32 format, Args& args) {
    Field f{};
    u32 text = format;

    auto emit_pad = [&](s32 left, u32 pad_table) -> bool {
        for (;;) {
            const s32 chunk = (static_cast<u32>(left) < 0x21u) ? left : 0x20;
            if (chunk > 0) {
                if (!out.put_guest(pad_table, chunk)) {
                    return false;
                }
                left -= chunk;
                f.nchar += chunk;
            } else {
                left -= chunk;
            }
            if (left <= 0) {
                return true;
            }
        }
    };

    for (;;) {
        s8 ch_s = *P<s8>(text);
        u8 ch_u = *P<u8>(text);
        u32 scan = text;
        for (;;) {
            if (ch_s != 0 && ch_s != 0x25) {
                scan += 1u;
                ch_s = *P<s8>(scan);
                ch_u = *P<u8>(scan);
                continue;
            }
            break;
        }

        const s32 run_len = static_cast<s32>(scan - text);
        if (run_len > 0) {
            if (!out.put_guest(text, run_len)) {
                break;
            }
            f.nchar += run_len;
        }

        u32 fmt_at = scan + 1u;
        if (ch_u == 0u) {
            break;
        }

        f.flags = 0u;
        for (;;) {
            const s32 fl = static_cast<s32>(*P<s8>(fmt_at));
            const P<u8> found = native::gta_find_character(P<u8>(nm::addr::printf_flag_letters), fl);
            if (found.a != 0u) {
                const u32 idx = found.a - nm::addr::printf_flag_letters;
                const u32 bit = *P<u32>(nm::addr::printf_flag_bits + idx * 4u);
                fmt_at += 1u;
                f.flags |= bit;
                continue;
            }
            break;
        }

        const s32 f2 = static_cast<s32>(*P<s8>(fmt_at));
        if (f2 == 0x2A) {
            const s32 w = static_cast<s32>(args.next_word());
            if (w < 0) {
                f.width = -w;
                f.flags |= 4u;
            } else {
                f.width = w;
            }
            fmt_at += 1u;
        } else {
            f.width = 0;
            if (static_cast<u32>((f2 - 0x30) & 0xFF) < 0xAu) {
                for (;;) {
                    if (f.width < 0x3E7) {
                        f.width = (f.width * 10) + static_cast<s32>(*P<s8>(fmt_at)) - 0x30;
                    }
                    fmt_at += 1u;
                    if (static_cast<u32>(static_cast<s32>(*P<u8>(fmt_at)) - 0x30) >= 0xAu) {
                        break;
                    }
                }
            }
        }

        if (*P<s8>(fmt_at) != 0x2E) {
            f.prec = -1;
        } else {
            fmt_at += 1u;
            const s32 f5 = static_cast<s32>(*P<s8>(fmt_at));
            if (f5 == 0x2A) {
                f.prec = static_cast<s32>(args.next_word());
                fmt_at += 1u;
            } else {
                f.prec = 0;
                if (static_cast<u32>((f5 - 0x30) & 0xFF) < 0xAu) {
                    for (;;) {
                        if (f.prec < 0x3E7) {
                            f.prec = (f.prec * 10) + static_cast<s32>(*P<s8>(fmt_at)) - 0x30;
                        }
                        fmt_at += 1u;
                        if (static_cast<u32>(static_cast<s32>(*P<u8>(fmt_at)) - 0x30) >= 0xAu) {
                            break;
                        }
                    }
                }
            }
        }

        const s32 sz_ch = static_cast<s32>(*P<s8>(fmt_at));
        s8 qual = 0;
        if (native::gta_find_character(P<u8>(nm::addr::printf_size_letters), sz_ch).a != 0u) {
            fmt_at += 1u;
            qual = static_cast<s8>(sz_ch);
        }
        f.qual = qual;
        if (qual == 0x6C && *P<s8>(fmt_at) == 0x6C) {
            f.qual = 0x4C;
            fmt_at += 1u;
        }

        const s8 conv = *P<s8>(fmt_at);
        put_field(f, args, conv);

        const s32 pad_width = f.width - (f.n0 + f.nz0 + f.n1 + f.nz1 + f.n2 + f.nz2);
        f.width = pad_width;

        if ((f.flags & 4u) == 0u && pad_width > 0) {
            if (!emit_pad(pad_width, nm::addr::printf_padding_spaces)) {
                break;
            }
        }

        if (f.n0 > 0) {
            if (!out.put_host(f.ac, f.n0)) {
                break;
            }
            f.nchar += f.n0;
        }

        if (f.nz0 > 0) {
            if (!emit_pad(f.nz0, nm::addr::printf_zero_padding)) {
                break;
            }
        }

        if (f.n1 > 0) {
            const bool ok = (f.s != nullptr) ? out.put_host(f.s, f.n1) : out.put_guest(f.s_guest, f.n1);
            if (!ok) {
                break;
            }
            f.nchar += f.n1;
        }

        if (f.nz1 > 0) {
            if (!emit_pad(f.nz1, nm::addr::printf_zero_padding)) {
                break;
            }
        }

        if (f.n2 > 0) {
            const bool ok = (f.s != nullptr) ? out.put_host(f.s + f.n1, f.n2) : out.put_guest(f.s_guest + static_cast<u32>(f.n1), f.n2);
            if (!ok) {
                break;
            }
            f.nchar += f.n2;
        }

        if (f.nz2 > 0) {
            if (!emit_pad(f.nz2, nm::addr::printf_zero_padding)) {
                break;
            }
        }

        text = fmt_at + 1u;
        if ((f.flags & 4u) != 0u && f.width > 0) {
            if (!emit_pad(f.width, nm::addr::printf_padding_spaces)) {
                break;
            }
        }
    }

    return f.nchar;
}

}  // namespace native::fmt
