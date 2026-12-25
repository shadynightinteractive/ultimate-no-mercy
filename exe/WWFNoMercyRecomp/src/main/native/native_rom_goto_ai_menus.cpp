// native_rom_goto_ai_menus.cpp -- Clean native C++ overrides for AI planners,
// wrestler combat states, menu/HUD rendering, league/bracket progression,
// audio DMA caching, flash save I/O, and controller/pak helpers
// (Batch 93: 80 functions, prefix: gam_).
//
// Groups found in this file (functions keep their original batch order):
//   - AI planners and choosers (gam_ai_*): pick or run a CPU plan for the current wrestler
//   - wrestler state handlers (gam_wrestler_state_NNN_*): one frame of a state, by `phase`
//   - match flow: results, title winners, league standings, match clock, replays
//   - menu, HUD and editor drawing/input helpers, text measuring and text textures
//   - low-level I/O: audio sample DMA cache, scheduler event thread, flash save blocks,
//     controller pak and voice-unit packets
// Chances are out of 1000; game angles are 12-bit (0x1000 = full turn).

#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "native_logic_rumble.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "nm_constants.h"
#include "native_direct_call.h"
#include "native_story_scene_slots.h"
#include "native_belts.h"
#include "../arcade_hd_overlay.h"
#include "../arcade_name_art.h"

extern "C" {
void __osSiRawStartDma_recomp(uint8_t* rdram, recomp_context* ctx);
void osEPiStartDma_recomp(uint8_t* rdram, recomp_context* ctx);
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osViBlack_recomp(uint8_t* rdram, recomp_context* ctx);
void osViSetYScale_recomp(uint8_t* rdram, recomp_context* ctx);

// Original (recompiled) routines still called by address.
void func_800DFED0(uint8_t* rdram, recomp_context* ctx); // draw_match_clock
void func_800EC990(uint8_t* rdram, recomp_context* ctx); // add_hit_stat
void func_80117438(uint8_t* rdram, recomp_context* ctx); // decide_match_result
void func_8013F820(uint8_t* rdram, recomp_context* ctx); // corner_group_free
}

namespace native {

namespace {

// Base of the console's cached RAM segment, and two record tables.
constexpr u32 kAddrKseg0 = 0x80000000u;
constexpr u32 kAddrTitles = nm::addr::title_records;                     // TitleRecord[] (stride 0x34)
constexpr u32 kAddrWrestlers = nm::addr::wrestler_records;                  // Wrestler[] (stride 0x358)

// Upper half of an address as used by a load-upper-immediate instruction pair
// (rounded so that adding a signed low half gives the address back).
constexpr s32 gam_hi16(u32 addr) {
    return (s32)((addr + 0x8000u) & 0xFFFF0000u);
}

// Reads a 32-bit big-endian value one byte at a time (address need not be aligned).
inline u32 gam_unaligned_load32(u32 addr) {
    u32 b0 = nm::view::Bytes4View(addr).b0();
    u32 b1 = nm::view::Bytes4View(addr).b1();
    u32 b2 = nm::view::Bytes4View(addr).b2();
    u32 b3 = nm::view::Bytes4View(addr).b3();
    return (b0 << 24) | (b1 << 16) | (b2 << 8) | b3;
}

// Halves a signed 16-bit value, rounding towards zero.
inline s32 gam_half_s16_toward_zero(s32 x) {
    return (s32)((s32)(s16)x + (s32)((u32)(x << 16) >> 31)) >> 1;
}

} // namespace

// func_8002B12C (audio_dma_cache_get)
// Returns a RAM buffer holding `length` bytes of sample data from `rom_address`,
// starting a cartridge read if no cached buffer covers that range. Buffers are kept
// in a list sorted by ROM address; a hit just refreshes the buffer's age. Addresses
// with a 0xFF top byte use the alternate device handle.
P<s32> gam_audio_dma_cache_get(u32 rom_address, s32 length) {
    u32 addr = rom_address;
    s32 pi_handle = 0;

    if ((addr & 0xFF000000u) == 0xFF000000u) {
        pi_handle = nm::audio_dma_alt_pi_handle();
        addr = (addr & 0x00FFFFFFu) + 0x140000u;
    } else {
        if ((nm::audio_dma_rom_off_flags() & 1) != 0) {
            return P<s32>(0u);
        }
        pi_handle = nm::audio_dma_cart_handle();
    }

    // Look for an existing buffer that already covers the range (list is sorted).
    u32 cur = (u32)nm::audio_dma_used();
    u32 insert_after = 0u;
    if (cur != 0u) {
        s32 dma_len = nm::audio_dma_length();
        while (cur != 0u) {
            u32 rec_start = nm::view::AcmdView(cur).w3_u();
            if (addr < rec_start) {
                break;
            }
            insert_after = cur;
            if ((u32)(rec_start + (u32)dma_len) >= (u32)(addr + (u32)length)) {
                nm::view::AcmdView(cur)[1].w0() = 2;
                return P<s32>(cur);
            }
            cur = static_cast<u32>(nm::view::AcmdView(cur).w1());
        }
    }

    // Miss: take a free record, link it into the sorted list and start the read.
    u32 rec = (u32)nm::audio_dma_free();
    if (rec == 0u) {
        return P<s32>((u32)nm::audio_dma_used());
    }
    nm::audio_dma_free() = static_cast<s32>(nm::view::AudioDmaEntryView(rec).start_addr());

    if (insert_after != 0u) {
        u32 prev = static_cast<u32>(nm::view::AcmdView(insert_after).w1());
        nm::view::AudioDmaEntryView(rec).start_addr() = prev;        if (prev != 0u) {
            *P<u32>(prev) = rec;
        }
        *P<u32>(rec) = insert_after;
        nm::view::AcmdView(insert_after).w1() = rec;
    } else {
        u32 used = (u32)nm::audio_dma_used();
        *P<u32>(rec) = 0u;
        nm::view::AudioDmaEntryView(rec).start_addr() = used;        if (used != 0u) {
            *P<u32>(used) = rec;
        }
        nm::ref<u32>(nm::addr::audio_dma_used) = rec;
    }

    s32 done_count = nm::audio_dma_done_count();
    s32 requests = nm::audio_dma_requests();
    nm::view::AudioDmaEntryView(rec).ptr_() = P<void>((s32)(addr & ~1u));
    nm::view::AudioDmaEntryView(rec).last_frame() = 2;
    nm::audio_dma_done_count() = done_count + 1;

    u32 req = (u32)requests + (u32)(done_count * 0x18);
    nm::view::AudioDmaEntryView(req).flags() = 0;
    nm::view::AudioDmaEntryView(req).start_addr() = static_cast<u32>((s32)nm::addr::audio_dma_message_queue);
    nm::view::AudioDmaEntryView(req).last_frame() = nm::view::AudioDmaEntryView(rec).size();
    s32 rom_start = static_cast<s32>(P<void>(nm::view::AudioDmaEntryView(rec).ptr_()).a);
    nm::view::AudioDmaEntryView(req).size() = nm::audio_dma_length();
    nm::view::AudioDmaEntryView(req).ptr_() = P<void>(rom_start);
    native::os_epi_start_dma(pi_handle, (s32)req, 0);
    return P<s32>(rec);
}

// func_80000E3C (scheduler_event_thread)
// The scheduler's event thread loop: on each retrace message it counts the frame
// and notifies every registered client; on the pre-reset message it flags the reset
// and tells the clients, then after `frame_budget` more retraces blanks the screen.
// Never returns.
void gam_scheduler_event_thread(P<void> scheduler) {
    u32 budget = nm::frame_budget();

    for (;;) {
        s32 msg = 0;
        native::os_recv_mesg_native((s32)(scheduler.a + 0x40u), &msg, 1);

        if (msg != 0x29A) {
            if (msg == 0x29D) {
                u32 client = nm::view::OSSchedView(scheduler.a).current_audio_task_u();
                nm::scheduler_reset_state() = 1u;
                while (client != 0u) {
                    s32 queue = nm::view::OSScClientView(client).msg_q();
                    native::os_send_mesg(queue, (s32)(scheduler.a + 0x20u), 0);
                    client = *P<u32>(client);
                }
            }
            continue;
        }

        s32 retrace_count = nm::view::OSSchedView(scheduler.a).current_gfx_task() + 1;
        u16 reset_state = nm::scheduler_reset_state();
        nm::view::OSSchedView(scheduler.a).current_gfx_task() = retrace_count;

        if ((reset_state & 2u) == 0u) {
            u32 client = nm::view::OSSchedView(scheduler.a).current_audio_task_u();
            while (client != 0u) {
                s32 queue = nm::view::OSScClientView(client).msg_q();
                native::os_send_mesg(queue, (s32)scheduler.a, 0);
                client = *P<u32>(client);
            }
        }

        u16 reset_state_2 = nm::scheduler_reset_state();
        if (reset_state_2 == 0u) {
            continue;
        }

        s32 next_reset = (s32)reset_state_2 | 2;
        if ((s32)(budget & 0xFFFFu) != 0) {
            budget -= 1u;
        } else {
            nm::scheduler_reset_state() = (u16)next_reset;
            native::os_vi_set_y_scale(1.0f);
            native::os_vi_black(1);
        }
        native::sh_after_pre_nmi();
    }
}

// func_80111DA8 (wrestler_state_55_lifted_man)
// Wrestler state 55 (the man being lifted): follows the lifter's animation; when
// the lifter's break flag is set starts the paired animation, and once it is nearly
// over returns to state 0x31.
void gam_wrestler_state_55_lifted_man(P<void> step) {
    u32 self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            native::wrs_advance_animation((s32)self);
            u32 self_cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self_cur).phase() + 1;
            nm::view::WrestlerView(self_cur).phase() = next_phase;
        }
        u32 self_cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(self_cur).flags_80() = (u16)(nm::view::WrestlerView(self_cur).flags_80() | 9u);
        u32 target = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        s32 break_bit0 = (s32)(nm::view::WrestlerView(target).break_flags() & 1u);
        if (break_bit0 != 0) {
            native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), static_cast<u32>((s32)nm::view::WrestlerView(target).anim_file() + 1), 6);
            u32 self_after = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self_after).phase() + 1;
            nm::view::WrestlerView(self_after).phase() = next_phase;
        }
        return;
    }

    if (phase_below_2 == 0) {
        if (phase == 2) {
            s32 new_flags = (s32)nm::view::WrestlerView(self).flags_80() | 1;
            nm::view::WrestlerView(self).flags_80() = (u16)new_flags;
            s32 self_s = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 target_s = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            native::ama_push_out_of_walls_with_partners(self_s, target_s, 0, 0);
            u32 self_3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 below_3 = (nm::view::WrestlerView(self_3).anim_frames_left() < 3) ? 1 : 0;
            if (below_3 != 0) {
                native::wrs_finish_animation_file((s32)self_3);
                native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x31);
                u32 self_4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                nm::view::WrestlerView(self_4).phase() = 1;
            }
        }
    }
}

// func_80113A30 (draw_superstar_profile)
// Draws a wrestler's profile strip in the menus: name, height, weight, the "type"
// caption with the costume number and a small picture, all faded by `alpha`.
// Heights and weights with special codes show fixed texts instead of numbers.
void gam_draw_superstar_profile(P<P<void>> list, s32 superstar, s32 costume, s32 alpha) {
    u32 dl = *P<u32>(list.a);
    nm::view::GfxView(dl)[0].w0() = (s32)0xDE000000u;
    nm::view::GfxView(dl)[0].w1() = 0x000F37B0;
    nm::view::GfxView(dl)[1].w0() = (s32)0xFA000000u;
    nm::view::GfxView(dl)[1].w1() = alpha & 0xFF;
    dl += 0x10u;

    s32 name_text = 0;
    if (native::ovl_menu_context() == 0xC &&
        native::str_length(P<s8>(native::menu_superstar_name(superstar, costume))) == 0) {
        name_text = (superstar * 8) + (s32)nm::addr::profile_fixed_name_texts;
    } else {
        name_text = nm_arg<s32>(native::menu_superstar_name(superstar, costume));
    }
    native::ssd_draw_text_centred_scaled_dl(dl, name_text, 0x7D, 0xC6, alpha, 0x8030, 0xA5, 0x12);

    s32 height = static_cast<s32>(native::core_superstar_height(superstar, costume));
    s32 measure_text = 0;
    s32 style = 0xC30;
    switch (height) {
    case 0x24:
        measure_text = (s32)nm::addr::profile_special_measure_text_1;
        break;
    case 0x25:
        measure_text = (s32)nm::addr::profile_special_measure_text_2;
        break;
    case 0x26:
        measure_text = (s32)nm::addr::profile_special_measure_text_3;
        break;
    case 0x27:
        measure_text = native::util_add_sixty(0x12);
        break;
    default:
        measure_text = native::util_add_sixty(height);
        break;
    }
    native::ssd_draw_text_centred_scaled_dl(dl, measure_text, 0xF0, 0xBC, alpha, 0xC30, 0x46, 0x12);

    s32 weight = static_cast<s32>(native::eng_superstar_weight(superstar, costume));
    if (weight < 0x1F4) {
        measure_text = weight + 0x64;
        style = 0x470;
    } else if (weight == 0x1F4) {
        measure_text = (s32)nm::addr::profile_special_measure_text_1;
        style = 0x430;
    } else if (weight == 0x1F5) {
        measure_text = (s32)nm::addr::profile_special_measure_text_2;
        style = 0x430;
    } else if (weight == 0x1F6) {
        measure_text = (s32)nm::addr::profile_special_measure_text_3;
        style = 0x430;
    } else if (weight == 0x1F7) {
        measure_text = 0x190;
        style = 0x470;
    }
    native::ssd_draw_text_centred_scaled_dl(dl, measure_text, 0x131, 0xBC, alpha, style, 0x32, 0x12);
    native::ssd_draw_text_centred_scaled_dl(dl, (s32)nm::addr::text8_9_type, 0x104, 0xCD, alpha, 0x430, 0x5A, 0x12);
    native::ssd_draw_text_centred_scaled_dl(dl, costume + 1, 0x140, 0xCD, alpha, 0x30, 0x1E, 0x12);

    s32 half_w = (alpha * 0xD) / 255;
    s32 half_h = (alpha * 0xB) / 255;
    native::gea_draw_screen_picture_dl(dl, 0x4598, 0x140 - half_w, 0xCD - half_h, half_w + 0x140, half_h + 0xCD, 0xFF);
    *P<u32>(list.a) = dl;
}

// func_8010B05C (find_title_match_winner)
// Works out which slot won a match that had a title on the line and stores it in
// winner_slot (-1 if none). Not used in story or context-8 matches, or when the
// result bits 0xA0000 are set. Returns 1 if a winner was found.
s32 gam_find_title_match_winner(void) {
    s32 match_type = nm::match_type();
    nm::winner_slot() = -1;

    if (native::ovl_menu_context() == 3) {
        return 0;
    }
    if (native::ovl_menu_context() == 8) {
        return 0;
    }

    s32 bits = nm::match_result_bits();
    if (bits == 0) {
        return 0;
    }
    if (nm::title_on_the_line() < 0 || (bits & 0xA0000) != 0) {
        return 0;
    }
    if (native::belts_index_is_tag(nm::title_on_the_line()) && native::menus_is_large_tag_match()) {
        return 0;
    }

    if ((match_type & 0x80) != 0) {
        if ((match_type & 1) != 0) {
            if ((bits & 1) != 0) {
                nm::winner_slot() = 0;
            } else if ((bits & 2) != 0) {
                nm::winner_slot() = 1;
            }
        } else {
            if ((bits & 1) != 0) {
                nm::winner_slot() = 0;
            } else if ((bits & 2) != 0) {
                nm::winner_slot() = 1;
            } else if ((bits & 4) != 0) {
                nm::winner_slot() = 2;
            }
        }
    } else if ((match_type & 0x20C) != 0) {
        if ((bits & 1) != 0) {
            nm::winner_slot() = 0;
        } else if ((bits & 2) != 0) {
            nm::winner_slot() = 1;
        } else if ((bits & 4) != 0) {
            nm::winner_slot() = 2;
        } else if ((match_type & 0x200) != 0 && (bits & 8) != 0) {
            nm::winner_slot() = 3;
        }
    } else if ((match_type & 2) != 0) {
        if ((bits & 0x200) != 0) {
            nm::winner_slot() = 0;
        } else if ((bits & 0x100) != 0) {
            nm::winner_slot() = 2;
        }
    } else {
        if ((bits & 1) != 0) {
            nm::winner_slot() = 0;
        } else if ((bits & 2) != 0) {
            nm::winner_slot() = 1;
        }
    }

    return (~nm::winner_slot()) >> 31;
}

// func_80009958 (measure_text_lines)
// Measures a text string character by character for line layout. Each entry of
// `widths` gets the x position, character width and line number packed in a word;
// control characters ($, %, @, #, newline) have their own widths and byte lengths.
// Returns the final x position with the last character width in the upper half.
template <class WriteWord>
static s32 gam_measure_text_lines_impl(P<void> text, s32 style, s32 max_lines, WriteWord&& write_word) {
    s32 step_bytes = 0;
    u32 cur = text.a;

    s32 stopped = 0;
    s32 line_no = 0;
    s32 byte_pos = 0;
    s32 line_x = 0;
    s32 single_line = style & 1;
    s32 char_w = 0;

    for (;;) {
        u8 ch = *P<u8>(cur);
        char_w = 4;
        switch (ch) {
        case 0x24: // '$'
            char_w = 0x14;
            step_bytes = 2;
            break;
        case 0x25: // '%'
            step_bytes = 4;
            if (nm::view::CharPairView(cur).c1() == ch) {
                char_w = native::agm_character_pixel_width((s32)cur, style & 0xFFFF);
                step_bytes = 2;
            }
            break;
        case 0x40: // '@'
            char_w = 0;
            step_bytes = 2;
            break;
        case 0x23: // '#'
            step_bytes = 2;
            char_w = native::core_digit_value((s32)nm::view::CharPairView(cur).c1());
            break;
        case 0x0A: // '\n'
            if (single_line == 0) {
                char_w = 0;
                line_x = 0;
                line_no += 1;
                step_bytes = 1;
            } else {
                stopped = 1;
            }
            break;
        default:
            char_w = native::agm_character_pixel_width((s32)cur, style & 0xFFFF);
            step_bytes = native::gta_character_size((s32)cur);
            break;
        }

        s32 base_word = (line_x & 0xFFFF) | (line_no << 24);
        write_word(byte_pos, base_word | ((char_w & 0xFF) << 16));

        if (byte_pos < max_lines && (((*P<u8>(cur) == 0u) ? 1 : 0) | stopped) == 0) {
            if (step_bytes == 1) {
                write_word(byte_pos + 1, base_word);
            }
            cur += (u32)step_bytes;
            byte_pos += step_bytes;
            line_x += char_w;
            continue;
        }
        break;
    }

    return (line_x & 0xFFFF) | (char_w << 16);
}

s32 gam_measure_text_lines_host(P<void> text, s32 style, s32* widths, s32 max_lines) {
    if (widths != nullptr) {
        for (s32 i = 0; i < max_lines; ++i) {
            widths[i] = 0;
        }
    }
    return gam_measure_text_lines_impl(text, style, max_lines, [&](s32 index, s32 word) {
        if (widths != nullptr) {
            widths[index] = word;
        }
    });
}

s32 gam_measure_text_lines(P<void> text, s32 style, s32 widths, s32 max_lines) {
    native::mem_zero_bytes(widths, max_lines * 4);
    return gam_measure_text_lines_impl(text, style, max_lines, [&](s32 index, s32 word) {
        *P<s32>((u32)widths + (u32)(index * 4)) = word;
    });
}

// func_8002F630 (voice_cont_write4)
// Host-buffer mirror of pmc_cont_data_crc_of_length.
static s32 gam_cont_data_crc_host(const u8* data, u32 length) {
    s32 crc = 0;
    u32 rem = length;
    const u8* p = data;
    if (rem != 0u) {
        do {
            u32 mask = 0x80u;
            u32 byte = *p;
            s32 bit = (s32)(byte & 0x80u);
            do {
                crc *= 2;
                if (bit != 0) {
                    if (!(crc & 0x100)) {
                        crc += 1;
                    } else {
                        crc ^= 0x84;
                    }
                } else if (crc & 0x100) {
                    crc ^= 0x85;
                }
                mask >>= 1;
                bit = (s32)(byte & mask);
            } while (mask != 0u);
            rem -= 1u;
            p += 1;
        } while (rem != 0u);
    }
    do {
        crc *= 2;
        if (crc & 0x100) {
            crc ^= 0x85;
        }
        rem += 1u;
    } while (rem < 8u);
    return crc & 0xFF;
}

// Writes four bytes to the voice-recognition unit at `address` (command 0xC) and
// verifies the returned data checksum, retrying up to three more times on a
// retryable error. Returns 0 or an error code.
u32 gam_voice_cont_write4_host(s32 queue, s32 channel, s32 address, const u8 in_bytes[4]) {
    u8 status_out = 0;
    s32 retries = 2;

    native::core_si_get_access();
    u32 addr_low = (u32)address & 0xFFFFu;
    s32 addr_shifted = address << 5;
    u32 err = 0u;

    for (;;) {
        u32 pif = nm::addr::pak_pif_buffer;
        if (nm::pif_last_command() == 0xCu && nm::pfs_last_channel() == channel) {
            pif += (u32)channel;
        } else {
            nm::pif_last_command() = 0xCu;
            nm::pfs_last_channel() = channel;
            for (s32 i = 0; i < channel; ++i) {
                *P<s8>(pif) = 0;
                pif += 1u;
            }
            nm::pak_pif_status() = 1;
            nm::view::PifCmdPacketView(pif).tx_len() = (s8)0xFF;
            nm::view::PifCmdPacketView(pif).cmd() = static_cast<u8>(1);
            nm::view::PifCmdPacketView(pif).rx_len() = 7;
            nm::view::PifCmdPacketView(pif).arg0() = 0xC;
            nm::view::PifCmdPacketView(pif).byte_a() = (s8)0xFF;
            nm::view::PifCmdPacketView(pif).byte_b() = (s8)0xFE;
        }

        nm::view::PifCmdPacketView(pif).arg1() = (s8)(addr_low >> 3);
        s32 addr_crc = native::tfs_cont_address_crc((s32)addr_low);
        nm::view::PifCmdPacketView(pif).arg2() = (s8)(addr_crc | addr_shifted);
        for (u32 i = 0; i < 4u; ++i) {
            *P<u8>(pif + 6u + i) = in_bytes[i];
        }
        native::os_si_raw_start_dma(1, (s32)nm::addr::pak_pif_buffer);
        s32 data_crc = gam_cont_data_crc_host(in_bytes, 4u);
        native::os_recv_mesg(queue, 0, 1);
        native::os_si_raw_start_dma(0, (s32)nm::addr::pak_pif_buffer);
        native::os_recv_mesg(queue, 0, 1);

        err = (u32)(nm::view::PifCmdPacketView(pif).cmd() & 0xC0u) >> 4;
        bool check_retry = false;
        if (err != 0u) {
            err = 1u;
            check_retry = true;
        } else if ((data_crc & 0xFF) != (s32)nm::view::PifCmdPacketView(pif).byte_a_u()) {
            err = native::caa_voice_get_status_native(queue, channel, status_out);
            if (err == 0u) {
                err = 4u;
                check_retry = true;
            }
        } else {
            check_retry = true;
        }

        if (check_retry && err == 4u) {
            s32 prev_retries = retries;
            retries -= 1;
            if (prev_retries >= 0) {
                continue;
            }
        }
        break;
    }

    native::sh_si_release_access();
    return err;
}

u32 gam_voice_cont_write4(s32 queue, s32 channel, s32 address, s32 buffer) {
    u8 in_bytes[4];
    for (u32 i = 0; i < 4u; ++i) {
        in_bytes[i] = *P<u8>((u32)buffer + i);
    }
    return gam_voice_cont_write4_host(queue, channel, address, in_bytes);
}

// func_80126EEC (start_grapple_by_place)
// Starts a grapple, choosing the pair of states from where the two wrestlers are
// (area bits): a man in area 8, a grab from the apron, a grab from outside onto a
// man on the apron or in the ring, a man on the cage wall, a man in the corner
// (taking over his corner), the special 0xA0/0xA1 pair, or the ordinary front
// grapple 0x51/0x52. The grab flags are updated to record the situation and are
// copied to the man.
void gam_start_grapple_by_place(s32 grabber, P<void> man) {
    u32 g = (u32)grabber;
    if ((nm::view::WrestlerView(man).area_bits() & 8u) != 0u) {
        native::awa_set_pair_states(grabber, 0xB4, (s32)man.a, 0xB5);
        return;
    }

    if ((nm::view::WrestlerView(g).area_bits() & 2u) != 0u) {
        if ((nm::view::WrestlerView(man).posture() & 6u) != 0u) {
            if ((nm::view::WrestlerView(man).flags_8a() & 1u) == 0u) {
                native::awa_set_pair_states(grabber, 0x7F, (s32)man.a, 0x80);
                nm::view::WrestlerView(man).grab_flags() = nm::view::WrestlerView(g).grab_flags() & ~4;
                return;
            }
        } else if ((nm::view::WrestlerView(g).grab_flags() & 0x80) != 0) {
            native::awa_set_pair_states(grabber, 0x7F, (s32)man.a, 0x80);
            nm::view::WrestlerView(man).grab_flags() = nm::view::WrestlerView(g).grab_flags() & ~4;
            return;
        }
    }

    if ((nm::view::WrestlerView(g).area_bits() & 4u) != 0u) {
        u16 man_area = nm::view::WrestlerView(man).area_bits();
        if ((man_area & 2u) != 0u) {
            nm::view::WrestlerView(g).grab_flags() = nm::view::WrestlerView(g).grab_flags() | 0x20000;
            native::awa_set_pair_states(grabber, 0x9C, (s32)man.a, 0x9D);
            nm::view::WrestlerView(man).grab_flags() = nm::view::WrestlerView(g).grab_flags();
            return;
        }
        if ((man_area & 0x3C1u) != 0u) {
            nm::view::WrestlerView(g).grab_flags() = nm::view::WrestlerView(g).grab_flags() | 0x40000;
            native::awa_set_pair_states(grabber, 0x86, (s32)man.a, 0x87);
            nm::view::WrestlerView(man).grab_flags() = nm::view::WrestlerView(g).grab_flags();
            return;
        }
    }

    if ((nm::view::WrestlerView(g).area_bits() & 1u) != 0u && (nm::view::WrestlerView(man).area_bits() & 0x400u) != 0u) {
        native::awa_set_pair_states(grabber, 0xCD, (s32)man.a, 0xCE);
        return;
    }

    // Ordinary cases: record apron and corner situations in the grab flags.
    if ((nm::view::WrestlerView(g).area_bits() & 2u) != 0u) {
        nm::view::WrestlerView(g).grab_flags() = nm::view::WrestlerView(g).grab_flags() | 0x400;
    }
    if ((nm::view::WrestlerView(man).area_bits() & 2u) != 0u) {
        nm::view::WrestlerView(g).grab_flags() = nm::view::WrestlerView(g).grab_flags() | 0x200;
    }

    s32 g_flags = nm::view::WrestlerView(g).grab_flags();
    if ((g_flags & 0x400) == 0 && (nm::view::WrestlerView(man).posture() & 6u) != 0u) {
        nm::view::WrestlerView(g).grab_flags() = g_flags | 0x100;
        nm::view::WrestlerView(g).corner() = static_cast<u16>(nm::view::WrestlerView(man).corner());
    }

    s32 g_flags_2 = nm::view::WrestlerView(g).grab_flags();
    s32 cleared = g_flags_2 & ~0x800;
    nm::view::WrestlerView(g).grab_flags() = cleared;
    if ((g_flags_2 & 0x708) == 0) {
        s32 marked = cleared | 0x800;
        nm::view::WrestlerView(g).grab_flags() = marked;
        if ((marked & 0x708) == 0 && (marked & 0x40) != 0) {
            native::awa_set_pair_states(grabber, 0xA0, (s32)man.a, 0xA1);
            return;
        }
    }

    native::awa_set_pair_states(grabber, 0x51, (s32)man.a, 0x52);
    u16 man_flags_80 = nm::view::WrestlerView(man).flags_80();
    nm::view::WrestlerView(man).grab_flags() = nm::view::WrestlerView(g).grab_flags() & ~4;
    nm::view::WrestlerView(man).flags_80() = (u16)(man_flags_80 & 0xFFDFu);
}

// func_80009F6C (build_text_texture)
// Builds (or returns the cached) text texture for a string or number in a given
// style: formats numbers (bit 30 of `text`), measures the text, allocates and
// clears the picture, draws the characters and applies slant and outline effects.
// Fails with 0 if the cache entry, the size budget (0x7FFF) or memory runs out.
s32 gam_build_text_texture(s32 text, s32 style) {
    s32 style_lo = style & 0xFFFF;
    s32 record = static_cast<s32>(native::glc_find_text_texture_entry(text, style_lo).a);
    if (record == 0) {
        return 0;
    }

    u32 rec = (u32)record;
    if (static_cast<u32>(nm::view::TextTextureView(rec).string()) != 0u) {
        return record;
    }

    bool is_num = ((text & 0x40000000) != 0);
    u8 num_buf[64]{};
    nm::view::TextTextureView(rec).string() = text;
    if (is_num) {
        native::glc_format_number_host(num_buf, text & 0x3FFFFF, style_lo);
    }

    // Style bits 0x30 choose the outline size, which also enlarges the texture.
    switch (style & 0x30) {
    case 0x10:
        nm::text_slant_rows() = 8;
        break;
    case 0x20:
        nm::text_slant_rows() = 2;
        break;
    case 0x30:
        nm::text_slant_rows() = 1;
        break;
    default:
        nm::text_slant_rows() = 0;
        break;
    }

    nm::view::TextTextureView(rec).style() = (s16)style;
    if (is_num) {
        native::gcf_measure_text_texture_host(record, style & 0xFFFF, num_buf);
    } else {
        native::gcf_measure_text_texture(record, style & 0xFFFF);
    }

    s32 size = nm::view::TextTextureView(rec).byte_size();
    if ((style & 0x30) != 0) {
        size += (size * nm::text_slant_rows()) / 4;
    }

    s32 total = nm::text_texture_total();
    // Native PC per-frame text-rasterization budget (256 KB, expanded from legacy N64 32 KB cap).
    constexpr u32 kNativeTextTextureFrameBudget = 0x40000u;
    if ((total != 0 && (u32)(total + size) > kNativeTextTextureFrameBudget) || static_cast<s32>(P<void>(nm::view::TextTextureView(rec).picture()).a) != 0) {
        nm::view::TextTextureView(rec).string() = 0u;
        return 0;
    }

    // Allocate the picture (and a work buffer for outlining), then draw.
    s32 picture_block = static_cast<s32>(native::mem_heap_alloc(nm::view::TextTextureView(rec).byte_size()).a);
    nm::view::TextTextureView(rec).picture() = P<void>(picture_block);    if (picture_block == 0) {
        nm::view::TextTextureView(rec).string() = 0u;
        return 0;
    }

    s32 size_bits = style & 0x30;
    s32 work = 0;
    if (size_bits != 0) {
        work = static_cast<s32>(native::mem_heap_alloc(nm::view::TextTextureView(rec).byte_size()).a);
    }

    s32 style_lo_2 = style & 0xFFFF;
    native::mem_zero_bytes(static_cast<s32>(P<void>(nm::view::TextTextureView(rec).picture()).a), nm::view::TextTextureView(rec).byte_size());
    if (is_num) {
        native::gcf_draw_text_into_texture_host(record, style_lo_2, num_buf);
    } else {
        native::gcf_draw_text_into_texture(record, style_lo_2);
    }
    if ((style & 8) != 0) {
        native::ama_slant_text_texture_lines(record, style_lo_2);
    }
    if (work != 0) {
        if (size_bits != 0) {
            native::qcs_outline_text_texture(record, work, size_bits);
        }
        native::mem_heap_free(work);
    }

    nm::text_texture_total() = nm::text_texture_total() + size;
    return record;
}

