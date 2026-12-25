// [arcade] The controllers, straight from the PC's input (step 3 of the native port). The game's library asks for them
// through six functions; mod/recomp/hooks_recomp.c patches those to these. Before this they went by way of a stand-in
// for the N64's controller chip: 64-byte command blocks, packed by the game's translated library, unpacked by the
// runtime, answered, packed again, unpacked again.
//
// No Controller Pak: there's nowhere for one to plug in. Rumble works on every controller, where before it was the
// first alone (the stand-in only answered there). The game's pak and microphone code is still in there until step 4,
// and asks through __osSiRawStartDma: librecomp si.cpp answers "nothing's plugged in".
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <mutex>
#include "ultramodern/ultramodern.hpp"
#include "recomp.h"
#include "librecomp/overlays.hpp"
#include "librecomp/helpers.hpp"
#include "nm_replay.h"

namespace {
constexpr int PADS = 4;
constexpr uint8_t NO_RESPONSE = 8;     // (CHNL_ERR_NORESP >> 4: what the library leaves in a pad's err_no)

// High-rate sub-tick button latch: samples SDL/controller state at 60–1000 Hz on the host
// event pump so rapid taps between 30 Hz AKI ticks (reversals, grapples, diagonal whips)
// are never dropped, while a mutex serializes poll_input() across the window & game threads.
std::mutex g_poll_mtx;
std::atomic<uint16_t> g_subtick_pressed[PADS]{};
uint16_t g_last_highrate_btn[PADS]{};
uint16_t g_prev_consumed_btn[PADS]{};

// What the controllers say now. Polls fresh host input right at read time (eliminating the
// 1-frame / 33.3 ms N64 SI-bus pipeline lag) and folds in any sub-tick rising button taps.
void read_pads(OSContPad* pads, bool consume_latch) {
    for (int c = 0; c < PADS; c++) { pads[c].button = 0; pads[c].stick_x = 0; pads[c].stick_y = 0; pads[c].err_no = 0; }
    {
        std::lock_guard<std::mutex> lk(g_poll_mtx);
        ultramodern::input::poll_input();
        osContGetReadData(pads);
        pads[0].err_no = 0;
        if (consume_latch) {
            for (int c = 0; c < PADS; c++) {
                const uint16_t latched = g_subtick_pressed[c].exchange(0u, std::memory_order_acq_rel);
                if (!pads[c].err_no) {
                    const uint16_t newly_tapped = static_cast<uint16_t>(latched & ~g_prev_consumed_btn[c]);
                    pads[c].button = static_cast<uint16_t>(pads[c].button | newly_tapped);
                    g_prev_consumed_btn[c] = pads[c].button;
                    g_last_highrate_btn[c] = pads[c].button;
                } else {
                    g_prev_consumed_btn[c] = 0u;
                    g_last_highrate_btn[c] = 0u;
                }
            }
        }
    }
    nm_replay_pads(pads);      // [replay 2026-11-14] recorded, or the recording's instead (nm_replay.cpp; nothing unless asked for)
}

}  // namespace

// Called at high frequency (60–1000 Hz) from main.cpp update_gfx() right after SDL event pump.
// Captures rising button edges (0 -> 1) occurring between 30 Hz gameplay ticks so short taps are never lost.
void arcade_cont_sample_highrate() {
    OSContPad pads[PADS]{};
    std::lock_guard<std::mutex> lk(g_poll_mtx);
    ultramodern::input::poll_input();
    osContGetReadData(pads);
    pads[0].err_no = 0;
    for (int c = 0; c < PADS; c++) {
        if (pads[c].err_no) { g_last_highrate_btn[c] = 0u; continue; }
        const uint16_t cur = pads[c].button;
        const uint16_t rising = static_cast<uint16_t>(cur & ~g_last_highrate_btn[c]);
        if (rising) g_subtick_pressed[c].fetch_or(rising, std::memory_order_acq_rel);
        g_last_highrate_btn[c] = cur;
    }
}

// Shared C++ entrypoints called both by native_input.cpp (native overrides) and legacy mod exports.
void arcade_cont_ask() {
    {
        std::lock_guard<std::mutex> lk(g_poll_mtx);
        ultramodern::input::poll_input();
    }
    ultramodern::send_si_message();
}

// Answers the game's controller status query: for each port, either "no
// response" or a standard controller with a pak attached (the rumble motor).
void arcade_cont_status(uint8_t* rdram, PTR(void) data) {
    OSContPad pads[PADS];
    read_pads(pads, false);
    for (int c = 0; c < PADS; c++) {
        MEM_B(4 * c + 3, data) = pads[c].err_no ? NO_RESPONSE : 0;
        if (pads[c].err_no) continue;
        MEM_H(4 * c + 0, data) = 0x0005;   // Standard N64 controller type
        MEM_B(4 * c + 2, data) = 1;        // Pak attached (rumble motor)
    }
}

// Turns a controller's rumble on or off. The first rumble of a run is noted
// in the log.
void arcade_cont_motor(int channel, int on) {
    static bool said = false;
    if (on && !said) { said = true; fprintf(stderr, "[cont] first rumble, controller %d\n", channel + 1); }
    ultramodern::input::set_rumble(channel, on != 0);
}

// Answers the game's controller read: each port's buttons and stick, or "no
// response" for a port with nothing on it.
void arcade_cont_read(uint8_t* rdram, int32_t data) {
    OSContPad pads[PADS];
    read_pads(pads, true);
    for (int c = 0; c < PADS; c++) {
        MEM_B(6 * c + 4, data) = pads[c].err_no ? NO_RESPONSE : 0;
        if (pads[c].err_no) continue;
        MEM_H(6 * c + 0, data) = pads[c].button;
        MEM_B(6 * c + 2, data) = pads[c].stick_x;
        MEM_B(6 * c + 3, data) = pads[c].stick_y;
    }
}

namespace {

// recomp_arcade_cont_ask(): func_800344F0 and func_80034590, the start of a read and of a query.
void cont_ask(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram; (void)ctx;
    arcade_cont_ask();
}

// recomp_arcade_cont_read(data): func_80034618, OSContPad data[4] (6 bytes each). As the library does: a pad that didn't
// answer gets its error and keeps what it had.
void cont_read(uint8_t* rdram, recomp_context* ctx) {
    arcade_cont_read(rdram, _arg<0, PTR(void)>(rdram, ctx));
}

// recomp_arcade_cont_status(data): func_80034570, OSContStatus data[4] (4 bytes each).
void cont_status(uint8_t* rdram, recomp_context* ctx) {
    arcade_cont_status(rdram, _arg<0, PTR(void)>(rdram, ctx));
}

// recomp_arcade_cont_motor(channel, on): func_80039890
void cont_motor(uint8_t* rdram, recomp_context* ctx) {
    arcade_cont_motor(_arg<0, int32_t>(rdram, ctx), _arg<1, int32_t>(rdram, ctx));
}
}  // namespace

// Registers the controller functions under the names the mod imports them by.
void arcade_cont_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_cont_ask", cont_ask);
    recomp::overlays::register_base_export("recomp_arcade_cont_read", cont_read);
    recomp::overlays::register_base_export("recomp_arcade_cont_status", cont_status);
    recomp::overlays::register_base_export("recomp_arcade_cont_motor", cont_motor);
}
