// native_rom_search_loops_save.cpp -- Clean native C++ search/lookup loops,
// audio channel/envelope helpers, Flash/Controller Pak/Transfer Pak I/O,
// AI targeting/planning helpers, editor/HUD/widget utilities, and wrestler state
// helpers (Batch 91: 80 functions, prefix: sls_).

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <span>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "nm_globals.h"
#include <algorithm>
#include <cstdio>
#include "native_direct_call.h"
#include "native_logic_settings.h"
#include "native_belts.h"
#include "native_roster.h"

namespace recomp {
void do_rom_read(uint8_t* rdram, gpr ram_address, uint32_t physical_addr, size_t num_bytes);
std::span<const uint8_t> get_rom();
}

extern "C" {
bool wcw_try_swap_overlay(uint32_t rom_off, int32_t ram_addr);
void osCartRomInit_recomp(uint8_t* rdram, recomp_context* ctx);
void osCreateMesgQueue_recomp(uint8_t* rdram, recomp_context* ctx);
void osEPiStartDma_recomp(uint8_t* rdram, recomp_context* ctx);
void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);

void func_800DEDE0(uint8_t* rdram, recomp_context* ctx); // update_hud_panels
void func_800EC990(uint8_t* rdram, recomp_context* ctx); // add_hit_stat
}

bool arcade_arenas_no_crowd();