// func_80038DD0 (gb_pak_get_status)
// Reads the status of a Game Boy pak in the transfer pak: initialises it if it does
// not answer as ready, reads the status block, and combines its bytes into
// `status_out`. Returns 0 on success, 0xC if no pak is seated, 0xD if it changed,
// or a controller pak error code.
s32 gam_gb_pak_get_status(P<void> pfs, P<u8> status_out) {
    u8 buf[0x20] = {};

    s32 queue = static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a);
    s32 channel = nm::view::OSPfsView(pfs).channel();
    s32 status = native::gcf_cont_ram_read_host(queue, channel, 0x400, buf);

    bool ready = false;
    if (status != 2) {
        u32 last_byte = buf[0x1F];
        if (last_byte == 0x84u) {
            ready = true;
        }
    }

    if (!ready) {
        s32 init_err = native::caa_gb_pak_init(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), P<void>((s32)pfs.a), nm::view::OSPfsView(pfs).channel());
        if (init_err != 0) {
            return init_err;
        }
    }

    s32 queue_2 = static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a);
    s32 channel_2 = nm::view::OSPfsView(pfs).channel();
    s32 read_err = native::gcf_cont_ram_read_host(queue_2, channel_2, 0x580, buf);

    if (read_err != 0) {
        if (read_err == 2) {
            read_err = 4;
        }
        return read_err;
    }

    s32 pfs_err = native::rom_pfs_get_status(static_cast<u32>(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a)), nm::view::OSPfsView(pfs).channel());
    if (pfs_err != 0) {
        return pfs_err;
    }

    *status_out = buf[0];
    s32 combined = 0;
    for (u32 idx = 1u; idx < 0x20u; ++idx) {
        u32 cur_status = *status_out;
        u32 byte_val = buf[idx];
        combined = (s32)(cur_status | byte_val);
        *status_out = (u8)combined;
    }

    s32 masked = combined & 0x44;
    *status_out = (u8)masked;

    u32 tail_byte = buf[0x1F];
    s32 final_status = masked | (s32)tail_byte;
    *status_out = (u8)final_status;

    if ((final_status & 0x80) == 0) {
        return 0xC;
    }
    if ((final_status & 0x40) != 0) {
        return 0xD;
    }
    return pfs_err;
}

// func_800EC2B0 (move_by_rope_rebound_file)
// During a rope-rebound animation (files 0x2EB1..0x2EB4), moves the wrestler by the
// per-frame distance from the rebound tables along the axis of his rope side.
void gam_move_by_rope_rebound_file(P<void> wrestler) {

    s16 anim_file = nm::view::WrestlerView(wrestler).anim_file();

    u32 dist_table = 0u;
    if (anim_file == 0x2EB1 || anim_file == 0x2EB3) {
        dist_table = nm::addr::rebound_step_distances;
    } else if (anim_file == 0x2EB2 || anim_file == 0x2EB4) {
        dist_table = nm::addr::rebound_step_distances_2;
    } else {
        return;
    }

    s16 corner = nm::view::WrestlerView(wrestler).corner();
    s32 frame_off = (s32)nm::view::WrestlerView(wrestler).anim_frame() * 4;
    nm::Vec3f vec{0.0f, 0.0f, 0.0f};

    switch (corner) {
    case 0:
        vec.x = 0.0f;
        vec.z = *P<f32>(dist_table + (u32)frame_off);
        break;
    case 1:
        vec.z = 0.0f;
        vec.x = *P<f32>(dist_table + (u32)frame_off);
        break;
    case 2:
        vec.x = 0.0f;
        vec.z = -*P<f32>(dist_table + (u32)frame_off);
        break;
    case 3:
        vec.z = 0.0f;
        vec.x = -*P<f32>(dist_table + (u32)frame_off);
        break;
    default:
        break;
    }

    vec.y = 0.0f;
    native::qcs_move_wrestler_by_vec((s32)wrestler.a, vec);
}

// func_800F96CC (ai_pick_from_move_list_b)
// AI: picks an attack from move list B for a slot. A usable move is tried first
// (always if every move is usable, else 40% of the time), then a random one from the
// rest. Moves 0xD3/D4/D7/D8 lead to plan 0x4D; 0xD1/D2/D5/D6 to approaching (0x30)
// or plan 0x16 when already in reach. Returns 1 if a plan was set.
s32 gam_ai_pick_from_move_list_b(s32 slot) {
    s32 usable_moves[16]{};
    s32 other_moves[16]{};

    s32 count = *P<s16>(nm::addr::ai_move_list_b_count + (u32)(slot * 0xC));
    s32 usable = native::ai_split_move_list_native(count, usable_moves, other_moves, P<void>((slot << 5) + (s32)nm::addr::ai_move_list_b));
    s32 unusable = count - usable;

    if (usable != 0) {
        s32 chance = (unusable == 0) ? 0x3E8 : 0x190;
        if (native::core_chance_in_1000(chance) != 0) {
            s32 rnd = native::math_random_0_to_999();
            s32 move = usable_moves[LIFT_REM(rnd, usable)];
            switch (move) {
            case 0xD3:
            case 0xD4:
            case 0xD7:
            case 0xD8:
                native::ai_set_plan(0x4D);
                return 1;
            case 0xD1:
            case 0xD2:
            case 0xD5:
            case 0xD6: {
                u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
                s32 plan = (nm::view::AiRecordView(ai).reach_distance() < nm::view::AiRecordView(ai).target_distance()) ? 0x30 : 0x16;
                native::ai_set_plan(plan);
                return 1;
            }
            default:
                break;
            }
        }
    }

    if (unusable > 0) {
        s32 rnd = native::math_random_0_to_999();
        s32 other_move = other_moves[LIFT_REM(rnd, unusable)];
        switch (other_move) {
        case 0xD1:
        case 0xD2:
        case 0xD5:
        case 0xD6: {
            u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
            s32 plan = (nm::view::AiRecordView(ai).reach_distance() < nm::view::AiRecordView(ai).target_distance()) ? 0x30 : 0x16;
            native::ai_set_plan(plan);
            return 1;
        }
        case 0xD3:
        case 0xD4:
        case 0xD7:
        case 0xD8:
            native::ai_set_plan(0x4D);
            return 1;
        default:
            return 0;
        }
    }

    return 0;
}

// func_8011BE74 (find_part_option)
// Looks up option `id` of an editor part in its page text file. On success `out`
// gets the group index, two extra bytes and the option name; if the id is not found
// it gets -1, 0 and an error text.
void gam_find_part_option(s32 part, s32 id, P<void> out) {
    u32 file_base = (u32)native::qcs_load_page_text_file((s32)*P<s16>(nm::addr::page_streak_widget_files + (u32)(part * 2)));
    s32 group_count = nm::view::DataTableHeaderView(file_base).count_byte();
    u32 cur = file_base + 0xAu;

    u32 source = 0u;
    u32 destination = 0u;
    s32 copy_len = 0;
    bool found = false;

    for (s32 i = 0; i < group_count && !found; ++i) {
        while (*P<u8>(cur++) != 0u) {
        }
        u32 item_count = *P<u8>(cur);
        cur += 3u;

        for (s32 j = 0; j < (s32)item_count; ++j) {
            u32 name_ptr = cur + 1u;
            u32 item_id = *P<u8>(cur);

            u32 scan = name_ptr;
            while (*P<u8>(scan) != 0u) {
                scan += 1u;
            }
            u32 extra0 = nm::view::PartColourPairView(scan).col_a();
            u32 extra1 = nm::view::PartColourPairView(scan).col_b();
            cur = scan + 3u;

            if ((s32)(item_id & 0xFFu) == id) {
                nm::view::ColourRgb8View(out).r() = static_cast<u8>((s8)i);
                nm::view::ColourRgb8View(out).g() = (u8)extra0;
                nm::view::ColourRgb8View(out).b() = (u8)extra1;
                copy_len = native::str_length((s32)name_ptr);
                source = name_ptr;
                destination = out.a + 3u;
                found = true;
                break;
            }
        }
    }

    if (!found) {
        nm::view::ColourRgb8View(out).r() = static_cast<u8>(-1);
        nm::view::ColourRgb8View(out).g() = 0u;
        copy_len = native::str_length((s32)nm::addr::text_error2);
        source = nm::addr::text_error2;
        destination = out.a + 2u;
    }

    native::mem_copy_memory((s32)source, (s32)destination, copy_len + 1);
}

// func_800EA6E4 (wrestler_state_132_double_team_partner)
// Wrestler state 132 (the partner joining a double-team move): phase 0 starts the
// join and his animation of the move, phases 0/1 step the join movement, phase 2
// keeps the three wrestlers out of walls and, when the animation ends, adds the
// move's crowd value to his spirit.
void gam_wrestler_state_132_double_team_partner(P<void> step, s32 turn) {
    u32 self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(self).flags_8a() = (u16)(nm::view::WrestlerView(self).flags_8a() | 0x2000u);

    u32 self_2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self_2).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            native::gea_start_double_team_join((s32)step.a, turn);
            u32 self_3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 grab_flags = nm::view::WrestlerView(self_3).grab_flags();
            s32 grab_bit = ((grab_flags & 0x3000) == 0) ? (grab_flags & 0x80) : (grab_flags & 0x8000);
            s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).other_record_3()).a)), static_cast<s32>((grab_bit != 0) ? 1 : 0));
            s32 self_4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::ama_start_animation(self_4, file, 2);
            s32 self_5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 target_2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            game::count_hit_stat_native(nm_arg<P<void>>(self_5), nm_arg<P<void>>(target_2), nm_arg<u32>(0));
            u32 self_6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self_6).phase() + 1;
            nm::view::WrestlerView(self_6).phase() = next_phase;
        } else {
        }

        if (native::brc_step_double_team_join((s32)step.a) != 0) {
            u32 self_7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self_7).phase() + 1;
            nm::view::WrestlerView(self_7).phase() = next_phase;
        }
        return;
    }

    if (phase_below_2 == 0) {
        if (phase == 2) {
            s32 target = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            s32 third_man = static_cast<s32>(P<void>(nm::view::StepContextView(step).other_record_3()).a);
            native::ama_push_out_of_walls_with_partners((s32)self_2, target, third_man, 0);
            native::maf_break_backstage_object_at_impact(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
            if (native::maf_on_animation_ending((s32)step.a, 0) != 0) {
                u32 other3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).other_record_3()).a);
                u32 move_rec = static_cast<u32>(P<void>(nm::view::WrestlerView(other3).move_record()).a);
                native::crowd_add_to_spirit(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), (s32)nm::view::MoveRecordView(move_rec).byte_7());
            }
        }
    }
}

// func_800F9FB4 (ai_choose_attack_kind_at_rising_target)
// AI: with a successful skill roll, decides how to attack a target who is getting
// up. Picks strike (0), grapple (1) or move-list attack (2) from stamina-dependent
// tendencies or at random; outside the ring kind 2 is replaced. With the special
// meter flag set it may go for the special plan 0x41, approach, or fall back to
// plans 0x37, 1 or 2. Otherwise the chosen kind's picker is run.
void gam_ai_choose_attack_kind_at_rising_target(void) {
    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) == 0) {
        return;
    }

    s32 attack_kind = 0;
    if (nm::view::AiRecordView(nm::ai_record_now()).target_stamina_estimate() >= 0x64) {
        if (native::core_chance_in_1000(0x190) != 0) {
            attack_kind = nm::ai_kind_chance_standing_strong();
        } else {
            attack_kind = native::math_random_0_to_999() % 3;
        }
    }
    if (nm::view::AiRecordView(nm::ai_record_now()).target_stamina_estimate() < 0x64) {
        if (native::core_chance_in_1000(0x190) != 0) {
            attack_kind = nm::ai_kind_chance_standing();
        } else {
            attack_kind = native::math_random_0_to_999() % 3;
        }
    }

    if ((nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits() & 4u) != 0u && attack_kind == 2) {
        s32 rnd = native::math_random_0_to_999() % 2;
        if (rnd == 0) {
            attack_kind = 0;
        } else if (rnd == 1) {
            attack_kind = 1;
        }
    }

    u32 wrestler = nm::ref<u32>(nm::addr::ai_wrestler_now);
    // Special-meter case.
    if ((nm::view::WrestlerView(wrestler).meter_flags() & 4u) != 0u) {
        if ((nm::view::WrestlerView(wrestler).special_timer() >= 0x12D) && (attack_kind == 2) &&
            (nm::view::MatchInfoView(nm::view::WrestlerView(wrestler).match_info()).special_move_bits() & 0x200u) != 0u) {
            u32 move_list = static_cast<u32>(nm::view::AiRecordView(nm::ai_record_now()).move_list());
            s32 chance = ((nm::view::MoveListRecView(move_list).s2444() & 0x8000) != 0) ? 0x1C2 : 0xC8;
            if (native::core_chance_in_1000(chance) != 0) {
                native::ai_set_plan(0x41);
                return;
            }
        }

        u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
        if (nm::f64_130_11() < (f64)nm::view::AiRecordView(ai).target_distance()) {
            native::ai_set_plan(0x30);
            return;
        }
        if (nm::view::AiRecordView(ai).target_situation() == 0x13) {
            native::ai_set_plan(0x37);
            return;
        }
        if (native::core_chance_in_1000(0) != 0) {
            native::ai_set_plan(1);
            return;
        }
        native::ai_set_plan(2);
        return;
    }

    if (attack_kind == 0) {
        native::sls_ai_pick_strike_at_rising_target();
    } else if (attack_kind == 1) {
        native::sls_ai_pick_grapple_at_rising_target();
    } else if (attack_kind == 2) {
        native::gcf_ai_pick_attack_at_rising_target((s32)nm::view::WrestlerView(wrestler).slot());
    }
}

// func_801090D4 (ai_plan_95_guard_armed_target)
// AI plan 95 (guarding against a target swinging a weapon). Step 0: drops the plan
// unless the target is in state 3 or 8; against state 8 a difficulty roll decides
// whether to guard, against state 3 at close range it may switch to plan 6 or 0x2C
// instead. Step 1: presses the guard button (0x10) just as the target's hit window
// is about to open.
void gam_ai_plan_95_guard_armed_target(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();

    if (plan_step == 0) {
        u32 target = nm::ref<u32>(nm::addr::ai_target_now);
        s32 state = nm::view::WrestlerView(target).state();

        bool advance_step = false;
        if (state != 3) {
            if (state != 8) {
                native::ai_set_plan(0);
                return;
            }
            s32 idx2 = (s32)nm::ai_difficulty_index() * 2;
            if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_guard_armed_target_chances + (u32)idx2)) != 0) {
                advance_step = true;
            }
        } else {
            if ((f64)nm::view::AiRecordView(ai).estimate_of_68() < nm::ref<f64>(nm::addr::gallery_page_step)) {
                if (native::core_chance_in_1000(0x12C) != 0) {
                    native::ai_set_plan(6);
                    return;
                }
                u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
                s32 spirit = nm::view::AiRecordView(ai2).own_spirit_estimate();
                s32 idx2 = (s32)nm::ai_difficulty_index() * 2;
                s32 diff_chance = *P<s16>(nm::addr::ai_guard_armed_target_chances + (u32)idx2);
                if (native::core_chance_in_1000(static_cast<s32>(diff_chance + LIFT_TRUNC_W_D(2.0 * (f64)spirit))) == 0) {
                    native::ai_set_plan(0x2C);
                } else {
                    advance_step = true;
                }
            }
        }

        if (advance_step) {
            u32 ai3 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 next_step = nm::view::AiRecordView(ai3).plan_step() + 1;
            nm::view::AiRecordView(ai3).plan_step() = next_step;
        }
        return;
    }

    if (plan_step == 1) {
        u32 target = nm::ref<u32>(nm::addr::ai_target_now);
        s32 state = nm::view::WrestlerView(target).state();
        if (state != 3) {
            if (state != 8) {
                native::ai_set_plan(0);
                return;
            }
            s32 frames_to_window = (s32)nm::view::WrestlerView(target).window_start_frame() - (s32)nm::view::WrestlerView(target).anim_frame();
            if ((frames_to_window - 1) <= 0) {
                nm::view::AiRecordView(ai).buttons_held() = 0x10;
            }
        } else {
        }
    } else {
    }
}

// func_8010F6CC (apply_two_sides_match_result)
// Tournament: reveals the result of the current two-sided match in stages (phase
// kept in result_reveal_phase). First fills the match's result record, then updates
// the two sides' win counters in `match` and reports how the series stands:
// -1 still revealing or series not decided, 0/1/2 = which side(s) have reached
// the number of wins needed.
s32 gam_apply_two_sides_match_result(P<void> match) {
    s32 phase = nm::result_reveal_phase();
    if (phase == 3) {
        if (native::eng_step_result_reveal_progress(0) != 0) {
            nm::result_reveal_phase() = 1;
        }
        return -1;
    }

    if (phase == 2) {
        if (native::eng_step_result_reveal_progress(0) == 0) {
            return -1;
        }
        s32 mr = nm::match_result();
        s32 masked = mr & -(mr != 4 ? 1 : 0);
        if (masked == 3) {
            nm::view::MenuRowDefView(match.a).style() = (u8)(nm::view::MenuRowDefView(match.a).up() + 1u);
            nm::view::MenuRowDefView(match.a).anim_flags() = (u8)(nm::view::MenuRowDefView(match.a).down() + 1u);
        } else if (masked == 1) {
            nm::view::MenuRowDefView(match.a).style() = nm::view::MenuRowDefView(match.a).up();
            nm::view::MenuRowDefView(match.a).anim_flags() = (u8)(nm::view::MenuRowDefView(match.a).down() + 1u);
        } else {
            nm::view::MenuRowDefView(match.a).style() = (u8)(nm::view::MenuRowDefView(match.a).up() + 1u);
            nm::view::MenuRowDefView(match.a).anim_flags() = nm::view::MenuRowDefView(match.a).down();
        }

        if ((s32)static_cast<s8>(nm::view::MenuRowDefView(match).style()) >= nm::bracket_half_a()) {
            if ((s32)static_cast<s8>(nm::view::MenuRowDefView(match).anim_flags()) >= (nm::bracket_half_b() + 5)) {
                return 2;
            }
            return 1;
        }
        if ((s32)static_cast<s8>(nm::view::MenuRowDefView(match).anim_flags()) >= (nm::bracket_half_b() + 5)) {
            return 0;
        }

        s32 bm = nm::bracket_match();
        nm::result_reveal_progress() = 1;
        nm::result_reveal_step() = 1;
        nm::result_reveal_phase() = 3;
        nm::bracket_match() = bm + 1;
        return -1;
    }

    if (nm::result_reveal_progress() == 0) {
        s32 mr = nm::match_result();
        s32 masked = mr & -(mr != 4 ? 1 : 0);
        if (masked != 0) {
            native::eng_fill_result_record(P<void>((nm::bracket_match() * 8) + (s32)nm::addr::tournament_match_records), masked);
            s32 bm = nm::bracket_match();
            nm::result_reveal_progress() = 1;
            nm::result_reveal_step() = 1;
            nm::result_reveal_phase() = 2;
            native::wh_copy_pick_extras_to_slot((s32)*P<s8>(nm::addr::bracket_match_entrant_a + (u32)(bm * 8)), 0);
            native::wh_copy_pick_extras_to_slot((s32)*P<s8>(nm::addr::bracket_match_entrant_b + (u32)(nm::bracket_match() * 8)), 1);
        }
    }
    return -1;
}

// func_8011BF68 (rope_walk_direction)
// Rope walking: works out which way along the rope the wrestler should move. The
// d-pad input is limited to the two directions valid for his side; with no usable
// input a direction is chosen away from other men or towards the centre. On return
// `*dpad` holds the final direction; the result is 1 when the direction is the
// reverse of the one his current state (0x11 or other) is walking in.
s32 gam_rope_walk_direction(P<void> wrestler, s32 other, P<u16> dpad) {
    s32 corner2 = (s32)nm::view::WrestlerView(wrestler).corner() * 2;
    u16 dir_b = *P<u16>(nm::addr::rope_walk_directions_b + (u32)corner2);
    u16 dir_a = *P<u16>(nm::addr::rope_walk_directions_a + (u32)corner2);
    u16 allowed = (u16)(dir_b | dir_a);
    u16 cur_dpad = (u16)(*dpad & allowed);
    *dpad = cur_dpad;

    if ((cur_dpad & 0xF00u) == 0u) {
        s32 along = native::rom_directions_to_men_along_side(P<void>((s32)wrestler.a), other);
        s32 along_lo = along & 0xFFFF;
        if (along_lo == 0 || (s32)allowed == along_lo) {
            s16 corner = nm::view::WrestlerView(wrestler).corner();
            switch (corner) {
            case 0:
                *dpad = (nm::view::WrestlerView(wrestler).x() < 0.0f) ? 0x200u : 0x100u;
                break;
            case 1:
                *dpad = (nm::view::WrestlerView(wrestler).z() > 0.0f) ? 0x800u : 0x400u;
                break;
            case 2:
                *dpad = (nm::view::WrestlerView(wrestler).x() > 0.0f) ? 0x100u : 0x200u;
                break;
            case 3:
                *dpad = (nm::view::WrestlerView(wrestler).z() < 0.0f) ? 0x400u : 0x800u;
                break;
            default:
                break;
            }
        } else {
            s32 c2 = (s32)nm::view::WrestlerView(wrestler).corner() * 2;
            u16 a_bits = *P<u16>(nm::addr::rope_walk_directions_a + (u32)c2);
            if (((s32)a_bits & along) != 0) {
                *dpad = *P<u16>(nm::addr::rope_walk_directions_b + (u32)c2);
            } else {
                *dpad = a_bits;
            }
        }
    }

    s32 c2_end = (s32)nm::view::WrestlerView(wrestler).corner() * 2;
    if (nm::view::WrestlerView(wrestler).state() == 0x11) {
        u16 a_bits = *P<u16>(nm::addr::rope_walk_directions_a + (u32)c2_end);
        if ((a_bits & *dpad) == 0u) {
            *dpad = *P<u16>(nm::addr::rope_walk_directions_b + (u32)c2_end);
            return 1;
        }
        *dpad = a_bits;
        return 0;
    }

    u16 b_bits = *P<u16>(nm::addr::rope_walk_directions_b + (u32)c2_end);
    if ((b_bits & *dpad) == 0u) {
        *dpad = *P<u16>(nm::addr::rope_walk_directions_a + (u32)c2_end);
        return 1;
    }
    *dpad = b_bits;
    return 0;
}

// func_800FC810 (ai_choose_in_ladder_match)
// AI: chooses a plan in a ladder match. While the target is down (situations 0xF,
// 0x10, 0x13, 0x18) a roll based on the target's stamina decides whether to go for
// the ladder: set it up if already holding it in the ring (0x86), fetch it (0x85),
// leave the ring towards it (0x21/0x22) or climb it (0x87). Otherwise it reacts to
// a target on the ladder (0x8B, 0x21, 0x22) or shakes anyone off a ladder in the ring.
void gam_ai_choose_in_ladder_match(void) {

    s32 sit = nm::view::AiRecordView(nm::ai_record_now()).target_situation();
    if (sit == 0xF || sit == 0x10 || sit == 0x13 || sit == 0x18) {
        s32 idx = (s32)(s16)((s32)nm::view::AiRecordView(nm::ai_record_now()).target_stamina_estimate() / 50);
        if (idx >= 6) {
            idx = 5;
        }
        s32 chance = (s32)*P<u8>(nm::addr::ai_ladder_match_action_chances + (u32)idx) * 10;
        if (native::core_chance_in_1000(chance) != 0 &&
            (native::chs_was_recent_plan(0x13, 5) << 24) == 0) {
            u32 self = nm::ref<u32>(nm::addr::ai_wrestler_now);
            if (nm::view::MatchObjectView(nm::addr::ladder_match_object).held_by() == (s32)nm::view::WrestlerView(self).slot() &&
                (nm::view::WrestlerView(self).area_bits() & 1u) != 0u) {
                native::ai_set_plan(0x86);
                return;
            }
            if (nm::view::MatchObjectView(nm::addr::ladder_match_object).held_by() == -1) {
                u32 ladder_pos = nm::addr::ladder_match_object + 0x44u;
                const nm::Vec3f origin{0.0f, nm::view::MatchObjectView(nm::addr::ladder_match_object).y(), 0.0f};
                const nm::Vec3f ladder_vec = native::math_read_vec3(ladder_pos);
                f32 dist = native::math_distance_xz_native(origin, ladder_vec);
                if (nm::f64_30_2() < (f64)dist || (nm::view::MatchObjectView(nm::addr::ladder_match_object).flags() & 0x100u) == 0u) {
                    s32 own_q = nm::view::AiRecordView(nm::ai_record_now()).own_vector_quadrant();
                    s32 lad_q = native::math_quadrant_of_vector_native(ladder_vec);
                    if (own_q == lad_q || (nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits() & 1u) != 0u) {
                        native::ai_set_plan(0x85);
                        return;
                    }
                    s32 plan = (native::core_chance_in_1000(0x1F4) != 0) ? 0x21 : 0x22;
                    native::ai_set_plan(plan);
                    return;
                }
                if (nm::view::AiRecordView(nm::ai_record_now()).target_down_time() >= 0x3C) {
                    native::ai_set_plan(0x87);
                }
            }
        }
        return;
    }

    u16 target_area = nm::view::WrestlerView(nm::ai_target_now()).area_bits();
    if ((target_area & 8u) != 0u) {
        if ((target_area & 1u) != 0u) {
            u16 own_area = nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits();
            if ((own_area & 1u) != 0u) {
                native::ai_set_plan(0x8B);
            } else if ((own_area & 2u) != 0u) {
                native::ai_set_plan(0x21);
            } else {
                native::ai_set_plan(0x22);
            }
        }
    } else if (native::ai_someone_on_ladder_in_ring() != 0) {
        native::ai_press_c_right_when_free();
    }
}

// func_80105BDC (ai_plan_60_walk_back_along_apron)
// AI plan 60 (walk back along the apron): step 0 picks the direction along the
// apron side from the wrestler's slot (team corner) and a random duration of 25..42
// frames; step 1 holds it until the time runs out or he is no longer on the apron.
void gam_ai_plan_60_walk_back_along_apron(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();

    if (plan_step == 0) {
        s16 quad = nm::view::AiRecordView(ai).own_vector_quadrant();
        s32 buttons = 0;
        if (quad == 0 || quad == 2) {
            if (quad == 2) {
            }
            u32 self = nm::ref<u32>(nm::addr::ai_wrestler_now);
            u16 slot = static_cast<u16>(nm::view::WrestlerView(self).slot());
            buttons = ((slot & 2u) != 0u) ? 0x100 : 0x200;
        } else if (quad == 1 || quad == 3) {
            if (quad == 3) {
            }
            u32 self = nm::ref<u32>(nm::addr::ai_wrestler_now);
            u16 slot = static_cast<u16>(nm::view::WrestlerView(self).slot());
            buttons = ((slot & 2u) != 0u) ? 0x800 : 0x400;
        } else if (quad >= 2) {
        }

        u32 ai3 = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(ai3).built_buttons() = (s16)buttons;

        s32 rnd = native::math_random_0_to_999();
        u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(ai2).plan_step() = nm::view::AiRecordView(ai2).plan_step() + 1;
        s32 new_cnt = (rnd % 18) + 0x19;
        nm::view::AiRecordView(ai2).step_counter() = new_cnt;
    } else if (plan_step == 1) {
        s32 cnt = nm::view::AiRecordView(ai).step_counter() - 1;
        u16 built = nm::view::AiRecordView(ai).built_buttons();
        nm::view::AiRecordView(ai).buttons_held() = built;
        nm::view::AiRecordView(ai).step_counter() = cnt;
        if (cnt < 0) {
            native::ai_set_plan(0);
        } else {
            s32 own_sit = nm::view::AiRecordView(ai).own_situation();
            if (own_sit != 1) {
                native::ai_set_plan(0);
            }
        }
    }
}

// func_8012D0E8 (keep_preview_actors_in_view)
// Editor move preview: nudges the preview actors back towards the middle when a
// wrestler's placement drifts beyond the limit (150, or 180 when `wide`). During the
// blend-in frames of the animation all actors are shifted together; afterwards only
// the drifting actor is moved. A quarter of the overshoot is removed each call.
void gam_keep_preview_actors_in_view(P<void> editor, s32 count, s32 wide) {

    f32 limit = ((wide & 0xFF) != 0) ? 180.0f : 150.0f;
    if ((s32)nm::preview_anim_states() == 0x1C || count <= 0) {
        return;
    }

    nm::AnimDetails details{};
    s32 actor_off = 0;
    s32 place_off = 0;
    s32 place_end = count * 0xB24;
    do {
        f32 px = *P<f32>(nm::addr::wrestler_place_x + (u32)place_off);
        f32 pz = *P<f32>(nm::addr::wrestler_place_z + (u32)place_off);
        f32 dx = 0.0f;
        f32 dz = 0.0f;

        if (px < -limit) {
            dx = (px + limit) * 0.25f;
        } else if (limit < px) {
            dx = (px - limit) * 0.25f;
        }
        if (pz < -limit) {
            dz = (pz + limit) * 0.25f;
        } else if (limit < pz) {
            dz = (pz - limit) * 0.25f;
        }

        u32 actors_base = nm::view::EditorStateView(editor).actors();
        native::movex_anim_details_native(details, (s32)*P<s16>(actors_base + (u32)actor_off + 0x2FEu));
        u32 blend_end = details.byte_at(0x11u);
        s16 cur_frame = *P<s16>(nm::view::EditorStateView(editor).actors() + (u32)actor_off + 0x2F6u);

        if ((s32)cur_frame < (s32)blend_end && blend_end != 0u) {
            s32 off3 = 0;
            for (s32 i = 0; i < count; ++i) {
                u32 actor_ptr = nm::view::EditorStateView(editor).actors() + (u32)off3;
                nm::view::SceneActorView(actor_ptr).x() = nm::view::SceneActorView(actor_ptr).x() - dx;
                u32 actor_ptr_2 = nm::view::EditorStateView(editor).actors() + (u32)off3;
                nm::view::SceneActorView(actor_ptr_2).z() = nm::view::SceneActorView(actor_ptr_2).z() - dz;
                off3 += 0x318;
            }
        } else {
            u32 actor_ptr = nm::view::EditorStateView(editor).actors() + (u32)actor_off;
            nm::view::SceneActorView(actor_ptr).x() = nm::view::SceneActorView(actor_ptr).x() - dx;
            u32 actor_ptr_2 = nm::view::EditorStateView(editor).actors() + (u32)actor_off;
            nm::view::SceneActorView(actor_ptr_2).z() = nm::view::SceneActorView(actor_ptr_2).z() - dz;
        }

        place_off += 0xB24;
        actor_off += 0x318;
    } while (place_off < place_end);
}

// func_80145E38 (league_standings)
// Returns a bit mask describing the league table. While matches remain it comes
// from the tie-break routine; once all are played, the entrants are sorted by
// points and the mask has bit n for each entrant in first place and bit n+16 for
// each in second place.
s32 gam_league_standings(void) {
    s32 mask = 0;
    if (native::tfs_league_has_unplayed_match() != 0) {
        u16 results[0x78]{};
        s32 offset = 0;
        for (s32 i = 0; i < 0x78; ++i) {
            u8 val = *P<u8>(nm::addr::tournament_match_records + 2u + (u32)offset);
            offset += 8;
            results[i] = (u16)(s16)(s8)val;
        }
        s32 ties = native::htm_break_league_ties_host(results, 0);
        if (ties != 0) {
            s32 count_plus_1 = (s32)nm::entrant_count() + 1;
            mask = ties | ((((1 << (count_plus_1 & 31)) - 1) & ~ties) << 16);
        } else {
            mask = native::htm_break_league_ties_host(results, 1) << 16;
        }
    } else {
        s32 points[16]{};
        s32 order[16]{};
        s32 n = nm::entrant_count();
        native::agm_sort_entrants_by_points_native(order, points, n);

        s32 runner_up_pts = 0;
        s32 count = nm::entrant_count();
        s32 top_pts = points[0];
        if (count > 0) {
            for (s32 j = 0; j < count; ++j) {
                s32 pts = points[j];
                s32 entrant_idx = order[j];
                if (pts >= top_pts) {
                    s32 bit = 1 << (entrant_idx & 31);
                    mask |= bit;
                } else if (pts >= runner_up_pts) {
                    runner_up_pts = pts;
                    s32 bit = 1 << ((entrant_idx + 16) & 31);
                    mask |= bit;
                }
            }
        }
    }
    return static_cast<s32>(mask);
}

