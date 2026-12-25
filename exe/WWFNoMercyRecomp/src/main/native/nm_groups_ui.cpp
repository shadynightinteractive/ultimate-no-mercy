// nm_groups_ui.cpp -- Authentic WWF No Mercy native "Roster Groups" organizer UI.
// Opened from Commissioner -> Roster Groups (Screen 4). Lets players create, rename, delete,
// and populate non-destructive Custom Roster Groups stored in content/custom_groups.json.
#include "nm_groups_ui.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "../career_ui_canvas.h"
#include "nm_custom_groups.h"
#include "nm_globals.h"
#include "native_roster.h"

int arcade_key_down_native(int scancode);

namespace native {
bool logic_menu_is_open();
std::string universe_wrestler_display_name(const std::string& sid);
}  // namespace native

namespace {

// N64 button masks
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

// SDL scancodes for keyboard convenience inside the open UI
constexpr int kScA         = 4;   // A..Z = 4..29
constexpr int kSc1         = 30;  // 1..9 = 30..38, 0 = 39
constexpr int kSc0         = 39;
constexpr int kScReturn    = 40;
constexpr int kScEscape    = 41;
constexpr int kScBackspace = 42;
constexpr int kScTab       = 43;
constexpr int kScSpace     = 44;
constexpr int kScMinus     = 45;
constexpr int kScDelete    = 76;
constexpr int kScRight     = 79;
constexpr int kScLeft      = 80;
constexpr int kScDown      = 81;
constexpr int kScUp        = 82;

// Authentic WWF No Mercy Menu SFX
constexpr int32_t kSfxCursor  = 0x401;
constexpr int32_t kSfxConfirm = 0x402;
constexpr int32_t kSfxCancel  = 0x403;
constexpr int32_t kSfxTab     = 0x404;

// Authentic 4:3 Safe Frame on 1280x720 canvas
constexpr float kSafeX = 112.0f;
constexpr float kSafeW = 1056.0f;
constexpr float kSafeR = kSafeX + kSafeW;

// Authentic WWF No Mercy N64 Palette (0xRRGGBBAA)
constexpr uint32_t kNmRedTitle   = 0xE83828FFu;
constexpr uint32_t kNmCyan       = 0x58D4F8FFu;
constexpr uint32_t kNmYellow     = 0xFFF438FFu;
constexpr uint32_t kNmGold       = 0xFFD43BFFu;
constexpr uint32_t kNmWhite      = 0xF4F6FAFFu;
constexpr uint32_t kNmSilver     = 0xC4CCE0FFu;
constexpr uint32_t kNmMuted      = 0x8E98B8FFu;
constexpr uint32_t kNmGreen      = 0x52F452FFu;
constexpr uint32_t kNmRedAlert   = 0xFF4238FFu;

constexpr uint32_t kNmRowEven    = 0x16123CC0u;
constexpr uint32_t kNmRowOdd     = 0x1C174AC0u;
constexpr uint32_t kNmHeaderBlue = 0x28266CE0u;
constexpr uint32_t kNmHeaderRed  = 0x7A161CE0u;

constexpr uint32_t kBadgeLR      = 0x6E7AA0FFu;
constexpr uint32_t kBadgeZ       = 0x4C5E8EFFu;
constexpr uint32_t kBadgeA       = 0x1E64E0FFu;
constexpr uint32_t kBadgeB       = 0x22A43AFFu;
constexpr uint32_t kBadgeStart   = 0xD42626FFu;
constexpr uint32_t kBadgeC       = 0xE6B824FFu;

constexpr int kKbCols = 10;
constexpr int kKbRows = 4;
static constexpr const char* kKbGrid[kKbRows][kKbCols] = {
    { "A", "B", "C", "D", "E", "F", "G", "H", "I", "J" },
    { "K", "L", "M", "N", "O", "P", "Q", "R", "S", "T" },
    { "U", "V", "W", "X", "Y", "Z", "0", "1", "2", "3" },
    { "4", "5", "6", "7", "8", "9", "-", "SP", "BK", "OK" },
};

enum ViewMode {
    VIEW_LIST = 0,
    VIEW_MEMBERS = 1,
    VIEW_NAME = 2,
};

struct GroupsUiState {
    std::mutex mu;
    bool open = false;
    bool dirty = false;
    int open_debounce = 0;
    int frame_tick = 0;

    ViewMode view = VIEW_LIST;

    // View 1: Groups List (row 0 = "+ CREATE NEW GROUP", row 1 = "* FAVORITES", row 2..N+1 = custom groups)
    std::vector<nm::custom_groups::Group> groups;
    std::vector<std::string> favorites;
    int list_cursor = 0;
    int list_scroll = 0;
    bool confirm_delete = false;

    // View 2: Edit Members (-2 = Favorites, >= 0 = custom group index)
    int edit_group_idx = -1;
    std::vector<std::string> packs;                   // ["ALL", "WWF NO MERCY", ...]
    std::vector<native::RosterPickerEntry> catalog;   // all pickable wrestlers
    std::unordered_map<std::string, std::string> sid_to_name;
    std::vector<int> filtered_indices;
    int pack_filter = 0;
    int member_cursor = 0;
    int member_scroll = 0;

    // View 3: Name Entry (New or Rename)
    bool name_is_rename = false;
    int name_target_idx = -1;
    std::string name_buf;
    int kb_col = 0;
    int kb_row = 0;

    // Toast feedback
    std::string toast;
    int toast_timer = 0;

