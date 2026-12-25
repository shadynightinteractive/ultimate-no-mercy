// arcade_menus.h: the menu system's data, as the exe reads it (docs/MENUS.md section 2; arcade_menus.cpp). The natives that
// run it are in native/native_menus.cpp.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace menus {

// The mode a confirmed row asks for (Kind::request), the game screens a page can be on (Page::screen), and the
// mode bits of Page::modes.
enum class Request : uint8_t { none = 0, survivor = 1, lumberjack = 2, tag_team = 3, hell_in_a_cell = 4 };
enum class Screen : uint8_t { multi_play = 2, match = 7 };
enum : uint8_t { MODE_REGULAR = 1, MODE_ARCADE = 2 };

// The first label of ours: the game's picture labels end at 0x8530 (its table at 0x80147F80 has 0x31 entries); 0x8531 ..
// 0x85FF are free, and only the menu system's own drawer (native draw_menu_row) reads them.
constexpr uint16_t FIRST_LABEL = 0x8531, LAST_LABEL = 0x85FF;

// A row kind (menus.json "kinds"): what a row is. Each kind has labels of its own: one, or one per value for a setting.
struct Kind {
    std::string id;
    uint16_t label = 0;            // its (first) label
    // the picture: { file, variant } as the game's picture table has them; a setting: one file per value, from `file` on
    uint16_t file = 0, variant = 0;
    // a setting: its values (`values` of them; a number setting's value v is the number min + v)
    int values = 0, min = 0;
    int default_val = -1;          // literal default value index when not backed by an F2 setting
    bool numeric = false;
    std::string default_f2;        // where its default comes from (F2's setting, the mod's mailbox): "lumberjack_count" ...
    // a row that opens one of our pages (Multi Play's), or does a stock action (Arcade's Ladder Match row)
    std::string opens;
    int opens_page = -1;
    uint16_t action = 0;
    // a match type: its set-up bits and count, or F2's Lumberjack type
    bool match = false, match_f2_lumberjack = false;
    uint32_t bits = 0;
    int count = 0;
    // the mode asked for when it is confirmed
    Request request = Request::none;
    int lumberjack_variant = -1;   // 0 one on one, 1 triple threat, 2 tornado tag; -1 F2's
    bool survivor_f2 = false;      // F2's Survivor Series settings, not the page's
    bool setting() const { return values > 0; }
};

// A page: the screen and context it belongs to, the modes it shows in, and its rows.
struct Page {
    std::string id;
    Screen screen = Screen::match;
    int context = 0;
    uint8_t modes = 0;
    bool stock_only = false;       // a stock page, declared: the game's own rows (phase 1)
    bool base_stock = false;       // the game's own rows first, then ours
    std::vector<int> rows;         // kinds
};

// The whole model: every kind and page, and whether load() has read it.
struct Model {
    std::vector<Kind> kinds;
    std::vector<Page> pages;
    bool loaded = false;
};

// Reads menus\menus.json (or defaults\menus\menus.json), checks it and keeps it. At start, after the defaults are in place.
void load();
// The model as load() left it.
const Model& model();
// The kind a label of ours is, and the value (a setting's value index; else 0). -1: not one of ours.
int kind_of_label(uint16_t label, int* value = nullptr);
// The place in Model::pages of the page with this id.
int page_index(const std::string& id);

}  // namespace menus

// Registers the menu system's exports with the runtime (the calls the mod imports).
void arcade_menus_register_exports();
// The mod's block for the menu system (its address and size, told by the mod: recomp_arcade_menus_share). 0: not told yet.
uint32_t arcade_menus_block();
uint32_t arcade_menus_block_size();
