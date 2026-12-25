// nm_libultra.h -- Direct typed C++ wrappers over ultramodern's native libultra APIs.
// Eliminates N64 register/stack lift_call marshalling for OS message queues, threads,
// VI, virtual-to-physical address translation, and no-op cache/interrupt stubs.
//
// OVERVIEW
// The game talks to the console through libultra: message queues, threads, the
// video (VI), peripheral (PI) and serial (SI) interfaces, controllers, flash
// save memory and audio output. The host runtime provides native versions of
// those services. This header gives native game code a typed way to call them:
//
//   1. Runtime entry points      extern "C" declarations of what the runtime exports.
//   2. Direct wrappers           typed calls that need no register context at all.
//   3. No-op stubs               hardware duties the host does not need.
//   4. Register-ABI wrappers     load $a0..$a3 / the stack, call a *_recomp entry,
//                                read the result from $v0.
//   5. Game-function wrappers    named, typed calls into hooked game routines.
//
// Every wrapper is an inline template, so arguments of any lifted type are
// accepted and converted with nm_arg (see native_direct_call.h, which includes
// this file).
#pragma once
#include <cstddef>
#include <cstdint>
#include "lift_mem.h"


// ----------------------------------------------------------------------------
// 1. Runtime entry points (C linkage)
// Three kinds are declared here: plain typed libultra calls, *_recomp entries that
// take (rdram, ctx) and use the register contract, and func_8xxxxxxx game routines
// that are wrapped under readable names in section 5.
// ----------------------------------------------------------------------------
extern "C" {
uint32_t osVirtualToPhysical(int32_t addr);
void osCreateMesgQueue(uint8_t* rdram, int32_t mq, int32_t msg, int32_t count);
int32_t osRecvMesg(uint8_t* rdram, int32_t mq, int32_t msg, int32_t flag);
void osSetEventMesg(uint8_t* rdram, uint32_t event, int32_t mq, int32_t msg);
void osViSetEvent(uint8_t* rdram, int32_t mq, int32_t msg, uint32_t count);
void osViSwapBuffer(uint8_t* rdram, int32_t frame_buf_ptr);
void osViSetMode(uint8_t* rdram, int32_t mode_ptr);
void osViSetSpecialFeatures(uint32_t func);
void osViBlack(uint8_t active);
void osViSetYScale(float scale);
uint32_t osGetCount(void);
void osCreateThread(uint8_t* rdram, int32_t t, int32_t id, int32_t entry, int32_t arg, int32_t sp, int32_t pri);
void __osSiRawStartDma_recomp(uint8_t* rdram, recomp_context* ctx);
void osSetIntMask_recomp(uint8_t* rdram, recomp_context* ctx);
void osCartRomInit_recomp(uint8_t* rdram, recomp_context* ctx);
void osEPiStartDma_recomp(uint8_t* rdram, recomp_context* ctx);
void osSpTaskStartGo_recomp(uint8_t* rdram, recomp_context* ctx);
void osAiSetFrequency_recomp(uint8_t* rdram, recomp_context* ctx);
void osAiGetStatus_recomp(uint8_t* rdram, recomp_context* ctx);
void osAiGetLength_recomp(uint8_t* rdram, recomp_context* ctx);
void osAiSetNextBuffer_recomp(uint8_t* rdram, recomp_context* ctx);
void osFlashInit_recomp(uint8_t* rdram, recomp_context* ctx);
void osFlashAllErase_recomp(uint8_t* rdram, recomp_context* ctx);
void osFlashSectorErase_recomp(uint8_t* rdram, recomp_context* ctx);
void osFlashWriteBuffer_recomp(uint8_t* rdram, recomp_context* ctx);
void osFlashWriteArray_recomp(uint8_t* rdram, recomp_context* ctx);
void osFlashReadArray_recomp(uint8_t* rdram, recomp_context* ctx);
void osContInit_recomp(uint8_t* rdram, recomp_context* ctx);
void osGetTime_recomp(uint8_t* rdram, recomp_context* ctx);
void osViGetCurrentFramebuffer_recomp(uint8_t* rdram, recomp_context* ctx);
void osViGetNextFramebuffer_recomp(uint8_t* rdram, recomp_context* ctx);
void func_80001E08(uint8_t* rdram, recomp_context* ctx);
void func_80038880(uint8_t* rdram, recomp_context* ctx);
void func_80136784(uint8_t* rdram, recomp_context* ctx);
void func_80136CC8(uint8_t* rdram, recomp_context* ctx);
void func_800E2B44(uint8_t* rdram, recomp_context* ctx);
void func_8011D400(uint8_t* rdram, recomp_context* ctx);
void func_800DEDE0(uint8_t* rdram, recomp_context* ctx);
void func_800EC484(uint8_t* rdram, recomp_context* ctx);
void func_80117438(uint8_t* rdram, recomp_context* ctx);
void func_800E2344(uint8_t* rdram, recomp_context* ctx);
void func_8013CBAC(uint8_t* rdram, recomp_context* ctx);
void osDriveRomInit(uint8_t* rdram, recomp_context* ctx);
}