    // Input repeat & keyboard edge tracking
    uint16_t last_dir = 0;
    int repeat_ticks = 0;
    bool prev_nav_keys[9]{};
    bool prev_type_keys[40]{}; // 26 letters + 10 digits + space + minus + backspace + enter
};

GroupsUiState& ui() {
    static GroupsUiState s;
    return s;
}

void play_nm_sfx(int32_t sfx) {
    nm::menu_sound() = sfx;
}

void set_toast_locked(GroupsUiState& s, const std::string& msg) {
    s.toast = msg;
    s.toast_timer = 140;
}

std::string upper_ascii(const std::string& in) {
    std::string out;
    out.reserve(in.size());
    for (unsigned char c : in) out.push_back(static_cast<char>(std::toupper(c)));
    return out;
}

void refresh_groups_locked(GroupsUiState& s) {
    s.groups = nm::custom_groups::list();
    s.favorites = nm::custom_groups::favorite_sids();
    const int total_rows = 2 + static_cast<int>(s.groups.size());
    if (s.list_cursor >= total_rows) s.list_cursor = std::max(0, total_rows - 1);
    if (s.list_cursor < 0) s.list_cursor = 0;
}

void rebuild_filtered_locked(GroupsUiState& s) {
    s.filtered_indices.clear();
    if (s.pack_filter < 0 || s.pack_filter >= static_cast<int>(s.packs.size())) s.pack_filter = 0;
    const bool all_packs = (s.pack_filter == 0);
    const std::string want_pack = all_packs ? std::string() : s.packs[static_cast<size_t>(s.pack_filter)];
    for (int i = 0; i < static_cast<int>(s.catalog.size()); ++i) {
        if (all_packs || s.catalog[static_cast<size_t>(i)].pack_name == want_pack) {
            s.filtered_indices.push_back(i);
        }
    }
    s.member_cursor = 0;
    s.member_scroll = 0;
}

void load_catalog_locked(GroupsUiState& s) {
    std::vector<std::string> raw_packs;
    s.catalog.clear();
    native::roster_picker_catalog(raw_packs, s.catalog);
    s.packs.clear();
    s.packs.push_back("ALL PACKS");
    for (const std::string& p : raw_packs) s.packs.push_back(p);
    s.sid_to_name.clear();
    for (const auto& e : s.catalog) {
        s.sid_to_name[e.sid] = e.display_name;
    }
    s.pack_filter = 0;
    rebuild_filtered_locked(s);
}

std::string member_display_name_locked(const GroupsUiState& s, const std::string& sid) {
    auto it = s.sid_to_name.find(sid);
    if (it != s.sid_to_name.end() && !it->second.empty()) return it->second;
    return native::universe_wrestler_display_name(sid);
}

void enter_name_view_locked(GroupsUiState& s, bool is_rename, int target_idx, const std::string& initial) {
    s.view = VIEW_NAME;
    s.name_is_rename = is_rename;
    s.name_target_idx = target_idx;
    s.name_buf = upper_ascii(initial);
    if (s.name_buf.size() > 20u) s.name_buf.resize(20u);
    s.kb_col = 0;
    s.kb_row = 0;
    // Prime typing keys so nothing leaks into name entry on the opening frame
    for (int i = 0; i < 26; ++i) s.prev_type_keys[i] = (arcade_key_down_native(kScA + i) != 0);
    for (int i = 0; i < 10; ++i) s.prev_type_keys[26 + i] = (arcade_key_down_native(kSc1 + i) != 0);
    s.prev_type_keys[36] = (arcade_key_down_native(kScSpace) != 0);
    s.prev_type_keys[37] = (arcade_key_down_native(kScMinus) != 0);
    s.prev_type_keys[38] = (arcade_key_down_native(kScBackspace) != 0);
    s.prev_type_keys[39] = (arcade_key_down_native(kScReturn) != 0);
}

void enter_members_view_locked(GroupsUiState& s, int grp_idx) {
    if (grp_idx != -2 && (grp_idx < 0 || grp_idx >= static_cast<int>(s.groups.size()))) return;
    s.edit_group_idx = grp_idx;
    if (s.catalog.empty()) load_catalog_locked(s);
    else rebuild_filtered_locked(s);
    s.view = VIEW_MEMBERS;
}

void commit_name_entry_locked(GroupsUiState& s) {
    // Trim leading/trailing spaces
    std::string nm = s.name_buf;
    while (!nm.empty() && nm.front() == ' ') nm.erase(nm.begin());
    while (!nm.empty() && nm.back() == ' ') nm.pop_back();
    if (nm.empty()) {
        play_nm_sfx(kSfxCancel);
        set_toast_locked(s, "ENTER A GROUP NAME FIRST");
        return;
    }
    if (s.name_is_rename) {
        if (nm::custom_groups::rename_group(s.name_target_idx, nm)) {
            s.dirty = true;
            refresh_groups_locked(s);
            play_nm_sfx(kSfxConfirm);
            set_toast_locked(s, "GROUP RENAMED TO " + nm);
            s.view = VIEW_LIST;
        } else {
            play_nm_sfx(kSfxCancel);
            set_toast_locked(s, "NAME ALREADY EXISTS OR INVALID");
        }
    } else {
        const int new_idx = nm::custom_groups::create_group(nm);
        if (new_idx >= 0) {
            s.dirty = true;
            refresh_groups_locked(s);
            s.list_cursor = 2 + new_idx;
            play_nm_sfx(kSfxConfirm);
            set_toast_locked(s, "CREATED " + nm + " - PICK WRESTLERS!");
            enter_members_view_locked(s, new_idx);
        } else {
            play_nm_sfx(kSfxCancel);
            set_toast_locked(s, "GROUP ALREADY EXISTS OR LIMIT REACHED");
        }
    }
}

void append_name_char_locked(GroupsUiState& s, char ch) {
    if (s.name_buf.size() >= 20u) {
        play_nm_sfx(kSfxCancel);
        return;
    }
    if (ch == ' ' && (s.name_buf.empty() || s.name_buf.back() == ' ')) return;
    s.name_buf.push_back(ch);
    play_nm_sfx(kSfxCursor);
}

void pop_name_char_locked(GroupsUiState& s) {
    if (!s.name_buf.empty()) {
        s.name_buf.pop_back();
        play_nm_sfx(kSfxCancel);
    }
}

// ---- Rendering helpers ----

void draw_header(career_ui::Canvas& c, const std::string& subtitle) {
    // Authentic No Mercy italic red title at top-left + cyan subtitle at top-right
    c.nm_text("ROSTER GROUPS", kSafeX + 8.0f, 32.0f, 40.0f, kNmRedTitle, 0, 560.0f, true);
    c.nm_text(subtitle, kSafeR - 8.0f, 44.0f, 20.0f, kNmCyan, 2, 480.0f, true);
    // Steel-blue rule line
    c.grad_rect(kSafeX, 88.0f, kSafeW, 3.0f, 0x6E82D0E0u, 0x2A3668E0u);
}

void draw_toast(career_ui::Canvas& c, const GroupsUiState& s) {
    if (s.toast_timer <= 0 || s.toast.empty()) return;
    const float w = 640.0f;
    const float x = (career_ui::kCanvasW - w) * 0.5f;
    const float y = 94.0f;
    c.grad_rect(x, y, w, 26.0f, 0x1E6A28E8u, 0x103E16E8u);
    c.outline_rect(x, y, w, 26.0f, 1.5f, kNmGreen);
    c.nm_text(s.toast, x + w * 0.5f, y + 4.0f, 16.0f, kNmYellow, 1, w - 16.0f, false);
}

void draw_list_view(career_ui::Canvas& c, const GroupsUiState& s) {
    draw_header(c, "COMMISSIONER - CUSTOM PACKS");

    // Left panel: Groups List
    const float lx = kSafeX;
    const float ly = 126.0f;
    const float lw = 496.0f;
    const float lh = 498.0f;
    c.nm_panel(lx, ly, lw, lh, true);
    c.grad_rect(lx + 4.0f, ly + 4.0f, lw - 8.0f, 34.0f, kNmHeaderBlue, 0x1A184CE0u);
    c.nm_text("YOUR GROUPS (" + std::to_string(s.groups.size()) + ")", lx + 16.0f, ly + 11.0f, 19.0f, kNmGold, 0, lw - 32.0f, false);

    constexpr int kVisibleRows = 9;
    const int total_rows = 2 + static_cast<int>(s.groups.size());
    const float row_y0 = ly + 46.0f;
    const float row_h = 46.0f;

    for (int vi = 0; vi < kVisibleRows; ++vi) {
        const int idx = s.list_scroll + vi;
        if (idx >= total_rows) break;
        const float ry = row_y0 + static_cast<float>(vi) * (row_h + 3.0f);
        const bool sel = (idx == s.list_cursor);
        c.fill_rect(lx + 8.0f, ry, lw - 16.0f, row_h, (vi % 2 == 0) ? kNmRowEven : kNmRowOdd);
        if (sel) c.nm_glow_bar(lx + 10.0f, ry + 3.0f, lw - 20.0f, row_h - 6.0f);

        if (idx == 0) {
            c.nm_text("+ CREATE NEW GROUP", lx + 22.0f, ry + 13.0f, 20.0f, sel ? kNmYellow : kNmGreen, 0, lw - 44.0f, false);
        } else if (idx == 1) {
            c.nm_text("* FAVORITES", lx + 22.0f, ry + 13.0f, 20.0f, sel ? kNmYellow : kNmGold, 0, lw - 140.0f, false);
            const std::string cnt = std::to_string(s.favorites.size()) + (s.favorites.size() == 1 ? " MAN" : " MEN");
            c.nm_text(cnt, lx + lw - 22.0f, ry + 14.0f, 17.0f, sel ? kNmWhite : kNmGold, 2, 110.0f, false);
        } else {
            const auto& g = s.groups[static_cast<size_t>(idx - 2)];
            c.nm_text(g.name, lx + 22.0f, ry + 13.0f, 20.0f, sel ? kNmYellow : kNmWhite, 0, lw - 140.0f, false);
            const std::string cnt = std::to_string(g.wrestlers.size()) + (g.wrestlers.size() == 1 ? " MAN" : " MEN");
            c.nm_text(cnt, lx + lw - 22.0f, ry + 14.0f, 17.0f, sel ? kNmWhite : kNmCyan, 2, 110.0f, false);
        }
    }

    if (total_rows > kVisibleRows) {
        const std::string sc = std::to_string(s.list_cursor + 1) + " / " + std::to_string(total_rows);
        c.nm_text(sc, lx + lw - 16.0f, ly + 12.0f, 16.0f, kNmSilver, 2, 90.0f, false);
    }

    // Right panel: Preview / Info
    const float rx = lx + lw + 18.0f;
    const float ry = ly;
    const float rw = kSafeR - rx;
    const float rh = lh;
    c.nm_panel(rx, ry, rw, rh, false);

    if (s.list_cursor == 0) {
        c.grad_rect(rx + 4.0f, ry + 4.0f, rw - 8.0f, 34.0f, kNmHeaderBlue, 0x1A184CE0u);
        c.nm_text("ABOUT ROSTER GROUPS", rx + 16.0f, ry + 11.0f, 19.0f, kNmCyan, 0, rw - 32.0f, false);

        float ty = ry + 58.0f;
        c.nm_text("BUILD YOUR OWN CUSTOM PACKS!", rx + 20.0f, ty, 20.0f, kNmGold, 0, rw - 40.0f, false);
        ty += 40.0f;
        c.nm_text("- COMBINE WRESTLERS FROM ANY", rx + 20.0f, ty, 17.0f, kNmWhite, 0, rw - 40.0f, false);
        ty += 26.0f;
        c.nm_text("  GAME, ROM OR TEXTURE MOD.", rx + 20.0f, ty, 17.0f, kNmWhite, 0, rw - 40.0f, false);
        ty += 38.0f;
        c.nm_text("- NON-DESTRUCTIVE: WRESTLERS", rx + 20.0f, ty, 17.0f, kNmSilver, 0, rw - 40.0f, false);
        ty += 26.0f;
        c.nm_text("  STAY IN THEIR ORIGINAL PACKS.", rx + 20.0f, ty, 17.0f, kNmSilver, 0, rw - 40.0f, false);
        ty += 38.0f;
        c.nm_text("- APPEARS ON THE CUSTOM GROUPS", rx + 20.0f, ty, 17.0f, kNmCyan, 0, rw - 40.0f, false);
        ty += 26.0f;
        c.nm_text("  PAGE IN GAME/PACK SELECT", rx + 20.0f, ty, 17.0f, kNmCyan, 0, rw - 40.0f, false);
        ty += 26.0f;
        c.nm_text("  AND IN FLAT L/R CYCLING!", rx + 20.0f, ty, 17.0f, kNmCyan, 0, rw - 40.0f, false);
        ty += 46.0f;
        c.nm_text("PRESS A TO CREATE A NEW GROUP.", rx + 20.0f, ty, 18.0f, kNmGreen, 0, rw - 40.0f, false);
    } else {
        const bool is_fav_row = (s.list_cursor == 1);
        const std::string g_title = is_fav_row ? std::string("* FAVORITES")
                                               : s.groups[static_cast<size_t>(s.list_cursor - 2)].name;
        const auto& g_wrestlers = is_fav_row ? s.favorites
                                             : s.groups[static_cast<size_t>(s.list_cursor - 2)].wrestlers;
        c.grad_rect(rx + 4.0f, ry + 4.0f, rw - 8.0f, 34.0f, kNmHeaderBlue, 0x1A184CE0u);
        c.nm_text(g_title, rx + 16.0f, ry + 11.0f, 19.0f, kNmGold, 0, rw - 110.0f, false);
        c.nm_text(std::to_string(g_wrestlers.size()) + " TOTAL", rx + rw - 16.0f, ry + 12.0f, 16.0f, kNmCyan, 2, 100.0f, false);

        if (g_wrestlers.empty()) {
            c.nm_text(is_fav_row ? "NO FAVORITES YET" : "THIS GROUP IS EMPTY", rx + rw * 0.5f, ry + 200.0f, 22.0f, kNmSilver, 1, rw - 40.0f, false);
            c.nm_text(is_fav_row ? "PRESS A TO ADD OR Z ON SELECT" : "PRESS A TO ADD WRESTLERS", rx + rw * 0.5f, ry + 240.0f, 18.0f, kNmGreen, 1, rw - 40.0f, false);
            c.nm_text("(PINNED AT SLOT 1 WHEN NON-EMPTY)", rx + rw * 0.5f, ry + 278.0f, 15.0f, kNmMuted, 1, rw - 40.0f, false);
        } else {
            // 3x3 portrait preview grid (up to 9 portraits)
            constexpr int kCols = 3;
            constexpr float kBox = 98.0f;
            const float pad_x = (rw - kCols * kBox) / static_cast<float>(kCols + 1);
            const float start_y = ry + 54.0f;
            const int show_n = std::min<int>(9, static_cast<int>(g_wrestlers.size()));
            for (int i = 0; i < show_n; ++i) {
                const int col = i % kCols;
                const int row = i / kCols;
                const float px = rx + pad_x + static_cast<float>(col) * (kBox + pad_x);
                const float py = start_y + static_cast<float>(row) * (kBox + 34.0f);
                const std::string& sid = g_wrestlers[static_cast<size_t>(i)];
                c.nm_portrait_box(sid, px, py, kBox, false);
                const std::string nm = upper_ascii(member_display_name_locked(s, sid));
                c.nm_text(nm, px + kBox * 0.5f, py + kBox + 4.0f, 14.0f, kNmWhite, 1, kBox + 18.0f, false);
            }
            if (g_wrestlers.size() > 9u) {
                c.nm_text("+ " + std::to_string(g_wrestlers.size() - 9u) + " MORE WRESTLERS",
                          rx + rw * 0.5f, ry + rh - 30.0f, 16.0f, kNmCyan, 1, rw - 32.0f, false);
            }
        }
    }

    // Bottom N64 Button Footer
    const float fy = 640.0f;
    c.nm_panel(kSafeX, fy, kSafeW, 44.0f, false);
    float fx = kSafeX + 18.0f;
    c.nm_badge("A", fx, fy + 10.0f, 30.0f, 24.0f, kBadgeA);
    c.nm_text(s.list_cursor == 0 ? "CREATE" : "EDIT MEMBERS", fx + 38.0f, fy + 13.0f, 16.0f, kNmWhite, 0, 170.0f, false);
    fx += 235.0f;
    if (s.list_cursor > 1) {
        c.nm_badge("R", fx, fy + 10.0f, 32.0f, 24.0f, kBadgeLR);
        c.nm_text("RENAME", fx + 40.0f, fy + 13.0f, 16.0f, kNmWhite, 0, 110.0f, false);
        fx += 165.0f;
        c.nm_badge("Z", fx, fy + 10.0f, 30.0f, 24.0f, kBadgeZ);
        c.nm_text("DELETE", fx + 38.0f, fy + 13.0f, 16.0f, kNmRedAlert, 0, 110.0f, false);
    }
    c.nm_badge("B", kSafeR - 210.0f, fy + 10.0f, 30.0f, 24.0f, kBadgeB);
    c.nm_text("SAVE & BACK", kSafeR - 172.0f, fy + 13.0f, 16.0f, kNmWhite, 0, 160.0f, false);

    // Delete Confirmation Modal
    if (s.confirm_delete && s.list_cursor > 1 && (s.list_cursor - 2) < static_cast<int>(s.groups.size())) {
        c.fill_rect(0.0f, 0.0f, career_ui::kCanvasW, career_ui::kCanvasH, 0x04040EB8u);
        const float mw = 560.0f, mh = 190.0f;
        const float mx = (career_ui::kCanvasW - mw) * 0.5f;
        const float my = (career_ui::kCanvasH - mh) * 0.5f;
        c.nm_panel(mx, my, mw, mh, true);
        c.grad_rect(mx + 4.0f, my + 4.0f, mw - 8.0f, 36.0f, kNmHeaderRed, 0x4A0C10E0u);
        c.nm_text("DELETE GROUP?", mx + mw * 0.5f, my + 12.0f, 20.0f, kNmYellow, 1, mw - 24.0f, false);
        const std::string& gname = s.groups[static_cast<size_t>(s.list_cursor - 2)].name;
        c.nm_text("REMOVE \"" + gname + "\"?", mx + mw * 0.5f, my + 66.0f, 20.0f, kNmWhite, 1, mw - 36.0f, false);
        c.nm_text("WRESTLERS STAY IN THEIR ORIGINAL PACKS.", mx + mw * 0.5f, my + 100.0f, 15.0f, kNmSilver, 1, mw - 36.0f, false);
        c.nm_badge("A", mx + 92.0f, my + 140.0f, 30.0f, 24.0f, kBadgeA);
        c.nm_text("DELETE", mx + 130.0f, my + 143.0f, 17.0f, kNmRedAlert, 0, 120.0f, false);
        c.nm_badge("B", mx + mw - 190.0f, my + 140.0f, 30.0f, 24.0f, kBadgeB);
        c.nm_text("CANCEL", mx + mw - 152.0f, my + 143.0f, 17.0f, kNmWhite, 0, 120.0f, false);
    }
}

void draw_members_view(career_ui::Canvas& c, const GroupsUiState& s) {
    const bool is_fav_edit = (s.edit_group_idx == -2);
    const bool valid_grp = (!is_fav_edit && s.edit_group_idx >= 0 && s.edit_group_idx < static_cast<int>(s.groups.size()));
    const std::string gname = is_fav_edit ? std::string("FAVORITES")
                            : (valid_grp ? s.groups[static_cast<size_t>(s.edit_group_idx)].name : std::string("GROUP"));
    const std::vector<std::string> empty_vec;
    const auto& members = is_fav_edit ? s.favorites
                        : (valid_grp ? s.groups[static_cast<size_t>(s.edit_group_idx)].wrestlers : empty_vec);

    draw_header(c, "EDIT: " + gname + " (" + std::to_string(members.size()) + ")");

    // Pack Filter Bar (L / R)
    const float by = 104.0f;
    c.nm_panel(kSafeX, by, kSafeW, 42.0f, false);
    c.nm_badge("L", kSafeX + 12.0f, by + 9.0f, 32.0f, 24.0f, kBadgeLR);
    const std::string cur_pack = (!s.packs.empty() && s.pack_filter < static_cast<int>(s.packs.size()))
                                     ? s.packs[static_cast<size_t>(s.pack_filter)]
                                     : std::string("ALL PACKS");
    const std::string filt_label = "PACK FILTER: " + cur_pack + "  (" + std::to_string(s.filtered_indices.size()) + ")";
    c.nm_text(filt_label, kSafeX + kSafeW * 0.5f, by + 11.0f, 19.0f, kNmGold, 1, kSafeW - 180.0f, false);
    c.nm_badge("R", kSafeR - 44.0f, by + 9.0f, 32.0f, 24.0f, kBadgeLR);

    // Left Panel: Scrollable Wrestler Picker
    const float lx = kSafeX;
    const float ly = 156.0f;
    const float lw = 548.0f;
    const float lh = 472.0f;
    c.nm_panel(lx, ly, lw, lh, true);
    c.grad_rect(lx + 4.0f, ly + 4.0f, lw - 8.0f, 32.0f, kNmHeaderBlue, 0x1A184CE0u);
    c.nm_text("SELECT WRESTLERS", lx + 14.0f, ly + 10.0f, 18.0f, kNmCyan, 0, 260.0f, false);
    if (!s.filtered_indices.empty()) {
        const std::string pos = std::to_string(s.member_cursor + 1) + " / " + std::to_string(s.filtered_indices.size());
        c.nm_text(pos, lx + lw - 14.0f, ly + 10.0f, 16.0f, kNmSilver, 2, 120.0f, false);
    }

    constexpr int kVis = 10;
    const float ry0 = ly + 42.0f;
    const float rh_row = 40.0f;
    for (int vi = 0; vi < kVis; ++vi) {
        const int idx = s.member_scroll + vi;
        if (idx >= static_cast<int>(s.filtered_indices.size())) break;
        const auto& e = s.catalog[static_cast<size_t>(s.filtered_indices[static_cast<size_t>(idx)])];
        const bool sel = (idx == s.member_cursor);
        const bool in_grp = std::find(members.begin(), members.end(), e.sid) != members.end();
        const float ry = ry0 + static_cast<float>(vi) * (rh_row + 2.0f);

        c.fill_rect(lx + 8.0f, ry, lw - 16.0f, rh_row, (vi % 2 == 0) ? kNmRowEven : kNmRowOdd);
        if (sel) c.nm_glow_bar(lx + 10.0f, ry + 2.0f, lw - 20.0f, rh_row - 4.0f);

        // Checkbox
        const float cx = lx + 18.0f;
        const float cy = ry + 10.0f;
        c.fill_rect(cx, cy, 20.0f, 20.0f, in_grp ? 0x189020E8u : 0x0A0A1CD0u);
        c.outline_rect(cx, cy, 20.0f, 20.0f, 1.8f, in_grp ? kNmGreen : 0x7A84A8D0u);
        if (in_grp) {
            c.nm_text("X", cx + 10.0f, cy + 2.0f, 15.0f, kNmYellow, 1, 18.0f, false);
        }

        const std::string disp = upper_ascii(e.display_name);
        c.nm_text(disp, lx + 48.0f, ry + 11.0f, 18.0f,
                  sel ? kNmYellow : (in_grp ? kNmGreen : kNmWhite),
                  0, (s.pack_filter == 0) ? 290.0f : (lw - 68.0f), false);

        if (s.pack_filter == 0) {
            c.nm_text(e.pack_name, lx + lw - 18.0f, ry + 12.0f, 14.0f, sel ? kNmWhite : kNmMuted, 2, 180.0f, false);
        }
    }

    // Right Top Panel: Highlighted Wrestler Portrait & Status
    const float rx = lx + lw + 18.0f;
    const float rw = kSafeR - rx;
    const float rtop_h = 186.0f;
    c.nm_panel(rx, ly, rw, rtop_h, false);
    if (s.member_cursor >= 0 && s.member_cursor < static_cast<int>(s.filtered_indices.size())) {
        const auto& e = s.catalog[static_cast<size_t>(s.filtered_indices[static_cast<size_t>(s.member_cursor)])];
        const bool in_grp = std::find(members.begin(), members.end(), e.sid) != members.end();
        c.nm_portrait_box(e.sid, rx + 18.0f, ly + 22.0f, 140.0f, in_grp);
        const float tx = rx + 174.0f;
        const float tw = rw - 190.0f;
        c.nm_text(upper_ascii(e.display_name), tx, ly + 28.0f, 22.0f, kNmYellow, 0, tw, false);
        c.nm_text("PACK:", tx, ly + 70.0f, 15.0f, kNmMuted, 0, tw, false);
        c.nm_text(e.pack_name, tx, ly + 90.0f, 17.0f, kNmCyan, 0, tw, false);
        c.fill_rect(tx, ly + 128.0f, 186.0f, 30.0f, in_grp ? 0x167A20E0u : 0x24204AE0u);
        c.outline_rect(tx, ly + 128.0f, 186.0f, 30.0f, 1.8f, in_grp ? kNmGreen : 0x7A84A8C0u);
        c.nm_text(in_grp ? "IN THIS GROUP" : "NOT IN GROUP", tx + 93.0f, ly + 135.0f, 16.0f,
                  in_grp ? kNmYellow : kNmSilver, 1, 176.0f, false);
    }

    // Right Bottom Panel: Current Group Members Summary
    const float rbot_y = ly + rtop_h + 14.0f;
    const float rbot_h = lh - rtop_h - 14.0f;
    c.nm_panel(rx, rbot_y, rw, rbot_h, false);
    c.grad_rect(rx + 4.0f, rbot_y + 4.0f, rw - 8.0f, 30.0f, kNmHeaderBlue, 0x1A184CE0u);
    c.nm_text("IN " + gname + " (" + std::to_string(members.size()) + ")", rx + 14.0f, rbot_y + 9.0f, 17.0f, kNmGold, 0, rw - 28.0f, false);

    if (members.empty()) {
        c.nm_text("PRESS A ON ANY WRESTLER", rx + rw * 0.5f, rbot_y + 110.0f, 17.0f, kNmSilver, 1, rw - 32.0f, false);
        c.nm_text("TO ADD THEM TO THIS GROUP.", rx + rw * 0.5f, rbot_y + 138.0f, 17.0f, kNmSilver, 1, rw - 32.0f, false);
    } else {
        // Show most recently added / up to 14 members in 2 crisp columns
        const int max_show = 14;
        const int start_i = (static_cast<int>(members.size()) > max_show)
                                ? (static_cast<int>(members.size()) - max_show)
                                : 0;
        const float col_w = (rw - 32.0f) * 0.5f;
        for (int k = 0; k < max_show && (start_i + k) < static_cast<int>(members.size()); ++k) {
            const int col = k % 2;
            const int row = k / 2;
            const float mx = rx + 14.0f + static_cast<float>(col) * (col_w + 6.0f);
            const float my = rbot_y + 44.0f + static_cast<float>(row) * 28.0f;
            const std::string nm = upper_ascii(member_display_name_locked(s, members[static_cast<size_t>(start_i + k)]));
            c.nm_text(std::to_string(start_i + k + 1) + ". " + nm, mx, my, 15.0f, kNmWhite, 0, col_w - 6.0f, false);
        }
        if (start_i > 0) {
            c.nm_text("SHOWING LATEST " + std::to_string(max_show) + " OF " + std::to_string(members.size()),
                      rx + rw * 0.5f, rbot_y + rbot_h - 24.0f, 14.0f, kNmMuted, 1, rw - 24.0f, false);
        }
    }

    // Bottom Footer
    const float fy = 640.0f;
    c.nm_panel(kSafeX, fy, kSafeW, 44.0f, false);
    float fx = kSafeX + 18.0f;
    c.nm_badge("A", fx, fy + 10.0f, 30.0f, 24.0f, kBadgeA);
    c.nm_text("ADD / REMOVE", fx + 38.0f, fy + 13.0f, 16.0f, kNmWhite, 0, 150.0f, false);
    fx += 210.0f;
    c.nm_badge("L/R", fx, fy + 10.0f, 44.0f, 24.0f, kBadgeLR);
    c.nm_text("SWITCH PACK", fx + 52.0f, fy + 13.0f, 16.0f, kNmWhite, 0, 150.0f, false);
    fx += 225.0f;
    c.nm_badge("C", fx, fy + 10.0f, 30.0f, 24.0f, kBadgeC);
    c.nm_text("PAGE UP/DN", fx + 38.0f, fy + 13.0f, 16.0f, kNmWhite, 0, 150.0f, false);
    c.nm_badge("B", kSafeR - 140.0f, fy + 10.0f, 30.0f, 24.0f, kBadgeB);
    c.nm_text("DONE", kSafeR - 102.0f, fy + 13.0f, 16.0f, kNmWhite, 0, 90.0f, false);
}

void draw_name_view(career_ui::Canvas& c, const GroupsUiState& s) {
    draw_header(c, s.name_is_rename ? "RENAME CUSTOM GROUP" : "CREATE NEW CUSTOM GROUP");

    const float pw = 860.0f;
    const float ph = 472.0f;
    const float px = (career_ui::kCanvasW - pw) * 0.5f;
    const float py = 136.0f;
    c.nm_panel(px, py, pw, ph, true);
    c.grad_rect(px + 4.0f, py + 4.0f, pw - 8.0f, 36.0f, kNmHeaderBlue, 0x1A184CE0u);
    c.nm_text(s.name_is_rename ? "ENTER NEW GROUP NAME" : "ENTER GROUP NAME (TYPE OR USE D-PAD)",
              px + pw * 0.5f, py + 12.0f, 19.0f, kNmGold, 1, pw - 32.0f, false);

    // Input Field
    const float ix = px + 60.0f;
    const float iy = py + 58.0f;
    const float iw = pw - 120.0f;
    const float ih = 52.0f;
    c.fill_rect(ix, iy, iw, ih, 0x0A0820E8u);
    c.outline_rect(ix, iy, iw, ih, 2.5f, kNmGreen);
    const bool blink = ((s.frame_tick / 18) % 2) == 0;
    const std::string shown = s.name_buf + (blink && s.name_buf.size() < 20u ? "_" : "");
    c.nm_text(shown.empty() ? "_" : shown, ix + iw * 0.5f, iy + 13.0f, 26.0f, kNmYellow, 1, iw - 24.0f, false);
    c.nm_text(std::to_string(s.name_buf.size()) + " / 20", ix + iw - 12.0f, iy + 17.0f, 15.0f, kNmMuted, 2, 70.0f, false);

    // On-screen 10x4 Keyboard Grid
    const float gx0 = px + 46.0f;
    const float gy0 = iy + 78.0f;
    const float cell_w = 72.0f;
    const float cell_h = 56.0f;
    const float gap = 5.0f;
    for (int r = 0; r < kKbRows; ++r) {
        for (int col = 0; col < kKbCols; ++col) {
            const float cx = gx0 + static_cast<float>(col) * (cell_w + gap);
            const float cy = gy0 + static_cast<float>(r) * (cell_h + gap);
            const bool sel = (r == s.kb_row && col == s.kb_col);
            const bool is_ok = (r == 3 && col == 9);
            const bool is_bk = (r == 3 && col == 8);
            const uint32_t bg = is_ok ? 0x186624D8u : (is_bk ? 0x5C1A20D8u : kNmRowOdd);
            c.fill_rect(cx, cy, cell_w, cell_h, bg);
            if (sel) c.nm_glow_bar(cx + 2.0f, cy + 2.0f, cell_w - 4.0f, cell_h - 4.0f);
            else c.outline_rect(cx, cy, cell_w, cell_h, 1.5f, 0x525C8CC0u);
            c.nm_text(kKbGrid[r][col], cx + cell_w * 0.5f, cy + 16.0f, 21.0f,
                      sel ? kNmYellow : (is_ok ? kNmGreen : kNmWhite), 1, cell_w - 6.0f, false);
        }
    }

    // Bottom Footer
    const float fy = 640.0f;
    c.nm_panel(kSafeX, fy, kSafeW, 44.0f, false);
    float fx = kSafeX + 18.0f;
    c.nm_badge("A", fx, fy + 10.0f, 30.0f, 24.0f, kBadgeA);
    c.nm_text("SELECT KEY", fx + 38.0f, fy + 13.0f, 16.0f, kNmWhite, 0, 140.0f, false);
    fx += 195.0f;
    c.nm_badge("Z", fx, fy + 10.0f, 30.0f, 24.0f, kBadgeZ);
    c.nm_text("BACKSPACE", fx + 38.0f, fy + 13.0f, 16.0f, kNmWhite, 0, 140.0f, false);
    fx += 195.0f;
    c.nm_badge("START", fx, fy + 10.0f, 56.0f, 24.0f, kBadgeStart);
    c.nm_text("CONFIRM", fx + 64.0f, fy + 13.0f, 16.0f, kNmGreen, 0, 120.0f, false);
    c.nm_badge("B", kSafeR - 150.0f, fy + 10.0f, 30.0f, 24.0f, kBadgeB);
    c.nm_text("CANCEL", kSafeR - 112.0f, fy + 13.0f, 16.0f, kNmWhite, 0, 100.0f, false);
}

}  // namespace

