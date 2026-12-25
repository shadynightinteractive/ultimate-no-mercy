// native_variants.cpp -- native wrestler family & variant manager migrated from mod/src/variants.c.
//
// Handles family-based Superstar Select grouping, Type arrow cycling, Random pick delegation,
// hidden-variant filtering, same-person checks, and the family variant counter overlay.
//
// Terms used below: a "family" is a group of roster entries for one wrestler across games;
// each family entry (a "variant") packs a wrestler id in its low 16 bits and a look (costume
// 0..3) in bits 16-17. A member is "live" when it is switched on in the roster and not hidden.
// Layout: family queries -> select-screen logic -> mod-callable exports -> native:: wrappers.
#include "native_variants.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <variant>

#include "librecomp/helpers.hpp"
#include "librecomp/mods.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_log.h"
#include "nm_views.h"
#include "native_draw.h"
#include "native_roster.h"

int arcade_family_of_native(uint32_t id);
int arcade_person_of_native(uint32_t id);
int arcade_family_size_native(int f);
uint32_t arcade_family_variant_native(int f, int k);
uint32_t arcade_family_slot_native(int f);
int arcade_family_rest_native(uint32_t id);
uint32_t arcade_hidden_of_native(uint32_t id);
void arcade_family_text_native(const char* text);

extern "C" {
void func_80036110(uint8_t* rdram, recomp_context* ctx);
}

namespace native { bool bigshow_is_on(); }