// func_80004858 (write_save_block_if_changed)
// Writes one 0x78-byte block of the save image to flash, unless the block's
// current flash page already holds identical data. A changed block goes to the next
// free page (erasing a sector first when a new one is entered and wear distance
// allows), retrying on write errors. Returns the page used, or -1 on failure.
s32 gam_write_save_block_if_changed(s32 block, s32 previous) {
    s32 write_res = -1;
    s32 block_i = (s32)(s16)block;
    s32 save_image = nm::flash_save_image();
    s32 page = *P<s16>(nm::addr::flash_block_map + (u32)(block_i * 2));
    s32 byte_off = block_i * 0x78;
    s32 src_addr = save_image + byte_off;

    // Compare with what flash already has for this block.
    if (page != -1) {
        s32 cmp_len = nm::flash_save_size() - byte_off;
        s32 below_121 = (cmp_len < 0x79) ? 1 : 0;
        if (below_121 == 0) {
            cmp_len = 0x78;
        }
        native::hfs_read_flash_page(page);
        if (native::gcf_compare_bytes((s32)nm::addr::flash_read_page_data, src_addr, cmp_len) == 0) {
            src_addr = 0;
            write_res = 0;
        }
    }

    // Changed: copy to the write buffer and find a page that takes the write.
    if (src_addr != 0) {
        native::mem_copy_memory(src_addr, (s32)nm::addr::flash_write_page_data, 0x78);
        nm::flash_write_buffer() = (s16)previous;
        nm::flash_write_page_block() = (s16)block;
        if (write_res == -1) {
            for (;;) {
                page = native::save_next_flash_write_page();
                s32 page_s16 = (s32)(s16)page;
                s32 page_in_sector = page & 0x7F;
                if (page_s16 == -1) {
                    break;
                }
                if (page_in_sector == 0) {
                    s32 oldest = nm::flash_oldest_page();
                    s32 dist = native::save_flash_sector_distance(oldest, page_s16);
                    s32 dist_ok = ((s32)(s16)dist < 4) ? 1 : 0;
                    if (dist_ok == 0 || native::save_erase_flash_sector(page_s16) == -1) {
                        page = -1;
                        break;
                    }
                }
                write_res = native::brc_write_flash_page((page << 16) >> 16);
                if (write_res != -1) {
                    break;
                }
            }
            if (write_res == -1) {
                page = -1;
            }
        }
    } else {
        if (write_res == -1) {
            page = -1;
        }
    }
    return (page << 16) >> 16;
}

// func_800EAD70 (wrestler_state_158_step_over_lying_man)
// Wrestler state 158 (stepping over a lying man): phase 0 starts animation 0x2ECB,
// extends the lying man's down time by the animation length (unless his flag 2 is
// set) and takes the stored facing; afterwards contact with other wrestlers is
// checked each frame until the animation ends. Wall collision runs every frame.
void gam_wrestler_state_158_step_over_lying_man(P<void> step) {
    u32 self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();

    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            native::ama_start_animation((s32)self, 0x2ECB, 3);
            u32 self_cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 hopped_off = nm::view::WrestlerView(self_cur).last_hopped() * 0x358;
            u32 hopped_rec = kAddrWrestlers + (u32)hopped_off;
            u16 hopped_counter = nm::view::WrestlerView(hopped_rec).state_counter();
            if ((hopped_counter & 2u) == 0u) {
                u8 anim_param = nm::view::WrestlerView(self_cur).anim_param();
                u16 down_t = static_cast<u16>(nm::view::WrestlerView(hopped_rec).down_timer());
                nm::view::WrestlerView(hopped_rec).down_timer() = (s16)(down_t + anim_param);
            }
            u32 self_2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(self_2).facing() = nm::view::WrestlerView(self_2).slide_turn();
            u32 self_3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(self_3).phase() + 1;
            nm::view::WrestlerView(self_3).phase() = next_phase;
            self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        }

        s32 hit = native::pmc_probe_contact_moved_by((s32)self, 0, -1);
        s32 below_100 = (hit < 0x64) ? 1 : 0;
        if (hit != -1) {
            if (below_100 != 0) {
                s32 f80_bit3 = (s32)(nm::view::WrestlerView(kAddrWrestlers + (u32)(hit * 0x358)).flags_80() & 8u);
                if (f80_bit3 != 0) {
                    u32 self_w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    s32 frame_below_14 = (nm::view::WrestlerView(self_w).anim_frame() < 0xE) ? 1 : 0;
                    if (frame_below_14 == 0) {
                        native::wh_find_touching_wrestler((s32)self_w, 0x41000000);
                    }
                } else {
                    u32 self_w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    native::wh_find_touching_wrestler((s32)self_w, 0x40800000);
                }
            } else {
            }
        } else {
        }
        native::maf_on_animation_ending((s32)step.a, 0);
    }

    s32 self_end = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    native::eng_push_out_of_walls(self_end, 0x3F800000, 0, 2);
}

// func_8002FA50 (voice_cont_read2)
// Reads two bytes from the voice-recognition unit at `address` (command 0xB) into
// `out_bytes`, verifying the data checksum and retrying up to three more times on a
// retryable error. Returns 0 or an error code.
u32 gam_voice_cont_read2_host(s32 queue, s32 channel, s32 address, u8 out_bytes[2]) {
    u8 status_out = 0;
    s32 retries = 2;

    native::core_si_get_access();
    u32 addr_low = (u32)address & 0xFFFFu;
    s32 addr_shifted = address << 5;
    u32 err = 0u;

    for (;;) {
        u32 pif = nm::addr::pak_pif_buffer;
        if (nm::pif_last_command() == 0xBu && nm::pfs_last_channel() == channel) {
            pif += (u32)channel;
        } else {
            nm::pif_last_command() = 0xBu;
            nm::pfs_last_channel() = channel;
            for (s32 i = 0; i < channel; ++i) {
                *P<s8>(pif) = 0;
                pif += 1u;
            }
            nm::pak_pif_status() = 1;
            nm::view::PifCmdPacketView(pif).tx_len() = (s8)0xFF;
            nm::view::PifCmdPacketView(pif).rx_len() = 3;
            nm::view::PifCmdPacketView(pif).cmd() = static_cast<u8>(3);
            nm::view::PifCmdPacketView(pif).arg0() = 0xB;
            nm::view::PifCmdPacketView(pif).byte_8() = (s8)0xFF;
            nm::view::PifCmdPacketView(pif).byte_9() = (s8)0xFE;
        }

        nm::view::PifCmdPacketView(pif).arg1() = (s8)(addr_low >> 3);
        s32 addr_crc = native::tfs_cont_address_crc((s32)addr_low);
        nm::view::PifCmdPacketView(pif).arg2() = (s8)(addr_crc | addr_shifted);
        native::os_si_raw_start_dma(1, (s32)nm::addr::pak_pif_buffer);
        native::os_recv_mesg(queue, 0, 1);
        native::os_si_raw_start_dma(0, (s32)nm::addr::pak_pif_buffer);
        native::os_recv_mesg(queue, 0, 1);

        err = (u32)(nm::view::PifCmdPacketView(pif).cmd() & 0xC0u) >> 4;
        bool check_retry = false;
        if (err != 0u) {
            err = 1u;
            check_retry = true;
        } else {
            u32 data_ptr = pif + 6u;
            s32 data_crc = native::pmc_cont_data_crc_of_length((s32)data_ptr, 2);
            if ((data_crc & 0xFF) != (s32)nm::view::PifCmdPacketView(pif).byte_8_u()) {
                err = native::caa_voice_get_status_native(queue, channel, status_out);
                if (err == 0u) {
                    err = 4u;
                    check_retry = true;
                }
            } else {
                out_bytes[0] = *P<u8>(data_ptr);
                out_bytes[1] = *P<u8>(data_ptr + 1u);
                check_retry = true;
            }
        }

        if (check_retry && err == 4u) {
            s32 prev_retries = retries;
            retries -= 1;
            if (prev_retries >= 0) {
                continue;
            }
        }
        break;
    }

    native::sh_si_release_access();
    return err;
}

u32 gam_voice_cont_read2(s32 queue, s32 channel, s32 address, s32 buffer) {
    u8 out_bytes[2]{};
    u32 err = gam_voice_cont_read2_host(queue, channel, address, out_bytes);
    if (err == 0u) {
        *P<u8>((u32)buffer) = out_bytes[0];
        *P<u8>((u32)buffer + 1u) = out_bytes[1];
    }
    return err;
}

// func_800E6824 (set_actor_belt)
// Entrance scenes (venue mode 3): gives a scene actor a championship belt model if
// he is one of the listed belt carriers, or the holder (or tag partner) of the
// title on the line. The World title (belt 0) uses variant 7 for wrestler ID 2 and
// variant 8 for wrestlers with ability 0x29. Anyone else gets no belt.
void gam_set_actor_belt(s32 actor) {
    u32 actor_rec = nm::ref<u32>(nm::addr::scene_actors) + (u32)(actor * 0x318);
    s32 found = 0;
    if (nm::venue_mode() != 3u) {
        return;
    }

    s32 belt = nm::title_on_the_line();
    // Only Story Mode (menu_context == 8) uses the explicit belt_carrier_titles table (matching sls_carried_belt);
    // Exhibition and Career matches resolve the defending champion strictly from title_on_the_line().
    if (nm::menu_context() == 8) {
        for (s32 i = 0; i < 4; ++i) {
            s8 carrier_title = *P<s8>(nm::addr::belt_carrier_titles + (u32)i);
            if (carrier_title != -1) {
                belt = -1;
                if ((s32)*P<u16>(nm::addr::belt_carrier_superstars + (u32)(i * 2)) == (s32)nm::view::SceneActorView(actor_rec).wanted_superstar() &&
                    (s32)*P<u8>(nm::addr::belt_carrier_costumes + (u32)i) == (s32)nm::view::SceneActorView(actor_rec).costume()) {
                    belt = (s32)carrier_title;
                    found = 1;
                    break;
                }
            }
        }
    }

    if (belt != -1) {
        if (found == 0) {
            u16 h0_id = 0u, h1_id = 0u;
            u8 h0_cos = 0u, h1_cos = 0u;
            if (native::belts_get_holder(belt, h0_id, h0_cos, h1_id, h1_cos)) {
                const s32 wanted_s = static_cast<s32>(nm::view::SceneActorView(actor_rec).wanted_superstar());
                const s32 actor_cos = static_cast<s32>(nm::view::SceneActorView(actor_rec).costume());
                if (static_cast<s32>(h0_id) == wanted_s && static_cast<s32>(h0_cos) == actor_cos) {
                    found = 1;
                } else if (native::belts_index_is_tag(belt) && h1_id != 0u &&
                           static_cast<s32>(h1_id) == wanted_s && static_cast<s32>(h1_cos) == actor_cos) {
                    found = 1;
                }
            }
        }

        if (found != 0) {
            if (belt == 0 && !native::belts_active_is_non_wwf()) {
                s16 wanted = nm::view::SceneActorView(actor_rec).wanted_superstar();
                if (wanted == 2) {
                    belt = 7;
                } else if (native::misc_superstar_ability((s32)wanted, 0x29) != 0) {
                    belt = 8;
                }
            }
            s32 actor_s16 = (s32)(s16)actor;
            native::ssd_set_belt_model(actor_s16, actor_s16, (s32)(s16)belt);
            return;
        }
    }

    s32 actor_s16 = (s32)(s16)actor;
    native::ssd_set_belt_model(actor_s16, actor_s16, -1);
}

// func_800F812C (ai_choose_away_from_target_outside)
// AI: with a successful skill roll, decides what to do when outside the ring and
// far from the target (more than 200 away on a different side, or 250 on the same
// side). Options in order: plan 0x29 when both are flagged out on opposite sides,
// look for a weapon (0x65), plan 0x26, re-enter (0x21/0x22), run (0x28), or a pick
// from the fallback table. Same-side chances are halved. Returns 1 if a plan was set.
s32 gam_ai_choose_away_from_target_outside(void) {
    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) == 0) {
        return 0;
    }

    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s16 own_q = nm::view::AiRecordView(ai).own_vector_quadrant();
    s16 tgt_q = nm::view::AiRecordView(ai).target_vector_quadrant();

    if (own_q != tgt_q) {
        if (!(nm::f64_200_8() < (f64)nm::view::AiRecordView(ai).estimate_of_68())) {
            return 0;
        }

        if ((nm::view::WrestlerView(nm::ai_wrestler_now()).match_flags() & nm::view::WrestlerView(nm::ai_target_now()).match_flags() & 1u) != 0u &&
            (s16)(own_q ^ 2) == tgt_q) {
            native::ai_set_plan(0x29);
            return 1;
        }

        u32 self = nm::ref<u32>(nm::addr::ai_wrestler_now);
        if ((nm::view::WrestlerView(self).held_flags() & 1u) == 0u) {
            s16 base_c = *P<s16>(nm::addr::ai_away_pick_up_chances + (u32)((s32)nm::ai_personality() * 2));
            u32 minfo = static_cast<u32>(P<void>(nm::view::WrestlerView(self).match_info()).a);
            f32 factor = *P<f32>(nm::addr::ai_away_pick_up_weight_factors + (u32)((s32)nm::view::MatchInfoView(minfo).weapon_plan_chance() * 4));
            if (native::core_chance_in_1000((s32)(s16)LIFT_TRUNC_W_S((f32)base_c * factor)) != 0) {
                native::ai_set_plan(0x65);
                return 1;
            }
            if ((nm::view::WrestlerView(nm::ai_wrestler_now()).held_flags() & 1u) == 0u) {
                s32 c38 = *P<s16>(nm::addr::ai_away_plan_38_chances + (u32)((s32)nm::ai_personality_2() * 2));
                if (native::core_chance_in_1000(c38) != 0) {
                    native::ai_set_plan(0x26);
                    return 1;
                }
            }
        }

        s32 c33 = *P<s16>(nm::addr::ai_away_plan_33_34_chances + (u32)((s32)nm::ai_personality() * 2));
        if (native::core_chance_in_1000(c33) != 0) {
            s32 plan = (native::core_chance_in_1000(0x1F4) != 0) ? 0x21 : 0x22;
            native::ai_set_plan(plan);
            return 1;
        }
        s32 c_run = *P<s16>(nm::addr::ai_away_run_chances + (u32)((s32)nm::ai_personality() * 2));
        if (native::core_chance_in_1000(c_run) != 0) {
            native::ai_set_plan(0x28);
            return 1;
        }
        native::ai_pick_plan_from_table((s32)nm::addr::ai_away_from_target_plan_table);
        return 1;
    }

    // Same side of the ring: same options with halved chances.
    if (!(nm::f64_250_5() < (f64)nm::view::AiRecordView(ai).estimate_of_68())) {
        return 0;
    }

    u32 self = nm::ref<u32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(self).held_flags() & 1u) == 0u) {
        s16 base_c = *P<s16>(nm::addr::ai_away_pick_up_chances + (u32)((s32)nm::ai_personality() * 2));
        u32 minfo = static_cast<u32>(P<void>(nm::view::WrestlerView(self).match_info()).a);
        f32 factor = *P<f32>(nm::addr::ai_away_pick_up_weight_factors + (u32)((s32)nm::view::MatchInfoView(minfo).weapon_plan_chance() * 4));
        s32 trunc_c = LIFT_TRUNC_W_S((f32)base_c * factor);
        if (native::core_chance_in_1000(gam_half_s16_toward_zero(trunc_c)) != 0) {
            native::ai_set_plan(0x65);
            return 1;
        }
        if ((nm::view::WrestlerView(nm::ai_wrestler_now()).held_flags() & 1u) == 0u) {
            s32 c38 = *P<u16>(nm::addr::ai_away_plan_38_chances + (u32)((s32)nm::ai_personality_2() * 2));
            if (native::core_chance_in_1000(gam_half_s16_toward_zero(c38)) != 0) {
                native::ai_set_plan(0x26);
                return 1;
            }
        }
    }

    s32 c33 = *P<u16>(nm::addr::ai_away_plan_33_34_chances + (u32)((s32)nm::ai_personality() * 2));
    if (native::core_chance_in_1000(gam_half_s16_toward_zero(c33)) != 0) {
        s32 plan = (native::core_chance_in_1000(0x1F4) != 0) ? 0x21 : 0x22;
        native::ai_set_plan(plan);
        return 1;
    }
    s32 c_run = *P<s16>(nm::addr::ai_away_run_chances + (u32)((s32)nm::ai_personality() * 2));
    if (native::core_chance_in_1000(c_run) != 0) {
        native::ai_set_plan(0x28);
        return 1;
    }
    native::ai_pick_plan_from_table((s32)nm::addr::ai_away_from_target_plan_table);
    return 1;
}

// func_8011C858 (place_part_colour_markers)
// Editor colour pickers: moves the two colour marker widgets to the swatches for
// colour indexes `first` and `second` of a part (bits 0 and 1 of `which` select
// which marker to update), starting their slide/appear animation.
s32 gam_place_part_colour_markers(s32 part, s32 first, s32 second, s32 which) {
    f32 pos_x = 0.0f;
    f32 pos_y = 0.0f;

    s32 count_extra = (part == 4 || part == 7) ? 0 : 0xC;
    s32 total_count = count_extra | 8;

    s32 cmd1 = 0;
    s32 a3_1 = 0x80;
    s32 arg4_1 = 0;
    s32 arg5_1 = 0;
    if (first >= 0) {
        s32 bit0 = which & 1;
        if (bit0 != 0) {
            s32 last_idx = total_count - 1;
            native::gwm_widget_get_pos(1, 0x1C, &pos_x, &pos_y, 0);
            s32 first8 = first * 8;
            pos_x = pos_x + ((f32)first8 + (-(f32)last_idx * 4.0f));
            native::gwm_widget_set_pos_f(1, 0x1E, pos_x, pos_y, 0);
            if (native::gwm_menu_widget_command(1, 0x1E, 0x16, 0, 0, 0) != 0) {
                native::gwm_menu_widget_command(1, 0x1E, 0x11, 0xA, 0, 0);
                cmd1 = 0;
                a3_1 = 5;
                arg4_1 = -0x3E8;
                arg5_1 = 0;
            } else {
                native::gwm_menu_widget_command(1, 0x1E, 0x10, 0xA, 0, 0);
                native::gwm_menu_widget_command(1, 0x1E, 0, 5, -0x3E8, 0);
                cmd1 = 0x1F;
                a3_1 = 5;
                arg4_1 = 0;
                arg5_1 = 1;
            }
        }
    }
    native::gwm_menu_widget_command(1, 0x1E, cmd1, a3_1, arg4_1, arg5_1);

    s32 bit1 = which & 2;
    s32 cmd2 = 0;
    s32 a3_2 = 0x80;
    s32 arg4_2 = 0;
    s32 arg5_2 = 0;
    if (second >= 0 && bit1 != 0) {
        s32 last_idx = total_count - 1;
        native::gwm_widget_get_pos(1, 0x1D, &pos_x, &pos_y, 0);
        s32 second8 = second * 8;
        pos_x = pos_x + ((f32)second8 + (-(f32)last_idx * 4.0f));
        native::gwm_widget_set_pos_f(1, 0x1F, pos_x, pos_y, 0);
        if (native::gwm_menu_widget_command(1, 0x1F, 0x16, 0, 0, 0) != 0) {
            native::gwm_menu_widget_command(1, 0x1F, 0x11, 0xA, 0, 0);
            return native::gwm_menu_widget_command(1, 0x1F, 0, 5, -0x3E8, 0);
        }
        native::gwm_menu_widget_command(1, 0x1F, 0x10, 0xA, 0, 0);
        native::gwm_menu_widget_command(1, 0x1F, 0, 5, -0x3E8, 0);
        cmd2 = 0x1F;
        a3_2 = 5;
        arg4_2 = 0;
        arg5_2 = 1;
    }
    return native::gwm_menu_widget_command(1, 0x1F, cmd2, a3_2, arg4_2, arg5_2);
}

// func_801382BC (try_corner_tag)
// Tag matches: tries to make a tag at the corner. The legal man in the ring tags
// when his partner is at their corner within range and the player holds the stick
// towards him (or the corner direction for the alternate tag). A non-legal man at
// the corner can also start the tag himself from state 0xA or from the apron.
// Returns 1 if tag states were started.
s32 gam_try_corner_tag(P<void> step) {
    if ((nm::match_flags() & 0x2000) == 0 || (nm::match_rules() & 0x40) != 0) {
        return 0;
    }

    u32 self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 partner_slot = nm::view::WrestlerView(self).partner_slot_c();
    if (partner_slot == (s32)nm::view::WrestlerView(self).slot()) {
        return 0;
    }

    u32 partner = kAddrWrestlers + (u32)(partner_slot * 0x358);
    if ((nm::view::WrestlerView(self).area_bits() & 1u) != 0u && (nm::view::WrestlerView(self).control_flags() & 0x10u) != 0u) {
        if (native::phys_at_own_tag_corner((s32)partner) != 0 &&
            native::core_bodies_within_range(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), (s32)partner) != 0) {
            if ((nm::view::WrestlerView(partner).tag_flags() & 8u) != 0u) {
                u16 stick_bits = *P<u16>(nm::addr::side_stick_bits + (u32)(nm::view::WrestlerView(partner).zone_index() * 2));
                if ((stick_bits & nm::view::StepContextView(step).controls_held()) != 0u) {
                    native::phys_set_corner_tag_states(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), (s32)partner, 0);
                    return 1;
                }
            }
            if ((nm::view::WrestlerView(partner).tag_flags() & 0x10u) != 0u) {
                u32 self_cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 idx = ((nm::view::WrestlerView(self_cur).control_flags() & 0x20u) == 0u) ? 4 : 0;
                u16 corner_bits = *P<u16>(nm::addr::corner_stick_bits + (u32)idx);
                if ((corner_bits & nm::view::StepContextView(step).controls_held()) == corner_bits) {
                    native::phys_set_corner_tag_states((s32)self_cur, (s32)partner, 1);
                    return 1;
                }
            }
        }
    }

    if ((nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).control_flags() & 0x10u) == 0u) {
        if (native::phys_at_own_tag_corner(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a))) != 0 &&
            native::core_bodies_within_range(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), (s32)partner) != 0 &&
            nm::view::WrestlerView(partner).state() == 1 &&
            (nm::view::WrestlerView(partner).area_bits() & 1u) != 0u) {
            u32 self_cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            if (nm::view::WrestlerView(self_cur).state() == 0xA) {
                native::phys_set_corner_tag_states((s32)self_cur, (s32)partner, 1);
                return 1;
            }
            if ((nm::view::WrestlerView(self_cur).area_bits() & 2u) != 0u) {
                native::phys_set_corner_tag_states((s32)self_cur, (s32)partner, 0);
                return 1;
            }
        }
    }
    return 0;
}

// func_80142E80 (try_object_wall_action)
// Handles using an interactive wall object (wall flag 0x20) with C-left plus the
// stick towards it: wall numbers 0x2E..0x35 and 0xBC..0xC3 start climbing state
// 0x8C (with the upper or lower variant), anything else starts state 0x8A on that
// wall. Returns 1 if an action was started.
s32 gam_try_object_wall_action(P<void> step) {
    u32 self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 wall = static_cast<u32>(P<void>(nm::view::WrestlerView(self).nearest_wall()).a);
    if ((nm::view::WallRecordView(wall).flags() & 0x20u) == 0u) {
        return 0;
    }

    u16 wall_no = nm::view::WallRecordView(wall).wall_number();
    if ((u32)(wall_no - 0x2Eu) < 8u) {
        const u8 step_bit = (wall_no >= 0x33u) ? 2u : 1u;
        if ((static_cast<u8>(nm::backstage_intact_bits()) & step_bit) == 0u) {
            return 0;
        }
        if (nm::view::WrestlerView(self).state() == 1 &&
            (nm::view::StepContextView(step).controls_pressed() & 2u) != 0u &&
            (nm::view::WrestlerView(self).apron_stick_bits() & nm::view::StepContextView(step).controls_held()) != 0u) {
            native::cfg_release_held_object((s32)self, 0);
            native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x8C);
            u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 lad_val = 4;
            if (static_cast<s16>(nm::view::WallRecordView(nm::view::WrestlerView(w).nearest_wall()).wall_number()) >= 0x33) {
                nm::view::WrestlerView(w).state_counter() = (u16)(nm::view::WrestlerView(w).state_counter() | 4u);
                lad_val = 5;
            } else {
                nm::view::WrestlerView(w).state_counter() = (u16)(nm::view::WrestlerView(w).state_counter() | 2u);
            }
            nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).ladder() = lad_val;
            return 1;
        }
        return 0;
    }

    if ((u32)(wall_no - 0xBCu) < 8u) {
        const u8 prop_bit = (wall_no >= 0xC0u) ? 0x40u : 0x20u;
        if ((static_cast<u8>(nm::backstage_intact_bits()) & prop_bit) == 0u) {
            return 0;
        }
        if (nm::view::WrestlerView(self).state() == 1 &&
            (nm::view::StepContextView(step).controls_pressed() & 2u) != 0u &&
            (nm::view::WrestlerView(self).apron_stick_bits() & nm::view::StepContextView(step).controls_held()) != 0u) {
            native::cfg_release_held_object((s32)self, 0);
            native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x8C);
            u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 lad_val = 4;
            if (static_cast<s16>(nm::view::WallRecordView(nm::view::WrestlerView(w).nearest_wall()).wall_number()) >= 0xC0) {
                nm::view::WrestlerView(w).state_counter() = (u16)(nm::view::WrestlerView(w).state_counter() | 0x10u);
                lad_val = 5;
            } else {
                nm::view::WrestlerView(w).state_counter() = (u16)(nm::view::WrestlerView(w).state_counter() | 8u);
            }
            nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).ladder() = lad_val;
            return 1;
        }
        return 0;
    }

    bool trigger = (nm::view::WrestlerView(self).state() == 1 &&
                    (nm::view::StepContextView(step).controls_pressed() & 2u) != 0u &&
                    (nm::view::WrestlerView(self).apron_stick_bits() & nm::view::StepContextView(step).controls_held()) != 0u);
    if (!trigger) {
        u32 self_cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if (nm::view::WrestlerView(self_cur).state() == 3 && (nm::view::StepContextView(step).controls_held() & 2u) != 0u) {
            trigger = true;
        }
    }

    if (trigger) {
        u32 self_cur = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(self_cur).pull_wall() = P<void>(static_cast<u32>(P<void>(nm::view::WrestlerView(self_cur).nearest_wall()).a));        native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x8A);
        return 1;
    }
    return 0;
}

// func_8003B814 (pfs_check_pack_id)
// Controller pak: validates the pak's ID block. Re-reads the backup copies (pages
// 3, 4 and 6) into `id` until one has correct checksums, then rewrites the other
// copies (and page 1) from it. Returns 0xA if no copy is valid, or an I/O error.
s32 gam_pfs_check_pack_id(P<void> pfs, s32 id) {
    if (nm::view::OSPfsView(pfs).activebank() != 0u) {
        s32 err = native::qcs_pfs_select_bank((s32)pfs.a, 0);
        if (err != 0) {
            return err;
        }
    }

    static const u16 kPages[4] = {1u, 3u, 4u, 6u};
    s32 matched = 1;
    while (matched < 4) {
        s32 status = native::gcf_cont_ram_read(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), (s32)kPages[matched], id);
        if (status != 0) {
            return status;
        }

        u16 sum = 0u;
        u16 inv_sum = 0u;
        for (u32 off = 0u; off < 0x1Cu; off += 2u) {
            u16 w = *P<u16>((u32)id + off);
            sum = (u16)(sum + w);
            inv_sum = (u16)(inv_sum + (u16)~w);
        }

        if (nm::view::OSPackIdView((u32)id).checksum() == sum && nm::view::OSPackIdView((u32)id).inverted_checksum() == inv_sum) {
            break;
        }
        matched += 1;
    }

    if (matched == 4) {
        return 0xA;
    }

    for (s32 i = 0; i < 4; ++i) {
        if (i != matched) {
            s32 err = native::gcf_cont_ram_write(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), (s32)kPages[i], id, 1);
            if (err != 0) {
                return err;
            }
        }
    }
    return 0;
}

// func_800EF7D4 (wrestler_state_199_on_cage_wall)
// Wrestler state 199 (dropping from the cage wall): plays the let-go animation,
// then falls with increasing speed until his body is down to ring height, lands
// with animation 0x3242 and ends the state when that finishes.
void gam_wrestler_state_199_on_cage_wall(P<void> step) {
    u32 self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    if (phase == 1) {
        s16 left = nm::view::WrestlerView(self).anim_frames_left();
        if (left == 1) {
            nm::view::WrestlerView(self).slide_x() = 0.0f;            u32 s5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(s5).dive_height_step() = -20.0f;
            u32 s6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(s6).slide_z() = 0.0f;            u32 s7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::ama_start_animation((s32)s7, 0x3241, 9);
            u32 s8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(s8).flags_80() = 1;
            native::eng_set_phase(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 2);
        }
        return;
    }

    if (phase == 0) {
        native::ama_start_animation((s32)self, 0x3240, 9);
        u32 s4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(s4).phase() + 1;
        nm::view::WrestlerView(s4).phase() = next_phase;
    } else if (phase == 2) {
        native::eng_push_out_of_walls((s32)self, 0x40800000, 0, 0xFFFFE);
        u32 s1 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::qcs_move_wrestler_by((s32)s1, (s32)(s1 + 0x288u));
        u32 s2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(s2).dive_height_step() = (f32)((f64)nm::view::WrestlerView(s2).dive_height_step() + nm::f64_minus_3());
        u32 s3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if ((f64)nm::view::WrestlerView(s3).body_y() <= nm::f64_100_4()) {
            nm::view::WrestlerView(s3).y() = 90.0f;
            u32 s_anim = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::ama_start_animation((s32)s_anim, 0x3242, 1);
            u32 s4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(s4).phase() + 1;
            nm::view::WrestlerView(s4).phase() = next_phase;
        }
    } else if (phase_below_2 == 0) {
        if (phase == 3) {
            native::eng_push_out_of_walls((s32)self, 0x40800000, 0, 0xFFFFE);
            native::maf_on_animation_ending((s32)step.a, 0x265);
        }
    }
}

// func_80115E54 (place_wrestler_at_match_start)
// Sets a wrestler's starting position and area for the match from his slot: an
// empty slot is parked at the origin; backstage areas (20+) use their own spot
// tables; otherwise the spot table for the match kind (run-in, handicap, tag,
// tornado tag, multi-man) is used. Tag partners in odd slots start on the apron.
void gam_place_wrestler_at_match_start(P<void> wrestler) {
    if (static_cast<s16>(nm::view::WrestlerView(wrestler).superstar()) == -1) {
        u16 area_bits = nm::view::WrestlerView(wrestler).area_bits();
        nm::view::WrestlerView(wrestler).x() = 0.0f;        nm::view::WrestlerView(wrestler).y() = 0.0f;        nm::view::WrestlerView(wrestler).z() = 0.0f;        nm::view::WrestlerView(wrestler).area_bits() = (u16)(area_bits | 4u);
        return;
    }

    s32 area = nm::match_area();
    if (area >= 0x14) {
        u32 mf = static_cast<u32>(nm::match_flags());
        s32 base_slot = (s32)((mf >> 12) & 2u);
        if ((mf & 0x20000u) != 0u) {
            base_slot = 6;
        }
        s32 area_off = (area - 0x14) * 0x24;
        s16 slot = nm::view::WrestlerView(wrestler).slot();
        s32 idx_off = ((base_slot + (s32)slot) * 4) + area_off;
        nm::view::WrestlerView(wrestler).x() = (f32)*P<s16>(nm::addr::backstage_start_spot_x + (u32)idx_off);
        s16 spot_z = *P<s16>(nm::addr::backstage_start_spot_z + (u32)idx_off);
        nm::view::WrestlerView(wrestler).y() = 0.0f;        nm::view::WrestlerView(wrestler).area_bits() = (u16)(nm::view::WrestlerView(wrestler).area_bits() | 4u);
        nm::view::WrestlerView(wrestler).z() = (f32)spot_z;
        return;
    }

    if ((static_cast<u32>(nm::match_flags()) & 0x1000u) != 0u) {
        s16 slot = nm::view::WrestlerView(wrestler).slot();
        nm::view::WrestlerView(wrestler).x() = (f32)*P<s16>(nm::addr::run_in_start_spot_x + (u32)(slot * 4));
        s16 spot_z = *P<s16>(nm::addr::run_in_start_spot_z + (u32)(slot * 4));
        nm::view::WrestlerView(wrestler).area_bits() = (u16)(nm::view::WrestlerView(wrestler).area_bits() | 1u);
        nm::view::WrestlerView(wrestler).z() = (f32)spot_z;
    }

    u32 mf2 = static_cast<u32>(nm::match_flags());
    if ((mf2 & 0x22000u) != 0u) {
        if (nm::view::WrestlerView(wrestler).slot() == 2 && (mf2 & 0x20000u) != 0u) {
            nm::view::WrestlerView(wrestler).x() = (f32)nm::handicap_slot_2_start_x();
            s16 spot_z = nm::handicap_slot_2_start_z();
            nm::view::WrestlerView(wrestler).area_bits() = (u16)(nm::view::WrestlerView(wrestler).area_bits() | 1u);
            nm::view::WrestlerView(wrestler).z() = (f32)spot_z;
        } else if ((nm::match_rules() & 0x40) != 0) {
            s16 slot = nm::view::WrestlerView(wrestler).slot();
            nm::view::WrestlerView(wrestler).x() = (f32)*P<s16>(nm::addr::tag_rule_40_start_spot_x + (u32)(slot * 4));
            s16 spot_z = *P<s16>(nm::addr::tag_rule_40_start_spot_z + (u32)(slot * 4));
            nm::view::WrestlerView(wrestler).area_bits() = (u16)(nm::view::WrestlerView(wrestler).area_bits() | 1u);
            nm::view::WrestlerView(wrestler).z() = (f32)spot_z;
        } else {
            s16 slot = nm::view::WrestlerView(wrestler).slot();
            nm::view::WrestlerView(wrestler).x() = (f32)*P<s16>(nm::addr::tag_start_spot_x + (u32)(slot * 4));
            u16 slot_u = static_cast<u16>(nm::view::WrestlerView(wrestler).slot());
            nm::view::WrestlerView(wrestler).z() = (f32)*P<s16>(nm::addr::tag_start_spot_z + (u32)(slot * 4));
            u16 bit = ((slot_u & 1u) != 0u) ? 2u : 1u;
            nm::view::WrestlerView(wrestler).area_bits() = (u16)(nm::view::WrestlerView(wrestler).area_bits() | bit);
        }
    }

    if ((static_cast<u32>(nm::match_flags()) & 0xC000u) != 0u) {
        s16 slot = nm::view::WrestlerView(wrestler).slot();
        nm::view::WrestlerView(wrestler).x() = (f32)*P<s16>(nm::addr::multi_man_start_spot_x + (u32)(slot * 4));
        s16 spot_z = *P<s16>(nm::addr::multi_man_start_spot_z + (u32)(slot * 4));
        nm::view::WrestlerView(wrestler).area_bits() = (u16)(nm::view::WrestlerView(wrestler).area_bits() | 1u);
        nm::view::WrestlerView(wrestler).z() = (f32)spot_z;
    }
}