namespace native {

void groups_ui_open(bool open) {
    auto& s = ui();
    bool rebuild_after = false;
    {
        std::lock_guard<std::mutex> lk(s.mu);
        if (open) {
            nm::custom_groups::reload();
            s.open = true;
            s.dirty = false;
            s.open_debounce = 8;
            s.view = VIEW_LIST;
            s.confirm_delete = false;
            s.list_cursor = 0;
            s.list_scroll = 0;
            s.toast.clear();
            s.toast_timer = 0;
            refresh_groups_locked(s);
            load_catalog_locked(s);
            static constexpr int kNavKeys[9] = { kScUp, kScDown, kScLeft, kScRight, kScReturn, kScEscape, kScTab, kScBackspace, kScDelete };
            for (int i = 0; i < 9; ++i) s.prev_nav_keys[i] = (arcade_key_down_native(kNavKeys[i]) != 0);
        } else {
            rebuild_after = s.open && s.dirty;
            s.open = false;
            s.dirty = false;
            s.confirm_delete = false;
        }
    }
    if (rebuild_after) {
        native::roster_rebuild_packs();
    }
}

bool groups_ui_is_open() {
    auto& s = ui();
    std::lock_guard<std::mutex> lk(s.mu);
    return s.open;
}

void groups_ui_frame(bool /*in_menus_ready*/) {
    auto& s = ui();
    std::lock_guard<std::mutex> lk(s.mu);
    if (!s.open) return;
    s.frame_tick++;
    if (s.toast_timer > 0) s.toast_timer--;
}

bool groups_ui_process_input(const uint16_t* raw_pads, const uint16_t* edge_pads, bool /*in_menus_ready*/) {
    if (logic_menu_is_open()) return false;
    auto& s = ui();
    bool should_rebuild = false;
    {
        std::lock_guard<std::mutex> lk(s.mu);
        if (!s.open) return false;

        static constexpr int kNavKeys[9] = { kScUp, kScDown, kScLeft, kScRight, kScReturn, kScEscape, kScTab, kScBackspace, kScDelete };
        bool kedge[9]{};
        for (int i = 0; i < 9; ++i) {
            const bool dn = arcade_key_down_native(kNavKeys[i]) != 0;
            kedge[i] = dn && !s.prev_nav_keys[i];
            s.prev_nav_keys[i] = dn;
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
        if (kedge[8]) edge |= kBtnZ;

        if (s.open_debounce > 0) {
            s.open_debounce--;
            return true;
        }

        const uint16_t dir_raw = raw & (kBtnUp | kBtnDown | kBtnLeft | kBtnRight);
        if (dir_raw != 0 && dir_raw == s.last_dir) {
            if (++s.repeat_ticks >= 14 && ((s.repeat_ticks - 14) % 4 == 0)) edge |= dir_raw;
        } else {
            s.last_dir = dir_raw;
            s.repeat_ticks = 0;
        }

        // ---- View 3: Name Entry ----
        if (s.view == VIEW_NAME) {
            // Direct PC keyboard typing: suppress gamepad-mapped edges whenever any typing key is
            // active so keys like Space/A/D/W/S never double-trigger N64 pad buttons!
            bool any_type_key_active = false;
            for (int i = 0; i < 26; ++i) {
                const bool dn = arcade_key_down_native(kScA + i) != 0;
                if (dn) any_type_key_active = true;
                if (dn && !s.prev_type_keys[i]) append_name_char_locked(s, static_cast<char>('A' + i));
                s.prev_type_keys[i] = dn;
            }
            for (int i = 0; i < 10; ++i) {
                const bool dn = arcade_key_down_native(kSc1 + i) != 0;
                if (dn) any_type_key_active = true;
                if (dn && !s.prev_type_keys[26 + i]) {
                    const char ch = (i == 9) ? '0' : static_cast<char>('1' + i);
                    append_name_char_locked(s, ch);
                }
                s.prev_type_keys[26 + i] = dn;
            }
            {
                const bool sp = arcade_key_down_native(kScSpace) != 0;
                if (sp) any_type_key_active = true;
                if (sp && !s.prev_type_keys[36]) append_name_char_locked(s, ' ');
                s.prev_type_keys[36] = sp;
                const bool mn = arcade_key_down_native(kScMinus) != 0;
                if (mn) any_type_key_active = true;
                if (mn && !s.prev_type_keys[37]) append_name_char_locked(s, '-');
                s.prev_type_keys[37] = mn;
                const bool bk = arcade_key_down_native(kScBackspace) != 0;
                if (bk) any_type_key_active = true;
                if (bk && !s.prev_type_keys[38]) pop_name_char_locked(s);
                s.prev_type_keys[38] = bk;
                const bool ret = arcade_key_down_native(kScReturn) != 0;
                if (ret) any_type_key_active = true;
                const bool ret_edge = ret && !s.prev_type_keys[39];
                s.prev_type_keys[39] = ret;
                if (ret_edge) {
                    commit_name_entry_locked(s);
                    return true;
                }
            }
            if (any_type_key_active) {
                return true;
            }

            // N64 on-screen keyboard navigation
            if (edge & kBtnUp)    { s.kb_row = (s.kb_row + kKbRows - 1) % kKbRows; play_nm_sfx(kSfxCursor); }
            if (edge & kBtnDown)  { s.kb_row = (s.kb_row + 1) % kKbRows; play_nm_sfx(kSfxCursor); }
            if (edge & kBtnLeft)  { s.kb_col = (s.kb_col + kKbCols - 1) % kKbCols; play_nm_sfx(kSfxCursor); }
            if (edge & kBtnRight) { s.kb_col = (s.kb_col + 1) % kKbCols; play_nm_sfx(kSfxCursor); }
            if (edge & kBtnZ)     { pop_name_char_locked(s); }
            if (edge & kBtnStart) { commit_name_entry_locked(s); return true; }
            if (edge & kBtnB) {
                play_nm_sfx(kSfxCancel);
                s.view = VIEW_LIST;
                return true;
            }
            if (edge & kBtnA) {
                const char* key = kKbGrid[s.kb_row][s.kb_col];
                if (std::string(key) == "OK") {
                    commit_name_entry_locked(s);
                } else if (std::string(key) == "BK") {
                    pop_name_char_locked(s);
                } else if (std::string(key) == "SP") {
                    append_name_char_locked(s, ' ');
                } else {
                    append_name_char_locked(s, key[0]);
                }
                return true;
            }
            return true;
        }

        // ---- View 2: Edit Members (2-Pane Wrestler Picker) ----
        if (s.view == VIEW_MEMBERS) {
            constexpr int kVis = 10;
            const int n = static_cast<int>(s.filtered_indices.size());
            if (edge & kBtnL) {
                if (!s.packs.empty()) {
                    s.pack_filter = (s.pack_filter + static_cast<int>(s.packs.size()) - 1) % static_cast<int>(s.packs.size());
                    rebuild_filtered_locked(s);
                    play_nm_sfx(kSfxTab);
                }
            } else if (edge & kBtnR) {
                if (!s.packs.empty()) {
                    s.pack_filter = (s.pack_filter + 1) % static_cast<int>(s.packs.size());
                    rebuild_filtered_locked(s);
                    play_nm_sfx(kSfxTab);
                }
            }
            if (n > 0) {
                if (edge & kBtnUp) {
                    s.member_cursor = (s.member_cursor + n - 1) % n;
                    play_nm_sfx(kSfxCursor);
                } else if (edge & kBtnDown) {
                    s.member_cursor = (s.member_cursor + 1) % n;
                    play_nm_sfx(kSfxCursor);
                } else if (edge & (kBtnCUp | kBtnLeft)) {
                    s.member_cursor = std::max(0, s.member_cursor - kVis);
                    play_nm_sfx(kSfxCursor);
                } else if (edge & (kBtnCDown | kBtnRight)) {
                    s.member_cursor = std::min(n - 1, s.member_cursor + kVis);
                    play_nm_sfx(kSfxCursor);
                }
                if (s.member_cursor < s.member_scroll) s.member_scroll = s.member_cursor;
                if (s.member_cursor >= s.member_scroll + kVis) s.member_scroll = s.member_cursor - kVis + 1;
                if (s.member_scroll < 0) s.member_scroll = 0;

                if (edge & (kBtnA | kBtnStart)) {
                    const auto& e = s.catalog[static_cast<size_t>(s.filtered_indices[static_cast<size_t>(s.member_cursor)])];
                    const bool now_in = (s.edit_group_idx == -2)
                        ? nm::custom_groups::toggle_favorite_sid(e.sid)
                        : nm::custom_groups::toggle_wrestler(s.edit_group_idx, e.sid);
                    s.dirty = true;
                    refresh_groups_locked(s);
                    play_nm_sfx(now_in ? kSfxConfirm : kSfxCancel);
                }
            }
            if (edge & kBtnB) {
                play_nm_sfx(kSfxCancel);
                s.view = VIEW_LIST;
                return true;
            }
            return true;
        }

        // ---- View 1: Groups List ----
        if (s.confirm_delete) {
            if (edge & (kBtnA | kBtnStart)) {
                const int gidx = s.list_cursor - 2;
                if (gidx >= 0 && gidx < static_cast<int>(s.groups.size())) {
                    const std::string del_name = s.groups[static_cast<size_t>(gidx)].name;
                    nm::custom_groups::delete_group(gidx);
                    s.dirty = true;
                    refresh_groups_locked(s);
                    play_nm_sfx(kSfxConfirm);
                    set_toast_locked(s, "DELETED " + del_name);
                }
                s.confirm_delete = false;
            } else if (edge & kBtnB) {
                s.confirm_delete = false;
                play_nm_sfx(kSfxCancel);
            }
            return true;
        }

        constexpr int kVisList = 9;
        const int total_rows = 2 + static_cast<int>(s.groups.size());
        if (edge & kBtnUp) {
            s.list_cursor = (s.list_cursor + total_rows - 1) % total_rows;
            play_nm_sfx(kSfxCursor);
        } else if (edge & kBtnDown) {
            s.list_cursor = (s.list_cursor + 1) % total_rows;
            play_nm_sfx(kSfxCursor);
        }
        if (s.list_cursor < s.list_scroll) s.list_scroll = s.list_cursor;
        if (s.list_cursor >= s.list_scroll + kVisList) s.list_scroll = s.list_cursor - kVisList + 1;
        if (s.list_scroll < 0) s.list_scroll = 0;

        if (edge & (kBtnA | kBtnStart)) {
            if (s.list_cursor == 0) {
                play_nm_sfx(kSfxConfirm);
                enter_name_view_locked(s, false, -1, "");
            } else if (s.list_cursor == 1) {
                play_nm_sfx(kSfxConfirm);
                enter_members_view_locked(s, -2);
            } else {
                play_nm_sfx(kSfxConfirm);
                enter_members_view_locked(s, s.list_cursor - 2);
            }
            return true;
        }
        if ((edge & (kBtnR | kBtnCUp)) && s.list_cursor > 0) {
            if (s.list_cursor == 1) {
                play_nm_sfx(kSfxCancel);
                set_toast_locked(s, "FAVORITES IS BUILT-IN (PRESS A TO EDIT)");
                return true;
            }
            const int gidx = s.list_cursor - 2;
            if (gidx >= 0 && gidx < static_cast<int>(s.groups.size())) {
                play_nm_sfx(kSfxTab);
                enter_name_view_locked(s, true, gidx, s.groups[static_cast<size_t>(gidx)].name);
            }
            return true;
        }
        if ((edge & kBtnZ) && s.list_cursor > 0) {
            if (s.list_cursor == 1) {
                play_nm_sfx(kSfxCancel);
                set_toast_locked(s, "FAVORITES CANNOT BE DELETED");
                return true;
            }
            s.confirm_delete = true;
            play_nm_sfx(kSfxCursor);
            return true;
        }
        if (edge & kBtnB) {
            play_nm_sfx(kSfxCancel);
            should_rebuild = s.dirty;
            s.open = false;
            s.dirty = false;
        }
    }
    if (should_rebuild) {
        native::roster_rebuild_packs();
    }
    return true;
}

}  // namespace native

namespace career_ui {

void groups_ui_collect(Canvas& c) {
    auto& s = ui();
    std::lock_guard<std::mutex> lk(s.mu);
    if (!s.open) return;

    if (s.view == VIEW_LIST) {
        draw_list_view(c, s);
    } else if (s.view == VIEW_MEMBERS) {
        draw_members_view(c, s);
    } else {
        draw_name_view(c, s);
    }
    draw_toast(c, s);
}

}  // namespace career_ui
