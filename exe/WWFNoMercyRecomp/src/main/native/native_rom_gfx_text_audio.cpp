// native_rom_gfx_text_audio.cpp -- Clean native C++ font/text, picture/texture,
// audio/synth/reverb, widget/menu/editor, roster/pak, and match utilities (Batch 76: 80 functions).
//
// A mixed bag of small routines, grouped roughly as:
//   - font and text: glyph lookups, cached text textures, clock and stats strings
//   - pictures and models: palette tricks, model part buffers, bone/draw-object set-up
//   - audio: sound channel queries, synth voice parameter updates, reverb set-up
//   - menus and editors: widget animation, page show/hide command batches, row set-up
//   - match and scene helpers: entrance placement, intro actors, Rumble counts, clocks
// Each function keeps its original ROM address tag so it can be traced back.

#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "native_story_scene_slots.h"

extern "C" {
void osCreateMesgQueue_recomp(uint8_t* rdram, recomp_context* ctx);
void osVirtualToPhysical_recomp(uint8_t* rdram, recomp_context* ctx);
} // extern "C"

namespace native {
namespace {

// Tables used by the intro and scene helpers (record stride in the trailing comment).
constexpr u32 kAddrIntroEntries = nm::addr::intro_first_flag;                  // stride 0x1C
constexpr u32 kAddrIntroMen = nm::addr::intro_men;                      // stride 0x1C
constexpr u32 kAddrScenePlaces = nm::addr::scene_places;                   // stride 0x10
constexpr u32 kAddrWrestlers = nm::addr::wrestler_records;                     // stride 0x358

} // namespace

// func_80007E40 (character_index)
// Returns the position of character `c` in the font's character-order string, or 0
// if it is not there.
s32 gta_character_index(s32 c) {
    u8 target = (u8)(c & 0xFF);
    for (s32 i = 0;; ++i) {
        u8 ch = *P<u8>(nm::addr::font_character_order + (u32)i);
        if (ch == target) {
            return i;
        }
        if (ch == 0) {
            return 0;
        }
    }
}

// func_80008350 (unpack_bits)
// Reads a `bits`-wide field from a little-endian bit stream at `buffer`, starting at
// bit `*position`, and advances the position.
s32 gta_unpack_bits_native(s32 bits, s32 buffer, s32& position) {
    s32 bit = position;
    s32 byte_idx = (bit < 0 ? (bit + 7) : bit) >> 3;
    P<void> p((u32)(buffer + byte_idx));
    u32 word = (u32)nm::view::ColourRgba8View(p).r()
             | ((u32)nm::view::ColourRgba8View(p).g() << 8)
             | ((u32)nm::view::ColourRgba8View(p).b() << 16)
             | ((u32)nm::view::ColourRgba8View(p).alpha() << 24);
    position = bit + bits;
    return (s32)((word >> (bit & 7)) & ((1u << (bits & 31)) - 1u));
}

s32 gta_unpack_bits(s32 bits, s32 buffer, P<s32> position) {
    s32 bit = *position;
    s32 res = gta_unpack_bits_native(bits, buffer, bit);
    *position = bit;
    return res;
}

// func_8000B280 (set_up_roster)
// Roster start-up: clears the dummy costume record and moveset, allocates the moveset
// and costume-record tables on first use, then builds the select pages from the
// names file.
void gta_set_up_roster(void) {
    native::mem_zero_bytes((s32)nm::addr::roster_dummy_costume_record, 0x4E);
    native::mem_zero_bytes((s32)nm::addr::roster_dummy_moveset, 0xD8);
    if (nm::costume_records() == 0) {
        s32 mv = static_cast<s32>(native::mem_heap_alloc(0x46E0).a);
        nm::movesets() = mv;
        native::mem_zero_bytes(mv, 0xD8);
        s32 cr = static_cast<s32>(native::mem_heap_alloc(0x6660).a);
        nm::costume_records() = cr;
        native::mem_zero_bytes(cr, 0x4E);
    }
    native::menu_load_names_file();
    native::roster_build_pages_native();
    native::mn_free_names_file();
}

// func_8000BA58 (copy_names_to_all_costumes)
// Copies a wrestler's three name fields from costume 0's roster record into the
// records for costumes 1..3.
void gta_copy_names_to_all_costumes(s32 id) {
    s32 base = native::mn_superstar_roster_record(id, 0);
    s32 dst = base + 0x4E;
    for (s32 costume = 1; costume < 4; ++costume, dst += 0x4E) {
        native::mem_copy_memory(base, dst, 0x15);
        native::mem_copy_memory(base + 0x15, dst + 0x15, 0x0B);
        native::mem_copy_memory(base + 0x20, dst + 0x20, 0x11);
    }
}

// func_8000C314 (allocate_part_buffers)
// Allocates one heap block for a model part and splits it into the point array, the
// command list and the triangle command list.
void gta_allocate_part_buffers(P<void> part, s32 points, s32 count_a, s32 count_b) {
    s32 pts_bytes = (s32)(s16)points * 16;
    s32 cb = (s32)(s16)count_b;
    s32 total = pts_bytes + (((s32)(s16)count_a / 2) + cb + 5) * 8;
    s32 block = static_cast<s32>(native::mem_heap_alloc(total).a);
    nm::view::ModelPartView(part).block() = block;
    nm::view::ModelPartView(part).points() = block;
    s32 cmds = block + pts_bytes;
    nm::view::ModelPartView(part).commands() = cmds;
    nm::view::ModelPartView(part).triangle_commands() = cmds + cb * 8;
}

// func_8002782C (sound_channel_count)
// Counts the sound channels currently playing the sound with this handle (0 for a
// null handle).
s32 gta_sound_channel_count(s32 handle) {
    if (handle == 0) {
        return 0;
    }
    s32 n = nm::sound_channel_count();
    P<void> ch((u32)nm::sound_channels());
    s32 matches = 0;
    for (s32 i = 0; i < n; ++i, ch += 0x13C) {
        if (nm::view::SoundChannelView(ch).handle() == handle) {
            ++matches;
        }
    }
    return matches;
}

// func_8002A948 (n_al_fx_new)
// Creates the audio effect (reverb) object: allocates its record and every working
// buffer from the audio heap, then loads the reverb parameters from `config`.
void gta_n_al_fx_new(P<s32> fx, P<void> config, s32 heap) {
    s32 block = native::mem_al_heap_alloc(heap, 1, 0x2C);
    *fx = block;
    *P<s32>((u32)block + 0x28u) = (s32)nm::addr::fn_al_fx_param;
    s32 n1 = native::eng_largest_first_value();
    nm::reverb_sections_buffer() = native::mem_al_heap_alloc(heap, n1, 0x28);
    s32 n2 = native::eng_largest_second_value();
    nm::reverb_delay_line_buffer() = native::mem_al_heap_alloc(heap, n2, 2);
    nm::reverb_resampler() = native::mem_al_heap_alloc(heap, 1, 0x34);
    nm::reverb_resampler_state() = native::mem_al_heap_alloc(heap, 1, 0x20);
    nm::reverb_low_pass() = native::mem_al_heap_alloc(heap, 1, 0x30);
    nm::reverb_low_pass_state() = native::mem_al_heap_alloc(heap, 1, 8);
    native::gea_load_reverb_params(P<void>(nm::view::ALFxView(config).sections()));
}

// func_8003B1D0 (pfs_repair_id)
// Controller pak: returns 5 at once unless status flag 0x1 or 0x4 is set; otherwise
// re-reads the pak ID, clears flag 0x4 on success and returns the read status.
s32 gta_pfs_repair_id(P<s32> pfs) {
    if (!(*pfs & 5)) {
        return 5;
    }
    s32 status = native::gam_pfs_get_id((s32)pfs.a);
    if (status == 0) {
        *pfs = *pfs & ~4;
    }
    return status;
}

// func_8003FC00 (long_divide)
// Divides numerator by denominator and stores {quotient, remainder} at `result`,
// adjusting so a negative quotient never comes with a positive remainder.
void gta_long_divide(s32 result, s32 numerator, s32 denominator) {
    s32 q = LIFT_DIV(numerator, denominator);
    s32 r = numerator - denominator * q;
    if (q < 0 && r > 0) {
        q += 1;
        r -= denominator;
    }
    *P<s32>((u32)result) = q;
    *P<s32>((u32)result + 4u) = r;
}

// func_800DC100 (set_up_hidden_bone_at)
// Sets up a bone as a hidden picture quad: builds its display list and matrices,
// marks its draw object hidden (flag 0x80) and pushes it far back in depth order.
void gta_set_up_hidden_bone_at(s32 bone, s32 value) {
    native::eng_init_bone(bone, 5, 0, 0, 0);
    f64 vd = (f64)value;
    if (value < 0) {
        vd += nm::f64_2_pow_32_13();
    }
    native::maf_build_picture_display_list(bone, 0, (f32)vd, 0);
    native::gameplay_scene_world_matrices(bone);
    P<void> draw_obj = nm::view::BoneView((u32)bone).draw_object();
    *P<s32>(draw_obj) = *P<s32>(draw_obj) | 0x80;
    nm::view::DrawObjectView(nm::view::BoneView((u32)bone).draw_object()).depth_bias() = -3000.0f;
}

// func_800DFDCC (show_player_hud_panels)
// Un-hides the HUD panel, name plate and spirit bar of every player (count comes in
// the gp register).
void gta_show_player_hud_panels(void) {
    u32 count = static_cast<u32>(nm_slot_count());
    u32 i = 0;
    u32 offset = 0;
    do {
        P<s32> panel = *P<P<s32>>(nm::addr::player_hud_panel_draw_objects + offset);
        *panel = *panel & ~0x80;
        P<s32> plate = *P<P<s32>>(nm::addr::player_hud_name_plate_draw_objects + offset);
        *plate = *plate & ~0x80;
        P<s32> spirit = *P<P<s32>>(nm::addr::player_hud_spirit_bar_draw_objects + offset);
        *spirit = *spirit & ~0x80;
        ++i;
        offset += 0xDCu;
    } while (i < count);
}

// func_800E161C (font_glyph_index)
// Returns the index (0..255) of a character in the small font's character list, or 0.
s32 gta_font_glyph_index(s32 character) {
    u8 target = (u8)(character & 0xFF);
    for (s32 i = 0;; ++i) {
        u8 ch = *P<u8>(nm::addr::small_font_characters + (u32)i);
        if (ch == target) {
            return i & 0xFF;
        }
        if (ch == 0) {
            return 0;
        }
    }
}

// func_800E27C0 (ease_toward)
// Moves `*value` one tenth of the way towards `*target`, snapping to the target when
// the step would be smaller than the easing factor.
void gta_ease_toward(P<f32> target, P<f32> value) {
    f32* const native_target = nm::state::camera_f32_at(target.a);
    f32* const native_value = nm::state::camera_f32_at(value.a);
    const f32 tgt = native_target ? *native_target : static_cast<f32>(*target);
    const f32 cur = native_value ? *native_value : static_cast<f32>(*value);
    const f64 factor = nm::f64_0p1_3();
    const f32 step = static_cast<f32>(static_cast<f64>(cur - tgt) * factor);
    const f32 mag = native::math_fabsf(step);
    const f32 next = (factor <= static_cast<f64>(mag)) ? (cur - step) : tgt;
    if (native_value) {
        *native_value = next;
    } else {
        *value = next;
    }
}

// func_800F0B10 (big_font_glyph_index)
// Returns the index of a character in the big font's character list, or 0.
s32 gta_big_font_glyph_index(s32 character) {
    u8 target = (u8)(character & 0xFF);
    for (s32 i = 0;; ++i) {
        u8 ch = *P<u8>(nm::addr::big_font_characters + (u32)i);
        if (ch == target) {
            return i;
        }
        if (ch == 0) {
            return 0;
        }
    }
}

// func_800F28CC (draw_scene_overlays)
// Draws the story scene overlays into a display list: the text box (if any text is
// up), the story panels and the current picture script. `*list` is advanced.
void gta_draw_scene_overlays(P<s32> list) {
    if (nm::scene_text() != 0) {
        native::gwm_draw_story_text_box(P<P<void>>(list.a));
    }
    native::glb_draw_story_panels(list);
    if (nm::picture_script_now() >= 0) {
        native::rom_draw_picture_script(P<P<s32>>(list.a));
    }
}

// func_8010A908 (first_free_costume)
// Returns the first of the four costumes of wrestler `id` that nobody has taken yet,
// or -1 if all are in use.
s32 gta_first_free_costume(s32 id) {
    for (s32 i = 0; i < 4; ++i) {
        if (native::chs_costume_taken(id, i) == 0) {
            return i;
        }
    }
    return -1;
}

// func_80112DD8 (record_stats_text)
// Returns a cached text texture for a record's three stat counts, writing the text
// the first time. The cache key packs the three counts and the `all` flag.
s32 gta_record_stats_text(P<void> record, s32 all) {
    s32 key = nm::view::VertexView(record).x()
            + nm::view::VertexView(record).y() * 0x64
            + nm::view::VertexView(record).z() * 0x2710
            + (all + 1) * 0xF4240;
    s32 tex = native::gta_make_text_texture(key, 0xE);
    if (tex == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    if (*P<u8>((u32)tex) == 0xFFu) {
        native::rom_write_record_stats_text(tex, P<void>((s32)record.a), all);
    }
    return tex;
}

// func_801134C8 (two_character_text)
// Returns a cached text texture holding the two characters at `chars` (the shared
// empty text if `chars` is null or no cache record is free).
s32 gta_two_character_text(P<void> chars) {
    if (chars.a == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    s32 key = ((s32)nm::view::BytePairView(chars).b0() << 8) | (s32)nm::view::BytePairView(chars).b1();
    s32 rec = native::gta_make_text_texture(key, 0xB);
    if (rec == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    if (*P<u8>((u32)rec) == 0xFFu) {
        *P<u8>((u32)rec + 0u) = nm::view::BytePairView(chars).b0();
        *P<u8>((u32)rec + 1u) = nm::view::BytePairView(chars).b1();
        *P<s8>((u32)rec + 2u) = 0;
    }
    return rec;
}

// func_8011A078 (item_gallery_hide_frame)
// Item gallery: sends the widget commands that slide the page frame away, moves on
// to gallery step 2 and hides the preview actor.
void gta_item_gallery_hide_frame(P<void> editor) {
    native::gwm_menu_widget_command(0, 0, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0x80, 0, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0x38, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 0x80, 0x64, 0);
    native::gwm_menu_widget_command(0, 4, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0x80, 0, 0);
    nm::gallery_page_step() = 2;
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
}

// func_8011A704 (close_item_gallery)
// Item gallery close: sends the closing commands for widget group 0, redraws the
// photo grid from the gallery item slots, issues the commands for widget group 1
// and moves on to gallery step 4.
void gta_close_item_gallery(void) {
    native::gwm_menu_widget_command(0, 0, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0x80, 0, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0x38, 0, 0x80, 0, 0);
    native::roster_caw_photo_grid(0, (s32)nm::addr::gallery_item_slots, 0);
    native::gwm_menu_widget_command(1, 0x3A, 0xF, 5, 0, 1);
    native::gwm_menu_widget_command(1, 0x32, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(1, 0x33, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(1, 0x35, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(1, 0x36, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(1, 0x34, 0xF, 5, 0, 0);
    native::gwm_menu_widget_command(1, 0x37, 0xF, 5, 0, 1);
    nm::gallery_page_step() = 4;
}

// func_8011CDF8 (narrow_span_to_width_right)
// Right-aligned text clipping: if the text is narrower than `full`, moves the start
// of `span` right in proportion and returns the text width; otherwise returns `full`.
s32 gta_narrow_span_to_width_right_native(P<void> picture, s32& x0, s32& x1, s32 full) {
    if (full == 0) {
        return 0;
    }
    s32 used = nm::view::TextTextureView(picture).width();
    if (used < full) {
        s32 w = x1 - x0;
        s32 scaled = w * used;
        x0 = x0 + (w - LIFT_DIV(scaled, full));
        return nm::view::TextTextureView(picture).width();
    }
    return full;
}

s32 gta_narrow_span_to_width_right(P<void> picture, P<void> span, s32 full) {
    if (full == 0) {
        return 0;
    }
    if (nm::view::TextTextureView(picture).width() < full) {
        s32 x0 = nm::view::Span2iView(span).start();
        s32 x1 = nm::view::Span2iView(span).end();
        s32 res = gta_narrow_span_to_width_right_native(picture, x0, x1, full);
        nm::view::Span2iView(span).start() = x0;
        return res;
    }
    return full;
}

// func_8012DCA0 (set_row_pair_choice)
// Sets the choices of two linked option rows according to `mode` (1 keeps exactly
// one of them on, 2 and 3 are fixed combinations) and syncs their slider positions.
void gta_set_row_pair_choice(P<void> row_a, P<void> row_b, s32 mode) {
    if (mode == 2) {
        nm::view::MenuRowView(row_a).choice() = 1;
        nm::view::MenuRowView(row_b).choice() = 1u;
    } else if (mode == 1) {
        if (nm::view::MenuRowView(row_a).choice() != 0) {
            nm::view::MenuRowView(row_a).choice() = 1;
            nm::view::MenuRowView(row_b).choice() = 0u;
        } else {
            nm::view::MenuRowView(row_b).choice() = 1u;
        }
    } else if (mode == 3) {
        nm::view::MenuRowView(row_a).choice() = 2;
        nm::view::MenuRowView(row_b).choice() = 1u;
    }
    nm::view::MenuRowView(row_a).bar_position() = (s16)((s32)(s8)static_cast<u8>(nm::view::MenuRowView(row_a).choice()) << 7);
    nm::view::MenuRowView(row_b).bar_position() = (s16)((s32)(s8)static_cast<u8>(nm::view::MenuRowView(row_b).choice()) << 7);
}

// func_8012E640 (mall_hide_frame)
// Mall page: same hide-frame command batch as the item gallery; moves on
// to mall step 2 and hides the preview actor.
void gta_mall_hide_frame(P<void> editor) {
    native::gwm_menu_widget_command(0, 0, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0x80, 0, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0x38, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 0x80, 0x64, 0);
    native::gwm_menu_widget_command(0, 4, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0x80, 0, 0);
    nm::mall_page_step() = 2;
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
}

// func_80131710 (pak_page_hide_frame)
// Controller pak page: same hide-frame command batch; moves on to pak step 2 and
// hides the preview actor.
void gta_pak_page_hide_frame(P<void> editor) {
    native::gwm_menu_widget_command(0, 0, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0x80, 0, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0x38, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 0x80, 0x64, 0);
    native::gwm_menu_widget_command(0, 4, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0x80, 0, 0);
    nm::pak_page_step() = 2;
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
}

// func_8013DA18 (init_menu_screen_14)
// Initialises menu screen 14: row 6's label comes from the title on the line, the
// list rows are filled, and row 7 is enabled (as the list scroller) only when there
// are 7 or more entries.
void gta_init_menu_screen_14(void) {
    P<void> rows = nm::screen_14_rows();
    nm::view::MenuRowView(rows)[6].label_s() = (s16)(nm::title_on_the_line() + 0x7800);
    nm::screen_14_top() = 0u;
    s32 count = native::ama_fill_screen_14_rows(0);
    nm::screen_14_list_count() = count;
    rows = nm::screen_14_rows();
    nm::screen_14_cursor() = 0;
    P<void> row7 = rows + 7 * 0x88;
    if (count < 7) {
        nm::view::MenuRowView(row7).flags() = (u16)(nm::view::MenuRowView(row7).flags() | 1u);
        return;
    }
    nm::view::MenuRowView(row7).flags() = (u16)(nm::view::MenuRowView(row7).flags() & 0xFFF0u);
    nm::view::MenuRowView(row7).label() = (s16)(nm::screen_14_top() + 0xC00);
    nm::view::MenuRowView(row7).kind_data() = (s16)((nm::screen_14_list_count() << 8) | 6);
}

// func_80142098 (grey_palette)
// Converts a 16-colour RGBA5551 palette to greys in place (green weighted 0.7, blue
// 0.4); transparent entries become 0.
void gta_grey_palette(P<void> picture) {
    P<u16> entry = P<u16>(P<void>(nm::view::PicturePairView(picture).palette()).a);
    for (s32 i = 0; i < 16; ++i, entry += 2) {
        u16 val = *entry;
        if (val & 1u) {
            u32 shifted = (u32)val << 16;
            f32 r = (f32)(s32)(shifted >> 27);
            f32 g = (f32)(((s32)shifted >> 22) & 0x1F) * 0.7f;
            f32 b = (f32)(((s32)shifted >> 17) & 0x1F) * 0.4f;
            s32 grey = LIFT_TRUNC_W_S((r + g + b) * 0.3333333f) & 0x1F;
            *entry = (u16)((grey << 11) | (grey << 6) | (grey * 2) | 1);
        } else {
            *entry = 0u;
        }
    }
}

// func_8014216C (step_widget_spin)
// Advances a widget's rotation by its spin step, keeping the angle within 0..2*pi.
void gta_step_widget_spin(P<void> widget) {
    f32 angle = nm::view::WidgetView(widget).angle() + nm::view::WidgetView(widget).spin_step();
    f64 two_pi = nm::f64_2_pi();
    if (two_pi <= (f64)angle) {
        angle = (f32)((f64)angle - two_pi);
    }
    if (angle < 0.0f) {
        angle = (f32)((f64)angle + two_pi);
    }
    nm::view::WidgetView(widget).angle() = angle;
}

// func_80008184 (make_text_texture)
// Finds or claims the cache record for a (text, style) pair. A newly claimed record
// is zeroed and its first byte set to 0xFF so the caller knows it must be drawn.
// Returns 0 if either argument is 0 or no record is available.
s32 gta_make_text_texture(s32 text, s32 style) {
    if (text == 0 || style == 0) {
        return 0;
    }
    s32 rec = static_cast<s32>(native::awa_find_text_record(text, style).a);
    if (rec == 0) {
        return 0;
    }
    if (nm::view::OSScTaskView(rec).msg_q() == 0) {
        nm::view::OSScTaskView(rec).msg_q() = text;
        nm::view::OSScTaskView(rec).msg() = style;
        native::mem_zero_bytes(rec, 0x50);
        *P<s8>((u32)rec) = (s8)0xFF;
    }
    return rec;
}

// func_80010688 (attach_part_mesh_from_pool)
// Points a bone at one part of a model (0x34-byte part records): copies the part's
// flag and vertices and sets up the bone's draw object to use `pool`.
void gta_attach_part_mesh_from_pool(P<void> bone, s32 parts, s32 pool, s32 part_index) {
    P<void> part((u32)(parts + (s32)(s16)part_index * 0x34));
    nm::view::BoneView(bone).part_flag_6() = nm::view::ModelPartView(part).flag_6();
    nm::view::BoneView(bone).vertices() = nm::view::ModelPartView(part).points();
    native::eng_give_bone_draw_object((s32)bone.a, (s32)nm::view::ModelPartView(part).point_count());
    P<void> draw_obj = nm::view::BoneView(bone).draw_object();
    nm::view::DrawObjectView(draw_obj).flags() = 1;
    nm::view::DrawObjectView(draw_obj).point_count() = (s16)(s8)static_cast<u8>(nm::view::ModelPartView(part).point_count());
    nm::view::DrawObjectView(draw_obj).first_point() = (s16)(s8)static_cast<u8>(nm::view::ModelPartView(part).first_point());
    nm::view::DrawObjectView(draw_obj).pool() = pool;
    nm::view::DrawObjectView(draw_obj).mesh() = nm::view::ModelPartView(part).points();
}

// func_800159FC (show_model)
// Shows (on = 1) or hides a model slot by clearing or setting bit 0x80 of its draw
// flags. Showing is refused (returns 0) while the slot's load-state byte is
// non-negative.
s32 gta_show_model(s32 slot, s32 on) {
    s32 s = (s32)(s16)slot;
    s32 res = on;
    if ((s16)on == 1) {
        if (*P<s8>(nm::addr::model_slot_load_states + (u32)s) >= 0) {
            res = 0;
        } else {
            s32 flags = (s32)(*P<u8>(nm::addr::model_slot_draw_flags + (u32)(s * 0x1810)) & 0x7Fu);
            native::skel_show(s, flags);
        }
    } else {
        s32 flags = (s32)(*P<u8>(nm::addr::model_slot_draw_flags + (u32)(s * 0x1810)) | 0x80u);
        native::skel_show(s, flags);
    }
    return (s32)(s16)res;
}

// func_80018888 (set_descriptor_extra_meshes)
// Copies the tattoo mesh list for the wrestler's tattoo choice into the model
// descriptor's extra-mesh slots.
void gta_set_descriptor_extra_meshes(s32 descriptor, P<void> looks) {
    P<s8> part_at(nm::addr::descriptor_extra_mesh_parts);
    P<s16> dst((u32)(descriptor + 0x1E0));
    s32 tattoo = nm::view::LooksView(looks).tattoo();
    P<s16> src = *P<P<s16>>(nm::addr::tattoo_mesh_lists + (u32)(tattoo * 4));
    if (dst.a != 0 && src.a != 0 && *part_at != 0) {
        do {
            *dst = *src;
            part_at += 1;
            src += 2;
            dst += 4;
        } while (*part_at != 0);
    }
}

// func_8002B924 (next_audio_frame_size)
// Chooses how many samples the next audio frame should produce, using a smaller or
// larger frame once to pull the queued sample count back into its target window.
s32 gta_next_audio_frame_size(u32 queued) {
    u32 extra = nm::audio_frame_extra_samples();
    if (extra + 0xB8u < queued) {
        if (nm::audio_frame_in_range() != 0) {
            nm::audio_frame_in_range() = 0;
            return nm::audio_frame_samples_small();
        }
    } else if (queued < extra) {
        if (nm::audio_frame_in_range() != 0) {
            nm::audio_frame_in_range() = 0;
            return nm::audio_frame_samples_large();
        }
    } else {
        nm::audio_frame_in_range() = 1;
    }
    return nm::audio_frame_samples();
}

// func_800338A0 (fx_filter_buffer)
// Emits the three audio commands that run the reverb low-pass filter over `buffer`
// and returns the advanced command pointer.
P<void> gta_fx_filter_buffer(P<void> lp, s32 buffer, s32 count, P<void> commands) {
    u32 buf16 = (u32)(buffer & 0xFFFF);
    nm::view::GfxView(commands).w0() = (s32)(buf16 | 0x08000000u);
    nm::view::GfxView(commands).w1() = (s32)((buf16 << 16) | ((u32)(count * 2) & 0xFFFFu));
    nm::view::GfxView(commands)[1].w0() = 0x0B000020;    nm::view::GfxView(commands)[1].w1() = native::os_virtual_to_physical(lp + 8);    nm::view::GfxView(commands)[2].w0() = (s32)((nm::view::ALLowPassView(lp).first_byte() << 16) | static_cast<u16>(nm::view::ALLowPassView(lp).gain()) | 0x0E000000u);    s32 state = static_cast<s32>(P<void>(nm::view::ALLowPassView(lp).state()).a);
    nm::view::GfxView(commands)[2].w1() = native::os_virtual_to_physical(state);    nm::view::ALLowPassView(lp).first() = 0;
    return commands + 0x18;
}

// func_80033BE0 (al_copy)
// Byte-by-byte copy used by the audio library.
void gta_al_copy(P<u8> source, P<u8> destination, s32 length) {
    if (length > 0) {
        for (s32 i = 0; i < length; ++i) {
            *P<u8>(destination + i) = *P<u8>(source + i);
        }
    }
}


// func_800DA388 (free_models_after_front_end)
// Frees everything the front end loaded: all front-end model slots, match object models,
// animation streams, the venue (if one is loaded) and the scene actors.
void gta_free_models_after_front_end(void) {
    const s32 saved_slots = nm::state::tier1().six_man.active_slot_count;
    const s32 fe_slots = (native::scene_ext_state().fe_model_slots > 4) ? native::scene_ext_state().fe_model_slots : 4;
    nm::state::tier1().six_man.active_slot_count = (saved_slots > fe_slots) ? saved_slots : fe_slots;
    for (s32 i = 0; i < fe_slots; ++i) {
        native::hfs_free_model_slot(i);
    }
    native::htm_free_match_object_models();
    native::pmc_free_animation_streams();
    nm::state::tier1().six_man.active_slot_count = saved_slots;
    native::scene_ext_state().fe_model_slots = 4;
    if (nm::venue_mode() != 0) {
        native::core_free_venue();
    }
    native::sh_free_scene_actors();
}

// func_800DD91C (minutes_seconds_text)
// Returns a cached "minutes:seconds" text texture for the given time.
s32 gta_minutes_seconds_text(s32 minutes, s32 seconds) {
    s32 total = minutes * 60 + seconds;
    s32 tex = native::gta_make_text_texture(total | 0x10000, 0xC);
    if (tex == 0) {
        return (s32)nm::addr::front_end_empty_text;
    }
    if (*P<u8>((u32)tex) == 0xFFu) {
        native::awa_format_minutes_seconds(tex, total);
    }
    return tex;
}

// func_800EBCA8 (side_of_man)
// Which side of the wrestler a direction is on, from the difference to his facing:
// 0 within 0x200, 2 beyond 0x600, 1 or 3 for the two sides in between. The result is
// turned half-way round when bit 0 of flags_8a is set.
s32 gta_side_of_man(P<void> man, s32 angle) {
    s32 diff = native::math_angle_difference(nm::view::WrestlerView(man).facing(), angle);
    s32 side = 2;
    if (native::math_iabs(diff) < 0x601) {
        side = 0;
        if (native::math_iabs(diff) >= 0x200) {
            side = (diff < 0) ? 1 : 3;
        }
    }
    if (nm::view::WrestlerView(man).flags_8a() & 1u) {
        side = (side + 2) & 3;
    }
    return side;
}

// func_800F0D58 (draw_big_font_text)
// Draws a string in the big font into a text texture, glyph by glyph.
void gta_draw_big_font_text(P<void> record) {
    P<u8> p = *P<P<u8>>(record + 0);
    s32 x = 0;
    for (u8 ch = *p; ch != 0; p += 1, ch = *p) {
        x += nm_arg<s32>(native::hfs_draw_big_font_glyph((s32)ch, nm::view::TextTextureView(record).picture_i(), x, (s32)nm::view::TextTextureView(record).pitch()));
    }
}

// func_800F0DA4 (remember_last_plan)
// Pushes the current AI plan onto the front of this slot's 10-entry plan history
// unless it is unchanged or zero.
void gta_remember_last_plan(s32 slot) {
    s32 plan = nm::view::AiRecordView(nm::ai_record_now()).plan();
    if (plan == 0) {
        return;
    }
    u32 base = nm::addr::ai_plan_history + (u32)(slot * 0x14);
    if (plan == *P<s16>(base)) {
        return;
    }
    for (s32 i = 9; i > 0; --i) {
        *P<u16>(base + (u32)(i * 2)) = *P<u16>(base + (u32)((i - 1) * 2));
    }
    *P<s16>(base) = (s16)nm::view::AiRecordView(nm::ai_record_now()).plan();
}

// func_8010F5C0 (place_actor_on_mark)
// Puts a scene actor on its mark (position and facing from the mark table). Marks
// within 300 units of the centre are placed at ring height (y = 90) unless `mode`
// is -4 or -3.
void gta_place_actor_on_mark(s32 actor, s32 mode) {
    P<void> rec(nm::ref<u32>(nm::addr::scene_actors) + (u32)(actor * 0x318));
    s32 mark = *P<s32>(nm::addr::actor_marks + (u32)(actor * 4));
    u32 moff = (u32)(mark * 8);
    f32 x = (f32)*P<s16>(nm::addr::actor_mark_table_x + moff);
    f32 z = (f32)*P<s16>(nm::addr::actor_mark_table_z + moff);
    nm::view::SceneActorView(rec).x() = x;
    nm::view::SceneActorView(rec).z() = z;
    nm::view::SceneActorView(rec).facing() = (s32)*P<u16>(nm::addr::actor_mark_table_facing + moff);
    if ((u32)(mode + 4) >= 2u && x > -300.0f && x < 300.0f && z > -300.0f && z < 300.0f) {
        nm::view::SceneActorView(rec).y() = 90.0f;
        return;
    }
    nm::view::SceneActorView(rec).y() = 0.0f;}

// func_801104A0 (show_text_read_page_turn)
// Shows a "turn page" prompt and reads the pad: returns -1 for Z, 1 for C-left,
// 0 otherwise.
s32 gta_show_text_read_page_turn(s32 text, s32 side) {
    s32 x = (side <= 0) ? 0x1B8 : 0x168;
    if (text >= 0) {
        native::hooks_sprite_request(text, x, 0xD0, 0x30, 0x100);
    }
    u16 pressed = nm::pad_pressed();
    if (pressed & 0x2000u) {
        return -1;
    }
    if (pressed & 2u) {
        return 1;
    }
    return 0;
}

// func_8011D4CC (restore_page_after_preview)
// Once the menu widgets have finished leaving: rebuilds the page frame, slides the
// widgets back in, resets the step and sets the editor's current page to the one
// linked at +4 of the page it was on.
void gta_restore_page_after_preview(P<void> editor, P<s8> step) {
    if (!(native::awa_wait_menu_widgets_gone() & 0xFF)) {
        return;
    }
    native::htm_build_page_frame_widgets(0);
    native::gwm_menu_widget_command(0, 0, 0x10, 0xA, 0, 0);
    native::gwm_menu_widget_command(0, 0, 0, 0, 0x64, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0, -0x64, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 0x38, 0, 0x8000, -0x64, 0);
    native::gwm_menu_widget_command(0, 4, 0, 0, 0, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0, -0x64, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0, -0x64, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0, -0x64, 0);
    *step = 0;
    u32 cur_page = static_cast<u32>(nm::view::EditorStateView(editor).page());
    nm::view::EditorStateView(editor).page() = nm::view::EditorPageView(cur_page).back_page();
}

// func_8011E888 (place_or_walk_scene_actor)
// First call for an actor: place him at his scene placement. After that, walk him
// towards his target.
void gta_place_or_walk_scene_actor(s32 actor) {
    P<void> rec(nm::ref<u32>(nm::addr::scene_actors) + (u32)(actor * 0x318));
    if (native::scene_walk_path_get(actor) == 0) {
        const auto pl = native::scene_place_get(actor);
        nm::view::SceneActorView(rec).x() = pl.x;
        nm::view::SceneActorView(rec).y() = pl.y;
        nm::view::SceneActorView(rec).z() = pl.z;
        nm::view::SceneActorView(rec).facing() = pl.facing;
        native::scene_walk_path_set(actor, 1);
        return;
    }
    native::gam_walk_scene_actor_to_target(actor);
}

// func_80130180 (apply_lying_end_pose)
// If the wrestler's end pose is a lying pose (0x14..0x2F): copies the pose's low bit
// into bit 0 of flags_8a and sets flag 0x10 of flags_80 only for poses 0x2C/0x2D.
// Returns 1 if applied, 0 for any other pose.
s32 gta_apply_lying_end_pose(P<void> wrestler) {
    u8 pose = nm::view::WrestlerView(wrestler).end_pose();
    if ((u32)(pose - 0x14u) >= 0x1Cu) {
        return 0;
    }
    u16 f8a = nm::view::WrestlerView(wrestler).flags_8a();
    nm::view::WrestlerView(wrestler).flags_8a() = (pose & 1u) ? (u16)(f8a | 1u) : (u16)(f8a & 0xFFFEu);
    u16 f80 = nm::view::WrestlerView(wrestler).flags_80();
    nm::view::WrestlerView(wrestler).flags_80() = ((u32)(nm::view::WrestlerView(wrestler).end_pose() - 0x2Cu) < 2u)
        ? (u16)(f80 | 0x10u) : (u16)(f80 & 0xFFEFu);
    return 1;
}

// func_8013C91C (switch_data_page_tab)
// Switches the data page to another tab: refreshes the list, disables rows 6, 7 and
// 9, and applies the tab's row set.
s32 gta_switch_data_page_tab(s32 tab) {
    P<void> rows = nm::data_page_rows();
    s32 list_result = native::qcs_show_data_page_tab_2_list();
    nm::view::MenuRowView(rows)[6].flags() = (u16)(nm::view::MenuRowView(rows)[6].flags() | 1u);
    nm::view::MenuRowView(rows)[7].flags() = (u16)(nm::view::MenuRowView(rows)[7].flags() | 1u);
    nm::view::MenuRowView(rows)[9].flags() = (u16)(nm::view::MenuRowView(rows)[9].flags() | 1u);
    native::tfs_set_data_page_tab_rows(tab);
    nm::data_page_tab() = static_cast<u16>(tab);
    return static_cast<s32>(list_result);
}

// func_801416A0 (store_profile_page)
// Writes the profile page's fields (names, weight, height, voice and so on) back
// into the costume record being edited.
void gta_store_profile_page(void) {
    P<void> rows = nm::profile_page_rows();
    native::mem_copy_memory((s32)nm::addr::profile_name_buffer, nm::edit_costume_record(), 0x14);
    native::mem_copy_memory((s32)nm::addr::profile_short_name_text, static_cast<s32>(nm::edit_costume_record() + 0x15), 0xA);
    u32 rec = (u32)nm::edit_costume_record();
    nm::view::SuperstarProfileView(rec).stable() = 0;
    nm::view::SuperstarProfileView(rec).style() = 0;
    nm::view::SuperstarProfileView(rec).weight_a() = (s8)(nm::view::MenuRowView(rows)[2].byte_75() - 0x3Cu);
    nm::view::SuperstarProfileView(rec).height() = (s16)(static_cast<u16>(nm::view::MenuRowView(nm::view::MenuRowView(rows)[3].addr()).list_top()) - 0xC8u);
    nm::view::SuperstarProfileView(rec).weight_b() = *P<u8>(nm::addr::profile_choice_rows + (u32)(s32)nm::view::MenuRowView(rows)[6].list_top());
    nm::view::SuperstarProfileView(rec).voice() = (s8)static_cast<u16>(nm::view::MenuRowView(nm::view::MenuRowView(rows)[7].addr()).list_top());
}

// func_80142BE8 (step_widget_palette_cycle)
// Palette colour cycling for a widget: after a two-call delay, each call rotates
// palette entries 2..14 by one place.
void gta_step_widget_palette_cycle(P<void> widget) {
    f32 step = nm::view::WidgetView(widget).spin_step();
    if (step < 2.0f) {
        nm::view::WidgetView(widget).spin_step() = step + 1.0f;
        return;
    }
    P<void> pal = P<void>(static_cast<s32>(nm::view::WidgetView(widget).palette()));
    u16 last = nm::view::WidgetPaletteCycleView(pal).w1c();
    for (s32 i = 0xE; i >= 3; --i) {
        *P<u16>(pal + i * 2) = *P<u16>(pal + (i - 1) * 2);
    }
    nm::view::WidgetPaletteCycleView(pal).w4() = last;
}

// func_80003848 (start_music_from_bank)
// Stops the current music and starts a tune from the music bank; remembers its
// handle and level. Does nothing when sound is off.
s32 gta_start_music_from_bank(s32 sound, s32 level, s32 arg2, s32 arg3, s32 arg4) {
    if (nm::sound_off() != 0) {
        return 0;
    }
    native::hooks_music_stop(0);
    native::aud_set_next_sound_bank(nm::music_bank());
    s32 handle = native::sls_start_sound_effect((s32)(s16)sound, (s32)(s16)level, (s32)(s16)arg2, (s32)(s16)arg3, (s32)(s16)arg4);
    nm::sound_handle() = handle;
    nm::music_level() = (s16)level;
    return handle;
}

// func_80007F34 (character_size)
// Returns 2 for the lead byte of a two-byte character (high nibble 8, 9, E or F),
// otherwise 1.
s32 gta_character_size(P<u8> text) {
    u8 hi = (u8)(*text & 0xF0u);
    if (hi == 0x80u || hi == 0x90u || hi == 0xE0u || hi == 0xF0u) {
        return 2;
    }
    return 1;
}

// func_8000BAD8 (fill_match_record_from_superstar)
// Fills a match record for a wrestler and costume: size code, weight, entrance song,
// moveset and name fields. Does nothing for an unknown wrestler ID.
void gta_fill_match_record_from_superstar(s32 superstar, s32 costume, P<void> record) {
    if (native::roster_id_to_ord(superstar) == 0) {
        return;
    }
    s32 mv = native::wh_superstar_moveset(superstar);
    s32 rr = native::mn_superstar_roster_record(superstar, costume);
    s32 ht = static_cast<s32>(native::core_superstar_height(superstar, costume));
    nm::view::MatchRecordInitView(record).b1() = (s8)native::core_size_code_scale(ht);
    nm::view::MatchRecordInitView(record).w2() = (s16)static_cast<s32>(native::eng_superstar_weight(superstar, costume));
    *P<s8>(record) = (s8)native::media_entrance_song(superstar, costume);
    native::mem_copy_memory(mv, (s32)(record + 0x04).a, 0xB8);
    native::mem_copy_memory(mv + 0xB8, (s32)(record + 0xBC).a, 0x20);
    native::mem_copy_memory(rr, (s32)(record + 0xDC).a, 0x15);
    native::mem_copy_memory(rr + 0x15, (s32)(record + 0xF1).a, 0x0B);
    native::mem_copy_memory(rr + 0x31, (s32)(record + 0xFC).a, 0x17);
}

// func_80018510 (decode_part_link_field)
// Extracts one field from a packed model-part link word: fields 0..2 are bone
// numbers looked up from 4-bit codes, field 3 is a signed 4-bit value.
s32 gta_decode_part_link_field(u32 link, s32 field) {
    switch (field & 0xFFFF) {
        case 0: return *P<s8>(nm::addr::part_link_field0_bone_map + (link & 0xFu));
        case 1: return *P<u8>(nm::addr::part_link_bone_map + ((link >> 4) & 0xFu));
        case 2: return *P<u8>(nm::addr::part_link_bone_map + ((link >> 8) & 0xFu));
        case 3: return (s32)(link << 16) >> 28;
        default: return -1;
    }
}

// func_800278E4 (set_sound_pan_scale)
// Sets the pan scale on every channel playing the given sound handle (and sets the
// channel byte at +0xBE to 0xFF). Returns the number of channels changed.
s32 gta_set_sound_pan_scale(s32 handle, s32 scale) {
    if (handle == 0) {
        return 0;
    }
    s32 count = 0;
    s32 total = nm::sound_channel_count();
    u32 ch = (u32)nm::sound_channels();
    for (s32 i = 0; i < total; ++i, ch += 0x13Cu) {
        if (nm::view::SoundChannelView(ch).handle() == handle) {
            ++count;
            nm::view::SoundChannelView(ch).pan_scale() = (s16)scale;
            nm::view::SoundChannelView(ch).last_pan() = (s8)0xFF;
        }
    }
    return count;
}

// func_80027F38 (queue_sound_command)
// Appends an 8-byte command to the sound command ring. Returns 0 if the ring is full.
s32 gta_queue_sound_command(s32 command) {
    s32 write_idx = nm::sound_command_write();
    s32 ring_size = nm::sound_command_ring_size();
    s32 next_write = LIFT_REM(write_idx + 1, ring_size);
    if (next_write == nm::sound_command_read()) {
        return 0;
    }
    s32 ring = nm::sound_command_ring();
    native::tfs_move_bytes(ring + write_idx * 8, command, 8);
    nm::sound_command_write() = next_write;
    return 1;
}

// Native variant of queue_sound_command taking opcode and parameter directly.
s32 gta_queue_sound_command_native(s8 opcode, s32 param) {
    s32 write_idx = nm::sound_command_write();
    s32 ring_size = nm::sound_command_ring_size();
    s32 next_write = LIFT_REM(write_idx + 1, ring_size);
    if (next_write == nm::sound_command_read()) {
        return 0;
    }
    u32 dst = static_cast<u32>(nm::sound_command_ring() + write_idx * 8);
    *P<u32>(dst) = 0u;
    nm::view::SoundCmdView(dst).opcode_s() = opcode;
    *P<s32>(dst + 4u) = param;
    nm::sound_command_write() = next_write;
    return 1;
}

// func_8002B2DC (audio_add_scheduler_client)
// Creates the audio manager (two message queues) and registers it as a client of
// the audio scheduler.
void gta_audio_add_scheduler_client(void) {
    s32 block = native::aud_alloc(0x58);
    nm::audio_manager() = block;
    native::os_create_mesg_queue(block + 8, block + 0x20, 4);
    s32 mgr = nm::audio_manager();
    native::os_create_mesg_queue(mgr + 0x30, mgr + 0x48, 4);
    mgr = nm::audio_manager();
    s32 sc = nm::audio_scheduler();
    native::eng_scheduler_add_client(sc, mgr, mgr + 8);
}

// func_8002DF90 (n_al_syn_set_pan)
// Queues a pan change (parameter type 0xC) for a synth voice, timed at the synth's
// current time plus the voice's offset.
void gta_n_al_syn_set_pan(P<void> voice, s32 pan) {
    if (static_cast<u32>(P<void>(nm::view::NPVoiceView(voice).voice()).a) == 0) {
        return;
    }
    s32 update = static_cast<s32>(native::core_n_alloc_param().a);
    if (update == 0) {
        return;
    }
    P<void> pvoice = nm::view::NPVoiceView(voice).voice();
    s32 cur_time = nm::view::NSynthView(nm::n_synth()).current_time();
    s32 offset = nm::view::NPVoiceView(pvoice).offset();
    nm::view::ALParamView(update).type() = 0xC;
    nm::view::ALParamView(update).data() = pan & 0xFF;
    nm::view::ALParamView(update).next() = P<void>(0);
    nm::view::ALParamView(update).delta() = cur_time + offset;
    native::brc_n_al_envmixer_param(P<void>((s32)pvoice.a), 3, update);
}

// func_8002E020 (n_al_syn_set_pitch)
// Queues a pitch-ratio change (parameter type 7) for a synth voice.
void gta_n_al_syn_set_pitch(P<void> voice, f32 ratio) {
    if (static_cast<u32>(P<void>(nm::view::NPVoiceView(voice).voice()).a) == 0) {
        return;
    }
    s32 update = static_cast<s32>(native::core_n_alloc_param().a);
    if (update == 0) {
        return;
    }
    P<void> pvoice = nm::view::NPVoiceView(voice).voice();
    s32 cur_time = nm::view::NSynthView(nm::n_synth()).current_time();
    s32 offset = nm::view::NPVoiceView(pvoice).offset();
    nm::view::ALParamView(update).type() = 7;
    *P<f32>((u32)update + 0x0Cu) = ratio;
    *P<s32>((u32)update + 0x00u) = 0;
    nm::view::ALParamView(update).delta() = cur_time + offset;
    native::brc_n_al_envmixer_param(P<void>((s32)pvoice.a), 3, update);
}

// func_8002E1F0 (n_al_syn_stop_voice)
// Queues a stop-voice request (parameter type 0xF) for a synth voice.
void gta_n_al_syn_stop_voice(P<void> voice) {
    if (static_cast<u32>(P<void>(nm::view::NPVoiceView(voice).voice()).a) == 0) {
        return;
    }
    s32 update = static_cast<s32>(native::core_n_alloc_param().a);
    if (update == 0) {
        return;
    }
    P<void> pvoice = nm::view::NPVoiceView(voice).voice();
    s32 cur_time = nm::view::NSynthView(nm::n_synth()).current_time();
    s32 offset = nm::view::NPVoiceView(pvoice).offset();
    nm::view::ALParamView(update).type() = 0xF;
    *P<s32>((u32)update + 0x00u) = 0;
    nm::view::ALParamView(update).delta() = cur_time + offset;
    native::brc_n_al_envmixer_param(P<void>((s32)pvoice.a), 3, update);
}

// func_8003D780 (find_character)
// Returns a pointer to the first occurrence of `character` in a string, or null.
P<u8> gta_find_character(P<u8> text, s32 character) {
    s8 target = (s8)character;
    for (P<u8> p = text;; p += 1) {
        s8 ch = *P<s8>(p);
        if (ch == target) {
            return p;
        }
        if (ch == 0) {
            return P<u8>(0);
        }
    }
}

// func_8003E340 (sp_raw_start_dma)
// Starts a signal-processor DMA transfer; `direction` selects which of the two
// length registers receives length - 1. Returns -1 if the processor is busy.
s32 gta_sp_raw_start_dma(s32 direction, s32 rsp_address, s32 ram_address, s32 length) {
    if (native::util_signal_processor_busy() != 0) {
        return -1;
    }
    *P<s32>(0xA4040000u) = rsp_address;
    *P<s32>(0xA4040004u) = native::os_virtual_to_physical(ram_address);
    u32 len_reg = (direction == 0) ? 0xA404000Cu : 0xA4040008u;
    *P<s32>(len_reg) = length - 1;
    return 0;
}

// func_800E06D8 (load_menu_picture_block)
// Emits display-list commands that load a menu text picture as a colour-indexed
// texture block. Returns the picture, or 0 if it is not loaded.
s32 gta_load_menu_picture_block_dl(u32& dl, s32 text) {
    const nm::PictureData d = native::menu_text_picture_data_native(text);
    if (d.picture == 0) {
        return 0;
    }
    native::htm_load_ci_texture_block_dl(dl, ((nm::view::PictureFileView(d.picture).bits() == 8u) ? 1 : 0), (s32)nm::view::PictureFileView(d.picture).width(), (s32)nm::view::PictureFileView(d.picture).height(), d.pixels, d.palette);
    return d.picture;
}

s32 gta_load_menu_picture_block(P<s32> display_list, s32 text) {
    u32 cmds = static_cast<u32>(*display_list);
    const s32 pic = gta_load_menu_picture_block_dl(cmds, text);
    if (pic != 0) {
        *display_list = static_cast<s32>(cmds);
    }
    return pic;
}

// func_800E0804 (load_streamed_picture)
// Same as above for a picture from a streamed picture slot (palette and pixels
// follow its 16-byte header).
s32 gta_load_streamed_picture_dl(u32& dl, s32 file, s32 slot) {
    const s32 pic = native::wrs_streamed_picture_slot(file, slot);
    if (pic == 0) {
        return 0;
    }
    const s32 palette = pic + 0x10;
    const s32 pixels = palette + (s32)nm::view::PictureFileView(pic).colour_count() * 2;
    native::htm_load_ci_texture_block_dl(dl, ((nm::view::PictureFileView(pic).bits() == 8u) ? 1 : 0), (s32)nm::view::PictureFileView(pic).width(), (s32)nm::view::PictureFileView(pic).height(), pixels, palette);
    return pic;
}

s32 gta_load_streamed_picture(P<s32> display_list, s32 file, s32 slot) {
    u32 cmds = static_cast<u32>(*display_list);
    const s32 pic = gta_load_streamed_picture_dl(cmds, file, slot);
    if (pic != 0) {
        *display_list = static_cast<s32>(cmds);
    }
    return pic;
}

// func_800E0958 (set_menu_picture_texture)
// Emits display-list commands that select a menu text picture as the current
// texture using the 16-bit load path.
s32 gta_set_menu_picture_texture(P<s32> display_list, s32 text) {
    u32 cmds = static_cast<u32>(*display_list);
    const nm::PictureData d = native::menu_text_picture_data_native(text);
    if (d.picture == 0) {
        return 0;
    }
    native::gea_set_ci_texture_as_16bit_dl(cmds, ((nm::view::PictureFileView(d.picture).bits() == 8u) ? 1 : 0), (s32)nm::view::PictureFileView(d.picture).width(), d.pixels, d.palette);
    *display_list = static_cast<s32>(cmds);
    return d.picture;
}

// func_800E21B8 (place_on_floor_turned)
// Sets a prop's height to ring level (90) or floor level (0) depending on whether
// its position is inside the area bounds, then builds its rotation/translation matrix.
void gta_place_on_floor_turned(s32 bone, P<void> place) {
    f32 x = nm::view::PlacementView(place).x();
    f32 z = nm::view::PlacementView(place).z();
    s32 inside = native::phys_inside_area_bounds(x, z);
    if ((s16)inside == 0) {
        nm::view::PlacementView(place).y() = 0.0f;    } else {
        nm::view::PlacementView(place).y() = 90.0f;    }
    s32 matrix = bone + 0x1C;
    native::awa_make_rotation_y(matrix, nm::view::PlacementView(place).angle_c_f());
    native::math_mtx_set_translation(matrix, nm::view::PlacementView(place).x_i(), nm::view::PlacementView(place).y_i(), nm::view::PlacementView(place).z_i());
}

// func_800E4540 (store_money_in_save)
// Caps the player's money, copies it and the mall discount level into the save
// image, and writes the save.
void gta_store_money_in_save(void) {
    if (nm::money() > 0x05F5E0F6) {
        nm::money() = 0x05F5E0F6;
    }
    P<void> img = nm::save_image();
    nm::view::SaveImageTailView(img).b6b83() = nm::mall_discount_level();
    img = nm::save_image();
    s32 new_money = nm::money();
    nm::view::SaveImageTailView(img).money() = new_money;
    native::gameplay_save_write();
}

// func_800E522C (delete_pak_note_at)
// Deletes controller-pak note `index` under the save lock. Returns the pak result,
// or -1 for a bad index.
s32 gta_delete_pak_note_at(s32 index) {
    native::save_take_lock();
    if (index < 0 || index >= nm::pak_notes_used()) {
        return -1;
    }
    s32 notes = nm::pak_notes();
    nm::pfs_result() = native::core_delete_pak_note(P<void>(notes + index * 0x50));
    native::save_release_lock();
    return nm::pfs_result();
}

// func_800E883C (show_message_page)
// Requests every sprite of a message page (pages 0..25) from its table of
// {text, x, y, ...} entries.
void gta_show_message_page(u32 page) {
    if (page >= 0x1Au) {
        return;
    }
    P<u16> entry = *P<P<u16>>(nm::addr::message_page_texts + page * 4u);
    for (u16 text = *entry; text != 0u; entry += 0xA, text = *entry) {
        native::hooks_sprite_request((s32)text, (s32)nm::view::Vec3sView(entry).y(), (s32)nm::view::Vec3sView(entry).z(), (s32)nm::view::Vec3sView(entry).s3(), (s32)nm::view::Vec3sView(entry).s4());
    }
}

// func_800F068C (picture_loop_frame_data)
// Clock picture animation: pre-loads the picture for the next second and returns
// the palette and pixels for the current one.
s32 gta_picture_loop_frame_data(s32 seconds, s32 palette, s32 pixels) {
    native::tfs_menu_text_picture(((seconds + 1) % 60) + 0x193, 0);
    return nm_arg<s32>(native::menu_text_picture_data((seconds % 60) + 0x193, palette, pixels));
}

// func_801077D8 (init_editor_pages)
// Fills the 28 editor page records with their three handler pointers.
void gta_init_editor_pages(P<s32> pages) {
    P<void> rec(pages.a);
    for (s32 i = 0; i < 0x1C; ++i, rec += 0x14) {
        u32 off = (u32)(i * 0xC);
        const auto ep = nm::view::EditorPageView(rec);
        ep.cursor() = 0;
        ep.back_page() = 0;
        ep.enter() = *P<s32>(nm::addr::editor_page_handlers + off);
        ep.leave() = *P<s32>(nm::addr::editor_page_handlers_leave + off);
        ep.run() = *P<s32>(nm::addr::editor_page_handlers_run + off);
    }
}

// func_8010990C (pick_entrance_walk_path)
// Chooses the entrance walk path and direction from the partner count and the
// entrance style flag 0x2000.
void gta_pick_entrance_walk_path(void) {
    s32 partners = nm::entrance_partner_count();
    s32 dir;
    if (partners > 0) {
        nm::entrance_walk_path() = 3;
        dir = 4;
    } else if (partners != 0) {
        nm::entrance_walk_path() = (nm::entrance_style() & 0x2000) ? 2 : 0;
        dir = 1;
    } else {
        nm::entrance_walk_path() = (nm::entrance_style() & 0x2000) ? 2 : 0;
        dir = -1;
    }
    nm::entrance_walk_direction() = dir;
}

// func_8010BDF0 (split_entrant_by_team)
// Finds which team entrant number `n` belongs to. Returns the team's first entrant
// number in the low byte and the team index in bits 8..9.
s32 gta_split_entrant_by_team(s32 n) {
    s32 start = 0;
    s32 i = 0;
    for (;;) {
        s32 end = start + (s32)*P<u8>(nm::addr::team_sizes + (u32)i);
        if (n < end) {
            return start | ((i & 3) << 8);
        }
        ++i;
        start = end;
        if (i >= 4) {
            return start | ((i & 3) << 8);
        }
    }
}

// func_80111EF4 (shift_letter)
// Name-entry helper: shifts a letter by `shift` character codes, subtracting 25 when
// it runs past Z or z; other characters are copied unchanged. A zero character
// becomes a space and returns -1.
s32 gta_shift_letter(s32 character, P<s8> out, s32 shift) {
    u32 ch = (u32)(character & 0xFF);
    if (shift != 0 && (((ch - 0x41u) & 0xFFu) < 0x1Au || ((ch - 0x61u) & 0xFFu) < 0x1Au)) {
        s32 shifted = (s32)ch + shift;
        bool in_range = (ch >= 0x5Bu) ? (shifted < 0x7B) : (shifted < 0x5B);
        if (!in_range) {
            shifted -= 0x19;
        }
        *out = (s8)shifted;
        return 0;
    }
    if (ch != 0u) {
        *out = (s8)ch;
        return 0;
    }
    *out = 0x20;
    return -1;
}

// func_80117D04 (update_intro_man_actor)
// Per-frame update of a wrestler shown in an intro: reveals the actor once his model
// is loaded, steps his motion and copies position and facing from the wrestler record.
void gta_update_intro_man_actor(s32 actor, P<void> record, P<void> man, s32 placed) {
    if (placed == 0 && (nm::view::SceneActorView(record).draw_flags() & 0x80)) {
        if (nm::view::SceneActorView(record).load_countdown() != 0) {
            nm::view::SceneActorView(record).start_frame() = 0;
        } else if (nm::view::SceneActorView(record).loaded_superstar() != nm::view::SceneActorView(record).mode_value_268()) {
            nm::view::SceneActorView(record).start_frame() = 0;
        } else {
            nm::view::SceneActorView(record).draw_flags() = 4;
            native::ssd_set_intro_actor_carried_items(actor);
            nm::view::SceneActorView(record).light_request() = 1;
        }
    }
    if (*P<s16>(man + nm::field::Wrestler::state) >= 0) {
        native::ssd_step_intro_man_motion((s32)record.a, (s32)man.a);
    }
    nm::view::SceneActorView(record).x() = *P<f32>(man + nm::field::Wrestler::partner_slot);
    nm::view::SceneActorView(record).y() = *P<f32>(man + nm::field::Wrestler::target_slot);
    nm::view::SceneActorView(record).z() = *P<f32>(man + nm::field::Wrestler::partner_slot_c);
    nm::view::SceneActorView(record).facing() = nm::view::WrestlerView(man).last_hopped();
}

// func_80119258 (men_left_to_enter_count)
// Returns how many wrestlers are still to enter: with match flag 0x04000000, from
// this slot's team entrant range; otherwise entrants not yet called plus present
// wrestlers that have control flag 0x10 (count of slots comes in the gp register).
s32 gta_men_left_to_enter_count(s32 slot) {
    s32 count = nm_slot_count();
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    if (nm::match_flags() & 0x04000000) {
        const nm::view::WrestlerView w = wrestlers[slot];
        s32 end = (s32)static_cast<u8>(w.byte_f9());
        s32 idx = (s32)w.rumble_index();
        s32 active = ((w.control_flags() & 0x10u) == 0u) ? 1 : 0;
        return (end - idx) - active;
    }
    s32 waiting = 0;
    s32 i = 0;
    do {
        const nm::view::WrestlerView w = wrestlers[i];
        if (static_cast<s16>(w.superstar()) != -1 && (w.control_flags() & 0x10u) != 0u) {
            ++waiting;
        }
        ++i;
    } while (i < count);
    return (nm::rumble_entrant_count() - nm::rumble_next_entrant()) + waiting;
}

// func_8011A918 (note_next_intro_men)
// Copies the next four intro men from an intro entry and resets the animation frame
// of any slot whose entry has its top bit set.
void gta_note_next_intro_men(s32 entry) {
    P<s32> dst(kAddrIntroMen);
    P<void> frame_at(nm::addr::intro_man_0_frame);
    P<void> words(kAddrIntroEntries + (u32)(entry * 0x1C));
    for (s32 man = 0; man < 4; ++man, words += 4, dst += 0x1C, frame_at += 0x1C) {
        s32 w = nm::view::Quad4iView(words).w3();
        *dst = w;
        if ((u32)w & 0x80000000u) {
            *P<s16>(frame_at - 2) = -1;
            *P<s16>(frame_at) = 0;
        }
    }
}

// func_80122BA4 (draw_row_text_by_label_table)
// Draws a row's text using an index looked up from the button-label table. Returns
// the advanced display-list pointer.
s32 gta_draw_row_text_by_label_table(P<s32> dl, s32 row, s32 quads, s32 index, s32 style) {
    u32 gfx = static_cast<u32>(*dl);
    s32 table_idx = (s32)*P<u16>(nm::addr::button_label_row_text_indexes + (u32)((index & 0xFF) * 4));
    native::menu_draw_row_text_from_table_dl(gfx, row, quads, table_idx, style);
    *dl = static_cast<s32>(gfx);
    return static_cast<s32>(gfx);
}

// func_8012EE3C (start_one_on_one_select)
// Starts wrestler selection: clears the picks, asks for 2 of them (4 when match
// type bit 1 is set) and returns the Superstar Select screen number (0x1A).
s32 gta_start_one_on_one_select(void) {
    P<void> rows = nm::frame_overlay_rows();
    native::eng_clear_picks();
    P<void> row9 = rows + 0x4C8;
    s32 picks;
    if (nm::match_type() & 2) {
        nm::view::MenuRowView(row9).kind_data() = 0xC;
        picks = 4;
    } else {
        nm::view::MenuRowView(row9).kind_data() = 0xB;
        picks = 2;
    }
    nm::picks_wanted() = (s16)picks;
    nm::view::MenuRowView(row9).flags() = (u16)(nm::view::MenuRowView(row9).flags() & 0xFFF0u);
    return 0x1A;
}

// func_80133C58 (step_short_slide)
// Runs a short slide for the wrestler in a move step: moves and turns him each call
// until his frame counter reaches 6. Returns 1 when finished.
s32 gta_step_short_slide(P<void> step) {
    P<void> w = nm::view::StepContextView(step).his_record();
    if (nm::view::WrestlerView(w).flight_frames() >= 6) {
        return 1;
    }
    native::qcs_move_wrestler_by((s32)w.a, (s32)(w + 0x288).a);
    w = nm::view::StepContextView(step).his_record();
    s32 facing = native::math_add_angles(nm::view::WrestlerView(w).facing(), nm::view::WrestlerView(w).slide_turn());
    w = nm::view::StepContextView(step).his_record();
    nm::view::WrestlerView(w).facing() = facing;
    nm::view::WrestlerView(w).flight_frames() = (s16)(static_cast<u16>(nm::view::WrestlerView(w).flight_frames()) + 1u);
    return 0;
}

// func_80135DF8 (signed_count_step)
// Returns the largest power of ten not above |difference|, with its sign: the step
// used when a displayed number counts towards a target.
s32 gta_signed_count_step(s32 difference) {
    s32 sign = (difference < 0) ? -1 : 1;
    s32 mag = (difference < 0) ? -difference : difference;
    s32 step = 1;
    if (mag >= 10) {
        do {
            step *= 10;
        } while (mag >= step * 10);
    }
    return sign * step;
}

// func_80138E30 (tick_clock)
// Advances a {minutes, seconds, ticks} clock by one tick; `rate` ticks make a
// second. Returns 1 when a second rolled over.
s32 gta_tick_clock(P<void> clock, s32 rate) {
    s32 sub = nm::view::Vec3iView(clock).z() + 1;
    nm::view::Vec3iView(clock).z() = sub;    if (sub < rate) {
        return 0;
    }
    nm::view::Vec3iView(clock).z() = 0;    s32 sec = nm::view::Vec3iView(clock).y() + 1;
    nm::view::Vec3iView(clock).y() = sec;    if (sec >= 60) {
        nm::view::Vec3iView(clock).y() = 0;        nm::view::Vec3iView(clock).x() = nm::view::Vec3iView(clock).x() + 1;    }
    return 1;
}

} // namespace native
