// native_rom_hud_ui.cpp -- Clean native C++ HUD messages, color/tint, screen fades,
// sprite cache, and text/string texture helpers (Batch 61: 56 functions).

//
// Groups, in file order: colour tint helpers; text record / text texture lifetime; HUD messages and
// the HUD counter; display-list colour and fill commands; the 128-entry sprite cache; overlay and
// scene fades; story/scene text lookup; and small edit-mode text and colour utilities.
// All addresses are guest (N64) addresses accessed through the typed nm:: views and accessors.
#include <cstdint>
#include "lift_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "lifted_overrides.h"
#include "nm_globals.h"
#include "native_direct_call.h"

namespace {

constexpr u32 kAddrSpriteCache = nm::addr::sprite_cache_entries;           // 128 x 0x10

void ui_set_current_colour_tint_rgba(s32 slot, u8 r, u8 g, u8 b, u8 a) {
    const u32 s = static_cast<u32>(slot & 0xFF);
    const u32 k = static_cast<u32>(nm::colour_tint_kind());
    if (s >= 4u || k >= 2u) {
        return;
    }
    const u32 tint_a = nm::addr::colour_tint_amounts + (s * 4u);
    const u32 tint_b = nm::addr::colour_tint_signs + (s * 4u);
    const u8 rgba[4] = { r, g, b, a };
    // Write BOTH double-buffered tint halves (frame 0 and frame 1) so mid-frame colour_tint_frame
    // flips and match-start ui_clear_screen_tints() never leave a stale half that causes
    // unconditionally tinted geometry (e.g. ring ropes) to blink between dark/bright and neutral.
    for (s32 fi = 0; fi < 2; ++fi) {
        const s32 frame_off = fi * 0x10;
        for (u32 c = 0; c < 4u; ++c) {
            native::ui_split_tint_value(
                P<s8>(static_cast<u32>(frame_off + static_cast<s32>(tint_a + c))),
                P<s8>(static_cast<u32>(frame_off + static_cast<s32>(tint_b + c))),
                static_cast<s32>(rgba[c]));
        }
    }
}

} // namespace

