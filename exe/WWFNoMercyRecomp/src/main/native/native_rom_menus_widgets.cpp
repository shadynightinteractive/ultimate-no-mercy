// native_rom_menus_widgets.cpp -- Clean native C++ menu pages, name boxes, widgets,
// roster/select lookups, bracket tables, editor part choices, and display-list helpers (Batch 68: 79 functions).
//
// Overview: small front-end helpers, mostly one-liners over menu state.
//   - Roster / selection lookups: roster records, select pages and boxes, picks, entrant names.
//   - Name boxes, widgets and page enter/leave hooks (several of which are intentionally empty).
//   - Display-list helpers, the big font, tournament bracket layout tables.
//   - Wrestler editor: preview actors and per-part appearance choices.

#include <cstdint>
#include "lift_call.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "lifted_overrides.h"
#include "nm_globals.h"
#include "native_direct_call.h"

namespace {


// Reads a signed 32-bit value at a game address.
inline s32 rd_s32(u32 addr) { return nm::ref<s32>(addr); }
// Writes a signed 32-bit value at a game address.
inline void wr_s32(u32 addr, s32 v) { nm::ref<s32>(addr) = v; }
// Reinterprets a float's bits as s32 so it can be passed through an integer argument slot.
inline s32 f32_to_s32(f32 v) { return static_cast<s32>(__builtin_bit_cast(u32, v)); }

} // namespace

