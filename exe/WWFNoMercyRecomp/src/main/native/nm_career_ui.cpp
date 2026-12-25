// nm_career_ui.cpp -- Authentic WWF No Mercy styled Career Mode (WM2000 Road to WrestleMania layout).
// Renders inside No Mercy's live 3D locker room menu scene using real ROM bitmap font (0x4477),
// real 64x64 N64 CI4 wrestler portraits, real 128x32 ROM Championship Belts (0x461F..0x4625),
// translucent indigo No Mercy panels, slanted L/R tabs, neon-green glow bars, and native menu SFX.
#include "native_belts.h"
#include "nm_career_ui.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <mutex>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "../career_ui_canvas.h"
#include "nm_constants.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "lifted_overrides.h"
#include "native_direct_call.h"
#include "native_roster.h"
#include "native_save_store.h"
#include "nm_career_cutscenes.h"
#include "nm_career_launcher.h"
#include "nm_show_opening.h"
#include "nm_universe.h"

// Host input & roster queries.
int arcade_key_down_native(int scancode);
uint16_t arcade_wrestlers_id_for_sid(const std::string& sid);
std::string arcade_wrestlers_sid_for_id(uint16_t id);
bool arcade_wrestlers_identity(uint32_t id, std::string& person, std::string& sid, std::string& game);
void arcade_wrestlers_each_id(const std::function<void(const std::string&, int)>& use);
void arcade_wrestlers_each_name(const std::function<void(const std::string&, int)>& use);
uint32_t arcade_wrestler_class_native(uint32_t id);

namespace native {
bool logic_menu_is_open();
}

namespace {

using namespace nm::universe;

// N64 button masks (matching native_logic_core.cpp)
constexpr uint16_t kBtnA      = 0x8000u;
constexpr uint16_t kBtnB      = 0x4000u;
constexpr uint16_t kBtnZ      = 0x2000u;
constexpr uint16_t kBtnStart  = 0x1000u;
constexpr uint16_t kBtnUp     = 0x0800u;
constexpr uint16_t kBtnDown   = 0x0400u;
constexpr uint16_t kBtnLeft   = 0x0200u;
constexpr uint16_t kBtnRight  = 0x0100u;
constexpr uint16_t kBtnL      = 0x0020u;
constexpr uint16_t kBtnR      = 0x0010u;
constexpr uint16_t kBtnCUp    = 0x0008u;
constexpr uint16_t kBtnCDown  = 0x0004u;
constexpr uint16_t kBtnCLeft  = 0x0002u;
constexpr uint16_t kBtnCRight = 0x0001u;

// Optional keyboard navigation convenience inside the open menu (never opens Career Mode!)
constexpr int kScReturn = 40;
constexpr int kScEscape = 41;
constexpr int kScTab    = 43;
constexpr int kScRight  = 79;
constexpr int kScLeft   = 80;
constexpr int kScDown   = 81;
constexpr int kScUp     = 82;

// Authentic WWF No Mercy Menu Sound IDs (drained by native_menu_loop.cpp)
constexpr int32_t kSfxCursor  = 0x401;
constexpr int32_t kSfxConfirm = 0x402;
constexpr int32_t kSfxCancel  = 0x403;
constexpr int32_t kSfxTab     = 0x404;

// Authentic WWF No Mercy 4:3 Safe Frame on the 1280x720 canvas (live 3D locker room visible around & through panels)
constexpr float kSafeX = 112.0f;
constexpr float kSafeW = 1056.0f;
constexpr float kSafeR = kSafeX + kSafeW;

// Authentic WWF No Mercy N64 Palette (0xRRGGBBAA)
constexpr uint32_t kNmRedTitle   = 0xE83828FFu; // Italic red-orange page title ("Single Play" / "Career Mode")
constexpr uint32_t kNmCyan       = 0x58D4F8FFu; // Section cyan subtitle
constexpr uint32_t kNmYellow     = 0xFFF438FFu; // Active highlighted cursor text
constexpr uint32_t kNmGold       = 0xFFD43BFFu; // Championship gold
constexpr uint32_t kNmWhite      = 0xF4F6FAFFu; // Primary white ink
constexpr uint32_t kNmSilver     = 0xC4CCE0FFu; // Secondary light grey-blue
constexpr uint32_t kNmMuted      = 0x8E98B8FFu; // Dim / completed text
constexpr uint32_t kNmGreen      = 0x52F452FFu; // Active / neon green accent
constexpr uint32_t kNmRedAlert   = 0xFF4238FFu; // PPV / heel / danger
constexpr uint32_t kNmBlueFace   = 0x56B0FFFFu; // Face alignment accent
constexpr uint32_t kNmOrange     = 0xFFA228FFu; // Heated feud / rumble accent

constexpr uint32_t kNmRowEven    = 0x16123CC0u; // Translucent indigo list row
constexpr uint32_t kNmRowOdd     = 0x1C174AC0u; // Alternating translucent indigo row
constexpr uint32_t kNmRowDone    = 0x100E28B0u; // Completed match row
constexpr uint32_t kNmHeaderRed  = 0x7A161CE0u; // PPV / confrontation header bar
constexpr uint32_t kNmHeaderBlue = 0x28266CE0u; // Weekly show / section header bar
constexpr uint32_t kNmHeaderGold = 0x4E3A12E0u; // Championship header bar
constexpr uint32_t kNmMeterBg    = 0x0A0A1CD8u;

// Authentic N64 button badge colors
constexpr uint32_t kBadgeLR      = 0x6E7AA0FFu;
constexpr uint32_t kBadgeZ       = 0x4C5E8EFFu;
constexpr uint32_t kBadgeA       = 0x1E64E0FFu;
constexpr uint32_t kBadgeB       = 0x22A43AFFu;
constexpr uint32_t kBadgeStart   = 0xD42626FFu;
constexpr uint32_t kBadgeC       = 0xE6B824FFu;

enum TabId {
    TAB_SHOW = 0,
    TAB_CALENDAR = 1,
    TAB_FEUDS = 2,
    TAB_TITLES = 3,
    TAB_DIRTSHEET = 4,
    TAB_STATS = 5,
    TAB_COUNT = 6,
};

static constexpr const char* kTabLabels[TAB_COUNT] = {
    "SHOW", "SCHEDULE", "FEUDS", "BELTS", "NEWS", "RECORD"
};

static constexpr const char* kBeltIds[7] = {
    "world", "ic", "tag", "european", "hardcore", "lightheavy", "womens"
};

static constexpr const char* kScaffoldIds[4] = {
    "no_mercy", "wm2000", "wcw", "vpw"
};

// Resolves championship belt 128x32 CI4 TEX\0 file ID for the active scaffold (WWF stock or imported WCW/VPW).
uint16_t rom_belt_file_id_for(const std::string& scaffold_id, const std::string& bid) {
    return native::belts_icon_file_for_scaffold(scaffold_id, bid);
}

void play_nm_sfx(int32_t sfx_id) {
    nm::menu_sound() = sfx_id;
}

struct RosterChoice {
    std::string sid;
    std::string name;
    std::string game;
    uint16_t id = 0;
    bool is_caw = false;
};

struct HubState {
    std::mutex mu;
    bool open = false;
    bool env_auto_open_checked = false;

    // Navigation state
    int tab = TAB_SHOW;
    int match_cursor = 0;
    int action_cursor = 0;      // 0..3 on Feuds tab
    int title_cursor = 0;       // 0..6 on Belts tab
    int news_scroll = 0;
    int stats_cursor = 0;       // 0 = Return, 1 = Career Settings, 2 = Delete Career Mode, 3 = Exit

    // Multi-Career Selector Screen (row 0 = "+ NEW CAREER MODE", rows 1..N = saved careers)
    bool selector_open = false;
    int selector_cursor = 0;
    int selector_scroll = 0;
    std::vector<native::CareerSlotSummary> saved_careers;

    // Delete Active Career Confirmation Modal (triggered from TAB_STATS "Delete Career Mode")
    bool confirm_delete_open = false;

    // New Career Setup Wizard (Step 1: Schedule, Target Belt, Alignment & Roster Groups -> Step 2: Native SCR_SELECT)
    bool wizard_open = false;
    bool native_select_active = false;
    bool pending_open_hub_after_pick = false;
    int wiz_page = 0;           // 0 = Event Scaffolding & Roster Groups, 1 = Legacy fallback
    int wiz_setup_cursor = 0;   // 0=Schedule, 1=Target Belt, 2=Alignment, 3=Next: Pick Superstar, 4=Advanced, 5=All Groups, 6+=Groups
    int wiz_setup_scroll = 0;
    int wiz_filter = 0;         // 0 = Career Roster, 1 = All, 2.. = Installed Groups, Last = CAWs
    int wiz_cursor = 0;
    int wiz_scroll = 0;
    int wiz_belt_idx = 3;       // default: European / TV / All Asia
    int wiz_align_idx = 0;      // 0=Face, 1=Heel
    CareerConfig edit_cfg;
    std::vector<native::CareerRosterGroup> avail_groups;
    std::vector<std::string> wiz_filter_labels;
    std::vector<RosterChoice> roster_all;
    std::vector<RosterChoice> roster_filtered;
    std::set<std::string> active_roster_set;

    // Advanced Settings Screen (Specific Wrestlers + Event-to-Arena Assignment)
    bool adv_open = false;
    bool adv_mid_career = false;
    int adv_tab = 0;            // 0 = Specific Wrestlers, 1 = Event Arenas
    int adv_w_filter = 0;       // 0 = All Installed, 1 = In Career Only, 2.. = Per Group
    int adv_w_cursor = 0;
    int adv_w_scroll = 0;
    std::vector<std::string> adv_w_filter_labels;
    std::vector<RosterChoice> adv_w_list;
    std::set<std::string> adv_checked_sids;

    int adv_e_cursor = 0;
    int adv_e_scroll = 0;
    std::vector<ScaffoldEventDef> adv_events;
    std::vector<ArenaOption> avail_arenas;

    // Categorized Arena Picker Modal inside Event Arenas tab
    bool arena_pick_open = false;
    int arena_pick_cat = 0;     // 0 = ALL, 1.. = present game categories
    int arena_pick_cursor = 0;
    int arena_pick_scroll = 0;
    std::vector<int32_t> arena_pick_cats;       // -1 = ALL, else game_cat 0..8
    std::vector<std::string> arena_pick_cat_names;
    std::vector<ArenaOption> arena_pick_list;   // filtered options (row 0 = [DEFAULT ARENA] sentinel choice_idx=-1)

    // Feedback toast
    std::string toast_msg;
    int toast_timer = 0;

    // Keyboard edge tracking & directional auto-repeat
    bool prev_keys[7] = {};
    int repeat_ticks = 0;
    int open_debounce = 0;
    uint16_t last_dir = 0;
};

HubState& hub() {
    static HubState g;
    return g;
}

std::string to_upper(const std::string& s) {
    std::string o = s;
    for (char& c : o) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return o;
}

std::string to_lower_str(const std::string& s) {
    std::string o = s;
    for (char& c : o) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return o;
}

int scaffold_index_of(const std::string& id) {
    for (int i = 0; i < 4; i++) {
        if (id == kScaffoldIds[i]) return i;
    }
    return 0;
}

void ensure_all_roster_loaded_locked(HubState& h) {
    if (!h.roster_all.empty()) return;
    std::unordered_map<int, std::string> names_by_id;
    arcade_wrestlers_each_name([&](const std::string& nm, int id) {
        if (nm.empty() || nm.rfind("auto:", 0) == 0 || nm.find('_') != std::string::npos) return;
        if (!names_by_id.count(id) || nm.size() > names_by_id[id].size()) names_by_id[id] = nm;
    });
    std::set<std::string> seen;
    arcade_wrestlers_each_id([&](const std::string& raw_sid, int id) {
        const std::string sid = to_lower_str(raw_sid);
        if (sid.empty() || !seen.insert(sid).second) return;
        const uint32_t cls = arcade_wrestler_class_native(static_cast<uint32_t>(id));
        if (cls >= 3u) return; // skip ref/announcer/valet/manager
        std::string person, s_out, game;
        arcade_wrestlers_identity(static_cast<uint32_t>(id), person, s_out, game);
        RosterChoice rc;
        rc.sid = sid;
        rc.id = static_cast<uint16_t>(id);
        rc.is_caw = (sid.rfind("caw_", 0) == 0) || (id >= 0x0A01 && id <= 0x0B12);
        rc.name = names_by_id.count(id) ? names_by_id[id] : native::universe_wrestler_display_name(sid);
        rc.game = rc.is_caw ? "CAW" : (game.empty() ? "No Mercy" : game);
        h.roster_all.push_back(std::move(rc));
    });
    std::sort(h.roster_all.begin(), h.roster_all.end(), [](const RosterChoice& a, const RosterChoice& b) {
        if (a.is_caw != b.is_caw) return a.is_caw > b.is_caw;
        return a.name < b.name;
    });
    if (h.roster_all.empty()) {
        for (const char* s : { "steve_austin", "the_rock", "triple_h", "undertaker", "kane", "kurt_angle", "chris_jericho", "mankind" }) {
            h.roster_all.push_back({ s, native::universe_wrestler_display_name(s), "No Mercy", 1, false });
        }
    }
}

void refresh_active_roster_preview_locked(HubState& h) {
    const auto resolved = native::universe_resolve_roster_for_config(h.edit_cfg, "");
    h.active_roster_set.clear();
    for (const auto& s : resolved) h.active_roster_set.insert(to_lower_str(s));
    if (!h.edit_cfg.custom_roster_active) {
        h.adv_checked_sids = h.active_roster_set;
    } else {
        h.adv_checked_sids.clear();
        for (const auto& s : h.edit_cfg.custom_roster_sids) h.adv_checked_sids.insert(to_lower_str(s));
    }
}

bool group_is_selected_locked(const HubState& h, const std::string& gname) {
    if (h.edit_cfg.all_groups) return true;
    const std::string up = to_upper(gname);
    for (const auto& s : h.edit_cfg.selected_groups) {
        if (to_upper(s) == up) return true;
    }
    return false;
}

void apply_scaffold_defaults_locked(HubState& h, const std::string& scaffold_id) {
    h.edit_cfg.scaffold_id = scaffold_id;
    h.edit_cfg.all_groups = false;
    h.edit_cfg.selected_groups.clear();
    const std::string def_grp = native::universe_default_group_for_scaffold(scaffold_id);
    if (!def_grp.empty()) h.edit_cfg.selected_groups.push_back(def_grp);
    h.edit_cfg.custom_roster_active = false;
    h.edit_cfg.custom_roster_sids.clear();
    h.edit_cfg.event_arenas.clear();
    h.adv_events = native::universe_scaffold_events(scaffold_id);
    refresh_active_roster_preview_locked(h);
}

void refresh_career_list_locked(HubState& h) {
    h.saved_careers = native::universe_list_career_saves();
    const int total_rows = 1 + static_cast<int>(h.saved_careers.size());
    if (h.selector_cursor >= total_rows) h.selector_cursor = std::max(0, total_rows - 1);
    if (h.selector_cursor < 0) h.selector_cursor = 0;
    if (h.selector_scroll > h.selector_cursor) h.selector_scroll = h.selector_cursor;
    if (h.selector_scroll < 0) h.selector_scroll = 0;
}

void init_setup_wizard_locked(HubState& h) {
    ensure_all_roster_loaded_locked(h);
    h.avail_groups = native::roster_career_groups();
    h.avail_arenas = native::universe_list_available_arenas();
    h.wiz_page = 0;
    h.wiz_setup_cursor = 0;
    h.wiz_setup_scroll = 0;
    h.wiz_filter = 0;
    h.wiz_cursor = 0;
    h.wiz_scroll = 0;
    h.adv_open = false;
    h.adv_mid_career = false;
    h.arena_pick_open = false;
    const std::string start_sc = native::universe().config.scaffold_id.empty()
        ? std::string("no_mercy") : native::universe().config.scaffold_id;
    apply_scaffold_defaults_locked(h, start_sc);
}

void rebuild_wizard_roster_locked(HubState& h) {
    ensure_all_roster_loaded_locked(h);
    refresh_active_roster_preview_locked(h);

    h.wiz_filter_labels.clear();
    h.wiz_filter_labels.push_back("CAREER");
    h.wiz_filter_labels.push_back("ALL");
    for (const auto& g : h.avail_groups) h.wiz_filter_labels.push_back(g.name);
    h.wiz_filter_labels.push_back("CAWS");

    const int nf = static_cast<int>(h.wiz_filter_labels.size());
    h.wiz_filter = std::clamp(h.wiz_filter, 0, std::max(0, nf - 1));

    h.roster_filtered.clear();
    if (h.wiz_filter == 0) {
        // Career Roster (exact configured pool!)
        for (const auto& rc : h.roster_all) {
            if (h.active_roster_set.count(rc.sid)) h.roster_filtered.push_back(rc);
        }
    } else if (h.wiz_filter == 1) {
        h.roster_filtered = h.roster_all;
    } else if (h.wiz_filter == nf - 1) {
        for (const auto& rc : h.roster_all) if (rc.is_caw) h.roster_filtered.push_back(rc);
    } else {
        const size_t gi = static_cast<size_t>(h.wiz_filter - 2);
        if (gi < h.avail_groups.size()) {
            std::set<std::string> gs(h.avail_groups[gi].sids.begin(), h.avail_groups[gi].sids.end());
            for (const auto& rc : h.roster_all) if (gs.count(rc.sid)) h.roster_filtered.push_back(rc);
        }
    }
    if (h.roster_filtered.empty()) h.roster_filtered = h.roster_all;

    h.wiz_cursor = std::clamp(h.wiz_cursor, 0, std::max(0, static_cast<int>(h.roster_filtered.size()) - 1));
    constexpr int kVisRows = 12;
    if (h.wiz_cursor < h.wiz_scroll) h.wiz_scroll = h.wiz_cursor;
    if (h.wiz_cursor >= h.wiz_scroll + kVisRows) h.wiz_scroll = h.wiz_cursor - kVisRows + 1;
    h.wiz_scroll = std::max(0, h.wiz_scroll);
}

void rebuild_adv_wrestlers_locked(HubState& h) {
    ensure_all_roster_loaded_locked(h);
    h.adv_w_filter_labels.clear();
    h.adv_w_filter_labels.push_back("ALL INSTALLED");
    h.adv_w_filter_labels.push_back("SELECTED ONLY");
    for (const auto& g : h.avail_groups) h.adv_w_filter_labels.push_back(g.name);

    const int nf = static_cast<int>(h.adv_w_filter_labels.size());
    h.adv_w_filter = std::clamp(h.adv_w_filter, 0, std::max(0, nf - 1));

    h.adv_w_list.clear();
    if (h.adv_w_filter == 0) {
        h.adv_w_list = h.roster_all;
    } else if (h.adv_w_filter == 1) {
        for (const auto& rc : h.roster_all) {
            if (h.adv_checked_sids.count(rc.sid)) h.adv_w_list.push_back(rc);
        }
    } else {
        const size_t gi = static_cast<size_t>(h.adv_w_filter - 2);
        if (gi < h.avail_groups.size()) {
            std::set<std::string> gs(h.avail_groups[gi].sids.begin(), h.avail_groups[gi].sids.end());
            for (const auto& rc : h.roster_all) if (gs.count(rc.sid)) h.adv_w_list.push_back(rc);
        }
    }
    h.adv_w_cursor = std::clamp(h.adv_w_cursor, 0, std::max(0, static_cast<int>(h.adv_w_list.size()) - 1));
    constexpr int kAdvVis = 10;
    if (h.adv_w_cursor < h.adv_w_scroll) h.adv_w_scroll = h.adv_w_cursor;
    if (h.adv_w_cursor >= h.adv_w_scroll + kAdvVis) h.adv_w_scroll = h.adv_w_cursor - kAdvVis + 1;
    h.adv_w_scroll = std::max(0, h.adv_w_scroll);
}

void sync_custom_roster_from_checked_locked(HubState& h) {
    h.edit_cfg.custom_roster_active = true;
    h.edit_cfg.custom_roster_sids.clear();
    for (const auto& rc : h.roster_all) {
        if (h.adv_checked_sids.count(rc.sid)) h.edit_cfg.custom_roster_sids.push_back(rc.sid);
    }
    h.active_roster_set = h.adv_checked_sids;
}

void rebuild_arena_picker_locked(HubState& h) {
    if (h.avail_arenas.empty()) h.avail_arenas = native::universe_list_available_arenas();
    h.arena_pick_cats.clear();
    h.arena_pick_cat_names.clear();
    h.arena_pick_cats.push_back(-1);
    h.arena_pick_cat_names.push_back("ALL");
    std::set<int32_t> seen_cat;
    for (const auto& a : h.avail_arenas) {
        if (seen_cat.insert(a.game_cat).second) {
            h.arena_pick_cats.push_back(a.game_cat);
            h.arena_pick_cat_names.push_back(a.category_name);
        }
    }
    const int nc = static_cast<int>(h.arena_pick_cats.size());
    h.arena_pick_cat = std::clamp(h.arena_pick_cat, 0, std::max(0, nc - 1));
    const int32_t want_cat = h.arena_pick_cats[size_t(h.arena_pick_cat)];

    h.arena_pick_list.clear();
    // Row 0: Reset to scaffold default arena
    h.arena_pick_list.push_back(ArenaOption{ -1, -1, "", "[DEFAULT EVENT ARENA]", "DEFAULT" });
    for (const auto& a : h.avail_arenas) {
        if (want_cat < 0 || a.game_cat == want_cat) {
            h.arena_pick_list.push_back(a);
        }
    }
    h.arena_pick_cursor = std::clamp(h.arena_pick_cursor, 0, std::max(0, static_cast<int>(h.arena_pick_list.size()) - 1));
    constexpr int kPickVis = 10;
    if (h.arena_pick_cursor < h.arena_pick_scroll) h.arena_pick_scroll = h.arena_pick_cursor;
    if (h.arena_pick_cursor >= h.arena_pick_scroll + kPickVis) h.arena_pick_scroll = h.arena_pick_cursor - kPickVis + 1;
    h.arena_pick_scroll = std::max(0, h.arena_pick_scroll);
}

void open_advanced_settings_locked(HubState& h, bool mid_career) {
    ensure_all_roster_loaded_locked(h);
    h.avail_groups = native::roster_career_groups();
    h.avail_arenas = native::universe_list_available_arenas();
    h.adv_mid_career = mid_career;
    if (mid_career) {
        h.edit_cfg = native::universe().config;
        refresh_active_roster_preview_locked(h);
    }
    h.adv_events = native::universe_scaffold_events(h.edit_cfg.scaffold_id);
    h.adv_open = true;
    h.adv_tab = 0;
    h.adv_w_filter = 0;
    h.adv_w_cursor = 0;
    h.adv_w_scroll = 0;
    h.adv_e_cursor = 0;
    h.adv_e_scroll = 0;
    h.arena_pick_open = false;
    rebuild_adv_wrestlers_locked(h);
}

void set_toast_locked(HubState& h, const std::string& msg) {
    h.toast_msg = msg;
    h.toast_timer = 180; // ~6 seconds at 30 Hz
}

bool player_match_done_on_card(const ShowCard& card) {
    if (card.matches.empty()) return false;
    const auto& u = native::universe();
    // During an active 8-Man Bracket PPV (KOTR / Uncensored / Champion Carnival), don't offer "End Show"
    // while the player is still alive awaiting their Semifinal or Final match!
    const auto sc = native::universe_scaffold_info();
    if (card.is_ppv && card.week == sc.bracket_week && u.kotr.active && u.kotr.round < 3 && u.player.active) {
        bool p_eliminated = false;
        for (const auto& m : card.matches) {
            if (m.completed && m.involves_player &&
                std::find(m.loser_sids.begin(), m.loser_sids.end(), u.player.sid) != m.loser_sids.end()) {
                p_eliminated = true;
                break;
            }
        }
        if (!p_eliminated) return false;
    }
    bool has_player_match = false;
    bool any_player_pending = false;
    bool any_completed = false;
    for (const auto& m : card.matches) {
        if (m.completed) any_completed = true;
        if (m.involves_player) {
            has_player_match = true;
            if (!m.completed) any_player_pending = true;
        }
    }
    if (has_player_match) return !any_player_pending;
    return any_completed;
}

void sync_match_cursor_locked(HubState& h) {
    const auto& card = native::universe().current_card;
    const auto& ms = card.matches;
    if (ms.empty()) { h.match_cursor = 0; return; }
    for (int i = 0; i < static_cast<int>(ms.size()); i++) {
        if (ms[size_t(i)].involves_player && !ms[size_t(i)].completed) {
            h.match_cursor = i;
            return;
        }
    }
    // Once the player's match on tonight's card is finished, focus the "END SHOW / NEXT EVENT" row!
    if (player_match_done_on_card(card)) {
        h.match_cursor = static_cast<int>(ms.size());
        return;
    }
    for (int i = 0; i < static_cast<int>(ms.size()); i++) {
        if (!ms[size_t(i)].completed) {
            h.match_cursor = i;
            return;
        }
    }
    h.match_cursor = std::clamp(h.match_cursor, 0, static_cast<int>(ms.size()));
}

std::string join_side_names(const std::vector<std::string>& v) {
    std::string s;
    for (size_t i = 0; i < v.size(); i++) {
        if (i > 0) s += (v.size() > 2 ? ", " : " & ");
        s += native::universe_wrestler_display_name(v[i]);
    }
    return s.empty() ? std::string("TBD") : s;
}

std::string format_matchup(const ScheduledMatch& m) {
    if (m.match_type == "rumble") {
        const size_t n = m.team_a_sids.size() + m.team_b_sids.size() + m.extra_sids.size();
        return std::to_string(n) + "-MAN " + native::universe_scaffold_info().rumble_name;
    }
    if (m.match_type == "battle_royal_8") {
        const size_t n = m.team_a_sids.size() + m.team_b_sids.size() + m.extra_sids.size();
        return std::to_string(n) + "-MAN OVER-THE-TOP BATTLE ROYAL";
    }
    if (m.match_type == "six_pack") {
        const size_t n = m.team_a_sids.size() + m.team_b_sids.size() + m.extra_sids.size();
        const std::string p1 = !m.team_a_sids.empty() ? native::universe_wrestler_display_name(m.team_a_sids[0]) : "TBD";
        return "6-PACK: " + p1 + " vs. " + std::to_string(n > 1 ? n - 1 : 5) + " OTHERS";
    }
    if (m.match_type == "fourway") {
        const std::string p1 = !m.team_a_sids.empty() ? native::universe_wrestler_display_name(m.team_a_sids[0]) : "TBD";
        const std::string p2 = !m.team_b_sids.empty() ? native::universe_wrestler_display_name(m.team_b_sids[0]) : "TBD";
        return "4-WAY: " + p1 + " vs. " + p2 + " + 2";
    }
    if (m.match_type == "survivor_5v5" || m.match_type == "survivor_4v4") {
        const std::string ca = !m.team_a_sids.empty() ? native::universe_wrestler_display_name(m.team_a_sids[0]) : "A";
        const std::string cb = !m.team_b_sids.empty() ? native::universe_wrestler_display_name(m.team_b_sids[0]) : "B";
        const char* pfx = (m.match_type == "survivor_5v5") ? "5v5: TEAM " : "4v4: TEAM ";
        return std::string(pfx) + ca + " vs. TEAM " + cb;
    }
    if (m.match_type == "tag_6man" || m.match_type == "tag_8man") {
        const std::string ca = !m.team_a_sids.empty() ? native::universe_wrestler_display_name(m.team_a_sids[0]) : "A";
        const std::string cb = !m.team_b_sids.empty() ? native::universe_wrestler_display_name(m.team_b_sids[0]) : "B";
        const char* pfx = (m.match_type == "tag_8man") ? "8-MAN: TEAM " : "6-MAN: TEAM ";
        return std::string(pfx) + ca + " vs. TEAM " + cb;
    }
    if (m.match_type == "triple" && !m.extra_sids.empty()) {
        return join_side_names(m.team_a_sids) + " vs. " + join_side_names(m.team_b_sids) + " vs. " + join_side_names(m.extra_sids);
    }
    return join_side_names(m.team_a_sids) + " vs. " + join_side_names(m.team_b_sids);
}

const char* feud_stage_label(int intensity, uint32_t& out_col) {
    if (intensity >= 85) { out_col = kNmRedAlert; return "PPV BLOWOFF"; }
    if (intensity >= 65) { out_col = kNmOrange;   return "BOILING POINT"; }
    if (intensity >= 40) { out_col = kNmGold;     return "HEATED"; }
    out_col = kNmCyan;
    return "SPARK";
}

void draw_footer_prompt(career_ui::Canvas& c, float x, float y,
                        const char* btn, float btn_w, uint32_t badge_col,
                        const std::string& label, uint32_t fg_col = kNmWhite) {
    c.nm_badge(btn, x, y, btn_w, 24.0f, badge_col, (badge_col == kBadgeC) ? 0x101018FFu : kNmWhite);
    c.nm_text(label, x + btn_w + 8.0f, y + 3.0f, 17.0f, fg_col);
}

void draw_footer_lr_prompt(career_ui::Canvas& c, float x, float y, const std::string& label) {
    c.nm_badge("L", x, y, 26.0f, 24.0f, kBadgeLR, kNmWhite);
    c.nm_badge("R", x + 30.0f, y, 26.0f, 24.0f, kBadgeLR, kNmWhite);
    c.nm_text(label, x + 64.0f, y + 3.0f, 17.0f, kNmWhite);
}

} // namespace