namespace native {

// func_8000A690 (find_superstar_record)
// Returns the entrant list index (of 0x65) whose id and costume match; returns 0 if none does.
s32 sls_find_superstar_record(s32 id, s32 costume) {
    for (s32 index = 0; index < 0x65; ++index) {
        if (*P<u16>(nm::addr::entrant_ids + (u32)(index * 2)) == id &&
            *P<u8>(nm::addr::entrant_costumes + (u32)index) == costume) {
            return index;
        }
    }
    return 0;
}

// func_80028AFC (start_channel_envelope)
// Starts a sound channel's envelope for a new note: works out the release time (from the hold time,
// the release gap before the note end, or "never" for a held note) and resets the envelope to its first stage.
void sls_start_channel_envelope(P<void> channel) {
    if (static_cast<u16>(nm::view::SoundChannelView(channel).note_length()) != 0x7FFFu) {
        s32 hold_time = static_cast<u16>(nm::view::SoundChannelView(channel).hold_time());
        if (hold_time != 0) {
            nm::view::SoundChannelView(channel).release_time() = nm::view::SoundChannelView(channel).note_start() + (hold_time << 8);
        } else {
            nm::view::SoundChannelView(channel).release_time() = nm::view::SoundChannelView(channel).note_end() - ((s32)static_cast<u16>(nm::view::SoundChannelView(channel).release_gap()) << 8);
        }
    } else {
        nm::view::SoundChannelView(channel).release_time() = nm::view::SoundChannelView(channel).note_start() + 0x7FFFFFFF;
    }
    u8 env_start = nm::view::SoundChannelView(channel).envelope_start();
    u8 env_scale = nm::view::SoundChannelView(channel).envelope_time_scale();
    nm::view::SoundChannelView(channel).envelope_stage() = 1;
    nm::view::SoundChannelView(channel).envelope_level() = env_start;
    nm::view::SoundChannelView(channel).envelope_counter() = env_scale;
}

// func_80008228 (wide_character_index)
// Looks up a two-byte character in the wide character table; returns its byte offset in the table, or -1.
s32 sls_wide_character_index(P<void> c) {
    u32 entry_at = nm::addr::wide_character_table;
    s32 result = 0;
    s32 c1 = nm::view::CharPairView(c).c1();
    for (;;) {
        if (c1 == nm::view::CharPairView(entry_at).c1() && *P<u8>(c) == *P<u8>(entry_at)) {
            return result;
        }
        entry_at += 2;
        result += 2;
        if (*P<u8>(entry_at) == 0) {
            return -1;
        }
    }
}

// func_801293F4 (move_damage_grade)
// Returns the grade string for a move's damage: grade 5 for zero damage, otherwise grade 0 for 36 or
// more, one grade lower for every 10 points below that, down to grade 4.
s32 sls_move_damage_grade(s32 damage) {
    s32 grade = 0;
    if (damage == 0) {
        grade = 5;
    } else {
        s32 threshold = 0x24;
        while (damage < threshold && grade < 4) {
            grade += 1;
            threshold -= 0xA;
        }
    }
    return *P<s32>(nm::addr::move_damage_grade_strings + (u32)(grade * 4));
}

// func_8013105C (next_bracket_match_with_entrants)
// Steps from the current bracket match (forwards or backwards by the sign of `step`, wrapping within
// the 10 matches) to the next one that has both entrants set. Returns -1 when step is 0.
s32 sls_next_bracket_match_with_entrants(s32 step) {
    if (step == 0) {
        return -1;
    }
    s32 match = nm::bracket_match();
    s32 result = -1;
    do {
        s32 match_offset;
        do {
            if (step >= 0) {
                s32 next_match = match + 1;
                match = next_match & -(next_match < 0xA);
            } else {
                match -= 1;
                if (match < 0) {
                    match = 9;
                }
            }
            match_offset = match * 8;
        } while (*P<s8>(nm::addr::bracket_match_entrant_a + (u32)match_offset) < 0);
        result = match;
    } while (*P<s8>(nm::addr::bracket_match_entrant_b + (u32)(result * 8)) < 0);
    return result;
}

// func_800ECC00 (story_chapter_of_node)
// Finds which chapter of the current championship's story contains `node`; returns chapter * 16 +
// offset within the chapter, or 0xFF if the node is in none.
s32 sls_story_chapter_of_node(s32 node) {
    u32 entry_at = nm::addr::story_chapter_starts + (u32)(nm::story_championship() * 0x1C);
    for (s32 i = 0; i < 0xA; ++i, entry_at += 2) {
        s32 h0 = *P<u16>(entry_at);
        s32 h2 = nm::view::SceneTextRecView(entry_at).w2();
        if (h0 == h2) {
            break;
        }
        if (node < h2 && node >= h0) {
            return (i * 0x10) | (node - h0);
        }
    }
    return 0xFF;
}

// func_800EE0B8 (anyone_in_door_shove)
// Returns 1 if any wrestler is in state 0xD0, or in state 0xBE at phase 0 (man count comes in register gp).
s32 sls_anyone_in_door_shove(void) {
    s32 count = nm_slot_count();
    u32 offset = 0;
    for (s32 i = 0; i < count; ++i, offset += 0x358u) {
        u32 w = nm::addr::wrestler_records + offset;
        if (static_cast<s16>(nm::view::WrestlerView(w).superstar()) == -1) {
            continue;
        }
        s32 st = nm::view::WrestlerView(w).state();
        if (st == 0xD0) {
            return 1;
        }
        if (st == 0xBE && nm::view::WrestlerView(w).phase() == 0) {
            return 1;
        }
    }
    return 0;
}

// func_8001749C (keep_ambient_sound_playing)
// Keeps the ambient crowd loop (sound 0x57) playing at the level for the camera's area, starting it
// (and clearing the sound handle table) if it is not playing.
// Empty arenas (e.g. Halftime Heat, arcade_arenas_no_crowd() == true) have no audience, so stop/skip 0x57.
void sls_keep_ambient_sound_playing(void) {
    if (::arcade_arenas_no_crowd()) {
        s32 handle = nm::ambient_sound_handle();
        if (handle != 0) {
            native::brc_stop_sound_over(handle, 2);
            nm::ambient_sound_handle() = 0;
        }
        return;
    }
    s32 area = nm::camera_area();
    s32 wanted_level = (area < 0x14) ? 0x80 : ((-(area == 0x14) & 0x70) | 0x50);
    s32 handle = nm::ambient_sound_handle();
    if (handle != 0) {
        if (wanted_level != nm::ambient_sound_level()) {
            native::chs_set_sound_volume(handle, wanted_level);
            nm::ambient_sound_level() = (s16)wanted_level;
        }
    }
    if (nm::ambient_sound_handle() == 0) {
        nm::ambient_sound_handle() = native::aud_play_sound(0x57, wanted_level, 0x80, 1, -1);
        for (u32 i = 0; i < 0xB5u; ++i) {
            *P<s32>(nm::addr::sound_handles + i * 4u) = 0;
        }
    }
}

// func_800EEB0C (story_choice_condition)
// Checks the current story node's choice condition (bits 0xF0 of its flags select choice 0-3):
// returns -1 if the scene choice made matches, else 0.
s32 sls_story_choice_condition(void) {
    u32 node = (u32)nm::story_node_now();
    s32 req = nm::view::StoryNodeFlagsView(node).word_10() & 0xF0;
    s32 expected;
    if (req == 0x10) {
        expected = 0;
    } else if (req == 0x20) {
        expected = 1;
    } else if (req == 0x30) {
        expected = 2;
    } else if (req == 0x40) {
        expected = 3;
    } else {
        return 0;
    }
    return ((u32)nm::scene_choice() == (u32)expected) ? -1 : 0;
}

// func_801073EC (set_select_player_colour)
// Appends an environment colour command for the selecting player's colour: controllers 1-3 on screens
// 0x1A/0x1B have their own colours, everything else uses the first player's red.
void sls_set_select_player_colour(s32 screen) {
    s32 controller = 0;
    if ((u32)(screen - 0x1A) < 2u) {
        controller = nm::front_end_controller();
    }
    s32 colour;
    if (controller == 1) {
        colour = 0x007FFFFF;
    } else if (controller == 2) {
        colour = (s32)0xFFFF00FFu;
    } else if (controller == 3) {
        colour = 0x00FF00FF;
    } else {
        colour = (s32)0xFF0000FFu;
    }
    u32 gfx = (u32)nm::ref<s32>(nm::addr::menu_display_list);
    nm::ref<s32>(nm::addr::menu_display_list) = (s32)(gfx + 8u);
    nm::view::GfxView(gfx).w0() = (s32)0xFB000000u;
    nm::view::GfxView(gfx).w1() = colour;
}

// func_80121BD0 (select_cursor_glide)
// Glides and scales the select cursor widget (0x37) to its position for player `which`; the paired
// select modes 4 and 5 use two rows, other modes one.
void sls_select_cursor_glide(s32 which) {
    s32 mode = nm::select_mode();
    s32 low = which & 0xFF;
    f32 target_y = 0.0f;
    bool run = false;
    if ((u32)(mode - 4) < 2u) {
        if (low == 0) {
            target_y = 70.0f;
            run = true;
        } else if (low == 1) {
            target_y = 140.0f;
            run = true;
        }
    } else if (low == 0) {
        target_y = 120.0f;
        run = true;
    }
    if (run) {
        native::gwm_widget_glide_to(1, 0x37, 5, 260.0f, target_y, 1);
        native::gwm_widget_scale_to(1, 0x37, 5, 2.0f, 2.0f, 1);
        native::gwm_menu_widget_command(1, 0x37, 0xF, 0xF, 0, 1);
    }
}

// func_800DD520 (text_item_for_text)
// Returns the text item slot for `text`, reusing its existing slot or claiming a free one of 64,
// and sets its position and style. Returns 0 if all slots are taken.
s32 sls_text_item_for_text(s32 text, s32 x, s32 y, s32 arg3) {
    u32 base = (u32)nm::text_items();
    u32 item = 0;
    bool found = false;
    for (s32 i = 0; i < 0x40; ++i) {
        u32 cur = base + (u32)(i * 0x14);
        if (nm::view::TextItemNodeView(cur).text() == text) {
            item = cur;
            found = true;
            break;
        }
    }
    if (!found) {
        for (s32 j = 0; j < 0x40; ++j) {
            u32 cur = base + (u32)(j * 0x14);
            if (nm::view::TextItemNodeView(cur).text() == 0) {
                item = cur;
                nm::view::TextItemNodeView(item).text() = text;
                found = true;
                break;
            }
        }
    }
    if (!found) {
        return 0;
    }
    nm::view::TextItemNodeView(item).style() = arg3;
    nm::view::TextItemNodeView(item).x() = (s16)x;
    nm::view::TextItemNodeView(item).y() = (s16)y;
    return (s32)item;
}

// Native-struct overload of sls_find_small_font_glyph (no RDRAM scratch cell needed).
nm::GlyphCell sls_find_small_font_glyph_native(s32 character) {
    u8 ch = (u8)(character & 0xFF);
    s32 row = 0;
    s32 col = 0;
    bool found = false;
    for (s32 r = 0; r < 7; ++r) {
        u32 p = nm::addr::small_font_layout + (u32)(r * 0x11);
        for (s32 c = 0; ; ++c) {
            u8 v = *P<u8>(p + (u32)c);
            if (v == 0) {
                break;
            }
            if (v == ch) {
                row = r;
                col = c;
                found = true;
                break;
            }
        }
        if (found) {
            break;
        }
    }
    return { row, col };
}

// func_8014457C (find_small_font_glyph)
// Finds a character in the small font layout (7 rows) and writes its row and column to `out`
// (0, 0 if absent). Returns out.
P<void> sls_find_small_font_glyph(P<void> out, s32 character) {
    const nm::GlyphCell cell = sls_find_small_font_glyph_native(character);
    nm::view::Span2iView(out).start() = cell.row;
    nm::view::Span2iView(out).end() = cell.col;
    return out;
}

// Native-struct overload of sls_find_big_font_glyph (no RDRAM scratch cell needed).
nm::GlyphCell sls_find_big_font_glyph_native(s32 character) {
    u8 ch = (u8)(character & 0xFF);
    s32 row = 0;
    s32 col = 0;
    bool found = false;
    for (s32 r = 0; r < 0x16; ++r) {
        u32 p = nm::addr::big_font_layout + (u32)(r * 6);
        for (s32 c = 0; ; ++c) {
            u8 v = *P<u8>(p + (u32)c);
            if (v == 0) {
                break;
            }
            if (v == ch) {
                row = r;
                col = c;
                found = true;
                break;
            }
        }
        if (found) {
            break;
        }
    }
    return { row, col };
}

// func_8014461C (find_big_font_glyph)
// Finds a character in the big font layout (22 rows) and writes its row and column to `out`
// (0, 0 if absent). Returns out.
P<void> sls_find_big_font_glyph(P<void> out, s32 character) {
    const nm::GlyphCell cell = sls_find_big_font_glyph_native(character);
    nm::view::Span2iView(out).start() = cell.row;
    nm::view::Span2iView(out).end() = cell.col;
    return out;
}

// func_8000461C (write_save_block_to_flash)
// Writes one 0x78-byte save block to flash: stages the block with its link to the previous one,
// then tries successive pages, erasing a sector when a page starts one (never within 4 sectors of
// the oldest data). Returns the page written, or -1 on failure.
s32 sls_write_save_block_to_flash(s32 block, s32 previous, s32 oldest) {
    s32 save_image = nm::flash_save_image();
    native::mem_copy_memory(static_cast<s32>(save_image + ((s32)(s16)block * 0x78)), (s32)nm::addr::flash_write_page_data, 0x78);
    nm::flash_write_buffer() = (s16)previous;
    nm::flash_write_page_block() = (s16)block;
    s32 page;
    for (;;) {
        page = native::save_next_flash_write_page();
        s32 page_s16 = (s32)(s16)page;
        if (page_s16 == -1) {
            break;
        }
        if ((page & 0x7F) == 0) {
            s32 dist = (s32)(s16)native::save_flash_sector_distance((s32)(s16)oldest, page_s16);
            if (dist >= 4 || native::save_erase_flash_sector(page_s16) == -1) {
                page = -1;
                break;
            }
        }
        if (native::brc_write_flash_page((page << 0x10) >> 0x10) != -1) {
            break;
        }
    }
    return (s32)(s16)page;
}

// func_80008824 (escape_name_costume)
// Resolves the costume for a name escape code in text: 'P'/'p' escapes use a match slot's costume
// (the current player or a numbered slot), 'C'/'c' escapes use bits 12-13 of a cast name entry.
s32 sls_escape_name_costume(P<void> escape) {
    u8 b0 = nm::view::EffectDefinitionView(escape).kind();
    if (b0 == 0x50u || b0 == 0x70u) {
        u8 b2 = nm::view::EffectDefinitionView(escape).flags();
        s32 slot_offset = (b2 == 0x30u) ? (nm::current_player() * 4) : (((b2 - 0x31) & 3) * 4);
        return *P<s32>(nm::addr::match_slot_costumes + (u32)slot_offset);
    }
    if (b0 == 0x43u || b0 == 0x63u) {
        u8 b2 = nm::view::EffectDefinitionView(escape).flags();
        s32 pick_index = (b2 != 0x30u) ? ((b2 - 0x31) & 7) : 0;
        return ((u16)*P<u16>(nm::addr::text_cast_names + (u32)(pick_index * 2)) >> 0xC) & 3;
    }
    return 0;
}

// func_80104B2C (ai_frames_left_in_target_move)
// CPU helper: when the target is in a move the CPU may react to (situations 8, 0x19, 0x1A) and a skill
// roll succeeds, returns how many frames remain before the target's window opens (never negative).
s32 sls_ai_frames_left_in_target_move(void) {
    u32 ai_record = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    s32 target_sit = nm::view::AiRecordView(ai_record).target_situation();
    if (target_sit != 8 && !(target_sit >= 0x19 && target_sit < 0x1B)) {
        return 0;
    }
    if (native::core_chance_in_1000(nm::view::AiRecordView(ai_record).skill_chance()) == 0) {
        return 0;
    }
    u32 wrestler = (u32)nm::ref<s32>(nm::addr::ai_target_now);
    s32 diff = (s32)nm::view::WrestlerView(wrestler).window_start_frame() - (s32)nm::view::WrestlerView(wrestler).anim_frame();
    return diff & ((s32)~diff >> 31);
}

// func_8011B738 (set_particle_colour)
// Writes a primitive colour command for an effect particle: the light colour brightened by 0x80
// per channel, with alpha fading in below fade level 1 and out above 1.5.
void sls_set_particle_colour(P<void> command, P<void> particle) {
    f64 val = (f64)nm::view::EffectParticleView(particle).fade_level();
    s32 alpha = 0xC4;
    if (val < nm::f64_1_22()) {
        f64 fade = val - nm::f64_0p5_16();
        alpha = (s32)(2.0 * (fade * nm::f64_196()));
    } else if (nm::f64_1p5() < val) {
        f64 fade = nm::f64_0p5_17() - (val - nm::f64_1p5());
        alpha = (s32)(2.0 * (fade * nm::f64_196()));
    }
    u32 rgb[3];
    for (s32 i = 0; i < 3; ++i) {
        s32 v = *P<s16>(nm::addr::light_colour_red + (u32)(i * 2));
        rgb[i] = (v >= 0x80) ? 0xFFu : (u32)(v + 0x80);
    }
    nm::view::GfxView(command).w0() = (s32)0xFA000000u;
    nm::view::GfxView(command).w1() = (s32)(((rgb[0] & 0xFFu) << 24) | ((rgb[1] & 0xFFu) << 16) | ((rgb[2] & 0xFFu) << 8) | ((u32)alpha & 0xFFu));
}

s32 movex_slot_walk_dir(s32 slot, s32 anim_file);

// func_801302E0 (early_in_walk_file)
// Returns 1 if the wrestler is still in the early frames of a walk animation file (files 0x2DE8-0x2E11,
// 0x2E15-0x2E2C, or a custom per-wrestler walk file), using a per-variant frame limit table; 0 otherwise.
s32 sls_early_in_walk_file(P<void> wrestler) {
    s32 anim_file = static_cast<u16>(nm::view::WrestlerView(wrestler).anim_file());
    s32 diff_hi = anim_file - 0x2E15;
    s32 base;
    if ((u32)(anim_file - 0x2DE8) < 0x2Au) {
        base = 0x2DE8;
    } else if ((u32)diff_hi < 0x18u) {
        base = 0x2E15;
    } else {
        const s32 slot = static_cast<s32>(nm::view::WrestlerView(wrestler).slot());
        const s32 custom_dir = native::movex_slot_walk_dir(slot, anim_file);
        if (custom_dir >= 0) {
            const s32 limit = *P<s8>(nm::addr::walk_file_limit_table + static_cast<u32>(custom_dir));
            const s32 frame = nm::view::WrestlerView(wrestler).anim_frame();
            return static_cast<s32>(limit >= frame ? 1 : 0);
        }
        return 0;
    }
    s32 anim_s16 = nm::view::WrestlerView(wrestler).anim_file();
    s32 rel = anim_s16 - base;
    s32 mod6 = rel % 6;
    s32 limit = *P<s8>(nm::addr::walk_file_limit_table + (u32)mod6);
    s32 frame = nm::view::WrestlerView(wrestler).anim_frame();
    return static_cast<s32>(limit >= frame ? 1 : 0);
}

// func_80141C38 (set_edited_part_colours)
// Stores an edited part's colour choices in the editor looks. Parts 0, 0xD and 0xF-0x10 store raw
// values in their own entries; all other parts store two colours looked up in the colour table.
void sls_set_edited_part_colours(s32 part, s32 a, s32 b) {
    if (part == 0xD) {
        s32 looks = nm::ref<s32>(nm::addr::editor_looks);
        s32 e = native::mn_looks_part_entry(0xD, looks);
        nm::view::Bytes4View(e).b2_s() = (s8)b;
        s32 e0 = native::mn_looks_part_entry(0, nm::ref<s32>(nm::addr::editor_looks));
        nm::view::CharPairView(e0).c1_s() = (s8)a;
        return;
    }
    if (part == 0) {
        s32 e0 = native::mn_looks_part_entry(0, nm::ref<s32>(nm::addr::editor_looks));
        nm::view::CharPairView(e0).c1_s() = (s8)a;
        return;
    }
    if (part >= 0xF && part < 0x11) {
        s32 ed = native::mn_looks_part_entry(0xD, nm::ref<s32>(nm::addr::editor_looks));
        nm::view::CharPairView(ed).c1_s() = (s8)a;
        return;
    }
    s32 entry = native::mn_looks_part_entry(part, nm::ref<s32>(nm::addr::editor_looks));
    nm::view::PartColourPairView(entry).col_a() = *P<u8>(nm::addr::colour_table + (u32)a);
    nm::view::PartColourPairView(entry).col_b() = *P<u8>(nm::addr::colour_table + (u32)b);
}

// func_80005034 (open_transfer_pak)
// Opens the Transfer Pak on `channel`: takes the shared lock, initializes the pak, reads the cartridge
// id and checks the connector. Returns 0 on success, with bit 0 set on an I/O error and 4 for a foreign cartridge.
s32 sls_open_transfer_pak(s32 channel) {
    s32 result = 0;
    if (nm::transfer_pak_lock() == 0) {
        nm::transfer_pak_lock() = native::misc_take_shared_lock();
    }
    s32 queue = nm::transfer_pak_lock();
    s32 init_res = native::caa_gb_pak_init(queue, P<void>(nm::addr::gb_pak_pfs), channel);
    nm::transfer_pak_result() = init_res;
    if (init_res == 0) {
        s32 read_res = native::gcf_gb_pak_read_id((s32)nm::addr::gb_pak_pfs, (s32)nm::addr::transfer_pak_cart_id, (s32)nm::addr::transfer_pak_status);
        nm::transfer_pak_result() = read_res;
        if (read_res != 0) {
            return 1;
        }
        if (native::eng_gb_cart_is_ours() != 1) {
            result = 4;
        } else {
            nm::transfer_pak_result() = native::gce_gb_pak_check_connector((s32)nm::addr::gb_pak_pfs, (s32)nm::addr::transfer_pak_status);
        }
    } else {
        native::sh_release_shared_lock();
        nm::transfer_pak_lock() = 0;
    }
    if (nm::transfer_pak_result() != 0) {
        result |= 1;
    }
    return result;
}

// func_800F9D70 (ai_try_attack_on_down_target)
// CPU helper: with the target down long enough and the CPU in position, plans one of three attacks
// on a downed target (kind 0-2) if the wrestler's moveset has it. Returns 1 if a plan was set.
s32 sls_ai_try_attack_on_down_target(s32 kind) {
    s32 chance, kind_bits, plan;
    if (kind == 0) {
        chance = 0x3C;
        kind_bits = 0x4000;
        plan = 0x5C;
    } else if (kind == 1) {
        chance = 0x2D;
        kind_bits = 0x2000;
        plan = 0x5B;
    } else if (kind == 2) {
        chance = 0x1E;
        kind_bits = 0x40000;
        plan = 0x43;
    } else {
        return 0;
    }
    u32 ai = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    if ((nm::view::AiRecordView(ai).place_bits() & 1u) != 0 &&
        nm::view::AiRecordView(ai).target_situation() == 0xF &&
        chance < nm::view::AiRecordView(ai).target_down_time()) {
        u32 w = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
        u32 mi = (u32)static_cast<s32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
        if ((nm::view::MatchInfoView(mi).move_bits() & kind_bits) != 0) {
            native::ai_set_plan(static_cast<s32>(plan));
            return 1;
        }
    }
    return 0;
}

// func_80106C7C (ai_corner_is_free)
// CPU helper: returns 1 if no other wrestler is occupying `corner` (climbing, on the turnbuckle,
// seated or running there). Man count comes in register gp.
s32 sls_ai_corner_is_free(s32 corner) {
    s32 count = nm_slot_count();
    u32 self_w = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    s16 self_slot = nm::view::WrestlerView(self_w).slot();
    u32 w = (u32)nm::first_wrestler();
    for (s32 i = 0; i < count; ++i, w += 0x358u) {
        if (static_cast<s16>(nm::view::WrestlerView(w).superstar()) != -1 &&
            nm::view::WrestlerView(w).slot() != self_slot &&
            nm::view::WrestlerView(w).corner() == corner) {
            s32 st = nm::view::WrestlerView(w).state();
            if (st == 0x18 && nm::view::WrestlerView(w).phase() < 5) {
                return 0;
            }
            if (st == 0xA || st == 0x1C) {
                return 0;
            }
            if ((nm::view::WrestlerView(w).posture() & 8u) != 0) {
                return 0;
            }
            if (st == 3 && (nm::view::WrestlerView(w).run_flags() & 8u) != 0) {
                return 0;
            }
        }
    }
    return 1;
}

// func_801421D8 (step_widget_glide)
// Advances a widget's position glide by one step and finishes it (snapping to the target and clearing
// effect bit 1) once either axis is within a step of the target.
void sls_step_widget_glide(P<void> widget) {
    f32 tx = nm::view::WidgetView(widget).target_x();
    f32 sx = nm::view::WidgetView(widget).step_x();
    f32 sy = nm::view::WidgetView(widget).step_y();
    f32 nx = nm::view::WidgetView(widget).x() + sx;
    f32 ny = nm::view::WidgetView(widget).y() + sy;
    nm::view::WidgetView(widget).x() = nx;
    nm::view::WidgetView(widget).y() = ny;
    f32 dx = tx - nx;
    if (dx < 0.0f) dx = -dx;
    f32 ax = sx < 0.0f ? -sx : sx;
    bool done = (dx < ax);
    if (!done) {
        f32 dy = nm::view::WidgetView(widget).target_y() - ny;
        if (dy < 0.0f) dy = -dy;
        f32 ay = sy < 0.0f ? -sy : sy;
        done = (dy < ay);
    }
    if (done) {
        nm::view::WidgetView(widget).x() = nm::view::WidgetView(widget).target_x();
        nm::view::WidgetView(widget).y() = nm::view::WidgetView(widget).target_y();
        nm::view::WidgetView(widget).effects() &= ~1;
    }
}

// func_801424D4 (step_widget_scale)
// Advances a widget's scale glide by one step and finishes it (snapping to the target and clearing
// effect bit 0x20) once either axis is within a step of the target.
void sls_step_widget_scale(P<void> widget) {
    f32 tx = nm::view::WidgetView(widget).target_scale_x();
    f32 sx = nm::view::WidgetView(widget).scale_step_x();
    f32 sy = nm::view::WidgetView(widget).scale_step_y();
    f32 nx = nm::view::WidgetView(widget).scale_x() + sx;
    f32 ny = nm::view::WidgetView(widget).scale_y() + sy;
    nm::view::WidgetView(widget).scale_x() = nx;
    nm::view::WidgetView(widget).scale_y() = ny;
    f32 dx = tx - nx;
    if (dx < 0.0f) dx = -dx;
    f32 ax = sx < 0.0f ? -sx : sx;
    bool done = (dx < ax);
    if (!done) {
        f32 dy = nm::view::WidgetView(widget).target_scale_y() - ny;
        if (dy < 0.0f) dy = -dy;
        f32 ay = sy < 0.0f ? -sy : sy;
        done = (dy < ay);
    }
    if (done) {
        nm::view::WidgetView(widget).scale_x() = nm::view::WidgetView(widget).target_scale_x();
        nm::view::WidgetView(widget).scale_y() = nm::view::WidgetView(widget).target_scale_y();
        nm::view::WidgetView(widget).effects() &= ~0x20;
    }
}

// Native-argument overload of sls_ease_colour_channels (no RDRAM scratch targets array needed).
void sls_ease_colour_channels_native(s32 r, s32 g, s32 b, s32 step) {
    const s32 targets[3] = { r, g, b };
    for (s32 i = 0; i < 3; ++i) {
        u32 ch_addr = nm::addr::light_colour_red + (u32)(i * 2);
        s32 t = targets[i];
        if (t >= 0) {
            *P<s16>(ch_addr) = (s16)t;
        } else {
            s32 cur = *P<s16>(ch_addr);
            s32 goal = ~t;
            if (cur != goal) {
                if (cur < goal) {
                    s32 next = cur + step;
                    *P<s16>(ch_addr) = (s16)next;
                    if (goal < (s32)(s16)next) {
                        *P<s16>(ch_addr) = (s16)goal;
                    }
                } else {
                    s32 next = cur - step;
                    *P<s16>(ch_addr) = (s16)next;
                    if ((s32)(s16)next < goal) {
                        *P<s16>(ch_addr) = (s16)goal;
                    }
                }
            }
        }
    }
}

// func_8011E274 (ease_colour_channels)
// Moves the three light colour channels towards targets: a non-negative target is set at once, a
// negative one (stored as ~goal) is approached by `step` per call.
void sls_ease_colour_channels(P<s32> targets, s32 step) {
    sls_ease_colour_channels_native(
        *P<s32>(targets + 0u),
        *P<s32>(targets + 4u),
        *P<s32>(targets + 8u),
        step);
}

// func_80140918 (release_widget_picture)
// Releases a widget's picture/palette pair: drops one reference in the 80-entry picture cache,
// freeing the blocks when it reaches zero, and clears the handle.
void sls_release_widget_picture(P<void> handle) {
    s32 pic = static_cast<s32>(P<void>(nm::view::PicturePairView(handle).picture()).a);
    s32 pal = static_cast<s32>(P<void>(nm::view::PicturePairView(handle).palette()).a);
    if (pic == 0 && pal == 0) {
        return;
    }
    u32 rec = nm::addr::widget_picture_cache;
    u32 entry = nm::addr::widget_picture_cache_picture;
    bool found = false;
    for (s32 i = 0; i < 0x50; ++i, rec += 0x10u, entry += 0x10u) {
        if (nm::view::Span2iView(entry).start() == pic && nm::view::Span2iView(entry).end() == pal) {
            found = true;
            break;
        }
    }
    if (found) {
        u8 left = (u8)(*P<u8>(entry - 4) - 1u);
        *P<u8>(entry - 4) = left;
        if (left == 0) {
            native::eng_free_two_blocks((s32)entry);
            native::mem_zero_bytes((s32)rec, 0x10);
        }
    }
    nm::view::PicturePairView(handle).picture() = P<void>(0);
    nm::view::PicturePairView(handle).palette() = P<void>(0);
}

// func_8002762C (stop_all_sounds_over)
// Stops playing sound channels over `frames` frames: bit 0 of `which` selects bank sounds, bit 1
// the others. Channels flagged 1 are stopped at once.
void sls_stop_all_sounds_over(s32 which, s32 frames) {
    s32 fade_frames = (frames == 0) ? 1 : frames;
    s32 count = nm::sound_channel_count();
    u32 ch = (u32)nm::sound_channels();
    for (s32 i = 0; i < count; ++i, ch += 0x13Cu) {
        bool has_bank = (nm::view::SoundChannelView(ch).bank() != 0);
        bool stop_it = has_bank ? ((which & 1) != 0) : ((which & 2) != 0);
        if (stop_it && nm::view::SoundChannelView(ch).script() != 0 && nm::view::SoundChannelView(ch).stop_countdown() == -1) {
            if ((nm::view::SoundChannelView(ch).flags() & 1) == 0) {
                nm::view::SoundChannelView(ch).fade_frames() = fade_frames;
                nm::view::SoundChannelView(ch).stop_countdown() = frames;
            } else {
                nm::view::SoundChannelView(ch).fade_frames() = 1;
                nm::view::SoundChannelView(ch).stop_countdown() = 0;
                nm::view::SoundChannelView(ch).flags() &= ~1;
            }
        }
    }
}

// func_800F6524 (ai_try_turnbuckle_dive_plan)
// CPU helper: decides whether to climb for a turnbuckle dive (plan 0x41). Refused when out of the
// ring, the target is too far out, a tag partner is mid-move, or the target is not near the chosen
// corner; otherwise taken when the target has been down long enough or on a 10% roll.
s32 sls_ai_try_turnbuckle_dive_plan(void) {
    u32 his_man = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(his_man).area_bits() & 4u) != 0) {
        native::ai_set_plan(0);
        return 0;
    }
    u32 target = (u32)nm::ref<s32>(nm::addr::ai_target_now);
    bool blocked_by_control = ((nm::view::WrestlerView(his_man).control_flags() & 0x10u) != 0) &&
                              ((nm::view::WrestlerView(target).area_bits() & 4u) != 0) &&
                              ((nm::match_scene_bits() & 1u) != 0) &&
                              (nm::taking_part_count() < 4);
    if (blocked_by_control || (nm::f64_530() < (f64)nm::ai_target_z())) {
        return 0;
    }
    if ((nm::match_flags() & 0x2000) != 0) {
        u32 partner = (u32)nm::ref<s32>(nm::addr::ai_partner_now);
        s32 ps = nm::view::WrestlerView(partner).state();
        if (ps == 0x42 || ps == 0x44 || ps == 0x46 || ps == 0x48 || ps == 0x4A) {
            return 0;
        }
    }
    u32 ai0 = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    s32 corner_pt = (s32)(nm::addr::corner_points + (u32)(nm::view::AiRecordView(ai0).target_corner() * 0xC));
    f32 dist = native::math_distance_xz((s32)nm::addr::ai_target_x, corner_pt);
    u32 ai = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    u32 lvl = (u32)nm::view::AiRecordView(ai).level_values();
    if ((f64)dist < ((f64)nm::view::LevelMetricRecView(lvl).f58() + nm::f64_50_5()) &&
        (nm::view::AiRecordView(ai).target_down_time() >= 0x3D || native::core_chance_in_1000(0x64) != 0)) {
        native::ai_set_plan(0x41);
        return 1;
    }
    return 0;
}

