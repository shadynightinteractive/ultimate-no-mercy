// native_rom_goto_combat_fx.cpp -- Clean native C++ combat states, AI planners,
// audio load filter, menu/editor pages, HUD/rendering helpers, and Controller/GB Pak I/O
// (Batch 94: 80 functions, prefix: gcf_).

// Every function keeps its original address tag; the prose under each tag describes what the native
// code does. "Plan" numbers are the CPU opponent's plan ids, "state" numbers are wrestler state ids,
// and wrestler states are small phase machines stepped once per frame.
#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "native_logic_rumble.h"
#include "native_hud_layout.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_hiac.h"
#include "nm_career_engine.h"
#include "nm_story_state.h"
#include "../crowd_brawl_layout.h"

extern "C" {
void __osSiRawStartDma_recomp(uint8_t* rdram, recomp_context* ctx);
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osViBlack_recomp(uint8_t* rdram, recomp_context* ctx);
void osViSetYScale_recomp(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);

void func_800007D4(uint8_t* rdram, recomp_context* ctx); // heap_alloc
void func_80036600(uint8_t* rdram, recomp_context* ctx); // compare_bytes
void func_800EC990(uint8_t* rdram, recomp_context* ctx); // add_hit_stat
void func_80132C30(uint8_t* rdram, recomp_context* ctx); // track_mash_presses
}

namespace native {

namespace {
// Rounds an address up to the "high half" value a MIPS lui/addiu pair would load.
inline constexpr u32 gcf_hi(u32 addr) {
    return (addr + 0x8000u) & 0xFFFF0000u;
}

// Emulates an unaligned "load word left": merges the high bytes read at addr into reg.
inline u32 gcf_lwl(u32 reg, u32 addr) {
    u32 shift = (addr & 3u) * 8u;
    return (static_cast<u32>(nm::ref<u32>(addr & ~3u)) << shift) | (reg & ((1u << shift) - 1u));
}

// Emulates an unaligned "load word right": merges the low bytes read at addr into reg.
inline u32 gcf_lwr(u32 reg, u32 addr) {
    u32 shift = (3u - (addr & 3u)) * 8u;
    return (static_cast<u32>(nm::ref<u32>(addr & ~3u)) >> shift) | (reg & ~(0xFFFFFFFFu >> shift));
}
} // namespace

// func_80147098 (grow_effect_segment)
// Grows one node of an effect segment tree: resolves the node's segment (from its first or second
// child when asked), passes it up to the parent, then marks the pair entry that the segment's current
// cursor points at and advances that cursor when arg10 is 0x40.
void gcf_grow_effect_segment(s32 arg0, s32 arg1, s32 arg3, s32 arg4, s32 arg5, s32 arg6, s32 arg7, s32 arg8, s32 arg9, s32 arg10) {
    s32 seg = 0;
    if (arg8 == 1) {
        seg = *P<s32>((u32)(arg7 + arg9 * 0x14));
    }
    if (arg8 == 2) {
        seg = *P<s32>((u32)(arg7 + arg9 * 0x14 + 4));
    }
    s32 node = arg7 + arg9 * 0x14;
    s32 parent = *P<s32>((u32)(node + 0xC));
    if (parent != -1) {
        if (*P<s32>((u32)(node + 0x10)) == 0) {
            *P<s32>((u32)(arg7 + parent * 0x14)) = seg;
        } else {
            *P<s32>((u32)(arg7 + parent * 0x14 + 4)) = seg;
        }
    }
    *P<s32>((u32)(node + 8)) = seg;

    // Marks the pair entry at index idx of a segment record as used, on the side selected by arg10.
    auto mark_pair_entry = [&](u32 rec, s32 idx, s32 dst_table) {
        u32 pair = (u32)(nm::view::EffectSegmentLinkView(rec).parent() + idx * 8);
        s32 idx_a = nm::view::PairWordView(pair).second();
        s32 idx_b = *P<s32>(pair);
        if (arg10 == 0x40) {
            *P<s8>((u32)(dst_table + idx_a * 0x14 + 0x12)) = 2;
        }
        if (arg10 == 0x20) {
            *P<s8>((u32)(dst_table + idx_b * 0x14 + 0x12)) = 2;
        }
    };

    // Segment at or past the end of the first table: use the first table directly.
    if (!(arg1 < arg0)) {
        u32 rec = (u32)(arg5 + seg * 0x10);
        s32 cur = *P<s32>(rec);
        if (cur != nm::view::EffectSegmentLinkView(rec).next()) {
            mark_pair_entry(rec, cur, arg3);
        }
        if (arg10 == 0x40) {
            u32 cnt_addr = (u32)(arg5 + seg * 0x10);
            s32 next = *P<s32>(cnt_addr) + 1;
            *P<s32>(cnt_addr) = next;
        }
        return;
    }

    s32 seg_lt_arg1 = (seg < arg1) ? 1 : 0;
    if (*P<s32>((u32)(node + 0xC)) == -1) {
        return;
    }

    // Otherwise choose the first table (segment below arg1) or the second, offset by arg1.
    if (seg_lt_arg1 != 0) {
        u32 rec = (u32)(arg5 + seg * 0x10);
        s32 cur = *P<s32>(rec);
        if (cur < nm::view::EffectSegmentLinkView(rec).next()) {
            mark_pair_entry(rec, cur, arg3);
        }
        if (arg10 == 0x40) {
            u32 cnt_addr = (u32)(arg5 + seg * 0x10);
            s32 next = *P<s32>(cnt_addr) + 1;
            *P<s32>(cnt_addr) = next;
        }
    } else {
        s32 rel = seg - arg1;
        u32 rec = (u32)(arg6 + rel * 0x10);
        s32 cur = nm::view::EffectSegmentLinkView(rec).prev();
        if (cur < nm::view::EffectSegmentLinkView(rec).next()) {
            mark_pair_entry(rec, cur, arg4);
        }
        if (arg10 == 0x40) {
            u32 cnt_addr = (u32)(arg6 + rel * 0x10 + 4);
            s32 next = *P<s32>(cnt_addr) + 1;
            *P<s32>(cnt_addr) = next;
        }
    }
}

// func_800EEFE0 (run_story_node)
// Runs one step of the Story Mode page state machine (text box, starting a node's scene, retry
// handling, advancing the story or leaving to the save sequence). Returns the page to show.
s32 gcf_run_story_node(s32 arg0) {
    s32 story_rows = nm::story_page_rows();
    u16 phase = nm::story_phase();
    s32 result = 0x17;
    s32 not_same_rows = -(arg0 != story_rows);

    // Dispatch on the story phase.
    if ((u32)phase < 0xBu) {
        switch (phase) {
        case 3:
        case 4:
        case 5:
        case 7:
        case 9:
            break;
        case 0:
            if (not_same_rows == 0) {
                native::ssd_set_story_phase(2);
                s32 rows2 = nm::story_page_rows();
                *P<u16>((u32)(rows2 + 0xD2)) = (u16)(*P<u16>((u32)(rows2 + 0xD2)) | 1u);
            } else {
                nm::text_box_state() = 1;
                native::ssd_set_story_phase(1);
            }
            break;
        case 1: {
            s16 tb = nm::text_box_state();
            if (tb == 0) {
                result = 0x16;
            } else {
                native::ssd_set_story_phase(0);
            }
            break;
        }
        case 2:
            if (not_same_rows == 0) {
                s32 node = nm::story_node_now();
                nm::story_phase() = 3u;
                nm::story_retries_used() = 0u;
                u16 scene = *P<u16>((u32)(node + 2));
                nm::story_scene() = scene;
                if (nm::state::story_rt().active && scene != 0u) {
                    const s32 venue_nibble = (s32)*P<u8>((u32)(node + 0xA)) & 0xF;
                    nm::venue() = static_cast<u8>(venue_nibble);
                    native::story_try_arm_node_show_opening(static_cast<uint16_t>(nm::story_node()), /*for_scene=*/true);
                }
                native::gea_fill_cast_names((s32)scene);
            } else {
                native::aud_play_menu_sound(0x413);
                native::tfs_save_story_progress();
                s32 rows3 = nm::story_page_rows();
                *P<u16>((u32)(rows3 + 0xD2)) = (u16)(*P<u16>((u32)(rows3 + 0xD2)) | 1u);
                nm::story_page_cursor() = 0;
            }
            break;
        case 6:
            if (nm::text_box_state() == 0) {
                u8 retries = nm::story_retries_used();
                nm::story_phase() = 4u;
                nm::story_retries_used() = (u8)(retries + 1u);
                result = native::lkd_advance_story();
            } else {
                nm::front_end_sequence() = 0x2A;
                nm::save_request() = 0;
            }
            break;
        case 10:
            nm::front_end_sequence() = 0x2A;
            nm::save_request() = 0;
            break;
        case 8: {
            u16 scene = nm::story_scene();
            if (scene == 0u) {
                nm::story_phase() = 9u;
                result = native::lkd_advance_story();
            } else {
                native::gea_fill_cast_names((s32)scene);
            }
            break;
        }
        default:
            break;
        }
    }
    return static_cast<s32>(result);
}

// func_801343D4 (button_layout_page_run)
// Runs the button layout page for all four controllers: each connected pad moves its own cursor,
// resets its layout, or assigns the pressed button to the highlighted action; when every pad is done
// the layouts are saved (or the change is cancelled) and the page closes.
s32 gcf_button_layout_page_run(void) {
    s32 result = nm::menu_screen();
    u32 row_base = static_cast<u32>(nm::button_layout_screen_rows());
    s32 ready_left = 4;
    s32 cancel_count = 0;
    u32 entry_addr = nm::addr::front_end_pad_repeats;
    u32 record_addr = row_base + 0x62u;
    s32 offset = 0;

    // One pass per controller; absent controllers count as ready.
    for (s32 i = 0; i < 4; ++i) {
        if (i >= nm::connected_controllers()) {
            *P<u16>(record_addr) = 1u;
            ready_left -= 1;
        } else {
            u32 entry = *P<u16>(entry_addr);
            u32 sel = *P<u16>(record_addr);
            s32 sound = -1;
            if ((entry & 0xC00u) != 0u) {
                s32 next_sel = ((entry & 0x400u) == 0u) ? ((s32)sel - 1) : ((s32)sel + 1);
                if (next_sel < 0) {
                    next_sel = 9;
                }
                sel = (u32)(next_sel & -(next_sel < 0xA));
            } else {
                u16 pressed = *P<u16>(nm::addr::controller_pressed + (u32)offset);
                bool toggle_done = ((pressed & 0x1000u) != 0u) || ((s32)sel <= 0 && (pressed & 0x4000u) != 0u);
                if (toggle_done) {
                    if (sel != 1u) {
                        sel = 1u;
                    } else {
                        ready_left -= 2;
                    }
                } else if (sel == 0u) {
                    if ((pressed & 0x8000u) != 0u) {
                        native::ctrl_reset_button_layout(i);
                        sound = 0x403;
                    }
                } else if (sel != 1u) {
                    s32 btn = native::ctrl_pressed_layout_button((s32)(nm::addr::controller_records + (u32)offset));
                    if (btn >= 0) {
                        native::ctrl_assign_button_in_layout(i, (s32)sel - 2, btn);
                        sound = 0x405;
                    }
                } else {
                    u16 pressed2 = *P<u16>(nm::addr::controller_pressed + (u32)offset);
                    ready_left -= 1;
                    if ((pressed2 & 0xD000u) != 0u) {
                        ready_left -= 1;
                        cancel_count += ((pressed2 & 0x4000u) != 0u) ? 1 : 0;
                    }
                }
            }
            if (*P<u16>(record_addr) != sel) {
                *P<u16>(record_addr) = (u16)sel;
                sound = 0x401;
            }
            native::ctrl_build_button_layout_rows(i);
            if (sound >= 0) {
                native::aud_play_menu_sound(sound);
            }
        }
        offset += 0xC;
        entry_addr += 2u;
        record_addr += 0x88u;
    }

    // Everyone has finished: save unless somebody cancelled.
    if (ready_left < 0) {
        if (cancel_count == 0) {
            native::aud_play_menu_sound(0x413);
            native::ama_store_options_in_save();
        } else {
            native::aud_play_menu_sound(0x403);
        }
        result = 0x200;
    }
    return result;
}

// func_80031900 (al_load_param)
// Audio load filter parameter handler: parameter 5 attaches a wave table (choosing the ADPCM or raw
// pull routine and loading its loop points and state), parameter 4 resets playback to the start of the
// current table.
void gcf_al_load_param(s32 filter, s32 param_id, P<s32> param) {
    // Parameter 4: rewind.
    if (param_id == 4) {
        P<s32> tbl = *P<P<s32>>((u32)(filter + 0x28));
        *P<s32>((u32)(filter + 0x3C)) = 0;
        *P<s32>((u32)(filter + 0x40)) = 1;
        *P<s32>((u32)(filter + 0x38)) = 0;
        if (tbl != P<s32>(0)) {
            s32 base = *P<s32>(tbl.a);
            P<s32> tbl2 = *P<P<s32>>((u32)(filter + 0x28));
            *P<s32>((u32)(filter + 0x44)) = base;
            u32 type = nm::view::ALWaveTableView(tbl2.a).type();
            if (type == 0u || type == 1u) {
                s32 loop = nm::view::ALWaveTableView(tbl2.a).loop_s32();
                if (loop != 0) {
                    s32 cnt = *P<s32>((u32)(loop + 8));
                    *P<s32>((u32)(filter + 0x24)) = cnt;
                }
            }
        }
        return;
    }

    if (param_id != 5) {
        return;
    }

    // Parameter 5: bind the wave table and set up decoding for its type.
    *P<P<s32>>((u32)(filter + 0x28)) = param;
    s32 mem_in = *param;
    P<s32> tbl = *P<P<s32>>((u32)(filter + 0x28));
    *P<s32>((u32)(filter + 0x38)) = 0;
    *P<s32>((u32)(filter + 0x44)) = mem_in;
    u8 type = nm::view::ALWaveTableView(tbl.a).type();

    if (type == 0u) {
        P<s32> tbl5 = *P<P<s32>>((u32)(filter + 0x28));
        *P<s32>((u32)(filter + 4)) = (s32)nm::addr::fn_al_load_pull;
        s32 len = nm::view::ALWaveTableView(tbl5.a).len();
        nm::view::ALWaveTableView(tbl5.a).len() = (len / 9) * 9;

        P<s32> tbl6 = *P<P<s32>>((u32)(filter + 0x28));
        u32 book = nm::view::ALWaveTableView(tbl6.a).book_u32();
        s32 w4 = nm::view::ALADPCMloopView(book).end();
        s32 w0 = *P<s32>(book);
        P<s32> tbl7 = *P<P<s32>>((u32)(filter + 0x28));
        *P<s32>((u32)(filter + 0x2C)) = w0 * (w4 * 2) * 8;

        s32 loop = nm::view::ALWaveTableView(tbl7.a).loop_s32();
        if (loop != 0) {
            *P<s32>((u32)(filter + 0x1C)) = *P<s32>((u32)loop);
            P<s32> tbl8 = *P<P<s32>>((u32)(filter + 0x28));
            *P<s32>((u32)(filter + 0x20)) = *P<s32>((u32)(nm::view::ALWaveTableView(tbl8.a).loop_s32() + 4));
            P<s32> tbl9 = *P<P<s32>>((u32)(filter + 0x28));
            P<s32> tbl10 = *P<P<s32>>((u32)(filter + 0x28));
            s32 cnt = *P<s32>((u32)(nm::view::ALWaveTableView(tbl9.a).loop_s32() + 8));
            *P<s32>((u32)(filter + 0x24)) = cnt;
            native::gta_al_copy(P<u8>(nm::view::ALWaveTableView(tbl10.a).loop_s32() + 0xC), P<u8>(*P<s32>((u32)(filter + 0x18))), 0x20);
            return;
        }
    } else if (type == 1u) {
        P<s32> tbl2 = *P<P<s32>>((u32)(filter + 0x28));
        *P<s32>((u32)(filter + 4)) = (s32)nm::addr::fn_al_load_pull_raw;
        s32 loop = nm::view::ALWaveTableView(tbl2.a).loop_s32();
        if (loop != 0) {
            *P<s32>((u32)(filter + 0x1C)) = *P<s32>((u32)loop);
            P<s32> tbl3 = *P<P<s32>>((u32)(filter + 0x28));
            *P<s32>((u32)(filter + 0x20)) = *P<s32>((u32)(nm::view::ALWaveTableView(tbl3.a).loop_s32() + 4));
            P<s32> tbl4 = *P<P<s32>>((u32)(filter + 0x28));
            s32 loop4 = nm::view::ALWaveTableView(tbl4.a).loop_s32();
            s32 cnt = *P<s32>((u32)(loop4 + 8));
            *P<s32>((u32)(filter + 0x24)) = cnt;
            return;
        }
    } else {
        return;
    }

    *P<s32>((u32)(filter + 0x24)) = 0;
    *P<s32>((u32)(filter + 0x20)) = 0;
    *P<s32>((u32)(filter + 0x1C)) = 0;
}

// func_800EF4E0 (wrestler_state_197_drop_from_cage_top)
// Wrestler state 197 (dropping from the top of the cage): plays the let-go animation, flags the target
// and starts the fall on its last frame, moves down until near the floor, then lands and changes
// state.
void gcf_wrestler_state_197_drop_from_cage_top(P<void> step) {
    u32 wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(wrestler).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    // Starts an animation and moves on to the next phase.
    auto start_and_advance = [&](u32 w, s32 file, s32 kind) {
        native::ama_start_animation((s32)w, (u32)file, kind);
        u32 rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(rec).phase() + 1;
        nm::view::WrestlerView(rec).phase() = next_phase;
    };

    if (phase == 0) {
        start_and_advance(wrestler, 0x320B, 9);
    } else if (phase == 1) {
        s16 frames = nm::view::WrestlerView(wrestler).anim_frames_left();
        if (frames == 1) {
            native::aud_play_menu_sound(1);
            u32 target = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            nm::view::WrestlerView(target).match_flags() = (u16)(nm::view::WrestlerView(target).match_flags() | 0x1000u);
            u32 target2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            nm::view::WrestlerView(target2).link_slot() = nm::view::StepContextView(step).slot();
            u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 zone = nm::view::WrestlerView(w3).zone_index();
            nm::view::WrestlerView(w3).facing() = *P<s32>(nm::addr::side_angles_2 + (u32)(zone * 4));
            nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).slide_x() = 0.0f;
            nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).dive_height_step() = -2.61f;
            u32 w6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(w6).slide_z() = 0.0f;            start_and_advance(static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x320F, 9);
        }
    // Phase 2: start the animation.
    } else if (phase == 2) {
        s16 frames = nm::view::WrestlerView(wrestler).anim_frames_left();
        if (frames == 1) {
            native::wh_restart_animation((s32)wrestler, 0x320F, 8);
        } else {
            native::qcs_move_wrestler_by((s32)wrestler, (s32)(wrestler + 0x288u));
            u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            f32 y = nm::view::WrestlerView(w).y();
            if ((f64)y < nm::f64_218()) {
                start_and_advance(w, 0x3206, 0xE);
            }
        }
    // Phase 3: may change state.
    } else if (phase == 3) {
        s16 frames = nm::view::WrestlerView(wrestler).anim_frames_left();
        if (frames <= 0) {
            native::wrs_finish_animation_file((s32)wrestler);
            nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).area_bits() = 4;
            u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(w2).y() = 0.0f;            native::wh_change_state((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x30);
        }
    } else if (phase_lt_2 == 0) {
    }
}

// func_8014434C (parameters_page_run)
// Runs the parameters page for one frame: option rows step their choice, the points row moves points
// in and out of the selected parameter while any remain, and the bottom rows move the cursor. Returns
// the page id when something changed, else -1.
s32 gcf_parameters_page_run(void) {
    s32 cursor = nm::parameters_screen_cursor();
    u32 rows = static_cast<u32>(nm::parameters_page_rows());
    s32 result = -1;
    u32 row = rows + (u32)(cursor * 0x88);

    if (cursor == 0x15) {
        if (nm::view::MenuRowView(row).kind_data() != 0u && (nm::view::MenuRowView(rows)[23u].flags() & 0xFu) == 0u) {
            u16 rep = nm::pad_repeat();
            if ((rep & 0xC00u) != 0u) {
                nm::view::MenuRowView(rows)[23u].choice() = ((rep & 0x400u) != 0u) ? 0 : 4;
                cursor = 0x17;
                nm::menu_sound() = 0x401;
                result = 0x23;
            }
        }
    } else if (cursor < 0x16) {
        if (cursor < 0x12) {
            if (nm::view::MenuRowView(row).kind_data() != 0u && native::brc_step_option_row_choice((s32)row) != 0) {
                result = 0x23;
            }
        }
    } else if (cursor == 0x17) {
        s32 choice = nm::view::MenuRowView(row).choice();
        if (nm::view::MenuRowView(row).kind_data() < 2u) {
            s32 pts = native::wrs_parameter_points_left();
            bool sound_set = false;
            if ((nm::pad_repeat() & 0x200u) != 0u) {
                u32 slot = nm::addr::choice_list_kept_choice + (u32)(choice * 2);
                u16 val = *P<u16>(slot);
                if (val >= 2u) {
                    *P<u16>(slot) = (u16)(val - 1u);
                    nm::menu_sound() = 0x404;
                    sound_set = true;
                }
            }
            if (!sound_set && (nm::pad_repeat() & 0x100u) != 0u) {
                u32 slot = nm::addr::choice_list_kept_choice + (u32)(choice * 2);
                u16 val = *P<u16>(slot);
                if ((val < 5u) && (pts > 0)) {
                    *P<u16>(slot) = (u16)(val + 1u);
                    nm::menu_sound() = 0x404;
                    sound_set = true;
                }
            }
            if (!sound_set) {
                u16 rep = nm::pad_repeat();
                if ((rep & 0x800u) != 0u) {
                    choice -= 1;
                    nm::menu_sound() = 0x401;
                } else if ((rep & 0x400u) != 0u) {
                    choice += 1;
                    nm::menu_sound() = 0x401;
                }
            }
            nm::parameters_page_points_left() = (s16)native::wrs_parameter_points_left();
        } else {
            u16 rep = nm::pad_repeat();
            if ((rep & 0x800u) != 0u) {
                choice = (choice == 4) ? 2 : (choice - 1);
                nm::menu_sound() = 0x401;
            } else if ((rep & 0x400u) != 0u) {
                choice = (choice == 2) ? 4 : (choice + 1);
                nm::menu_sound() = 0x401;
            }
        }
        if ((u32)choice < 5u) {
            nm::view::MenuRowView(row).choice() = (s8)choice;
        } else {
            cursor = 0x15;
            result = 0x23;
            nm::view::MenuRowView(row).choice() = -1;
        }
    } else {
        if (nm::view::MenuRowView(row).kind_data() != 0u && native::brc_step_option_row_choice((s32)row) != 0) {
            result = 0x23;
        }
    }

    if (cursor != nm::parameters_screen_cursor()) {
        nm::parameters_screen_cursor() = (s16)cursor;
        result = 0x23;
    }
    return result;
}

// func_8003AF00 (pfs_init_pak)
// Controller pak: initialises a pak on a channel - checks status and the RAM area, reads and verifies
// (or repairs) the ID block, fills in the file-system layout fields and runs the file-system checker.
// Returns a pak error code.
s32 gcf_pfs_init_pak(s32 queue, P<void> pfs, s32 channel) {
    u8 id_buf[0x20]{};

    native::core_si_get_access();
    s32 st = native::rom_pfs_get_status((u32)queue, channel);
    native::sh_si_release_access();
    if (st != 0) {
        return st;
    }

    nm::view::OSPfsView(pfs).queue() = P<void>(queue);
    nm::view::OSPfsView(pfs).channel() = channel;
    *P<s32>(pfs.a) = 0;

    if (s32 err = native::hfs_pfs_check_ram_area((s32)pfs.a); err != 0) {
        return err;
    }
    if (s32 err = native::qcs_pfs_select_bank(P<void>((s32)pfs.a), 0); err != 0) {
        return err;
    }
    if (s32 err = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 1, id_buf); err != 0) {
        return err;
    }

    u16 expected1 = 0u;
    u16 expected2 = 0u;
    for (u32 off = 0u; off < 0x1Cu; off += 2u) {
        const u16 w = static_cast<u16>((static_cast<u32>(id_buf[off]) << 8) | static_cast<u32>(id_buf[off + 1u]));
        expected1 = static_cast<u16>(expected1 + w);
        expected2 = static_cast<u16>(expected2 + static_cast<u16>(~w));
    }
    const u16 stored1 = static_cast<u16>((static_cast<u32>(id_buf[0x1Cu]) << 8) | static_cast<u32>(id_buf[0x1Du]));
    const u16 stored2 = static_cast<u16>((static_cast<u32>(id_buf[0x1Eu]) << 8) | static_cast<u32>(id_buf[0x1Fu]));
    const bool csum_mismatch = (stored1 != expected1) || (stored2 != expected2);

    const u32 pfs_id_addr = pfs.a + 0xCu;
    const u32 pfs_label_addr = pfs.a + 0x2Cu;
    u8 saved_id[0x20];
    bool saved_id_valid = false;
    auto save_pfs_id = [&]() {
        if (!saved_id_valid) {
            for (u32 i = 0; i < 0x20u; ++i) saved_id[i] = *P<u8>(pfs_id_addr + i);
            saved_id_valid = true;
        }
    };
    auto restore_pfs_id = [&]() {
        if (saved_id_valid) {
            for (u32 i = 0; i < 0x20u; ++i) *P<u8>(pfs_id_addr + i) = saved_id[i];
        }
    };

    if (csum_mismatch) {
        save_pfs_id();
        for (u32 i = 0; i < 0x20u; ++i) *P<u8>(pfs_id_addr + i) = id_buf[i];
        s32 chk = native::gam_pfs_check_pack_id(P<void>((s32)pfs.a), (s32)pfs_id_addr);
        if (chk != 0) {
            restore_pfs_id();
            *P<s32>(pfs.a) = *P<s32>(pfs.a) | 4;
            return chk;
        }
        for (u32 i = 0; i < 0x20u; ++i) id_buf[i] = *P<u8>(pfs_id_addr + i);
    }

    const s32 valid_bit = static_cast<s32>(((static_cast<u32>(id_buf[0x18u]) << 8) | static_cast<u32>(id_buf[0x19u])) & 1u);
    if (valid_bit == 0) {
        save_pfs_id();
        u8 saved_label[0x20];
        for (u32 i = 0; i < 0x20u; ++i) {
            saved_label[i] = *P<u8>(pfs_label_addr + i);
            *P<u8>(pfs_id_addr + i) = id_buf[i];
        }
        s32 rep = native::gwm_pfs_repair_pack_id(P<void>((s32)pfs.a), (s32)pfs_id_addr, (s32)pfs_label_addr);
        if (rep == 0) {
            for (u32 i = 0; i < 0x20u; ++i) id_buf[i] = *P<u8>(pfs_label_addr + i);
        }
        for (u32 i = 0; i < 0x20u; ++i) *P<u8>(pfs_label_addr + i) = saved_label[i];
        if (rep != 0) {
            restore_pfs_id();
            if (rep == 0xA) {
                *P<s32>(pfs.a) = *P<s32>(pfs.a) | 4;
            }
            return rep;
        }
        const s32 valid2 = static_cast<s32>(((static_cast<u32>(id_buf[0x18u]) << 8) | static_cast<u32>(id_buf[0x19u])) & 1u);
        if (valid2 == 0) {
            restore_pfs_id();
            return 0xB;
        }
    }

    for (u32 i = 0; i < 0x20u; ++i) {
        *P<u8>(pfs_id_addr + i) = id_buf[i];
    }
    s32 q2 = static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a);
    s32 ch2 = nm::view::OSPfsView(pfs).channel();
    nm::view::OSPfsView(pfs).version() = (s32)nm::view::OSPackIdView(pfs_id_addr).version();
    u8 banks = nm::view::OSPackIdView(pfs_id_addr).banks();
    nm::view::OSPfsView(pfs).dir_size() = 0x10;
    nm::view::OSPfsView(pfs).inode_table() = 8;
    nm::view::OSPfsView(pfs).banks() = banks;
    u8 b1 = nm::view::OSPfsView(pfs).banks();
    nm::view::OSPfsView(pfs).inode_start_page() = (s32)((s32)banks * 2 + 3);
    u8 b2 = nm::view::OSPfsView(pfs).banks();
    s32 minode = ((s32)b1 + 1) * 8;
    nm::view::OSPfsView(pfs).minode_table() = minode;
    s32 dir_tbl = minode + (s32)b2 * 8;
    nm::view::OSPfsView(pfs).dir_table() = dir_tbl;
    s32 st2 = native::gcf_cont_ram_read(q2, ch2, 7, (s32)pfs_label_addr);
    if (st2 == 0) {
        s32 chk_err = native::gce_pfs_checker((s32)pfs.a);
        *P<s32>(pfs.a) = *P<s32>(pfs.a) | 1;
        return chk_err;
    }
    return st2;
}

// func_800FA920 (ai_pick_attack_at_rising_target)
// CPU opponent: picks an attack for a target in the ring from the slot's fourth move list - half the
// time a random usable entry, otherwise a random one of the rest - and tries the matching plan (corner
// attack on a downed target, turnbuckle dive, or plan 0x59). Returns 1 if a plan was set.
s32 gcf_ai_pick_attack_at_rising_target(s32 slot) {
    s32 usable_moves[16]{};
    s32 rest_moves[16]{};

    u32 target = nm::ref<u32>(nm::addr::ai_target_now);
    u16 area_bits = nm::view::WrestlerView(target).area_bits();
    s32 slot_off = slot * 0xC;
    s32 total = *P<s16>(nm::addr::ai_move_list_d_count + (u32)slot_off);
    s32 outside = area_bits & 4;
    if (outside != 0 || total == 0) {
        return 0;
    }

    s32 usable_cnt = native::ai_split_move_list_native(total, usable_moves, rest_moves, P<void>(nm::addr::ai_move_list_d + (u32)slot_off));
    s32 rest_cnt = total - usable_cnt;

    auto try_move_code = [&](s32 code, bool& matched) -> s32 {
        matched = true;
        if (code == 0x111) {
            return native::ai_try_corner_plan_on_down_target();
        }
        if (code == 0x100) {
            return native::sls_ai_try_turnbuckle_dive_plan();
        }
        if (code == 0x116) {
            return native::ama_ai_try_plan_89();
        }
        matched = false;
        return 0;
    };

    if (usable_cnt != 0 && native::core_chance_in_1000(0x1F4) != 0) {
        s32 rnd = native::math_random_0_to_999();
        s32 code = usable_moves[LIFT_REM(rnd, usable_cnt)];
        bool matched = false;
        s32 ok = try_move_code(code, matched);
        if (matched && ok != 0) {
            return 1;
        }
    }

    if (rest_cnt > 0) {
        s32 rnd2 = native::math_random_0_to_999();
        s32 code = rest_moves[LIFT_REM(rnd2, rest_cnt)];
        if (code == 0x111) {
            return native::ai_try_corner_plan_on_down_target() != 0 ? 1 : 0;
        } else if (code == 0x100) {
            return native::sls_ai_try_turnbuckle_dive_plan() != 0 ? 1 : 0;
        } else if (code == 0x116) {
            return native::ama_ai_try_plan_89() != 0 ? 1 : 0;
        }
    }
    return 0;
}