namespace {

constexpr u16 BIG_SHOW       = 0x0201u;
constexpr s16 DEF_KIND_BOX   = 0x41F;
constexpr u32 GT_PLAIN       = 0x0001u;
constexpr int FN_SLOTS       = 8;

static_assert(nm::view::MenuRowView::kStride == nm::consts::RecordSize::kMenuRow);

// Addresses handed over by the mod: debug counters, the guest text slots used for the
// family counter, and (unused here) mod-side function addresses.
struct VariantsShare {
    u32 dbg_rows_addr;
    u32 dbg_random_addr;
    u32 dbg_landed_addr;
    u32 fn_text_addr;  // 8 x 16 bytes in RDRAM for draw_gtext_guest
    u32 fn_bigshow_is_on;
    u32 fn_roster_id_on;
    u32 fn_roster_id_removed;
    u32 fn_roster_pages_from_file;
    u32 fn_roster_page_box;
};

VariantsShare g_sh{};
bool g_sh_ready = false;
nm::RemovalLog g_log;

// True when the address lies inside the game's RDRAM window.
inline bool game_ptr(u32 p) { return p >= nm::consts::Memory::kRdramMin && p < nm::consts::Memory::kReadableEnd; }
inline bool is_mod_ptr(u32 a) { return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd; }

// Reads a mod config value as u32, accepting u32 / double / bool storage; `fallback` if unset.
u32 config_u32(const char* key, u32 fallback) {
    const recomp::config::ConfigValueVariant v = recomp::mods::get_mod_config_value("nomercy_arcade", key);
    if (const uint32_t* u = std::get_if<uint32_t>(&v)) return *u;
    if (const double* d = std::get_if<double>(&v)) return static_cast<u32>(static_cast<s32>(*d));
    if (const bool* b = std::get_if<bool>(&v)) return *b ? 1u : 0u;
    return fallback;
}

// 1 when the Big Show roster switch is on.
int call_bigshow_is_on() {
    return native::bigshow_is_on() ? 1 : 0;
}

// 1 when roster id `id` is currently switched on.
int call_roster_id_on(u32 id) {
    return native::roster_id_on(id);
}

// 1 when roster id `id` has been removed from the roster.
int call_roster_id_removed(u32 id) {
    return native::roster_id_removed(id);
}

// 1 when the select pages were loaded from a saved page file.
int call_roster_pages_from_file() {
    return native::roster_pages_from_file();
}

// Address of box `i` on roster select page `p`.
u32 call_roster_page_box(u32 p, s32 i) {
    return static_cast<u32>(native::roster_page_box(p, i));
}

// Next value from the game's own random number generator.
s32 call_game_rand() {
    return native::math_next_random();
}

// Family log builder ("[families] ...")
char g_fl_line[200];
int g_fl_len = 0;

// Appends a string to the pending family log line (truncated at the buffer size).
void fl_s(const char* s) {
    while (*s && g_fl_len < static_cast<int>(sizeof(g_fl_line)) - 1) g_fl_line[g_fl_len++] = *s++;
    g_fl_line[g_fl_len] = '\0';
}

// Appends a wrestler id to the log line as "@XXXX" (four hex digits).
void fl_who(u32 id) {
    char h[6] = {'@', 0, 0, 0, 0, 0};
    for (int i = 0; i < 4; i++) {
        const u32 d = (id >> (12 - 4 * i)) & 15u;
        h[1 + i] = static_cast<char>(d < 10u ? '0' + d : 'A' + d - 10u);
    }
    fl_s(h);
}

// Appends a signed decimal number to the log line.
void fl_num(s32 v) {
    char b[12];
    int n = 0;
    u32 u = v < 0 ? static_cast<u32>(-v) : static_cast<u32>(v);
    do { b[n++] = static_cast<char>('0' + u % 10u); u /= 10u; } while (u && n < 11);
    if (v < 0) fl_s("-");
    while (n) { char c[2] = {b[--n], '\0'}; fl_s(c); }
}

// Appends a 16-bit value to the log line as four hex digits.
void fl_hex(u32 v) {
    char h[5];
    for (int i = 0; i < 4; i++) {
        const u32 d = (v >> (12 - 4 * i)) & 15u;
        h[i] = static_cast<char>(d < 10u ? '0' + d : 'A' + d - 10u);
    }
    h[4] = '\0';
    fl_s(h);
}

// Sends the pending log line to the host family log and clears it.
void fl_say() {
    arcade_family_text_native(g_fl_line);
    g_fl_len = 0;
    g_fl_line[0] = '\0';
}

// Family index of a wrestler id (valid ids are 1..0xFFF), or -1 if it has no family.
inline int fam_of(u16 id) { return (id && id < 0x1000u) ? arcade_family_of_native(id) : -1; }
// Wrestler id held in a family variant entry.
inline u16 var_id(u32 v) { return static_cast<u16>(v & 0xFFFFu); }
// Look (costume 0..3) held in a family variant entry.
inline int var_look(u32 v) { return static_cast<int>((v >> 16) & 3u); }

// 1 when every one of the wrestler's four looks is hidden (hidden mask 0xF).
int variant_wrestler_hidden_impl(u16 id) {
    return (id && id < 0x1000u && arcade_hidden_of_native(id) == 0xFu) ? 1 : 0;
}

// 1 when any wrestler has any look hidden; computed once and cached.
int variants_any_hidden_impl() {
    static int any = -1;
    if (any < 0) {
        any = 0;
        for (u32 id = 1; id < 0x1000u && !any; id++) any = arcade_hidden_of_native(id) != 0u ? 1 : 0;
    }
    return any;
}

// 1 when a wrestler is live: switched on in the roster and not fully hidden. Big Show also
// needs his own switch.
int member_on(u16 id) {
    if (id == BIG_SHOW && !call_bigshow_is_on()) return 0;
    return (!variant_wrestler_hidden_impl(id) && call_roster_id_on(id)) ? 1 : 0;
}

// Wrestler whose select box the family is listed under (0 for Big Show when he is off).
u16 fam_listed_head(int f) {
    const u16 h = static_cast<u16>(arcade_family_slot_native(f));
    return (h == BIG_SHOW && !call_bigshow_is_on()) ? 0u : h;
}

// First live member of a family in family order, or 0 if nobody in it is live.
u16 fam_head(int f) {
    for (int k = 0, n = arcade_family_size_native(f); k < n; k++) {
        const u16 id = var_id(arcade_family_variant_native(f, k));
        if (member_on(id)) return id;
    }
    return 0u;
}

// Counts the distinct live wrestlers of a family; if `out` is given, also writes the j-th.
int fam_wrestlers(int f, int j, u16* out) {
    int m = 0;
    for (int k = 0, n = arcade_family_size_native(f); k < n; k++) {
        const u16 id = var_id(arcade_family_variant_native(f, k));
        int seen = 0;
        for (int q = 0; q < k && !seen; q++) seen = var_id(arcade_family_variant_native(f, q)) == id ? 1 : 0;
        if (seen || !member_on(id)) continue;
        if (m == j && out) *out = id;
        m++;
    }
    return m;
}

// 1 when the family's listed box still exists on pages loaded from file, i.e. its listed
// head is live, removed or hidden.
int slot_kept(int f) {
    const u16 s = fam_listed_head(f);
    if (!s || !call_roster_pages_from_file()) return 0;
    return (member_on(s) || call_roster_id_removed(s) || variant_wrestler_hidden_impl(s)) ? 1 : 0;
}

u8 g_heir_said[0x1000 / 8]{};

// When `id` heads a family's box but is not live himself, returns the family member who
// takes over that box (0 if none or not applicable). Logs the hand-over once per wrestler.
u16 variant_slot_heir_impl(u16 id) {
    const int f = fam_of(id);
    if (f < 0 || fam_listed_head(f) != id || member_on(id) || !slot_kept(f)) return 0u;
    const u16 e = fam_head(f);
    if (e && e != id && !(g_heir_said[id >> 3] & (1u << (id & 7)))) {
        g_heir_said[id >> 3] |= static_cast<u8>(1u << (id & 7));
        fl_s("pages: "); fl_who(id); fl_s(call_roster_id_removed(id) ? " is removed" : " is hidden");
        fl_s(": his family's box stays where his was, headed by "); fl_who(e); fl_say();
    }
    return e != id ? e : 0u;
}

// The wrestler listed as head of `id`'s family, or 0 if `id` is that head or has no family.
u16 variant_listed_base_impl(u16 id) {
    const int f = fam_of(id);
    if (f < 0) return 0u;
    const u16 h = fam_listed_head(f);
    return (h && h != id) ? h : 0u;
}

// Called when a family's listed head is removed from the roster: logs whether the family
// keeps his box under its next live member. Returns 1 if `base` headed a family.
int variants_removed_with_impl(u16 base) {
    const int f = fam_of(base);
    if (f < 0 || fam_listed_head(f) != base) return 0;
    const u16 e = fam_head(f);
    g_log.s("variants: "); g_log.who(base);
    if (e) {
        g_log.s(" heads a family: it stays, in his box, headed by "); g_log.who(e); g_log.s(" (the next of it in play)");
    } else {
        g_log.s(" heads a family with nobody else in play: no box");
    }
    g_log.say();
    return 1;
}

// For a live family member who is not the family's live head, returns that head (the
// wrestler whose box he shares); otherwise 0.
u32 variant_base_of_impl(u16 id) {
    const int f = fam_of(id);
    if (f < 0 || !member_on(id)) return 0u;
    const u16 h = fam_head(f);
    return (h && h != id) ? static_cast<u32>(h) : 0u;
}

// Number of distinct live wrestlers in `id`'s family, or 0 if there is only one.
int variant_family_n_impl(u16 id) {
    const int f = fam_of(id);
    if (f < 0 || !member_on(id)) return 0;
    const int n = fam_wrestlers(f, -1, nullptr);
    return n > 1 ? n : 0;
}

// The j-th distinct live wrestler of `id`'s family (`id` itself when there is none).
u16 variant_family_at_impl(u16 id, int j) {
    u16 out = id;
    const int f = fam_of(id);
    if (f >= 0) fam_wrestlers(f, j, &out);
    return out;
}

// 1 when the wrestler gets no select box of his own: a non-head member without an own-box
// family, or the live head standing in a kept box that belongs to an absent listed head.
int variant_hidden_impl(u16 id) {
    if (variant_base_of_impl(id)) return arcade_family_rest_native(id) < 0 ? 1 : 0;
    const int f = fam_of(id);
    if (f < 0 || !member_on(id)) return 0;
    const u16 s = fam_listed_head(f);
    return (s && s != id && !member_on(s) && slot_kept(f) && fam_head(f) == id) ? 1 : 0;
}

// 1 when two ids are the same wrestler or share the same live family head.
int variant_same_man_impl(u16 a, u16 b) {
    if (a == b) return 1;
    const u16 ba = static_cast<u16>(variant_base_of_impl(a));
    const u16 bb = static_cast<u16>(variant_base_of_impl(b));
    return (ba ? ba : a) == (bb ? bb : b) ? 1 : 0;
}

// 1 when two ids (low 12 bits) are the same man, by family or by the person table.
int same_person_impl(u16 a, u16 b) {
    a &= 0x0FFFu; b &= 0x0FFFu;
    if (!a || !b) return 0;
    if (a == b || variant_same_man_impl(a, b)) return 1;
    const int pa = arcade_person_of_native(a);
    return (pa >= 0 && pa == arcade_person_of_native(b)) ? 1 : 0;
}

// Number of live variant entries (id + look pairs) in a family.
int live_n(int f) {
    int m = 0;
    for (int k = 0, n = arcade_family_size_native(f); k < n; k++)
        m += member_on(var_id(arcade_family_variant_native(f, k)));
    return m;
}

// The j-th live variant entry of a family (0 if out of range).
u32 live_at(int f, int j) {
    for (int k = 0, n = arcade_family_size_native(f); k < n; k++) {
        const u32 v = arcade_family_variant_native(f, k);
        if (member_on(var_id(v)) && j-- == 0) return v;
    }
    return 0u;
}

// Family the Type arrows cycle through for `id`, or -1 for plain costume cycling. A family
// made of exactly this wrestler's own four looks in order also counts as plain.
int sel_family(u16 id) {
    const int f = fam_of(id);
    if (f < 0 || !member_on(id)) return -1;
    const int n = live_n(f);
    if (n != 4) return f;
    for (int j = 0; j < 4; j++) {
        const u32 v = live_at(f, j);
        if (var_id(v) != id || var_look(v) != j) return f;
    }
    return -1;
}

// Number of family entries that belong to `id` (his weight in random picks); 4 without a
// family.
int member_n(u16 id) {
    const int f = fam_of(id);
    if (f < 0 || variant_family_n_impl(id) == 0) return 4;
    int m = 0;
    for (int k = 0, n = arcade_family_size_native(f); k < n; k++)
        m += (var_id(arcade_family_variant_native(f, k)) == id) ? 1 : 0;
    return m;
}

// Picks a family member for a random selection, weighting each wrestler by his number of
// variant entries. `r` is the random value.
u16 variant_pick_member_impl(u16 id, u32 r) {
    const int n = variant_family_n_impl(id);
    if (!n) return id;
    int total = 0;
    for (int i = 0; i < n; i++) total += member_n(variant_family_at_impl(id, i));
    int q = static_cast<int>(r % static_cast<u32>(total));
    for (int i = 0; i < n; i++) {
        const u16 m = variant_family_at_impl(id, i);
        q -= member_n(m);
        if (q < 0) return m;
    }
    return variant_family_at_impl(id, 0);
}

// 1 when look `c` of wrestler `id` is already among the 50 picks. Under the select rule bit
// 0x80 a wrestler may only be picked once, so any look counts.
int taken(u16 id, int c) {
    if (static_cast<u32>(c) >= 4u) return 0;
    const int once = (static_cast<u32>(static_cast<s32>(nm::select_state())) & 0x80u) != 0u;
    for (u32 i = 0; i < 50u; i++) {
        const u32 p = nm::addr::select_picks + 12u * i;
        if (static_cast<u16>(nm::ref<u16>(p)) != id) continue;
        if (static_cast<u32>(static_cast<u8>(nm::ref<u8>(p + 2u))) == static_cast<u32>(c) || once) return 1;
    }
    return 0;
}

// First look of `id` that is not yet taken (limited to his family entries when he is in a
// family), or -1 if all are taken.
int first_free(u16 id) {
    const int f = sel_family(id);
    if (f < 0) {
        for (int c = 0; c < 4; c++) if (!taken(id, c)) return c;
        return -1;
    }
    for (int j = 0, n = live_n(f); j < n; j++) {
        const u32 v = live_at(f, j);
        if (var_id(v) == id && !taken(id, var_look(v))) return var_look(v);
    }
    return -1;
}

// Index of the live family entry matching wrestler `id` and look `c`, or -1.
int live_index(int f, u16 id, int c) {
    for (int j = 0, n = live_n(f); j < n; j++) {
        const u32 v = live_at(f, j);
        if (var_id(v) == id && var_look(v) == c) return j;
    }
    return -1;
}

// Logs which family variant the select screen just landed on.
void say_variant(int f, int j, int n, u32 v) {
    fl_s("select: family of "); fl_who(fam_head(f)); fl_s(", variant "); fl_num(j + 1); fl_s(" of "); fl_num(n);
    fl_s(": "); fl_who(var_id(v)); fl_s(" variant "); fl_num(var_look(v) + 1); fl_say();
}

u32 g_sel_items = 0u;
u16 g_cur_owner = 0u;

// Wrestler id the roster page lists for a select row's box (first nine rows only), else 0.
u16 box_owner(u32 row) {
    if (!game_ptr(g_sel_items) || row < g_sel_items) return 0u;
    const u32 i = (row - g_sel_items) / nm::view::MenuRowView::kStride;
    return i < 9u ? static_cast<u16>(nm::ref<u16>(call_roster_page_box(static_cast<u32>(static_cast<s16>(nm::select_shown_page())), static_cast<s32>(i)))) : 0u;
}

// Which select box shows a wrestler in a given look: his own when his own-box family holds
// that look, otherwise his family head's box (or his own if he has no head).
u16 variant_box_for_impl(u16 id, int look) {
    const u16 b = static_cast<u16>(variant_base_of_impl(id));
    if (b && look >= 0) {
        const int r = arcade_family_rest_native(id);
        if (r >= 0 && live_index(r, id, look & 3) >= 0) return id;
    }
    return b ? b : id;
}

// Family to cycle through for a box row: the wrestler's own-box family when the row is his
// own box, otherwise the family from sel_family.
int box_family(u16 id, u32 row) {
    if (box_owner(row) == id && variant_base_of_impl(id)) {
        const int r = arcade_family_rest_native(id);
        if (r >= 0) return r;
    }
    return sel_family(id);
}

// Handles a press of the Type arrows on a select box. Without a family this steps to the
// next free costume (wrapping 0..3); with one it steps to the next untaken family variant,
// swapping the row's wrestler (and reloading the model, with a sound) when it changes.
// Returns the look to show.
s32 sel_type_step_impl(u32 id, s32 c, s32 dir, u32 row) {
    const int f = box_family(static_cast<u16>(id), row);
    if (f < 0) {
        if (first_free(static_cast<u16>(id)) < 0) return c;
        for (int s = c + dir;; s += dir) {
            if (s > 3) s = 0;
            if (s < 0) s = 3;
            if (s == c) return c;
            if (!taken(static_cast<u16>(id), s)) return s;
        }
    }
    const int total = live_n(f);
    int at = live_index(f, static_cast<u16>(id), c & 3);
    if (at < 0) {
        for (int j = 0; j < total && at < 0; j++)
            if (var_id(live_at(f, j)) == static_cast<u16>(id)) at = j;
    }
    if (at < 0) at = 0;
    for (int s = 1; s < total; s++) {
        const int q = ((at + dir * s) % total + total) % total;
        const u32 v = live_at(f, q);
        const u16 m = var_id(v);
        const int mc = var_look(v);
        if (taken(m, mc)) continue;
        if (m != static_cast<u16>(id)) {
            nm::view::MenuRowView(row).kind_data() = m;
            nm::sel_model_wait() = 0;
            nm::menu_sound() = 0x401;
        }
        say_variant(f, q, total, v);
        return mc;
    }
    return c;
}

u16 g_rnd_want = 0u;
int g_rnd_page = -1, g_rnd_box = 0, g_rnd_wait = 0;

// After Random lands on a wrestler with a family, chooses one family member at random and
// remembers it; the select frame applies it once the cursor reaches that box (90 frames).
void variant_random_pick_impl(u32 id, u32 page) {
    g_rnd_page = -1;
    if (variant_base_of_impl(static_cast<u16>(id)) && arcade_family_rest_native(id) >= 0) return;
    const int n = variant_family_n_impl(static_cast<u16>(id));
    if (!n) return;
    g_rnd_want = variant_family_at_impl(static_cast<u16>(id), static_cast<int>(static_cast<u32>(call_game_rand()) % static_cast<u32>(n)));
    g_rnd_page = static_cast<int>(page);
    g_rnd_box = static_cast<s16>(nm::select_cursor());
    g_rnd_wait = 90;
}

char g_fn_text[FN_SLOTS][16]{};
u32 g_fn_used[FN_SLOTS]{};
u32 g_fn_tick = 0u;

// Returns the guest address of a 16-byte text slot holding `want`, reusing a slot with the
// same text or else the oldest slot that is empty or unused for over 120 ticks.
u32 fn_slot_addr(const char* want) {
    if (!g_sh_ready || !is_mod_ptr(g_sh.fn_text_addr)) return 0u;
    int old = -1;
    for (int i = 0; i < FN_SLOTS; i++) {
        if (g_fn_text[i][0] && std::strcmp(want, g_fn_text[i]) == 0) {
            g_fn_used[i] = g_fn_tick;
            return g_sh.fn_text_addr + static_cast<u32>(i) * 16u;
        }
        if ((!g_fn_text[i][0] || g_fn_tick - g_fn_used[i] > 120u) && (old < 0 || g_fn_used[i] < g_fn_used[old])) old = i;
    }
    if (old < 0) return 0u;
    const u32 dst = g_sh.fn_text_addr + static_cast<u32>(old) * 16u;
    const P<u8> dst_p = nm::ptr<u8>(dst);
    int k = 0;
    for (; want[k] && k < 15; k++) {
        g_fn_text[old][k] = want[k];
        dst_p[k] = static_cast<u8>(want[k]);
    }
    g_fn_text[old][k] = '\0';
    dst_p[k] = 0u;
    g_fn_used[old] = g_fn_tick;
    return dst;
}

// Draws the "N / M" family variant counter beside the cursor's select box, when the box is
// in a family and the family_number option is on.
void family_number(u32 items, s32 cur) {
    char fam_number_text[16];
    g_fn_tick++;
    static int on = -1;
    if (on < 0) on = config_u32("family_number", 1u) != 0u ? 1 : 0;
    if (!on || cur < 0 || cur >= 9) return;
    const nm::view::MenuRowView row = nm::view::MenuRowView(items)[cur];
    const nm::view::MenuRowDefView def(row.def());
    const s32 c = static_cast<s16>(nm::select_costume());
    if (!game_ptr(def.addr()) || static_cast<s16>(def.action()) != DEF_KIND_BOX || c < 0) return;
    const u16 id = row.kind_data();
    const int f = box_family(id, row.addr());
    if (f < 0) return;
    const int j = live_index(f, id, c & 3), n = live_n(f);
    if (j < 0) return;
    int k = 0;
    char b[12];
    int m = 0;
    for (int v = j + 1; v; v /= 10) b[m++] = static_cast<char>('0' + v % 10);
    while (m) fam_number_text[k++] = b[--m];
    fam_number_text[k++] = ' '; fam_number_text[k++] = '/'; fam_number_text[k++] = ' ';
    for (int v = n; v; v /= 10) b[m++] = static_cast<char>('0' + v % 10);
    while (m && k < static_cast<int>(sizeof(fam_number_text)) - 1) fam_number_text[k++] = b[--m];
    fam_number_text[k] = '\0';
    const u32 addr = fn_slot_addr(fam_number_text);
    if (addr) native::draw_gtext_guest(addr, GT_PLAIN, 366, 199, 0xF0E8D0FFu);
}

// QA aid (qa_variant bit 16): logs the look/id/kind words of 48 select rows whenever the
// cursor's wrestler or look changes.
void variants_qa_probe(u32 items, s32 cur) {
    static int on = -1;
    static s32 last = -2;
    if (on < 0) on = (static_cast<int>(config_u32("qa_variant", 0u)) & 16) != 0 ? 1 : 0;
    if (!on) return;
    const nm::view::MenuRowView rows(items);
    const s32 now = static_cast<s16>(nm::select_costume()) | (static_cast<s32>(static_cast<u16>(rows[cur & 15].kind_data())) << 8);
    if (now == last) return;
    last = now;
    for (int i = 0; i < 48; i++) {
        const nm::view::MenuRowView row = rows[i];
        const nm::view::MenuRowDefView def(row.def());
        if (!(i & 3)) { fl_s("probe look "); fl_num(static_cast<s16>(nm::select_costume())); fl_s(" rows "); fl_num(i); fl_s(":"); }
        fl_s(" "); fl_hex(static_cast<u16>(row.label())); fl_s("/"); fl_hex(static_cast<u16>(row.kind_data())); fl_s("/");
        fl_hex(game_ptr(def.addr()) ? static_cast<u32>(static_cast<u16>(static_cast<s16>(def.action()))) : 0xFFFFu); fl_s("/");
        fl_hex(static_cast<u16>(row.alpha_unlit_u16()));
        if ((i & 3) == 3) fl_say();
    }
}

// Per-frame select-screen service. `rec` is the page record holding the row array and cursor.
void variant_select_frame_impl(u32 rec) {
    const nm::view::MenuScreenView scr(rec);
    const nm::view::MenuRowView rows(scr.rows());
    const u32 items = rows.addr();
    if (!game_ptr(items)) return;
    g_sel_items = items;
    const s32 cur = static_cast<s16>(scr.cursor());
    g_cur_owner = (cur >= 0 && cur < 9) ? box_owner(rows[cur].addr()) : 0u;
    // Boxes the cursor is not on show the family head rather than a previously chosen member.
    for (s32 i = 0; i < 9; i++) {
        const nm::view::MenuRowView row = rows[i];
        const nm::view::MenuRowDefView def(row.def());
        if (!game_ptr(def.addr()) || static_cast<s16>(def.action()) != DEF_KIND_BOX) continue;
        const u16 rid = row.kind_data();
        u16 b = static_cast<u16>(variant_base_of_impl(rid));
        if (b && box_owner(row.addr()) == rid && arcade_family_rest_native(rid) >= 0) b = 0u;
        if (b && i != cur) {
            row.kind_data() = b;
            if (g_sh_ready) nm::ref<u32>(g_sh.dbg_rows_addr) += 1u;
        }
    }
    // Cursor box: if the shown wrestler/look is not a live family entry, land on the first
    // untaken one.
    if (cur >= 0 && cur < 9) {
        const nm::view::MenuRowView row = rows[cur];
        const nm::view::MenuRowDefView def(row.def());
        const s32 c = static_cast<s16>(nm::select_costume());
        if (game_ptr(def.addr()) && static_cast<s16>(def.action()) == DEF_KIND_BOX && c >= 0) {
            const u16 id = row.kind_data();
            const int f = box_family(id, row.addr());
            if (f >= 0 && live_index(f, id, c & 3) < 0) {
                for (int j = 0, n = live_n(f); j < n; j++) {
                    const u32 v = live_at(f, j);
                    if (taken(var_id(v), var_look(v))) continue;
                    row.kind_data() = var_id(v);
                    nm::select_costume() = static_cast<s16>(var_look(v));
                    row.label() = static_cast<u16>((static_cast<u16>(row.label()) & ~3u) | static_cast<u32>(var_look(v)));
                    nm::sel_model_wait() = 0;
                    if (g_sh_ready) nm::ref<u32>(g_sh.dbg_landed_addr) += 1u;
                    say_variant(f, j, n, v);
                    break;
                }
            }
        }
    }
    // QA probe, family counter, then any pending random family pick for this page and box.
    variants_qa_probe(items, cur);
    family_number(items, cur);
    if (g_rnd_page < 0) return;
    if (--g_rnd_wait < 0) { g_rnd_page = -1; return; }
    if (static_cast<s16>(nm::select_shown_page()) != g_rnd_page || cur != g_rnd_box) return;
    const nm::view::MenuRowView row = rows[cur];
    const u16 id = row.kind_data();
    if (id != g_rnd_want && variant_same_man_impl(id, g_rnd_want)) {
        const int c = first_free(g_rnd_want);
        if (c >= 0) {
            row.kind_data() = g_rnd_want;
            nm::select_costume() = static_cast<s16>(c);
            nm::sel_model_wait() = 0;
            if (g_sh_ready) nm::ref<u32>(g_sh.dbg_random_addr) += 1u;
        }
    }
    g_rnd_page = -1;
}

// Returns the look to display for `id`: `look` itself unless it is hidden, in which case the
// first look that is not hidden.
int variant_shown_look_impl(u16 id, int look) {
    const u32 h = (id && id < 0x1000u) ? arcade_hidden_of_native(id) : 0u;
    if (!(h & (1u << (look & 3)))) return look;
    for (int c = 0; c < 4; c++) if (!(h & (1u << c))) return c;
    return look;
}

// ---- Mod-callable exports ----

// Export: receives the mod's shared address block and marks this module ready.
void var_bind_impl(const u32* sp) {
    g_sh.dbg_rows_addr             = sp[0];
    g_sh.dbg_random_addr           = sp[1];
    g_sh.dbg_landed_addr           = sp[2];
    g_sh.fn_text_addr              = sp[3];
    g_sh.fn_bigshow_is_on          = sp[4];
    g_sh.fn_roster_id_on           = sp[5];
    g_sh.fn_roster_id_removed      = sp[6];
    g_sh.fn_roster_pages_from_file = sp[7];
    g_sh.fn_roster_page_box        = sp[8];
    g_sh_ready = true;
}

// The exports below bind RDRAM, call the matching *_impl with the unpacked arguments,
// and return its result to the mod.
// Export: is the wrestler fully hidden?
void exp_var_wrestler_hidden(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 r = variant_wrestler_hidden_impl(static_cast<u16>(_arg<0, u32>(rdram, ctx)));
    _return<s32>(ctx, r);
}
// Export: are any wrestlers or looks hidden at all?
void exp_var_any_hidden(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 r = variants_any_hidden_impl();
    _return<s32>(ctx, r);
}
// Export: who inherits an absent head's select box.
void exp_var_slot_heir(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const u32 r = variant_slot_heir_impl(static_cast<u16>(_arg<0, u32>(rdram, ctx)));
    _return<u32>(ctx, r);
}
// Export: listed head of the wrestler's family.
void exp_var_listed_base(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const u32 r = variant_listed_base_impl(static_cast<u16>(_arg<0, u32>(rdram, ctx)));
    _return<u32>(ctx, r);
}
// Export: report removal of a family's listed head.
void exp_var_removed_with(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 r = variants_removed_with_impl(static_cast<u16>(_arg<0, u32>(rdram, ctx)));
    _return<s32>(ctx, r);
}
// Export: live family head a member is shown under.
void exp_var_base_of(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const u32 r = variant_base_of_impl(static_cast<u16>(_arg<0, u32>(rdram, ctx)));
    _return<u32>(ctx, r);
}
// Export: number of live wrestlers in the family.
void exp_var_family_n(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 r = variant_family_n_impl(static_cast<u16>(_arg<0, u32>(rdram, ctx)));
    _return<s32>(ctx, r);
}
// Export: j-th live wrestler of the family.
void exp_var_family_at(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const u32 r = variant_family_at_impl(static_cast<u16>(_arg<0, u32>(rdram, ctx)), _arg<1, s32>(rdram, ctx));
    _return<u32>(ctx, r);
}
// Export: does the wrestler lack a select box of his own?
void exp_var_hidden(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 r = variant_hidden_impl(static_cast<u16>(_arg<0, u32>(rdram, ctx)));
    _return<s32>(ctx, r);
}
// Export: are two ids the same person?
void exp_var_same_person(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 r = same_person_impl(static_cast<u16>(_arg<0, u32>(rdram, ctx)), static_cast<u16>(_arg<1, u32>(rdram, ctx)));
    _return<s32>(ctx, r);
}
// Export: are two ids the same man by family?
void exp_var_same_man(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 r = variant_same_man_impl(static_cast<u16>(_arg<0, u32>(rdram, ctx)), static_cast<u16>(_arg<1, u32>(rdram, ctx)));
    _return<s32>(ctx, r);
}
// Export: weighted random family member.
void exp_var_pick_member(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const u32 r = variant_pick_member_impl(static_cast<u16>(_arg<0, u32>(rdram, ctx)), _arg<1, u32>(rdram, ctx));
    _return<u32>(ctx, r);
}
// Export: wrestler id of the box the cursor is on (as recorded by the last select frame).
void exp_var_cursor_box(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<u32>(ctx, g_cur_owner);
}
// Export: which box shows a wrestler in a given look.
void exp_var_box_for(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const u32 r = variant_box_for_impl(static_cast<u16>(_arg<0, u32>(rdram, ctx)), _arg<1, s32>(rdram, ctx));
    _return<u32>(ctx, r);
}
// Export: Type arrow step on a select box.
void exp_var_sel_type_step(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 r = sel_type_step_impl(_arg<0, u32>(rdram, ctx), _arg<1, s32>(rdram, ctx), _arg<2, s32>(rdram, ctx), _arg<3, u32>(rdram, ctx));
    _return<s32>(ctx, r);
}
// Export: remember a random family pick.
void exp_var_random_pick(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    variant_random_pick_impl(_arg<0, u32>(rdram, ctx), _arg<1, u32>(rdram, ctx));
}
// Export: per-frame select-screen service.
void exp_var_select_frame(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    variant_select_frame_impl(_arg<0, u32>(rdram, ctx));
}
// Export: look to display when the wanted one is hidden.
void exp_var_shown_look(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 r = variant_shown_look_impl(static_cast<u16>(_arg<0, u32>(rdram, ctx)), _arg<1, s32>(rdram, ctx));
    _return<s32>(ctx, r);
}

}  // namespace

