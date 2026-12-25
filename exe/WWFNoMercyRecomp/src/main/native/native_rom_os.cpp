// native_rom_os.cpp -- Native C++ ROM boot, OS, libultra, 64-bit math, audio thread,
// frustum cull, printf integer formatting, and Controller Pak PFS routines (Batch 52a).

#include <climits>
#include <cstdint>
#include "lift_call.h"
#include "native_rom_direct.h"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_printf.h"

extern "C" {
double wcw_widescreen_cull_scale();

void __osSiRawStartDma_recomp(uint8_t* rdram, recomp_context* ctx);
void osAiGetLength_recomp(uint8_t* rdram, recomp_context* ctx);
void osAiGetStatus_recomp(uint8_t* rdram, recomp_context* ctx);
void osAiSetNextBuffer_recomp(uint8_t* rdram, recomp_context* ctx);
void osCreatePiManager_recomp(uint8_t* rdram, recomp_context* ctx);
void osDriveRomInit(uint8_t* rdram, recomp_context* ctx);
void osGetTime_recomp(uint8_t* rdram, recomp_context* ctx);
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSetThreadPri_recomp(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);

void func_8003B230(uint8_t* rdram, recomp_context* ctx);
}

namespace {

// Packs a 64-bit integer return value into the N64 MIPS o32 return register pair v0 (high) and v1 (low).
inline void set_i64_ret(recomp_context* ctx, uint64_t val) {
    ctx->r2 = (gpr)(int64_t)(s32)(u32)(val >> 32);
    ctx->r3 = (gpr)(int64_t)(s32)(u32)(val & 0xFFFFFFFFu);
}

// Reconstructs an unsigned 64-bit integer from an N64 MIPS o32 high/low 32-bit register pair.
inline uint64_t get_u64_pair(gpr hi, gpr lo) {
    return (static_cast<uint64_t>(static_cast<u32>(hi)) << 32) |
           static_cast<uint64_t>(static_cast<u32>(lo));
}

}  // namespace