// func_80129F04 (wrestler_state_160_running_grapple_attacker)
// Wrestler state 160 (attacker in a running grapple): phase 0 picks the front or
// back variant from the grab flags and move index (adjusting the move's reach),
// snaps to the body position and starts the animation; phase 1 handles object
// breaks and waits for the animation to end.
void gam_wrestler_state_160_running_grapple_attacker(P<void> step) {
    s32 self = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 target = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    native::ama_push_out_of_walls_with_partners(self, target, 0, 0);

    u32 self_2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self_2).phase();

    if (phase == 0) {
        s16 move_idx = nm::view::WrestlerView(self_2).move_index();
        s32 grab_bit = nm::view::WrestlerView(self_2).grab_flags() & 0x80;
        s32 use_other_side = (move_idx == 0x68) ? ((grab_bit != 0) ? 1 : 0) : ((grab_bit == 0) ? 1 : 0);
        s32 side_bits = (-use_other_side) & 3;

        u32 wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        u32 move_rec = static_cast<u32>(P<void>(nm::view::WrestlerView(wrestler).move_record()).a);
        if (nm::view::MoveRecordView(move_rec).reach() != 0) {
            if (nm::view::WrestlerView(wrestler).move_index() == 0x68) {
                if ((nm::view::WrestlerView(wrestler).grab_flags() & 0x80) != 0) {
                    nm::view::MoveRecordView(move_rec).reach() = 0x49;
                    wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                }
            } else {
                if ((nm::view::WrestlerView(wrestler).grab_flags() & 0x80) == 0) {
                    nm::view::MoveRecordView(move_rec).reach() = 0x1E;
                }
                wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            }
        } else {
        }

        native::wh_snap_position_to_body((s32)wrestler);
        s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), side_bits | 1);
        s32 self_3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::ama_start_animation(self_3, file, 2);
        u32 self_4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(self_4).phase() + 1;
        nm::view::WrestlerView(self_4).phase() = next_phase;
    } else if (phase == 1) {
        native::maf_break_backstage_object_at_impact((s32)self_2);
        native::maf_on_animation_ending((s32)step.a, 0x480);
    }
}

// func_80133308 (rules_set_for_match_type)
// Returns which rules set applies to the current match type, packed as
// (set id << 8) | number of rule rows. Combinations not listed return the values
// already in registers s1 and s0.
s32 gam_rules_set_for_match_type(void) {
    s32 rule_count = 0;
    s32 set_id = 0;
    s32 mt = nm::match_type();

    if ((mt & 0x80) != 0) {
        if ((mt & 1) != 0) {
            return static_cast<s32>((6 << 8) | 8);
        }
        if ((mt & 8) != 0) {
            return static_cast<s32>((8 << 8) | 9);
        }
        if ((mt & 4) != 0) {
            set_id = 7;
            rule_count = 8;
        }
        return static_cast<s32>((set_id << 8) | rule_count);
    }

    s32 bit9 = mt & 0x200;
    if (bit9 != 0 || native::ovl_menu_context() == 7) {
        return static_cast<s32>((0xD << 8) | 8);
    }

    s32 mt2 = nm::match_type();
    s32 bit0 = mt2 & 1;
    if ((mt2 & 0x40) != 0) {
        return static_cast<s32>((5 << 8) | 2);
    }
    if (bit0 != 0) {
        return static_cast<s32>(9);
    }
    if ((mt2 & 2) != 0) {
        return static_cast<s32>((1 << 8) | 9);
    }
    if ((mt2 & 8) != 0) {
        return static_cast<s32>((3 << 8) | 9);
    }
    if ((mt2 & 4) != 0) {
        return static_cast<s32>((2 << 8) | 8);
    }
    if ((mt2 & 0x10) != 0) {
        set_id = 4;
        rule_count = 2;
    }
    return static_cast<s32>((set_id << 8) | rule_count);
}

// func_801386E0 (run_page_dialog)
// Runs the editor's pop-up dialog, if one is up. A message dialog (kind 0x10) is
// dismissed with A or B (returns 2). A yes/no dialog (kind 0x20) moves the choice
// with left/right; A on the first choice confirms (3), B or A on the second
// cancels (4). Returns 1 while the dialog stays open, 0 if none is shown.
s32 gam_run_page_dialog(P<void> editor) {
    if (nm::page_dialog_up() == 0u) {
        return 0;
    }

    s32 kind_hi = (s32)nm::dialog_kind() & 0xF0;
    if (kind_hi == 0x10) {
        s32 ab_pressed = (s32)nm::view::EditorStateView(editor).pressed() & 0xC000;
        if (ab_pressed != 0) {
            native::menu_play_sound_panned(0x403, 0x80);
            native::glc2_show_page_dialog(-1, 0);
            if (!nm::state::zero_editor_pad_at(editor.a + 4u)) { native::mem_zero_bytes((s32)(editor.a + 4u), 0x14); }
            return 2;
        }
        return 1;
    }

    if (kind_hi != 0x20) {
        return 1;
    }

    if ((nm::view::EditorStateView(editor).pressed() & 0x200u) != 0u) {
        u8 ch = nm::page_dialog_choice();
        if (ch != 0u) {
            native::menu_play_sound_panned(0x401, 0x80);
            nm::page_dialog_choice() = 0u;
            native::gwm_menu_widget_command(0, 0x48, 0x24, 1, 0, 0);
            native::gwm_menu_widget_command(0, 0x49, 0x24, 0, 0, 0);
        }
    }

    if ((nm::view::EditorStateView(editor).pressed() & 0x100u) != 0u) {
        u8 ch = nm::page_dialog_choice();
        if (ch == 0u) {
            native::menu_play_sound_panned(0x401, 0x80);
            nm::page_dialog_choice() = 1u;
            native::gwm_menu_widget_command(0, 0x48, 0x24, 0, 0, 0);
            native::gwm_menu_widget_command(0, 0x49, 0x24, 1, 0, 0);
        }
    }

    u16 pressed = nm::view::EditorStateView(editor).pressed();
    bool cancelled = false;
    if ((pressed & 0x8000u) != 0u) {
        u8 ch = nm::page_dialog_choice();
        if (ch == 0u) {
            native::menu_play_sound_panned(0x402, 0x80);
            native::glc2_show_page_dialog(-1, 0);
            if (!nm::state::zero_editor_pad_at(editor.a + 4u)) { native::mem_zero_bytes((s32)(editor.a + 4u), 0x14); }
            return 3;
        }
        cancelled = true;
    } else {
        s32 b_bit = (s32)(pressed & 0x4000u);
        if (b_bit != 0) {
            cancelled = true;
        }
    }

    if (cancelled) {
        native::menu_play_sound_panned(0x403, 0x80);
        native::glc2_show_page_dialog(-1, 0);
        if (!nm::state::zero_editor_pad_at(editor.a + 4u)) { native::mem_zero_bytes((s32)(editor.a + 4u), 0x14); }
        nm::page_dialog_message() = 0;
        return 4;
    }
    return 1;
}

// func_800FABB4 (ai_pick_dive_at_lying_target_outside)
// AI: tries a dive from the ring at a target lying outside, using move list E for
// the slot. A usable move is tried on a 40% roll, then a random one from the rest:
// 0x108 turnbuckle dive, 0x109/0x10A dives over the ropes, 0x10C plan 0x25.
// Returns 1 if a plan was set.
s32 gam_ai_pick_dive_at_lying_target_outside(s32 slot) {
    s32 usable_moves[16]{};
    s32 rest_moves[16]{};

    s32 count = *P<s16>(nm::addr::ai_move_list_e_count + (u32)(slot * 0xC));
    if ((nm::view::WrestlerView(nm::ai_target_now()).area_bits() & 4u) == 0u || count == 0) {
        return 0;
    }

    s32 usable = native::ai_split_move_list_native(count, usable_moves, rest_moves, P<void>((slot * 0x10) + (s32)nm::addr::ai_move_list_e));
    s32 rest = count - usable;

    if (usable != 0 && native::core_chance_in_1000(0x190) != 0) {
        s32 rnd = native::math_random_0_to_999();
        s32 move = usable_moves[LIFT_REM(rnd, usable)];
        if (move == 0x108) {
            if (native::sls_ai_try_turnbuckle_dive_plan() != 0) {
                return 1;
            }
        } else if (move == 0x109) {
            if (native::ama_ai_try_dive_over_ropes(1) != 0) {
                return 1;
            }
        } else if (move == 0x10A) {
            if (native::ama_ai_try_dive_over_ropes(0) != 0) {
                return 1;
            }
        } else if (move == 0x10C) {
            native::ai_set_plan(0x25);
            return 1;
        }
    }

    if (rest > 0) {
        s32 rnd = native::math_random_0_to_999();
        s32 move = rest_moves[LIFT_REM(rnd, rest)];
        if (move == 0x108) {
            return (native::sls_ai_try_turnbuckle_dive_plan() != 0) ? 1 : 0;
        }
        if (move == 0x109) {
            return (native::ama_ai_try_dive_over_ropes(1) != 0) ? 1 : 0;
        }
        if (move == 0x10A) {
            return (native::ama_ai_try_dive_over_ropes(0) != 0) ? 1 : 0;
        }
        if (move == 0x10C) {
            native::ai_set_plan(0x25);
            return 1;
        }
    }
    return 0;
}

// func_800FADC8 (ai_pick_dive_at_rising_target_outside)
// AI: same as above for a target who is getting up outside (move list F, 50% roll,
// 0x107 for the turnbuckle dive).
s32 gam_ai_pick_dive_at_rising_target_outside(s32 slot) {
    s32 usable_moves[16]{};
    s32 rest_moves[16]{};

    s32 count = *P<s16>(nm::addr::ai_move_list_f_count + (u32)(slot * 0xC));
    if ((nm::view::WrestlerView(nm::ai_target_now()).area_bits() & 4u) == 0u || count == 0) {
        return 0;
    }

    s32 usable = native::ai_split_move_list_native(count, usable_moves, rest_moves, P<void>((slot * 0x10) + (s32)nm::addr::ai_move_list_f));
    s32 rest = count - usable;

    if (usable != 0 && native::core_chance_in_1000(0x1F4) != 0) {
        s32 rnd = native::math_random_0_to_999();
        s32 move = usable_moves[LIFT_REM(rnd, usable)];
        if (move == 0x107) {
            if (native::sls_ai_try_turnbuckle_dive_plan() != 0) {
                return 1;
            }
        } else if (move == 0x109) {
            if (native::ama_ai_try_dive_over_ropes(1) != 0) {
                return 1;
            }
        } else if (move == 0x10A) {
            if (native::ama_ai_try_dive_over_ropes(0) != 0) {
                return 1;
            }
        } else if (move == 0x10C) {
            native::ai_set_plan(0x25);
            return 1;
        }
    }

    if (rest > 0) {
        s32 rnd = native::math_random_0_to_999();
        s32 move = rest_moves[LIFT_REM(rnd, rest)];
        if (move == 0x107) {
            return (native::sls_ai_try_turnbuckle_dive_plan() != 0) ? 1 : 0;
        }
        if (move == 0x109) {
            return (native::ama_ai_try_dive_over_ropes(1) != 0) ? 1 : 0;
        }
        if (move == 0x10A) {
            return (native::ama_ai_try_dive_over_ropes(0) != 0) ? 1 : 0;
        }
        if (move == 0x10C) {
            native::ai_set_plan(0x25);
            return 1;
        }
    }
    return 0;
}

// func_80111918 (at_springboard_spot)
// Springboard check: is the wrestler in the 130..180 band from the centre on the
// axis of his rope side? With `snap` 0 it just returns that. With `snap` set, a
// wrestler at or beyond 180 is pulled back to exactly 180 and 1 is returned.
s32 gam_at_springboard_spot(P<void> wrestler, s32 snap) {

    s16 corner = nm::view::WrestlerView(wrestler).corner();
    f32 coord = 0.0f;
    s32 in_spot = 0;

    switch (corner) {
    case 0: {
        coord = nm::view::WrestlerView(wrestler).body_z();
        f64 c = (f64)coord;
        if (nm::f64_130_29() <= c && c < nm::f64_180_12()) {
            in_spot = 1;
        }
        break;
    }
    case 1: {
        coord = nm::view::WrestlerView(wrestler).body_x();
        f64 c = (f64)coord;
        if (nm::f64_130_30() <= c && c < nm::f64_180_13()) {
            in_spot = 1;
        }
        break;
    }
    case 2:
    case 3: {
        coord = (corner == 2) ? nm::view::WrestlerView(wrestler).body_z() : nm::view::WrestlerView(wrestler).body_x();
        f64 c = (f64)coord;
        if (c <= nm::f64_minus_130() && nm::f64_minus_180_5() < c) {
            in_spot = 1;
        }
        break;
    }
    default:
        break;
    }

    if (snap == 0) {
        return (in_spot != 0) ? 1 : 0;
    }

    f32 mag = native::misc_abs_float(coord);
    f64 limit = nm::f64_180_14();
    f64 mag_d = (f64)mag;
    if (limit <= mag_d) {
        nm::Vec3f vec{0.0f, 0.0f, 0.0f};
        switch (nm::view::WrestlerView(wrestler).corner()) {
        case 0:
            vec.z = (f32)(limit - mag_d);
            break;
        case 1:
            vec.x = (f32)(limit - mag_d);
            break;
        case 2:
            vec.z = (f32)(mag_d - limit);
            break;
        case 3:
            vec.x = (f32)(mag_d - limit);
            break;
        default:
            break;
        }
        native::qcs_move_wrestler_by_vec((s32)wrestler.a, vec);
        return 1;
    }
    return 0;
}

// func_8011E988 (update_story_scene_actor)
// Per-frame update of one actor in a story scene: loads the model for the cast
// wrestler and costume, hides the actor when he has none or is flagged off screen,
// otherwise places or walks him, keeps his animation stream in step with the wanted
// animation, and gives him his belt and any carried object or weapon model.
void gam_update_story_scene_actor(s32 actor) {
    u32 base = nm::ref<u32>(nm::addr::scene_actors);
    s32 superstar = native::scene_actor_mode_get(actor);
    s32 costume_flags = native::scene_cast_costume_get(actor);
    u32 rec = base + (u32)(actor * 0x318);

    if (superstar < 0) {
        nm::view::SceneActorView(rec).draw_flags() = 0x80;
    } else {
        nm::view::SceneActorView(rec).mode_value_268() = (s16)(superstar & 0xFFF);
        nm::view::SceneActorView(rec).mode_value_26e() = (s16)costume_flags;
        do {
            nm::actor_load_lock() = 0;
            native::lkd_step_actor_model_load(actor);
        } while (nm::view::SceneActorView(rec).load_countdown() != 0);

        if ((superstar & 0x8000) != 0) {
            nm::view::SceneActorView(rec).wanted_animation() = -5;
            nm::view::SceneActorView(rec).animation() = -5;
            nm::view::SceneActorView(rec).frame() = 0;
            nm::view::SceneActorView(rec).draw_flags() = 0x80;
        } else {
            native::gta_place_or_walk_scene_actor(actor);
            // QA-25: Story/Career promo taunts (scene anims 18, 19, 20, 21, 24 -> moveset slots 227..230, 235)
            // play ONCE instead of looping forever while dialogue waits for input. Once the taunt reaches its
            // final frame, transition cleanly to mic-talk / backstage talk (if dialogue is active) or stand idle.
            if (nm::view::SceneActorView(rec).draw_flags() != 0x80 &&
                nm::view::SceneActorView(rec).load_countdown() == 0) {
                const s16 cur_cast_val = static_cast<s16>(native::scene_cast_value_get(actor));
                const bool is_taunt_anim = (cur_cast_val == 227 || cur_cast_val == 228 ||
                                            cur_cast_val == 229 || cur_cast_val == 230 || cur_cast_val == 235);
                if (is_taunt_anim) {
                    const s16 cur_anim = nm::view::SceneActorView(rec).animation();
                    const s32 len = static_cast<s32>(static_cast<u16>(nm::view::SceneActorView(rec).length()));
                    const s32 frm = static_cast<s32>(static_cast<u16>(nm::view::SceneActorView(rec).frame()));
                    if (cur_anim == cur_cast_val && len > 1 && frm >= len - 1) {
                        const bool has_dialogue = (nm::text_box_state() != 0 || nm::scene_question_text() != 0);
                        const bool is_backstage = (nm::scene_stage() >= nm::consts::Area::kFirstBackstageArea);
                        const s32 next_anim_idx = has_dialogue ? (is_backstage ? 4 : 3) : 2;
                        const s16 next_val = *P<s16>(nm::addr::scene_animation_values + static_cast<u32>(next_anim_idx) * 4u);
                        native::scene_actor_anim_set(actor, next_anim_idx);
                        native::scene_cast_value_set(actor, next_val);
                    }
                }
            }
            native::wrs_start_actor_animation(actor);
            s16 wanted_anim = nm::view::SceneActorView(rec).wanted_animation();
            if (nm::view::SceneActorView(rec).animation() != wanted_anim) {
                u16 af = static_cast<u16>(nm::view::SceneActorView(rec).anim_file());
                nm::view::SceneActorView(rec).animation() = wanted_anim;
                nm::view::SceneActorView(rec).frame() = 0;
                nm::view::SceneActorView(rec).last_file() = af;
            }
            // Model ready: on first appearance copy part state, set the belt and start the
            // animation stream; later only restart the stream when asked.
            if (nm::view::SceneActorView(rec).loaded_superstar() >= 0 && nm::view::SceneActorView(rec).load_countdown() == 0) {
                if (nm::view::SceneActorView(rec).draw_flags() == 0x80) {
                    s32 actor_s16 = (s32)(s16)actor;
                    native::hfs_copy_slot_part_state(actor_s16, static_cast<s32>(native::scene_part_state_addr(actor)));
                    s32 belt_arg = (s32)((nm::view::SceneActorView(rec).item_flags() >> 8) & 0x1Fu) - 1;
                    native::ssd_set_belt_model(actor_s16, actor_s16, belt_arg);
                    u32 anim_file = (u32)static_cast<s32>(native::ssd_actor_animation_file((s32)rec, (s32)nm::view::SceneActorView(rec).animation()));
                    nm::view::SceneActorView(rec).anim_file() = (u16)anim_file;
                    s32 len = native::movex_anim_frames((s32)(s16)anim_file);
                    s16 af2 = nm::view::SceneActorView(rec).anim_file();
                    nm::view::SceneActorView(rec).frame() = 0;
                    s16 sf = nm::view::SceneActorView(rec).frame();
                    nm::view::SceneActorView(rec).length() = (s16)len;
                    nm::view::SceneActorView(rec).start_frame() = 0;
                    native::chs_start_animation_stream(actor_s16, (s32)af2, (s32)sf);
                    nm::view::SceneActorView(rec).light_request() = 1;
                    native::scene_stream_restart_set(actor, 0);
                } else if (native::scene_stream_restart_get(actor) != 0) {
                    s16 af3 = nm::view::SceneActorView(rec).anim_file();
                    nm::view::SceneActorView(rec).frame() = 0;
                    s16 f2 = nm::view::SceneActorView(rec).frame();
                    nm::view::SceneActorView(rec).start_frame() = 0;
                    native::chs_start_animation_stream((s32)(s16)actor, (s32)af3, (s32)f2);
                    native::scene_stream_restart_set(actor, 0);
                }
                nm::view::SceneActorView(rec).draw_flags() = 4;
            }
        }
    }

    if (nm::view::SceneActorView(rec).draw_flags() != 0x80 && actor >= 0 && actor < 7) {
        u16 item_flags = nm::view::SceneActorView(rec).item_flags();
        s32 kind = ((item_flags & 0xF8u) == 0xF8u)
            ? (s32)*P<s8>(nm::addr::scene_weapon_object_kinds + (u32)(s32)nm::view::SceneActorView(rec).weapon())
            : (s32)((item_flags >> 3) & 0x1Fu) - 1;
        s32 actor_s16 = (s32)(s16)actor;
        native::gwm_set_match_object_model(actor_s16, actor_s16, kind, 0);
    }
}

// func_80104CDC (ai_plan_49_50_taunt)
// AI plans 49 and 50 (taunts). Step 0: plan 49 is dropped when a special is
// already available or for personality 2; plan 50 needs meter flag 2; a stick
// direction for the taunt is chosen. Step 1: the plan ends after 60 frames (plan
// 50), when the target's state changes, or when the AI wrestler stops taunting.
void gam_ai_plan_49_50_taunt(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();

    if (plan_step == 0) {
        s32 plan = nm::view::AiRecordView(ai).plan();
        nm::view::AiRecordView(ai).step_counter() = 0;
        if (plan == 0x31) {
            u32 self = nm::ref<u32>(nm::addr::ai_wrestler_now);
            u8 mf = nm::view::WrestlerView(self).meter_flags();
            if ((mf & 6u) != 0u || nm::ai_personality_2() == 2) {
                native::ai_set_plan(0);
                return;
            }
        }

        u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 plan2 = nm::view::AiRecordView(ai2).plan();
        if (plan2 == 0x32) {
            u32 self = nm::ref<u32>(nm::addr::ai_wrestler_now);
            if ((nm::view::WrestlerView(self).meter_flags() & 2u) != 0u) {
                nm::view::AiRecordView(ai2).special_byte_13() = 0x50;
            } else {
                native::ai_set_plan(0);
                return;
            }
        } else {
            native::rom_ai_pick_taunt_stick_direction();
        }

        u32 ai5 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 next_step = nm::view::AiRecordView(ai5).plan_step() + 1;
        nm::view::AiRecordView(ai5).plan_step() = next_step;
        return;
    }

    if (plan_step == 1) {
        if (nm::view::AiRecordView(ai).plan() == 0x32) {
            s32 next_cnt = nm::view::AiRecordView(ai).step_counter() + 1;
            nm::view::AiRecordView(ai).step_counter() = next_cnt;
            s32 below_61 = (next_cnt < 0x3D) ? 1 : 0;
            if (below_61 == 0) {
                native::ai_set_plan(0);
            }
        }
        u32 ai3 = nm::ref<u32>(nm::addr::ai_record_now);
        s16 tgt_state_at_plan = nm::view::AiRecordView(ai3).target_state_at_plan();
        s32 tgt_state = nm::view::WrestlerView(nm::ai_target_now()).state();
        if ((s32)tgt_state_at_plan != tgt_state) {
            native::ai_set_plan(0);
        }
        u32 ai4 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(ai4).own_situation();
        if (own_sit != 0x2B) {
            native::ai_set_plan(0);
        }
    } else {
    }
}

// func_800EDACC (special_move_available)
// Returns 1 if the attacker may use the given special move on `man`: each move
// needs its bit in the attacker's special-move bits plus its own conditions
// (special meter flag, the man standing or down, grab position, shared area).
s32 gam_special_move_available(P<void> attacker, P<void> man, s32 move) {
    switch (move) {
    case 0x5E:
    case 0x5F:
        if ((nm::view::MatchInfoView(nm::view::WrestlerView(attacker.a).match_info()).special_move_bits() & 4u) != 0u &&
            (nm::view::WrestlerView(attacker).meter_flags() & 4u) != 0u &&
            (nm::view::WrestlerView(man).flags_80() & 0x20u) != 0u &&
            (nm::view::WrestlerView(man).run_flags() & 0x220u) != 0u) {
            return ((nm::view::WrestlerView(attacker).area_bits() & nm::view::WrestlerView(man).area_bits() & 5u) != 0u) ? 1 : 0;
        }
        return 0;
    case 0x93: {
        s32 gf = nm::view::WrestlerView(attacker).grab_flags();
        if ((gf & 0x200) != 0 &&
            (nm::view::MatchInfoView(nm::view::WrestlerView(attacker.a).match_info()).special_move_bits() & 0x80u) != 0u &&
            (gf & 5) == 5) {
            return 1;
        }
        return 0;
    }
    case 0x97: {
        s32 gf = nm::view::WrestlerView(attacker).grab_flags();
        if ((gf & 0x400) != 0 &&
            (nm::view::MatchInfoView(nm::view::WrestlerView(attacker.a).match_info()).special_move_bits() & 0x100u) != 0u &&
            (gf & 5) == 5) {
            return 1;
        }
        return 0;
    }
    case 0x101:
        if ((nm::view::MatchInfoView(nm::view::WrestlerView(attacker.a).match_info()).special_move_bits() & 0x200u) != 0u &&
            (nm::view::WrestlerView(attacker).meter_flags() & 4u) != 0u &&
            (nm::view::WrestlerView(man).flags_80() & 8u) == 0u) {
            return 1;
        }
        return 0;
    case 0x106:
        if ((nm::view::MatchInfoView(nm::view::WrestlerView(attacker.a).match_info()).special_move_bits() & 0x400u) != 0u &&
            (nm::view::WrestlerView(attacker).meter_flags() & 4u) != 0u &&
            (nm::view::WrestlerView(man).flags_80() & 8u) != 0u) {
            return 1;
        }
        return 0;
    case 0x113:
        if ((nm::view::MatchInfoView(nm::view::WrestlerView(attacker.a).match_info()).special_move_bits() & 0x800u) != 0u &&
            (nm::view::WrestlerView(attacker).meter_flags() & 4u) != 0u &&
            (nm::view::WrestlerView(man).flags_80() & 8u) == 0u) {
            return 1;
        }
        return 0;
    default:
        return 0;
    }
}

// func_800F9A70 (ai_pick_dive_at_lying_target)
// AI: tries an attack on a target lying inside the ring using move list C for the
// slot: 0x105 turnbuckle dive, 0x10D/0x10E/0x112 ground attacks. A usable move is
// tried on a 50% roll, then a random one from the rest. Returns 1 if a plan was set.
s32 gam_ai_pick_dive_at_lying_target(s32 slot) {
    s32 usable_moves[16]{};
    s32 rest_moves[16]{};

    s32 count = *P<s16>(nm::addr::ai_move_list_c_count + (u32)(slot * 0xC));
    if ((nm::view::WrestlerView(nm::ai_target_now()).area_bits() & 4u) != 0u || count == 0) {
        return 0;
    }

    s32 usable = native::ai_split_move_list_native(count, usable_moves, rest_moves, P<void>((slot * 0x10) + (s32)nm::addr::ai_move_list_c));
    s32 rest = count - usable;

    if (usable != 0 && native::core_chance_in_1000(0x1F4) != 0) {
        s32 rnd = native::math_random_0_to_999();
        s32 move = usable_moves[LIFT_REM(rnd, usable)];
        if (move == 0x105) {
            if (native::sls_ai_try_turnbuckle_dive_plan() != 0) {
                return 1;
            }
        } else if (move == 0x10D) {
            if (native::sls_ai_try_attack_on_down_target(1) != 0) {
                return 1;
            }
        } else if (move == 0x10E) {
            if (native::sls_ai_try_attack_on_down_target(0) != 0) {
                return 1;
            }
        } else if (move == 0x112) {
            if (native::sls_ai_try_attack_on_down_target(2) != 0) {
                return 1;
            }
        }
    }

    if (rest > 0) {
        s32 rnd = native::math_random_0_to_999();
        s32 move = rest_moves[LIFT_REM(rnd, rest)];
        if (move == 0x105) {
            return (native::sls_ai_try_turnbuckle_dive_plan() != 0) ? 1 : 0;
        }
        if (move == 0x10D) {
            return (native::sls_ai_try_attack_on_down_target(1) != 0) ? 1 : 0;
        }
        if (move == 0x10E) {
            return (native::sls_ai_try_attack_on_down_target(0) != 0) ? 1 : 0;
        }
        if (move == 0x112) {
            return (native::sls_ai_try_attack_on_down_target(2) != 0) ? 1 : 0;
        }
    }
    return 0;
}

// func_8012265C (mark_dive_from_behind)
// Marks the man as being dived on from a direction he can meet: computes the dive
// line (the diver's facing, reversed for backwards dives and cage-wall dives unless
// `skip_back_moves`), and if the man is facing within a quarter turn of the
// direction midway between that line and the line to the diver, sets his "can
// react" flags. The flag is cleared first on every call.
void gam_mark_dive_from_behind(P<void> diver, P<void> man, s32 skip_back_moves) {
    u16 f8a = (u16)(nm::view::WrestlerView(man).flags_8a() & 0xFFFDu);
    nm::view::WrestlerView(man).flags_8a() = f8a;

    bool flip_dive_line = false;
    if (skip_back_moves == 0) {
        s16 move_idx = nm::view::WrestlerView(diver).move_index();
        if (move_idx == 0xDB) {
            flip_dive_line = true;
        } else if (move_idx == 0x3D) {
            flip_dive_line = true;
        } else if (move_idx == 0xCF) {
            u32 move_rec = static_cast<u32>(P<void>(nm::view::WrestlerView(diver).move_record()).a);
            s32 bit20 = nm::view::MoveRecordView(move_rec).flags() & 0x100000;
            if (bit20 != 0) {
                flip_dive_line = true;
            }
        } else if (move_idx >= 0x10D && move_idx < 0x110) {
            flip_dive_line = true;
        } else if (move_idx == 0x116) {
            flip_dive_line = true;
        }

        if (!flip_dive_line) {
            s32 area_bit10 = (s32)(nm::view::WrestlerView(diver).area_bits() & 0x400u);
            if (area_bit10 != 0) {
                flip_dive_line = true;
            }
        }
    }

    s32 dive_line = flip_dive_line
        ? native::math_add_angles(nm::view::WrestlerView(diver).facing(), 0x800)
        : nm::view::WrestlerView(diver).facing();

    s32 ang = native::math_angle_to((s32)(diver.a + 0x120u), (s32)(man.a + 0x120u));
    u32 diff = (u32)native::math_angle_difference(ang, dive_line);
    s32 mid = native::math_add_angles(dive_line, (s32)((diff >> 31) + diff) >> 1);
    s32 facing = nm::view::WrestlerView(man).facing();
    s32 mag = native::math_iabs(native::math_angle_difference(facing, mid));
    s32 below_1024 = (mag < 0x400) ? 1 : 0;
    if (below_1024 != 0) {
        nm::view::WrestlerView(man).flags_8a() = (u16)(nm::view::WrestlerView(man).flags_8a() | 2u);
        nm::view::WrestlerView(man).reversal_flags() = nm::view::WrestlerView(man).reversal_flags() | 0x10000;
        nm::view::WrestlerView(man).hit_flags() = nm::view::WrestlerView(man).hit_flags() | 0x02000000;
    }
}