// func_80107C08 (carried_belt)
// Returns which title belt Superstar id (in that costume) carries to the ring, or -1: a listed belt
// carrier in the title context, otherwise the holder or partner of the title on the line.
s32 sls_carried_belt(s32 id, s32 costume) {
    if (nm::title_on_the_line() < 0) {
        return -1;
    }
    s32 any_carrier = 0;
    if (nm::menu_context() == 8) {
        for (s32 i = 0; i < 4; ++i) {
            s32 title_i = *P<s8>(nm::addr::belt_carrier_titles + (u32)i);
            if (title_i < 0) {
                continue;
            }
            any_carrier = 1;
            if (*P<u16>(nm::addr::belt_carrier_superstars + (u32)(i * 2)) == id &&
                *P<u8>(nm::addr::belt_carrier_costumes + (u32)i) == costume) {
                return title_i;
            }
        }
    }
    if (any_carrier == 0) {
        const s32 totl = nm::title_on_the_line();
        u16 h0_id = 0u, h1_id = 0u;
        u8 h0_cos = 0u, h1_cos = 0u;
        if (native::belts_get_holder(totl, h0_id, h0_cos, h1_id, h1_cos)) {
            if (static_cast<s32>(h0_id) == id && static_cast<s32>(h0_cos) == costume) {
                return totl;
            }
            if (h1_id != 0u && static_cast<s32>(h1_id) == id && static_cast<s32>(h1_cos) == costume) {
                return totl;
            }
        }
    }
    return -1;
}

// func_8010DDCC (set_shown_scene_text)
// Decides whether the scene's question text is shown. For a 0x40 command it shows while the save
// state is between -8 and 0, else nothing. Otherwise nothing shows once the text box state reaches
// 0x808, and the question appears only when both the scene fade and screen fade are at 0.
void sls_set_shown_scene_text(void) {
    s32 cmd = (s32)nm::ref<u16>(nm::addr::scene_waiting_command) & 0xF0;
    if (cmd == 0x40) {
        s32 ok = ((u32)(nm::save_state() + 8) < 9u) ? 1 : 0;
        if (ok != 0) {
            u16 q = nm::scene_question_text();
            nm::scene_text() = q;
        } else {
            nm::scene_text() = 0;
        }
        return;
    }
    s32 not_open = (nm::text_box_state() < 0x808) ? 1 : 0;
    if (not_open == 0) {
        nm::scene_text() = 0;
        return;
    }
    s32 sf = nm::scene_fade_value();
    if (sf == 0) {
        s32 scf = nm::screen_fade();
        if (scf == 0) {
            u16 q = nm::scene_question_text();
            nm::scene_text() = q;
        }
    }
}

// func_8012D314 (preview_actor_slot_ready)
// Move preview: returns 1 when the preview actor has reached the position required for `step`
// (thresholds on its x or z), using the second actor's position when the preview entry has bit 0x800.
s32 sls_preview_actor_slot_ready(P<void> editor, s32 step) {
    u32 entry = (step < 3) ? nm::addr::move_preview_entry : nm::addr::preview_move_entry;
    u32 actors = (u32)static_cast<s32>(nm::view::EditorStateView(editor).actors());
    u32 pos = actors + (((nm::view::SceneTextRecView(entry).w2() & 0x800u) != 0) ? 0x56Cu : 0x254u);
    switch (step) {
    case 0:
    case 3:
        return (nm::view::Vec3fView(pos).x() >= 205.0f || nm::view::Vec3fView(pos).z() >= 205.0f) ? 1 : 0;
    case 1:
    case 4:
        return ((230.0f - nm::view::Vec3fView(pos).x()) <= 70.0f) ? 1 : 0;
    case 2:
        return ((200.0f - nm::view::Vec3fView(pos).z()) <= 0.0f) ? 1 : 0;
    default:
        return 0;
    }
}

// func_8000062C (read_from_rom)
// Reads `length` bytes from the cartridge ROM into RAM, in pieces of the current piece size.
void sls_read_from_rom(s32 rom_address, s32 destination, s32 length) {
    native::rom_os_inval_dcache();
    s32 rem = length;
    s32 src = rom_address;
    s32 dst = destination;
    while (rem > 0) {
        s32 piece = nm::rom_read_piece_size();
        s32 chunk = (piece < rem) ? piece : rem;
        const u32 phys = 0x10000000u | (static_cast<u32>(src) & 0x1FFFFFFFu);
        recomp::do_rom_read(lift_rdram, static_cast<gpr>(static_cast<int64_t>(dst)), phys, static_cast<size_t>(chunk));
        wcw_try_swap_overlay(phys - 0x10000000u, dst);
        src += chunk;
        rem -= chunk;
        dst += chunk;
    }
}

// Host-buffer overload of sls_read_from_rom: copies `length` bytes directly from the loaded
// cartridge ROM into host buffer `destination` in logical (big-endian ROM) byte order.
void sls_read_from_rom_host(s32 rom_address, u8* destination, s32 length) {
    if (length <= 0 || destination == nullptr) return;
    const std::span<const uint8_t> rom = recomp::get_rom();
    const u32 phys = 0x10000000u | (static_cast<u32>(rom_address) & 0x1FFFFFFFu);
    const size_t off = static_cast<size_t>(phys - 0x10000000u);
    const size_t count = static_cast<size_t>(length);
    if (off > rom.size() || count > rom.size() - off) return;
    std::memcpy(destination, rom.data() + off, count);
}

// func_80109AB8 (match_winner_slot)
// Returns the winning slot from the match result bits for the simple match types (type 1: slots 0-1,
// type 4: slots 0-2, other types: bit 0x200 -> 0, bit 0x100 -> 2); -1 for no winner or type 0x200.
s32 sls_match_winner_slot(void) {
    u32 mtype = (u32)(nm::match_type() & 0xFFF);
    s32 bits = nm::match_result_bits();
    if (mtype == 1u) {
        if ((bits & 1) != 0) return 0;
        if ((bits & 2) != 0) return 1;
        return -1;
    }
    if (mtype == 4u) {
        if ((bits & 1) != 0) return 0;
        if ((bits & 2) != 0) return 1;
        if ((bits & 4) != 0) return 2;
        return -1;
    }
    if (mtype == 0x200u) {
        return -1;
    }
    if ((bits & 0x200) != 0) return 0;
    if ((bits & 0x100) != 0) return 2;
    return -1;
}

// func_801181EC (update_intro_logo_card)
// Updates the intro's logo card: looks the entry up in the logo card table and, while `now` is
// before the card's end time, selects its picture file (or just preloads it when now is -3);
// otherwise no card. The chosen file becomes the video frame file.
void sls_update_intro_logo_card(s32 now, P<void> entry) {
    if ((nm::view::IntroLogoEntryView(entry).w2() & 0x800u) == 0) {
        nm::ref<u16>(nm::addr::intro_logo_card_file) = (u16)0xFFFFu;
    } else {
        u32 rec = nm::addr::intro_logo_card_table;
        while (*P<u16>(rec) != 0) {
            if (*P<u16>(rec) == *P<u8>(entry) &&
                nm::view::U16Triple2View(rec).w2() == (u16)(s32)nm::view::IntroLogoEntryView(entry).b1()) {
                if (now < (s32)nm::view::U16Triple2View(rec).w4()) {
                    if (now != -3) {
                        nm::ref<u16>(nm::addr::intro_logo_card_file) = nm::view::U16Triple2View(rec).w6();
                    } else {
                        native::tfs_menu_text_picture((s32)nm::view::U16Triple2View(rec).w6(), 0);
                    }
                } else {
                    nm::scene_fade_value() = 0;
                    nm::ref<u16>(nm::addr::intro_logo_card_file) = (u16)0xFFFFu;
                }
                break;
            }
            rec += 8u;
        }
    }
    nm::video_frame_file() = (s32)nm::intro_logo_card_file();
}

// func_8013C200 (store_title_reign_edit)
// Stores an edited title reign: backs up the title record, shifts the reign entries down when a new
// reign is appended to a full list, writes the edited entry and updates the holder index.
void sls_store_title_reign_edit(void) {
    s32 reign_idx = nm::title_reign_entry();
    s32 title_addr = (s32)(nm::addr::title_records + (u32)(nm::title_on_the_line() * 0x34));
    nm::state::backup_title_to_rdram(static_cast<u32>(nm::title_on_the_line()), nm::addr::title_record_backup);
    u16 edit_cnt = nm::edited_reign_count();
    nm::edited_reign_record() = (s16)nm::measure_value();
    if (edit_cnt != 0) {
        reign_idx -= 1;
    } else if (reign_idx >= 7) {
        for (s32 i = 1; i < 5; ++i) {
            nm::state::copy_title_entry(static_cast<u32>(nm::title_on_the_line()), static_cast<u32>(i), static_cast<u32>(i + 1));
        }
    }
    s32 dst = static_cast<s32>(native::wr_title_reign_entry(title_addr, reign_idx).a);
    nm::state::copy_rdram_to_title_entry(nm::addr::edited_reign_record, static_cast<u32>(dst));
    if (reign_idx < 0x79) {
        nm::view::TitleRecordView(title_addr).holder_u() = (u16)reign_idx;
    }
}

