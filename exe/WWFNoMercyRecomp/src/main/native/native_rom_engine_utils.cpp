// native_rom_engine_utils.cpp -- Clean native C++ engine, bone/mesh, audio synth/FX,
// text texture, OS timer/thread, pak, and menu/combat utilities (Batch 75: 80 functions).

// A grab-bag of small engine helpers lifted to native code. Main groups: bone / draw-object /
// mesh-pool management, audio synth and sound-script helpers, cached text-texture builders
// for menus and results, libultra timer / thread / Controller Pak utilities, and assorted
// menu, scene-actor and combat helpers.
#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_printf.h"

extern "C" {
void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSetIntMask_recomp(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
void func_8000176C(uint8_t* rdram, recomp_context* ctx); // new_scene_record
void func_80034B50(uint8_t* rdram, recomp_context* ctx); // gu_align_f
} // extern "C"

namespace native {
namespace {

constexpr u32 kAddrOsTimerList = nm::addr::os_timer_list_head;                   // P<P<void>>
constexpr u32 kAddrFrameBufferB = 0x80600000u;                  // s32[]

} // namespace

// func_8010EF20 (atan2_or_default)
// Integer atan2 of (across, along); returns `fallback` when the helper reports no angle
// (negative result).
s32 eng_atan2_or_default(s32 fallback, s32 across, s32 along) {
    s32 angle = native::glc_integer_atan2(across, along);
    return (angle >= 0) ? angle : fallback;
}

// func_80110340 (load_actor_looks_b)
// Fills a scene actor's wanted looks from the roster record of its superstar and costume:
// unpacks the body parts, stores the size, and clears the entrance attire unless item flag 4.
void eng_load_actor_looks_b(P<void> record) {
    s32 superstar = nm::view::SceneActorView(record).wanted_superstar();
    s32 costume = nm::view::SceneActorView(record).costume();
    s32 roster = native::mn_superstar_roster_record(superstar, costume);
    native::parts_unpack(roster + 0x31, (s32)(record + 0x2AF).a);
    s32 size = static_cast<s32>(native::core_superstar_size((s32)nm::view::SceneActorView(record).wanted_superstar(), (s32)nm::view::SceneActorView(record).costume()));
    u16 item_flags = nm::view::SceneActorView(record).item_flags();
    nm::view::SceneActorView(record).wanted_size() = (s16)size;
    if (!(item_flags & 4u)) {
        nm::view::SceneActorView(record).wanted_entrance_attire() = 0;
    }
}

// func_80113394 (write_time_limit_caption)
// Writes the time-limit caption into `out`: '<', the text for the current limit setting,
// the unit text (0xF653), then '>' and a terminator.
void eng_write_time_limit_caption(P<s8> out) {
    *out = 0x3C;
    s32 tl = nm::time_limit();
    u16 text_id = *P<u16>(nm::addr::time_limit_text_ids + tl * 2);
    s32 end = native::ui_copy_text_string((s32)(out + 1).a, (s32)text_id);
    end = native::ui_copy_text_string(end, 0xF653);
    *P<s8>((u32)end) = 0x3E;
    *P<s8>((u32)end + 1u) = 0;
}

// func_8011AB80 (integer_atan2_or_default)
// Same as eng_atan2_or_default: integer atan2 with a fallback for a negative result.
s32 eng_integer_atan2_or_default(s32 fallback, s32 a, s32 b) {
    s32 angle = native::glc_integer_atan2(a, b);
    return (angle >= 0) ? angle : fallback;
}

// func_8011C1FC (fill_grey_vertex_pair)
// Fills two consecutive vertices at (arg1, arg2) and (arg3, arg4), z = 0, with the same grey
// `level` and `alpha`.
void eng_fill_grey_vertex_pair(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, s32 arg4, u8 level, u8 alpha) {
    nm::view::VertexView(vtx)[0].x() = (s16)arg1;
    nm::view::VertexView(vtx)[0].y() = (s16)arg2;
    nm::view::VertexView(vtx)[0].z() = 0;
    nm::view::VertexView(vtx)[0].r() = level;
    nm::view::VertexView(vtx)[0].g() = level;
    nm::view::VertexView(vtx)[0].b() = level;
    nm::view::VertexView(vtx)[0].a_() = alpha;

    nm::view::VertexView(vtx)[1].x() = (s16)arg3;
    nm::view::VertexView(vtx)[1].y() = (s16)arg4;
    nm::view::VertexView(vtx)[1].z() = 0;
    nm::view::VertexView(vtx)[1].r() = level;
    nm::view::VertexView(vtx)[1].g() = level;
    nm::view::VertexView(vtx)[1].b() = level;
    nm::view::VertexView(vtx)[1].a_() = alpha;
}

// func_80005DE8 (keep_pak_functions_linked)
// Never meant to do real work: calls every Controller Pak routine with zero arguments so the
// original link order keeps them in the image.
s32 eng_keep_pak_functions_linked(void) {
    native::gwm_pfs_allocate_file(0, 0, 0, 0, 0, 0, 0);
    native::ama_pfs_delete_file(0, 0, 0, 0, 0);
    native::gea_pfs_file_state(0, 0, 0);
    native::maf_pfs_find_file(0, 0, 0, 0, 0, 0);
    native::ssd_pfs_free_blocks(0, 0);
    native::gcf_pfs_init_pak(0, 0, 0);
    native::sls_pfs_num_files(0, 0, 0);
    native::gta_pfs_repair_id(0);
    native::rom_pfs_read_write_file(0u, 0, (u8)0, 0, 0, 0u);
    return nm_arg<s32>(native::agm_voice_init(0, 0, 0));
}

// func_80010D58 (keep_gu_functions_linked)
// Retired ROM linker-retention stub (no callers in native C++).
s32 eng_keep_gu_functions_linked(void) {
    return 0;
}

s32 eng_format_string_host(u8* dst, size_t cap, s32 format, s32 first_argument, s32 second_argument) {
    fmt::HostBufferSink out(reinterpret_cast<char*>(dst), cap);
    fmt::WordArgs args(static_cast<u32>(first_argument), static_cast<u32>(second_argument));
    const s32 length = fmt::run(out, static_cast<u32>(format), args);
    out.terminate();
    return length;
}

// func_80036AD0 (format_string)
// sprintf-style formatter: runs the printf engine over `format` with up to two arguments,
// writing into `buffer` and terminating it. Returns the length, or a negative error.
s32 eng_format_string(s32 buffer, s32 format, s32 first_argument, s32 second_argument) {
    fmt::GuestBufferSink out(static_cast<u32>(buffer));
    fmt::WordArgs args(static_cast<u32>(first_argument), static_cast<u32>(second_argument));
    const s32 length = fmt::run(out, static_cast<u32>(format), args);
    if (length >= 0) {
        *P<s8>(static_cast<u32>(buffer + length)) = 0;
    }
    return length;
}

// func_80037A50 (timer_services_init)
// Resets the OS timer service: zeroes the clock and counters and makes the timer list head
// an empty self-linked entry.
void eng_timer_services_init(void) {
    P<void> timer = *P<P<void>>(kAddrOsTimerList);
    nm::os_current_time_high() = 0;
    nm::os_current_time_low() = 0;
    nm::os_timer_base_counter() = 0;
    nm::os_vi_interrupt_count() = 0;
    nm::view::OSTimerView(timer).value_high() = 0;    nm::view::OSTimerView(timer).value_low() = 0;    nm::view::OSTimerView(timer).interval_high() = 0;    nm::view::OSTimerView(timer).interval_low() = 0;    *P<P<void>>(timer + 0x04) = timer;
    *P<P<void>>(timer + 0x00) = timer;
    nm::view::OSTimerView(timer).queue() = 0;    nm::view::OSTimerView(timer).message() = 0;}

// func_8003B4B0 (sum_bytes)
// Sums `count` bytes and returns the low 16 bits (Controller Pak checksum).
s32 eng_sum_bytes(P<u8> bytes, s32 count) {
    s32 total = 0;
    for (s32 i = 0; i < count; ++i) {
        total += *P<u8>(bytes + i);
    }
    return total & 0xFFFF;
}

// func_801108A8 (picture_file_palette_and_pixels)
// Loads a picture file and returns its palette and pixel pointers through the helper;
// returns 0 if the file is not available.
nm::PictureData eng_picture_file_palette_and_pixels_native(s32 file) {
    const s32 picture = native::files_ovlb_pic_load(file);
    if (picture != 0) {
        return native::misc_picture_palette_and_pixels_native(picture);
    }
    return {};
}

s32 eng_picture_file_palette_and_pixels(s32 file, s32 pixels, s32 palette) {
    const nm::PictureData d = eng_picture_file_palette_and_pixels_native(file);
    if (d.picture != 0) {
        *P<s32>(static_cast<u32>(pixels)) = d.pixels;
        *P<s32>(static_cast<u32>(palette)) = d.palette;
        return d.picture;
    }
    return 0;
}

// func_80118D58 (set_intro_layer_frame)
// Picks the animation frame of an intro layer: the raw tick before `start`, an alternating
// two-frame flicker of `row` until `hold`, then a run of frames past it (flagging a
// 3-frame count after 8 ticks).
void eng_set_intro_layer_frame(P<void> layer, s32 row, s32 tick, s32 start, s32 hold) {
    if (start == 0 || tick < start) {
        nm::view::IntroLayerView(layer).frame() = (s16)tick;
        return;
    }
    if (tick >= hold) {
        s32 ticks_past = tick - hold;
        nm::view::IntroLayerView(layer).frame() = (s16)((ticks_past + 2) | (row << 12));
        if (ticks_past >= 8) {
            nm::view::IntroLayerView(layer).frame_count() = 3;
        }
    } else {
        nm::view::IntroLayerView(layer).frame() = (s16)((tick & 1) | (row << 12));
    }
}

// func_8011C510 (blocked_ahead)
// Returns 1 if something blocks the wrestler's path: a contact with a non-wrestler (hit >=
// 100), or with a wrestler lying within 0x400 angle units of the facing direction.
s32 eng_blocked_ahead(s32 wrestler, P<void> arg1) {
    s32 hit = native::pmc_probe_contact_moved_by(wrestler, 0, (s32)nm::view::WrestlerView(arg1).slot());
    if (hit == -1) {
        return 0;
    }
    if (hit >= 0x64) {
        return 1;
    }
    const nm::view::WrestlerView hit_wrestler = nm::view::WrestlerView(nm::addr::wrestler_records)[hit];
    s32 angle = native::math_angle_to(wrestler + nm::field::Wrestler::body_x, static_cast<s32>(hit_wrestler.field_ptr<void>(nm::field::Wrestler::body_x).a));
    s32 diff = native::math_angle_difference(nm::view::WrestlerView((u32)wrestler).facing(), angle);
    return (native::math_iabs(diff) < 0x400) ? 1 : 0;
}

// func_8011E558 (load_actor_looks_cleared)
// Loads an actor's looks, then blanks the entrance attire, upper body and ring-attire
// colours and forces the ring attire from a small per-superstar table.
void eng_load_actor_looks_cleared(s32 record) {
    native::core_load_actor_looks(record);
    u16 superstar = static_cast<u16>(nm::view::SceneActorView(record).wanted_superstar());
    nm::view::SceneActorView((u32)record).wanted_entrance_attire() = 0;
    nm::view::SceneActorView((u32)record).wanted_upper_body() = 0;
    u8 costume_byte = *P<u8>(nm::addr::cleared_looks_byte_3_by_superstar + (superstar & 3u));
    nm::view::SceneActorView((u32)record).wanted_ring_attire_colour_2() = 0;
    nm::view::SceneActorView((u32)record).wanted_ring_attire_colour_1() = 0;
    nm::view::SceneActorView((u32)record).wanted_ring_attire() = costume_byte;
}

// func_8012C420 (touch_and_push_man_until_frame)
// Runs the touch-and-push worker against `man` only while the animation frame has not passed
// the move's cutoff frame; afterwards it runs with no target.
void eng_touch_and_push_man_until_frame(P<void> wrestler, P<void> man, s32 radius, s32 mask) {
    P<void> target = man;
    s32 target_slot;
    if ((s32)nm::view::WrestlerView(wrestler).anim_byte_2f9() >= (s32)nm::view::WrestlerView(wrestler).anim_frame()) {
        target_slot = nm::view::WrestlerView(target).slot();
    } else {
        target = P<void>(0);
        target_slot = -1;
    }
    native::gce_touch_and_push_worker((s32)wrestler.a, (s32)target.a, nm_arg<f32>(radius), mask & 0xFFFF, target_slot, 1);
}

// func_8013ED40 (load_field_into_keyboard)
// Starts keyboard editing of a text field: releases its cached text texture and copies the
// current value into the keyboard buffer.
void eng_load_field_into_keyboard(s32 label) {
    s32 cur_label = nm::field_label();
    nm::entrant_swap_target_y() = 1;
    s32 max_len = native::sh_field_max_length(cur_label);
    s32 val_ptr = native::agm_field_value_pointer(label);
    native::ui_release_text_texture(val_ptr, 0x30);
    native::mem_copy_memory((s32)nm::addr::keyboard_buffer, val_ptr, max_len + 1);
}

// func_80000D38 (scheduler_add_client)
// Adds a client to the scheduler's client list with interrupts masked; if a reset is
// already pending the client is notified straight away.
void eng_scheduler_add_client(P<void> sc, P<void> client, s32 queue) {
    native::os_set_int_mask();
    nm::view::OSScClientView(client).msg_q() = queue;
    u16 reset_state = nm::scheduler_reset_state();
    *P<P<void>>(client) = *P<P<void>>(sc + 0x260);
    *P<P<void>>(sc + 0x260) = client;
    if (reset_state != 0) {
        native::os_send_mesg(queue, (s32)(sc + 0x20).a, 0);
    }
    native::os_set_int_mask();
}

// func_80003944 (apply_volume_setting)
// Applies a volume setting (0..127) to sound group 2 as a 16-bit level; ignored when
// sound is off or the value is negative.
void eng_apply_volume_setting(s32 setting) {
    if (nm::sound_off() != 0) {
        return;
    }
    s32 s = (s32)(s8)setting;
    if (s >= 0) {
        s32 level = s << 8;
        if (level != 0) {
            level |= 0xFF;
        }
        nm::volume_level() = (s16)level;
        native::aud_set_sound_levels(2, (s32)nm::volume_level());
    }
}

// func_80003A38 (apply_second_volume_setting)
// Same as eng_apply_volume_setting for the second volume level (sound group 1).
void eng_apply_second_volume_setting(s32 setting) {
    if (nm::sound_off() != 0) {
        return;
    }
    s32 s = (s32)(s8)setting;
    if (s >= 0) {
        s32 level = s << 8;
        if (level != 0) {
            level |= 0xFF;
        }
        nm::second_volume_level() = (s16)level;
        native::aud_set_sound_levels(1, (s32)nm::second_volume_level());
    }
}

// func_8000CAA8 (release_part_shared_picture)
// Releases the shared picture and palette files held by a model part and clears the links.
void eng_release_part_shared_picture(P<void> part) {
    s32 picture = nm::view::ModelPartView(part).picture();
    if (picture != 0) {
        native::brc_release_shared_file(picture);
        nm::view::ModelPartView(part).picture() = 0;
    }
    s32 palette = nm::view::ModelPartView(part).palette();
    if (palette != 0) {
        native::brc_release_shared_file(palette);
        nm::view::ModelPartView(part).palette() = 0;
    }
}

// func_80010120 (free_two_blocks)
// Frees the two heap blocks referenced by a pointer pair and zeroes both entries.
void eng_free_two_blocks(P<void> pair) {
    s32 w0 = *P<s32>(pair);
    if (w0 != 0) {
        native::mem_heap_free(w0);
        *P<s32>(pair) = 0;
    }
    s32 w4 = nm::view::PairWordView(pair).second();
    if (w4 != 0) {
        native::mem_heap_free(w4);
        nm::view::PairWordView(pair).second() = 0;
    }
}

// func_8002AD88 (largest_first_value)
// Walks the null-terminated pointer list and returns the largest first word found.
s32 eng_largest_first_value(void) {
    s32 largest = 0;
    P<u32> entry(nm::addr::value_pointer_list);
    while (*entry != 0) {
        s32 value = *P<s32>(*entry);
        if (largest < value) {
            largest = value;
        }
        entry += 4;
    }
    return largest;
}

// func_8002ADCC (largest_second_value)
// Walks the same list and returns the largest second word found.
s32 eng_largest_second_value(void) {
    s32 largest = 0;
    P<u32> entry(nm::addr::value_pointer_list);
    while (*entry != 0) {
        s32 value = nm::view::PairWordView(*entry).second();
        if (largest < value) {
            largest = value;
        }
        entry += 4;
    }
    return largest;
}

// func_80034208 (next_sample_time)
// Finds the audio client whose next event is soonest relative to the synth's sample clock,
// stores it in `out_player` and returns its sample time.
s32 eng_next_sample_time_host(s32 syn, u32* out_player) {
    u32 best = 0;
    P<void> synth(static_cast<u32>(syn));
    P<void> player = nm::view::ALSynthView(synth).clients();
    s32 soonest = 0x7FFFFFFF;
    while (player.a != 0) {
        s32 delta = nm::view::ALPlayerView(player).sample_time() - nm::view::ALSynthView(synth).current_samples();
        if (delta < soonest) {
            best = player.a;
            soonest = delta;
        }
        player = *P<P<void>>(player);
    }
    if (out_player != nullptr) {
        *out_player = best;
    }
    return nm::view::ALPlayerView(best).sample_time();
}

s32 eng_next_sample_time(P<void> synth, P<P<void>> client) {
    u32 best = 0;
    s32 result = eng_next_sample_time_host(static_cast<s32>(synth.a), &best);
    *client = P<void>(best);
    return result;
}

// func_80034270 (al_syn_alloc_fx)
// Creates an effect on aux bus `bus`, wires it between the aux bus and the main bus, and
// returns the effect's address.
s32 eng_al_syn_alloc_fx(P<void> synth, s32 bus, s32 config, s32 heap) {
    s32 bus_offset = (s32)(s16)bus * 0x4C;
    native::htm_al_fx_new(nm::view::ALSynthView(synth).aux_buses() + bus_offset + 0x20, config, heap);
    s32 aux_bus = nm::view::ALSynthView(synth).aux_buses() + bus_offset;
    native::sh_al_fx_param(P<s32>(aux_bus + 0x20), 1, aux_bus);
    native::core_al_main_bus_param(P<void>(nm::view::ALSynthView(synth).main_bus()), 2, nm::view::ALSynthView(synth).aux_buses() + bus_offset + 0x20);
    return nm::view::ALSynthView(synth).aux_buses() + bus_offset + 0x20;
}

// func_8003CEE4 (enqueue_thread)
// Inserts a thread into a priority-ordered queue (after all entries of equal or higher
// priority) and records the queue on the thread.
void eng_enqueue_thread(P<s32> queue, P<s32> thread) {
    P<void> prev(queue.a);
    P<void> cur(*P<u32>(queue.a));
    s32 prio = nm::view::OSThreadView(thread).priority();
    while (nm::view::OSThreadView(cur).priority() >= prio) {
        prev = cur;
        cur = P<void>(*P<u32>(cur));
    }
    *P<u32>(thread) = *P<u32>(prev);
    *P<u32>(prev) = thread.a;
    nm::view::OSThreadView(thread).queue() = queue.a;
}

// func_800E98A0 (ask_to_create_new_save)
// Shows the "create a new save?" prompt; Yes creates the save, and either Yes or cancel
// moves the front end on to sequence 0x52.
void eng_ask_to_create_new_save(void) {
    native::gta_show_message_page(0x10);
    nm::message_shown() = 1;
    s32 choice = native::hfs_run_yes_no_choice(0xF5C2, 7);
    if (choice == -1) {
        nm::front_end_sequence() = 0x52;
    } else if (choice == 1) {
        native::core_create_new_save();
        nm::front_end_sequence() = 0x52;
    }
}

// func_801092CC (clear_picks_after_first)
// Clears every selection pick except the first (picks 1..49) and resets their extras.
void eng_clear_picks_after_first(void) {
    u32 extra = nm::addr::select_pick_extras_1;
    for (s32 pick = 1; pick < 0x32; ++pick, extra += 0xCu) {
        native::sh_set_pick(pick, -1, -1);
        native::ovl_reset_pick_extra((s32)extra);
    }
}

// func_80109FF4 (fill_result_record)
// Fills a result record from the current result entry plus `value`, and stores the match
// finish code (offset by 0xF0) as its text word.
void eng_fill_result_record(P<void> record, s32 value) {
    s32 entry = nm::result_entry();
    nm::view::ResultRecordView(record).b2() = (s8)value;
    u32 off = (u32)(entry * 0xC);
    nm::view::ResultRecordView(record).b0() = (s8)*P<u16>(nm::addr::match_result_entries + off);
    nm::view::ResultRecordView(record).b1() = (s8)nm::view::SceneTextRecView(nm::addr::match_result_entries + off).w2();
    s32 finish = native::hfs_match_finish_code(nm::match_result_bits());
    nm::view::ResultRecordView(record).word_4() = (s16)(finish + 0xF0);
}

// func_8010F558 (step_result_reveal_progress)
// Advances the result-reveal animation by its current step (which accelerates by 2 unless
// `hold` is set); returns -1 and restarts when progress reaches 0x100, else 0.
s32 eng_step_result_reveal_progress(s32 hold) {
    s32 step = nm::result_reveal_step();
    s32 progress = nm::result_reveal_progress() + step;
    nm::result_reveal_progress() = progress;
    if (hold == 0) {
        nm::result_reveal_step() = step + 2;
    }
    if (progress >= 0x100) {
        nm::result_reveal_progress() = 0;
        return -1;
    }
    return 0;
}

// func_801133F4 (time_limit_caption_texture)
// Returns the cached text texture holding the time-limit caption, building it if new;
// falls back to the empty text when the caption picture or a texture is unavailable.
s32 eng_time_limit_caption_texture(void) {
    if (native::tfs_menu_text_picture(0x3A, 0) == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    s32 record = native::gta_make_text_texture(0x10000, 0x15);
    if (record == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    if (*P<u8>((u32)record) == 0xFFu) {
        native::eng_write_time_limit_caption(record);
    }
    return record;
}

// func_80114568 (height_to_model_scale)
// Converts a height setting to a 0..255 model scale (height * 255 / 35), first mapping the
// special codes 0x24-0x27 onto ordinary heights.
s32 eng_height_to_model_scale(s32 height) {
    u32 h = (height == 0x24) ? 0u : (u32)height;
    if (h == 0x25u) {
        h = 0xFu;
    }
    if (h == 0x26u) {
        h = 0x23u;
    }
    if (h == 0x27u) {
        h = 8u;
    }
    if (h < 0x24u) {
        return (s32)(s16)((s32)(h * 0xFFu) / 35);
    }
    return 0;
}

// func_8011B5E8 (reset_effect_particles)
// Marks all 32 effect particles as free and resets their timers and rates.
void eng_reset_effect_particles(void) {
    u32 part = nm::addr::effect_particles;
    for (s32 i = 0; i < 0x20; ++i, part += 0x178u) {
        const auto pv = nm::view::EffectParticleView(part);
        u8 flags = pv.bone_hidden();
        pv.age() = -1;
        pv.fade_level() = 0.0f;
        pv.speed() = 0;
        pv.rate() = 0;
        pv.bone_hidden() = static_cast<u8>(flags | 0x80u);
        if (auto* wp = nm::state::effect_particle_world_pos_slot(static_cast<u32>(i))) {
            *wp = {0.0f, 0.0f, 0.0f};
        }
    }
}

// func_8012C928 (push_out_of_walls)
// Wrapper for the wall push-out worker with default arguments; returns the 16-bit hit mask.
s32 eng_push_out_of_walls(s32 wrestler, s32 softness, s32 wall_mask, s32 mode) {
    s32 mask = wall_mask & 0xFFFF;
    s32 hits = native::otf_push_out_of_walls_worker(wrestler, 0, 0, nm_arg<f32>(softness), 0, 0, 0, mask, mode, 1);
    return hits & 0xFFFF;
}

// func_80137198 (count_paired_superstars)
// Counts how many of the 64 roster ordinals have a non-zero paired-ordinal value.
s32 eng_count_paired_superstars(void) {
    s32 count = 0;
    for (s32 i = 1; i < 0x41; ++i) {
        s32 id = native::roster_ord_to_id(i);
        if (native::chs_paired_ordinal_value(id) != 0) {
            ++count;
        }
    }
    return count;
}

// func_800015B4 (init_bone)
// Initialises a bone: stores its hidden flag, clears its links and draw data, sets the local
// matrix to a translation by (x, y, z) and the two working matrices to identity.
void eng_init_bone(P<void> bone, s32 flags, s32 x, s32 y, s32 z) {
    nm::view::BoneView(bone).hidden() = (s8)flags;
    if (bone.a >= 8u) {
        if (auto* w = nm::state::widget_at(bone.a - 8u)) {
            w->mode = static_cast<s8>(flags);
        }
    }
    nm::view::BoneView(bone).own_display_list() = 0;
    nm::view::BoneView(bone).part_flag_6() = 0;
    nm::view::BoneView(bone).parent() = P<void>(0);    nm::view::BoneView(bone).child() = P<void>(0);    nm::view::BoneView(bone).next() = P<void>(0);    nm::view::BoneView(bone).vertices() = 0;
    nm::view::BoneView(bone).display_list() = 0;
    nm::view::BoneView(bone).draw_object() = P<void>(0);    native::math_mtx_translate(P<void>((s32)(bone + 0x1C).a), x, y, z);
    native::math_mtx_identity(P<void>((s32)(bone + 0x5C).a));
    native::math_mtx_identity(P<void>((s32)(bone + 0x9C).a));
}

// func_80001684 (give_bone_draw_object)
// Ensures the bone has a draw object (allocating a scene record if needed), sets its vertex
// count, links it back to the bone and recentres the bone's draw objects.
void eng_give_bone_draw_object(P<void> bone, s32 value) {
    s32 draw_obj = static_cast<s32>(P<void>(nm::view::BoneView(bone).draw_object()).a);
    if (draw_obj == 0) {
        draw_obj = native::eng_new_scene_record();
        nm::view::BoneView(bone).draw_object() = P<void>(draw_obj);    }
    nm::view::BoneView(bone).vertex_count() = (s8)value;
    *P<s32>((u32)draw_obj + 0x08u) = 0;
    *P<P<void>>((u32)draw_obj + 0x04u) = bone;
    *P<s32>((u32)draw_obj + 0x34u) = nm::view::BoneView(bone).display_list();
    native::core_centre_bone_draw_objects((s32)bone.a);
}

// func_8000E014 (restore_hand_piece)
// Puts a hand bone back on its default mesh using the saved joint record and queues the
// bone for drawing.
void eng_restore_hand_piece(P<void> bone, P<void> part, P<void> joint) {
    nm::view::BoneView(bone).vertices() = nm::view::HandPieceMeshView(joint).vertices();
    native::eng_give_bone_draw_object((s32)bone.a, (s32)nm::view::HandPieceMeshView(joint).point_count());
    P<void> draw_obj = nm::view::BoneView(bone).draw_object();
    nm::view::DrawObjectView(draw_obj).mesh() = nm::view::HandPieceMeshView(joint).vertices();
    nm::view::DrawObjectView(draw_obj).point_count() = (s16)(s8)static_cast<u8>(nm::view::HandPieceMeshView(joint).point_count());
    nm::view::DrawObjectView(draw_obj).first_point() = (s16)(s8)nm::view::HandPieceMeshView(joint).first_point();
    nm::view::DrawObjectView(draw_obj).pool() = nm::view::ModelPartView(part).commands();
    native::qcs_add_to_draw_list_once((s32)bone.a);
}

// func_80029CF0 (script_set_instrument)
// Sound-script opcode: reads a one- or two-byte instrument number into the channel and
// returns the address of the next script byte.
s32 eng_script_set_instrument(P<void> channel, P<void> script) {
    u32 inst = *P<u8>(script);
    P<void> next = script + 1;
    if (inst & 0x80u) {
        next += 1;
        inst = ((inst & 0x7Fu) << 8) | (u32)nm::view::AudioScriptByteView(script).arg1();
    }
    nm::view::SoundChannelView(channel).instrument() = (s16)inst;
    return static_cast<s32>(next.a);
}

// func_8002E68C (n_collect_pvoices)
// Moves every voice on the synth's waiting list back onto its free list.
void eng_n_collect_pvoices(void) {
    P<void> synth = nm::n_synth();
    s32 waiting = nm::view::NSynthView(synth).waiting_voices();
    while (waiting != 0) {
        native::menu_unlink_from_list(waiting);
        native::core_al_link(waiting, P<P<void>>((s32)((nm::n_synth()) + 4).a));
        waiting = nm::view::NSynthView(nm::n_synth()).waiting_voices();
    }
}

// func_8002E7D0 (n_al_save_pull)
// Emits the audio commands that pull the main bus and save the result to the synth's
// output buffer; returns the advanced command pointer.
P<void> eng_n_al_save_pull(s32 arg0, s32 commands, s32 arg2, s32 arg3) {
    P<void> cmd(static_cast<u32>(native::tfs_n_al_main_bus_pull(P<void>((u32)commands))));
    nm::view::GfxView(cmd).w0() = 0x0D000000;
    P<void> synth = nm::n_synth();
    nm::view::GfxView(cmd)[1].w0() = 0x062E0000;
    nm::view::GfxView(cmd)[1].w1() = nm::view::NSynthView(synth).output_buffer();
    return cmd + 0x10;
}

// func_800EB948 (set_phase)
// Sets the wrestler's phase (or increments it when `phase` is -1) and raises flag bit 0.
void eng_set_phase(P<void> wrestler, s32 phase) {
    if (phase != -1) {
        nm::view::WrestlerView(wrestler).phase() = phase;
    } else {
        nm::view::WrestlerView(wrestler).phase() = nm::view::WrestlerView(wrestler).phase() + 1;
    }
    u16 flags = (u16)(nm::view::WrestlerView(wrestler).flags_88() | 1u);
    nm::view::WrestlerView(wrestler).flags_88() = flags;
}

// func_8010CBA0 (with_text_texture)
// Cached texture for the "with <partner>" caption; blank texture for an empty name.
s32 eng_with_text_texture(P<u8> partner_name) {
    if (*partner_name == 0) {
        return (s32)nm::addr::with_text_blank_texture;
    }
    s32 tex = native::gta_make_text_texture((s32)partner_name.a, 6);
    if (tex == 0) {
        return (s32)nm::addr::with_text_blank_texture;
    }
    if (*P<u8>((u32)tex) == 0xFFu) {
        native::misc_write_with_text(tex, (s32)partner_name.a);
    }
    return tex;
}

// func_80112A4C (w_prefixed_text)
// Cached texture for `text` drawn with its 'W' prefix; empty text when unavailable.
s32 eng_w_prefixed_text(P<u8> text) {
    if (*text == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    s32 rec = native::gta_make_text_texture((s32)text.a, 6);
    if (rec == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    if (*P<u8>((u32)rec) == 0xFFu) {
        native::misc_write_w_prefixed_text(rec, (s32)text.a);
    }
    return rec;
}

// func_80112FF4 (letter_number_text)
// Cached texture for a letter-number label built from `value`; empty text for 0.
s32 eng_letter_number_text(s32 value) {
    if (value == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    s32 rec = native::gta_make_text_texture(value | 0x10000, 0x18);
    if (rec == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    if (*P<u8>((u32)rec) == 0xFFu) {
        native::chs_write_letter_number_text(rec, value);
    }
    return rec;
}

// func_801168C4 (draw_result_word)
// Draws result word `word` at the x/y preset of `slot`, offset vertically by `y`.
void eng_draw_result_word(P<s32> display_list, s32 word, s32 slot, s32 y) {
    u32 dl = static_cast<u32>(*display_list);
    s32 text = native::story_card_text(word + 0xF1C6);
    u32 off = (u32)(slot * 4);
    native::caa_draw_menu_text_id_at_dl(dl, text, (s32)*P<s16>(nm::addr::result_word_slot_x + off), static_cast<s32>(y + (s32)*P<s16>(nm::addr::result_word_slot_y + off)), 0x18, 0);
    *display_list = static_cast<s32>(dl);
}

// func_80117EB0 (award_fall)
// Credits a fall to `scorer_slot` (capped at 99). The loser, if given, has stamina raised
// to at least 0x3C and takes a spirit-meter update.
void eng_award_fall(P<void> loser, s32 scorer_slot) {
    u32 addr = nm::addr::slot_falls + (u32)(scorer_slot * 4);
    s32 falls = *P<s32>(addr) + 1;
    if (falls >= 0x64) {
        falls = 0x63;
    }
    *P<s32>(addr) = falls;
    if (loser.a != 0) {
        if (nm::view::WrestlerView(loser).stamina() < 0x3C) {
            nm::view::WrestlerView(loser).stamina() = 0x3C;
        }
        native::gea_update_spirit_meter(P<void>((s32)loser.a), 7);
    }
}

// func_80145F80 (count_entrant_bits)
// Counts how many of the current entrants have their bit set in `mask`.
s32 eng_count_entrant_bits(s32 mask) {
    s32 count = nm::entrant_count();
    s32 total = 0;
    for (s32 i = 0; i < count; ++i) {
        total += (mask >> (i & 31)) & 1;
    }
    return total;
}

// func_800016E4 (new_vertex_group_record)
// Allocates a scene record and appends it to the end of the bone's draw-object chain.
P<void> eng_new_vertex_group_record(P<void> bone) {
    P<void> rec((u32)native::eng_new_scene_record());
    *P<P<void>>(rec + 4) = bone;
    P<void> tail = *P<P<void>>(bone + 0x14);
    while (nm::view::DrawObjectView(tail).next_i() != 0) {
        tail = *P<P<void>>(tail + 8);
    }
    *P<P<void>>(tail + 8) = rec;
    return rec;
}

// func_8000176C (new_scene_record)
// Takes the next record from the per-frame scene record block, zeroes its fields and
// returns it.
s32 eng_new_scene_record(void) {
    s16 count = nm::draw_list_counts();
    s32 record = nm::scene_record_block() + (s32)count * 0xB8;
    nm::view::Vec3iView(record).x() = 0;
    nm::view::Vec3iView(record).y() = 0;
    nm::view::Vec3iView(record).z() = 0;
    nm::view::DrawObjectView(record).depth_bias_i() = 0;
    nm::view::DrawObjectView(record).depth() = 0;
    nm::view::DrawObjectView(record).point_count() = 0;
    nm::view::DrawObjectView(record).first_point() = 0;
    nm::view::DrawObjectView(record).mesh() = 0;
    nm::view::DrawObjectView(record).pool() = 0;
    nm::draw_list_counts() = (s16)(count + 1);
    return static_cast<s32>(record);
}

// func_80004FE0 (gb_cart_is_ours)
// Returns 1 if the Transfer Pak cartridge's 11-byte title and company code match the
// expected game.
s32 eng_gb_cart_is_ours(void) {
    s32 i = 0;
    while (i < 0xB && *P<u8>(nm::addr::transfer_pak_cart_title + (u32)i) == *P<u8>(nm::addr::gb_cart_expected_title + (u32)i)) {
        ++i;
    }
    return (i == 0xB && nm::transfer_pak_cart_company() == 0x3738u) ? 1 : 0;
}

// func_80009654 (highest_digit_place)
// Returns the place value (1, 10, 100...) of the leading digit of `value`; one option
// combination forces at least two digits.
s32 eng_highest_digit_place(s32 value, s32 options) {
    s32 remaining = value / 10;
    s32 place = 1;
    while (remaining > 0) {
        place *= 10;
        remaining /= 10;
    }
    if ((options & 0x8C0) == 0x80 && place == 1) {
        place = 10;
    }
    return place;
}

// func_8000AA80 (superstar_weight)
// Weight of a superstar/costume: from the roster record when costume records are loaded
// (values of 0x1F8 and above read as 0x1F3), otherwise from the entrant record table.
u32 eng_superstar_weight(s32 id, s32 costume) {
    if (nm::costume_records() != 0) {
        s32 roster = native::mn_superstar_roster_record(id, costume);
        u32 weight = *P<u16>((u32)roster + 0x48u);
        if (weight >= 0x1F8u) {
            weight = 0x1F3u;
        }
        return weight;
    }
    s32 idx = native::sls_find_superstar_record(id, costume);
    return *P<u16>(nm::addr::entrant_record_weight + (u32)(idx * 0x114));
}

// func_80010938 (free_mesh_pool)
// Frees a mesh pool's point and command buffers and zeroes its bookkeeping.
void eng_free_mesh_pool(P<void> pool) {
    s32 points = nm::view::MeshPoolView(pool).points();
    nm::view::MeshPoolView(pool).points_used() = 0;
    nm::view::MeshPoolView(pool).point_room() = 0;
    native::mem_heap_free(points);
    s32 cmds = nm::view::MeshPoolView(pool).commands();
    nm::view::MeshPoolView(pool).points() = 0;
    nm::view::MeshPoolView(pool).commands_used() = 0;
    nm::view::MeshPoolView(pool).command_room() = 0;
    native::mem_heap_free(cmds);
    nm::view::MeshPoolView(pool).commands() = 0;
}

// func_8001AEE0 (write_arena_render_modes)
// Writes the three render-state commands used for arena geometry, with a different
// combiner and extra mode bit when tint mode is on.
void eng_write_arena_render_modes(P<void> commands) {
    nm::view::GfxView(commands)[0].w0() = (s32)0xE200001Cu;
    nm::view::GfxView(commands)[0].w1() = 0x00504240;
    if (nm::tint_flag() == 0) {
        nm::view::GfxView(commands)[1].w0() = (s32)0xFCFFC3FFu;
        nm::view::GfxView(commands)[1].w1() = (s32)0xFF84FE7Fu;
        nm::view::GfxView(commands)[2].w0() = (s32)0xE3000A01u;
        nm::view::GfxView(commands)[2].w1() = 0;
        return;
    }
    nm::view::GfxView(commands)[1].w0() = (s32)0xFCFFC2A3u;
    nm::view::GfxView(commands)[1].w1() = (s32)0xF00CFE3Fu;
    nm::view::GfxView(commands)[2].w0() = (s32)0xE3000A01u;
    nm::view::GfxView(commands)[2].w1() = 0x00100000;
}

// func_80023598 (set_bone_mesh_direct)
// Points a bone straight at a given mesh and pool with `point_count` vertices.
void eng_set_bone_mesh_direct(P<void> bone, s32 mesh, s32 pool, s32 point_count) {
    nm::view::BoneView(bone).part_flag_6() = 0;
    nm::view::BoneView(bone).vertices() = mesh;
    native::eng_give_bone_draw_object((s32)bone.a, (s32)(s16)point_count);
    P<void> draw_obj = nm::view::BoneView(bone).draw_object();
    nm::view::DrawObjectView(draw_obj).flags() = 1;
    nm::view::DrawObjectView(draw_obj).point_count() = (s16)point_count;
    nm::view::DrawObjectView(draw_obj).first_point() = 0;
    nm::view::DrawObjectView(draw_obj).mesh() = mesh;
    nm::view::DrawObjectView(draw_obj).pool() = pool;
}

// func_80028E1C (channel_gate_step)
// Steps a sound channel's on/off gate timer, toggling the gate when it expires; returns the
// current gate level.
f32 eng_channel_gate_step(P<void> channel) {
    u8 timer = (u8)(nm::view::SoundChannelView(channel).gate_timer() - 1u);
    nm::view::SoundChannelView(channel).gate_timer() = timer;
    if (timer == 0) {
        if (nm::view::SoundChannelView(channel).gate_state() == 0) {
            nm::view::SoundChannelView(channel).gate_state() = (s8)nm::view::SoundChannelView(channel).gate_on_level();
            nm::view::SoundChannelView(channel).gate_timer() = nm::view::SoundChannelView(channel).gate_on_frames();
        } else {
            nm::view::SoundChannelView(channel).gate_state() = 0;
            nm::view::SoundChannelView(channel).gate_timer() = nm::view::SoundChannelView(channel).gate_off_frames();
        }
    }
    return (f32)nm::view::SoundChannelView(channel).gate_state();
}

// func_8002A620 (n_al_init)
// One-time audio library initialisation: records the globals and, if no synth exists yet,
// selects the custom reverb and creates the synth.
void eng_n_al_init_host(s32 globals, const nm::ALSynConfigHost& cfg) {
    if (nm::n_al_globals() != 0) {
        return;
    }
    s32 synth = nm::ref<s32>(nm::addr::n_synth);
    nm::n_al_globals() = globals;
    if (synth == 0) {
        nm::ALSynConfigHost syn_cfg = cfg;
        syn_cfg.fx_type = 6;
        syn_cfg.fx_params = nm::addr::custom_reverb_params;
        s32 g = nm::n_al_globals();
        nm::ref<s32>(nm::addr::audio_globals) = g;
        nm::ref<s32>(nm::addr::n_synth) = g;
        native::caa_n_al_syn_new_host(syn_cfg);
    }
}

void eng_n_al_init(s32 globals, s32 config) {
    if (nm::n_al_globals() != 0) {
        return;
    }
    u32 cfg_addr = static_cast<u32>(config);
    nm::ALSynConfigHost cfg{};
    cfg.max_vvoices = nm::view::ALSynConfigView(cfg_addr).max_vvoices();
    cfg.max_pvoices = nm::view::ALSynConfigView(cfg_addr).max_pvoices();
    cfg.max_updates = nm::view::ALSynConfigView(cfg_addr).max_updates();
    cfg.max_fx_buses = nm::view::ALSynConfigView(cfg_addr).max_fx_buses();
    cfg.dma_proc = nm::view::ALSynConfigView(cfg_addr).dma_proc();
    cfg.heap = nm::view::ALSynConfigView(cfg_addr).heap();
    cfg.output_rate = nm::view::ALSynConfigView(cfg_addr).output_rate();
    cfg.fx_type = nm::view::ALSynConfigView(cfg_addr).fx_type();
    cfg.fx_params = static_cast<u32>(P<void>(nm::view::ALSynConfigView(cfg_addr).fx_params()).a);
    if (nm::ref<s32>(nm::addr::n_synth) == 0) {
        native::aud_use_custom_reverb(config);
    }
    eng_n_al_init_host(globals, cfg);
}

// func_8002DB90 (n_fx_filter_buffer)
// Emits the low-pass filter command for an effect buffer and clears the filter's "first" flag.
P<void> eng_n_fx_filter_buffer(P<void> filter, s32 buffer, P<void> commands) {
    nm::view::AcmdView(commands).w0() = 0x0B000020;
    nm::view::AcmdView(commands).w1() = native::os_virtual_to_physical(filter + 8);
    nm::view::AcmdView(commands).w2() = (s32)((nm::view::ALLowPassView(filter).first_byte() << 16) | static_cast<u16>(nm::view::ALLowPassView(filter).gain()) | 0x0E000000u);
    s32 state = static_cast<s32>(P<void>(nm::view::ALLowPassView(filter).state()).a);
    s32 phys = native::os_virtual_to_physical(state);
    nm::view::AcmdView(commands).w3() = (s32)((((u32)(buffer >> 8)) << 24) | ((u32)phys & 0xFFFFFFu));
    nm::view::ALLowPassView(filter).first() = 0;
    return commands + 0x10;
}

// func_8003393C (fx_mod_func)
// Advances a reverb section's modulation phase by `samples` (wrapping) and returns the
// triangle-wave modulation value scaled by its depth.
f32 eng_fx_mod_func(P<void> section, s32 samples) {
    f32 phase = nm::view::MtxFView(section).m11() + (nm::view::MtxFView(section).m10() * (f32)samples);
    f64 limit = nm::f64_2_2();
    f64 phase_d = (f64)phase;
    nm::view::MtxFView(section).m11() = phase;
    if (limit < phase_d) {
        phase = (f32)(phase_d - nm::f64_4());
    }
    nm::view::MtxFView(section).m11() = phase;
    f32 mag = (phase < 0.0f) ? -phase : phase;
    return nm::view::MtxFView(section).m13() * (f32)((f64)mag - nm::f64_1_19());
}

// func_800E1540 (set_picture_pixel_4bit)
// Sets one pixel of a 4-bit picture to `colour`; ignores out-of-range coordinates and
// pictures of kind 0x100.
void eng_set_picture_pixel_4bit(P<void> picture, u32 x, u32 y, s32 colour) {
    s32 width = 1 << (nm::view::PartTexInfoView(picture).width() & 31);
    s32 height = 1 << (nm::view::PartTexInfoView(picture).height() & 31);
    if ((s32)x < 0 || width < (s32)x) {
        return;
    }
    if ((s32)y < 0 || height < (s32)y) {
        return;
    }
    if (nm::view::PartTexInfoView(picture).kind_2() == 0x100u) {
        return;
    }
    u8 nibble = (u8)(colour & 0xF);
    P<u8> dst = picture + 8 + ((s32)((y * (u32)width) + x) / 2);
    if (!(x & 1u)) {
        *dst = (u8)((*dst & 0x0Fu) | (nibble << 4));
    } else {
        *dst = (u8)((*dst & 0xF0u) | nibble);
    }
}

// func_80109264 (clear_picks)
// Clears all 50 selection picks and their extras and resets the pick counters.
void eng_clear_picks(void) {
    u32 extra = nm::addr::select_pick_extras;
    for (s32 i = 0; i < 0x32; ++i, extra += 0xCu) {
        native::sh_set_pick(i, -1, -1);
        native::ovl_reset_pick_extra((s32)extra);
    }
    nm::picks_placed() = 0;
    nm::select_current_team_first_pick() = 0;
}

// func_8010E604 (play_scene_music)
// Plays the scene's song: song 0 stops music, a positive id starts it, negative does nothing.
void eng_play_scene_music(void) {
    s32 song = nm::scene_song();
    if (song < 0) {
        return;
    }
    if (song == 0) {
        native::media_play_song(0, 0, 0);
    } else {
        native::media_play_song(song, 0x20, 0x50);
    }
}

// func_80122D88 (draw_picture_in_quad)
// Loads a menu picture and draws it into the rectangle given by the `xs` / `ys` spans.
void eng_draw_picture_in_quad_dl(u32& dl, s32 picture, s32 x0, s32 x1, s32 y0, s32 y1) {
    s32 pic = native::gta_load_menu_picture_block_dl(dl, picture);
    if (pic != 0) {
        native::tfs_draw_quad_from_spans_dl(
            dl,
            x0,
            x1,
            y0,
            y1,
            0,
            0,
            (s32)nm::view::PictureFileView(pic).width(),
            (s32)nm::view::PictureFileView(pic).height());
    }
}

void eng_draw_picture_in_quad(P<s32> display_list, s32 picture, s32 xs, s32 ys) {
    u32 dl = static_cast<u32>(*display_list);
    eng_draw_picture_in_quad_dl(
        dl,
        picture,
        nm::view::QuadSpanView(xs).start(),
        nm::view::QuadSpanView(xs).end(),
        nm::view::QuadSpanView(ys).start(),
        nm::view::QuadSpanView(ys).end());
    *display_list = static_cast<s32>(dl);
}

// func_8012AA4C (player_setup_box_spans)
// Computes the screen spans of a player-setup box centred on the definition's point, in
// normal or big size, scaled to screen units.
void eng_player_setup_box_spans(P<void> def, P<void> xs, P<void> ys, s32 big) {
    s32 half_w = (big != 0) ? 0x12 : 0x10;
    s32 half_h = (big != 0) ? 0x0C : 0x0B;
    f64 sx = nm::f64_0p5625();
    f64 sy = nm::f64_0p6000000000000001();
    s32 dx = nm::view::S8PairView(def).first();
    s32 dy = nm::view::S8PairView(def).second();
    nm::view::Span2iView(xs).start() = LIFT_TRUNC_W_D((f64)(dx - half_w) * sx);
    nm::view::Span2iView(xs).end() = LIFT_TRUNC_W_D((f64)(dx + half_w) * sx);
    nm::view::Span2iView(ys).start() = LIFT_TRUNC_W_D((f64)(dy - half_h) * sy);
    nm::view::Span2iView(ys).end() = LIFT_TRUNC_W_D((f64)(dy + half_h) * sy);
}

// func_800033B8 (clear_frame_buffers)
// Zeroes both frame buffers.
void eng_clear_frame_buffers(void) {
    for (u32 i = 0; i <= 0xE0FFu; ++i) {
        *P<s32>(nm::addr::frame_buffer_a + i * 4u) = 0;
    }
    for (u32 i = 0; i <= 0xE0FFu; ++i) {
        *P<s32>(kAddrFrameBufferB + i * 4u) = 0;
    }
}

// func_80010980 (alloc_pool_points)
// Reserves `count` 16-byte points from a mesh pool (0 if it would overflow); with no pool,
// allocates them from the heap.
s32 eng_alloc_pool_points(P<void> pool, s32 count) {
    if (pool.a == 0) {
        return static_cast<s32>(native::mem_heap_alloc((count & 0xFFFF) * 0x10));
    }
    const u32 used = static_cast<u32>(nm::view::MeshPoolView(pool).points_used());
    const s32 base = nm::view::MeshPoolView(pool).points();
    const u32 room = static_cast<u32>(nm::view::MeshPoolView(pool).point_room());
    const u32 next = used + static_cast<u32>(count & 0xFFFF);
    if (base == 0 || next > room) return 0;
    nm::view::MeshPoolView(pool).points_used() = static_cast<u16>(next);
    return base + static_cast<s32>(used) * 0x10;
}

// func_800109E8 (alloc_pool_commands)
// Reserves `count` 8-byte display-list commands from a mesh pool, or from the heap.
s32 eng_alloc_pool_commands(P<void> pool, s32 count) {
    if (pool.a == 0) {
        return static_cast<s32>(native::mem_heap_alloc((count & 0xFFFF) * 8));
    }
    const u32 used = static_cast<u32>(nm::view::MeshPoolView(pool).commands_used());
    const s32 base = nm::view::MeshPoolView(pool).commands();
    const u32 room = static_cast<u32>(nm::view::MeshPoolView(pool).command_room());
    const u32 next = used + static_cast<u32>(count & 0xFFFF);
    if (base == 0 || next > room) return 0;
    nm::view::MeshPoolView(pool).commands_used() = static_cast<u16>(next);
    return base + static_cast<s32>(used) * 8;
}

// func_80027C44 (set_script_reverb_control)
// Allows or disallows script-controlled reverb; when disabling, first queues a command
// restoring the remembered preset and only commits if it was queued.
void eng_set_script_reverb_control(s32 enabled) {
    s32 queued = 1;
    if (enabled == 0) {
        s32 preset = nm::remembered_reverb_preset();
        nm::remembered_reverb_preset() = preset;
        queued = native::gta_queue_sound_command_native(2, preset);
    }
    if (queued != 0) {
        nm::sound_script_reverb_allowed() = enabled;
    }
}

// func_8002A0E4 (script_set_fine_tune)
// Sound-script opcode: reads a signed fine-tune byte (hundredths) and applies the change to
// the channel's pitch offset. Returns the next script address.
P<void> eng_script_set_fine_tune(P<void> channel, P<u8> script) {
    s32 tune = (s32)(s8)*script;
    f64 denom = nm::f64_100_2();
    f32 old_ft = nm::view::SoundChannelView(channel).fine_tune();
    f32 old_po = nm::view::SoundChannelView(channel).pitch_offset();
    f32 new_ft = (f32)((f64)(f32)tune / denom);
    nm::view::SoundChannelView(channel).fine_tune() = new_ft;
    nm::view::SoundChannelView(channel).pitch_offset() = (old_po - old_ft) + new_ft;
    return script + 1;
}

// func_80030F94 (al_resample_new)
// Initialises a resampler filter: installs its callbacks, allocates its state block and
// resets ratio and flags.
void eng_al_resample_new(s32 resampler, s32 heap) {
    native::misc_al_filter_new(resampler, (s32)nm::addr::fn_al_resample_pull, (s32)nm::addr::fn_al_resample_param, 1);
    s32 block = native::mem_al_heap_alloc(heap, 1, 0x20);
    nm::view::ALResamplerView(resampler).state_i() = block;
    nm::view::ALResamplerView(resampler).delta_i() = 0;
    nm::view::ALResamplerView(resampler).first() = 1;
    nm::view::ALResamplerView(resampler).motion() = 0;
    nm::view::ALResamplerView(resampler).unity_pitch() = 0;
    nm::view::ALResamplerView(resampler).ctrl_list_i() = 0;
    nm::view::ALResamplerView(resampler).ctrl_tail_i() = 0;
    nm::view::ALResamplerView(resampler).ratio() = 1.0f;
}

// func_8003A1FC (pfs_release_pages)
// Frees a chain of Controller Pak pages within one bank, marking each as free (3), and
// reports the word that ended the chain through `last_page`.
s32 eng_pfs_release_pages(P<void> pfs, s32 inode, s32 start_page, s32 bank, P<u16> last_page) {
    u32 page_word = ((u32)bank << 8) | ((u32)start_page & 0xFFu);
    u16 next_word = 0;
    for (;;) {
        u32 slot_addr = (u32)inode + (page_word & 0xFFu) * 2u;
        next_word = *P<u16>(slot_addr);
        *P<s16>(slot_addr) = 3;
        if ((s32)next_word >= nm::view::OSPfsView(pfs).inode_start_page() && ((u32)next_word >> 8) == ((u32)bank & 0xFFu)) {
            page_word = next_word;
            continue;
        }
        break;
    }
    *last_page = next_word;
    return 0;
}

// func_800F117C (prefixed_number_text)
// Cached texture for a number with its prefix (story screens).
s32 eng_prefixed_number_text(s32 value) {
    s32 rec = native::gta_make_text_texture(value, 0x1D);
    if (rec == 0) {
        return (s32)nm::addr::story_empty_text;
    }
    if (*P<u8>((u32)rec) == 0xFFu) {
        native::misc_format_prefixed_number(rec, value);
    }
    return rec;
}

// func_80112AFC (ampersand_prefixed_text)
// Cached texture for `text` with an ampersand prefix.
s32 eng_ampersand_prefixed_text(s32 text) {
    s32 rec = native::gta_make_text_texture(text, 0x1A);
    if (rec == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    if (*P<u8>((u32)rec) == 0xFFu) {
        native::misc_write_ampersand_prefixed_text(rec, text);
    }
    return rec;
}

// func_801130B8 (entrant_ordinal_text)
// Cached texture for an entrant's ordinal label.
s32 eng_entrant_ordinal_text(s32 n) {
    s32 rec = native::gta_make_text_texture(n | 0x10000, 0x12);
    if (rec == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    if (*P<u8>((u32)rec) == 0xFFu) {
        native::core_write_entrant_ordinal_text(rec, n);
    }
    return rec;
}

// func_801131CC (place_text)
// Cached texture for a finishing-place label.
s32 eng_place_text(s32 n) {
    s32 rec = native::gta_make_text_texture(n | 0x10000, 0x16);
    if (rec == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    if (*P<u8>((u32)rec) == 0xFFu) {
        native::rom_write_place_text(rec, n);
    }
    return rec;
}

// func_8011C8C0 (draw_row_wobbling_quad)
// Draws a menu row's label quad displaced by the row's current wobble offsets.
void eng_draw_row_wobbling_quad(P<s32> display_list, P<void> row, s32 row_style_point, s32 point_b) {
    const s32 phase = nm::view::MenuRowView(row).wobble_phase();
    const s32 p3 = phase - 3;
    const s32 p4 = p3 - 1;
    const s32 wx0 = -*P<s32>(nm::addr::wobble_table + static_cast<u32>((phase & 0xF) * 4));
    const s32 wx1 = *P<s32>(nm::addr::wobble_table + static_cast<u32>((p3 & 0xF) * 4));
    const s32 wy0 = -*P<s32>(nm::addr::wobble_table + static_cast<u32>((p4 & 0xF) * 4));
    const s32 wy1 = *P<s32>(nm::addr::wobble_table + static_cast<u32>(((p4 - 3) & 0xF) * 4));

    const u32 gfx = static_cast<u32>(*display_list);
    const s32 vtx_cur = nm::menu_vertex_cursor();
    nm::view::GfxView(gfx).w0() = 0x01004008;
    nm::view::GfxView(gfx).w1() = native::os_virtual_to_physical(vtx_cur);

    s16 px[2], py[2];
    u16 ps[2], pt[2];
    for (s32 k = 0; k < 2; ++k) {
        const u32 paddr = static_cast<u32>(row_style_point + (2 + k) * 8);
        px[k] = nm::view::VertexView(paddr).x();
        py[k] = nm::view::VertexView(paddr).y();
        ps[k] = static_cast<u16>(nm::view::VertexView(paddr).z());
        pt[k] = nm::view::VertexView(paddr).flag();
    }

    const s32 vtx_cur2 = nm::menu_vertex_cursor();
    nm::menu_vertex_cursor() = vtx_cur2 + 0x10;

    const s32 x0 = static_cast<s32>(px[0]) + wx0;
    const s32 y0 = static_cast<s32>(py[0]) + wy0;
    const s32 x1 = static_cast<s32>(px[1]) + wx1;
    const s32 y1 = static_cast<s32>(py[1]) + wy1;
    s32 s0, t0, s1, t1;
    if (point_b != 0) {
        s0 = 0;
        t0 = 0;
        s1 = static_cast<s32>(nm::view::PictureFileView(static_cast<u32>(point_b)).width());
        t1 = static_cast<s32>(nm::view::PictureFileView(static_cast<u32>(point_b)).height());
    } else {
        s0 = static_cast<s32>(static_cast<s16>(ps[0])) >> 5;
        t0 = static_cast<s32>(static_cast<s16>(pt[0])) >> 5;
        s1 = static_cast<s32>(static_cast<s16>(ps[1])) >> 5;
        t1 = static_cast<s32>(static_cast<s16>(pt[1])) >> 5;
    }

    native::awa_fill_quad_vertices(P<void>(static_cast<u32>(vtx_cur2)), x0, y0, x1, static_cast<u16>(y1), s0, t0, s1, t1);
    nm::menu_vertex_cursor() = nm::menu_vertex_cursor() + 0x30;
    *display_list = static_cast<s32>(gfx + 8u);
}

// func_80120B48 (two_column_line_places)
// Computes the x/y spans of a text line laid out at 14 pixels per line; with flag 0x80
// lines wrap into two columns of seven.
void eng_two_column_line_places(P<void> origins, P<void> x, P<void> y, s32 line, s32 flags) {
    nm::view::Span2iView(x).start() = nm::view::RowStylePointView(origins)[0].x();
    nm::view::Span2iView(x).end() = nm::view::RowStylePointView(origins)[3].x();
    if (flags & 0x80) {
        s32 ly = (((line % 7) * 2) + 2) * 7;
        nm::view::Span2iView(y).start() = nm::view::RowStylePointView(origins)[0].y() + ly;
        nm::view::Span2iView(y).end() = nm::view::RowStylePointView(origins)[3].y() + ly;
        if (line >= 7) {
            nm::view::Span2iView(x).start() = 0;
        } else {
            nm::view::Span2iView(x).end() = 0;
        }
        return;
    }
    s32 ly = ((line * 2) + 2) * 7;
    nm::view::Span2iView(y).start() = nm::view::RowStylePointView(origins)[0].y() + ly;
    nm::view::Span2iView(y).end() = nm::view::RowStylePointView(origins)[3].y() + ly;
}

// func_80122AB0 (tick_e3_timer)
// Per-slot countdown: mode 0 arms it to 60 frames; mode 1 ticks it and clears the
// wrestler's timed flag when it has run out.
void eng_tick_e3_timer(P<void> wrestler, s32 mode) {
    if (mode == 0) {
        *P<s32>(nm::addr::e3_timers + (u32)(nm::view::WrestlerView(wrestler).slot() * 4)) = 0x3C;
        return;
    }
    if (mode != 1) {
        return;
    }
    u32 addr = nm::addr::e3_timers + (u32)(nm::view::WrestlerView(wrestler).slot() * 4);
    s32 cur = *P<s32>(addr);
    if (cur <= 0) {
        nm::view::WrestlerView(wrestler).timed_flag() = 0;
    } else {
        *P<s32>(addr) = cur - 1;
    }
}

// func_8013E3CC (place_key_cursor_on_char)
// Converts a character index into keyboard cursor coordinates (5 columns, 6 rows per page).
void eng_place_key_cursor_on_char(void) {
    s32 ch = native::util_always_zero_8011357C();
    s32 idx;
    if (ch - 1 >= 0x25) {
        idx = ch + 1;
    } else {
        idx = (ch - 1) + ((ch - 1) >= 0x24 ? 1 : 0);
    }
    s32 page = idx / 30;
    nm::page_word_a() = (idx % 5) + page * 5;
    nm::page_word_b() = (idx / 5) - page * 6;
}

} // namespace native