namespace native {

void career_hub_open(bool open, bool show_selector) {
    auto& h = hub();
    std::lock_guard<std::mutex> lk(h.mu);
    if (open) {
        if (!universe().initialized) universe_init_default();
        h.open = true;
        h.adv_open = false;
        h.arena_pick_open = false;
        h.confirm_delete_open = false;
        h.open_debounce = 8;
        static constexpr int kNavKeys[7] = { kScUp, kScDown, kScLeft, kScRight, kScReturn, kScEscape, kScTab };
        for (int i = 0; i < 7; i++) h.prev_keys[i] = (arcade_key_down_native(kNavKeys[i]) != 0);
        refresh_career_list_locked(h);
        if (show_selector) {
            h.selector_open = true;
            h.wizard_open = false;
            h.selector_cursor = h.saved_careers.empty() ? 0 : 1;
            h.selector_scroll = 0;
        } else {
            h.selector_open = false;
            h.wizard_open = !universe().player.active;
            if (h.wizard_open) init_setup_wizard_locked(h);
            else sync_match_cursor_locked(h);
            if (!universe().player.last_recap.empty()) {
                set_toast_locked(h, universe().player.last_recap);
            }
        }
    } else {
        h.open = false;
        h.selector_open = false;
        h.confirm_delete_open = false;
        h.native_select_active = false;
        h.pending_open_hub_after_pick = false;
    }
}

bool career_hub_is_open() {
    auto& h = hub();
    std::lock_guard<std::mutex> lk(h.mu);
    return h.open;
}

bool career_superstar_select_active() {
    auto& h = hub();
    std::lock_guard<std::mutex> lk(h.mu);
    return h.native_select_active;
}

void career_on_superstar_picked(uint16_t wid, int costume) {
    auto& h = hub();
    std::lock_guard<std::mutex> lk(h.mu);
    std::string sid = arcade_wrestlers_sid_for_id(wid);
    if (sid.empty()) sid = "steve_austin";
    const int cos = costume & 3;
    universe_start_new_career_configured(
        sid, cos,
        h.wiz_align_idx == 0 ? "face" : "heel",
        kBeltIds[std::clamp(h.wiz_belt_idx, 0, 6)],
        h.edit_cfg);
    h.native_select_active = false;
    h.wizard_open = false;
    h.selector_open = false;
    h.pending_open_hub_after_pick = true;
    h.tab = TAB_SHOW;
    sync_match_cursor_locked(h);
    const auto sc = universe_scaffold_info();
    set_toast_locked(h, "CAREER STARTED: " + universe_wrestler_display_name(sid) + " in " + sc.subtitle + "!");
}

namespace {
void enter_native_career_select() {
    {
        auto& h = hub();
        std::lock_guard<std::mutex> lk(h.mu);
        h.native_select_active = true;
        h.pending_open_hub_after_pick = false;
        h.open = false;
        h.wizard_open = false;
        h.selector_open = false;
        h.adv_open = false;
    }
    nm::menu_context() = 7;
    nm::match_type() = 0x20;
    nm::title_on_the_line() = -1;
    nm::picks_wanted() = 1;
    nm::picks_placed() = 0;
    nm::select_current_team_first_pick() = 0;
    nm::select_pick_controller() = 1u;
    native::eng_clear_picks();
    nm::screen_history_count() = 1;
    nm::ptr<s16>(nm::addr::screen_history)[0] = 3;
    native::roster_select_init_page(0x1A, 1);
    nm::screen_changed() = 1;
    nm::page_to_open() = 0x1A;
    nm::front_end_sequence() = 0x71;
    nm::menu_sound() = 0x402;
}
} // namespace

void career_hub_frame(bool in_menus_ready) {
    career_launcher_tick();
    auto& h = hub();
    std::lock_guard<std::mutex> lk(h.mu);
    if (h.toast_timer > 0) h.toast_timer--;

    // Complete handoff from native SCR_SELECT back into Career Hub or Wizard Step 1 once fade to Screen 3 finishes.
    if (nm::front_end_sequence() == 0 && nm::menu_screen() == 3) {
        if (h.pending_open_hub_after_pick) {
            h.pending_open_hub_after_pick = false;
            h.open = true;
            h.wizard_open = false;
            h.selector_open = false;
            h.tab = TAB_SHOW;
            h.open_debounce = 8;
            sync_match_cursor_locked(h);
        } else if (h.native_select_active) {
            // Player pressed B from native SCR_SELECT Pack Grid back to Screen 3 -> reopen Wizard Step 1 with choices intact.
            h.native_select_active = false;
            h.open = true;
            h.wizard_open = true;
            h.wiz_page = 0;
            h.selector_open = false;
            h.open_debounce = 8;
        }
    }

    // Automated headless full-season regression test harness (env-only, never player-facing).
    if (!h.env_auto_open_checked && in_menus_ready) {
        h.env_auto_open_checked = true;
        if (const char* sim_ev = std::getenv("WCW_CAREER_SIM_YEAR"); sim_ev && std::atoi(sim_ev) > 0) {
            const char* sc_ev = std::getenv("WCW_CAREER_SIM_SCAFFOLD");
            const std::string sim_sc = (sc_ev && *sc_ev) ? std::string(sc_ev) : std::string("wm2000_attitude");
            const std::string sim_player = (sim_sc == "wcw") ? "sting" : "steve_austin";
            universe_start_new_career(sim_player, 0, "face", "world", sim_sc);
            auto& u = universe();
            const auto sc_sim = universe_scaffold_info(u.config.scaffold_id);
            const int fin_wk = universe_weeks_per_year(u.config.scaffold_id);
            int shows_simmed = 0, ppvs_simmed = 0, title_changes = 0;
            bool kotr_ok = false, survivor_ok = false, rumble_ok = false, wm_ok = false;
            bool wcw_arenas_ok = true;
            auto world_champ_now = [&]() -> std::string {
                std::string ch, cp; int d = 0, df = 0;
                universe_get_title_holder("world", ch, cp, d, df);
                return ch;
            };
            std::string prev_world = world_champ_now();
            for (int step = 0; step < 120 && u.year == 1; step++) {
                const bool was_ppv = u.current_card.is_ppv;
                const int w = u.week;
                const std::string sname = u.current_card.show_name;
                if (sim_sc == "wcw") {
                    const std::string adisp = universe_arena_display_name(u.current_card.arena_id);
                    if (adisp.find("RAW IS WAR") != std::string::npos || adisp.find("SMACKDOWN") != std::string::npos ||
                        sname.find("THUNDER") != std::string::npos) {
                        wcw_arenas_ok = false;
                    }
                }
                if (was_ppv) {
                    ppvs_simmed++;
                    if (w == sc_sim.survivor_week) {
                        for (const auto& m : u.current_card.matches)
                            if ((m.match_type == "survivor_5v5" && m.team_a_sids.size() == 5u && m.team_b_sids.size() == 5u) ||
                                (m.match_type == "survivor_4v4" && m.team_a_sids.size() == 4u && m.team_b_sids.size() == 4u))
                                survivor_ok = true;
                    } else if (w == sc_sim.rumble_week) {
                        for (const auto& m : u.current_card.matches)
                            if (m.match_type == "rumble" && (m.team_a_sids.size() + m.team_b_sids.size() + m.extra_sids.size()) >= 12u)
                                rumble_ok = true;
                    } else if (w == fin_wk) {
                        for (const auto& m : u.current_card.matches)
                            if (m.is_main_event && m.title_id == "world") wm_ok = true;
                    }
                }
                if (w == 2)  (void)universe_action_callout_rival();
                if (w == 6)  (void)universe_action_form_or_split_tag();
                if (w == 10) (void)universe_action_turn_alignment();
                if (w == 14) (void)universe_action_challenge_champion();

                universe_simulate_rest_of_show();
                shows_simmed++;
                if (was_ppv) {
                    if (w == sc_sim.bracket_week && !u.player.kotr_winner_sid.empty()) kotr_ok = true;
                    const std::string cur_world = world_champ_now();
                    if (!cur_world.empty() && cur_world != prev_world) { title_changes++; prev_world = cur_world; }
                    std::fprintf(stderr, "[career_qa] PPV Wk%02d %-18s | Champ: %-18s | Bracket: %-14s | Rumble: %s\n",
                                 w, sname.c_str(),
                                 universe_wrestler_display_name(cur_world).c_str(),
                                 u.player.kotr_winner_sid.empty() ? "-" : universe_wrestler_display_name(u.player.kotr_winner_sid).c_str(),
                                 u.player.rumble_winner_sid.empty() ? "-" : universe_wrestler_display_name(u.player.rumble_winner_sid).c_str());
                }
            }
            const int yr_after = u.year;
            const int wk_after = u.week;
            const size_t news_cnt = u.news.size();
            const size_t riv_cnt = u.rivalries.size();
            const std::string cid1 = universe_active_career_id();
            save_store_flush();
            save_store_load();
            const bool reload_ok = (universe().year == yr_after && universe().week == wk_after &&
                                    universe().player.sid == sim_player);
            // Multi-career isolation check: create a 2nd career without overwriting 1st, switch back, delete 2nd.
            universe_start_new_career("the_rock", 0, "face", "world", "wm2000_attitude");
            const std::string cid2 = universe_active_career_id();
            const auto list_both = universe_list_career_saves();
            const bool loaded_back = universe_load_career_save(cid1);
            const bool cid1_intact = loaded_back && universe().player.sid == sim_player &&
                                     universe().year == yr_after && universe().week == wk_after;
            const bool del_ok = universe_delete_career_save(cid2);
            save_store_load();
            const auto list_after = universe_list_career_saves();
            bool cid2_gone = true, cid1_still_here = false;
            for (const auto& s : list_after) {
                if (s.career_id == cid2) cid2_gone = false;
                if (s.career_id == cid1) cid1_still_here = true;
            }
            const bool multi_ok = (!cid1.empty() && !cid2.empty() && cid1 != cid2 &&
                                   list_both.size() >= 2u && cid1_intact && del_ok && cid2_gone && cid1_still_here);
            std::fprintf(stderr,
                "[career_qa] SUMMARY scaffold=%s shows=%d ppvs=%d yr_after=%d wk_after=%d kotr=%d survivor=%d rumble=%d wm=%d wcw_arenas_ok=%d world_changes=%d news=%zu rivalries=%zu reload_ok=%d multi_career_ok=%d\n",
                sim_sc.c_str(), shows_simmed, ppvs_simmed, yr_after, wk_after, int(kotr_ok), int(survivor_ok), int(rumble_ok),
                int(wm_ok), int(wcw_arenas_ok), title_changes, news_cnt, riv_cnt, int(reload_ok), int(multi_ok));
            h.open = true;
            h.wizard_open = false;
            h.tab = TAB_CALENDAR;
            sync_match_cursor_locked(h);
        }
    }
}

bool career_hub_process_input(const uint16_t* raw_pads, const uint16_t* edge_pads, bool /*in_menus_ready*/) {
    if (logic_menu_is_open()) return false;
    auto& h = hub();
    int launch_match_now = -1;
    int launch_cutscene_now = -1;
    bool open_native_select_now = false;
    {
        std::lock_guard<std::mutex> lk(h.mu);
        if (!h.open) {
            // While picking a Career Superstar on native SCR_SELECT, allow C-Down (unused natively) to cycle Target Belt.
            if (h.native_select_active && nm::front_end_sequence() == 0 &&
                (nm::menu_screen() == 26 || nm::menu_screen() == 27)) {
                const uint16_t edge_sel = edge_pads ? (edge_pads[0] | edge_pads[1]) : 0u;
                if (edge_sel & kBtnCDown) {
                    h.wiz_belt_idx = (h.wiz_belt_idx + 1) % 7;
                    play_nm_sfx(kSfxTab);
                }
            }
            return false;
        }

        // Combine controller 1..2 edges + arrow/Enter/Esc/Tab keyboard navigation inside Career Mode.
        static constexpr int kNavKeys[7] = { kScUp, kScDown, kScLeft, kScRight, kScReturn, kScEscape, kScTab };
        bool kedge[7] = {};
        for (int i = 0; i < 7; i++) {
            const bool dn = arcade_key_down_native(kNavKeys[i]) != 0;
            kedge[i] = dn && !h.prev_keys[i];
            h.prev_keys[i] = dn;
        }

        uint16_t raw = raw_pads ? (raw_pads[0] | raw_pads[1]) : 0u;
        uint16_t edge = edge_pads ? (edge_pads[0] | edge_pads[1]) : 0u;
        if (kedge[0]) edge |= kBtnUp;
        if (kedge[1]) edge |= kBtnDown;
        if (kedge[2]) edge |= kBtnLeft;
        if (kedge[3]) edge |= kBtnRight;
        if (kedge[4]) edge |= kBtnA;
        if (kedge[5]) edge |= kBtnB;
        if (kedge[6]) edge |= kBtnR;

        if (h.open_debounce > 0) {
            h.open_debounce--;
            return true;
        }

        // Smooth directional auto-repeat while holding D-pad.
        const uint16_t dir_raw = raw & (kBtnUp | kBtnDown | kBtnLeft | kBtnRight);
        if (dir_raw != 0 && dir_raw == h.last_dir) {
            if (++h.repeat_ticks >= 14 && ((h.repeat_ticks - 14) % 4 == 0)) edge |= dir_raw;
        } else {
            h.last_dir = dir_raw;
            h.repeat_ticks = 0;
        }

        // ---- 0. Delete Career Confirmation Modal ----
        if (h.confirm_delete_open) {
            if (edge & (kBtnA | kBtnStart)) {
                const std::string del_id = universe_active_career_id();
                const std::string del_name = universe_wrestler_display_name(universe().player.sid);
                universe_delete_career_save(del_id);
                h.confirm_delete_open = false;
                h.wizard_open = false;
                h.adv_open = false;
                refresh_career_list_locked(h);
                h.selector_open = true;
                h.selector_cursor = h.saved_careers.empty() ? 0 : 1;
                h.selector_scroll = 0;
                play_nm_sfx(kSfxConfirm);
                set_toast_locked(h, "DELETED CAREER: " + del_name);
            } else if (edge & kBtnB) {
                h.confirm_delete_open = false;
                play_nm_sfx(kSfxCancel);
            }
            return true;
        }

        // ---- 1. Advanced Settings Screen Input (Specific Wrestlers & Event Arenas) ----
        if (h.adv_open) {
            if (h.arena_pick_open) {
                const int nc = static_cast<int>(h.arena_pick_cats.size());
                if (nc > 1 && (edge & kBtnL)) {
                    h.arena_pick_cat = (h.arena_pick_cat + nc - 1) % nc;
                    h.arena_pick_cursor = 0; h.arena_pick_scroll = 0;
                    rebuild_arena_picker_locked(h);
                    play_nm_sfx(kSfxTab);
                } else if (nc > 1 && (edge & kBtnR)) {
                    h.arena_pick_cat = (h.arena_pick_cat + 1) % nc;
                    h.arena_pick_cursor = 0; h.arena_pick_scroll = 0;
                    rebuild_arena_picker_locked(h);
                    play_nm_sfx(kSfxTab);
                }
                const int na = static_cast<int>(h.arena_pick_list.size());
                if (na > 0) {
                    const int old_c = h.arena_pick_cursor;
                    if (edge & kBtnUp)    h.arena_pick_cursor = (h.arena_pick_cursor + na - 1) % na;
                    if (edge & kBtnDown)  h.arena_pick_cursor = (h.arena_pick_cursor + 1) % na;
                    if (edge & kBtnLeft)  h.arena_pick_cursor = std::max(0, h.arena_pick_cursor - 10);
                    if (edge & kBtnRight) h.arena_pick_cursor = std::min(na - 1, h.arena_pick_cursor + 10);
                    if (h.arena_pick_cursor != old_c) play_nm_sfx(kSfxCursor);
                    constexpr int kPickVis = 10;
                    if (h.arena_pick_cursor < h.arena_pick_scroll) h.arena_pick_scroll = h.arena_pick_cursor;
                    if (h.arena_pick_cursor >= h.arena_pick_scroll + kPickVis) h.arena_pick_scroll = h.arena_pick_cursor - kPickVis + 1;
                }
                if (edge & kBtnB) {
                    h.arena_pick_open = false;
                    play_nm_sfx(kSfxCancel);
                } else if ((edge & (kBtnA | kBtnStart)) && !h.arena_pick_list.empty() &&
                           h.adv_e_cursor >= 0 && h.adv_e_cursor < static_cast<int>(h.adv_events.size())) {
                    const auto& ev = h.adv_events[size_t(h.adv_e_cursor)];
                    const auto& pick = h.arena_pick_list[size_t(h.arena_pick_cursor)];
                    if (pick.choice_idx < 0 || pick.id_key.empty()) {
                        h.edit_cfg.event_arenas.erase(ev.id);
                        set_toast_locked(h, ev.name + ": Reset to Default Arena");
                    } else {
                        h.edit_cfg.event_arenas[ev.id] = pick.id_key;
                        set_toast_locked(h, ev.name + " -> " + pick.display_name);
                    }
                    h.arena_pick_open = false;
                    play_nm_sfx(kSfxConfirm);
                }
            } else {
                if (edge & (kBtnL | kBtnR)) {
                    h.adv_tab = 1 - h.adv_tab;
                    play_nm_sfx(kSfxTab);
                }
                if (h.adv_tab == 0) {
                    // Tab 0: Specific Wrestlers Checklist
                    const int nf = static_cast<int>(h.adv_w_filter_labels.size());
                    if (nf > 1 && (edge & kBtnCLeft)) {
                        h.adv_w_filter = (h.adv_w_filter + nf - 1) % nf;
                        h.adv_w_cursor = 0; h.adv_w_scroll = 0;
                        rebuild_adv_wrestlers_locked(h);
                        play_nm_sfx(kSfxTab);
                    } else if (nf > 1 && (edge & kBtnCRight)) {
                        h.adv_w_filter = (h.adv_w_filter + 1) % nf;
                        h.adv_w_cursor = 0; h.adv_w_scroll = 0;
                        rebuild_adv_wrestlers_locked(h);
                        play_nm_sfx(kSfxTab);
                    }
                    const int nw = static_cast<int>(h.adv_w_list.size());
                    if (nw > 0) {
                        const int old_c = h.adv_w_cursor;
                        if (edge & kBtnUp)    h.adv_w_cursor = std::max(0, h.adv_w_cursor - 1);
                        if (edge & kBtnDown)  h.adv_w_cursor = std::min(nw - 1, h.adv_w_cursor + 1);
                        if (edge & kBtnLeft)  h.adv_w_cursor = std::max(0, h.adv_w_cursor - 10);
                        if (edge & kBtnRight) h.adv_w_cursor = std::min(nw - 1, h.adv_w_cursor + 10);
                        if (h.adv_w_cursor != old_c) play_nm_sfx(kSfxCursor);
                        constexpr int kAdvVis = 10;
                        if (h.adv_w_cursor < h.adv_w_scroll) h.adv_w_scroll = h.adv_w_cursor;
                        if (h.adv_w_cursor >= h.adv_w_scroll + kAdvVis) h.adv_w_scroll = h.adv_w_cursor - kAdvVis + 1;
                    }
                    if ((edge & kBtnA) && nw > 0) {
                        const auto& rc = h.adv_w_list[size_t(h.adv_w_cursor)];
                        if (h.adv_checked_sids.count(rc.sid)) {
                            if (h.adv_checked_sids.size() <= 4u) {
                                play_nm_sfx(kSfxCancel);
                                set_toast_locked(h, "Career roster needs at least 4 wrestlers!");
                            } else {
                                h.adv_checked_sids.erase(rc.sid);
                                sync_custom_roster_from_checked_locked(h);
                                play_nm_sfx(kSfxCursor);
                            }
                        } else {
                            h.adv_checked_sids.insert(rc.sid);
                            sync_custom_roster_from_checked_locked(h);
                            play_nm_sfx(kSfxConfirm);
                        }
                    } else if (edge & kBtnCUp) {
                        for (const auto& rc : h.adv_w_list) h.adv_checked_sids.insert(rc.sid);
                        sync_custom_roster_from_checked_locked(h);
                        play_nm_sfx(kSfxConfirm);
                        set_toast_locked(h, "Added all visible wrestlers (" + std::to_string(h.adv_checked_sids.size()) + " total)");
                    } else if (edge & kBtnCDown) {
                        for (const auto& rc : h.adv_w_list) {
                            if (h.adv_checked_sids.size() > 4u) h.adv_checked_sids.erase(rc.sid);
                        }
                        sync_custom_roster_from_checked_locked(h);
                        play_nm_sfx(kSfxCancel);
                        set_toast_locked(h, "Cleared visible wrestlers (" + std::to_string(h.adv_checked_sids.size()) + " remaining)");
                    } else if (edge & kBtnZ) {
                        h.edit_cfg.custom_roster_active = false;
                        h.edit_cfg.custom_roster_sids.clear();
                        refresh_active_roster_preview_locked(h);
                        rebuild_adv_wrestlers_locked(h);
                        play_nm_sfx(kSfxConfirm);
                        set_toast_locked(h, "Reset roster to selected Character Select groups");
                    }
                } else {
                    // Tab 1: Event-to-Arena Assignment
                    const int ne = static_cast<int>(h.adv_events.size());
                    if (ne > 0) {
                        const int old_c = h.adv_e_cursor;
                        if (edge & kBtnUp)   h.adv_e_cursor = (h.adv_e_cursor + ne - 1) % ne;
                        if (edge & kBtnDown) h.adv_e_cursor = (h.adv_e_cursor + 1) % ne;
                        if (h.adv_e_cursor != old_c) play_nm_sfx(kSfxCursor);
                        constexpr int kEvVis = 10;
                        if (h.adv_e_cursor < h.adv_e_scroll) h.adv_e_scroll = h.adv_e_cursor;
                        if (h.adv_e_cursor >= h.adv_e_scroll + kEvVis) h.adv_e_scroll = h.adv_e_cursor - kEvVis + 1;

                        const auto& ev = h.adv_events[size_t(h.adv_e_cursor)];
                        if ((edge & (kBtnLeft | kBtnRight)) && !h.avail_arenas.empty()) {
                            // Quick-cycle arenas directly with Left/Right!
                            const std::string cur_spec = h.edit_cfg.event_arenas.count(ev.id)
                                ? h.edit_cfg.event_arenas[ev.id] : ev.default_arena_spec;
                            const int32_t cur_choice = universe_resolve_arena_choice(cur_spec);
                            int cur_pos = 0;
                            for (int i = 0; i < static_cast<int>(h.avail_arenas.size()); i++) {
                                if (h.avail_arenas[size_t(i)].choice_idx == cur_choice) { cur_pos = i; break; }
                            }
                            const int n_ar = static_cast<int>(h.avail_arenas.size());
                            const int next_pos = (edge & kBtnRight) ? ((cur_pos + 1) % n_ar) : ((cur_pos + n_ar - 1) % n_ar);
                            h.edit_cfg.event_arenas[ev.id] = h.avail_arenas[size_t(next_pos)].id_key;
                            play_nm_sfx(kSfxCursor);
                        } else if (edge & kBtnA) {
                            h.arena_pick_open = true;
                            h.arena_pick_cat = 0;
                            h.arena_pick_cursor = 0;
                            h.arena_pick_scroll = 0;
                            rebuild_arena_picker_locked(h);
                            play_nm_sfx(kSfxConfirm);
                        } else if (edge & kBtnCDown) {
                            h.edit_cfg.event_arenas.erase(ev.id);
                            play_nm_sfx(kSfxCancel);
                            set_toast_locked(h, ev.name + ": Reset to Default Arena");
                        } else if (edge & kBtnZ) {
                            h.edit_cfg.event_arenas.clear();
                            play_nm_sfx(kSfxCancel);
                            set_toast_locked(h, "Reset all event arenas to defaults");
                        }
                    }
                }
                if (edge & (kBtnB | kBtnStart)) {
                    h.adv_open = false;
                    if (h.adv_mid_career) {
                        universe_apply_config_mid_career(h.edit_cfg);
                        play_nm_sfx(kSfxConfirm);
                        set_toast_locked(h, "Saved Career Settings (Roster & Event Arenas updated!)");
                    } else {
                        play_nm_sfx(kSfxConfirm);
                    }
                }
            }
        }
        // ---- 2. Multi-Career Selector Screen Input ----
        else if (h.selector_open) {
            constexpr int kSelVis = 8;
            const int total_rows = 1 + static_cast<int>(h.saved_careers.size());
            if (total_rows > 0) {
                const int old_c = h.selector_cursor;
                if (edge & kBtnUp)   h.selector_cursor = (h.selector_cursor + total_rows - 1) % total_rows;
                if (edge & kBtnDown) h.selector_cursor = (h.selector_cursor + 1) % total_rows;
                if (h.selector_cursor != old_c) play_nm_sfx(kSfxCursor);
                if (h.selector_cursor < h.selector_scroll) h.selector_scroll = h.selector_cursor;
                if (h.selector_cursor >= h.selector_scroll + kSelVis) h.selector_scroll = h.selector_cursor - kSelVis + 1;
            }
            if (edge & (kBtnA | kBtnStart)) {
                if (h.selector_cursor == 0) {
                    play_nm_sfx(kSfxConfirm);
                    h.selector_open = false;
                    h.wizard_open = true;
                    init_setup_wizard_locked(h);
                } else {
                    const int idx = h.selector_cursor - 1;
                    if (idx >= 0 && idx < static_cast<int>(h.saved_careers.size())) {
                        const auto chosen = h.saved_careers[size_t(idx)];
                        if (universe_load_career_save(chosen.career_id)) {
                            play_nm_sfx(kSfxConfirm);
                            h.selector_open = false;
                            h.wizard_open = false;
                            h.tab = TAB_SHOW;
                            h.stats_cursor = 0;
                            sync_match_cursor_locked(h);
                            set_toast_locked(h, "LOADED CAREER: " + chosen.player_name + " (YR " +
                                             std::to_string(chosen.year) + " WK " + std::to_string(chosen.week) + ")");
                        } else {
                            play_nm_sfx(kSfxCancel);
                            set_toast_locked(h, "FAILED TO LOAD CAREER SAVE");
                        }
                    }
                }
            } else if (edge & kBtnB) {
                play_nm_sfx(kSfxCancel);
                h.selector_open = false;
                h.open = false;
            }
        }
        // ---- 3. New Career Setup Wizard Input (Step 1: Schedule, Target Belt, Alignment & Groups -> Step 2: Native SCR_SELECT) ----
        else if (h.wizard_open) {
            if (h.wiz_page == 0) {
                const int n_groups = static_cast<int>(h.avail_groups.size());
                // Rows: 0=Schedule, 1=Target Belt, 2=Alignment, 3=Next: Pick Superstar, 4=Advanced, 5=All Groups, 6..=Groups
                const int total_rows = 6 + n_groups;
                const int old_c = h.wiz_setup_cursor;
                if (edge & kBtnUp)   h.wiz_setup_cursor = (h.wiz_setup_cursor + total_rows - 1) % total_rows;
                if (edge & kBtnDown) h.wiz_setup_cursor = (h.wiz_setup_cursor + 1) % total_rows;
                if (h.wiz_setup_cursor != old_c) play_nm_sfx(kSfxCursor);

                if (h.wiz_setup_cursor >= 6) {
                    const int g_idx = h.wiz_setup_cursor - 6;
                    constexpr int kVisGroups = 5;
                    if (g_idx < h.wiz_setup_scroll) h.wiz_setup_scroll = g_idx;
                    if (g_idx >= h.wiz_setup_scroll + kVisGroups) h.wiz_setup_scroll = g_idx - kVisGroups + 1;
                } else {
                    h.wiz_setup_scroll = 0;
                }

                if (h.wiz_setup_cursor == 0 && (edge & (kBtnLeft | kBtnRight | kBtnA))) {
                    int idx = scaffold_index_of(h.edit_cfg.scaffold_id);
                    idx = (edge & kBtnLeft) ? ((idx + 3) % 4) : ((idx + 1) % 4);
                    apply_scaffold_defaults_locked(h, kScaffoldIds[idx]);
                    play_nm_sfx(kSfxTab);
                    const auto sc = universe_scaffold_info(h.edit_cfg.scaffold_id);
                    const std::string dg = !h.edit_cfg.selected_groups.empty() ? h.edit_cfg.selected_groups[0] : sc.default_group;
                    set_toast_locked(h, sc.name + " Schedule selected (Default Roster: " + dg + ")");
                } else if (h.wiz_setup_cursor == 1 && (edge & (kBtnLeft | kBtnRight | kBtnA))) {
                    h.wiz_belt_idx = (edge & kBtnLeft) ? ((h.wiz_belt_idx + 6) % 7) : ((h.wiz_belt_idx + 1) % 7);
                    play_nm_sfx(kSfxTab);
                } else if (h.wiz_setup_cursor == 2 && (edge & (kBtnLeft | kBtnRight | kBtnA))) {
                    h.wiz_align_idx = 1 - h.wiz_align_idx;
                    play_nm_sfx(kSfxTab);
                } else if (h.wiz_setup_cursor == 3 && (edge & kBtnA)) {
                    open_native_select_now = true;
                } else if (h.wiz_setup_cursor == 4 && (edge & kBtnA)) {
                    open_advanced_settings_locked(h, false);
                    play_nm_sfx(kSfxConfirm);
                } else if (h.wiz_setup_cursor == 5 && (edge & (kBtnA | kBtnLeft | kBtnRight))) {
                    h.edit_cfg.all_groups = !h.edit_cfg.all_groups;
                    h.edit_cfg.custom_roster_active = false;
                    h.edit_cfg.custom_roster_sids.clear();
                    if (!h.edit_cfg.all_groups && h.edit_cfg.selected_groups.empty()) {
                        h.edit_cfg.selected_groups = { universe_default_group_for_scaffold(h.edit_cfg.scaffold_id) };
                    }
                    refresh_active_roster_preview_locked(h);
                    play_nm_sfx(kSfxConfirm);
                } else if (h.wiz_setup_cursor >= 6 && (edge & kBtnA)) {
                    const size_t gi = static_cast<size_t>(h.wiz_setup_cursor - 6);
                    if (gi < h.avail_groups.size()) {
                        const std::string& gname = h.avail_groups[gi].name;
                        h.edit_cfg.custom_roster_active = false;
                        h.edit_cfg.custom_roster_sids.clear();
                        if (h.edit_cfg.all_groups) {
                            h.edit_cfg.all_groups = false;
                            h.edit_cfg.selected_groups.clear();
                            for (const auto& og : h.avail_groups) {
                                if (to_upper(og.name) != to_upper(gname)) h.edit_cfg.selected_groups.push_back(og.name);
                            }
                            if (h.edit_cfg.selected_groups.empty()) h.edit_cfg.selected_groups.push_back(gname);
                            play_nm_sfx(kSfxCursor);
                        } else {
                            auto it = std::find_if(h.edit_cfg.selected_groups.begin(), h.edit_cfg.selected_groups.end(),
                                [&](const std::string& s) { return to_upper(s) == to_upper(gname); });
                            if (it != h.edit_cfg.selected_groups.end()) {
                                if (h.edit_cfg.selected_groups.size() <= 1u) {
                                    play_nm_sfx(kSfxCancel);
                                    set_toast_locked(h, "Keep at least 1 roster group selected!");
                                } else {
                                    h.edit_cfg.selected_groups.erase(it);
                                    play_nm_sfx(kSfxCursor);
                                }
                            } else {
                                h.edit_cfg.selected_groups.push_back(gname);
                                play_nm_sfx(kSfxConfirm);
                            }
                        }
                        refresh_active_roster_preview_locked(h);
                    }
                }

                if (!h.adv_open && !open_native_select_now && h.wiz_page == 0) {
                    if (edge & kBtnZ) {
                        open_advanced_settings_locked(h, false);
                        play_nm_sfx(kSfxConfirm);
                    } else if (edge & (kBtnStart | kBtnR)) {
                        open_native_select_now = true;
                    } else if (edge & kBtnB) {
                        play_nm_sfx(kSfxCancel);
                        h.wizard_open = false;
                        refresh_career_list_locked(h);
                        h.selector_open = true;
                        h.selector_cursor = h.saved_careers.empty() ? 0 : 1;
                        h.selector_scroll = 0;
                    }
                }
            } else {
                // Page 1: Superstar Select (filtered to Career Roster by default!)
                const int nf = static_cast<int>(h.wiz_filter_labels.size());
                if (nf > 1 && (edge & kBtnL)) {
                    h.wiz_filter = (h.wiz_filter + nf - 1) % nf;
                    h.wiz_cursor = 0; h.wiz_scroll = 0;
                    rebuild_wizard_roster_locked(h);
                    play_nm_sfx(kSfxTab);
                } else if (nf > 1 && (edge & kBtnR)) {
                    h.wiz_filter = (h.wiz_filter + 1) % nf;
                    h.wiz_cursor = 0; h.wiz_scroll = 0;
                    rebuild_wizard_roster_locked(h);
                    play_nm_sfx(kSfxTab);
                }
                const int n = static_cast<int>(h.roster_filtered.size());
                if (n > 0) {
                    const int old_c = h.wiz_cursor;
                    if (edge & kBtnDown)  h.wiz_cursor = std::min(n - 1, h.wiz_cursor + 1);
                    if (edge & kBtnUp)    h.wiz_cursor = std::max(0, h.wiz_cursor - 1);
                    if (edge & kBtnRight) h.wiz_cursor = std::min(n - 1, h.wiz_cursor + 12);
                    if (edge & kBtnLeft)  h.wiz_cursor = std::max(0, h.wiz_cursor - 12);
                    if (h.wiz_cursor != old_c) play_nm_sfx(kSfxCursor);
                    constexpr int kVisRows = 12;
                    if (h.wiz_cursor < h.wiz_scroll) h.wiz_scroll = h.wiz_cursor;
                    if (h.wiz_cursor >= h.wiz_scroll + kVisRows) h.wiz_scroll = h.wiz_cursor - kVisRows + 1;
                }
                if (edge & kBtnCLeft)  { h.wiz_belt_idx = (h.wiz_belt_idx + 6) % 7; play_nm_sfx(kSfxTab); }
                if (edge & kBtnCRight) { h.wiz_belt_idx = (h.wiz_belt_idx + 1) % 7; play_nm_sfx(kSfxTab); }
                if (edge & kBtnCUp)    { h.wiz_align_idx = 1 - h.wiz_align_idx; play_nm_sfx(kSfxTab); }
                if (edge & kBtnZ)      { open_advanced_settings_locked(h, false); play_nm_sfx(kSfxConfirm); }

                if (edge & kBtnB) {
                    h.wiz_page = 0;
                    play_nm_sfx(kSfxCancel);
                } else if ((edge & (kBtnA | kBtnStart)) && !h.roster_filtered.empty()) {
                    play_nm_sfx(kSfxConfirm);
                    const auto& pick = h.roster_filtered[size_t(h.wiz_cursor)];
                    universe_start_new_career_configured(
                        pick.sid, 0,
                        h.wiz_align_idx == 0 ? "face" : "heel",
                        kBeltIds[h.wiz_belt_idx],
                        h.edit_cfg);
                    h.wizard_open = false;
                    h.tab = TAB_SHOW;
                    sync_match_cursor_locked(h);
                    const auto sc = universe_scaffold_info();
                    set_toast_locked(h, "CAREER STARTED: " + pick.name + " in " + sc.subtitle + "!");
                }
            }
        }
        // ---- 3. Main 6-Tab Career Hub Input ----
        else {
            if (edge & kBtnL) { h.tab = (h.tab + TAB_COUNT - 1) % TAB_COUNT; play_nm_sfx(kSfxTab); }
            else if (edge & kBtnR) { h.tab = (h.tab + 1) % TAB_COUNT; play_nm_sfx(kSfxTab); }
            if (edge & kBtnB) {
                play_nm_sfx(kSfxCancel);
                refresh_career_list_locked(h);
                h.selector_open = true;
                // Highlight the career we just backed out of.
                const std::string cur_id = universe_active_career_id();
                h.selector_cursor = h.saved_careers.empty() ? 0 : 1;
                for (size_t i = 0; i < h.saved_careers.size(); ++i) {
                    if (h.saved_careers[i].career_id == cur_id) {
                        h.selector_cursor = 1 + static_cast<int>(i);
                        break;
                    }
                }
                h.selector_scroll = std::max(0, h.selector_cursor - 7);
                return true;
            }

            auto& u = universe();
            if (h.tab == TAB_SHOW) {
                const int nm = static_cast<int>(u.current_card.matches.size());
                const bool show_end_row = player_match_done_on_card(u.current_card);
                const int total_rows = nm + (show_end_row ? 1 : 0);
                if (total_rows > 0) {
                    h.match_cursor = std::clamp(h.match_cursor, 0, total_rows - 1);
                    if (edge & kBtnUp)   { h.match_cursor = (h.match_cursor + total_rows - 1) % total_rows; play_nm_sfx(kSfxCursor); }
                    if (edge & kBtnDown) { h.match_cursor = (h.match_cursor + 1) % total_rows; play_nm_sfx(kSfxCursor); }
                }
                if (edge & kBtnCUp) {
                    // Auto-advance / simulate ONLY the highlighted unplayed match on tonight's card!
                    if (nm > 0 && h.match_cursor >= 0 && h.match_cursor < nm && !u.current_card.matches[size_t(h.match_cursor)].completed) {
                        const int sim_idx = h.match_cursor;
                        play_nm_sfx(kSfxConfirm);
                        universe_simulate_match(sim_idx);
                        const auto& done_m = u.current_card.matches[size_t(sim_idx)];
                        std::string toast = done_m.is_draw
                            ? "RESULT: MATCH ENDED IN A DRAW"
                            : ("WINNER: " + join_side_names(done_m.winner_sids) +
                               (!done_m.finish_method.empty() ? (" (" + done_m.finish_method + ")") : ""));
                        set_toast_locked(h, toast);
                        // Advance cursor to next unplayed match (or End Show row if player's match is done)
                        int next_c = -1;
                        for (int k = sim_idx + 1; k < static_cast<int>(u.current_card.matches.size()); k++) {
                            if (!u.current_card.matches[size_t(k)].completed) { next_c = k; break; }
                        }
                        if (next_c < 0) {
                            for (int k = 0; k < sim_idx; k++) {
                                if (!u.current_card.matches[size_t(k)].completed) { next_c = k; break; }
                            }
                        }
                        if (next_c >= 0) h.match_cursor = next_c;
                        else if (player_match_done_on_card(u.current_card)) h.match_cursor = static_cast<int>(u.current_card.matches.size());
                    } else {
                        play_nm_sfx(kSfxCancel);
                        set_toast_locked(h, "Highlight an unplayed match and press C-UP to Sim Match");
                    }
                } else if (edge & kBtnZ) {
                    play_nm_sfx(kSfxConfirm);
                    universe_simulate_rest_of_show();
                    sync_match_cursor_locked(h);
                    set_toast_locked(h, "Advanced to " + u.current_card.show_name + " (Wk " + std::to_string(u.week) + ")");
                } else if (edge & (kBtnA | kBtnStart)) {
                    if (show_end_row && h.match_cursor == nm) {
                        // WM2000-style End Night & Advance cleanly after player's match!
                        play_nm_sfx(kSfxConfirm);
                        universe_simulate_rest_of_show();
                        sync_match_cursor_locked(h);
                        set_toast_locked(h, "Welcome to " + u.current_card.show_name + " (Wk " + std::to_string(u.week) + ")!");
                    } else if (nm > 0 && h.match_cursor >= 0 && h.match_cursor < nm) {
                        const auto& sm = u.current_card.matches[size_t(h.match_cursor)];
                        if (sm.completed) {
                            bool all_done = true;
                            for (const auto& m : u.current_card.matches) if (!m.completed) all_done = false;
                            if (all_done) {
                                play_nm_sfx(kSfxConfirm);
                                universe_advance_show();
                                sync_match_cursor_locked(h);
                                set_toast_locked(h, "Welcome to " + u.current_card.show_name + "!");
                            } else {
                                play_nm_sfx(kSfxCancel);
                                set_toast_locked(h, "Match completed - pick another match, C-UP to Sim, or Z to End Show");
                            }
                        } else if (sm.involves_player && !sm.promo_kind.empty()) {
                            play_nm_sfx(kSfxConfirm);
                            launch_cutscene_now = h.match_cursor;
                        } else {
                            play_nm_sfx(kSfxConfirm);
                            launch_match_now = h.match_cursor;
                        }
                    }
                }
            } else if (h.tab == TAB_CALENDAR) {
                if (edge & kBtnZ) {
                    play_nm_sfx(kSfxConfirm);
                    for (int safety = 0; safety < 10; safety++) {
                        if (u.current_card.is_ppv && safety > 0) break;
                        universe_simulate_rest_of_show();
                        if (u.current_card.is_ppv) break;
                    }
                    h.tab = TAB_SHOW;
                    sync_match_cursor_locked(h);
                    set_toast_locked(h, "Arrived at " + u.current_card.show_name + " (Wk " + std::to_string(u.week) + ")");
                }
            } else if (h.tab == TAB_FEUDS) {
                if (edge & kBtnUp)   { h.action_cursor = (h.action_cursor + 3) % 4; play_nm_sfx(kSfxCursor); }
                if (edge & kBtnDown) { h.action_cursor = (h.action_cursor + 1) % 4; play_nm_sfx(kSfxCursor); }
                if (edge & kBtnA) {
                    play_nm_sfx(kSfxConfirm);
                    std::string res;
                    if (h.action_cursor == 0)      res = universe_action_callout_rival();
                    else if (h.action_cursor == 1) res = universe_action_challenge_champion();
                    else if (h.action_cursor == 2) res = universe_action_form_or_split_tag();
                    else                           res = universe_action_turn_alignment();
                    set_toast_locked(h, res);
                }
            } else if (h.tab == TAB_TITLES) {
                if (edge & kBtnUp)   { h.title_cursor = (h.title_cursor + 6) % 7; play_nm_sfx(kSfxCursor); }
                if (edge & kBtnDown) { h.title_cursor = (h.title_cursor + 1) % 7; play_nm_sfx(kSfxCursor); }
                if (edge & kBtnA) {
                    play_nm_sfx(kSfxConfirm);
                    set_toast_locked(h, universe_action_set_target_title(kBeltIds[h.title_cursor]));
                } else if (edge & kBtnZ) {
                    play_nm_sfx(kSfxConfirm);
                    set_toast_locked(h, universe_action_challenge_champion(kBeltIds[h.title_cursor]));
                }
            } else if (h.tab == TAB_DIRTSHEET) {
                const int nn = static_cast<int>(u.news.size());
                const int old_s = h.news_scroll;
                if (edge & kBtnUp)   h.news_scroll = std::max(0, h.news_scroll - 1);
                if (edge & kBtnDown) h.news_scroll = std::min(std::max(0, nn - 8), h.news_scroll + 1);
                if (h.news_scroll != old_s) play_nm_sfx(kSfxCursor);
            } else if (h.tab == TAB_STATS) {
                if (edge & kBtnUp)   { h.stats_cursor = (h.stats_cursor + 3) % 4; play_nm_sfx(kSfxCursor); }
                if (edge & kBtnDown) { h.stats_cursor = (h.stats_cursor + 1) % 4; play_nm_sfx(kSfxCursor); }
                if (edge & (kBtnA | kBtnStart)) {
                    if (h.stats_cursor == 0) {
                        play_nm_sfx(kSfxConfirm);
                        h.tab = TAB_SHOW;
                    } else if (h.stats_cursor == 1) {
                        play_nm_sfx(kSfxConfirm);
                        open_advanced_settings_locked(h, true);
                    } else if (h.stats_cursor == 2) {
                        play_nm_sfx(kSfxCursor);
                        h.confirm_delete_open = true;
                    } else {
                        play_nm_sfx(kSfxCancel);
                        h.open = false;
                    }
                }
            }
        }
    }

    if (open_native_select_now) {
        enter_native_career_select();
    } else if (launch_cutscene_now >= 0) {
        if (!career_cutscene_launch_for_match(launch_cutscene_now)) {
            career_launch_match(launch_cutscene_now);
        }
    } else if (launch_match_now >= 0) {
        career_launch_match(launch_match_now);
    }
    return true;
}

} // namespace native

