// native_rom_core_helpers.cpp -- Clean native C++ flag bits, bone/venue/model helpers,
// audio script/bus/param ops, PI/SI/Pak IO, and combat/UI utilities (Batch 74: 80 functions).
//
// Overview: a mixed bag of small, self-contained game routines lifted to plain C++.
//   - Save data and Controller Pak / Transfer Pak access (notes, flash save, GB cart RAM).
//   - Model and scene helpers: bones, draw objects, venue update/free, scene actors.
//   - Audio: sound-script opcodes (vibrato, bend, random pan/level), synth buses and parameters,
//     and the PI/SI access locks used by cartridge and controller IO.
//   - Match and menu utilities: progress flag bits, wrestler state checks, text builders,
//     roster size/height lookups and assorted math helpers.

#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"

extern "C" {
void __osDisableInt_recomp(uint8_t* rdram, recomp_context* ctx);
void __osRestoreInt_recomp(uint8_t* rdram, recomp_context* ctx);
void __osSiDeviceBusy_recomp(uint8_t* rdram, recomp_context* ctx);
void osCreateMesgQueue_recomp(uint8_t* rdram, recomp_context* ctx);
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
void osSetIntMask_recomp(uint8_t* rdram, recomp_context* ctx);
void func_80022CEC(uint8_t* rdram, recomp_context* ctx); // update_ring_ropes
}

namespace {

constexpr u32 kAddrTransferPakPfs = nm::addr::gb_pak_pfs;
constexpr u32 kAddrSavePakPfs = nm::addr::save_pak_pfs;
constexpr u32 kAddrSceneOverlayFlag = nm::addr::scene_overlay_flag;        // s16

// Raw 32-bit RDRAM accessors used throughout this file.
// Reads a signed 32-bit value at game address `a`.
inline s32 rd_s32(u32 a) { return *P<s32>(a); }
// Reads an unsigned 32-bit value at game address `a`.
inline u32 rd_u32(u32 a) { return *P<u32>(a); }
// Writes a signed 32-bit value at game address `a`.
inline void wr_s32(u32 a, s32 v) { *P<s32>(a) = v; }
// Writes an unsigned 32-bit value at game address `a`.
inline void wr_u32(u32 a, u32 v) { *P<u32>(a) = v; }

} // namespace