// func_800F2428 (ai_react_to_target_special)
// CPU helper: reacts to the target's special. After a skill roll it may plan a weapon/escape (0x65), an
// evasive move (0x21/0x22) when on the far side at distance, or a counter (0x29/0x2D) when free to
// act, each on its own personality-weighted chance. Returns 1 if a plan was set.
s32 sls_ai_react_to_target_special(void) {
    if (native::core_chance_in_1000(nm::view::AiRecordView(nm::ai_record_now()).skill_chance()) == 0) {
        return 0;
    }
    u32 ai = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    if ((nm::view::AiRecordView(ai).place_bits() & 0x100u) != 0 &&
        nm::view::AiRecordView(ai).own_vector_quadrant() != nm::view::AiRecordView(ai).target_vector_quadrant() &&
        nm::f64_200() < (f64)nm::view::AiRecordView(ai).estimate_of_68()) {
        u32 w = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
        if ((nm::view::WrestlerView(w).held_flags() & 1u) == 0) {
            s32 p = nm::ai_personality();
            u32 mi = (u32)static_cast<s32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
            s32 wpc = nm::view::MatchInfoView(mi).weapon_plan_chance();
            s32 ch = (s32)(s16)(s32)((f32)*P<s16>(nm::addr::ai_target_special_plan_101_chances + (u32)(p * 2)) *
                                     *P<f32>(nm::addr::ai_target_special_weapon_factors + (u32)(wpc * 4)));
            if (native::core_chance_in_1000(ch) != 0) {
                native::ai_set_plan(0x65);
                return 1;
            }
        }
        s32 p2 = nm::ai_personality();
        if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_target_special_plan_34_chances + (u32)(p2 * 2))) != 0 &&
            (native::chs_was_recent_plan(0x23, 5) << 24) == 0 &&
            (native::chs_was_recent_plan(0x24, 5) << 24) == 0) {
            s32 plan = (native::core_chance_in_1000(0x1F4) != 0) ? 0x21 : 0x22;
            native::ai_set_plan(plan);
            return 1;
        }
    }
    u32 w2 = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    if ((nm::view::WrestlerView(w2).control_flags() & 3u) == 0) {
        s32 ci = nm::ai_chance_index();
        if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_target_special_plan_45_chances + (u32)(ci * 2))) != 0) {
            s32 plan = (native::core_chance_in_1000(0xFA) != 0) ? 0x29 : 0x2D;
            native::ai_set_plan(plan);
            return 1;
        }
    }
    return 0;
}

// func_8013E798 (try_a_button_action)
// Handles the A button for a wrestler: climbs down from the cage, uses a held weapon, starts a
// ground grapple, or otherwise goes into the grapple state (0x50). Returns 1 if an action started.
s32 sls_try_a_button_action(P<void> step) {
    u32 his = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(his).flags_8a() &= 0xFF7Fu;
    his = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    u16 held = nm::view::StepContextView(step).controls_held();
    if ((nm::view::WrestlerView(his).area_bits() & 0x400u) != 0) {
        if ((held & 0x8000u) != 0) {
            native::wh_change_state((s32)his, 0xCF);
            return 1;
        }
    } else if ((held & 0x8000u) != 0 && (nm::view::WrestlerView(his).held_flags() & 1u) != 0) {
        native::wh_change_state((s32)his, 0x8B);
        return 1;
    }
    his = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    if (native::glc_start_ground_grapple((s32)his, P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).target_record()).a)), (s32)nm::view::StepContextView(step).controls_held()) != 0) {
        return 1;
    }
    if ((nm::view::StepContextView(step).controls_held() & 0x8000u) != 0) {
        his = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        if (nm::view::WrestlerView(his).state() == 0x1B) {
            nm::view::WrestlerView(his).flags_8a() |= 0x80u;
            his = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        }
        native::wh_change_state((s32)his, 0x50);
        return 1;
    }
    return 0;
}

// func_8003AE00 (pfs_num_files)
// Controller Pak: counts the directory entries in use, storing the count and the directory size.
// Returns a pfs error code, or the pak status when all reads succeed.
s32 sls_pfs_num_files(P<void> pfs, P<s32> max_files, P<s32> files_used) {
    u8 dir_entry[0x20];
    if ((nm::view::OSPfsView(pfs).status() & 1) == 0) {
        return 5;
    }
    s32 st = native::sls_pfs_check_id((s32)pfs);
    if (st != 0) {
        return st;
    }
    if (nm::view::OSPfsView(pfs).activebank() != 0) {
        st = native::qcs_pfs_select_bank((s32)pfs, 0);
        if (st != 0) {
            return st;
        }
    }
    s32 used = 0;
    s32 dir_size = nm::view::OSPfsView(pfs).dir_size();
    for (s32 i = 0; i < dir_size; ++i) {
        st = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), (nm::view::OSPfsView(pfs).dir_table() + i) & 0xFFFF, dir_entry);
        if (st != 0) {
            return st;
        }
        const u16 company = static_cast<u16>((static_cast<u16>(dir_entry[4]) << 8) | dir_entry[5]);
        const u32 game_code = (static_cast<u32>(dir_entry[0]) << 24) | (static_cast<u32>(dir_entry[1]) << 16) |
                              (static_cast<u32>(dir_entry[2]) << 8) | static_cast<u32>(dir_entry[3]);
        if (company != 0u && game_code != 0u) {
            used += 1;
        }
    }
    *files_used = used;
    *max_files = nm::view::OSPfsView(pfs).dir_size();
    return native::rom_pfs_get_status(static_cast<u32>(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a)), nm::view::OSPfsView(pfs).channel());
}

// func_800DD094 (draw_text_with_effect)
// Draws text with the effect selected by flags 0x3000: two zoom styles, stretched, or plain (with
// `level` as alpha unless flag 0x20). Advances dl / *display_list.
void sls_draw_text_with_effect_dl(u32& dl, s32 text, s32 x, s32 y, s32 level, u16 style, s32 flags) {
    s32 effect = flags & 0x3000;
    s32 flags_lo = flags & 0xFFFF;
    if (effect == 0x1000) {
        s32 lr = (level < 0) ? (level + 3) : level;
        native::ama_draw_text_zoomed_dl(dl, text, (s32)(s16)x, (s32)(s16)y, 0x140 - (lr >> 2), (s32)style, flags_lo);
    } else if (effect == 0x2000) {
        native::ama_draw_text_zoomed_dl(dl, text, (s32)(s16)x, (s32)(s16)y, 0x300 - (level * 2), (s32)style, flags_lo);
    } else if (effect == 0x3000) {
        native::pmc_draw_menu_text_stretched_dl(dl, text, (s32)(s16)x, (s32)(s16)y, level, (s32)style, flags_lo);
    } else {
        s32 alpha = ((flags & 0x20) == 0) ? level : 0xFF;
        native::ama_draw_text_at_dl(dl, text, (s32)(s16)x, (s32)(s16)y, alpha, (s32)style, flags_lo);
    }
}

void sls_draw_text_with_effect(P<s32> display_list, s32 text, s32 x, s32 y, s32 level, u16 style, s32 flags) {
    u32 dl = static_cast<u32>(*display_list);
    sls_draw_text_with_effect_dl(dl, text, x, y, level, style, flags);
    *display_list = static_cast<s32>(dl);
}

// func_80137B34 (select_page_list_input)
// Moves the cursor of a two-column select page list: up/down step with wrap-around, left/right jump
// between columns. Returns the screen number if the cursor moved, else -1.
s32 sls_select_page_list_input(s32 screen) {
    u32 rows = (u32)static_cast<s32>(P<void>(nm::view::MenuScreenView(nm::addr::menu_records + (u32)(screen * 0x138)).rows()).a);
    u16 pad = nm::pad_repeat();
    s32 cur = nm::view::SelectPageListView(rows).cursor();
    if ((pad & 0x800u) != 0) {
        cur -= 1;
        if (cur < 0) {
            cur = (nm::view::SelectPageListView(rows).left_count() + nm::view::SelectPageListView(rows).right_count()) - 1;
        }
        nm::menu_sound() = 0x404;
    } else if ((pad & 0x400u) != 0) {
        s32 total = nm::view::SelectPageListView(rows).left_count() + nm::view::SelectPageListView(rows).right_count();
        s32 next = cur + 1;
        nm::menu_sound() = 0x404;
        cur = next & -(next < total);
    } else if ((pad & 0x300u) != 0) {
        s32 half = nm::view::SelectPageListView(rows).left_count();
        if (cur < half) {
            cur += half;
            s32 total = half + nm::view::SelectPageListView(rows).right_count();
            if (cur >= total) {
                cur = total - 1;
            }
        } else {
            cur -= half;
        }
        nm::menu_sound() = 0x404;
    }
    if (cur != nm::view::SelectPageListView(rows).cursor()) {
        nm::view::SelectPageListView(rows).cursor() = (s16)cur;
        return screen;
    }
    return -1;
}

// func_80009444 (outline_neighbours)
// Outline pass for a 4-bit text picture: for the pixel pair at (x, y), returns 0x10 and/or 1 when the
// high or low pixel is empty but has a set neighbour (above, below, left or right).
s32 sls_outline_neighbours(P<void> picture, s32 x, s32 y, s32 pair, s32 row_bytes) {
    u32 pic = (u32)static_cast<s32>(static_cast<P<void>>(nm::view::TextTextureView(picture).picture()).a);
    u32 above = (y != 0) ? *P<u8>(pic + (u32)(x + (y - 1) * row_bytes)) : 0u;
    u32 below = (y < (nm::view::TextTextureView(picture).height() - 1)) ? *P<u8>(pic + (u32)(x + (y + 1) * row_bytes)) : 0u;
    u32 left = (x != 0) ? *P<u8>(pic + (u32)(y * row_bytes + x - 1)) : 0u;
    u32 right = (x < (row_bytes - 1)) ? *P<u8>(pic + (u32)(y * row_bytes + x + 1)) : 0u;
    s32 hi_out = 0;
    s32 lo_out = 0;
    if ((pair & 0xF0) == 0) {
        if ((above & 0xF0u) != 0 || (below & 0xF0u) != 0 || (left & 0xFu) != 0 || (pair & 0xF) != 0) {
            hi_out = 0x10;
        }
    }
    if ((pair & 0xF) == 0) {
        if ((above & 0xFu) != 0 || (below & 0xFu) != 0 || (pair & 0xF0) != 0 || (right & 0xF0u) != 0) {
            lo_out = 1;
        }
    }
    return lo_out | hi_out;
}

// func_800DD490 (text_item_for_key)
// Returns the text item slot matching both `text` and `key`, or claims a free one; sets its position.
// Returns 0 if all 64 slots are taken.
s32 sls_text_item_for_key(s32 text, s32 x, s32 y, s32 key) {
    u32 base = (u32)nm::text_items();
    for (s32 i = 0; i < 0x40; ++i) {
        u32 cur = base + (u32)(i * 0x14);
        if (nm::view::TextItemView(cur).text() == text && nm::view::TextItemView(cur).key() == key) {
            nm::view::TextItemView(cur).x() = (s16)x;            nm::view::TextItemView(cur).y() = (s16)y;            return (s32)cur;
        }
    }
    for (s32 j = 0; j < 0x40; ++j) {
        u32 cur = base + (u32)(j * 0x14);
        if (nm::view::TextItemView(cur).text() == 0) {
            nm::view::TextItemView(cur).text() = text;            nm::view::TextItemView(cur).key() = key;            nm::view::TextItemView(cur).x() = (s16)x;            nm::view::TextItemView(cur).y() = (s16)y;            return (s32)cur;
        }
    }
    return 0;
}

// func_800F89D0 (ai_choose_at_lying_target)
// CPU planner for a target lying on the mat: may try a pin, taunt (plan 0x31, or 0x71 in some
// matches), wait for him to rise (0x37), use a preferred move kind or plan 0x32, and
// otherwise falls through to the normal choice of attack on a lying target.
void sls_ai_choose_at_lying_target(void) {
    u32 w = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    // Pin attempt first, when allowed.
    if ((nm::view::WrestlerView(w).flags_8c() & 4u) != 0 && (nm::match_flags() & 0x100000) == 0) {
        if (native::gea_ai_try_pin() != 0) {
            return;
        }
    }
    w = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    // In Over-The-Top-Rope matches without pinfalls, pull weakened downed opponents back to their feet
    // (plan 0x13) instead of wasting time taunting or spamming ground moves on the mat.
    if ((nm::match_rules() & 0x400) != 0 && (nm::match_rules() & 0x10) == 0 && native::logic_rumble_ai_on() != 0) {
        if ((nm::view::WrestlerView(w).meter_flags() & 2u) != 0u) {
            // Special ready (flashing): activate Special first.
            native::ai_set_plan(0x32);
            return;
        }
        u32 tgt_rr = (u32)nm::ref<s32>(nm::addr::ai_target_now);
        const bool tgt_danger = (nm::view::WrestlerView(tgt_rr).meter_flags() & 1u) != 0u;
        const bool tgt_low = tgt_danger || static_cast<s16>(nm::view::WrestlerView(tgt_rr).spirit()) <= 38;
        const bool me_spec = (nm::view::WrestlerView(w).meter_flags() & 4u) != 0u;
        if (tgt_low || me_spec) {
            const s32 lift_ch = (tgt_danger || me_spec) ? 750 : 550;
            if (native::core_chance_in_1000(lift_ch) != 0 && native::sls_ai_target_under_attack_by_other() == 0) {
                native::ai_set_plan(0x13);
                return;
            }
            // Skip ground taunts/waiting when opponent is ready to be eliminated; go straight to attack.
            native::rom_ai_choose_attack_kind_at_lying_target_direct();
            return;
        }
    }
    // Unless meter flag 4 is set: with the target down long enough (or in state 0x2E), maybe taunt.
    bool check_wait = true;
    if ((nm::view::WrestlerView(w).meter_flags() & 4u) == 0) {
        u32 ai = (u32)nm::ref<s32>(nm::addr::ai_record_now);
        u32 tgt = (u32)nm::ref<s32>(nm::addr::ai_target_now);
        if (nm::view::AiRecordView(ai).target_down_time() >= 0x3D || nm::view::WrestlerView(tgt).state() == 0x2E) {
            s32 p2 = nm::ai_personality_2();
            s32 p_chance = (s32)*P<u16>(nm::addr::ai_lying_target_taunt_chances + (u32)(p2 * 2));
            s32 ch = (s32)(s16)p_chance;
            if (*P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)nm::view::WrestlerView(w).slot()) != 0) {
                ch = (ch + (s32)((u32)(p_chance << 16) >> 31)) >> 1;
            }
            if (native::core_chance_in_1000(ch) != 0) {
                if ((nm::match_flags() & 0x1000) != 0 &&
                    (nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 1u) != 0 &&
                    native::core_chance_in_1000(0x32) != 0) {
                    native::ai_set_plan(0x71);
                    return;
                }
                native::ai_set_plan(0x31);
                return;
            }
        } else {
            check_wait = false;
        }
    }
    // Target in state 0x2E: maybe wait.
    if (check_wait) {
        u32 tgt = (u32)nm::ref<s32>(nm::addr::ai_target_now);
        u32 w2 = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
        if (nm::view::WrestlerView(tgt).state() == 0x2E &&
            (nm::match_flags() & 0x100000) == 0 &&
            (nm::view::WrestlerView(w2).meter_flags() & 4u) == 0 &&
            native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_lying_target_wait_chances + (u32)(nm::ai_chance_index() * 2))) != 0) {
            native::ai_set_plan(0x37);
            return;
        }
    }
    // Otherwise a preferred move kind, plan 0x32 when meter flag 2 is set, or the default attack choice.
    u32 ai2 = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    u32 w3 = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    if ((nm::view::AiRecordView(ai2).place_bits() & 1u) != 0 &&
        *P<s8>(nm::addr::ai_slot_prefers_move_kind + (u32)nm::view::WrestlerView(w3).slot()) != 0 &&
        native::cfg_ai_use_move_kind_on_lying_target() != 0) {
        return;
    }
    if ((nm::view::WrestlerView(nm::ai_wrestler_now()).meter_flags() & 2u) != 0) {
        native::ai_set_plan(0x32);
        return;
    }
    native::rom_ai_choose_attack_kind_at_lying_target_direct();
}