// func_8014175C (profile_page_run)
// Input for the profile (name/details) page. On the list rows up/down step the
// value by one and C-up/C-down by eight, clamped to the field's range; the choice
// list row scrolls so the value stays in its 8-line window. The text-entry row
// (label 0x510A) forwards C-button presses instead. Returns 0x20 when something
// changed, otherwise -1.
s32 gam_profile_page_run(s32 buttons) {
    s16 cursor = nm::profile_page_cursor();
    u32 rows = static_cast<u32>(nm::profile_page_rows());
    u32 row = rows + (u32)((s32)cursor * 0x88);
    s32 result = -1;

    if (cursor >= 9) {
        u16 rep = nm::pad_repeat();
        if ((rep & 0x800u) != 0u) {
            nm::view::MenuRowView(rows + (8u * 0x88u)).list_top() = 7;
            return -1;
        }
        if ((rep & 0x400u) != 0u) {
            nm::view::MenuRowView(rows + (8u * 0x88u)).list_top() = 0;
            return -1;
        }
        return -1;
    }

    s16 old_top = nm::view::MenuRowView(row).list_top();
    s32 cur4 = (s32)cursor * 4;
    s16 max_val = (s16)(*P<s16>(nm::addr::profile_field_value_end + (u32)cur4) - 1);
    s16 min_val = *P<s16>(nm::addr::profile_field_value_min + (u32)cur4);
    u16 rep = nm::pad_repeat();

    if ((rep & 0x800u) != 0u) {
        nm::view::MenuRowView(row).list_top() = (s16)(old_top - 1);
    } else if ((rep & 0x400u) != 0u) {
        nm::view::MenuRowView(row).list_top() = (s16)(old_top + 1);
    } else if (nm::view::MenuRowView(row).label() == 0x510Au) {
        u16 pressed = nm::pad_pressed();
        if ((pressed & 0xFu) != 0u) {
            native::tfs_step_choice_list((s32)pressed, (s32)old_top, buttons);
            nm::menu_sound() = 0x405;
            result = 0x20;
        }
    } else if ((rep & 8u) != 0u) {
        nm::view::MenuRowView(row).list_top() = (s16)(old_top - 8);
    } else if ((rep & 4u) != 0u) {
        nm::view::MenuRowView(row).list_top() = (s16)(old_top + 8);
    }

    s16 new_top = nm::view::MenuRowView(row).list_top();
    if (old_top != new_top) {
        if (new_top < min_val) {
            nm::view::MenuRowView(row).list_top() = min_val;
        }
        if (max_val < nm::view::MenuRowView(row).list_top()) {
            nm::view::MenuRowView(row).list_top() = max_val;
        }
        if (nm::view::MenuScreenView(nm::addr::profile_page_screen).cursor() >= 4) {
            s16 clamped = nm::view::MenuRowView(row).list_top();
            s32 diff = (s32)clamped - (s32)nm::view::MenuRowView(row).choice();
            if (diff < 0) {
                nm::view::MenuRowView(row).choice() = (s8)clamped;
            } else if (diff >= 7) {
                nm::view::MenuRowView(row).choice() = (s8)(clamped - 7);
            }
            u8 ch = static_cast<u8>(nm::view::MenuRowView(row).choice());
            nm::view::MenuRowView(row).value() = ch;
            nm::view::MenuRowView(row).stored_choice() = ch;
        }

        if (nm::view::MenuRowView(row).label() != 0x510Au || static_cast<u16>(nm::view::MenuRowView(row).list_top()) < 8u) {
            result = 0x20;
        } else {
            nm::view::MenuRowView(row).list_top() = -1;
        }

        if (old_top != nm::view::MenuRowView(row).list_top()) {
            nm::menu_sound() = 0x404;
        }
    }
    return result;
}

// func_80143EA0 (moves_page_run)
// Input for the moves page. Rows 6, 7 and 8 are scrolling lists (8, 6 and 9 lines);
// row 7 also applies a pending move assignment and handles the shortcut buttons,
// and a set top bit in the move word turns the next press into "back". Other rows
// wait for their slide to finish. Returns -1 (or the current screen while sliding).
s32 gam_moves_page_run(void) {
    s16 cursor = nm::moves_page_cursor();
    s32 scroll_kind = 0;
    u32 row = static_cast<u32>(nm::move_page_rows()) + (u32)((s32)cursor * 0x88);

    if (cursor == 6) {
        scroll_kind = 8;
        if (nm::view::MenuRowView(row).slide_offset() == 0 &&
            (nm::view::MenuRowView(row).list_count() == 1 || (nm::moves_page_move() & 0x8000u) != 0u)) {
            u16 next_pressed = (nm::view::MenuRowView(row).kind_data() == 1u || (nm::moves_page_move() & 0x8000u) != 0u)
                ? (u16)((nm::pad_pressed() & 0x6FFFu) | 0x4000u)
                : (u16)((nm::pad_pressed() & 0x6FFFu) | 0x8000u);
            nm::pad_pressed() = next_pressed;
            return -1;
        }
    } else if (cursor == 7) {
        if (nm::view::MenuRowView(row).slide_offset() == 0) {
            if ((nm::moves_page_move() & 0x8000u) != 0u) {
                nm::pad_pressed() = (u16)((nm::pad_pressed() & 0x6FFFu) | 0x4000u);
            } else {
                s32 slot_idx = *P<u8>(nm::ref<u32>(nm::addr::group_slots) + (u32)((s32)nm::view::MenuRowView(row).list_top() + (s32)nm::view::MenuRowView(row).choice()));
                u16 move_id = (u16)(*P<u16>(nm::ref<u32>(nm::addr::edited_moveset) + (u32)(slot_idx * 2)) & 0xFFFu);
                native::wrs_slot_choice_move_record(slot_idx, (s32)move_id);

                u32 rows_base = static_cast<u32>(nm::move_page_rows());
                s16 pending_slot = nm::view::MovePageHeaderView(rows_base).pending_slot();
                scroll_kind = 6;
                if (pending_slot >= 0) {
                    scroll_kind = 0;
                    native::caa_set_slot_move((s32)pending_slot, (s32)nm::view::MovePageHeaderView(rows_base).pending_move());
                    native::wrs_count_ko_blood_moves();
                    *P<s16>(static_cast<u32>(nm::move_page_rows()) + 0x4B8u) = -1;
                } else if (nm::moves_page_move() == 0u &&
                           native::menu_cursor_pick_not_edit_buffer() == 0) {
                    s32 action_mask = 0;
                    u16 pressed = nm::pad_pressed();
                    u16 w7c = nm::view::MenuRowView(row).word_7c();
                    if ((pressed & 1u) != 0u && (w7c & 0x80u) != 0u) {
                        action_mask = 0x8000;
                    } else if ((pressed & 0x20u) != 0u && (w7c & 0x20u) != 0u) {
                        action_mask = 0x2000;
                    } else if ((pressed & 0x10u) != 0u) {
                        action_mask = ((s32)w7c << 8) & 0x4000;
                    }
                    if (action_mask != 0) {
                        if (native::util_always_zero_800E8754() != 0) {
                            nm::menu_sound() = 0x405;
                        }
                        scroll_kind = 0;
                    }
                }
            }
        }
    } else if (cursor == 8) {
        if ((nm::moves_page_move() & 0x8000u) != 0u) {
            nm::pad_pressed() = (u16)((nm::pad_pressed() & 0x6FFFu) | 0x4000u);
        } else {
            scroll_kind = 9;
        }
    } else {
        if (nm::view::MenuRowView(row).slide_offset() != 0) {
            return nm::menu_screen();
        }
        u16 moving = nm::view::MenuScreenView(nm::addr::moves_page_screen_record).moving();
        if ((moving & 0x8000u) != 0u) {
            nm::view::MenuScreenView(nm::addr::moves_page_screen_record).moving() = (u16)(moving & 0x7FFFu);
        }
        native::mn_set_row_layer((s32)row, 0);
    }

    if (scroll_kind != 0 && native::agm_scroll_list_row_input((s32)row, scroll_kind) != 0) {
        nm::menu_sound() = 0x404;
    }
    return -1;
}

// func_800F6798 (ai_try_dive_from_apron)
// AI: tries a dive from the apron at a target outside on the same side. Depending
// on how far along the side the target is, it uses the running dive (plan 0x58,
// move bit 0x10000, more than 300 away) or the standing dive (plan 0x57, move bit
// 0x8000, within 150 and the target close to the ring), and for a downed target
// only when he will stay down long enough. Returns 1 if a plan was set.
s32 gam_ai_try_dive_from_apron(void) {
    if (((nm::view::WrestlerView(nm::ai_wrestler_now()).control_flags() & 0x10u) != 0u &&
         (nm::match_scene_bits() & 1u) != 0u &&
         nm::taking_part_count() < 4) ||
        nm::f64_530_2() < (f64)nm::ai_target_z()) {
        return 0;
    }

    u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
    s16 own_q = nm::view::AiRecordView(ai2).own_vector_quadrant();
    if (own_q != nm::view::AiRecordView(ai2).target_vector_quadrant()) {
        return 0;
    }

    f32 own_coord = ((own_q & 1) != 0) ? nm::ai_own_y() : nm::ai_own_x();
    f32 tgt_coord = ((own_q & 1) != 0) ? nm::ai_target_y() : nm::ai_target_x();
    f32 mag = native::misc_abs_float(static_cast<f32>(own_coord - tgt_coord));

    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 tgt_sit = nm::view::AiRecordView(ai).target_situation();
    f64 mag_d = (f64)mag;

    if (tgt_sit >= 0xF && (tgt_sit < 0x11 || tgt_sit == 0x13)) {
        bool try_fallback = false;
        if (nm::f64_300_2() < mag_d) {
            if ((mag_d * nm::f64_0p1_6()) < (f64)nm::view::AiRecordView(ai).target_down_time() &&
                (nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).move_bits() & 0x10000) != 0) {
                native::ai_set_plan(0x58);
                return 1;
            }
            try_fallback = true;
        } else if (mag_d < nm::f64_150_2() &&
                   (nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).move_bits() & 0x8000) != 0) {
            f64 lim = nm::f64_215();
            if ((f64)native::misc_abs_float(nm::ai_target_x()) < lim ||
                (f64)native::misc_abs_float(nm::ai_target_y()) < lim) {
                native::ai_set_plan(0x57);
                return 1;
            }
            try_fallback = true;
        } else {
            try_fallback = true;
        }

        if (try_fallback) {
            if (!((mag_d * nm::f64_0p2_2()) < (f64)nm::view::AiRecordView(nm::ai_record_now()).target_down_time())) {
                return 0;
            }
        }
    } else {
        if (nm::f64_300_3() < mag_d) {
            if ((nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).move_bits() & 0x10000) != 0) {
                native::ai_set_plan(0x58);
                return 1;
            }
        } else if (mag_d < nm::f64_150_3()) {
            if ((nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).move_bits() & 0x8000) == 0) {
                return 0;
            }
            f64 lim = nm::f64_215_2();
            if ((f64)native::misc_abs_float(nm::ai_target_x()) < lim ||
                (f64)native::misc_abs_float(nm::ai_target_y()) < lim) {
                native::ai_set_plan(0x57);
                return 1;
            }
        }
    }

    if ((nm::view::MatchInfoView(nm::view::WrestlerView(nm::ai_wrestler_now()).match_info()).move_bits() & 0x8000) != 0) {
        f64 lim = nm::f64_215_3();
        if ((f64)native::misc_abs_float(nm::ai_target_x()) < lim ||
            (f64)native::misc_abs_float(nm::ai_target_y()) < lim) {
            native::ai_set_plan(0x57);
            return 1;
        }
    }
    return 0;
}

// func_800F87A8 (ai_choose_at_down_target_far)
// AI: with a successful skill roll, considers a long-range attack on a target who
// is down or rising. The roll is 50% when the relevant attack tendency is "move
// list", else 5%. A lying target gets a turnbuckle special or a dive from move list
// C; a rising one a turnbuckle special or a rising-target attack. Returns 1 if a
// plan was set.
s32 gam_ai_choose_at_down_target_far(void) {
    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) == 0) {
        return 0;
    }

    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 chance = 0;
    if (nm::view::AiRecordView(ai).target_stamina_estimate() >= 0x64) {
        s32 sit = nm::view::AiRecordView(ai).target_situation();
        s32 kind_val = 0;
        if (sit == 0xF) {
            kind_val = nm::ai_remembered_attack_kind();
        } else if (sit == 0x10 || sit == 0x13) {
            kind_val = nm::ai_kind_chance_standing_strong();
        } else {
            return 0;
        }
        chance = (kind_val == 2) ? 0x1F4 : 0x32;
    }

    if (nm::view::AiRecordView(nm::ai_record_now()).target_stamina_estimate() < 0x64) {
        s32 sit = nm::view::AiRecordView(nm::ai_record_now()).target_situation();
        s32 kind_val = 0;
        if (sit == 0xF) {
            kind_val = nm::ai_kind_chance_lying();
        } else if (sit == 0x10 || sit == 0x13) {
            kind_val = nm::ai_kind_chance_standing();
        } else {
            return 0;
        }
        chance = (kind_val == 2) ? 0x1F4 : 0x32;
    }

    if (native::core_chance_in_1000(chance) == 0) {
        return 0;
    }

    s32 sit = nm::view::AiRecordView(nm::ai_record_now()).target_situation();
    if (sit == 0xF) {
        u32 self = nm::ref<u32>(nm::addr::ai_wrestler_now);
        if ((nm::view::WrestlerView(self).meter_flags() & 4u) != 0u &&
            (nm::view::MatchInfoView(nm::view::WrestlerView(self).match_info()).special_move_bits() & 0x400u) != 0u &&
            native::sls_ai_try_turnbuckle_dive_plan() != 0) {
            return 1;
        }
        return (native::gam_ai_pick_dive_at_lying_target((s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) != 0) ? 1 : 0;
    }
    if (sit == 0x10 || sit == 0x13) {
        u32 self = nm::ref<u32>(nm::addr::ai_wrestler_now);
        if ((nm::view::WrestlerView(self).meter_flags() & 4u) != 0u &&
            (nm::view::MatchInfoView(nm::view::WrestlerView(self).match_info()).special_move_bits() & 0x200u) != 0u &&
            native::sls_ai_try_turnbuckle_dive_plan() != 0) {
            return 1;
        }
        return (native::gcf_ai_pick_attack_at_rising_target((s32)nm::view::WrestlerView(nm::ai_wrestler_now()).slot()) != 0) ? 1 : 0;
    }
    return 0;
}

// func_80124974 (wrestler_state_204_strike_from_cage_wall)
// Wrestler state 204 (striking from the cage wall): picks one of three strike
// animations from the direction of travel relative to the wall, applies the hit to
// a target found during phase 1, and returns to standing when the animation ends.
void gam_wrestler_state_204_strike_from_cage_wall(P<void> step) {
    u32 self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    if (phase == 0) {
        s32 zone4 = nm::view::WrestlerView(self).zone_index() * 4;
        s32 travel = nm::view::WrestlerView(self).travel_angle();
        s32 side_ang = *P<s32>(nm::addr::side_angles + (u32)zone4);
        s32 diff = native::math_angle_difference(side_ang, travel);
        s32 mag = native::math_iabs(diff);
        s32 file = (mag < 0x71D) ? ((((~diff) >> 31) & 0x3236) | 0x3234) : 0x3235;
        native::wrs_set_current_move(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), file - 0x31F3);
        s32 s2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        native::ama_start_animation(s2, file, 0xE);
        u32 s3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(s3).phase() + 1;
        nm::view::WrestlerView(s3).phase() = next_phase;
        return;
    }

    if (phase == 1 || phase == 2) {
        if (phase == 1) {
            s32 slot = nm::view::StepContextView(step).slot();
            s32 s4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 mask = ~*P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot * 4));
            nm::scene_word() = nm::scene_word() & mask;
            s32 target = native::gla_find_strike_target(s4, 0, 0x1E);
            if (target != -1) {
                u32 s5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 next_phase = nm::view::WrestlerView(s5).phase() + 1;
                nm::view::WrestlerView(s5).phase() = next_phase;
                s32 s6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                native::glb_apply_strike_to_target(s6, target, 0x01000000);
            }
        } else {
        }

        u32 s7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s16 left = nm::view::WrestlerView(s7).anim_frames_left();
        if (left == 1) {
            native::ama_start_animation((s32)s7, 0x3204, 0xE);
            native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 1);
        }
        return;
    }

}

// func_8011E5D8 (walk_scene_actor_to_target)
// Walks a scene actor towards his walk target at a speed set by his animation
// (4, or 12 when running): turns towards it, steps forward, and once there turns to
// the target facing and marks the walk as finished. Does nothing for non-walking
// animations.
void gam_walk_scene_actor_to_target(s32 actor) {

    u32 rec = nm::ref<u32>(nm::addr::scene_actors) + (u32)(actor * 0x318);
    s16 anim = native::scene_actor_anim_get(actor);
    const auto tgt = native::scene_target_get(actor);

    s32 speed = 4;
    if (anim == 0x16) {
        speed = 0xC;
    } else if (anim != 0xA && anim != 0x22 && anim != 0x28) {
        return;
    }

    s32 dx = LIFT_TRUNC_W_S(tgt.x - nm::view::SceneActorView(rec).x());
    s32 dz = LIFT_TRUNC_W_S(tgt.z - nm::view::SceneActorView(rec).z());
    s32 dy = LIFT_TRUNC_W_S(tgt.y - nm::view::SceneActorView(rec).y());

    s32 step_dist = 0;
    s32 arrived = 0;
    s32 move_angle = 0;
    s32 atan_dir = native::glc_integer_atan2(dx, dz);
    if (atan_dir >= 0) {
        nm::view::SceneActorView(rec).facing() = native::math_turn_angle_toward_by(nm::view::SceneActorView(rec).facing(), atan_dir, 0x40);
        f32 root = native::math_sqrtf((f32)((dx * dx) + (dz * dz)));
        step_dist = LIFT_TRUNC_W_S(root);
        arrived = (step_dist < speed) ? 1 : 0;
        if (speed < step_dist) {
            step_dist = speed;
        }
        u32 sum_ang = (u32)(atan_dir + nm::view::SceneActorView(rec).facing());
        move_angle = (s32)(sum_ang + (sum_ang >> 31)) >> 1;
    } else {
        arrived = 1;
        move_angle = nm::view::SceneActorView(rec).facing();
    }

    f32 yaw_deg = (f32)((f64)move_angle * nm::f64_0p087890625_5());
    f32 mat[4][4];
    native::math_gu_position_f_native(mat, 0.0f, yaw_deg, 0.0f, 1.0f, (f32)nm::view::SceneActorView(rec).x(), (f32)nm::view::SceneActorView(rec).y(), (f32)nm::view::SceneActorView(rec).z());
    f32 out_x = 0.0f, out_y = 0.0f, out_z = 0.0f;
    native::math_mtx_transform_point_native(mat, 0.0f, (f32)dy, (f32)step_dist, out_x, out_y, out_z);
    nm::view::SceneActorView(rec).x() = out_x;
    nm::view::SceneActorView(rec).y() = out_y;
    nm::view::SceneActorView(rec).z() = out_z;

    if (arrived != 0) {
        s32 next_facing = native::math_turn_angle_toward_by(nm::view::SceneActorView(rec).facing(), tgt.facing, 0x80);
        nm::view::SceneActorView(rec).facing() = next_facing;
        if (next_facing == tgt.facing) {
            native::scene_walk_path_set(actor, 2);
        }
    }
}

// func_80132700 (ray_to_ropes)
// Finds where a line from `point` in direction `angle` meets the ropes (the square
// at +-230). The four exact axis directions are handled directly; otherwise the Z
// edge is tried first and the X edge used if the hit falls outside. Writes the hit
// point (at height 90) to `out` if given and returns its 90-degree sector.
s32 gam_ray_to_ropes(P<void> point, s32 angle, P<void> out) {
    nm::Vec3f vec{0.0f, 90.0f, 0.0f};

    if (angle == 0) {
        vec.x = nm::view::Vec3fView(point.a).x();
        vec.z = 230.0f;
    } else if (angle == -0x800) {
        vec.x = nm::view::Vec3fView(point.a).x();
        vec.z = -230.0f;
    } else if (angle == -0x400) {
        vec.x = -230.0f;
        vec.z = nm::view::Vec3fView(point.a).z();
    } else if (angle == 0x400) {
        vec.x = 230.0f;
        vec.z = nm::view::Vec3fView(point.a).z();
    } else if (angle == 0x800) {
        vec.x = nm::view::Vec3fView(point.a).x();
        vec.z = -230.0f;
    } else {
        s32 in_front = ((u32)(angle + 0x3FF) < 0x7FFu) ? 1 : 0;
        f32 edge_z = (in_front != 0) ? 230.0f : -230.0f;
        f32 dz = native::misc_abs_float(static_cast<f32>(edge_z - nm::view::Vec3fView(point.a).z()));
        f32 rad1 = native::math_angle_to_radians(angle);
        f32 dist = native::misc_abs_float(dz / native::math_cosf(rad1));
        f32 rad2 = native::math_angle_to_radians(angle);
        f32 hit_x = (dist * native::math_sinf(rad2)) + nm::view::Vec3fView(point.a).x();
        f64 hit_x_d = (f64)hit_x;
        if (nm::f64_minus_230_3() <= hit_x_d && hit_x_d <= nm::f64_230_7()) {
            vec.x = hit_x;
            vec.z = edge_z;
        } else {
            f32 edge_x = (angle >= 0) ? 230.0f : -230.0f;
            f32 dx = native::misc_abs_float(static_cast<f32>(edge_x - nm::view::Vec3fView(point.a).x()));
            f32 rad3 = native::math_angle_to_radians(angle);
            f32 dist_x = native::misc_abs_float(dx / native::math_sinf(rad3));
            f32 rad4 = native::math_angle_to_radians(angle);
            f32 hit_z = (dist_x * native::math_cosf(rad4)) + nm::view::Vec3fView(point.a).z();
            vec.x = edge_x;
            vec.z = hit_z;
        }
    }

    vec.y = 90.0f;
    if (out.a != 0u) {
        native::math_write_vec3(out.a, vec);
    }
    return native::math_quadrant_of_vector_native(vec);
}

// func_800E9C44 (wrestler_state_101_strike_reversed_man)
// Wrestler state 101 (the man whose strike was reversed): copies the reverser's
// move, plays the paired animation while sliding into position, or (for moves with
// flag 0x01000000) just staggers free with collision until the animation ends.
void gam_wrestler_state_101_strike_reversed_man(P<void> step) {
    u32 self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            u32 target = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            nm::view::WrestlerView(self).move_index() = static_cast<u16>(nm::view::WrestlerView(target).move_index());
            u32 target2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            u32 t_move_rec = static_cast<u32>(P<void>(nm::view::WrestlerView(target2).move_record()).a);
            s32 bit24 = nm::view::MoveRecordView(t_move_rec).flags() & 0x01000000;
            if (bit24 != 0) {
                native::eng_set_phase(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 2);
                return;
            }
            s32 file = native::movex_anim((s32)target2, 1);
            s32 s2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::ama_start_animation(s2, file, 2);
            s32 s3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 t3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            native::glc2_start_placement_slide(s3, t3, 0);
            u32 s4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(s4).phase() + 1;
            nm::view::WrestlerView(s4).phase() = next_phase;
            self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        } else {
        }

        native::chs_step_timed_slide((s32)self, 0);
        s32 s5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 t4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
        native::ama_push_out_of_walls_with_partners(s5, t4, 0, 0);
        s16 my_move = nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).move_index();
        s16 tgt_move = nm::view::WrestlerView(nm::view::StepContextView(step.a).target_record()).move_index();
        s32 end_flags = (my_move == tgt_move) ? 0x1A00 : 0x200;
        native::maf_on_animation_ending((s32)step.a, end_flags);
        return;
    }

    if (phase_below_2 == 0) {
        if (phase == 2) {
            u16 f8a = (u16)(nm::view::WrestlerView(self).flags_8a() | 0x6000u);
            nm::view::WrestlerView(self).flags_8a() = f8a;
            native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40800000);
            s32 s1 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::eng_push_out_of_walls(s1, 0x40800000, 0, 0xFFFFE);
            native::maf_on_animation_ending((s32)step.a, 0x200);
        }
    }
}

// func_800E9DA8 (wrestler_state_102_take_weapon_away)
// Wrestler state 102 (taking a weapon away from a man): plays the grab animation
// for the weapon kind while sliding into place, takes the object when it finishes,
// then plays the follow-up and ends.
void gam_wrestler_state_102_take_weapon_away(P<void> step) {
    s32 self = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 target = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    native::ama_push_out_of_walls_with_partners(self, target, 0, 0);

    u32 self_2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self_2).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            s32 weap_kind = native::pmc_held_weapon_kind(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
            u32 s3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 wk8 = weap_kind * 8;
            s32 rev_bit12 = nm::view::WrestlerView(s3).reversed_move_bits() & 0x1000;
            s32 file = (rev_bit12 != 0) ? (wk8 + 0x308F) : (wk8 + 0x308B);
            native::ama_start_animation((s32)s3, file, 2);
            s32 s4 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 t2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            native::glc2_start_placement_slide(s4, t2, 0);
            s32 s5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 t3 = static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a);
            game::count_hit_stat_native(nm_arg<P<void>>(s5), nm_arg<P<void>>(t3), nm_arg<u32>(1));
            u32 s6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(s6).phase() + 1;
            nm::view::WrestlerView(s6).phase() = next_phase;
        } else {
        }

        native::chs_step_timed_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
        u32 s7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s16 left = nm::view::WrestlerView(s7).anim_frames_left();
        if (left <= 0) {
            native::wr_take_held_object((s32)s7, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
            u32 s8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s16 af = nm::view::WrestlerView(s8).anim_file();
            native::ama_start_animation((s32)s8, (s32)af + 2, 0);
            u32 s9 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(s9).phase() + 1;
            nm::view::WrestlerView(s9).phase() = next_phase;
        }
        return;
    }

    if (phase_below_2 == 0) {
        if (phase == 2) {
            native::maf_on_animation_ending((s32)step.a, 0);
        }
    }
}

// func_8010AEE4 (set_up_after_match_screen)
// Resets the front end for the screen shown after a match and sets it up by kind
// (save_state): league end, title/after-match scenes with their song, tournament
// results, or the ordinary result screen. Chooses the menu camera move, whether the
// arena is shown, and restarts crowd and effect state.
void gam_set_up_after_match_screen(void) {
    u32 kind = nm::ref<u32>(nm::addr::save_state);
    nm::effects_flag() = 0;
    nm::intro_set() = 0;
    nm::front_end_timer() = 0;
    nm::match_flags() = 0;
    nm::league_end_question_done() = 0;
    nm::after_match_song() = 0;
    *P<s32>(nm::addr::frontend_screen_bone_state) = 0;
    nm::after_match_flags() = 0;

    s32 flags = 0;
    switch (kind) {
    case 9u:
        nm::intro_set() = 0xFF;
        native::cam_set_scene_light(0, 0);
        nm::league_end_question_done() = 1;
        flags = 3;
        break;
    case 3u:
    case 4u:
        nm::after_match_song() = (nm::ref<u32>(nm::addr::save_state) == 3u) ? 0x29 : 8;
        flags = 1;
        native::tfs_load_presets_from_save((s32)nm::addr::after_match_saved_names);
        native::cam_ease_light_colour(-0x80, -0x80, -0x80, 0x10);
        native::cam_move_menu(2, 0x24);
        break;
    case 7u:
    case 8u:
        flags = 1;
        native::cam_ease_light_colour(-0x80, -0x80, -0x80, 0x10);
        native::cam_move_menu(2, 0xD);
        break;
    case 2u: {
        s32 req = nm::save_request();
        s32 from_page = 2;
        s32 to_page = 0x24;
        if (req != 2) {
            s32 shown_count = (req != 0) ? (s32)nm::mode_number() : (s32)nm::entrant_count();
            if (shown_count == 4) {
                from_page = 0x24;
                to_page = 0x13;
            } else if (shown_count == 5) {
                nm::entrance_partner_count() = 0;
                from_page = 0x24;
                to_page = 0xE;
            }
        }
        native::cam_move_menu(from_page, to_page);
        nm::after_match_song() = 0;
        nm::intro_set() = 0x1FF;
        flags = 1;
        break;
    }
    case 0u:
        nm::after_match_song() = 9;
        if (nm::title_on_the_line() >= 0) {
            nm::after_match_flags() = 0x100;
        }
        native::cam_move_menu(2, 0x24);
        nm::intro_set() = 0x1FF;
        flags = 1;
        break;
    default:
        break;
    }

    s32 shown = 1;
    if ((flags & 1) != 0) {
        nm::scene_arena() = 0;
    } else {
        shown = 0;
        nm::scene_arena() = (s32)nm::venue();
    }
    native::scene_show_arena(shown);
    if ((flags & 2) == 0) {
        native::crowd_cue(0);
    }
    native::misc_restart_effect_particles();
    native::rom_read_microsecond_clock_native();
}

// func_800DD340 (animate_hud_popup)
// Animates a two-layer HUD pop-up message (white layer and red layer) through its
// steps: 0..5 zoom in while fading in, 6..8 hold, 9..17 fade the red layer, 18..26
// hold then finish. Sets each layer's hidden bit as needed. Returns 1 when the
// animation is over (or both layers are already hidden).
s32 gam_animate_hud_popup(P<void> pair, f32 y, s32 step) {

    u32 obj0 = nm::view::HudPopupPairView(pair.a).obj0();
    u32 obj1 = nm::view::HudPopupPairView(pair.a).obj1();
    s32 part0 = nm::view::HudPopupPairView(pair.a).timer0();
    s32 part1 = nm::view::HudPopupPairView(pair.a).timer1();

    if ((*P<s32>(nm::view::MenuDrawNodeView(obj0).sub_object()) & 0x80) != 0 &&
        (*P<s32>(nm::view::MenuDrawNodeView(obj1).sub_object()) & 0x80) != 0) {
        return 1;
    }

    s32 done = 0;
    nm::HudSpriteData quad{};
    quad.x = 0xF0;
    quad.y = (s16)LIFT_TRUNC_W_S(y);
    quad.anchor_x = 0.5f;
    quad.anchor_y = -0.2f;
    quad.scale_x = 2.0f;
    quad.scale_y = 1.5f;
    quad.red = 0xFFu;
    quad.green = 0xFFu;
    quad.blue = 0xFFu;
    quad.alpha = 0xFFu;

    s32 step_s16 = (s32)(s16)step;
    if (step_s16 < 6) {
        quad.alpha = (u8)((step_s16 << 5) + 0x5F);
        quad.scale_x = (f32)(nm::f64_7() - (f64)step_s16);
        native::maf_place_hud_quad_points_native(P<void>(obj0), P<void>((u32)part0), quad);
        quad.green = 0u;
        quad.blue = 0u;
        native::maf_place_hud_quad_points_native(P<void>(obj1), P<void>((u32)part1), quad);

        u32 f0 = nm::view::MenuDrawNodeView(obj0).sub_object();
        *P<s32>(f0) = *P<s32>(f0) | 0x80;
        u32 f1 = nm::view::MenuDrawNodeView(obj1).sub_object();
        *P<s32>(f1) = *P<s32>(f1) & ~0x80;
        return 0;
    }

    if (step_s16 < 9) {
        native::maf_place_hud_quad_points_native(P<void>(obj0), P<void>((u32)part0), quad);
        quad.green = 0u;
        quad.blue = 0u;
        native::maf_place_hud_quad_points_native(P<void>(obj1), P<void>((u32)part1), quad);
    } else if (step_s16 < 0x12) {
        native::maf_place_hud_quad_points_native(P<void>(obj0), P<void>((u32)part0), quad);
        quad.green = 0u;
        quad.blue = 0u;
        quad.alpha = (u8)~((step_s16 - 9) * 0x1E);
        native::maf_place_hud_quad_points_native(P<void>(obj1), P<void>((u32)part1), quad);
    } else if (step_s16 < 0x1B) {
        if (step_s16 >= 0x18) {
            quad.alpha = (u8)~((step_s16 - 0x18) * 0x5A);
        }
        native::maf_place_hud_quad_points_native(P<void>(obj0), P<void>((u32)part0), quad);
        quad.green = 0u;
        quad.blue = 0u;
        quad.alpha = 0u;
        native::maf_place_hud_quad_points_native(P<void>(obj1), P<void>((u32)part1), quad);
    } else {
        quad.alpha = 0u;
        native::maf_place_hud_quad_points_native(P<void>(obj0), P<void>((u32)part0), quad);
        quad.green = 0u;
        quad.blue = 0u;
        native::maf_place_hud_quad_points_native(P<void>(obj1), P<void>((u32)part1), quad);
        done = 1;
    }

    u32 f0 = nm::view::MenuDrawNodeView(obj0).sub_object();
    if (done != 0) {
        *P<s32>(f0) = *P<s32>(f0) | 0x80;
    } else {
        *P<s32>(f0) = *P<s32>(f0) & ~0x80;
    }
    u32 f1 = nm::view::MenuDrawNodeView(obj1).sub_object();
    *P<s32>(f1) = *P<s32>(f1) | 0x80;
    return done;
}