// func_8013B704 (wrestler_state_119_springboard_attack)
// Wrestler state 119 (springboard attack): sets the move and animation, then each frame checks for
// contact with the target while the dive flight runs, finishing the dive when the animation ends.
void gcf_wrestler_state_119_springboard_attack(P<void> step, s32 radius) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(w).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    // Phase 0: set the move; start the animation.
    if (phase == 0) {
        nm::view::WrestlerView(w).dive_flags() = 0;
        u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 slot = nm::view::StepContextView(step).slot();
        s32 move_idx = nm::view::WrestlerView(w2).move_index();
        native::gameplay_wrestler_set_move((s32)w2, slot, move_idx);
        s32 file = native::movex_anim((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0);
        native::ama_start_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), file, 3);
        u32 w4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(w4).phase() + 1;
        nm::view::WrestlerView(w4).phase() = next_phase;
        return;
    }

    if (phase != 1 && phase != 2) {
        return;
    }

    // Phase 1: check for dive contact.
    if (phase == 1) {
        if (native::gcf_check_dive_contact((s32)w, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), radius) != 0) {
            u32 w5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 hit = nm::view::WrestlerView(w5).dive_flags() & 8;
            if (hit != 0) {
                game::count_hit_stat_native(nm_arg<P<void>>((s32)w5), nm_arg<P<void>>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), nm_arg<u32>(0));
            }
            u32 w6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(w6).phase() = nm::view::WrestlerView(w6).phase() + 1;
        }
    }

    u32 w7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 hit2 = nm::view::WrestlerView(w7).dive_flags() & 8;
    if (hit2 == 0) {
        s32 slot2 = nm::view::StepContextView(step).slot();
        s32 mask = ~*P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot2 * 4));
        nm::scene_word() = nm::scene_word() & mask;
    }
    native::glc_check_dive_reach_contact(P<void>((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
    native::maf_step_dive_flight((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 1);
    u32 w9 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s16 frames = nm::view::WrestlerView(w9).anim_frames_left();
    if (frames <= 0) {
        native::wrs_finish_animation_file((s32)w9);
        u32 w10 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 hit3 = nm::view::WrestlerView(w10).dive_flags() & 8;
        if (hit3 != 0) {
            native::wh_change_state((s32)w10, 0x30);
        } else {
            native::tfs_finish_dive((s32)w10);
        }
    }
}

// func_800E1448 (load_texture_tile)
// Appends the display-list commands that load one rectangular tile of a texture image in the given
// format.
void gcf_load_texture_tile_dl(u32& dl, s32 image, s32 format, s32 image_width, s32 left, s32 top, s32 right, s32 bottom) {
    u32 gfx = dl;
    u32 phys = (u32)(image - (s32)0x80000000u);

    if (format != 1 && format != 2) {
        nm::view::GfxView(gfx)[0].w0() = (s32)((((image_width >> 1) - 1) & 0xFFF) | 0xFD680000u);
        nm::view::GfxView(gfx)[0].w1() = (s32)phys;
        s32 line = ((((right - left + 1) >> 1) + 7) >> 3 & 0x1FF) << 9;
        nm::view::GfxView(gfx)[1].w0() = (s32)((u32)line | 0xF5680000u);
        nm::view::GfxView(gfx)[1].w1() = 0x07080200;
        nm::view::GfxView(gfx)[2].w0() = (s32)0xE6000000u;
        nm::view::GfxView(gfx)[2].w1() = 0;
        s32 top4 = (top * 4) & 0xFFF;
        nm::view::GfxView(gfx)[3].w0() = (s32)((((u32)(left * 2) & 0xFFFu) << 12) | (u32)top4 | 0xF4000000u);
        s32 bot4 = (bottom * 4) & 0xFFF;
        nm::view::GfxView(gfx)[3].w1() = (s32)((((u32)(right * 2) & 0xFFFu) << 12) | (u32)bot4 | 0x07000000u);
        nm::view::GfxView(gfx)[4].w0() = (s32)0xE7000000u;
        nm::view::GfxView(gfx)[4].w1() = 0;
        nm::view::GfxView(gfx)[5].w0() = (s32)((u32)line | 0xF5600000u);
        nm::view::GfxView(gfx)[5].w1() = 0x00080200;
        nm::view::GfxView(gfx)[6].w0() = (s32)((((u32)(left * 4) & 0xFFFu) << 12) | (u32)top4 | 0xF2000000u);
        nm::view::GfxView(gfx)[6].w1() = (s32)((((u32)(right * 4) & 0xFFFu) << 12) | (u32)bot4);
    } else {
        u32 line;
        u32 tile_op;
        if (format == 2) {
            nm::view::GfxView(gfx)[0].w0() = (s32)(((image_width - 1) & 0xFFF) | 0xFD100000u);
            nm::view::GfxView(gfx)[0].w1() = (s32)phys;
            line = (u32)(((((right - left) * 2 + 9) >> 3) & 0x1FF) << 9);
            tile_op = 0xF5100000u;
        } else {
            nm::view::GfxView(gfx)[0].w0() = (s32)(((image_width - 1) & 0xFFF) | 0xFD680000u);
            nm::view::GfxView(gfx)[0].w1() = (s32)phys;
            line = (u32)(((((right - left) + 8) >> 3) & 0x1FF) << 9);
            tile_op = 0xF5680000u;
        }
        s32 set_tile_w0 = (s32)(line | tile_op);
        nm::view::GfxView(gfx)[1].w0() = set_tile_w0;
        nm::view::GfxView(gfx)[1].w1() = 0x07080200;
        nm::view::GfxView(gfx)[2].w0() = (s32)0xE6000000u;
        nm::view::GfxView(gfx)[2].w1() = 0;
        u32 left4 = ((u32)(left * 4) & 0xFFFu) << 12;
        u32 top4 = (u32)(top * 4) & 0xFFFu;
        u32 right4 = ((u32)(right * 4) & 0xFFFu) << 12;
        u32 bot4 = (u32)(bottom * 4) & 0xFFFu;
        nm::view::GfxView(gfx)[3].w0() = (s32)(left4 | top4 | 0xF4000000u);
        nm::view::GfxView(gfx)[3].w1() = (s32)(right4 | bot4 | 0x07000000u);
        nm::view::GfxView(gfx)[4].w0() = (s32)0xE7000000u;
        nm::view::GfxView(gfx)[4].w1() = 0;
        nm::view::GfxView(gfx)[5].w0() = set_tile_w0;
        nm::view::GfxView(gfx)[5].w1() = 0x00080200;
        nm::view::GfxView(gfx)[6].w0() = (s32)(left4 | top4 | 0xF2000000u);
        nm::view::GfxView(gfx)[6].w1() = (s32)(right4 | bot4);
    }

    dl = gfx + 0x38u;
}

void gcf_load_texture_tile(P<P<s32>> display_list, s32 image, s32 format, s32 image_width, s32 left, s32 top, s32 right, s32 bottom) {
    u32 dl = *P<u32>(display_list.a);
    gcf_load_texture_tile_dl(dl, image, format, image_width, left, top, right, bottom);
    *P<u32>(display_list.a) = dl;
}

// func_800F2968 (ai_choose_running_attack_plan)
// CPU opponent: chooses between plan 0xA and the run-attack plan 3. Off the mat, while holding
// something or without running moves it is always 0xA; otherwise a chance based on which running
// specials are available (or on difficulty) decides.
void gcf_ai_choose_running_attack_plan(s32 flags) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 in_ring_or_ramp = nm::view::AiRecordView(ai).place_bits() & 0x101;
    bool can_check = false;
    if (in_ring_or_ramp != 0) {
        u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 held = nm::view::WrestlerView(w).held_flags() & 1;
            if (held == 0) {
            u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
            s32 move_bits = nm::view::MatchInfoView(mi).move_bits() & 0x01800000;
                    can_check = (move_bits != 0);
        }
    }

    if (!can_check) {
        native::ai_set_plan(0xA);
        return;
    }

    s32 found = 0;
    s32 move_list = nm::view::AiRecordView(ai).move_list();
    for (s32 i = 0; i < 4; ++i) {
        s16 idx = *P<s16>(nm::addr::ai_running_attack_a_moves + (u32)(i * 2));
        if ((*P<s32>((u32)(move_list + idx * 0x24 + 0x20)) & 0x8000) != 0) {
            found = 1;
            break;
        }
    }

    u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 move_list2 = nm::view::AiRecordView(ai2).move_list();
    for (s32 j = 0; j < 2; ++j) {
        s16 idx = *P<s16>(nm::addr::ai_running_attack_b_moves + (u32)(j * 2));
        if ((*P<s32>((u32)(move_list2 + idx * 0x24 + 0x20)) & 0x8000) != 0) {
            found += 2;
            break;
        }
    }

    s32 chance = 0;
    switch (found) {
    case 0: {
        s32 diff_off = (s32)nm::ai_difficulty() * 2;
        chance = *P<s16>(nm::addr::ai_running_attack_chances + (u32)diff_off);
        break;
    }
    case 1:
        chance = 0x320;
        break;
    case 2:
        chance = 0xC8;
        break;
    default:
        chance = 0x1F4;
        break;
    }

    s32 flag_bit1 = flags & 2;
    if (native::core_chance_in_1000(chance) != 0) {
        if (flag_bit1 != 0) {
            native::ai_set_plan_2(0xA);
        } else {
            native::ai_set_plan(0xA);
        }
    } else {
        native::ai_set_plan(3);
    }
}

// Host-buffer mirror of glc_move_list_entry (big-endian guest layout, 0x4C+ bytes).
static void gcf_move_list_entry_host(u8 out[0x50], s32 n, P<s16> files) {
    s32 remaining = n;
    for (s32 i = 0; i < 5; ++i) {
        s16 file_idx = *P<s16>(files + (i * 2));
        if (file_idx < 0) {
            continue;
        }
        u32 base = (u32)native::qcs_load_page_text_file((s32)(s16)(file_idx + 0x4B79));
        s32 count = nm::view::DataTableHeaderView(base).count_byte();
        if (remaining >= count) {
            remaining -= count;
            continue;
        }
        u32 p = base + 9u;
        for (s32 skip = 0; skip < remaining; ++skip) {
            u32 s = p + 0xBu;
            while (*P<u8>(s) != 0u) {
                s += 1u;
            }
            p = s + 1u;
        }

        out[0] = nm::view::PackedMoveBytesView(p).b0();
        out[1] = 0u;
        out[2] = nm::view::PackedMoveBytesView(p).b1();
        out[3] = nm::view::PackedMoveBytesView(p).b2();
        out[4] = nm::view::PackedMoveBytesView(p).b3();
        out[5] = nm::view::PackedMoveBytesView(p).b4();
        out[6] = nm::view::PackedMoveBytesView(p).b5();
        out[7] = nm::view::PackedMoveBytesView(p).b6();
        out[8] = nm::view::PackedMoveBytesView(p).b7();
        out[9] = nm::view::PackedMoveBytesView(p).b8();
        const u8 b9 = nm::view::PackedMoveBytesView(p).b9();
        const u8 b10 = nm::view::PackedMoveBytesView(p).b10();
        const s16 word_a = static_cast<s16>((static_cast<u32>(b9) << 8) | static_cast<u32>(b10));
        if (word_a == -1) {
            out[0xA] = 0u;
            out[0xB] = 0u;
        } else {
            out[0xA] = b9;
            out[0xB] = b10;
        }

        u32 name_ptr = p + 0xBu;
        s32 len = native::str_length((s32)name_ptr);
        for (s32 k = 0; k <= len && (0xC + k) < 0x50; ++k) {
            out[0xC + k] = *P<u8>(name_ptr + (u32)k);
        }
        return;
    }
}

// func_80128074 (move_choice_page_run)
// Runs the move choice list page: scroll-list input, refreshing the move info at once and the preview
// scene after the cursor has settled, A to store the move in the chosen slot and B to cancel, both
// returning to the previous page.
void gcf_move_choice_page_run(s32 editor) {
    u8 move_entry[0x50]{};

    native::gld_update_preview_scene(editor);
    s32 prev_cursor = native::sls_scroll_list_input(6);
    u16 rep = *P<u16>((u32)(editor + 0x16));
    s32 rep11 = rep & 0x800;
    s32 rep10 = rep & 0x400;
    if (rep11 != 0) {
        native::misc_wait_for_graphics_thread();
        native::sls_scroll_list_input(0);
    } else if (rep10 != 0) {
        native::misc_wait_for_graphics_thread();
        native::sls_scroll_list_input(1);
    } else if ((rep & 8) != 0) {
        native::sls_scroll_list_input(2);
    } else {
        s32 rep2 = rep & 4;
        if (rep2 != 0) {
            native::sls_scroll_list_input(3);
        }
    }

    if (prev_cursor != native::sls_scroll_list_input(6)) {
        s32 n = native::wh_move_choice_at(native::sls_scroll_list_input(6));
        gcf_move_list_entry_host(move_entry, n, P<s16>(nm::addr::move_slot_file_ids));
        native::htm_show_move_info_host(move_entry, 3, 0u);
        nm::move_choice_settle() = 0xA;
    }

    s32 cur_cursor = native::sls_scroll_list_input(6);
    bool decremented = false;
    if (nm::move_choice_last_cursor() != cur_cursor) {
        s32 settle = nm::move_choice_settle();
        s32 next_settle = settle - 1;
        if (settle <= 0) {
            s32 n2 = native::wh_move_choice_at(native::sls_scroll_list_input(6));
            gcf_move_list_entry_host(move_entry, n2, P<s16>(nm::addr::move_slot_file_ids));
            s32 cat = nm::move_category();
            s32 sub = nm::move_subcategory();
            s32 chosen = nm::move_slots_chosen_slot();
            s32 first_slot = native::qcs_subcategory_first_slot(cat, sub, chosen);
            native::gld_stage_move_preview_host(editor, static_cast<u32>(first_slot), move_entry);
            nm::move_choice_last_cursor() = nm_arg<s32>(native::sls_scroll_list_input(6));
        } else {
            nm::move_choice_settle() = next_settle;
            decremented = true;
        }
    }
    if (!decremented) {
        s32 settle2 = nm::move_choice_settle();
        if (settle2 > 0) {
            nm::move_choice_settle() = settle2 - 1;
        }
    }

    u16 pressed = *P<u16>((u32)(editor + 0xE));
    s32 p15 = pressed & 0x8000;
    bool leave_page = false;
    if (p15 != 0) {
        native::menu_play_sound_panned(0x402, 0x80);
        s32 cat = nm::move_category();
        s32 sub = nm::move_subcategory();
        s32 chosen = nm::move_slots_chosen_slot();
        s32 first_slot = native::qcs_subcategory_first_slot(cat, sub, chosen);
        s32 picked = native::wh_move_choice_at(native::sls_scroll_list_input(6));
        nm::view::EditorStateView((u32)(editor + first_slot * 2)).move_slot_base() = (s16)picked;
        leave_page = true;
    } else {
        s32 p14 = pressed & 0x4000;
        if (p14 != 0) {
            native::menu_play_sound_panned(0x403, 0x80);
            leave_page = true;
        }
    }
    if (leave_page) {
        u32 page = static_cast<u32>(nm::view::EditorStateView(editor).page());
        s32 back_page = nm::view::EditorPageView(page).back_page();
        nm::move_choice_last_cursor() = -1;
        nm::view::EditorStateView(editor).page() = back_page;
    }
}

// func_8013A738 (pick_turnbuckle_move)
// Picks the turnbuckle move for a climber against a target from where the target is (ring, apron,
// outside), whether he is down, and the climber's move bits and special. Returns the move code, or 0
// when nothing suits.
s32 gcf_pick_turnbuckle_move(P<void> climber, P<void> target) {
    if (nm::view::WrestlerView(target).state() == 0x82 && nm::view::WrestlerView(target).phase() < 3) {
        s32 bit = ((nm::view::WrestlerView(target).area_bits() & 0x44u) != 0u) ? 0x200000 : 0x100000;
        u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(climber).match_info()).a);
        if ((nm::view::MatchInfoView(mi).move_bits() & bit) != 0) {
            return (bit & 0x200000) != 0 ? 0x118 : 0x117;
        }
    }

    if ((nm::view::WrestlerView(target).area_bits() & 0x402u) != 0u) {
        u32 mi = static_cast<u32>(P<void>(nm::view::WrestlerView(climber).match_info()).a);
        if ((nm::view::MatchInfoView(mi).move_bits() & 0x80) != 0) {
            return 0x107;
        }
    }

    auto target_is_down = [&](u32 t) -> bool {
        u16 f80 = nm::view::WrestlerView(t).flags_80();
        if ((f80 & 0xC0u) != 0u) {
            s32 st = nm::view::WrestlerView(t).state();
            if (st >= 0x44) {
                if (st < 0x46) {
                    return true;
                }
                if (st >= 0x48 && st < 0x4C) {
                    u32 mv = ((f80 & 0x40u) != 0u)
                                 ? static_cast<u32>(P<void>(nm::view::WrestlerView(t).move_record()).a)
                                 : static_cast<u32>(P<void>(nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(nm::view::WrestlerView(t).target_slot() * 0x358)).move_record()).a);
                    if ((nm::view::WrestlerView(mv).prev_phase() & 0x800000) == 0) {
                        return true;
                    }
                }
            }
            return false;
        }
        return (f80 & 8u) != 0u;
    };

    if ((nm::view::WrestlerView(target).area_bits() & 1u) != 0u) {
        if (target_is_down(target.a)) {
            if (native::gam_special_move_available((s32)climber.a, (s32)target.a, 0x106) != 0) {
                return 0x106;
            }
            if ((nm::view::MatchInfoView(nm::view::WrestlerView(climber.a).match_info()).move_bits() & 0x40) != 0) {
                return 0x105;
            }
        } else {
            if (native::gam_special_move_available((s32)climber.a, (s32)target.a, 0x101) != 0) {
                return 0x101;
            }
            if ((nm::view::MatchInfoView(nm::view::WrestlerView(climber.a).match_info()).move_bits() & 0x20) != 0) {
                return 0x100;
            }
        }
    }

    if ((nm::view::WrestlerView(target).area_bits() & 0x44u) != 0u) {
        if (target_is_down(target.a)) {
            if ((nm::view::MatchInfoView(nm::view::WrestlerView(climber.a).match_info()).move_bits() & 0x100) != 0) {
                return 0x108;
            }
            return 0;
        }
        if ((nm::view::MatchInfoView(nm::view::WrestlerView(climber.a).match_info()).move_bits() & 0x80) != 0) {
            return 0x107;
        }
        return 0;
    }

    return 0;
}

// func_800EA574 (wrestler_state_131_double_team_lead)
// Wrestler state 131 (leading a double-team move): joins the partner, sets the move and animation,
// then each frame keeps everyone clear of walls and handles impact and the end of the animation.
void gcf_wrestler_state_131_double_team_lead(P<void> step, s32 turn) {
    s32 move_slot = 0;
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(w).flags_8a() = (u16)(nm::view::WrestlerView(w).flags_8a() | 0x2000u);

    u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(w2).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    // Phase 2: keep clear of walls; handle the end of the animation.
    if (phase == 2) {
        s32 tgt = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 third = static_cast<s32>(P<void>(nm::view::StepContextView(step).other_record_3()).a);
        native::ama_push_out_of_walls_with_partners((s32)w2, tgt, third, 0);
        native::maf_break_backstage_object_at_impact(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        native::maf_on_animation_ending((s32)step.a, 0);
        return;
    }

    if (phase != 0 && phase != 1) {
        return;
    }

    // Phase 0: set the move; start the animation.
    if (phase == 0) {
        native::gea_start_double_team_join((s32)step.a, turn);
        u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 grab = nm::view::WrestlerView(w3).grab_flags();
        s32 owner_arg;
        s32 move_arg;
        if ((grab & 8) != 0) {
            move_arg = nm::view::WrestlerView(w3).move_index() + 1;
            owner_arg = nm::view::WrestlerView(w3).move_owner();
        } else {
            if ((grab & 0x1000) != 0) {
                move_slot = 0xA3;
            }
            if ((grab & 0x2000) != 0) {
                move_slot = 0xA4;
            }
            s32 bit14 = grab & 0x4000;
            if (bit14 != 0) {
                move_slot = 0xA5;
            }
            owner_arg = nm::view::StepContextView(step).slot();
            move_arg = move_slot;
        }
        native::gameplay_wrestler_set_move((s32)w3, owner_arg, move_arg);
        u32 w4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 grab2 = nm::view::WrestlerView(w4).grab_flags();
        s32 variant = ((grab2 & 0x3000) == 0) ? (grab2 & 0x80) : (grab2 & 0x8000);
        s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), static_cast<s32>(variant != 0 ? 1 : 0));
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 2);
        game::count_hit_stat_native(nm_arg<P<void>>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), nm_arg<P<void>>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), nm_arg<u32>(0));
        u32 w7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(w7).phase() + 1;
        nm::view::WrestlerView(w7).phase() = next_phase;
    } else {
    }

    if (native::brc_step_double_team_join((s32)step.a) != 0) {
        u32 w8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(w8).phase() + 1;
        nm::view::WrestlerView(w8).phase() = next_phase;
    }
}

// func_80105934 (ai_plan_57_58_run_at_man_up_top)
// CPU plans 0x39/0x3A (57/58): head for the corner of an opponent who is up on the turnbuckle (plan
// 0x3A at a run), then hand over to plan 1 once close while he is still up there; dropped when the
// situation changes.
void gcf_ai_plan_57_58_run_at_man_up_top(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();

    // Plan step 0: set the pad input; choose the stick/buttons.
    if (plan_step == 0) {
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        s16 corner = nm::view::WrestlerView(tgt).corner();
        u16 stick = *P<u16>(nm::addr::corner_stick_bits + (u32)(corner * 2));
        u16 held;
        if (nm::view::AiRecordView(ai).plan() == 0x39) {
            nm::view::AiRecordView(ai).built_buttons() = stick;
            held = stick;
        } else {
            nm::view::AiRecordView(ai).built_buttons() = 0u;
            held = (u16)(stick | 4u);
        }
        nm::view::AiRecordView(ai).buttons_held() = held;
        u32 ai3 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 next_step = nm::view::AiRecordView(ai3).plan_step() + 1;
        nm::view::AiRecordView(ai3).plan_step() = next_step;
        return;
    }

    if (plan_step != 1) {
        return;
    }

    s32 own_sit = nm::view::AiRecordView(ai).own_situation();
    if (own_sit != 2) {
        if (own_sit >= 3) {
            native::ai_set_plan(static_cast<s32>(own_sit == 4 ? 0x77 : 0));
            return;
        }
        if (own_sit != 1 || nm::view::AiRecordView(ai).plan() == 0x3A) {
            native::ai_set_plan(0);
            return;
        }
        u16 built = nm::view::AiRecordView(ai).built_buttons();
        nm::view::AiRecordView(ai).buttons_held() = built;
    }

    u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
    if (nm::view::AiRecordView(ai2).target_situation() == 0x19) {
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        s16 corner = nm::view::WrestlerView(tgt).corner();
        f32 dist = nm::view::AiRecordView(ai2).corner_distance_at((s32)corner);
        if ((f64)dist < nm::f64_160_39()) {
            u32 own = nm::ref<u32>(nm::addr::ai_wrestler_now);
            s32 st = nm::view::WrestlerView(own).state();
            if (st == 1) {
                native::ai_set_plan(1);
            } else {
                nm::view::AiRecordView(ai2).buttons_pressed() = 0xF00;
                native::ai_set_plan(0x77);
            }
        }
    } else {
        u32 own = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 st = nm::view::WrestlerView(own).state();
        if (st != 1) {
            nm::view::AiRecordView(ai2).buttons_pressed() = 0xF00;
            native::ai_set_plan(0x77);
        } else {
            native::ai_set_plan(0);
        }
    }
}

// func_80010314 (load_model_parts)
// Loads a list of model parts (mesh plus optional shared picture and texture commands for each) and
// builds a display list block that sets the combine mode and draws every textured part. Returns the
// block.
P<void> gcf_load_model_parts(s32 parts, P<s16> meshes, P<u16> pictures, s32 count) {
    s32 part_count = (s32)(s16)count;
    u32 block = native::mem_heap_alloc(part_count * 0x10 + 0x40).a;
    if (block == 0u) return P<void>(0u);

    s32 part = parts;
    for (u32 i = 0; i < (u32)part_count; ++i) {
        native::sls_load_mesh(P<void>((u32)part), (s32)*P<s16>(meshes.a + i * 2u));
        u16 pic = *P<u16>(pictures.a + i * 2u);
        if (pic != 0u && nm::view::ModelPartView(P<void>((u32)part)).commands() != 0) {
            native::misc_set_part_shared_picture(P<void>((u32)part), (s32)(s16)(pic + 1u), (s32)(s16)pic);
            native::cfg_write_part_texture_commands(P<void>((u32)part), 1);
        }
        part += 0x34;
    }

    nm::view::GfxView(block)[0].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(block)[0].w1() = 0x0F0A7008;
    bool has_flag6 = (*P<u8>((u32)(parts + 6)) != 0u);
    if (nm::tint_flag() == 0u) {
        nm::view::GfxView(block)[1].w0() = (s32)(has_flag6 ? 0xFC15FE2Bu : 0xFC127E24u);
        nm::view::GfxView(block)[1].w1() = -0xC07;
        nm::view::GfxView(block)[2].w0() = (s32)0xE3000A01u;
        nm::view::GfxView(block)[2].w1() = 0;
    } else {
        nm::view::GfxView(block)[1].w0() = (s32)(has_flag6 ? 0xFC15FEA3u : 0xFC127EA3u);
        nm::view::GfxView(block)[1].w1() = (s32)0xF00FF23Fu;
        nm::view::GfxView(block)[2].w0() = (s32)0xE3000A01u;
        nm::view::GfxView(block)[2].w1() = 0x00100000;
    }

    u32 cmd = block + 0x18u;
    u32 rec = (u32)(parts + 0x1C);
    for (u32 j = 0; j < (u32)part_count; ++j) {
        if (*P<u16>(pictures.a + j * 2u) != 0u && *P<s8>(rec - 0x1Bu) > 0) {
            s32 vtx_addr = *P<s32>(rec - 8u);
            if (vtx_addr != 0) {
                s32 b1 = *P<s8>(rec - 0x1Au);
                s32 b2 = *P<s8>(rec - 0x19u);
                *P<s32>(cmd) = (s32)((((u32)b1 & 0xFFu) << 12) | (u32)(((b2 + b1) & 0x7F) * 2) | 0x01000000u);
                nm::view::GfxView(cmd).w1() = native::os_virtual_to_physical(vtx_addr);
                cmd += 8u;
            }
            s32 dl_addr = *P<s32>(rec - 4u);
            if (dl_addr == 0) {
                dl_addr = *P<s32>(rec);
            }
            if (dl_addr != 0) {
                *P<s32>(cmd) = (s32)0xDE000000u;
                nm::view::GfxView(cmd).w1() = (s32)((u32)dl_addr - 0x80000000u);
                cmd += 8u;
            }
        }
        rec += 0x34u;
    }

    *P<s32>(cmd) = (s32)0xDF000000u;
    nm::view::GfxView(cmd).w1() = 0;
    return P<void>(block);
}


// func_801247B4 (move_slot_fields_to_abilities)
// Transfers the editor's working move-slot fields (with the weapon entry and weight) into the ability
// fields of the editor state through a fixed slot-to-ability mapping.
void gcf_move_slot_fields_to_abilities(P<void> editor) {
    u32 e = editor.a;
    u16 f1 = nm::view::EditorStateView(e).move_slot_1();
    u16 f2 = static_cast<u16>(nm::view::EditorStateView(e).move_slot_2());
    u16 f3 = nm::view::EditorStateView(e).move_slot_3();
    u16 f4 = nm::view::EditorStateView(e).move_slot_4();
    u16 f9 = nm::view::EditorStateView(e).move_slot_9();
    u16 f10 = nm::view::EditorStateView(e).move_slot_10();
    u16 f11 = nm::view::EditorStateView(e).move_slot_11();
    u16 weap = static_cast<u16>(nm::view::EditorStateView(e).weapon_entry());
    u16 weight = nm::view::EditorStateView(e).profile_weight();

    nm::view::EditorStateView(e).ability_0() = nm::view::EditorStateView(e).move_slot_0();
    s16 f5 = nm::view::EditorStateView(e).move_slot_5();
    nm::view::EditorStateView(e).ability_7() = f1;
    u16 f6 = nm::view::EditorStateView(e).move_slot_6();
    nm::view::EditorStateView(e).ability_2() = f3;
    u16 f7 = nm::view::EditorStateView(e).move_slot_7();
    nm::view::EditorStateView(e).ability_6() = f4;
    u16 f8 = nm::view::EditorStateView(e).move_slot_8();
    nm::view::EditorStateView(e).ability_3() = (s16)(f2 * 2u);
    nm::view::EditorStateView(e).ability_13() = f9;
    nm::view::EditorStateView(e).ability_14() = f10;
    nm::view::EditorStateView(e).ability_slot_c78() = f10;
    nm::view::EditorStateView(e).ability_16() = f11;
    nm::view::EditorStateView(e).ability_18() = weap;
    nm::view::EditorStateView(e).ability_10() = f6;
    nm::view::EditorStateView(e).ability_8() = (s16)(f5 * 3);
    nm::view::EditorStateView(e).ability_11() = f7;
    nm::view::EditorStateView(e).ability_12() = f8;

    u32 wl = (u32)weight;
    s16 wclass;
    if (wl < 0x38u || (u32)(wl - 0x38u) < 0x4Bu || wl == 0x1F4u || wl == 0x1F7u) {
        wclass = 0;
    } else if ((u32)(wl - 0x83u) < 0xA9u || wl == 0x1F5u) {
        wclass = 1;
    } else {
        wclass = 2;
    }
    nm::view::EditorStateView(e).ability_slot_c5c() = wclass;

    u32 w2 = nm::view::EditorStateView(e).profile_weight();
    if (w2 == 0x1F4u || w2 == 0x1F7u) {
        w2 = 0x78u;
    } else if (w2 == 0x1F5u) {
        w2 = 0x8Cu;
    } else if (w2 == 0x1F6u) {
        w2 = 0x12Cu;
    }

    nm::view::EditorStateView(e).ability_20() = (s16)static_cast<u8>(nm::view::EditorStateView(e).move_rating_0());
    nm::view::EditorStateView(e).ability_21() = (s16)static_cast<u8>(nm::view::EditorStateView(e).move_rating_1());
    nm::view::EditorStateView(e).ability_22() = (s16)static_cast<u8>(nm::view::EditorStateView(e).move_rating_2());
    nm::view::EditorStateView(e).ability_23() = (s16)static_cast<u8>(nm::view::EditorStateView(e).move_rating_3());
    nm::view::EditorStateView(e).ability_24() = (s16)static_cast<u8>(nm::view::EditorStateView(e).move_rating_4());
    nm::view::EditorStateView(e).ability_25() = (s16)static_cast<u8>(nm::view::EditorStateView(e).move_rating_5());
    nm::view::EditorStateView(e).ability_26() = (s16)static_cast<u8>(nm::view::EditorStateView(e).move_rating_6());
    nm::view::EditorStateView(e).ability_27() = (s16)static_cast<u8>(nm::view::EditorStateView(e).move_rating_7());
    nm::view::EditorStateView(e).ability_28() = (s16)static_cast<u8>(nm::view::EditorStateView(e).move_rating_8());
    nm::view::EditorStateView(e).ability_29() = (s16)static_cast<u8>(nm::view::EditorStateView(e).move_rating_9());
    nm::view::EditorStateView(e).ability_slot_ca8() = (s16)((s32)(w2 * 0xCu) / 499);

    for (s32 i = 0; i < 4; ++i) {
        u32 ab_off = (u32)(i * 2);
        u32 val_off = (u32)(i * 4);
        if (*P<u8>(e + 0x468u + (u32)i) != 0u) {
            *P<s16>(e + 0xC96u + ab_off) = 0;
            *P<s16>(e + 0xC9Eu + ab_off) = 0;
        } else {
            *P<s16>(e + 0xC96u + ab_off) = (s16)*P<s32>(e + 0x448u + val_off);
            *P<s16>(e + 0xC9Eu + ab_off) = (s16)*P<s32>(e + 0x458u + val_off);
        }
    }
}

