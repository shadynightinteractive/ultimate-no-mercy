// native_rom_misc_helpers.cpp -- Clean native C++ graphics/vertex builders, sound/synth
// setup, OS/queue/lock wrappers, text prefixing, and scene helpers (Batch 73: 80 functions).

#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "nm_views.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "native_direct_call.h"

extern "C" {
void __osDisableInt_recomp(uint8_t* rdram, recomp_context* ctx);
void __osRestoreInt_recomp(uint8_t* rdram, recomp_context* ctx);
void osCreateMesgQueue_recomp(uint8_t* rdram, recomp_context* ctx);
void osGetCount_recomp(uint8_t* rdram, recomp_context* ctx);
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void func_8003CDDC(uint8_t* rdram, recomp_context* ctx); // os_enqueue_and_yield
}

namespace {

constexpr u32 kAddrTransferPakPfs = nm::addr::gb_pak_pfs;

// Reads a signed 32-bit word from guest memory.
inline s32 rd_s32(u32 a) { return *P<s32>(a); }
// Reads an unsigned 32-bit word from guest memory.
inline u32 rd_u32(u32 a) { return *P<u32>(a); }
// Writes a signed 32-bit word to guest memory.
inline void wr_s32(u32 a, s32 v) { *P<s32>(a) = v; }
// Writes an unsigned 32-bit word to guest memory.
inline void wr_u32(u32 a, u32 v) { *P<u32>(a) = v; }

} // namespace