// func_8012B86C (wrestler_state_188_falling_with_ladder)
// Wrestler state 188 (falling together with a ladder): falls with increasing speed
// until he reaches the floor for his area, releases his place on the ladder, then
// plays a landing animation chosen from the fall direction, takes the fall damage
// and ends with the animation.
void gam_wrestler_state_188_falling_with_ladder(P<void> step) {
    u32 self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    if (phase == 0) {
        native::qcs_move_wrestler_by((s32)self, (s32)(self + 0x288u));
        f32 dive_step = nm::view::WrestlerView(self).dive_height_step();
        s32 area_bit0 = (s32)(nm::view::WrestlerView(self).area_bits() & 1u);
        nm::view::WrestlerView(self).dive_height_step() = (f32)((f64)dive_step + nm::f64_minus_3_4());
        f32 floor_y = (area_bit0 != 0) ? 100.0f : 10.0f;
        if (nm::view::WrestlerView(self).body_y() <= floor_y) {
            s32 lad = nm::view::WrestlerView(self).ladder();
            nm::view::WrestlerView(self).area_bits() = (u16)(nm::view::WrestlerView(self).area_bits() & 0xFFE7u);
            s32 side = nm::view::WrestlerView(self).side();
            nm::view::WrestlerView(self).y() = (f32)((f64)floor_y - nm::f64_10_6());
            nm::view::MatchObjectView(nm::addr::match_objects + (u32)(lad * 0xB4)).climber_side(side) = -1;
            native::eng_set_phase((s32)self, 1);
        }
        return;
    }

    if (phase == 1 || phase == 2) {
        if (phase == 1) {
            s32 diff = native::math_angle_difference(0, nm::view::WrestlerView(self).angle_108());
            f32 diff_f = (f32)diff;
            f32 mag = native::misc_abs_float(diff_f);
            s32 anim_idx = (LIFT_TRUNC_W_S(mag) < 0x201)
                ? ((nm::view::WrestlerView(self).angle_110() > 0) ? 3 : 1)
                : (((nm::view::WrestlerView(self).angle_108() < 1) ? 1 : 0) * 2);
            native::ama_start_animation((s32)self, anim_idx + 0x32CA, 1);
            native::wrs_set_current_move((s32)self, 0x51);
            native::wh_copy_move_to_other((s32)self, (s32)self);
            native::cfg_apply_move_damage((s32)self, (s32)self);
            s32 next_phase = nm::view::WrestlerView(self).phase() + 1;
            nm::view::WrestlerView(self).phase() = next_phase;
        } else {
        }
        native::eng_push_out_of_walls((s32)self, 0x40800000, 0, 0xFFFFE);
        native::maf_on_animation_ending((s32)step.a, 0x200);
        return;
    }

}

// func_800EFC6C (wrestler_state_203_running_attack_at_cage_climber)
// Wrestler state 203 (running attack at a man climbing the cage): runs at the wall;
// if he reaches it inside the move's timing window he latches on (cage bit 1 and
// the wall's corner number), otherwise the bit is cleared once the window has
// passed. Ends with the animation.
void gam_wrestler_state_203_running_attack_at_cage_climber(P<void> step) {
    u32 self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();

    if (phase == 0) {
        native::ama_start_animation((s32)self, 0x3237, 3);
        u32 s7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 next_phase = nm::view::WrestlerView(s7).phase() + 1;
        nm::view::WrestlerView(s7).phase() = next_phase;
        return;
    }

    if (phase == 1) {
        native::wh_find_touching_wrestler((s32)self, 0x40000000);
        u32 s2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 past_end = ((s32)nm::view::WrestlerView(s2).window_end_frame() < (s32)nm::view::WrestlerView(s2).anim_frame()) ? 1 : 0;

        bool finish_wall = (past_end != 0);
        u32 finish_wrestler = 0u;
        if (!finish_wall) {
            s32 wall_hit = native::eng_push_out_of_walls((s32)s2, 0x40800000, 0, 2);
            bool direct_finish = false;
            if ((wall_hit & 0xFFFF) != 0) {
                u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                u16 sc = nm::view::WrestlerView(w).state_counter();
                if ((sc & 1u) == 0u) {
                    s16 af = nm::view::WrestlerView(w).anim_frame();
                    if ((s32)af >= (s32)nm::view::WrestlerView(w).window_start_frame()) {
                        s32 new_sc = (s32)sc | 1;
                        if ((s32)nm::view::WrestlerView(w).window_end_frame() >= (s32)af) {
                            nm::view::WrestlerView(w).state_counter() = (u16)new_sc;
                            u32 s3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                            nm::view::WrestlerView(s3).cage_bits() = (u8)(nm::view::WrestlerView(s3).cage_bits() | 1u);
                            u32 s4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                            s32 corner_val = (s32)nm::view::WallRecordView(nm::view::WrestlerView(s4).nearest_wall()).wall_number() - 1;
                            nm::view::WrestlerView(s4).corner() = (s16)corner_val;
                        } else {
                            finish_wall = true;
                            finish_wrestler = w;
                            direct_finish = true;
                        }
                    }
                }
            }
            if (!direct_finish) {
                u32 s5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 past_end_2 = ((s32)nm::view::WrestlerView(s5).window_end_frame() < (s32)nm::view::WrestlerView(s5).anim_frame()) ? 1 : 0;
                if (past_end_2 != 0) {
                    finish_wall = true;
                    finish_wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                }
            }
        } else {
            finish_wrestler = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        }

        if (finish_wall) {
            u8 next_cb = (u8)(nm::view::WrestlerView(finish_wrestler).cage_bits() & 0xFEu);
            nm::view::WrestlerView(finish_wrestler).cage_bits() = next_cb;
            s32 s6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::eng_push_out_of_walls(s6, 0x40800000, 0, 0xFFFFE);
        }
        native::maf_on_animation_ending((s32)step.a, 0);
    }
}

// func_800FB64C (ai_choose_target_on_cage_wall)
// AI: chooses a plan against a target who is on the cage wall. Taunts (0x32) a
// dazed target when the meter allows; from far away approaches or picks plans
// 0x79/0x0A/0x7A; close up, a skill roll leads to guarding or countering a target
// about to strike, grappling, climbing after him (0x80) or attacking from below
// (0x7B), weighted by difficulty tables, own spirit and the special meter.
void gam_ai_choose_target_on_cage_wall(void) {
    if ((nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 2u) != 0u &&
        nm::view::WrestlerView(nm::ai_target_now()).state() == 0xC6) {
        native::ai_set_plan(0x32);
        return;
    }

    u32 ai_now = nm::ref<u32>(nm::addr::ai_record_now);
    if (nm::f64_200_12() < (f64)nm::view::AiRecordView(ai_now).estimate_of_68()) {
        s32 plan = 0x30;
        if (native::core_chance_in_1000(nm::view::AiRecordView(ai_now).skill_chance()) != 0) {
            if ((nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 4u) != 0u &&
                nm::view::WrestlerView(nm::ai_target_now()).state() != 0xC4) {
                plan = 0x79;
            } else {
                plan = (native::core_chance_in_1000(0x1F4) != 0) ? 0xA : 0x7A;
            }
        }
        native::ai_set_plan(plan);
        return;
    }

    // Close range: nothing happens without a successful skill roll.
    if (native::core_chance_in_1000(nm::view::AiRecordView(ai_now).skill_chance()) == 0) {
        return;
    }

    s32 plan = 0x30;
    if ((f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68() < nm::f64_160_23()) {
        s16 guard_c = *P<s16>(nm::addr::ai_cage_wall_target_guard_chances + (u32)((s32)nm::ai_difficulty_index() * 2));
        f32 guard_f = *P<f32>(nm::addr::ai_cage_wall_target_guard_factors + (u32)((s32)nm::ai_chance_index() * 4));
        s32 scaled_c = LIFT_TRUNC_W_S((f32)guard_c * guard_f);

        if (nm::view::WrestlerView(nm::ai_target_now()).state() == 0xCF &&
            native::core_chance_in_1000((s32)guard_c) != 0) {
            if (native::core_chance_in_1000((s32)(s16)scaled_c) == 0) {
                native::ai_pick_plan_from_table((s32)nm::addr::ai_cage_wall_target_plan_table);
                return;
            }
            native::ai_set_plan(0x83);
            return;
        }

        s32 tgt_state = nm::view::WrestlerView(nm::ai_target_now()).state();
        plan = 0x7B;
        if (tgt_state != 0xC4) {
            bool do_climb_roll = false;
            if ((f64)nm::view::AiRecordView(nm::ai_record_now()).reading_90() < nm::f64_180_3()) {
                if (tgt_state == 0xCC && native::core_chance_in_1000((s32)guard_c) != 0) {
                    plan = (native::core_chance_in_1000((s32)(s16)scaled_c) != 0) ? 0x2F : 7;
                } else if ((nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 4u) != 0u &&
                           (native::chs_was_recent_plan(0x21, 5) << 24) == 0) {
                    plan = 0x80;
                } else if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_cage_wall_grapple_chances + (u32)((s32)nm::ai_difficulty() * 2))) != 0) {
                    plan = 1;
                } else {
                    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
                    bool check_spirit = true;
                    if ((f64)nm::view::AiRecordView(ai).estimate_of_68() < nm::f64_130_15()) {
                        s32 rem_c = (s32)(s16)(0x3E8 - (s32)*P<u16>(nm::addr::ai_cage_wall_grapple_chances + (u32)((s32)nm::ai_difficulty() * 2)));
                        if (native::core_chance_in_1000(rem_c) != 0) {
                            plan = 6;
                            check_spirit = false;
                        } else {
                            ai = nm::ref<u32>(nm::addr::ai_record_now);
                        }
                    }
                    if (check_spirit) {
                        plan = 0x80;
                        if (nm::view::AiRecordView(ai).own_spirit_estimate() < 0x33) {
                            do_climb_roll = true;
                        }
                    }
                }
            } else {
                do_climb_roll = true;
            }

            if (do_climb_roll) {
                u32 climb_c = *P<u16>(nm::addr::ai_cage_wall_climb_chances + (u32)((s32)nm::ai_chance_index() * 2));
                if ((nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 4u) != 0u) {
                    climb_c += 0x1F4u;
                }
                s32 tgt_st2 = nm::view::WrestlerView(nm::ai_target_now()).state();
                if (tgt_st2 == 0xC6 ||
                    (tgt_st2 != 0xC4 && native::core_chance_in_1000((s32)(s16)climb_c) != 0)) {
                    plan = 0x7B;
                    if (nm::view::AiRecordView(nm::ai_record_now()).own_spirit_estimate() >= 0x33 &&
                        (native::chs_was_recent_plan(0x21, 5) << 24) == 0) {
                        plan = 0x80;
                    }
                } else {
                    plan = 0x7B;
                }
            }
        }
    }
    native::ai_set_plan(plan);
}

// func_80123A78 (wrestler_state_37_getting_up_from_knockdown)
// Wrestler state 37 (attack while getting up from a knockdown): phase 0 selects
// move 0xD9 and starts it; he turns towards his travel direction (faster in the
// first half of the wind-up), hits a target found in range, and ends with the
// animation.
void gam_wrestler_state_37_getting_up_from_knockdown(P<void> step) {
    u32 self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            s32 slot = nm::view::StepContextView(step).slot();
            native::gameplay_wrestler_set_move((s32)self, slot, 0xD9);
            s32 file = native::movex_anim(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
            s32 s2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::ama_start_animation(s2, file, 3);
            u32 s3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(s3).phase() + 1;
            nm::view::WrestlerView(s3).phase() = next_phase;
        }

        s32 slot2 = nm::view::StepContextView(step).slot();
        s32 mask = ~*P<s32>(nm::addr::rw_slot_replay_bits + (u32)(slot2 * 4));
        nm::scene_word() = nm::scene_word() & mask;

        u32 s4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 win_start = nm::view::WrestlerView(s4).window_start_frame();
        s16 af = nm::view::WrestlerView(s4).anim_frame();
        s32 below_half = ((s32)af < (s32)((u32)(win_start >> 1))) ? 1 : 0;
        if (below_half != 0) {
            native::pmc_turn_toward((s32)s4, nm::view::WrestlerView(s4).travel_angle(), 0x16, 0);
        } else {
            s32 below_full = ((s32)af < win_start) ? 1 : 0;
            if (below_full != 0) {
                native::pmc_turn_toward((s32)s4, nm::view::WrestlerView(s4).travel_angle(), 0xB, 0);
            }
        }

        s32 s5 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 strike_tgt = native::gla_find_strike_target(s5, 0, 1);
        if (strike_tgt != -1) {
            u32 s6 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(s6).phase() + 1;
            nm::view::WrestlerView(s6).phase() = next_phase;
            s32 s7 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::glb_apply_strike_to_target(s7, strike_tgt, 0x100);
        }

        native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000);
        native::core_push_out_of_walls_striking(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
        native::maf_on_animation_ending((s32)step.a, 0);
        return;
    }

    if (phase_below_2 == 0) {
        if (phase == 2) {
            native::wh_find_touching_wrestler(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x40000000);
            native::core_push_out_of_walls_striking(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
            native::maf_on_animation_ending((s32)step.a, 0);
        }
    }
}

// func_8012990C (draw_move_row_bar)
// Draws the bar picture behind part of a move-list row. The label (0x5800..0x5B00)
// selects which span of the row style is covered and which picture is used; bits of
// `arg4` choose the highlighted picture (4), skip the wobble (1 or 2) and force
// half brightness (2).
void gam_draw_move_row_bar(P<P<void>> display_list, P<void> menu_row, s32 label, s32 arg3, s32 arg4) {
    u32 gfx = *P<u32>(display_list.a);
    u32 pts = static_cast<u32>(P<void>(nm::view::RowStyleView(nm::view::MenuRowView(menu_row.a).style()).points()).a);

    nm::view::GfxView(gfx)[0].w0() = (s32)0xE7000000u;
    nm::view::GfxView(gfx)[0].w1() = 0;
    nm::view::GfxView(gfx)[1].w0() = (s32)0xE3001001u;
    nm::view::GfxView(gfx)[1].w1() = 0x8000;
    nm::view::GfxView(gfx)[2].w0() = (s32)0xFC5196A3u;
    nm::view::GfxView(gfx)[2].w1() = 0x112CFE7F;
    u32 dl = gfx + 0x18u;

    s32 x0 = 0;
    s32 x1 = 0;
    s32 y0 = 0;
    s32 y1 = 0;
    s32 picture = 0;
    switch (label) {
    case 0x5800:
        x0 = nm::view::RowStylePointView(pts)[12].x();
        x1 = nm::view::RowStylePointView(pts)[13].x();
        y0 = arg3 - 6;
        y1 = nm::view::RowStylePointView(pts)[13].y() + arg3;
        picture = ((arg4 & 4) != 0) ? 0x4D : 0x51;
        break;
    case 0x5900:
        x0 = nm::view::RowStylePointView(pts)[14].x();
        x1 = nm::view::RowStylePointView(pts)[15].x();
        y0 = arg3 - 6;
        y1 = nm::view::RowStylePointView(pts)[15].y() + arg3;
        picture = 0x51;
        break;
    case 0x5A00:
        x0 = nm::view::RowStylePointView(pts).x();
        x1 = nm::view::RowStylePointView(pts)[11].x();
        y0 = arg3 - 6;
        y1 = nm::view::RowStylePointView(pts)[11].y() + arg3 + 0xC;
        picture = 0x4F;
        native::tfs_menu_text_picture(0x50, 0);
        if ((arg4 & 4) != 0) {
            picture = 0x50;
        }
        break;
    case 0x5B00:
        x0 = nm::view::RowStylePointView(pts)[5].x();
        x1 = nm::view::RowStylePointView(pts)[11].x();
        y0 = arg3 - 6;
        y1 = nm::view::RowStylePointView(pts)[11].y() + arg3;
        picture = 0x4F;
        break;
    default:
        return;
    }

    if ((arg4 & 3) == 0) {
        native::core_add_table_wobble_native((s32)nm::view::MenuRowView(menu_row).wobble_phase(), x0, x1, y0, y1);
    }

    u32 level = ((arg4 & 2) == 0) ? (u32)nm::view::MenuRowView(menu_row).unlit() : 0x80u;
    u32 gfx_prim = dl;
    dl = gfx_prim + 8u;
    u32 alpha = nm::view::MenuRowView(menu_row).alpha();
    native::ui_write_grey_prim_colour((s32)gfx_prim, (s32)level, (s32)alpha);
    native::eng_draw_picture_in_quad_dl(dl, picture, x0, x1, y0, y1);
    *P<u32>(display_list.a) = dl;
}

// func_8013111C (start_finish_replay)
// Starts the instant replay of the match finish for the two given slots. `how`
// (pin, submission, knockout, and so on, as a result bit) selects the replay flags
// in the scene word, how many frames back the replay starts and where it ends in
// the 600-frame replay ring. Does nothing when match flag 0x02000000 is set.
void gam_start_finish_replay(s32 first_slot, s32 second_slot, u32 how) {
    s32 mf = nm::match_flags();
    if ((mf & 0x02000000) != 0) {
        return;
    }

    s32 sw = nm::scene_word();
    nm::replay_length() = 0x270F;
    nm::replay_slot_a() = static_cast<u32>(first_slot);
    nm::replay_slot_b() = second_slot;
    nm::replay_kind() = 3;
    nm::scene_word() = sw | 0x100;

    if (how == 0x2000u) {
        s16 left = nm::view::WrestlerView(kAddrWrestlers + (u32)(first_slot * 0x358)).anim_frames_left();
        s32 rf = nm::replay_frame();
        nm::scene_word() = sw | 0x500;
        nm::finish_replay_frames_back() = -0x87;
        nm::replay_ring_position() = rf + (s32)left + 3;
    } else if (how == 0x4000u) {
        nm::scene_word() = sw | 0x900;
        if ((mf & 0x2000) != 0) {
            s16 left = nm::view::WrestlerView(kAddrWrestlers + (u32)(first_slot * 0x358)).anim_frames_left();
            s32 rf = nm::replay_frame();
            nm::finish_replay_frames_back() = -0xB4;
            s32 end_f = rf + (s32)left + 3;
            nm::replay_ring_position() = end_f;
        } else {
            s32 rf = nm::replay_frame();
            nm::finish_replay_frames_back() = -0x96;
            nm::replay_ring_position() = rf - 0x3C;
        }
    } else if (how == 0x10000u) {
        u16 w_mf = nm::view::WrestlerView(kAddrWrestlers + (u32)(second_slot * 0x358)).match_flags();
        nm::scene_word() = sw | 0x300;
        if ((w_mf & 0x80u) != 0u) {
            s32 rf = nm::replay_frame();
            nm::finish_replay_frames_back() = -0x87;
            nm::replay_ring_position() = rf + 3;
        } else {
            s32 rf = nm::replay_frame();
            nm::finish_replay_frames_back() = -0x87;
            nm::replay_ring_position() = rf - 0x5A;
        }
    } else if (how == 0x20000u) {
        s16 left = nm::view::WrestlerView(kAddrWrestlers + (u32)(first_slot * 0x358)).anim_frames_left();
        s32 rf = nm::replay_frame();
        nm::scene_word() = sw | 0x1100;
        nm::finish_replay_frames_back() = -0x3C;
        nm::replay_ring_position() = rf + (s32)left + 3;
    } else if (how == 0x40000u) {
        s16 left = nm::view::WrestlerView(kAddrWrestlers + (u32)(first_slot * 0x358)).anim_frames_left();
        s32 rf = nm::replay_frame();
        nm::scene_word() = sw | 0x2100;
        nm::finish_replay_frames_back() = -0x96;
        nm::replay_ring_position() = rf + (s32)left + 6;
    }

    // Wrap the end position into the 600-frame ring.
    s32 ring_pos = nm::replay_ring_position();
    if (ring_pos >= 0x258) {
        nm::replay_ring_position() = ring_pos - 0x258;
    }
    s32 ring_pos_2 = nm::replay_ring_position();
    if (ring_pos_2 < 0) {
        if ((nm::scene_word() & 0x80000) != 0) {
            nm::replay_ring_position() = ring_pos_2 + 0x258;
        } else {
            nm::replay_ring_position() = 0;
        }
    }
    s32 final_pos = nm::replay_ring_position();
    nm::replay_end_position() = final_pos;
}

// func_80107368 (draw_scene_text_item)
// Draws one item list of a story scene's text layer at brightness `level`. Each
// 12-byte entry is a text id (drawn with its effect), a story card text, or a
// picture/box command selected by the second byte of its first word: a table
// picture, a zooming picture, a split picture box, or a fixed text with its style.
void gam_draw_scene_text_item(P<P<void>> list, P<void> item, s32 level, s32 flags) {
    u32 gfx = *P<u32>(list.a);
    nm::view::GfxView(gfx)[0].w0() = (s32)0xFA000000u;
    nm::view::GfxView(gfx)[0].w1() = level & 0xFF;
    nm::view::GfxView(gfx)[1].w0() = (s32)0xFB000000u;
    nm::view::GfxView(gfx)[1].w1() = -0x100;
    *P<u32>(list.a) = gfx + 0x10u;

    u32 entry = nm::view::U32PairView(item.a).first();
    u32 count = nm::view::U32PairView(item.a).second();
    if (count != 0u) {
        s32 flags_lo = flags & 0xFFFF;
        s32 level_s16 = (s32)(s16)level;
        u32 rec = entry + 8u;
        u32 idx = 0u;
        do {
            s32 val = *P<s32>(entry);
            s32 id = val & 0xEFFFFFFF;
            if (id < 0) {
                u32 dl = *P<u32>(list.a);
                native::sls_draw_text_with_effect_dl(dl, id, (s32)*P<s16>(rec - 4u), (s32)*P<s16>(rec - 2u), level, nm::view::SceneTextRecView(rec).w2(), flags_lo);
                *P<u32>(list.a) = dl;
            } else if ((u32)(id + 0xFFFF0F31) < 0x884u) {
                s32 text = native::story_card_text(id);
                u32 dl = *P<u32>(list.a);
                native::sls_draw_text_with_effect_dl(dl, text, (s32)*P<s16>(rec - 4u), (s32)*P<s16>(rec - 2u), level, nm::view::SceneTextRecView(rec).w2(), flags_lo);
                *P<u32>(list.a) = dl;
            } else {
                u32 kind = (u32)(val & 0xFF00);
                if (kind == 0u) {
                    native::gam_draw_menu_picture_at(list, (s32)*P<u16>(nm::addr::text_item_pictures + (u32)(id * 2)), (s32)*P<s16>(rec - 4u), (s32)*P<s16>(rec - 2u), level_s16, flags_lo);
                } else if (kind == 0xA00u) {
                    native::htm_draw_zooming_picture(P<P<s32>>(list.a), val & 0xF, (s32)*P<s16>(rec - 4u), (s32)*P<s16>(rec - 2u), level);
                } else if (kind == 0x3000u) {
                    native::util_empty_80107194();
                } else if (kind == 0x7B00u) {
                    native::ssd_draw_split_picture_box(list, id);
                } else if (kind == 0xF000u) {
                    s32 off = id * 4;
                    s32 text = native::story_card_text((s32)*P<u16>(nm::addr::scene_fixed_text_ids + (u32)off));
                    u32 style = (u32)*P<u16>(nm::addr::scene_fixed_text_styles + (u32)off) | (u32)nm::view::SceneTextRecView(rec).w2();
                    u32 dl = *P<u32>(list.a);
                    native::sls_draw_text_with_effect_dl(dl, text, (s32)*P<s16>(rec - 4u), (s32)*P<s16>(rec - 2u), level, static_cast<u16>(style), flags_lo);
                    *P<u32>(list.a) = dl;
                }
            }
            idx += 1u;
            rec += 0xCu;
            entry += 0xCu;
        } while (idx < nm::view::U32PairView(item.a).second());
    }
}

// func_80115E0C (draw_vs_card_names)
// Draws the names on the VS card. In menu context 0xF (league/tournament teams) it
// shows the two team names and the members' names under them; otherwise each
// entrant's name at the positions for the match type, with a "referee" caption in
// the first place for special-referee matches.
void gam_draw_vs_card_names(P<s32> display_list, s32 x, s32 y) {
    u32 dl = *P<u32>(display_list.a);

    const s32 arena_choice = arcade_name_art_active_arena_choice((s32)nm::venue());
    auto try_draw_vs_art = [&](const std::filesystem::path& art, s32 dx, s32 dy, s32 max_w, s32 style_flags) -> bool {
        if (art.empty()) return false;
        const float out_h = ((style_flags & 2) || (style_flags & 1)) ? 15.0f : 16.0f;
        const float bx0 = (style_flags & 0x20) ? float(dx)
                        : (style_flags & 0x10) ? float(dx - max_w)
                        : float(dx) - 0.5f * float(max_w);
        const float bx1 = bx0 + float(max_w);
        const float by0 = float(dy) - 0.5f * out_h;
        const float by1 = by0 + out_h;
        const int align = (style_flags & 0x20) ? -1 : ((style_flags & 0x10) ? 1 : 0);
        arcade_hd::OverlayCmd c;
        c.path = art;
        arcade_name_art_fit_rect(bx0, bx1, by0, by1, arcade_name_art_png_aspect(art), align,
                                 &c.x0, &c.x1, &c.y0, &c.y1);
        c.alpha = 1.0f;
        c.rgb = 1.0f;
        c.flags = arcade_hd::NONE;
        nm::view::GfxView(dl).w0_u() = arcade_hd::G_EX_HD_OVERLAY;
        nm::view::GfxView(dl).w1_u() = arcade_view_queue_hd_overlay(c);
        dl += 8u;
        return true;
    };

    if (native::ovl_menu_context() == 0xF) {
        s32 off_a = 0;
        s32 ent_b = 0;
        if (nm::entrant_count() == 2) {
            ent_b = nm::bracket_entrant_b();
            off_a = nm::bracket_entrant_a() * 0x18;
        } else {
            off_a = *P<u8>(nm::addr::entrant_order + (u32)(s32)nm::bracket_entrant_a()) * 0x18;
            ent_b = *P<u8>(nm::addr::entrant_order + (u32)(s32)nm::bracket_entrant_b());
        }

        native::caa_draw_menu_text_id_at_dl(dl, static_cast<s32>(off_a + (s32)nm::addr::entrant_team_names), static_cast<s32>(x + (s32)nm::vs_card_name_offsets()), static_cast<s32>(y + (s32)nm::view::VsCardNameEntryView(nm::addr::vs_card_name_offsets).y_off()), 0x96, 0x11);
        native::caa_draw_menu_text_id_at_dl(dl, static_cast<s32>((ent_b * 0x18) + (s32)nm::addr::entrant_team_names), static_cast<s32>(x + (s32)nm::view::VsCardNameEntryView(nm::addr::vs_card_name_offsets).x2()), static_cast<s32>(y + (s32)nm::view::VsCardNameEntryView(nm::addr::vs_card_name_offsets).y2()), 0x96, 0x21);

        const s32 xa = static_cast<s32>(x + (s32)nm::vs_card_name_offsets());
        const s32 ya = static_cast<s32>(y + (s32)nm::view::VsCardNameEntryView(nm::addr::vs_card_name_offsets).y_off() + (s32)nm::view::VsCardNameEntryView(nm::addr::vs_card_name_offsets).w());
        const s32 xb = static_cast<s32>(x + (s32)nm::view::VsCardNameEntryView(nm::addr::vs_card_name_offsets).x2());
        const s32 yb = static_cast<s32>(y + (s32)nm::view::VsCardNameEntryView(nm::addr::vs_card_name_offsets).y2() + (s32)nm::view::VsCardNameEntryView(nm::addr::vs_card_name_offsets).w2());
        if ((static_cast<u32>(nm::match_type()) & 1u) != 0u) {
            const s32 sup0 = native::util_entrant_superstar(0);
            const s32 cos0 = *P<s32>(nm::addr::match_slot_costumes + 0u);
            const s32 sup1 = native::util_entrant_superstar(1);
            const s32 cos1 = *P<s32>(nm::addr::match_slot_costumes + 4u);
            if (!try_draw_vs_art(arcade_name_art_vs((u16)sup0, cos0, arena_choice), xa, ya, 0xAC, 0x10)) {
                native::caa_draw_menu_text_id_at_dl(dl, native::mn_entrant_name(0), xa, ya, 0xAC, 0x10);
            }
            if (!try_draw_vs_art(arcade_name_art_vs((u16)sup1, cos1, arena_choice), xb, yb, 0xAC, 0x20)) {
                native::caa_draw_menu_text_id_at_dl(dl, native::mn_entrant_name(1), xb, yb, 0xAC, 0x20);
            }
        } else {
            s32 s0 = native::mn_entrant_short_name(0);
            s32 s1 = native::mn_entrant_short_name(1);
            s32 text_a = native::menu_name_and_partner_text(s0, s1);
            s32 s2 = native::mn_entrant_short_name(2);
            s32 s3 = native::mn_entrant_short_name(3);
            s32 text_b = nm_arg<s32>(native::menu_name_and_partner_text(s2, s3));
            native::caa_draw_menu_text_id_at_dl(dl, text_a, xa, ya, 0xAC, 0x10);
            native::caa_draw_menu_text_id_at_dl(dl, text_b, xb, yb, 0xAC, 0x20);
        }
    } else {
        int rr_humans[4]{};
        int rr_human_count = 0;
        if (native::rumble_random_vs_humans(rr_humans, rr_human_count)) {
            for (s32 h = 0; h < rr_human_count; ++h) {
                const s32 slot = rr_humans[h];
                s32 dx = x;
                s32 dy = y + 35;
                u16 style = 0x0001u;
                if (rr_human_count == 2) {
                    const u32 entry = nm::addr::vs_card_name_places_bits_11 + static_cast<u32>(h * 4);
                    dx = static_cast<s32>(x + static_cast<s32>(*P<s8>(entry)));
                    dy = static_cast<s32>(y + static_cast<s32>(nm::view::VsCardNameEntryView(entry).y_off()));
                    style = nm::view::VsCardNameEntryView(entry).w();
                } else if (rr_human_count == 3) {
                    const u32 entry = nm::addr::vs_card_name_places_bit_4 + static_cast<u32>(h * 4);
                    dx = static_cast<s32>(x + static_cast<s32>(*P<s8>(entry)));
                    dy = static_cast<s32>(y + static_cast<s32>(nm::view::VsCardNameEntryView(entry).y_off()));
                    style = nm::view::VsCardNameEntryView(entry).w();
                }
                const s32 sup = native::util_entrant_superstar(slot);
                const s32 cos = *P<s32>(nm::addr::match_slot_costumes + static_cast<u32>(slot * 4));
                if (try_draw_vs_art(arcade_name_art_vs((u16)sup, cos, arena_choice), dx, dy, 0x96, (s32)style)) {
                    continue;
                }
                s32 text = native::mn_entrant_name(slot);
                native::caa_draw_menu_text_id_at_dl(dl, text, dx, dy, 0x96, (s32)style);
            }
            *P<u32>(display_list.a) = dl;
            return;
        }
        u32 mt = static_cast<u32>(nm::match_type());
        u32 places = 0u;
        if ((mt & 0x80u) != 0u) {
            if ((mt & 1u) != 0u) {
                places = nm::addr::vs_card_name_places_referee_1;
            } else if ((mt & 8u) != 0u) {
                places = nm::addr::vs_card_name_places_referee_8;
            } else {
                places = nm::addr::vs_card_name_places_referee;
            }
        } else if ((mt & 0x11u) != 0u) {
            places = nm::addr::vs_card_name_places_bits_11;
        } else if ((mt & 2u) != 0u) {
            places = nm::addr::vs_card_name_places_tag;
        } else if ((mt & 4u) != 0u) {
            places = nm::addr::vs_card_name_places_bit_4;
        } else if ((mt & 8u) != 0u) {
            places = nm::addr::vs_card_name_places_bit_8;
        } else {
            places = nm::addr::vs_card_name_places_other;
        }

        u32 has_ref = (mt >> 7) & 1u;
        for (s32 i = 0; i < 5; ++i) {
            u32 entry = places + (u32)(i * 4);
            u16 style = nm::view::VsCardNameEntryView(entry).w();
            if (style == 0u) {
                break;
            }
            const s32 dx = static_cast<s32>(x + (s32)*P<s8>(entry));
            const s32 dy = static_cast<s32>(y + (s32)nm::view::VsCardNameEntryView(entry).y_off());
            if (has_ref != 0u && i == 0) {
                if (try_draw_vs_art(arcade_name_art_vs_special_ref(arena_choice), dx, dy, 0x96, (s32)style)) {
                    continue;
                }
                s32 text = nm_arg<s32>(native::story_card_text(0xF0EF));
                native::caa_draw_menu_text_id_at_dl(dl, text, dx, dy, 0x96, (s32)style);
            } else {
                s32 slot = ((mt & 0x80u) != 0u) ? (i - 1) : i;
                const s32 sup = native::util_entrant_superstar(slot);
                const s32 cos = *P<s32>(nm::addr::match_slot_costumes + (u32)(slot * 4));
                if (try_draw_vs_art(arcade_name_art_vs((u16)sup, cos, arena_choice), dx, dy, 0x96, (s32)style)) {
                    continue;
                }
                s32 text = native::mn_entrant_name(slot);
                native::caa_draw_menu_text_id_at_dl(dl, text, dx, dy, 0x96, (s32)style);
            }
        }
    }

    *P<u32>(display_list.a) = dl;
}