// ---- Authentic WWF No Mercy Renderer (invoked from arcade_view.cpp on every frame) ----

namespace career_ui {

void career_ui_collect(Canvas& c) {
    auto& h = hub();
    std::lock_guard<std::mutex> lk(h.mu);

    if (!h.open) {
        // When Career Mode is picking a Superstar on native No Mercy SCR_SELECT, draw the compact
        // Career Details strip in the open top-right area above the 3D wrestler preview.
        if (h.native_select_active && !native::logic_menu_is_open() &&
            nm::front_end_sequence() == 0 && (nm::menu_screen() == 26 || nm::menu_screen() == 27)) {
            const auto sc_ed = native::universe_scaffold_info(h.edit_cfg.scaffold_id);
            const std::string bid = kBeltIds[std::clamp(h.wiz_belt_idx, 0, 6)];
            const float px = 618.0f, py = 14.0f, pw = 502.0f, ph = 104.0f;
            c.nm_panel(px, py, pw, ph, true);
            c.fill_rect(px + 2.0f, py + 2.0f, pw - 4.0f, 26.0f, kNmHeaderRed);
            c.nm_text("CAREER MODE  -  " + sc_ed.name, px + 12.0f, py + 5.0f, 15.0f, kNmYellow, 0, 320.0f, true);
            c.nm_text(std::to_string(h.active_roster_set.size()) + " IN ROSTER", px + pw - 12.0f, py + 6.0f, 13.0f, kNmCyan, 2, 160.0f);

            // Belt icon + Target Championship + Alignment
            c.rom_tex(rom_belt_file_id_for(h.edit_cfg.scaffold_id, bid), px + 10.0f, py + 34.0f, 104.0f, 26.0f, 1.0f);
            c.nm_text("TARGET: " + native::universe_title_display_name_for(h.edit_cfg.scaffold_id, bid),
                      px + 122.0f, py + 33.0f, 14.0f, kNmGold, 0, pw - 134.0f);
            c.nm_text(std::string("ALIGN: ") + (h.wiz_align_idx == 0 ? "FACE" : "HEEL") + "   |   C-DOWN: CYCLE BELT",
                      px + 122.0f, py + 51.0f, 12.0f, h.wiz_align_idx == 0 ? kNmBlueFace : kNmRedAlert, 0, pw - 134.0f);

            // Hovered wrestler Career Roster status (when inside a group page)
            std::string hover_status = "PICK ANY SUPERSTAR & COSTUME (C-L/C-R)";
            uint32_t hover_col = kNmSilver;
            if (!native::roster_sel_in_pack_grid()) {
                const s16 scr = nm::menu_screen();
                const auto sv = nm::view::MenuScreenView(nm::addr::menu_records + static_cast<u32>(scr) * 0x138u);
                const s16 cur = sv.cursor();
                if (cur >= 0 && cur < 9) {
                    const u32 rows_a = static_cast<u32>(P<void>(sv.rows()).a);
                    const u16 wid = static_cast<u16>(nm::view::MenuRowView(rows_a)[cur].kind_data());
                    if (wid != 0u) {
                        const std::string hsid = arcade_wrestlers_sid_for_id(wid);
                        if (!hsid.empty()) {
                            const bool in_pool = h.active_roster_set.count(hsid) > 0u;
                            hover_status = native::universe_wrestler_display_name(hsid) +
                                (in_pool ? "  [IN CAREER ROSTER]" : "  [WILL JOIN CAREER ROSTER]");
                            hover_col = in_pool ? kNmGreen : kNmGold;
                        }
                    }
                }
            }
            c.fill_rect(px + 10.0f, py + 72.0f, pw - 20.0f, 24.0f, 0x0C0A24D8u);
            c.nm_text(hover_status, px + pw * 0.5f, py + 77.0f, 13.0f, hover_col, 1, pw - 28.0f);
            return;
        }
        native::show_opening_draw_overlay(c);
        return;
    }
    // Never draw Career Hub on top of the F2 Operator Menu.
    if (native::logic_menu_is_open()) return;

    const auto& u = native::universe();
    const auto& st = native::save_store();

    // No opaque backdrop: WWF No Mercy's live 3D Backstage Locker Room / Cage / TV scene renders behind everything!

    // ==================== ADVANCED SETTINGS (SPECIFIC WRESTLERS & EVENT ARENAS) ====================
    if (h.adv_open) {
        const auto sc_ed = native::universe_scaffold_info(h.edit_cfg.scaffold_id);
        c.nm_panel(kSafeX, 18.0f, kSafeW, 60.0f, false);
        c.nm_text("Career Mode", kSafeX + 18.0f, 20.0f, 28.0f, kNmRedTitle, 0, 0.0f, true);
        c.nm_text("ADVANCED SETTINGS", kSafeX + 18.0f, 52.0f, 15.0f, kNmGold, 0, 240.0f);
        c.nm_text(sc_ed.name + " SCHEDULE", kSafeX + 528.0f, 28.0f, 23.0f, kNmCyan, 1, 360.0f, true);
        c.nm_text(std::to_string(h.adv_checked_sids.size()) + " WRESTLERS  /  " +
                  std::to_string(h.edit_cfg.event_arenas.size()) + " CUSTOM ARENAS",
                  kSafeR - 18.0f, 34.0f, 15.0f, kNmYellow, 2, 320.0f);

        // Slanted L / R 2-Tab Bar
        const float tab_y = 84.0f;
        c.nm_badge("L", kSafeX + 2.0f, tab_y + 3.0f, 32.0f, 28.0f, kBadgeLR);
        const float tabs_x0 = kSafeX + 44.0f;
        const float tab_w = (kSafeW - 88.0f) * 0.5f;
        static constexpr const char* kAdvTabs[2] = { "SPECIFIC WRESTLERS", "EVENT ARENAS" };
        for (int t = 0; t < 2; t++) {
            const float tx = tabs_x0 + float(t) * tab_w;
            const bool sel = (t == h.adv_tab);
            if (sel) {
                c.grad_rect(tx + 4.0f, tab_y, tab_w - 8.0f, 34.0f, 0x26822AE8u, 0x16521AE8u, 10.0f);
                c.fill_rect(tx + 4.0f, tab_y + 31.0f, tab_w - 8.0f, 3.0f, kNmGreen);
            } else {
                c.grad_rect(tx + 4.0f, tab_y + 2.0f, tab_w - 8.0f, 30.0f, 0x26205CE0u, 0x141038E0u, 10.0f);
                c.fill_rect(tx + 6.0f, tab_y + 2.0f, tab_w - 12.0f, 1.5f, 0x6E78B8A0u);
            }
            c.nm_text(kAdvTabs[t], tx + tab_w * 0.5f, tab_y + 7.0f, 20.0f, sel ? kNmYellow : kNmWhite, 1, tab_w - 20.0f, sel);
        }
        c.nm_badge("R", kSafeR - 34.0f, tab_y + 3.0f, 32.0f, 28.0f, kBadgeLR);

        float top = 126.0f;
        if (h.toast_timer > 0 && !h.toast_msg.empty()) {
            c.nm_panel(kSafeX, 124.0f, kSafeW, 32.0f, true);
            c.nm_text(h.toast_msg, kSafeX + kSafeW * 0.5f, 130.0f, 17.0f, kNmYellow, 1, kSafeW - 36.0f);
            top = 162.0f;
        }
        const float ch = 648.0f - top;

        if (h.adv_tab == 0) {
            // ---- ADV TAB 0: SPECIFIC WRESTLERS CHECKLIST ----
            const float lw = 606.0f;
            c.nm_panel(kSafeX, top, lw, ch, false);
            c.fill_rect(kSafeX + 2.0f, top + 2.0f, lw - 4.0f, 38.0f, kNmHeaderBlue);
            const std::string flbl = (!h.adv_w_filter_labels.empty() && h.adv_w_filter < static_cast<int>(h.adv_w_filter_labels.size()))
                ? h.adv_w_filter_labels[size_t(h.adv_w_filter)] : "ALL INSTALLED";
            c.nm_text("FILTER: " + flbl + " (" + std::to_string(h.adv_w_list.size()) + ")",
                      kSafeX + 14.0f, top + 10.0f, 18.0f, kNmYellow, 0, 440.0f);
            c.nm_badge("C-L", kSafeX + lw - 92.0f, top + 9.0f, 38.0f, 22.0f, kBadgeC, 0x101018FFu);
            c.nm_badge("C-R", kSafeX + lw - 48.0f, top + 9.0f, 38.0f, 22.0f, kBadgeC, 0x101018FFu);

            constexpr int kAdvVis = 10;
            const float rh = (ch - 48.0f) / float(kAdvVis);
            for (int r = 0; r < kAdvVis; r++) {
                const int idx = h.adv_w_scroll + r;
                if (idx >= static_cast<int>(h.adv_w_list.size())) break;
                const auto& rc = h.adv_w_list[size_t(idx)];
                const bool sel = (idx == h.adv_w_cursor);
                const bool in_r = (h.adv_checked_sids.count(rc.sid) != 0);
                const float ry = top + 44.0f + float(r) * rh;
                if (sel) c.nm_glow_bar(kSafeX + 10.0f, ry, lw - 20.0f, rh - 4.0f);
                else c.fill_rect(kSafeX + 10.0f, ry, lw - 20.0f, rh - 4.0f, (r & 1) ? kNmRowOdd : kNmRowEven);

                c.fill_rect(kSafeX + 18.0f, ry + (rh - 24.0f) * 0.5f, 22.0f, 20.0f, in_r ? 0x1E6C24E8u : 0x12122AD8u);
                c.outline_rect(kSafeX + 18.0f, ry + (rh - 24.0f) * 0.5f, 22.0f, 20.0f, 1.5f, in_r ? kNmGreen : 0x6E78B8B0u);
                if (in_r) c.nm_text("X", kSafeX + 29.0f, ry + (rh - 22.0f) * 0.5f, 16.0f, kNmYellow, 1);

                c.nm_text(rc.name, kSafeX + 48.0f, ry + (rh - 22.0f) * 0.5f, 19.0f,
                          sel ? kNmYellow : (in_r ? kNmWhite : kNmMuted), 0, 360.0f);
                c.nm_text(to_upper(rc.game), kSafeX + lw - 18.0f, ry + (rh - 18.0f) * 0.5f, 14.0f,
                          in_r ? kNmCyan : kNmMuted, 2, 165.0f);
            }

            // Right Panel: Wrestler Preview & Controls
            const float rx = kSafeX + lw + 14.0f, rw = kSafeR - rx;
            c.nm_panel(rx, top, rw, ch, true);
            c.fill_rect(rx + 2.0f, top + 2.0f, rw - 4.0f, 38.0f, kNmHeaderBlue);
            c.nm_text("ROSTER CONTROL", rx + 14.0f, top + 9.0f, 20.0f, kNmYellow, 0, 0.0f, true);

            if (!h.adv_w_list.empty() && h.adv_w_cursor >= 0 && h.adv_w_cursor < static_cast<int>(h.adv_w_list.size())) {
                const auto& cur = h.adv_w_list[size_t(h.adv_w_cursor)];
                const bool in_r = (h.adv_checked_sids.count(cur.sid) != 0);
                c.nm_portrait_box(cur.sid, rx + 20.0f, top + 54.0f, 104.0f, in_r);
                c.nm_text(cur.name, rx + 136.0f, top + 56.0f, 22.0f, kNmYellow, 0, rw - 150.0f, true);
                c.nm_text("ORIGIN: " + to_upper(cur.game), rx + 136.0f, top + 88.0f, 15.0f, kNmSilver, 0, rw - 150.0f);
                c.nm_text(in_r ? "STATUS: ON ROSTER" : "STATUS: EXCLUDED",
                          rx + 136.0f, top + 114.0f, 17.0f, in_r ? kNmGreen : kNmRedAlert, 0, rw - 150.0f);
            }
            c.fill_rect(rx + 16.0f, top + 174.0f, rw - 32.0f, 2.0f, 0x58649CB0u);
            c.nm_text("ACTIVE CAREER ROSTER", rx + 18.0f, top + 188.0f, 16.0f, kNmCyan);
            c.nm_text(std::to_string(h.adv_checked_sids.size()) + " WRESTLERS SELECTED",
                      rx + 18.0f, top + 214.0f, 22.0f, kNmGold, 0, rw - 36.0f);
            c.nm_text(h.edit_cfg.custom_roster_active ? "Mode: Custom Specific Selection" : "Mode: From Selected Groups",
                      rx + 18.0f, top + 246.0f, 15.0f, kNmSilver, 0, rw - 36.0f);

            float hy = top + 292.0f;
            draw_footer_prompt(c, rx + 18.0f, hy, "A",   28.0f, kBadgeA, "Toggle Highlighted", kNmYellow); hy += 36.0f;
            draw_footer_prompt(c, rx + 18.0f, hy, "C-U", 38.0f, kBadgeC, "Add All in Filter", kNmGreen); hy += 36.0f;
            draw_footer_prompt(c, rx + 18.0f, hy, "C-D", 38.0f, kBadgeC, "Remove All in Filter", kNmSilver); hy += 36.0f;
            draw_footer_prompt(c, rx + 18.0f, hy, "Z",   28.0f, kBadgeZ, "Reset to Group Defaults", kNmCyan);
        } else {
            // ---- ADV TAB 1: EVENT-TO-ARENA ASSIGNMENT ----
            const float lw = 656.0f;
            c.nm_panel(kSafeX, top, lw, ch, false);
            c.fill_rect(kSafeX + 2.0f, top + 2.0f, lw - 4.0f, 38.0f, kNmHeaderRed);
            c.nm_text("EVENT SCHEDULE (" + std::to_string(h.adv_events.size()) + " EVENTS)", kSafeX + 14.0f, top + 9.0f, 19.0f, kNmYellow, 0, 340.0f, true);
            c.nm_text("ASSIGNED ARENA", kSafeX + lw - 16.0f, top + 11.0f, 16.0f, kNmGold, 2);

            constexpr int kEvVis = 10;
            const float rh = (ch - 48.0f) / float(kEvVis);
            for (int r = 0; r < kEvVis; r++) {
                const int idx = h.adv_e_scroll + r;
                if (idx >= static_cast<int>(h.adv_events.size())) break;
                const auto& ev = h.adv_events[size_t(idx)];
                const bool sel = (idx == h.adv_e_cursor);
                const auto oit = h.edit_cfg.event_arenas.find(ev.id);
                const bool custom = (oit != h.edit_cfg.event_arenas.end() && !oit->second.empty());
                const std::string arena_lbl = native::universe_arena_display_name(custom ? oit->second : ev.default_arena_spec);
                const float ry = top + 44.0f + float(r) * rh;
                if (sel) c.nm_glow_bar(kSafeX + 10.0f, ry, lw - 20.0f, rh - 4.0f);
                else c.fill_rect(kSafeX + 10.0f, ry, lw - 20.0f, rh - 4.0f, (r & 1) ? kNmRowOdd : kNmRowEven);

                const std::string tag = ev.is_ppv ? ("M" + std::to_string(ev.ppv_week / 4)) : "TV";
                c.fill_rect(kSafeX + 16.0f, ry + (rh - 24.0f) * 0.5f, 36.0f, 20.0f, ev.is_ppv ? kNmHeaderRed : kNmHeaderBlue);
                c.nm_text(tag, kSafeX + 34.0f, ry + (rh - 21.0f) * 0.5f, 13.0f, kNmYellow, 1);

                c.nm_text(ev.name, kSafeX + 60.0f, ry + (rh - 21.0f) * 0.5f, 17.0f, sel ? kNmYellow : kNmWhite, 0, 270.0f);
                c.nm_text((custom ? "* " : "") + arena_lbl, kSafeX + lw - 18.0f, ry + (rh - 19.0f) * 0.5f, 15.0f,
                          custom ? kNmGold : (sel ? kNmWhite : kNmSilver), 2, 290.0f);
            }

            // Right Panel: Selected Event Arena Details
            const float rx = kSafeX + lw + 14.0f, rw = kSafeR - rx;
            c.nm_panel(rx, top, rw, ch, true);
            c.fill_rect(rx + 2.0f, top + 2.0f, rw - 4.0f, 38.0f, kNmHeaderBlue);
            c.nm_text("EVENT ARENA", rx + 14.0f, top + 9.0f, 20.0f, kNmYellow, 0, 0.0f, true);

            if (!h.adv_events.empty() && h.adv_e_cursor >= 0 && h.adv_e_cursor < static_cast<int>(h.adv_events.size())) {
                const auto& ev = h.adv_events[size_t(h.adv_e_cursor)];
                const auto oit = h.edit_cfg.event_arenas.find(ev.id);
                const bool custom = (oit != h.edit_cfg.event_arenas.end() && !oit->second.empty());
                const std::string cur_lbl = native::universe_arena_display_name(custom ? oit->second : ev.default_arena_spec);
                const std::string def_lbl = native::universe_arena_display_name(ev.default_arena_spec);

                c.nm_text(ev.name, rx + 16.0f, top + 52.0f, 21.0f, kNmYellow, 0, rw - 32.0f, true);
                c.nm_text(ev.is_ppv ? (std::string(native::universe_month_name_for(h.edit_cfg.scaffold_id, ev.ppv_week)) + " PAY-PER-VIEW")
                                    : "WEEKLY TELEVISION SHOW",
                          rx + 16.0f, top + 82.0f, 15.0f, kNmCyan, 0, rw - 32.0f);
                c.nm_text(ev.tagline, rx + 16.0f, top + 106.0f, 15.0f, kNmSilver, 0, rw - 32.0f);

                c.fill_rect(rx + 16.0f, top + 138.0f, rw - 32.0f, 76.0f, 0x0C0A24D8u);
                c.outline_rect(rx + 16.0f, top + 138.0f, rw - 32.0f, 76.0f, 1.5f, custom ? kNmGold : 0x6E78B8B0u);
                c.nm_text(custom ? "CUSTOM ARENA" : "DEFAULT ARENA", rx + 26.0f, top + 146.0f, 14.0f, custom ? kNmGold : kNmCyan);
                c.nm_text(cur_lbl, rx + 26.0f, top + 170.0f, 18.0f, kNmWhite, 0, rw - 52.0f);
                if (custom) {
                    c.nm_text("Default: " + def_lbl, rx + 16.0f, top + 224.0f, 14.0f, kNmMuted, 0, rw - 32.0f);
                }
            }

            float hy = top + 266.0f;
            draw_footer_prompt(c, rx + 16.0f, hy, "A",   28.0f, kBadgeA, "Open Arena Picker", kNmYellow); hy += 36.0f;
            c.nm_text("LEFT / RIGHT  Quick-Cycle Arena", rx + 16.0f, hy + 4.0f, 15.0f, kNmWhite, 0, rw - 32.0f); hy += 34.0f;
            draw_footer_prompt(c, rx + 16.0f, hy, "C-D", 38.0f, kBadgeC, "Reset Event Default", kNmSilver); hy += 36.0f;
            draw_footer_prompt(c, rx + 16.0f, hy, "Z",   28.0f, kBadgeZ, "Reset All Arenas", kNmCyan);
        }

        // Categorized Arena Picker Modal Overlay
        if (h.arena_pick_open) {
            c.fill_rect(0, 0, kCanvasW, kCanvasH, 0x060614C4u);
            const float mx = 190.0f, my = 86.0f, mw = 900.0f, mh = 548.0f;
            c.nm_panel(mx, my, mw, mh, true);
            const std::string ev_name = (!h.adv_events.empty() && h.adv_e_cursor < static_cast<int>(h.adv_events.size()))
                ? h.adv_events[size_t(h.adv_e_cursor)].name : "EVENT";
            c.fill_rect(mx + 2.0f, my + 2.0f, mw - 4.0f, 40.0f, kNmHeaderRed);
            c.nm_text("PICK ARENA FOR: " + ev_name, mx + 18.0f, my + 10.0f, 21.0f, kNmYellow, 0, mw - 36.0f, true);

            // Category L/R strip
            const std::string cat_lbl = (!h.arena_pick_cat_names.empty() && h.arena_pick_cat < static_cast<int>(h.arena_pick_cat_names.size()))
                ? h.arena_pick_cat_names[size_t(h.arena_pick_cat)] : "ALL";
            c.nm_badge("L", mx + 16.0f, my + 50.0f, 28.0f, 24.0f, kBadgeLR);
            c.nm_text("CATEGORY: " + cat_lbl + "  (" + std::to_string(h.arena_pick_cat + 1) + "/" +
                      std::to_string(std::max<size_t>(1u, h.arena_pick_cats.size())) + ")",
                      mx + mw * 0.5f, my + 52.0f, 18.0f, kNmCyan, 1, mw - 110.0f);
            c.nm_badge("R", mx + mw - 44.0f, my + 50.0f, 28.0f, 24.0f, kBadgeLR);
            c.fill_rect(mx + 14.0f, my + 82.0f, mw - 28.0f, 2.0f, 0x58649CB0u);

            constexpr int kPickVis = 10;
            const float prh = 40.0f;
            for (int r = 0; r < kPickVis; r++) {
                const int idx = h.arena_pick_scroll + r;
                if (idx >= static_cast<int>(h.arena_pick_list.size())) break;
                const auto& ao = h.arena_pick_list[size_t(idx)];
                const bool sel = (idx == h.arena_pick_cursor);
                const float ry = my + 90.0f + float(r) * prh;
                if (sel) c.nm_glow_bar(mx + 16.0f, ry, mw - 32.0f, prh - 4.0f);
                else c.fill_rect(mx + 16.0f, ry, mw - 32.0f, prh - 4.0f, (r & 1) ? kNmRowOdd : kNmRowEven);

                c.nm_text(ao.display_name, mx + 28.0f, ry + 8.0f, 19.0f,
                          sel ? kNmYellow : (ao.choice_idx < 0 ? kNmGreen : kNmWhite), 0, 560.0f);
                c.nm_text(ao.category_name, mx + mw - 28.0f, ry + 10.0f, 15.0f,
                          sel ? kNmWhite : kNmSilver, 2, 240.0f);
            }
            c.nm_text("L/R Category   A Assign Arena   B Cancel", mx + mw * 0.5f, my + mh - 32.0f, 16.0f, kNmSilver, 1);
        }

        // Bottom Prompt Bar
        c.nm_panel(kSafeX, 654.0f, kSafeW, 40.0f, false);
        draw_footer_lr_prompt(c, kSafeX + 16.0f, 662.0f, "Switch Tab");
        draw_footer_prompt(c, kSafeX + 216.0f, 662.0f, "A", 26.0f, kBadgeA, h.adv_tab == 0 ? "Toggle Wrestler" : "Pick Arena", kNmYellow);
        draw_footer_prompt(c, kSafeX + 480.0f, 662.0f, "B", 26.0f, kBadgeB, "Save & Return", kNmGreen);
        return;
    }

    // ==================== MULTI-CAREER SELECTOR SCREEN ====================
    if (h.selector_open) {
        c.nm_panel(kSafeX, 18.0f, kSafeW, 60.0f, false);
        c.nm_text("Career Mode", kSafeX + 18.0f, 20.0f, 30.0f, kNmRedTitle, 0, 0.0f, true);
        c.nm_text("SELECT OR CREATE CAREER", kSafeX + 528.0f, 28.0f, 22.0f, kNmCyan, 1, 360.0f, true);
        const std::string cnt_str = std::to_string(h.saved_careers.size()) +
            (h.saved_careers.size() == 1 ? " SAVED CAREER" : " SAVED CAREERS");
        c.nm_text(cnt_str, kSafeR - 18.0f, 34.0f, 16.0f, kNmYellow, 2, 220.0f);

        const float content_top = 92.0f;
        const float content_h = 548.0f;
        const float lw = 540.0f;

        // Left Panel: "+ NEW CAREER MODE" + Saved Careers List
        c.nm_panel(kSafeX, content_top, lw, content_h, true);
        c.fill_rect(kSafeX + 2.0f, content_top + 2.0f, lw - 4.0f, 38.0f, kNmHeaderBlue);
        c.nm_text("CAREER SLOTS", kSafeX + 16.0f, content_top + 9.0f, 20.0f, kNmYellow, 0, 260.0f, true);

        constexpr int kSelVis = 8;
        const int total_rows = 1 + static_cast<int>(h.saved_careers.size());
        if (total_rows > kSelVis) {
            c.nm_text(std::to_string(h.selector_cursor + 1) + " / " + std::to_string(total_rows),
                      kSafeX + lw - 16.0f, content_top + 11.0f, 16.0f, kNmSilver, 2, 90.0f);
        }

        const float ry0 = content_top + 48.0f;
        const float row_h = 58.0f;
        for (int vi = 0; vi < kSelVis; ++vi) {
            const int idx = h.selector_scroll + vi;
            if (idx >= total_rows) break;
            const float ry = ry0 + float(vi) * (row_h + 4.0f);
            const bool sel = (idx == h.selector_cursor);
            if (sel) c.nm_glow_bar(kSafeX + 10.0f, ry, lw - 20.0f, row_h);
            else c.fill_rect(kSafeX + 10.0f, ry, lw - 20.0f, row_h, (vi & 1) ? kNmRowOdd : kNmRowEven);

            if (idx == 0) {
                c.nm_text("+ NEW CAREER MODE", kSafeX + 24.0f, ry + 16.0f, 22.0f, sel ? kNmYellow : kNmGreen, 0, lw - 48.0f, sel);
            } else {
                const auto& sc = h.saved_careers[size_t(idx - 1)];
                c.nm_text(to_upper(sc.player_name), kSafeX + 24.0f, ry + 6.0f, 20.0f, sel ? kNmYellow : kNmWhite, 0, lw - 170.0f, sel);
                c.nm_text("YR " + std::to_string(sc.year) + " WK " + std::to_string(sc.week),
                          kSafeX + lw - 22.0f, ry + 8.0f, 16.0f, sel ? kNmWhite : kNmGold, 2, 130.0f);
                c.nm_text(sc.scaffold_name + "  |  " + to_upper(sc.alignment),
                          kSafeX + 24.0f, ry + 32.0f, 14.0f, sel ? kNmWhite : kNmCyan, 0, lw - 48.0f);
            }
        }

        // Right Panel: Highlighted Career Details & Portrait Preview
        const float rx = kSafeX + lw + 16.0f;
        const float rw = kSafeR - rx;
        c.nm_panel(rx, content_top, rw, content_h, false);
        c.fill_rect(rx + 2.0f, content_top + 2.0f, rw - 4.0f, 38.0f, kNmHeaderBlue);

        if (h.selector_cursor == 0) {
            c.nm_text("START A NEW CAREER", rx + 16.0f, content_top + 9.0f, 20.0f, kNmGreen, 0, rw - 32.0f, true);
            float ty = content_top + 66.0f;
            c.nm_text("CREATE A NEW CAREER SAVE", rx + 20.0f, ty, 22.0f, kNmYellow, 0, rw - 40.0f, true);
            ty += 44.0f;
            c.nm_text("- PICK ANY EVENT SCHEDULE:", rx + 20.0f, ty, 17.0f, kNmWhite, 0, rw - 40.0f);
            ty += 26.0f;
            c.nm_text("  WWF ATTITUDE, WCW, OR VPW 2.", rx + 20.0f, ty, 16.0f, kNmCyan, 0, rw - 40.0f);
            ty += 38.0f;
            c.nm_text("- MULTIPLE SAVES SUPPORTED:", rx + 20.0f, ty, 17.0f, kNmWhite, 0, rw - 40.0f);
            ty += 26.0f;
            c.nm_text("  EXISTING CAREERS ARE NEVER", rx + 20.0f, ty, 16.0f, kNmSilver, 0, rw - 40.0f);
            ty += 24.0f;
            c.nm_text("  OVERWRITTEN WHEN STARTING NEW.", rx + 20.0f, ty, 16.0f, kNmSilver, 0, rw - 40.0f);
            ty += 42.0f;
            c.nm_text("- TO DELETE A CAREER, OPEN IT", rx + 20.0f, ty, 16.0f, kNmSilver, 0, rw - 40.0f);
            ty += 24.0f;
            c.nm_text("  AND USE RECORD -> DELETE CAREER.", rx + 20.0f, ty, 16.0f, kNmSilver, 0, rw - 40.0f);
            ty += 56.0f;
            c.nm_text("PRESS A TO LAUNCH SETUP WIZARD", rx + rw * 0.5f, ty, 18.0f, kNmGreen, 1, rw - 32.0f, true);
        } else {
            const auto& sc = h.saved_careers[size_t(h.selector_cursor - 1)];
            c.nm_text("CAREER SUMMARY", rx + 16.0f, content_top + 9.0f, 20.0f, kNmYellow, 0, rw - 32.0f, true);
            c.nm_portrait_box(sc.player_sid, rx + 20.0f, content_top + 56.0f, 128.0f, true);
            c.nm_text(to_upper(sc.player_name), rx + 164.0f, content_top + 62.0f, 24.0f, kNmYellow, 0, rw - 180.0f, true);
            c.nm_text(sc.scaffold_name, rx + 164.0f, content_top + 96.0f, 17.0f, kNmCyan, 0, rw - 180.0f);
            c.nm_text("ALIGNMENT: " + to_upper(sc.alignment), rx + 164.0f, content_top + 124.0f, 15.0f, kNmSilver, 0, rw - 180.0f);
            c.nm_text("TARGET: " + native::universe_title_display_name(sc.target_title),
                      rx + 164.0f, content_top + 150.0f, 15.0f, kNmGold, 0, rw - 180.0f);

            const float sy = content_top + 206.0f;
            struct InfoRow { std::string k; std::string v; uint32_t col; };
            const InfoRow rows_info[4] = {
                { "SEASON PROGRESS", "YEAR " + std::to_string(sc.year) + "  -  WEEK " + std::to_string(sc.week) + " / " + std::to_string(sc.weeks_per_year), kNmWhite },
                { "ACTIVE ROSTER",   std::to_string(sc.roster_count) + " SUPERSTARS", kNmCyan },
                { "PPV VICTORIES",   std::to_string(sc.ppv_wins) + " WINS", kNmGreen },
                { "SAVE STATUS",     sc.is_active ? "LAST PLAYED" : "SAVED", sc.is_active ? kNmGold : kNmSilver },
            };
            for (int r = 0; r < 4; ++r) {
                const float y = sy + float(r) * 58.0f;
                c.fill_rect(rx + 18.0f, y, rw - 36.0f, 50.0f, (r & 1) ? kNmRowOdd : kNmRowEven);
                c.outline_rect(rx + 18.0f, y, rw - 36.0f, 50.0f, 1.5f, 0x58649CA0u);
                c.nm_text(rows_info[r].k, rx + 30.0f, y + 6.0f, 13.0f, kNmCyan);
                c.nm_text(rows_info[r].v, rx + 30.0f, y + 24.0f, 17.0f, rows_info[r].col, 0, rw - 60.0f);
            }
            c.nm_text("PRESS A TO CONTINUE THIS CAREER", rx + rw * 0.5f, content_top + content_h - 42.0f, 18.0f, kNmGreen, 1, rw - 32.0f, true);
        }

        if (h.toast_timer > 0 && !h.toast_msg.empty()) {
            c.fill_rect(kSafeX + 180.0f, 594.0f, kSafeW - 360.0f, 38.0f, 0x164E1EE8u);
            c.outline_rect(kSafeX + 180.0f, 594.0f, kSafeW - 360.0f, 38.0f, 2.0f, kNmGreen);
            c.nm_text(h.toast_msg, kSafeX + kSafeW * 0.5f, 603.0f, 17.0f, kNmYellow, 1, kSafeW - 384.0f);
        }

        c.nm_panel(kSafeX, 654.0f, kSafeW, 40.0f, false);
        draw_footer_prompt(c, kSafeX + 24.0f,  662.0f, "A", 26.0f, kBadgeA,
                           h.selector_cursor == 0 ? "New Career Mode" : "Load Career", kNmYellow);
        draw_footer_prompt(c, kSafeX + 640.0f, 662.0f, "B", 26.0f, kBadgeB, "Exit to Single Play");
        return;
    }

    // ==================== WIZARD: NEW CAREER SETUP (PAGE 0: SCHEDULE & GROUPS, PAGE 1: SUPERSTAR SELECT) ====================
    if (h.wizard_open && h.wiz_page == 0) {
        const auto sc_ed = native::universe_scaffold_info(h.edit_cfg.scaffold_id);
        c.nm_panel(kSafeX, 18.0f, kSafeW, 60.0f, false);
        c.nm_text("Career Mode", kSafeX + 18.0f, 20.0f, 28.0f, kNmRedTitle, 0, 0.0f, true);
        c.nm_text("STEP 1 OF 2  -  SETUP", kSafeX + 18.0f, 52.0f, 15.0f, kNmGold, 0, 260.0f);
        c.nm_text("Schedule & Roster Groups", kSafeX + 528.0f, 28.0f, 22.0f, kNmCyan, 1, 430.0f, true);
        c.nm_text(sc_ed.name, kSafeR - 18.0f, 34.0f, 17.0f, kNmYellow, 2, 240.0f);

        float py0 = 86.0f;
        if (h.toast_timer > 0 && !h.toast_msg.empty()) {
            c.nm_panel(kSafeX, 84.0f, kSafeW, 30.0f, true);
            c.nm_text(h.toast_msg, kSafeX + kSafeW * 0.5f, 89.0f, 16.0f, kNmYellow, 1, kSafeW - 36.0f);
            py0 = 120.0f;
        }
        const float ph = 646.0f - py0;

        // Left Panel: Event Scaffolding + Action Rows + Character Select Roster Group Checkboxes
        const float lx = kSafeX, lw = 588.0f;
        c.nm_panel(lx, py0, lw, ph, false);

        // Row 0: Event Scaffolding Picker (< WWF NO MERCY / WM2000 / WCW / VPW >)
        {
            const bool sel = (h.wiz_setup_cursor == 0);
            const float ry = py0 + 8.0f;
            if (sel) c.nm_glow_bar(lx + 10.0f, ry, lw - 20.0f, 44.0f);
            else c.fill_rect(lx + 10.0f, ry, lw - 20.0f, 44.0f, kNmHeaderBlue);
            c.nm_text("EVENT SCHEDULE", lx + 20.0f, ry + 5.0f, 13.0f, sel ? kNmWhite : kNmCyan);
            c.nm_text("<  " + sc_ed.name + "  >", lx + lw - 20.0f, ry + 10.0f, 20.0f, kNmYellow, 2, 340.0f, true);
            c.nm_text("LEFT / RIGHT: WWF / WM2000 / WCW / VPW", lx + 20.0f, ry + 24.0f, 12.0f, sel ? kNmWhite : kNmSilver, 0, 310.0f);
        }

        // Row 1: Target Championship (< belt name >)
        {
            const bool sel = (h.wiz_setup_cursor == 1);
            const float ry = py0 + 57.0f;
            if (sel) c.nm_glow_bar(lx + 10.0f, ry, lw - 20.0f, 34.0f);
            else c.fill_rect(lx + 10.0f, ry, lw - 20.0f, 34.0f, kNmRowEven);
            c.nm_text("TARGET BELT", lx + 20.0f, ry + 8.0f, 15.0f, sel ? kNmWhite : kNmCyan);
            c.nm_text("<  " + native::universe_title_display_name_for(h.edit_cfg.scaffold_id, kBeltIds[h.wiz_belt_idx]) + "  >",
                      lx + lw - 20.0f, ry + 8.0f, 16.0f, sel ? kNmYellow : kNmGold, 2, 370.0f);
        }

        // Row 2: Alignment (< FACE / HEEL >)
        {
            const bool sel = (h.wiz_setup_cursor == 2);
            const float ry = py0 + 95.0f;
            if (sel) c.nm_glow_bar(lx + 10.0f, ry, lw - 20.0f, 34.0f);
            else c.fill_rect(lx + 10.0f, ry, lw - 20.0f, 34.0f, kNmRowOdd);
            c.nm_text("ALIGNMENT", lx + 20.0f, ry + 8.0f, 15.0f, sel ? kNmWhite : kNmCyan);
            c.nm_text(h.wiz_align_idx == 0 ? "<  FAN FAVORITE (FACE)  >" : "<  RULEBREAKER (HEEL)  >",
                      lx + lw - 20.0f, ry + 8.0f, 16.0f, sel ? kNmYellow : (h.wiz_align_idx == 0 ? kNmBlueFace : kNmRedAlert), 2, 370.0f);
        }

        // Row 3: Next: Pick Superstar (opens native No Mercy Character Select!)
        {
            const bool sel = (h.wiz_setup_cursor == 3);
            const float ry = py0 + 134.0f;
            if (sel) c.nm_glow_bar(lx + 10.0f, ry, lw - 20.0f, 34.0f);
            else {
                c.grad_rect(lx + 10.0f, ry, lw - 20.0f, 34.0f, 0x1E5422D8u, 0x123418D8u, 0.0f);
                c.outline_rect(lx + 10.0f, ry, lw - 20.0f, 34.0f, 1.5f, kNmGreen);
            }
            c.nm_text(">> NEXT: PICK SUPERSTAR & BEGIN >>", lx + lw * 0.5f, ry + 7.0f, 18.0f, sel ? kNmYellow : kNmGreen, 1, lw - 36.0f, true);
        }

        // Row 4: Advanced Settings (Specific Wrestlers & Event Arenas)
        {
            const bool sel = (h.wiz_setup_cursor == 4);
            const float ry = py0 + 173.0f;
            if (sel) c.nm_glow_bar(lx + 10.0f, ry, lw - 20.0f, 32.0f);
            else {
                c.fill_rect(lx + 10.0f, ry, lw - 20.0f, 32.0f, kNmRowOdd);
                c.outline_rect(lx + 10.0f, ry, lw - 20.0f, 32.0f, 1.2f, kNmGold);
            }
            c.nm_text("ADVANCED SETTINGS  (Wrestlers / Event Arenas)", lx + 20.0f, ry + 6.0f, 16.0f, sel ? kNmYellow : kNmGold, 0, lw - 44.0f);
        }

        // Row 5: ALL GROUPS toggle
        {
            const bool sel = (h.wiz_setup_cursor == 5);
            const float ry = py0 + 210.0f;
            if (sel) c.nm_glow_bar(lx + 10.0f, ry, lw - 20.0f, 32.0f);
            else c.fill_rect(lx + 10.0f, ry, lw - 20.0f, 32.0f, kNmRowEven);
            c.fill_rect(lx + 18.0f, ry + 6.0f, 22.0f, 20.0f, h.edit_cfg.all_groups ? 0x1E6C24E8u : 0x12122AD8u);
            c.outline_rect(lx + 18.0f, ry + 6.0f, 22.0f, 20.0f, 1.5f, h.edit_cfg.all_groups ? kNmGreen : 0x6E78B8B0u);
            if (h.edit_cfg.all_groups) c.nm_text("X", lx + 29.0f, ry + 7.0f, 16.0f, kNmYellow, 1);
            c.nm_text("ALL CHARACTER SELECT GROUPS", lx + 48.0f, ry + 6.0f, 17.0f, sel ? kNmYellow : kNmGold);
            c.nm_text(h.edit_cfg.all_groups ? "ON" : "OFF", lx + lw - 20.0f, ry + 7.0f, 16.0f, h.edit_cfg.all_groups ? kNmGreen : kNmMuted, 2);
        }

        c.fill_rect(lx + 12.0f, py0 + 248.0f, lw - 24.0f, 2.0f, 0x58649CB0u);
        c.nm_text("ROSTER GROUPS (" + std::to_string(h.avail_groups.size()) + " AVAILABLE)", lx + 16.0f, py0 + 254.0f, 15.0f, kNmCyan);
        c.nm_text("WRESTLERS", lx + lw - 18.0f, py0 + 254.0f, 15.0f, kNmCyan, 2);

        constexpr int kVisGroups = 5;
        const float grh = (ph - 282.0f) / float(kVisGroups);
        for (int r = 0; r < kVisGroups; r++) {
            const int gi = h.wiz_setup_scroll + r;
            if (gi >= static_cast<int>(h.avail_groups.size())) break;
            const auto& grp = h.avail_groups[size_t(gi)];
            const bool sel = (h.wiz_setup_cursor == 6 + gi);
            const bool chk = group_is_selected_locked(h, grp.name);
            const float ry = py0 + 276.0f + float(r) * grh;
            if (sel) c.nm_glow_bar(lx + 10.0f, ry, lw - 20.0f, grh - 4.0f);
            else c.fill_rect(lx + 10.0f, ry, lw - 20.0f, grh - 4.0f, (r & 1) ? kNmRowOdd : kNmRowEven);

            c.fill_rect(lx + 18.0f, ry + (grh - 24.0f) * 0.5f, 22.0f, 20.0f, chk ? 0x1E6C24E8u : 0x12122AD8u);
            c.outline_rect(lx + 18.0f, ry + (grh - 24.0f) * 0.5f, 22.0f, 20.0f, 1.5f, chk ? kNmGreen : 0x6E78B8B0u);
            if (chk) c.nm_text("X", lx + 29.0f, ry + (grh - 22.0f) * 0.5f, 16.0f, kNmYellow, 1);

            c.nm_text(grp.name, lx + 48.0f, ry + (grh - 21.0f) * 0.5f, 18.0f, sel ? kNmYellow : (chk ? kNmWhite : kNmSilver), 0, 345.0f);
            const char* stag = (grp.section == 1) ? "[CUSTOM]" : (grp.section == 2 ? "[MOD]" : "[GAME]");
            c.nm_text(stag, lx + lw - 92.0f, ry + (grh - 18.0f) * 0.5f, 13.0f, grp.section == 1 ? kNmGreen : (grp.section == 2 ? kNmOrange : kNmCyan), 2);
            c.nm_text(std::to_string(grp.sids.size()), lx + lw - 20.0f, ry + (grh - 19.0f) * 0.5f, 16.0f, chk ? kNmGold : kNmMuted, 2);
        }

        // Right Panel: Season Preview + Active Roster + Marquee Events
        const float rx = lx + lw + 14.0f, rw = kSafeR - rx;
        c.nm_panel(rx, py0, rw, ph, true);
        c.fill_rect(rx + 2.0f, py0 + 2.0f, rw - 4.0f, 38.0f, kNmHeaderRed);
        c.nm_text("SEASON OVERVIEW", rx + 16.0f, py0 + 9.0f, 20.0f, kNmYellow, 0, 0.0f, true);

        c.nm_text(sc_ed.subtitle, rx + 18.0f, py0 + 48.0f, 20.0f, kNmGold, 0, rw - 36.0f, true);
        c.nm_text(sc_ed.tv_summary, rx + 18.0f, py0 + 78.0f, 15.0f, kNmWhite, 0, rw - 36.0f);
        c.nm_text(sc_ed.ppv_summary, rx + 18.0f, py0 + 102.0f, 14.0f, kNmCyan, 0, rw - 36.0f);

        c.fill_rect(rx + 16.0f, py0 + 128.0f, rw - 32.0f, 2.0f, 0x58649CB0u);

        // Marquee Big 4 + Finale Preview with Resolved Arenas
        c.nm_text("MARQUEE EVENTS & ARENAS", rx + 18.0f, py0 + 138.0f, 15.0f, kNmCyan);
        int shown = 0;
        for (const auto& ev : h.adv_events) {
            if (!ev.is_ppv || !ev.is_big4) continue;
            if (shown >= 5) break;
            const auto oit = h.edit_cfg.event_arenas.find(ev.id);
            const std::string aspec = (oit != h.edit_cfg.event_arenas.end() && !oit->second.empty()) ? oit->second : ev.default_arena_spec;
            const float ey = py0 + 162.0f + float(shown) * 24.0f;
            c.nm_text(ev.name, rx + 20.0f, ey, 14.0f, kNmWhite, 0, 205.0f);
            c.nm_text(native::universe_arena_display_name(aspec), rx + rw - 18.0f, ey, 13.0f,
                      (oit != h.edit_cfg.event_arenas.end()) ? kNmGold : kNmSilver, 2, 195.0f);
            shown++;
        }

        c.fill_rect(rx + 16.0f, py0 + 292.0f, rw - 32.0f, 2.0f, 0x58649CB0u);
        c.nm_text("TARGET CHAMPIONSHIP & ROSTER", rx + 18.0f, py0 + 300.0f, 14.0f, kNmCyan);
        c.rom_tex(rom_belt_file_id_for(h.edit_cfg.scaffold_id, kBeltIds[h.wiz_belt_idx]), rx + 18.0f, py0 + 322.0f, 140.0f, 35.0f, 1.0f);
        c.nm_text(native::universe_title_display_name_for(h.edit_cfg.scaffold_id, kBeltIds[h.wiz_belt_idx]),
                  rx + 166.0f, py0 + 322.0f, 15.0f, kNmGold, 0, rw - 182.0f);
        c.nm_text(std::to_string(h.active_roster_set.size()) + " WRESTLERS  |  " + (h.wiz_align_idx == 0 ? "FACE" : "HEEL"),
                  rx + 166.0f, py0 + 344.0f, 14.0f, kNmGreen, 0, rw - 182.0f);
        std::string adv_note = h.edit_cfg.custom_roster_active ? "Custom Specific Wrestlers Active" : "From Checked Roster Groups";
        c.nm_text(adv_note, rx + 18.0f, py0 + 366.0f, 13.0f, kNmSilver, 0, rw - 36.0f);
        if (!h.edit_cfg.event_arenas.empty()) {
            c.nm_text(std::to_string(h.edit_cfg.event_arenas.size()) + " Custom Event Arena Override(s)",
                      rx + 18.0f, py0 + 386.0f, 13.0f, kNmCyan, 0, rw - 36.0f);
        }

        // Action Hints pinned cleanly to bottom of right panel
        const float by_adv = py0 + ph - 98.0f;
        c.fill_rect(rx + 18.0f, by_adv, rw - 36.0f, 36.0f, kNmRowOdd);
        c.outline_rect(rx + 18.0f, by_adv, rw - 36.0f, 36.0f, 1.5f, kNmGold);
        c.nm_badge("Z", rx + 28.0f, by_adv + 6.0f, 26.0f, 24.0f, kBadgeZ);
        c.nm_text("Advanced Settings (Wrestlers/Arenas)", rx + rw * 0.5f + 14.0f, by_adv + 8.0f, 15.0f, kNmGold, 1, rw - 80.0f);

        const float by_go = py0 + ph - 50.0f;
        c.nm_glow_bar(rx + 18.0f, by_go, rw - 36.0f, 38.0f);
        c.nm_badge("R", rx + 28.0f, by_go + 7.0f, 28.0f, 24.0f, kBadgeLR);
        c.nm_text("Next: Pick Superstar", rx + rw * 0.5f + 12.0f, by_go + 8.0f, 20.0f, kNmYellow, 1, 0.0f, true);

        // Bottom Prompt Bar
        c.nm_panel(kSafeX, 654.0f, kSafeW, 40.0f, false);
        draw_footer_prompt(c, kSafeX + 16.0f,  662.0f, "A", 26.0f, kBadgeA,  "Select / Toggle", kNmYellow);
        draw_footer_prompt(c, kSafeX + 242.0f, 662.0f, "Z", 26.0f, kBadgeZ,  "Advanced Settings", kNmGold);
        draw_footer_prompt(c, kSafeX + 492.0f, 662.0f, "R", 26.0f, kBadgeLR, "Next Step", kNmGreen);
        draw_footer_prompt(c, kSafeX + 678.0f, 662.0f, "B", 26.0f, kBadgeB,  "Back");
        return;
    }

    if (h.wizard_open) {
        const auto sc_ed = native::universe_scaffold_info(h.edit_cfg.scaffold_id);
        // Top No Mercy Header Bar (Page 1: Superstar Select)
        c.nm_panel(kSafeX, 18.0f, kSafeW, 60.0f, false);
        c.nm_text("Career Mode", kSafeX + 18.0f, 20.0f, 28.0f, kNmRedTitle, 0, 0.0f, true);
        c.nm_text(sc_ed.subtitle, kSafeX + 18.0f, 52.0f, 15.0f, kNmGold, 0, 260.0f, false);
        c.nm_text("Step 2: Pick Superstar", kSafeX + 528.0f, 28.0f, 23.0f, kNmCyan, 1, 340.0f, true);
        c.nm_text(sc_ed.name + " Season", kSafeR - 18.0f, 34.0f, 17.0f, kNmYellow, 2, 260.0f, false);

        // Left Panel: Dynamic Filter Bar (CAREER ROSTER / ALL / Installed Groups / CAWS) + Superstar List
        const float lx = kSafeX, lw = 566.0f, py0 = 86.0f, ph = 558.0f;
        c.nm_panel(lx, py0, lw, ph, false);

        c.nm_badge("L", lx + 10.0f, py0 + 10.0f, 28.0f, 26.0f, kBadgeLR);
        const std::string flbl = (!h.wiz_filter_labels.empty() && h.wiz_filter < static_cast<int>(h.wiz_filter_labels.size()))
            ? h.wiz_filter_labels[size_t(h.wiz_filter)] : "CAREER";
        c.grad_rect(lx + 46.0f, py0 + 10.0f, lw - 92.0f, 26.0f, 0x2A7A2CE8u, 0x18521CE8u, 7.0f);
        c.fill_rect(lx + 46.0f, py0 + 34.0f, lw - 92.0f, 3.0f, kNmGreen);
        c.nm_text("FILTER: " + flbl + "  (" + std::to_string(h.wiz_filter + 1) + "/" +
                  std::to_string(std::max<size_t>(1u, h.wiz_filter_labels.size())) + ")",
                  lx + lw * 0.5f, py0 + 14.0f, 16.0f, kNmYellow, 1, lw - 108.0f);
        c.nm_badge("R", lx + lw - 38.0f, py0 + 10.0f, 28.0f, 26.0f, kBadgeLR);

        c.fill_rect(lx + 10.0f, py0 + 44.0f, lw - 20.0f, 2.0f, 0x58649CB0u);
        c.nm_text("SUPERSTARS (" + std::to_string(h.roster_filtered.size()) + ")", lx + 16.0f, py0 + 50.0f, 17.0f, kNmCyan);
        c.nm_text("ORIGIN", lx + lw - 18.0f, py0 + 50.0f, 17.0f, kNmCyan, 2);

        constexpr int kVisRows = 12;
        for (int r = 0; r < kVisRows; r++) {
            const int idx = h.wiz_scroll + r;
            if (idx >= static_cast<int>(h.roster_filtered.size())) break;
            const auto& rc = h.roster_filtered[size_t(idx)];
            const bool sel = (idx == h.wiz_cursor);
            const float ry = py0 + 76.0f + float(r) * 39.0f;
            if (sel) {
                c.nm_glow_bar(lx + 12.0f, ry, lw - 24.0f, 34.0f);
            } else {
                c.fill_rect(lx + 12.0f, ry, lw - 24.0f, 34.0f, (r & 1) ? kNmRowOdd : kNmRowEven);
            }
            c.nm_text(rc.name, lx + 24.0f, ry + 6.0f, 21.0f, sel ? kNmYellow : kNmWhite, 0, 365.0f);
            c.nm_text(to_upper(rc.game), lx + lw - 22.0f, ry + 8.0f, 16.0f,
                      rc.is_caw ? kNmGreen : (sel ? kNmWhite : kNmSilver), 2, 150.0f);
        }

        // Right Panel: Superstar Portrait + ROM Belt + Career Options
        const float rx = lx + lw + 16.0f, rw = kSafeR - rx;
        c.nm_panel(rx, py0, rw, ph, true);

        const std::string chosen_sid  = !h.roster_filtered.empty() ? h.roster_filtered[size_t(h.wiz_cursor)].sid  : "steve_austin";
        const std::string chosen_name = !h.roster_filtered.empty() ? h.roster_filtered[size_t(h.wiz_cursor)].name : "Steve Austin";
        const std::string chosen_game = !h.roster_filtered.empty() ? h.roster_filtered[size_t(h.wiz_cursor)].game : "No Mercy";

        c.nm_portrait_box(chosen_sid, rx + 20.0f, py0 + 18.0f, 112.0f, true);
        c.nm_text("SELECTED SUPERSTAR", rx + 148.0f, py0 + 22.0f, 16.0f, kNmCyan);
        c.nm_text(chosen_name, rx + 148.0f, py0 + 48.0f, 28.0f, kNmYellow, 0, rw - 166.0f, true);
        c.nm_text("GAME: " + to_upper(chosen_game), rx + 148.0f, py0 + 90.0f, 18.0f, kNmSilver, 0, rw - 166.0f);

        c.fill_rect(rx + 16.0f, py0 + 146.0f, rw - 32.0f, 2.0f, 0x58649CB0u);

        c.nm_text("TARGET CHAMPIONSHIP", rx + 20.0f, py0 + 158.0f, 17.0f, kNmCyan);
        c.nm_badge("C-L", rx + rw - 92.0f, py0 + 154.0f, 36.0f, 22.0f, kBadgeC, 0x101018FFu);
        c.nm_badge("C-R", rx + rw - 52.0f, py0 + 154.0f, 36.0f, 22.0f, kBadgeC, 0x101018FFu);

        c.fill_rect(rx + 20.0f, py0 + 184.0f, rw - 40.0f, 94.0f, 0x0C0A24D8u);
        c.outline_rect(rx + 20.0f, py0 + 184.0f, rw - 40.0f, 94.0f, 1.5f, 0x6E78B8B0u);
        c.rom_tex(rom_belt_file_id_for(h.edit_cfg.scaffold_id, kBeltIds[h.wiz_belt_idx]), rx + (rw - 224.0f) * 0.5f, py0 + 190.0f, 224.0f, 56.0f, 1.0f);
        c.nm_text(native::universe_title_display_name_for(h.edit_cfg.scaffold_id, kBeltIds[h.wiz_belt_idx]),
                  rx + rw * 0.5f, py0 + 250.0f, 19.0f, kNmGold, 1, rw - 52.0f);

        c.nm_text("ALIGNMENT", rx + 20.0f, py0 + 294.0f, 17.0f, kNmCyan);
        c.nm_badge("C-U", rx + rw - 56.0f, py0 + 290.0f, 40.0f, 22.0f, kBadgeC, 0x101018FFu);
        c.fill_rect(rx + 20.0f, py0 + 320.0f, rw - 40.0f, 38.0f, kNmRowOdd);
        c.outline_rect(rx + 20.0f, py0 + 320.0f, rw - 40.0f, 38.0f, 1.5f, 0x58649CB0u);
        c.nm_text(h.wiz_align_idx == 0 ? "FAN FAVORITE (FACE)" : "RULEBREAKER (HEEL)",
                  rx + rw * 0.5f, py0 + 328.0f, 20.0f, h.wiz_align_idx == 0 ? kNmBlueFace : kNmRedAlert, 1);

        c.nm_text("SCHEDULE & ROSTER", rx + 20.0f, py0 + 372.0f, 17.0f, kNmCyan);
        c.fill_rect(rx + 20.0f, py0 + 398.0f, rw - 40.0f, 38.0f, kNmRowOdd);
        c.outline_rect(rx + 20.0f, py0 + 398.0f, rw - 40.0f, 38.0f, 1.5f, 0x58649CB0u);
        c.nm_text(sc_ed.name + "  (" + std::to_string(h.active_roster_set.size()) + " WRESTLERS)",
                  rx + rw * 0.5f, py0 + 406.0f, 18.0f, kNmWhite, 1, rw - 52.0f);

        c.nm_text(sc_ed.tv_summary, rx + rw * 0.5f, py0 + 452.0f, 15.0f, kNmSilver, 1, rw - 36.0f);
        c.nm_text(sc_ed.ppv_summary, rx + rw * 0.5f, py0 + 474.0f, 14.0f, kNmGold, 1, rw - 36.0f);

        c.nm_glow_bar(rx + 20.0f, py0 + 502.0f, rw - 40.0f, 40.0f);
        c.nm_badge("START", rx + 32.0f, py0 + 510.0f, 58.0f, 24.0f, kBadgeStart);
        c.nm_text("Begin Career", rx + rw * 0.5f + 22.0f, py0 + 510.0f, 23.0f, kNmYellow, 1, 0.0f, true);

        c.nm_panel(kSafeX, 654.0f, kSafeW, 40.0f, false);
        draw_footer_lr_prompt(c, kSafeX + 18.0f,  662.0f, "Filter");
        draw_footer_prompt(c, kSafeX + 178.0f, 662.0f, "C",   26.0f, kBadgeC,  "Belt / Align");
        draw_footer_prompt(c, kSafeX + 372.0f, 662.0f, "A",   26.0f, kBadgeA,  "Begin Career", kNmYellow);
        draw_footer_prompt(c, kSafeX + 590.0f, 662.0f, "B",   26.0f, kBadgeB,  "Back to Setup");
        return;
    }

    // ==================== MAIN CAREER HUB HEADER ====================
    const auto sc_hub = native::universe_scaffold_info();
    c.nm_panel(kSafeX, 18.0f, kSafeW, 60.0f, false);
    c.nm_text("Career Mode", kSafeX + 18.0f, 20.0f, 28.0f, kNmRedTitle, 0, 0.0f, true);
    c.nm_text(sc_hub.subtitle, kSafeX + 18.0f, 52.0f, 14.0f, kNmGold, 0, 260.0f);
    const int wm_wks = native::universe_weeks_to_wrestlemania(u.week);
    std::string date_top = "YEAR " + std::to_string(u.year) + "  -  " + native::universe_month_name(u.week) +
                           "  WK " + std::to_string(native::universe_week_in_month(u.week)) + "/4";
    std::string date_bot = (wm_wks == 0 ? (sc_hub.finale_name + " WEEK!") : (std::to_string(wm_wks) + " WEEKS TO " + sc_hub.finale_name));
    c.nm_text(date_top, kSafeX + 492.0f, 23.0f, 19.0f, kNmCyan, 1, 360.0f);
    c.nm_text(date_bot, kSafeX + 492.0f, 49.0f, 15.0f, kNmSilver, 1, 360.0f);

    if (u.player.active) {
        const auto it = st.wrestler_stats.find(u.player.sid);
        const int w = it != st.wrestler_stats.end() ? it->second.wins : 0;
        const int l = it != st.wrestler_stats.end() ? it->second.losses : 0;
        const int mom = it != st.wrestler_stats.end() ? it->second.momentum : 55;
        c.nm_portrait_box(u.player.sid, kSafeR - 58.0f, 24.0f, 48.0f, true);
        c.nm_text(native::universe_wrestler_display_name(u.player.sid), kSafeR - 68.0f, 24.0f, 21.0f, kNmWhite, 2, 260.0f);
        std::string rec = std::to_string(w) + "W-" + std::to_string(l) + "L  " +
                          to_upper(u.player.alignment) + "  MOM " + std::to_string(mom) + "%";
        c.nm_text(rec, kSafeR - 68.0f, 50.0f, 16.0f, kNmYellow, 2, 270.0f);
    }

    // ==================== AUTHENTIC SLANTED L [ TABS ] R BAR ====================
    const float tab_y = 84.0f;
    c.nm_badge("L", kSafeX + 2.0f, tab_y + 3.0f, 32.0f, 28.0f, kBadgeLR);
    const float tabs_x0 = kSafeX + 44.0f;
    const float tabs_w = kSafeW - 88.0f;
    const float tab_w = tabs_w / float(TAB_COUNT);
    for (int t = 0; t < TAB_COUNT; t++) {
        const float tx = tabs_x0 + float(t) * tab_w;
        const bool sel = (t == h.tab);
        if (sel) {
            c.grad_rect(tx + 3.0f, tab_y, tab_w - 6.0f, 34.0f, 0x26822AE8u, 0x16521AE8u, 10.0f);
            c.fill_rect(tx + 3.0f, tab_y + 31.0f, tab_w - 6.0f, 3.0f, kNmGreen);
        } else {
            c.grad_rect(tx + 3.0f, tab_y + 2.0f, tab_w - 6.0f, 30.0f, 0x26205CE0u, 0x141038E0u, 10.0f);
            c.fill_rect(tx + 6.0f, tab_y + 2.0f, tab_w - 10.0f, 1.5f, 0x6E78B8A0u);
        }
        c.nm_text(kTabLabels[t], tx + tab_w * 0.5f + 2.0f, tab_y + 7.0f, 19.0f,
                  sel ? kNmYellow : kNmWhite, 1, tab_w - 16.0f, sel);
    }
    c.nm_badge("R", kSafeR - 34.0f, tab_y + 3.0f, 32.0f, 28.0f, kBadgeLR);

    // Optional Toast Notification Banner
    float content_top = 126.0f;
    if (h.toast_timer > 0 && !h.toast_msg.empty()) {
        c.nm_panel(kSafeX, 124.0f, kSafeW, 32.0f, true);
        c.nm_text(h.toast_msg, kSafeX + kSafeW * 0.5f, 130.0f, 18.0f, kNmYellow, 1, kSafeW - 36.0f);
        content_top = 162.0f;
    }

    const float content_h = 648.0f - content_top;

    // ==================== TAB 1: SHOW (WM2000 CARD + VS PORTRAIT MATCHUP) ====================
    if (h.tab == TAB_SHOW) {
        const float lw = 560.0f;
        c.nm_panel(kSafeX, content_top, lw, content_h, false);
        c.fill_rect(kSafeX + 2.0f, content_top + 2.0f, lw - 4.0f, 38.0f,
                    u.current_card.is_ppv ? kNmHeaderRed : kNmHeaderBlue);
        c.nm_text(u.current_card.show_name, kSafeX + 16.0f, content_top + 9.0f, 22.0f,
                  u.current_card.is_ppv ? kNmYellow : kNmWhite, 0, 340.0f, true);
        c.nm_text("NEXT PPV: " + native::universe_next_ppv_name(u.week),
                  kSafeX + lw - 14.0f, content_top + 12.0f, 16.0f, kNmGold, 2, 200.0f);

        const auto& ms = u.current_card.matches;
        const bool show_end_row = player_match_done_on_card(u.current_card);
        const int total_rows = static_cast<int>(ms.size()) + (show_end_row ? 1 : 0);
        const float list_h = content_h - 50.0f;
        const float row_h = std::min(76.0f, list_h / float(std::max(total_rows, 4)));
        for (int i = 0; i < static_cast<int>(ms.size()); i++) {
            const auto& m = ms[size_t(i)];
            const bool sel = (i == h.match_cursor);
            const float ry = content_top + 46.0f + float(i) * row_h;
            if (sel) {
                c.nm_glow_bar(kSafeX + 10.0f, ry, lw - 20.0f, row_h - 5.0f);
            } else {
                c.fill_rect(kSafeX + 10.0f, ry, lw - 20.0f, row_h - 5.0f,
                            m.completed ? kNmRowDone : ((i & 1) ? kNmRowOdd : kNmRowEven));
                if (m.involves_player) c.fill_rect(kSafeX + 10.0f, ry, 5.0f, row_h - 5.0f, kNmGold);
            }

            c.nm_text(format_matchup(m), kSafeX + 22.0f, ry + 5.0f, 17.0f,
                      sel ? kNmYellow : (m.completed ? kNmSilver : kNmWhite), 0, 412.0f);

            if (m.completed) {
                c.nm_text(m.is_draw ? "DRAW" : "FINAL", kSafeX + lw - 18.0f, ry + 7.0f, 14.0f, kNmGreen, 2);
            } else if (m.involves_player) {
                c.nm_text("YOUR MATCH", kSafeX + lw - 18.0f, ry + 7.0f, 14.0f, sel ? kNmWhite : kNmGold, 2);
            } else if (m.is_main_event) {
                c.nm_text("MAIN EVENT", kSafeX + lw - 18.0f, ry + 7.0f, 14.0f, kNmGold, 2);
            }

            if (m.completed) {
                std::string win_line = m.is_draw
                    ? "RESULT: MATCH ENDED IN A DRAW"
                    : ("WINNER: " + join_side_names(m.winner_sids) +
                       (!m.finish_method.empty() ? ("  (" + m.finish_method + ")") : ""));
                if (!m.title_id.empty()) win_line += "  * " + native::universe_title_display_name(m.title_id);
                c.nm_text(win_line, kSafeX + 22.0f, ry + 29.0f, 15.0f,
                          !m.title_id.empty() ? kNmGold : (sel ? kNmWhite : kNmGreen), 0, lw - 44.0f);
            } else {
                std::string sub = !m.story_tag.empty() ? m.story_tag : native::universe_stipulation_label(m.match_type, m.stipulation);
                if (!m.title_id.empty()) sub += "  *  " + native::universe_title_display_name(m.title_id);
                if (!m.promo_kind.empty()) sub += "  [3D SCENE]";
                if (!m.runin_sid.empty()) sub += "  [RIVAL WATCHING]";
                c.nm_text(sub, kSafeX + 22.0f, ry + 29.0f, 15.0f,
                          !m.title_id.empty() ? kNmGold : (!m.story_tag.empty() ? kNmCyan : (sel ? kNmWhite : kNmSilver)), 0, lw - 44.0f);
            }
        }

        // WM2000-style selectable "End Show / Next Event" row once the player's match is complete!
        if (show_end_row) {
            const int end_idx = static_cast<int>(ms.size());
            const bool sel = (h.match_cursor == end_idx);
            const float ry = content_top + 46.0f + float(end_idx) * row_h;
            if (sel) {
                c.nm_glow_bar(kSafeX + 10.0f, ry, lw - 20.0f, row_h - 5.0f);
            } else {
                c.grad_rect(kSafeX + 10.0f, ry, lw - 20.0f, row_h - 5.0f, 0x1E5422D8u, 0x123418D8u, 0.0f);
                c.outline_rect(kSafeX + 10.0f, ry, lw - 20.0f, row_h - 5.0f, 1.5f, kNmGreen);
            }
            c.nm_text(">> END SHOW & ADVANCE TO NEXT EVENT <<", kSafeX + lw * 0.5f, ry + 6.0f, 18.0f,
                      sel ? kNmYellow : kNmGreen, 1, lw - 36.0f, true);
            c.nm_text("Your match is complete - press A to wrap up tonight's show",
                      kSafeX + lw * 0.5f, ry + 30.0f, 14.0f, sel ? kNmWhite : kNmSilver, 1, lw - 36.0f);
        }

        // Right Panel: Authentic WM2000 VS Match Card with Real 96x96 N64 Portraits & ROM Belt!
        const float rx = kSafeX + lw + 14.0f, rw = kSafeR - rx;
        c.nm_panel(rx, content_top, rw, content_h, true);
        c.fill_rect(rx + 2.0f, content_top + 2.0f, rw - 4.0f, 38.0f, kNmHeaderBlue);
        c.nm_text("MATCH CARD", rx + 16.0f, content_top + 9.0f, 21.0f, kNmYellow, 0, 0.0f, true);
        c.nm_text(u.current_card.is_ppv ? "PAY-PER-VIEW" : "TV BROADCAST", rx + rw - 16.0f, content_top + 12.0f, 16.0f, kNmCyan, 2);

        const bool on_end_row = (show_end_row && h.match_cursor == static_cast<int>(ms.size()));
        const bool valid_match = (!on_end_row && !ms.empty() && h.match_cursor >= 0 && h.match_cursor < static_cast<int>(ms.size()));
        const bool sel_completed = valid_match && ms[size_t(h.match_cursor)].completed;

        if (on_end_row) {
            const float vy = content_top + 64.0f;
            c.nm_portrait_box(u.player.sid, rx + (rw - 104.0f) * 0.5f, vy, 104.0f, true);
            c.nm_text("END TONIGHT'S SHOW", rx + rw * 0.5f, vy + 120.0f, 24.0f, kNmYellow, 1, rw - 32.0f, true);
            c.nm_text("Simulates any remaining CPU matches", rx + rw * 0.5f, vy + 156.0f, 16.0f, kNmSilver, 1, rw - 32.0f);
            c.nm_text("and advances the calendar to the next show.", rx + rw * 0.5f, vy + 180.0f, 16.0f, kNmSilver, 1, rw - 32.0f);
            c.nm_text("NEXT PPV: " + native::universe_next_ppv_name(u.week), rx + rw * 0.5f, vy + 220.0f, 18.0f, kNmGold, 1, rw - 32.0f);
        } else if (valid_match) {
            const auto& sm = ms[size_t(h.match_cursor)];
            const float vy = content_top + 48.0f;

            if (sm.match_type == "rumble" || sm.match_type == "battle_royal_8") {
                const std::string p_sid = !sm.team_a_sids.empty() ? sm.team_a_sids[0] : u.player.sid;
                c.nm_portrait_box(p_sid, rx + (rw - 96.0f) * 0.5f, vy, 96.0f, true);
                c.nm_text(format_matchup(sm), rx + rw * 0.5f, vy + 104.0f, 20.0f, kNmYellow, 1, rw - 32.0f, true);
                const std::string br_sub = (sm.match_type == "rumble")
                    ? ("WINNER HEADLINES " + sc_hub.finale_name + "!")
                    : (!sm.story_tag.empty() ? sm.story_tag : std::string("OVER-THE-TOP ELIMINATION!"));
                c.nm_text(br_sub, rx + rw * 0.5f, vy + 128.0f, 15.0f, kNmGold, 1, rw - 32.0f);
            } else {
                const std::string sid_a = !sm.team_a_sids.empty() ? sm.team_a_sids[0] : "";
                const std::string sid_b = !sm.team_b_sids.empty() ? sm.team_b_sids[0] : "";
                const float psize = 92.0f;
                const float ax = rx + 54.0f;
                const float bx = rx + rw - 54.0f - psize;

                c.nm_portrait_box(sid_a, ax, vy, psize, sm.involves_player);
                c.nm_portrait_box(sid_b, bx, vy, psize, false);
                c.nm_text("VS", rx + rw * 0.5f, vy + 26.0f, 30.0f, kNmYellow, 1, 0.0f, true);

                // Side names under portraits (compact for 3v3 / 4v4 / 5v5 / 6-Pack)
                std::string left_lbl = (sm.team_a_sids.size() >= 3u)
                    ? ("TEAM " + native::universe_wrestler_display_name(sid_a) + " (" + std::to_string(sm.team_a_sids.size()) + ")")
                    : join_side_names(sm.team_a_sids);
                std::string right_lbl;
                if (sm.team_b_sids.size() >= 3u) {
                    right_lbl = "TEAM " + native::universe_wrestler_display_name(sid_b) + " (" + std::to_string(sm.team_b_sids.size()) + ")";
                } else if ((sm.match_type == "fourway" || sm.match_type == "six_pack") && !sm.extra_sids.empty()) {
                    right_lbl = native::universe_wrestler_display_name(sid_b) + " +" + std::to_string(sm.extra_sids.size()) + " MORE";
                } else {
                    right_lbl = join_side_names(sm.team_b_sids);
                    if (sm.match_type == "triple" && !sm.extra_sids.empty()) {
                        right_lbl += " / " + join_side_names(sm.extra_sids);
                    }
                }
                c.nm_text(left_lbl, ax + psize * 0.5f, vy + psize + 8.0f, 15.0f, kNmWhite, 1, 194.0f);
                c.nm_text(right_lbl, bx + psize * 0.5f, vy + psize + 8.0f, 15.0f, kNmWhite, 1, 194.0f);
            }

            float py = vy + 136.0f;
            c.fill_rect(rx + 18.0f, py, rw - 36.0f, 2.0f, 0x58649CB0u);
            py += 8.0f;

            // Stipulation + Storyline Arc / Recruited Squad indicator
            c.nm_text(native::universe_stipulation_label(sm.match_type, sm.stipulation),
                      rx + rw * 0.5f, py, 19.0f, kNmCyan, 1, rw - 36.0f);
            py += 24.0f;

            if (!u.player.active_arc_id.empty()) {
                c.nm_text("ARC: " + u.player.active_arc_id, rx + rw * 0.5f, py, 14.0f, kNmGold, 1, rw - 36.0f);
                py += 19.0f;
            }
            if (!u.player.squad_sids.empty() && py < content_top + content_h - 190.0f) {
                std::string sq = "5v5 SQUAD (" + std::to_string(1 + u.player.squad_sids.size()) + "/5): ";
                for (size_t si = 0; si < u.player.squad_sids.size(); si++) {
                    if (si > 0) sq += ", ";
                    sq += native::universe_wrestler_display_name(u.player.squad_sids[si]);
                }
                c.nm_text(sq, rx + rw * 0.5f, py, 13.0f, kNmGreen, 1, rw - 36.0f);
                py += 18.0f;
            }

            // Official Match Result Box when completed!
            if (sm.completed) {
                c.fill_rect(rx + 18.0f, py, rw - 36.0f, 68.0f, 0x0E2414E0u);
                c.outline_rect(rx + 18.0f, py, rw - 36.0f, 68.0f, 1.5f, kNmGreen);
                c.nm_text("OFFICIAL RESULT", rx + rw * 0.5f, py + 6.0f, 14.0f, kNmCyan, 1);
                if (sm.is_draw) {
                    c.nm_text("DRAW / NO CONTEST", rx + rw * 0.5f, py + 26.0f, 19.0f, kNmYellow, 1, rw - 48.0f);
                } else {
                    c.nm_text("WINNER: " + join_side_names(sm.winner_sids), rx + rw * 0.5f, py + 25.0f, 19.0f, kNmGreen, 1, rw - 48.0f);
                    c.nm_text("via " + (sm.finish_method.empty() ? std::string("Pinfall") : sm.finish_method),
                              rx + rw * 0.5f, py + 47.0f, 15.0f, kNmSilver, 1, rw - 48.0f);
                }
                py += 76.0f;
            } else if (!sm.title_id.empty()) {
                // Championship Belt graphic if Title Match!
                c.fill_rect(rx + 28.0f, py, rw - 56.0f, 76.0f, 0x0C0A24D8u);
                c.outline_rect(rx + 28.0f, py, rw - 56.0f, 76.0f, 1.5f, kNmGold);
                c.rom_tex(rom_belt_file_id_for(u.config.scaffold_id, sm.title_id), rx + (rw - 192.0f) * 0.5f, py + 4.0f, 192.0f, 48.0f, 1.0f);
                c.nm_text(native::universe_title_display_name(sm.title_id),
                          rx + rw * 0.5f, py + 54.0f, 15.0f, kNmGold, 1, rw - 64.0f);
                py += 82.0f;
            }

            // Rivalry Heat Meter if Feud Match (and room remains above action buttons)
            if (!sm.rivalry_id.empty() && py < content_top + content_h - 156.0f) {
                for (const auto& r : u.rivalries) {
                    if (r.id == sm.rivalry_id) {
                        uint32_t scol = kNmGold;
                        const char* stg = feud_stage_label(r.intensity, scol);
                        c.nm_text("RIVALRY: " + std::to_string(r.intensity) + "% " + stg, rx + 20.0f, py, 15.0f, scol);
                        py += 20.0f;
                        c.fill_rect(rx + 20.0f, py, rw - 40.0f, 11.0f, kNmMeterBg);
                        c.fill_rect(rx + 20.0f, py, (rw - 40.0f) * (float(r.intensity) / 100.0f), 11.0f, scol);
                        c.outline_rect(rx + 20.0f, py, rw - 40.0f, 11.0f, 1.0f, 0x6E78B8B0u);
                        break;
                    }
                }
            }
        }

        // Action Buttons pinned cleanly to bottom of Match Card
        if (on_end_row) {
            const float by1 = content_top + content_h - 54.0f;
            c.nm_glow_bar(rx + 18.0f, by1, rw - 36.0f, 40.0f);
            c.nm_badge("A", rx + 30.0f, by1 + 8.0f, 26.0f, 24.0f, kBadgeA);
            c.nm_text("End Show & Next Event", rx + rw * 0.5f + 12.0f, by1 + 8.0f, 20.0f, kNmYellow, 1, 0.0f, true);
        } else if (!sel_completed && valid_match) {
            const auto& sm_btn = ms[size_t(h.match_cursor)];
            const bool has_3d = sm_btn.involves_player && !sm_btn.promo_kind.empty();
            const float by1 = content_top + content_h - 118.0f;
            c.nm_glow_bar(rx + 18.0f, by1, rw - 36.0f, 34.0f);
            c.nm_badge("A", rx + 28.0f, by1 + 5.0f, 26.0f, 24.0f, kBadgeA);
            c.nm_text(has_3d ? "Play 3D Cutscene & Match" : "Play Selected Match",
                      rx + rw * 0.5f + 14.0f, by1 + 6.0f, 19.0f, kNmYellow, 1, 0.0f, true);

            const float by2 = by1 + 40.0f;
            c.fill_rect(rx + 18.0f, by2, rw - 36.0f, 32.0f, kNmRowOdd);
            c.outline_rect(rx + 18.0f, by2, rw - 36.0f, 32.0f, 1.5f, kNmGold);
            c.nm_badge("C-U", rx + 26.0f, by2 + 4.0f, 38.0f, 24.0f, kBadgeC, 0x101018FFu);
            c.nm_text("Sim Selected Match", rx + rw * 0.5f + 18.0f, by2 + 6.0f, 18.0f, kNmGold, 1);

            const float by3 = by2 + 38.0f;
            c.fill_rect(rx + 18.0f, by3, rw - 36.0f, 32.0f, kNmRowEven);
            c.outline_rect(rx + 18.0f, by3, rw - 36.0f, 32.0f, 1.5f, 0x6E78B8B0u);
            c.nm_badge("Z", rx + 28.0f, by3 + 4.0f, 26.0f, 24.0f, kBadgeZ);
            c.nm_text("End Show & Next Event", rx + rw * 0.5f + 14.0f, by3 + 6.0f, 18.0f, kNmWhite, 1);
        } else {
            const float by2 = content_top + content_h - 52.0f;
            c.fill_rect(rx + 18.0f, by2, rw - 36.0f, 38.0f, kNmRowOdd);
            c.outline_rect(rx + 18.0f, by2, rw - 36.0f, 38.0f, 1.5f, kNmGreen);
            c.nm_badge("Z", rx + 28.0f, by2 + 7.0f, 26.0f, 24.0f, kBadgeZ);
            c.nm_text("End Show & Next Event", rx + rw * 0.5f + 14.0f, by2 + 8.0f, 19.0f, kNmGreen, 1);
        }
    }
    // ==================== TAB 2: SCHEDULE (SCAFFOLD-DRIVEN SEASON CALENDAR) ====================
    else if (h.tab == TAB_CALENDAR) {
        const auto evs = native::universe_scaffold_events();
        std::vector<ScaffoldEventDef> ppvs;
        for (const auto& ev : evs) if (ev.is_ppv) ppvs.push_back(ev);

        const int num_ppvs = static_cast<int>(ppvs.size());
        const int cur_m = native::universe_month_index(u.week) - 1;
        const float gap = 8.0f;
        const int cols = (num_ppvs <= 6) ? std::max(1, std::min(3, num_ppvs)) : 4;
        const int rows = std::max(1, (num_ppvs + cols - 1) / cols);
        const float grid_avail_h = 412.0f;
        const float cell_w = (kSafeW - float(cols - 1) * gap) / float(cols);
        const float cell_h = (rows <= 2) ? ((grid_avail_h - float(rows - 1) * gap) / float(rows)) : 132.0f;
        for (int m = 0; m < num_ppvs; m++) {
            const auto& pev = ppvs[size_t(m)];
            const int col = m % cols;
            const int row = m / cols;
            const float x = kSafeX + float(col) * (cell_w + gap);
            const float y = content_top + float(row) * (cell_h + gap);
            const bool is_cur = (m == cur_m);
            const bool is_past = (m < cur_m);
            const bool is_big = pev.is_big4;
            const auto oit = u.config.event_arenas.find(pev.id);
            const std::string aspec = (oit != u.config.event_arenas.end() && !oit->second.empty()) ? oit->second : pev.default_arena_spec;

            c.nm_panel(x, y, cell_w, cell_h, is_cur);
            c.fill_rect(x + 2.0f, y + 2.0f, cell_w - 4.0f, 28.0f,
                        is_cur ? kNmHeaderRed : (is_big ? kNmHeaderGold : kNmHeaderBlue));
            c.nm_text(native::universe_month_name(pev.ppv_week), x + 10.0f, y + 6.0f, 17.0f, is_cur ? kNmYellow : kNmWhite);
            c.nm_text(is_cur ? ("WK " + std::to_string(native::universe_week_in_month(u.week)) + "/4") : (is_past ? "DONE" : ("PPV " + std::to_string(m + 1))),
                      x + cell_w - 10.0f, y + 6.0f, 16.0f, is_cur ? kNmGreen : (is_past ? kNmGreen : kNmSilver), 2);

            c.nm_text(pev.name, x + 10.0f, y + 40.0f, (rows <= 2) ? 22.0f : 19.0f,
                      is_cur ? kNmYellow : (is_big ? kNmGold : kNmWhite), 0, cell_w - 20.0f, is_big);
            c.nm_text(pev.tagline, x + 10.0f, y + ((rows <= 2) ? 78.0f : 68.0f), (rows <= 2) ? 16.0f : 14.0f, kNmSilver, 0, cell_w - 20.0f);
            c.nm_text(native::universe_arena_display_name(aspec), x + 10.0f, y + ((rows <= 2) ? 114.0f : 96.0f), (rows <= 2) ? 15.0f : 13.0f,
                      (oit != u.config.event_arenas.end()) ? kNmGold : kNmMuted, 0, cell_w - 20.0f);
        }

        // Bottom Tentpole Winners / Live 8-Man Bracket Panel
        const float sy = content_top + float(rows) * (cell_h + gap) + 4.0f;
        const float sh = 648.0f - sy;
        c.nm_panel(kSafeX, sy, kSafeW, sh, false);
        if (u.kotr.active && u.kotr.qf_sids.size() >= 8u && u.player.kotr_winner_sid.empty()) {
            c.nm_text("LIVE " + sc_hub.bracket_name + " 8-MAN BRACKET", kSafeX + 16.0f, sy + 8.0f, 17.0f, kNmGold);
            for (int q = 0; q < 4; q++) {
                const float qx = kSafeX + 16.0f + float(q) * 256.0f;
                const std::string a = native::universe_wrestler_display_name(u.kotr.qf_sids[size_t(q * 2)]);
                const std::string b = native::universe_wrestler_display_name(u.kotr.qf_sids[size_t(q * 2 + 1)]);
                c.nm_text("QF" + std::to_string(q + 1) + ": " + a + " vs " + b, qx, sy + 32.0f, 14.0f, kNmWhite, 0, 246.0f);
                if (q < static_cast<int>(u.kotr.sf_sids.size()) && !u.kotr.sf_sids[size_t(q)].empty()) {
                    c.nm_text("WIN: " + native::universe_wrestler_display_name(u.kotr.sf_sids[size_t(q)]), qx, sy + 52.0f, 14.0f, kNmGreen, 0, 246.0f);
                }
            }
        } else {
            if (!u.player.kotr_winner_sid.empty()) {
                c.nm_portrait_box(u.player.kotr_winner_sid, kSafeX + 14.0f, sy + 12.0f, 52.0f, true);
            }
            const float kx = kSafeX + (u.player.kotr_winner_sid.empty() ? 18.0f : 78.0f);
            c.nm_text("YEAR " + std::to_string(u.year) + " " + sc_hub.bracket_name, kx, sy + 12.0f, 16.0f, kNmCyan, 0, 440.0f);
            c.nm_text(u.player.kotr_winner_sid.empty()
                          ? (std::string("DECIDED IN ") + native::universe_month_name(sc_hub.bracket_week))
                          : native::universe_wrestler_display_name(u.player.kotr_winner_sid),
                      kx, sy + 38.0f, 20.0f, kNmGold, 0, 420.0f);

            const float rrx = kSafeX + 540.0f;
            if (!u.player.rumble_winner_sid.empty()) {
                c.nm_portrait_box(u.player.rumble_winner_sid, rrx, sy + 12.0f, 52.0f, true);
            }
            const float rtx = rrx + (u.player.rumble_winner_sid.empty() ? 0.0f : 64.0f);
            c.nm_text("YEAR " + std::to_string(u.year) + " " + sc_hub.rumble_name, rtx, sy + 12.0f, 16.0f, kNmCyan, 0, 440.0f);
            c.nm_text(u.player.rumble_winner_sid.empty()
                          ? (std::string("DECIDED IN ") + native::universe_month_name(sc_hub.rumble_week))
                          : native::universe_wrestler_display_name(u.player.rumble_winner_sid),
                      rtx, sy + 38.0f, 20.0f, kNmGold, 0, 440.0f);
        }
    }
    // ==================== TAB 3: FEUDS & TAG PARTNER ====================
    else if (h.tab == TAB_FEUDS) {
        const float lw = 588.0f;
        c.nm_panel(kSafeX, content_top, lw, content_h, false);
        c.fill_rect(kSafeX + 2.0f, content_top + 2.0f, lw - 4.0f, 38.0f, kNmHeaderRed);
        c.nm_text("ACTIVE FEUDS & RIVALRIES", kSafeX + 16.0f, content_top + 9.0f, 21.0f, kNmYellow, 0, 0.0f, true);

        float fy = content_top + 48.0f;
        int drawn = 0;
        for (const auto& r : u.rivalries) {
            if (!r.active || drawn >= 5) continue;
            uint32_t scol = kNmGold;
            const char* stg = feud_stage_label(r.intensity, scol);
            const std::string sid_a = !r.side_a_sids.empty() ? r.side_a_sids[0] : "";
            const std::string sid_b = !r.side_b_sids.empty() ? r.side_b_sids[0] : "";
            const std::string sa = !sid_a.empty() ? native::universe_wrestler_display_name(sid_a) : "TBD";
            const std::string sb = !sid_b.empty() ? native::universe_wrestler_display_name(sid_b) : "TBD";

            c.fill_rect(kSafeX + 10.0f, fy, lw - 20.0f, 82.0f, (drawn & 1) ? kNmRowOdd : kNmRowEven);
            c.fill_rect(kSafeX + 10.0f, fy, 5.0f, 82.0f, scol);
            c.nm_portrait_box(sid_a, kSafeX + 20.0f, fy + 13.0f, 54.0f, false);
            c.nm_portrait_box(sid_b, kSafeX + lw - 74.0f, fy + 13.0f, 54.0f, false);

            c.nm_text(sa + " vs " + sb, kSafeX + 84.0f, fy + 8.0f, 17.0f, kNmWhite, 0, 290.0f);
            c.nm_text(stg, kSafeX + lw - 82.0f, fy + 9.0f, 14.0f, scol, 2, 145.0f);
            c.nm_text(r.reason + "  (" + std::to_string(r.weeks_remaining) + " wks)",
                      kSafeX + 84.0f, fy + 33.0f, 15.0f, kNmSilver, 0, 412.0f);
            c.fill_rect(kSafeX + 84.0f, fy + 58.0f, 354.0f, 12.0f, kNmMeterBg);
            c.fill_rect(kSafeX + 84.0f, fy + 58.0f, 354.0f * (float(r.intensity) / 100.0f), 12.0f, scol);
            c.nm_text(std::to_string(r.intensity) + "%", kSafeX + lw - 84.0f, fy + 55.0f, 15.0f, scol, 2);

            fy += 90.0f;
            drawn++;
        }
        if (drawn == 0) {
            c.nm_text("No active rivalries yet.", kSafeX + 24.0f, fy + 20.0f, 20.0f, kNmSilver);
            c.nm_text("Use Call Out Rival on the right to start a feud!", kSafeX + 24.0f, fy + 50.0f, 17.0f, kNmCyan);
        }

        // Right Top: Tag Partner with 68x68 N64 Portrait
        const float rx = kSafeX + lw + 14.0f, rw = kSafeR - rx;
        c.nm_panel(rx, content_top, rw, 156.0f, false);
        c.fill_rect(rx + 2.0f, content_top + 2.0f, rw - 4.0f, 34.0f, kNmHeaderBlue);
        c.nm_text("TAG TEAM PARTNER", rx + 14.0f, content_top + 7.0f, 19.0f, kNmYellow, 0, 0.0f, true);
        if (!u.player.partner_sid.empty()) {
            c.nm_portrait_box(u.player.partner_sid, rx + 16.0f, content_top + 48.0f, 72.0f, true);
            c.nm_text(native::universe_wrestler_display_name(u.player.partner_sid), rx + 102.0f, content_top + 48.0f, 22.0f, kNmWhite, 0, rw - 116.0f);
            const uint32_t ccol = (u.player.partner_chemistry <= 25) ? kNmRedAlert : kNmGreen;
            c.nm_text("CHEMISTRY: " + std::to_string(u.player.partner_chemistry) + "%", rx + 102.0f, content_top + 78.0f, 17.0f, ccol);
            c.fill_rect(rx + 102.0f, content_top + 104.0f, rw - 120.0f, 12.0f, kNmMeterBg);
            c.fill_rect(rx + 102.0f, content_top + 104.0f, (rw - 120.0f) * (float(u.player.partner_chemistry) / 100.0f), 12.0f, ccol);
            c.nm_text(u.player.partner_chemistry <= 25 ? "High betrayal risk!" : "Win tag matches for a Title Shot!",
                      rx + 16.0f, content_top + 128.0f, 15.0f, ccol, 0, rw - 32.0f);
        } else {
            c.nm_text("NO ACTIVE TAG PARTNER", rx + 18.0f, content_top + 56.0f, 19.0f, kNmSilver);
            c.nm_text("Form a Tag Team below to recruit an ally!", rx + 18.0f, content_top + 90.0f, 15.0f, kNmCyan, 0, rw - 36.0f);
        }

        // Right Bottom: Weekly Backstage Actions with Green Glow Selection
        const float ay = content_top + 168.0f;
        const float ah = content_h - 168.0f;
        c.nm_panel(rx, ay, rw, ah, true);
        c.fill_rect(rx + 2.0f, ay + 2.0f, rw - 4.0f, 34.0f, kNmHeaderBlue);
        const bool avail = native::universe_can_use_weekly_action();
        c.nm_text("BACKSTAGE ACTIONS", rx + 14.0f, ay + 7.0f, 19.0f, kNmYellow, 0, 0.0f, true);
        c.nm_text(avail ? "1 READY" : "USED", rx + rw - 14.0f, ay + 9.0f, 16.0f, avail ? kNmGreen : kNmMuted, 2);

        const std::string act_labels[4] = {
            "CALL OUT RIVAL  (+Heat / Promo)",
            "CHALLENGE CHAMPION  (Title Shot)",
            u.player.partner_sid.empty() ? "FORM TAG TEAM  (Recruit Ally)" : "SPLIT TAG TEAM  (Go Solo)",
            u.player.alignment == "face" ? "TURN HEEL  (Shock the Crowd)" : "TURN FACE  (Win Over Fans)"
        };
        const float act_step = std::min(62.0f, (ah - 50.0f) / 4.0f);
        for (int a = 0; a < 4; a++) {
            const bool sel = (a == h.action_cursor);
            const float by = ay + 46.0f + float(a) * act_step;
            if (sel) c.nm_glow_bar(rx + 12.0f, by, rw - 24.0f, act_step - 8.0f);
            else c.fill_rect(rx + 12.0f, by, rw - 24.0f, act_step - 8.0f, (a & 1) ? kNmRowOdd : kNmRowEven);
            c.nm_text(act_labels[a], rx + 22.0f, by + (act_step - 28.0f) * 0.5f, 18.0f, sel ? kNmYellow : kNmWhite, 0, rw - 44.0f);
        }
    }
    // ==================== TAB 4: BELTS & CONTENDER RANKINGS ====================
    else if (h.tab == TAB_TITLES) {
        const float lw = 602.0f;
        c.nm_panel(kSafeX, content_top, lw, content_h, false);
        c.fill_rect(kSafeX + 2.0f, content_top + 2.0f, lw - 4.0f, 38.0f, kNmHeaderGold);
        c.nm_text(sc_hub.titles_header, kSafeX + 16.0f, content_top + 9.0f, 21.0f, kNmYellow, 0, 0.0f, true);
        c.nm_text("A: TARGET   Z: CHALLENGE", kSafeX + lw - 14.0f, content_top + 12.0f, 15.0f, kNmGold, 2);

        const float row_h = (content_h - 48.0f) / 7.0f;
        for (int b = 0; b < 7; b++) {
            const std::string bid = kBeltIds[b];
            const bool sel = (b == h.title_cursor);
            const bool is_tgt = (u.player.active && u.player.target_title == bid);
            const float ry = content_top + 44.0f + float(b) * row_h;

            if (sel) c.nm_glow_bar(kSafeX + 10.0f, ry, lw - 20.0f, row_h - 5.0f);
            else c.fill_rect(kSafeX + 10.0f, ry, lw - 20.0f, row_h - 5.0f, (b & 1) ? kNmRowOdd : kNmRowEven);

            c.rom_tex(rom_belt_file_id_for(u.config.scaffold_id, bid), kSafeX + 16.0f, ry + (row_h - 33.0f) * 0.5f, 112.0f, 28.0f, 1.0f);

            std::string holder_sid, partner_sid;
            int days = 0, defs = 0;
            std::string champ = "VACANT";
            if (native::universe_get_title_holder(bid, holder_sid, partner_sid, days, defs)) {
                champ = native::universe_wrestler_display_name(holder_sid);
                if (!partner_sid.empty()) champ += " & " + native::universe_wrestler_display_name(partner_sid);
            }
            if (!holder_sid.empty()) {
                c.nm_portrait_box(holder_sid, kSafeX + 136.0f, ry + (row_h - 49.0f) * 0.5f, 44.0f, sel);
            }

            c.nm_text(native::universe_title_display_name(bid), kSafeX + 190.0f, ry + 6.0f, 16.0f, sel ? kNmYellow : kNmGold, 0, is_tgt ? 320.0f : 395.0f);
            if (is_tgt) c.nm_text("TARGET", kSafeX + lw - 18.0f, ry + 6.0f, 15.0f, kNmGreen, 2);
            c.nm_text(champ, kSafeX + 190.0f, ry + 29.0f, 16.0f, kNmWhite, 0, 310.0f);
            c.nm_text(std::to_string(days) + "d / " + std::to_string(defs) + " def", kSafeX + lw - 18.0f, ry + 30.0f, 14.0f, sel ? kNmWhite : kNmSilver, 2);
        }

        // Right: Top 10 Contenders
        const std::string sel_bid = kBeltIds[std::clamp(h.title_cursor, 0, 6)];
        const float rx = kSafeX + lw + 14.0f, rw = kSafeR - rx;
        c.nm_panel(rx, content_top, rw, content_h, true);
        c.fill_rect(rx + 2.0f, content_top + 2.0f, rw - 4.0f, 38.0f, kNmHeaderRed);
        c.nm_text("TOP 10 CONTENDERS", rx + 14.0f, content_top + 9.0f, 20.0f, kNmYellow, 0, 0.0f, true);

        const auto cont = native::universe_title_contenders(sel_bid, 10u);
        const float crh = (content_h - 48.0f) / 10.0f;
        for (int i = 0; i < static_cast<int>(cont.size()); i++) {
            const auto& e = cont[size_t(i)];
            const bool is_p = (u.player.active && e.wrestler_sid == u.player.sid);
            const float cy = content_top + 44.0f + float(i) * crh;
            if (is_p) c.nm_glow_bar(rx + 10.0f, cy, rw - 20.0f, crh - 4.0f);
            else c.fill_rect(rx + 10.0f, cy, rw - 20.0f, crh - 4.0f, (i & 1) ? kNmRowOdd : kNmRowEven);

            c.nm_text("#" + std::to_string(i + 1), rx + 20.0f, cy + (crh - 22.0f) * 0.5f, 18.0f,
                      i == 0 ? kNmGold : (is_p ? kNmYellow : kNmCyan));
            c.nm_text(native::universe_wrestler_display_name(e.wrestler_sid),
                      rx + 64.0f, cy + (crh - 22.0f) * 0.5f, 18.0f, is_p ? kNmYellow : kNmWhite, 0, 210.0f);
            c.nm_text(std::to_string(e.wins) + "-" + std::to_string(e.losses),
                      rx + rw - 88.0f, cy + (crh - 20.0f) * 0.5f, 16.0f, kNmSilver, 2);
            c.nm_text("M" + std::to_string(e.momentum),
                      rx + rw - 18.0f, cy + (crh - 20.0f) * 0.5f, 16.0f, kNmGreen, 2);
        }
    }
    // ==================== TAB 5: NEWS (WWF DIRT SHEET) ====================
    else if (h.tab == TAB_DIRTSHEET) {
        c.nm_panel(kSafeX, content_top, kSafeW, content_h, false);
        c.fill_rect(kSafeX + 2.0f, content_top + 2.0f, kSafeW - 4.0f, 38.0f, kNmHeaderRed);
        c.nm_text(sc_hub.news_header, kSafeX + 16.0f, content_top + 9.0f, 21.0f, kNmYellow, 0, 0.0f, true);

        constexpr int kVisNews = 8;
        const float nrh = (content_h - 48.0f) / float(kVisNews);
        for (int i = 0; i < kVisNews; i++) {
            const int idx = h.news_scroll + i;
            if (idx >= static_cast<int>(u.news.size())) break;
            const auto& ni = u.news[size_t(idx)];
            const float ny = content_top + 44.0f + float(i) * nrh;
            c.fill_rect(kSafeX + 12.0f, ny, kSafeW - 24.0f, nrh - 5.0f, (i & 1) ? kNmRowOdd : kNmRowEven);

            uint32_t bcol = kNmCyan;
            if (ni.category == "TITLE")      bcol = kNmGold;
            else if (ni.category == "FEUD")  bcol = kNmRedAlert;
            else if (ni.category == "TAG")   bcol = kNmGreen;
            else if (ni.category == "KOTR" || ni.category == "RUMBLE" || ni.category == "PPV") bcol = kNmOrange;

            c.fill_rect(kSafeX + 20.0f, ny + 8.0f, 76.0f, 24.0f, bcol);
            c.nm_text(ni.category, kSafeX + 58.0f, ny + 11.0f, 15.0f, kNmWhite, 1, 70.0f);
            c.nm_text("Y" + std::to_string(ni.year) + " W" + std::to_string(ni.week), kSafeX + 106.0f, ny + 12.0f, 15.0f, kNmCyan);
            c.nm_text(ni.headline, kSafeX + 178.0f, ny + 6.0f, 19.0f, kNmWhite, 0, kSafeW - 204.0f);
            if (!ni.detail.empty()) {
                c.nm_text(ni.detail, kSafeX + 178.0f, ny + 30.0f, 15.0f, kNmSilver, 0, kSafeW - 204.0f);
            }
        }
    }
    // ==================== TAB 6: RECORD (CAREER STATS & OPTIONS) ====================
    else if (h.tab == TAB_STATS) {
        const float lw = 626.0f;
        c.nm_panel(kSafeX, content_top, lw, content_h, false);
        c.fill_rect(kSafeX + 2.0f, content_top + 2.0f, lw - 4.0f, 38.0f, kNmHeaderBlue);
        c.nm_text("CAREER RECORD & MILESTONES", kSafeX + 16.0f, content_top + 9.0f, 21.0f, kNmYellow, 0, 0.0f, true);

        const auto it = st.wrestler_stats.find(u.player.sid);
        const int wins = it != st.wrestler_stats.end() ? it->second.wins : 0;
        const int losses = it != st.wrestler_stats.end() ? it->second.losses : 0;
        const int draws = it != st.wrestler_stats.end() ? it->second.draws : 0;
        const int reigns = it != st.wrestler_stats.end() ? it->second.title_reigns : 0;
        const int defs = it != st.wrestler_stats.end() ? it->second.title_defenses : 0;
        const int streak = it != st.wrestler_stats.end() ? it->second.win_streak : 0;
        const int mom = it != st.wrestler_stats.end() ? it->second.momentum : 55;

        // Player 96x96 N64 Portrait + Name + Target Belt
        c.nm_portrait_box(u.player.sid, kSafeX + 18.0f, content_top + 52.0f, 96.0f, true);
        c.nm_text(native::universe_wrestler_display_name(u.player.sid), kSafeX + 130.0f, content_top + 54.0f, 28.0f, kNmYellow, 0, 470.0f, true);
        c.nm_text("TARGET: " + native::universe_title_display_name(u.player.target_title),
                  kSafeX + 130.0f, content_top + 90.0f, 18.0f, kNmGold, 0, 470.0f);
        c.nm_text("CONTENDER RANK: #" + std::to_string(native::universe_player_rank_for_title(u.player.target_title)),
                  kSafeX + 130.0f, content_top + 116.0f, 17.0f, kNmCyan);

        struct StatBox { std::string k; std::string v; uint32_t col; };
        const StatBox boxes[8] = {
            { "CAREER RECORD",            std::to_string(wins) + "W - " + std::to_string(losses) + "L - " + std::to_string(draws) + "D", kNmWhite },
            { "WIN STREAK",               std::to_string(streak) + " IN A ROW", kNmGreen },
            { "MOMENTUM / COND",          std::to_string(mom) + "% / " + std::to_string(u.player.condition) + "%", kNmCyan },
            { "TITLE REIGNS",             std::to_string(reigns) + " (" + std::to_string(defs) + " DEF)", kNmGold },
            { sc_hub.bracket_name,        std::to_string(u.player.kotr_wins) + " CROWNS", kNmGold },
            { sc_hub.rumble_name,         std::to_string(u.player.rumble_wins) + " WINS", kNmOrange },
            { sc_hub.finale_name + " ME", std::to_string(u.player.wm_main_events) + " MAIN EVENTS", kNmRedAlert },
            { "PPV VICTORIES",            std::to_string(u.player.ppv_wins) + " WINS", kNmGreen },
        };
        const float bw = 288.0f, bh = 74.0f;
        for (int i = 0; i < 8; i++) {
            const float bx = kSafeX + 18.0f + float(i % 2) * (bw + 14.0f);
            const float by = content_top + 162.0f + float(i / 2) * (bh + 8.0f);
            c.fill_rect(bx, by, bw, bh, (i & 1) ? kNmRowOdd : kNmRowEven);
            c.outline_rect(bx, by, bw, bh, 1.5f, 0x58649CA0u);
            c.nm_text(boxes[i].k, bx + 12.0f, by + 8.0f, 15.0f, kNmCyan);
            c.nm_text(boxes[i].v, bx + 12.0f, by + 34.0f, 22.0f, boxes[i].col, 0, bw - 24.0f);
        }

        // Right: Career Save & Native Menu Options
        const float rx = kSafeX + lw + 16.0f, rw = kSafeR - rx;
        c.nm_panel(rx, content_top, rw, content_h, true);
        c.fill_rect(rx + 2.0f, content_top + 2.0f, rw - 4.0f, 38.0f, kNmHeaderBlue);
        c.nm_text("CAREER OPTIONS", rx + 16.0f, content_top + 9.0f, 21.0f, kNmYellow, 0, 0.0f, true);

        c.nm_text("SCHEDULE: " + sc_hub.name, rx + 18.0f, content_top + 52.0f, 18.0f, kNmGold, 0, rw - 36.0f);
        const size_t rsz = !u.shows.empty() ? u.shows[0].roster_sids.size() : 0u;
        c.nm_text("ROSTER: " + std::to_string(rsz) + " WRESTLERS  |  " +
                  std::to_string(u.config.event_arenas.size()) + " CUSTOM ARENAS",
                  rx + 18.0f, content_top + 80.0f, 14.0f, kNmCyan, 0, rw - 36.0f);
        c.nm_text("AUTO-SAVE ACTIVE (after every match & week)", rx + 18.0f, content_top + 104.0f, 14.0f, kNmGreen, 0, rw - 36.0f);
        c.fill_rect(rx + 18.0f, content_top + 132.0f, rw - 36.0f, 2.0f, 0x58649CB0u);

        static constexpr const char* kStatBtns[4] = {
            "Return to Tonight's Show",
            "Career Settings (Advanced)",
            "Delete Career Mode",
            "Exit to Single Play"
        };
        for (int b = 0; b < 4; b++) {
            const bool sel = (b == h.stats_cursor);
            const float by = content_top + 150.0f + float(b) * 58.0f;
            if (sel) c.nm_glow_bar(rx + 16.0f, by, rw - 32.0f, 46.0f);
            else c.fill_rect(rx + 16.0f, by, rw - 32.0f, 46.0f, (b & 1) ? kNmRowOdd : kNmRowEven);
            const uint32_t col = sel ? kNmYellow : (b == 2 ? kNmRedAlert : kNmWhite);
            c.nm_text(kStatBtns[b], rx + rw * 0.5f, by + 11.0f, 19.0f, col, 1, rw - 44.0f, sel);
        }
    }

    // ==================== BOTTOM N64 PROMPT STRIP ====================
    c.nm_panel(kSafeX, 654.0f, kSafeW, 40.0f, false);
    draw_footer_lr_prompt(c, kSafeX + 14.0f,  662.0f, "Tabs");
    draw_footer_prompt(c, kSafeX + 168.0f, 662.0f, "A",   26.0f, kBadgeA,  "Select", kNmYellow);
    if (h.tab == TAB_SHOW) {
        draw_footer_prompt(c, kSafeX + 308.0f, 662.0f, "C-U", 38.0f, kBadgeC,  "Sim Match", kNmGold);
        draw_footer_prompt(c, kSafeX + 498.0f, 662.0f, "Z",   26.0f, kBadgeZ,  "End Show", kNmGreen);
        draw_footer_prompt(c, kSafeX + 688.0f, 662.0f, "B",   26.0f, kBadgeB,  "Career Select");
    } else {
        const char* z_hint = (h.tab == TAB_CALENDAR) ? "Sim to Next PPV"
                           : (h.tab == TAB_TITLES)   ? "Challenge Belt"
                                                     : "End Show";
        draw_footer_prompt(c, kSafeX + 356.0f, 662.0f, "Z",   26.0f, kBadgeZ,  z_hint, kNmGold);
        draw_footer_prompt(c, kSafeX + 640.0f, 662.0f, "B",   26.0f, kBadgeB,  "Career Select");
    }

    // ==================== DELETE CAREER CONFIRMATION MODAL ====================
    if (h.confirm_delete_open) {
        c.fill_rect(0.0f, 0.0f, career_ui::kCanvasW, career_ui::kCanvasH, 0x04040EC0u);
        const float mw = 600.0f, mh = 210.0f;
        const float mx = (career_ui::kCanvasW - mw) * 0.5f;
        const float my = (career_ui::kCanvasH - mh) * 0.5f;
        c.nm_panel(mx, my, mw, mh, true);
        c.fill_rect(mx + 2.0f, my + 2.0f, mw - 4.0f, 38.0f, kNmHeaderRed);
        c.nm_text("DELETE CAREER MODE?", mx + mw * 0.5f, my + 10.0f, 21.0f, kNmYellow, 1, mw - 24.0f, true);
        const std::string cname = to_upper(native::universe_wrestler_display_name(u.player.sid));
        c.nm_text("DELETE \"" + cname + "\" (" + sc_hub.name + " - YR " +
                  std::to_string(u.year) + " WK " + std::to_string(u.week) + ")?",
                  mx + mw * 0.5f, my + 68.0f, 18.0f, kNmWhite, 1, mw - 36.0f);
        c.nm_text("OTHER SAVED CAREERS WILL NOT BE AFFECTED.",
                  mx + mw * 0.5f, my + 106.0f, 15.0f, kNmSilver, 1, mw - 36.0f);
        draw_footer_prompt(c, mx + 72.0f,      my + 154.0f, "A", 28.0f, kBadgeA, "Confirm Delete", kNmRedAlert);
        draw_footer_prompt(c, mx + mw - 196.0f, my + 154.0f, "B", 28.0f, kBadgeB, "Cancel", kNmWhite);
    }
}

} // namespace career_ui