// func_8013B9E0 (wrestler_state_120_springboard_attack_b)
// Wrestler state 120 (second springboard attack): like state 119, but first checks that a springboard
// is possible from here.
void gcf_wrestler_state_120_springboard_attack_b(P<void> step, s32 radius) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(w).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    // Phase 0: set the move; start the animation.
    if (phase == 0) {
        if (native::core_may_springboard_now((s32)step.a) != 0) {
            u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(w2).dive_flags() = 0u;
            u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 slot = nm::view::StepContextView(step).slot();
            native::gameplay_wrestler_set_move((s32)w3, slot, 0x116);
            s32 file = native::movex_anim((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0);
            native::ama_start_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), file, 1);
            u32 w5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(w5).phase() + 1;
            nm::view::WrestlerView(w5).phase() = next_phase;
        }
        return;
    }

    if (phase != 1 && phase != 2) {
        return;
    }

    // Phase 1: check for dive contact.
    if (phase == 1) {
        if (native::gcf_check_dive_contact((s32)w, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), radius) != 0) {
            u32 w6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 hit = nm::view::WrestlerView(w6).dive_flags() & 8;
            if (hit != 0) {
                game::count_hit_stat_native(nm_arg<P<void>>((s32)w6), nm_arg<P<void>>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), nm_arg<u32>(0));
            }
            u32 w7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(w7).phase() = nm::view::WrestlerView(w7).phase() + 1;
        }
    }

    u32 w8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 hit2 = nm::view::WrestlerView(w8).dive_flags() & 8;
    if (hit2 == 0) {
        s32 slot2 = nm::view::StepContextView(step).slot();
        s32 mask = ~*P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot2 * 4));
        nm::scene_word() = nm::scene_word() & mask;
    }
    native::glc_check_dive_reach_contact(P<void>((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
    native::maf_step_dive_flight((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 1);
    u32 w10 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s16 frames = nm::view::WrestlerView(w10).anim_frames_left();
    if (frames <= 0) {
        native::wrs_finish_animation_file((s32)w10);
        u32 w11 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 hit3 = nm::view::WrestlerView(w11).dive_flags() & 8;
        if (hit3 != 0) {
            native::wh_change_state((s32)w11, 0x30);
        } else {
            native::tfs_finish_dive((s32)w11);
        }
    }
}

// Helper for host-buffered text measurement/drawing: byte length of a character.
static u32 gcf_host_char_size(u8 ch) {
    u8 hi = (u8)(ch & 0xF0u);
    if (hi == 0x80u || hi == 0x90u || hi == 0xE0u || hi == 0xF0u) {
        return 2u;
    }
    return 1u;
}

static s32 gcf_host_escape_name_superstar(const u8* esc) {
    u8 b0 = esc[0];
    if (b0 == 0x50u || b0 == 0x70u) {
        u8 b2 = esc[2];
        s32 off = (b2 == 0x30u) ? (nm::current_player() * 4) : (((b2 - 0x31) & 3) * 4);
        return *P<s32>(nm::addr::match_slot_superstars + (u32)off);
    }
    if (b0 == 0x43u || b0 == 0x63u) {
        u8 b2 = esc[2];
        s32 idx = (b2 != 0x30u) ? ((b2 - 0x31) & 7) : 0;
        return *P<u16>(nm::addr::text_cast_names + (u32)(idx * 2)) & 0xFFF;
    }
    s32 d0 = native::core_digit_value((s32)esc[0]);
    s32 d1 = native::core_digit_value((s32)esc[1]);
    s32 d2 = native::core_digit_value((s32)esc[2]);
    return (d0 << 8) + (d1 * 0x10) + d2;
}

static s32 gcf_host_escape_name_costume(const u8* esc) {
    u8 b0 = esc[0];
    if (b0 == 0x50u || b0 == 0x70u) {
        u8 b2 = esc[2];
        s32 slot_offset = (b2 == 0x30u) ? (nm::current_player() * 4) : (((b2 - 0x31) & 3) * 4);
        return *P<s32>(nm::addr::match_slot_costumes + (u32)slot_offset);
    }
    if (b0 == 0x43u || b0 == 0x63u) {
        u8 b2 = esc[2];
        s32 pick_index = (b2 != 0x30u) ? ((b2 - 0x31) & 7) : 0;
        return ((u16)*P<u16>(nm::addr::text_cast_names + (u32)(pick_index * 2)) >> 0xC) & 3;
    }
    return 0;
}

// Host-string companion for func_80008E9C (measure_text_texture).
void gcf_measure_text_texture_host(P<void> record, s32 style, const u8* host_str) {
    u32 idx = 0u;
    s32 stop = 0;
    s32 line_w = 0;
    s32 max_w = 0;
    s32 line_h = ((style & 0x8000) != 0) ? 0x18 : 0xE;
    s32 total_h = line_h;

    while (stop == 0) {
        u8 ch = host_str[idx];
        if (ch == 0u) {
            break;
        }
        switch (ch) {
        case 0x0Au:
            if ((style & 1) == 0) {
                line_w = 0;
                total_h += line_h;
                idx += 1u;
            } else {
                stop = 1;
            }
            break;
        case 0x23u: {
            u8 next = host_str[idx + 1u];
            if (next != ch) {
                line_w += nm_arg<s32>(native::core_digit_value((s32)next));
            } else {
                line_w += nm_arg<s32>(native::agm_character_pixel_width_char(ch, style));
            }
            idx += (next != 0u) ? 2u : 1u;
            break;
        }
        case 0x24u: {
            u8 next = host_str[idx + 1u];
            if (next != ch) {
                line_w += 0x14;
            } else {
                line_w += nm_arg<s32>(native::agm_character_pixel_width_char(ch, style));
            }
            idx += (next != 0u) ? 2u : 1u;
            break;
        }
        case 0x25u: {
            u8 next = host_str[idx + 1u];
            if (next != ch) {
                if (next == 0u || host_str[idx + 2u] == 0u || host_str[idx + 3u] == 0u) {
                    stop = 1;
                } else {
                    s32 id = gcf_host_escape_name_superstar(&host_str[idx + 1u]);
                    s32 costume = gcf_host_escape_name_costume(&host_str[idx + 1u]);
                    s32 name = native::menu_superstar_short_name(id, costume);
                    while (*P<u8>((u32)name) != 0) {
                        line_w += native::agm_character_pixel_width(name, style);
                        name += native::gta_character_size(name);
                    }
                    idx += 4u;
                }
            } else {
                line_w += native::agm_character_pixel_width_char(ch, style);
                idx += 2u;
            }
            break;
        }
        case 0x40u: {
            u8 next = host_str[idx + 1u];
            if (next == ch) {
                line_w += nm_arg<s32>(native::agm_character_pixel_width_char(ch, style));
            }
            idx += (next != 0u) ? 2u : 1u;
            break;
        }
        default: {
            line_w += native::agm_character_pixel_width_char(ch, style);
            u32 step = gcf_host_char_size(ch);
            idx += (step == 2u && host_str[idx + 1u] == 0u) ? 1u : step;
            break;
        }
        }
        if (max_w < line_w) {
            max_w = line_w;
        }
    }

    s32 slant = nm::text_slant_rows();
    nm::view::TextTextureRecordView(record).height() = static_cast<s16>((u16)(total_h + 1));
    u16 h = static_cast<u16>(nm::view::TextTextureRecordView(record).height());
    u32 w = (u32)(max_w + 1);
    nm::view::TextTextureRecordView(record).stride() = static_cast<s16>((u16)w);
    s32 slant_pad = slant * 2;
    nm::view::TextTextureRecordView(record).stride() = static_cast<s16>((u16)(w + (u32)slant_pad));
    nm::view::TextTextureRecordView(record).height() = static_cast<s16>((u16)((u32)h + (u32)slant_pad));
    if ((style & 8) != 0) {
        nm::view::TextTextureRecordView(record).stride() = static_cast<s16>((u16)(static_cast<u16>(nm::view::TextTextureRecordView(record).stride()) + (((style & 0x8000) != 0) ? 0x10u : 8u)));
    }
    u16 final_w = static_cast<u16>(nm::view::TextTextureRecordView(record).stride());
    s16 final_h = nm::view::TextTextureRecordView(record).height();
    s32 pitch = ((s32)final_w + 0x11) & ~0xF;
    nm::view::TextTextureRecordView(record).width() = (s16)pitch;
    nm::view::TextTextureRecordView(record).size() = ((s32)(s16)pitch * (s32)final_h) >> 1;
}

// Shared RDRAM text-measurement core for func_80008E9C (measure_text_texture).
static void gcf_measure_rdram_text_dims(u32 cur, s32 style, s16& out_stride, s16& out_height, s16& out_width, s32& out_size) {
    s32 stop = 0;
    s32 line_w = 0;
    s32 max_w = 0;
    s32 line_h = ((style & 0x8000) != 0) ? 0x18 : 0xE;
    s32 total_h = line_h;

    while (stop == 0) {
        u8 ch = *P<u8>(cur);
        if (ch == 0u) {
            break;
        }
        switch (ch) {
        case 0x0Au:
            if ((style & 1) == 0) {
                line_w = 0;
                total_h += line_h;
                cur += 1u;
            } else {
                stop = 1;
            }
            break;
        case 0x23u: {
            u8 next = nm::view::CharPairView(cur).c1();
            if (next != ch) {
                line_w += nm_arg<s32>(native::core_digit_value((s32)next));
            } else {
                line_w += nm_arg<s32>(native::agm_character_pixel_width((s32)cur, style));
            }
            cur += 2u;
            break;
        }
        case 0x24u:
            if (nm::view::CharPairView(cur).c1() != ch) {
                line_w += 0x14;
            } else {
                line_w += nm_arg<s32>(native::agm_character_pixel_width((s32)cur, style));
            }
            cur += 2u;
            break;
        case 0x25u:
            if (nm::view::CharPairView(cur).c1() != ch) {
                line_w += native::chs_escape_name_width((s32)(cur + 1u), style);
                cur += 4u;
            } else {
                line_w += native::agm_character_pixel_width((s32)cur, style);
                cur += 2u;
            }
            break;
        case 0x40u:
            if (nm::view::CharPairView(cur).c1() == ch) {
                line_w += nm_arg<s32>(native::agm_character_pixel_width((s32)cur, style));
            }
            cur += 2u;
            break;
        default:
            line_w += native::agm_character_pixel_width((s32)cur, style);
            cur += (u32)native::gta_character_size((s32)cur);
            break;
        }
        if (max_w < line_w) {
            max_w = line_w;
        }
    }

    s32 slant = nm::text_slant_rows();
    u16 h = static_cast<u16>(total_h + 1);
    u32 w = (u32)(max_w + 1);
    s32 slant_pad = slant * 2;
    u16 final_w = static_cast<u16>(w + (u32)slant_pad);
    s16 final_h = static_cast<s16>((u16)((u32)h + (u32)slant_pad));
    if ((style & 8) != 0) {
        final_w = static_cast<u16>(final_w + (((style & 0x8000) != 0) ? 0x10u : 8u));
    }
    s32 pitch = ((s32)final_w + 0x11) & ~0xF;
    out_stride = static_cast<s16>(final_w);
    out_height = final_h;
    out_width = static_cast<s16>(pitch);
    out_size = ((s32)(s16)pitch * (s32)final_h) >> 1;
}

s32 gcf_measure_text_stride_native(s32 text, s32 style) {
    s16 stride = 0;
    s16 height = 0;
    s16 width = 0;
    s32 size = 0;
    gcf_measure_rdram_text_dims(static_cast<u32>(text), style, stride, height, width, size);
    return static_cast<s32>(stride);
}

// func_80008E9C (measure_text_texture)
// Measures a text string for a text texture: walks the characters and escape codes, tracking line
// widths and heights for the style, and stores the texture's width, height, stride and size.
void gcf_measure_text_texture(P<void> record, s32 arg1) {
    s16 stride = 0;
    s16 height = 0;
    s16 width = 0;
    s32 size = 0;
    gcf_measure_rdram_text_dims(*P<u32>(record.a), arg1, stride, height, width, size);
    nm::view::TextTextureRecordView(record).stride() = stride;
    nm::view::TextTextureRecordView(record).height() = height;
    nm::view::TextTextureRecordView(record).width() = width;
    nm::view::TextTextureRecordView(record).size() = size;
}

// Host-buffer companion for gcf_gb_pak_read_write.
static s32 gcf_gb_pak_read_write_host(P<void> pfs, s32 flag, s32 address, u8* buffer, u16 size) {
    s32 st = 0;
    u32 bank = ((u32)address & 0xFFFFu) >> 14;
    u8 cur_bank = nm::view::OSPfsView(pfs).banks();
    s32 bank_byte = (s32)(bank & 0xFFu);

    if (bank_byte != (s32)cur_bank) {
        st = native::pmc_gb_pak_set_bank(P<void>((s32)pfs.a), bank_byte);
        if (st != 0) {
            return st;
        }
    }

    u32 size16 = (u32)size & 0xFFFFu;
    if (size16 == 0u) {
        return 0;
    }

    u32 page_addr = (((u32)address | 0xC000u) & 0xFFFFu) >> 5;
    s32 chunks = (s32)((size16 >> 5) & 0xFFFFu);
    u8* cur_buf = buffer;
    bool is_write = ((flag & 0xFFFF) == 1);

    for (s32 i = 0; i < chunks; ++i) {
        s32 q = static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a);
        s32 ch = nm::view::OSPfsView(pfs).channel();
        if (is_write) {
            st = native::gcf_cont_ram_write_host(q, ch, (s32)(page_addr & 0xFFFFu), cur_buf, 0);
        } else {
            st = native::gcf_cont_ram_read_host(q, ch, (s32)(page_addr & 0xFFFFu), cur_buf);
        }
        u32 next_page = page_addr + 1u;
        if (st != 0) {
            break;
        }
        page_addr = next_page;
        if ((next_page & 0xFFFFu) >= 0x800u && i < chunks - 1) {
            bank += 1u;
            st = native::pmc_gb_pak_set_bank(P<void>((s32)pfs.a), (s32)(bank & 0xFFu));
            if (st != 0) {
                break;
            }
            page_addr = 0x600u;
        }
        cur_buf += 0x20;
    }

    if (st == 2) {
        st = 4;
    }
    return st;
}

// func_800391F0 (gb_pak_read_id)
// Transfer Pak: reads the Game Boy cartridge header (powering the pak if needed), verifies the logo -
// retrying once after resetting the cartridge's bank register - and the header checksum, then copies
// the header to `id`.
s32 gcf_gb_pak_read_id(s32 pfs, s32 id, s32 status_out) {
    u8 header_buf[0x60]{};
    u8 zero_buf[0x20]{};

    auto logo_mismatch = [&]() -> bool {
        for (u32 i = 0u; i < 0x30u; ++i) {
            if (*P<u8>(nm::addr::gb_cart_logo + i) != header_buf[4u + i]) {
                return true;
            }
        }
        return false;
    };

    s32 st = native::gam_gb_pak_get_status(pfs, status_out);
    if (st == 0xD) {
        st = native::gam_gb_pak_get_status(pfs, status_out);
        if (st == 0xD) {
            return 4;
        }
    }
    if (st != 0) {
        return st;
    }

    if ((*P<u8>((u32)status_out) & 1u) == 0u) {
        s32 pwr = native::hfs_gb_pak_power(P<void>((u32)pfs), 1);
        if (pwr != 0) {
            return pwr;
        }
    }

    s32 rw = gcf_gb_pak_read_write_host(P<void>((u32)pfs), 0, 0x100, header_buf, 0x60);
    if (rw != 0) {
        return rw;
    }

    s32 st2 = native::gam_gb_pak_get_status(pfs, status_out);
    if (st2 == 0xD) {
        st2 = 4;
    }
    if (st2 != 0) {
        return st2;
    }

    s32 st_bit3 = *P<u8>((u32)status_out) & 8;
    if (st_bit3 == 0) {
        return 4;
    }

    if (logo_mismatch()) {
        for (s32 cnt = 0x1F; cnt >= 0; --cnt) {
            zero_buf[cnt] = 0u;
        }
        s32 rw_reset = gcf_gb_pak_read_write_host(P<void>((u32)pfs), 1, 0x6000, zero_buf, 0x20);
        if (rw_reset != 0) {
            return rw_reset;
        }
        gcf_gb_pak_read_write_host(P<void>((u32)pfs), 0, 0x100, header_buf, 0x60);
        s32 rw_retry = gcf_gb_pak_read_write_host(P<void>((u32)pfs), 0, 0x100, header_buf, 0x60);
        if (rw_retry != 0) {
            return rw_retry;
        }
        st2 = native::gam_gb_pak_get_status(pfs, status_out);
        if (st2 == 0xD) {
            st2 = 4;
        }
        if (st2 != 0) {
            return st2;
        }
        if (logo_mismatch()) {
            return 4;
        }
    }

    s32 sum = 0;
    s32 chk = 0;
    for (u32 i = 0x34u; i < 0x4Eu; ++i) {
        sum += (s32)header_buf[i];
        chk = sum + 0x19;
    }

    s32 chk_byte = chk & 0xFF;
    if (chk_byte != 0) {
        return 4;
    }

    for (u32 i = 0u; i < 0x50u; ++i) {
        *P<u8>((u32)id + i) = header_buf[i];
    }
    u8 b47 = *P<u8>((u32)(id + 0x47));
    if (b47 < 0x14u) {
        *P<s32>((u32)(pfs + 0x4C)) = (s32)*P<u8>(nm::addr::gb_cart_type_versions + (u32)b47);
    }
    *P<s32>((u32)(pfs + 0x50)) = (s32)*P<u8>((u32)(id + 0x49));
    return 0;
}

// func_8003BF40 (cont_ram_read)
// Controller pak: reads one 32-byte block at `address` through the serial interface, checking the
// address and data CRCs and retrying on error. Returns a pak error code.
s32 gcf_cont_ram_read_host(s32 queue, s32 channel, s32 address, u8* buffer) {
    s32 retries_left = 2;
    native::core_si_get_access();
    u32 addr16 = (u32)address & 0xFFFFu;
    s32 addr_sh5 = address << 5;
    u32 err = 0u;

    for (;;) {
        u32 pkt = nm::addr::pak_pif_buffer;
        if (nm::pif_last_command() == 2u && nm::pfs_last_channel() == channel) {
            pkt = nm::addr::pak_pif_buffer + (u32)channel;
        } else {
            nm::pif_last_command() = 2u;
            nm::pfs_last_channel() = channel;
            for (s32 i = 0; i < channel; ++i) {
                *P<s8>(pkt) = 0;
                pkt += 1u;
            }
            nm::pak_pif_status() = 1;
            nm::view::PifCmdPacketView(pkt).rx_len() = 3;            nm::view::PifCmdPacketView(pkt).tx_len() = (s8)0xFF;            nm::view::PifCmdPacketView(pkt).cmd() = static_cast<u8>(0x21);            nm::view::PifCmdPacketView(pkt).arg0() = 2;            nm::view::PifCmdPacketView(pkt).byte_26_s() = (s8)0xFF;
            nm::view::PifCmdPacketView(pkt).byte_27() = static_cast<u8>((s8)0xFE);
        }

        u32 hi_byte = addr16 >> 3;
        nm::view::PifCmdPacketView(pkt).arg1() = (s8)hi_byte;
        s32 acrc = native::tfs_cont_address_crc((s32)addr16);
        s32 lo_byte = acrc | addr_sh5;
        nm::view::PifCmdPacketView(pkt).arg2() = (s8)lo_byte;
        native::os_si_raw_start_dma(1, (s32)nm::addr::pak_pif_buffer);
        native::os_recv_mesg(queue, 0, 1);
        native::os_si_raw_start_dma(0, (s32)nm::addr::pak_pif_buffer);
        native::os_recv_mesg(queue, 0, 1);

        s32 top2 = nm::view::PifCmdPacketView(pkt).cmd() & 0xC0;
        err = (u32)top2 >> 4;
        bool check_retry = false;
        if (err != 0u) {
            err = 1u;
            check_retry = true;
        } else {
            u32 data_ptr = pkt + 6u;
            s32 dcrc = native::pmc_cont_data_crc((s32)data_ptr);
            u8 pkt_crc = nm::view::PifCmdPacketView(pkt).byte_26();
            s32 dcrc_byte = dcrc & 0xFF;
            if (dcrc_byte != (s32)pkt_crc) {
                err = (u32)native::rom_pfs_get_status((u32)queue, channel);
                if (err == 0u) {
                    err = 4u;
                    check_retry = true;
                }
            } else {
                for (u32 i = 0; i < 0x20u; ++i) {
                    buffer[i] = *P<u8>(data_ptr + i);
                }
                check_retry = true;
            }
        }

        if (check_retry) {
            s32 prev_retries = retries_left;
            if (err == 4u) {
                retries_left -= 1;
                if (prev_retries >= 0) {
                    continue;
                }
            }
        }
        break;
    }

    native::sh_si_release_access();
    return (s32)err;
}

s32 gcf_cont_ram_read(s32 queue, s32 channel, s32 address, s32 buffer) {
    u8 tmp[0x20];
    s32 err = gcf_cont_ram_read_host(queue, channel, address, tmp);
    if (err == 0) {
        for (u32 i = 0; i < 0x20u; ++i) {
            *P<u8>((u32)buffer + i) = tmp[i];
        }
    }
    return err;
}

// func_800DEAB0 (place_player_hud_parts)
// Places the players' HUD for the match: chooses the HUD slot order for the match type, then positions
// each placed player's panel, name plate and icon quads.
void gcf_place_player_hud_parts(void) {
    s32 mf = nm::match_flags();

    if ((mf & 0x1000) != 0) {
        nm::player_hud_slots() = 1;
        nm::player_hud_slot_1() = 3;
        nm::player_hud_slot_2() = 2;
        nm::player_hud_slot_3() = 0;
    } else if ((mf & 0x28000) != 0) {
        nm::player_hud_slot_1() = 1;
        nm::player_hud_slot_2() = 3;
        nm::player_hud_slots() = 0;
        nm::player_hud_slot_3() = 2;
        u16 n = nm::hud_placed_players();
        for (u32 i = 4u; i < (u32)n; ++i) {
            *P<u8>(nm::addr::player_hud_slots + i * 0xCu) = (u8)i;
        }
    } else {
        u16 n = nm::hud_placed_players();
        if (n != 0u) {
            u32 i = 0u;
            u32 off = 0u;
            do {
                *P<u8>(nm::addr::player_hud_slots + off) = (u8)i;
                i += 1u;
                off += 0xCu;
            } while (i < (u32)nm::hud_placed_players());
        }
    }

    if (nm::hud_placed_players() != 0u) {
        u32 y_ptr = nm::addr::player_hud_panel_y;
        u32 slot_ptr = nm::addr::player_hud_slots;
        u32 x_ptr = nm::addr::player_hud_panel_x;
        u32 part_off = 0u;
        u32 bone_off = 0u;
        u32 hud_off = 0u;
        u32 player = 0u;
        nm::HudSpriteData sprite{};
        do {
            *P<s8>(nm::addr::player_hud_special_blink + hud_off) = 0;
            *P<s8>(nm::addr::player_hud_slot_pulse + hud_off) = 0;
            *P<s8>(nm::addr::player_hud_spirit_flash + hud_off) = 0;
            const bool wide_8 = native::hud_wide_8_active();
            const bool compact_12 = native::hud_compact_12_active();
            u32 hud_slot_clamped = (u32)(*P<u8>(slot_ptr) & 0xFu);
            if (!wide_8 && hud_slot_clamped >= 6u) hud_slot_clamped %= 6u;
            else if (wide_8 && hud_slot_clamped >= 12u) hud_slot_clamped %= 12u;
            const native::HudPlaceLayout hl = native::hud_place_layout(hud_slot_clamped, wide_8, compact_12);
            *P<u16>(x_ptr) = static_cast<u16>(hl.panel_x);
            *P<u16>(y_ptr) = static_cast<u16>(hl.panel_y);

            sprite.x = hl.panel_x;
            sprite.y = hl.panel_y;
            sprite.anchor_x = 0.0f;
            sprite.anchor_y = 0.0f;
            sprite.scale_x = 1.0f;
            sprite.scale_y = 1.0f;
            sprite.red = 0xFFu;
            sprite.green = 0xFFu;
            sprite.blue = 0xFFu;
            sprite.alpha = 0xFFu;
            native::maf_place_hud_quad_points_native(P<void>(nm::addr::player_hud_panel_bones + bone_off), P<void>(nm::addr::player_hud_panel_parts + part_off), sprite);
            hud_off += 0xCu;
            x_ptr += 0xCu;

            sprite.x = hl.plate_x;
            sprite.y = hl.plate_y;
            sprite.scale_x = 0.95f;
            sprite.scale_y = 0.6f;
            native::maf_place_hud_quad_points_native(P<void>(nm::addr::player_hud_name_plate_bones + bone_off), P<void>(nm::addr::player_hud_name_plate_parts + part_off), sprite);

            *P<s8>(nm::addr::player_hud_palette_choice + player) = 0x14;
            slot_ptr += 0xCu;
            sprite.x = hl.icon_x;
            sprite.y = hl.panel_y;
            sprite.anchor_x = 0.0f;
            sprite.anchor_y = 0.0f;
            sprite.scale_x = 2.0f;
            sprite.scale_y = 1.0f;
            sprite.red = 0xFFu;
            sprite.green = 0xFFu;
            sprite.blue = 0xFFu;
            sprite.alpha = 0xFFu;
            u32 icon_bone = nm::addr::player_hud_icon_bones + bone_off;
            u32 icon_part = nm::addr::hud_player_quad3_parts + part_off;
            part_off += 0x34u;
            bone_off += 0xDCu;
            native::maf_place_hud_quad_points_native(P<void>(icon_bone), P<void>(icon_part), sprite);

            player += 1u;
            y_ptr += 0xCu;
        } while (player < (u32)nm::hud_placed_players());
    }

    nm::hud_men_in_view_bits() = 0;
}

// func_8003C130 (cont_ram_write)
// Controller pak: writes one 32-byte block at `address` and checks the returned data CRC, retrying on
// error. Addresses 1..6 are skipped (returning 0) unless `force` is 1. Returns a pak error code.
s32 gcf_cont_ram_write_host(s32 queue, s32 channel, s32 address, const u8* buffer, s32 force) {
    s32 retries_left = 2;
    u32 addr16 = (u32)address & 0xFFFFu;
    s32 addr_lt_7 = (addr16 < 7u) ? 1 : 0;
    s32 blocked = ((force != 1) ? 1 : 0) & addr_lt_7;
    if (blocked != 0 && addr16 != 0u) {
        return 0;
    }

    native::core_si_get_access();
    s32 addr_sh5 = address << 5;
    u32 err = 0u;

    for (;;) {
        u32 pkt = nm::addr::pak_pif_buffer;
        if (nm::pif_last_command() == 3u && nm::pfs_last_channel() == channel) {
            pkt = nm::addr::pak_pif_buffer + (u32)channel;
        } else {
            nm::pif_last_command() = 3u;
            nm::pfs_last_channel() = channel;
            for (s32 i = 0; i < channel; ++i) {
                *P<s8>(pkt) = 0;
                pkt += 1u;
            }
            nm::pak_pif_status() = 1;
            nm::view::PifCmdPacketView(pkt).tx_len() = (s8)0xFF;            nm::view::PifCmdPacketView(pkt).cmd() = static_cast<u8>(1);            nm::view::PifCmdPacketView(pkt).rx_len() = 0x23;            nm::view::PifCmdPacketView(pkt).arg0() = 3;            nm::view::PifCmdPacketView(pkt).byte_26_s() = (s8)0xFF;
            nm::view::PifCmdPacketView(pkt).byte_27() = static_cast<u8>((s8)0xFE);
        }

        u32 hi_byte = addr16 >> 3;
        nm::view::PifCmdPacketView(pkt).arg1() = (s8)hi_byte;
        s32 acrc = native::tfs_cont_address_crc((s32)addr16);
        s32 lo_byte = acrc | addr_sh5;
        nm::view::PifCmdPacketView(pkt).arg2() = (s8)lo_byte;
        for (u32 i = 0; i < 0x20u; ++i) {
            *P<u8>(pkt + 6u + i) = buffer[i];
        }
        native::os_si_raw_start_dma(1, (s32)nm::addr::pak_pif_buffer);
        s32 dcrc = native::pmc_cont_data_crc((s32)(pkt + 6u));
        native::os_recv_mesg(queue, 0, 1);
        native::os_si_raw_start_dma(0, (s32)nm::addr::pak_pif_buffer);
        native::os_recv_mesg(queue, 0, 1);

        s32 top2 = nm::view::PifCmdPacketView(pkt).cmd() & 0xC0;
        err = (u32)top2 >> 4;
        bool check_retry = false;
        if (err != 0u) {
            err = 1u;
            check_retry = true;
        } else {
            u8 pkt_crc = nm::view::PifCmdPacketView(pkt).byte_26();
            s32 dcrc_byte = dcrc & 0xFF;
            if (dcrc_byte != (s32)pkt_crc) {
                err = (u32)native::rom_pfs_get_status((u32)queue, channel);
                if (err == 0u) {
                    err = 4u;
                    check_retry = true;
                }
            } else {
                check_retry = true;
            }
        }

        if (check_retry) {
            s32 prev_retries = retries_left;
            if (err == 4u) {
                retries_left -= 1;
                if (prev_retries >= 0) {
                    continue;
                }
            }
        }
        break;
    }

    native::sh_si_release_access();
    return (s32)err;
}

s32 gcf_cont_ram_write(s32 queue, s32 channel, s32 address, s32 buffer, s32 force) {
    u32 addr16 = (u32)address & 0xFFFFu;
    if (force != 1 && addr16 < 7u && addr16 != 0u) {
        return 0;
    }
    u8 tmp[0x20];
    for (u32 i = 0; i < 0x20u; ++i) {
        tmp[i] = *P<u8>((u32)buffer + i);
    }
    return gcf_cont_ram_write_host(queue, channel, address, tmp, force);
}

// func_800F51E4 (ai_try_switch_target_in_tag_match)
// CPU opponent in a tag match: decides whether its current target is the wrong man (for example on the
// apron or outside while the other opponent is in the ring or close by) and presses C-right to switch.
// Returns 1 if it pressed.
s32 gcf_ai_try_switch_target_in_tag_match(void) {
    if ((nm::match_flags() & 0x2000) == 0) {
        return 0;
    }
    u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
    s32 tgt_state = nm::view::WrestlerView(tgt).state();
    if (tgt_state == 0x80 || tgt_state == 0x82) {
        return 0;
    }

    if ((nm::match_rules() & 0x40) == 0) {
        u32 own = nm::ref<u32>(nm::addr::ai_wrestler_now);
        bool run_in_ring_check = true;

        if ((nm::view::WrestlerView(own).area_bits() & 2u) != 0u && (nm::view::WrestlerView(own).control_flags() & 0x10u) == 0u) {
            bool check_same_apron = true;
            if ((nm::view::WrestlerView(tgt).control_flags() & 0x10u) != 0u) {
                bool switch_now = false;
                if ((nm::view::WrestlerView(tgt).area_bits() & 1u) != 0u && (nm::view::WrestlerView(own).tag_bits() & 0xC0u) == 0u) {
                    u32 other = nm::ref<u32>(nm::addr::ai_other_man);
                    if ((nm::view::WrestlerView(other).area_bits() & 2u) != 0u && nm::view::WrestlerView(own).zone_index() == nm::view::WrestlerView(other).zone_index()) {
                        f32 dist = native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)(other + 0x120u));
                        if ((f64)dist < nm::f64_160_14()) {
                            switch_now = true;
                        }
                    }
                }
                if (switch_now) {
                    native::ai_press_c_right_when_free();
                    return 1;
                }
                tgt = nm::ref<u32>(nm::addr::ai_target_now);
                if ((nm::view::WrestlerView(tgt).control_flags() & 0x10u) != 0u) {
                    own = nm::ref<u32>(nm::addr::ai_wrestler_now);
                    check_same_apron = false;
                }
            }
            if (check_same_apron) {
                if ((nm::view::WrestlerView(tgt).area_bits() & 2u) != 0u) {
                    u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
                    if (nm::view::WrestlerView(w).zone_index() == nm::view::WrestlerView(tgt).zone_index() &&
                        (f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68() < nm::f64_160_15()) {
                        if ((nm::view::WrestlerView(w).tag_bits() & 0xC0u) != 0u) {
                            native::ai_press_c_right_when_free();
                            return 1;
                        }
                        return 0;
                    }
                }
                native::ai_press_c_right_when_free();
                return 1;
            }
        }

        if (run_in_ring_check && (nm::view::WrestlerView(own).area_bits() & 1u) != 0u) {
            if ((nm::view::WrestlerView(own).control_flags() & 0x10u) != 0u) {
                u32 t2 = nm::ref<u32>(nm::addr::ai_target_now);
                u16 ab = nm::view::WrestlerView(t2).area_bits();
                if ((ab & 4u) != 0u) {
                    if ((nm::view::WrestlerView(nm::ai_other_man()).area_bits() & 4u) != 0u && (nm::view::WrestlerView(t2).control_flags() & 0x10u) != 0u) {
                        return 0;
                    }
                    native::ai_press_c_right_when_free();
                    return 1;
                }
                if ((nm::view::WrestlerView(t2).control_flags() & 0x10u) == 0u) {
                    if ((ab & 1u) == 0u) {
                        if ((nm::view::WrestlerView(nm::ai_other_man()).area_bits() & 4u) == 0u) {
                            native::ai_press_c_right_when_free();
                            return 1;
                        }
                        return 0;
                    }
                    if ((nm::view::WrestlerView(nm::ai_other_man()).area_bits() & 1u) != 0u) {
                        native::ai_press_c_right_when_free();
                        return 1;
                    }
                }
            } else {
                u32 t3 = nm::ref<u32>(nm::addr::ai_target_now);
                if ((nm::view::WrestlerView(t3).control_flags() & 0x10u) != 0u &&
                    (nm::view::WrestlerView(t3).area_bits() & 4u) != 0u &&
                    (nm::view::WrestlerView(nm::ai_other_man()).area_bits() & 1u) != 0u) {
                    native::ai_press_c_right_when_free();
                    return 1;
                }
            }
        }
    }

    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0) {
        u32 w4 = nm::ref<u32>(nm::addr::ai_wrestler_now);
        if ((nm::view::WrestlerView(w4).tag_bits() & 0xC0u) == 0u && (nm::view::WrestlerView(w4).area_bits() & 1u) != 0u) {
            u32 other = nm::ref<u32>(nm::addr::ai_other_man);
            if ((nm::view::WrestlerView(other).area_bits() & 4u) == 0u) {
                f32 dist = native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)(other + 0x120u));
                s32 chance = 0;
                if ((f64)dist < nm::f64_160_16()) {
                    if (native::misc_not_behind_him((s32)nm::ref<u32>(nm::addr::ai_wrestler_now), (s32)nm::ref<u32>(nm::addr::ai_other_man)) == 0) {
                        chance = 0x2BC;
                    } else {
                        chance = ((s32)nm::view::WrestlerView(nm::ai_other_man()).target_slot() == (s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) ? 0x1F4 : 0xFA;
                    }
                }
                if (nm::f64_160_17() < (f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68()) {
                    if (native::core_chance_in_1000(chance) != 0) {
                        native::ai_press_c_right_when_free();
                        return 1;
                    }
                }
            }
        }
    }
    return 0;
}

// func_800FFE6C (ai_pick_running_attack)
// CPU opponent: picks a running attack from the given table: 0x12 outright when the special is ready,
// else the slot's preferred move kind, a ropes rebound (0x69/0x6A) or a random entry, favouring
// entries flagged as specials. Returns the chosen plan value.
s32 gcf_ai_pick_running_attack(s32 table) {
    u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(w).meter_flags() & 4u) != 0u) {
        s16 slot = nm::view::WrestlerView(w).slot();
        if (*P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)slot) != 0) {
            if (*P<s32>(nm::addr::ai_slot_move_kind + (u32)(slot * 4)) == 0x5E) {
                return 0x12;
            }
        } else if ((nm::view::MatchInfoView(nm::view::WrestlerView(w).match_info()).special_move_bits() & 4u) != 0u) {
            return 0x12;
        }
    }

    s32 row_count = 3;
    if ((nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 1u) != 0u) {
        u32 dir = (u32)native::sh_direction_to((s32)nm::addr::ai_own_x, (s32)nm::addr::ai_target_x);
        s32 rope_side = (((s32)((dir >> 31) + dir)) >> 1) ^ 2;
        f64 dist = (f64)native::math_distance_to_rope_side(rope_side, (s32)nm::addr::ai_own_x);
        if ((nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).move_bits() & 0x01800000) != 0) {
            row_count = (dist < nm::f64_210()) ? 8 : 3;
        } else {
            row_count = (dist < nm::f64_210_2()) ? 7 : 3;
        }
    }

    u32 rows = (table == 1) ? nm::addr::ai_running_attack_rows_b : nm::addr::ai_running_attack_rows_a;
    s16 slot2 = nm::view::WrestlerView(nm::ai_wrestler_now()).slot();
    if (*P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)slot2) != 0) {
        s32 pref_kind = *P<s32>(nm::addr::ai_slot_move_kind + (u32)(slot2 * 4));
        for (s32 i = 0; i < row_count; ++i) {
            u32 entry = rows + (u32)(i * 4);
            if (pref_kind == (s32)*P<s16>(entry)) {
                return (s32)nm::view::AiPlanEntryView(entry).w2();
            }
        }
    }

    if (row_count == 8 && (nm::view::AiRecordView(nm::ai_record_now()).ai_flags() & 0x40u) != 0u &&
        native::core_chance_in_1000(0x352) != 0) {
        return (native::core_chance_in_1000(0x1F4) != 0) ? 0x69 : 0x6A;
    }

    if (native::core_chance_in_1000(0x190) != 0) {
        s16 candidates[16];
        s32 k = 0;
        u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
        s32 move_list = nm::view::AiRecordView(ai).move_list();
        for (s32 j = 0; j < row_count; ++j) {
            u32 entry = rows + (u32)(j * 4);
            s16 move_idx = *P<s16>(entry);
            if ((*P<s32>((u32)(move_list + move_idx * 0x24 + 0x20)) & 0x8000) != 0) {
                candidates[k++] = nm::view::AiPlanEntryView(entry).w2();
            }
        }
        if (k > 0) {
            s32 rnd = native::math_random_0_to_999();
            return (s32)candidates[LIFT_REM(rnd, k)];
        }
    }

    s32 rnd2 = native::math_random_0_to_999();
    return (s32)*P<s16>(rows + (u32)(LIFT_REM(rnd2, row_count) * 4) + 2u);
}

// func_80132C30 (track_mash_presses)
// Button-mash tracker for one wrestler. Mode 0 resets, mode 2 just counts presses, mode 3 returns the
// count, and mode 1 counts spaced presses toward a threshold that depends on his state (and on the pin
// count clock while being pinned); returns 1, 3 or 4 when the threshold is met, 2 while still short.
s32 gcf_track_mash_presses(P<void> wrestler, s32 buttons, s32 mode, s32 arg3) {
    s32 threshold = arg3;
    s32 slot = nm::view::WrestlerView(wrestler).slot();
    u32 slot_off = (u32)(slot * 4);

    if (mode == 0) {
        *P<s32>(nm::addr::mash_presses + slot_off) = 0;
        *P<s32>(nm::addr::mash_counts + slot_off) = 0;
        *P<s32>(nm::addr::mash_steps_since + slot_off) = 2;
        return 0;
    }

    if (mode == 2) {
        if ((buttons & 0xC030) != 0) {
            *P<s32>(nm::addr::mash_counts + slot_off) = *P<s32>(nm::addr::mash_counts + slot_off) + 1;
            return 2;
        }
        return 0;
    }

    if (mode == 3) {
        return *P<s32>(nm::addr::mash_counts + slot_off);
    }

    if (mode != 1) {
        return 0;
    }

    s32 steps = *P<s32>(nm::addr::mash_steps_since + slot_off);
    if (steps < 2) {
        *P<s32>(nm::addr::mash_steps_since + slot_off) = steps + 1;
        return 0;
    }

    if ((buttons & 0xC030) == 0) {
        return 0;
    }

    *P<s32>(nm::addr::mash_steps_since + slot_off) = 0;
    *P<s32>(nm::addr::mash_presses + slot_off) = *P<s32>(nm::addr::mash_presses + slot_off) + 1;
    s32 state = nm::view::WrestlerView(wrestler).state();

    if (state == 0x47) {
        threshold = 8;
    } else if (state == 0x45 || state == 0x4B) {
        u32 clock_off = (u32)(slot * 12);
        s32 sec = *P<s32>(nm::addr::pin_count_clock_seconds + clock_off);
        if (sec == 0) {
            threshold = 2;
        } else if (sec == 1) {
            threshold = 1;
        } else if (sec == 2) {
            s32 sub = *P<s32>(nm::addr::pin_count_clock_sub_steps + clock_off);
            threshold = -((sub >= 0x10) ? 1 : 0);
        }
    } else {
        threshold = 4;
    }

    if (*P<s32>(nm::addr::mash_presses + slot_off) < threshold) {
        return 2;
    }
    *P<s32>(nm::addr::mash_presses + slot_off) = 0;
    if (threshold == 0) {
        return 3;
    } else if (threshold == -1) {
        return 4;
    }
    return 1;
}

// func_800DF744 (load_wanted_pictures)
// Loads any pictures that have been requested but not yet read: sprite cache entries, VS backdrop
// tiles and streamed picture slots.
void gcf_load_wanted_pictures(void) {
    for (s32 i = 0; i < 0x80; ++i) {
        const nm::view::SpriteCacheEntryView sc(nm::addr::sprite_cache_entries + static_cast<u32>(i * 0x10));
        s32 file = sc.file();
        if (file == -1 || (sc.flags() & 1) == 0) {
            continue;
        }
        nm::FileInfo info = native::files_info_native(static_cast<u32>(file));
        if (static_cast<u32>(P<void>(sc.picture()).a) != 0u) {
            continue;
        }
        s32 blk = static_cast<s32>(native::mem_heap_alloc(info.size).a);
        sc.picture() = P<void>(static_cast<u32>(blk));
        if (blk == 0) {
            break;
        }
        nm::FileInfo rd = native::files_read_native(sc.file(), blk);
        if (rd.size == 0) {
            break;
        }
        sc.flags() = sc.flags() & ~1;
    }

    s32 tile_off = 0x20;
    for (s32 j = 0; j < 0x28; ++j, tile_off += 0x3C0) {
        u32 file_addr = nm::addr::vs_backdrop_tile_files + (u32)(j * 0x10);
        u32 flags_addr = nm::addr::vs_backdrop_tile_flags + (u32)(j * 0x10);
        if (*P<s32>(file_addr) == -1 || (*P<s32>(flags_addr) & 1) == 0) {
            continue;
        }
        s32 base = nm::vs_tile_buffer();
        *P<s32>(flags_addr - 8u) = (j != 0) ? (base + tile_off) : base;
        nm::FileInfo rd = native::files_read_native((s32)nm::view::PartPicTripleView(file_addr).p1(), *P<s32>(flags_addr - 8u));
        if (rd.size == 0) {
            break;
        }
        *P<s32>(flags_addr) = *P<s32>(flags_addr) & ~1;
    }

    s32 stream_off = 0;
    for (s32 k = 0; k < 0x12; ++k, stream_off += 0x830) {
        u32 file_addr = nm::addr::streamed_picture_slot_files + (u32)(k * 0x10);
        u32 flags_addr = nm::addr::streamed_picture_slot_flags + (u32)(k * 0x10);
        if (*P<s32>(file_addr) == -1 || (*P<s32>(flags_addr) & 1) == 0) {
            continue;
        }
        s32 base = nm::streamed_picture_buffer();
        *P<s32>(flags_addr - 8u) = (k != 0) ? (base + stream_off) : base;
        nm::FileInfo rd = native::files_read_native((s32)nm::view::PartPicTripleView(file_addr).p1(), *P<s32>(flags_addr - 8u));
        if (rd.size == 0) {
            break;
        }
        *P<s32>(flags_addr) = *P<s32>(flags_addr) & ~1;
    }
}

// func_80109980 (ai_plan_102_whip_c_right)
// CPU plan 0x66 (102): from a grapple, steers the stick toward the nearest ring side (adjusting toward
// the target if he blocks the way) and then holds that side with C-right pressed for the Irish whip;
// dropped when the grapple ends.
void gcf_ai_plan_102_whip_c_right(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();

    // Plan step 0: choose the stick/buttons.
    if (plan_step == 0) {
        s16 quad = nm::view::AiRecordView(ai).own_vector_quadrant();
        s32 cur_step = nm::view::AiRecordView(ai).plan_step();
        u16 stick = *P<u16>(nm::addr::side_stick_bits + (u32)(quad * 2));
        nm::view::AiRecordView(ai).plan_step() = cur_step + 1;
        nm::view::AiRecordView(ai).built_buttons() = stick;
        return;
    }

    // Plan step 1: set the pad input; choose the stick/buttons; may change plan.
    if (plan_step == 1) {
        s32 own_sit = nm::view::AiRecordView(ai).own_situation();
        if (own_sit != 0xD) {
            native::ai_set_plan(0);
            return;
        }
        u32 own = nm::ref<u32>(nm::addr::ai_wrestler_now);
        u16 built = nm::view::AiRecordView(ai).built_buttons();
        if ((built & nm::view::WrestlerView(own).apron_stick_bits()) != 0u) {
            nm::view::AiRecordView(ai).plan_step() = 2;
            return;
        }
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        s32 toward_tgt = built & nm::view::WrestlerView(tgt).apron_stick_bits();
        if (toward_tgt == 0) {
            nm::view::AiRecordView(ai).buttons_held() = built;
            return;
        }
        s16 quad = nm::view::AiRecordView(ai).own_vector_quadrant();
        if (quad == 0 || quad == 2) {
            u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
            u16 extra = (nm::ai_target_x() < nm::ai_own_x()) ? 0x100u : 0x200u;
            nm::view::AiRecordView(ai2).built_buttons() = (s16)(*P<u16>(nm::addr::side_stick_bits + (u32)(nm::view::AiRecordView(ai2).own_vector_quadrant() * 2)) | extra);
        } else if (quad == 1 || quad == 3) {
            u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
            u16 extra = (nm::ai_target_z() < nm::ai_own_z()) ? 0x800u : 0x400u;
            nm::view::AiRecordView(ai2).built_buttons() = (s16)(*P<u16>(nm::addr::side_stick_bits + (u32)(nm::view::AiRecordView(ai2).own_vector_quadrant() * 2)) | extra);
        } else {
        }
        return;
    }

    // Plan step 2: set the pad input; may change plan.
    if (plan_step == 2) {
        s32 own_sit = nm::view::AiRecordView(ai).own_situation();
        if (own_sit == 0xD) {
            s16 quad = nm::view::AiRecordView(ai).own_vector_quadrant();
            nm::view::AiRecordView(ai).buttons_held() = *P<u16>(nm::addr::side_stick_bits + (u32)(quad * 2));
            if ((nm::match_flags() & 0x10000) != 0) {
                nm::view::AiRecordView(ai).buttons_pressed() = 1;
            } else {
                nm::view::AiRecordView(ai).buttons_pressed() = 8;
            }
        } else {
            if (own_sit != 0x1C) {
                native::ai_set_plan(0);
            }
        }
        return;
    }

}

// func_800E947C (run_pak_notes_screen)
// Runs the Controller Pak notes screen: follows the pak's state (leaving to the problem screen on an
// error), moves the selection through the notes with up/down, starts the delete or exit sequence on A,
// and draws the note list.
void gcf_run_pak_notes_screen(void) {
    nm::pak_notes_pak() = 0;
    s32 st = native::core_find_game_note_locked(0);
    if (st != nm::pak_notes_state()) {
        native::util_empty_800E4BEC();
        nm::pak_notes_state() = st;
        if (st == 0xA || st == 3 || st == 4 || st == 0xB) {
            nm::front_end_sequence() = 0x47;
            nm::save_state() = -2;
            nm::front_end_timer() = 0;
            nm::save_request() = st | 0x100;
            return;
        }
        native::misc_free_pak_notes();
        native::glc_read_pak_notes(nm::pak_notes_pak());
        nm::save_request() = (native::util_pak_notes_used() != 0) ? 0 : -1;
    }

    u16 pressed = nm::pad_pressed();
    nm::message_shown() = 1;
    if ((pressed & 0x8000u) != 0u) {
        s32 req = nm::save_request();
        nm::yes_no_sound() = 0x405;
        if (req == -1) {
            nm::front_end_sequence() = 0x55;
            nm::front_end_timer() = 0;
        } else {
            nm::front_end_sequence() = (req == -2) ? 0x54 : 0x53;
            nm::yes_no_choice() = 1;
        }
    } else if ((pressed & 0x5000u) != 0u) {
        if (nm::save_request() != -1) {
            nm::yes_no_sound() = 0x406;
        }
        u16 held = nm::pad_held();
        nm::save_request() = -1;
        if ((held & 0x2000u) != 0u) {
            native::util_empty_800E4C60();
            native::misc_free_pak_notes();
            native::glc_read_pak_notes(nm::pak_notes_pak());
        } else if ((held & 0x20u) != 0u) {
            native::core_scramble_pak_id_area();
        }
    } else {
        u16 rep = nm::pad_repeat();
        if ((rep & 0x800u) != 0u) {
            s32 prev = nm::save_request();
            if (prev < 0) {
                s32 next = prev + 1;
                nm::save_request() = next;
                if (next == 0) {
                    if (native::util_pak_notes_used() == 0) {
                        nm::save_request() = -2;
                    } else {
                        nm::save_request() = native::util_pak_notes_used() - 1;
                    }
                }
            } else {
                s32 next = prev - 1;
                nm::save_request() = (next < 0) ? -2 : next;
                s32 used = native::util_pak_notes_used();
                if (nm::save_request() >= used) {
                    nm::save_request() = native::util_pak_notes_used() - 1;
                }
            }
            if (prev != nm::save_request()) {
                nm::yes_no_sound() = 0x401;
            }
        } else if ((rep & 0x400u) != 0u) {
            s32 prev = nm::save_request();
            if (prev < 0) {
                s32 next = prev - 1;
                nm::save_request() = next;
                if (next == -3) {
                    nm::save_request() = (native::util_pak_notes_used() != 0) ? 0 : -1;
                }
            } else {
                nm::save_request() = prev + 1;
                if (nm::save_request() >= native::util_pak_notes_used()) {
                    nm::save_request() = -1;
                }
            }
            if (prev != nm::save_request()) {
                nm::yes_no_sound() = 0x401;
            }
        }
    }

    native::caa_draw_pak_notes_list(static_cast<s32>(nm::front_end_timer() & 6));
}

