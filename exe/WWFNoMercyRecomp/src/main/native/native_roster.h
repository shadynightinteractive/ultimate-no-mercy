// native_roster.h -- shared declarations for the native roster, moveset unpack, and helper APIs (native_roster.cpp).
#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "recomp.h"

namespace native {

// Ordinals, ids and the select pages' boxes.
uint32_t roster_ord_to_id(int32_t ord);
int32_t roster_id_to_ord(int32_t id);
int32_t roster_page_box(uint32_t p, int32_t i);

// New, removed and switched-on wrestlers, and a removed one's stand-in.
int roster_ord_is_new(int32_t ord);
int roster_removed_n();
int roster_removed_qa();
int roster_id_removed(uint32_t id);
int roster_id_on(uint32_t id);
uint16_t roster_stand_in(uint32_t id, int nth);

// A wrestler's folder number, class, not-drawn flag, and whether two are rivals.
uint32_t roster_folder_number(uint32_t id);
int roster_class(uint16_t id);
int roster_wrestler_weight_lbs(uint16_t id);
int roster_not_drawn(uint16_t id);
int roster_rivals(uint16_t a, uint16_t b);

// Wrestler folders by ordinal and by id.
int roster_folder_of_ord(uint32_t ord);
int32_t roster_ord_of_folder(int f);
uint16_t roster_folder_id_at(uint32_t r);
int roster_is_folder_id(uint32_t id);

int32_t roster_random_ord(int32_t r);

// Big Show: his record applied, his name, his moveset.
void roster_bigshow_apply(int c, uint32_t rec);
uint32_t roster_bigshow_name(int c);
uint32_t roster_bigshow_moveset();

// Around the game's moveset unpack (pre / post), in the menus and in a match.
void roster_moves_pre(uint32_t moves, uint32_t slots, uint32_t abil_out);
void roster_moves_post();
void roster_match_moves_pre(int32_t slot, uint32_t moves, uint32_t bits);
void roster_match_moves_post();

// The pages, the Rumble's boxes, and the per-frame work.
int roster_pages_from_file();
int roster_boxes_to_rumble(void);
void roster_probe(int on);
void roster_frame(uint64_t mask, int media);
void roster_menus_frame(void);
int roster_staging_direct();
uint32_t roster_pages_tab_addr();
int32_t roster_select_page_name_addr(int32_t slot);
void roster_ext_builtin_range(int32_t& ord0, int32_t& ord_end);
void roster_clear_stock_moves_list(int32_t ord);

// Unbounded native Creation Suite / Edit Stables select-box table (replaces 12-entry RDRAM cap at 0x80150508).
int32_t editor_box_count();
int32_t editor_box_page_id(int32_t box_idx);
int16_t editor_box_entry_count(int32_t box_idx);
int16_t editor_box_entry_id(int32_t box_idx, int32_t slot);
void editor_box_ensure_seated(int32_t box_idx, int32_t held_id = -1);
void editor_box_page_title(int32_t page_id, char* out, size_t out_cap);
void roster_editor_moves_snapshot(int32_t sup_id, int32_t costume, uint32_t rec_addr, uint32_t slots_addr);
void roster_editor_moves_capture(int32_t sup_id, uint32_t slots_addr);

// Native 2-level Game/Pack -> Wrestler Select on Superstar Select (Screens 26/27).
bool roster_sel_packs_enabled();
bool roster_sel_in_pack_grid();
bool roster_sel_in_pack_wrestlers();
bool roster_select_has_multiple_pages();
int32_t roster_sel_pack_count();
int32_t roster_sel_pack_page_count();
int32_t roster_sel_pack_page_now();
int32_t roster_sel_pack_at_slot(int32_t pack_page, int32_t slot);
int32_t roster_sel_enter_pack(int32_t pack_idx);
int32_t roster_sel_exit_to_pack_grid();
int32_t roster_sel_reset_to_pack_grid_for_next_pick(int32_t suggested_screen);
void roster_sel_prepare_for_wrestler(int32_t superstar_id);
bool roster_sel_pack_info(int32_t pack_idx, std::string& out_name, bool& out_is_mod, int32_t& out_wrestler_count);
int32_t roster_sel_pack_name_rdram(int32_t pack_idx);
int32_t roster_sel_pack_count_rdram(int32_t pack_idx);
int32_t roster_sel_fav_prompt_rdram(bool is_fav);
bool roster_sel_toggle_favorite(uint16_t raw_id, int32_t* next_screen_out);
void roster_set_pack_select(int on);
void roster_rebuild_packs();

struct RosterPickerEntry {
    uint16_t id = 0;
    std::string sid;
    std::string display_name;
    std::string pack_name;
};
void roster_picker_catalog(std::vector<std::string>& out_packs,
                           std::vector<RosterPickerEntry>& out_entries);

struct CareerRosterGroup {
    std::string name;              // Character Select group/pack name ("WWF NO MERCY", "WCW/NWO REVENGE", "VPW 2", custom group, mod...)
    uint8_t section = 0;           // 0 = Game/ROM, 1 = Custom Group, 2 = Mod/Texture Pack
    std::vector<std::string> sids; // Eligible wrestler string IDs in this group
};
std::vector<CareerRosterGroup> roster_career_groups();

}  // namespace native