namespace native {

// func_8013CAF0 (read_ability_fields_from_file)
// Reads moveset file `file` into a temporary buffer and unpacks its ability fields into the
// unpacked moveset slot `index` (slots are 0x40 bytes apart).
void core_read_ability_fields_from_file(s32 index, s32 file) {
    const s32 file_id = file & 0xFFFF;
    const u32 buf = native::mem_heap_alloc(0x100).a;
    if (buf == 0u) {
        return;
    }
    native::files_read_native(file_id, static_cast<s32>(buf));
    native::ssd_read_ability_fields(P<void>((s32)(nm::addr::unpacked_movesets + (u32)(index << 6))), static_cast<s32>(buf));
    native::mem_heap_free(P<void>(buf));
}

// func_801454E0 (swap_words)
// Swaps the 32-bit words at indices i and j of the array at `words`.
void core_swap_words(s32 words, s32 i, s32 j) {
    u32 pa = (u32)words + (u32)(i * 4);
    u32 pb = (u32)words + (u32)(j * 4);
    s32 tmp = rd_s32(pa);
    wr_s32(pa, rd_s32(pb));
    wr_s32(pb, tmp);
}

// func_8000516C (gb_ram_range_ok)
// Returns 1 if a Game Boy cart RAM transfer is valid: address and size both multiples of
// 32 bytes and the range ends at or below 0xBFFF.
s32 core_gb_ram_range_ok(u32 address, s32 size) {
    if ((address & 0x1Fu) != 0u || (size & 0x1F) != 0) return 0;
    return (((address >> 31) != 0u) || ((s32)(address + (u32)size) > 0xBFFF)) ? 0 : 1;
}

// func_80008630 (digit_value)
// Converts a character to its digit value: '0'-'9' -> 0-9, letters (either case) -> 10-35,
// anything else -> 0.
s32 core_digit_value(s32 character) {
    u32 ch = (u32)(character & 0xFF);
    if ((u32)((ch - 0x30u) & 0xFFu) < 10u) return (s32)(ch - 0x30u);
    if ((u32)((ch - 0x61u) & 0xFFu) < 26u) return (s32)(ch - 0x57u);
    if ((u32)((ch - 0x41u) & 0xFFu) < 26u) return (s32)(ch - 0x37u);
    return 0;
}

// func_8002C8EC (n_get_vol)
// Audio envelope helper: volume after `samples` samples (stepped in blocks of 8) given a
// 16.16 ramp rate split into whole and fraction parts; result truncated to s16.
s32 core_n_get_vol(s32 volume, s32 samples, s32 rate_whole, s32 rate_fraction) {
    s32 steps = samples >> 3;
    s32 res = (steps != 0)
        ? (volume + ((((rate_fraction & 0xFFFF) * steps) >> 16) + (s32)(s16)rate_whole * steps))
        : volume;
    return (s32)(s16)res;
}

// func_800D9DA8 (set_all_flag_bits)
// Sets every bit in the 25-byte progress flag array (everything unlocked).
void core_set_all_flag_bits(void) {
    for (s32 i = 0x18; i >= 0; --i) {
        *P<u8>(nm::addr::flag_bits + (u32)i) = 0xFFu;
    }
}

// func_800DC818 (set_part_picture_pointers)
// Temporarily points a model part at the picture pair in `pair`, applies it with
// misc_set_part_picture, then clears the two pointers again.
void core_set_part_picture_pointers(P<void> part, P<void> pair) {
    wr_s32(part.a + 0x20u, rd_s32(pair.a + 0u));
    wr_s32(part.a + 0x24u, rd_s32(pair.a + 4u));
    native::misc_set_part_picture((s32)part.a, 0, 0);
    wr_s32(part.a + 0x20u, 0);
    wr_s32(part.a + 0x24u, 0);
}

// func_800E4DD8 (scramble_pak_id_area)
// Under the save lock: reads the Controller Pak ID area, deliberately spoils it, and reads it
// back again.
void core_scramble_pak_id_area(void) {
    native::save_take_lock();
    native::chs_read_pak_id_area();
    native::hfs_spoil_pak_id_area();
    native::util_empty_800E4BEC();
    native::chs_read_pak_id_area();
    native::save_release_lock();
}

// func_800E54D8 (allocate_game_note)
// Allocates the game's note on the save Controller Pak (0x2300 bytes) and records the pfs
// result code, which is also returned.
s32 core_allocate_game_note(void) {
    s32 res = native::gwm_pfs_allocate_file((s32)kAddrSavePakPfs, 0x3738, 0x4E573445, (s32)nm::addr::pak_note_name, (s32)nm::addr::pak_note_extension, 0x2300, (s32)nm::addr::pak_note_number);
    nm::pfs_result() = static_cast<s32>(res);
    return res;
}

// func_800E6E58 (actor_hidden_or_loading)
// For a scene actor: returns its hidden state if its looks are unchanged, or -1 while the
// actor's looks have changed and are still being loaded.
s32 core_actor_hidden_or_loading(s32 actor) {
    s32 rec = rd_s32(nm::addr::scene_actors) + actor * 0x318;
    s32 flag = ((u32)(rd_s32(nm::addr::actor_mode) + 0x19) < 2u) ? 1 : 0;
    if (native::tfs_actor_looks_changed(rec, flag) == 0) {
        return native::util_actor_is_hidden(actor);
    }
    return -1;
}

// func_80113D98 (set_quad_vertex_alpha)
// Writes the same alpha value into all four vertices of a quad.
void core_set_quad_vertex_alpha(P<void> vertices, s32 alpha) {
    u32 at = vertices.a;
    for (s32 i = 0; i < 4; ++i, at += 0x10u) {
        nm::view::VtxView(at).a_() = (s8)alpha;
    }
}

// func_8012E040 (chance_in_1000)
// Random roll: returns 1 with probability of roughly chance/1000 (always 0 when chance is 0).
s32 core_chance_in_1000(s32 chance) {
    if (chance == 0) return 0;
    return (chance >= native::math_random_0_to_999()) ? 1 : 0;
}

// func_8014590C (swap_16_bytes)
// Swaps two 16-byte blocks through a temporary buffer.
void core_swap_16_bytes(s32 a, s32 b) {
    u8 tmp[0x10];
    for (u32 i = 0; i < 0x10u; ++i) {
        tmp[i] = *P<u8>((u32)a + i);
    }
    native::mem_copy_memory(b, a, 0x10);
    for (u32 i = 0; i < 0x10u; ++i) {
        *P<u8>((u32)b + i) = tmp[i];
    }
}

// func_80001738 (add_bone_draw_object)
// Allocates a scene record as a draw object for `bone` and pushes it onto the front of the
// bone's draw-object list.
void core_add_bone_draw_object(P<void> bone) {
    u32 rec = (u32)native::eng_new_scene_record();
    wr_u32(rec + 4u, bone.a);
    wr_u32(rec + 8u, rd_u32(bone.a + 0x14u));
    wr_u32(bone.a + 0x14u, rec);
}

// func_8000A900 (superstar_packed_looks)
// Returns the address of a superstar's packed appearance data for a costume: from the roster
// record when costume records are loaded, otherwise from the entrant record table.
s32 core_superstar_packed_looks(s32 id, s32 costume) {
    if (static_cast<s32>(nm::costume_records()) != 0) {
        return native::mn_superstar_roster_record(id, costume) + 0x31;
    }
    s32 idx = native::sls_find_superstar_record(id, costume);
    return (s32)(nm::addr::entrant_record_packed_looks + (u32)(idx * 0x114));
}

// func_8000AA24 (superstar_size)
// Returns a superstar's body size value: read from the entrant record, or derived from the
// roster height code when costume records are loaded.
u32 core_superstar_size(s32 id, s32 costume) {
    if (static_cast<s32>(nm::costume_records()) == 0) {
        s32 idx = native::sls_find_superstar_record(id, costume);
        return (u32)*P<u8>(nm::addr::entrant_record_size + (u32)(idx * 0x114));
    }
    s32 h = static_cast<s32>(native::core_superstar_height(id, costume));
    return (u32)native::core_size_code_scale(h);
}

// func_80015D54 (hide_bone)
// Hides a bone: marks it hidden, clears its first word and empties its draw object so
// nothing is drawn for it.
void core_hide_bone(P<void> bone) {
    u32 obj = rd_u32(bone.a + 0x14u);
    nm::view::BoneView(bone).hidden() = 0x80u;
    wr_s32(bone.a + 0x0u, 0);
    if (obj != 0u) {
        wr_s32(obj + 0x30u, 0);
        u32 obj2 = rd_u32(bone.a + 0x14u);
        nm::view::DrawObjectView(obj2).point_count() = 0;
        nm::view::DrawObjectView(obj2).first_point() = 0;
        wr_s32(obj2 + 0x34u, 0);
    }
}

// func_8001B39C (free_venue)
// Frees whichever venue assets are built (arena models and/or the close-up scene) and the
// ring ropes.
void core_free_venue(void) {
    if (nm::arena_models_built() != 0) {
        native::ama_free_arena_models();
    }
    if (nm::close_scene_built() != 0) {
        native::close_scene_free();
    }
    native::phys_free_ring_ropes();
}

// func_8002A084 (script_set_note_length)
// Sound-script opcode: reads a 1- or 2-byte note length (high bit of the first byte flags the
// long form) into the channel's fixed note length. Returns the script pointer past it.
P<void> core_script_set_note_length(P<void> channel, P<void> script) {
    u32 len = (u32)nm::view::BytePairView(script).b0();
    u32 next = script.a + 1u;
    if (len >= 0x80u) {
        ++next;
        len = ((len & 0x7Fu) << 8) | (u32)nm::view::BytePairView(script).b1();
    }
    nm::view::SoundChannelView(channel.a).fixed_note_length() = (s16)len;
    return P<void>(next);
}

// func_8002DCB0 (n_al_syn_add_player)
// Adds a player to the head of the synthesizer's player list with interrupts masked,
// stamping it with the synth's next call time.
void core_n_al_syn_add_player(P<void> player) {
    native::os_set_int_mask();
    u32 synth = rd_u32(nm::addr::n_synth);
    wr_s32(player.a + 0x10u, nm::view::NSynthView(synth).next_call_time());
    wr_u32(player.a + 0x0u, rd_u32(synth + 0x0u));
    wr_u32(synth + 0x0u, player.a);
    native::os_set_int_mask();
}

// func_8002F3D4 (pi_get_access)
// Acquires the PI (cartridge bus) access token, creating the one-message lock queue on
// first use. Blocks until the token is available.
void core_pi_get_access(void) {
    if (rd_s32(nm::addr::pi_access_queue_made) == 0) {
        wr_s32(nm::addr::pi_access_queue_made, 1);
        native::os_create_mesg_queue((s32)nm::addr::pi_access_queue, (s32)nm::addr::pi_access_message_buffer, 1);
        native::os_send_mesg((s32)nm::addr::pi_access_queue, 0, 0);
    }
    native::os_recv_mesg_native((s32)nm::addr::pi_access_queue, nullptr, 1);
}

// func_80031020 (al_aux_bus_new)
// Initializes an aux bus filter with its pull/param handlers and an empty source list.
void core_al_aux_bus_new(s32 bus, s32 sources, s32 max_sources) {
    native::misc_al_filter_new(bus, (s32)nm::addr::fn_al_aux_bus_pull, (s32)nm::addr::fn_al_aux_bus_param, 6);
    wr_s32((u32)bus + 0x14u, 0);
    wr_s32((u32)bus + 0x18u, max_sources);
    wr_s32((u32)bus + 0x1Cu, sources);
}

// func_8003107C (al_main_bus_new)
// Initializes the main bus filter with its pull/param handlers and an empty source list.
void core_al_main_bus_new(s32 bus, s32 sources, s32 max_sources) {
    native::misc_al_filter_new(bus, (s32)nm::addr::fn_al_main_bus_pull, (s32)nm::addr::fn_al_main_bus_param, 7);
    wr_s32((u32)bus + 0x14u, 0);
    wr_s32((u32)bus + 0x18u, max_sources);
    wr_s32((u32)bus + 0x1Cu, sources);
}

// func_80033AFC (al_link)
// Inserts `element` into a doubly linked list immediately after the node `after`.
void core_al_link(P<void> element, P<P<void>> after) {
    u32 next = rd_u32(after.a);
    wr_u32(element.a + 4u, after.a);
    wr_u32(element.a + 0u, next);
    u32 next2 = rd_u32(after.a);
    if (next2 != 0u) {
        wr_u32(next2 + 4u, element.a);
    }
    wr_u32(after.a, element.a);
}

// func_80037394 (si_get_access)
// Acquires the SI (controller bus) access token, creating the lock queue on first use.
void core_si_get_access(void) {
    if (rd_s32(nm::addr::si_access_queue_created) == 0) {
        wr_s32(nm::addr::si_access_queue_created, 1);
        native::os_create_mesg_queue((s32)nm::addr::si_access_queue, (s32)nm::addr::si_access_message_buffer, 1);
        native::os_send_mesg((s32)nm::addr::si_access_queue, 0, 0);
    }
    native::os_recv_mesg_native((s32)nm::addr::si_access_queue, nullptr, 1);
}

// func_8003D5F0 (epi_link_handle)
// Pushes a PI handle onto the global handle list with interrupts disabled. Returns 0.
s32 core_epi_link_handle(P<s32> handle) {
    native::os_disable_int();
    u32 head = rd_u32(nm::addr::pi_handle_list);
    wr_u32(nm::addr::pi_handle_list, handle.a);
    wr_u32(handle.a, head);
    native::os_restore_int();
    return 0;
}

// func_800D9A10 (set_flag_bit)
// Sets progress flag bit `bit` (ignored when bit >= 0xAF).
void core_set_flag_bit(u32 bit) {
    if (bit < 0xAFu) {
        u32 idx = bit >> 3;
        *P<u8>(nm::addr::flag_bits + idx) = (u8)(*P<u8>(nm::addr::flag_bits + idx) | (1u << (bit & 7u)));
    }
}

// func_800DAC40 (add_table_wobble)
// Adds a table wobble to two 2D points: each coordinate is offset by wobble-table entries
// taken at different phase offsets, so the two points move out of step.
void core_add_table_wobble_native(s32 phase, s32& x0, s32& x1, s32& y0, s32& y1) {
    s32 p3 = phase - 3;
    s32 p4 = p3 - 1;
    x0 -= rd_s32(nm::addr::wobble_table + (u32)((phase & 0xF) * 4));
    x1 += rd_s32(nm::addr::wobble_table + (u32)((p3 & 0xF) * 4));
    y0 -= rd_s32(nm::addr::wobble_table + (u32)((p4 & 0xF) * 4));
    y1 += rd_s32(nm::addr::wobble_table + (u32)(((p4 - 3) & 0xF) * 4));
}

void core_add_table_wobble(s32 phase, P<void> first, P<void> second) {
    s32 x0 = rd_s32(first.a + 0u);
    s32 x1 = rd_s32(first.a + 4u);
    s32 y0 = rd_s32(second.a + 0u);
    s32 y1 = rd_s32(second.a + 4u);
    core_add_table_wobble_native(phase, x0, x1, y0, y1);
    wr_s32(first.a + 0u, x0);
    wr_s32(first.a + 4u, x1);
    wr_s32(second.a + 0u, y0);
    wr_s32(second.a + 4u, y1);
}

// func_800E543C (find_game_note_locked)
// Looks for the game's note on the Controller Pak in `channel` while holding the save lock;
// stores and returns the pfs result.
s32 core_find_game_note_locked(s32 channel) {
    native::save_take_lock();
    nm::pfs_result() = static_cast<s32>(native::pmc_find_game_note(channel));
    native::save_release_lock();
    return static_cast<s32>(static_cast<s32>(nm::pfs_result()));
}

// func_800F1B00 (draw_story_chart_link)
// Draws one connecting line of the story chart between two rows. The link byte's nibbles
// select the column in each row; rows are centred using the per-row counts.
void core_draw_story_chart_link(P<s32> list, s32 x, s32 y, s32 link, P<void> counts) {
    s32 x0 = (x - ((s32)nm::view::BytePairView(counts).b0() - 1) * 0x10) + ((link & 0xF0) * 2 + 0x10);
    s32 x1 = (x - ((s32)nm::view::BytePairView(counts).b1() - 1) * 0x10) + (((link << 5) & 0x1E0) + 0x10);
    native::gea_draw_thick_line(P<P<void>>(list.a), x0, x1, y, y + 0x10);
}

// func_80109F08 (set_entrance_style)
// Looks up the entering wrestler's two entrance-style move queries (0x7F and 0x80) and packs
// them into the entrance style word (low half and high half).
void core_set_entrance_style(void) {
    s32 id1 = rd_s32(nm::addr::match_slot_superstars + (u32)(rd_s32(nm::addr::entering_entrant) * 4));
    s32 q1 = static_cast<s32>(native::tfs_map_move_query(id1, 0x7F, (s32)nm::addr::entrance_style_query_7f_map));
    s32 id2 = rd_s32(nm::addr::match_slot_superstars + (u32)(rd_s32(nm::addr::entering_entrant) * 4));
    s32 q2 = static_cast<s32>(native::tfs_map_move_query(id2, 0x80, (s32)nm::addr::entrance_style_query_80_map));
    wr_s32(nm::addr::entrance_style, q1 | (q2 << 16));
}

// func_80118424 (draw_frame_kind)
// Draws the page-frame picture for frame kind `kind`, advancing the caller's display list.
void core_draw_frame_kind(P<s32> display_list, s32 kind) {
    native::htm_draw_frame_picture(P<P<s32>>(display_list.a), (s32)(nm::addr::page_frame_kind_records + (u32)(kind * 8)));
}

// func_80132E24 (count_down_timer_mashing)
// Ticks a downed wrestler's get-up timer, with an extra tick when button mashing registers.
// Returns 1 once the timer has gone negative.
u32 core_count_down_timer_mashing(P<void> wrestler, s32 buttons, s32 arg3) {
    nm::view::WrestlerView(wrestler).down_timer() = (u16)(static_cast<u16>(nm::view::WrestlerView(wrestler).down_timer()) - 1u);
    if (native::gcf_track_mash_presses((s32)wrestler.a, buttons & 0xFFFF, 1, arg3) == 1) {
        nm::view::WrestlerView(wrestler).down_timer() = (u16)(static_cast<u16>(nm::view::WrestlerView(wrestler).down_timer()) - 1u);
    }
    return (u32)(s32)nm::view::WrestlerView(wrestler).down_timer() >> 31;
}

// func_80137160 (superstar_exists)
// Returns 1 if the superstar id has a roster ordinal (i.e. exists in the roster), else 0.
s32 core_superstar_exists(s32 id) {
    if (native::roster_id_to_ord(id) != 0) {
        native::chs_paired_ordinal_value(id);
        return 1;
    }
    return 0;
}

// func_801384A0 (bodies_within_range)
// Returns 1 if two bodies' positions (at +0x120) are closer on the ground plane than the
// game's fixed range constant.
s32 core_bodies_within_range(s32 a, s32 b) {
    f32 d = native::math_distance_xz(a + 0x120, b + 0x120);
    return ((f64)d < nm::f64_130_31()) ? 1 : 0;
}

// func_80029F90 (script_set_vibrato)
// Sound-script opcode: sets vibrato delay, period and depth (depth/50) from three bytes and
// derives the angular rate (2*pi / period). Returns the script pointer past them.
P<void> core_script_set_vibrato(P<void> channel, P<void> script) {
    nm::view::SoundChannelView(channel.a).vibrato_delay() = nm::view::ColourRgb8View(script).r();
    u8 period = nm::view::ColourRgb8View(script).g();
    nm::view::SoundChannelView(channel.a).vibrato_period() = period;
    u8 depth_u8 = nm::view::ColourRgb8View(script).b();
    nm::view::SoundChannelView(channel.a).vibrato_depth() = (f32)((f64)(f32)depth_u8 / nm::f64_50());
    nm::view::SoundChannelView(channel.a).vibrato_rate() = (f32)(nm::f64_6p2831852() / (f64)(f32)(s32)period);
    return P<void>(script.a + 3u);
}

// func_8002A000 (script_set_inverted_vibrato)
// Same as the vibrato opcode but with the depth negated, giving vibrato in opposite phase.
P<void> core_script_set_inverted_vibrato(P<void> channel, P<void> script) {
    nm::view::SoundChannelView(channel.a).vibrato_delay() = nm::view::ColourRgb8View(script).r();
    u8 period = nm::view::ColourRgb8View(script).g();
    nm::view::SoundChannelView(channel.a).vibrato_period() = period;
    u8 depth_u8 = nm::view::ColourRgb8View(script).b();
    nm::view::SoundChannelView(channel.a).vibrato_rate() = (f32)(nm::f64_6p2831852_2() / (f64)(f32)(s32)period);
    nm::view::SoundChannelView(channel.a).vibrato_depth() = (f32)((f64)(-(f32)(s32)depth_u8) / nm::f64_50_2());
    return P<void>(script.a + 3u);
}

// func_8002A514 (script_set_bend_range)
// Sound-script opcode: sets the pitch-bend range from one byte (scaled by 1/64) and rescales
// the channel's current bend to match.
P<void> core_script_set_bend_range(P<void> channel, P<u8> script) {
    u32 val = (u32)*script;
    f32 bend_val = nm::view::SoundChannelView(channel.a).bend_value();
    f32 range = (f32)((f64)(f32)(s32)val * nm::f64_0p015625_2());
    nm::view::SoundChannelView(channel.a).bend_range() = range;
    nm::view::SoundChannelView(channel.a).bend() = bend_val * range;
    return P<void>(script.a + 1u);
}

// func_8002DC30 (n_al_init_stock)
// One-time audio init: records the audio globals and, if no synthesizer exists yet, creates
// the stock one from `config`. Does nothing if already initialized.
void core_n_al_init_stock(s32 globals, s32 config) {
    if (rd_s32(nm::addr::n_al_globals) == 0) {
        s32 synth = rd_s32(nm::addr::n_synth);
        wr_s32(nm::addr::n_al_globals, globals);
        if (synth == 0) {
            wr_s32(nm::addr::n_synth, globals);
            native::caa_n_al_syn_new_stock(config);
        }
    }
}

// func_8003D530 (epi_write_io)
// Writes one word to a PI device, holding the PI access token around the raw write.
s32 core_epi_write_io(s32 handle, s32 address, s32 data) {
    native::core_pi_get_access();
    s32 res = native::ssd_epi_raw_write_io(handle, address, data);
    native::sh_pi_release_access();
    return res;
}

// func_8003D590 (epi_read_io)
// Reads one word from a PI device, holding the PI access token around the raw read.
s32 core_epi_read_io(s32 handle, s32 address, s32 data) {
    native::core_pi_get_access();
    s32 res = native::ssd_epi_raw_read_io(handle, address, data);
    native::sh_pi_release_access();
    return res;
}

// func_8003E420 (si_raw_write_io)
// Writes a word straight to an SI register (via KSEG1); returns -1 if the SI bus is busy.
s32 core_si_raw_write_io(s32 address, s32 value) {
    if (native::os_si_device_busy() != 0) {
        return -1;
    }
    wr_s32((u32)address | 0xA0000000u, value);
    return 0;
}

// func_800D9A5C (flag_bit_set)
// Returns 1 if progress flag bit `bit` is set (0 when bit >= 0xAF).
s32 core_flag_bit_set(u32 bit) {
    if (bit >= 0xAFu) return 0;
    u32 idx = bit >> 3;
    return (*P<u8>(nm::addr::flag_bits + idx) & (1u << (bit & 7u))) != 0u ? 1 : 0;
}

// func_800E17C0 (count_path_points)
// Counts the 4-byte points in a path up to the 0x7FFF terminator.
s32 core_count_path_points(P<void> path) {
    u32 at = path.a;
    s32 count = 0;
    while (nm::view::BracketPointRecView(at).w2() != 0x7FFF) {
        at += 4u;
        ++count;
    }
    return count;
}

// func_800EC238 (maybe_let_lying_man_rise)
// After a taunt: if the taunter and a downed man share a ring area and the man is eligible,
// there is a 30% chance he is switched to the rising state (0x31).
void core_maybe_let_lying_man_rise(P<void> taunter, P<void> man) {
    if ((nm::view::WrestlerView(taunter).area_bits() & nm::view::WrestlerView(man).area_bits() & 0x3C5u) != 0u) {
        u16 f80 = nm::view::WrestlerView(man).flags_80();
        if (!(f80 & 1u) && (f80 & 8u) && !(f80 & 0x10u) && native::core_chance_in_1000(0x12C) != 0) {
            native::wh_change_state((s32)man.a, 0x31);
            nm::view::WrestlerView(man).phase() = 4;
        }
    }
}

// func_800ED954 (still_counts_in_match)
// Returns 1 if the wrestler still counts as an active participant. An out-of-area wrestler
// under the special rule combination, or one flagged out without the override bit, does not.
s32 core_still_counts_in_match(P<void> wrestler) {
    if ((nm::match_flags() & 0x4000) && (nm::match_rules() & 0x400) &&
        (nm::view::WrestlerView(wrestler).control_flags() & 0x10u) && (nm::view::WrestlerView(wrestler).area_bits() & 4u)) {
        return 0;
    }
    u16 mf = nm::view::WrestlerView(wrestler).match_flags();
    if (mf & 0x41u) {
        return (mf & 2u) != 0u ? 1 : 0;
    }
    return 1;
}

// func_801098E0 (offset_by_entrant_count)
// Offsets a table base by match size: +8 for the 0x2 match type, +0 for 0x1, otherwise +4.
s32 core_offset_by_entrant_count(s32 base) {
    s32 mt = nm::match_type();
    if (mt & 2) return base + 8;
    if (mt & 1) return base;
    return base + 4;
}

// func_8010FCB4 (finish_actor_model_load)
// Runs the actor model loader to completion, clearing the load lock each step until the
// actor's load countdown reaches zero.
void core_finish_actor_model_load(s32 actor) {
    u32 base = rd_u32(nm::addr::scene_actors) + (u32)(actor * 0x318);
    do {
        wr_s32(nm::addr::actor_load_lock, 0);
        native::lkd_step_actor_model_load(actor);
    } while (nm::view::SceneActorView(base).load_countdown() != 0);
}

// func_801118D8 (may_springboard_now)
// Returns 1 if a running wrestler may springboard now: not in a wall step and standing at a
// springboard spot.
s32 core_may_springboard_now(s32 step) {
    if (native::ringstage_running_wall_step(step, 1) == 0) {
        return (native::gam_at_springboard_spot(nm::view::StepContextView(static_cast<u32>(step)).his_record(), 1) != 0) ? 1 : 0;
    }
    return 0;
}

// func_80112EB4 (write_reign_number_text)
// Builds a title-reign text such as "first" or an ordinal with prefix and suffix around the
// number `n`, written at `dest`.
void core_write_reign_number_text(s32 dest, s32 n) {
    s32 end;
    if (n == 1) {
        end = nm_arg<s32>(native::str_copy(dest, P<u8>(nm::addr::reign_first_text)));
    } else {
        s32 mid = static_cast<s32>(native::str_copy(dest, (s32)nm::addr::reign_ordinal_prefix_text).a);
        end = nm_arg<s32>(native::glc_format_number(mid, n, 0));
    }
    native::str_copy(end, P<u8>(nm::addr::reign_ordinal_suffix_text));
}

// func_8011B62C (prewarm_effect_particles)
// Pre-runs 300 steps of emit + simulate so effect particles are already in motion when shown.
void core_prewarm_effect_particles(void) {
    for (s32 step = 0; step < 0x12C; ++step) {
        native::caa_emit_effect_particles(step);
        native::maf_step_effect_particles(0, 1);
    }
}

// func_8012C974 (push_out_of_walls_carrying)
// Pushes a wrestler (and the two bodies he is carrying) out of walls; returns the low 16
// bits of the wall-hit mask.
s32 core_push_out_of_walls_carrying(s32 wrestler, s32 carry_a, s32 carry_b, s32 softness, s32 mode) {
    s32 hit = native::otf_push_out_of_walls_worker(wrestler, carry_a, carry_b, nm_arg<f32>(softness), 0, 0, 0, 0, mode, 1);
    return hit & 0xFFFF;
}

// func_8012F000 (projection_along)
// Scalar projection of (a - b) onto direction `dir`: dot(a - b, dir) / |dir|.
f32 core_projection_along(s32 a, s32 dir, s32 b) {
    const nm::Vec3f diff = native::math_vec3_sub_native(
        native::math_read_vec3(static_cast<u32>(a)),
        native::math_read_vec3(static_cast<u32>(b)));
    const nm::Vec3f dir_v = native::math_read_vec3(static_cast<u32>(dir));
    f32 dot = native::math_vec3_dot_native(diff, dir_v);
    f32 len = native::math_vec3_length_native(dir_v);
    return dot / len;
}

f32 core_projection_along_native(const nm::Vec3f& a, const nm::Vec3f& dir, const nm::Vec3f& b) {
    const nm::Vec3f diff = native::math_vec3_sub_native(a, b);
    const f32 dot = native::math_vec3_dot_native(diff, dir);
    const f32 len = native::math_vec3_length_native(dir);
    return dot / len;
}

// func_800018A4 (centre_bone_draw_objects)
// Walks the bone's draw-object list and recentres each object on its mesh.
void core_centre_bone_draw_objects(P<void> bone) {
    s32 obj = rd_s32(bone.a + 0x14u);
    while (obj != 0) {
        native::rom_centre_draw_object_on_mesh(obj);
        obj = rd_s32((u32)obj + 8u);
    }
}

// func_8000A9A8 (size_code_scale)
// Converts a size code to a scale byte: codes below 0x24 scale linearly to 0..255, and codes
// 0x24..0x27 map to fixed values.
s32 core_size_code_scale(u32 code) {
    if (code < 0x24u) return (s32)(code * 0xFFu) / 36;
    if (code == 0x24u) return 0;
    if (code == 0x25u) return 0x6A;
    if (code == 0x26u) return 0xF7;
    return (code == 0x27u) ? 0x38 : 0;
}

// func_8001062C (attach_part_mesh_to_bone)
// Gives a bone the mesh of model part `part_index`: sets its display list and point data,
// creates its draw object sized for the part's point count, and clears the object's link.
void core_attach_part_mesh_to_bone(P<void> bone, s32 parts, s32 display_list, s32 part_index) {
    u32 part = (u32)parts + (u32)((s32)(s16)part_index * 0x34);
    wr_s32(bone.a + 0x10u, display_list);
    wr_s32(bone.a + 0xCu, nm::view::ModelPartView(part).points());
    native::eng_give_bone_draw_object(P<void>((s32)bone.a), (s32)nm::view::ModelPartView(part).point_count());
    wr_s32(rd_u32(bone.a + 0x14u), 0);
}

// func_8001B320 (update_venue)
// Per-frame venue update: runs the close-up scene when the camera is in a backstage area
// (10+, not 0x1E) and the arena is not shown; otherwise updates the ring ropes and arena.
void core_update_venue(void) {
    s32 area = (s32)nm::camera_area();
    if (area >= 0xA && area != 0x1E &&
        (nm::venue_mode() != 3u || ((native::util_arena_shown() << 16) == 0))) {
        native::close_scene_frame();
        return;
    }
    game::update_ring_ropes();
    native::lkd_update_arena();
}

// func_8002E648 (n_alloc_param)
// Pops a parameter block off the n_audio synthesizer's free list (null if empty).
P<s32> core_n_alloc_param(void) {
    u32 synth = rd_u32(nm::addr::n_synth);
    u32 first = rd_u32(synth + 0x2Cu);
    if (first != 0u) {
        wr_u32(synth + 0x2Cu, rd_u32(first));
        wr_u32(first, 0u);
    }
    return P<s32>(first);
}

// func_80031D0C (al_aux_bus_param)
// Aux bus parameter handler: parameter id 2 appends a source to the bus's source list.
s32 core_al_aux_bus_param(P<void> bus, s32 param_id, s32 param) {
    s32 srcs = rd_s32(bus.a + 0x1Cu);
    if (param_id == 2) {
        s32 cnt = rd_s32(bus.a + 0x14u);
        wr_s32(bus.a + 0x14u, cnt + 1);
        wr_s32((u32)(srcs + cnt * 4), param);
    }
    return 0;
}

// func_80032B50 (al_main_bus_param)
// Main bus parameter handler: parameter id 2 appends a source to the bus's source list.
s32 core_al_main_bus_param(P<void> bus, s32 param_id, s32 param) {
    s32 srcs = rd_s32(bus.a + 0x1Cu);
    if (param_id == 2) {
        s32 cnt = rd_s32(bus.a + 0x14u);
        wr_s32(bus.a + 0x14u, cnt + 1);
        wr_s32((u32)(srcs + cnt * 4), param);
    }
    return 0;
}

// func_8003409C (alloc_param)
// Pops a parameter block off the standard synthesizer's free list (null if empty).
P<s32> core_alloc_param(void) {
    u32 synth = rd_u32(nm::addr::al_globals);
    u32 first = rd_u32(synth + 0x2Cu);
    if (first != 0u) {
        wr_u32(synth + 0x2Cu, rd_u32(first));
        wr_u32(first, 0u);
    }
    return P<s32>(first);
}

// func_800E49B0 (create_new_save)
// Creates a fresh save: formats the flash save, opens the save image, rebuilds the roster,
// fills the save with defaults and writes it out.
void core_create_new_save(void) {
    native::hfs_format_flash_save();
    s32 img = rd_s32(nm::addr::save_image_block);
    wr_s32(nm::addr::save_image, img);
    native::save_open_flash(img, 0x7170);
    native::roster_build_all();
    native::htm_fill_save_with_defaults();
    native::gameplay_save_write();
}

// func_8010ABA0 (count_picks)
// Counts how many of the 50 selection slots hold a pick.
s32 core_count_picks(void) {
    s32 count = 0;
    for (u32 i = 0; i < 0x32u; ++i) {
        if (*P<s16>(nm::addr::select_picks + i * 0xCu) > 0) {
            ++count;
        }
    }
    return count;
}

// func_8010BF14 (superstar_picked_four_times)
// Returns 1 if superstar `id` appears in exactly four of the 50 selection slots.
s32 core_superstar_picked_four_times(s32 id) {
    s32 count = 0;
    for (u32 i = 0; i < 0x32u; ++i) {
        if ((s32)*P<s16>(nm::addr::select_picks + i * 0xCu) == id) {
            ++count;
        }
    }
    return (count == 4) ? 1 : 0;
}

// func_80113064 (write_entrant_ordinal_text)
// Writes an entrant's ordinal as text: the number (n + 1) followed by the team or the
// single-person suffix, depending on the match type.
void core_write_entrant_ordinal_text(s32 dest, s32 n) {
    s32 end = static_cast<s32>(native::glc_format_number(dest, (n & 0xFF) + 1, 0));
    s32 src = (nm::match_type() & 2) ? (s32)nm::addr::entrant_ordinal_team_text : (s32)nm::addr::entrant_ordinal_person_text;
    native::str_copy(end, src);
}

// func_8011E510 (load_actor_looks)
// Loads a scene actor's appearance: unpacks the wanted superstar/costume's packed looks into
// the actor record and stores that superstar's size.
void core_load_actor_looks(P<void> record) {
    s32 rec = native::mn_superstar_roster_record((s32)nm::view::SceneActorView(record).wanted_superstar(), (s32)nm::view::SceneActorView(record).costume());
    native::parts_unpack(rec + 0x31, (s32)(record.a + 0x2AFu));
    s32 id = (s32)nm::view::SceneActorView(record).wanted_superstar();
    s32 costume = (s32)nm::view::SceneActorView(record).costume();
    nm::view::SceneActorView(record).wanted_size() = (s16)nm_arg<s32>(native::core_superstar_size(id, costume));
}

// func_80122B18 (push_out_of_walls_striking)
// Keeps a striking wrestler out of walls. In state 0x1A this only applies after the strike's
// window has ended (and with a narrower wall mask); other states always push out.
void core_push_out_of_walls_striking(P<void> wrestler) {
    if (nm::view::WrestlerView(wrestler).state() == 0x1A) {
        if ((s32)nm::view::WrestlerView(wrestler).window_end_frame() < (s32)nm::view::WrestlerView(wrestler).anim_frame()) {
            native::eng_push_out_of_walls((s32)wrestler.a, 0x40000000, 0, 0xE);
        }
    } else {
        native::eng_push_out_of_walls((s32)wrestler.a, 0x40000000, 0, 0x60CE);
    }
}

// func_80130EB8 (money_count_step)
// Picks the step used when a money counter animates toward its target: 1, 10, 100 or 1000
// depending on how large the remaining (negative) difference is.
s32 core_money_count_step(s32 difference) {
    s32 mag = -difference;
    s32 step = 1;
    if (mag >= 10) {
        do {
            s32 s5 = step * 5;
            step *= 10;
            if (!(mag >= ((s5 * 8) + (step / 10)) * 2 && step != 1000)) {
                break;
            }
        } while (true);
    }
    return step;
}

// func_8013ECF0 (keyboard_can_step_right)
// Name-entry keyboard: returns nonzero (-1) if the cursor may move right, i.e. it is not at
// the last position of the field and the current character is not empty.
s32 core_keyboard_can_step_right(void) {
    s32 max_len = native::sh_field_max_length(rd_s32(nm::addr::field_label));
    s32 mode = rd_s32(nm::addr::keyboard_mode);
    if (mode < max_len - 1) {
        return -(s32)(*P<u8>(nm::addr::keyboard_buffer + (u32)mode) != 0u);
    }
    return 0;
}

// func_80144938 (set_4bit_pixel)
// Sets one pixel in a 4-bit-per-pixel image 256 pixels wide (two pixels per byte).
void core_set_4bit_pixel(s32 pixels, s32 x, s32 y, s32 value) {
    u32 addr = (u32)pixels + (u32)(((y << 8) + x) / 2);
    u8 b = *P<u8>(addr);
    if (x & 1) {
        *P<u8>(addr) = (u8)((b & 0xF0u) | (u8)(value & 0xF));
    } else {
        *P<u8>(addr) = (u8)(((u8)(value << 4)) | (b & 0x0Fu));
    }
}

// func_800051A8 (enable_gb_cart_ram)
// Enables Game Boy cartridge RAM through the Transfer Pak: writes a zero block at 0x4000,
// then a block ending in 0x0A at address 0. Returns the first failing result or the last one.
s32 core_enable_gb_cart_ram(void) {
    native::mem_zero_bytes((s32)nm::addr::gb_cart_ram_command, 0x20);
    nm::gb_pak_write_last_byte() = 0;
    s32 res = native::gcf_gb_pak_read_write((s32)kAddrTransferPakPfs, 1, 0x4000, (s32)nm::addr::gb_cart_ram_command, 0x20);
    if (res == 0) {
        native::mem_zero_bytes((s32)nm::addr::gb_cart_ram_command, 0x20);
        nm::gb_pak_write_last_byte() = 0xA;
        return native::gcf_gb_pak_read_write((s32)kAddrTransferPakPfs, 1, 0, (s32)nm::addr::gb_cart_ram_command, 0x20);
    }
    return res;
}

// func_8000A958 (superstar_height)
// Returns a superstar's height code from the roster record (byte 0x4A), with out-of-range
// values (0x28 and above) replaced by 0x23.
u32 core_superstar_height(s32 id, s32 costume) {
    s32 ord = native::roster_id_to_ord(id);
    s32 rec = native::roster_record(ord, costume);
    u32 h = (u32)*P<u8>((u32)rec + 0x4Au);
    if ((s32)h < 0) h = 0u;
    else if ((s32)h >= 0x28) h = 0x23u;
    return h;
}

// func_8002A344 (script_random_transpose)
// Sound-script opcode: sets the channel transpose to a random value (range from byte 0)
// plus the base in byte 1.
P<void> core_script_random_transpose(P<void> channel, P<void> script) {
    s32 r = native::aud_script_random((s32)nm::view::BytePairView(script).b0());
    nm::view::SoundChannelView(channel.a).transpose() = (s8)(r + (s32)nm::view::BytePairView(script).b1());
    return P<void>(script.a + 2u);
}

// func_8002A394 (script_random_level)
// Sound-script opcode: sets the channel level to a random value plus a base.
P<void> core_script_random_level(P<void> channel, P<void> script) {
    s32 r = native::aud_script_random((s32)nm::view::BytePairView(script).b0());
    nm::view::SoundChannelView(channel.a).level_bc_s() = (s8)(r + (s32)nm::view::BytePairView(script).b1());
    return P<void>(script.a + 2u);
}

// func_8002A3E4 (script_random_pan)
// Sound-script opcode: sets the channel pan to a random value plus a base.
P<void> core_script_random_pan(P<void> channel, P<void> script) {
    s32 r = native::aud_script_random((s32)nm::view::BytePairView(script).b0());
    nm::view::SoundChannelView(channel.a).pan() = (s8)(r + (s32)nm::view::BytePairView(script).b1());
    return P<void>(script.a + 2u);
}

// func_80034A80 (cont_set_channels)
// Sets how many controller channels are polled (capped at 4) and invalidates the cached PIF
// command, under the SI access token.
s32 core_cont_set_channels(s32 channels) {
    native::core_si_get_access();
    nm::ref<s8>(nm::addr::controller_channels) = ((u32)(channels & 0xFF) >= 5u) ? 4 : (s8)channels;
    nm::ref<s8>(nm::addr::pif_last_command) = (s8)0xFE;
    native::sh_si_release_access();
    return 0;
}

// func_8003E3D0 (si_raw_read_io)
// Reads a word straight from an SI register (via KSEG1); returns -1 if the SI bus is busy.
s32 core_si_raw_read_io(s32 address, P<s32> data) {
    if (native::os_si_device_busy() != 0) {
        return -1;
    }
    *data = rd_s32((u32)address | 0xA0000000u);
    return 0;
}

// func_800E44C0 (free_superstar_side_tables)
// Frees the two superstar side tables, if allocated, and clears their pointers.
void core_free_superstar_side_tables(void) {
    s32 tbl_a = rd_s32(nm::addr::superstar_extra_data_block);
    if (tbl_a != 0) {
        native::mem_heap_free(tbl_a);
        s32 tbl_b = rd_s32(nm::addr::superstar_side_table_b);
        wr_s32(nm::addr::superstar_extra_data_block, 0);
        native::mem_heap_free(tbl_b);
        wr_s32(nm::addr::superstar_side_table_b, 0);
    }
}

// func_800E51EC (delete_pak_note)
// Deletes a Controller Pak note identified by the company code, game code, name and
// extension held in `note`; stores and returns the pfs result.
s32 core_delete_pak_note(P<void> note) {
    s32 company = (s32)nm::view::OSPfsStateView(note.a).company_code();
    u32 ext = note.a + 0xAu;
    s32 game_code = rd_s32(note.a + 4u);
    const s32 res = native::ama_pfs_delete_file((s32)kAddrSavePakPfs, company, game_code, (s32)(note.a + 0xEu), (s32)ext);
    nm::pfs_result() = static_cast<s32>(res);
    return res;
}

// func_800F286C (reset_scene_overlays)
// Resets scene overlay state: frame count, text, overlay flag, picture script, big font,
// panel set, text bank and the story panel counters.
void core_reset_scene_overlays(void) {
    nm::scene_frame_count() = 0;
    nm::scene_text() = 0;
    *P<s16>(kAddrSceneOverlayFlag) = -1;
    nm::picture_script_now() = -1;
    wr_s32(nm::addr::big_font_picture, 0);
    nm::scene_panel_set() = -1;
    nm::story_text_bank() = -1;
    for (s32 off = 0x60; off >= 0; off -= 8) {
        *P<s16>(nm::addr::story_panel_counters + (u32)off) = 0;
    }
}

} // namespace native
