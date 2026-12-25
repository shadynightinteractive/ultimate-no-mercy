// native_rom_save_story.cpp -- Clean native C++ Story Mode, save image,
// Controller Pak/Flash persistence, screen history, and unlocks (Batch 62: 45 functions).
// Main groups: flash page/sector arithmetic and write cursor, flash and Controller Pak save
// I/O, saved-progress loading and clearing, story participant/chart/title helpers, and the
// menu screen history.

#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_rom_direct.h"
#include "nm_globals.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "native_direct_call.h"

extern "C" {
void osCreateMesgQueue_recomp(uint8_t* rdram, recomp_context* ctx);
void osFlashInit_recomp(uint8_t* rdram, recomp_context* ctx);
void osFlashSectorErase_recomp(uint8_t* rdram, recomp_context* ctx);

void func_80034440(uint8_t* rdram, recomp_context* ctx); // os_writeback_dcache
}

namespace {

// Flash & save globals
constexpr u32 kAddrSavePakPfs = nm::addr::save_pak_pfs;

// Signed 32-bit read from game memory.
inline s32 rd_s32(u32 addr) { return static_cast<s32>(nm::ref<s32>(addr)); }
// Signed 32-bit write to game memory.
inline void wr_s32(u32 addr, s32 v) { nm::ref<s32>(addr) = v; }

} // namespace