// func_80144994 (outline_font_picture)
// Adds an outline to a font picture: loads the 16-colour outline palette, then
// turns every pixel of colour 1 that touches an empty pixel (colour 0) into
// colour 2.
void gam_outline_font_picture(P<void> picture, s32 width, s32 height) {
    u32 pal_dst = nm::view::TextTextureView(picture.a).picture_u();
    for (u32 i = 0u; i < 8u; ++i) {
        u32 w = gam_unaligned_load32(nm::addr::font_outline_palette + (i * 4u));
        *P<u16>(pal_dst + (i * 4u) + 0u) = (u16)(w >> 16);
        *P<u16>(pal_dst + (i * 4u) + 2u) = (u16)(w & 0xFFFFu);
    }

    s32 pixels = *P<s32>(picture.a) + 8;
    for (s32 y = 0; y < height; ++y) {
        for (s32 x = 0; x < width; ++x) {
            if ((static_cast<s32>(native::misc_get_4bit_pixel(pixels, x, y)) & 0xFF) != 1) {
                continue;
            }
            s32 outline_val = 0;
            for (s32 dy = -1; dy < 2; ++dy) {
                s32 ny = y + dy;
                for (s32 dx = -1; dx < 2; ++dx) {
                    if (ny >= 0 && ny < height) {
                        s32 nx = x + dx;
                        if (nx >= 0 && nx < width &&
                            (static_cast<s32>(native::misc_get_4bit_pixel(pixels, nx, ny)) & 0xFF) == 0) {
                            outline_val = 2;
                        }
                    }
                }
                if (outline_val != 0) {
                    break;
                }
            }
            if (outline_val != 0) {
                native::core_set_4bit_pixel(pixels, x, y, outline_val);
            }
        }
    }
}

// func_8013E280 (try_climb_turnbuckle)
// Handles climbing the turnbuckle. In the ring: near a corner with the stick held
// towards it, C-down climbs for a turnbuckle move (state 0xA), A starts the corner
// move 0x74 on a downed target when the moveset has it, and a taunt input starts the
// corner taunt. On the apron: C-down with the stick along the apron climbs the
// nearer corner. Returns 1 if a state was started.
s32 gam_try_climb_turnbuckle(P<void> step) {
    u32 self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    if ((nm::view::WrestlerView(self).area_bits() & 1u) != 0u) {
        s32 corner = native::agm_ring_corner_near((s32)(self + 0x120u), 1);
        nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).corner() = (s16)corner;
        if ((s16)corner != -1) {
            u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            if ((nm::view::StepContextView(step).controls_held() & 0xF00u) == *P<u16>(nm::addr::corner_stick_bits + (u32)((s32)nm::view::WrestlerView(w).corner() * 2)) &&
                game::group_free_of_blocking_states(nm_arg<P<void>>((s32)w)) != 0) {
                if ((nm::view::StepContextView(step).controls_pressed() & 4u) != 0u) {
                    s32 tb_move = native::gcf_pick_turnbuckle_move(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
                    if (tb_move != 0) {
                        nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).move_index() = (s16)tb_move;
                        native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xA);
                        return 1;
                    }
                }

                u32 s2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                if ((nm::view::MatchInfoView(nm::view::WrestlerView(s2).match_info()).move_bits() & 0x4000) != 0 &&
                    (nm::view::StepContextView(step).controls_pressed() & 0x8000u) != 0u) {
                    u32 tgt = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
                    if ((nm::view::WrestlerView(tgt).area_bits() & 1u) != 0u && (nm::view::WrestlerView(tgt).flags_80() & 8u) != 0u) {
                        native::cfg_release_held_object((s32)s2, 0);
                        native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0x74);
                        return 1;
                    }
                }

                if (nm::view::StepContextView(step).taunt_input() != 0) {
                    u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    if ((nm::view::WrestlerView(w2).control_flags() & 1u) == 0u) {
                        s32 st = ((nm::view::WrestlerView(w2).held_flags() & 1u) != 0u) ? 0x1B : 0x1C;
                        native::wh_change_state((s32)w2, st);
                        return 1;
                    }
                }
            }
        }
    }

    // Apron case.
    u32 w = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    if ((nm::view::WrestlerView(w).area_bits() & 2u) != 0u && (nm::view::StepContextView(step).controls_pressed() & 4u) != 0u) {
        s32 tb_move = native::gcf_pick_turnbuckle_move((s32)w, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)));
        if (tb_move != 0) {
            u32 s3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            u16 climb_mask = *P<u16>(nm::addr::apron_turnbuckle_climb_masks + (u32)(nm::view::WrestlerView(s3).zone_index() * 2));
            if ((nm::view::StepContextView(step).controls_held() & (nm::view::WrestlerView(s3).apron_stick_bits() & climb_mask)) != 0u) {
                nm::view::WrestlerView(s3).flags_8a() = (u16)(nm::view::WrestlerView(s3).flags_8a() & 0xFFFBu);
                u32 s4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                s32 dir = native::ctrl_apron_stick_direction((s32)s4, (s32)nm::view::WrestlerView(s4).apron_stick_bits());
                if (dir == 1) {
                    u32 s5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    nm::view::WrestlerView(s5).flags_8a() = (u16)(nm::view::WrestlerView(s5).flags_8a() | 4u);
                    u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    nm::view::WrestlerView(w2).corner() = (s16)((nm::view::WrestlerView(w2).zone_index() - 1) & 3);
                } else {
                    u32 w2 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                    nm::view::WrestlerView(w2).corner() = (s16)nm::view::WrestlerView(w2).zone_index();
                }
                if (game::group_free_of_blocking_states(nm_arg<P<void>>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a))) == 0) {
                    return 0;
                }
                nm::view::WrestlerView(nm::view::StepContextView(step.a).his_record()).move_index() = (s16)tb_move;
                native::wh_change_state(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a), 0xA);
                return 1;
            }
        }
    }
    return 0;
}

// func_8003B978 (pfs_get_id)
// Controller pak: reads and validates the ID block, repairing it from the backup
// copies or rebuilding it when the checksums or device flag are wrong (0xB if it
// cannot be made valid), then fills in the pak's layout fields (banks, inode and
// directory table positions) and reads the label page. Returns 0 or an error code.
static inline u16 gam_be16(const u8* p) {
    return static_cast<u16>((static_cast<u16>(p[0]) << 8) | p[1]);
}

static inline void gam_put_be16(u8* p, u16 v) {
    p[0] = static_cast<u8>(v >> 8);
    p[1] = static_cast<u8>(v & 0xFFu);
}

static inline void gam_put_be32(u8* p, u32 v) {
    p[0] = static_cast<u8>(v >> 24);
    p[1] = static_cast<u8>(v >> 16);
    p[2] = static_cast<u8>(v >> 8);
    p[3] = static_cast<u8>(v & 0xFFu);
}

static s32 gam_pfs_check_pack_id_host(P<void> pfs, u8 id[0x20]) {
    if (nm::view::OSPfsView(pfs).activebank() != 0u) {
        s32 err = native::qcs_pfs_select_bank((s32)pfs.a, 0);
        if (err != 0) {
            return err;
        }
    }

    static const u16 kPages[4] = {1u, 3u, 4u, 6u};
    s32 matched = 1;
    while (matched < 4) {
        s32 status = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), (s32)kPages[matched], id);
        if (status != 0) {
            return status;
        }

        u16 sum = 0u;
        u16 inv_sum = 0u;
        for (u32 off = 0u; off < 0x1Cu; off += 2u) {
            u16 w = gam_be16(id + off);
            sum = (u16)(sum + w);
            inv_sum = (u16)(inv_sum + (u16)~w);
        }

        if (gam_be16(id + 0x1C) == sum && gam_be16(id + 0x1E) == inv_sum) {
            break;
        }
        matched += 1;
    }

    if (matched == 4) {
        return 0xA;
    }

    for (s32 i = 0; i < 4; ++i) {
        if (i != matched) {
            s32 err = native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), (s32)kPages[i], id, 1);
            if (err != 0) {
                return err;
            }
        }
    }
    return 0;
}

static s32 gam_pfs_repair_pack_id_host(P<void> pfs, const u8 old_id[0x20], u8 new_id[0x20]) {
    u8 block_buf[0x20];
    u8 buffer[0x20];
    static constexpr u16 kIdPages[4] = {1u, 3u, 4u, 6u};

    u16 dev_id = gam_be16(old_id + 0x18);
    u8 ver = old_id[0x1B];
    u8 serial_copy[0x10];
    for (u32 off = 0u; off < 0x10u; ++off) {
        serial_copy[off] = old_id[0x08u + off];
    }

    gam_put_be32(new_id + 0x00, 0xFFFFFFFFu);
    gam_put_be32(new_id + 0x04, static_cast<u32>(native::os_get_count()));
    for (u32 off = 0u; off < 0x10u; ++off) {
        new_id[0x08u + off] = serial_copy[off];
    }

    s32 status = 0;
    if (nm::view::OSPfsView(pfs).activebank() != 0u) {
        status = native::qcs_pfs_select_bank((s32)pfs.a, 0);
        if (status != 0) {
            return status;
        }
    }

    s32 i = 0;
    for (;;) {
        status = native::qcs_pfs_select_bank((s32)pfs.a, i & 0xFF);
        if (status != 0) {
            return status;
        }
        status = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0, block_buf);
        if (status != 0) {
            return status;
        }
        block_buf[0] = (u8)(i | 0x80);
        for (u32 off = 1u; off < 0x20u; ++off) {
            block_buf[off] = (u8)(~block_buf[off]);
        }
        status = native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0, block_buf, 0);
        if (status != 0) {
            return status;
        }
        status = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0, buffer);
        if (status != 0) {
            return status;
        }
        s32 j = 0;
        while (j < 0x20 && buffer[j] == block_buf[j]) {
            j += 1;
        }
        if (j != 0x20) {
            break;
        }
        if (i > 0) {
            status = native::qcs_pfs_select_bank((s32)pfs.a, 0);
            if (status != 0) {
                return status;
            }
            status = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 0, block_buf);
            if (status != 0) {
                return status;
            }
            if (block_buf[0] != 0x80u) {
                break;
            }
        }
        i += 1;
        if (i >= 0x3E) {
            break;
        }
    }

    if (nm::view::OSPfsView(pfs).activebank() != 0u) {
        status = native::qcs_pfs_select_bank((s32)pfs.a, 0);
        if (status != 0) {
            return status;
        }
    }

    new_id[0x1A] = static_cast<u8>(static_cast<s8>(i));
    gam_put_be16(new_id + 0x18, static_cast<u16>(((i > 0) ? 1 : 0) | (dev_id & 0xFFFE)));
    new_id[0x1B] = ver;
    u16 csum = 0u;
    u16 inv_csum = 0u;
    for (u32 off = 0u; off < 0x1Cu; off += 2u) {
        u32 word = gam_be16(new_id + off);
        csum = static_cast<u16>(csum + word);
        inv_csum = static_cast<u16>(inv_csum + ~word);
    }
    gam_put_be16(new_id + 0x1C, csum);
    gam_put_be16(new_id + 0x1E, inv_csum);

    for (s32 k = 0; k < 4; ++k) {
        status = native::gcf_cont_ram_write_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), (s32)kIdPages[k], new_id, 1);
        if (status != 0) {
            return status;
        }
    }

    status = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 1, block_buf);
    if (status != 0) {
        return status;
    }
    for (u32 off = 0u; off < 0x20u; ++off) {
        if (block_buf[off] != new_id[off]) {
            return 0xB;
        }
    }
    return 0;
}

s32 gam_pfs_get_id(P<void> pfs) {
    u8 buf[0x20];
    u8 repair[0x20];

    if (nm::view::OSPfsView(pfs).activebank() != 0u) {
        s32 err = native::qcs_pfs_select_bank((s32)pfs.a, 0);
        if (err != 0) {
            return err;
        }
    }

    s32 err = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 1, buf);
    if (err != 0) {
        return err;
    }

    u16 sum = 0u;
    u16 inv_sum = 0u;
    for (u32 off = 0u; off < 0x1Cu; off += 2u) {
        u16 w = gam_be16(buf + off);
        sum = (u16)(sum + w);
        inv_sum = (u16)(inv_sum + (u16)~w);
    }

    u8* id_ptr = buf;
    if (gam_be16(buf + 0x1C) != sum || gam_be16(buf + 0x1E) != inv_sum) {
        s32 chk = gam_pfs_check_pack_id_host(pfs, id_ptr);
        if (chk == 0xA) {
            const u8* old_ptr = id_ptr;
            id_ptr = repair;
            s32 rep = gam_pfs_repair_pack_id_host(pfs, old_ptr, id_ptr);
            if (rep != 0) {
                return rep;
            }
        } else if (chk != 0) {
            return chk;
        }
    }

    if ((gam_be16(id_ptr + 0x18) & 1u) == 0u) {
        const u8* old_ptr = id_ptr;
        id_ptr = repair;
        s32 rep = gam_pfs_repair_pack_id_host(pfs, old_ptr, id_ptr);
        if (rep != 0) {
            return rep;
        }
        if ((gam_be16(repair + 0x18) & 1u) == 0u) {
            return 0xB;
        }
    }

    for (u32 off = 0u; off < 0x20u; ++off) {
        *P<u8>(pfs.a + 0xCu + off) = id_ptr[off];
    }
    s32 queue2 = static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a);
    s32 chan2 = nm::view::OSPfsView(pfs).channel();
    nm::view::OSPfsView(pfs).version() = id_ptr[0x1B];
    u8 bank_cnt = id_ptr[0x1A];
    nm::view::OSPfsView(pfs).dir_size() = 0x10;
    nm::view::OSPfsView(pfs).inode_table() = 8;
    nm::view::OSPfsView(pfs).banks() = bank_cnt;
    s32 banks = nm::view::OSPfsView(pfs).banks();
    nm::view::OSPfsView(pfs).inode_start_page() = ((s32)bank_cnt * 2) + 3;
    s32 banks2 = nm::view::OSPfsView(pfs).banks();
    s32 minode = (banks + 1) * 8;
    nm::view::OSPfsView(pfs).minode_table() = minode;
    nm::view::OSPfsView(pfs).dir_table() = minode + (banks2 * 8);

    s32 status2 = native::gcf_cont_ram_read(queue2, chan2, 7, (s32)(pfs.a + 0x2Cu));
    return status2 & -(status2 != 0 ? 1 : 0);
}

// func_8011CFD8 (preview_part_state)
// Editor: reads the preview model's current part state and returns the flag byte
// for the given part kind, also loading that part's one or two palette indexes into
// the editor's palette variables. The colour ramp table is filled from the palette
// file on first use. Returns 0 for kinds with no state.
s32 gam_preview_part_state(P<void> editor, s32 kind) {
    nm::SlotPartState state{};

    native::hfs_copy_slot_part_state_native(0, state);
    u32 flags = 0u;

    switch (kind) {
    case 4:
        flags = 1u;
        break;
    case 7: {
        u32 actor = nm::view::EditorStateView(editor).actors();
        if (nm::view::WrestlerView(actor).body_part_flag() != 0 || nm::view::WrestlerView(actor).body_part_flag_c4() != 0) {
            flags = 1u;
        }
        break;
    }
    case 10:
        nm::part_palette_a() = state.palettes[14];
        flags = state.flags[10];
        break;
    case 11:
        flags = state.flags[0];
        nm::part_palette_a() = state.palettes[0];
        nm::part_palette_b() = state.palettes[1];
        break;
    case 12:
        flags = state.flags[1];
        nm::part_palette_a() = state.palettes[2];
        nm::part_palette_b() = state.palettes[3];
        break;
    case 14:
        nm::part_palette_a() = state.palettes[8];
        flags = state.flags[4];
        break;
    case 15:
        nm::part_palette_a() = state.palettes[11];
        flags = state.flags[7];
        break;
    case 16:
        nm::part_palette_a() = state.palettes[9];
        nm::part_palette_b() = state.palettes[10];
        flags = (u32)state.flags[5] | ((u32)state.flags[6] * 2u);
        break;
    case 17:
        nm::part_palette_a() = state.palettes[12];
        nm::part_palette_b() = state.palettes[13];
        flags = (u32)state.flags[8] | ((u32)state.flags[9] * 2u);
        break;
    case 18:
        flags = state.flags[3];
        nm::part_palette_a() = state.palettes[6];
        nm::part_palette_b() = state.palettes[7];
        break;
    case 19:
        flags = state.flags[2];
        nm::part_palette_a() = state.palettes[4];
        nm::part_palette_b() = state.palettes[5];
        break;
    default:
        return 0;
    }

    if (nm::part_palette_a_1() == 0u) {
        u32 base = (u32)native::qcs_load_page_text_file(0x10F5);
        u32 src = base + 0x28u;
        u32 dst_a = nm::addr::part_palette_a_1;
        u32 dst_b = nm::addr::part_palette_a_1 + 0x40u;
        for (s32 i = 1; i < 0x20; ++i) {
            u16 val = *P<u16>(src);
            *P<u16>(dst_a) = val;
            *P<u16>(dst_b) = val;
            src += 0x20u;
            dst_a += 2u;
            dst_b += 2u;
        }
    }
    return (s32)(flags & 0xFFu);
}

// func_801227A4 (roll_move_aftermath)
// After a move connects, rolls for its aftermath on the man: a bleeding/knockout
// style result (bit 2, only under rule 0x800 for moves that allow it) and a dazed
// result (bit 1), with extra bits for the circumstances. If either roll succeeds
// the bits are stored and the man goes to state 0x2E or 0x2F. Returns 1 in that case.
s32 gam_roll_move_aftermath(P<void> mover, P<void> attacker, P<void> man, s32 kind) {
    s32 rules = nm::match_rules();
    s32 aftermath = 0;

    u32 move_id_addr = nm::addr::slot_moveset_move_ids +
        (u32)((s32)nm::view::WrestlerView(mover).move_owner() * 0x448) +
        (u32)((s32)nm::view::WrestlerView(mover).move_index() * 2);
    nm::view::WrestlerView(man).move_value() = *P<u16>(move_id_addr);

    if ((rules & 0x800) != 0 &&
        *P<s8>(static_cast<u32>(P<void>(nm::view::WrestlerView(mover.a).move_record()).a) + 9u) != 0 &&
        static_cast<s8>(static_cast<u8>(nm::view::AbilityProfileView(nm::view::WrestlerView(man.a).match_info()).style_2())) != 0) {
        s16 man_slot = nm::view::WrestlerView(man).slot();
        if (nm::view::WrestlerView(attacker).partner_slot_c() != (s32)man_slot && nm::view::WrestlerView(attacker).slot() != man_slot &&
            native::gla_roll_chance_by_kind((s32)attacker.a, P<void>((s32)man.a), 4) != 0) {
            if ((nm::match_rules() & 0x1000) != 0) {
                u8 atk_cf = nm::view::WrestlerView(attacker).control_flags();
                u8 man_cf = nm::view::WrestlerView(man).control_flags();
                if ((atk_cf & man_cf & 0x10u) != 0u || ((atk_cf & 4u) != 0u && (man_cf & 0x10u) != 0u)) {
                    aftermath = ((nm::match_flags() & 0x80000) == 0) ? 0x82 : 2;
                } else if ((man_cf & 0x10u) == 0u && (nm::view::WrestlerView(man).look_bits() & 2u) == 0u) {
                    aftermath = 2;
                }
            } else if ((nm::view::WrestlerView(man).look_bits() & 2u) == 0u) {
                aftermath = 2;
            }
        }
    }

    if (*P<s8>(static_cast<u32>(P<void>(nm::view::WrestlerView(mover.a).move_record()).a) + 0xAu) != 0 &&
        (nm::view::WrestlerView(man).area_bits() & 2u) == 0u &&
        (nm::view::WrestlerView(man).meter_flags() & 4u) == 0u &&
        native::gla_roll_chance_by_kind((s32)attacker.a, P<void>((s32)man.a), 5) != 0) {
        aftermath |= 1;
        if ((nm::view::WrestlerView(attacker).meter_flags() & 4u) != 0u) {
            aftermath |= 0x20;
        }
        s32 rules2 = nm::match_rules();
        s16 man_slot = nm::view::WrestlerView(man).slot();
        if ((rules2 & 1) == 0 ||
            (nm::match_flags() & 0x80000) != 0 ||
            ((nm::view::WrestlerView(man).area_bits() & 0x3C4u) != 0u && (rules2 & 0x4000) == 0) ||
            (nm::view::WrestlerView(attacker).control_flags() & nm::view::WrestlerView(man).control_flags() & 0x10u) == 0u ||
            nm::view::WrestlerView(attacker).partner_slot_c() == (s32)man_slot ||
            nm::view::WrestlerView(attacker).slot() == man_slot) {
            aftermath |= 0x40;
        }
    }

    // Something was rolled: add the pose details for the calling context and switch state.
    if ((aftermath & 3) != 0) {
        if (kind == 0) {
            if (nm::view::WrestlerView(man).state() == 0x18) {
                aftermath |= 4;
            }
        } else if (kind == 1) {
            aftermath |= 8;
        } else if (kind == 2) {
            u8 ep = nm::view::WrestlerView(man).end_pose();
            nm::view::WrestlerView(man).ended_pose() = ep;
            if ((s32)(s8)ep >= 0x14) {
                aftermath |= 8;
                u16 f8a = nm::view::WrestlerView(man).flags_8a();
                nm::view::WrestlerView(man).flags_8a() = ((ep & 1u) != 0u) ? (u16)(f8a | 1u) : (u16)(f8a & 0xFFFEu);
            }
        }
        nm::view::WrestlerView(man).aftermath_bits() = (s16)aftermath;
        s32 next_state = ((aftermath & 2) != 0) ? 0x2F : 0x2E;
        native::wh_change_state_letting_go((s32)man.a, next_state);
        return 1;
    }
    return 0;
}

// func_800DC3C0 (draw_menu_picture_at)
// Draws a menu picture at (x, y), scaled by `scale` (0x100 = full size; width also
// corrected for the 480-wide screen unless flag 0x20 asks for unscaled drawing).
// Flags 0x800/0x100 centre or right-align horizontally and 0x400/0x200 centre or
// bottom-align vertically. Loads the palette for 4- and 8-bit pictures and draws
// the image in tiles.
void gam_draw_menu_picture_at(P<P<void>> display_list, s32 text, s32 x, s32 y, s32 scale, s32 flags) {
    s32 left = x;
    s32 top = y;
    u32 gfx = *P<u32>(display_list.a);

    const nm::PictureData pd = native::menu_text_picture_data_native(text);
    if (pd.picture == 0) {
        return;
    }

    s32 scale_s16 = (s32)(s16)scale;
    if (scale_s16 == 0) {
        return;
    }

    u32 p = static_cast<u32>(pd.picture);
    u32 draw_w = 0u;
    if ((flags & 0x20) != 0) {
        draw_w = nm::view::PictureFileView(p).width();
    } else {
        s32 sw = (s32)nm::view::PictureFileView(p).width() * scale_s16;
        if (sw < 0) {
            sw += 0xFF;
        }
        draw_w = (u32)(((sw >> 8) * 0x1E0) / 320);
    }

    s32 sh = (s32)nm::view::PictureFileView(p).height() * scale_s16;
    if (sh < 0) {
        sh += 0xFF;
    }
    s32 draw_h = sh >> 8;

    if ((flags & 0x800) != 0) {
        left -= (s32)(draw_w + (draw_w >> 31)) >> 1;
    } else if ((flags & 0x100) != 0) {
        left -= (s32)draw_w;
    }

    if ((flags & 0x400) != 0) {
        top -= (s32)(draw_h + (s32)((u32)draw_h >> 31)) >> 1;
    } else if ((flags & 0x200) != 0) {
        top -= draw_h;
    }

    // Draw-state set-up and palette load.
    u32 cmd = gfx;
    nm::view::GfxView(cmd)[0].w0() = (s32)0xDE000000u;
    nm::view::GfxView(cmd)[0].w1() = 0x000F3780;
    gfx = cmd + 8u;

    u8 bits = nm::view::PictureFileView(p).bits();
    if (bits == 4u || bits == 8u) {
        s32 tlut_cmd = (bits == 4u) ? 0x07030000 : 0x073F0000;
        nm::view::GfxView(cmd)[1].w0() = (s32)0xFD100000u;
        nm::view::GfxView(cmd)[1].w1() = pd.palette - (s32)kAddrKseg0;
        nm::view::GfxView(cmd)[2].w0() = (s32)0xE8000000u;
        nm::view::GfxView(cmd)[2].w1() = 0;
        nm::view::GfxView(cmd)[3].w0() = (s32)0xF5000100u;
        nm::view::GfxView(cmd)[3].w1() = 0x07000000;
        nm::view::GfxView(cmd)[4].w0() = (s32)0xE6000000u;
        nm::view::GfxView(cmd)[4].w1() = 0;
        nm::view::GfxView(cmd)[5].w0() = (s32)0xF0000000u;
        nm::view::GfxView(cmd)[5].w1() = tlut_cmd | 0xC000;
        nm::view::GfxView(cmd)[6].w0() = (s32)0xE7000000u;
        nm::view::GfxView(cmd)[6].w1() = 0;
        gfx = cmd + 0x38u;
    }

    if ((flags & 0x20) != 0) {
        nm::view::Span2iView(gfx).start() = (s32)0xE3000C00u;
        nm::view::Span2iView(gfx).end() = 0;
        gfx += 8u;
        native::htm_draw_image_in_tiles_dl(gfx, pd.pixels, ((nm::view::PictureFileView(p).bits() == 8u) ? 1 : 0), (s32)(s16)left, (s32)(s16)top, (s32)nm::view::PictureFileView(p).width(), (s32)nm::view::PictureFileView(p).height(), (s32)nm::view::PictureFileView(p).width(), (s32)nm::view::PictureFileView(p).height());
    } else {
        nm::view::Span2iView(gfx).start() = (s32)0xE3000C00u;
        nm::view::Span2iView(gfx).end() = 0x80000;
        gfx += 8u;
        native::rom_draw_image_in_tiles_scaled_dl(gfx, pd.pixels, ((nm::view::PictureFileView(p).bits() == 8u) ? 1 : 0), (s32)(s16)left, (s32)(s16)top, (s32)nm::view::PictureFileView(p).width(), (s32)nm::view::PictureFileView(p).height(), (s32)draw_w, draw_h, (s32)nm::view::PictureFileView(p).width());
    }

    *P<u32>(display_list.a) = gfx;
}

// func_800F5E5C (ai_choose_at_target_in_two_man_move)
// AI: what to do when the target is tied up in a two-man move with someone else
// (target flags 0x40/0x80). Nothing if the target and the third man both still have
// stamina 0x40 or more. If the target is the one applying the move the AI breaks it
// up; otherwise it moves according to where the target is: re-enter or leave the
// ring, close in or grapple (0x44 / 6), or run in (0x28). Returns 1 if a plan was set.
s32 gam_ai_choose_at_target_in_two_man_move(void) {
    s32 slot_count = nm_slot_count();
    u32 other = nm::ref<u32>(nm::addr::ai_target_now);
    if ((nm::view::WrestlerView(other).flags_80() & 0xC0u) == 0u) {
        return 0;
    }

    s32 partner_slot = 0;
    u32 own = nm::ref<u32>(nm::addr::ai_wrestler_now);
    const auto wrestlers = nm::view::WrestlerView(nm::first_wrestler());
    s32 slot = 0;
    do {
        const auto w = wrestlers[slot];
        if (w.superstar_s() != -1) {
            s16 s = w.slot();
            if (s != nm::view::WrestlerView(own).slot() && s != nm::view::WrestlerView(other).slot()) {
                partner_slot = slot;
                break;
            }
        }
        slot += 1;
    } while (slot < slot_count);

    u32 target = nm::ref<u32>(nm::addr::ai_target_now);
    if (nm::view::WrestlerView(target).stamina() >= 0x40 &&
        nm::view::WrestlerView((u32)nm::first_wrestler() + (u32)(partner_slot * 0x358)).stamina() >= 0x40) {
        return 0;
    }

    if ((nm::view::WrestlerView(target).flags_80() & 0x80u) != 0u) {
        s32 st = nm::view::WrestlerView(target).state();
        if (st != 0x80 && st != 0x82) {
            native::ai_press_c_right_when_free();
            return 1;
        }
        return 0;
    }

    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    u32 place_code = (u32)native::ai_place_quadrant_code((s32)nm::view::WrestlerView(target).area_bits(), (s32)nm::view::AiRecordView(ai).target_corner(), (s32)nm::view::AiRecordView(ai).target_vector_quadrant());
    switch (place_code) {
    case 1u: {
        u16 tgt_area = nm::view::WrestlerView(nm::ai_target_now()).area_bits();
        if ((tgt_area & 1u) != 0u) {
            s32 plan = ((nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits() & 4u) != 0u) ? 0x22 : 0x21;
            native::ai_set_plan(plan);
            return 1;
        }
        if ((nm::match_rules() & 0x4000) != 0 && (tgt_area & 4u) != 0u) {
            u32 self = nm::ref<u32>(nm::addr::ai_wrestler_now);
            u16 own_area = nm::view::WrestlerView(self).area_bits();
            s32 plan = 0x22;
            if ((own_area & 1u) != 0u) {
                plan = 0x24;
            } else if ((own_area & 2u) != 0u) {
                s32 opp_q = (s32)(s16)(static_cast<u16>(nm::view::AiRecordView(nm::ai_record_now()).target_vector_quadrant()) ^ 2u);
                plan = (opp_q == nm::view::WrestlerView(self).zone_index()) ? 0x21 : 0x23;
            }
            native::ai_set_plan(plan);
            return 1;
        }
        return 0;
    }
    case 2u:
    case 3u: {
        s32 plan = (nm::f64_170_10() < (f64)nm::view::AiRecordView(nm::ai_record_now()).target_distance()) ? 0x44 : 6;
        native::ai_set_plan(plan);
        return 1;
    }
    case 4u:
        native::ai_set_plan(0x28);
        return 1;
    default:
        return 0;
    }
}

// func_800FEB14 (ai_plan_8_lift_then_l)
// AI plan 8 (lift a downed target, then press L): walks into reach while the target
// stays down, checks the place allows it, follows the AI wrestler's own situation
// through the lift, and finally presses button 0x20 before clearing the plan.
void gam_ai_plan_8_lift_then_l(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 tgt_sit = nm::view::AiRecordView(ai).target_situation();
    if (tgt_sit != 0xF) {
        native::ai_set_plan(0);
        return;
    }

    u32 step = static_cast<u32>(nm::view::AiRecordView(ai).plan_step());
    s32 step4 = (s32)(step * 4u);
    if (step >= 5u) {
        return;
    }

    switch (step) {
    case 0u: {
        u32 ai3 = nm::ref<u32>(nm::addr::ai_record_now);
        f32 dist = nm::view::AiRecordView(ai3).target_distance();
        f32 reach = nm::view::AiRecordView(ai3).reach_distance();
        nm::view::AiRecordView(ai3).follow_up_plan() = 0;
        if (reach < dist) {
            s32 btns = native::ctrl_ai_dpad_toward_target();
            nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = (s16)btns;
        } else {
            s32 next_step = nm::view::AiRecordView(ai3).plan_step() + 1;
            nm::view::AiRecordView(ai3).plan_step() = next_step;
        }
        break;
    }
    case 1u: {
        u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 plan = nm::view::AiRecordView(ai2).plan();
        bool ok = (plan != 8);
        if (!ok) {
            u16 pb = nm::view::AiRecordView(ai2).place_bits();
            s32 pb0 = (s32)(pb & 1u);
            if (pb0 != 0) {
                ok = true;
            } else {
                s32 mr_bit = nm::match_rules() & 0x4000;
                if (mr_bit != 0) {
                    ok = true;
                }
            }
        }
        if (ok) {
            u32 ai_now = nm::ref<u32>(nm::addr::ai_record_now);
            nm::view::AiRecordView(ai_now).plan_step() = 4;
        } else {
            native::ai_set_plan(0);
        }
        break;
    }
    case 2u: {
        u32 ai5 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(ai5).own_situation();
        if (own_sit != 0x35) {
            native::ai_set_plan(0);
            break;
        }
        s32 next_step = nm::view::AiRecordView(ai5).plan_step() + 1;
        nm::view::AiRecordView(ai5).plan_step() = next_step;
        break;
    }
    case 3u: {
        u32 ai5 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 own_sit = nm::view::AiRecordView(ai5).own_situation();
        s32 below_48 = (own_sit < 0x30) ? 1 : 0;
        if (own_sit == 0x2F) {
        } else if (below_48 != 0) {
            if (own_sit != 1) {
                native::ai_set_plan(0);
            } else {
                s32 next_step = nm::view::AiRecordView(ai5).plan_step() + 1;
                nm::view::AiRecordView(ai5).plan_step() = next_step;
            }
        } else {
            if (own_sit != 0x35) {
                native::ai_set_plan(0);
            }
        }
        break;
    }
    case 4u: {
        u32 ai4 = nm::ref<u32>(nm::addr::ai_record_now);
        nm::view::AiRecordView(ai4).buttons_held() = 0x20;
        native::ai_set_plan(0);
        break;
    }
    default:
        break;
    }
}

