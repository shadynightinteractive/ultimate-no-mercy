// native_belts.h -- Native AKI Championship Importer, 3D Waist Belt Bridge, and WCW/VPW Title Overlays.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace native {

struct ImportedBeltInfo {
    std::string id;            // e.g. "wcw_world", "vpw_triple_crown"
    std::string name;          // e.g. "WCW World Heavyweight Title"
    std::string short_name;    // e.g. "WCW WORLD TITLE"
    std::string promotion;     // "wcw" | "vpw"
    std::string source_game;   // "revenge" | "worldtour" | "vpw2" | "vpw64"
    std::string career_slot;   // "world" | "tag" | "ic" | "european" | "hardcore" | "lightheavy" | "womens"
    bool is_tag = false;
    uint16_t waist_pal_file = 0; // Virtual ROM file ID (512B RGBA5551)
    uint16_t waist_tex_file = 0; // Virtual ROM file ID (2056B 64x32 CI8)
    uint16_t icon_file = 0;      // Virtual ROM file ID (128x32 CI4 TEX\0)
    uint16_t banner_file = 0;    // Optional Revenge 128x32 CI4 TEX\0 title banner
};

// Unified Match Setup title index constants:
// -1 = None, 0..6 = stock WWF No Mercy championships, 10+ = imported AKI championships (WCW / VPW).
constexpr int32_t kImportedBeltBase = 10;
constexpr uint16_t kImportedBeltLabelBase = 0x85D0u;

// Ensures AKI championships are extracted from available ROMs into content/belts/ and loaded.
void belts_ensure_loaded();

// Returns all imported non-WWF AKI championships (WCW: Revenge > World Tour; VPW: VPW2 > VPW64; WM2000 duplicates skipped).
const std::vector<ImportedBeltInfo>& belts_imported_list();

// Registers imported WCW/VPW championships into native::save_store().titles and seeds iconic default champions
// from their source games when a lineage has no recorded reigns yet.
void belts_sync_to_save_store();

// Index/metadata helpers for Match Setup BELT screen (screen 12) and match lifecycle.
bool belts_is_imported_index(int32_t title_idx);
const ImportedBeltInfo* belts_imported_at(int32_t title_idx);
int32_t belts_index_for_id(const std::string& id);
bool belts_index_is_tag(int32_t title_idx);
uint16_t belts_icon_file_for_index(int32_t title_idx);
uint16_t belts_row_label_file_for_index(int32_t title_idx);

// Resolves current champion(s) for any title index (0..6 stock or kImportedBeltBase+ imported).
bool belts_get_holder(int32_t title_idx,
                      uint16_t& out_holder_id, uint8_t& out_holder_costume,
                      uint16_t& out_partner_id, uint8_t& out_partner_costume);

// Syncs active non-WWF title presentation context from a unified Match Setup title index (-1 / 0..6 clears; 10+ activates).
void belts_sync_active_from_title_index(int32_t title_idx);

// Records an exhibition/match title defense or title change for an imported belt and persists it.
void belts_record_match_outcome(int32_t title_idx,
                                uint16_t champion_wid, int champion_costume,
                                uint16_t partner_wid, int partner_costume);

// Scrollable Screen 12 (BELT) list support for >8 available championships.
struct TitlePageEntry {
    uint16_t label = 0;
    uint32_t style_addr = 0;
    int32_t title_idx = -1;
    bool locked = false;
};
void belts_title_page_set_entries(std::vector<TitlePageEntry> entries, int initial_scroll);
int belts_title_page_scroll();
int belts_title_page_count();
bool belts_title_page_apply_window(uint32_t rows_base, int scroll);
bool belts_title_page_try_scroll(int direction_bits, int& inout_cursor, uint32_t rows_base);

// Serves virtual ROM files in the dedicated belt range (nm::vfile::kBeltBegin..kBeltEnd).
bool belts_virtual_file(uint32_t file_id, const uint8_t*& out_ptr, uint32_t& out_size);

// Sets the active match/cutscene championship context (e.g. scaffold="wcw", slot_or_id="world").
void belts_set_active_match_title(const std::string& scaffold_or_promo, const std::string& slot_or_belt_id);

// Clears active non-WWF championship context (returns to native WWF presentation).
void belts_clear_active_match_title();

// True when the active match/cutscene is defending a WCW or VPW championship.
bool belts_active_is_non_wwf();

// Active promotion ("wwf", "wcw", "vpw") and display title strings.
std::string belts_active_promotion();
std::string belts_active_display_name();
std::string belts_active_short_name();

// Writes active title text into safe RDRAM scratch and returns its RDRAM address (for qcs_match_title_text / entrance caption / Sequence 44).
int32_t belts_active_title_rdram(bool short_form = false);
int32_t belts_active_subtitle_rdram();

// Virtual TEX\0 file IDs for active non-WWF title match graphics (0 if unavailable).
uint16_t belts_active_icon_file_id();
uint16_t belts_active_banner_file_id();
uint16_t belts_active_logo_file_id();

// Resolves 3D waist belt virtual file IDs for ssd_set_belt_model(). Returns true if an imported belt should be drawn.
bool belts_waist_files_for_belt(int32_t belt, uint16_t& out_pal_file, uint16_t& out_tex_file);

// Resolves 128x32 TEX\0 belt icon file ID for Career Hub UI (fixes swapped stock WWF IDs and uses imported WCW/VPW icons).
uint16_t belts_icon_file_for_scaffold(const std::string& scaffold_id, const std::string& career_slot);

// Returns the stock 0..6 career slot index corresponding to a championship ID or career slot ("world"->0 .. "womens"->6, -1 if none).
int32_t belts_stock_slot_for_id(const std::string& slot_or_id);

// True when the active or armed match is a 3v3 / 4v4+ larger-team tag match (not ordinary 2v2 Tag Team).
// Ordinary 2-man tag championships are disabled for 3v3+ matches (both UI & match validation).
bool menus_is_large_tag_match();

} // namespace native