// func_8010ED30 (wrestler_state_52_seated_in_corner)
// Wrestler state 52 (seated in the corner): computes his down time, sits him at the corner spot facing
// out, then waits while the timer counts down (mashing shortens it) and stands him up when it ends or
// the match is being faded out.
void gcf_wrestler_state_52_seated_in_corner(P<void> step, s32 arg3) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(w).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    // Phase 3: handle the end of the animation.
    if (phase == 3) {
        native::maf_on_animation_ending((s32)step.a, 0);
        return;
    }

    if (phase < 0 || phase > 3) {
        return;
    }

    // Phase 0: set the down time.
    if (phase == 0) {
        s32 down_time = native::gce_compute_down_time((s32)w, 0, 7, arg3);
        nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).down_timer() = (s16)down_time;
        u32 w1 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(w1).roll_factor() = 0u;
        native::gcf_track_mash_presses(P<void>((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0, 0, 0);
        u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(w3).phase() + 1;
        nm::view::WrestlerView(w3).phase() = next_phase;
        w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    }

    if (phase == 0 || phase == 1) {
        s16 corner = nm::view::WrestlerView(w).corner();
        u32 off = (u32)(corner * 0xC);
        nm::view::WrestlerView(w).x_bits() = *P<s32>(nm::addr::seated_corner_spot_x + off);
        nm::view::WrestlerView(w).y_bits() = *P<s32>(nm::addr::seated_corner_spot_y + off);
        nm::view::WrestlerView(w).z_bits() = *P<s32>(nm::addr::seated_corner_spot_z + off);
        u32 w4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 new_facing = *P<s32>(nm::addr::corner_angles_2 + (u32)(nm::view::WrestlerView(w4).corner() * 4));
        nm::view::WrestlerView(w4).facing() = new_facing;
        native::ama_start_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x2F2C, 0);
        u32 w6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(w6).roll_factor() = (u8)(static_cast<u8>(nm::view::WrestlerView(w6).roll_factor()) + 1u);
        u32 w7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(w7).phase() = nm::view::WrestlerView(w7).phase() + 1;
    }

    u32 w8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(w8).posture() = (u8)(nm::view::WrestlerView(w8).posture() | 8u);
    s32 fade_bit6 = nm::match_fade_flags() & 0x40;
    bool stand_up = false;
    u32 w11 = 0;
    if (fade_bit6 != 0) {
        w11 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 mf_bit2 = nm::view::WrestlerView(w11).match_flags() & 4;
        if (mf_bit2 != 0) {
            stand_up = true;
        }
    }
    if (!stand_up) {
        if (native::core_count_down_timer_mashing(P<void>((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a)), (s32)nm::view::StepContextView(step).controls_pressed(), 0) != 0) {
            s32 taunt = nm::view::StepContextView(step).taunt_input();
            if (taunt != 0) {
                u32 w9 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(w9).down_timer() = 0;
            } else {
                w11 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                stand_up = true;
            }
        }
    }
    if (stand_up) {
        native::ama_start_animation((s32)w11, 0x2F31, 2);
        u32 w10 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(w10).phase() + 1;
        nm::view::WrestlerView(w10).phase() = next_phase;
    }
}

// func_80139F10 (check_dive_contact)
// Checks a dive for contact using the strike kind that goes with the diver's move. Hitting a man who
// does not meet the dive lands the move and sets the hit flag; hitting a match object knocks it away.
// Returns 1 on either, 0 on a miss.
s32 gcf_check_dive_contact(P<void> diver, P<void> target, s32 radius) {
    s32 kind = radius;
    switch (nm::view::WrestlerView(diver.a).move_index()) {
    case 0x3D: kind = 0x1F; break;
    case 0x4B: kind = 0x1C; break;
    case 0x109:
    case 0x10A: kind = 0xC; break;
    case 0x10C: kind = 5; break;
    case 0x10D: kind = 6; break;
    case 0x10E: kind = 7; break;
    case 0x10F:
    case 0x110: kind = 8; break;
    case 0x111:
    case 0x113: kind = 0xA; break;
    case 0x112: kind = 0xB; break;
    case 0x116: kind = 9; break;
    case 0x119: kind = 0x10; break;
    default: break;
    }

    s32 hit;
    if (kind == 0xB) {
        const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
        u16 f80 = nm::view::WrestlerView(target).flags_80();
        if ((f80 & 0xC0u) != 0u) {
            s32 tslot = nm::view::WrestlerView(target).target_slot();
            nm::view::WrestlerView(target).flags_80() = static_cast<u16>(f80 | 8u);
            wrestlers[tslot].flags_80() = static_cast<u16>(wrestlers[tslot].flags_80() | 8u);
            hit = native::gla_find_strike_target(P<void>((s32)diver.a), 0, 0xB);
            s32 tslot2 = nm::view::WrestlerView(target).target_slot();
            nm::view::WrestlerView(target).flags_80() = static_cast<u16>(nm::view::WrestlerView(target).flags_80() & 0xFFF7u);
            wrestlers[tslot2].flags_80() = static_cast<u16>(wrestlers[tslot2].flags_80() & 0xFFF7u);
        } else {
            hit = native::gla_find_strike_target(P<void>((s32)diver.a), 0, kind);
        }
    } else {
        hit = native::gla_find_strike_target(P<void>((s32)diver.a), 0, kind);
    }

    if (hit == -1) {
        return 0;
    }

    if (hit < 0x64) {
        u32 off = (u32)(hit * 0x358);
        u32 victim = nm::addr::wrestler_records + off;
        if (native::glc_man_meets_dive((s32)victim, (s32)diver.a) == 0) {
            native::htm_dive_lands_on_man(P<void>((s32)diver.a), (s32)victim);
            nm::view::WrestlerView(diver.a).dive_flags() = (u8)(nm::view::WrestlerView(diver.a).dive_flags() | 8u);
            return 1;
        }
        return 0;
    }
    s32 ang = native::math_angle_to((s32)(diver.a + 0x120u), (s32)(nm::addr::match_object_x_by_target + (u32)(hit * 0xB4)));
    const nm::Vec3f knock_dir = native::math_vector_from_angle_native(ang, 1.0f);
    native::gwm_knock_match_object_vec(hit - 0x64, 3u, knock_dir, 0);
    return 1;
}

// func_80105D14 (ai_plan_61_go_tag_partner)
// CPU plan 0x3D (61): walks toward its partner on the apron and presses the tag button when close;
// dropped if the partner is not available, and a close opponent may trigger a reversal plan instead.
void gcf_ai_plan_61_go_tag_partner(void) {
    u32 partner = nm::ref<u32>(nm::addr::ai_partner_now);
    s32 legal_bit = nm::view::WrestlerView(partner).control_flags() & 0x10;
    if (legal_bit != 0 || native::pmc_non_legal_man_free_to_act((s32)nm::view::WrestlerView(partner).slot()) != 0) {
        native::ai_set_plan(0);
        return;
    }

    u32 partner2 = nm::ref<u32>(nm::addr::ai_partner_now);
    s32 on_apron = nm::view::WrestlerView(partner2).area_bits() & 2;
    if (on_apron == 0) {
        native::ai_set_plan(0);
        return;
    }

    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();
    // Plan step 0: choose the stick/buttons.
    if (plan_step == 0) {
        u32 p = nm::ref<u32>(nm::addr::ai_partner_now);
        nm::view::AiRecordView(ai).step_counter() = 0x20;
        s32 dir = native::sh_direction_to((s32)nm::addr::ai_own_x, (s32)(p + 0x120u));
        u32 ai4 = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(ai4).built_buttons() = *P<u16>(nm::addr::direction_stick_bits + (u32)(dir * 2));
        s32 next_step = nm::view::AiRecordView(ai4).plan_step() + 1;
        nm::view::AiRecordView(ai4).plan_step() = next_step;
        return;
    }

    if (plan_step != 1) {
        return;
    }

    f32 est = nm::view::AiRecordView(ai).estimate_of_68();
    u16 built = nm::view::AiRecordView(ai).built_buttons();
    nm::view::AiRecordView(ai).buttons_held() = built;

    if ((f64)est < nm::f64_160_40() && native::core_chance_in_1000(nm::view::AiRecordView(ai).skill_chance()) != 0) {
        u32 ai_cur = nm::ref<u32>(nm::addr::ai_record_now);
        s32 tgt_sit = nm::view::AiRecordView(ai_cur).target_situation();
        if ((tgt_sit == 8 || tgt_sit == 0xB) && native::ai_pick_reversal_plan() != 0) {
            return;
        }
    }

    u32 ai3 = nm::ref<u32>(nm::addr::ai_record_now);
    s32 next_cnt = nm::view::AiRecordView(ai3).step_counter() - 1;
    nm::view::AiRecordView(ai3).step_counter() = next_cnt;
    if (next_cnt > 0) {
        f32 dist = native::math_distance_xz((s32)nm::addr::ai_own_x, (s32)(nm::ref<u32>(nm::addr::ai_partner_now) + 0x120u));
        if ((f64)dist < nm::f64_80()) {
            s32 pst = nm::view::WrestlerView(nm::ai_partner_now()).state();
            if (pst == 1 || pst == 0x95) {
                nm::view::AiRecordView(nm::ai_record_now()).buttons_pressed() = 8;
            } else {
                native::ai_set_plan(0);
                return;
            }
        }
    } else {
        nm::view::AiRecordView(ai3).plan_step() = 0;
    }

    s32 own_st = nm::view::WrestlerView(nm::ai_wrestler_now()).state();
    if (own_st != 1) {
        native::ai_set_plan(0);
    }
}

// func_800E6638 (wrestler_state_23_staggered_into_ropes)
// Wrestler state 23 (staggered into the ropes): slides into place with the stagger animation, hangs on
// the ropes while his down time counts off (mashing helps), then takes the move's damage and recovers.
void gcf_wrestler_state_23_staggered_into_ropes(P<void> step, s32 arg3) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(w).phase());
    if (phase >= 8u) {
        return;
    }

    auto inc_phase = [&]() {
        s32 next_phase = nm::view::WrestlerView(w).phase() + 1;
        nm::view::WrestlerView(w).phase() = next_phase;
    };

    switch (phase) {
    // Phase 0: start the animation.
    case 0:
        native::glc2_start_placement_slide((s32)w, 0, 0);
        native::ama_start_animation((s32)w, 0x2F73, 2);
        inc_phase();
        [[fallthrough]];
    case 1: {
        native::chs_step_timed_slide((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0);
        s16 frames = nm::view::WrestlerView(w).anim_frames_left();
        if (frames <= 0) {
            native::eng_set_phase((s32)w, 2);
        }
        break;
    }
    // Phase 2: set the down time.
    case 2: {
        s32 dt = native::gce_compute_down_time((s32)w, 0, 9, arg3);
        nm::view::WrestlerView(w).down_timer() = (s16)dt;
        nm::view::WrestlerView(w).roll_factor() = 0u;
        native::gcf_track_mash_presses(P<void>(w), 0, 0, 0);
        inc_phase();
        [[fallthrough]];
    }
    // Phase 3: start the animation.
    case 3:
        native::ama_start_animation((s32)w, 0x2F74, 3);
        nm::view::WrestlerView(w).roll_factor() = (u8)(static_cast<u8>(nm::view::WrestlerView(w).roll_factor()) + 1u);
        nm::view::WrestlerView(w).phase() = nm::view::WrestlerView(w).phase() + 1;
        [[fallthrough]];
    // Phase 4: count the down time.
    case 4: {
        nm::view::WrestlerView(w).posture() = (u8)(nm::view::WrestlerView(w).posture() | 0x10u);
        s32 fade6 = nm::match_fade_flags() & 0x40;
        bool advance = false;
        if (fade6 != 0) {
            s32 mf2 = nm::view::WrestlerView(w).match_flags() & 4;
            advance = (mf2 != 0);
        }
        if (!advance) {
            if (native::core_count_down_timer_mashing(P<void>(w), (s32)nm::view::StepContextView(step).controls_pressed(), 0) != 0) {
                s32 taunt = nm::view::StepContextView(step).taunt_input();
                if (taunt != 0) {
                    nm::view::WrestlerView(w).down_timer() = 0;
                } else {
                    advance = true;
                }
            }
        }
        if (advance) {
            inc_phase();
        }
        break;
    }
    // Phase 5: start the animation; handle the end of the animation.
    case 5:
        native::ama_start_animation((s32)w, 0x2F75, 3);
        native::maf_on_animation_ending((s32)step.a, 0);
        break;
    // Phase 6: start the animation.
    case 6:
        native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), (s32)w);
        native::ama_start_animation((s32)w, 0x2F76, 2);
        inc_phase();
        break;
    case 7: {
        s16 frames = nm::view::WrestlerView(w).anim_frames_left();
        if (frames <= 0) {
            native::eng_set_phase((s32)w, 3);
        }
        break;
    }
    default:
        break;
    }
}

// func_800EAEDC (wrestler_state_159_hop_over_lying_man)
// Wrestler state 159 (hopping over a lying man): plays the hop (extending the lying man's down time),
// then either carries on running if run is still held or settles into the walk-out animation.
void gcf_wrestler_state_159_hop_over_lying_man(P<void> step) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(w).flags_80() = (u16)(nm::view::WrestlerView(w).flags_80() | 0x20u);

    u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(w2).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    auto advance_phase = [&]() {
        u32 rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(rec).phase() + 1;
        nm::view::WrestlerView(rec).phase() = next_phase;
    };

    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    // Phase 0: start the animation.
    if (phase == 0) {
        native::ama_start_animation((s32)w2, 0x2ECC, 3);
        u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        const auto hopped = wrestlers[nm::view::WrestlerView(w3).last_hopped()];
        if ((hopped.state_counter() & 2u) == 0u) {
            const s32 added = static_cast<s32>(static_cast<u16>(hopped.down_timer())) +
                              static_cast<s32>(nm::view::WrestlerView(w3).anim_param());
            hopped.down_timer() = static_cast<s16>(added);
        }
        advance_phase();
    // Phase 1: start the animation; may change state.
    } else if (phase == 1) {
        s32 hit = native::pmc_probe_contact_moved_by((s32)w2, 0, -1);
        if (hit != -1) {
            if (hit < 0x64) {
                if ((wrestlers[hit].flags_80() & 8u) == 0u) {
                    native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
                }
            } else {
                native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
            }
        }
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s16 frames = nm::view::WrestlerView(cur).anim_frames_left();
        if (frames <= 0) {
            native::wrs_finish_animation_file((s32)cur);
            s32 run_held = nm::view::StepContextView(step).controls_held() & 4;
            if (run_held != 0) {
                s32 file = native::cfg_pick_movement_file((s32)step.a, 5, 0);
                native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 3);
                native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 3);
                nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).phase() = 2;
                u32 w6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 tie = nm::view::WrestlerView(w6).tie_up_bits() & 0xFD;
                nm::view::WrestlerView(w6).tie_up_bits() = (u8)tie;
            } else {
                s32 file = native::cfg_pick_movement_file((s32)step.a, 6, 0);
                native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 1);
                advance_phase();
            }
        }
    // Phase 2: handle the end of the animation.
    } else if (phase == 2) {
        native::wh_find_touching_wrestler((s32)w2, 0x41400000);
        native::maf_on_animation_ending((s32)step.a, 0);
    } else {
    }

    native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x3F800000, 0, 2);
}

// func_800FEC98 (ai_plan_9_strike_combo)
// CPU plan 9: presses strike, then chooses the next strike buttons (or the weapon swing when armed)
// and repeats; afterwards it may switch to a running attack if the target has backed off, otherwise
// the plan ends.
void gcf_ai_plan_9_strike_combo(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();
    s32 step_lt_2 = (plan_step < 2) ? 1 : 0;

    // Plan step 0: set the pad input.
    if (plan_step == 0) {
        nm::view::AiRecordView(ai).buttons_held() = 0x4000u;
        s32 next_step = nm::view::AiRecordView(ai).plan_step() + 1;
        nm::view::AiRecordView(ai).plan_step() = next_step;
        return;
    }

    // Plan step 1: set the pad input; choose the stick/buttons; may change plan.
    if (plan_step == 1) {
        if (nm::view::AiRecordView(ai).own_situation() != 8) {
            native::ai_set_plan(0);
            return;
        }
        if ((nm::view::AiRecordView(ai).place_bits() & 0x80u) != 0u) {
            nm::view::AiRecordView(ai).built_buttons() = 0x4000u;
        } else {
            u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
            s16 slot = nm::view::WrestlerView(w).slot();
            s8 pref = *P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)slot);
            if (pref == 0 && (nm::view::WrestlerView(w).held_flags() & 1u) != 0u) {
                nm::view::AiRecordView(ai).buttons_held() = ((nm::match_rules() & 0x2000) != 0) ? 0x10u : 0x4000u;
            } else {
                s32 flags = 1;
                if (pref == 0) {
                    s32 fbit1 = nm::view::AiRecordView(ai).ai_flags() & 2;
                    if (fbit1 != 0) {
                        flags = 2;
                    }
                }
                s32 btns = static_cast<s32>(native::maf_ai_pick_strike_buttons(flags, 1, 0));
                nm::view::AiRecordView(nm::ai_record_now()).built_buttons() = (u16)btns;
            }
        }
        u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 cur_step = nm::view::AiRecordView(ai2).plan_step();
        nm::view::AiRecordView(ai2).buttons_held() = nm::view::AiRecordView(ai2).built_buttons();
        nm::view::AiRecordView(ai2).plan_step() = cur_step + 1;
        return;
    }

    if (step_lt_2 == 0) {
        // Plan step 2: set the pad input; roll a chance; may change plan.
        if (plan_step == 2) {
            s32 own_sit = nm::view::AiRecordView(ai).own_situation();
            if (own_sit == 1) {
                s32 tgt_sit = nm::view::AiRecordView(ai).target_situation();
                s32 lt17 = (tgt_sit < 0x11) ? 1 : 0;
                if (tgt_sit < 0x13 && lt17 == 0) {
                    if (nm::f64_170_26() < (f64)nm::view::AiRecordView(ai).estimate_of_68() &&
                        native::core_chance_in_1000(0x1F4) != 0) {
                        native::gcf_ai_choose_running_attack_plan(1);
                    }
                } else {
                    native::ai_set_plan(0);
                }
            } else if (own_sit == 8) {
                s32 st = nm::view::WrestlerView(nm::ai_wrestler_now()).state();
                if (st == 0x22) {
                    u16 built = nm::view::AiRecordView(ai).built_buttons();
                    nm::view::AiRecordView(ai).buttons_held() = built;
                }
            } else {
                native::ai_set_plan(0);
            }
        }
    }
}

// func_801203D0 (may_enter_ring)
// Whether a wrestler outside may enter the ring now, by match type: always for free-for-all style
// flags, by run-in/tag rules in multi-man and tag matches. Returns 1 if allowed.
s32 gcf_may_enter_ring(P<void> wrestler) {
    s32 count = nm_slot_count();
    s32 mf = nm::match_flags();
    if ((mf & 0xC000) != 0) {
        const auto wv = nm::view::WrestlerView(wrestler);
        if ((wv.control_flags() & 0x14u) != 0u) return 1;
        return native::logic_rr_revenge_may_enter(static_cast<s32>(wv.slot())) ? 1 : 0;
    }

    // Multi-man types: count the others already coming in, then apply the control-flag rules.
    if ((mf & 0x21000) != 0) {
        const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
        s32 found = 0;
        s32 i = 0;
        do {
            const auto cur = wrestlers[i];
            if (cur.superstar_s() != -1) {
                const u8 cf = cur.control_flags();
                if ((cf & 0x10u) == 0u) {
                    if ((cf & 2u) != 0u) {
                        found += ((cur.run_in_bits() & 2u) != 0u) ? 1 : 0;
                    }
                } else {
                    found += ((cur.area_bits() & 4u) != 0u) ? 1 : 0;
                }
            }
            i += 1;
        } while (i < count);

        s32 any_found = (found != 0) ? 1 : 0;
        bool allow = false;
        if ((nm::view::WrestlerView(wrestler).control_flags() & 1u) != 0u &&
            (((nm::view::WrestlerView(wrestler).tag_bits() & 0xC0u) != 0u) || any_found != 0)) {
            allow = true;
        }
        if (!allow && (nm::view::WrestlerView(wrestler).control_flags() & 2u) != 0u) {
            if ((nm::view::WrestlerView(wrestler).run_in_bits() & 2u) != 0u) {
                allow = true;
            } else {
                if (((nm::view::WrestlerView(wrestler).tag_bits() & 0xC0u) != 0u) || any_found != 0) {
                    allow = true;
                }
            }
        }
        if (!allow && (nm::view::WrestlerView(wrestler).control_flags() & 0x14u) != 0u) {
            allow = true;
        }
        if (allow) {
            return 1;
        }
    }

    // Tag matches: the legal man, a man already inside, or one passed by the tag entry check.
    if ((nm::match_flags() & 0x2000) == 0) {
        return 0;
    }

    if ((nm::view::WrestlerView(wrestler).control_flags() & 0x10u) != 0u) {
        return 1;
    }

    if ((nm::view::WrestlerView(wrestler).area_bits() & 4u) != 0u) {
        if (nm::view::WrestlerView(wrestler).state() != 3) {
            return 1;
        }
    }
    return native::brc_tag_man_entry_check(P<void>((s32)wrestler.a)) != 0 ? 1 : 0;
}

// func_80122B6C (wrestler_state_26_running_corner_attack)
// Wrestler state 26 (running corner attack): places him at the corner spot with move 0xCF and its
// animation, turns him toward the target, applies the strike when a target is in reach and ends with
// the animation.
void gcf_wrestler_state_26_running_corner_attack(P<void> step) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(w).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    auto advance_phase = [&]() {
        u32 rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(rec).phase() + 1;
        nm::view::WrestlerView(rec).phase() = next_phase;
    };

    // Phase 0: set the move; start the animation.
    if (phase == 0) {
        s16 corner = nm::view::WrestlerView(w).corner();
        native::brc_place_at_fixed_spot((s32)w, (s32)corner, 0);
        u32 w6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::gameplay_wrestler_set_move((s32)w6, (s32)nm::view::WrestlerView(w6).slot(), 0xCF);
        s32 file = native::movex_anim((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0);
        native::ama_start_animation((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), file, 2);
        advance_phase();
        return;
    }

    if (phase == 1) {
        u32 mv = static_cast<u32>(P<void>(nm::view::WrestlerView(w).move_record()).a);
        s32 corner_off = (s32)nm::view::WrestlerView(w).corner() * 4;
        s32 target_angle = ((nm::view::MoveRecordView(mv).flags() & 0x100000) != 0)
                               ? *P<s32>(nm::addr::corner_angles + (u32)corner_off)
                               : *P<s32>(nm::addr::corner_angles_2 + (u32)corner_off);
        if (native::pmc_turn_toward((s32)w, target_angle, 0x155, 0) != 0) {
            advance_phase();
        }
        return;
    }

    if (phase != 2 && phase != 3) {
        return;
    }

    // Phase 2: apply the strike.
    if (phase == 2) {
        s32 slot = nm::view::StepContextView(step).slot();
        u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 mask = ~*P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot * 4));
        nm::scene_word() = nm::scene_word() & mask;
        s32 tgt = native::gla_find_strike_target((s32)w2, 0, 1);
        if (tgt != -1) {
            u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(w3).phase() + 1;
            nm::view::WrestlerView(w3).phase() = next_phase;
            native::glb_apply_strike_to_target((s32)static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), tgt, 0x8000);
        }
    }

    u32 w5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 mv_bit14 = nm::view::MoveRecordView(nm::view::WrestlerView(w5).move_record()).flags() & 0x4000;
    if (mv_bit14 != 0) {
        s32 past_end = ((s32)nm::view::WrestlerView(w5).window_end_frame() < (s32)nm::view::WrestlerView(w5).anim_frame()) ? 1 : 0;
        if (past_end == 0) {
            u16 nf = (u16)(nm::view::WrestlerView(w5).flags_8a() | 0x40u);
            nm::view::WrestlerView(w5).flags_8a() = nf;
        }
    }
    native::maf_on_animation_ending((s32)step.a, 0x400);
}

// func_80130B38 (start_league_playoff)
// Starts a league playoff: keeps only the entrants whose standing matches the requested group (single
// picks or tag pairs), marks the match type as a playoff and starts the tournament or match.
s32 gcf_start_league_playoff(P<u8> standings) {
    u8 buf[0x258]{};
    auto copy_from_rdram = [&](u32 src, u32 dst_off) {
        for (u32 k = 0; k < 0xCu; ++k) {
            buf[dst_off + k] = *P<u8>(src + k);
        }
    };
    auto copy_to_rdram = [&](u32 src_off, u32 dst) {
        for (u32 k = 0; k < 0xCu; ++k) {
            *P<u8>(dst + k) = buf[src_off + k];
        }
    };
    s32 kept = 0;

    // Gather the kept entrants' picks into a temporary buffer.
    if (nm::entrant_count() > 0) {
        u32 st_ptr = standings.a;
        u32 entry_ptr = standings.a + 1u;
        u32 dst_pair = 0u;
        u32 dst_single = 0u;
        s32 second_off = 0xC;
        s32 i = 0;
        do {
            s32 req = nm::save_request();
            bool keep = false;
            if (req == -1) {
                keep = (*P<u8>(st_ptr) == 1u);
            } else if (req == -2) {
                keep = (*P<u8>(st_ptr) == 2u);
            }
            if (keep) {
                s32 is_single = nm::match_type() & 1;
                u32 src;
                u32 dst = dst_single;
                if (is_single != 0) {
                    u8 ent = *P<u8>(entry_ptr);
                    src = nm::addr::select_picks + (u32)ent * 0xCu;
                } else {
                    u8 ent = *P<u8>(entry_ptr);
                    copy_from_rdram(nm::addr::select_picks + (u32)ent * 0x18u, dst_pair);
                    u8 ent2 = *P<u8>(entry_ptr);
                    dst = (u32)second_off;
                    src = nm::addr::select_pick_1 + (u32)ent2 * 0x18u;
                }
                second_off += 0x18;
                copy_from_rdram(src, dst);
                dst_pair += 0x18u;
                dst_single += 0xCu;
                kept += 1;
            }
            i += 1;
            entry_ptr += 2u;
            st_ptr += 2u;
        } while (i < (s32)nm::entrant_count());
    }

    s32 mt = nm::match_type();
    nm::entrant_count() = (s16)kept;
    nm::match_type() = mt | 0x80000;

    // Write them back as the new entrant list.
    if (kept > 0) {
        u32 dst_b = nm::addr::select_pick_1;
        u32 dst_a = nm::addr::select_picks;
        u32 dst_single = nm::addr::select_picks;
        u32 src_pair = 0u;
        u32 src_single = 0u;
        s32 second_off = 0xC;
        for (s32 j = 0; j < kept; ++j) {
            s32 is_single = nm::match_type() & 1;
            u32 src = src_single;
            u32 dst;
            if (is_single != 0) {
                dst = dst_single;
            } else {
                copy_to_rdram(src_pair, dst_a);
                src = (u32)second_off;
                dst = dst_b;
            }
            copy_to_rdram(src, dst);
            dst_b += 0x18u;
            second_off += 0x18;
            dst_a += 0x18u;
            src_pair += 0x18u;
            dst_single += 0xCu;
            src_single += 0xCu;
        }
    }

    return native::menu_start_tournament_or_match();
}

// func_801362BC (superstar_in_saved_story)
// Checks where a wrestler is still in use - the saved story, the current picks and the saved card
// groups - lighting or greying the three warning widgets accordingly. Returns 1 if he is used
// anywhere.
s32 gcf_superstar_in_saved_story(s32 id) {
    u32 rec = (u32)native::save_saved_story_record();
    s32 found = 0;

    if (*P<u16>(rec) != 0u) {
        for (s32 i = 0; i < 8; ++i) {
            if ((s32)(*P<u16>(rec + 2u + (u32)(i * 2)) & 0xFFFu) == id) {
                found = 1;
                break;
            }
        }
        if (found == 0) {
            for (s32 j = 0; j < 0xA && found == 0; ++j) {
                u32 row = rec + 0x14u + (u32)(j * 0xA);
                for (s32 k = 0; k < 4; ++k) {
                    if ((s32)(*P<u16>(row + (u32)(k * 2)) & 0xFFFu) == id) {
                        found = 1;
                        break;
                    }
                }
            }
        }
    }

    s32 colour = ((found & 0xFF) != 0) ? -1 : -0x808081;
    native::gwm_menu_widget_command(1, 0x2C, 8, colour, 0, 0);

    s32 pick_count = ((static_cast<u8>(nm::menu_context()) & 2u) != 0u) ? ((s32)nm::entrant_count() * 2) : (s32)nm::entrant_count();
    bool in_picks = false;
    for (s32 i = 0; i < pick_count; ++i) {
        if ((s32)*P<s16>(nm::addr::select_picks + (u32)(i * 0xC)) == id) {
            in_picks = true;
            break;
        }
    }
    if (in_picks && pick_count != 0) {
        native::gwm_menu_widget_command(1, 0x2D, 8, -1, 0, 0);
        found = 1;
    } else {
        native::gwm_menu_widget_command(1, 0x2D, 8, -0x808081, 0, 0);
    }

    s32 group_count = (s32)nm::pak_menu_story_group_count();
    bool in_groups = false;
    for (s32 g = 0; g < group_count && !in_groups; ++g) {
        nm::view::PresetRecordView preset(nm::addr::card_entries + static_cast<u32>(g * 0x22));
        for (s32 m = 0; m < 4; ++m) {
            if ((s32)preset.superstar(static_cast<u32>(m)) == id) {
                in_groups = true;
                break;
            }
        }
    }
    if (in_groups) {
        native::gwm_menu_widget_command(1, 0x2E, 8, -1, 0, 0);
        found = 1;
    } else {
        native::gwm_menu_widget_command(1, 0x2E, 8, -0x808081, 0, 0);
    }
    return found;
}

// func_801333E4 (wrestler_state_135_grappled_from_outside)
// Wrestler state 135 (grappled from outside the ring): lines the pair up at ringside, then keeps them
// clear of walls until the animation ends.
void gcf_wrestler_state_135_grappled_from_outside(P<void> step) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(w).area_bits() = (u16)(nm::view::WrestlerView(w).area_bits() | 0x1000u);

    u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(w2).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    // Phase 2: keep clear of walls; handle the end of the animation.
    if (phase == 2) {
        u16 sc = nm::view::WrestlerView(w2).state_counter();
        if ((sc & 6u) == 0u) {
            s32 sc_bit0 = sc & 1;
            s32 wall_mask = 0;
            if (sc_bit0 == 0) {
                s32 ab_mask = nm::view::WrestlerView(w2).area_bits() & 0x3C0;
                if (ab_mask == 0) {
                    u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                    s32 zbit0 = nm::view::WrestlerView(tgt).zone_index() & 1;
                    wall_mask = (zbit0 != 0) ? 0xC00 : 0x300;
                }
            }
            native::ama_push_out_of_walls_with_partners(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 0, wall_mask);
        }

        s16 anim = nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).anim_file();
        s32 end_flags = 0x200;
        switch (anim) {
        case 0x2E73: end_flags = 0x24F; break;
        case 0x3271:
        case 0x3311: end_flags = 0x250; break;
        case 0x3273:
        case 0x3313: end_flags = 0x251; break;
        case 0x330F: end_flags = 0x25E; break;
        default: break;
        }
        native::maf_on_animation_ending((s32)step.a, end_flags & 0xFFFF);
        return;
    }

    if (phase != 0 && phase != 1) {
        return;
    }

    if (phase == 0) {
        native::gwm_place_ringside_grapple_pair((s32)step.a);
        u32 cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if ((nm::view::WrestlerView(cur).state_counter() & 6u) != 0u) {
            nm::view::WrestlerView(cur).area_bits() = 4u;
            cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        }
        s32 next_phase = nm::view::WrestlerView(cur).phase() + 1;
        nm::view::WrestlerView(cur).phase() = next_phase;
    } else {
    }

    if (native::gta_step_short_slide((s32)step.a) != 0) {
        u32 w5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(w5).phase() + 1;
        nm::view::WrestlerView(w5).phase() = next_phase;
    }
}

// func_800E7498 (wrestler_state_29_dodge_running_man)
// Wrestler state 29 (dodging a running man): plays one of two dodge animations; if a runner touches
// him inside the dodge window the runner is sent into state 0x1E, linked to this wrestler.
void gcf_wrestler_state_29_dodge_running_man(P<void> step) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u16 sc = nm::view::WrestlerView(w).state_counter();
    s32 phase = nm::view::WrestlerView(w).phase();
    u16 sc_cleared = sc & 0xFFFEu;
    nm::view::WrestlerView(w).state_counter() = sc_cleared;

    // Phase 0: start the animation.
    if (phase == 0) {
        u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 ab = nm::view::MatchInfoView(nm::view::WrestlerView(w2).match_info()).ability_bits();
        s32 alt = ((ab & 0x400000) != 0) ? (s32)(nm::view::StepContextView(step).controls_held() & 0xF00u) : (ab & 0x100000);
        s32 file = (alt != 0) ? 0x2EC8 : 0x2EC7;
        native::ama_start_animation((s32)w, file, 3);
        s32 next_phase = nm::view::WrestlerView(w).phase() + 1;
        nm::view::WrestlerView(w).phase() = next_phase;
        return;
    }

    if (phase != 1 && phase != 2) {
        return;
    }

    bool do_touch = false;
    bool check_end_window = true;
    s16 af = nm::view::WrestlerView(w).anim_frame();

    // Phase 1: may change state.
    if (phase == 1) {
        if ((s32)af >= (s32)nm::view::WrestlerView(w).window_start_frame()) {
            u16 sc_set = (u16)(sc_cleared | 1u);
            if ((s32)nm::view::WrestlerView(w).window_end_frame() < (s32)af) {
                do_touch = true;
                check_end_window = false;
            } else {
                nm::view::WrestlerView(w).state_counter() = sc_set;
                s32 hit = native::pmc_probe_contact_moved_by((s32)w, 0, -1);
                if (hit != -1) {
                    if (hit < 0x64) {
                        u32 other = nm::addr::wrestler_records + (u32)(hit * 0x358);
                        s32 ost = nm::view::WrestlerView(other).state();
                        if (ost == 3) {
                            if (nm::view::WrestlerView(other).phase() == 2) {
                                nm::view::WrestlerView(other).target_slot() = (s32)nm::view::WrestlerView(w).slot();
                                s32 own_slot = nm::view::WrestlerView(w).slot();
                                nm::view::WrestlerView(other).link_slot() = own_slot;
                                native::wh_change_state((s32)other, 0x1E);
                                s32 next_phase = nm::view::WrestlerView(w).phase() + 1;
                                nm::view::WrestlerView(w).phase() = next_phase;
                            }
                        } else {
                        }
                    } else {
                    }
                } else {
                }
                af = nm::view::WrestlerView(w).anim_frame();
            }
        }
    }

    if (check_end_window) {
        s32 past_end = ((s32)nm::view::WrestlerView(w).window_end_frame() < (s32)af) ? 1 : 0;
        do_touch = (past_end != 0);
    }
    if (do_touch) {
        native::wh_find_touching_wrestler((s32)w, 0x40800000);
    }
    native::eng_push_out_of_walls((s32)w, 0x40000000, 0, 0xFFFFE);
    native::maf_on_animation_ending((s32)step.a, 0);
}