namespace native {

// Message and thread primitives implemented out of line; call them through
// the typed wrappers below.
s32 os_recv_mesg_impl(s32 mq, s32 msg, s32 flag);
s32 os_recv_mesg_host_impl(s32 mq, s32* out_msg, s32 flag);
s32 os_send_mesg_impl(s32 mq, s32 msg, s32 flag);
void os_start_thread_impl(s32 t);
void os_set_thread_pri_impl(s32 t, s32 pri);


// ----------------------------------------------------------------------------
// 2. Direct wrappers
// Typed pass-throughs to the runtime; no register marshalling.
// ----------------------------------------------------------------------------

// --- Address translation ---
// Converts a virtual (KSEG0) address to its physical address; s32 result.
template <class A>
inline s32 os_virtual_to_physical(A addr) {
    return static_cast<s32>(::osVirtualToPhysical(nm_arg<s32>(addr)));
}

// Same translation, returned unsigned.
template <class A>
inline u32 os_virtual_to_physical_u32(A addr) {
    return ::osVirtualToPhysical(nm_arg<s32>(addr));
}

// --- Message queues ---
// Receives a message from queue mq into msg; flag selects blocking or non-blocking.
template <class Q, class M, class F>
inline s32 os_recv_mesg(Q mq, M msg, F flag) {
    return os_recv_mesg_impl(nm_arg<s32>(mq), nm_arg<s32>(msg), nm_arg<s32>(flag));
}

// Discarding receive overload (no guest message slot needed).
template <class Q, class F>
inline s32 os_recv_mesg_native(Q mq, std::nullptr_t, F flag) {
    return os_recv_mesg_impl(nm_arg<s32>(mq), 0, nm_arg<s32>(flag));
}

// Native out-param overload of os_recv_mesg (ctx-free, zero LiftFrame).
template <class Q, class F>
inline s32 os_recv_mesg_native(Q mq, s32* out_msg, F flag) {
    return os_recv_mesg_host_impl(nm_arg<s32>(mq), out_msg, nm_arg<s32>(flag));
}

// Sends msg to queue mq; flag selects blocking or non-blocking.
template <class Q, class M, class F>
inline s32 os_send_mesg(Q mq, M msg, F flag) {
    return os_send_mesg_impl(nm_arg<s32>(mq), nm_arg<s32>(msg), nm_arg<s32>(flag));
}

// Initialises queue mq over the message buffer msg holding count entries.
template <class Q, class M, class C>
inline void os_create_mesg_queue(Q mq, M msg, C count) {
    ::osCreateMesgQueue(lift_rdram, nm_arg<s32>(mq), nm_arg<s32>(msg), nm_arg<s32>(count));
}

// --- Threads ---
// Creates thread t (id, entry point, argument, stack pointer, priority); not started.
template <class T, class I, class E, class A, class S, class P0>
inline void os_create_thread(T t, I id, E entry, A arg, S sp, P0 pri) {
    ::osCreateThread(lift_rdram, nm_arg<s32>(t), nm_arg<s32>(id), nm_arg<s32>(entry),
                     nm_arg<s32>(arg), nm_arg<s32>(sp), nm_arg<s32>(pri));
}

// Makes thread t runnable.
template <class T>
inline void os_start_thread(T t) {
    os_start_thread_impl(nm_arg<s32>(t));
}

// Changes the priority of thread t.
template <class T, class P0>
inline void os_set_thread_pri(T t, P0 pri) {
    os_set_thread_pri_impl(nm_arg<s32>(t), nm_arg<s32>(pri));
}

// --- Timing ---
// Reads the free-running CPU counter.
inline s32 os_get_count() {
    return static_cast<s32>(::osGetCount());
}

// --- Events and video interface (VI) ---
// Asks for msg to be posted to mq whenever the given system event occurs.
template <class E, class Q, class M>
inline void os_set_event_mesg(E event, Q mq, M msg) {
    ::osSetEventMesg(lift_rdram, nm_arg<u32>(event), nm_arg<s32>(mq), nm_arg<s32>(msg));
}

// Asks for msg to be posted to mq every count vertical retraces.
template <class Q, class M, class C>
inline void os_vi_set_event(Q mq, M msg, C count) {
    ::osViSetEvent(lift_rdram, nm_arg<s32>(mq), nm_arg<s32>(msg), nm_arg<u32>(count));
}

// Blanks (non-zero) or unblanks (zero) the video output.
template <class A>
inline void os_vi_black(A active) {
    ::osViBlack(static_cast<uint8_t>(nm_arg<u32>(active)));
}

// Sets the vertical scale factor of the video output.
template <class S>
inline void os_vi_set_y_scale(S scale) {
    ::osViSetYScale(nm_arg<f32>(scale));
}

// Selects the video mode described by the OSViMode record at mode.
template <class M>
inline void os_vi_set_mode(M mode) {
    ::osViSetMode(lift_rdram, nm_arg<s32>(mode));
}

// Toggles VI special features (gamma, dither, divot and similar bits).
template <class F>
inline void os_vi_set_special_features(F func) {
    ::osViSetSpecialFeatures(nm_arg<u32>(func));
}

// Registers frame_buf as the framebuffer to show from the next retrace.
template <class B>
inline void os_vi_swap_buffer(B frame_buf) {
    ::osViSwapBuffer(lift_rdram, nm_arg<s32>(frame_buf));
}


// ----------------------------------------------------------------------------
// 3. No-op stubs
// Manager start-up, RSP task load / yield and interrupt masking have no work to do
// on the host. The stubs accept and ignore any arguments so call sites keep their
// original shape. The two queries always answer 0: the SI device is never busy and
// an RSP task is never left in the yielded state.
// ----------------------------------------------------------------------------
template <class... Args>
inline void os_create_vi_manager(Args&&...) {}

template <class... Args>
inline void os_sp_task_load(Args&&...) {}

template <class... Args>
inline void os_set_int_mask(Args&&...) {}

inline void os_disable_int() {}

template <class... Args>
inline void os_restore_int(Args&&...) {}

inline s32 os_si_device_busy() { return 0; }

template <class... Args>
inline void os_create_pi_manager(Args&&...) {}

template <class... Args>
inline void os_sp_task_yield(Args&&...) {}

template <class... Args>
inline s32 os_sp_task_yielded(Args&&...) { return 0; }

// Typed C++ wrappers over recomp-ABI libultra & RT64-hooked matrix primitives.

// ----------------------------------------------------------------------------
// 4. Register-ABI wrappers
// Each one loads its arguments into $a0..$a3 (extra ones onto the stack at
// $sp+0x10 and up), calls the *_recomp entry, and returns $v0 where a result exists.
// ----------------------------------------------------------------------------

// --- Serial interface, interrupts, cartridge ---
// Starts a raw SI DMA in direction dir using the buffer at addr.
template <class A0, class A1>
inline s32 os_si_raw_start_dma(A0 dir, A1 addr) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(dir);
    tmp.r5 = (gpr)(int64_t)nm_arg<s32>(addr);
    ::__osSiRawStartDma_recomp(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}

// Sets the interrupt mask and returns the previous mask.
template <class M>
inline s32 os_set_int_mask_ret(M mask) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(mask);
    ::osSetIntMask_recomp(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}

// Returns the PI handle for the cartridge ROM.
inline u32 os_cart_rom_init() {
    recomp_context tmp{};
    ::osCartRomInit_recomp(lift_rdram, &tmp);
    return (u32)tmp.r2;
}

// Starts a PI transfer described by the I/O message block mb on the given handle.
template <class H, class M, class P0>
inline s32 os_epi_start_dma(H handle, M mb, P0 pri) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(handle);
    tmp.r5 = (gpr)(int64_t)nm_arg<s32>(mb);
    tmp.r6 = (gpr)(int64_t)nm_arg<s32>(pri);
    ::osEPiStartDma_recomp(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}

// --- RSP tasks ---
// Starts the RSP task (graphics or audio) described at task.
template <class T>
inline void os_sp_task_start_go(T task) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(task);
    ::osSpTaskStartGo_recomp(lift_rdram, &tmp);
}