namespace native {

// func_80003E90 (flash_page_sector)
// Flash sector (0-7) containing a page: pages are masked to 10 bits and grouped 128 per sector.
u32 save_flash_page_sector(s32 page) {
    return static_cast<u32>(page & 0x3FF) >> 7;
}

// func_80003EA4 (flash_sector_first_page)
// First page number of a flash sector (sector index wraps at 8).
s32 save_flash_sector_first_page(s32 sector) {
    return (sector & 7) << 7;
}

// func_80003EB0 (flash_sector_distance)
// Number of sectors from from_page's sector forward to to_page's sector, wrapping around the 8-sector ring.
s32 save_flash_sector_distance(s32 from_page, s32 to_page) {
    const s16 from_sec = static_cast<s16>(save_flash_page_sector(static_cast<s32>(static_cast<s16>(from_page))));
    s16 to_sec = static_cast<s16>(save_flash_page_sector(static_cast<s32>(static_cast<s16>(to_page))));
    if (to_sec < from_sec) {
        to_sec = static_cast<s16>(to_sec + 8);
    }
    return static_cast<s32>(static_cast<s16>(to_sec - from_sec));
}

// func_80003F18 (set_flash_stop_page)
// Records the page holding the oldest save data, where circular writing must stop.
void save_set_flash_stop_page(s32 page) {
    nm::flash_oldest_page() = static_cast<s16>(page);
}

// func_80003F24 (set_flash_resume_page)
// Records the page from which flash writing resumes.
void save_set_flash_resume_page(s32 page) {
    nm::flash_resume_page() = static_cast<s16>(page);
}

// func_80003F30 (set_flash_next_page)
// Sets the page the next flash write will use.
void save_set_flash_next_page(s32 page) {
    nm::ref<s16>(nm::addr::flash_next_page) = static_cast<s16>(page);
}

// func_80003F3C (move_flash_write_to_next_sector)
// Moves the write cursor to the first page of the sector after the resume page and returns that page.
s32 save_move_flash_write_to_next_sector(void) {
    const s32 resume = static_cast<s32>(nm::flash_resume_page());
    const s32 next_sec = static_cast<s32>(static_cast<s16>(save_flash_page_sector(resume) + 1u));
    const s16 first = static_cast<s16>(save_flash_sector_first_page(next_sec));
    nm::ref<s16>(nm::addr::flash_next_page) = first;
    return static_cast<s32>(first);
}

// func_80003F84 (next_flash_write_page)
// Returns the page to write next and advances the cursor (wrapping to 0 at page 0x3FE).
// Returns -1 when the cursor sits at the start of the sector that still holds the oldest data.
s32 save_next_flash_write_page(void) {
    const u16 cur = nm::flash_next_page();
    if ((cur & 0x7Fu) == 0u) {
        const s16 cur_sec = static_cast<s16>(save_flash_page_sector(static_cast<s32>(static_cast<s16>(cur))));
        const s16 old_sec = static_cast<s16>(save_flash_page_sector(static_cast<s32>(nm::flash_oldest_page())));
        if (cur_sec == old_sec) {
            return -1;
        }
    }
    const u16 next = static_cast<u16>(cur + 1u);
    nm::flash_next_page() = (static_cast<s16>(next) >= 0x3FE) ? 0u : next;
    return static_cast<s32>(static_cast<s16>(cur));
}

// func_800044D8 (erase_flash_sector)
// Erases the flash sector containing `page`, retrying up to four times; returns the last result (0 = success).
s32 save_erase_flash_sector(s32 page) {
    s32 res = 0;
    for (s32 tries = 0; tries < 4; ++tries) {
        res = native::os_flash_sector_erase(static_cast<s32>(static_cast<s16>(page)));
        if (res == 0) break;
    }
    return res;
}

// func_80004B7C (read_save_block_from_flash)
// Reads one flash page and, unless the read failed (-1), copies up to 0x78 bytes of it into
// slot `block` of the in-memory save image. Returns the read result.
s32 save_read_block_from_flash(s32 page, s32 block, s32 length) {
    const s16 read_res = static_cast<s16>(
        native::hfs_read_flash_page(static_cast<s32>(static_cast<s16>(page))));
    if (read_res != -1) {
        s16 len = static_cast<s16>(length);
        if (len >= 0x79) len = 0x78;
        if (len > 0) {
            native::mem_copy_memory(
                static_cast<s32>(nm::addr::flash_read_page_data),
                static_cast<s32>(nm::flash_save_image()) + static_cast<s32>(static_cast<s16>(block)) * 0x78,
                static_cast<s32>(len));
        }
    }
    return static_cast<s32>(read_res);
}

// func_80004C28 (open_flash_save)
// Opens the flash save: initialises the flash driver and its message queue on first use, records
// the image pointer and size, then finds the header (formatting if absent) and maps the save blocks.
// Returns -1 when no valid save could be found or created.
s32 save_open_flash(s32 image, s32 size) {
    if (nm::flash_first_open() != 0u) {
        native::os_flash_init();
        native::os_create_mesg_queue(
            static_cast<s32>(nm::addr::flash_message_queue),
            static_cast<s32>(nm::addr::flash_queue_message), 1);
        nm::flash_first_open() = 0u;
    }
    nm::flash_save_image() = static_cast<s32>(image);
    nm::flash_save_size() = static_cast<s32>(size);
    s32 res = native::brc_find_flash_header();
    if (res == -1) {
        res = native::hfs_format_flash_save();
    }
    if (res != -1) {
        native::ssd_map_flash_save_blocks();
    }
    return res;
}

// func_80004CCC (forget_flash_save_image)
// Clears the remembered flash save image pointer and size. Always returns 0.
s32 save_forget_flash_image(void) {
    nm::flash_save_image() = static_cast<s32>(0);
    nm::flash_save_size() = static_cast<s32>(0);
    return 0;
}

// func_80025C48 (weapon_kind_unlocked)
// Returns 1 if the weapon kind is available. Kinds in the 12-entry locked list are available only
// when their bit in the locked-weapon mask is clear; kinds not in the list are always available.
s32 save_weapon_kind_unlocked(s32 kind) {
    const u16 locked = nm::locked_weapon_bits();
    for (s32 i = 0; i < 12; ++i) {
        if (kind == static_cast<s32>(*P<u8>(nm::addr::locked_weapon_kinds + static_cast<u32>(i)))) {
            return ((locked & static_cast<u16>(1u << i)) == 0u) ? 1 : 0;
        }
    }
    return 1;
}

// func_800E3934 (saved_story_record)
// Address of the story record inside the save image (image base + 0x6D5C).
s32 save_saved_story_record(void) {
    return rd_s32(nm::addr::save_image) + 0x6D5C;
}

// func_800E3944 (write_save_now)
// Writes the save image out immediately via the gameplay save routine (tail call).
void save_write_now(void) {
    native::gameplay_save_write();
}

// func_800E3960 (load_saved_progress)
// Copies the saved in-progress state out of the save image into live globals: match type, venue,
// entrant count, and progress kind (-1 when the stored kind is 8 or above). Returns the story byte.
u32 save_load_saved_progress(void) {
    const u32 img = static_cast<P<void>>(nm::save_image()).a;
    const u8 story = nm::view::SaveImageView(img).story();
    const u8 kind = nm::view::SaveImageView(img).saved_progress_kind();
    const u8 venue = nm::view::SaveImageView(img).progress_byte_2();
    const u8 entrants_m1 = nm::view::SaveImageView(img).entrant_count_less_1();
    nm::match_type() = static_cast<s32>(story);
    wr_s32(nm::addr::tournament_venue, static_cast<s32>(venue));
    nm::entrant_count() = static_cast<s16>(entrants_m1 + 1u);
    wr_s32(nm::addr::saved_progress_kind, (kind >= 8u) ? -1 : static_cast<s32>(kind));
    return static_cast<u32>(story);
}

// func_800E39C0 (load_story_rules_from_save)
// Unpacks the saved story rule set (image + 0x6F94) into the rules page choices.
void save_load_story_rules(void) {
    native::qcs_unpack_rules(rd_s32(nm::addr::save_image) + 0x6F94, static_cast<s32>(nm::addr::rules_page_choices));
}

// func_800E3DD0 (load_story_in_progress)
// Restores a story in progress: general progress, story picks, story records, and rules.
void save_load_story_in_progress(void) {
    save_load_saved_progress();
    const u32 story = static_cast<P<void>>(nm::save_image()).a + 0x6F90u;
    native::hfs_load_story_picks(static_cast<s32>(story + 8u));
    native::ssd_unpack_story_records(static_cast<s32>(story + 0x38u));
    native::qcs_unpack_rules(static_cast<s32>(story + 4u), static_cast<s32>(nm::addr::rules_page_choices));
}

// func_800E3F28 (clear_saved_progress)
// Wipes the 0x88-byte saved-progress block, marks the progress kind as none (0xFF), and saves.
void save_clear_saved_progress(void) {
    const u32 img = static_cast<P<void>>(nm::save_image()).a;
    native::mem_zero_bytes(static_cast<s32>(img + 0x6F90u), 0x88);
    nm::view::SaveImageView(img).saved_progress_kind() = static_cast<s8>(0xFF);
    save_write_now();
}

// func_800E4AC0 (close_save_image)
// Frees the save image block, clears its pointer, and frees the Controller Pak note list.
void save_close_image(void) {
    native::mem_heap_free(P<void>(nm::save_image_block()));
    wr_s32(nm::addr::save_image_block, 0);
    native::misc_free_pak_notes();
}

// func_800E5398 (close_save_image_800E5398)
// Second entry point that simply closes the save image.
void save_close_image_2(void) {
    save_close_image();
}

// func_800E4BA4 (take_save_lock)
// Takes the shared lock and stores its queue handle as the save lock.
void save_take_lock(void) {
    wr_s32(nm::addr::save_lock_queue, native::misc_take_shared_lock());
}

// func_800E4BC8 (release_save_lock)
// Releases the shared lock and clears the save lock handle.
void save_release_lock(void) {
    native::sh_release_shared_lock();
    wr_s32(nm::addr::save_lock_queue, 0);
}

// func_800E52A0 (repair_save_pak_id)
// Repairs the Controller Pak ID under the save lock, invalidates the cached pak channel,
// and returns the pak file system result.
s32 save_repair_pak_id(void) {
    save_take_lock();
    nm::pfs_result() = static_cast<s32>(native::gta_pfs_repair_id(static_cast<s32>(kAddrSavePakPfs)));
    native::util_empty_800E4BEC();
    nm::pak_channel() = static_cast<s8>(0xFF);
    save_release_lock();
    return static_cast<s32>(nm::pfs_result());
}

// func_800E547C (write_save_to_pak)
// Flushes the data cache, then writes the 0x2300-byte save buffer to the pak note. Stores and returns the result.
s32 save_write_to_pak(void) {
    native::rom_os_writeback_dcache();
    const s32 res = native::rom_pfs_read_write_file(static_cast<u32>(static_cast<s32>(kAddrSavePakPfs)), rd_s32(nm::addr::pak_note_number), (u8)1, 0, 0x2300, static_cast<u32>(rd_s32(nm::addr::pak_buffer)));
    nm::pfs_result() = static_cast<s32>(res);
    return res;
}

// func_800E56DC (read_save_from_pak)
// Invalidates the data cache, then reads the 0x2300-byte save from the pak note into the buffer.
// Stores and returns the result.
s32 save_read_from_pak(void) {
    native::rom_os_inval_dcache();
    const s32 res = native::rom_pfs_read_write_file(static_cast<u32>(static_cast<s32>(kAddrSavePakPfs)), rd_s32(nm::addr::pak_note_number), (u8)0, 0, 0x2300, static_cast<u32>(rd_s32(nm::addr::pak_buffer)));
    nm::pfs_result() = static_cast<s32>(res);
    native::util_empty_800E4BEC();
    return static_cast<s32>(nm::pfs_result());
}

// func_800E5AF8 (gb_save_buffer)
// Returns the pointer to the Game Boy cartridge save buffer.
s32 save_gb_buffer(void) {
    return rd_s32(nm::addr::gb_save_buffer);
}

// func_800E5BF4 (write_gb_save_flags)
// Writes the 0x20-byte flag block (buffer + 0x20) to Game Boy cartridge RAM at 0xA020.
s32 save_write_gb_flags(void) {
    return native::ssd_write_gb_cart_ram(0, rd_s32(nm::addr::gb_save_buffer) + 0x20, 0xA020, 0x20);
}

// func_800EBE0C (set_story_participant)
// Changes the current story participant (low 12 bits = wrestler, bits 12-13 = costume), remembering
// the previous one. For championships 1 and 6 the partner and partner costume are stored too.
// No effect when the wrestler id is unchanged.
void save_set_story_participant(s32 id, s32 partner) {
    const u16 prev = nm::story_participant();
    const u16 next_id = static_cast<u16>(id & 0xFFF);
    if (next_id == prev) return;

    nm::story_previous_participant() = prev;
    nm::story_participant() = next_id;
    const u8 prev_cost = nm::story_participant_costume();
    nm::story_participant_costume() = static_cast<u8>((id >> 12) & 3);
    nm::story_previous_participant_costume() = prev_cost;

    const u8 champ = nm::story_championship();
    if (champ == 1u || champ == 6u) {
        nm::ref<s16>(nm::addr::story_partner_participant) = static_cast<s16>(partner & 0xFFF);
        nm::ref<s8>(nm::addr::story_partner_participant_costume) = static_cast<s8>((partner >> 12) & 3);
    }
}

// func_800EC168 (story_chapter_man)
// Resolves a story chapter cast code to a wrestler id. The high nibble selects the chapter record;
// with bit 2 clear the low nibble indexes it directly, otherwise the match-role lookup decides.
u32 save_story_chapter_man(s32 code) {
    const u32 rec = nm::addr::story_chapter_men + static_cast<u32>(((code & 0xF0) >> 4) * 0xA);
    if ((code & 4) == 0) {
        return static_cast<u32>(*P<u16>(rec + static_cast<u32>((code & 0xF) * 2)));
    }
    return static_cast<u32>(static_cast<s32>(native::caa_story_match_role_man(code, static_cast<s32>(rec))) & 0xFFFF);
}

// func_800ECC70 (story_chart_node)
// Story chart node index for a row and column of the current championship's chart.
s32 save_story_chart_node(s32 row, s32 column) {
    const u32 idx = static_cast<u32>(static_cast<s32>(nm::story_championship()) * 0xE + row);
    return static_cast<s32>(*P<u16>(nm::addr::story_chapter_starts + idx * 2u)) + column;
}

// func_800ECCA0 (story_node_seen)
// Nonzero if the given story node's bit is set in the nodes-seen bitmap.
s32 save_story_node_seen(s32 node) {
    return static_cast<s32>(*P<u8>(nm::addr::story_nodes_seen + static_cast<u32>(node >> 3))) & (1 << (node & 7));
}

// func_800ECCC4 (set_story_node_seen)
// Marks a story node as seen in the bitmap.
void save_set_story_node_seen(s32 node) {
    const u32 addr = nm::addr::story_nodes_seen + static_cast<u32>(node >> 3);
    *P<u8>(addr) = static_cast<u8>(*P<u8>(addr) | static_cast<u8>(1u << (node & 7)));
}

// func_800ECE78 (story_node_championship)
// Championship (0-6) of the saved story node, or -1 when no node is saved or the value is out of range.
s32 save_story_node_championship(void) {
    const u32 rec = static_cast<u32>(save_saved_story_record());
    const u16 node = *P<u16>(rec);
    if (node == 0u) return -1;
    const s32 chapter = native::rom_story_node_chapter(static_cast<s32>(node));
    const s32 champ = (chapter >> 4) & 0xF;
    return (champ < 7) ? champ : -1;
}

// func_800ECEC8 (story_title_cleared)
// Returns whether the given title's story has been cleared, by testing its flag bit.
s32 save_story_title_cleared(s32 title) {
    const u8 bit = *P<u8>(nm::addr::story_title_cleared_flag_bits + static_cast<u32>(title));
    return native::core_flag_bit_set(static_cast<s32>(bit)) & 0xFF;
}

// func_800ED0D8 (resume_story)
// Resumes a saved story. On success sets story phase 0, advances the story, selects nameplate
// font 6 and returns the next screen; otherwise sets phase 2 and returns screen 0x16.
s32 save_resume_story(void) {
    if (native::hfs_continue_saved_story() != 0) {
        nm::ref<s16>(nm::addr::story_phase) = 0;
        const s32 next_screen = native::lkd_advance_story();
        native::nameplate_font(6);
        return static_cast<s32>(next_screen);
    } else {
        nm::ref<s16>(nm::addr::story_phase) = 2;
        return 0x16;
    }
}

// func_800ED210 (record_story_champion)
// Marks the current championship's story as cleared (saving the flag bits the first time) and
// records the story champion and partner, with costumes, as the title holders.
void save_record_story_champion(void) {
    const s32 champ = static_cast<s32>(nm::story_championship());
    if (save_story_title_cleared(champ) == 0) {
        const u8 bit = *P<u8>(nm::addr::story_title_cleared_flag_bits + static_cast<u32>(champ));
        native::core_set_flag_bit(static_cast<s32>(bit));
        native::misc_store_flag_bits_in_save();
    }
    native::wr_set_title_holder(static_cast<s32>(nm::story_championship()), static_cast<s32>(nm::story_champion()), static_cast<s32>(nm::ref<s8>(nm::addr::story_cast_costumes)), static_cast<s32>(nm::story_partner()), static_cast<s32>(nm::ref<s8>(nm::addr::story_partner_costume)));
}

// func_800EE3C4 (story_match_place)
// Maps a story match place to a location code: place 5 = the arena itself, 6 = arena + 10,
// anything else = place + 20.
s32 save_story_match_place(s32 arena, s32 place) {
    if (place == 5) return arena;
    if (place == 6) return arena + 0xA;
    return place + 0x14;
}

// func_800EE4FC (story_value_code)
// Story value code for index n. 0x10 and 0x11 are computed from the current node's value nibble
// (plain, or shifted by 10) with 0x200 set; other indices come from the value-code table.
u32 save_story_value_code(s32 n) {
    if (n == 0x10) {
        return static_cast<u32>((nm::view::StoryNodeFlagsView(nm::story_node_now()).value_code() & 0xFu) | 0x200u);
    }
    if (n == 0x11) {
        return static_cast<u32>(((nm::view::StoryNodeFlagsView(nm::story_node_now()).value_code() + 0xAu) & 0xFu) | 0x200u);
    }
    return static_cast<u32>(*P<u16>(nm::addr::story_value_codes + static_cast<u32>(n * 2)));
}

// func_8010A158 (save_return_screen)
// Remembers the current menu screen and its cursor as the screen to return to.
void save_return_screen(void) {
    const u16 scr = static_cast<u16>(nm::menu_screen());
    const u16 cur = static_cast<u16>(nm::view::MenuScreenView(nm::addr::menu_records)[static_cast<s16>(scr)].cursor());
    nm::return_screen() = static_cast<s16>(scr);
    nm::return_screen_cursor() = cur;
}

// func_8010B5A8 (clear_screen_history)
// Empties the 64-entry screen history.
void save_clear_screen_history(void) {
    nm::screen_history_count() = 0;
    for (u32 i = 0; i < 64u; ++i) {
        *P<s16>(nm::addr::screen_history + i * 2u) = 0;
    }
}

// func_8010B5D4 (push_screen_history)
// Appends a screen (low byte) and cursor (high byte) to the screen history; the count wraps to 0 after 64 entries.
void save_push_screen_history(s32 screen, s32 cursor) {
    s16 cnt = nm::screen_history_count();
    if (cnt < 0) {
        cnt = 0;
        nm::screen_history_count() = 0;
    }
    const u16 idx = static_cast<u16>(cnt);
    const s16 next = static_cast<s16>(idx + 1u);
    *P<s16>(nm::addr::screen_history + static_cast<u32>(static_cast<s16>(idx)) * 2u) =
        static_cast<s16>(screen | (cursor << 8));
    nm::screen_history_count() = (next >= 0x40) ? 0 : next;
}

// func_8010CF04 (set_belt_carrier)
// Records who carries a belt for entrance slot `entry`: wrestler id, costume and belt kind.
// When belt is 0 the kind becomes 7 for wrestler id 2, or 8 if the wrestler has ability 0x29.
// Returns (kind + 1) & 0x1F shifted into bits 8-12.
s32 save_set_belt_carrier(s32 id, s32 costume, s32 entry, s32 belt) {
    s32 kind = belt;
    if (kind == 0) {
        if (id == 2) {
            kind = 7;
        } else {
            if (native::misc_superstar_ability(id, 0x29) != 0) {
                kind = 8;
            }
        }
    }
    *P<s16>(nm::addr::belt_carrier_superstars + static_cast<u32>(entry * 2)) = static_cast<s16>(id);
    *P<s8>(nm::addr::belt_carrier_costumes + static_cast<u32>(entry)) = static_cast<s8>(costume & 3);
    *P<s8>(nm::addr::belt_carrier_titles + static_cast<u32>(entry)) = static_cast<s8>(kind);
    return ((kind + 1) & 0x1F) << 8;
}

// func_80136508 (story_uses_special_superstar)
// Returns 1 when a story is saved and its record's first or second 12-bit id field equals 0xC00 (the
// special superstar slot).
s32 save_story_uses_special_superstar(void) {
    const u32 rec = static_cast<u32>(save_saved_story_record());
    const bool has_special =
        ((nm::view::IntroPicSpecView(rec).pic_id() & 0xFFFu) == 0xC00u) ||
        ((nm::view::IntroPicSpecView(rec).pal_id() & 0xFFFu) == 0xC00u);
    if (!has_special) return 0;
    return (*P<u16>(rec) != 0u) ? 1 : 0;
}

// func_801370A4 (any_category_8_unlocked)
// Returns 1 if any of the seven items in unlock category 8 reports a nonzero unlock state.
s32 save_any_category_8_unlocked(void) {
    for (s32 i = 0; i < 7; ++i) {
        const s32 state = native::ovl_item_unlock_state(8, i, 0);
        if ((state & 0xFF) != 0) return 1;
    }
    return 0;
}

} // namespace native
