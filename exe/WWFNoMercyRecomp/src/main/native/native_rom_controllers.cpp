// native_rom_controllers.cpp -- Clean native C++ controller polling, front-end input,
// rumble pak, controller pak, edit pad, d-pad helpers, and button layout subsystem (Batch 59: 39 functions).

// Everything between the physical pads and the game: low-level controller polling and Rumble
// Pak servicing, the merged front-end (menu) pad with auto-repeat, Controller Pak detection
// and saving, controller-to-pick / controller-to-slot assignment for match setup, D-pad
// decoding helpers, the configurable button layout, and the edit-mode pad.
#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_logic_rumble.h"

extern "C" {
void osContInit_recomp(uint8_t* rdram, recomp_context* ctx);
void osCreateMesgQueue_recomp(uint8_t* rdram, recomp_context* ctx);
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSetEventMesg_recomp(uint8_t* rdram, recomp_context* ctx);

}

namespace {

// Low-level controller & rumble pak state

// Match / menu / select controller state
constexpr u32 kAddrSavePakPfs = nm::addr::save_pak_pfs;

// Overlay tables & state

// Six-man moved arrays

// Signed 32-bit guest read.
inline s32 rd_s32(u32 addr) { return nm::ref<s32>(addr); }
// Signed 32-bit guest write.
inline void wr_s32(u32 addr, s32 v) { nm::ref<s32>(addr) = v; }

} // namespace