// func_8013D5A0 (refresh_data_page)
// Moves the data page's grid cursor by the D-pad bits in `flags` (wrapping across its two halves and
// skipping unavailable entries), then updates the detail rows' labels and plays the tick sound when it
// moved.
s32 gcf_refresh_data_page(s32 flags) {
    u32 rows = static_cast<u32>(nm::data_page_rows());
    s32 cur_flags = flags;
    u16 row4_kind = nm::view::MenuRowView(rows)[4u].kind_data();
    u16 row_label = nm::view::MenuRowView(rows + (u32)row4_kind * 0x88u).label();
    u16 tab = nm::data_page_tab();
    s32 result = -1;
    s32 page_len = ((tab & 1u) != 0u) ? 0x12 : 7;
    s32 orig_a = nm::page_word_a();
    s32 orig_b = nm::page_word_b();

    for (;;) {
        if ((cur_flags & 0x800) != 0) {
            result = 0xD;
            nm::page_word_b() = nm::page_word_b() - 1;
        } else if ((cur_flags & 0x400) != 0) {
            result = 0xD;
            nm::page_word_b() = nm::page_word_b() + 1;
        } else if ((cur_flags & 0x100) != 0) {
            result = 0xD;
            nm::page_word_b() = nm::page_word_b() + 7;
        } else if ((cur_flags & 0x200) != 0) {
            result = 0xD;
            nm::page_word_b() = nm::page_word_b() - 7;
        }

        s32 wb = nm::page_word_b();
        if (wb < 0) {
            nm::page_word_b() = wb + page_len;
            nm::page_word_a() = nm::page_word_a() - 1;
        } else if (wb >= page_len) {
            nm::page_word_b() = wb - page_len;
            nm::page_word_a() = nm::page_word_a() + 1;
        }

        if (nm::page_word_a() >= 2) {
            nm::page_word_a() = 0;
        }
        if (nm::page_word_a() < 0) {
            nm::page_word_a() = 1;
        }

        s32 idx = nm::page_word_a() * page_len + nm::page_word_b();
        bool skip = false;
        if ((nm::data_page_tab() & 1u) == 0u && row_label != 0x631u) {
            if (native::hfs_title_state(idx, 1) != 0) {
                skip = true;
            }
        }
        if (!skip && nm::keyboard_mode() == idx) {
            skip = true;
        }
        if (skip) {
            if ((cur_flags & 0xC00) == 0) {
                if ((nm::page_word_b() % 7) >= 3) {
                    cur_flags |= 0x800;
                } else {
                    cur_flags |= 0x400;
                }
            }
            continue;
        }
        break;
    }

    s32 wa = nm::page_word_a();
    u16 moving = nm::data_page_tab();
    nm::data_page_cursor() = (s16)(wa + 6);
    if ((moving & 1u) == 0u) {
        nm::view::MenuRowView(nm::view::MenuRowView(rows)[8u].addr()).label() = (s16)(wa * 7 + 0x7800 + nm::page_word_b());
        if (nm::page_word_a() != 0) {
            nm::view::MenuRowView(rows)[8u].list_top() = 0;
        } else {
            nm::view::MenuRowView(rows)[8u].list_top() = (s16)native::hfs_title_state(nm::page_word_b(), 0);
        }
        nm::view::MenuRowView(nm::view::MenuRowView(rows)[9u].addr()).label() = (s16)(nm::page_word_a() * 7 + 0x7900 + nm::page_word_b());
    } else {
        s32 sid = nm::page_word_b() + ((wa != 0) ? 0xB01 : 0xA01);
        nm::view::MenuRowView(nm::view::MenuRowView(rows)[8u].addr()).label() = (s16)(native::roster_id_to_ord(sid) + 0x3100);
    }

    if (orig_a != nm::page_word_a() || orig_b != nm::page_word_b()) {
        nm::menu_sound() = 0x404;
    }
    return result;
}

// func_80113308 (wrestler_state_67_pinned_man)
// Wrestler state 67 (being pinned): follows the pinner's animation changes, and when the pin breaks
// keeps the pair clear of walls and puts them into states 0x44/0x45.
void gcf_wrestler_state_67_pinned_man(P<void> step) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(w).flags_80() = (u16)(nm::view::WrestlerView(w).flags_80() | 9u);

    u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(w2).phase());
    if (phase >= 5u) {
        return;
    }

    auto start_pin_anim = [&](u32 rec, s32 target_file, s32 mode) {
        native::ama_start_animation((s32)rec, static_cast<u32>(target_file + 1), mode);
        u32 w4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 next_phase = static_cast<u32>(nm::view::WrestlerView(w4).phase()) + 1u;
        nm::view::WrestlerView(w4).phase() = next_phase;
    };

    switch (phase) {
    case 0:
        native::wrs_advance_animation(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a));
        nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).phase() = static_cast<u32>(nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).phase()) + 1u;
        [[fallthrough]];
    case 1: {
        u32 rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u16 bf = nm::view::WrestlerView(rec).break_flags();
        s32 bf0 = bf & 1;
        if ((bf & 2u) != 0u) {
            native::eng_set_phase((s32)rec, 3);
        } else {
            if (bf0 != 0) {
                u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                start_pin_anim(rec, (s32)nm::view::WrestlerView(tgt).anim_file(), 6);
            }
        }
        break;
    }
    case 2: {
        u32 w5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s16 frames = nm::view::WrestlerView(w5).anim_frames_left();
        if (frames <= 0) {
            native::gta_apply_lying_end_pose((s32)w5);
            native::wrs_finish_animation_file(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
            native::eng_set_phase(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), -1);
        }
        break;
    }
    case 3: {
        u32 rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u16 bf = nm::view::WrestlerView(rec).break_flags();
        s32 bf0 = bf & 1;
        if ((bf & 2u) != 0u) {
            s32 mode = (bf0 != 0) ? 1 : 6;
            u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            start_pin_anim(rec, (s32)nm::view::WrestlerView(tgt).anim_file(), mode);
        } else {
        }
        break;
    }
    // Phase 4: keep clear of walls.
    case 4: {
        native::core_push_out_of_walls_carrying(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x40800000, 0xFFFFE);
        native::maf_break_backstage_object_at_impact(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        u32 w7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 bf2 = nm::view::WrestlerView(w7).break_flags() & 4;
        if (bf2 != 0) {
            native::awa_set_pair_states(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0x44, (s32)w7, 0x45);
        }
        break;
    }
    default:
        break;
    }
}

// func_80138588 (wrestler_state_149_tag_corner_wait)
// Wrestler state 149 (apron man at the tag corner): plays the reach animation, lets a tagged man step
// in when the button is pressed, otherwise turns back and returns to the apron stance (state 0xA).
void gcf_wrestler_state_149_tag_corner_wait(P<void> step) {
    native::phys_mark_tag_man_apron_bits(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(w).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    auto start_and_advance = [&](u32 rec, s32 file, s32 kind) {
        native::ama_start_animation((s32)rec, (u32)file, kind);
        u32 w5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(w5).phase() + 1;
        nm::view::WrestlerView(w5).phase() = next_phase;
    };

    if (phase == 0) {
        const s32 pslot = nm::view::WrestlerView(w).partner_slot_c();
        const u16 pflags = nm::view::WrestlerView(nm::addr::wrestler_records)[pslot].flags_80();
        start_and_advance(w, ((pflags & 8u) != 0u) ? 0x3278 : 0x3277, 2);
    // Phase 1: handle the end of the animation; may change state.
    } else if (phase == 1) {
        s32 bit3 = nm::view::StepContextView(step).controls_pressed() & 8;
        if (bit3 != 0) {
            u16 tb = nm::view::WrestlerView(w).tag_bits();
            s32 tb10 = tb & 0x400;
            if ((tb & 0xC0u) != 0u && tb10 == 0) {
                native::wh_change_state((s32)w, 1);
            } else {
                native::maf_on_animation_ending((s32)step.a, 0);
            }
        } else {
            native::maf_on_animation_ending((s32)step.a, 0);
        }
    } else if (phase == 2) {
        s32 corner_off = (s32)nm::view::WrestlerView(w).corner() * 4;
        s32 facing = nm::view::WrestlerView(w).facing();
        s32 corner_ang = *P<s32>(nm::addr::corner_angles_2 + (u32)corner_off);
        s32 diff = native::math_angle_difference(corner_ang, facing);
        s32 mag = native::math_iabs(diff);
        s32 near_ang = (mag < 0x400) ? 1 : 0;
        start_and_advance(static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a), (near_ang != 0) ? 0x3279 : 0x327A, 1);
    // Phase 3: start the animation; may change state.
    } else if (phase == 3) {
        nm::view::WrestlerView(w).area_bits() = (u16)(nm::view::WrestlerView(w).area_bits() | 0x800u);
        u32 w1 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(w1).slide_steps() = (u16)(static_cast<u16>(nm::view::WrestlerView(w1).slide_steps()) + 1u);
        if ((nm::view::StepContextView(step).controls_pressed() & 0x10u) != 0u) {
            u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(w2).tie_up_bits() = (u8)(nm::view::WrestlerView(w2).tie_up_bits() | 2u);
        }
        u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s16 frames = nm::view::WrestlerView(w3).anim_frames_left();
        if (frames <= 0) {
            native::ama_start_animation((s32)w3, 0x2F3C, 1);
            native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xA);
            u32 w4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(w4).phase() = phase;
        }
    } else {
    }
}

// func_80036600 (compare_bytes)
// Compares two byte ranges; returns 1 if they differ, 0 if identical.
s32 gcf_compare_bytes(s32 a, s32 b, s32 length) {
    const u32 pa = static_cast<u32>(a);
    const u32 pb = static_cast<u32>(b);
    for (s32 i = 0; i < length; ++i) {
        if (*P<u8>(pa + static_cast<u32>(i)) != *P<u8>(pb + static_cast<u32>(i))) {
            return 1;
        }
    }
    return 0;
}

// func_8010FB2C (wrestler_state_5_running_collision)
// Wrestler state 5 (a run ending against an obstacle): on the apron he turns along the side and stops;
// in the ring he bumps, staggers with a hit reaction or (by chance) goes into state 0x35; then returns
// to standing when the animation ends.
void gcf_wrestler_state_5_running_collision(P<void> step) {
    native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000, 0, 0xFFFFE);

    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(w).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    // Phase 0: start the animation; may change state.
    if (phase == 0) {
        bool start_bump = false;
        s32 file = 0x326B;
        if ((nm::view::WrestlerView(w).area_bits() & 2u) != 0u) {
            s32 new_facing = *P<s32>(nm::addr::side_angles_2 + (u32)(nm::view::WrestlerView(w).zone_index() * 4));
            nm::view::WrestlerView(w).facing() = new_facing;
            start_bump = true;
        } else {
            s32 f8a_bit1 = nm::view::WrestlerView(w).flags_8a() & 2;
            file = 0x2E55;
            if (f8a_bit1 != 0) {
                start_bump = true;
            } else if (native::core_chance_in_1000(0x12C) != 0) {
                if (native::core_chance_in_1000(0x1F4) != 0) {
                    nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).hit_flags() = 0x100000;
                    s32 react = native::pmc_hit_reaction_file(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file);
                    native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), (u32)react, 3);
                    nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).phase() = 2;
                } else {
                    nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).hit_flags() = 0x190000;
                    native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x35);
                }
            } else {
                u32 w8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 ab10 = nm::view::MatchInfoView(nm::view::WrestlerView(w8).match_info()).ability_bits() & 0x400;
                s32 fbit = (-(ab10 != 0 ? 1 : 0)) & 0x2E55;
                file = fbit | 0x2E54;
                start_bump = true;
            }
        }
        if (start_bump) {
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), (u32)file, 3);
            u32 w10 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(w10).phase() + 1;
            nm::view::WrestlerView(w10).phase() = next_phase;
        }
    // Phase 1: may change state.
    } else if (phase == 1) {
        native::wh_find_touching_wrestler((s32)w, 0x40800000);
        u32 w11 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s16 frames = nm::view::WrestlerView(w11).anim_frames_left();
        if (frames <= 0) {
            native::wh_change_state((s32)w11, 1);
        }
    // Phase 2: handle the end of the animation.
    } else if (phase == 2) {
        u16 nf = (u16)(nm::view::WrestlerView(w).flags_8a() | 0x2000u);
        nm::view::WrestlerView(w).flags_8a() = nf;
        native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
        native::maf_on_animation_ending(P<void>((s32)step.a), 0x200);
    } else {
    }
}

// func_80039010 (gb_pak_read_write)
// Transfer Pak: reads or writes `size` bytes of Game Boy address space in 32-byte blocks, selecting
// the pak bank for the address and switching bank when the transfer crosses a bank boundary. Returns a
// pak error code.
s32 gcf_gb_pak_read_write(P<void> pfs, s32 flag, s32 address, s32 buffer, u16 size) {
    s32 st = 0;
    u32 bank = ((u32)address & 0xFFFFu) >> 14;
    u8 cur_bank = nm::view::OSPfsView(pfs).banks();
    s32 bank_byte = (s32)(bank & 0xFFu);

    if (bank_byte != (s32)cur_bank) {
        st = native::pmc_gb_pak_set_bank(P<void>((s32)pfs.a), bank_byte);
        if (st != 0) {
            return st;
        }
    }

    u32 size16 = (u32)size & 0xFFFFu;
    if (size16 == 0u) {
        return 0;
    }

    u32 page_addr = (((u32)address | 0xC000u) & 0xFFFFu) >> 5;
    s32 chunks = (s32)((size16 >> 5) & 0xFFFFu);
    s32 cur_buf = buffer;
    bool is_write = ((flag & 0xFFFF) == 1);

    for (s32 i = 0; i < chunks; ++i) {
        s32 q = static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a);
        s32 ch = nm::view::OSPfsView(pfs).channel();
        if (is_write) {
            st = native::gcf_cont_ram_write(q, ch, (s32)(page_addr & 0xFFFFu), cur_buf, 0);
        } else {
            st = native::gcf_cont_ram_read(q, ch, (s32)(page_addr & 0xFFFFu), cur_buf);
        }
        u32 next_page = page_addr + 1u;
        if (st != 0) {
            break;
        }
        page_addr = next_page;
        if ((next_page & 0xFFFFu) >= 0x800u && i < chunks - 1) {
            bank += 1u;
            st = native::pmc_gb_pak_set_bank(P<void>((s32)pfs.a), (s32)(bank & 0xFFu));
            if (st != 0) {
                break;
            }
            page_addr = 0x600u;
        }
        cur_buf += 0x20;
    }

    if (st == 2) {
        st = 4;
    }
    return st;
}

// func_8011C638 (set_preview_part_colours)
// Sets the preview actor's colour bytes for an editor part (first and/or second colour, per `which`);
// returns 1 if anything changed.
s32 gcf_set_preview_part_colours(P<void> editor, s32 part, s32 first, s32 second, u8 which) {
    s32 slots[23];
    for (s32 i = 0; i < 23; ++i) {
        slots[i] = *P<s32>(nm::addr::part_edit_looks_slot_table + (u32)(i * 4));
    }

    auto set_colour = [&](s32 slot_idx, u32 field_off, s32 value, s32& changed) {
        u32 addr = (u32)(static_cast<s32>(nm::view::EditorStateView(editor).actors()) + slot_idx * 3) + field_off;
        if (*P<s8>(addr) != (s8)value) {
            *P<s8>(addr) = (s8)value;
            changed = 1;
        }
    };

    s32 changed = 0;
    switch (part) {
    case 4:
    case 10:
    case 14:
    case 15:
        if ((which & 1u) != 0u) {
            set_colour(slots[part - 4], 0x2B0u, first, changed);
        }
        break;
    case 7:
        if ((which & 1u) != 0u) {
            set_colour(slots[17], 0x2B0u, first, changed);
        }
        break;
    case 11:
    case 12:
    case 18:
    case 19:
        if ((which & 1u) != 0u) {
            set_colour(slots[part - 4], 0x2B0u, first, changed);
        }
        if ((which & 2u) != 0u) {
            set_colour(slots[part - 4], 0x2B1u, second, changed);
        }
        break;
    case 16:
        if ((which & 1u) != 0u) {
            set_colour(slots[19], 0x2B0u, first, changed);
        }
        if ((which & 2u) != 0u) {
            set_colour(slots[20], 0x2B0u, second, changed);
        }
        break;
    case 17:
        if ((which & 1u) != 0u) {
            set_colour(slots[21], 0x2B0u, first, changed);
        }
        if ((which & 2u) != 0u) {
            set_colour(slots[22], 0x2B0u, second, changed);
        }
        break;
    default:
        break;
    }
    return changed;
}

// func_8013B538 (wrestler_state_117_118_192_dive_at_man_outside)
// Wrestler states 117/118/192 (dive at a man outside the ring): sets the move and animation for the
// state, runs the dive flight with contact checks and finishes the dive.
void gcf_wrestler_state_117_118_192_dive_at_man_outside(P<void> step, s32 arg2) {
    s32 move_arg = arg2;
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(w).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    // Phase 0: set the move; start the animation.
    if (phase == 0) {
        nm::view::WrestlerView(w).dive_flags() = 0;
        s32 st = nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).state();
        if (st == 0x75) {
            move_arg = 0x10F;
        } else if (st == 0x76) {
            move_arg = 0x110;
        }
        u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 st2 = nm::view::WrestlerView(w3).state();
        s32 file;
        u32 target_w;
        if (st2 == 0xC0) {
            native::wrs_set_current_move((s32)w3, 0x4B);
            target_w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            file = 0x330D;
        } else {
            native::gameplay_wrestler_set_move((s32)w3, nm::view::StepContextView(step).slot(), move_arg);
            file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
            target_w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        }
        native::ama_start_animation((s32)target_w, file, 3);
        u32 w4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(w4).phase() + 1;
        nm::view::WrestlerView(w4).phase() = next_phase;
        return;
    }

    if (phase != 1 && phase != 2) {
        return;
    }

    // Phase 1: check for dive contact.
    if (phase == 1) {
        if (native::gcf_check_dive_contact((s32)w, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), move_arg) != 0) {
            u32 w5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 hit = nm::view::WrestlerView(w5).dive_flags() & 8;
            if (hit != 0) {
                game::count_hit_stat_native(nm_arg<P<void>>((s32)w5), nm_arg<P<void>>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), nm_arg<u32>(0));
            }
            u32 w6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(w6).phase() = nm::view::WrestlerView(w6).phase() + 1;
        }
    }

    u32 w7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 hit2 = nm::view::WrestlerView(w7).dive_flags() & 8;
    if (hit2 == 0) {
        s32 slot = nm::view::StepContextView(step).slot();
        s32 mask = ~*P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot * 4));
        nm::scene_word() = nm::scene_word() & mask;
    }
    native::glc_check_dive_reach_contact(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
    native::maf_step_dive_flight(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 1);
    u32 w9 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s16 frames = nm::view::WrestlerView(w9).anim_frames_left();
    if (frames <= 0) {
        native::wrs_finish_animation_file((s32)w9);
        u32 w10 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 hit3 = nm::view::WrestlerView(w10).dive_flags() & 8;
        if (hit3 != 0) {
            native::wh_change_state((s32)w10, 0x30);
        } else {
            native::tfs_finish_dive((s32)w10);
        }
    }
}

// func_800EEA14 (set_cage_climb_step)
// Sets a wrestler's per-frame movement for one cage climbing step (up, down or sideways along the
// current side), scaled by spirit and limb condition unless his special is active. Returns the
// animation file to use.
s32 gcf_set_cage_climb_step(P<void> wrestler, s32 direction) {
    s32 spirit_tier = 0;
    u8 mf = nm::view::WrestlerView(wrestler).meter_flags();
    nm::view::WrestlerView(wrestler).slide_x() = 0.0f;    nm::view::WrestlerView(wrestler).slide_z() = 0.0f;    nm::view::WrestlerView(wrestler).dive_height_step() = 0.0f;    s32 special_off = ((mf & 4u) != 0u) ? 4 : 0;

    if (direction == 0) {
        f32 base_step = *P<f32>(nm::addr::cage_climb_steps_dir0 + (u32)special_off);
        nm::view::WrestlerView(wrestler).dive_height_step() = base_step;
        if ((nm::view::WrestlerView(wrestler).meter_flags() & 4u) != 0u) {
            return static_cast<s32>(direction + 0x320E);
        }
        s16 spirit = nm::view::WrestlerView(wrestler).spirit();
        spirit_tier = (s32)(s16)((s32)spirit / 20);
        if (spirit_tier >= 5) {
            spirit_tier = 4;
        }
        s32 deficit = 4 - spirit_tier;
        nm::view::WrestlerView(wrestler).dive_height_step() = (f32)((f64)base_step - (f64)deficit * nm::f64_0p37());
    } else if (direction == 1) {
        nm::view::WrestlerView(wrestler).dive_height_step() = *P<f32>(nm::addr::cage_climb_steps_dir1 + (u32)special_off);
    } else if (direction == 2) {
        s32 z = nm::view::WrestlerView(wrestler).zone_index();
        if (z == 0) {
            nm::view::WrestlerView(wrestler).slide_x() = *P<f32>(nm::addr::cage_climb_steps_dir2 + (u32)special_off);
        } else if (z == 1) {
            nm::view::WrestlerView(wrestler).slide_z() = -(*P<f32>(nm::addr::cage_climb_steps_dir2 + (u32)special_off));
        } else if (z == 2) {
            nm::view::WrestlerView(wrestler).slide_x() = -(*P<f32>(nm::addr::cage_climb_steps_dir3 + (u32)special_off));
        } else if (z == 3) {
            nm::view::WrestlerView(wrestler).slide_z() = *P<f32>(nm::addr::cage_climb_steps_dir2 + (u32)special_off);
        }
    } else if (direction == 3) {
        s32 z = nm::view::WrestlerView(wrestler).zone_index();
        if (z == 0) {
            nm::view::WrestlerView(wrestler).slide_x() = -(*P<f32>(nm::addr::cage_climb_steps_dir3 + (u32)special_off));
        } else if (z == 1) {
            nm::view::WrestlerView(wrestler).slide_z() = *P<f32>(nm::addr::cage_climb_steps_dir3 + (u32)special_off);
        } else if (z == 2) {
            nm::view::WrestlerView(wrestler).slide_x() = *P<f32>(nm::addr::cage_climb_steps_dir2 + (u32)special_off);
        } else if (z == 3) {
            nm::view::WrestlerView(wrestler).slide_z() = -(*P<f32>(nm::addr::cage_climb_steps_dir3 + (u32)special_off));
        }
    }

    if ((nm::view::WrestlerView(wrestler).meter_flags() & 4u) != 0u) {
        return static_cast<s32>(direction + 0x320E);
    } else {
        f32 hp2 = nm::view::WrestlerView(wrestler).body_part_health_2();
        f32 hp3 = nm::view::WrestlerView(wrestler).body_part_health_3();
        f32 scale = (f32)((((f64)(hp2 + hp3) * nm::f64_0p5_25()) + nm::f64_50_4()) * nm::f64_0p01_2());
        nm::view::WrestlerView(wrestler).slide_x() = nm::view::WrestlerView(wrestler).slide_x() * scale;
        nm::view::WrestlerView(wrestler).slide_z() = nm::view::WrestlerView(wrestler).slide_z() * scale;
        nm::view::WrestlerView(wrestler).dive_height_step() = nm::view::WrestlerView(wrestler).dive_height_step() * scale;
        return static_cast<s32>((direction != 0) ? (direction + 0x3207) : (spirit_tier + 0x3212));
    }
}

// func_800EF0AC (wrestler_state_195_cage_whip_corner_man)
// Wrestler state 195 (cage whip on a man in the corner): plays the two throw animations, moving with
// the victim and keeping the pair out of walls, then follows the victim's reaction until the animation
// ends.
void gcf_wrestler_state_195_cage_whip_corner_man(P<void> step) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(w).phase());
    if (phase >= 5u) {
        return;
    }

    switch (phase) {
    // Phase 0: start the animation.
    case 0: {
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x321C, 2);
        u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 next_phase = static_cast<u32>(nm::view::WrestlerView(w3).phase()) + 1u;
        nm::view::WrestlerView(w3).phase() = next_phase;
        break;
    }
    // Phase 1: start the animation; keep clear of walls.
    case 1: {
        u32 w4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if (nm::view::WrestlerView(w4).anim_frames_left() == 1) {
            native::ama_start_animation((s32)w4, 0x321E, 0);
            u32 w5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(w5).phase() = static_cast<u32>(nm::view::WrestlerView(w5).phase()) + 1u;
        }
        native::core_push_out_of_walls_carrying(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x3F800000, 2);
        break;
    }
    // Phase 2: start the animation; keep clear of walls.
    case 2: {
        native::qcs_move_wrestler_by(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a) + 0x288);
        u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 bf0 = nm::view::WrestlerView(tgt).break_flags() & 1;
        if (bf0 != 0) {
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), static_cast<u32>((s32)nm::view::WrestlerView(tgt).anim_file() + 1), 2);
            u32 w7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(w7).phase() = static_cast<u32>(nm::view::WrestlerView(w7).phase()) + 1u;
            u32 tgt3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            if ((nm::view::WrestlerView(tgt3).break_flags() & 2u) != 0u) {
                u32 w5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(w5).phase() = static_cast<u32>(nm::view::WrestlerView(w5).phase()) + 1u;
            }
        }
        native::core_push_out_of_walls_carrying(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x3F800000, 2);
        break;
    }
    // Phase 3: keep clear of walls; handle the end of the animation.
    case 3: {
        u32 w8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 lt14 = (nm::view::WrestlerView(w8).anim_frame() < 0xE) ? 1 : 0;
        if (lt14 == 0) {
            native::misc_push_out_of_walls_carrying_until_frame(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x40800000, 0, 0xFFFFE);
        }
        native::maf_on_animation_ending((s32)step.a, 0x263);
        break;
    }
    // Phase 4: keep clear of walls; handle the end of the animation.
    case 4: {
        u32 w10 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 lt45 = (nm::view::WrestlerView(w10).anim_frame() < 0x2D) ? 1 : 0;
        if (lt45 == 0) {
            native::misc_push_out_of_walls_carrying_until_frame(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 0, 0x40800000, 0, 0xFFFFE);
        }
        native::maf_on_animation_ending((s32)step.a, 0);
        break;
    }
    default:
        break;
    }
}

// func_800FDCD8 (ai_plan_3_run_attack)
// CPU plan 3: starts running (C-down held) and, once at full run, blocks if the target counters,
// presses the attack button when in range of a standing target, or picks a slide/jump/stop at random
// against others; dropped when the run ends.
void gcf_ai_plan_3_run_attack(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();

    // Plan step 0: set the pad input; may change plan.
    if (plan_step == 0) {
        s32 tgt_sit = nm::view::AiRecordView(ai).target_situation();
        bool ok = false;
        if (tgt_sit != 0xF) {
            s32 pb = nm::view::AiRecordView(ai).place_bits() & 0x101;
            ok = (pb != 0);
        }
        if (ok) {
            s32 cur_step = nm::view::AiRecordView(ai).plan_step();
            nm::view::AiRecordView(ai).buttons_held() = 4;
            s32 next_step = cur_step + 1;
            nm::view::AiRecordView(ai).plan_step() = next_step;
        } else {
            native::ai_set_plan(0);
        }
        return;
    }

    if (plan_step != 1) {
        return;
    }

    s32 own_sit = nm::view::AiRecordView(ai).own_situation();
    if (own_sit == 4) {
        native::ai_set_plan(0x77);
        return;
    }
    if (own_sit >= 5) {
        if (own_sit != 5 && own_sit != 0xB) {
            native::ai_set_plan(0);
        }
        return;
    }

    if (own_sit != 2) {
        native::ai_set_plan(0);
        return;
    }

    s32 ph = nm::view::WrestlerView(nm::ai_wrestler_now()).phase();
    if (ph != 2) {
        return;
    }

    u32 ai2 = 0;
    if ((f64)nm::view::AiRecordView(ai).estimate_of_68() < nm::f64_170_22() &&
        native::core_chance_in_1000(nm::view::AiRecordView(ai).skill_chance()) != 0) {
        ai2 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 ts = nm::view::AiRecordView(ai2).target_situation();
        if (ts == 8 || ts == 0xB) {
            nm::view::AiRecordView(ai2).buttons_held() = 0x20;
            return;
        }
    } else {
        ai2 = nm::ref<u32>(nm::addr::ai_record_now);
    }

    if ((f64)nm::view::AiRecordView(ai2).target_distance() < nm::f64_160_29()) {
        u16 f80 = nm::view::WrestlerView(nm::ai_target_now()).flags_80();
        if ((f80 & 3u) == 0u && nm::view::AiRecordView(ai2).target_situation() != 0xF) {
            nm::view::AiRecordView(ai2).buttons_held() = (s16)0x8000;
            return;
        }
        if (native::core_chance_in_1000(nm::view::AiRecordView(ai2).skill_chance()) != 0) {
            s32 rnd = native::math_random_0_to_999();
            if (rnd < 0xC8) {
                nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x10;
            } else if (rnd < 0x258) {
                nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x20;
            } else {
                native::ai_set_plan(0x77);
            }
        } else {
            native::ai_set_plan(0x77);
        }
    }
}

// func_8011AF2C (spawn_page_streak)
// Spawns one decorative streak widget on a menu page at (x, y), horizontal or vertical, with a random
// length, and starts it sliding in the given direction.
void gcf_spawn_page_streak(s32 x, s32 y, s32 vertical, s32 direction) {
    u8 off = static_cast<u8>(nm::page_streaks_off());
    if (off != 0u) {
        return;
    }

    constexpr s32 kStreakFrames = 0xF;
    s32 widget_id;
    f32 len;
    f32 scale_x;
    f32 scale_y;
    f32 target_sx;
    f32 target_sy;
    if (vertical != 0) {
        s32 rnd = native::math_next_random();
        widget_id = nm::page_streak_next_vertical();
        s32 mod = rnd % 20;
        len = (f32)mod + 10.0f;
        scale_y = 0.0f;
        target_sx = 1.0f;
        scale_x = 1.0f;
        target_sy = len;
    } else {
        s32 rnd = native::math_next_random();
        widget_id = *P<s32>(nm::addr::page_streak_widget_files);
        s32 mod = rnd % 20;
        len = (f32)mod + 15.0f;
        scale_x = 0.0f;
        target_sy = 1.0f;
        scale_y = 1.0f;
        target_sx = len;
    }

    native::gwm_menu_widget_command(0, widget_id, 2, x, y, 0);
    native::gwm_widget_set_scale(0, widget_id, scale_x, scale_y, 0);
    native::gwm_widget_scale_to(0, widget_id, kStreakFrames, target_sx, target_sy, 0);

    if (direction == 0 && vertical != 0) {
        native::gwm_widget_glide_to(0, widget_id, kStreakFrames, (f32)x, ((f32)y + (len * 5.0f)) - 5.0f, 0);
    } else if (direction == 2 && vertical != 0) {
        native::gwm_widget_glide_to(0, widget_id, kStreakFrames, (f32)x, ((f32)y - (len * 5.0f)) + 5.0f, 0);
    } else if ((direction == 1 || direction == 3) && vertical == 0) {
        f32 target_x = (direction == 1) ? (((f32)x - (len * 5.0f)) + 5.0f) : (((f32)x + (len * 5.0f)) - 5.0f);
        native::gwm_widget_glide_to(0, widget_id, kStreakFrames, target_x, (f32)y, 0);
    }

    native::gwm_menu_widget_command(0, widget_id, 0xF, kStreakFrames, 0, 0);
    native::gwm_menu_widget_command(0, widget_id, 0, 5, 0, 0);

    if (vertical != 0) {
        s32 next_v = nm::page_streak_next_vertical() + 1;
        nm::page_streak_next_vertical() = (next_v < 0x17) ? next_v : 0x11;
    } else {
        s32 next_h = *P<s32>(nm::addr::page_streak_widget_files) + 1;
        *P<s32>(nm::addr::page_streak_widget_files) = (next_h < 0x11) ? next_h : 0xB;
    }
}

// Host-output mirror of ai_grapple_move_buttons_table.
static s32 gcf_ai_grapple_move_buttons_table_native(u32& table_out) {
    const auto w = nm::view::wrestler(nm::ai_wrestler_now());
    const s32 gf = w.grab_flags();
    const bool rear = (gf & 0x80) != 0;
    const bool strong = (gf & 4) != 0;
    u32 table;
    s32 count;
    if ((gf & 0x100) != 0) {
        count = 2;
        if (rear) {
            table = strong ? nm::addr::ai_corner_rear_grapple_buttons_flag_4 : nm::addr::ai_corner_rear_grapple_buttons;
        } else {
            table = strong ? nm::addr::ai_corner_grapple_buttons_flag_4 : nm::addr::ai_corner_grapple_buttons;
        }
    } else if (rear) {
        count = 4;
        table = strong ? nm::addr::ai_rear_grapple_buttons_flag_4 : nm::addr::ai_rear_grapple_buttons;
    } else if (strong) {
        const auto mi = nm::view::match_info(w.match_info());
        if ((mi.ability_bits() & 2) != 0) {
            table = nm::addr::ai_front_grapple_buttons_flag_4_ability;
            count = 9;
        } else {
            table = nm::addr::ai_front_grapple_buttons_flag_4;
            count = 8;
        }
    } else {
        table = nm::addr::ai_front_grapple_buttons;
        count = 8;
    }
    table_out = table;
    return count;
}

// func_80101590 (ai_plan_26_grapple_move_input)
// CPU plan 0x1A (26): in a grapple, chooses a move's button input from the grapple table - the slot's
// preferred kind, sometimes a special, otherwise at random - and presses it.
void gcf_ai_plan_26_grapple_move_input(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();

    // Plan step 1: set the pad input; may change plan.
    if (plan_step == 1) {
        if (nm::view::AiRecordView(ai).own_situation() == 0xD) {
            u16 built = nm::view::AiRecordView(ai).built_buttons();
            nm::view::AiRecordView(ai).buttons_pressed() = built;
            nm::view::AiRecordView(ai).buttons_held() = built;
        } else {
            native::ai_set_plan(0);
        }
        return;
    }

    // Plan step 2: may change plan.
    if (plan_step == 2) {
        native::ai_set_plan(0);
        return;
    }

    if (plan_step != 0) {
        return;
    }

    u32 tbl = 0u;
    s32 count = gcf_ai_grapple_move_buttons_table_native(tbl);
    if (nm::view::AiRecordView(nm::ai_record_now()).own_situation() != 0xD) {
        native::ai_set_plan(0);
        return;
    }

    s16 slot = nm::view::WrestlerView(nm::ai_wrestler_now()).slot();
    s8 pref = *P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)slot);
    bool picked = false;

    if (pref != 0) {
        if (count > 0) {
            s32 want = *P<s32>(nm::addr::ai_slot_move_kind + (u32)(slot * 4));
            for (s32 i = 0; i < count; ++i) {
                u32 entry = tbl + (u32)(i * 4);
                if ((s32)*P<s16>(entry) == want) {
                    u32 ai3 = nm::ref<u32>(nm::addr::ai_record_now);
                    u16 btn = nm::view::AiPlanEntryView(entry).w2_u();
                    nm::view::AiRecordView(ai3).built_buttons() = btn;
                    nm::view::AiRecordView(ai3).plan_step() = 1;
                    picked = true;
                    break;
                }
            }
        }
    } else if (native::core_chance_in_1000(0x12C) != 0 && count > 0) {
        u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 move_list = nm::view::AiRecordView(ai2).move_list();
        for (s32 i = 0; i < count; ++i) {
            u32 entry = tbl + (u32)(i * 4);
            s16 mv_idx = *P<s16>(entry);
            if ((*P<s32>((u32)(move_list + mv_idx * 0x24 + 0x20)) & 0x8000) != 0) {
                u16 btn = nm::view::AiPlanEntryView(entry).w2_u();
                nm::view::AiRecordView(ai2).plan_step() = 1;
                nm::view::AiRecordView(ai2).built_buttons() = btn;
                picked = true;
                break;
            }
        }
    }

    if (!picked) {
        s32 rnd = native::math_random_0_to_999();
        u32 ai4 = nm::ref<u32>(nm::addr::ai_record_now);
        u16 btn = *P<u16>(tbl + (u32)(LIFT_REM(rnd, count) * 4) + 2u);
        nm::view::AiRecordView(ai4).plan_step() = 1;
        nm::view::AiRecordView(ai4).built_buttons() = btn;
    }
}

// func_8010C9D8 (ai_plan_134_place_ladder)
// CPU plan 0x86 (134): walks until the spot a noisy distance ahead of it is reached, steering by the
// offset, then presses the button that sets the ladder down.
void gcf_ai_plan_134_place_ladder(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();

    if (plan_step == 0) {
        s32 diff_off = nm::view::AiRecordView(ai).difficulty() * 4;
        f32 spread = *P<f32>(nm::addr::ai_place_ladder_estimate_spreads + (u32)diff_off);
        f32 dist = native::ai_noisy_estimate(20.0f, spread);
        u32 ai4 = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(ai4).plan_distance() = dist;
        s32 next_step = nm::view::AiRecordView(ai4).plan_step() + 1;
        nm::view::AiRecordView(ai4).plan_step() = next_step;
        return;
    }

    // Plan step 1: set the pad input; may change plan.
    if (plan_step == 1) {
        s32 own_sit = nm::view::AiRecordView(ai).own_situation();
        if (own_sit != 1) {
            native::ai_set_plan(0);
            return;
        }
        u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
        f32 rad = native::math_angle_to_radians(nm::view::WrestlerView(w).facing());
        f32 s = native::math_sinf(rad);
        f32 bx = nm::view::WrestlerView(nm::ai_wrestler_now()).body_x();
        f32 dx = -(bx + s * 80.0f);
        f32 c = native::math_cosf(rad);
        f32 bz = nm::view::WrestlerView(nm::ai_wrestler_now()).body_z();
        f32 dz = -(bz + c * 80.0f);
        f32 len = native::math_length_xz(dx, dz);
        u32 ai4 = nm::ref<u32>(nm::addr::ai_record_now);
        if (len < nm::view::AiRecordView(ai4).plan_distance()) {
            s32 next_step = nm::view::AiRecordView(ai4).plan_step() + 1;
            nm::view::AiRecordView(ai4).plan_step() = next_step;
        } else {
            if (native::misc_abs_float(dx) > 8.0f) {
                u32 ai5 = nm::ref<u32>(nm::addr::ai_record_now);
                u16 nh = (u16)(nm::view::AiRecordView(ai5).buttons_held() | ((dx < 0.0f) ? 0x200u : 0x100u));
                nm::view::AiRecordView(ai5).buttons_held() = (s16)nh;
            }
            if (native::misc_abs_float(dz) > 8.0f) {
                u32 ai6 = nm::ref<u32>(nm::addr::ai_record_now);
                u16 nh = (u16)(nm::view::AiRecordView(ai6).buttons_held() | ((dz < 0.0f) ? 0x400u : 0x800u));
                nm::view::AiRecordView(ai6).buttons_held() = nh;
            }
        }
        return;
    }

    // Plan step 2: set the pad input.
    if (plan_step == 2) {
        s32 own_sit = nm::view::AiRecordView(ai).own_situation();
        if (own_sit == 1) {
            nm::view::AiRecordView(ai).buttons_pressed() = 2;
            nm::view::AiRecordView(ai).buttons_held() = 2u;
        }
    }
    native::ai_set_plan(0);
}