// func_800FB184 (ai_collect_move_list)
// CPU helper: copies the moves of `table` that pass its per-entry mask test for this slot's
// wrestler into `out`, each with a flag from the slot's move table. Returns the count; an empty list starts with -1.
s32 sls_ai_collect_move_list(s32 slot, s32 count, P<s16> out, P<void> table) {
    s32 collected = 0;
    u32 slot_off = (u32)(slot * 0x4D10);
    u32 out_at = (u32)out;
    u32 tbl = (u32)table;
    for (s32 i = 0; i < count; ++i, tbl += 8u) {
        s32 mask = nm::view::Span2iView(tbl).start();
        bool keep = (mask == 0);
        if (!keep) {
            u32 mi = (u32)static_cast<s32>(P<void>(nm::view::WrestlerView(nm::addr::wrestler_records + (u32)(slot * 0x358)).match_info()).a);
            keep = ((nm::view::MatchInfoView(mi).move_bits() & mask) != 0);
        }
        if (keep) {
            s32 idx = nm::view::Span2iView(tbl).end();
            *P<s16>(out_at) = (s16)idx;
            nm::view::Bytes4View(out_at).b2_s() = ((*P<s32>(nm::addr::slot_move_tables + slot_off + (u32)(idx * 0x24)) & 0x8000) != 0) ? 1 : 0;
            out_at += 4u;
            collected += 1;
        }
    }
    if (collected == 0) {
        *out = -1;
    }
    return collected;
}

// func_80133584 (wrestler_state_156_grapple_man_on_apron)
// Wrestler state handler (state 156, grapple a man on the apron): phase 0 places the pair, phases
// 0-1 run a short slide into position, phase 2 waits for the animation to end.
void sls_wrestler_state_156_grapple_man_on_apron(P<void> step) {
    u32 his = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his).phase();
    s32 below2 = (phase < 2) ? 1 : 0;
    if (phase == 0) {
        native::gwm_place_ringside_grapple_pair((s32)step);
        u32 h2 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 np = nm::view::WrestlerView(h2).phase() + 1;
        nm::view::WrestlerView(h2).phase() = np;
    } else if (phase == 1) {
    } else {
        if (phase == 2) {
            native::maf_on_animation_ending((s32)step, 0x2080);
        }
        return;
    }
    if (native::gta_step_short_slide((s32)step) != 0) {
        u32 h3 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 np2 = nm::view::WrestlerView(h3).phase() + 1;
        nm::view::WrestlerView(h3).phase() = np2;
    }
}

// func_8013E6C4 (update_keyboard_value)
// Date entry keyboard: stores the value picked for the current field (year, month or day), clamps
// the day to the month's length, re-formats the date text and moves on to the next field.
void sls_update_keyboard_value(void) {
    u32 row = (u32)static_cast<s32>(nm::keyboard_page_rows());
    s32 mode = nm::keyboard_mode();
    bool updated = true;
    if (mode == 0) {
        u16 kd = nm::view::MenuRowView(row)[8].kind_data();
        nm::measure_whole_cursor() = nm::page_word_a() + (((nm::page_word_b() + (s32)kd) * 5) + 0x79E);
    } else if (mode == 1) {
        nm::measure_tenths_cursor() = nm::page_word_a() + ((nm::page_word_b() * 6) + 1);
    } else {
        s32 day = nm::page_word_a() + ((nm::page_word_b() * 7) + 1);
        if (nm::view::MenuRowView(row)[8].list_top() >= day) {
            nm::keyboard_value() = day;
        } else {
            updated = false;
        }
    }
    if (!updated) {
        return;
    }
    s32 dim = static_cast<s32>(native::chs_days_in_month(nm::measure_whole_cursor(), nm::measure_tenths_cursor()));
    if (dim < nm::keyboard_value()) {
        nm::keyboard_value() = dim;
    }
    nm::measure_value() = (((nm::measure_whole_cursor() - 0x79E) << 9) + (nm::measure_tenths_cursor() << 5) + nm::keyboard_value()) & 0xFFFF;
    native::sh_release_field_text((s32)nm::addr::keyboard_buffer);
    native::mem_zero_bytes((s32)nm::addr::keyboard_buffer, 0x15);
    native::pmc_format_date((s32)nm::addr::keyboard_buffer, nm::measure_value(), 1);
    s32 mode2 = nm::keyboard_mode();
    if (mode2 == 2) {
        nm::page_word_a() = 0xF;
        nm::page_word_b() = 5;
        return;
    }
    nm::keyboard_mode() = mode2 + 1;
    native::ama_layout_keyboard_rows();
}

// func_80141B58 (edited_part_colours)
// Reads an edited part's colour choices from the editor looks into out[0..1] (the reverse of
// sls_set_edited_part_colours) and returns them packed as low byte | high byte << 8.
s32 sls_edited_part_colours(s32 part, P<void> out) {
    if (part == 0xD) {
        s32 ed = native::mn_looks_part_entry(0xD, nm::ref<s32>(nm::addr::editor_looks));
        nm::view::BytePairView(out).b1() = nm::view::PartColourPairView(ed).col_b();
        s32 e0 = native::mn_looks_part_entry(0, nm::ref<s32>(nm::addr::editor_looks));
        nm::view::BytePairView(out).b0() = nm::view::CharPairView(e0).c1();
    } else if (part == 0) {
        s32 e0 = native::mn_looks_part_entry(0, nm::ref<s32>(nm::addr::editor_looks));
        nm::view::BytePairView(out).b0() = nm::view::CharPairView(e0).c1();
    } else if (part >= 0xF && part < 0x11) {
        s32 ed = native::mn_looks_part_entry(0xD, nm::ref<s32>(nm::addr::editor_looks));
        nm::view::BytePairView(out).b0() = nm::view::PartColourPairView(ed).col_a();
    } else {
        s32 e = native::mn_looks_part_entry(part, nm::ref<s32>(nm::addr::editor_looks));
        nm::view::BytePairView(out).b0() = (u8)native::ui_colour_table_index((s32)nm::view::S8Off12View(e).b1());
        nm::view::BytePairView(out).b1() = (u8)native::ui_colour_table_index((s32)nm::view::S8Off12View(e).b2());
    }
    return (s32)static_cast<s8>(nm::view::BytePairView(out).b0()) | ((s32)nm::view::BytePairView(out).b1() << 8);
}

// func_801458A0 (scroll_list_input)
// Scroll list input dispatcher: actions 0/4 and 1/5 move the cursor, 2/3 page, 7 rebuilds the cursor
// row, 8 returns the selected item and 9 the repeat delay. Plays a sound and updates the arrows
// when the cursor moved; returns the cursor.
s32 sls_scroll_list_input(u32 action) {
    if ((u32)(action - 4u) < 2u || nm::scroll_list_repeat_delay() == 0) {
        s32 prev = nm::scroll_list_cursor();
        switch (action) {
        case 0:
        case 4:
            native::cfg_scroll_list_cursor_up();
            break;
        case 1:
        case 5:
            native::cfg_scroll_list_cursor_down();
            break;
        case 2:
            native::htm_scroll_list_page_up();
            break;
        case 3:
            native::htm_scroll_list_page_down();
            break;
        case 7:
            native::gea_rebuild_scroll_list_cursor_row();
            break;
        case 8:
            return native::menu_scroll_list_item();
        case 9:
            return nm::scroll_list_repeat_delay();
        default:
            break;
        }
        s32 now = nm::scroll_list_cursor();
        if (prev != now) {
            native::menu_play_sound_panned(0x401, 0x80);
            native::gea_update_scroll_list_arrows();
            now = nm::scroll_list_cursor();
        }
        return now;
    }
    return nm::scroll_list_cursor();
}

// func_80008720 (escape_name_superstar)
// Resolves the Superstar for a name escape code in text: 'P'/'p' escapes use a match slot's
// Superstar, 'C'/'c' a cast name entry, and anything else is read as three hex digits.
s32 sls_escape_name_superstar(P<void> text) {
    u8 b0 = nm::view::ColourRgb8View(text).r();
    if (b0 == 0x50u || b0 == 0x70u) {
        u8 b2 = nm::view::ColourRgb8View(text).b();
        s32 off = (b2 == 0x30u) ? (nm::current_player() * 4) : (((b2 - 0x31) & 3) * 4);
        return *P<s32>(nm::addr::match_slot_superstars + (u32)off);
    }
    if (b0 == 0x43u || b0 == 0x63u) {
        u8 b2 = nm::view::ColourRgb8View(text).b();
        s32 idx = (b2 != 0x30u) ? ((b2 - 0x31) & 7) : 0;
        return *P<u16>(nm::addr::text_cast_names + (u32)(idx * 2)) & 0xFFF;
    }
    s32 d0 = native::core_digit_value((s32)nm::view::ColourRgb8View(text).r());
    s32 d1 = native::core_digit_value((s32)nm::view::ColourRgb8View(text).g());
    s32 d2 = native::core_digit_value((s32)nm::view::ColourRgb8View(text).b());
    return (d0 << 8) + (d1 * 0x10) + d2;
}

// func_800EE69C (cage_wall_climber_in_quadrant_2)
// Cage match: returns non-zero if a wrestler on the cage wall is in quadrant 2: 2 if he is in
// state 0xC5, otherwise 1. Man count comes in register gp.
s32 sls_cage_wall_climber_in_quadrant_2(void) {
    s32 count = nm_slot_count();
    auto wrestlers = nm::view::WrestlerView(nm::addr::wrestler_records);
    for (s32 i = 0; i < count; ++i) {
        auto w = wrestlers[i];
        if (w.superstar_s() == -1) {
            continue;
        }
        if ((w.area_bits() & 0x400u) == 0) {
            continue;
        }
        if (native::math_quadrant_of_vector(w.field_ptr<void>(nm::field::Wrestler::x)) == 2) {
            return (w.state() == 0xC5) ? 2 : 1;
        }
    }
    return 0;
}

// func_80101A94 (ai_corner_ahead_in_reach)
// CPU helper: returns the index of a ring corner that is at running distance (between 230 and 280)
// and within about 15 degrees of the CPU wrestler's facing, provided he has the required corner move; else -1.
s32 sls_ai_corner_ahead_in_reach(void) {
    if ((nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 1u) == 0) {
        return -1;
    }
    u32 w = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    u32 mi = (u32)static_cast<s32>(P<void>(nm::view::WrestlerView(w).match_info()).a);
    if ((nm::view::MatchInfoView(mi).move_bits() & 0x01000000) == 0) {
        return -1;
    }
    s32 entry105 = *P<s16>(nm::addr::slot_move_table_entry_105 + (u32)(nm::view::WrestlerView(w).slot() * 0x448));
    if ((*P<s16>(nm::addr::match_move_id_table + (u32)(entry105 * 2)) + 0x3322) != 0x417C) {
        return -1;
    }
    f64 d_lo = nm::f64_230_4();
    f64 d_hi = nm::f64_280_9();
    for (s32 i = 0; i < 4; ++i) {
        f64 dist = (f64)nm::view::AiRecordView(nm::ai_record_now()).corner_distance_at(i);
        if (!(d_lo < dist) || !(dist < d_hi)) {
            continue;
        }
        s32 ang = *P<s32>(nm::addr::corner_angles_2 + (u32)(i * 4));
        s32 facing = nm::view::WrestlerView(nm::ai_wrestler_now()).facing();
        s32 diff = native::math_angle_difference(ang, facing);
        if (native::math_iabs(diff) < 0xAA) {
            return i;
        }
    }
    return -1;
}

// func_80004714 (write_save_to_flash)
// Writes the whole save image to flash as a chain of 0x78-byte blocks, then the header describing
// the chain. Returns -1 if any block fails, else the header write result.
s32 sls_write_save_to_flash(s32 arg0) {
    s32 save_size = nm::flash_save_size();
    u32 blocks_u = (u32)(save_size + 0x77) / 120u;
    nm::flash_header_block_count() = (s16)blocks_u;
    s32 prev = native::sls_write_save_block_to_flash(0, 0x2000, (s32)(s16)arg0);
    nm::flash_header_first_block_page() = (s16)prev;
    if ((s32)(s16)prev == -1) {
        return -1;
    }
    s32 total = (s32)(s16)blocks_u;
    for (s32 blk = 1; blk < total; ++blk) {
        prev = native::sls_write_save_block_to_flash((s32)(s16)blk, (s32)(s16)prev, (s32)(s16)arg0);
        if ((s32)(s16)prev == -1) {
            return -1;
        }
    }
    nm::flash_header_last_page() = (s16)prev;
    nm::flash_header_kind() = 0x4000;
    return (s32)(s16)native::tfs_write_flash_header((s32)(s16)arg0);
}