namespace native {

// ---- Entrypoint & boot ----

// recomp_entrypoint: clear BSS [0x80056670, +0x672F0) and jump to boot main (0x80000460).
void rom_recomp_entrypoint(recomp_context* ctx) {
    constexpr u32 kBssStart = nm::addr::game_thread_1;
    constexpr u32 kBssSize = 0x000672F0u;
    for (u32 off = 0; off < kBssSize; off += 8u) {
        nm::ref<u32>(kBssStart + off) = 0u;
        nm::ref<u32>(kBssStart + off + 4u) = 0u;
    }
    ctx->r8 = (gpr)(int64_t)(s32)(kBssStart + kBssSize);
    ctx->r9 = 0;
    ctx->r10 = (gpr)(int64_t)(s32)nm::addr::os_boot_entry;
    ctx->r29 = (gpr)(int64_t)(s32)nm::addr::audio_active_mask;
    LOOKUP_FUNC(nm::addr::os_boot_entry)(lift_rdram, ctx);
}

// func_80000450: N64 boot-stage no-op stub left empty for compatibility with the original ROM entry sequence.
void rom_nop_80000450(void) {
}

// func_800004D0: boot idle thread (init PI, drive ROM, VI mode, main thread, then idle).
void rom_boot_idle_thread(recomp_context* ctx) {
    const s32 arg0 = static_cast<s32>(ctx->r4);

    native::os_create_pi_manager((s32)0x96, (u32)nm::addr::pi_mgr_cmd_queue, (u32)nm::addr::game_thread_1_stack_top, (s32)0x30);
    native::nm_os_drive_rom_init(ctx);
    nm::ref<u32>(nm::addr::pi_boot_flag) = 0u;
    native::util_set_rom_read_piece_size((s32)1);

    const s32 tv_type = nm::tv_type();
    s32 vi_mode;
    if (tv_type == 1) {
        vi_mode = 0x02;
    } else if (tv_type == 2) {
        vi_mode = 0x1E;
    } else {
        vi_mode = 0x2C;
    }

    native::ssd_create_scheduler(nm::ptr<void>(nm::addr::main_scheduler), static_cast<s32>((u32)nm::addr::main_sched_stack_top), vi_mode, static_cast<u8>((s32)1));
    native::sh_start_main_thread(arg0);
    native::os_set_thread_pri((s32)0, (s32)0);
    native::math_next_random();

    for (;;) {
        pause_self(lift_rdram);
    }
}

// ---- Frustum culling (with widescreen horizontal scale) ----

// func_800024F8 (draw_node_in_view): returns 1 if view-space node is within frustum, 0 otherwise.
s32 rom_draw_node_in_view(u32 node) {
    const auto pos = nm::view::SceneNodePosView(node);
    const f32 z_adj = pos.z() + 150.0f;
    if (z_adj <= 0.0f) {
        return 0;
    }

    const f64 limit = nm::ref<f64>(nm::addr::nm_cull_k);
    const f32 x = pos.x();
    const f32 ax = native::math_fabsf(static_cast<f32>(x / z_adj));
    if ((limit * wcw_widescreen_cull_scale()) < static_cast<f64>(ax)) {
        return 0;
    }

    const f32 y = pos.y();
    const f32 ay = native::math_fabsf(static_cast<f32>(y / z_adj));
    if (limit < static_cast<f64>(ay)) {
        return 0;
    }

    return 1;
}

// ---- Audio manager thread ----

// func_8002B5B8: main audio synthesis & AI buffer submission loop.
void rom_audio_manager_thread(recomp_context* ctx) {
    LiftFrame frame(ctx, 0x40);

    const u32 cmd_buf = static_cast<u32>(static_cast<s32>(nm::audio_command_lists()));
    const u32 driver = static_cast<u32>(static_cast<s32>(nm::audio_scheduler_hooks()));
    nm::ref<u32>(frame.at(0x10)) = cmd_buf;
    nm::ref<u32>(frame.at(0x18)) = nm::addr::rsp_boot_code_end;
    nm::ref<u32>(frame.at(0x1C)) = nm::addr::audio_mgr_heap_tag;

    const u32 init_fn = nm::ref<u32>(driver + 0x0u);
    native::nm_lookup_void(ctx, init_fn, driver);

    u32 buf_idx = 0;
    for (;;) {
        const u32 drv = static_cast<u32>(static_cast<s32>(nm::audio_scheduler_hooks()));
        const u32 wait_fn = nm::ref<u32>(drv + 0x4u);
        LOOKUP_FUNC(wait_fn)(lift_rdram, ctx);

        const u32 ai_status = native::os_ai_get_status();
        const u32 ai_len = native::os_ai_get_length();
        if ((ai_status & 0x80000000u) != 0u) {
            continue;
        }

        const u32 samples_left = ai_len >> 2;
        native::hfs_clear_audio_dma();

        const u32 prev_slot = nm::ref<u32>(nm::addr::audio_mgr_prev_slot);
        const u32 prev_cmds = nm::ref<u32>(frame.at(0x20));
        if (prev_slot != 0u && prev_cmds != 0u) {
            const auto prev_pair = nm::view::U32PairView(prev_slot);
            const u32 buf_ptr = prev_pair.first();
            const u32 buf_bytes = static_cast<u32>(prev_pair.second()) << 2;
            native::os_ai_set_next_buffer(buf_ptr, buf_bytes);
        }

        const u32 slot_base = static_cast<u32>(static_cast<s32>(nm::audio_info_buffers()));
        const u32 slot = slot_base + (buf_idx << 3);
        const auto slot_pair = nm::view::U32PairView(slot);
        const u32 n_samples = native::gta_next_audio_frame_size(samples_left);
        slot_pair.second() = n_samples;

        const u32 pcm_virt = slot_pair.first();
        const u32 pcm_phys = native::os_virtual_to_physical_u32(pcm_virt);
        const u32 dl_base = static_cast<u32>(static_cast<s32>(nm::audio_command_lists()));
        const u32 dl_end = static_cast<u32>(native::caa_n_al_audio_frame(static_cast<s32>(dl_base), nm::ptr<s32>(frame.at(0x20)),
            static_cast<s32>(pcm_phys), static_cast<s32>(static_cast<u32>(slot_pair.second()))));

        if (static_cast<u32>(nm::ref<u32>(frame.at(0x20))) != 0u) {
            const u32 base_now = static_cast<u32>(static_cast<s32>(nm::audio_command_lists()));
            const s32 dl_bytes = (static_cast<s32>(dl_end - base_now) >> 3) << 3;
            nm::ref<u32>(frame.at(0x14)) = static_cast<u32>(dl_bytes);
            const u32 drv2 = static_cast<u32>(static_cast<s32>(nm::audio_scheduler_hooks()));
            const u32 run_fn = nm::ref<u32>(drv2 + 0x8u);
            native::nm_lookup_void(ctx, run_fn, frame.at(0x10));
            nm::ref<u32>(nm::addr::audio_mgr_prev_slot) = slot;
        }

        buf_idx = (buf_idx + 1u) % 3u;
    }
}

// ---- Libultra 0-instruction stubs (handled natively by ultramodern / host) ----

// N64 libultra osInvalDCache no-op stub: host architecture keeps data cache coherent automatically.
void rom_os_inval_dcache(void) { }
// N64 libultra osInvalICache no-op stub: recompiled native code does not require MIPS instruction cache invalidation.
void rom_os_inval_icache(void) { }
// N64 libultra osWritebackDCache no-op stub: host DMA and memory writes are already coherent.
void rom_os_writeback_dcache(void) { }
// N64 libultra osWritebackDCacheAll no-op stub: full data cache flush is unnecessary on host memory.
void rom_os_writeback_dcache_all(void) { }
// func_80037D70: libultra low-level OS hardware no-op stub superseded by the ultramodern host runtime.
void rom_os_stub_80037D70(void) { }
// func_8003C760: libultra low-level OS hardware no-op stub superseded by the ultramodern host runtime.
void rom_os_stub_8003C760(void) { }
// func_8003CCA4: libultra exception/interrupt dispatcher no-op stub handled natively by the host runtime.
void rom_os_stub_8003CCA4(void) { }
// func_8003CCBC: libultra exception/interrupt dispatcher no-op stub handled natively by the host runtime.
void rom_os_stub_8003CCBC(void) { }
// N64 libultra __osEnqueueAndYield no-op stub: thread scheduling and yielding are managed by ultramodern.
void rom_os_enqueue_and_yield(void) { }
// func_8003CF44: libultra thread/interrupt context no-op stub superseded by the host thread scheduler.
void rom_os_stub_8003CF44(void) { }
// func_8003E260: libultra MIPS CP0 status/register helper no-op stub handled by the host runtime.
void rom_os_stub_8003E260(void) { }
// func_8003E280: libultra MIPS CP0 register helper no-op stub handled by the host runtime.
void rom_os_stub_8003E280(void) { }
// N64 libultra __osSetCompare no-op stub: CP0 timer compare interrupts are driven by the host runtime.
void rom_os_set_compare(void) { }
// func_8003E2B0: libultra MIPS CP0/FPU register helper no-op stub handled by the host runtime.
void rom_os_stub_8003E2B0(void) { }
// func_8003E2C0: libultra MIPS CP0/FPU register helper no-op stub handled by the host runtime.
void rom_os_stub_8003E2C0(void) { }
// func_8003E550: libultra low-level OS hardware no-op stub superseded by the ultramodern host runtime.
void rom_os_stub_8003E550(void) { }
// func_8003E5B0: libultra low-level OS hardware no-op stub superseded by the ultramodern host runtime.
void rom_os_stub_8003E5B0(void) { }

// func_8003E2A0 (osSetFpcCsr): returns the previous MIPS COP1 floating-point control/status register and writes a0.
void rom_os_set_fpc_csr(recomp_context* ctx) {
    ctx->r2 = get_cop1_cs();
    set_cop1_cs(ctx->r4);
}

// func_8003CCEC (__osDispatchEvent): posts a libultra OS event message to its registered queue and wakes any waiting thread.
void rom_os_dispatch_event(recomp_context* ctx) {
    const u32 ret_target = static_cast<u32>(ctx->r31);
    ctx->r18 = ctx->r31;
    const u32 entry = nm::addr::os_event_state_table + static_cast<u32>(ctx->r4);
    const auto evt = nm::view::U32PairView(entry);
    const u32 mq = evt.first();
    if (mq != 0u) {
        const s32 valid = nm::ref<s32>(mq + 0x08u);
        const s32 count = nm::ref<s32>(mq + 0x10u);
        if (valid < count) {
            const s32 first = nm::ref<s32>(mq + 0x0Cu);
            if (count == 0) {
                do_break(0);
            }
            const s32 idx = (first + valid) % count;
            const u32 msg_buf = nm::ref<u32>(mq + 0x14u);
            const u32 msg_val = evt.second();
            nm::ref<u32>(msg_buf + static_cast<u32>(idx * 4)) = msg_val;
            nm::ref<s32>(mq + 0x08u) = valid + 1;
            const u32 mtqueue = nm::ref<u32>(mq + 0x00u);
            if (static_cast<s32>(nm::view::OSThreadView(mtqueue).next()) != 0) {
                const u32 thread = static_cast<u32>(native::misc_pop_thread(mq));
                native::eng_enqueue_thread(nm::ptr<s32>(nm::addr::os_run_queue_head), thread);
            }
        }
    }
    LOOKUP_FUNC(ret_target)(lift_rdram, ctx);
}

// ---- 64-bit integer division / modulo & microsecond clock ----

// func_8003FEF4: unsigned 64-by-32 division helper: (a0:a1) / a3 -> q in v0:v1, rem in t1.
void rom_ull_div_u32(recomp_context* ctx) {
    const uint64_t a = get_u64_pair(ctx->r4, ctx->r5);
    const uint32_t d = static_cast<u32>(ctx->r7);
    if (d == 0u) {
        do_break(0);
    }
    const uint64_t q = a / d;
    const uint32_t rem = static_cast<uint32_t>(a % d);
    set_i64_ret(ctx, q);
    ctx->r9 = (gpr)(int64_t)(s32)rem;
}

// func_80040130 (unsigned_divide_64): (a0:a1) / (a2:a3) -> q in v0:v1.
void rom_unsigned_divide_64(recomp_context* ctx) {
    const uint64_t a = get_u64_pair(ctx->r4, ctx->r5);
    const uint64_t b = get_u64_pair(ctx->r6, ctx->r7);
    if (b == 0u) {
        do_break(0);
    }
    const uint64_t q = a / b;
    const uint64_t rem = a % b;
    set_i64_ret(ctx, q);
    if ((u32)ctx->r6 == 0u) {
        ctx->r9 = (gpr)(int64_t)(s32)(u32)rem;
    } else {
        ctx->r4 = (gpr)(int64_t)(s32)(u32)(rem >> 32);
        ctx->r5 = (gpr)(int64_t)(s32)(u32)(rem & 0xFFFFFFFFu);
    }
}

// func_80040150 (unsigned_mod_64): (a0:a1) % (a2:a3) -> rem in v0:v1.
void rom_unsigned_mod_64(recomp_context* ctx) {
    const uint64_t a = get_u64_pair(ctx->r4, ctx->r5);
    const uint64_t b = get_u64_pair(ctx->r6, ctx->r7);
    if (b == 0u) {
        do_break(0);
    }
    set_i64_ret(ctx, a % b);
}

// func_8003FFC0 (signed_divide_64): (a0:a1) / (a2:a3) signed -> q in v0:v1.
void rom_signed_divide_64(recomp_context* ctx) {
    const int64_t a = static_cast<int64_t>(get_u64_pair(ctx->r4, ctx->r5));
    const int64_t b = static_cast<int64_t>(get_u64_pair(ctx->r6, ctx->r7));
    if (b == 0) {
        do_break(0);
    }
    const uint64_t q = (a == INT64_MIN && b == -1) ? static_cast<uint64_t>(INT64_MIN)
                                                   : static_cast<uint64_t>(a / b);
    set_i64_ret(ctx, q);
}

// Host-callable microsecond clock: osGetTime -> microseconds stored at 0x800F2960..67.
u64 rom_read_microsecond_clock_native(void) {
    const uint64_t ticks = native::os_get_time();
    const uint64_t usec = (ticks << 6) / 3000ULL;
    const u32 hi = static_cast<u32>(usec >> 32);
    const u32 lo = static_cast<u32>(usec & 0xFFFFFFFFu);
    nm::front_end_clock_high() = static_cast<s32>(hi);
    nm::front_end_clock_low() = static_cast<s32>(lo);
    return usec;
}

// func_800DA494 (read_microsecond_clock): osGetTime -> microseconds stored at 0x800F2960..67.
void rom_read_microsecond_clock(recomp_context* ctx) {
    set_i64_ret(ctx, rom_read_microsecond_clock_native());
}

// ---- Printf integer formatter (_Litob) ----

// func_8003EF00 (printf_integer_to_text): formats 64-bit integer in _Pft struct.
void rom_printf_integer_to_text(u32 pft, s8 type) {
    fmt::Field f{};
    fmt::field_load_from_pft(pft, f);
    fmt::integer_to_text(f, type);
    fmt::field_store_to_pft(pft, f, 0, f.n1);
}

// ---- Controller Pak PFS routines ----

// func_8003B230 (pfs_get_status): libultra __osPfsGetStatus(queue, channel).
s32 rom_pfs_get_status(u32 queue, s32 channel) {
    const u32 pif_buf = nm::addr::pak_pif_buffer;  // 0x800B0000 - 0x63D0

    nm::pfs_inode_cache_bank() = 0xFAu;
    native::brc_pfs_request_one_channel(channel, (s32)0);
    native::os_si_raw_start_dma((s32)1, pif_buf);
    native::os_recv_mesg(queue, 0, (s32)1);
    const s32 dma_res = native::os_si_raw_start_dma((s32)0, pif_buf);
    native::os_recv_mesg(queue, 0, (s32)1);

    u8 status_raw[4]{};
    native::tfs_read_cont_status_reply_host(channel, status_raw);

    const u8 stat_byte = status_raw[2];
    const u16 stat_half = static_cast<u16>((static_cast<u16>(status_raw[2]) << 8) | static_cast<u16>(status_raw[3]));

    s32 ret;
    if ((stat_byte & nm::consts::Controller::kPakAttached) != 0u && (stat_byte & 2u) != 0u) {
        ret = 2;
    } else if ((stat_half & 0x01FFu) != 0x0100u) {
        ret = 1;
    } else if ((stat_byte & 4u) != 0u) {
        ret = 4;
    } else {
        ret = dma_res;
    }

    return ret;
}

// func_8003A270 (osPfsReadWriteFile): reads or writes 32-byte Controller Pak blocks across PFS inode pages and updates directory flags.
s32 rom_pfs_read_write_file(u32 pfs, s32 file_no, u8 flag, s32 offset, s32 size, u32 data_buf) {
    const auto pfs_v = nm::view::OSPfsView(pfs);
    const s32 dir_size = pfs_v.dir_size();
    if (file_no >= dir_size || file_no < 0 || size <= 0) {
        return 5;
    }
    if ((size & 0x1F) != 0 || offset < 0 || (offset & 0x1F) != 0) {
        return 5;
    }
    if ((static_cast<u32>(static_cast<s32>(pfs_v.status())) & 1u) == 0u) {
        return 5;
    }

    if (native::sls_pfs_check_id(pfs) == 2) {
        return 2;
    }

    if (pfs_v.activebank() != 0u) {
        const s32 r = native::qcs_pfs_select_bank(pfs, (s32)0);
        if (r != 0) {
            return r;
        }
    }

    u8 dir_buf[0x20];
    u8 inode_buf[0x100];
    const u32 queue = static_cast<u32>(pfs_v.queue());
    const s32 channel = pfs_v.channel();
    const u32 dir_block = (static_cast<u32>(static_cast<s32>(pfs_v.dir_table())) + static_cast<u32>(file_no)) & 0xFFFFu;

    {
        const s32 r = native::gcf_cont_ram_read_host(static_cast<s32>(queue), channel, static_cast<s32>(dir_block), dir_buf);
        if (r != 0) {
            return r;
        }
    }

    const u32 dir_game_code = (static_cast<u32>(dir_buf[0]) << 24) | (static_cast<u32>(dir_buf[1]) << 16) |
                              (static_cast<u32>(dir_buf[2]) << 8) | static_cast<u32>(dir_buf[3]);
    const u16 dir_company_code = static_cast<u16>((static_cast<u16>(dir_buf[4]) << 8) | dir_buf[5]);
    if (dir_company_code == 0u || dir_game_code == 0u) {
        return 5;
    }

    const s32 minode_table = pfs_v.inode_start_page();
    const u8 banks = pfs_v.banks();

    auto check_ipage = [&](u16 ipage) -> s32 {
        const u8 bank = static_cast<u8>(ipage >> 8);
        const u8 page = static_cast<u8>(ipage & 0xFFu);
        if (static_cast<s32>(ipage) >= minode_table && bank < banks && page != 0u && page < 0x80u) {
            return 0;
        }
        return (ipage == 1u) ? 5 : 3;
    };

    const u16 start_ipage = static_cast<u16>((static_cast<u16>(dir_buf[6]) << 8) | dir_buf[7]);
    {
        const s32 chk = check_ipage(start_ipage);
        if (chk != 0) {
            return chk;
        }
    }

    if (flag == 0u && (dir_buf[8] & 2u) == 0u) {
        return 6;
    }

    u8 loaded_bank = 0xFFu;
    u16 cur_ipage = start_ipage;
    s32 block_in_page = offset >> 5;

    auto advance_page = [&]() -> s32 {
        const u8 cur_bank = static_cast<u8>(cur_ipage >> 8);
        const u8 cur_page = static_cast<u8>(cur_ipage & 0xFFu);
        if (cur_bank != loaded_bank) {
            loaded_bank = cur_bank;
            const s32 r = native::maf_pfs_rw_inode_host(P<void>(pfs), inode_buf, (s32)0, static_cast<u32>(cur_bank));
            if (r != 0) {
                return r;
            }
        }
        const u32 inode_off = static_cast<u32>(cur_page) * 2u;
        cur_ipage = static_cast<u16>((static_cast<u16>(inode_buf[inode_off]) << 8) | inode_buf[inode_off + 1u]);
        return check_ipage(cur_ipage);
    };

    while (block_in_page >= 8) {
        const s32 r = advance_page();
        block_in_page -= 8;
        if (r != 0) {
            return r;
        }
    }

    s32 blocks_left = size >> 5;
    u32 cur_data = data_buf;
    while (blocks_left > 0) {
        if (block_in_page == 8) {
            const s32 r = advance_page();
            block_in_page = 0;
            if (r != 0) {
                return r;
            }
        }

        const u8 cur_bank = static_cast<u8>(cur_ipage >> 8);
        if (pfs_v.activebank() != cur_bank) {
            const s32 r = native::qcs_pfs_select_bank(pfs, static_cast<s32>(cur_bank));
            if (r != 0) {
                return r;
            }
        }

        const u8 cur_page = static_cast<u8>(cur_ipage & 0xFFu);
        const u32 block_no = static_cast<u32>((cur_page * 8) + block_in_page) & 0xFFFFu;
        s32 r;
        if (flag != 0u) {
            r = native::gcf_cont_ram_write(queue, channel, block_no, cur_data, (s32)0);
        } else {
            r = native::gcf_cont_ram_read(queue, channel, block_no, cur_data);
        }
        cur_data += 0x20u;
        if (r != 0) {
            return r;
        }
        --blocks_left;
        ++block_in_page;
    }

    if (flag == 1u) {
        u8 status_byte = dir_buf[8];
        if ((status_byte & 2u) == 0u) {
            dir_buf[8] = static_cast<u8>(status_byte | 2u);
            if (pfs_v.activebank() != 0u) {
                const s32 r = native::qcs_pfs_select_bank(pfs, (s32)0);
                if (r != 0) {
                    return r;
                }
            }
            const s32 r = native::gcf_cont_ram_write_host(static_cast<s32>(queue), channel, static_cast<s32>(dir_block), dir_buf, (s32)0);
            if (r != 0) {
                return r;
            }
        }
    }

    return native::rom_pfs_get_status(queue, channel);
}

}  // namespace native