// func_80140D98 (superstar_editor_menu_action)
// Handles a superstar editor menu action: 0/2 open the costume sub-menu, 1/3 restore the edited parts
// and drop the pick, -2 backs out one level and -1 closes the sub-menu. Returns screen 0x1F.
s32 gcf_superstar_editor_menu_action(s32 action) {
    u32 rows = static_cast<u32>(nm::superstar_editor_screen_rows());
    switch (action) {
    case 0:
    case 2: {
        for (u32 r = rows; (s32)r < (s32)(rows + 0x2A8u); r += 0x88u) {
            nm::view::MenuRowView(r).y() = nm::view::MenuRowView(r)[9u].y();
            native::menu_start_row_slide((s32)r, 0, 0x10, 0xE0);
            nm::view::MenuRowView(r)[9u].flags() = (u16)(nm::view::MenuRowView(r)[9u].flags() & 0xFFF0u);
            if ((s32)r >= (s32)(rows + 0x110u) && native::menu_cursor_pick_not_edit_buffer() != 0) {
                nm::view::MenuRowView(r).flags() = (u16)(nm::view::MenuRowView(r).flags() | 4u);
                nm::view::MenuRowView(r)[9u].flags() = (u16)(nm::view::MenuRowView(r)[9u].flags() | 4u);
            } else {
                nm::view::MenuRowView(r)[9u].flags() = (u16)(nm::view::MenuRowView(r)[9u].flags() & 0xFFFBu);
            }
        }
        s32 picks = nm::picks_placed();
        nm::view::MenuRowView(nm::view::MenuRowView(rows)[7u].addr()).kind_data() = (s16)(action + 1);
        nm::view::MenuRowView(rows)[5u].flags() = (u16)(nm::view::MenuRowView(rows)[5u].flags() | 1u);
        nm::view::MenuRowView(rows)[6u].flags() = (u16)(nm::view::MenuRowView(rows)[6u].flags() | 1u);
        nm::superstar_editor_screen_cursor() = 7;
        u32 costume = *P<u8>(nm::addr::select_pick_costume + (u32)((picks - 1) * 0xC));
        if (action == 2) {
            costume |= 4u;
        }
        native::chs_show_edit_costume(0);
        s32 pick_off = (nm::picks_placed() - 1) * 0xC;
        native::menu_set_model_costume_looks(1, (s32)*P<s16>(nm::addr::select_picks + (u32)pick_off), (s32)costume);
        return 0x1F;
    }
    case -2: {
        s32 p = nm::picks_placed() - 1;
        nm::picks_placed() = p;
        native::sh_set_pick(p, -1, -1);
        s16 hist = nm::screen_history_count();
        if (hist > 0) {
            nm::screen_history_count() = (s16)(hist - 1);
        }
        nm::select_state() = 1;
        native::gcf_superstar_editor_menu_action(-1);
        nm::menu_sound() = 0x403;
        return 0x1F;
    }
    case 1:
    case 3: {
        s32 mask = 0;
        for (s32 i = 0; i < 5; ++i) {
            if ((nm::view::MenuRowView(rows + (u32)(i * 0x88) + 9u * 0x88u).flags() & 4u) == 0u) {
                mask |= (1 << (i & 31));
            }
        }
        if (action == 3) {
            mask |= 0x80;
        }
        s32 pick_off = (nm::picks_placed() - 1) * 0xC;
        u32 ovl_rows = static_cast<u32>(nm::frame_overlay_rows());
        native::rom_restore_editor_parts((s32)*P<s16>(nm::addr::select_picks + (u32)pick_off), (s32)*P<u8>(nm::addr::select_pick_costume + (u32)pick_off), (s32)(nm::view::MenuRowView(ovl_rows)[10u].label() & 3u), mask);
        native::ssd_load_parts_from_looks();
        s32 p = nm::picks_placed() - 1;
        nm::picks_placed() = p;
        native::sh_set_pick(p, -1, -1);

        bool pop_extra = true;
        if (action == 1) {
            s16 hist = nm::screen_history_count();
            if (hist > 0) {
                nm::screen_history_count() = (s16)(hist - 1);
            } else {
                pop_extra = false;
            }
        }
        if (pop_extra) {
            s16 hist = nm::screen_history_count();
            if (hist > 0) {
                s16 h1 = (s16)(hist - 1);
                nm::screen_history_count() = h1;
                if (h1 > 0) {
                    nm::screen_history_count() = (s16)(hist - 2);
                }
            }
        }
        nm::select_state() = 1;
        [[fallthrough]];
    }
    case -1:
        for (s32 j = 0; j < 5; ++j) {
            u32 r = rows + (u32)(j * 0x88);
            native::menu_start_row_slide((s32)r, 3, 0x50, 0xA0);
            nm::view::MenuRowView(r).flags() = (u16)(nm::view::MenuRowView(r).flags() & 0xFFF9u);
            nm::view::MenuRowView(r)[9u].flags() = (u16)(nm::view::MenuRowView(r)[9u].flags() | 2u);
        }
        nm::view::MenuRowView(nm::view::MenuRowView(rows)[7u].addr()).kind_data() = 0;
        nm::view::MenuRowView(rows)[5u].flags() = (u16)(nm::view::MenuRowView(rows)[5u].flags() & 0xFFF0u);
        nm::view::MenuRowView(rows)[6u].flags() = (u16)(nm::view::MenuRowView(rows)[6u].flags() & 0xFFF0u);
        native::chs_show_edit_costume(0);
        return 0x1F;
    default:
        return 0x1F;
    }
}

// func_800ED6E8 (state_after_animation)
// Chooses the state that follows a finished animation from its end pose: standing, sitting, kneeling,
// on the ropes, or lying face up/down (with the matching flags).
void gcf_state_after_animation(P<void> wrestler) {
    u8 pose = nm::view::WrestlerView(wrestler).end_pose();
    nm::view::WrestlerView(wrestler).ended_pose() = pose;
    s32 spose = (s32)(s8)pose;

    // Upright and special poses.
    if ((u32)spose < 0x32u) {
        switch (spose) {
        case 0:
        case 1:
        case 2:
        case 13:
        case 49: {
            u16 nf = (u16)(nm::view::WrestlerView(wrestler).flags_8a() | 0x10u);
            nm::view::WrestlerView(wrestler).flags_8a() = nf;
            native::wh_change_state((s32)wrestler.a, 0x30);
            return;
        }
        case 3:
            native::wh_change_state((s32)wrestler.a, 0x33);
            return;
        case 4:
            native::wh_change_state((s32)wrestler.a, 0x32);
            return;
        case 7:
        case 8: {
            u16 nf = ((static_cast<u8>(nm::view::WrestlerView(wrestler).ended_pose()) & 1u) != 0u)
                         ? (u16)(nm::view::WrestlerView(wrestler).flags_8a() & 0xFFFEu)
                         : (u16)(nm::view::WrestlerView(wrestler).flags_8a() | 1u);
            nm::view::WrestlerView(wrestler).flags_8a() = nf;
            native::wh_change_state((s32)wrestler.a, 0x18);
            nm::view::WrestlerView(wrestler).phase() = 3;
            return;
        }
        case 10:
            native::wh_change_state((s32)wrestler.a, 0x34);
            nm::view::WrestlerView(wrestler).phase() = 1;
            return;
        default:
            break;
        }
    }

    // Lying poses 0x14..0x2F set the face-up/face-down flags; anything else returns to standing.
    u8 lying = static_cast<u8>(nm::view::WrestlerView(wrestler).ended_pose());
    s32 next_state;
    if ((u32)((s32)lying - 0x14) < 0x1Cu) {
        u16 nf8a = ((lying & 1u) != 0u)
                       ? (u16)(nm::view::WrestlerView(wrestler).flags_8a() | 1u)
                       : (u16)(nm::view::WrestlerView(wrestler).flags_8a() & 0xFFFEu);
        nm::view::WrestlerView(wrestler).flags_8a() = nf8a;
        u8 ep2 = static_cast<u8>(nm::view::WrestlerView(wrestler).ended_pose());
        u16 nf80 = ((u32)((s32)ep2 - 0x2C) < 2u)
                       ? (u16)(nm::view::WrestlerView(wrestler).flags_80() | 0x10u)
                       : (u16)(nm::view::WrestlerView(wrestler).flags_80() & 0xFFEFu);
        nm::view::WrestlerView(wrestler).flags_80() = nf80;
        next_state = 0x31;
        nm::view::WrestlerView(wrestler).lying_hit_total() = 0;
        nm::view::WrestlerView(wrestler).lying_hit_count() = 0;
    } else {
        next_state = 1;
    }
    native::wh_change_state((s32)wrestler.a, next_state);
}

// func_8011BDD8 (wrestler_state_18_20_walked_along_ropes)
// Wrestler states 18/20 (being led along the ropes): follows the leader's animations, turning with
// him, flags the move as blocked when something is in the way and ends with the animation.
void gcf_wrestler_state_18_20_walked_along_ropes(P<void> step) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(w).phase());
    if (phase >= 5u) {
        return;
    }

    auto start_and_advance = [&](s32 target_file, s32 mode) {
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), static_cast<u32>(target_file + 1), mode);
        u32 rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 next_phase = static_cast<u32>(nm::view::WrestlerView(rec).phase()) + 1u;
        nm::view::WrestlerView(rec).phase() = next_phase;
    };

    switch (phase) {
    case 0: {
        u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        start_and_advance((s32)nm::view::WrestlerView(tgt).anim_file(), 3);
        break;
    }
    case 1: {
        u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s16 frames = nm::view::WrestlerView(w3).anim_frames_left();
        if (frames <= 0) {
            u32 tgt2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 bf = nm::view::WrestlerView(tgt2).break_flags();
            s32 delta = (-(bf & 1) & ~0x3FF) | 0x400;
            s32 new_facing = native::math_add_angles(nm::view::WrestlerView(w3).facing(), delta);
            nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).facing() = new_facing;
            u32 tgt3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            start_and_advance((s32)nm::view::WrestlerView(tgt3).anim_file(), 1);
        }
        break;
    }
    // Phase 2: start the animation.
    case 2: {
        u32 tgt4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        u16 bf = nm::view::WrestlerView(tgt4).break_flags();
        s32 bf2 = bf & 4;
        if ((bf & 2u) != 0u) {
            start_and_advance((s32)nm::view::WrestlerView(tgt4).anim_file(), 3);
        } else {
            if (bf2 != 0) {
                native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), static_cast<u32>((s32)nm::view::WrestlerView(tgt4).anim_file() + 1), 3);
                u32 w4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                u32 next_phase = static_cast<u32>(nm::view::WrestlerView(w4).phase()) + 2u;
                nm::view::WrestlerView(w4).phase() = next_phase;
            } else if (native::eng_blocked_ahead(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), (s32)tgt4) != 0) {
                u32 tgt5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                u16 nbf = (u16)(nm::view::WrestlerView(tgt5).break_flags() | 4u);
                nm::view::WrestlerView(tgt5).break_flags() = nbf;
            }
        }
        break;
    }
    // Phase 3: handle the end of the animation.
    case 3: {
        u32 w5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if (nm::view::WrestlerView(w5).state() == 0x12) {
            nm::view::WrestlerView(w5).area_bits() = (u16)(nm::view::WrestlerView(w5).area_bits() | 0x1000u);
            u32 w6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(w6).flags_8a() = (u16)(nm::view::WrestlerView(w6).flags_8a() | 0x2000u);
        }
        s32 st2 = nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).state();
        native::maf_on_animation_ending((s32)step.a, static_cast<s32>((st2 == 0x12) ? 0xA57 : 0xA58));
        break;
    }
    // Phase 4: handle the end of the animation.
    case 4:
        native::maf_on_animation_ending((s32)step.a, 0);
        break;
    default:
        break;
    }
}

// func_801099A4 (scroll_bracket_to_match)
// For brackets of nine or more: eases the bracket's vertical and horizontal scroll so both entrants of
// the current match are visible and repositions the bracket rows. Returns -1 while scrolling, 0 when
// settled.
s32 gcf_scroll_bracket_to_match(void) {
    u32 bracket = static_cast<u32>(nm::bracket_widgets());
    if (nm::entrant_count() < 9) {
        return 0;
    }

    s32 off_lo = -5;
    s32 off_hi = -2;
    if (nm::bracket_entrant_a() >= 0x10 && nm::bracket_entrant_b() >= 0x10) {
        off_lo = -0x10;
        off_hi = -0x10;
    }

    s16 prev_slide_spd = nm::select_slide_speed();
    s16 prev_scroll_spd = nm::bracket_scroll_speed();
    s16 ent_a = nm::bracket_entrant_a();
    if (ent_a >= 0) {
        native::awa_step_scroll_into_range((ent_a + off_lo) * 0xE, (ent_a + off_hi) * 0xE, (s32)nm::addr::bracket_scroll_y, (s32)nm::addr::bracket_scroll_speed);
        if (nm::bracket_scroll_speed() == 0) {
            s16 y = nm::bracket_scroll_y();
            nm::ref<u16>(nm::addr::bracket_scroll_y) = (u16)(y - ((s32)y % 14));
        }
    }

    s16 ent_b = nm::bracket_entrant_b();
    if (ent_b >= 0) {
        native::awa_step_scroll_into_range((ent_b + off_lo) * 0xE, (ent_b + off_hi) * 0xE, (s32)nm::addr::select_slide_offset, (s32)nm::addr::select_slide_speed);
        if (nm::select_slide_speed() == 0) {
            s16 x = nm::select_slide_offset();
            nm::ref<u16>(nm::addr::select_slide_offset) = (u16)(x - ((s32)x % 14));
        }
    }

    s32 max_scroll = ((s32)nm::entrant_count() - 8) * 0xE;
    s16 scroll_y = nm::bracket_scroll_y();
    if (scroll_y < 0) {
        nm::bracket_scroll_y() = 0;
        nm::bracket_scroll_speed() = 0;
    } else if (max_scroll < (s32)scroll_y) {
        nm::bracket_scroll_y() = (s16)max_scroll;
        nm::bracket_scroll_speed() = 0;
    }

    s32 max_slide = ((s32)nm::entrant_count() - 8) * 0xE;
    s16 slide_off = nm::select_slide_offset();
    if (slide_off < 0) {
        nm::select_slide_offset() = 0;
        nm::select_slide_speed() = 0;
    } else if (max_slide < (s32)slide_off) {
        nm::select_slide_offset() = (s16)max_slide;
        nm::select_slide_speed() = 0;
    }

    s32 row_y = (s32)(s16)((s32)nm::bracket_scroll_y() / 14);
    u32 tourn_rows = static_cast<u32>(P<void>(nm::view::MenuScreenView(nm::addr::tournament_screen_record).rows()).a);
    nm::view::MenuRowView(nm::view::MenuRowView(tourn_rows)[19u].addr()).label() = (s16)(row_y + 0xC00);
    s32 col_x = (s32)(s16)((s32)nm::select_slide_offset() / 14);

    if (prev_slide_spd != 0 || nm::select_slide_speed() != 0 || prev_scroll_spd != 0 || nm::bracket_scroll_speed() != 0) {
        nm::view::MenuRowView(bracket).x() = (f32)(nm::f64_26() - (f64)(s32)(s16)((s32)nm::select_slide_offset() % 14));
        nm::view::MenuRowView(bracket).y() = (f32)(nm::f64_28() - (f64)(s32)(s16)((s32)nm::bracket_scroll_y() % 14));
        nm::view::MenuRowView(bracket)[18u].x() = (f32)(nm::f64_minus_30_2() - (f64)nm::select_slide_offset());
        nm::view::MenuRowView(nm::view::MenuRowView(bracket)[18u].addr()).kind_data() = (s16)col_x;
        nm::view::MenuRowView(bracket).kind_data() = (u16)((row_y * 0x10) | col_x);
        nm::view::MenuRowView(bracket)[17u].y() = (f32)(nm::f64_minus_28() - (f64)nm::bracket_scroll_y());
        if (nm::select_slide_speed() != 0) {
            nm::view::MenuRowView(nm::view::MenuRowView(bracket)[18u].addr()).kind_data() = (s16)(col_x | 0x8000);
        }
        nm::view::MenuRowView(nm::view::MenuRowView(bracket)[17u].addr()).kind_data() = (s16)row_y;
        if (nm::bracket_scroll_speed() != 0) {
            nm::view::MenuRowView(nm::view::MenuRowView(bracket)[17u].addr()).kind_data() = (s16)(row_y | 0x8000);
        }

        if (nm::entrant_count() > 0) {
            f64 base_y = nm::f64_minus_21();
            u32 row = bracket;
            s32 y_off = 0;
            s32 i = 0;
            do {
                nm::view::MenuRowView(row)[1].y() = (f32)(((f64)y_off + base_y) - (f64)nm::bracket_scroll_y());
                bool visible;
                if (nm::bracket_scroll_speed() != 0) {
                    visible = (i >= row_y - 1 && i <= row_y + 8);
                } else {
                    visible = (i >= row_y && i <= row_y + 7);
                }
                nm::view::MenuRowView(row)[1].kind_data_s() = visible ? 0 : 1;
                row += 0x88u;
                i += 1;
                y_off += 0xE;
            } while (i < (s32)nm::entrant_count());
        }

        if (nm::bracket_scroll_speed() != 0 || nm::select_slide_speed() != 0) {
            nm::view::MenuRowView(bracket).kind_data() = (u16)(nm::view::MenuRowView(bracket).kind_data() | 0x8000u);
            return -1;
        }
    }
    return 0;
}

// func_800F3D70 (ai_choose_on_apron_in_tag_match)
// CPU opponent on the apron in a tag match: comes in when free to act and an opponent is in the ring
// or outside, may strike at anyone who strays close, returns to its corner when away from it, and
// otherwise taunts or picks from the apron plan table.
void gcf_ai_choose_on_apron_in_tag_match(void) {
    s32 count = nm_slot_count();

    if (native::pmc_non_legal_man_free_to_act((s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) != 0) {
        u32 tgt = nm::ref<u32>(nm::addr::ai_target_now);
        u32 other = ((nm::view::WrestlerView(tgt).control_flags() & 0x10u) != 0u) ? nm::ref<u32>(nm::addr::ai_other_man) : tgt;
        u16 ab = nm::view::WrestlerView(other).area_bits();
        if ((ab & 1u) != 0u) {
            if ((nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits() & 2u) != 0u) {
                native::ai_set_plan(0x21);
            }
        } else if ((ab & 4u) != 0u) {
            s32 q = native::math_quadrant_of_vector((s32)(other + 0x120u));
            s32 plan = (nm::view::AiRecordView(nm::ai_record_now()).own_vector_quadrant() == q) ? 0x23 : 0x21;
            native::ai_set_plan(plan);
        }
        return;
    }

    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) != 0) {
        u32 w = static_cast<u32>(nm::first_wrestler());
        f64 lim = nm::f64_160_7();
        s32 i = 0;
        do {
            if (nm::view::WrestlerView(w).slot() != nm::view::WrestlerView(nm::ai_wrestler_now()).slot() && nm::view::WrestlerView(w).state() == 3) {
                f32 out[9]{};
                native::math_measure_between_points_native(
                    native::math_read_vec3(w + 0x120u),
                    native::math_read_vec3(nm::addr::ai_own_x),
                    out);
                if ((f64)out[4] < lim) {
                    s32 ang = LIFT_TRUNC_W_S(out[7]);
                    s32 diff = native::math_angle_difference(ang, nm::view::WrestlerView(w).facing());
                    if (native::math_iabs(diff) < 0x11C) {
                        s32 chance = (nm::view::WrestlerView(w).slot() == nm::view::WrestlerView(nm::ai_partner_now()).slot()) ? 0x190 : 0x320;
                        if (native::core_chance_in_1000(chance) != 0) {
                            native::ai_set_plan(7);
                            return;
                        }
                    }
                }
            }
            w += 0x358u;
            i += 1;
        } while (i < count);
    }

    if (native::ai_off_own_corner() != 0) {
        native::ai_set_plan(0x3C);
        return;
    }

    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 tgt_sit = nm::view::AiRecordView(ai).target_situation();
    f64 est = 0.0;
    bool far_or_down = ((u32)(tgt_sit - 0xF) < 2u) || (tgt_sit == 0x13);
    if (!far_or_down) {
        est = (f64)nm::view::AiRecordView(ai).estimate_of_68();
        far_or_down = (nm::f64_250_2() < est);
    }
    if (far_or_down) {
        s32 ch49 = *P<s16>(nm::addr::ai_tag_apron_plan_49_chances + (u32)(nm::ai_personality_2() * 2));
        if (native::core_chance_in_1000(ch49) == 0 ||
            static_cast<s32>(native::qcs_count_recent_states((s32)nm::view::WrestlerView(nm::ai_target_now()).slot(), 0x1B, 0x10, 1)) != 0) {
            native::ai_pick_plan_from_table((s32)nm::addr::ai_tag_apron_plan_table);
        } else {
            native::ai_set_plan(0x31);
        }
        return;
    }

    if (est < nm::f64_160_8() && native::core_chance_in_1000(nm::view::AiRecordView(ai).skill_chance()) != 0) {
        if (nm::view::WrestlerView(nm::ai_target_now()).target_slot() == (s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) {
            s32 ts2 = nm::view::AiRecordView(nm::ai_record_now()).target_situation();
            if (ts2 == 8) {
                s32 ch = *P<s16>(nm::addr::ai_tag_apron_strike_plan_7_chances + (u32)(nm::ai_difficulty_index() * 2));
                if (native::core_chance_in_1000(ch) != 0) {
                    native::ai_set_plan(7);
                    return;
                }
            } else if (ts2 == 0xB) {
                s32 ch = *P<s16>(nm::addr::ai_tag_apron_grapple_plan_7_chances + (u32)(nm::ai_mash_level() * 2));
                if (native::core_chance_in_1000(ch) != 0) {
                    native::ai_set_plan(7);
                    return;
                }
            }
        }
        if ((nm::view::WrestlerView(nm::ai_target_now()).flags_80() & 1u) == 0u &&
            (f64)nm::view::AiRecordView(nm::ai_record_now()).target_distance() < nm::f64_130_3()) {
            s32 ch1 = *P<s16>(nm::addr::ai_tag_apron_plan_6_chances + (u32)(nm::ai_chance_index() * 2));
            if (native::core_chance_in_1000(ch1) != 0) {
                s32 ch2 = *P<s16>(nm::addr::ai_tag_apron_plan_6_chances_2 + (u32)(nm::ai_difficulty() * 2));
                if (native::core_chance_in_1000(ch2) != 0) {
                    if ((nm::view::WrestlerView(nm::ai_target_now()).flags_80() & 4u) == 0u) {
                        native::ai_set_plan(6);
                    }
                } else {
                    if ((nm::view::WrestlerView(nm::ai_target_now()).flags_80() & 2u) == 0u) {
                        native::ai_set_plan(1);
                    }
                }
            }
        }
    }
}

// func_80110504 (menu_row_step_allowed)
// Decides what happens when a menu row is activated: rows with help text show it page by page before
// starting, and locked rows show the reason why they cannot be used. Returns 0 when the row may
// proceed, -1 otherwise.
s32 gcf_menu_row_step_allowed(P<void> row) {
    u16 help = nm::view::MenuRowView(row).help_text();
    if (help != 0u) {
        s32 pt = native::gta_show_text_read_page_turn(0xF0CF, 0);
        if (pt < 0) {
            native::maf_start_match_transition(P<void>((s32)row.a), (s32)nm::view::MenuRowView(row).help_text(), 0);
            return 0;
        }
    }

    u32 def = static_cast<u32>(P<void>(nm::view::MenuRowView(row).def()).a);
    if (nm::view::MenuRowDefView(def).action() == 0x41F) {
        s32 mc = native::ovl_menu_context();
        if (mc != 0xC) {
            native::gta_show_text_read_page_turn(0xF0D0, (s32)nm::view::MenuRowView(row).help_text());
        }
        return -1;
    }

    auto show_turn = [&](s32 msg_id) -> s32 {
        native::gta_show_text_read_page_turn(msg_id, 0);
        return -1;
    };

    s32 idx = (s32)(s16)((s32)static_cast<u16>(nm::menu_screen()) - 5);
    if ((u32)idx < 0x13u) {
        switch (idx) {
        case 0:
        case 4:
            if (native::ovl_menu_context() != 2) {
                return show_turn(0xF0D2);
            }
            break;
        case 1:
        case 2:
        case 7:
            return show_turn(0xF0D2);
        case 5: {
            u32 diff = (u32)((s32)nm::button_row_label_set() - 0x85);
            if (diff < 3u) {
                native::gta_show_text_read_page_turn(0xF0D1, -1);
            }
            return -1;
        }
        case 10:
            if (nm::card_mode() == 2u && (u32)((s32)nm::button_row_label_set() - 0x101) >= 2u) {
                return show_turn(0xF0D1);
            }
            break;
        case 13:
            if (native::ovl_menu_context() == 0xA) {
                return show_turn(0xF0D2);
            }
            break;
        case 16: {
            s8 editable = nm::page_editable();
            if (editable == 0) {
                return show_turn(0xF0D3);
            }
            s32 mc = native::ovl_menu_context();
            if (mc != 2 || nm::card_mode() == 1u) {
                return show_turn(0xF0D2);
            }
            break;
        }
        case 18:
            if (nm::story_page_moving() == 1u) {
                return show_turn(0xF0D1);
            }
            break;
        default:
            break;
        }
    }
    return -1;
}

// func_8013EE04 (field_entry_done)
// Called when a text or number field has been entered: stores the value where the field belongs (title
// reign, card match, measure, seeding and so on) and returns to the right screen.
s32 gcf_field_entry_done(s32 action) {
    s32 label = nm::field_label();
    nm::menu_sound() = 0x402;
    s32 next_screen = 0x200;
    s32 extra = native::sh_field_extra(label);
    s32 fl = nm::field_label();

    if (fl == 0x5117) {
        native::sls_store_title_reign_edit();
        next_screen = native::wr_continue_without_title();
        native::gla_title_history_action(nm::title_on_the_line());
        u32 rows = static_cast<u32>(nm::screen_record_now());
        nm::view::MenuRowView(nm::view::MenuRowView(rows)[10u].addr()).kind_data() = 0x800;
        native::ctrl_set_title_page_buttons(2);
        native::save_push_screen_history(0x1E, (s32)nm::keyboard_button_row());
    } else if (fl == 0x5112) {
        s8 card = nm::card();
        *P<s8>(nm::addr::card_measure + (u32)(card * 0x36)) = (s8)nm::measure_value();
    } else {
        s32 not_blank = native::qcs_text_is_not_blank(P<u8>(nm::addr::keyboard_buffer));
        if (not_blank == 0 && nm::field_label() != 0x5114) {
            nm::menu_sound() = 0x403;
            next_screen = action;
        } else {
            native::eng_load_field_into_keyboard(nm::field_label());
            s32 fl2 = nm::field_label();
            if ((u32)(fl2 - 0x510C) < 0xEu) {
                switch (fl2) {
                case 0x5114:
                    next_screen = native::maf_store_card_match();
                    break;
                case 0x5115: {
                    s16 cur = nm::view::MenuScreenView(nm::addr::keyboard_screen_record).cursor();
                    next_screen = 0xE;
                    native::save_push_screen_history(0x1E, (s32)cur);
                    native::gta_init_menu_screen_14();
                    break;
                }
                case 0x5116: {
                    s32 entry = nm::title_reign_entry();
                    if (entry >= 2) {
                        native::wr_pick_title_reign_entry(entry);
                    }
                    native::sls_open_field_editor(0x5117);
                    next_screen = action;
                    break;
                }
                case 0x5118: {
                    s16 cur = nm::view::MenuScreenView(nm::addr::keyboard_screen_record).cursor();
                    nm::tournament_kind() = 1;
                    native::save_push_screen_history(0x1E, (s32)cur);
                    native::brc_copy_picks_to_entry_records();
                    native::gwm_init_tournament_entrants();
                    native::tfs_start_tournament();
                    next_screen = native::gwm_layout_seeding_page_rows();
                    break;
                }
                case 0x5119: {
                    s16 cur = nm::view::MenuScreenView(nm::addr::keyboard_screen_record).cursor();
                    native::save_push_screen_history(0x1E, (s32)cur);
                    nm::seeding_choice() = nm::seeding_choice() + 1;
                    next_screen = native::gwm_layout_seeding_page_rows();
                    break;
                }
                default:
                    break;
                }
            }
        }
    }

    if (next_screen == 0x200 && (extra & 8) != 0) {
        native::tfs_set_card_progress_buttons();
    }
    return next_screen;
}

// func_80003138 (graphics_thread_main)
// Graphics thread main loop: waits for a frame request, takes the frame, replies, then builds the
// frame's draw groups between retrace messages; a reset (pre-NMI) message blanks the screen and mutes
// the sound.
void gcf_graphics_thread_main(void) {
    s32 msg_slot = 0;
    s32 buf_toggle = 0;
    u32 retraces = 2u;
    u32 pending_tasks = 0u;
    s32 frame_idx = 0;

    auto handle_client_msg = [&](s16 msg_type) {
        if (msg_type == 1) {
            retraces += 1u;
        } else if (msg_type == 2) {
            pending_tasks -= 1u;
        } else if (msg_type == 4) {
                    nm::reset_pre_nmi_seen() = 1;
            pending_tasks += 0x40u;
            native::os_vi_set_y_scale(1.0f);
            native::os_vi_black(1);
            native::aud_stop_sound_and_mute();
        }
    };

    for (;;) {
        native::os_recv_mesg_native((s32)nm::addr::graphics_request_queue, nullptr, 1);
        u32 task_frame = nm::ref<u32>(nm::addr::graphics_task_frame);
        if (task_frame != 0u) {
            native::util_set_rom_read_piece_size(0);
            u32 fb = ((buf_toggle & 1) != 0) ? nm::addr::frame_buffer_a : 0x80600000u;
            *P<s32>(task_frame) = (s32)fb;
            buf_toggle ^= 1;
            native::hooks_frame_take((s32)(s16)frame_idx);
        }
        native::os_send_mesg((s32)nm::addr::graphics_reply_queue, 0, 1);

        while (retraces < 2u) {
            native::os_recv_mesg_native((s32)nm::addr::graphics_client_queue, &msg_slot, 1);
            u32 msg_ptr = (u32)msg_slot;
            handle_client_msg(*P<s16>(msg_ptr));
        }

        if (task_frame == 0u) {
            continue;
        }

        retraces = 0u;
        native::rom_os_writeback_dcache_all();
        s32 group = 0;
        do {
            while ((s32)(s16)group < (s32)nm::draw_group_count() && pending_tasks < 2u) {
                s32 g = (s32)(s16)group;
                group = native::rom_build_frame((s32)task_frame, (s32)(s16)frame_idx, g);
                pending_tasks += 1u;
            }
            native::os_recv_mesg_native((s32)nm::addr::graphics_client_queue, &msg_slot, 1);
            u32 msg_ptr = (u32)msg_slot;
            handle_client_msg(*P<s16>(msg_ptr));
        } while ((s32)(s16)group < (s32)nm::draw_group_count() || pending_tasks != 0u);
        frame_idx ^= 1;
    }
}

// func_8013F9DC (wrestler_state_78_recovering)
// Wrestler state 78 (recovering after being knocked down): plays the get-up sequence, allowing a
// ground grapple, a partner's save or a roll, and returns to standing.
void gcf_wrestler_state_78_recovering(P<void> step) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(w).phase());
    bool run_wall_push = true;

    auto advance_phase = [&]() {
        u32 rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 next_phase = static_cast<u32>(nm::view::WrestlerView(rec).phase()) + 1u;
        nm::view::WrestlerView(rec).phase() = next_phase;
    };

    if (phase < 5u) {
        switch (phase) {
        // Phase 0: start the animation.
        case 0: {
            s32 file = native::gameplay_knocked_down_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 6);
            advance_phase();
            break;
        }
        // Phase 1: start the animation.
        case 1: {
            u32 rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            if (nm::view::WrestlerView(rec).anim_frames_left() == 1) {
                native::wrs_finish_animation_file((s32)rec);
                native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x2F8B, 1);
                nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).phase() = 3;
            }
            break;
        }
        case 2:
            advance_phase();
            [[fallthrough]];
        // Phase 3: start the animation; may change state.
        case 3: {
            bool do_rise = true;
            if (native::pmc_match_play_on_hold() == 0) {
                u16 held = nm::view::StepContextView(step).controls_held();
                if (native::glc_start_ground_grapple(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), (s32)held) != 0) {
                    u32 w8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    u16 nf = (u16)(nm::view::WrestlerView(w8).flags_8a() | 8u);
                    nm::view::WrestlerView(w8).flags_8a() = nf;
                    do_rise = false;
                    run_wall_push = false;
                } else {
                    s32 taunt = nm::view::StepContextView(step).taunt_input();
                    if (taunt != 0) {
                        native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x1B);
                        nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).phase() = 2;
                        do_rise = false;
                        run_wall_push = false;
                    } else if (native::gwm_try_tag_partner_save((s32)step.a) != 0) {
                        do_rise = false;
                        run_wall_push = false;
                    }
                }
            }
            if (do_rise) {
                native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x2F7D, 1);
                u32 w11 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 diff = native::math_angle_difference(nm::view::WrestlerView(w11).travel_angle(), nm::view::WrestlerView(w11).facing());
                u32 w12 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 turn = LIFT_DIV(diff, (s32)nm::view::WrestlerView(w12).anim_param());
                nm::view::WrestlerView(w12).slide_turn() = turn;
                advance_phase();
            }
            break;
        }
        // Phase 4: handle the end of the animation.
        case 4: {
            u32 w13 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 nf = native::math_add_angles(nm::view::WrestlerView(w13).facing(), nm::view::WrestlerView(w13).slide_turn());
            nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).facing() = nf;
            native::maf_on_animation_ending((s32)step.a, 0);
            break;
        }
        default:
            break;
        }
    } else {
    }

    if (run_wall_push) {
        native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
        native::eng_push_out_of_walls(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000, 0, 0xFFFFE);
    }
}

// Host-string companion for func_800090CC (draw_text_into_texture).
void gcf_draw_text_into_texture_host(P<void> record, s32 style, const u8* host_str) {
    nm::text_outline_colour() = 1;
    u8 glyph_col;
    switch (style & 0x700) {
    case 0x000: glyph_col = 0xFu; break;
    case 0x100: glyph_col = 0xAu; break;
    case 0x200: glyph_col = 0xCu; break;
    case 0x300: glyph_col = 0xDu; break;
    case 0x400: glyph_col = 0xBu; break;
    case 0x600: glyph_col = 6u; break;
    case 0x700: glyph_col = 7u; break;
    default: glyph_col = 1u; break;
    }
    nm::text_glyph_colour() = glyph_col;
    nm::text_current_colour() = nm::text_glyph_colour();

    u32 idx = 0u;
    s32 slant = nm::text_slant_rows();
    s32 x = ((style & 2) != 0) ? ((s32)nm::view::TextTextureRecordView(record).stride() - slant) : slant;
    s32 y = slant;
    s32 line_h = ((style & 0x8000) != 0) ? 0x18 : 0xE;
    bool rtl = ((style & 2) != 0);
    s32 stop = 0;

    while (host_str[idx] != 0u && stop == 0) {
        u8 ch = host_str[idx];
        s32 adv = 0;
        switch (ch) {
        case 0x0Au:
            if ((style & 1) != 0) {
                stop = 1;
            } else {
                x = rtl ? (s32)nm::view::TextTextureRecordView(record).stride() : 0;
                y += line_h;
                idx += 1u;
            }
            break;
        case 0x23u: {
            u8 next = host_str[idx + 1u];
            if (next == ch) {
                adv = nm_arg<s32>(native::maf_draw_glyph_into_texture_char(ch, static_cast<s32>(P<void>(nm::view::TextTextureRecordView(record).texture()).a), x, y, (s32)nm::view::TextTextureRecordView(record).width(), style));
            } else {
                adv = nm_arg<s32>(native::core_digit_value((s32)next));
            }
            idx += (next != 0u) ? 2u : 1u;
            break;
        }
        case 0x24u: {
            u8 next = host_str[idx + 1u];
            if (next == ch) {
                adv = nm_arg<s32>(native::maf_draw_glyph_into_texture_char(ch, static_cast<s32>(P<void>(nm::view::TextTextureRecordView(record).texture()).a), x, y, (s32)nm::view::TextTextureRecordView(record).width(), style));
            } else {
                adv = nm_arg<s32>(native::agm_draw_icon_into_texture((s32)next, static_cast<s32>(P<void>(nm::view::TextTextureRecordView(record).texture()).a), x, y, (s32)nm::view::TextTextureRecordView(record).width(), style));
            }
            idx += (next != 0u) ? 2u : 1u;
            break;
        }
        case 0x25u: {
            u8 next = host_str[idx + 1u];
            if (next == ch) {
                idx += 2u;
                adv = nm_arg<s32>(native::maf_draw_glyph_into_texture_char(ch, static_cast<s32>(P<void>(nm::view::TextTextureRecordView(record).texture()).a), x, y, (s32)nm::view::TextTextureRecordView(record).width(), style));
            } else if (next == 0u || host_str[idx + 2u] == 0u || host_str[idx + 3u] == 0u) {
                stop = 1;
            } else {
                s32 id = gcf_host_escape_name_superstar(&host_str[idx + 1u]);
                s32 costume = gcf_host_escape_name_costume(&host_str[idx + 1u]);
                s32 name = native::menu_superstar_short_name(id, costume);
                s32 cx = x;
                s32 tex = static_cast<s32>(P<void>(nm::view::TextTextureRecordView(record).texture()).a);
                s32 w = (s32)nm::view::TextTextureRecordView(record).width();
                while (*P<u8>((u32)name) != 0) {
                    s32 gw = native::maf_draw_glyph_into_texture(name, tex, cx, y, w, style);
                    name += native::gta_character_size(name);
                    cx += (style & 2) ? -gw : gw;
                    adv += gw;
                }
                idx += 4u;
            }
            break;
        }
        case 0x40u: {
            u8 next = host_str[idx + 1u];
            if (next == ch) {
                adv = native::maf_draw_glyph_into_texture_char(ch, static_cast<s32>(P<void>(nm::view::TextTextureRecordView(record).texture()).a), x, y, (s32)nm::view::TextTextureRecordView(record).width(), style);
                idx += 2u;
            } else {
                idx += (next != 0u) ? 2u : 1u;
                nm::text_glyph_colour() = (u8)nm_arg<s32>(native::hfs_text_colour_index((s32)next));
            }
            break;
        }
        default: {
            adv = native::maf_draw_glyph_into_texture_char(ch, static_cast<s32>(P<void>(nm::view::TextTextureRecordView(record).texture()).a), x, y, (s32)nm::view::TextTextureRecordView(record).width(), style);
            u32 step = gcf_host_char_size(ch);
            idx += (step == 2u && host_str[idx + 1u] == 0u) ? 1u : step;
            break;
        }
        }
        if (rtl) {
            x -= adv;
        } else {
            x += adv;
        }
    }
}