// func_800FA7C8 (ai_pick_grapple_at_rising_target)
// CPU helper: picks how to grab a rising target: wait (0x37) if he is still getting up, sometimes a
// special grapple (plan 4 or 5), otherwise a weak or strong grapple (1 or 2), or an approach (0x30) when too far.
s32 sls_ai_pick_grapple_at_rising_target(void) {
    u32 ai = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    if (nm::view::AiRecordView(ai).target_situation() == 0x13) {
        native::ai_set_plan(0x37);
        return 1;
    }
    s32 choice = 0;
    bool have_choice = false;
    if (nm::view::AiRecordView(ai).target_stamina_estimate() >= 0x64) {
        choice = (native::core_chance_in_1000(0x1F4) != 0) ? 2 : 1;
        if (nm::view::AiRecordView(nm::ai_record_now()).target_stamina_estimate() >= 0x64) {
            have_choice = true;
        }
    }
    if (!have_choice) {
        if ((nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 1u) != 0 &&
            native::core_chance_in_1000(0xFA) != 0) {
            u32 ml = (u32)nm::view::AiRecordView(nm::ai_record_now()).move_list();
            if ((nm::view::MoveListRecView(ml).sec0() & 0x8000) != 0) {
                native::ai_set_plan(4);
                return 1;
            }
            if ((nm::view::MoveListRecView(ml).see4() & 0x8000) != 0) {
                native::ai_set_plan(5);
                return 1;
            }
        }
        choice = (native::core_chance_in_1000(0x384) != 0) ? 2 : 1;
    }
    f64 est = (f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68();
    s32 plan;
    if (choice == 1) {
        plan = (nm::f64_160_22() < est) ? 0x30 : 1;
    } else if (choice == 2) {
        plan = (nm::f64_130_14() < est) ? 0x30 : 2;
    } else {
        return 0;
    }
    native::ai_set_plan(plan);
    return 1;
}

// func_80108CA8 (entrant_entrance_song)
// Returns the song to play for the entrant now entering, or 0 for none or not yet: during the
// walk-in sequences the song waits a short time, and entrants whose video is 0x16 get none.
s32 sls_entrant_entrance_song(s32 arg0) {
    u32 off = (u32)(nm::entering_entrant() * 4);
    s32 song = native::media_entrance_song(*P<s32>(nm::addr::match_slot_superstars + off), *P<s32>(nm::addr::match_slot_costumes + off));
    if (song < 0) {
        return 0;
    }
    s32 seq = nm::front_end_sequence();
    if (seq != 3 && seq != 9 && seq != 0xF && seq != 0x15) {
        return song;
    }
    u32 off2 = (u32)(nm::entering_entrant() * 4);
    if (static_cast<s32>(native::misc_entrance_video(*P<s32>(nm::addr::match_slot_superstars + off2), *P<s32>(nm::addr::match_slot_costumes + off2))) == 0x16) {
        return 0;
    }
    bool wait = (song == 0x17) ? (arg0 < 0x5A) : (arg0 < 2);
    return wait ? 0 : song;
}

// func_8012E670 (store_team_sizes)
// Stores the team sizes for the selection screen, either from the team size rows (from_rows < 0)
// or derived from the mode number, and sets the number of picks wanted. Returns screen 0x1A.
s32 sls_store_team_sizes(s32 from_rows) {
    nm::select_state() = 0;
    if (from_rows < 0) {
        u32 frow = (u32)static_cast<s32>(nm::frame_overlay_rows());
        nm::view::MenuRowView(nm::view::MenuRowView(frow)[9].addr()).kind_data() = 2;
        u32 trows = (u32)static_cast<s32>(nm::team_size_rows());
        for (s32 i = 0; i < 4; ++i) {
            *P<u8>(nm::addr::team_sizes + (u32)i) = static_cast<u8>(nm::view::MenuRowView(nm::view::MenuRowView(trows)[i].addr()).choice());
        }
        return 0x1A;
    }
    s32 mtype = nm::match_type();
    s32 mnum = nm::mode_number();
    if ((mtype & 0x60000) == 0 && mnum != 4) {
        nm::picks_wanted() = (s16)mnum;
        s32 rounded = (mnum < 0) ? (mnum + 3) : mnum;
        s8 ts = (s8)((u32)rounded >> 2);
        nm::team_sizes() = ts;
        nm::team_sizes_1() = ts;
        nm::team_sizes_2() = ts;
        nm::team_sizes_3() = ts;
        return 0x1A;
    }
    u16 pw = ((mtype & 0x40000) != 0) ? static_cast<u16>(nm::mode_number()) : 4u;
    if ((mtype & 0x200) != 0 && (mtype & 0x20000) != 0 && (mtype & 0x50000) == 0 &&
        native::ovl_menu_context() == 1) {
        u8 human_ctrls[4] = {};
        u16 humans = 0u;
        for (u32 k = 0u; k < 4u; ++k) {
            const u8 c = nm::ref<u8>(nm::addr::select_pick_controller + k * 0xCu);
            if (c != 0u) {
                human_ctrls[humans++] = c;
            }
        }
        // Compact human controllers into slots 0..humans-1 and CPU (0) into humans..3 so
        // Character Select shows and fills only the human player thumbnail boxes.
        for (u32 k = 0u; k < 4u; ++k) {
            nm::ref<u8>(nm::addr::select_pick_controller + k * 0xCu) = (k < humans) ? human_ctrls[k] : 0u;
        }
        pw = humans;
    }
    nm::picks_wanted() = (s16)pw;
    nm::team_sizes() = 0;
    nm::team_sizes_1() = 0;
    nm::team_sizes_2() = 0;
    nm::team_sizes_3() = 0;
    return 0x1A;
}

// func_8000BD18 (acquire_shared_file)
// Returns the loaded data of a shared file, loading it on first use and counting references in a
// linked list of shared file records.
s32 sls_acquire_shared_file(s32 file) {
    u32 cur = (u32)nm::ref<s32>(nm::addr::shared_files);
    u32 prev = 0;
    u16 file_lo = (u16)(file & 0xFFFF);
    while (cur != 0 && static_cast<u16>(nm::view::SharedFileView(cur).file()) != file_lo) {
        prev = cur;
        cur = (u32)static_cast<s32>(P<void>(nm::view::SharedFileView(cur).next()).a);
    }
    if (cur == 0) {
        cur = (u32)static_cast<s32>(native::mem_heap_alloc(0xC).a);
        if (prev == 0) {
            nm::ref<s32>(nm::addr::shared_files) = (s32)cur;
        } else {
            *P<s32>(prev) = (s32)cur;
        }
        nm::view::SharedFileView(cur).next() = P<void>(0);
        const nm::FileInfo info = native::files_info_native((u32)file_lo);
        s32 blk = static_cast<s32>(native::mem_heap_alloc(info.size).a);
        nm::view::SharedFileView(cur).data() = P<void>(blk);
        native::files_read_native((s32)file_lo, blk);
        nm::view::SharedFileView(cur).file() = (s16)file;        nm::view::SharedFileView(cur).users() = 0;    }
    s32 res = static_cast<s32>(P<void>(nm::view::SharedFileView(cur).data()).a);
    nm::view::SharedFileView(cur).users() = static_cast<s16>((u16)(static_cast<u16>(nm::view::SharedFileView(cur).users()) + 1u));    return res;
}

// func_800E5D74 (set_floor_height_at)
// Sets the floor height (y) at a point from its x/z: 90 on the ring platform (within 300 of centre),
// and depending on the area flags either 90 along the ramp strip or a slope rising to 200 at the
// stage; 0 everywhere else.
void sls_set_floor_height_at(P<void> point, s32 flags) {
    f32 x, y, z;
    nm::state::read_vec3f(point.a, x, y, z);
    y = 0.0f;
    if (x > -300.0f && x < 300.0f) {
        if (z > -300.0f && z < 300.0f) {
            nm::state::write_vec3f(point.a, x, 90.0f, z);
            return;
        }
    }
    if ((flags & 0x4000) == 0) {
        if ((flags & 0x2000) != 0) {
            if (x > -160.0f && x < 160.0f && z >= 300.0f && z < 1800.0f) {
                y = 90.0f;
            }
        }
    } else {
        if (z >= 1800.0f) {
            nm::state::write_vec3f(point.a, x, 200.0f, z);
            return;
        }
        if (x > -160.0f && x < 160.0f && z > 550.0f && z < 1800.0f) {
            y = (f32)((f64)(z - 550.0f) * nm::f64_0p16());
        }
    }
    nm::state::write_vec3f(point.a, x, y, z);
}

// func_800F9C9C (ai_target_under_attack_by_other)
// CPU helper: returns 1 if some other wrestler aiming at the same target is already attacking or
// grappling him (states 0xA, 0x61-0x62, 0x71-0x77, 0x79-0x7B). Man count comes in register gp.
s32 sls_ai_target_under_attack_by_other(void) {
    s32 count = nm_slot_count();
    u32 self_w = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    u32 tgt_w = (u32)nm::ref<s32>(nm::addr::ai_target_now);
    s16 self_slot = nm::view::WrestlerView(self_w).slot();
    s16 tgt_slot = nm::view::WrestlerView(tgt_w).slot();
    s32 wanted_target = nm::view::WrestlerView(self_w).target_slot();
    u32 w = (u32)nm::first_wrestler();
    for (s32 i = 0; i < count; ++i, w += 0x358u) {
        if (static_cast<s16>(nm::view::WrestlerView(w).superstar()) != -1) {
            s16 sl = nm::view::WrestlerView(w).slot();
            if (sl != self_slot && sl != tgt_slot && nm::view::WrestlerView(w).target_slot() == wanted_target) {
                s32 st = nm::view::WrestlerView(w).state();
                if (st == 0xA || (st >= 0x61 && st < 0x63) || (st >= 0x71 && st < 0x78) || (st >= 0x79 && st < 0x7C)) {
                    return 1;
                }
            }
        }
    }
    return 0;
}

// func_80113238 (copy_match_title_text)
// Writes the title prefix text for a match label into `out` (interim/tag wording for kinds
// 0x100-0x300, the title's own name for kind 0x400), null-terminates it and returns the end pointer.
P<s8> sls_copy_match_title_text(P<s8> out, s32 label) {
    u32 out_at = (u32)out;
    s32 kind = label & 0xF00;
    if (kind == 0x100 || kind == 0x200 || kind == 0x300) {
        s32 lo = label & 0xFF;
        if (lo == 0xFF) {
            out_at = (u32)native::ui_copy_text_string((s32)out_at, 0xF0D7);
        } else if (kind == 0x300) {
            out_at = (u32)native::ui_copy_text_string((s32)out_at, 0xF123);
        }
        if (kind == 0x200) {
            out_at = (u32)native::ui_copy_text_string((s32)out_at, 0xF124);
        }
    } else if (kind == 0x400) {
        u16 tid = *P<u16>(nm::addr::title_label_400_text_ids + (u32)(nm::title_on_the_line() * 2));
        out_at = (u32)native::ui_copy_text_string((s32)out_at, (s32)tid);
    }
    *P<s8>(out_at) = 0;
    return P<s8>(out_at);
}

// func_80010034 (free_part_buffers)
// Frees everything a model part has loaded: its single block or its separate point/command
// buffers (pool-owned buffers are only forgotten), plus its picture and palette.
void sls_free_part_buffers(P<void> part) {
    if (nm::view::ModelPartView(part).loaded() == 0) {
        return;
    }
    nm::view::ModelPartView(part).loaded() = 0;
    s32 blk = nm::view::ModelPartView(part).block();
    if (blk != 0) {
        native::mem_heap_free(blk);
        nm::view::ModelPartView(part).block() = 0;
        nm::view::ModelPartView(part).points() = 0;
        nm::view::ModelPartView(part).commands() = 0;
        nm::view::ModelPartView(part).triangle_commands() = 0;
    } else {
        s32 pts = nm::view::ModelPartView(part).points();
        if (pts != 0) {
            if (nm::view::ModelPartView(part).pool() == 0) native::mem_heap_free(pts);
            nm::view::ModelPartView(part).points() = 0;
        }
        s32 cmds = nm::view::ModelPartView(part).commands();
        if (cmds != 0) {
            if (nm::view::ModelPartView(part).pool() == 0) native::mem_heap_free(cmds);
            nm::view::ModelPartView(part).commands() = 0;
        }
        s32 tcmds = nm::view::ModelPartView(part).triangle_commands();
        if (tcmds != 0) {
            if (nm::view::ModelPartView(part).pool() == 0) native::mem_heap_free(tcmds);
            nm::view::ModelPartView(part).triangle_commands() = 0;
        }
    }
    s32 pic = nm::view::ModelPartView(part).picture();
    if (pic != 0) {
        native::mem_heap_free(pic);
        nm::view::ModelPartView(part).picture() = 0;
    }
    s32 pal = nm::view::ModelPartView(part).palette();
    if (pal != 0) {
        native::mem_heap_free(pal);
        nm::view::ModelPartView(part).palette() = 0;
    }
}

// func_80128F5C (grapple_move_starts_now)
// Decides whether a grapple move on a tied-up man begins now. Depending on the attacker's grab
// flags the man is put into a reaction move at once (returns 1, counting a hit) or is marked as
// caught and given the move's own file (returns 0).
s32 sls_grapple_move_starts_now(P<void> wrestler, P<void> man, s32 move) {
    u8 tb = nm::view::WrestlerView(man).tie_up_bits();
    if ((tb & 4u) == 0) {
        return 0;
    }
    u32 mr = (u32)static_cast<s32>(P<void>(nm::view::WrestlerView(wrestler).move_record()).a);
    if ((nm::view::MoveRecordView(mr).flags() & 1) == 0) {
        return 0;
    }
    s32 gf = nm::view::WrestlerView(wrestler).grab_flags();
    s32 move_now = move;
    if ((gf & 0x800) != 0) {
        if ((gf & 0x80) != 0) {
            move_now = 0xA2;
            u32 mi = (u32)static_cast<s32>(P<void>(nm::view::WrestlerView(man).match_info()).a);
            if ((nm::view::MatchInfoView(mi).ability_bits() & 0x1000) == 0) {
                if ((gf & 4) != 0) {
                    move_now = 0x55;
                    nm::view::WrestlerView(man).grab_flags() = 4;
                } else {
                    move_now = 0x54;
                }
            }
            native::gameplay_wrestler_set_move((s32)man, (s32)nm::view::WrestlerView(man).slot(), move_now);
            game::count_hit_stat_native(nm_arg<P<void>>((s32)man), nm_arg<P<void>>((s32)wrestler), nm_arg<u32>(1));
            return 1;
        }
    } else if ((gf & 0x100) == 0) {
        if ((gf & 0x200) != 0) move_now = 0x94;
        if ((gf & 0x400) != 0) move_now = 0x98;
        native::gameplay_wrestler_set_move((s32)man, (s32)nm::view::WrestlerView(man).slot(), move_now);
        game::count_hit_stat_native(nm_arg<P<void>>((s32)man), nm_arg<P<void>>((s32)wrestler), nm_arg<u32>(1));
        return 1;
    }
    nm::view::WrestlerView(man).tie_up_bits() = (u8)(tb | 2u);
    s32 mf = native::wrs_move_file_for_man((s32)wrestler, (s32)man, 0);
    native::gameplay_wrestler_set_move((s32)man, (s32)nm::view::WrestlerView(wrestler).slot(), mf);
    return 0;
}

// func_80133624 (wrestler_state_157_grappled_on_apron)
// Wrestler state handler (state 157, grappled on the apron): mirrors state 156 for the man being
// grabbed, and also sets place bit 0x1000 each frame.
void sls_wrestler_state_157_grappled_on_apron(P<void> step) {
    u32 his = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    nm::view::WrestlerView(his).area_bits() |= 0x1000u;
    his = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his).phase();
    s32 below2 = (phase < 2) ? 1 : 0;
    if (phase == 0) {
        native::gwm_place_ringside_grapple_pair((s32)step);
        u32 h2 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 np = nm::view::WrestlerView(h2).phase() + 1;
        nm::view::WrestlerView(h2).phase() = np;
    } else if (phase == 1) {
    } else {
        if (phase == 2) {
            native::maf_on_animation_ending((s32)step, 0x200);
        }
        return;
    }
    if (native::gta_step_short_slide((s32)step) != 0) {
        u32 h3 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 np2 = nm::view::WrestlerView(h3).phase() + 1;
        nm::view::WrestlerView(h3).phase() = np2;
    }
}

// func_8000F944 (load_picture_and_palette)
// Loads a picture file and/or a palette file into a picture pair, reallocating a buffer only when
// the file is larger than the default size (0x808 bytes for pictures, 0x20 for palettes).
void sls_load_picture_and_palette(P<void> pair, s32 picture, s32 palette) {
    if ((picture << 16) != 0) {
        const nm::FileInfo pic_info = native::files_info_native((u32)(picture & 0xFFFF));
        s32 pic_sz = pic_info.size;
        s32 old_pic = static_cast<s32>(P<void>(nm::view::PicturePairView(pair).picture()).a);
        bool need_alloc = (old_pic == 0);
        if (!need_alloc && pic_sz >= 0x809) {
            native::mem_heap_free(old_pic);
            nm::view::PicturePairView(pair).picture() = P<void>(0);            need_alloc = true;
        }
        if (need_alloc) {
            if (pic_sz < 0x808) pic_sz = 0x808;
            nm::view::PicturePairView(pair).picture() = P<void>(native::mem_heap_alloc(pic_sz));        }
        native::files_read_native(picture & 0xFFFF, static_cast<s32>(P<void>(nm::view::PicturePairView(pair).picture()).a));
    }
    if ((palette << 16) != 0) {
        const nm::FileInfo pal_info = native::files_info_native((u32)(palette & 0xFFFF));
        s32 pal_sz = pal_info.size;
        s32 old_pal = static_cast<s32>(P<void>(nm::view::PicturePairView(pair).palette()).a);
        bool need_alloc = (old_pal == 0);
        if (!need_alloc && pal_sz >= 0x21) {
            native::mem_heap_free(old_pal);
            nm::view::PicturePairView(pair).palette() = P<void>(0);            need_alloc = true;
        }
        if (need_alloc) {
            if (pal_sz < 0x20) pal_sz = 0x20;
            nm::view::PicturePairView(pair).palette() = P<void>(native::mem_heap_alloc(pal_sz));        }
        native::files_read_native(palette & 0xFFFF, static_cast<s32>(P<void>(nm::view::PicturePairView(pair).palette()).a));
    }
}