namespace native {

// func_800018E0 (split_tint_value)
// Split a signed 8-bit tint value into a magnitude byte and a sign byte (0xFF when bit 7 is set).
void ui_split_tint_value(P<s8> amount, P<s8> sign, s32 value) {
    const s32 doubled = (value & 0xFF) * 2;
    if ((value & 0x80) != 0) {
        *sign = static_cast<s8>(0xFF);
        *amount = static_cast<s8>(doubled);
    } else {
        *sign = 0;
        *amount = static_cast<s8>(~doubled);
    }
}

// func_80001A78 (set_current_colour_tint)
// Apply a colour tint to tint slot (low byte) using the currently selected tint kind.
void ui_set_current_colour_tint(s32 slot, s32 colour) {
    native::awa_set_colour_tint(static_cast<s32>(nm::colour_tint_kind()), slot & 0xFF, colour);
}

// func_80008214 (release_text_record)
// Mark a text record free: clear its two pointers and set its first byte to 0xFF.
void ui_release_text_record(P<void> record) {
    const auto rec = nm::view::TextRecordView(record);
    rec.key_text() = 0;
    rec.key_style() = 0;
    rec.string() = 0xFFu;
}

// func_8000A220 (release_text_texture_entry)
// Release the text record an entry points at (only if it lies inside the text record pool) and
// mark the entry itself as released (0xFFFFFFFF). Empty entries are left alone.
void ui_release_text_texture_entry(P<u32> entry) {
    const u32 val = *entry;
    if (val != 0u) {
        const u32 base = static_cast<u32>(nm::text_records());
        if (val >= base && val < base + 0xDC0u) {
            ui_release_text_record(P<void>(val));
        }
        *entry = 0xFFFFFFFFu;
    }
}

// func_8000A2F8 (free_all_text_texture_pictures)
// Free the picture buffer of all 128 text texture entries and clear each entry.
void ui_free_all_text_texture_pictures(void) {
    u32 tex = static_cast<u32>(nm::text_textures());
    for (u32 i = 0; i < 0x80u; ++i) {
        const auto tt = nm::view::TextTextureView(tex);
        native::mem_heap_free(tt.picture());
        tt.string() = 0;
        tt.picture() = P<void>(0u);
        tex += 0x1Cu;
    }
}

// func_8000A358 (free_text_texture_for)
// Find the text texture for (text, style) and free it. Returns -1 if one was found, else 0.
s32 ui_free_text_texture_for(s32 text, s32 style) {
    const s32 entry = static_cast<s32>(native::glc_find_text_texture_entry(text, style & 0xFFFF));
    if (entry == 0) return 0;
    native::awa_free_text_texture(entry);
    return -1;
}

// func_8000A388 (release_text_texture)
// Find the text texture for (text, style) and release its record. Returns -1 if found, else 0.
s32 ui_release_text_texture(s32 text, s32 style) {
    const s32 entry = static_cast<s32>(native::glc_find_text_texture_entry(text, style & 0xFFFF));
    if (entry == 0) return 0;
    ui_release_text_texture_entry(P<u32>(static_cast<u32>(entry)));
    return -1;
}

// func_8000A5C4 (free_text_system)
// Tear down the text system: free every text texture still in use, then the record pool and
// the texture table themselves.
void ui_free_text_system(void) {
    native::chs_free_released_text_textures();
    const u32 base = static_cast<u32>(nm::text_textures());
    for (u32 i = 0; i < 0x80u; ++i) {
        const u32 tex = base + i * 0x1Cu;
        if (nm::view::TextTextureView(tex).string() != 0) {
            native::awa_free_text_texture(static_cast<s32>(tex));
        }
    }
    native::mem_heap_free(P<void>(static_cast<u32>(nm::text_records())));
    native::mem_heap_free(P<void>(base));
}

// func_8000AFD4 (copy_names_string)
// Copy entry `name_number` of the names file (16-bit offset table) into `destination`.
void ui_copy_names_string(s32 destination, s32 name_number) {
    const u32 names = static_cast<u32>(nm::names_file());
    const u16 off = nm::ptr<u16>(names)[name_number];
    native::str_copy(P<u8>(static_cast<u32>(destination)), P<u8>(names + off));
}

// func_8000E6D0 (set_screen_tint)
// Set the whole-screen tint to an RGBA colour (tint slot 0) and raise the tint flag.
void ui_set_screen_tint(s32 r, s32 g, s32 b, s32 a) {
    ui_set_current_colour_tint_rgba(0, static_cast<u8>(r), static_cast<u8>(g), static_cast<u8>(b), static_cast<u8>(a));
    nm::tint_flag() = 1u;
}

// func_8000E70C (clear_screen_tints)
// Reset all four tint slots to neutral (0x80, 0x80, 0x80, 0xFF) and clear the tint flag.
void ui_clear_screen_tints(void) {
    for (s32 slot = 0; slot < 4; ++slot) {
        ui_set_current_colour_tint_rgba(slot, 0x80u, 0x80u, 0x80u, 0xFFu);
    }
    nm::tint_flag() = 0u;
}

// func_80015D2C (set_colour_mode)
// Select greyscale rendering when the low 16 bits of `colour` are zero, full colour otherwise.
void ui_set_colour_mode(s32 colour) {
    nm::greyscale_mode() = ((colour << 16) == 0) ? 1u : 0u;
}

// func_80023A20 (effect_colour_rgba5551)
// RGBA5551 colour for a wrestler slot's effect, looked up by its texture animation number;
// non-zero channels are halved and lifted by 0x40.
s32 ui_effect_colour_rgba5551(s32 slot) {
    u32 idx = static_cast<u32>(static_cast<u8>(nm::ref<u8>(nm::addr::object_texture_anim_number + static_cast<u32>(static_cast<s32>(static_cast<s16>(slot)) * 0x608))));
    if (idx == 6u) idx = 5u;
    u32 r = static_cast<u32>(static_cast<u8>(nm::ptr<u8>(nm::addr::effect_colour_red)[static_cast<s32>(idx)])) >> 1;
    if (r != 0u) r += 0x40u;
    u32 g = static_cast<u32>(static_cast<u8>(nm::ptr<u8>(nm::addr::effect_colour_green)[static_cast<s32>(idx)])) >> 1;
    if (g != 0u) g += 0x40u;
    u32 b = static_cast<u32>(static_cast<u8>(nm::ptr<u8>(nm::addr::effect_colour_blue)[static_cast<s32>(idx)])) >> 1;
    if (b != 0u) b += 0x40u;
    return static_cast<s32>(((r & 0xF8u) << 8) | ((g & 0xF8u) << 3) | ((b & 0xF8u) >> 2) | 1u);
}

// func_800DCC74 (show_hud_message)
// Start a HUD message script, unless one is already showing.
void ui_show_hud_message(s32 message) {
    if (nm::hud_message() == 0) {
        nm::hud_message() = message;
        nm::hud_message_timer() = 0;
    }
}

// func_800DD298 (free_text_requests)
// Free the sprite fade table and the text item table.
void ui_free_text_requests(void) {
    native::mem_heap_free(P<void>(static_cast<u32>(nm::sprite_fades())));
    native::mem_heap_free(P<void>(static_cast<u32>(nm::text_items())));
}

// func_800DD438 (drop_text_draw_request)
// Cancel a text draw request: clear every flagged entry of its item list and empty the request.
void ui_drop_text_draw_request(P<void> request) {
    const auto req = nm::view::TextRequestView(request);
    const u32 item = static_cast<u32>(req.text());
    const u32 count = nm::ref<u32>(item + 4u);
    u32 entry = nm::ref<u32>(item);
    for (u32 i = 0; i < count; ++i) {
        if ((nm::ref<u32>(entry) & 0xF0000000u) != 0u) {
            nm::ref<s32>(entry + 8u) = 0;
            nm::ref<s32>(entry + 0u) = 0;
        }
        entry += 0xCu;
    }
    req.text() = 0;
    req.style_s16() = 0;
}

// func_800DD634 (request_string)
// Request an on-screen string sprite; the text pointer is tagged (top nibble 0xC) as a raw string.
void ui_request_string(s32 text, s32 x, s32 y, s32 key, s32 flags) {
    native::hooks_sprite_request(static_cast<s32>((static_cast<u32>(text) & 0x0FFFFFFFu) | 0xC0000000u), x, y, key, flags);
}

// func_800DD670 (draw_text_id)
// Draw the text with id `text_id` into a display list, advancing the list pointer. Returns the
// picture produced by the styled-text renderer.
s32 ui_draw_text_id(P<s32> display_list, s32 text_id, s32 style) {
    u32 gfx = static_cast<u32>(*display_list);
    const s32 str = native::story_card_text(text_id);
    const s32 pic = native::caa_draw_styled_text_dl(gfx, str, style);
    *display_list = static_cast<s32>(gfx);
    return pic;
}

// func_800DD6C4 (text_id_picture)
// Menu text picture for a text id.
s32 ui_text_id_picture(s32 text_id, s32 style) {
    const s32 str = native::story_card_text(text_id);
    return native::tfs_menu_text_picture(str, style);
}

// func_800DD6F4 (text_bank_string)
// String `index` from a text bank file (offset table at the start of the file), or the shared
// empty string if the bank has no picture loaded.
s32 ui_text_bank_string(s32 file, s32 index) {
    const u32 pic = static_cast<u32>(native::tfs_menu_text_picture(file, 0));
    if (pic != 0u) {
        return static_cast<s32>(pic + static_cast<u16>(nm::ptr<u16>(pic)[index]));
    }
    return static_cast<s32>(nm::addr::front_end_empty_text);
}

// func_800DD7E8 (copy_text_string)
// Copy the string for a text id into `destination`; returns the copy routine's result pointer.
s32 ui_copy_text_string(s32 destination, s32 text_id) {
    const s32 str = native::story_card_text(text_id);
    return static_cast<s32>(native::str_copy(P<u8>(static_cast<u32>(destination)), P<u8>(static_cast<u32>(str))).a);
}

// func_800DDA6C (show_hud_count_message)
// Show the HUD count message when the count value differs from the one last shown.
void ui_show_hud_count_message(void) {
    const s16 val = nm::hud_count_value();
    if (val != nm::hud_count_shown()) {
        nm::hud_count_shown() = val;
        ui_show_hud_message(static_cast<s32>(nm::addr::hud_count_message_script));
        nm::hud_count_message_frames() = 0;
    }
}

// func_800DDAB4 (tick_hud_count_message)
// While the count message is active, count its frames; once another message has replaced it,
// end the count message and re-enable the HUD panels.
void ui_tick_hud_count_message(void) {
    const s16 frames = nm::hud_count_message_frames();
    if (frames >= 0) {
        nm::hud_count_message_frames() = static_cast<s16>(frames + 1);
        if (nm::hud_message() != static_cast<s32>(nm::addr::hud_count_message_script)) {
            nm::hud_count_message_frames() = -1;
            nm::hud_count_message_pending() = 0;
            nm::hud_panels_enabled() = 1;
        }
    }
}

// Direct-DL helper for fill_screen_with_colour advancing dl in place.
void ui_fill_screen_with_colour_dl(u32& dl, s32 red, s32 green, s32 blue, u8 alpha) {
    u32 gfx = dl;
    const auto cmd0 = nm::view::GfxView(gfx);
    cmd0.w0_u() = 0xE7000000u;
    cmd0.w1_u() = 0u;
    const auto cmd1 = nm::view::GfxView(gfx + nm::consts::RecordSize::kGfx);
    cmd1.w0_u() = 0xFCFFFFFFu;
    cmd1.w1_u() = 0xFFFDF6FBu;
    const auto cmd2 = nm::view::GfxView(gfx + 2u * nm::consts::RecordSize::kGfx);
    cmd2.w0_u() = 0xFA000000u;
    cmd2.w1_u() =
        (static_cast<u32>(red) << 24) |
        ((static_cast<u32>(green) & 0xFFu) << 16) |
        ((static_cast<u32>(blue) & 0xFFu) << 8) |
        static_cast<u32>(alpha);
    gfx += 3u * nm::consts::RecordSize::kGfx;
    native::hfs_draw_screen_rectangle_dl(gfx, 0, 0, 0x1DF, 0xEF);
    dl = gfx;
}

// func_800DDFA4 (fill_screen_with_colour)
// Emit display-list commands that fill the whole 480x240 screen with a primitive colour.
void ui_fill_screen_with_colour(P<P<void>> display_list,
                                s32 red, s32 green, s32 blue, u8 alpha) {
    u32 dl = *P<u32>(display_list.a);
    ui_fill_screen_with_colour_dl(dl, red, green, blue, alpha);
    *display_list = P<void>(dl);
}

// func_800DE8F8 (set_quad_colour_from_table)
// Colour all four vertices of a quad from entry `colour` of the tint quad colour table.
void ui_set_quad_colour_from_table(s32 points, s32 colour) {
    const u32 off = static_cast<u32>(colour * 4);
    const u8 r_word = static_cast<u8>(static_cast<s32>(nm::ref<s32>(nm::addr::tint_quad_colours + off)));
    const auto tc = nm::view::ColourRgba8View(nm::addr::tint_quad_colours + off);
    const u8 g = tc.g();
    const u8 b = tc.b();
    u32 vtx_addr = static_cast<u32>(points);
    for (u32 i = 0; i < 4u; ++i) {
        const auto v = nm::view::VertexView(vtx_addr);
        v.r() = g;
        v.g() = b;
        v.b() = r_word;
        vtx_addr += nm::consts::RecordSize::kVertex;
    }
}

// func_800DF28C (find_sprite_cache_entry)
// Find the sprite cache entry holding `file`. Returns its address, or 0 if not cached.
s32 ui_find_sprite_cache_entry(s32 file) {
    for (u32 i = 0; i < 0x80u; ++i) {
        const auto entry = nm::view::SpriteCacheEntryView(kAddrSpriteCache + i * 0x10u);
        if (entry.file() == file) {
            return static_cast<s32>(entry.addr());
        }
    }
    return 0;
}

// func_800DF4D0 (menu_string_picture)
// Menu text picture for a raw string pointer (tagged with 0xC0000000).
s32 ui_menu_string_picture(s32 text, s32 style) {
    return native::tfs_menu_text_picture(static_cast<s32>(static_cast<u32>(text) | 0xC0000000u), style);
}

// func_800DF570 (free_sprite_entry)
// Free one sprite cache entry: file entries free their picture unless flagged as borrowed,
// text entries (negative file) free their text texture. The entry is then marked empty.
void ui_free_sprite_entry(P<void> entry) {
    const auto ent = nm::view::SpriteCacheEntryView(entry);
    const s32 file = ent.file();
    const P<void> pic = ent.picture();
    const s32 flags = ent.flags();
    if (file >= 0) {
        if ((flags & 1) == 0) {
            native::mem_heap_free(pic);
        }
    } else {
        native::awa_free_text_texture(static_cast<s32>(pic.a));
    }
    ent.file() = -1;
    ent.flags() = 0;
    ent.picture() = P<void>(0u);
}

// func_800DF5DC (release_sprite_file)
// Evict a file from the sprite cache if it is present.
void ui_release_sprite_file(s32 file) {
    const s32 entry = ui_find_sprite_cache_entry(file);
    if (entry != 0) {
        ui_free_sprite_entry(P<void>(static_cast<u32>(entry)));
    }
}

// func_800DF608 (free_sprite_cache)
// Empty the whole sprite cache; optionally also free the versus tile and streamed picture buffers.
void ui_free_sprite_cache(s32 free_buffers) {
    for (u32 i = 0; i < 0x80u; ++i) {
        const auto entry = nm::view::SpriteCacheEntryView(kAddrSpriteCache + i * 0x10u);
        if (entry.file() != -1) {
            ui_free_sprite_entry(entry.ptr());
        }
    }
    if (free_buffers != 0) {
        native::mem_heap_free(P<void>(static_cast<u32>(nm::vs_tile_buffer())));
        native::mem_heap_free(P<void>(static_cast<u32>(nm::streamed_picture_buffer())));
    }
}

// func_800E1454 (set_hud_count)
// Set the HUD count (only kind 9 is handled): positive values show the count message, others
// reset the shown value.
void ui_set_hud_count(s32 kind, s32 value) {
    if (static_cast<s16>(kind) == 9) {
        nm::hud_count_value() = static_cast<s16>(value);
        if ((value << 16) > 0) {
            ui_show_hud_count_message();
        } else {
            nm::hud_count_shown() = -1;
        }
    }
}

// func_800E5750 (fade_in_overlay_quad)
// Raise the overlay quad's fade level by `step` (capped at 0xFF), update its fill colour and
// make it visible. Returns 0 once fully faded in, 1 while still fading.
s32 ui_fade_in_overlay_quad(s32 red, s32 green, s32 blue, s32 step) {
    const s16 level = nm::overlay_quad_level();
    if (level >= 0xFF) return 0;
    s16 next = static_cast<s16>(level + (step & 0xFF));
    if (next >= 0x100) next = 0xFF;
    nm::overlay_quad_level() = next;

    native::agm_set_bone_screen_fill(static_cast<s32>(nm::addr::overlay_quad_bone), red & 0xFF, green & 0xFF, blue & 0xFF, static_cast<s32>(nm::overlay_quad_alpha()));
    const auto obj = nm::view::DrawObjectView(nm::overlay_quad_draw_object());
    obj.flags() = obj.flags() & ~static_cast<s32>(nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
    return 1;
}

// func_800E57F8 (fade_out_overlay_quad)
// Lower the overlay quad's fade level by `step`; hides the quad and returns 0 when it reaches zero.
s32 ui_fade_out_overlay_quad(s32 red, s32 green, s32 blue, s32 step) {
    const s16 level = nm::overlay_quad_level();
    const s32 s = step & 0xFF;
    if (s >= level) {
        const auto obj = nm::view::DrawObjectView(nm::overlay_quad_draw_object());
        nm::overlay_quad_level() = 0;
        obj.flags() = obj.flags() | static_cast<s32>(nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
        return 0;
    }
    const s32 next = level - s;
    nm::overlay_quad_level() = static_cast<s16>(next);
    native::agm_set_bone_screen_fill(static_cast<s32>(nm::addr::overlay_quad_bone), red & 0xFF, green & 0xFF, blue & 0xFF, next & 0xFF);
    return 1;
}

// func_800EA5D0 (reveal_text_page)
// Reveal all lines of a text page.
void ui_reveal_text_page(s32 text) {
    native::pmc_reveal_text_lines(text, 0, 0);
}

// func_800EF760 (scene_text_or_empty)
// Look up scene text through the loaded story text bank, or return the empty string if none.
s32 ui_scene_text_or_empty(s32 text) {
    if (nm::story_text_bank() >= 0) {
        return native::story_scene_text(text);
    }
    return static_cast<s32>(nm::addr::story_empty_text);
}

// func_800F11E0 (draw_text_at_alpha)
// Draw text at (x, y) at full alpha into a display list, advancing the list pointer.
void ui_draw_text_at_alpha(P<s32> display_list,
                           s32 text, s32 x, s32 y, u16 style, u16 flags) {
    u32 dl = static_cast<u32>(*display_list);
    native::ama_draw_text_at_dl(dl, text, static_cast<s32>(static_cast<s16>(x)), static_cast<s32>(static_cast<s16>(y)), 0xFF, static_cast<s32>(style), static_cast<s32>(flags));
    *display_list = static_cast<s32>(dl);
}

// static_5_8010747C (add_env_color_command)
// Append a set-environment-colour command at the display-list cursor held in register v1 and
// store the advanced cursor in the menu display list pointer.
void ui_add_env_color_command(recomp_context* ctx, s32 color) {
    const u32 cursor = static_cast<u32>(ctx->r3);
    nm::menu_display_list() = P<void>(cursor + nm::consts::RecordSize::kGfx);
    const auto cmd = nm::view::GfxView(cursor);
    cmd.w0_u() = nm::consts::Gbi::kSetEnvColor;
    cmd.w1() = color;
}

// func_80108910 (step_fade_down)
// Step the scene fade toward zero; the step grows by 2 each frame so the fade accelerates.
void ui_step_fade_down(void) {
    const s32 val = nm::scene_fade_value();
    if (val != 0) {
        const s32 step = nm::fade_step();
        const s32 next = val - step;
        nm::scene_fade_value() = (next <= 0) ? 0 : next;
        nm::fade_step() = step + 2;
    }
}

// func_80108954 (start_fade_from_full)
// Start a scene fade from full (0xFF) with the initial step of 1.
void ui_start_fade_from_full(void) {
    nm::scene_fade_value() = 0xFF;
    nm::fade_step() = 1;
}

// func_8010CC10 (scene_text_string)
// Address of string `index` in the loaded scene text bank.
s32 ui_scene_text_string(s32 index) {
    return static_cast<s32>(static_cast<u16>(nm::ptr<u16>(nm::addr::scene_text_bank)[index]) + nm::addr::scene_text_bank);
}

// func_8010CCC8 (load_story_text_bank)
// Load the scene text bank file for a championship and remember which one is loaded.
void ui_load_story_text_bank(s32 championship) {
    const u16 file = nm::ref<u16>(nm::addr::championship_scene_text_files + static_cast<u32>(championship * 6));
    native::files_read_native(static_cast<s32>(file), static_cast<s32>(nm::addr::scene_text_bank));
    nm::story_text_bank() = static_cast<s16>(championship);
}

// func_8010CE3C (step_fade_down_b)
// Second fade stepper: same accelerating fade, using its own step variable.
void ui_step_fade_down_b(void) {
    const s32 val = nm::scene_fade_value();
    if (val != 0) {
        const s32 step = nm::fade_step_b();
        const s32 next = val - step;
        nm::scene_fade_value() = (next <= 0) ? 0 : next;
        nm::fade_step_b() = step + 2;
    }
}

// func_8010CE80 (start_fade_from_full_b)
// Start the second fade from full with a step of 1.
void ui_start_fade_from_full_b(void) {
    nm::scene_fade_value() = 0xFF;
    nm::fade_step_b() = 1;
}

// func_80112C34 (text_for_code)
// Text for a menu code: codes below 0xF0 give the empty string, others map to a text id.
s32 ui_text_for_code(s32 code) {
    if (code < 0xF0) {
        return static_cast<s32>(nm::addr::menu_empty_text);
    }
    return native::story_card_text(code + 0xF0BF);
}

// func_80113540 (text_width_plain)
// Measure a string with the plain style and return its pixel width.
s32 ui_text_width_plain(s32 text) {
    return native::gcf_measure_text_stride_native(text, 0);
}

// func_80113584 (text_grid_buffer)
// Address of the text grid line buffer.
s32 ui_text_grid_buffer(void) {
    return static_cast<s32>(nm::addr::text_grid_lines);
}

// func_8011BD60 (write_grey_prim_colour)
// Write a set-primitive-colour command with a grey level and alpha.
void ui_write_grey_prim_colour(P<void> cmd, s32 level, s32 alpha) {
    const u32 g = static_cast<u32>(level) & 0xFFu;
    const auto gfx = nm::view::GfxView(cmd);
    gfx.w0_u() = 0xFA000000u;
    gfx.w1_u() = (g << 24) | (g << 16) | (g << 8) | (static_cast<u32>(alpha) & 0xFFu);
}

// func_8011BD90 (write_prim_colour)
// Write a set-primitive-colour command with separate R, G, B and alpha.
void ui_write_prim_colour(P<void> cmd, s32 r, s32 g, s32 b, u8 a) {
    const auto gfx = nm::view::GfxView(cmd);
    gfx.w0_u() = 0xFA000000u;
    gfx.w1_u() =
        (static_cast<u32>(r) << 24) |
        ((static_cast<u32>(g) & 0xFFu) << 16) |
        ((static_cast<u32>(b) & 0xFFu) << 8) |
        static_cast<u32>(a);
}

// func_8011BF68_ovl_c (init_sprite_rect)
// Initialise a sprite vertex: screen position, z = 0, and texture coordinates in 10.5 fixed point.
void ui_init_sprite_rect(P<void> rect, s32 x, s32 y, s32 tex_s, s32 tex_t) {
    const auto v = nm::view::VertexView(rect.a);
    v.x() = static_cast<s16>(x);
    v.y() = static_cast<s16>(y);
    v.z() = 0;
    v.s() = static_cast<s16>(tex_s << 5);
    v.t() = static_cast<s16>(tex_t << 5);
}

// func_80127108 (two_digit_number_string)
// Address of the preformatted two-digit string for `number` (3 bytes per entry).
s32 ui_two_digit_number_string(s32 number) {
    return static_cast<s32>(nm::addr::two_digit_number_strings + static_cast<u32>(number * 3));
}

// func_80127880 (profile_choice_text_id)
// Text id for a profile choice: kinds 2 and 3 map directly from the index, other kinds go
// through the profile choice row table.
u32 ui_profile_choice_text_id(s32 kind, s32 index) {
    if (kind == 2) return static_cast<u32>(index + 0xF1FC);
    if (kind == 3) return static_cast<u32>(index + 0xF23C);
    const u8 row = nm::ptr<u8>(nm::addr::profile_choice_rows)[index];
    return static_cast<u32>(static_cast<u16>(nm::ref<u16>(nm::addr::profile_choice_text_ids + static_cast<u32>(row) * 0xCu)));
}

// func_801278B0 (listed_choice_text_id)
// Text id for a listed profile choice via the row table.
u32 ui_listed_choice_text_id(s32 index) {
    const u8 row = nm::ptr<u8>(nm::addr::profile_choice_rows)[index];
    return static_cast<u32>(static_cast<u16>(nm::ref<u16>(nm::addr::profile_choice_text_ids + static_cast<u32>(row) * 0xCu)));
}

// func_801293BC (move_icon_string)
// Icon string for a move, chosen from its flag bits (0x80, 0x200, or blank).
s32 ui_move_icon_string(P<void> move) {
    const s32 flags = nm::ref<s32>(move.a + 4u);
    if ((flags & 0x80) != 0) return static_cast<s32>(nm::addr::move_icon_text_bg);
    if ((flags & 0x200) != 0) return static_cast<s32>(nm::addr::move_icon_text_gh);
    return static_cast<s32>(nm::addr::move_icon_text_blank);
}

// func_80141AFC (colour_table_index)
// Index of `value` in the 48-entry colour table (0 if not present).
s32 ui_colour_table_index(s32 value) {
    const auto table = nm::ptr<u8>(nm::addr::colour_table);
    for (s32 i = 0; i < 0x30; ++i) {
        if (static_cast<s32>(static_cast<u8>(table[i])) == value) {
            return i;
        }
    }
    return 0;
}

// func_80141ECC (copy_edited_part_colours_to_model)
// Fetch the edited colours of an appearance part and apply them to the preview model.
void ui_copy_edited_part_colours_to_model(s32 part) {
    u8 cols[4] = { 0u, 0u, 0u, 0u };
    if (part == 0xD) {
        const s32 ed = native::mn_looks_part_entry(0xD, nm::ref<s32>(nm::addr::editor_looks));
        cols[1] = nm::view::PartColourPairView(ed).col_b();
        const s32 e0 = native::mn_looks_part_entry(0, nm::ref<s32>(nm::addr::editor_looks));
        cols[0] = nm::view::CharPairView(e0).c1();
    } else if (part == 0) {
        const s32 e0 = native::mn_looks_part_entry(0, nm::ref<s32>(nm::addr::editor_looks));
        cols[0] = nm::view::CharPairView(e0).c1();
    } else if (part >= 0xF && part < 0x11) {
        const s32 ed = native::mn_looks_part_entry(0xD, nm::ref<s32>(nm::addr::editor_looks));
        cols[0] = nm::view::PartColourPairView(ed).col_a();
    } else {
        const s32 e = native::mn_looks_part_entry(part, nm::ref<s32>(nm::addr::editor_looks));
        cols[0] = static_cast<u8>(native::ui_colour_table_index(static_cast<s32>(nm::view::S8Off12View(e).b1())));
        cols[1] = static_cast<u8>(native::ui_colour_table_index(static_cast<s32>(nm::view::S8Off12View(e).b2())));
    }
    const u8 kind = *P<u8>(nm::addr::parts_page_part_kind + static_cast<u32>(part * 0xA));
    if (kind == 0xFFu) {
        return;
    }
    const s32 looks = native::util_actor_looks(0);
    const s32 part2 = (kind == 0x41u) ? 0 : ((kind == 0x81u) ? 0xD : part);
    s32 entry = native::mn_looks_part_entry(part2, looks);
    const s32 cnt = *P<s8>(nm::addr::parts_page_part_colour_count + static_cast<u32>(part * 0xA));
    s32 col_idx = 0;
    for (s32 i = 0; i < cnt; ++i) {
        if (i == 2) {
            entry = nm_arg<s32>(native::mn_looks_part_entry(0x11, native::util_actor_looks(0)));
        }
        if (((0xF >> (i & 31)) & 1) != 0) {
            const u8 c = cols[col_idx++];
            *P<u8>(static_cast<u32>(entry + (i & 1) + 1)) = *P<u8>(nm::addr::colour_table + static_cast<u32>(c));
        }
    }
}

// func_801426D8 (apply_part_row_colours)
// Apply a menu row's colour bytes to the model part named by the row's label index.
void ui_apply_part_row_colours(P<void> row) {
    native::sls_set_model_part_colours(static_cast<s32>(nm::view::MenuRowView(row).label_index()), static_cast<s32>(// MenuRow::label_index
        static_cast<s32>(nm::view::MenuRowView(row).kind_data())), P<u8>(// MenuRow::kind_data
        static_cast<s32>(row.a + 0x74u)));
}

} // namespace native