namespace native {

// func_80008D50 (entry_in_table_80063560)
// Address of entry `index` in the text escape-icon table (0xC0 bytes per entry).
s32 mn_entry_in_table_80063560(s32 index) {
    return static_cast<s32>(nm::addr::text_escape_icons) + index * 0xC0;
}

// func_8000B530 (superstar_roster_record)
// Address of the roster record for superstar `id` in the given costume.
s32 mn_superstar_roster_record(s32 id, s32 costume) {
    const s32 ord = native::roster_id_to_ord(id);
    return nm_arg<s32>(native::roster_record(ord, costume));
}

// func_8000A8E0 (superstar_nickname)
// Address of a superstar's nickname string (offset 0x20 in the roster record).
s32 mn_superstar_nickname(s32 id, s32 costume) {
    return mn_superstar_roster_record(id, costume) + 0x20;
}

// func_8000ADFC (superstar_select_page)
// Select-screen page a superstar lives on; ids with bit 0x1000 use the reverse lookup.
s32 mn_superstar_select_page(s32 id) {
    const s32 raw = ((id & 0x1000) != 0)
        ? native::roster_page_of_back(id & 0xFFF)
        : native::roster_page_of_fwd(id);
    return (raw >> 8) & 0xFF;
}

// func_8000AEC8 (select_page_superstar)
// Superstar id shown at `position` on select page `page`.
u32 mn_select_page_superstar(s32 page, s32 position) {
    const u32 entry = static_cast<u32>(native::roster_page_box(page, position));
    return static_cast<u32>(*P<u16>(entry));
}

// func_8000AEE8 (select_box_ordinal)
// Roster ordinal stored in a select-page box (second word of the box entry).
u32 mn_select_box_ordinal(s32 page, s32 box) {
    const u32 entry = static_cast<u32>(native::roster_page_box(page, box));
    return static_cast<u32>(nm::view::SceneTextRecView(entry).w2());
}

// func_8000AFC4 (is_not_edit_buffer_id)
// 1 unless the id belongs to the edit-buffer range (0xA00 in the 0xF00 nibble).
s32 mn_is_not_edit_buffer_id(s32 id) {
    return ((id & 0xF00) != 0xA00) ? 1 : 0;
}

// func_8000B250 (free_names_file)
// Frees the loaded names file, if any, and clears its pointer.
void mn_free_names_file(void) {
    const u32 ptr = static_cast<u32>(static_cast<s32>(nm::names_file()));
    if (ptr != 0u) {
        native::mem_heap_free(P<void>(ptr));
        nm::names_file() = 0;
    }
}

// func_8000BBF0 (entry_in_table_80069798)
// Address of entry `index` in the table at 0x80069798 (0x11 bytes per entry).
s32 mn_entry_in_table_80069798(s32 index) {
    return static_cast<s32>(nm::addr::table80069798) + index * 0x11;
}

// func_8001072C (set_screen_vertex)
// Fills one screen-space vertex: position (z = 0), texture coordinates and RGBA colour.
void mn_set_screen_vertex(P<void> vertex, s32 x, s32 y, s32 s, u16 tex_t, u8 red, u8 green, u8 blue, u8 alpha) {
    nm::view::VertexView(vertex.a).x() = static_cast<s16>(x);
    nm::view::VertexView(vertex.a).y() = static_cast<s16>(y);
    nm::view::VertexView(vertex.a).z() = 0;
    nm::view::VertexView(vertex).flag() = 0;
    nm::view::VertexView(vertex.a).s() = static_cast<s16>(s);
    nm::view::VertexView(vertex).t() = tex_t;
    nm::view::VertexView(vertex.a).r() = red;
    nm::view::VertexView(vertex.a).g() = green;
    nm::view::VertexView(vertex.a).b() = blue;
    nm::view::VertexView(vertex.a).a_() = alpha;
}

// func_800266D0 (init_bit_cursor)
// Initializes a host bit-stream cursor over `data` with element size `size`, at bit position 0.
void mn_init_bit_cursor_native(nm::BitCursor& cursor, s32 data, s32 size) {
    cursor.data = static_cast<u32>(data);
    cursor.size = static_cast<u8>(size);
    cursor.bit = 0u;
    cursor.byte = 0u;
}

// func_800266D0 (init_bit_cursor)
// Initializes a bit-stream cursor over `data` with element size `size`, at bit position 0.
void mn_init_bit_cursor(P<void> cursor, s32 data, s32 size) {
    wr_s32(cursor.a + 0u, data);
    nm::view::StorySaveTextRecView(cursor.a).b4() = static_cast<s8>(size);
    nm::view::StorySaveTextRecView(cursor.a).b5() = 0;
    nm::view::BitCursorRecView(cursor.a).w6() = 0;
}

// func_80027D24 (bank_entry_count)
// Number of entries in a sound/data bank (word at offset 4).
s32 mn_bank_entry_count(P<void> bank) {
    return rd_s32(bank.a + 4u);
}

// func_800DA6B4 (draw_pause_cursor)
// Draws the pause-menu cursor 16 pixels to the left of menu picture `beside`.
void mn_draw_pause_cursor(s32 display_list, s32 beside) {
    const u32 off = static_cast<u32>(static_cast<s32>(static_cast<s16>(beside)) * 2);
    const f32 x = static_cast<f32>(static_cast<s32>(*P<u16>(nm::addr::pause_picture_x + off)) - 16);
    const f32 y = static_cast<f32>(*P<u16>(nm::addr::pause_picture_y + off));
    native::brc_draw_small_picture(P<P<void>>((u32)display_list), P<void>(rd_s32(nm::addr::pause_cursor_picture)), rd_s32(nm::addr::pause_menu_pictures), f32_to_s32(x), f32_to_s32(y));
}

// func_800DB654 (reset_lower_name_box)
// Resets the lower name box to its default position, shown, with no text or pending name.
void mn_reset_lower_name_box(void) {
    nm::name_box_pending() = -1;
    nm::lower_name_box_state() = -1;
    nm::lower_name_box_shown() = 1;
    nm::lower_name_box_x() = 0xF0;
    nm::lower_name_box_y() = 0xB4;
    wr_s32(nm::addr::lower_name_box_text, 0);
}

// func_800DB698 (free_lower_name_box_text)
// Frees the lower name box's text texture if one exists.
void mn_free_lower_name_box_text(void) {
    const s32 txt = rd_s32(nm::addr::lower_name_box_text);
    if (txt != 0) {
        native::awa_free_text_texture(txt);
    }
}

// func_800DB954 (reset_upper_name_box)
// Resets the upper name box to its default position, shown, with no record or text.
void mn_reset_upper_name_box(void) {
    nm::upper_name_box_shown() = 1;
    nm::upper_name_box_x() = 0xF0;
    nm::upper_name_box_y() = 0x8C;
    nm::upper_name_box_record() = -1;
    wr_s32(nm::addr::upper_name_box_text, 0);
    *P<s8>(nm::addr::upper_name_box_buf) = 0;
    nm::upper_name_box_state() = -1;
    nm::upper_name_box_drawn() = 0;
}

// func_800DB9A8 (free_upper_name_box_text)
// Frees the upper name box's text texture if one exists.
void mn_free_upper_name_box_text(void) {
    const s32 txt = rd_s32(nm::addr::upper_name_box_text);
    if (txt != 0) {
        native::awa_free_text_texture(txt);
    }
}

// func_800DBD10 (close_name_boxes)
// Closes both name boxes: drops their display list, frees both text textures and shuts
// down the text system.
void mn_close_name_boxes(void) {
    wr_s32(nm::addr::name_box_display_list, 0);
    mn_free_lower_name_box_text();
    mn_free_upper_name_box_text();
    native::ui_free_text_system();
}

// func_800DF938 (table_entry)
// Returns entry `index` of an offset table whose little-endian count is in its first four
// bytes; an out-of-range index returns the table itself.
P<void> mn_table_entry(P<void> table, u32 index) {
    const u32 count =
        (static_cast<u32>(nm::view::ColourRgba8View(table).alpha()) << 24) |
        (static_cast<u32>(nm::view::ColourRgba8View(table).b()) << 16) |
        (static_cast<u32>(nm::view::ColourRgba8View(table).g()) << 8) |
        static_cast<u32>(nm::view::ColourRgba8View(table).r());
    if ((index >> 31) != 0u || index >= count) {
        return table;
    }
    return P<void>(table.a + static_cast<u32>(rd_s32(table.a + index * 4u + 4u)));
}

// func_800E0DAC (add_display_list_call_f5540)
// Appends a "call display list" command (target 0xF5540) and advances the list pointer.
void mn_add_display_list_call_f5540(P<P<s32>> display_list) {
    const u32 cmd = *P<u32>(display_list.a);
    wr_s32(cmd + 0u, static_cast<s32>(0xDE000000u));
    wr_s32(cmd + 4u, 0xF5540);
    *display_list = P<s32>(cmd + 8u);
}

// func_800E1930 (set_up_entrant_name_plate)
// Prepares a Royal Rumble entrant name plate: copies the blank plate template (0x410 bytes)
// into the slot's plate picture and draws the entrant's name into it.
void mn_set_up_entrant_name_plate(s32 slot) {
    const s32 s = static_cast<s32>(static_cast<s16>(slot));
    native::mem_copy_memory(static_cast<s32>(nm::addr::rumble_entrant_name_plate),
        rd_s32(nm::addr::rumble_name_plate_pictures + static_cast<u32>(s * 8)), 0x410);
    native::hfs_draw_name_into_plate(s);
}

// func_800E30B8 (store_roster_pages_and_save)
// Copies the roster page layout into the save data and writes the save.
void mn_store_roster_pages_and_save(void) {
    native::roster_pages_to_save();
    native::gameplay_save_write();
}

// func_800E8BA0 (wait_message_page_2)
// Waits on message page 2; returns the page-wait result.
s32 mn_wait_message_page_2(void) {
    return nm_arg<s32>(native::hooks_page_wait(2));
}

// func_800F0B4C (big_font_glyph)
// Address of the big-font glyph record for a character (records are 0x120 bytes).
s32 mn_big_font_glyph(s32 character) {
    const s32 idx = native::gta_big_font_glyph_index(character & 0xFF);
    return rd_s32(nm::addr::big_font_picture) + idx * 0x120 + 0x24;
}

// func_800F0B84 (big_font_glyph_width)
// Width in pixels of a big-font glyph (first byte of its record).
u32 mn_big_font_glyph_width(s32 character) {
    const u32 glyph = static_cast<u32>(mn_big_font_glyph(character & 0xFF));
    return static_cast<u32>(*P<u8>(glyph));
}

// func_80106830 (set_editor_venue)
// Selects the editor's venue (0x1E) and front-end actor mode 4.
void mn_set_editor_venue(void) {
    nm::venue() = 0x1Eu;
    wr_s32(nm::addr::front_end_actor_mode, 4);
}

// func_8010791C (set_row_layer)
// Sets a menu row's draw layer from its style's base layer (3 lower when the row definition
// has flag 0x400) plus `add`.
void mn_set_row_layer(P<void> row, s32 add) {
    const u32 def = nm::view::MenuRowView(row).def_u();
    const u8 style = nm::view::MenuRowDefView(def).style();
    u16 layer = *P<u16>(nm::addr::menu_row_style_0_layer + static_cast<u32>(style) * 0xCu);
    if ((nm::view::MenuRowDefView(def).flags() & 0x400u) != 0u) {
        layer = static_cast<u16>(layer - 3u);
    }
    nm::view::MenuRowView(row).layer() = static_cast<u16>(layer + static_cast<u16>(add));
}

// func_80108550 (reset_menu_record_words)
// Clears the first word of every menu record (records are 0x138 bytes apart).
void mn_reset_menu_record_words(void) {
    for (s32 off = 0x3330; off >= 0; off -= 0x138) {
        nm::view::MenuScreenView(nm::addr::menu_records + static_cast<u32>(off)).cleared_at_start() = 0;
    }
}

// func_80108590 (page_input_delay_over)
// Counts down the page input delay; returns 1 once input is allowed.
s32 mn_page_input_delay_over(void) {
    const s32 delay = static_cast<s32>(nm::page_input_delay());
    if (delay <= 0) return 1;
    nm::page_input_delay() = static_cast<s32>(delay - 1);
    return 0;
}

// func_80108FB0 (set_scene_cast_entry)
// Copies a match slot into scene cast entry `entry` and stores the entry's value.
void mn_set_scene_cast_entry(s32 entry, s32 slot, s32 value, s32 flags) {
    native::wh_copy_slot_to_scene_cast(entry, slot, flags);
    wr_s32(nm::addr::scene_cast_values + static_cast<u32>(entry * 4), value);
}

// func_8010955C (edit_kind_page_leave)
// Page-leave hook for the edit-kind page; nothing to do.
void mn_edit_kind_page_leave(void) {}

// func_8010ADF4 (pick_costume)
// Costume number of selection pick `i` (0 if `i` is out of range).
u32 mn_pick_costume(u32 i) {
    if (i < 50u) {
        return static_cast<u32>(*P<u8>(nm::addr::select_pick_costume + i * 0xCu));
    }
    return 0u;
}

// func_8010AC98 (pick_name)
// Full display name of selection pick `i` in its chosen costume.
s32 mn_pick_name(s32 i) {
    const s32 sup = native::sh_pick_superstar(i);
    const s32 cost = static_cast<s32>(mn_pick_costume(static_cast<u32>(i)) & 3u);
    return nm_arg<s32>(native::menu_superstar_name(sup, cost));
}

// func_8010ACD4 (pick_short_name)
// Short display name of selection pick `i` in its chosen costume.
s32 mn_pick_short_name(s32 i) {
    const s32 sup = native::sh_pick_superstar(i);
    const s32 cost = static_cast<s32>(mn_pick_costume(static_cast<u32>(i)) & 3u);
    return nm_arg<s32>(native::menu_superstar_short_name(sup, cost));
}

// func_8010AE4C (entrant_name)
// Full display name of the entrant in match slot `slot`.
s32 mn_entrant_name(s32 slot) {
    const s32 sup = native::util_entrant_superstar(slot);
    return nm_arg<s32>(native::menu_superstar_name(sup, rd_s32(nm::addr::match_slot_costumes + static_cast<u32>(slot * 4))));
}

// func_8010AE88 (entrant_short_name)
// Short display name of the entrant in match slot `slot`.
s32 mn_entrant_short_name(s32 slot) {
    const s32 sup = native::util_entrant_superstar(slot);
    return nm_arg<s32>(native::menu_superstar_short_name(sup, rd_s32(nm::addr::match_slot_costumes + static_cast<u32>(slot * 4))));
}

// func_8010B63C (previous_screen)
// Screen id `back` steps back in the screen history, or -1 if the history is too short.
u32 mn_previous_screen(s32 back) {
    const s32 idx = static_cast<s32>(nm::screen_history_count()) - back;
    if (idx <= 0) return 0xFFFFFFFFu;
    return static_cast<u32>(*P<u8>(nm::addr::screen_history_screen_bytes + static_cast<u32>(idx * 2)));
}

// func_8010CB24 (entrant_superstar_name)
// Full name of the superstar and costume assigned to a match slot.
s32 mn_entrant_superstar_name(s32 slot) {
    const s32 sup = native::wr_match_slot_superstar(slot);
    const s32 cost = native::wr_match_slot_costume(slot);
    return nm_arg<s32>(native::menu_superstar_name(sup, cost));
}

// func_8011A050 (item_gallery_page_enter)
// Page-enter hook for the item gallery: flips the widget pool and starts at step 1.
void mn_item_gallery_page_enter(void) {
    native::brc_flip_widget_pool();
    wr_s32(nm::addr::gallery_page_step, 1);
}

// func_8011A9C0 (item_gallery_page_leave)
// Page-leave hook for the item gallery; nothing to do.
void mn_item_gallery_page_leave(void) {}

// func_8011AC08 (update_preview_actor_place)
// Copies a preview actor's ground placement; `flag` only applies when the actor's draw
// flags equal 4.
void mn_update_preview_actor_place(s32 actor, s32 flag) {
    const nm::view::SceneActorView rec = nm::view::SceneActorView(nm::scene_actors())[actor];
    const s32 mode = (rec.draw_flags() == 4) ? flag : 0;
    native::wrs_copy_wrestler_ground_place(actor, static_cast<s32>(rec.addr() + 0x254u), mode);
}

// func_8011AF08 (set_preview_actor_angle)
// Faces a preview actor using the menu camera angle plus the actor's own angle offset.
void mn_set_preview_actor_angle(s32 actor) {
    const nm::view::SceneActorView rec = nm::view::SceneActorView(nm::scene_actors())[actor];
    rec.facing() = rd_s32(nm::addr::menu_camera_angle) + static_cast<s32>(*P<s16>(nm::addr::preview_actor_angles + static_cast<u32>(actor * 0x10)));
}

// func_8011BDC8 (add_display_list_80131398)
// Appends a call to the effect-start display list.
void mn_add_display_list_80131398(P<P<s32>> dl) {
    const u32 gfx = *P<u32>(dl.a);
    wr_s32(gfx + 0u, static_cast<s32>(0xDE000000u));
    wr_s32(gfx + 4u, static_cast<s32>(nm::addr::effect_start_dl));
    *dl = P<s32>(gfx + 8u);
}

// func_8011BDF0 (add_display_list_80131360)
// Appends a call to the effect-finish display list.
void mn_add_display_list_80131360(P<P<s32>> dl) {
    const u32 gfx = *P<u32>(dl.a);
    wr_s32(gfx + 0u, static_cast<s32>(0xDE000000u));
    wr_s32(gfx + 4u, static_cast<s32>(nm::addr::effect_finish_display_list));
    *dl = P<s32>(gfx + 8u);
}

// func_8011C5B0 (clear_screen_39_slots)
// Zeroes the 0x38 bytes of slot data used by screen 39.
void mn_clear_screen_39_slots(void) {
    native::mem_zero_bytes(static_cast<s32>(nm::addr::screen_39_slots), 0x38);
}

// func_8011D194 (set_part_edit_recheck_flag)
// Flags the part editor to recheck its part choices.
void mn_set_part_edit_recheck_flag(void) {
    nm::part_edit_recheck_flag() = 1;
}

// func_8011D728 (clear_effect_list)
// Empties the effect record list.
void mn_clear_effect_list(void) {
    nm::effect_record_count() = 0;
}

// func_8011E804 (menu_box_rect)
// Copies menu box rectangle `n` (four s16 values) into four 32-bit words at `rect`.
void mn_menu_box_rect(s32 n, P<void> rect) {
    const u32 src = nm::addr::menu_box_rects + static_cast<u32>((n & 0xFF) * 8);
    wr_s32(rect.a + 0x0u, static_cast<s32>(nm::view::VertexView(src).x()));
    wr_s32(rect.a + 0x4u, static_cast<s32>(nm::view::VertexView(src).y()));
    wr_s32(rect.a + 0x8u, static_cast<s32>(nm::view::VertexView(src).z()));
    wr_s32(rect.a + 0xCu, static_cast<s32>(static_cast<s16>(nm::view::VertexView(src).flag())));
}

// func_8011E8E0 (remember_select_superstar)
// Remembers the last superstar and costume highlighted on the select screen.
void mn_remember_select_superstar(s32 id, s32 costume) {
    nm::remembered_superstar_set() = 1;
    nm::remembered_superstar() = static_cast<s32>(id);
    nm::remembered_costume() = static_cast<s32>(costume);
}

// func_8011E900 (set_select_held_pick)
// Records which select-screen box and row the held pick came from.
void mn_set_select_held_pick(s32 box, s32 row) {
    nm::select_held_box() = static_cast<s32>(box);
    nm::select_held_row() = static_cast<s32>(row);
}

// func_8011E914 (superstar_select_page_enter)
// Page-enter hook for the superstar select screen: flips the widget pool, starts at step 1.
void mn_superstar_select_page_enter(void) {
    native::brc_flip_widget_pool();
    wr_s32(nm::addr::superstar_select_step, 1);
}

// func_8011F404 (superstar_select_page_leave)
// Page-leave hook for the superstar select screen; nothing to do.
void mn_superstar_select_page_leave(void) {}

// func_8011FADC (draw_row_kind_24)
// Draw handler for menu row kind 0x24; draws nothing.
void mn_draw_row_kind_24(P<s32> /*display_list*/) {}

// func_80124690 (draw_nothing_row)
// Draw handler for rows that draw nothing.
void mn_draw_nothing_row(void) {}

// func_8012CE3C (start_preview_idle)
// Starts a preview actor's idle animation (idle base plus a per-actor offset).
void mn_start_preview_idle(P<void> editor, s32 actor) {
    const nm::view::SceneActorView rec = nm::view::SceneActorView(nm::view::EditorStateView(editor).actors())[actor];
    rec.wanted_animation() = static_cast<s16>(nm::preview_idle_base() + static_cast<u16>(actor + 0x3322));
    rec.anim_change() = 1;
}

// func_8012CED4 (draw_row_kind_6d)
// Draw handler for menu row kind 0x6D; draws nothing.
void mn_draw_row_kind_6d(P<s32> /*display_list*/) {}

// func_8012CEE0 (draw_row_kind_6b)
// Draw handler for menu row kind 0x6B; draws nothing.
void mn_draw_row_kind_6b(void) {}

// func_8012E610 (mall_page_enter)
// Page-enter hook for the Smackdown Mall: flips the widget pool, starts at step 1 with the
// tab cursor on the first tab.
void mn_mall_page_enter(void) {
    native::brc_flip_widget_pool();
    wr_s32(nm::addr::mall_page_step, 1);
    nm::ref<s8>(nm::addr::mall_tab_cursor) = 0;
}

// func_8012F5D4 (mall_page_leave)
// Page-leave hook for the Smackdown Mall; nothing to do.
void mn_mall_page_leave(void) {}

// func_80130004 (bracket_layout_entry)
// Address of bracket layout entry `n` for a tournament of `count` entrants.
s32 mn_bracket_layout_entry(s32 count, s32 n) {
    const s32 base_idx = static_cast<s32>(*P<u8>(nm::addr::f64_170_34 + static_cast<u32>(count)));
    return static_cast<s32>(nm::addr::bracket_match_slot_table) + (base_idx + n) * 4;
}

// func_801300F8 (bracket_entry_byte_2)
// Third byte of bracket layout entry `n` for the current entrant count.
u32 mn_bracket_entry_byte_2(s32 n) {
    const u32 entry = static_cast<u32>(mn_bracket_layout_entry(static_cast<s32>(nm::entrant_count()), n));
    return static_cast<u32>(nm::view::Bytes4View(entry).b2());
}

// func_80130124 (bracket_entry_byte_3)
// Fourth byte of bracket layout entry `n` for the current entrant count.
u32 mn_bracket_entry_byte_3(s32 n) {
    const u32 entry = static_cast<u32>(mn_bracket_layout_entry(static_cast<s32>(nm::entrant_count()), n));
    return static_cast<u32>(nm::view::Bytes4View(entry).b3());
}

// func_80135274 (game_boy_page_enter)
// Page-enter hook for the Game Boy / Pak page: flips the widget pool, starts at step 1.
void mn_game_boy_page_enter(void) {
    native::brc_flip_widget_pool();
    wr_s32(nm::addr::pak_page_step, 1);
}

// func_8013529C (game_boy_page_leave)
// Page-leave hook for the Game Boy / Pak page; nothing to do.
void mn_game_boy_page_leave(void) {}

// func_80136C70 (page_dialog_result)
// Result code of the current page dialog.
s32 mn_page_dialog_result(void) {
    return rd_s32(nm::addr::page_dialog_message);
}

// func_8013702C (select_id_not_edit_buffer)
// -1 while the select screen is in state 4; otherwise whether the id is outside the
// edit-buffer range.
s32 mn_select_id_not_edit_buffer(s32 id) {
    if (rd_s32(nm::addr::select_state) == 4) return -1;
    return mn_is_not_edit_buffer_id(id);
}

// func_80138FD8 (widgets_closing)
// 1 while widgets are still animating closed.
s32 mn_widgets_closing(void) {
    return (rd_s32(nm::addr::widget_close_frames) != 0) ? 1 : 0;
}

// func_80138FE8 (set_widget_close_frames)
// Sets how many frames the widget close animation takes.
void mn_set_widget_close_frames(s32 frames) {
    nm::widget_close_limit() = static_cast<s8>(frames);
}

// func_8013CC1C (data_page_leave_code)
// Leave code for the data page: -1 if the first controller's status byte is 1, else 0x200.
s32 mn_data_page_leave_code(void) {
    const u32 status_ptr = static_cast<u32>(nm::controller_records());
    return (nm::view::OSContStatusView(status_ptr).status() == 1u) ? -1 : 0x200;
}

// func_8013E384 (keyboard_key_label)
// Label code for the name-entry keyboard key under the cursor (15 keys per row); keys with
// no character return `fallback`.
s32 mn_keyboard_key_label(s32 fallback) {
    const s32 idx = rd_s32(nm::addr::page_word_b) * 15 + rd_s32(nm::addr::page_word_a);
    const s32 ch = static_cast<s32>(*P<s8>(nm::addr::keyboard_key_chars + static_cast<u32>(idx)));
    if (ch >= 0) {
        return (ch + 0x7C80) & 0xFFFF;
    }
    return fallback & 0xFFFF;
}

// func_8014056C (cursor_pick)
// Address of the selection pick record under the select cursor.
s32 mn_cursor_pick(void) {
    return static_cast<s32>(nm::addr::select_picks) + static_cast<s32>(nm::select_cursor_pick()) * 0xC;
}

// func_80141A78 (looks_part_entry)
// Address of a part's 3-byte entry inside an appearance (looks) block.
s32 mn_looks_part_entry(s32 part, s32 looks) {
    const u8 slot = *P<u8>(nm::addr::parts_page_part_looks_slot + static_cast<u32>(part * 0xA));
    return looks + static_cast<s32>(slot) * 3;
}

// func_80141AA0 (edited_part_choice)
// Current choice for an editor part in the wrestler being edited.
s32 mn_edited_part_choice(s32 part) {
    const u32 entry = static_cast<u32>(mn_looks_part_entry(part, rd_s32(nm::addr::editor_looks)));
    return static_cast<s32>(*P<s8>(entry));
}

// func_80141AC8 (set_edited_part_choice)
// Stores a new choice for an editor part in the wrestler being edited.
void mn_set_edited_part_choice(s32 part, s32 choice) {
    const u32 entry = static_cast<u32>(mn_looks_part_entry(part, rd_s32(nm::addr::editor_looks)));
    *P<s8>(entry) = static_cast<s8>(choice);
}

// func_80141B30 (edited_part_13_byte_2)
// Third byte (signed) of part 13's entry in the edited looks.
s32 mn_edited_part_13_byte_2(void) {
    const u32 entry = static_cast<u32>(mn_looks_part_entry(0xD, rd_s32(nm::addr::editor_looks)));
    return static_cast<s32>(nm::view::Bytes4View(entry).b2_s());
}

// func_80141EA4 (set_cursor_part_choice)
// Applies `choice` on the preview model to the part named by the part page's cursor row.
void mn_set_cursor_part_choice(s32 choice) {
    const u32 rows = static_cast<u32>(nm::part_page_rows());
    native::misc_set_model_part_choice(static_cast<s32>(nm::view::MenuRowView(rows)[9].label_index()), choice);
}

// func_80141F04 (copy_edited_part_choice_to_model)
// Pushes the edited choice for `part` onto the preview model.
void mn_copy_edited_part_choice_to_model(s32 part) {
    const s32 choice = mn_edited_part_choice(part);
    native::misc_set_model_part_choice(part, choice);
}

// func_80144FE0 (go_to_screen_40)
// Stores the step to resume at on screen 40 and returns that screen's id (0x28).
s32 mn_go_to_screen_40(s32 value) {
    nm::screen_40_kept_step() = static_cast<s16>(value);
    return 0x28;
}

// func_80145880 (count_down_list_delay)
// Counts down the scroll-list auto-repeat delay toward zero.
void mn_count_down_list_delay(void) {
    const s32 d = static_cast<s32>(nm::scroll_list_repeat_delay());
    if (d > 0) nm::scroll_list_repeat_delay() = static_cast<s32>(d - 1);
}

} // namespace native