namespace native {

// func_80009934 (measure_text)
// Measures text in a style without keeping the line breaks.
// Returns the line-measuring routine's result.
s32 misc_measure_text(s32 text, s32 style, s32 max_lines) {
    return native::gam_measure_text_lines_host(text, style & 0xFFFF, nullptr, max_lines);
}

// func_8000AD94 (superstar_ability)
// Returns ability `index` of a Superstar by querying the packed moveset (query kind 1).
s32 misc_superstar_ability(s32 id, s32 index) {
    s32 mv = native::wh_superstar_moveset(id);
    return nm_arg<s32>(native::lkd_unpack_moveset_query(mv, 1, index));
}

// func_8000BBD0 (entrance_video)
// Returns the entrance video number (byte at +0x4C) from the Superstar's roster record for that costume.
u32 misc_entrance_video(s32 id, s32 costume) {
    s32 rec = native::mn_superstar_roster_record(id, costume);
    return (u32)*P<u8>((u32)rec + 0x4Cu);
}

// func_80029F58 (script_set_release_gap)
// Sound script command: sets the release gap from a one-byte operand and clears the hold time.
// Returns the script pointer past the operand.
P<void> misc_script_set_release_gap(P<void> channel, P<u8> script) {
    u8 val = *script;
    nm::view::SoundChannelView(channel).hold_time() = 0;
    nm::view::SoundChannelView(channel).release_gap() = (s16)val;
    return P<void>(script.a + 1u);
}

// func_8002A230 (script_set_velocity)
// Sound script command: sets a fixed velocity from a one-byte operand and turns off per-note velocity.
P<void> misc_script_set_velocity(P<void> channel, P<u8> script) {
    u8 val = *script;
    nm::view::SoundChannelView(channel).velocity_per_note() = 0;
    nm::view::SoundChannelView(channel).fixed_velocity() = val;
    return P<void>(script.a + 1u);
}

// func_8002A244 (script_set_pan)
// Sound script command: sets the pan to half the operand byte and invalidates the last-sent pan.
P<void> misc_script_set_pan(P<void> channel, P<u8> script) {
    u8 val = *script;
    nm::view::SoundChannelView(channel).last_pan() = (s8)0xFF;
    nm::view::SoundChannelView(channel).pan() = (s8)(val >> 1);
    return P<void>(script.a + 1u);
}

// func_8002D21C (n_al_resample_param)
// n_audio resampler parameter handler: forwards to the load filter's parameter routine; returns 0.
s32 misc_n_al_resample_param(s32 filter, s32 param_id, s32 param) {
    native::gea_n_al_load_param(filter, param_id, param);
    return 0;
}

// func_800329F0 (al_filter_new)
// Initializes an audio filter header: handler, set-param routine and type, with links and in/out counts zeroed.
void misc_al_filter_new(P<void> filter, s32 handler, s32 set_param, s32 filter_type) {
    wr_s32(filter.a + 0x0u, 0);
    wr_s32(filter.a + 0x4u, handler);
    wr_s32(filter.a + 0x8u, set_param);
    nm::view::ALLoadFilterView(filter).inp() = 0;    nm::view::ALLoadFilterView(filter).outp() = 0;    wr_s32(filter.a + 0x10u, filter_type);
}

// func_80033AA0 (al_init)
// Initializes the audio library once: stores the globals pointer and creates the synthesizer.
void misc_al_init(s32 globals, s32 config) {
    if (rd_s32(nm::addr::al_globals) == 0) {
        wr_s32(nm::addr::al_globals, globals);
        native::caa_al_syn_new(globals, config);
    }
}

// func_80033ACC (al_close)
// Shuts the audio library down if it is running: deletes the synthesizer and clears the globals pointer.
void misc_al_close(s32 globals) {
    if (rd_s32(nm::addr::al_globals) != 0) {
        native::util_al_syn_delete(globals);
        wr_s32(nm::addr::al_globals, 0);
    }
}

// func_8003CF2C (pop_thread)
// Pops the first thread off a thread queue: the head is replaced by its next link and the old head returned.
s32 misc_pop_thread(P<s32> queue) {
    s32 val = *queue;
    *queue = rd_s32((u32)val);
    return val;
}

// func_8003D0D0 (set_global_int_mask)
// Sets bits in the OS global interrupt mask, with interrupts disabled around the update.
void misc_set_global_int_mask(s32 mask) {
    native::os_disable_int();
    wr_s32(nm::addr::global_int_mask, rd_s32(nm::addr::global_int_mask) | mask);
    native::os_restore_int();
}

// func_8003D110 (reset_global_int_mask)
// Clears bits in the OS global interrupt mask (bits 0x401 always stay set), with interrupts disabled around the update.
void misc_reset_global_int_mask(s32 mask) {
    native::os_disable_int();
    wr_s32(nm::addr::global_int_mask, rd_s32(nm::addr::global_int_mask) & (~mask | 0x401));
    native::os_restore_int();
}

// func_800D9DD0 (short_delay)
// Empty delay stub; does nothing.
void misc_short_delay(void) {}

// func_800E2C44 (store_flag_bits_in_save)
// Copies the 0x19 bytes of flag bits into the save image at +0x6B67 and writes the save.
void misc_store_flag_bits_in_save(void) {
    native::mem_copy_memory((s32)nm::addr::flag_bits, rd_s32(nm::addr::save_image) + 0x6B67, 0x19);
    native::gameplay_save_write();
}

// func_800EDA98 (add_file_down_time_to_lying_target)
// Animation step helper: if the step's target is lying (state 0x31 or 0x32), adds the acting
// wrestler's animation parameter to the target's down timer.
void misc_add_file_down_time_to_lying_target(P<void> step) {
    u32 target = static_cast<u32>(P<void>(nm::view::StepContextView(step).target_record()).a);
    if ((u32)(nm::view::WrestlerView(target).state() - 0x31) < 2u) {
        u32 his = static_cast<u32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        nm::view::WrestlerView(target).down_timer() = (u16)(static_cast<u16>(nm::view::WrestlerView(target).down_timer()) + (u16)nm::view::WrestlerView(his).anim_param());
    }
}

// func_80106798 (scene_overlay_frame)
// Per-frame scene overlay hook; forwards to the intro frame hook.
s32 misc_scene_overlay_frame(void) {
    return native::hooks_intro_frame();
}

// func_8010746C (set_env_red)
// Appends a "set environment colour" command for opaque red to the menu display list.
void misc_set_env_red(void) {
    u32 gfx = rd_u32(nm::addr::menu_display_list);
    wr_u32(nm::addr::menu_display_list, gfx + 8u);
    wr_u32(gfx + 0u, 0xFB000000u);
    wr_u32(gfx + 4u, 0xFF0000FFu);
}

// func_8012C9B0 (push_out_of_walls_carrying_until_frame)
// Pushes a wrestler out of walls using the wrestler's own point block at +0x2E8 and a wall mask.
// Returns the worker's result as 16 bits.
s32 misc_push_out_of_walls_carrying_until_frame(s32 wrestler, s32 carry_a, s32 carry_b, s32 softness, u16 wall_mask, s32 mode) {
    return native::otf_push_out_of_walls_worker(wrestler, carry_a, carry_b, nm_arg<f32>(softness), P<void>(wrestler + 0x2E8), 0, 0, (s32)wall_mask, mode, 1) & 0xFFFF;
}

// func_8012C9F4 (push_out_of_walls_with_point)
// Pushes a wrestler out of walls against a single supplied point; returns the worker's 16-bit result.
s32 misc_push_out_of_walls_with_point(s32 wrestler, s32 carry_a, s32 carry_b, s32 softness, s32 point, s32 mode) {
    return native::otf_push_out_of_walls_worker(wrestler, carry_a, carry_b, nm_arg<f32>(softness), 0, 0, point, 0, mode, 1) & 0xFFFF;
}

// func_8012CA34 (push_out_of_walls_with_points)
// Pushes a wrestler out of walls against a supplied set of three points; returns the worker's 16-bit result.
s32 misc_push_out_of_walls_with_points(s32 wrestler, s32 carry_a, s32 softness, s32 points3, s32 mode) {
    return native::otf_push_out_of_walls_worker(wrestler, carry_a, 0, nm_arg<f32>(softness), 0, points3, 0, 0, mode, 1) & 0xFFFF;
}

// func_80003050 (hand_frame_to_graphics_thread)
// Hands a frame record to the graphics thread and blocks until it replies.
void misc_hand_frame_to_graphics_thread(s32 frame_record) {
    wr_s32(nm::addr::graphics_task_frame, frame_record);
    native::os_send_mesg((s32)nm::addr::graphics_request_queue, 0, 1);
    native::os_recv_mesg((s32)nm::addr::graphics_reply_queue, 0, 1);
}

// func_80003094 (wait_for_graphics_thread_80003094)
// Sends the graphics thread an empty frame (record 0) and blocks until it replies.
void misc_wait_for_graphics_thread_80003094(void) {
    wr_s32(nm::addr::graphics_task_frame, 0);
    native::os_send_mesg((s32)nm::addr::graphics_request_queue, 0, 1);
    native::os_recv_mesg((s32)nm::addr::graphics_reply_queue, 0, 1);
}

// func_800030F4 (wait_for_graphics_thread)
// Sends the graphics thread an empty frame (record 0) and blocks until it replies (duplicate routine).
void misc_wait_for_graphics_thread(void) {
    wr_s32(nm::addr::graphics_task_frame, 0);
    native::os_send_mesg((s32)nm::addr::graphics_request_queue, 0, 1);
    native::os_recv_mesg((s32)nm::addr::graphics_reply_queue, 0, 1);
}

// func_8000512C (close_transfer_pak)
// If the Transfer Pak lock is held, powers the pak down, releases the shared lock and clears the flag.
void misc_close_transfer_pak(void) {
    if (rd_s32(nm::addr::transfer_pak_lock) != 0) {
        native::hfs_gb_pak_power(P<void>((s32)kAddrTransferPakPfs), 0);
        native::sh_release_shared_lock();
        wr_s32(nm::addr::transfer_pak_lock, 0);
    }
}

// func_800056A4 (absolute_value)
// Integer absolute value.
s32 misc_absolute_value(s32 value) { return (value < 0) ? -value : value; }

// func_8000C548 (set_up_bone)
// Initializes a bone with the given kind and position, then clears its part.
void misc_set_up_bone(s32 bone, s32 part, s32 kind, s32 x, s32 y, s32 z) {
    native::eng_init_bone(bone, (s32)(s8)kind, x, y, z);
    native::mem_clear_part(part);
}

// func_8000CA18 (set_part_picture)
// Loads a part's texture and palette files and writes the part's texture commands.
void misc_set_part_picture(s32 part, s32 texture, s32 palette) {
    native::glc_load_part_picture_files(part, (s32)(s16)texture, (s32)(s16)palette);
    native::cfg_write_part_texture_commands(part, 0);
}

// func_80029CD0 (script_end)
// Sound script end command: clears the channel's script and playback words; returns 0 to stop the script.
s32 misc_script_end(P<void> channel) {
    nm::view::SoundChannelView(channel.a).level_track() = 0;
    nm::view::SoundChannelView(channel.a).bend_track() = 0;
    nm::view::SoundChannelView(channel.a).song() = 0;
    nm::view::SoundChannelView(channel.a).bank() = 0;
    nm::view::SoundChannelView(channel.a).handle() = 0;
    nm::view::SoundChannelView(channel.a).wave_table() = 0;
    return 0;
}

// func_8002A1E0 (script_set_gate)
// Sound script command: sets the gate's on level, on frames and off frames from three operand bytes.
P<void> misc_script_set_gate(P<void> channel, P<void> script) {
    nm::view::SoundChannelView(channel.a).gate_on_level() = nm::view::ColourRgb8View(script).r();
    nm::view::SoundChannelView(channel.a).gate_on_frames() = nm::view::ColourRgb8View(script).g();
    nm::view::SoundChannelView(channel.a).gate_off_frames() = nm::view::ColourRgb8View(script).b();
    return P<void>(script.a + 3u);
}

// func_8002DC74 (n_al_close)
// Shuts n_audio down if it is running: deletes the synthesizer and clears the globals and synth pointers.
void misc_n_al_close(void) {
    if (rd_s32(nm::addr::n_al_globals) != 0) {
        native::util_n_al_syn_delete();
        wr_s32(nm::addr::n_al_globals, 0);
        wr_s32(nm::addr::n_synth, 0);
    }
}

// func_800326C8 (ldexp_double)
// Scales a double by 2^(exponent & 31); an exponent of 0 returns the value unchanged.
f64 misc_ldexp_double(f64 value, s32 exponent) {
    if (exponent != 0) {
        value *= (f64)(1 << (exponent & 31));
    }
    return value;
}

// func_80037840 (yield_thread)
// Yields the processor: marks the running thread runnable (state 2) and reschedules, with interrupts disabled.
void misc_yield_thread(void) {
    native::os_disable_int();
    *P<s16>(rd_u32(nm::addr::os_running_thread) + 0x10u) = 2;
    native::rom_os_enqueue_and_yield();
    native::os_restore_int();
}

// func_8003D230 (pi_get_command_queue)
// Returns the PI command queue, or 0 when the PI device manager is not active.
s32 misc_pi_get_command_queue(void) {
    return (rd_s32(nm::addr::pi_device_manager_active) != 0) ? rd_s32(nm::addr::pi_device_manager_queue) : 0;
}

// func_8003D640 (times_64_or_128)
// Multiplies count by 64, or by 128 when the mode flag is set.
s32 misc_times_64_or_128(s32 count) {
    return (rd_s32(nm::addr::shift64_or128_flag) == 0) ? (count << 6) : (count << 7);
}

// func_800DD614 (request_text)
// Requests a piece of on-screen text; forwards to the sprite request hook.
void misc_request_text(s32 text, s32 x, s32 y, s32 key, s32 flags) {
    native::hooks_sprite_request(text, x, y, key, flags);
}

// func_800E0660 (picture_palette_and_pixels)
// Splits a picture into its parts: the palette starts at +0x10 and the pixels follow the palette
// entries (count at +0xA, two bytes each). Returns the picture pointer.
nm::PictureData misc_picture_palette_and_pixels_native(s32 picture) {
    const s32 palette = picture + 0x10;
    const s32 pixels = palette + (s32)((u32)*P<u16>((u32)picture + 0xAu) * 2u);
    return { picture, pixels, palette };
}

s32 misc_picture_palette_and_pixels(s32 picture, P<s32> pixels, P<s32> palette) {
    const nm::PictureData d = misc_picture_palette_and_pixels_native(picture);
    *palette = d.palette;
    *pixels = d.pixels;
    return d.picture;
}

// func_800E15E0 (bitmap_bit)
// Tests pixel (x, y) in a 1-bit bitmap that is 160 pixels wide (data starts at +4); non-zero if set.
s32 misc_bitmap_bit(s32 bitmap, s32 x, s32 y) {
    s32 idx = y * 0xA0 + x;
    if (idx < 0) idx += 7;
    return (s32)(*P<u8>((u32)bitmap + 4u + (u32)(idx >> 3)) & (0x80u >> (x & 7)));
}

// func_800E451C (load_money_from_save)
// Loads the player's money and the mall discount level from the save image.
void misc_load_money_from_save(void) {
    u32 img = rd_u32(nm::addr::save_image);
    s32 money = nm::view::SaveImageView(img).money();
    nm::mall_discount_level() = nm::view::SaveImageView(img).byte_6b83();
    nm::money() = static_cast<s32>(money);
}

// func_800F1138 (format_prefixed_number)
// Writes the chapter prefix text followed by a formatted number into `out`, null-terminated.
void misc_format_prefixed_number(s32 out, s32 value) {
    s32 mid = static_cast<s32>(native::str_copy(out, (s32)nm::addr::text_chapter).a);
    s32 end = static_cast<s32>(native::glc_format_number(mid, value, 0).a);
    *P<s8>((u32)end) = 0;
}

// func_801068F8 (queue_sequence_23)
// Queues front-end sequence 0x23 with the given after-match kind, resetting the save screen state
// and setting the game loop route flags to 0x22.
void misc_queue_sequence_23(s32 value) {
    nm::after_match_kind_queue_1() = (s8)0xFF;
    wr_s32(nm::addr::save_state, 9);
    nm::front_end_sequence() = 0x23;
    nm::after_match_kind_queue() = (s8)value;
    wr_s32(nm::addr::save_screen_kind, 0);
    wr_s32(nm::addr::save_request, 0);
    wr_s32(nm::addr::game_loop_route_flags, 0x22);
}

// func_8010CB60 (write_with_text)
// Writes the "with" text followed by the partner's name into `out`, null-terminated.
void misc_write_with_text(s32 out, s32 partner_name) {
    s32 mid = static_cast<s32>(native::str_copy(out, (s32)nm::addr::text4_with).a);
    s32 end = static_cast<s32>(native::str_copy(mid, partner_name).a);
    *P<s8>((u32)end) = 0;
}

// func_80112A0C (write_w_prefixed_text)
// Writes the "w/" prefix followed by the text into `dest`, null-terminated.
void misc_write_w_prefixed_text(s32 dest, s32 text) {
    s32 mid = static_cast<s32>(native::str_copy(dest, (s32)nm::addr::w_slash_prefix_text).a);
    s32 end = static_cast<s32>(native::str_copy(mid, text).a);
    *P<s8>((u32)end) = 0;
}

// func_80112ABC (write_ampersand_prefixed_text)
// Writes the "&" prefix followed by the text into `dest`, null-terminated.
void misc_write_ampersand_prefixed_text(s32 dest, s32 text) {
    s32 mid = static_cast<s32>(native::str_copy(dest, (s32)nm::addr::ampersand_prefix_text).a);
    s32 end = static_cast<s32>(native::str_copy(mid, text).a);
    *P<s8>((u32)end) = 0;
}

// func_8011BE40 (fill_white_vertex)
// Fills a vertex at (x, y, 0) with opaque white.
void misc_fill_white_vertex(P<void> vtx, s32 x, s32 y) {
    nm::view::VertexView(vtx.a).x() = (s16)x;
    nm::view::VertexView(vtx.a).y() = (s16)y;
    nm::view::VertexView(vtx.a).z() = 0;
    nm::view::VertexView(vtx.a).r() = 0xFFu;
    nm::view::VertexView(vtx.a).g() = 0xFFu;
    nm::view::VertexView(vtx.a).b() = 0xFFu;
    nm::view::VertexView(vtx.a).a_() = 0xFFu;
}

// func_8011C104 (fill_grey_vertex)
// Fills a vertex at (x, y, 0) with an opaque grey of the given level.
void misc_fill_grey_vertex(P<void> vtx, s32 x, s32 y, s32 level) {
    nm::view::VertexView(vtx.a).x() = (s16)x;
    nm::view::VertexView(vtx.a).y() = (s16)y;
    nm::view::VertexView(vtx.a).z() = 0;
    nm::view::VertexView(vtx).r() = (s8)level;
    nm::view::VertexView(vtx).g() = (s8)level;
    nm::view::VertexView(vtx).b() = (s8)level;
    nm::view::VertexView(vtx.a).a_() = 0xFFu;
}

// func_8011C1AC (fill_rgb_vertex)
// Fills a vertex at (x, y, 0) with an opaque RGB colour.
void misc_fill_rgb_vertex(P<void> vtx, s32 x, s32 y, s32 r, s32 g, s32 b) {
    nm::view::VertexView(vtx.a).x() = (s16)x;
    nm::view::VertexView(vtx.a).y() = (s16)y;
    nm::view::VertexView(vtx.a).z() = 0;
    nm::view::VertexView(vtx).r() = (s8)r;
    nm::view::VertexView(vtx).g() = (s8)g;
    nm::view::VertexView(vtx).b() = (s8)b;
    nm::view::VertexView(vtx.a).a_() = 0xFFu;
}

// func_8011C1D8 (fill_grey_alpha_vertex)
// Fills a vertex at (x, y, 0) with a grey level and an explicit alpha.
void misc_fill_grey_alpha_vertex(P<void> vtx, s32 x, s32 y, s32 level, s32 alpha) {
    nm::view::VertexView(vtx.a).x() = (s16)x;
    nm::view::VertexView(vtx.a).y() = (s16)y;
    nm::view::VertexView(vtx.a).z() = 0;
    nm::view::VertexView(vtx).r() = (s8)level;
    nm::view::VertexView(vtx).g() = (s8)level;
    nm::view::VertexView(vtx).b() = (s8)level;
    nm::view::VertexView(vtx).a_() = (s8)alpha;
}

// func_8012E0F0 (abs_float)
// Float absolute value.
f32 misc_abs_float(f32 value) { return ((f64)value >= 0.0) ? value : -value; }

// func_80144904 (get_4bit_pixel)
// Returns the 4-bit pixel at (x, y) from an image stored 256 pixels wide, two pixels per byte (high nibble first).
u32 misc_get_4bit_pixel(s32 pixels, s32 x, s32 y) {
    u8 byte = *P<u8>((u32)pixels + (u32)(((y << 8) + x) / 2));
    return ((x & 1) == 0) ? (u32)(byte >> 4) : (u32)(byte & 0xFu);
}

// func_80005BE4 (take_shared_lock)
// Takes the shared SI lock by waiting on the SI event queue; returns the queue's address.
s32 misc_take_shared_lock(void) {
    native::os_recv_mesg((s32)nm::addr::si_event_queue, 0, 1);
    nm::shared_lock_taken() = 1;
    return (s32)nm::addr::si_event_queue;
}

// func_8000BE8C (walk_shared_files)
// Walks the shared file list to its end without doing anything to the entries.
void misc_walk_shared_files(void) {
    u32 f = rd_u32(nm::addr::shared_files);
    while (f != 0u) {
        f = rd_u32(f);
    }
}

// func_8000D24C (set_draw_object_mesh)
// Attaches a mesh to a draw object: stores the point count and first point, marks the object active
// and sets the point pointer to base + first_point * 16 (or 0 when the count is zero).
void misc_set_draw_object_mesh(P<void> object, s32 base, s32 count, s32 first_point) {
    nm::view::DrawObjectView(object.a).point_count() = (s16)count;
    wr_s32(object.a + 0x0u, 1);
    nm::view::DrawObjectView(object.a).first_point() = (s16)first_point;
    wr_s32(object.a + 0x30u, ((count << 16) != 0) ? (base + ((s32)(first_point << 16) >> 12)) : 0);
}

// func_80028D48 (reset_channel_auto_pan)
// Restarts a channel's auto-pan: zero fraction, clock set to the note start and direction taken from bit 0x40 of the pan.
void misc_reset_channel_auto_pan(P<void> channel) {
    s32 note_start = nm::view::SoundChannelView(channel).note_start();
    u8 pan = static_cast<u8>(nm::view::SoundChannelView(channel).pan());
    nm::view::SoundChannelView(channel).auto_pan_fraction() = 0;
    nm::view::SoundChannelView(channel).auto_pan_clock() = note_start;
    nm::view::SoundChannelView(channel).auto_pan_direction() = (s8)(pan & 0x40u);
}

// func_80029D20 (script_set_glide)
// Sound script command: sets the glide length from a one-byte operand; a non-zero glide starts from the current note pitch.
P<void> misc_script_set_glide(P<void> channel, P<u8> script) {
    u8 val = *script;
    nm::view::SoundChannelView(channel.a).glide_frames() = val;
    if (val != 0u) {
        nm::view::SoundChannelView(channel.a).glide_pitch() = nm::view::SoundChannelView(channel.a).note_pitch();
    }
    return P<void>(script.a + 1u);
}

// func_80029F6C (script_set_hold_time)
// Sound script command: sets the hold time from a big-endian 16-bit operand and clears the release gap.
P<void> misc_script_set_hold_time(P<void> channel, P<void> script) {
    u8 b0 = nm::view::BytePairView(script).b0();
    u8 b1 = nm::view::BytePairView(script).b1();
    nm::view::SoundChannelView(channel).release_gap() = 0;
    nm::view::SoundChannelView(channel).hold_time() = (s16)(((u32)b0 << 8) | (u32)b1);
    return P<void>(script.a + 2u);
}

// func_8002F380 (pi_create_access_queue)
// Creates the PI access queue (one message deep) and posts the initial token that makes it available.
void misc_pi_create_access_queue(void) {
    wr_s32(nm::addr::pi_access_queue_made, 1);
    native::os_create_mesg_queue((s32)nm::addr::pi_access_queue, (s32)nm::addr::pi_access_message_buffer, 1);
    native::os_send_mesg((s32)nm::addr::pi_access_queue, 0, 0);
}

// func_800310D8 (al_save_new)
// Initializes an audio "save" filter (type 3) with its pull and parameter handlers.
void misc_al_save_new(s32 save) {
    native::misc_al_filter_new(save, (s32)nm::addr::fn_al_save_pull, (s32)nm::addr::fn_al_save_param, 3);
    wr_s32((u32)save + 0x14u, 0);
    wr_s32((u32)save + 0x18u, 1);
}

// func_80033A78 (al_save_param)
// Parameter handler of the save filter: id 1 sets the source link, id 6 sets the output address; returns 0.
s32 misc_al_save_param(P<void> filter, s32 param_id, s32 param) {
    if (param_id == 1) {
        wr_s32(filter.a + 0x0u, param);
    } else if (param_id == 6) {
        wr_s32(filter.a + 0x14u, param);
    }
    return 0;
}

// func_80036B28 (sprintf_output)
// sprintf output callback: copies `count` bytes to the destination and returns the advanced pointer.
s32 misc_sprintf_output(s32 destination, s32 source, s32 count) {
    native::mem_copy_bytes(destination, source, count);
    return destination + count;
}

// func_80037340 (si_create_access_queue)
// Creates the SI access queue (one message deep) and posts the initial token that makes it available.
void misc_si_create_access_queue(void) {
    wr_s32(nm::addr::si_access_queue_created, 1);
    native::os_create_mesg_queue((s32)nm::addr::si_access_queue, (s32)nm::addr::si_access_message_buffer, 1);
    native::os_send_mesg((s32)nm::addr::si_access_queue, 0, 0);
}

// func_800E43DC (store_remembered_choice)
// Copies one 4-byte remembered menu choice into the save image at +0x6BD0 and writes the save.
void misc_store_remembered_choice(s32 slot) {
    s32 off = slot * 4;
    native::mem_copy_memory((s32)(nm::addr::saved_remembered_choices + (u32)off), rd_s32(nm::addr::save_image) + off + 0x6BD0, 4);
    native::gameplay_save_write();
}

// func_801067B4 (init_scene_root_bone)
// Initializes the menu scene's root bone and builds its layer bones, remembering the returned child.
void misc_init_scene_root_bone(void) {
    native::eng_init_bone((s32)nm::addr::menu_root_bone, 0, 0, 0, 0);
    wr_s32(nm::addr::scene_root_bone_child, native::pmc_init_scene_layer_bones((s32)nm::addr::menu_root_bone));
}

// func_8010A070 (check_league_pair)
// Checks a league pairing: 4 if both indices are the same, -1 if both are valid entrant indices, otherwise 0.
s32 misc_check_league_pair(s32 a, u32 b) {
    if (a == (s32)b) return 4;
    if (a < 0) return 0;
    s32 cnt = (s32)nm::entrant_count();
    if (a >= cnt || (b >> 31) != 0u) return 0;
    return ((s32)b < cnt) ? -1 : 0;
}

// func_8010AC5C (negate_pick)
// Negates select pick i (12-byte entries) when its value is positive.
void misc_negate_pick(s32 i) {
    u32 off = (u32)(i * 0xC);
    s16 val = *P<s16>(nm::addr::select_picks + off);
    if (val > 0) {
        *P<s16>(nm::addr::select_picks + off) = (s16)-val;
    }
}

// func_8011B674 (restart_effect_particles)
// Resets the effect particles and, when effects are enabled, prewarms them.
void misc_restart_effect_particles(void) {
    native::eng_reset_effect_particles();
    if (rd_s32(nm::addr::effects_flag) != 0) {
        native::core_prewarm_effect_particles();
    }
}

// func_80141D0C (set_model_part_choice)
// Sets the chosen option for a model part in scene actor 0's looks.
void misc_set_model_part_choice(s32 part, s32 choice) {
    s32 looks = native::util_actor_looks(0);
    s32 entry = native::mn_looks_part_entry(part, looks);
    *P<s8>((u32)entry) = (s8)choice;
}

// func_8000CA58 (set_part_shared_picture)
// Gives a part a shared texture and shared palette file, then writes its texture commands.
void misc_set_part_shared_picture(P<void> part, s32 picture, s32 palette) {
    wr_s32(part.a + 0x20u, native::sls_acquire_shared_file(picture & 0xFFFF));
    wr_s32(part.a + 0x24u, native::sls_acquire_shared_palette_file(palette & 0xFFFF));
    native::cfg_write_part_texture_commands(P<void>((s32)part.a), 0);
}

// func_80027AD8 (set_up_sample_bank)
// Relocates a sample bank against its wave data and makes it the default bank if none is set yet.
void misc_set_up_sample_bank(s32 bank, s32 wave_data) {
    native::ama_relocate_sample_bank(bank, wave_data);
    if (rd_s32(nm::addr::default_sample_bank) == 0) {
        wr_s32(nm::addr::default_sample_bank, bank);
    }
}

// func_8002A8F8 (n_al_syn_alloc_fx)
// Creates an effect on one of the n_audio synth's auxiliary buses and returns the new effect pointer.
s32 misc_n_al_syn_alloc_fx(s32 bus, s32 config, s32 heap) {
    s32 bus_off = (s32)(bus << 16) >> 14;
    s32 main_bus = rd_s32(rd_u32(nm::addr::n_synth) + 0x34u);
    native::gta_n_al_fx_new(P<s32>(main_bus + bus_off + 0x24), config, heap);
    return rd_s32((u32)(rd_s32(rd_u32(nm::addr::n_synth) + 0x34u) + bus_off) + 0x24u);
}

// func_8002E820 (n_al_syn_alloc_fx_stock)
// Same as above, but builds the effect with the stock effect constructor.
s32 misc_n_al_syn_alloc_fx_stock(s32 bus, s32 config, s32 heap) {
    s32 bus_off = (s32)(bus << 16) >> 14;
    s32 main_bus = rd_s32(rd_u32(nm::addr::n_synth) + 0x34u);
    native::maf_n_al_fx_new_stock(P<s32>(main_bus + bus_off + 0x24), config, heap);
    return rd_s32((u32)(rd_s32(rd_u32(nm::addr::n_synth) + 0x34u) + bus_off) + 0x24u);
}

// func_80037BE0 (set_timer_intr)
// Reprograms the OS timer interrupt from the current count; the two arguments are unused.
void misc_set_timer_intr(s32 /*arg0*/, u32 /*arg1*/) {
    native::os_disable_int();
    wr_s32(nm::addr::os_timer_counter, native::os_get_count());
    native::rom_os_set_compare();
    native::os_restore_int();
}

// func_800DA630 (draw_pause_picture)
// Draws one of the pause-screen pictures at its table position, using entries of the match picture
// table for the picture and its palette.
void misc_draw_pause_picture(s32 display_list, s32 picture, s32 palette) {
    s32 pic16 = (s32)(s16)picture;
    u32 off2 = (u32)(pic16 * 2);
    s32 pal_off = (s32)(palette << 16) >> 14;
    s32 fx = __builtin_bit_cast(s32, (f32)*P<u16>(nm::addr::pause_picture_x + off2));
    s32 fy = __builtin_bit_cast(s32, (f32)*P<u16>(nm::addr::pause_picture_y + off2));
    native::brc_draw_small_picture(P<P<void>>((u32)display_list), P<void>(rd_s32(nm::addr::match_picture_table + (u32)(pic16 * 4))), rd_s32(nm::addr::match_picture_table + (u32)pal_off), fx, fy);
}

// func_800DABC0 (wave_table_offsets)
// Fills two (x, y) offset pairs from the 16-entry wobble table at phases staggered from `phase`.
void misc_wave_table_offsets(s32 phase, P<void> first, P<void> second) {
    s32 p3 = phase - 3;
    s32 p4 = p3 - 1;
    wr_s32(first.a + 0u, -rd_s32(nm::addr::wobble_table + (u32)((phase & 0xF) * 4)));
    wr_s32(first.a + 4u, rd_s32(nm::addr::wobble_table + (u32)((p3 & 0xF) * 4)));
    wr_s32(second.a + 0u, -rd_s32(nm::addr::wobble_table + (u32)((p4 & 0xF) * 4)));
    wr_s32(second.a + 4u, rd_s32(nm::addr::wobble_table + (u32)(((p4 - 3) & 0xF) * 4)));
}

// func_800E2C0C (load_all_settings_from_save)
// Loads options, flag bits, money and roster pages from the save image; returns 0.
s32 misc_load_all_settings_from_save(void) {
    native::pmc_load_options_from_save();
    native::sh_load_flag_bits_from_save();
    native::misc_load_money_from_save();
    native::roster_pages_from_save_native();
    return 0;
}

// func_800E511C (free_pak_notes)
// Frees the Controller Pak note buffer if one is allocated.
void misc_free_pak_notes(void) {
    s32 notes = rd_s32(nm::addr::pak_notes);
    if (notes != 0) {
        native::mem_heap_free(notes);
        wr_s32(nm::addr::pak_notes, 0);
    }
}

// func_800FD694 (not_behind_him)
// Returns 1 unless `me` stands behind `him`: the angle from me to him must differ from his facing by at least 0x400.
s32 misc_not_behind_him(s32 me, P<void> him) {
    s32 ang = native::math_angle_to(me + 0x120, (s32)(him.a + 0x120u));
    s32 diff = native::math_angle_difference(ang, nm::view::WrestlerView(him).facing());
    s32 mag = native::math_iabs(diff);
    return (mag >= 0x400) ? 1 : 0;
}

// func_8011BF34 (effect_texture_file)
// Returns the texture for an effect file: file 0xF7 uses the resident texture, others go through the cache.
s32 misc_effect_texture_file(s32 file) {
    if (file != 0xF7) {
        return native::awa_cached_effect_texture_file(file);
    }
    return rd_s32(nm::addr::effect_resident_texture_ptr);
}

// func_8011C39C (fill_grey_textured_vertex)
// Fills a textured vertex at (arg1, arg2, 0) with texture coordinates (arg3, arg4) in texels and an opaque grey level.
void misc_fill_grey_textured_vertex(P<void> vtx, s32 arg1, s32 arg2, s32 arg3, s32 arg4, u8 level) {
    nm::view::VertexView(vtx.a).x() = (s16)arg1;
    nm::view::VertexView(vtx.a).y() = (s16)arg2;
    nm::view::VertexView(vtx.a).z() = 0;
    nm::view::VertexView(vtx.a).s() = (s16)(arg3 << 5);
    nm::view::VertexView(vtx.a).t() = (s16)(arg4 << 5);
    nm::view::VertexView(vtx.a).r() = level;
    nm::view::VertexView(vtx.a).g() = level;
    nm::view::VertexView(vtx.a).b() = level;
    nm::view::VertexView(vtx.a).a_() = 0xFFu;
}

// func_8011E5A4 (load_actor_looks_for_scene)
// Loads an actor's looks from a record; in the victory scene the byte at +0x2B8 of the record is cleared afterwards.
void misc_load_actor_looks_for_scene(s32 record) {
    native::core_load_actor_looks(record);
    if (nm::victory_scene_looks() != 0) {
        *P<s8>((u32)record + 0x2B8u) = 0;
    }
}

} // namespace native