// func_80107668 (ai_plan_72_walk_by_quadrant)
// AI plan 72 (walk round the outside by quadrant): chooses a stick direction each
// frame from which side of the ring the wrestler is on, heading for the side his
// slot belongs to (slot 2 one way, other slots the other) and ending the plan when
// he reaches it.
void gam_ai_plan_72_walk_by_quadrant(void) {
    s16 slot = nm::view::WrestlerView(nm::ai_wrestler_now()).slot();

    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s16 vec_q = nm::view::AiRecordView(ai).own_vector_quadrant();
    s32 below_2 = (vec_q < 2) ? 1 : 0;
    s32 stick_bits = 0;

    if (slot == 2) {
        if (vec_q == 0) {
            stick_bits = ((f64)nm::ai_own_x() < nm::ref<f64>(nm::addr::height_weight_value)) ? 0x400 : 0x200;
        } else if (vec_q == 1) {
            stick_bits = ((f64)nm::ai_own_z() < nm::ref<f64>(nm::addr::weapon_page_saved_weapon)) ? 0x200 : 0x400;
        } else if (vec_q == 2 || vec_q == 3) {
            s16 own_q = nm::view::AiRecordView(ai).own_quadrant();
            stick_bits = (vec_q == 2) ? 0x200 : 0x400;
            if (own_q == 2) {
                native::ai_set_plan(0);
            }
        } else {
            native::ai_set_plan(0);
            return;
        }
    } else {
        if (vec_q == 0 || vec_q == 1) {
            s16 own_q = nm::view::AiRecordView(ai).own_quadrant();
            stick_bits = (vec_q == 0) ? 0x100 : 0x800;
            if (own_q == 0) {
                native::ai_set_plan(0);
            }
        } else if (vec_q == 2) {
            stick_bits = (nm::ai_plan_72_x_f64_330() < (f64)nm::ai_own_x()) ? 0x800 : 0x100;
        } else if (vec_q == 3) {
            stick_bits = (nm::ref<f64>(nm::addr::part_option_rows_group) < (f64)nm::ai_own_z()) ? 0x100 : 0x800;
        } else {
            native::ai_set_plan(0);
            return;
        }
    }

    u32 ai3 = nm::ref<u32>(nm::addr::ai_record_now);
    nm::view::AiRecordView(ai3).buttons_held() = (s16)stick_bits;
}

// func_8010BE00 (ai_plan_123_to_cage_wall)
// AI plan 123 (go to the cage wall): step 0 walks along the side until lined up
// with the middle of the target's side; step 1 pushes towards that side holding
// C-right to start climbing, and drops the plan if that does not lead to state 0xC8.
void gam_ai_plan_123_to_cage_wall(void) {
    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();

    if (plan_step == 0) {
        u32 self = nm::ref<u32>(nm::addr::ai_wrestler_now);
        s32 state = nm::view::WrestlerView(self).state();
        if (state != 1) {
            native::ai_set_plan(0);
            return;
        }

        u32 target = nm::ref<u32>(nm::addr::ai_target_now);
        s32 bq = nm::view::WrestlerView(target).body_quadrant();
        s32 bq_below_2 = (bq < 2) ? 1 : 0;

        bool advance_step = false;
        if (bq == 0 || bq == 2) {
            f64 own_x = (f64)nm::ai_own_x();
            if (nm::ref<f64>(nm::addr::move_choice_settle) < own_x) {
                nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x200;
            } else {
                if (own_x < nm::ref<f64>(nm::addr::move_slots_chosen_slot)) {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x100;
                } else {
                    advance_step = true;
                }
            }
        } else if (bq == 1 || bq == 3) {
            f64 own_z = (f64)nm::ai_own_z();
            if (nm::ai_plan_123_f64_180_2() < own_z) {
                nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x400;
            } else {
                if (own_z < nm::f64_minus_180_2()) {
                    nm::view::AiRecordView(nm::ai_record_now()).buttons_held() = 0x800;
                } else {
                    advance_step = true;
                }
            }
        } else if (bq >= 2) {
        }

        if (advance_step) {
            u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
            s32 next_step = nm::view::AiRecordView(ai2).plan_step() + 1;
            nm::view::AiRecordView(ai2).plan_step() = next_step;
        }
        return;
    }

    if (plan_step == 1) {
        s32 state = nm::view::WrestlerView(nm::ai_wrestler_now()).state();
        if (state == 1) {
            u32 target = nm::ref<u32>(nm::addr::ai_target_now);
            nm::view::AiRecordView(ai).buttons_pressed() = 1;
            s32 btns = (s32)*P<u16>(nm::addr::side_stick_bits + (u32)(nm::view::WrestlerView(target).body_quadrant() * 2)) | 1;
            nm::view::AiRecordView(ai).buttons_held() = (s16)btns;
        } else if (state != 0xC8) {
            native::ai_set_plan(0);
        }
    }
}

// func_80143A34 (wrestler_state_145_pick_up_object)
// Wrestler state 145 (picking up an object): bends down with a short slide; during
// the pick-up window looks for an object within 100 units, takes it and plays the
// lift animation for that weapon kind. Ends when the animation finishes.
void gam_wrestler_state_145_pick_up_object(P<void> step) {
    u32 self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(self).phase();
    s32 phase_below_2 = (phase < 2) ? 1 : 0;

    if (phase == 0 || phase == 1) {
        if (phase == 0) {
            native::ama_start_animation((s32)self, 0x2E7D, 2);
            u32 s4 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            nm::view::WrestlerView(s4).window_start_frame() = (u8)((s32)nm::view::WrestlerView(s4).window_start_frame() - 1);
            u32 s5 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_we = (s32)nm::view::WrestlerView(s5).window_end_frame() + 1;
            nm::view::WrestlerView(s5).window_end_frame() = (u8)next_we;
            s32 s6 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            native::glc2_start_placement_slide(s6, 0, 0);
            u32 s7 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(s7).phase() + 1;
            nm::view::WrestlerView(s7).phase() = next_phase;
            self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        } else {
        }

        if (native::chs_step_timed_slide((s32)self, 0) != 0) {
            u32 s8 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
            s32 next_phase = nm::view::WrestlerView(s8).phase() + 1;
            nm::view::WrestlerView(s8).phase() = next_phase;
        }
        return;
    }

    if (phase_below_2 == 0) {
        if (phase == 2) {
            s16 af = nm::view::WrestlerView(self).anim_frame();
            s32 before_start = ((s32)af < (s32)nm::view::WrestlerView(self).window_start_frame()) ? 1 : 0;
            if (before_start == 0) {
                u8 we = nm::view::WrestlerView(self).window_end_frame();
                s32 past_end = ((s32)we < (s32)af) ? 1 : 0;
                if (past_end == 0) {
                    s32 obj = native::ssd_find_object_to_pick_up((s32)(self + 0x1ECu), 100.0f);
                    if (obj != -1) {
                        u32 s1 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                        nm::view::WrestlerView(s1).ladder() = obj;
                        native::rom_give_wrestler_object(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 8);
                        s32 wk = native::pmc_held_weapon_kind(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)));
                        s32 s2 = static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                        native::ama_start_animation(s2, wk + 0x30B2, 3);
                        u32 s3 = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
                        s32 next_phase = nm::view::WrestlerView(s3).phase() + 1;
                        nm::view::WrestlerView(s3).phase() = next_phase;
                    }
                }
            }
            native::maf_on_animation_ending((s32)step.a, 0);
        } else {
            if (phase == 3) {
                native::maf_on_animation_ending((s32)step.a, 0);
            }
        }
    }
}

// func_8010E3F4 (ai_unreferenced_go_to_next_man_step)
// AI step (not referenced by any plan table): in matches with flag 0x4000, when the
// target is flagged out, runs towards another wrestler who is still in and switches
// to plan 0x77 on arrival. Drops the plan if no such wrestler exists.
void gam_ai_unreferenced_go_to_next_man_step(void) {
    s32 count_in_gp = nm_slot_count();
    s32 other_man = 0;
    s32 mf_bit14 = nm::match_flags() & 0x4000;

    if (mf_bit14 != 0) {
        s32 tgt_bit0 = (s32)(nm::view::WrestlerView(nm::ai_target_now()).match_flags() & 1u);
        if (tgt_bit0 != 0) {
            s32 self = nm::ref<s32>(nm::addr::ai_wrestler_now);
            s32 cur = nm::first_wrestler();
            s32 i = 0;
            for (;;) {
                i += 1;
                if (cur != self) {
                    s32 cur_bit0 = (s32)(nm::view::WrestlerView((u32)cur).match_flags() & 1u);
                    if (cur_bit0 == 0) {
                        other_man = cur;
                        break;
                    }
                }
                s32 more = (i < count_in_gp) ? 1 : 0;
                cur += 0x358;
                if (more == 0) {
                    break;
                }
            }
        }
    }

    if (other_man == 0) {
        native::ai_set_plan(0);
        return;
    }

    u32 ai = nm::ref<u32>(nm::addr::ai_record_now);
    s32 plan_step = nm::view::AiRecordView(ai).plan_step();
    if (plan_step == 0) {
        s32 dir = native::sh_direction_to(static_cast<s32>(nm::ref<s32>(nm::addr::ai_wrestler_now) + 0xFC), other_man + 0xFC);
        u32 ai2 = nm::ref<u32>(nm::addr::ai_record_now);
        s32 btns = (s32)*P<u16>(nm::addr::direction_stick_bits + (u32)(dir * 2)) | 4;
        nm::view::AiRecordView(ai2).buttons_held() = (s16)btns;
        nm::view::AiRecordView(ai2).plan_step() = nm::view::AiRecordView(ai2).plan_step() + 1;
    } else if (plan_step == 1) {
        s32 own_sit = nm::view::AiRecordView(ai).own_situation();
        if (own_sit != 2) {
            native::ai_set_plan(static_cast<s32>((own_sit == 4) ? 0x77 : 0));
            return;
        }
        f32 dist = native::math_distance_xz(static_cast<s32>(nm::ref<s32>(nm::addr::ai_wrestler_now) + 0xFC), other_man + 0xFC);
        if ((f64)dist < nm::ref<f64>(nm::addr::preview_anim_one_short)) {
            nm::view::AiRecordView(nm::ai_record_now()).buttons_pressed() = 0xF00;
            native::ai_set_plan(0x77);
        }
    } else {
    }
}

// func_80116AC4 (tick_match_clock)
// Advances the match clock (30 ticks per second) and draws it. Each new second the
// move tallies advance and, after ten minutes under rule 0x200, a roll may set lock
// bits 0x30. With no time limit the count-up clock is shown (wrapping at its
// display limits). With a limit the clock shows time left or elapsed (rule
// 0x80000 selects countdown); when the limit is reached the match is decided as a
// time-out (or just fades when flag 0x02000000 is set). Returns non-zero when the
// limit was reached.
s32 gam_tick_match_clock(void) {
    native::gta_tick_clock(P<void>(nm::addr::match_clock), 0x1E);
    if (nm_arg<s32>(native::gta_tick_clock(P<void>(nm::addr::match_minutes), 0x1E)) != 0) {
        native::qcs_advance_move_tallies();
        if ((nm::match_rules() & 0x200) != 0 && nm::match_minutes() >= 0xA) {
            s32 mf_bit22 = nm::match_flags() & 0x400000;
            s32 chance = 0x1F4;
            bool do_roll = true;
            if (mf_bit22 != 0) {
                u16 lock_bits = nm::match_lock_bits();
                if ((lock_bits & 0x400u) == 0u) {
                    s32 next_lock = (s32)lock_bits | 0x400;
                    nm::match_lock_bits() = (u16)next_lock;
                    chance = 0xFA;
                } else {
                    do_roll = false;
                }
            }
            if (do_roll && nm_arg<s32>(native::core_chance_in_1000(chance)) != 0) {
                nm::match_lock_bits() = (u16)(nm::match_lock_bits() | 0x30u);
            }
        }
    }

    // No time limit: count-up display only.
    s8 limit = nm::time_limit();
    if (limit == 0) {
        if (nm::match_minutes() == 0x2710) {
            native::sh_set_clock(P<void>(nm::addr::match_minutes), 0x2710, 0);
        }
        if (nm::match_clock() == 0x3C) {
            native::sh_set_clock(P<void>(nm::addr::match_clock), 0, 0);
        }
        s16 sec_lo = nm::match_clock_seconds_low_half();
        s16 clk_lo = nm::view::MatchClockRecView(nm::addr::match_clock).lo();
        game::draw_match_clock_any_count(nm_arg<s32>((s32)sec_lo), nm_arg<s32>((s32)clk_lo));
        return 0;
    }

    // Time limit: work out the displayed time, then check for expiry.
    s32 rules_bit19 = nm::match_rules() & 0x80000;
    s32 shown_sec = 0;
    s32 shown_min = 0;
    if (rules_bit19 != 0) {
        s32 lim_min = *P<s8>(nm::addr::match_time_limit_minutes + (u32)(s32)limit);
        s32 min_left = lim_min - nm::match_minutes();
        s32 rem_sec = 0x3C - nm::match_seconds();
        s32 rem_min = min_left - 1;
        if (rem_sec == 0x3C) {
            rem_sec = 0;
            rem_min = min_left;
        }
        shown_sec = (s32)(s16)rem_sec;
        shown_min = (s32)(s16)rem_min;
    } else {
        shown_sec = nm::match_seconds_low_half();
        shown_min = nm::match_minutes_low_half();
    }

    game::draw_match_clock_any_count(nm_arg<s32>(shown_sec), nm_arg<s32>(shown_min));
    s8 limit2 = nm::time_limit();
    s32 lim_min2 = *P<s8>(nm::addr::match_time_limit_minutes + (u32)(s32)limit2);
    if (nm::match_minutes() == lim_min2) {
        if ((nm::match_flags() & 0x02000000) != 0) {
            nm::match_fade_flags() = (u8)(nm::match_fade_flags() | 0x10u);
            return 1;
        }
        native::aud_play_menu_sound(1);
        return native::nm_match_decision(0x8000, 0);
    }
    return 0;
}

// Host-struct implementation of gam_place_and_draw_menu_row reading placement from `place`.
void gam_place_and_draw_menu_row_host(P<void> row, const nm::MenuRowPlacement* place, s32 flags, s32 arg3, s32 arg4) {
    u32 draw_obj = static_cast<u32>(nm::view::MenuRowView(row).draw_object());
    if (draw_obj == 0u) {
        return;
    }

    if (nm::view::MenuRowView(row).alpha() == 0u) {
        *P<u32>(draw_obj + nm::field::DrawObject::centre_y) = nm::addr::menu_row_bone_display_list;
        u32 d3 = static_cast<u32>(nm::view::MenuRowView(row).draw_object());
        nm::view::MenuDrawNodeView(d3).draw_flags() = (u8)(nm::view::MenuDrawNodeView(d3).draw_flags() | 0x80u);
        return;
    }

    *P<u32>(draw_obj + nm::field::DrawObject::centre_y) = nm::ref<u32>(nm::addr::menu_display_list);
    u32 d2 = static_cast<u32>(nm::view::MenuRowView(row).draw_object());
    nm::view::ModelPartView(d2).commands_b() = (u8)(nm::view::ModelPartView(d2).commands_b() & 0x7Fu);

    // Work out the row position for the current menu context.
    f32 scale_f = 0.0f;
    f32 pos_x = 0.0f;
    f32 pos_y = 0.0f;
    f32 pos_z = 0.0f;
    s32 mctx = native::ovl_menu_context();
    u16 mscr = static_cast<u16>(nm::menu_screen());
    s32 mscr_s = (s32)(s16)mscr;
    if (mctx == 8 && ((u32)(mscr - 0x15u) < 2u || mscr_s == 0x17 || mscr_s == 0x12 || mscr_s == 0x14)) {
        f32 w18 = place->word_18;
        scale_f = w18 * 1.0f;
        pos_x = 1.0f * (w18 + place->x + nm::f32_minus_100());
        pos_y = 1.0f * (w18 + place->y + nm::f32_150());
        pos_z = 1.0f * (w18 + place->z + nm::f32_1800());
    } else if (native::ovl_menu_context() == 2 && nm::card_page_set_up() != 0) {
        f32 w18 = place->word_18;
        scale_f = w18 * 1.0f;
        pos_x = (1.0f * w18) + place->x;
        pos_y = (1.0f * w18) + place->y;
        pos_z = (1.0f * w18) + place->z;
    } else {
        s8 b9461 = nm::menu_byte_9461();
        f32 w18 = place->word_18;
        scale_f = w18 * 1.0f;
        if (b9461 < 0) {
            pos_x = (1.0f * w18) + place->x;
            pos_y = (1.0f * w18) + place->y;
            pos_z = (1.0f * w18) + place->z;
        } else {
            s32 page_off = ((s32)(s8)((s32)b9461 % 3)) * 0xC;
            pos_x = 1.0f * (w18 + place->x + *P<f32>(nm::addr::menu_row_page_offset_x + (u32)page_off));
            pos_y = 1.0f * (w18 + place->y + *P<f32>(nm::addr::menu_row_page_offset_y + (u32)page_off));
            pos_z = 1.0f * (w18 + place->z + *P<f32>(nm::addr::menu_row_page_offset_z + (u32)page_off));
        }
    }

    u32 d4 = static_cast<u32>(nm::view::MenuRowView(row).draw_object());
    native::math_gu_position_f((s32)(d4 + 0x1Cu), nm_arg<f32>(place->angle_c), nm_arg<f32>(place->angle_10), nm_arg<f32>(place->angle_14), scale_f, pos_x, pos_y, pos_z);

    u32 bone_do = *P<u32>(static_cast<u32>(nm::view::MenuRowView(row.a).draw_object()) + 0x14u);
    nm::view::DrawObjectView(bone_do).depth_bias() = (f32)((s32)static_cast<s16>(nm::view::MenuRowView(row.a).layer()) << 10);
    if ((flags & 2) != 0) {
        u32 bone_do2 = *P<u32>(static_cast<u32>(nm::view::MenuRowView(row.a).draw_object()) + 0x14u);
        nm::view::DrawObjectView(bone_do2).depth_bias() = nm::view::DrawObjectView(bone_do2).depth_bias() - 2048.0f;
    }

    // Render mode, colours, then the row itself.
    u32 gfx = nm::ref<u32>(nm::addr::menu_display_list);
    nm::view::GfxView(gfx)[0].w0() = (s32)0xE7000000u;
    nm::view::GfxView(gfx)[0].w1() = 0;
    nm::ref<u32>(nm::addr::menu_display_list) = gfx + 8u;

    if (nm::view::MenuRowView(row).alpha() != 0xFFu || (nm::view::MenuRowDefView(nm::view::MenuRowView(row.a).def()).flags() & 0x800u) != 0u) {
        u32 g2 = nm::ref<u32>(nm::addr::menu_display_list);
        nm::view::GfxView(g2)[0].w0() = (s32)0xE200001Cu;
        nm::view::GfxView(g2)[0].w1() = 0x00504240;
        nm::view::GfxView(g2)[1].w0() = (s32)0xE2001E01u;
        nm::view::GfxView(g2)[1].w1() = 0;
        nm::ref<u32>(nm::addr::menu_display_list) = g2 + 0x10u;
    } else {
        nm::view::GfxView(gfx)[1].w0() = (s32)0xE200001Cu;
        nm::view::GfxView(gfx)[1].w1() = 0x0F0A4000;
        nm::view::GfxView(gfx)[2].w0() = (s32)0xE2001E01u;
        nm::view::GfxView(gfx)[2].w1() = 0;
        nm::ref<u32>(nm::addr::menu_display_list) = gfx + 0x18u;
    }

    u32 g3 = nm::ref<u32>(nm::addr::menu_display_list);
    nm::view::GfxView(g3)[0].w0() = (s32)0xFB000000u;
    nm::view::GfxView(g3)[0].w1() = 0xFF;
    nm::view::GfxView(g3)[1].w0() = (s32)0xFA000000u;
    nm::view::GfxView(g3)[1].w1() = (s32)nm::view::MenuRowView(row).alpha();
    nm::ref<u32>(nm::addr::menu_display_list) = g3 + 0x10u;

    native::menus_draw_row((s32)nm::addr::menu_display_list, (s32)row.a, arg3, arg4);

    u32 g4 = nm::ref<u32>(nm::addr::menu_display_list);
    nm::view::GfxView(g4).w0() = (s32)0xDF000000u;
    nm::view::GfxView(g4).w1() = 0;
    nm::ref<u32>(nm::addr::menu_display_list) = g4 + 8u;
}

// func_80107498 (place_and_draw_menu_row)
// Positions a menu row's bone from its placement record and draws the row into the
// menu display list. A fully transparent row is hidden instead. The position gets
// a per-page offset on the scrolling main menu pages and a fixed offset on some
// story-mode screens; the draw order comes from the row's layer. Translucent rows
// (or rows whose definition has flag 0x800) use the blended render mode.
void gam_place_and_draw_menu_row(P<void> row, P<void> place, s32 flags, s32 arg3, s32 arg4) {
    nm::MenuRowPlacement host_place{};
    if (static_cast<u32>(nm::view::MenuRowView(row).draw_object()) != 0u &&
        nm::view::MenuRowView(row).alpha() != 0u) {
        const nm::view::PlacementView pv(place.a);
        host_place.x = pv.x();
        host_place.y = pv.y();
        host_place.z = pv.z();
        host_place.angle_c = pv.angle_c();
        host_place.angle_10 = pv.angle_10();
        host_place.angle_14 = pv.angle_14();
        host_place.word_18 = pv.word_18();
    }
    gam_place_and_draw_menu_row_host(row, &host_place, flags, arg3, arg4);
}

// func_800E9EBC (draw_league_standings)
// Draws the league standings table as sprites: rows appear one at a time (one
// every 8 ticks). After tick 0x80 only the "marked" rows (the winner, the runner
// up, or the top places, depending on the pending request) remain and slide up into
// a compact group, and the two message lines move to their final positions.
void gam_draw_league_standings(s32 tick, s32 line1, s32 line2) {
    s32 count = nm::entrant_count();
    s32 marked = 0;
    if (count > 0) {
        s32 req = nm::save_request();
        u32 st_shift = nm::ref<u32>(nm::addr::save_state) >> 1;
        // Count the rows that stay on screen at the end.
        for (s32 row = 0; row < count; ++row) {
            u8 place = *P<u8>(nm::addr::league_standings_rows + (u32)(row * 2));
            if ((req == -1 && place == 1u) ||
                (req == -2 && place == 2u) ||
                (req >= 0 && (((st_shift & 1u) != 0u && row < 2) || (((st_shift ^ 1u) & 1u) != 0u && row == 0)))) {
                marked += 1;
            }
        }
    }

    if (tick >= 0x80 && marked >= 0xA && line1 != 0 && line2 != 0) {
        native::hooks_sprite_request(line1, 0xF0, 0x19, 0x30, 0xC22);
        native::hooks_sprite_request(line2, 0xF0, 0x27, 0x30, 0xC22);
    } else {
        if (line1 != 0) {
            native::hooks_sprite_request(line1, 0xF0, 0x20, 0x8030, 0xC22);
        }
        if (line2 != 0) {
            native::hooks_sprite_request(line2, 0xF0, 0x38, 0x8030, 0xC22);
        }
    }

    s32 marked_y = ((0xC - marked) * 7) + 0x30;
    s32 count2 = nm::entrant_count();
    s32 row_y = ((0xC - count2) * 7) + 0x30;
    // One name sprite and one placing sprite per visible row.
    for (s32 row_no = 0; row_no < nm::entrant_count(); ++row_no) {
        u8 place = *P<u8>(nm::addr::league_standings_rows + (u32)(row_no * 2));
        u8 entrant = *P<u8>(nm::addr::league_standings_entrant + (u32)(row_no * 2));
        s32 key_hi = row_no << 16;

        if (tick >= (row_no * 8)) {
            if (tick >= 0x80) {
                s32 req2 = nm::save_request();
                u32 st_shift = nm::ref<u32>(nm::addr::save_state) >> 1;
                bool is_marked = (req2 == -1 && place == 1u) ||
                                 (req2 == -2 && place == 2u) ||
                                 (req2 >= 0 && (((st_shift & 1u) != 0u && row_no < 2) ||
                                                (((st_shift ^ 1u) & 1u) != 0u && row_no == 0)));
                if (is_marked) {
                    s32 style_bits = (key_hi + key_hi) | 0x400;
                    s32 y = (tick < 0xA0) ? (row_y + (((marked_y - row_y) * (tick - 0x80)) / 32)) : marked_y;
                    marked_y += 0xE;
                    native::hooks_sprite_request((s32)entrant | 0x1500, 0x96, y, 0x30, 0x22);
                    native::hooks_sprite_request(((s32)place | ((s32)entrant * 0x10)) + 0x1300, 0x96, y, style_bits | 0x30, 0x22);
                }
            } else {
                native::hooks_sprite_request((s32)entrant | 0x1500, 0x96, row_y, 0x30, 0x22);
                native::hooks_sprite_request(((s32)place | ((s32)entrant * 0x10)) + 0x1300, 0x96, row_y, key_hi | 0x30, 0x22);
            }
        }
        row_y += 0xE;
    }
}

// func_80124E50 (draw_entrant_menu_row)
// Draws one entrant's name plate on the tournament bracket or league table. The
// plate picture depends on the tournament phase and the entrant's position; the
// two entrants of the current match are highlighted and may get a framed box. While
// the bracket is scrolling the plate is clipped to the bracket window.
void gam_draw_entrant_menu_row(P<P<void>> list, P<void> entrant) {
    u32 gfx = *P<u32>(list.a);
    u16 label = nm::view::MenuRowView(entrant).label();
    s32 pts = *P<s32>(static_cast<u32>(nm::view::MenuRowView(entrant.a).style_u()) + 4u);

    nm::view::GfxView(gfx)[0].w0() = (s32)0xE7000000u;
    nm::view::GfxView(gfx)[0].w1() = 0;

    s32 slot = (s32)(label & 0xFu);
    s32 style_id = 0x65;
    native::ui_write_grey_prim_colour((s32)(gfx + 8u), 0, (s32)nm::view::MenuRowView(entrant).alpha());
    nm::view::GfxView(gfx)[2].w0() = (s32)0xFC5196A3u;
    nm::view::GfxView(gfx)[2].w1() = 0x112CFE7F;
    u32 dl = gfx + 0x18u;

    u32 plate_flags = nm::view::MenuRowView(entrant).label_index();
    if (slot == (s32)nm::bracket_entrant_a() || slot == (s32)nm::bracket_entrant_b()) {
        plate_flags |= 0x100u;
    }

    s32 scissor = 0;
    s32 force_box = 0;
    s32 picture = 0x4584;
    s32 tphase = nm::tournament_phase();
    if (tphase == 1) {
        if (nm::view::MenuRowView(entrant).kind_data() != 0u) {
            return;
        }
        if (nm::bracket_scroll_speed() != 0) {
            u32 g = dl;
            scissor = -1;
            nm::view::GfxView(g)[0].w0() = (s32)0xE7000000u;
            nm::view::GfxView(g)[0].w1() = 0;
            nm::view::GfxView(g)[1].w0() = (s32)0xED000128u;
            nm::view::GfxView(g)[1].w1() = 0x00780304;
            dl = g + 0x10u;
        } else {
            scissor = 1;
        }
        picture = ((slot & 1) != 0) ? 0x4F : 0x51;
    } else if (tphase == 2) {
        style_id = 0x66;
        if (slot >= 0xA) {
            picture = 0x4D;
            force_box = 1;
        } else {
            picture = (slot >= 5) ? 0x4F : 0x51;
        }
    }

    *P<u32>(list.a) = dl;

    if ((plate_flags & 0x100u) != 0u &&
        ((nm::view::MenuRowView(entrant.a).label_w() & 0x300000) == 0x200000 || force_box != 0)) {
        s32 box = 0x8119;
        if (force_box == 0) {
            u16 lbl = nm::view::MenuRowView(entrant).label();
            if ((lbl & 0x40u) != 0u) {
                box = ((lbl & 0x80u) == 0u) ? 0x811B : 0x811A;
            }
        }
        native::hfs_draw_framed_box(list, box, 0, (s32)nm::wobble_counter(), 0, 0);
    }

    native::htm_draw_entrant_name_plate(list, P<void>((s32)entrant.a), pts, (s32)plate_flags, picture, 0, 0, scissor);

    u32 g_end = *P<u32>(list.a);
    nm::view::GfxView(g_end)[0].w0() = (s32)0xE7000000u;
    nm::view::GfxView(g_end)[0].w1() = 0;
    if (scissor < 0) {
        nm::view::GfxView(g_end)[1].w0() = (s32)0xED000000u;
        nm::view::GfxView(g_end)[1].w1() = 0x007803C0;
        *P<u32>(list.a) = g_end + 0x10u;
    } else {
        *P<u32>(list.a) = g_end + 8u;
    }
}

// func_8013D630 (try_a_at_ropes)
// Handles pressing A at the ropes or a wall, by what the nearest wall allows and
// where the target is: leaving through the ropes (state 0x72), a dive over the
// ropes at a target outside (0x75), climbing onto a wall outside (0xC0), a
// springboard-style rope move chosen for the target (0x77), or the move against a
// downed target from the ropes (0x73). Most are disabled by rule 0x400. Returns 1
// if a state was started.
s32 gam_try_a_at_ropes(P<void> step) {
    u32 self = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u32 target = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    if ((nm::view::StepContextView(step).controls_pressed() & 0x8000u) == 0u) {
        return 0;
    }

    if ((nm::match_rules() & 0x400) == 0) {
        if ((nm::view::WrestlerView(target).area_bits() & 0x44u) != 0u) {
            u32 wall = static_cast<u32>(P<void>(nm::view::WrestlerView(self).nearest_wall()).a);
            u16 wkind = nm::view::WallRecordView(wall).kind();
            if ((wkind & 2u) != 0u) {
                native::cfg_release_held_object((s32)self, 0);
                native::wh_change_state((s32)self, 0x72);
                return 1;
            }
            if ((nm::view::MatchInfoView(nm::view::WrestlerView(self).match_info()).move_bits() & 0x8000) != 0 &&
                (wkind & 4u) != 0u &&
                (nm::view::WallRecordView(wall).flags() & 4u) != 0u &&
                (wkind & (nm::view::StepContextView(step).controls_held() & 0xF00u)) != 0u) {
                native::wh_change_state((s32)self, 0x75);
                return 1;
            }
        }

        if ((nm::view::WrestlerView(target).area_bits() & 0x44u) != 0u) {
            u32 wall2 = static_cast<u32>(P<void>(nm::view::WrestlerView(self).nearest_wall()).a);
            u16 wkind2 = nm::view::WallRecordView(wall2).kind();
            if ((wkind2 & 0x10E0u) != 0u &&
                (nm::view::WallRecordView(wall2).flags() & 4u) != 0u &&
                (wkind2 & (nm::view::StepContextView(step).controls_held() & 0xF00u)) != 0u) {
                const nm::Vec3f travel_dir = native::math_vector_from_angle_native(nm::view::WrestlerView(self).travel_angle(), 1.0f);
                const nm::Vec3f wall_normal = native::math_read_vec3(static_cast<u32>(P<void>(nm::view::WrestlerView(self).nearest_wall()).a) + 0x18u);
                f32 cos_v = native::math_vec3_cos_between_native(wall_normal, travel_dir);
                if ((f64)cos_v < nm::f64_minus_0p173648177()) {
                    native::wh_change_state((s32)self, 0xC0);
                    return 1;
                }
            }
        }
    }

    s32 rope_move = native::glc_pick_a_at_ropes_move((s32)self, (s32)target);
    if (rope_move != 0) {
        u32 wall3 = static_cast<u32>(P<void>(nm::view::WrestlerView(self).nearest_wall()).a);
        u16 wkind3 = nm::view::WallRecordView(wall3).kind();
        if ((wkind3 & 4u) != 0u &&
            (nm::view::WallRecordView(wall3).flags() & 8u) != 0u &&
            (wkind3 & (nm::view::StepContextView(step).controls_held() & 0xF00u)) != 0u &&
            (nm::view::WrestlerView(target).area_bits() & 1u) != 0u &&
            native::glc_tag_man_may_roam((s32)self) != 0) {
            nm::view::WrestlerView(self).move_index() = (s16)rope_move;
            native::wh_change_state((s32)self, 0x77);
            return 1;
        }
    }

    if ((nm::view::MatchInfoView(nm::view::WrestlerView(self).match_info()).move_bits() & 0x2000) != 0) {
        u16 wkind = nm::view::WallRecordView(nm::view::WrestlerView(self).nearest_wall()).kind();
        if ((wkind & 2u) != 0u) {
            u16 held = nm::view::StepContextView(step).controls_held();
            if ((wkind & (held & 0xF00u)) != 0u &&
                native::ctrl_dpad_diagonal_corner((s32)held) == -1 &&
                (nm::view::WrestlerView(target).area_bits() & 1u) != 0u &&
                (nm::view::WrestlerView(target).flags_80() & 8u) != 0u) {
                nm::view::WrestlerView(self).corner() = (s16)nm::view::WrestlerView(self).body_quadrant();
                native::cfg_release_held_object((s32)self, 0);
                native::wh_change_state((s32)self, 0x73);
                return 1;
            }
        }
    }
    return 0;
}

} // namespace native