namespace native {

void bind_var_share(const unsigned int* ptrs) {
    var_bind_impl(ptrs);
}

// Direct C++ entry points forwarding to the *_impl functions.
// Is the wrestler fully hidden?
int variant_wrestler_hidden(uint16_t id) {
    return variant_wrestler_hidden_impl(id);
}

// Are any wrestlers or looks hidden at all?
int variants_any_hidden() {
    return variants_any_hidden_impl();
}

// Who inherits an absent head's select box.
uint16_t variant_slot_heir(uint16_t id) {
    return variant_slot_heir_impl(id);
}

// Does the wrestler lack a select box of his own?
int variant_hidden(uint16_t id) {
    return variant_hidden_impl(id);
}

// Report removal of a family's listed head.
int variants_removed_with(uint16_t base) {
    return variants_removed_with_impl(base);
}

// Live family head a member is shown under.
uint32_t variant_base_of(uint16_t id) {
    return variant_base_of_impl(id);
}

// Are two ids the same person?
int same_person(uint16_t a, uint16_t b) {
    return same_person_impl(a, b);
}

// Are two ids the same man by family?
int variant_same_man(uint16_t a, uint16_t b) {
    return variant_same_man_impl(a, b);
}

// Number of live wrestlers in the family.
int variant_family_n(uint16_t id) {
    return variant_family_n_impl(id);
}

// j-th live wrestler of the family.
uint16_t variant_family_at(uint16_t id, int j) {
    return variant_family_at_impl(id, j);
}

// Weighted random family member for random value `r_val`.
uint16_t variant_pick_member(uint16_t id, uint32_t r_val) {
    return variant_pick_member_impl(id, r_val);
}

// Look to display when the wanted one is hidden.
int variant_shown_look(uint16_t id, int look) {
    return variant_shown_look_impl(id, look);
}

// Remember a random family pick for the select frame to apply.
void variant_random_pick(uint32_t id, uint32_t page) {
    variant_random_pick_impl(id, page);
}

// Type arrow step on a select box; returns the look to show.
int32_t sel_type_step(uint32_t id, int32_t c, int32_t dir, uint32_t row) {
    return sel_type_step_impl(id, c, dir, row);
}

// Per-frame select-screen service.
void variant_select_frame_direct(uint32_t rec) {
    variant_select_frame_impl(rec);
}

// Which box shows a wrestler in a given look.
uint16_t variant_box_for_direct(uint16_t id, int look) {
    return variant_box_for_impl(id, look);
}

// Wrestler id of the box the cursor is on.
uint16_t variant_cursor_box_direct() {
    return g_cur_owner;
}

}  // namespace native