namespace native {

// func_80005BD8 (set_active_controllers)
// Sets the bitmask of controller ports the game wants polled (applied on the next update).
void ctrl_set_active_controllers(s32 mask) {
    nm::ref<s8>(nm::addr::wanted_controllers) = static_cast<s8>(mask);
}

// func_80005C54 (init_rumble_pak)
// Probes one port for a Rumble Pak. The port's found-bit is cleared, then set again if the
// controller reports a pak and the motor initialises; a newly found pak has its rumble stopped.
void ctrl_init_rumble_pak(s32 channel) {
    const s32 ch = static_cast<s32>(static_cast<s16>(channel));
    const u32 bit = 1u << (ch & 31);
    const u8 prev_found = nm::rumble_paks_found();
    const u8 active = nm::active_controllers();
    nm::rumble_paks_found() = static_cast<u8>(prev_found & ~bit);

    if (((static_cast<u32>(active) >> (ch & 31)) & 1u) != 0u &&
        (*P<u16>(nm::addr::controller_statuses + static_cast<u32>(ch * 4)) & 4u) != 0u) {
        const s32 pfs = static_cast<s32>(nm::addr::rumble_pak_pfs + static_cast<u32>(ch * 0x68));
        if (native::input_motor_init(static_cast<s32>(nm::addr::si_event_queue), pfs, ch) == 0) {
            if (((static_cast<u32>(prev_found) >> (ch & 31)) & 1u) == 0u) {
                native::wr_stop_rumble(ch);
            }
            nm::rumble_paks_found() = static_cast<u8>(nm::rumble_paks_found() | bit);
        }
    }
}

// func_800056C0 (init_controllers)
// One-time controller setup: links each controller record to its status slot, initialises
// the SI message queues and controllers, probes and silences all four Rumble Paks, and
// starts the first status query. Returns the osContInit result.
s32 ctrl_init_controllers(void) {
    const u32 queue_addr = nm::addr::si_event_queue;
    const u32 msg_addr = nm::addr::si_event_message;

    for (u32 i = 0; i < 4u; ++i) {
        nm::ref<u32>(nm::addr::controller_records + i * 0xCu) = nm::addr::controller_statuses + i * 4u;
    }

    native::os_create_mesg_queue(static_cast<s32>(queue_addr), static_cast<s32>(msg_addr), 1);
    native::os_set_event_mesg(5, static_cast<s32>(queue_addr), 1);
    const s32 result = native::os_cont_init(static_cast<s32>(queue_addr),
        static_cast<s32>(nm::addr::active_controllers),
        static_cast<s32>(nm::addr::controller_statuses));
    native::core_cont_set_channels(4);
    native::os_create_mesg_queue(
        static_cast<s32>(nm::addr::si_event_queue),
        static_cast<s32>(nm::addr::si_event_message), 1);
    native::os_set_event_mesg(5, static_cast<s32>(nm::addr::si_event_queue), 0);

    // Probe every port for a Rumble Pak and reset its rumble bookkeeping.
    nm::rumble_paks_found() = 0u;
    for (u32 ch = 0; ch < 4u; ++ch) {
        ctrl_init_rumble_pak(static_cast<s32>(ch));
        if (((static_cast<u32>(nm::rumble_paks_found()) >> ch) & 1u) != 0u) {
            native::input_motor_control(static_cast<s32>(nm::addr::rumble_pak_pfs + ch * 0x68u), 0);
        }
        *P<s8>(nm::addr::rumble_timers + ch) = 0;
        *P<s8>(nm::addr::rumble_states + ch) = 0;
        *P<s8>(nm::addr::rumble_motor_reinit + ch) = 0;
    }

    native::input_cont_start_query(static_cast<s32>(nm::addr::si_event_queue));
    nm::shared_lock_taken() = 0;
    return result;
}

// func_80005818 (update_controller_state)
// Per-frame controller service. Collects the pad read started last frame, services rumble
// motors (or re-reads controller status when `poll_status_now` is 1), kicks off the next
// read, and fills each controller record with held and newly pressed buttons.
void ctrl_update_state(s32 poll_status_now) {
    if (nm::shared_lock_taken() == 1) return;

    native::os_recv_mesg(static_cast<s32>(nm::addr::si_event_queue), 0, 1);

    // Remember last frame's buttons so presses can be derived after the new read.
    u16 prev_buttons[4];
    for (u32 i = 0; i < 4u; ++i) {
        prev_buttons[i] = *P<u16>(nm::addr::controller_read_pads + i * 6u);
    }

    native::input_cont_get_read(static_cast<s32>(nm::addr::controller_read_pads));
    const u8 wanted = nm::wanted_controllers();
    if (nm::active_controllers() != wanted) {
        nm::active_controllers() = wanted;
    }

    const s16 pre_nmi = nm::reset_pre_nmi_seen();
    // Status poll requested (and no reset pending): do a full read + status query now.
    if (static_cast<s16>(poll_status_now) == 1 && pre_nmi == 0) {
        native::input_cont_start_read(static_cast<s32>(nm::addr::si_event_queue));
        native::os_recv_mesg(static_cast<s32>(nm::addr::si_event_queue), 0, 1);
        native::input_cont_get_query(static_cast<s32>(nm::addr::controller_statuses));
    } else {
        if (pre_nmi != 0) {
            native::wr_reset_all_rumble(1);
        }
        // Helper: keep trying to switch a motor off, re-initialising it if flagged; after a few
        // frames of the stop countdown the flags are cleared.
        const auto stop_motor_tick = [&](u32 ch, u32 timer_addr, u32 reinit_addr, u32 pfs_addr) {
            if (*P<s8>(reinit_addr) == 1) {
                native::input_motor_init(static_cast<s32>(nm::addr::si_event_queue), static_cast<s32>(pfs_addr), static_cast<s32>(ch));
            }
            if (native::input_motor_control(static_cast<s32>(pfs_addr), 0) != 4) {
                const s8 next_t = static_cast<s8>(static_cast<u8>(*P<u8>(timer_addr) - 1u));
                *P<s8>(timer_addr) = next_t;
                if (next_t < -3) {
                    *P<s8>(reinit_addr) = 0;
                    *P<s8>(timer_addr) = 0;
                }
            }
        };

        // Service each port's rumble: start the motor when its timer begins, count it up while
        // running, and run the stop sequence when the timer is negative.
        for (u32 ch = 0; ch < 4u; ++ch) {
            const u32 timer_addr = nm::addr::rumble_timers + ch;
            const u32 reinit_addr = nm::addr::rumble_motor_reinit + ch;
            const u32 pfs_addr = nm::addr::rumble_pak_pfs + ch * 0x68u;
            const bool found = ((static_cast<u32>(nm::rumble_paks_found()) >> ch) & 1u) != 0u;
            if (found) {
                if (*P<s8>(nm::addr::rumble_states + ch) != 0) {
                    s8 t = *P<s8>(timer_addr);
                    if (t >= 0) {
                        if (t == 0) {
                            native::input_motor_control(static_cast<s32>(pfs_addr), 1);
                            t = *P<s8>(timer_addr);
                        }
                        if (t >= 0) {
                            *P<s8>(timer_addr) = static_cast<s8>(t + 1);
                        } else {
                            native::wr_stop_rumble(static_cast<s32>(ch));
                        }
                    } else {
                        stop_motor_tick(ch, timer_addr, reinit_addr, pfs_addr);
                    }
                } else if (*P<s8>(timer_addr) < 0) {
                    stop_motor_tick(ch, timer_addr, reinit_addr, pfs_addr);
                }
            } else if (*P<s8>(timer_addr) < 0 && *P<s8>(reinit_addr) == 1) {
                native::input_motor_init(static_cast<s32>(nm::addr::si_event_queue), static_cast<s32>(pfs_addr), static_cast<s32>(ch));
                native::input_motor_control(static_cast<s32>(pfs_addr), 0);
                const s8 next_t = static_cast<s8>(static_cast<u8>(*P<u8>(timer_addr) - 1u));
                *P<s8>(timer_addr) = next_t;
                if (next_t < -3) {
                    *P<s8>(reinit_addr) = 0;
                    *P<s8>(timer_addr) = 0;
                }
            }
        }

        // Re-probe one port per frame for a newly inserted Rumble Pak; after all four, refresh
        // the controller statuses instead.
        const s8 probe = nm::rumble_pak_probe_channel();
        if (probe < 4) {
            nm::rumble_pak_probe_channel() = static_cast<s8>(probe + 1);
            ctrl_init_rumble_pak(static_cast<s32>(probe));
        } else {
            native::input_cont_start_read(static_cast<s32>(nm::addr::si_event_queue));
            native::os_recv_mesg(static_cast<s32>(nm::addr::si_event_queue), 0, 1);
            native::input_cont_get_query(static_cast<s32>(nm::addr::controller_statuses));
            nm::rumble_pak_probe_channel() = 0;
        }
    }

    native::input_cont_start_query(static_cast<s32>(nm::addr::si_event_queue));

    // Publish the pads: errored or inactive ports read as zero, the rest get held buttons
    // plus the buttons that went down this frame.
    const u8 active = nm::active_controllers();
    for (u32 j = 0; j < 4u; ++j) {
        const u32 pad = nm::addr::controller_read_pads + j * 6u;
        const u32 rec = nm::addr::controller_records + j * 0xCu;
        const u8 err = nm::view::OSContPadView(pad).err_no();
        if (err != 0u || ((static_cast<u32>(active) >> j) & 1u) == 0u) {
            nm::view::ControllerRecordView(rec).pressed() = 0u;            nm::view::ControllerRecordView(rec).stick_x() = 0;            nm::view::ControllerRecordView(rec).stick_y() = 0;            nm::view::ControllerRecordView(rec).stick_dir() = 0u;            nm::view::ControllerRecordView(rec).flags() = 0u;        } else {
            const u16 cur = nm::view::OSContPadView(pad).button();
            const u16 prev = prev_buttons[j];
            const u16 diff = static_cast<u16>(cur ^ prev);
            nm::view::ControllerRecordView(rec).pressed() = cur;            nm::view::ControllerRecordView(rec).stick_x() = static_cast<s16>(diff & cur);            nm::view::ControllerRecordView(rec).stick_y() = static_cast<s16>(diff & prev);            nm::view::ControllerRecordView(rec).stick_dir() = nm::view::OSContPadView(pad).stick_x();            nm::view::ControllerRecordView(rec).flags() = nm::view::OSContPadView(pad).stick_y();        }
    }
}

// func_800DA7A4 (merge_front_end_controllers)
// Combines the first two connected controllers (four when `which` is 5) into the single
// front-end pad: buttons are ORed together and each stick axis takes the strongest deflection.
void ctrl_merge_front_end(s32 which) {
    nm::ref<s16>(nm::addr::pad_repeat) = 0;
    nm::ref<s16>(nm::addr::pad_pressed) = 0;
    nm::pad_held() = 0u;

    s32 count = static_cast<s32>(nm::connected_controllers());
    const s32 limit = (which == 5) ? 4 : 2;
    if (count > limit) count = limit;

    s32 max_x = 0, min_x = 0, max_y = 0, min_y = 0;
    for (s32 i = 0; i < count; ++i) {
        const u32 rec = nm::addr::controller_records + static_cast<u32>(i * 0xC);
        nm::pad_held() = static_cast<u16>(nm::pad_held() | nm::view::ControllerRecordView(rec).pressed());
        nm::pad_pressed() = static_cast<u16>(nm::pad_pressed() | nm::view::ControllerRecordView(rec).stick_x_u());
        nm::pad_repeat() = static_cast<u16>(
            nm::pad_repeat() | *P<u16>(nm::addr::front_end_pad_repeats + static_cast<u32>(i * 2)));
        const s32 sx = static_cast<s32>(nm::view::ControllerRecordView(rec).stick_dir_s());
        const s32 sy = static_cast<s32>(nm::view::ControllerRecordView(rec).flags_s());
        if (sx > max_x) max_x = sx;
        if (sx < min_x) min_x = sx;
        if (sy > max_y) max_y = sy;
        if (sy < min_y) min_y = sy;
    }

    nm::pad_stick_x() = static_cast<s8>((-min_x < max_x) ? max_x : min_x);
    nm::pad_stick_y() = static_cast<s8>((-min_y < max_y) ? max_y : min_y);
}

// func_800DA90C (read_front_end_controllers)
// Front-end input for this frame: polls the pads, counts connected controllers, builds
// each pad's auto-repeat mask, then exposes either one controller's record or the merged pad.
void ctrl_read_front_end(void) {
    ctrl_update_state(1);

    const s32 active = rd_s32(nm::addr::front_end_controller);
    // Controller selection changed: restart every auto-repeat timer.
    if (active != rd_s32(nm::addr::last_front_end_controller)) {
        for (u32 i = 0; i < 64u; ++i) {
            *P<u8>(nm::addr::front_end_button_repeat_timers + i) = 0u;
        }
        wr_s32(nm::addr::last_front_end_controller, active);
    }

    // Count leading connected pads and compute per-button repeat (4-frame delay, then every
    // other frame while held).
    nm::connected_controllers() = static_cast<s32>(0);
    for (s32 pad = 0; pad < 4; ++pad) {
        const u32 rec = nm::addr::controller_records + static_cast<u32>(pad * 0xC);
        const u32 status_ptr = nm::ref<u32>(rec);
        if (nm::view::OSContStatusView(status_ptr).err_no_u() == 0u && static_cast<s32>(nm::connected_controllers()) == pad) {
            nm::connected_controllers() = static_cast<s32>(pad + 1);
        }

        u16 rep = 0u;
        const u16 pressed = nm::view::MenuCamStepView(rec).y();
        const u16 held = nm::view::MenuCamStepView(rec).x();
        const u32 timer_base = nm::addr::front_end_button_repeat_timers + static_cast<u32>(pad * 16);
        for (u32 j = 0; j < 16u; ++j) {
            const u16 bit = static_cast<u16>(1u << j);
            if ((pressed & bit) != 0u) {
                rep = static_cast<u16>(rep | bit);
                *P<u8>(timer_base + j) = 4u;
            } else if ((held & bit) != 0u) {
                const u8 prev = *P<u8>(timer_base + j);
                *P<u8>(timer_base + j) = static_cast<u8>(prev - 1u);
                if ((prev & 0x80u) != 0u) {
                    rep = static_cast<u16>(rep | bit);
                    *P<u8>(timer_base + j) = 1u;
                }
            }
        }
        *P<u16>(nm::addr::front_end_pad_repeats + static_cast<u32>(pad * 2)) = rep;
    }

    // Selections 4 and up mean "any controller": merge; otherwise copy that pad's record.
    if (active >= 4) {
        ctrl_merge_front_end(active);
    } else {
        native::mem_copy_memory(
            static_cast<s32>(nm::addr::controller_records + static_cast<u32>(active * 0xC)),
            static_cast<s32>(nm::addr::front_end_pad_record),
            0xC);
        nm::pad_repeat() = *P<u16>(nm::addr::front_end_pad_repeats + static_cast<u32>(active * 2));
        // On Superstar Select (screens 26/27), if waiting for P2..P4 while that pad is
        // completely idle (e.g., an extra/virtual controller is connected on PC), still
        // allow P1 to press B (0x4000) to undo/back out instead of trapping the player.
        const s16 scr = nm::menu_screen();
        if (active > 0 && (scr == 26 || scr == 27) &&
            nm::pad_held() == 0u && nm::pad_pressed() == 0u) {
            constexpr u16 kBtnB = 0x4000u;
            const u32 p1_rec = nm::addr::controller_records;
            const u16 p1_held = static_cast<u16>(nm::view::ControllerRecordView(p1_rec).pressed() & kBtnB);
            const u16 p1_pressed = static_cast<u16>(nm::view::ControllerRecordView(p1_rec).stick_x_u() & kBtnB);
            const u16 p1_repeat = static_cast<u16>(*P<u16>(nm::addr::front_end_pad_repeats) & kBtnB);
            if ((p1_held | p1_pressed | p1_repeat) != 0u) {
                nm::pad_held() = static_cast<u16>(nm::pad_held() | p1_held);
                nm::pad_pressed() = static_cast<u16>(nm::pad_pressed() | p1_pressed);
                nm::pad_repeat() = static_cast<u16>(nm::pad_repeat() | p1_repeat);
            }
        }
    }
    *P<s16>(nm::addr::front_end_clear_flag) = 0;
}

// func_800E2BE0 (reset_button_layout)
// Restores `player`'s 9-byte button layout to the defaults.
void ctrl_reset_button_layout(s32 player) {
    native::util_copy_default_button_layout(P<u8>(nm::addr::button_layouts + static_cast<u32>(player * 9)));
}

// func_800E52EC (check_rumble_pak)
// Probes for a Rumble Pak on `channel`; returns the error status, or 0x40 when a Rumble Pak
// is present.
s32 ctrl_check_rumble_pak(s32 channel) {
    const s32 status = native::input_motor_init_native(rd_s32(nm::addr::save_lock_queue), channel);
    return (status != 0) ? status : 0x40;
}

// func_800E5324 (init_controller_pak)
// Initialises the Controller Pak on `channel`. If the device is not a Controller Pak
// (error 0xB), checks for a Rumble Pak instead and invalidates the selected pak channel.
// Returns and stores the pak result code.
s32 ctrl_init_controller_pak(s32 channel) {
    const s32 res = native::gcf_pfs_init_pak(rd_s32(nm::addr::save_lock_queue), static_cast<s32>(kAddrSavePakPfs), channel);
    nm::pfs_result() = static_cast<s32>(res);
    if (res == 0xB) {
        const s32 rumble_res = ctrl_check_rumble_pak(channel);
        if (rumble_res != 0) {
            nm::pfs_result() = static_cast<s32>(rumble_res);
            nm::pak_channel() = static_cast<s8>(0xFF);
        }
    }
    return static_cast<s32>(nm::pfs_result());
}

// func_800E4E1C (select_controller_pak)
// Makes `channel` the selected Controller Pak, initialising it only if it is not already
// selected. Returns 0 on success or the pak error.
s32 ctrl_select_controller_pak(s32 channel) {
    const s32 cur = static_cast<s32>(nm::ref<u8>(nm::addr::pak_channel));
    if (cur != channel) {
        const s32 res = ctrl_init_controller_pak(channel);
        nm::pfs_result() = static_cast<s32>(res);
        if (res == 0) {
            nm::ref<u8>(nm::addr::pak_channel) = static_cast<u8>(channel);
        }
        return res;
    }
    return 0;
}

// func_800E53C8 (check_controller_pak)
// Under the save lock, re-checks what is plugged into `channel` (Controller Pak, Rumble
// Pak, or nothing) and returns the result code without changing the selected channel.
s32 ctrl_check_controller_pak(s32 channel) {
    native::save_take_lock();
    const s32 res = native::gcf_pfs_init_pak(rd_s32(nm::addr::save_lock_queue), static_cast<s32>(kAddrSavePakPfs), channel);
    nm::pfs_result() = static_cast<s32>(res);
    if (res == 0xB) {
        const s32 rumble_res = ctrl_check_rumble_pak(channel);
        if (rumble_res != 0) {
            nm::pfs_result() = static_cast<s32>(rumble_res);
        }
    }
    native::save_release_lock();
    return static_cast<s32>(static_cast<s32>(nm::pfs_result()));
}

// func_800E5660 (save_to_controller_pak)
// Saves the game to the Controller Pak in port 1: packs created superstars, selects the
// pak, allocates the game note and writes it. Returns the last pak result code.
s32 ctrl_save_to_controller_pak(s32 /*unused*/) {
    native::agm_pack_default_created_superstars();
    native::save_take_lock();
    const s32 sel_res = ctrl_select_controller_pak(0);
    nm::pfs_result() = static_cast<s32>(sel_res);
    if (sel_res == 0) {
        const s32 note_res = native::core_allocate_game_note();
        nm::pfs_result() = static_cast<s32>(note_res);
        if (note_res == 0) {
            const s32 wr_res = native::save_write_to_pak();
            nm::pfs_result() = static_cast<s32>(wr_res);
        }
    }
    native::save_release_lock();
    native::util_empty_800E4BEC();
    return static_cast<s32>(static_cast<s32>(nm::pfs_result()));
}

// func_800FD934 (ai_dpad_toward_target)
// D-pad bits that steer the current CPU wrestler toward its target.
u32 ctrl_ai_dpad_toward_target(void) {
    const s32 dir = native::sh_direction_to(static_cast<s32>(nm::addr::ai_own_x), static_cast<s32>(nm::addr::ai_target_x));
    return static_cast<u32>(*P<u16>(nm::addr::direction_stick_bits + static_cast<u32>(dir * 2)));
}

// func_8010AC00 (set_pick_with_controller)
// Stores pick `i`'s superstar, costume and controlling pad in the selection table.
void ctrl_set_pick_with_controller(s32 i, s32 superstar, s32 costume, s32 team) {
    const u32 off = static_cast<u32>(i * 0xC);
    *P<s16>(nm::addr::select_picks + off) = static_cast<s16>(superstar);
    *P<s8>(nm::addr::select_pick_costume + off) = static_cast<s8>(costume);
    *P<s8>(nm::addr::select_pick_controller + off) = static_cast<s8>(team);
}

// func_8010AD10 (pick_controller)
// Controller assigned to selection pick `i`.
u32 ctrl_pick_controller(s32 i) {
    return static_cast<u32>(*P<u8>(nm::addr::select_pick_controller + static_cast<u32>(i * 0xC)));
}

// func_8010AD2C (entry_controller)
// Controller assigned to match entry `i`; tag matches use every second pick.
u32 ctrl_entry_controller(s32 i) {
    const u32 off = ((static_cast<u32>(nm::match_type()) & nm::consts::MatchType::kLayout4Picks) != 0u)
        ? static_cast<u32>(i * 0x18)
        : static_cast<u32>(i * 0xC);
    return static_cast<u32>(*P<u8>(nm::addr::select_pick_controller + off));
}

// func_8010AEC4 (entrant_controller)
// Controller assigned to match slot `slot` (0 = CPU).
s32 ctrl_entrant_controller(s32 slot) {
    return rd_s32(nm::addr::match_slot_controllers + static_cast<u32>(slot * 4));
}

// func_8010F170 (winner_slot_controller)
// Zero-based controller of the winning slot (0 if the winner was CPU-controlled).
s32 ctrl_winner_slot_controller(void) {
    const s32 c = rd_s32(nm::addr::match_slot_controllers + static_cast<u32>(nm::winner_slot() * 4));
    return c - (c != 0 ? 1 : 0);
}

// func_8010F194 (set_menu_input_controller)
// Chooses which controller drives the current menu screen: any pad on shared screens, the
// pad of the player whose pick is being made on selection screens, the winner's pad on
// result screens, otherwise controller 1.
void ctrl_set_menu_input_controller(void) {
    const s32 screen_less_11 = static_cast<s32>(static_cast<s16>(static_cast<u16>(nm::menu_screen()) - 0xBu));
    switch (screen_less_11) {
    case 17:
    case 31:
        wr_s32(nm::addr::front_end_controller, 5);
        return;
    case 15:
    // Selection screens: depends on the menu context.
    case 16: {
        const u32 context = static_cast<u32>(native::ovl_menu_context());
        switch (context) {
        case 0:
        case static_cast<u32>(nm::consts::MenuContext::kMultiPlay):
        case static_cast<u32>(nm::consts::MenuContext::kHandicapOrTripleThreat):
        case static_cast<u32>(nm::consts::MenuContext::kCageLadderHardcoreA):
        case static_cast<u32>(nm::consts::MenuContext::kCageLadderHardcoreB): {
            s32 pick;
            if ((static_cast<u32>(nm::match_type()) & nm::consts::MatchType::kMultiPlayLabel8524) != 0u && nm::mode_number() >= 5) {
                pick = (native::gta_split_entrant_by_team(nm::picks_placed()) >> 8) & 3;
            } else {
                pick = nm::picks_placed();
            }
            const s32 c = static_cast<s32>(ctrl_pick_controller(pick));
            wr_s32(nm::addr::front_end_controller, (c != 0) ? (c - 1) : 0);
            return;
        }
        case 3:
        case 13:
            wr_s32(nm::addr::front_end_controller, 5);
            return;
        default:
            wr_s32(nm::addr::front_end_controller, 0);
            return;
        }
    }
    case 19:
        if (static_cast<u32>(rd_s32(nm::addr::field_label) - 0x5116) < 2u) {
            wr_s32(nm::addr::front_end_controller, ctrl_winner_slot_controller());
        }
        return;
    case 0:
        if (nm::ref<u16>(static_cast<u32>(nm::screen_record_now()) + 0x5B2u) == 0x800u) {
            wr_s32(nm::addr::front_end_controller, ctrl_winner_slot_controller());
        }
        return;
    default:
        wr_s32(nm::addr::front_end_controller, 0);
        return;
    }
}

// func_8012E218 (set_pick_controllers)
// Loads the per-pick controller numbers from player-option preset `option`; picks beyond
// the fourth are set to CPU.
void ctrl_set_pick_controllers(s32 option) {
    u32 rec = nm::addr::select_pick_controller;
    u32 src = nm::addr::player_option_pick_controllers + static_cast<u32>((option & 0xFF) * 6);
    do {
        if (static_cast<s32>(rec) >= static_cast<s32>(nm::addr::select_pick_controller_4)) {
            *P<u8>(rec) = 0u;
        } else {
            *P<u8>(rec) = *P<u8>(src);
        }
        rec += 0xCu;
        ++src;
    } while (static_cast<s32>(rec) < static_cast<s32>(nm::addr::select_picks_controller_end));
}

// func_8012E2D0 (set_pick_controllers_and_reset_select)
// Applies a player-option preset to the picks and restarts the selection state machine.
void ctrl_set_pick_controllers_and_reset_select(s32 option) {
    ctrl_set_pick_controllers(option);
    wr_s32(nm::addr::select_state, 0);
}

// func_80131DC8 (apron_stick_direction)
// On the apron: returns 1 or 2 if `buttons` contains the first or second stick direction
// mask for the wrestler's ring side, else 0.
s32 ctrl_apron_stick_direction(P<void> wrestler, s32 buttons) {
    const u32 off = static_cast<u32>(static_cast<s32>(nm::view::WrestlerView(wrestler).zone_index()) * 2);
    if ((*P<u16>(nm::addr::apron_stick_first_masks + off) & static_cast<u32>(buttons)) != 0u) {
        return 1;
    }
    return ((*P<u16>(nm::addr::apron_stick_second_masks + off) & static_cast<u32>(buttons)) != 0u) ? 2 : 0;
}

// func_80132430 (set_bracket_pick_controllers)
// Copies controller assignments from the bracket screen's 16 rows into the pick table
// (both partners in tag matches). With `all` set every labelled row gets controller 1.
void ctrl_set_bracket_pick_controllers(s32 all, s32 value) {
    const u32 widgets = static_cast<u32>(nm::bracket_widgets());
    s32 val = (all != 0) ? 1 : value;
    u32 rec = widgets + 0xD4u;
    const bool is_tag = (static_cast<u32>(nm::match_type()) & nm::consts::MatchType::kLayout4Picks) != 0u;
    for (s32 i = 0; i < 16; ++i) {
        const u16 label = nm::view::StoryBranchView(rec).word_14(); // MenuRow::label - MenuRow::choice
        if (label != 0u) {
            const s32 idx = static_cast<s32>(label & 0xFu);
            if (all == 0) {
                val = static_cast<s32>(*P<s8>(rec));
                if (val >= 2) val -= 2;
            }
            if (is_tag) {
                *P<s8>(nm::addr::select_pick_controller + static_cast<u32>(idx * 0x18)) = static_cast<s8>(val);
                nm::ref<u8>(nm::addr::select_pick_controller + static_cast<u32>((idx * 2 + 1) * 0xC)) = static_cast<u8>(val);
            } else {
                *P<s8>(nm::addr::select_pick_controller + static_cast<u32>(idx * 0xC)) = static_cast<s8>(val);
            }
        }
        rec += nm::consts::RecordSize::kMenuRow;
    }
}

// func_80132940 (remap_buttons_by_layout)
// Translates raw pad buttons into game buttons using `port`'s layout. Stick/D-pad bits pass
// through; each layout slot's physical button, if down, adds that slot's game button, and
// any other unmapped button adds the "other" button.
void ctrl_remap_buttons_by_layout(s32 port, P<u16> buttons, s32 pad_button_in) {
    u16* native_btn = nm::state::control_history_u16_ptr(buttons.a);
    u16 btn_val = native_btn ? *native_btn : static_cast<u16>(*buttons);
    s32 pad_button = pad_button_in;
    s32 mapped = 0;
    u32 result = static_cast<u32>(btn_val) & 0x1FC0u;
    u32 layout_addr = nm::addr::button_layouts + static_cast<u32>(port * 9);

    // Walk the 8 layout slots: layout value -> physical button mask.
    for (u32 i = 0; i < 8u; ++i) {
        const u8 lv = *P<u8>(layout_addr + i);
        switch (lv) {
        case 0: pad_button = 0x8000; break;
        case 1: pad_button = 0x4000; break;
        case 2: pad_button = 0x0020; break;
        case 3: pad_button = 0x0010; break;
        case 4: pad_button = 0x0008; break;
        case 5: pad_button = 0x0004; break;
        case 6: pad_button = 0x0002; break;
        case 7: pad_button = 0x0001; break;
        case 8: pad_button = 0x2000; break;
        default: break;
        }
        const u32 cur = static_cast<u32>(btn_val);
        mapped |= pad_button;
        if ((static_cast<u32>(pad_button) & cur) != 0u) {
            const u16 gb = *P<u16>(nm::addr::button_layout_game_buttons + i * 2u);
            btn_val = static_cast<u16>(cur & ~static_cast<u32>(pad_button));
            result |= static_cast<u32>(gb);
        }
    }

    // Any remaining unmapped button counts as the catch-all game button.
    if ((static_cast<u32>(btn_val) & (~static_cast<u32>(mapped) & ~0x1FC0u)) != 0u) {
        result |= static_cast<u32>(nm::button_layout_other_button());
    }
    if (native_btn) {
        *native_btn = static_cast<u16>(result);
    } else {
        *buttons = static_cast<u16>(result);
    }
}

// func_80132EEC (dpad_side)
// First D-pad direction held: 0 up, 1 right, 2 down, 3 left, or -1 for none.
s32 ctrl_dpad_side(s32 buttons) {
    if ((buttons & 0x800) != 0) return 0;
    if ((buttons & 0x100) != 0) return 1;
    if ((buttons & 0x400) != 0) return 2;
    if ((buttons & 0x200) != 0) return 3;
    return -1;
}

// func_80132F28 (dpad_direction_8)
// D-pad as one of eight directions, 1 = up then clockwise to 8 = up-left; 0 for none or
// for contradictory combinations.
s32 ctrl_dpad_direction_8(s32 buttons) {
    switch (buttons & 0xF00) {
    case 0x800: return 1;
    case 0x900: return 2;
    case 0x100: return 3;
    case 0x500: return 4;
    case 0x400: return 5;
    case 0x600: return 6;
    case 0x200: return 7;
    case 0xA00: return 8;
    default: return 0;
    }
}

// func_80132F90 (dpad_diagonal_corner)
// D-pad diagonal only: 0 up-right, 1 down-right, 2 down-left, 3 up-left, else -1.
s32 ctrl_dpad_diagonal_corner(s32 buttons) {
    switch (buttons & 0xF00) {
    case 0x900: return 0;
    case 0x500: return 1;
    case 0x600: return 2;
    case 0xA00: return 3;
    default: return -1;
    }
}

// func_80132FCC (dpad_vertical_code)
// Vertical-priority D-pad code: 1 up, 2 down, 3 left/right only, 0 none.
s32 ctrl_dpad_vertical_code(s32 buttons) {
    if ((buttons & 0x800) != 0) return 1;
    if ((buttons & 0x400) != 0) return 2;
    return ((buttons & 0x300) != 0) ? 3 : 0;
}

// func_801337B0 (controller_pak_page_enter)
// Entering the Controller Pak page: flip the widget pool and start the page at step 1.
void ctrl_pak_page_enter(void) {
    native::brc_flip_widget_pool();
    wr_s32(nm::addr::pak_page_step, 1);
}

// func_801337D8 (controller_pak_page_leave)
// Leaving the Controller Pak page needs no work.
void ctrl_pak_page_leave(void) {
}

// func_80134280 (pressed_layout_button)
// Index (0-7) of the first layout button newly pressed on this pad, or -1.
s32 ctrl_pressed_layout_button(P<void> pad) {
    const u16 pressed = nm::view::ControllerRecordView(pad.a).stick_x_u();
    for (s32 i = 0; i < 8; ++i) {
        if ((*P<u16>(nm::addr::button_layout_button_masks + static_cast<u32>(i * 2)) & pressed) != 0u) {
            return i;
        }
    }
    return -1;
}

// func_801342C0 (assign_button_in_layout)
// Assigns physical button `value` to layout slot `slot`; whichever other slot already used
// that button receives the slot's previous one, keeping the layout a permutation.
void ctrl_assign_button_in_layout(s32 player, s32 slot, u32 value) {
    const u32 base = nm::addr::button_layouts + static_cast<u32>(player * 9);
    const u32 target = base + static_cast<u32>(slot);
    const u8 prev = *P<u8>(target);
    *P<u8>(target) = static_cast<u8>(value);
    for (u32 i = 0; i < 8u; ++i) {
        const u32 cur = base + i;
        if (cur == target) continue;
        if (*P<u8>(cur) == static_cast<u8>(value)) {
            *P<u8>(cur) = prev;
            return;
        }
    }
}

// func_80134314 (build_button_layout_rows)
// Builds the ten menu-row values for a player's layout page: row index in the high nibble,
// the assigned button in the low nibble for the eight button rows.
void ctrl_build_button_layout_rows(s32 player) {
    const u32 dst = nm::addr::button_layout_rows + static_cast<u32>(player << 5);
    const u32 layout = nm::addr::button_layouts + static_cast<u32>(player * 9);
    for (s32 row = 0; row < 10; ++row) {
        s16 val = static_cast<s16>(row * 0x10);
        if (row >= 2) {
            val = static_cast<s16>(val | *P<u8>(layout + static_cast<u32>(row - 2)));
        }
        *P<s16>(dst + static_cast<u32>(row * 2)) = val;
    }
}

// func_8013437C (init_button_layout_page)
// Sets up the button layout screen: marks the four player rows and builds each layout.
void ctrl_init_button_layout_page(void) {
    u32 row = static_cast<u32>(nm::button_layout_screen_rows());
    for (s32 i = 0; i < 4; ++i) {
        nm::view::MenuRowView(row).kind_data() = 1; // MenuRow::kind_data
        ctrl_build_button_layout_rows(i);
        row += nm::consts::RecordSize::kMenuRow;
    }
}

// func_80135180 (set_vs_card_controller_rows)
// Places the controller number icons on the versus card. With `off` set, or for CPU slots,
// the row is hidden; otherwise it is positioned from the layout table for the match type.
void ctrl_set_vs_card_rows(s32 off) {
    s32 layout_first = -1;
    if (off == 0) {
        const s32 mt = nm::match_type();
        if ((static_cast<u32>(mt) & nm::consts::MatchType::kLayout2Picks) != 0u) {
            layout_first = 0;
        } else if ((static_cast<u32>(mt) & nm::consts::MatchType::kLayout3PicksA) != 0u) {
            layout_first = 4;
        } else {
            layout_first = ((static_cast<u32>(mt) & nm::consts::MatchType::kRoyalRumble) != 0u) ? 12 : 8;
        }
    }

    int rr_humans[4]{};
    int rr_human_count = 0;
    const bool rr_human_vs = (off == 0) && native::rumble_random_vs_humans(rr_humans, rr_human_count);

    // Update each of the four slot rows (rows 9..12; 0x528 = 9 * 0x88 + 0x60).
    nm::view::MenuRowView rows_view(static_cast<u32>(nm::vs_card_rows()));
    for (s32 i = 0; i < 4; ++i) {
        const s32 ctrl = rd_s32(nm::addr::match_slot_controllers + static_cast<u32>(i * 4));
        s16 lx = -1, ly = 0;
        if (rr_human_vs) {
            int h_idx = -1;
            for (int h = 0; h < rr_human_count; ++h) {
                if (rr_humans[h] == i) { h_idx = h; break; }
            }
            if (h_idx >= 0) {
                if (rr_human_count == 1) {
                    lx = 0;
                    ly = 54;
                } else {
                    const s32 base_l = (rr_human_count == 2) ? 0 : 4;
                    const u32 off_p = static_cast<u32>((base_l + h_idx) * 4);
                    lx = *P<s16>(nm::addr::vs_card_slot_layouts + off_p);
                    ly = nm::view::BracketPointRecView(nm::addr::vs_card_slot_layouts + off_p).w2();
                }
            }
        } else if (layout_first >= 0) {
            const u32 off_p = static_cast<u32>((layout_first + i) * 4);
            lx = *P<s16>(nm::addr::vs_card_slot_layouts + off_p);
            ly = nm::view::BracketPointRecView(nm::addr::vs_card_slot_layouts + off_p).w2();
        }
        auto rv = rows_view[9 + i];
        if (layout_first < 0 || lx == -1 || ctrl <= 0) {
            rv.flags() = static_cast<u16>(static_cast<u16>(rv.flags()) | 1u);
            wr_s32(nm::addr::entrance_walk_path + static_cast<u32>(i * 4), 0);
            rv.label_s() = 0x2400;
        } else {
            rv.flags() = static_cast<u16>(static_cast<u16>(rv.flags()) & 0xFFF0u);
            rv.x() = static_cast<f32>(lx);
            rv.y() = static_cast<f32>(ly);
            rv.label_s() = static_cast<s16>(ctrl + 0x2400);
            wr_s32(nm::addr::entrance_walk_path + static_cast<u32>(i * 4), 1);
        }
    }
}

// func_801353F8 (set_slot_controllers_from_player_option)
// Assigns controllers to match slots from player-option preset `option` (reordered for
// match-type bit 0x80), then refreshes the versus card rows.
void ctrl_set_slot_controllers_from_player_option(s32 option) {
    const s32 mt = nm::match_type();
    const u32 base = nm::addr::player_option_pick_controllers + static_cast<u32>((option & 0xFF) * 6);
    if ((static_cast<u32>(mt) & nm::consts::MatchType::kCategoryHandicapOrTripleThreat) != 0u) {
        const s32 c0 = static_cast<s32>(nm::view::ColourRgba8View(base).r());
        const s32 c1 = static_cast<s32>(nm::view::ColourRgba8View(base).g());
        const s32 c2 = static_cast<s32>(nm::view::ColourRgba8View(base).b());
        const s32 c3 = static_cast<s32>(nm::view::ColourRgba8View(base).alpha());
        if ((static_cast<u32>(mt) & nm::consts::MatchType::kLayout2Picks) != 0u) {
            wr_s32(nm::addr::match_slot_controllers + 0u, c1);
            wr_s32(nm::addr::match_slot_controllers + 4u, c2);
            wr_s32(nm::addr::match_slot_controllers + 8u, c0);
            wr_s32(nm::addr::match_slot_controllers + 12u, c3);
        } else {
            wr_s32(nm::addr::match_slot_controllers + 0u, c1);
            wr_s32(nm::addr::match_slot_controllers + 4u, c2);
            wr_s32(nm::addr::match_slot_controllers + 8u, c3);
            wr_s32(nm::addr::match_slot_controllers + 12u, c0);
        }
    } else {
        for (u32 i = 0; i < 4u; ++i) {
            wr_s32(nm::addr::match_slot_controllers + i * 4u, static_cast<s32>(*P<u8>(base + i)));
        }
    }
    ctrl_set_vs_card_rows(0);
    if (nm::menu_screen() == 0x19) {
        const u32 mt_u = static_cast<u32>(mt);
        if ((mt_u & (nm::consts::MatchType::kRoyalRumble | nm::consts::MatchType::kMultiPlayLabel8522)) ==
                (nm::consts::MatchType::kRoyalRumble | nm::consts::MatchType::kMultiPlayLabel8522) &&
            (mt_u & (nm::consts::MatchType::kMultiPlayLabel8523 | nm::consts::MatchType::kMultiPlayLabel8524)) == 0u) {
            native::lkd_place_match_men_models();
        }
    }
}

// func_8013B584 (set_title_page_buttons)
// Shows or hides the two title-page button prompts according to button set `set`.
void ctrl_set_title_page_buttons(s32 set) {
    u32 entry = nm::addr::title_page_button_sets + static_cast<u32>(set * 8);
    u32 rec = static_cast<u32>(nm::screen_record_now()) + 0x48Au;
    for (u32 i = 0; i < 2u; ++i) {
        const u16 w0 = nm::view::U16PairView(entry).first();
        if (w0 != 0u) {
            nm::view::RowFlagsTailView(rec).flags() = static_cast<u16>(nm::view::RowFlagsTailView(rec).flags() & 0xFFF0u);
            nm::view::RowFlagsTailView(rec).label() = w0;
            nm::view::RowFlagsTailView(rec).word_10() = nm::view::U16PairView(entry).second();
        } else {
            nm::view::RowFlagsTailView(rec).flags() = static_cast<u16>(nm::view::RowFlagsTailView(rec).flags() | 1u);
        }
        entry += 4u;
        rec += nm::consts::RecordSize::kMenuRow;
    }
}

// func_8013F0F0 (keyboard_cursor_to_buttons)
// Moves the name-entry cursor from the letter grid to the button rows: down moves between
// the two button rows, otherwise the column decides which row is entered.
void ctrl_keyboard_cursor_to_buttons(s32 down) {
    const s32 b = rd_s32(nm::addr::page_word_b);
    const u32 rows = static_cast<u32>(nm::keyboard_page_rows());
    if ((nm::view::MenuRowView(rows + static_cast<u32>(b * static_cast<s32>(nm::consts::RecordSize::kMenuRow))).flags() & 0xFu) != 0u) {
        return;
    }
    s32 row;
    if (down != 0) {
        wr_s32(nm::addr::page_word_a, 0xF);
        row = (b == 5) ? 4 : 5;
    } else {
        const s32 a = rd_s32(nm::addr::page_word_a);
        if (a < 5) {
            wr_s32(nm::addr::page_word_a, 0xF);
            row = 4;
        } else {
            if (a < 10) {
                wr_s32(nm::addr::page_word_a, 0xF);
            }
            row = 5;
        }
    }
    wr_s32(nm::addr::page_word_b, row);
}

// func_80146EC0 (read_edit_pad)
// Fills the edit-mode pad record from controller 1: dead-zoned stick axes scaled to
// -1..1, held / changed / pressed / released buttons, and two auto-repeat masks.
void ctrl_read_edit_pad(s32 pad) {
    const u32 p = static_cast<u32>(pad);
    if (!nm::state::zero_editor_pad_at(p)) {
        native::mem_zero_bytes(pad, 0x14);
    }

    // Stick axes with a +/-3 dead zone.
    const u8 sx_u8 = nm::view::ControllerRecordView(nm::addr::controller_records).stick_dir();
    if (static_cast<u32>((sx_u8 + 3u) & 0xFFu) < 7u) {
        nm::view::EditPadView(p).stick_x() = 0.0f;
    } else {
        nm::view::EditPadView(p).stick_x() = static_cast<f32>(static_cast<s8>(sx_u8)) * 0.0125f;
    }

    const u8 sy_u8 = nm::view::ControllerRecordView(nm::addr::controller_records).flags();
    if (static_cast<u32>((sy_u8 + 3u) & 0xFFu) < 7u) {
        nm::view::EditPadView(p).stick_y() = 0.0f;
    } else {
        nm::view::EditPadView(p).stick_y() = static_cast<f32>(static_cast<s8>(sy_u8)) * 0.0125f;
    }

    // Button edges relative to the previous call.
    const u16 held = nm::view::ControllerRecordView(nm::addr::controller_records).pressed();
    nm::view::EditPadView(p).held() = held;
    if (nm::edit_pad_last() == 0xFFFFu) {
        nm::edit_pad_last() = held;
    }

    const u16 last = nm::edit_pad_last();
    const u16 changed = static_cast<u16>(last ^ held);
    const u16 pressed = static_cast<u16>(changed & held);
    const u16 released = static_cast<u16>(changed & last);
    nm::view::EditPadView(p).changed() = changed;
    nm::view::EditPadView(p).pressed() = pressed;
    nm::view::EditPadView(p).released() = static_cast<s16>(released);

    // Per-button repeat: "slow" repeats after 16 frames of holding, "repeating" every 3 frames.
    u16 slow_rep = nm::view::EditPadView(p).slow_repeat();
    u16 repeating = nm::view::EditPadView(p).repeating();
    for (u32 i = 0; i < 16u; ++i) {
        const u16 bit = static_cast<u16>(1u << i);
        const u32 slow_addr = nm::addr::edit_pad_slow_repeat_counts + i * 4u;
        const u32 rep_addr = nm::addr::edit_pad_repeat_counts + i * 4u;

        const s32 hold_cnt = rd_s32(slow_addr);
        if (hold_cnt < 16) {
            wr_s32(slow_addr, hold_cnt + 1);
            slow_rep = static_cast<u16>(slow_rep | (pressed & bit));
        } else {
            slow_rep = static_cast<u16>(slow_rep | (held & bit));
        }

        const s32 rep_cnt = rd_s32(rep_addr);
        if (rep_cnt < 3) {
            wr_s32(rep_addr, rep_cnt + 1);
            repeating = static_cast<u16>(repeating | (pressed & bit));
        } else {
            repeating = static_cast<u16>(repeating | (held & bit));
            wr_s32(rep_addr, 0);
        }

        if ((changed & bit) != 0u) {
            wr_s32(slow_addr, 0);
            wr_s32(rep_addr, 0);
        }
    }
    nm::view::EditPadView(p).slow_repeat() = slow_rep;
    nm::view::EditPadView(p).repeating() = repeating;
    nm::edit_pad_last() = held;
}

} // namespace native