// --- Audio interface (AI) ---
// Requests an output sample rate; returns the rate actually used.
template <class F>
inline s32 os_ai_set_frequency(F freq) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(freq);
    ::osAiSetFrequency_recomp(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}

// Returns the AI status word.
inline u32 os_ai_get_status() {
    recomp_context tmp{};
    ::osAiGetStatus_recomp(lift_rdram, &tmp);
    return (u32)tmp.r2;
}

// Returns how many bytes of queued audio are still waiting to be played.
inline u32 os_ai_get_length() {
    recomp_context tmp{};
    ::osAiGetLength_recomp(lift_rdram, &tmp);
    return (u32)tmp.r2;
}

// Queues size bytes of samples at buf for output.
template <class B, class S>
inline void os_ai_set_next_buffer(B buf, S size) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(buf);
    tmp.r5 = (gpr)(int64_t)nm_arg<s32>(size);
    ::osAiSetNextBuffer_recomp(lift_rdram, &tmp);
}

// --- Flash save memory ---
// Initialises the flash device.
inline s32 os_flash_init() {
    recomp_context tmp{};
    ::osFlashInit_recomp(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}

// Erases the whole flash chip.
inline s32 os_flash_all_erase() {
    recomp_context tmp{};
    ::osFlashAllErase_recomp(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}

// Erases the sector that contains the given page.
template <class P0>
inline s32 os_flash_sector_erase(P0 page) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(page);
    ::osFlashSectorErase_recomp(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}

// Loads one page of data from buf into the flash write buffer.
template <class A0, class A1, class A2, class A3>
inline s32 os_flash_write_buffer(A0 mb, A1 pri, A2 buf, A3 mq) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(mb);
    tmp.r5 = (gpr)(int64_t)nm_arg<s32>(pri);
    tmp.r6 = (gpr)(int64_t)nm_arg<s32>(buf);
    tmp.r7 = (gpr)(int64_t)nm_arg<s32>(mq);
    ::osFlashWriteBuffer_recomp(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}

// Commits the write buffer to the given page.
template <class P0>
inline s32 os_flash_write_array(P0 page) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(page);
    ::osFlashWriteArray_recomp(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}

// Reads npages pages starting at page into buf (the last two arguments travel on the stack).
template <class A0, class A1, class A2, class A3, class A4, class A5>
inline s32 os_flash_read_array(recomp_context* ctx, A0 mb, A1 pri, A2 page, A3 buf, A4 npages, A5 mq) {
    ctx->r4 = (gpr)(int64_t)nm_arg<s32>(mb);
    ctx->r5 = (gpr)(int64_t)nm_arg<s32>(pri);
    ctx->r6 = (gpr)(int64_t)nm_arg<s32>(page);
    ctx->r7 = (gpr)(int64_t)nm_arg<s32>(buf);
    lift_write32((u32)ctx->r29 + 0x10u, nm_arg<u32>(npages));
    lift_write32((u32)ctx->r29 + 0x14u, nm_arg<u32>(mq));
    ::osFlashReadArray_recomp(lift_rdram, ctx);
    return (s32)(u32)ctx->r2;
}

// --- Controllers ---
// Initialises the controller ports; fills the connected-port bit pattern and status array.
template <class Q, class B, class S>
inline s32 os_cont_init(Q mq, B bitpattern, S status) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(mq);
    tmp.r5 = (gpr)(int64_t)nm_arg<s32>(bitpattern);
    tmp.r6 = (gpr)(int64_t)nm_arg<s32>(status);
    ::osContInit_recomp(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}

// --- Time and framebuffers ---
// Reads the 64-bit OS time (CPU counter ticks) through the runtime.
inline u64 os_get_time() {
    recomp_context tmp{};
    ::osGetTime_recomp(lift_rdram, &tmp);
    return (static_cast<u64>(static_cast<u32>(tmp.r2)) << 32) | static_cast<u64>(static_cast<u32>(tmp.r3));
}

// Returns the framebuffer currently being displayed.
inline s32 os_vi_get_current_framebuffer() {
    recomp_context tmp{};
    ::osViGetCurrentFramebuffer_recomp(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}

// Returns the framebuffer queued for the next retrace.
inline s32 os_vi_get_next_framebuffer() {
    recomp_context tmp{};
    ::osViGetNextFramebuffer_recomp(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}

// --- Matrix primitives (hooked by the renderer) ---
// Multiplies float matrices a and b into dst (game routine 0x80001E08).
template <class A, class B, class D>
inline void nm_mtx_mul_f(A a, B b, D dst) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(a);
    tmp.r5 = (gpr)(int64_t)nm_arg<s32>(b);
    tmp.r6 = (gpr)(int64_t)nm_arg<s32>(dst);
    ::func_80001E08(lift_rdram, &tmp);
}

// Converts the float matrix src to the fixed-point matrix dst (game routine 0x80038880).
template <class S, class D>
inline void nm_gu_mtx_f2l(S src, D dst) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(src);
    tmp.r5 = (gpr)(int64_t)nm_arg<s32>(dst);
    ::func_80038880(lift_rdram, &tmp);
}


// ----------------------------------------------------------------------------
// 5. Game-function wrappers
// Readable names for game routines that carry mod or six-man hooks. Calling them
// through these wrappers (not a native copy) keeps every hook in the path.
// ----------------------------------------------------------------------------
// Typed wrappers over mod-hooked / six-man recomp entries (preserve all mod hooks).
// Builds the match from the superstar-select picks (0x80136784); keep is passed through.
template <class K>
inline s32 nm_set_up_match_from_picks(recomp_context* ctx, K keep) {
    ctx->r4 = (gpr)(int64_t)nm_arg<s32>(keep);
    ::func_80136784(lift_rdram, ctx);
    return (s32)(u32)ctx->r2;
}

// Builds the per-match records (0x80136CC8); available with no argument or one.
inline void nm_build_match_records(recomp_context* ctx) {
    ::func_80136CC8(lift_rdram, ctx);
}
template <class A0>
inline void nm_build_match_records(recomp_context* ctx, A0 a0) {
    ctx->r4 = (gpr)(int64_t)nm_arg<s32>(a0);
    ::func_80136CC8(lift_rdram, ctx);
}

// Loads a rules preset into the given rule rows (0x800E2B44).
template <class P0, class R>
inline void nm_load_rules_preset(P0 preset, R rows) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(preset);
    tmp.r5 = (gpr)(int64_t)nm_arg<s32>(rows);
    ::func_800E2B44(lift_rdram, &tmp);
}

// Runs the per-frame rumble update (0x8011D400).
inline void nm_rumble_frame(recomp_context* ctx) {
    ::func_8011D400(lift_rdram, ctx);
}

// Runs the per-frame HUD update (0x800DEDE0).
inline void nm_update_hud(recomp_context* ctx) {
    ::func_800DEDE0(lift_rdram, ctx);
}

// Team retargeting routine for one wrestler (0x800EC484); two- and four-argument forms.
template <class W, class F>
inline s32 nm_teams_retarget(W wrestler, F flags) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(wrestler);
    tmp.r5 = (gpr)(int64_t)nm_arg<s32>(flags);
    ::func_800EC484(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}
template <class W, class F, class A2, class A3>
inline s32 nm_teams_retarget(W wrestler, F flags, A2 a2, A3 a3) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(wrestler);
    tmp.r5 = (gpr)(int64_t)nm_arg<s32>(flags);
    tmp.r6 = (gpr)(int64_t)nm_arg<s32>(a2);
    tmp.r7 = (gpr)(int64_t)nm_arg<s32>(a3);
    ::func_800EC484(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}

// Match decision routine (0x80117438); two- and four-argument forms.
template <class H, class A1>
inline s32 nm_match_decision(H how, A1 a1) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(how);
    tmp.r5 = (gpr)(int64_t)nm_arg<s32>(a1);
    ::func_80117438(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}
template <class H, class A1, class A2, class A3>
inline s32 nm_match_decision(H how, A1 a1, A2 a2, A3 a3) {
    recomp_context tmp{};
    tmp.r4 = (gpr)(int64_t)nm_arg<s32>(how);
    tmp.r5 = (gpr)(int64_t)nm_arg<s32>(a1);
    tmp.r6 = (gpr)(int64_t)nm_arg<s32>(a2);
    tmp.r7 = (gpr)(int64_t)nm_arg<s32>(a3);
    ::func_80117438(lift_rdram, &tmp);
    return (s32)(u32)tmp.r2;
}

// Runs the match camera update (0x800E2344).
template <class A0>
inline s32 nm_update_match_camera(recomp_context* ctx, A0 a0) {
    ctx->r4 = (gpr)(int64_t)nm_arg<s32>(a0);
    ::func_800E2344(lift_rdram, ctx);
    return (s32)(u32)ctx->r2;
}

// Unpacks moveset data for the match (0x8013CBAC).
template <class A0, class A1, class A2>
inline void nm_unpack_match_moves(recomp_context* ctx, A0 a0, A1 a1, A2 a2) {
    ctx->r4 = (gpr)(int64_t)nm_arg<s32>(a0);
    ctx->r5 = (gpr)(int64_t)nm_arg<s32>(a1);
    ctx->r6 = (gpr)(int64_t)nm_arg<s32>(a2);
    ::func_8013CBAC(lift_rdram, ctx);
}

// Calls the runtime's osDriveRomInit entry.
inline void nm_os_drive_rom_init(recomp_context* ctx) {
    ::osDriveRomInit(lift_rdram, ctx);
}

} // namespace native