// func_800090CC (draw_text_into_texture)
// Renders a text string into a text texture: draws each glyph, icon and escape-coded name with the
// current colour and outline, advancing line by line.
void gcf_draw_text_into_texture(P<void> record, s32 style) {
    nm::text_outline_colour() = 1;
    u8 glyph_col;
    switch (style & 0x700) {
    case 0x000: glyph_col = 0xFu; break;
    case 0x100: glyph_col = 0xAu; break;
    case 0x200: glyph_col = 0xCu; break;
    case 0x300: glyph_col = 0xDu; break;
    case 0x400: glyph_col = 0xBu; break;
    case 0x600: glyph_col = 6u; break;
    case 0x700: glyph_col = 7u; break;
    default: glyph_col = 1u; break;
    }
    nm::text_glyph_colour() = glyph_col;
    nm::text_current_colour() = nm::text_glyph_colour();

    u32 cursor = *P<u32>(record.a);
    s32 slant = nm::text_slant_rows();
    s32 x = ((style & 2) != 0) ? ((s32)nm::view::TextTextureRecordView(record).stride() - slant) : slant;
    s32 y = slant;
    s32 line_h = ((style & 0x8000) != 0) ? 0x18 : 0xE;
    bool rtl = ((style & 2) != 0);
    s32 stop = 0;

    while (*P<u8>(cursor) != 0u && stop == 0) {
        u8 ch = *P<u8>(cursor);
        s32 adv = 0;
        switch (ch) {
        case 0x0Au:
            if ((style & 1) != 0) {
                stop = 1;
            } else {
                x = rtl ? (s32)nm::view::TextTextureRecordView(record).stride() : 0;
                y += line_h;
                cursor += 1u;
            }
            break;
        case 0x23u: {
            u8 next = nm::view::CharPairView(cursor).c1();
            if (next == ch) {
                adv = nm_arg<s32>(native::maf_draw_glyph_into_texture((s32)cursor, static_cast<s32>(P<void>(nm::view::TextTextureRecordView(record).texture()).a), x, y, (s32)nm::view::TextTextureRecordView(record).width(), style));
            } else {
                adv = nm_arg<s32>(native::core_digit_value((s32)next));
            }
            cursor += 2u;
            break;
        }
        case 0x24u: {
            u8 next = nm::view::CharPairView(cursor).c1();
            if (next == ch) {
                adv = nm_arg<s32>(native::maf_draw_glyph_into_texture((s32)cursor, static_cast<s32>(P<void>(nm::view::TextTextureRecordView(record).texture()).a), x, y, (s32)nm::view::TextTextureRecordView(record).width(), style));
            } else {
                adv = nm_arg<s32>(native::agm_draw_icon_into_texture((s32)next, static_cast<s32>(P<void>(nm::view::TextTextureRecordView(record).texture()).a), x, y, (s32)nm::view::TextTextureRecordView(record).width(), style));
            }
            cursor += 2u;
            break;
        }
        case 0x25u: {
            u32 esc = cursor + 1u;
            if (nm::view::CharPairView(cursor).c1() == ch) {
                u32 c = cursor;
                cursor += 2u;
                adv = nm_arg<s32>(native::maf_draw_glyph_into_texture((s32)c, static_cast<s32>(P<void>(nm::view::TextTextureRecordView(record).texture()).a), x, y, (s32)nm::view::TextTextureRecordView(record).width(), style));
            } else {
                cursor += 4u;
                adv = nm_arg<s32>(native::brc_draw_escape_name_into_texture((s32)esc, static_cast<s32>(P<void>(nm::view::TextTextureRecordView(record).texture()).a), x, y, (s32)nm::view::TextTextureRecordView(record).width(), style));
            }
            break;
        }
        case 0x40u: {
            u8 next = nm::view::CharPairView(cursor).c1();
            if (next == ch) {
                adv = native::maf_draw_glyph_into_texture((s32)cursor, static_cast<s32>(P<void>(nm::view::TextTextureRecordView(record).texture()).a), x, y, (s32)nm::view::TextTextureRecordView(record).width(), style);
                cursor += 2u;
            } else {
                cursor += 2u;
                nm::text_glyph_colour() = (u8)nm_arg<s32>(native::hfs_text_colour_index((s32)next));
            }
            break;
        }
        default:
            adv = native::maf_draw_glyph_into_texture((s32)cursor, static_cast<s32>(P<void>(nm::view::TextTextureRecordView(record).texture()).a), x, y, (s32)nm::view::TextTextureRecordView(record).width(), style);
            cursor += (u32)native::gta_character_size((s32)cursor);
            break;
        }
        if (rtl) {
            x -= adv;
        } else {
            x += adv;
        }
    }
}

// func_80100174 (ai_plan_16_17_18_grab_runner)
// CPU plans 0x10/0x11/0x12 (16-18): face a running target, wait until he is within the plan's
// distance, then hold the grab button for a few frames (plan 0x12 with the special flagged) and keep
// holding through the catch.
void gcf_ai_plan_16_17_18_grab_runner(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();

    auto advance_step = [&]() {
        u32 cur = nm::ref<u32>(nm::addr::ai_record_now);
        s32 next_step = nm::view::AiRecordView(cur).plan_step() + 1;
        nm::view::AiRecordView(cur).plan_step() = next_step;
    };

    // Plan step 0: may change plan.
    if (plan_step == 0) {
        if (nm::view::AiRecordView(ai).target_situation() != 3) {
            native::ai_set_plan(0);
        }
        s32 f_own = nm::view::WrestlerView(nm::ai_wrestler_now()).facing();
        s32 f_tgt = nm::view::WrestlerView(nm::ai_target_now()).facing();
        s32 mag = native::math_iabs(native::math_angle_difference(f_own, f_tgt));
        s32 lt1793 = (mag < 0x701) ? 1 : 0;
        if (lt1793 == 0) {
            advance_step();
        }
    // Plan step 1: may change plan.
    } else if (plan_step == 1) {
        s32 plan = nm::view::AiRecordView(ai).plan();
        if (plan == 0x10 || plan == 0x12) {
            u32 ai_cur = nm::ref<u32>(nm::addr::ai_record_now);
            if ((f64)nm::view::AiRecordView(ai_cur).estimate_of_68() < nm::f64_150_4()) {
                nm::view::AiRecordView(ai_cur).step_counter() = 3;
                nm::view::AiRecordView(ai_cur).plan_step() = nm::view::AiRecordView(ai_cur).plan_step() + 1;
            }
        } else if (plan == 0x11) {
            if ((f64)nm::view::AiRecordView(ai).estimate_of_68() < nm::f64_200_14()) {
                nm::view::AiRecordView(ai).step_counter() = 0xF;
                nm::view::AiRecordView(ai).plan_step() = nm::view::AiRecordView(ai).plan_step() + 1;
            }
        }
        if (nm::view::AiRecordView(nm::ai_record_now()).target_situation() != 3) {
            native::ai_set_plan(0);
        }
    // Plan step 2: set the pad input; may change plan.
    } else if (plan_step == 2) {
        s32 cnt = nm::view::AiRecordView(ai).step_counter() - 1;
        nm::view::AiRecordView(ai).step_counter() = cnt;
        if (cnt > 0) {
            if (nm::view::AiRecordView(ai).plan() == 0x12 && (nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 4u) != 0u) {
                nm::view::AiRecordView(ai).special_byte_13() = 0x50;
            } else {
                nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = (s16)0x8000;
            }
        }
        s32 own_sit = nm::view::AiRecordView(nm::ai_record_now()).own_situation();
        if (own_sit == 0xB) {
            advance_step();
        } else if (own_sit != 1) {
            native::ai_set_plan(0);
        }
    // Plan step 3: set the pad input; may change plan.
    } else if (plan_step == 3) {
        if (nm::view::AiRecordView(ai).own_situation() == 0xB) {
            s32 cnt = nm::view::AiRecordView(ai).step_counter() - 1;
            nm::view::AiRecordView(ai).step_counter() = cnt;
            if (cnt > 0) {
                nm::view::AiRecordView(ai).buttons_held() = (s16)0x8000;
            }
        } else {
            native::ai_set_plan(0);
        }
    } else {
    }
}

// func_801237A4 (wrestler_state_35_strike_follow_up)
// Wrestler state 35 (strike follow-up): sets the chained move and animation, turns toward the target,
// applies the strike inside its window and keeps the two apart.
void gcf_wrestler_state_35_strike_follow_up(P<void> step) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 phase = static_cast<u32>(nm::view::WrestlerView(w).phase());
    if (phase >= 5u) {
        return;
    }

    switch (phase) {
    // Phase 0: set the move.
    case 0: {
        u8 atk = nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).attack_input();
        s32 entry;
        if ((atk & 0x10u) != 0u) {
            entry = 0xBE;
        } else if ((atk & 0x20u) != 0u) {
            entry = 0xBC;
        } else {
            entry = 0xBA;
        }
        native::gameplay_wrestler_set_move(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), nm::view::StepContextView(step).slot(), entry);
        native::eng_set_phase(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 2);
        break;
    }
    // Phase 1: set the move.
    case 1: {
        u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 mv = static_cast<u32>(P<void>(nm::view::WrestlerView(w3).move_record()).a);
        s32 reach = nm::view::MoveRecordView(mv).reach();
        native::gameplay_wrestler_set_move((s32)w3, nm::view::StepContextView(step).slot(), reach);
        u32 w4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 next_phase = static_cast<u32>(nm::view::WrestlerView(w4).phase()) + 1u;
        nm::view::WrestlerView(w4).phase() = next_phase;
        [[fallthrough]];
    }
    // Phase 2: start the animation.
    case 2: {
        s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 3);
        u32 w6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(w6).phase() = static_cast<u32>(nm::view::WrestlerView(w6).phase()) + 1u;
        [[fallthrough]];
    }
    // Phase 3: apply the strike.
    case 3: {
        s32 slot2 = nm::view::StepContextView(step).slot();
        nm::scene_word() = nm::scene_word() & ~(*P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot2 * 4)));
        u32 w7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u8 win_start = nm::view::WrestlerView(w7).window_start_frame();
        s16 af = nm::view::WrestlerView(w7).anim_frame();
        if ((s32)af < (s32)((u32)win_start >> 1)) {
            native::pmc_turn_toward((s32)w7, nm::view::WrestlerView(w7).travel_angle(), 0x16, 0);
        } else if ((s32)af < (s32)win_start) {
            native::pmc_turn_toward((s32)w7, nm::view::WrestlerView(w7).travel_angle(), 0xB, 0);
        }
        s32 tgt = native::gla_find_strike_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0, 1);
        if (tgt != -1) {
            u32 w9 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            u32 next_phase = static_cast<u32>(nm::view::WrestlerView(w9).phase()) + 1u;
            nm::view::WrestlerView(w9).phase() = next_phase;
            native::glb_apply_strike_to_target(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), tgt, 2);
        }
        [[fallthrough]];
    }
    // Phase 4: keep clear of walls; handle the end of the animation.
    case 4:
        native::phys_keep_apart_during_move(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        native::core_push_out_of_walls_striking(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        native::maf_on_animation_ending((s32)step.a, 0);
        break;
    default:
        break;
    }
}

// func_800DAF18 (run_pause_menu)
// Runs the pause menu for the pausing player: cursor movement over the available rows, toggles for two
// options and the camera mode, the yes/no question for ending the match, drawing the menu and shade,
// and restoring music volume on the way out. Returns the non-zero choice that ends the pause.
s32 gcf_run_pause_menu(s32 player) {
    s32 closed = 0;
    s32 choice = 0;
    u32 dl = *P<u32>(nm::addr::pause_display_lists + (u32)((s32)nm::pause_list_index() * 4));
    s32 p = (s32)(s16)player;

    if (p != 0) {
        nm::ref<s16>(nm::addr::pause_player) = (s16)(player - 1);
        s32 shade = native::gea_draw_pause_shade_dl(dl, 1);
        if ((s16)shade == 0) {
            nm::pause_question() = 0;
            nm::pause_menu_cursor() = 0u;
        } else {
            s16 q = nm::pause_question();
            u32 pad_addr = nm::addr::controller_pressed + (u32)((p - 1) * 0xC);
            if (q == 0) {
                if ((*P<u16>(pad_addr) & 0x800u) != 0u) {
                    do {
                        u16 c = (u16)(nm::pause_menu_cursor() - 1u);
                        if ((c & 0x8000u) != 0u) {
                            c = 5u;
                        }
                        nm::pause_menu_cursor() = c;
                    } while (*P<s8>(nm::addr::pause_row_unavailable + (u32)(s32)(s16)nm::ref<s16>(nm::addr::pause_menu_cursor)) < 0);
                    native::awa_set_sound_reverb_send(native::aud_play_menu_sound(0x406), 0);
                }
                if ((*P<u16>(pad_addr) & 0x400u) != 0u) {
                    do {
                        u16 c = (u16)(nm::pause_menu_cursor() + 1u);
                        if ((s16)c >= 6) {
                            c = 0u;
                        }
                        nm::pause_menu_cursor() = c;
                    } while (*P<s8>(nm::addr::pause_row_unavailable + (u32)(s32)(s16)nm::ref<s16>(nm::addr::pause_menu_cursor)) < 0);
                    native::awa_set_sound_reverb_send(native::aud_play_menu_sound(0x406), 0);
                }
                if ((*P<u16>(pad_addr) & 0x8000u) != 0u) {
                    s16 cur = nm::ref<s16>(nm::addr::pause_menu_cursor);
                    switch (cur) {
                    case 0:
                        choice = 2;
                        break;
                    case 3:
                        nm::option_9469() = (u8)(nm::option_9469() ^ 1u);
                        break;
                    case 4: {
                        u16 cm = (u16)(static_cast<u16>(nm::pause_camera_mode()) ^ 1u);
                        nm::pause_camera_mode() = static_cast<s16>(cm);
                        native::cam_set_mode((s32)(s16)cm);
                        break;
                    }
                    case 5:
                        nm::option_946a() = (u8)(nm::option_946a() ^ 1u);
                        break;
                    default:
                        nm::pause_question() = 2;
                        break;
                    }
                    native::awa_set_sound_reverb_send(native::aud_play_menu_sound(0x405), 0);
                }
            } else {
                if ((*P<u16>(pad_addr) & 0xC00u) != 0u) {
                    nm::pause_question() = (s16)(((q - 1) ^ 1) + 1);
                    native::awa_set_sound_reverb_send(native::aud_play_menu_sound(0x406), 0);
                }
                if ((*P<u16>(pad_addr) & 0x8000u) != 0u) {
                    s16 q2 = nm::pause_question();
                    if (q2 == 1) {
                        if (nm::ref<s16>(nm::addr::pause_menu_cursor) == 1 && (nm::match_flags() & 0x400000) != 0) {
                            choice = 5;
                        } else {
                            choice = (s32)nm::pause_menu_cursor() + 2;
                            native::otf_end_match_from_pause_menu();
                            nm::match_result_bits() = 0;
                        }
                        s32 vol = (s32)(s16)native::aud_music_volume_for_option();
                        native::chs_set_music_volume(vol);
                    } else {
                        nm::pause_question() = 0;
                    }
                    native::awa_set_sound_reverb_send(native::aud_play_menu_sound(0x405), 0);
                }
            }
            native::maf_draw_pause_menu_dl(dl, 1);
        }
    } else if (nm::pause_shade_up() != 0) {
        closed = native::gea_draw_pause_shade_dl(dl, 0);
    } else {
        native::gea_draw_pause_shade_dl(dl, 1);
    }

    s8 list_idx = nm::pause_list_index();
    s8 next_idx = (s8)(list_idx + 1);
    *P<s32>(dl) = (s32)0xDF000000u;
    nm::view::GfxView(dl).w1() = 0;
    dl += 8u;
    nm::pause_menu_display_list() = *P<s32>(nm::addr::pause_display_lists + (u32)((s32)list_idx * 4));
    nm::pause_list_index() = (s8)((s32)next_idx % 3);

    u32 pf_ptr = nm::ref<u32>(nm::addr::pause_flags);
    if ((s16)closed != 0) {
        if ((*P<s32>(pf_ptr) & 0x80) == 0) {
            s32 vol = (s32)(s16)native::aud_music_volume_for_option();
            native::chs_set_music_volume(vol);
            nm::pause_end_countdown() = 3;
        }
        *P<s32>(nm::ref<u32>(nm::addr::pause_flags)) |= 0x80;
    } else {
        if (nm::pause_end_countdown() >= 0) {
            native::tfs_stop_tracked_sounds();
            u8 cd = (u8)(nm::ref<u8>(nm::addr::pause_end_countdown) - 1u);
            nm::pause_end_countdown() = (s8)cd;
            if ((cd & 0x80u) != 0u) {
                native::awa_set_sound_reverb_send(native::aud_play_menu_sound(0x40C), 0);
            }
        } else {
            native::chs_set_music_volume(0);
        }
        *P<s32>(nm::ref<u32>(nm::addr::pause_flags)) &= ~0x80;
        if ((s16)choice == 0) {
            choice = 1;
        }
    }
    return (s32)(s16)choice;
}

// func_800E6424 (wrestler_state_21_crash_into_wall)
// Wrestler state 21 (crashing into a wall): plays the crash while turning to the wall's angle, allows
// one timed button press to earn a better recovery, then starts the follow-up animation with the
// wall's impact sound and sets his down time.
void gcf_wrestler_state_21_crash_into_wall(P<void> step_context) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).his_record()).a);
    s32 phase = nm::view::WrestlerView(w).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    // Phase 2: set the down time; handle the end of the animation.
    if (phase == 2) {
        if (native::maf_on_animation_ending((s32)step_context.a, 0x24C) != 0) {
            nm::view::WrestlerView(w).down_timer() = (s16)native::gce_compute_down_time(P<void>(w), P<void>(0u), 4u, 0);
            native::gcf_track_mash_presses(P<void>(w), 0, 0, 0);
        }
        return;
    }

    // Phase 3: handle the end of the animation.
    if (phase == 3) {
        native::maf_on_animation_ending((s32)step_context.a, 0x45);
        return;
    }

    // Helper: pin a wrestler cleanly against a rounded corner barricade segment (matching ring-corner state 24)
    // so 0x2F14 (heavy back smash) and 0x2F18 (slumped over rail) rest flush against the barricade pad
    // instead of being pushed 45-65u into mid-air by full-skeleton 0xFFFFE wall push-out.
    auto pin_to_corner_barricade = [](u32 w_addr, u32 wall_addr, f32 inward_off) {
        if (!wall_addr) return;
        const auto wr = nm::view::WallRecordView(wall_addr);
        const f32 nx = wr.normal_x(), nz = wr.normal_z();
        const f32 ax = static_cast<f32>(nm::ref<s16>(wall_addr + 0u));
        const f32 az = static_cast<f32>(nm::ref<s16>(wall_addr + 4u));
        const f32 bx = static_cast<f32>(nm::ref<s16>(wall_addr + 6u));
        const f32 bz = static_cast<f32>(nm::ref<s16>(wall_addr + 10u));
        const f32 sdx = bx - ax, sdz = bz - az;
        const f32 sl2 = sdx * sdx + sdz * sdz;
        f32 t = (sl2 > 1e-3f) ? (((nm::view::WrestlerView(w_addr).x() - ax) * sdx + (nm::view::WrestlerView(w_addr).z() - az) * sdz) / sl2) : 0.5f;
        if (t < 0.22f) t = 0.22f;
        if (t > 0.78f) t = 0.78f;
        nm::view::WrestlerView(w_addr).x() = ax + sdx * t + nx * inward_off;
        nm::view::WrestlerView(w_addr).z() = az + sdz * t + nz * inward_off;
        nm::view::WrestlerView(w_addr).facing() = native::math_angle_of_vector(nx, nz);
    };

    // Phase 4: Native In-Crowd Fighting — dazed & slumped leaning back flush on the rounded corner barricade
    // (0x2F18 loop, mirroring ring-corner state 24) until mash-out / down_timer expires, ready to be toppled
    // over into the crowd by a running strike!
    if (phase == 4) {
        const u32 bar_w = static_cast<u32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
        const bool is_hiac_bay = bar_w != 0u && native::hiac_is_active() &&
            native::hiac_wall_is_breakable_bay(nm::view::WallRecordView(bar_w).wall_number());
        if (bar_w != 0u) {
            pin_to_corner_barricade(w, bar_w, is_hiac_bay ? 22.0f : 18.0f);
            if (is_hiac_bay) native::hiac_wall_groggy_mark((s32)nm::view::WrestlerView(w).slot(), bar_w);
            else             native::crowd_groggy_mark((s32)nm::view::WrestlerView(w).slot(), bar_w);
        }
        if (native::core_count_down_timer_mashing(P<void>(w), (s32)nm::view::StepContextView(step_context).controls_pressed(), 0) != 0) {
            if (is_hiac_bay) native::hiac_wall_groggy_clear((s32)nm::view::WrestlerView(w).slot());
            if (bar_w != 0u) {
                pin_to_corner_barricade(w, bar_w, 30.0f);
            }
            nm::view::WrestlerView(w).phase() = 3;
            native::ama_start_animation((s32)w, 0x2F1A, 2);
            return;
        }
        if (nm::view::WrestlerView(w).anim_frames_left() <= 0) {
            native::ama_start_animation((s32)w, 0x2F18, 0);
        }
        return;
    }

    // Phase 5: Native In-Crowd Fighting & HIAC Breakable Wall/Door — hard back-smash impact (0x2F14);
    // once the heavy impact recoil finishes, settle into the slumped-dazed 0x2F18 loop (Phase 4).
    if (phase == 5) {
        const u32 bar_w = static_cast<u32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
        const bool is_hiac_bay = bar_w != 0u && native::hiac_is_active() &&
            native::hiac_wall_is_breakable_bay(nm::view::WallRecordView(bar_w).wall_number());
        if (bar_w != 0u) {
            pin_to_corner_barricade(w, bar_w, is_hiac_bay ? 22.0f : 18.0f);
            if (is_hiac_bay) native::hiac_wall_groggy_mark((s32)nm::view::WrestlerView(w).slot(), bar_w);
            else             native::crowd_groggy_mark((s32)nm::view::WrestlerView(w).slot(), bar_w);
        }
        if (nm::view::WrestlerView(w).anim_frames_left() <= 0) {
            s32 dt = native::gce_compute_down_time(P<void>(w), P<void>(0u), 2u, 0);
            if (dt < 105) dt = 105;
            nm::view::WrestlerView(w).down_timer() = (s16)dt;
            native::gcf_track_mash_presses(P<void>(w), 0, 0, 0);
            nm::view::WrestlerView(w).phase() = 4;
            native::ama_start_animation((s32)w, 0x2F18, 0);
        }
        return;
    }

    if (phase != 0 && phase != 1) {
        return;
    }

    // Phase 0: start the animation.
    if (phase == 0) {
        u32 wall = static_cast<u32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
        const u16 wfl = wall ? nm::view::WallRecordView(wall).flags() : 0u;
        const bool strong_whip = (nm::view::WrestlerView(w).run_flags() & 0x40u) != 0u;
        const bool hiac_breakable = wall != 0u && native::hiac_is_active() &&
            native::hiac_wall_is_breakable_bay(nm::view::WallRecordView(wall).wall_number());
        // Native In-Crowd Fighting (Strong Grapple Irish whip into corner barricade) AND Hell in a Cell
        // (Irish whip into the closed commentary-side corner panel OR closed ramp-side Cell door):
        // heavy back-smash (0x2F14) -> slumped wall-groggy (0x2F18), ready for any strong strike breakout!
        if (hiac_breakable || (strong_whip && (wfl & crowd_brawl::kWallBarricadeVault) != 0u && (wfl & crowd_brawl::kWallBarricadeOuter) == 0u)) {
            pin_to_corner_barricade(w, wall, hiac_breakable ? 22.0f : 18.0f);
            native::wrs_set_current_move((s32)w, 0xD);
            native::wh_copy_move_to_other((s32)w, (s32)w);
            native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(step_context).target_record()).a), (s32)w);
            if (hiac_breakable) native::hiac_wall_groggy_mark((s32)nm::view::WrestlerView(w).slot(), wall);
            else                native::crowd_groggy_mark((s32)nm::view::WrestlerView(w).slot(), wall);
            nm::view::WrestlerView(w).phase() = 5;
            native::ama_start_animation((s32)w, 0x2F14, 2);
            s32 snd0 = native::brc_hit_sound_for_record(P<void>(wall));
            native::gce_play_wrestler_sound((s32)nm::view::WrestlerView(w).slot(), (s32)(s16)snd0);
            if (hiac_breakable) native::hiac_on_wall_impact(wall, (s32)nm::view::WrestlerView(w).slot(), 1.0f);
            return;
        }
        native::ama_start_animation((s32)w, 0x2EE5, 3);
        f32 nx = nm::view::WallRecordView(wall).normal_x();
        f32 nz = nm::view::WallRecordView(wall).normal_z();
        s32 ang = native::math_angle_of_vector(nx, nz);
        s32 diff = native::math_angle_difference(ang, nm::view::WrestlerView(w).facing());
        nm::view::WrestlerView(w).slide_steps() = 0u;
        nm::view::WrestlerView(w).phase() = nm::view::WrestlerView(w).phase() + 1;
        s32 turn = diff / 6;
        nm::view::WrestlerView(w).slide_turn() = turn;
    }

    u16 steps = (u16)(static_cast<u16>(nm::view::WrestlerView(w).slide_steps()) + 1u);
    nm::view::WrestlerView(w).slide_steps() = steps;
    s32 steps_lt_7 = ((s32)(s16)steps < 7) ? 1 : 0;
    if (steps_lt_7 != 0) {
        nm::view::WrestlerView(w).facing() = native::math_add_angles(nm::view::WrestlerView(w).facing(), nm::view::WrestlerView(w).slide_turn());
    }

    if ((nm::view::WrestlerView(w).run_flags() & 0x80u) == 0u) {
        bool allow_counter = ((nm::view::WrestlerView(w).meter_flags() & 4u) != 0u);
        if (!allow_counter) {
            u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step_context).target_record()).a);
            allow_counter = ((nm::view::WrestlerView(tgt).meter_flags() & 4u) == 0u);
        }
        if (allow_counter) {
            u16 sc = nm::view::WrestlerView(w).state_counter();
            if ((sc & 1u) == 0u && (nm::view::StepContextView(step_context).controls_pressed() & 0xC030u) != 0u) {
                nm::view::WrestlerView(w).state_counter() = (u16)(sc | 1u);
                if (native::gla_roll_chance_by_kind((s32)w, 0, 3) != 0) {
                    nm::view::WrestlerView(w).state_counter() = (u16)(nm::view::WrestlerView(w).state_counter() | 2u);
                }
            }
        }
    }

    s16 frames = nm::view::WrestlerView(w).anim_frames_left();
    if (frames <= 0) {
        s32 file;
        s32 next_phase;
        s32 anim_mode = 3;
        const u32 crash_wall = static_cast<u32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
        const u16 crash_wfl = crash_wall ? nm::view::WallRecordView(crash_wall).flags() : 0u;
        const bool strong_whip = (nm::view::WrestlerView(w).run_flags() & 0x40u) != 0u;
        const bool strong_corner_bar = strong_whip &&
                                       (crash_wfl & crowd_brawl::kWallBarricadeVault) != 0u &&
                                       (crash_wfl & crowd_brawl::kWallBarricadeOuter) == 0u;
        if ((nm::view::WrestlerView(w).state_counter() & 2u) != 0u) {
            file = 0x2EE4;
            next_phase = 3;
        } else if (strong_corner_bar) {
            // Hard corner-barricade smash impact (0x2F14 from ring-corner state 24) + damage + crowd recoil,
            // which then transitions cleanly into Phase 4's slumped-over-rail 0x2F18 loop.
            native::wrs_set_current_move((s32)w, 0xD);
            native::wh_copy_move_to_other((s32)w, (s32)w);
            native::cfg_apply_move_damage(static_cast<s32>(P<void>(nm::view::StepContextView(step_context).target_record()).a), (s32)w);
            file = 0x2F14;
            anim_mode = 2;
            next_phase = 5;
            native::crowd_groggy_mark((s32)nm::view::WrestlerView(w).slot(), crash_wall);
        } else {
            file = 0x2EE3;
            next_phase = nm::view::WrestlerView(w).phase() + 1;
        }
        nm::view::WrestlerView(w).phase() = next_phase;
        native::ama_start_animation((s32)w, file, anim_mode);
        const u32 nw_hit = static_cast<u32>(P<void>(nm::view::WrestlerView(w).nearest_wall()).a);
        s32 snd = native::brc_hit_sound_for_record(P<void>(static_cast<s32>(nw_hit)));
        native::gce_play_wrestler_sound((s32)nm::view::WrestlerView(w).slot(), (s32)(s16)snd);
        if (nw_hit != 0u && native::hiac_is_active()) {
            native::hiac_on_wall_impact(nw_hit, (s32)nm::view::WrestlerView(w).slot(), (file == 0x2EE4) ? 0.55f : 1.0f);
        }
    }
}

// func_800E848C (wrestler_state_50_rising)
// Wrestler state 50 (getting up): plays the rise, lets the player steer or reverse during it, and
// counts down the remaining down time.
void gcf_wrestler_state_50_rising(P<void> step) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    native::wh_find_touching_wrestler((s32)w, 0x40800000);
    native::eng_push_out_of_walls((s32)w, 0x40000000, 0, 2);

    s32 phase = nm::view::WrestlerView(w).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    auto advance_phase = [&]() {
        s32 next_phase = nm::view::WrestlerView(w).phase() + 1;
        nm::view::WrestlerView(w).phase() = next_phase;
    };

    // Phase 0: start the animation.
    if (phase == 0) {
        u16 nf = (u16)(nm::view::WrestlerView(w).flags_80() | 1u);
        u16 ab = nm::view::WrestlerView(w).area_bits();
        nm::view::WrestlerView(w).flags_80() = nf;
        if ((ab & 2u) != 0u) {
            native::ama_start_animation((s32)w, 0x310E, 0);
            s32 new_facing = *P<s32>(nm::addr::side_angles_2 + (u32)(nm::view::WrestlerView(w).zone_index() * 4));
            nm::view::WrestlerView(w).facing() = new_facing;
        } else {
            native::ama_start_animation((s32)w, 0x310C, 1);
        }
        advance_phase();
    // Phase 1: start the animation; count the down time.
    } else if (phase == 1) {
        s32 on_apron = nm::view::WrestlerView(w).area_bits() & 2;
        if (on_apron == 0) {
            native::gla_walk_by_stick((s32)step.a, (s32)nm::view::StepContextView(step).controls_held(), 4);
            u16 pressed = nm::view::StepContextView(step).controls_pressed();
            native::gwm_track_reversal_buttons((s32)w, (s32)nm::view::StepContextView(step).controls_held(), (s32)pressed, 1);
        }

        bool stand_up = false;
        s32 fade6 = nm::match_fade_flags() & 0x40;
        if (fade6 != 0) {
            s32 mf2 = nm::view::WrestlerView(w).match_flags() & 4;
            if (mf2 != 0) {
                stand_up = true;
            }
        }
        if (!stand_up) {
            if (native::core_count_down_timer_mashing(P<void>(w), (s32)nm::view::StepContextView(step).controls_pressed(), 0) != 0) {
                s32 taunt = nm::view::StepContextView(step).taunt_input();
                if (taunt != 0) {
                    nm::view::WrestlerView(w).down_timer() = 0;
                } else {
                    stand_up = true;
                }
            }
        }
        if (stand_up) {
            s32 ap = nm::view::WrestlerView(w).area_bits() & 2;
            s32 file = (ap != 0) ? 0x310F : 0x310D;
            s32 kind = (ap != 0) ? 0 : 3;
            native::ama_start_animation((s32)w, file, kind);
            advance_phase();
        }
    // Phase 2: handle the end of the animation.
    } else if (phase == 2) {
        s32 on_apron = nm::view::WrestlerView(w).area_bits() & 2;
        if (on_apron == 0) {
            u16 pressed = nm::view::StepContextView(step).controls_pressed();
            native::gwm_track_reversal_buttons((s32)w, (s32)nm::view::StepContextView(step).controls_held(), (s32)pressed, 1);
        }
        native::maf_on_animation_ending((s32)step.a, 0);
    } else {
    }
}

// func_80146800 (build_effect_strip_vertices)
// Builds the vertices of a menu row effect strip from its piece table, picking colours by the effect
// kind and alternate-colour flag.
void gcf_build_effect_strip_vertices(P<s32> arg0, P<P<void>> arg1, P<void> arg2, s32 arg3, s32 arg4, s32 arg6) {
    u32 rec = arg2.a;
    // orient is written whenever kind < 4 (same guard that initialises base_pts and col_ptr
    // before they are dereferenced); the initial value is dead on every valid strip record.
    s32 orient = 0;
    s32 base_pts = 0;
    s32 col_ptr = 0;
    s32 dl_pos = *arg0;
    u32 vtx_pos = *P<u32>(arg1.a);
    s32 use_alt_flag = arg6 & 1;

    u8 cont;
    do {
        u8 kind = nm::view::EffectStripRecView(rec).kind();
        if (kind < 2u) {
            col_ptr = (nm::view::EffectStripRecView(rec).alt_colour() != 0u && use_alt_flag != 0) ? (s32)nm::addr::row_effect_alt_colours_kind_4_up : (s32)nm::addr::row_effect_colours_kind_0_1;
            orient = 0;
            base_pts = arg3 + ((s32)nm::view::EffectStripRecView(rec).point_group() << 6);
            } else if (kind < 4u) {
            col_ptr = (nm::view::EffectStripRecView(rec).alt_colour() != 0u && use_alt_flag != 0) ? (s32)nm::addr::row_effect_alt_colours_kind_0_3 : (s32)nm::addr::row_effect_colours_kind_2_3;
            orient = 1;
            base_pts = arg4 + ((s32)nm::view::EffectStripRecView(rec).point_group() << 6);
            }

        u8 kind2 = nm::view::EffectStripRecView(rec).kind();
        u32 piece_tbl = *P<u32>(nm::addr::row_effect_piece_kind_tables + (u32)kind2 * 4u);

        for (s32 half = 0; half < 2; ++half) {
            u32 dst_vtx = vtx_pos;
            for (s32 i = 0; i < 4; ++i) {
                for (s32 j = 0; j < 4; ++j) {
                    *P<s8>(dst_vtx + (u32)j + 0xCu) = (s8)*P<s32>((u32)col_ptr);
                    col_ptr += 4;
                }
                bool far_end = ((orient & 1) != 0) ? ((i & 2) != 0) : ((i & 1) != 0);
                f32 off_x = far_end ? nm::view::EffectStripRecView(rec).y() : *P<f32>(rec);
                f32 off_y = far_end ? nm::view::EffectStripRecView(rec).z() : nm::view::EffectStripRecView(rec).x();
                s32 px = *P<s32>(piece_tbl) + *P<s32>((u32)base_pts);
                s32 py = nm::view::PairWordView(piece_tbl).second() + *P<s32>((u32)(base_pts + 4));
                nm::view::VertexView(dst_vtx).x() = (s16)LIFT_TRUNC_W_S((f32)px + off_x);
                nm::view::VertexView(dst_vtx).y() = (s16)LIFT_TRUNC_W_S((f32)py + off_y);
                nm::view::VertexView(dst_vtx).z() = 0;
                piece_tbl += 8u;
                base_pts += 8;
                        dst_vtx += 0x10u;
            }
            *P<s32>((u32)(dl_pos + 0x00)) = 0x01004008;
            *P<s32>((u32)(dl_pos + 0x04)) = (s32)(vtx_pos - 0x80000000u);
            *P<s32>((u32)(dl_pos + 0x08)) = (s32)0xFC51FEA3u;
            *P<s32>((u32)(dl_pos + 0x0C)) = 0x44FE773B;
            *P<s32>((u32)(dl_pos + 0x10)) = 0x07000206;
            *P<s32>((u32)(dl_pos + 0x14)) = 0x00000604;
            dl_pos += 0x18;
            vtx_pos += 0x40u;
        }

        cont = nm::view::EffectStripRecView(rec).next_flag();
        rec += 0x14u;
    } while (cont == 1u);

    *arg0 = dl_pos;
    *P<u32>(arg1.a) = vtx_pos;
}