// func_80121B5C (find_select_box_of_id)
// Searches the select boxes for a Superstar id (low 15 bits) and writes the box and row where it
// was found; both are 0 if it is not present.
void sls_find_select_box_of_id(s32 id, P<s32> box, P<s32> row, s32 box_count, P<void> /*boxes*/) {
    s32 want = id & 0x7FFF;
    const s32 total = std::min(box_count, native::editor_box_count());
    for (s32 i = 0; i < total; ++i) {
        const s32 n = static_cast<s32>(native::editor_box_entry_count(i));
        for (s32 j = 0; j < n; ++j) {
            const s32 v = static_cast<s32>(static_cast<u16>(native::editor_box_entry_id(i, j)) & 0x7FFFu);
            if (v == want) {
                *box = i;
                nm::view::EditorPageView(row.a).cursor() = j;
                return;
            }
        }
    }
    *box = 0;
    nm::view::EditorPageView(row.a).cursor() = 0;
}

// func_8000BC10 (acquire_shared_palette_file)
// Same as sls_acquire_shared_file for palette files: in greyscale mode a newly loaded palette is
// converted to grey before use.
s32 sls_acquire_shared_palette_file(s32 file) {
    u32 cur = (u32)nm::ref<s32>(nm::addr::shared_files);
    u32 prev = 0;
    u16 file_lo = (u16)(file & 0xFFFF);
    while (cur != 0 && static_cast<u16>(nm::view::SharedFileView(cur).file()) != file_lo) {
        prev = cur;
        cur = (u32)static_cast<s32>(P<void>(nm::view::SharedFileView(cur).next()).a);
    }
    if (cur == 0) {
        cur = (u32)static_cast<s32>(native::mem_heap_alloc(0xC).a);
        if (prev == 0) {
            nm::ref<s32>(nm::addr::shared_files) = (s32)cur;
        } else {
            *P<s32>(prev) = (s32)cur;
        }
        nm::view::SharedFileView(cur).next() = P<void>(0);
        const nm::FileInfo info = native::files_info_native((u32)file_lo);
        s32 sz = info.size;
        s32 blk = static_cast<s32>(native::mem_heap_alloc(sz).a);
        nm::view::SharedFileView(cur).data() = P<void>(blk);
        native::files_read_native((s32)file_lo, blk);
        if (nm::greyscale_mode() == 1u) {
            native::agm_palette_to_greyscale(P<u16>(static_cast<s32>(P<void>(nm::view::SharedFileView(cur).data()).a)), (sz / 2) & 0xFFFF);
        }
        nm::view::SharedFileView(cur).file() = (s16)file;
        nm::view::SharedFileView(cur).users() = 0;
    }
    s32 res = static_cast<s32>(P<void>(nm::view::SharedFileView(cur).data()).a);
    nm::view::SharedFileView(cur).users() = (u16)(static_cast<u16>(nm::view::SharedFileView(cur).users()) + 1u);
    return res;
}

// func_80027514 (start_sound_effect)
// Starts a sound effect from the next (or default) sound bank. With `reuse`, a channel already
// playing the same sound is restarted instead of taking a free one. Returns the sound handle, 0 without a bank.
s32 sls_start_sound_effect(s32 sound, s32 volume, s32 pan, s32 reuse, s32 priority) {
    u32 bank = (u32)nm::ref<s32>(nm::addr::next_sound_bank);
    if (bank == 0) {
        bank = (u32)nm::ref<s32>(nm::addr::default_sound_bank);
        if (bank == 0) {
            nm::wave_data_now() = 0;
            return 0;
        }
    } else {
        nm::ref<s32>(nm::addr::next_sound_bank) = 0;
    }
    if (nm::wave_data_now() == 0) {
        nm::wave_data_now() = nm::view::SoundBankView(bank).sound_array();
    }
    s32 prio = priority;
    s32 res;
    if (reuse != 0 && nm::sound_channel_count() > 4) {
        u32 ch = (u32)nm::ref<s32>(nm::addr::sound_channels_b);
        s32 count = nm::sound_channel_count();
        bool found = false;
        for (s32 i = 4; i < count; ++i, ch += 0x13Cu) {
            if (nm::view::SoundChannelView(ch).sound() == (u16)sound && nm::view::SoundChannelView(ch).bank() == (s32)bank) {
                found = true;
                break;
            }
        }
        if (found) {
            if (prio == -1) {
                prio = *P<s32>(bank + (u32)(sound * 8) + 0x1C);
            }
            res = native::awa_restart_sound_on_channel((s32)ch, (s32)bank, sound, volume, pan, prio);
        } else {
            res = native::caa_start_sound_on_free_channel((s32)bank, sound, volume, pan, prio);
        }
    } else {
        res = native::caa_start_sound_on_free_channel((s32)bank, sound, volume, pan, prio);
    }
    nm::wave_data_now() = 0;
    return res;
}

// func_800DE58C (update_match_hud)
// Per-frame match HUD update: popups and counts, then the player panels (hidden in special match
// phases, cut scenes or when the HUD option is off), the Rumble countdown panel and HUD messages.
// Also advances the match frame counter.
void sls_update_match_hud(s32 skip) {
    if ((skip << 16) != 0) {
        return;
    }
    native::htm_update_hud_popups_and_counts();
    native::ui_tick_hud_count_message();
    u32 quad_obj = (u32)nm::ref<s32>(nm::addr::hud_extra_quad_draw_object);
    s32 mflags = nm::match_flags();
    *P<s32>(quad_obj) |= 0x80;
    if ((mflags & 0x02000000) != 0) {
        native::chs_hide_player_huds();
        u32 bone0 = (u32)nm::ref<s32>(nm::addr::hud_extra_bone_draw_object);
        if ((*P<s32>(bone0) & 0x80) == 0) {
            for (u32 i = 0; i < 5u; ++i) {
                u32 bo = (u32)*P<s32>(nm::addr::hud_extra_bone_draw_object + i * 0xDCu);
                *P<s32>(bo) |= 0x80;
            }
        }
        if ((nm::match_frames() & 0xCu) != 0) {
            *P<s32>((u32)nm::ref<s32>(nm::addr::hud_extra_quad_draw_object)) &= ~0x80;
        }
    } else if (native::sh_scene_word_bit_1_set() != 0) {
        native::chs_hide_player_huds();
        if ((nm::match_flags() & 0x02000000) == 0 && (nm::match_frames() & 0xCu) != 0) {
            *P<s32>((u32)nm::ref<s32>(nm::addr::hud_extra_quad_draw_object)) &= ~0x80;
        }
    } else if (nm::option_9469() == 0 && nm::hud_panels_enabled() != 0) {
        native::hooks_update_hud();
    } else {
        native::chs_hide_player_huds();
    }
    native::glc_slide_rumble_countdown_panel();
    native::htm_step_hud_message();
    nm::match_frames() = (u16)(nm::match_frames() + 1u);
}

// func_800F473C (ai_choose_both_on_apron)
// CPU planner for when both the CPU wrestler and the target are on the apron: chooses between striking,
// returning to his corner, moving away or re-entering the ring by chance, distance and recent plans.
void sls_ai_choose_both_on_apron(void) {
    if ((nm::match_rules() & 0x400) != 0 &&
        (nm::view::WrestlerView(nm::ai_wrestler_now()).control_flags() & 0x10u) != 0) {
        native::ai_set_plan(0x21);
        return;
    }
    if (native::ai_try_special_choosers() != 0) {
        return;
    }
    u32 w = (u32)nm::ref<s32>(nm::addr::ai_wrestler_now);
    u32 tgt = (u32)nm::ref<s32>(nm::addr::ai_target_now);
    // Same side of the ring: close range allows a strike, a corner return or a retreat; otherwise retreat or close in.
    if (nm::view::WrestlerView(w).zone_index() == nm::view::WrestlerView(tgt).zone_index()) {
        u32 ai = (u32)nm::ref<s32>(nm::addr::ai_record_now);
        if ((f64)nm::view::AiRecordView(ai).estimate_of_68() < nm::f64_170_5()) {
            if (native::core_chance_in_1000(0x12C) != 0) {
                native::ai_set_plan(6);
                return;
            }
            if ((nm::view::WrestlerView(nm::ai_wrestler_now()).area_bits() & 2u) != 0 &&
                (nm::view::AiRecordView(nm::ai_record_now()).ai_flags() & 0x20u) != 0 &&
                native::ai_off_own_corner() != 0) {
                native::ai_set_plan(0x3C);
                return;
            }
            if (native::core_chance_in_1000(0x12C) != 0) {
                if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::apron_retreat_chances + (u32)(nm::ai_personality() * 2))) != 0 &&
                    (native::chs_was_recent_plan(0x21, 0xA) << 24) == 0 &&
                    (native::chs_was_recent_plan(0x22, 0xA) << 24) == 0) {
                    native::ai_set_plan(0x23);
                    return;
                }
                if ((native::chs_was_recent_plan(0x23, 0xA) << 24) == 0 &&
                    (native::chs_was_recent_plan(0x24, 0xA) << 24) == 0) {
                    native::ai_set_plan(0x21);
                    return;
                }
            }
            if (native::core_chance_in_1000(0x96) != 0) {
                native::ai_set_plan(0x38);
            }
        } else {
            if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::apron_retreat_chances + (u32)(nm::ai_personality() * 2))) != 0 &&
                (native::chs_was_recent_plan(0x21, 0xA) << 24) == 0 &&
                (native::chs_was_recent_plan(0x22, 0xA) << 24) == 0) {
                native::ai_set_plan(0x23);
                return;
            }
            if (native::core_chance_in_1000(0x96) != 0) {
                native::ai_set_plan(0x38);
                return;
            }
            if ((native::chs_was_recent_plan(0x23, 0xA) << 24) == 0 &&
                (native::chs_was_recent_plan(0x24, 0xA) << 24) == 0) {
                native::ai_set_plan(0x21);
            }
        }
    } else {
        // Different sides: retreat on a roll, or re-enter when flagged as the illegal man.
        if (native::core_chance_in_1000((s32)*P<s16>(nm::addr::apron_retreat_chances + (u32)(nm::ai_personality() * 2))) != 0 &&
            (native::chs_was_recent_plan(0x21, 0xA) << 24) == 0 &&
            (native::chs_was_recent_plan(0x22, 0xA) << 24) == 0) {
            native::ai_set_plan(0x23);
        } else if ((nm::view::WrestlerView(nm::ai_wrestler_now()).control_flags() & 0x10u) != 0) {
            native::ai_set_plan(0x21);
        }
    }
}

// func_800FA5E0 (ai_pick_strike_at_rising_target)
// CPU helper: picks a strike at a rising target: wait if he is still getting up, sometimes a running
// strike or one of four special strikes, otherwise a weak or strong strike (6 or 9), or an approach (0x30) when too far.
s32 sls_ai_pick_strike_at_rising_target(void) {
    u32 ai = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    if (nm::view::AiRecordView(ai).target_situation() == 0x13) {
        native::ai_set_plan(0x37);
        return 1;
    }
    if (nm::f64_200_9() < (f64)nm::view::AiRecordView(ai).estimate_of_68() &&
        native::core_chance_in_1000(0x258) != 0 &&
        native::core_chance_in_1000((s32)*P<s16>(nm::addr::ai_rising_target_run_strike_chances + (u32)(nm::ai_chance_index() * 2))) != 0) {
        native::ai_set_plan(0xA);
        return 1;
    }
    s32 list_idx = 0;
    bool have_idx = false;
    if (nm::view::AiRecordView(nm::ai_record_now()).target_stamina_estimate() >= 0x64) {
        list_idx = (native::core_chance_in_1000(0x1F4) != 0) ? 9 : 6;
        if (nm::view::AiRecordView(nm::ai_record_now()).target_stamina_estimate() >= 0x64) {
            have_idx = true;
        }
    }
    if (!have_idx) {
        if ((nm::view::AiRecordView(nm::ai_record_now()).place_bits() & 1u) != 0 &&
            native::core_chance_in_1000(0xFA) != 0) {
            u32 ml = (u32)nm::view::AiRecordView(nm::ai_record_now()).move_list();
            if ((nm::view::MoveListRecView(ml).s1b20() & 0x8000) != 0) { native::ai_set_plan(0xB); return 1; }
            if ((nm::view::MoveListRecView(ml).s1b68() & 0x8000) != 0) { native::ai_set_plan(0xC); return 1; }
            if ((nm::view::MoveListRecView(ml).s1bb0() & 0x8000) != 0) { native::ai_set_plan(0xD); return 1; }
            if ((nm::view::MoveListRecView(ml).s1bf8() & 0x8000) != 0) { native::ai_set_plan(0xE); return 1; }
        }
        list_idx = (native::core_chance_in_1000(0x384) != 0) ? 9 : 6;
    }
    f64 est = (f64)nm::view::AiRecordView(nm::ai_record_now()).estimate_of_68();
    if (list_idx == 6) {
        if (nm::f64_200_10() < est) {
            native::ai_set_plan(0x30);
            return 1;
        }
        native::ai_set_plan(6);
        return 0;
    }
    if (list_idx == 9) {
        s32 plan = (nm::f64_200_11() < est) ? 0x30 : 9;
        native::ai_set_plan(plan);
        return 1;
    }
    return 0;
}

// func_801388B0 (wrestler_state_148_tagging_out_at_corner)
// Wrestler state handler (state 148, tagging out at the corner): phases 0 and 2 start animation 0x327C,
// slide towards the partner and drop any held object; phases 1 and 3 step the slide and wait for the animation to end.
void sls_wrestler_state_148_tagging_out_at_corner(P<void> step) {
    u32 his = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
    s32 phase = nm::view::WrestlerView(his).phase();
    s32 below2 = (phase < 2) ? 1 : 0;
    if (phase == 0 || phase == 2) {
        native::ama_start_animation(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0x327C, 2);
        u32 h2 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 ps = nm::view::WrestlerView(h2).partner_slot_c();
        native::glc2_start_placement_slide((s32)h2, (s32)(nm::addr::wrestler_records + (u32)(ps * 0x358)), 0);
        native::cfg_release_held_object(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
        u32 h3 = (u32)static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a);
        s32 np = nm::view::WrestlerView(h3).phase() + 1;
        nm::view::WrestlerView(h3).phase() = np;
    } else if (phase == 1 || phase == 3) {
        native::chs_step_timed_slide(P<void>(static_cast<s32>(P<void>(nm::view::StepContextView(step).his_record()).a)), 0);
        native::maf_on_animation_ending((s32)step, 0);
    } else {
    }
}

