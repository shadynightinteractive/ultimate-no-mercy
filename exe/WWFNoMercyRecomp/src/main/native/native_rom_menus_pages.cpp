// native_rom_menus_pages.cpp -- Clean native C++ menu pages, roster/name files,
// list/slider rows, card/tournament/bracket helpers, and widget tree ops (Batch 69: 59 functions).
// Main groups: superstar name/roster file loading and freeing, menu buffer and row-object pool
// management, page-leave widget commands, text builders for names and numbers, superstar preview
// actors, options/slider rows, tournament bracket and card helpers, and widget tree operations.

#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include "native_direct_call.h"
#include "../arcade_name_art.h"

extern "C" {
void func_80136784(uint8_t* rdram, recomp_context* ctx); // set_up_match_from_picks
}

namespace {


constexpr u32 kMenuRowStride = 0x88u;

// Signed / unsigned 32-bit reads and writes of emulated memory at address a.
inline s32 rd_s32(u32 a) { return *P<s32>(a); }
inline u32 rd_u32(u32 a) { return *P<u32>(a); }
inline void wr_s32(u32 a, s32 v) { *P<s32>(a) = v; }
inline void wr_u32(u32 a, u32 v) { *P<u32>(a) = v; }

} // namespace

namespace native {

// func_80008274 (wide_character_entry)
// Returns the wide-character table entry for character c, or 0 if c has no entry.
s32 menu_wide_character_entry(s32 c) {
    s32 idx = native::sls_wide_character_index(c);
    return (idx >= 0) ? (s32)(nm::addr::wide_character_table + (u32)idx) : 0;
}

// func_8000A830 (superstar_name)
// Returns a pointer to a superstar's name: from the roster record when the roster is loaded,
// otherwise from the matching in-match entrant record.
s32 menu_superstar_name(s32 id, s32 costume) {
    s32 ptr;
    if (static_cast<s32>(nm::costume_records()) != 0) {
        ptr = native::mn_superstar_roster_record(id, costume);
    } else {
        s32 rec_idx = native::sls_find_superstar_record(id, costume);
        ptr = (s32)(nm::addr::entrant_record_name + (u32)(rec_idx * 0x114));
    }
    arcade_name_art_note_text(ptr, static_cast<uint16_t>(id), costume, false);
    return ptr;
}

// func_8000A888 (superstar_short_name)
// Same lookup as menu_superstar_name, but returns the short name.
s32 menu_superstar_short_name(s32 id, s32 costume) {
    s32 ptr;
    if (static_cast<s32>(nm::costume_records()) != 0) {
        ptr = native::mn_superstar_roster_record(id, costume) + 0x15;
    } else {
        s32 rec_idx = native::sls_find_superstar_record(id, costume);
        ptr = (s32)(nm::addr::entrant_record_short_name + (u32)(rec_idx * 0x114));
    }
    arcade_name_art_note_text(ptr, static_cast<uint16_t>(id), costume, true);
    return ptr;
}

// func_8000B168 (load_roster_files)
// Loads the appearance file (file 1) into a heap block if not already loaded, then the names file.
void menu_load_roster_files(void) {
    if (static_cast<s32>(nm::appearance_file()) == 0) {
        const nm::FileInfo info = native::files_info_native(1u);
        s32 block = static_cast<s32>(native::mem_heap_alloc(info.size).a);
        nm::appearance_file() = static_cast<s32>(block);
        if (block != 0) {
            native::files_read_native(1, block);
        }
    }
    native::menu_load_names_file();
}

// func_8000B1C4 (free_roster_files)
// Frees the appearance file block and the names file.
void menu_free_roster_files(void) {
    s32 app = static_cast<s32>(nm::appearance_file());
    if (app != 0) {
        native::mem_heap_free(app);
        nm::appearance_file() = static_cast<s32>(0);
    }
    native::mn_free_names_file();
}

// func_8000B1FC (load_names_file)
// Loads the names file (file 2) into a heap block if not already loaded.
void menu_load_names_file(void) {
    if (static_cast<s32>(nm::names_file()) == 0) {
        const nm::FileInfo info = native::files_info_native(2u);
        s32 block = static_cast<s32>(native::mem_heap_alloc(info.size).a);
        nm::names_file() = static_cast<s32>(block);
        if (block != 0) {
            native::files_read_native(2, block);
        }
    }
}

// func_8000B314 (free_roster)
// Frees the roster's moveset and costume record blocks and clears their pointers.
void menu_free_roster(void) {
    native::mem_heap_free(P<void>(static_cast<s32>(nm::movesets())));
    s32 block = static_cast<s32>(nm::costume_records());
    nm::movesets() = static_cast<s32>(0);
    native::mem_heap_free(block);
    nm::costume_records() = static_cast<s32>(0);
}

// func_8000B468 (free_edit_buffers)
// Frees the edit record and edit moveset buffers if allocated.
void menu_free_edit_buffers(void) {
    s32 rec = static_cast<s32>(nm::edit_records());
    if (rec != 0) {
        native::mem_heap_free(rec);
        nm::edit_records() = static_cast<s32>(0);
    }
    s32 moves = static_cast<s32>(nm::edit_movesets());
    if (moves != 0) {
        native::mem_heap_free(moves);
        nm::edit_movesets() = static_cast<s32>(0);
    }
}

// func_8000FFE4 (free_bone_mesh_and_list)
// Frees a bone's vertex block (+0xC) and display list (+0x10) and clears both pointers.
void menu_free_bone_mesh_and_list(P<void> bone) {
    s32 verts = rd_s32(bone.a + 0xCu);
    if (verts != 0) {
        native::mem_heap_free(verts);
        wr_s32(bone.a + 0xCu, 0);
    }
    s32 dl = rd_s32(bone.a + 0x10u);
    if (dl != 0) {
        native::mem_heap_free(dl);
        wr_s32(bone.a + 0x10u, 0);
    }
}

// func_80033B1C (unlink_from_list)
// Unlinks an entry from a doubly linked list (next at +0, prev at +4); the entry's own links are left as is.
void menu_unlink_from_list(P<void> entry) {
    u32 next = rd_u32(entry.a + 0u);
    if (next != 0u) {
        wr_u32(next + 4u, rd_u32(entry.a + 4u));
    }
    u32 prev = rd_u32(entry.a + 4u);
    if (prev != 0u) {
        wr_u32(prev + 0u, rd_u32(entry.a + 0u));
    }
}

// func_800340E0 (move_all_to_free_list)
// Moves every entry on the owner's list at +0x14 onto its free list at +4.
void menu_move_all_to_free_list(P<void> owner) {
    s32 entry = rd_s32(owner.a + 0x14u);
    while (entry != 0) {
        native::menu_unlink_from_list(entry);
        native::core_al_link(entry, P<P<void>>((s32)(owner.a + 4u)));
        entry = rd_s32(owner.a + 0x14u);
    }
}

// func_800D9CC0 (load_item_list_file)
// Loads an item list file into the shared buffer unless it is already loaded; files larger
// than 0x400 bytes are skipped.
void menu_load_item_list_file(s32 file) {
    if ((s32)(s16)file != (s32)nm::item_list_loaded_file()) {
        s32 file16 = file & 0xFFFF;
        const nm::FileInfo info = native::files_info_native((u32)file16);
        if (info.size < 0x401) {
            native::files_read_native(file16, (s32)nm::addr::unlock_list_file_buffer);
            nm::item_list_loaded_file() = (s16)file;
        }
    }
}

// func_800DB9D0 (draw_upper_name_box)
// Draws the upper name box text into the display list when the box is active, and marks it drawn.
void menu_draw_upper_name_box_dl(u32& dl) {
    if (nm::upper_name_box_state() >= 0) {
        nm::upper_name_box_drawn() = 1;
        native::gea_draw_name_box_text_dl(dl, P<void>(nm::addr::upper_name_box_record));
    }
}

void menu_draw_upper_name_box(P<s32> display_list) {
    if (nm::upper_name_box_state() >= 0) {
        u32 dl = static_cast<u32>(*display_list);
        menu_draw_upper_name_box_dl(dl);
        *display_list = static_cast<s32>(dl);
    }
}

// func_800E0680 (menu_text_picture_data)
// Loads a menu text picture and returns it; *data receives the start of its data (+0x10) and
// *second_part the start of the section that follows the first. Returns 0 if it cannot be loaded.
nm::PictureData menu_text_picture_data_native(s32 text) {
    const s32 pic = native::tfs_menu_text_picture(text, 0);
    if (pic != 0) {
        const s32 p16 = pic + 0x10;
        return { pic, p16 + (s32)((u32)*P<u16>((u32)pic + 0xAu) * 2u), p16 };
    }
    return {};
}

s32 menu_text_picture_data(s32 text, P<s32> second_part, P<s32> data) {
    const nm::PictureData d = menu_text_picture_data_native(text);
    if (d.picture != 0) {
        *data = d.palette;
        *second_part = d.pixels;
        return d.picture;
    }
    return 0;
}

// func_800E09D8 (set_menu_picture_record_texture)
// Emits display-list commands to select a picture's colour-indexed texture (4- or 8-bit) with its
// palette; returns the picture record.
P<void> menu_set_picture_record_texture(P<s32> display_list, s32 picture) {
    u32 gfx = static_cast<u32>(*display_list);
    const nm::PictureData d = native::misc_picture_palette_and_pixels_native(picture);
    const u32 rec = static_cast<u32>(d.picture);
    native::gea_set_ci_texture_as_16bit_dl(gfx, (s32)(nm::view::PictureFileView(rec).bits() == 8u), (s32)nm::view::PictureFileView(rec).width(), d.pixels, d.palette);
    *display_list = static_cast<s32>(gfx);
    return P<void>(rec);
}

// func_800E7188 (load_move_name_files)
// Loads the five move-name banks and the move-slot names file (texts 0x6A-0x6F).
// Returns -1 when all loaded, 0 as soon as one fails.
s32 menu_load_move_name_files(void) {
    s32 p0 = native::tfs_menu_text_picture(0x6A, 0);
    wr_s32(nm::addr::move_name_banks, p0);
    if (p0 == 0) return 0;
    s32 p1 = native::tfs_menu_text_picture(0x6B, 0);
    wr_s32(nm::addr::move_name_bank_1, p1);
    if (p1 == 0) return 0;
    s32 p2 = native::tfs_menu_text_picture(0x6C, 0);
    wr_s32(nm::addr::move_name_bank_2, p2);
    if (p2 == 0) return 0;
    s32 p3 = native::tfs_menu_text_picture(0x6D, 0);
    wr_s32(nm::addr::move_name_bank_3, p3);
    if (p3 == 0) return 0;
    s32 p4 = native::tfs_menu_text_picture(0x6E, 0);
    wr_s32(nm::addr::move_name_bank_4, p4);
    if (p4 == 0) return 0;
    s32 p5 = native::tfs_menu_text_picture(0x6F, 0);
    wr_s32(nm::addr::move_slot_names_file, p5);
    return -(s32)(p5 != 0);
}

// func_80107968 (scale_by_row_animation)
// Scales a slider value to bar units according to the row's animation kind (x1, x64 or x128).
s32 menu_scale_by_row_animation(P<void> row, s32 value) {
    u32 def = nm::view::MenuRowView(row).def_u();
    s32 kind = (s32)(nm::view::MenuRowDefView(def).anim_flags() & 0xFu);
    if (kind == 2 || kind == 6) return value;
    if (kind == 1 || kind == 5) return value << 7;
    return value << 6;
}

// func_80108548 (play_menu_sound_panned)
// Plays a menu sound and sets its pan; pan values above 0x100 fall back to centre (0x80).
s32 menu_play_sound_panned(s32 sound, u32 pan) {
    s32 handle = native::aud_play_menu_sound((s32)(s16)sound);
    s32 below = (pan < 0x101u) ? 1 : 0;
    if (below == 0) {
        pan = 0x80u;
    }
    return native::gta_set_sound_pan_scale(handle, (s32)pan);
}

// func_80108630 (count_free_row_objects)
// Counts unused entries in the 96-entry row object pool.
s32 menu_count_free_row_objects(void) {
    u32 rec = rd_u32(nm::addr::row_object_pool);
    s32 count = 0;
    for (s32 i = 0; i < 0x60; ++i, rec += 0x128u) {
        if (rd_s32(rec + 0x120u) == 0) {
            ++count;
        }
    }
    return count;
}

// func_80108664 (find_free_row_object)
// Returns the first unused row object in the pool, or null if all 96 are in use.
P<void> menu_find_free_row_object(void) {
    u32 rec = rd_u32(nm::addr::row_object_pool);
    for (s32 i = 0; i < 0x60; ++i, rec += 0x128u) {
        if (rd_s32(rec + 0x120u) == 0) {
            return P<void>(rec);
        }
    }
    return P<void>(0u);
}

// func_8010895C (release_page_row_objects)
// Clears a page's draw state and releases the row object held by each of its rows back to the pool.
void menu_release_page_row_objects(P<void> record) {
    u32 page_entry = static_cast<u32>(nm::view::MenuScreenView(record).page_entry());
    nm::view::MenuScreenView(record).draw_state_134() = 0;
    nm::view::MenuScreenView(record).draw_state() = 0;
    s32 count = (s32)nm::view::PartEntryByteView(page_entry).b4_u();
    if (count > 0) {
        u32 row = static_cast<u32>(nm::view::MenuScreenView(record).rows());
        s32 i = 0;
        do {
            u32 obj = static_cast<u32>(nm::view::MenuRowView(row).draw_object());
            wr_s32(obj + 0x120u, 0);
            nm::view::MenuRowView(row).draw_object() = 0;
            ++i;
            row += kMenuRowStride;
        } while (i < (s32)nm::view::PartEntryByteView(static_cast<u32>(nm::view::MenuScreenView(record).page_entry())).b4_u());
    }
}

// func_80108B10 (start_menus)
// Starts the front end: sets the menu camera paths, resets mode and scale, allocates the menu
// display-list, vertex, row and row-object buffers, and initializes the menu records.
void menu_start_menus(void) {
    native::cam_set_menu_paths(P<P<s32>>(nm::addr::menu_start_camera_moves));
    nm::front_end_mode() = 0;
    wr_s32(nm::addr::menu_buffer_bank, 0);
    nm::menu_row_scale() = 1.0f;
    wr_s32(nm::addr::menu_display_lists, static_cast<s32>(native::mem_heap_alloc(0x12000).a));
    wr_s32(nm::addr::menu_vertices, static_cast<s32>(native::mem_heap_alloc(0xA000).a));
    const u32 rows_addr = native::mem_heap_alloc(0x11000).a;
    wr_s32(nm::addr::menu_rows, static_cast<s32>(rows_addr));
    nm::state::on_menu_rows_alloc(rows_addr);
    wr_s32(nm::addr::row_object_pool, static_cast<s32>(native::mem_heap_alloc(0x6F00).a));
    native::qcs_init_menu_records();
    native::otf_reset_menu_state();
    native::mn_clear_screen_39_slots();
}

// func_80108BB0 (free_menu_buffers)
// Frees the four menu buffers allocated by menu_start_menus.
void menu_free_buffers(void) {
    native::mem_heap_free(P<void>(rd_s32(nm::addr::menu_vertices)));
    native::mem_heap_free(P<void>(rd_s32(nm::addr::menu_display_lists)));
    native::mem_heap_free(P<void>(rd_s32(nm::addr::menu_rows)));
    nm::state::on_menu_rows_free();
    native::mem_heap_free(P<void>(rd_s32(nm::addr::row_object_pool)));
}

// func_80108BF8 (row_draw_flags)
// Adds highlight bits to a row's draw flags: 2 when it is the cursor row (or a bracket row for
// one of the two current entrants), 8 when its linked item is the cursor row.
s32 menu_row_draw_flags(s32 cursor, P<void> row, P<void> record, s32 flags) {
    s32 label = (s32)nm::view::MenuRowView(row).label();
    s32 screen_cursor = (s32)nm::view::MenuScreenView(record).cursor();
    s32 low6 = label & 0x3F;
    if (cursor == screen_cursor) {
        flags |= 2;
    }
    u32 def = nm::view::MenuRowView(row).def_u();
    if ((s32)nm::view::MenuRowDefView(def).linked_item() == screen_cursor) {
        flags |= 8;
    }
    if (((label & 0xFF00) == 0x1300) &&
        (low6 == (s32)nm::bracket_entrant_a() || low6 == (s32)nm::bracket_entrant_b())) {
        flags |= 2;
    }
    return flags;
}

// func_80109928 (scroll_bracket_to_column)
// Steps the bracket scroll toward a column's position and re-places the rows while it moves.
// Returns -1 while still scrolling, 0 when settled.
s32 menu_scroll_bracket_to_column(s32 column) {
    s32 col_pos = (s32)*P<s16>(nm::addr::bracket_column_scroll_places + (u32)(column * 2));
    s32 old_speed = (s32)nm::select_slide_speed();
    native::awa_step_scroll_into_range(col_pos, col_pos, (s32)(nm::addr::select_slide_speed - 4u), (s32)nm::addr::select_slide_speed);
    if (old_speed != 0 || nm::select_slide_speed() != 0) {
        native::chs_place_bracket_rows_at_scroll();
    }
    return -(s32)(nm::select_slide_speed() != 0);
}

// func_8010AC6C (edit_main_page_leave)
// Page-leave handler: slides out the edit main page's widget 2.
s32 menu_edit_main_page_leave(void) {
    return nm_arg<s32>(native::gwm_menu_widget_command(1, 2, 0xF, 5, 0, 3));
}

// func_8010C400 (appearance_page_leave)
// Page-leave handler: slides out the page frame and dismisses widget 0x11.
s32 menu_appearance_page_leave(void) {
    native::gwm_menu_widget_command(1, 0, 0xF, 5, 0, 3);
    return nm_arg<s32>(native::gwm_menu_widget_command(1, 0x11, 0, 0x80, 0, 0));
}

// func_8010C8D4 (clear_screen_39_slot)
// Resets screen 39 slot i: blanks its row label and values and zeroes the slot record.
void menu_clear_screen_39_slot(P<void> slot, s32 i) {
    u32 row = static_cast<u32>(nm::screen_39_rows()) + (u32)(i * (s32)kMenuRowStride);
    nm::view::MenuRowView(row).label() = (s16)0xFFFF;
    nm::view::MenuRowView(row).x() = 0.0f;
    nm::view::MenuRowView(row).y() = 0.0f;
    *P<s8>(slot.a) = 0;
    nm::view::Screen39SlotView(slot.a).b1() = 0;
    nm::view::Screen39SlotView(slot.a).w6() = 0;
    for (s32 k = 3; k >= 0; --k) {
        *P<s8>(slot.a + (u32)k + 2u) = 0;
    }
}

// func_8010D76C (move_categories_page_leave)
// Page-leave handler: slides out the page list widget and marks the editor's next-page word as -1.
void menu_move_categories_page_leave(P<void> editor) {
    s32 w = rd_s32(nm::addr::page_list_widget);
    native::gwm_menu_widget_command(1, w, 0xF, 5, 0, 3);
    u32 next_words = rd_u32(editor.a + 0x4C0u);
    wr_s32(next_words, -1);
}

// func_80111910 (copy_short_name)
// Copies a superstar's short name (with terminator) into out; returns out.
s32 menu_copy_short_name(s32 id, s32 costume, s32 out) {
    s32 name = native::menu_superstar_short_name(id, costume);
    s32 name2 = native::menu_superstar_short_name(id, costume);
    s32 len = native::str_length(name2);
    native::mem_copy_memory(name, out, len + 1);
    return out;
}

// func_80111978 (ally_enemy_page_leave)
// Page-leave handler: slides out the page frame widget.
s32 menu_ally_enemy_page_leave(void) {
    return nm_arg<s32>(native::gwm_menu_widget_command(1, 0, 0xF, 5, 0, 3));
}

// func_80112920 (write_name_and_partner_text)
// Writes the superstar name into dest and, if a partner name is given, appends the tag-team
// joining text, the partner name and the suffix. Returns a pointer to the terminator.
P<s8> menu_write_name_and_partner_text(s32 dest, s32 superstar_name_text, P<u8> partner) {
    s32 end = static_cast<s32>(native::str_copy(P<u8>((u32)dest), P<u8>((u32)superstar_name_text)).a);
    if (partner.a != 0u && *partner != 0u) {
        end = static_cast<s32>(native::str_copy(P<u8>((u32)end), P<u8>(nm::addr::tag_team_name_and_text)).a);
        end = static_cast<s32>(native::str_copy(P<u8>((u32)end), P<u8>((s32)partner.a)).a);
        end = static_cast<s32>(native::str_copy(P<u8>((u32)end), P<u8>(nm::addr::tag_team_name_suffix_text)).a);
    }
    *P<s8>((u32)end) = 0;
    return P<s8>((u32)end);
}

// func_8011298C (name_and_partner_text)
// Returns a cached text record for "name (and partner)", filling it on first use; an empty
// name or a failed allocation yields the shared empty text.
s32 menu_name_and_partner_text(P<u8> first_name, s32 partner) {
    if (*first_name == 0u) {
        return (s32)nm::addr::menu_empty_text;
    }
    s32 rec = native::gta_make_text_texture((s32)first_name.a, partner);
    if (rec == 0) {
        return (s32)nm::addr::menu_empty_text;
    }
    if (*P<u8>((u32)rec) == 0xFFu) {
        native::menu_write_name_and_partner_text(rec, (s32)first_name.a, partner);
    }
    return rec;
}

// func_80112B60 (write_number_and_bracket_text)
// Formats the low 6 bits of packed as a number and, when bits 10-14 are set, appends a second
// number (bits 12-17) in brackets. Returns a pointer to the terminator.
P<s8> menu_write_number_and_bracket_text(s32 dest, u32 packed) {
    s32 end = static_cast<s32>(native::glc_format_number(P<u8>((u32)dest), (s32)(packed & 0x3Fu), 0).a);
    if ((packed >> 10) & 0x1Fu) {
        *P<s8>((u32)end) = '(';
        s32 end2 = static_cast<s32>(native::glc_format_number(P<u8>(end + 1), (s32)((packed >> 12) & 0x3Fu), 0).a);
        *P<s8>((u32)end2) = ')';
        end = end2 + 1;
    }
    *P<s8>((u32)end) = 0;
    return P<s8>((u32)end);
}

// func_80112BD0 (number_and_bracket_text)
// Returns a cached text record for the packed number pair, filling it on first use.
s32 menu_number_and_bracket_text(s32 packed) {
    s32 rec = native::gta_make_text_texture(packed, 7);
    if (rec == 0) {
        return (s32)nm::addr::number_text_zero_record;
    }
    if (*P<u8>((u32)rec) == 0xFFu) {
        native::menu_write_number_and_bracket_text(rec, packed);
    }
    return rec;
}

// func_80113B2C (start_name_entry)
// Formats the name-entry page prompt and stores the field id, maximum length, count and the
// page to open afterwards.
void menu_start_name_entry(s32 format, s32 field_id, s32 max_length, s32 count, s32 next) {
    native::eng_format_string((s32)nm::addr::name_entry_page_text, format, max_length, count);
    wr_s32(nm::addr::name_entry_field, field_id);
    wr_s32(nm::addr::name_entry_max_length, max_length);
    wr_s32(nm::addr::name_entry_count, count);
    wr_s32(nm::addr::name_entry_next_page, next);
}

// func_80113BA4 (trimmed_name_length)
// Length of a 31-character name field with trailing spaces and NULs trimmed.
s32 menu_trimmed_name_length(s32 text) {
    s32 len = 0x1E;
    while (len >= 0) {
        u8 ch = *P<u8>((u32)text + (u32)len);
        if (ch != 0u && ch != 0x20u) {
            break;
        }
        --len;
    }
    return len + 1;
}

// func_80119624 (stables_name_page_leave)
// Page-leave handler: slides out the page frame widget.
s32 menu_stables_name_page_leave(void) {
    return nm_arg<s32>(native::gwm_menu_widget_command(1, 0, 0xF, 5, 0, 3));
}

// func_8011D36C (hide_page_for_preview)
// Hides the page's widgets so the superstar preview is unobstructed, hides the preview actor
// and advances the caller's step to 8.
void menu_hide_page_for_preview(P<void> editor, P<s8> step) {
    native::gwm_menu_widget_command(0, 0, 0x12, 5, 0, 0);
    native::gwm_menu_widget_command(0, 8, 0, 0x80, 0, 1);
    native::gwm_menu_widget_command(0, 0x37, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0x38, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0xA, 0, 0x80, 0x64, 0);
    native::gwm_menu_widget_command(0, 4, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 5, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 6, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 7, 0, 0x80, 0, 0);
    native::gwm_menu_widget_command(0, 0, 0xF, 5, 0, 4);
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    *step = 8;
}

// func_8011F3BC (select_rebuild_frame)
// Superstar Select step 4: once the old widgets are gone, rebuilds the page frame and backdrop
// widgets and moves on to step 5.
void menu_select_rebuild_frame(P<void> editor) {
    nm::view::EditorStateView(editor).actor_draw_flags() = 0x80;
    s32 done = native::awa_wait_menu_widgets_gone() & 0xFF;
    if (done != 0) {
        native::htm_build_page_frame_widgets(0);
        native::qcs_select_backdrop_widgets(0);
        wr_s32(nm::addr::superstar_select_step, 5);
    }
}

// func_80121080 (draw_row_kind_31)
// Draws a kind-31 row as a superstar card for the row's label index.
void menu_draw_row_kind_31(P<s32> display_list, P<void> row) {
    u32 dl = static_cast<u32>(*display_list);
    native::otf_draw_select_superstar_card_ovl_c_dl(dl, row, (s32)nm::view::MenuRowView(row).label_index(), 0, 0);
    *display_list = static_cast<s32>(dl);
}

// func_80122B40 (draw_row_text_from_table)
// Draws a row's text label using the text id and label style looked up by index.
void menu_draw_row_text_from_table_dl(u32& dl, s32 row, s32 quads, s32 index, s32 style) {
    u32 off = (u32)((index & 0xFF) * 4);
    s32 text_id = (s32)*P<u16>(nm::addr::menu_row_text_label_ids + off);
    s32 label_style = (s32)*P<u16>(nm::addr::menu_row_text_label_styles + off);
    native::qcs_draw_row_text_label_dl(dl, row, quads, text_id, label_style, style);
}

void menu_draw_row_text_from_table(P<s32> dl, s32 row, s32 quads, s32 index, s32 style) {
    u32 gfx = static_cast<u32>(*dl);
    menu_draw_row_text_from_table_dl(gfx, row, quads, index, style);
    *dl = static_cast<s32>(gfx);
}

// func_801240D4 (load_editor_record_and_moves)
// Loads a superstar's roster record and packed moveset into the editor state.
void menu_load_editor_record_and_moves(s32 editor, s32 id, s32 costume) {
    s32 rec = native::mn_superstar_roster_record(id, costume);
    native::mem_copy_memory(editor + 0x268, rec, 0x4E);
    native::maf_move_slots_from_record(editor);
    native::gcf_move_slot_fields_to_abilities(editor);
    s32 moveset = native::wh_superstar_moveset(id);
    native::wh_pack_moveset(editor + 0x580, moveset, editor + 0xC58, moveset + 0xB8);
}

// func_80127428 (choice_list_slot_of_value)
// Returns which choice-list slot (4-7) currently holds value, or -1 if none.
s32 menu_choice_list_slot_of_value(s32 value) {
    if ((s32)nm::choice_list_kept_choice() == value) return 4;
    if ((s32)nm::choice_list_value_1() == value) return 5;
    if ((s32)nm::choice_list_value_2() == value) return 6;
    return ((s32)nm::choice_list_value_3() == value) ? 7 : -1;
}

// func_8012AD00 (place_preview_actor)
// Places a preview actor at a position and facing, hidden, with a new animation queued from
// frame 0, and records its preview state.
void menu_place_preview_actor(P<void> editor, s32 actor, s32 state, f32 x, f32 y, f32 z, s32 angle, u16 animation) {
    nm::view::EditorStateView(editor).actor_draw_flags_at(actor) = 0x80;
    u32 base = nm::view::EditorStateView(editor).actors() + (u32)(actor * 0x318);
    nm::view::SceneActorView(base).draw_flags() = 0x80;
    nm::view::SceneActorView(base).x() = x;
    nm::view::SceneActorView(base).y() = y;
    nm::view::SceneActorView(base).z() = z;
    nm::view::SceneActorView(base).facing() = (s32)(s16)angle;
    nm::view::SceneActorView(base).wanted_animation() = animation;
    nm::view::SceneActorView(base).frame() = 0;
    nm::view::SceneActorView(base).anim_change() = 0;
    *P<s16>(nm::addr::preview_anim_states + (u32)(actor * 2)) = (s16)state;
    *P<s16>(nm::addr::preview_animation_kinds + (u32)(actor * 2)) = 0;
}

// func_8012CE80 (note_preview_animation_kind)
// Looks up the kind of a preview actor's wanted animation and stores it for that actor.
void menu_note_preview_animation_kind(P<void> editor, s32 actor) {
    u32 base = nm::view::EditorStateView(editor).actors() + (u32)(actor * 0x318);
    s32 anim = (s32)nm::view::SceneActorView(base).wanted_animation();
    nm::AnimDetails details{};
    native::movex_anim_details_native(details, anim);
    *P<s16>(nm::addr::preview_animation_kinds + (u32)(actor * 2)) = (s16)details.w0;
}

// func_8012CF58 (animation_in_preview_ranges)
// Returns 1 if anim falls in one of the three id ranges (1-0x55, 0x9B-0x9E, 0xEC-0xFA), else 0.
s32 menu_animation_in_preview_ranges(s32 anim) {
    if ((u32)((anim - 1) & 0xFFFF) >= 0x55u &&
        (u32)((anim - 0x9B) & 0xFFFF) >= 4u &&
        (u32)((anim - 0xEC) & 0xFFFF) >= 0xFu) {
        return 0;
    }
    return 1;
}

// func_8012D2A0 (start_row_slide)
// Starts a row slide of the given kind (offset and speed from the slide table) and updates the
// row flags: set bits are added, clear bits removed.
void menu_start_row_slide(P<void> row, s32 kind, s32 set, s32 clear) {
    u32 off = (u32)(kind * 2);
    u16 flags = nm::view::MenuRowView(row).flags();
    nm::view::MenuRowView(row).slide_offset() = (s16)(s8)*P<u8>(nm::addr::row_slide_table + off);
    u8 speed = nm::view::CharPairView(nm::addr::row_slide_table + off).c1();
    nm::view::MenuRowView(row).flags() = (u16)((((s32)flags) | set) & ~clear);
    nm::view::MenuRowView(row).slide_speed() = speed;
}

// func_8012E550 (preview_stand_file)
// Returns the preview standing-animation file for index n (out-of-range indices use entry 0).
s32 menu_preview_stand_file(s32 n) {
    u32 idx = (u32)(n & 0xFF);
    u32 clamped = (idx < 5u) ? idx : 0u;
    return (s32)*P<s16>(nm::addr::preview_stand_files + clamped * 2u);
}

// func_8012E5AC (preview_table_8014D408)
// Returns the preview movement-animation file for index n (out-of-range indices use entry 0).
s32 menu_preview_movement_file(s32 n) {
    u32 idx = (u32)(n & 0xFF);
    u32 clamped = (idx < 5u) ? idx : 0u;
    return (s32)*P<s16>(nm::addr::preview_movement_files + clamped * 2u);
}

// func_8012EC18 (commit_options_page)
// Copies the seven working option bytes into the live options and stores them in the save.
void menu_commit_options_page(void) {
    for (u32 i = 0; i < 7u; ++i) {
        *P<u8>(nm::addr::option_9468 + i) = *P<u8>(nm::addr::options_working_copy + i);
    }
    native::ama_store_options_in_save();
}

// func_8013035C (clear_tournament_matches)
// Records the bracket half sizes and resets all ten bracket matches (no result, no entrants).
void menu_clear_tournament_matches(void) {
    wr_s32(nm::addr::bracket_half_a, (s32)nm::entrant_count());
    wr_s32(nm::addr::bracket_half_b, (s32)nm::mode_number());
    u32 at = nm::addr::bracket_match_entrant_b;
    for (s32 i = 0; i < 0xA; ++i, at += 8u) {
        *P<s8>(at - 5u) = 0;
        *P<s8>(at - 1u) = -1;
        *P<s8>(at) = -1;
    }
}

// func_80130814 (set_bracket_button_labels)
// Chooses the bracket screen's button labels: set 0x87 (and cursor 0x14) in menu context 0xF or
// when either current entrant has a controller, otherwise set 0x86.
void menu_set_bracket_button_labels(void) {
    s32 context = native::ovl_menu_context();
    if (context == 0xF) {
        native::tfs_set_button_row_labels(0x87);
        nm::bracket_cursor() = 0x14;
        return;
    }
    s32 c1 = native::ctrl_entry_controller((s32)nm::bracket_entrant_a());
    s32 c2 = native::ctrl_entry_controller((s32)nm::bracket_entrant_b());
    if (c1 + c2 != 0) {
        native::tfs_set_button_row_labels(0x87);
        nm::bracket_cursor() = 0x14;
        return;
    }
    native::tfs_set_button_row_labels(0x86);
}

// func_80130ACC (start_tournament_or_match)
// With fewer than three entrants, sets up a single match between entrants 0 and 1 and returns
// the VS page (0x19); otherwise starts the tournament and returns the bracket page (0xA).
s32 menu_start_tournament_or_match(void) {
    if (nm::entrant_count() < 3) {
        nm::bracket_entrant_a() = 0;
        nm::bracket_entrant_b() = 1;
        native::gce_set_up_match_slots(0);
        native::hooks_match_finalize(1);
        native::gea_init_vs_card(1);
        return 0x19;
    }
    native::tfs_start_tournament();
    native::caa_next_tournament_match();
    return 0xA;
}

// func_80132E10 (load_screen_17_19_options)
// Copies the saved option values into the rows of options screens 17 and 19.
void menu_load_screen_17_19_options(void) {
    u32 rows17 = static_cast<u32>(nm::screen_17_rows());
    nm::view::MenuRowView(rows17).stored_choice() = nm::option_9468();
    nm::view::MenuRowView(rows17)[1].stored_choice() = nm::option_9469();
    nm::view::MenuRowView(rows17)[3].stored_choice() = nm::option_946a();
    u32 rows19 = static_cast<u32>(nm::screen_19_rows());
    nm::view::MenuRowView(rows19).stored_choice() = nm::sound_mode_option();
    nm::view::MenuRowView(rows19)[1].stored_choice() = nm::sound_screen_middle_option();
    nm::view::MenuRowView(rows19)[2].stored_choice() = nm::music_volume_option();
}

// func_80132E6C (init_option_slider_row)
// Resets a slider row to its stored choice and positions the bar to match.
void menu_init_option_slider_row(P<void> row) {
    u8 stored = nm::view::MenuRowView(row).stored_choice();
    nm::view::MenuRowView(row).choice() = stored;
    s32 choice = (s32)nm::view::MenuRowView(row).choice();
    nm::view::MenuRowView(row).value() = stored;
    s32 bar = native::menu_scale_by_row_animation((s32)row.a, choice);
    u16 flags = nm::view::MenuRowView(row).flags();
    nm::view::MenuRowView(row).bar_position() = (s16)bar;
    nm::view::MenuRowView(row).kind_data() = 0;
    nm::view::MenuRowView(row).flags() = (u16)(flags & 0xFFF0u);
}

// func_80133120 (reset_screen_19_rows)
// Clears the state bits of screen 19's rows (setting bit 0 on row 3) and returns page 0x13.
s32 menu_reset_screen_19_rows(void) {
    u32 rows = static_cast<u32>(nm::screen_19_rows());
    nm::screen_19_moving() = 0;
    u16 f0 = nm::view::MenuRowView(rows).flags();
    u16 f1 = nm::view::MenuRowView(rows)[1].flags();
    u16 f2 = nm::view::MenuRowView(rows)[2].flags();
    u16 f3 = nm::view::MenuRowView(rows)[3].flags();
    nm::view::MenuRowView(rows).flags() = (u16)(f0 & 0xFFF0u);
    nm::view::MenuRowView(rows)[1].flags() = (u16)(f1 & 0xFFF0u);
    nm::view::MenuRowView(rows)[2].flags() = (u16)(f2 & 0xFFF0u);
    nm::view::MenuRowView(rows)[3].flags() = (u16)(f3 | 1u);
    nm::screen_19_state() = 0;
    return 0x13;
}

// func_80133434 (set_option_row_label)
// Assigns an option label to a row, loading its flags and help text from the option row table;
// returns the table's third word for that option.
u32 menu_set_option_row_label(P<void> row, s32 label) {
    nm::view::MenuRowView(row).label() = (s16)label;
    u32 rec = nm::addr::option_row_table + (u32)((label & 0xFF) * 0xA);
    nm::view::MenuRowView(row).flags() = (s16)((nm::view::U16Triple2View(rec).w2() - 1u) << 8);
    u16 help = nm::view::U16Triple2View(rec).w6();
    nm::view::MenuRowView(row).kind_data() = 0;
    nm::view::MenuRowView(row).help_text() = help;
    return (u32)nm::view::U16Triple2View(rec).w4();
}

// func_80137064 (select_state_allows_id)
// In select state 1, returns 0 for the edit-buffer id and -1 for any other; always -1 in other states.
s32 menu_select_state_allows_id(s32 id) {
    if (rd_s32(nm::addr::select_state) == 1) {
        return (native::mn_is_not_edit_buffer_id(id) < 0) ? 0 : -1;
    }
    return -1;
}

// func_801372D8 (first_picks_costume_of)
// Returns the costume of the pick (searched from slot 3 down) that chose superstar id; 0 if none.
u32 menu_first_picks_costume_of(s32 id) {
    for (s32 pick = 3; pick >= 0; --pick) {
        u32 off = (u32)(pick * 0xC);
        if ((s32)*P<s16>(nm::addr::select_picks + off) == id) {
            return (u32)*P<u8>(nm::addr::select_pick_costume + off);
        }
    }
    return 0u;
}

// func_801390AC (count_card_matches)
// Counts the card's matches in use (up to 15), less one in card mode 2 or when the card is full.
s32 menu_count_card_matches(void) {
    s32 i = 0;
    for (u32 off = 0u; i < 0xF; ++i, off += 0x22u) {
        if (nm::view::PresetRecordView(nm::addr::card_entries + off).superstar(0u) == 0) {
            break;
        }
    }
    return i - (s32)((nm::card_mode() == 2u) || (i == 0xF));
}

// func_801390FC (first_unplayed_card_match)
// Returns the index of the first card match with no result, capped at limit.
s32 menu_first_unplayed_card_match(s32 limit) {
    if (limit >= 0) {
        s32 i = 0;
        u32 off = 0u;
        while (nm::view::PresetRecordView(nm::addr::card_entries + off).kind() != 0u) {
            ++i;
            off += 0x22u;
            if (limit < i) {
                return limit;
            }
        }
        return i;
    }
    return limit;
}

// func_8013913C (set_current_card_match)
// Sets the current card match (clamped to the match count), mirrors it to the card preset only
// while the card screen is in moving state 2, and resets row 6's label.
void menu_set_current_card_match(s32 n) {
    u32 rows = static_cast<u32>(nm::card_screen_rows());
    u8 count = nm::card_match_count();
    u8 cur = (n >= (s32)count) ? count : (u8)n;
    nm::ref<u8>(nm::addr::card_current_match) = cur;
    if (nm::view::MenuScreenView(nm::addr::card_screen).moving() == 2u) {
        nm::ref<u8>(nm::addr::card_preset) = cur;
    } else {
        nm::ref<u8>(nm::addr::card_preset) = 0u;
    }
    nm::view::MenuRowView(rows)[6].label_s() = 0x6900;
}

// func_80139DCC (new_card)
// Clears the current card, selects match 0, opens the card edit action and queues the confirm sound.
void menu_new_card(void) {
    native::chs_clear_card((s32)nm::card());
    native::chs_select_card_match(0);
    native::gce_card_page_edit_action(0x643);
    nm::card_mode() = 0u;
    nm::page_to_open() = 0;
    wr_s32(nm::addr::menu_sound, 0x413);
}

// func_8013E86C (wrap_calendar_cursor)
// On the calendar keyboard, pulls the cursor back onto a valid day when it has moved past the
// month's last day: to the last day's column when moving backwards, else to column 0.
void menu_wrap_calendar_cursor(s32 step) {
    if (nm::calendar_mode() == 1u && rd_s32(nm::addr::keyboard_mode) == 2) {
        s32 row_b = rd_s32(nm::addr::page_word_b);
        if (row_b < 6) {
            s32 days = (s32)*P<s16>(static_cast<u32>(nm::keyboard_page_rows()) + 0x4B4u);
            if (days < rd_s32(nm::addr::page_word_a) + row_b * 7 + 1) {
                wr_s32(nm::addr::page_word_a, (step < 0) ? ((days - 1) % 7) : 0);
            }
        }
    }
}

// func_8013E924 (keyboard_cursor_from_value)
// Derives the keyboard cursor column/row from the measurement being edited (tenths on the
// bottom row, otherwise whole units laid out six per row).
void menu_keyboard_cursor_from_value(void) {
    if (rd_s32(nm::addr::keyboard_mode) != 0) {
        s32 tenths = rd_s32(nm::addr::measure_tenths_cursor);
        wr_s32(nm::addr::page_word_b, 5);
        wr_s32(nm::addr::page_word_a, tenths / 10);
        return;
    }
    s32 whole = rd_s32(nm::addr::measure_whole_cursor);
    wr_s32(nm::addr::page_word_a, whole % 6);
    wr_s32(nm::addr::page_word_b, whole / 6);
}

// func_80140590 (cursor_pick_not_edit_buffer)
// Tests whether the superstar under the select cursor's pick is not the edit-buffer id.
s32 menu_cursor_pick_not_edit_buffer(void) {
    s32 pick = (s32)nm::select_cursor_pick();
    s32 off = pick * 0xC;
    s32 superstar = (s32)*P<s16>(nm::addr::select_picks + (u32)off);
    return nm_arg<s32>(native::mn_select_id_not_edit_buffer(superstar));
}

// func_801409E0 (set_model_costume_looks)
// Copies a costume's unpacked looks into a model actor. Costume bit 4 rebuilds the record from
// the roster files; otherwise the loaded roster record is used.
void menu_set_model_costume_looks(s32 model, s32 id, s32 costume) {
    u8 looks[0x40]{};
    u8 rec_copy[0x4E]{};
    if (costume & 4) {
        native::menu_load_roster_files();
        native::roster_build_record_host(id, costume & 3, rec_copy);
        native::menu_free_roster_files();
    } else {
        (void)native::mn_superstar_roster_record(id, costume);
    }
    native::parts_unpack_host(rd_s32(nm::addr::edit_costume_record) + 0x31, looks);
    const u32 dst = static_cast<u32>(native::util_actor_looks(model));
    for (u32 i = 0; i < 0x3Fu; ++i) {
        *P<u8>(dst + i) = looks[i];
    }
    nm::state::on_rdram_write_range(dst, 0x3Fu);
}

// func_80140FB4 (widget_tree_command)
// Applies a command to a widget subtree: recurses into both links first, then the widget itself;
// returns the widget's own result (0 for a null widget).
s32 menu_widget_tree_command(s32 widget, s32 command, s32 a, s32 b) {
    s32 result = 0;
    if (widget != 0) {
        native::menu_widget_tree_command(static_cast<s32>(P<void>(nm::view::WidgetView(widget).first_child()).a), command, a, b);
        native::menu_widget_tree_command(static_cast<s32>(P<void>(nm::view::WidgetView(widget).next()).a), command, a, b);
        result = native::glb_do_widget_command(widget, command, a, b);
    }
    return result;
}

// func_80141284 (set_list_row_position)
// Positions a scrolling list row so item 'index' is selected: near the top the list stays at 0,
// near the end it pins to the last page, otherwise the item becomes the top row.
void menu_set_list_row_position(P<void> row, s32 visible, s32 index) {
    if (index < visible) {
        nm::view::MenuRowView(row).choice() = (s8)index;
        nm::view::MenuRowView(row).list_top() = 0;
        return;
    }
    s32 count = (s32)nm::view::MenuRowView(row).list_count();
    if (count - visible < index) {
        s32 low_byte = (s32)nm::view::MenuRowView(row.a).byte_77();
        nm::view::MenuRowView(row).list_top() = (s16)(count - visible);
        nm::view::MenuRowView(row).choice() = (s8)(index - (low_byte - visible));
        return;
    }
    nm::view::MenuRowView(row).choice() = 0;
    nm::view::MenuRowView(row).list_top() = (s16)index;
}

// func_801412DC (list_top_for_cursor)
// Returns an adjusted list top for the row: the maximum if beyond the end, 0 within the first
// eight items, otherwise four above the current top.
s32 menu_list_top_for_cursor(P<void> row) {
    s32 top = (s32)nm::view::MenuRowView(row).list_top();
    s32 max_top = (s32)nm::view::MenuRowView(row).list_count() - 8;
    if (max_top >= top) {
        return (top >= 8) ? (top - 4) : 0;
    }
    return max_top;
}

// func_801415C0 (stop_profile_preview)
// Stops the profile preview (calling the stub matching its state's sign) and clears the state.
void menu_stop_profile_preview(void) {
    s32 st = rd_s32(nm::addr::profile_preview_state);
    if (st < 0) {
        native::util_empty_80018218();
    } else if (st > 0) {
        native::util_empty_80018248();
    }
    wr_s32(nm::addr::profile_preview_state, 0);
}

// func_80141E30 (add_widget_child)
// Makes child the first widget under parent if it has none, otherwise appends it to the sibling chain.
void menu_add_widget_child(P<s32> parent, s32 child) {
    s32 widget = static_cast<s32>(P<void>(nm::view::WidgetView(parent).first_child()).a);
    if (widget != child) {
        if (widget == 0) {
            nm::view::WidgetView(parent).first_child() = P<void>(child);
            return;
        }
        native::menu_append_widget_sibling(widget, child);
    }
}

// func_80141E64 (append_widget_sibling)
// Appends widget to the end of a sibling chain (link at +4) unless already present; returns the
// widget it was found at or attached to.
s32 menu_append_widget_sibling(s32 first, s32 widget) {
    s32 head = first;
    s32 next = static_cast<s32>(P<void>(nm::view::WidgetView(head).next()).a);
    if (next != widget) {
        if (next == 0) {
            nm::view::WidgetView(head).next() = P<void>(widget);
            return head;
        }
        return native::menu_append_widget_sibling(next, widget);
    }
    return head;
}

// func_80142B48 (refresh_part_preview)
// Applies the part choice under the part list cursor, refreshes the part row and returns
// whether the preview actor is hidden or still loading.
s32 menu_refresh_part_preview(void) {
    u32 rows = static_cast<u32>(nm::part_page_rows());
    s32 choice = (s32)nm::view::MenuRowView(rows)[9].choice();
    s32 pos = choice + (s32)nm::view::MenuRowView(rows)[9].list_top();
    native::mn_set_cursor_part_choice((s32)*P<u8>(nm::addr::cursor_part_choices + (u32)pos));
    native::hfs_update_part_row((s32)(static_cast<u32>(nm::part_page_rows()) + 0x550u));
    return nm_arg<s32>(native::core_actor_hidden_or_loading(0));
}

// func_8014365C (store_edited_moves)
// Copies the 0xB0 edited move ids into the editor's move table with bit 0x1000 cleared.
void menu_store_edited_moves(void) {
    u32 dst = rd_u32(nm::addr::editor_moves);
    u32 src = rd_u32(nm::addr::edited_moveset);
    for (s32 i = 0; i < 0xB0; ++i, src += 2u, dst += 2u) {
        *P<s16>(dst) = (s16)(*P<u16>(src) & 0xEFFFu);
    }
}

// func_80144FF0 (hide_frame_overlay_rows)
// Sets the hidden bit on the 16 frame-overlay rows and clears the 17th row's byte 0x56.
void menu_hide_frame_overlay_rows(void) {
    u32 rows = static_cast<u32>(nm::frame_overlay_rows());
    nm::view::MenuRowView(rows)[16].byte_56() = 0;
    nm::view::MenuRowView row_view(rows);
    for (s32 i = 0; i < 0x10; ++i) {
        const auto fl = row_view[i].flags();
        fl = static_cast<u16>(static_cast<u16>(fl) | 2u);
    }
}

// func_80146610 (show_menu_backdrop)
// Shows or hides the three menu backdrop objects.
void menu_show_backdrop(s32 show) {
    if ((show << 16) != 0) {
        nm::backdrop_object_a_hidden() &= 0x7Fu;
        nm::backdrop_object_b_hidden() &= 0x7Fu;
        nm::backdrop_object_c_hidden() &= 0x7Fu;
    } else {
        nm::backdrop_object_a_hidden() |= 0x80u;
        nm::backdrop_object_b_hidden() |= 0x80u;
        nm::backdrop_object_c_hidden() |= 0x80u;
    }
}

// func_801467F8 (scroll_list_item)
// Maps the scroll list cursor to an item slot in the list's ring of rows, accounting for wrap-around.
s32 menu_scroll_list_item(void) {
    s32 ring_off = rd_s32(nm::addr::scroll_list_ring_offset);
    s32 from_top = rd_s32(nm::addr::scroll_list_cursor) - rd_s32(nm::addr::scroll_list_top);
    s32 before_wrap = rd_s32(nm::addr::scroll_list_rows) - ring_off;
    return (from_top >= before_wrap + 1) ? ((from_top - 1) - before_wrap) : (from_top + ring_off);
}

} // namespace native