// func_8013B34C (wrestler_state_115_116_rope_dive_at_lying_man)
// Wrestler states 115/116 (rope dive at a lying man): slides into position, sets the move and
// animation, runs the dive flight with contact checks and finishes the dive.
void gcf_wrestler_state_115_116_rope_dive_at_lying_man(P<void> step, s32 radius) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(w).phase();
    s32 phase_lt_2 = (phase < 2) ? 1 : 0;

    auto advance_phase = [&]() {
        u32 rec = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(rec).phase() + 1;
        nm::view::WrestlerView(rec).phase() = next_phase;
    };

    // Phase 0: set the move; start the animation.
    if (phase == 0) {
        nm::view::WrestlerView(w).dive_flags() = 0;
        u32 w8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 move_id = (nm::view::WrestlerView(w8).state() == 0x73) ? 0x10D : 0x10E;
        native::gameplay_wrestler_set_move((s32)w8, nm::view::StepContextView(step).slot(), move_id);
        s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file, 3);
        u32 tgt3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 f80_bit3 = nm::view::WrestlerView(tgt3).flags_80() & 8;
        if (f80_bit3 != 0) {
            u32 bonus = (u32)nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).window_start_frame() >> 1;
            nm::view::WrestlerView(tgt3).down_timer() = (u16)(static_cast<u16>(nm::view::WrestlerView(tgt3).down_timer()) + bonus);
        }
        native::glc2_start_placement_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0, 0);
        advance_phase();
        return;
    }

    if (phase == 1) {
        if (native::chs_step_timed_slide((s32)w, 0) != 0) {
            advance_phase();
        }
        return;
    }

    if (phase != 2 && phase != 3) {
        return;
    }

    // Phase 2: check for dive contact.
    if (phase == 2) {
        if (native::gcf_check_dive_contact((s32)w, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), radius) != 0) {
            u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 hit = nm::view::WrestlerView(w2).dive_flags() & 8;
            if (hit != 0) {
                game::count_hit_stat_native(nm_arg<P<void>>((s32)w2), nm_arg<P<void>>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), nm_arg<u32>(0));
            }
            u32 w3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(w3).phase() = nm::view::WrestlerView(w3).phase() + 1;
        }
    }

    u32 w4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 hit2 = nm::view::WrestlerView(w4).dive_flags() & 8;
    if (hit2 == 0) {
        s32 slot = nm::view::StepContextView(step).slot();
        s32 mask = ~*P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot * 4));
        nm::scene_word() = nm::scene_word() & mask;
    }
    native::glc_check_dive_reach_contact(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
    native::maf_step_dive_flight(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a), 1);
    u32 w6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s16 frames = nm::view::WrestlerView(w6).anim_frames_left();
    if (frames <= 0) {
        native::wrs_finish_animation_file((s32)w6);
        u32 w7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 hit3 = nm::view::WrestlerView(w7).dive_flags() & 8;
        if (hit3 != 0) {
            native::wh_change_state((s32)w7, 0x30);
        } else {
            native::tfs_finish_dive((s32)w7);
        }
    }
}

// func_8010AA5C (ai_plan_113_run)
// CPU plan 0x71 (113): if the slot's run move is one of the listed specials (and no meter or
// personality rule forbids it) starts a run toward the target's corner; then holds the run until the
// situation changes.
void gcf_ai_plan_113_run(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();

    // Plan step 0: set the pad input; may change plan.
    if (plan_step == 0) {
        u32 w = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 mf_bit1 = nm::view::WrestlerView(w).meter_flags() & 2;
        if (mf_bit1 != 0 || nm::ai_personality_2() == 2) {
            native::ai_set_plan(0);
            return;
        }
        s16 slot = nm::view::WrestlerView(w).slot();
        s16 e232 = *P<s16>(nm::addr::slot_move_table_entry_232 + (u32)(slot * 0x448));
        s32 mv_id = (s32)*P<s16>(nm::addr::match_move_id_table + (u32)(e232 * 2)) + 0x3322;
        bool allowed = false;
        switch (mv_id) {
        case 0x42F3:
        case 0x42F4:
        case 0x42F6:
        case 0x4382:
        case 0x4385:
        case 0x4386:
        case 0x4388:
        case 0x4389:
        case 0x445E:
        case 0x445F:
        case 0x4460:
            allowed = true;
            break;
        default:
            break;
        }
        if (!allowed) {
            native::ai_set_plan(0);
            return;
        }
        u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
        u16 tc = static_cast<u16>(nm::view::AiRecordView(ai2).target_corner());
        nm::view::AiRecordView(ai2).buttons_pressed() = 4;
        s32 opp_corner = (s32)(s16)(tc ^ 2u);
        f32 dist = nm::view::AiRecordView(ai2).corner_distance_at(opp_corner);
        s32 quad_idx = (nm::f64_100_15() < (f64)dist) ? (s32)(s16)tc : (s32)(s16)(tc ^ 1u);
        u16 stick = *P<u16>(nm::addr::ai_quadrant_side_sticks + (u32)(quad_idx * 2));
        nm::view::AiRecordView(ai2).buttons_held() = (s16)(stick | 4u);
        u32 ai3 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 next_step = nm::view::AiRecordView(ai3).plan_step() + 1;
        nm::view::AiRecordView(ai3).plan_step() = next_step;
        return;
    }

    if (plan_step != 1) {
        return;
    }

    s32 own_sit = nm::view::AiRecordView(ai).own_situation();
    if (own_sit == 4) {
        native::ai_set_plan(0x77);
    } else if (own_sit < 5) {
        if (own_sit == 2) {
            nm::view::AiRecordView(ai).special_byte_13() = 0x50;
        } else {
            native::ai_set_plan(0);
        }
    } else {
        if (own_sit != 0x2B) {
            native::ai_set_plan(0);
        }
    }
}

// func_8010B004 (ai_plan_116_run_over_lying_target)
// CPU plan 0x74 (116): runs back and forth past a lying target, drops a running attack when within
// reach and may go for the pin afterwards.
void gcf_ai_plan_116_run_over_lying_target(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    u32 plan_step = static_cast<u32>(nm::view::AiRecordView(ai).plan_step());
    if (plan_step >= 6u) {
        return;
    }

    switch (plan_step) {
    // Plan steps 0 and 2: set the pad input; may change plan.
    case 0:
    case 2: {
        u32 cur = nm::ref<u32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(cur).own_situation();
        if (own_sit == 4) {
            u32 next_step = static_cast<u32>(nm::view::AiRecordView(cur).plan_step()) + 1u;
            nm::view::AiRecordView(cur).plan_step() = next_step;
        } else if (own_sit == 2 || own_sit == 0x2A || own_sit == 0x37) {
            u32 cur2 = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(cur2).buttons_held() = 4;
        } else {
            native::ai_set_plan(0);
        }
        break;
    }
    // Plan steps 1 and 3: set the pad input; may change plan.
    case 1:
    case 3: {
        u32 cur = nm::ref<u32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(cur).own_situation();
        if (own_sit == 2) {
            s32 next_step = nm::view::AiRecordView(cur).plan_step() + 1;
            nm::view::AiRecordView(cur).buttons_held() = 4;
            nm::view::AiRecordView(cur).plan_step() = next_step;
        } else {
            if (own_sit != 4) {
                native::ai_set_plan(0);
            }
        }
        break;
    }
    // Plan step 4: set the pad input; may change plan.
    case 4: {
        u32 cur = nm::ref<u32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(cur).own_situation();
        if (own_sit == 4) {
            native::ai_set_plan(0x77);
        } else if (own_sit == 2) {
            if (nm::view::AiRecordView(cur).target_distance() < nm::view::AiRecordView(cur).reach_distance()) {
                nm::view::AiRecordView(cur).buttons_pressed() = 0x4000;
                nm::view::AiRecordView(cur).buttons_held() = 0x4000;
            }
        } else if (own_sit == 0xA) {
            nm::view::AiRecordView(cur).plan_step() = 5;
        } else {
            native::ai_set_plan(0);
        }
        break;
    }
    // Plan step 5: may change plan.
    case 5: {
        u32 cur = nm::ref<u32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(cur).own_situation();
        if (own_sit == 0xA) {
        } else if (own_sit == 1) {
            if (native::gea_ai_try_pin() == 0) {
                native::ai_set_plan(0);
            }
        } else {
            if (own_sit != 0x2F) {
                native::ai_set_plan(0);
            }
        }
        break;
    }
    default:
        break;
    }
}

static u8 gcf_music_or_video_entry_id(s32 file_id, s32 n, s32 count, P<s16> unlocked) {
    u32 base = (u32)native::qcs_load_page_text_file(file_id);
    u8 total = nm::view::DataTableHeaderView(base).count_byte();
    if (n < 0) {
        return total;
    }
    if (n >= (s32)total) {
        return *P<u8>(nm::addr::rom_label_error);
    }
    u32 cur = base + 9u;
    u32 selected = 0u;
    s32 remaining = n + 1;
    while (remaining != 0) {
        selected = cur;
        u32 p = selected + 1u;
        while (*P<u8>(p) != 0u) {
            p += 1u;
        }
        cur = p + 1u;
        s32 entry_id = *P<u8>(selected);
        bool in_list = false;
        for (s32 i = 0; i < count; ++i) {
            if (*P<s16>(unlocked + (u32)(i * 2)) == entry_id) {
                in_list = true;
                break;
            }
        }
        if (!in_list) {
            remaining -= 1;
        }
    }
    return *P<u8>(selected);
}

// func_801157C4 (music_video_page_run)
// Runs the entrance music/video list page: scroll-list input, previewing the highlighted music or
// video and storing the choice.
void gcf_music_video_page_run(P<void> editor) {
    P<s16> unlocked(editor.a + 0x4E0u);

    if (nm::music_previewing() != 0u) {
        u32 video;
        if (nm::page_kind() == 2) {
            s32 n = native::sls_scroll_list_input(6);
            s32 ucnt = nm::view::EditorStateView(editor).unlocked_count();
            u8 entry_id = gcf_music_or_video_entry_id(0x4A53, n, ucnt, unlocked);
            video = nm::view::EditorStateView(editor.a).profile_video_flag();
            s32 new_music = (s32)entry_id + 0x16;
            nm::view::EditorStateView(editor).music() = (s16)new_music;
        } else {
            s32 new_music = (s32)nm::view::EditorStateView(editor.a).profile_music_flag() + 0x16;
            nm::view::EditorStateView(editor).music() = (s16)new_music;
            s32 n = native::sls_scroll_list_input(6);
            s32 ucnt = nm::view::EditorStateView(editor).unlocked_count();
            video = gcf_music_or_video_entry_id(0x4A54, n, ucnt, unlocked);
        }
        native::hooks_menu_video((s32)video);
        s32 ab_pressed = nm::view::EditorStateView(editor).pressed() & 0xC000;
        if (ab_pressed != 0) {
            nm::view::EditorStateView(editor).music() = 0x14;
            native::hooks_menu_video(-1);
            nm::music_previewing() = 0u;
        }
        return;
    }

    if ((nm::view::EditorStateView(editor).repeating() & 0x800u) != 0u) {
        native::sls_scroll_list_input(0);
    }
    if ((nm::view::EditorStateView(editor).repeating() & 0x400u) != 0u) {
        native::sls_scroll_list_input(1);
    }
    if ((nm::view::EditorStateView(editor).repeating() & 8u) != 0u) {
        native::sls_scroll_list_input(2);
    }
    if ((nm::view::EditorStateView(editor).repeating() & 4u) != 0u) {
        native::sls_scroll_list_input(3);
    }
    if ((nm::view::EditorStateView(editor).pressed() & 2u) != 0u) {
        nm::music_previewing() = 1u;
    }

    u16 pressed = nm::view::EditorStateView(editor).pressed();
    s32 p15 = pressed & 0x8000;
    bool leave = false;
    if (p15 != 0) {
        native::menu_play_sound_panned(0x402, 0x80);
        s32 n = native::sls_scroll_list_input(6);
        s32 ucnt = nm::view::EditorStateView(editor).unlocked_count();
        if (nm::page_kind() == 2) {
            u8 val = gcf_music_or_video_entry_id(0x4A53, n, ucnt, unlocked);
            nm::view::EditorStateView(editor.a).profile_music_flag() = val;
        } else {
            u8 val = gcf_music_or_video_entry_id(0x4A54, n, ucnt, unlocked);
            nm::view::EditorStateView(editor.a).profile_video_flag() = val;
        }
        leave = true;
    } else {
        s32 p14 = pressed & 0x4000;
        if (p14 != 0) {
            native::menu_play_sound_panned(0x403, 0x80);
            leave = true;
        }
    }
    if (leave) {
        u32 page = static_cast<u32>(nm::view::EditorStateView(editor).page());
        nm::view::EditorStateView(editor).music() = 0x14;
        s32 back = nm::view::EditorPageView(page).back_page();
        nm::view::EditorStateView(editor).page() = back;
    }
}

// Host-vector mirror of gam_ray_to_ropes: intersects a ray from `pt` along `angle`
// with the +-230 rope square, optionally writes the hit point (y=90) to `out`, and
// returns its 90-degree sector.
s32 gcf_ray_to_ropes_native(const nm::Vec3f& pt, s32 angle, nm::Vec3f* out) {
    nm::Vec3f vec{0.0f, 90.0f, 0.0f};
    if (angle == 0) {
        vec.x = pt.x;
        vec.z = 230.0f;
    } else if (angle == -0x800) {
        vec.x = pt.x;
        vec.z = -230.0f;
    } else if (angle == -0x400) {
        vec.x = -230.0f;
        vec.z = pt.z;
    } else if (angle == 0x400) {
        vec.x = 230.0f;
        vec.z = pt.z;
    } else if (angle == 0x800) {
        vec.x = pt.x;
        vec.z = -230.0f;
    } else {
        s32 in_front = ((u32)(angle + 0x3FF) < 0x7FFu) ? 1 : 0;
        f32 edge_z = (in_front != 0) ? 230.0f : -230.0f;
        f32 dz = native::misc_abs_float(static_cast<f32>(edge_z - pt.z));
        f32 rad1 = native::math_angle_to_radians(angle);
        f32 dist = native::misc_abs_float(dz / native::math_cosf(rad1));
        f32 rad2 = native::math_angle_to_radians(angle);
        f32 hit_x = (dist * native::math_sinf(rad2)) + pt.x;
        f64 hit_x_d = (f64)hit_x;
        if (nm::f64_minus_230_3() <= hit_x_d && hit_x_d <= nm::f64_230_7()) {
            vec.x = hit_x;
            vec.z = edge_z;
        } else {
            f32 edge_x = (angle >= 0) ? 230.0f : -230.0f;
            f32 dx = native::misc_abs_float(static_cast<f32>(edge_x - pt.x));
            f32 rad3 = native::math_angle_to_radians(angle);
            f32 dist_x = native::misc_abs_float(dx / native::math_sinf(rad3));
            f32 rad4 = native::math_angle_to_radians(angle);
            f32 hit_z = (dist_x * native::math_cosf(rad4)) + pt.z;
            vec.x = edge_x;
            vec.z = hit_z;
        }
    }
    vec.y = 90.0f;
    if (out != nullptr) {
        *out = vec;
    }
    return native::math_quadrant_of_vector_native(vec);
}

// func_801075DC (draw_scene_front_layer)
// Draws the front layer of a scene: video frame or backdrop, fades, letterbox bars, overlays, scene
// text items and the entrance caption.
void gcf_draw_scene_front_layer(P<P<s32>> list, s32 fade, s32 entrant_no) {
    u32 dl_slot = list.a;

    u32 initial_gfx = *P<u32>(dl_slot);
    nm::ref<u32>(nm::addr::scene_back_layer_bone_list) = initial_gfx;
    s32 fade_clamped = (fade >= 0x100) ? 0xFF : fade;

    native::cam_position_at_menu_target((s32)nm::addr::scene_back_layer_bone_matrix);
    u32 gfx = *P<u32>(dl_slot);
    nm::view::GfxView(gfx)[0].w0() = (s32)0xDE000000u;
    nm::view::GfxView(gfx)[0].w1() = 0x000F36C8;
    *P<u32>(dl_slot) = gfx + 8u;

    if (nm::video_frame_file() >= 0) {
        nm::view::GfxView(gfx)[1].w0() = (s32)0xDE000000u;
        nm::view::GfxView(gfx)[1].w1() = 0x000F3780;
        s32 pic = nm::video_frame_file();
        s32 under = nm::video_next_file();
        s32 alpha = nm::video_alpha();
        *P<u32>(dl_slot) = gfx + 0x10u;
        native::hfs_draw_full_screen_picture_blend(P<P<void>>(dl_slot), pic, under, alpha);
        nm::video_frame_file() = -1;
    }

    if (fade_clamped < 0) {
        s32 lvl = (fade_clamped < -0xFF) ? -0x100 : fade_clamped;
        native::awa_draw_screen_fade((s32)dl_slot, lvl);
    }

    s32 intro = nm::intro_set();
    if (intro != 0) {
        native::tfs_draw_letterbox_bars(P<P<void>>(dl_slot), intro);
    }

    native::gta_draw_scene_overlays((s32)dl_slot);

    u32 sf = nm::ref<u32>(nm::addr::sprite_fades);
    for (s32 i = 0; i < 0x60; ++i, sf += 0xCu) {
        if (nm::view::MeshPoolView(sf).points() != 0) {
            s16 timer = static_cast<s16>(nm::view::MeshPoolView(sf).point_room());
            if (timer > 0) {
                if (nm::view::MeshPoolView(sf).commands() == 0 && (nm::view::MeshPoolView(sf).points_used() & 8u) != 0u) {
                    nm::view::MeshPoolView(sf).point_room() = 0;
                }
                native::gam_draw_scene_text_item(P<P<void>>(dl_slot), P<void>(nm::view::MeshPoolView(sf).points()), (s32)static_cast<s16>(nm::view::MeshPoolView(sf).point_room()), (s32)nm::view::MeshPoolView(sf).points_used());
                s32 step = native::chs_text_fade_step((s32)nm::view::MeshPoolView(sf).points_used(), 0x10);
                s32 rem = (s32)nm::view::MeshPoolView(sf).point_room() - step;
                nm::view::MeshPoolView(sf).point_room() = ((rem & 0x8000) != 0) ? 0 : (s16)rem;
            } else {
                if (timer < -4) {
                    native::ui_drop_text_draw_request((s32)sf);
                }
                nm::view::MeshPoolView(sf).point_room() = (s16)(nm::view::MeshPoolView(sf).point_room() - 1u);
            }
            nm::view::MeshPoolView(sf).commands() = 0;
        }
    }

    s32 ew = nm::entrant_word();
    if ((ew & 0xFF) != 0) {
        u32 g5 = *P<u32>(dl_slot);
        u32 mf = static_cast<u32>(nm::match_flags());
        s32 slot_id = ew >> 8;
        nm::view::GfxView(g5)[0].w0() = (s32)0xDE000000u;
        nm::view::GfxView(g5)[0].w1() = 0x000F36C8;
        nm::view::GfxView(g5)[1].w0() = (s32)0xDE000000u;
        nm::view::GfxView(g5)[1].w1() = 0x000F3780;
        *P<u32>(dl_slot) = g5 + 0x10u;

        s32 name_text;
        s32 partner_text;
        u32 timer_flags;
        if ((mf & 0x80000u) != 0u &&
            ((((mf >> 12) & 1u) != 0u && entrant_no == 2) ||
             ((mf & 0x28000u) != 0u && entrant_no == 3))) {
            name_text = native::mn_entrant_superstar_name(slot_id);
            partner_text = 0;
            timer_flags = (u32)nm::entrant_word_low_byte() | 0x200u;
        } else if ((nm::match_type() & 1) != 0 && nm::entrance_partner_count() == -1) {
            name_text = native::mn_entrant_superstar_name(slot_id);
            partner_text = native::eng_with_text_texture(P<u8>(native::mn_entrant_superstar_name(slot_id + 2)));
            timer_flags = (u32)nm::entrant_word_low_byte() | 0x100u;
        } else {
            name_text = native::mn_entrant_superstar_name(slot_id);
            partner_text = 0;
            timer_flags = (u32)nm::entrant_word_low_byte();
        }
        native::htm_draw_entrance_caption(P<P<s32>>(dl_slot), (s32)timer_flags, name_text, partner_text);
    }

    if (fade_clamped > 0) {
        native::awa_draw_screen_fade((s32)dl_slot, fade_clamped);
    } else if (fade_clamped < -0xFF) {
        native::awa_draw_screen_fade((s32)dl_slot, -0x100 - fade_clamped);
    }

    if (nm::scene_fade_value() != 0) {
        native::ama_draw_previous_frame_backdrop(P<P<void>>(dl_slot), 0);
    }

    u32 end_gfx = *P<u32>(dl_slot);
    nm::view::GfxView(end_gfx).w0() = (s32)0xDF000000u;
    nm::view::GfxView(end_gfx).w1() = 0;
    *P<u32>(dl_slot) = end_gfx + 8u;
    *P<s32>(nm::addr::scene_front_layer_flag) = 0;
}

// func_80110410 (try_running_action)
// Checks a running wrestler's inputs for an action: the whipped-into-corner counter, dives and rebound
// attacks toward a target outside, a springboard, a running grab at a target in reach, a running
// ground strike, or the plain attack, slide and stop buttons. Returns 1 if a new state started.
s32 gcf_try_running_action(P<void> step) {
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);

    if ((nm::view::WrestlerView(w).run_flags() & 0x20u) != 0u) {
        native::brc_whipped_corner_counter_input((s32)w, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), (s32)nm::view::StepContextView(step).controls_pressed());
        return 0;
    }

    if ((nm::match_rules() & 0x400) == 0) {
        u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        if ((nm::view::WrestlerView(w).area_bits() & 2u) != 0u &&
            (nm::view::WrestlerView(tgt).area_bits() & 0x44u) != 0u &&
            (nm::view::StepContextView(step).controls_held() & 0x8000u) != 0u &&
            (nm::view::MatchInfoView(nm::view::WrestlerView(w).match_info()).move_bits() & 0x10000) != 0) {
            native::wh_change_state((s32)w, 0x76);
            return 1;
        }
        if ((nm::view::WrestlerView(w).area_bits() & 1u) != 0u && (nm::view::WrestlerView(tgt).area_bits() & 0x44u) != 0u) {
            s32 mv = 0;
            s32 mb = nm::view::MatchInfoView(nm::view::WrestlerView(w).match_info()).move_bits();
            u16 held = nm::view::StepContextView(step).controls_held();
            if ((mb & 0x800) != 0 && ((held & 0x8000u) != 0u || nm::view::StepContextView(step).taunt_input() != 0) &&
                (((s32)nm::view::WrestlerView(w).word_84() & 0xA) == 2)) {
                mv = 0x10B;
            }
            if ((mb & 0x200) != 0 && (held & 0x8000u) != 0u && (nm::view::WrestlerView(w).run_flags() & 2u) == 0u) {
                mv = 0x109;
            }
            if ((mb & 0x400) != 0 && (held & 0x8000u) != 0u && (nm::view::WrestlerView(w).run_flags() & 2u) != 0u) {
                mv = 0x10A;
            }
            if (mv != 0) {
                const nm::Vec3f wpos = native::math_read_vec3(w + 0x120u);
                nm::Vec3f rope_hit{};
                s32 ray = native::gcf_ray_to_ropes_native(wpos, nm::view::WrestlerView(w).facing(), &rope_hit);
                nm::view::WrestlerView(w).unknown_da() = (s16)ray;
                f32 range = 180.0f;
                if (mv != 0x10B) {
                    s32 bit = (mv == 0x10A) ? 8 : 4;
                    if ((nm::view::MatchInfoView(nm::view::WrestlerView(w).match_info()).move_bits() & bit) != 0) {
                        range = 390.0f;
                    }
                }
                f32 dist = native::math_distance_xz_native(wpos, rope_hit);
                if (dist <= range && (f64)(range - dist) <= nm::f64_12_2()) {
                    nm::view::WrestlerView(w).move_index() = (s16)mv;
                    native::wh_change_state((s32)w, 0x71);
                    return 1;
                }
                return 0;
            }
        }
    }

    if ((nm::view::WrestlerView(w).area_bits() & nm::view::WrestlerView(nm::view::StepContextView(step.a).target_record()).area_bits() & 1u) != 0u &&
        (nm::view::MatchInfoView(nm::view::WrestlerView(w).match_info()).move_bits() & 0x80000) != 0 &&
        ((s32)nm::view::WrestlerView(w).word_84() & 0xA) == 2 &&
        (nm::view::StepContextView(step).controls_pressed() & 0x8000u) != 0u &&
        native::gam_at_springboard_spot((s32)w, 0) != 0) {
        native::ama_set_wrestler_state((s32)w, 0x78);
        return 1;
    }

    if ((nm::view::WrestlerView(w).area_bits() & nm::view::WrestlerView(nm::view::StepContextView(step.a).target_record()).area_bits() & 0x3C5u) != 0u &&
        (nm::view::StepContextView(step).controls_held() & 0x4000u) != 0u) {
        s32 reach_angle = 0;
        if (native::agm_within_reach_native((s32)w, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), 180.0f, &reach_angle, 1) != 0) {
            s32 mag = native::math_iabs(native::math_angle_difference(reach_angle, nm::view::WrestlerView(w).facing()));
            u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            if (mag < 0x200 &&
                ((nm::view::WrestlerView(tgt).state_bits_f6() & 5u) != 0u || ((s32)nm::view::WrestlerView(tgt).flags_80_word() & 0x02400000) == 0x400000)) {
                native::wh_change_state((s32)w, 0x2A);
                return 1;
            }
        }
    }

    if (native::brc_try_running_ground_strike((s32)step.a) != 0) {
        return 1;
    }

    if ((nm::view::WrestlerView(w).area_bits() & 0x3C5u) != 0u) {
        u16 held = nm::view::StepContextView(step).controls_held();
        if ((held & 0x10u) != 0u) {
            native::wh_change_state((s32)w, 6);
            return 1;
        }
        if ((held & 0x20u) != 0u) {
            nm::view::WrestlerView(w).phase() = 4;
            return 1;
        }
        if ((held & 0x4000u) != 0u) {
            s32 st;
            if ((nm::match_flags() & 0x10000) != 0 &&
                (nm::view::WrestlerView(nm::view::StepContextView(step.a).target_record()).area_bits() & 0x400u) != 0u) {
                st = 0xCB;
            } else {
                st = ((nm::view::WrestlerView(w).held_flags() & 1u) != 0u) ? 8 : 7;
            }
            native::wh_change_state((s32)w, st);
            return 1;
        }
        if ((held & 0x8000u) != 0u &&
            (nm::view::StepContextView(step.a).word_28() & 0x8000u) != 0u &&
            (nm::view::MatchInfoView(nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).match_info()).move_bits() & 0x01800000) != 0) {
            native::wh_change_state((s32)w, 0x50);
            nm::view::WrestlerView(w).phase() = 8;
            return 1;
        }
    }

    if ((nm::view::StepContextView(step).controls_pressed() & 0xF00u) != 0u) {
        nm::view::WrestlerView(w).phase() = 3;
    }
    return 0;
}

// func_801278DC (draw_profile_field_row)
// Draws one row of the profile editor: its label and, by kind, a text box, a choice cell or a number
// bar.
void gcf_draw_profile_field_row(P<s32> arg0, P<void> menu_row, s32 arg2, s32 kind, s32 arg4, s32 arg5) {
    u32 dl_ptr_addr = arg0.a;

    if (kind == 0 || kind == 1) {
        s32 style_flags = (kind == 1) ? 0x8870 : 0x8830;
        s32 lim_idx = (kind == 1) ? 2 : 1;
        s32 max_val = (kind == 1) ? 0x19A : 0x5F;
        u32 lim_ptr = nm::addr::profile_number_field_limits;
        for (s32 j = 0; j < 3; ++j) {
            s16 fixed_val = *P<s16>(nm::addr::profile_number_field_limits + (u32)(lim_idx * 2));
            s32 pic;
            if (fixed_val != 0) {
                pic = native::ui_menu_string_picture((s32)fixed_val, style_flags);
            } else {
                s16 top = nm::view::MenuRowView(menu_row).list_top();
                if (max_val < (s32)top) {
                    pic = native::ui_text_id_picture(0xF316, style_flags);
                } else {
                    pic = native::ui_menu_string_picture((s32)top, style_flags);
                }
            }
            if (pic != 0) {
                s32 y_off = LIFT_TRUNC_W_D((f64)*P<s16>(lim_ptr) * ((f64)arg2 * nm::f64_17p5()) * nm::f64_0p007874015748031496_4());
                s32 pts = static_cast<s32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(menu_row.a).style()).points()).a);
                native::ssd_draw_field_box_text((s32)dl_ptr_addr, (s32)menu_row.a, pts, 0, y_off, pic, arg4, arg5, static_cast<s32>((j != 2) ? 1 : 0));
            }
            lim_ptr += 6u;
            lim_idx += 3;
        }
    } else if (kind == 6) {
        for (s32 row = 0; row < 8; ++row) {
            if (nm::view::MenuRowView(menu_row).kind_data() == 2u) {
                for (s32 col = 0; col < 2; ++col) {
                    if (row != (s32)nm::view::MenuRowView(menu_row).list_top() || col != (s32)nm::view::MenuRowView(menu_row).list_count()) {
                        native::htm_draw_field_choice_cell((s32)dl_ptr_addr, (s32)menu_row.a, col, row, arg2, arg4, arg5, 1);
                    }
                }
            } else if (row != (s32)nm::view::MenuRowView(menu_row).list_top()) {
                native::htm_draw_field_choice_cell((s32)dl_ptr_addr, (s32)menu_row.a, 0, row, arg2, arg4, arg5, 1);
                native::htm_draw_field_choice_cell((s32)dl_ptr_addr, (s32)menu_row.a, 1, row, arg2, arg4, arg5, 1);
            }
        }
        s16 top = nm::view::MenuRowView(menu_row).list_top();
        if (top >= 0) {
            if (nm::view::MenuRowView(menu_row).kind_data() == 2u) {
                native::htm_draw_field_choice_cell((s32)dl_ptr_addr, (s32)menu_row.a, (s32)nm::view::MenuRowView(menu_row).list_count(), (s32)top, arg2, arg4, arg5, 0);
            } else {
                native::htm_draw_field_choice_cell((s32)dl_ptr_addr, (s32)menu_row.a, 0, (s32)top, arg2, arg4, arg5, 2);
                native::htm_draw_field_choice_cell((s32)dl_ptr_addr, (s32)menu_row.a, 1, (s32)nm::view::MenuRowView(menu_row).list_top(), arg2, arg4, arg5, 2);
            }
        }
    } else {
        f64 k14_2 = nm::f64_14_2();
        f64 kinv_5 = nm::f64_0p007874015748031496_5();
        u32 sel_row = (u32)((s32)nm::view::MenuRowView(menu_row).list_top() - (s32)nm::view::MenuRowView(menu_row).choice());
        for (s32 row = 0; row < 8; ++row) {
            if ((u32)row != sel_row) {
                s32 tid = static_cast<s32>(native::ui_profile_choice_text_id(kind, (s32)nm::view::MenuRowView(menu_row).choice() + row));
                s32 pic = native::ui_text_id_picture(tid, 0x8030);
                if (pic != 0) {
                    s32 y_off = LIFT_TRUNC_W_D((f64)row * ((f64)arg2 * k14_2) * kinv_5);
                    s32 pts = static_cast<s32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(menu_row.a).style()).points()).a);
                    native::ssd_draw_field_box_text((s32)dl_ptr_addr, (s32)menu_row.a, pts, 0, y_off, pic, arg4, arg5, 1);
                }
            }
        }
        if (sel_row < 8u) {
            s32 y_off = LIFT_TRUNC_W_D((f64)(s32)sel_row * ((f64)arg2 * nm::f64_14_3()) * nm::f64_0p007874015748031496_6());
            s32 tid = static_cast<s32>(native::ui_profile_choice_text_id(kind, (s32)nm::view::MenuRowView(menu_row).list_top()));
            s32 pic = native::ui_text_id_picture(tid, 0x8030);
            if (pic != 0) {
                s32 pts = static_cast<s32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(menu_row.a).style()).points()).a);
                native::ssd_draw_field_box_text((s32)dl_ptr_addr, (s32)menu_row.a, pts, 0, y_off, pic, arg4, arg5, 0);
            }
        }
        if (nm::view::MenuRowView(menu_row).list_count() >= 9) {
            u32 dl_cur = *P<u32>(dl_ptr_addr);
            s32 y_end = LIFT_TRUNC_W_D(((f64)arg2 * nm::f64_0p7716535433070866()) + nm::f64_7_2());
            native::rom_draw_scroll_bar_dl(dl_cur, (s32)nm::view::MenuRowView(menu_row).choice(), 8, (s32)nm::view::MenuRowView(menu_row).list_count(), arg4 + 4, arg4 + 0xC, -7, y_end);
            *P<u32>(dl_ptr_addr) = dl_cur;
        }
    }
}

// func_8010F900 (apply_ranking_match_result)
// Applies a ranking match result on the seeding page once the reveal animation is idle: when the
// winner was ranked below the loser he takes the loser's rank, the loser and everyone in between move
// down one, and the rows slide to their new places. Returns 0.
s32 gcf_apply_ranking_match_result(void) {
    s32 loser = 0;
    s32 phase = nm::result_reveal_phase();
    u32 rows = static_cast<u32>(nm::seeding_page_rows());
    s32 winner = -1;

    if (phase == 3 && native::eng_step_result_reveal_progress(0) != 0) {
        nm::result_reveal_phase() = 1;
        return static_cast<s32>(0);
    }

    if (nm::result_reveal_progress() != 0) {
        return static_cast<s32>(0);
    }

    s32 mr = nm::match_result();
    s32 eff = (mr == 4) ? 0 : mr;
    if (eff == 1 || eff == 2) {
        s32 a = (eff == 1) ? (s32)nm::bracket_entrant_a() : (s32)nm::bracket_entrant_b();
        s32 b = (eff == 1) ? (s32)nm::bracket_entrant_b() : (s32)nm::bracket_entrant_a();
        if (*P<u8>(nm::addr::entrant_standings + (u32)b) < *P<u8>(nm::addr::entrant_standings + (u32)a)) {
            winner = a;
            loser = b;
        }
    }

    if (winner < 0) {
        return static_cast<s32>(0);
    }

    s32 old_row[256];
    s32 count = (s32)nm::mode_number();
    for (s32 i = 0; i < count; ++i) {
        u8 lbl = nm::view::MenuRowView(rows)[i].label_index();
        old_row[lbl] = i;
        if (i != winner && i != loser) {
            u8 cur_rank = *P<u8>(nm::addr::entrant_standings + (u32)i);
            u8 loser_rank = *P<u8>(nm::addr::entrant_standings + (u32)loser);
            u8 winner_rank = *P<u8>(nm::addr::entrant_standings + (u32)winner);
            if (cur_rank >= loser_rank && cur_rank <= winner_rank && cur_rank != 0xEu) {
                *P<u8>(nm::addr::entrant_standings + (u32)i) = (u8)(cur_rank + 1u);
            }
        }
    }

    u8 loser_rank = *P<u8>(nm::addr::entrant_standings + (u32)loser);
    *P<u8>(nm::addr::entrant_standings + (u32)winner) = loser_rank;
    u8 demoted = (u8)(*P<u8>(nm::addr::entrant_standings + (u32)loser) + 1u);
    *P<s8>(nm::addr::entrant_standings + (u32)loser) = (demoted < 0xBu) ? (s8)demoted : (s8)0xE;

    native::gwm_layout_seeding_page_rows();

    s32 count2 = (s32)nm::mode_number();
    for (s32 j = 0; j < count2; ++j) {
        u32 row = rows + (u32)(j * 0x88);
        s32 prev_idx = old_row[nm::view::MenuRowView(row).label_index()];
        u32 def1 = static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(rows)[prev_idx].addr()).def()).a);
        nm::view::MenuRowView(row).x() = (f32)*P<s16>(def1);
        s32 prev_idx2 = old_row[nm::view::MenuRowView(row).label_index()];
        u32 def2 = static_cast<u32>(P<void>(nm::view::MenuRowView(nm::view::MenuRowView(rows)[prev_idx2].addr()).def()).a);
        nm::view::MenuRowView(row).y() = (f32)nm::view::MenuRowDefView(def2).y();
        native::menu_start_row_slide((s32)row, 5, 0x50, 0xA0);
    }

    nm::result_reveal_progress() = 1;
    nm::result_reveal_step() = 1;
    nm::result_reveal_phase() = 3;
    return static_cast<s32>(0);
}

} // namespace native