// func_8003BB44 (pfs_check_id)
// Controller Pak: re-reads the pak's id block (retrying once after a "pak changed" result) and
// compares it with the stored id. Returns 0 if it matches, 2 if a different pak is inserted, or an I/O error code.
s32 sls_pfs_check_id(P<void> pfs) {
    u8 id_block[0x20];
    u8 bank = nm::view::OSPfsView(pfs).activebank();
    if (bank != 0) {
        s32 sb = native::qcs_pfs_select_bank((s32)pfs, 0);
        if (sb == 2) {
            sb = native::qcs_pfs_select_bank((s32)pfs, 0);
        }
        if (sb != 0) {
            return sb;
        }
    }
    auto compare_id = [&]() -> s32 {
        for (u32 i = 0; i < 0x20u; ++i) {
            if (*P<u8>(pfs.a + 0xCu + i) != id_block[i]) {
                return 2;
            }
        }
        return 0;
    };
    s32 st = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 1, id_block);
    if (st != 0) {
        if (st == 2) {
            s32 st2 = native::gcf_cont_ram_read_host(static_cast<s32>(P<void>(nm::view::OSPfsView(pfs).queue()).a), nm::view::OSPfsView(pfs).channel(), 1, id_block);
            if (st2 == 0) {
                return compare_id();
            }
            return st2;
        }
        return st;
    }
    return compare_id();
}

// func_80113700 (build_text_grid_lines)
// Builds the six text lines of a text grid list into the line buffer (cached per list and choice).
// Returns the buffer, or 0 if a line's text is not available yet.
s32 sls_build_text_grid_lines(s32 list, s32 which) {
    if (nm::text_grid_built() == (which + (list << 8))) {
        return (s32)nm::addr::text_grid_lines;
    }
    u32 line_at = nm::addr::text_grid_lines;
    u32 entry_at = nm::addr::text_grid_line_lists + (u32)(list * 0xC);
    for (s32 i = 0; i < 6; ++i, line_at += 0x40u, entry_at += 2u) {
        u16 entry = *P<u16>(entry_at);
        if (entry == 0) {
            *P<s8>(line_at) = 0;
        } else {
            u32 s = (u32)native::story_card_text((s32)entry);
            if (*P<u8>(s) == 0) {
                return 0;
            }
            native::str_copy((s32)line_at, (s32)s);
        }
    }
    if (list == 4) {
        *P<s8>(nm::addr::text_grid_line_2_cut + (u32)(which * 4)) = 0;
    }
    nm::text_grid_built() = which + (list << 8);
    return (s32)nm::addr::text_grid_lines;
}

// func_80127048 (find_move_slot)
// Looks up the move slot table for an entry matching category, sub-group and slot; returns its
// byte at +0x64 (the terminating entry's byte if nothing matches).
s32 sls_find_move_slot(s32 category, s32 sub, s32 slot) {
    u32 entry = nm::addr::move_slot_table;
    for (;;) {
        u8 ec = nm::view::EffectDefinitionView(entry).kind();
        if (entry != nm::addr::move_slot_table && ec == 0xFFu) {
            break;
        }
        if ((s32)ec == category && (s32)nm::view::EffectDefinitionView(entry).group() == sub && (s32)nm::view::EffectDefinitionView(entry).flags() == slot) {
            break;
        }
        entry += 0x68u;
    }
    return static_cast<s32>(nm::view::PartEntryByteView(entry).byte_64());
}

// func_801456FC (count_head_to_head_wins)
// League tie-break helper: recomputes each group entry's points from head-to-head results (2 for a
// win, 1 for a draw). The result index arrives in register t2.
void sls_count_head_to_head_wins(s32 results, P<s32> group) {
    s32 t2 = 0;
    s16 ec = nm::entrant_count();
    if (ec <= 0) {
        return;
    }
    u32 res_addr = (u32)(results + t2 * 2);
    u32 grp_at = (u32)group;
    for (s32 i = 0; i < nm::entrant_count(); ++i, grp_at += 0x10u) {
        nm::view::HeadToHeadGroupView(grp_at).points() = 0;
        for (s32 j = 0; j < nm::entrant_count(); ++j) {
            if (t2 >= 0) {
                s32 g = *P<s32>(grp_at);
                u16 r = *P<u16>(res_addr);
                if (g < j && r == 1u) {
                    nm::view::HeadToHeadGroupView(grp_at).points() += 2;
                } else if (j < g && r == 2u) {
                    nm::view::HeadToHeadGroupView(grp_at).points() += 2;
                } else if (r == 3u) {
                    nm::view::HeadToHeadGroupView(grp_at).points() += 1;
                }
            }
        }
    }
}

// func_800EC1C4 (superstar_free_for_story)
// Returns -1 if the Superstar is free to be cast in the story: not a story champion, not in any
// chapter's cast and not on the entrant list. Otherwise 0.
s32 sls_superstar_free_for_story(s32 id) {
    s32 want = id & 0xFFF;
    for (s32 i = 0; i < 4; ++i) {
        if (want == *P<u16>(nm::addr::story_champion + (u32)(i * 2))) {
            return 0;
        }
    }
    for (s32 j = 0; j < 0xA; ++j) {
        u32 cast = nm::addr::story_chapter_men + (u32)(j * 0xA);
        for (s32 k = 0; k < 4; ++k) {
            if (want == (*P<u16>(cast + (u32)(k * 2)) & 0xFFF)) {
                return 0;
            }
        }
    }
    for (s32 pos = 0; pos < 0x65; ++pos) {
        if (want == *P<u16>(nm::addr::entrant_ids + (u32)(pos * 2))) {
            return 0;
        }
    }
    return -1;
}

// func_801085D8 (ai_plan_88_running_dive_from_apron)
// CPU plan 88 (running dive from the apron): holds run, then once in the running situation and
// close enough presses the dive (or dodges if the target is in situation 0x30); abandons the plan if the run stops.
void sls_ai_plan_88_running_dive_from_apron(void) {
    u32 ai = (u32)nm::ref<s32>(nm::addr::ai_record_now);
    s32 step = nm::view::AiRecordView(ai).plan_step();
    if (step == 0) {
        nm::view::AiRecordView(ai).buttons_held() = 4;
        s32 next = step + 1;
        nm::view::AiRecordView(ai).plan_step() = next;
    } else if (step == 1) {
        if (nm::view::AiRecordView(ai).own_situation() == 2) {
            u32 lvl = (u32)nm::view::AiRecordView(ai).level_values();
            f32 est = nm::view::AiRecordView(ai).estimate_of_68();
            if (est < nm::view::LevelMetricRecView(lvl).f60()) {
                if (nm::view::AiRecordView(ai).target_situation() == 0x30) {
                    nm::view::AiRecordView(ai).buttons_pressed() = 0xF00;
                } else {
                    s32 cur_step = nm::view::AiRecordView(ai).plan_step();
                    nm::view::AiRecordView(ai).buttons_pressed() = (s16)0x8000u;
                    nm::view::AiRecordView(ai).buttons_held() = (s16)0x8000u;
                    s32 next = cur_step + 1;
                    nm::view::AiRecordView(ai).plan_step() = next;
                }
            }
        } else {
            native::ai_set_plan(0);
        }
    } else if (step == 2) {
        if (nm::view::AiRecordView(ai).own_situation() != 0x1A) {
            native::ai_set_plan(0);
        }
    } else {
    }
}

// func_8014194C (open_field_editor)
// Opens the editor for a profile field: label 0x20 opens a choice list seeded from the row's current
// value; other labels build an editable text field (returning to the previous screen if that fails).
s32 sls_open_field_editor(s32 label) {
    s16 cur = nm::profile_page_cursor();
    u32 row = (u32)static_cast<s32>(nm::profile_page_rows()) + (u32)(cur * 0x88);
    if (label == 0x20) {
        native::glc_open_row_choice_list(0x20);
        nm::choice_list_kept_choice() = static_cast<u16>(nm::view::MenuRowView(row).list_top());
        s32 rlbl = (s32)nm::view::MenuRowView(row).label();
        if (rlbl >= 0x5104 && rlbl < 0x5106) {
            nm::view::MenuRowView(row).y() = 0.0f;        } else if (rlbl == 0x510A) {
            u8 b79 = nm::view::MenuRowView(row).field_79();
            nm::choice_list_kept_choice() = (u16)b79;
            nm::ref<s16>(nm::addr::choice_list_value_1) = (s16)((s32)(static_cast<u16>(nm::view::MenuRowView(row).word_78()) << 16) >> 24);
            nm::ref<s16>(nm::addr::choice_list_value_2) = (s16)nm::view::MenuRowView(row).field_7b();
            nm::ref<s16>(nm::addr::choice_list_value_3) = (s16)((s32)(static_cast<u16>(nm::view::MenuRowView(row).word_7a()) << 16) >> 24);
            nm::view::MenuRowView(row).list_top() = (u16)b79;
            nm::view::MenuRowView(row).list_count() = 0;
        } else {
            s8 top = (s8)native::menu_list_top_for_cursor((s32)row);
            nm::view::MenuRowView(row).value() = top;
            nm::view::MenuRowView(row).stored_choice() = top;
            nm::view::MenuRowView(row).choice() = top;
        }
        return 0x20;
    }
    if (native::htm_make_field_text(label) == 0) {
        s16 hc = nm::screen_history_count();
        s16 ms = nm::menu_screen();
        if (hc > 0) {
            nm::screen_history_count() = (s16)(hc - 1);
        }
        return (s32)ms;
    }
    return 0x1E;
}

// func_80141D50 (set_model_part_colours)
// Applies chosen colours to a model part of scene actor 0: for each colour slot enabled in `mask`,
// stores the colour table value in the part's looks entry (slots from 2 up go to entry 0x11).
void sls_set_model_part_colours(s32 part, s32 mask, P<u8> colours) {
    u8 kind = *P<u8>(nm::addr::parts_page_part_kind + (u32)(part * 0xA));
    if (kind == 0xFFu) {
        return;
    }
    s32 looks = native::util_actor_looks(0);
    s32 part2 = (kind == 0x41u) ? 0 : ((kind == 0x81u) ? 0xD : part);
    s32 entry = native::mn_looks_part_entry(part2, looks);
    s32 cnt = *P<s8>(nm::addr::parts_page_part_colour_count + (u32)(part * 0xA));
    u32 col_ptr = (u32)colours;
    for (s32 i = 0; i < cnt; ++i) {
        if (i == 2) {
            entry = nm_arg<s32>(native::mn_looks_part_entry(0x11, native::util_actor_looks(0)));
        }
        if (((mask >> (i & 31)) & 1) != 0) {
            u8 c = *P<u8>(col_ptr);
            col_ptr += 1u;
            *P<u8>(entry + (i & 1) + 1) = *P<u8>(nm::addr::colour_table + (u32)c);
        }
    }
}

// func_8000C398 (load_mesh)
// Loads a mesh file into a model part: reads the header counts, allocates point and command
// buffers (from the heap or the part's pool), converts the points and writes the triangle and palette commands.
void sls_load_mesh(P<void> part, s32 file) {
    native::files_read_native(file & 0xFFFF, (s32)nm::addr::mesh_file_buffer);
    u8 raw_pc = nm::mesh_header_point_count();
    nm::view::ModelPartView(part).flag_6() = (s8)(raw_pc & 0x80u);
    u8 pc_u = (u8)(raw_pc & 0x7Fu);
    nm::mesh_header_point_count() = pc_u;
    nm::view::ModelPartView(part).loaded() = 1;
    nm::view::ModelPartView(part).point_count() = pc_u;
    nm::view::ModelPartView(part).triangle_count() = nm::mesh_header_triangle_count();
    u8 gs = nm::mesh_header_group_sizes();
    nm::view::ModelPartView(part).first_group_size() = (s8)(gs >> 4);
    nm::view::ModelPartView(part).second_group_size() = (s8)(gs & 0xFu);
    s32 pool = nm::view::ModelPartView(part).pool();
    s32 pt_cnt = (s32)nm::view::ModelPartView(part).point_count();
    s32 tri_cnt = (s32)nm::view::ModelPartView(part).triangle_count();
    if (pool == 0 && pt_cnt > 0 && tri_cnt > 0) {
        native::gta_allocate_part_buffers((s32)part, pt_cnt, tri_cnt, 0x18);
    } else {
        if (pt_cnt > 0) {
            nm::view::ModelPartView(part).points() = nm_arg<s32>(native::eng_alloc_pool_points(P<void>(nm::view::ModelPartView(part).pool()), pt_cnt & 0xFFFF));
        }
        u8 tri_u = static_cast<u8>(nm::view::ModelPartView(part).triangle_count());
        s32 tri_s = (s32)(s8)tri_u;
        if (tri_s > 0) {
            u32 cmd_cnt = (((u32)(tri_s + (s32)((u32)tri_u << 24 >> 31)) >> 1) + 5u) & 0xFFFFu;
            nm::view::ModelPartView(part).triangle_commands() = native::eng_alloc_pool_commands(P<void>(nm::view::ModelPartView(part).pool()), (s32)cmd_cnt);
            nm::view::ModelPartView(part).commands() = nm_arg<s32>(native::eng_alloc_pool_commands(P<void>(nm::view::ModelPartView(part).pool()), 0x18));
        }
    }
    // Safe OOM guard: never write mesh vertices or display-list commands to address 0 if a pool overflows.
    const bool pts_bad  = (pt_cnt > 0 && nm::view::ModelPartView(part).points() == 0);
    const bool cmds_bad = (tri_cnt > 0 && (nm::view::ModelPartView(part).triangle_commands() == 0 || nm::view::ModelPartView(part).commands() == 0));
    if (pts_bad || cmds_bad) {
        const u32 p_used = pool ? static_cast<u32>(nm::view::MeshPoolView(P<void>(pool)).points_used()) : 0u;
        const u32 p_room = pool ? static_cast<u32>(nm::view::MeshPoolView(P<void>(pool)).point_room()) : 0u;
        const u32 c_used = pool ? static_cast<u32>(nm::view::MeshPoolView(P<void>(pool)).commands_used()) : 0u;
        const u32 c_room = pool ? static_cast<u32>(nm::view::MeshPoolView(P<void>(pool)).command_room()) : 0u;
        std::fprintf(stderr, "[mesh_pool] overflow loading mesh file 0x%04X (need %d pts, %d tris; pool %u/%u pts, %u/%u cmds) -- skipping part\n",
                     unsigned(file & 0xFFFF), pt_cnt, tri_cnt, p_used, p_room, c_used, c_room);
        nm::view::ModelPartView(part).point_count() = 0;
        nm::view::ModelPartView(part).triangle_count() = 0;
        nm::view::ModelPartView(part).points() = 0;
        nm::view::ModelPartView(part).triangle_commands() = 0;
        nm::view::ModelPartView(part).commands() = 0;
        return;
    }
    if (nm::view::ModelPartView(part).point_count() > 0) {
        native::ssd_convert_mesh_points(P<s16>(nm::view::ModelPartView(part).points()), (s32)nm::addr::mesh_file_buffer);
    }
    if (nm::view::ModelPartView(part).triangle_count() > 0) {
        native::agm_write_mesh_triangle_list((s32)part, (s32)nm::addr::mesh_file_buffer);
        native::hfs_write_part_palette_commands((s32)part);
    }
}

} // namespace native