// Registers every variant export with the recomp runtime.
void arcade_variants_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_var_wrestler_hidden", exp_var_wrestler_hidden);
    recomp::overlays::register_base_export("recomp_arcade_var_any_hidden", exp_var_any_hidden);
    recomp::overlays::register_base_export("recomp_arcade_var_slot_heir", exp_var_slot_heir);
    recomp::overlays::register_base_export("recomp_arcade_var_listed_base", exp_var_listed_base);
    recomp::overlays::register_base_export("recomp_arcade_var_removed_with", exp_var_removed_with);
    recomp::overlays::register_base_export("recomp_arcade_var_base_of", exp_var_base_of);
    recomp::overlays::register_base_export("recomp_arcade_var_family_n", exp_var_family_n);
    recomp::overlays::register_base_export("recomp_arcade_var_family_at", exp_var_family_at);
    recomp::overlays::register_base_export("recomp_arcade_var_hidden", exp_var_hidden);
    recomp::overlays::register_base_export("recomp_arcade_var_same_person", exp_var_same_person);
    recomp::overlays::register_base_export("recomp_arcade_var_same_man", exp_var_same_man);
    recomp::overlays::register_base_export("recomp_arcade_var_pick_member", exp_var_pick_member);
    recomp::overlays::register_base_export("recomp_arcade_var_cursor_box", exp_var_cursor_box);
    recomp::overlays::register_base_export("recomp_arcade_var_box_for", exp_var_box_for);
    recomp::overlays::register_base_export("recomp_arcade_var_sel_type_step", exp_var_sel_type_step);
    recomp::overlays::register_base_export("recomp_arcade_var_random_pick", exp_var_random_pick);
    recomp::overlays::register_base_export("recomp_arcade_var_select_frame", exp_var_select_frame);
    recomp::overlays::register_base_export("recomp_arcade_var_shown_look", exp_var_shown_look);
}
