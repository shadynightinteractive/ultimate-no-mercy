// nm_career_engine.cpp -- Career / Story Engine v2 (Wave 3).
#include "nm_career_engine.h"

#include <algorithm>
#include <cstdio>
#include <vector>

#include "nm_constants.h"
#include "nm_globals.h"
#include "nm_story_state.h"
#include "nm_views.h"
#include "native_save_store.h"
#include "nm_universe.h"
#include "nm_show_opening.h"
#include "native_logic_rumble.h"
#include "native_slots.h"
#include "native_story_rt.h"
#include "native_rom_direct.h"
#include "lifted_overrides.h"

std::string arcade_wrestlers_sid_for_id(uint16_t id);
uint16_t arcade_wrestlers_id_for_sid(const std::string& sid);
int32_t arcade_choice_venue_native(int32_t a);
const char* arcade_choice_comm_tag_native(int32_t choice);

namespace native {
void arena_choose_direct(int32_t a);
// (declared in native_slots.h)
}  // namespace native

namespace {

constexpr uint32_t kLegacyVars = 32u;
constexpr uint32_t kLegacyRoles = 8u;

inline bool is_mod_ptr(uint32_t a) {
    return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd;
}

std::string custom_slot_key(const std::string& story_id) {
    return "custom:" + story_id;
}

bool g_career_armed_survivor = false;
bool g_career_armed_lumberjack = false;

}  // namespace

namespace native {

int64_t career_var_get(uint32_t idx, uint32_t legacy_st_var_addr) {
    auto& rt = nm::state::story_rt();
    if (rt.active && idx < rt.vars.size()) {
        if (idx < kLegacyVars && is_mod_ptr(legacy_st_var_addr)) {
            return static_cast<int64_t>(static_cast<s32>(nm::ref<s32>(legacy_st_var_addr + 4u * idx)));
        }
        return rt.vars[idx];
    }
    if (idx < kLegacyVars && is_mod_ptr(legacy_st_var_addr)) {
        return static_cast<int64_t>(static_cast<s32>(nm::ref<s32>(legacy_st_var_addr + 4u * idx)));
    }
    return 0;
}

void career_var_set(uint32_t idx, int64_t val, uint32_t legacy_st_var_addr) {
    auto& rt = nm::state::story_rt();
    if (rt.active) {
        if (idx >= rt.vars.size()) rt.vars.resize(idx + 1u, 0);
        rt.vars[idx] = val;
    }
    if (idx < kLegacyVars && is_mod_ptr(legacy_st_var_addr)) {
        nm::ref<s32>(legacy_st_var_addr + 4u * idx) = static_cast<s32>(val);
    }
}

uint16_t career_role_get(uint32_t role_idx) {
    if (role_idx < kLegacyRoles) {
        return static_cast<uint16_t>(static_cast<u16>(nm::ptr<u16>(nm::addr::story_champion)[static_cast<s32>(role_idx)]) & 0x0FFFu);
    }
    const auto& rt = nm::state::story_rt();
    if (rt.active && role_idx < rt.roles.size()) {
        return static_cast<uint16_t>(rt.roles[role_idx] & 0x0FFFu);
    }
    return 0u;
}

uint8_t career_role_costume_get(uint32_t role_idx) {
    if (role_idx < kLegacyRoles) {
        return static_cast<uint8_t>(nm::ptr<u8>(nm::addr::story_cast_costumes)[static_cast<s32>(role_idx)]);
    }
    const auto& rt = nm::state::story_rt();
    if (rt.active && role_idx < rt.role_costumes.size()) {
        return rt.role_costumes[role_idx];
    }
    return 0u;
}

void career_role_set(uint32_t role_idx, uint16_t id, uint8_t costume) {
    auto& rt = nm::state::story_rt();
    if (rt.active) {
        if (role_idx >= rt.roles.size()) rt.roles.resize(role_idx + 1u, 0u);
        if (role_idx >= rt.role_costumes.size()) rt.role_costumes.resize(role_idx + 1u, 0u);
        rt.roles[role_idx] = id;
        rt.role_costumes[role_idx] = costume;
    }
    if (role_idx < kLegacyRoles) {
        nm::ptr<u16>(nm::addr::story_champion)[static_cast<s32>(role_idx)] = id;
        nm::ptr<u8>(nm::addr::story_cast_costumes)[static_cast<s32>(role_idx)] = costume;
    }
}

void career_role_copy(uint32_t dst_role, uint32_t src_role) {
    const uint16_t id = career_role_get(src_role);
    const uint8_t costume = career_role_costume_get(src_role);
    career_role_set(dst_role, id, costume);
}

void career_autosave_story_node(int node, uint32_t legacy_st_var_addr) {
    auto& rt = nm::state::story_rt();
    if (!rt.active || rt.story_id.empty() || node <= 0) return;
    rt.nodes_seen.insert(node);

    nm::save::StorySaveSlot slot;
    slot.slot_id = custom_slot_key(rt.story_id);
    slot.story_id = rt.story_id;
    slot.story_title = rt.title;
    slot.belt = static_cast<int>(rt.belt);
    slot.current_node = node;
    slot.retries_left = static_cast<int>(static_cast<u8>(nm::story_retries_used()));
    slot.money = std::max<int64_t>(static_cast<int64_t>(static_cast<s16>(nm::story_money())), save_store().money);
    slot.nodes_seen = rt.nodes_seen;

    const size_t nv = std::max<size_t>(rt.vars.size(), kLegacyVars);
    for (size_t i = 0; i < nv; i++) {
        const int64_t val = career_var_get(static_cast<uint32_t>(i), legacy_st_var_addr);
        if (i < rt.var_names.size() && !rt.var_names[i].empty()) {
            slot.vars[rt.var_names[i]] = val;
        } else if (i < rt.vars.size() || val != 0) {
            slot.vars["v" + std::to_string(i)] = val;
        }
    }
    const size_t nr = std::max<size_t>(rt.roles.size(), kLegacyRoles);
    for (size_t r = 0; r < nr; r++) {
        const uint16_t id = career_role_get(static_cast<uint32_t>(r));
        if (id == 0u) continue;
        slot.roles[static_cast<int>(r)] = arcade_wrestlers_sid_for_id(id);
        slot.role_costumes[static_cast<int>(r)] = static_cast<int>(career_role_costume_get(static_cast<uint32_t>(r)));
    }
    save_store_save_story_slot(slot, true);
}

bool career_has_story_save(const std::string& story_id) {
    if (story_id.empty()) return false;
    nm::save::StorySaveSlot tmp;
    return save_store_load_story_slot(custom_slot_key(story_id), tmp);
}

bool career_resume_story_state(const std::string& story_id, uint32_t legacy_st_var_addr, int* out_node) {
    auto& rt = nm::state::story_rt();
    if (!rt.active || story_id.empty()) return false;
    nm::save::StorySaveSlot slot;
    if (!save_store_load_story_slot(custom_slot_key(story_id), slot)) return false;
    if (slot.current_node < 1 || static_cast<size_t>(slot.current_node) > rt.nodes.size()) return false;

    // Restore variables by name first, falling back to v<idx>.
    for (size_t i = 0; i < rt.vars.size(); i++) {
        if (i < rt.var_names.size() && slot.vars.count(rt.var_names[i])) {
            career_var_set(static_cast<uint32_t>(i), slot.vars[rt.var_names[i]], legacy_st_var_addr);
        } else {
            const std::string key = "v" + std::to_string(i);
            if (slot.vars.count(key)) career_var_set(static_cast<uint32_t>(i), slot.vars[key], legacy_st_var_addr);
        }
    }
    // Restore cast roles by stable string ID.
    for (const auto& kv : slot.roles) {
        const uint16_t id = arcade_wrestlers_id_for_sid(kv.second);
        if (id == 0u) continue;
        const auto cit = slot.role_costumes.find(kv.first);
        const uint8_t cos = (cit != slot.role_costumes.end()) ? static_cast<uint8_t>(cit->second) : 0u;
        career_role_set(static_cast<uint32_t>(kv.first), id, cos);
    }
    rt.nodes_seen = slot.nodes_seen;
    nm::story_retries_used() = static_cast<u8>(slot.retries_left);
    nm::story_money() = static_cast<s16>(std::clamp<int64_t>(slot.money, 0, 32767));
    if (out_node) *out_node = slot.current_node;
    std::fprintf(stderr, "[career] resumed story '%s' at node %d (%zu seen)\n",
                 story_id.c_str(), slot.current_node, rt.nodes_seen.size());
    std::fflush(stderr);
    return true;
}

void career_clear_story_save(const std::string& story_id) {
    if (story_id.empty()) return;
    save_store_delete_story_slot(custom_slot_key(story_id), true);
}

void career_disarm_node_match() {
    if (g_career_armed_survivor) {
        survivor_arm_direct(0);
        g_career_armed_survivor = false;
    }
    if (g_career_armed_lumberjack) {
        lumberjack_arm_direct(0);
        g_career_armed_lumberjack = false;
    }
    story_rumble_set_player_entry(-1, -1);
}

namespace {

// Resolves a StoryNodeMatchExt slot code (direct ID with optional attire in bits 12..13, or role 0x8000 | role)
// into a concrete (wrestler_id, costume 0..3) pair.
void resolve_ext_slot(uint16_t code, uint8_t explicit_cos, uint16_t& out_id, uint8_t& out_cos) {
    out_id = 0u;
    out_cos = 0u;
    if (code == 0u || code == 0xFFFFu) return;
    if (code & 0x8000u) {
        const uint32_t ridx = static_cast<uint32_t>(code & 0xFFu);
        out_id = native::career_role_get(ridx);
        const bool has_code_cos = (code & 0x4000u) != 0u;
        const uint8_t code_cos = static_cast<uint8_t>((code >> 12) & 3u);
        out_cos = (explicit_cos <= 3u) ? explicit_cos : (has_code_cos ? code_cos : native::career_role_costume_get(ridx));
    } else {
        out_id = code & 0x0FFFu;
        out_cos = (explicit_cos <= 3u) ? explicit_cos : static_cast<uint8_t>((code >> 12) & 3u);
    }
}

}  // namespace

void story_apply_node_slot_overrides(uint16_t node_id) {
    const auto& rt = nm::state::story_rt();
    if (!rt.active) return;
    const auto it = rt.match_ext.find(node_id);
    if (it == rt.match_ext.end()) return;
    const auto& ext = it->second;
    const P<s32> slot_ctrl = nm::ptr<s32>(nm::addr::match_slot_controllers);
    const P<s32> slot_cos  = nm::ptr<s32>(nm::addr::match_slot_costumes);
    const P<u8>  ent_cos   = nm::ptr<u8>(nm::addr::entrant_costumes);
    for (int s = 0; s < 4; s++) {
        if (static_cast<size_t>(s) < ext.slot_controls.size() && ext.slot_controls[s] >= 0) {
            slot_ctrl[s] = static_cast<s32>(ext.slot_controls[s]);
        }
        if (static_cast<size_t>(s) < ext.extra_costumes.size() && ext.extra_costumes[s] <= 3u) {
            slot_cos[s] = static_cast<s32>(ext.extra_costumes[s]);
            ent_cos[s] = ext.extra_costumes[s];
        }
    }
}

uint32_t story_setup_custom_rumble(uint16_t node_id) {
    const auto& rt = nm::state::story_rt();
    const u32 node_ptr = static_cast<u32>(static_cast<s32>(nm::story_node_now()));
    const u32 def_diff = node_ptr ? static_cast<u32>(static_cast<u8>(nm::ref<u8>(node_ptr + 0xBu))) : 2u;

    const auto it = rt.match_ext.find(node_id);
    std::string order = "fixed";
    int player_entry = 1;
    int target_entrants = 10;
    int in_ring = 4;
    std::vector<std::pair<uint16_t, uint8_t>> entrants;
    std::vector<uint16_t> used_ids;
    auto is_used = [&](uint16_t id) {
        return std::find(used_ids.begin(), used_ids.end(), id) != used_ids.end();
    };

    const uint16_t player_id = career_role_get(0u);
    const uint8_t player_cos = career_role_costume_get(0u);
    int explicit_player_idx = -1;

    if (it != rt.match_ext.end()) {
        const auto& ext = it->second;
        if (!ext.rumble_order.empty()) order = ext.rumble_order;
        target_entrants = std::clamp(ext.rumble_entrants > 0 ? ext.rumble_entrants : static_cast<int>(ext.extra_slots.size()), 4, 30);
        in_ring = std::clamp(ext.rumble_in_ring > 0 ? ext.rumble_in_ring : 4, 4, std::min(target_entrants, 30));
        if (ext.player_entry > 0) player_entry = std::clamp(ext.player_entry, 1, target_entrants);

        for (size_t i = 0; i < ext.extra_slots.size() && static_cast<int>(entrants.size()) < target_entrants; i++) {
            const uint8_t ecos = (i < ext.extra_costumes.size()) ? ext.extra_costumes[i] : 0xFFu;
            uint16_t id = 0u; uint8_t cos = 0u;
            resolve_ext_slot(ext.extra_slots[i], ecos, id, cos);
            if (id == 0u || is_used(id)) continue;
            if (ext.extra_slots[i] == 0x8000u || (player_id != 0u && id == player_id)) {
                explicit_player_idx = static_cast<int>(entrants.size());
            }
            entrants.push_back({ id, cos });
            used_ids.push_back(id);
        }
        if (ext.player_entry == 0 && explicit_player_idx >= 0) {
            player_entry = explicit_player_idx + 1;
        }
    }

    // Ensure the player wrestler is present in the field.
    if (explicit_player_idx < 0 && player_id != 0u) {
        entrants.insert(entrants.begin(), { player_id, player_cos });
        used_ids.push_back(player_id);
        explicit_player_idx = 0;
    }

    // Fill any remaining entrant slots from valid non-duplicate roster wrestlers.
    if (static_cast<int>(entrants.size()) < target_entrants) {
        const int need = target_entrants - static_cast<int>(entrants.size());
        uint16_t drawn_ids[32]{};
        uint8_t drawn_looks[32]{};
        uint16_t excl[16]{};
        const int n_excl = std::min<int>(static_cast<int>(used_ids.size()), 16);
        for (int k = 0; k < n_excl; k++) excl[k] = used_ids[k];
        const int got = logic_draw_lumberjacks(drawn_ids, drawn_looks, std::min(need, 32), excl, n_excl);
        for (int k = 0; k < got && static_cast<int>(entrants.size()) < target_entrants; k++) {
            if (drawn_ids[k] == 0u || is_used(drawn_ids[k])) continue;
            entrants.push_back({ drawn_ids[k], static_cast<uint8_t>(drawn_looks[k] & 3u) });
            used_ids.push_back(drawn_ids[k]);
        }
    }

    // Apply random shuffle if requested, then place the player at exact 1-based `player_entry`!
    const int n = static_cast<int>(entrants.size());
    if (n > 1 && order == "random") {
        uint32_t seed = logic_rng() ^ (static_cast<uint32_t>(node_id) * 2654435761u);
        for (int i = n - 1; i > 0; --i) {
            seed = seed * 1664525u + 1013904223u;
            const int j = static_cast<int>((seed >> 16) % static_cast<uint32_t>(i + 1));
            std::swap(entrants[i], entrants[j]);
        }
    }
    const int want_pe = std::clamp(player_entry - 1, 0, std::max(0, n - 1));
    int cur_pe = -1;
    for (int i = 0; i < n; i++) {
        if (player_id != 0u && entrants[i].first == player_id) { cur_pe = i; break; }
    }
    if (cur_pe >= 0 && cur_pe != want_pe) {
        auto p_item = entrants[cur_pe];
        entrants.erase(entrants.begin() + cur_pe);
        entrants.insert(entrants.begin() + want_pe, p_item);
    }

    // Populate entrant_ids[0..n-1] and slots 0..3 (plus 4..in_ring-1 if in_ring > 4).
    const int active_p_slot = (want_pe < 4) ? want_pe : -1;
    story_rumble_set_player_entry(want_pe, active_p_slot);
    for (int i = 0; i < n; i++) {
        const int ctrl = (i == want_pe && i < 4) ? 1 : 0;
        const uint32_t packed = static_cast<uint32_t>(entrants[i].first & 0x0FFFu)
                              | (static_cast<uint32_t>(entrants[i].second & 3u) << 12);
        native::ama_put_story_cast_in_slot(i, static_cast<s32>(packed), ctrl, static_cast<s32>(def_diff), 0u);
    }
    nm::six_rumble_ring() = static_cast<u8>(std::min(in_ring, n));
    if (in_ring > 4 && n > 4) {
        const int cap = std::min(in_ring, n);
        const P<s32> slot_superstars = nm::ptr<s32>(nm::addr::match_slot_superstars);
        const P<s32> slot_costumes = nm::ptr<s32>(nm::addr::match_slot_costumes);
        const P<s32> slot_controllers = nm::ptr<s32>(nm::addr::match_slot_controllers);
        const P<u16> slot_diff = nm::ptr<u16>(nm::addr::slot_difficulty);
        for (int s = 4; s < cap; s++) {
            slot_superstars[s] = static_cast<s32>(entrants[s].first);
            slot_costumes[s] = static_cast<s32>(entrants[s].second);
            slot_controllers[s] = (s == want_pe) ? 1 : 0;
            if (s == want_pe) story_rumble_set_player_entry(want_pe, s);
            slot_diff[s] = static_cast<u16>(def_diff);
        }
        nm::six_match_count() = cap;
    }
    std::fprintf(stderr, "[story_rumble] node %u built %d-man %s rumble (order=%s, player_entry=#%d, in_ring=%d)\n",
                 unsigned(node_id), n, (it != rt.match_ext.end() ? it->second.match_kind.c_str() : "rumble"),
                 order.c_str(), want_pe + 1, std::min(in_ring, n));
    std::fflush(stderr);
    return static_cast<uint32_t>(n);
}

bool story_try_arm_node_show_opening(uint16_t node_id, bool for_scene) {
    auto& rt = nm::state::story_rt();
    if (!rt.active || rt.story_id == "career_dynamic") return false;
    const auto it = rt.match_ext.find(node_id);
    if (it == rt.match_ext.end() || !it->second.has_show_opening) return false;
    const auto& ext = it->second;
    if (ext.show_opening_before_scene != for_scene) return false;
    if (rt.opening_played_node == node_id) return false;
    rt.opening_played_node = node_id;

    // Resolve this node's arena choice (xarena override or venue byte).
    int32_t arena_choice = static_cast<int32_t>(static_cast<u8>(nm::venue()));
    for (const auto& xa : rt.xarena) {
        if (xa.first == node_id) {
            arena_choice = static_cast<int32_t>(xa.second);
            native::arena_choose_direct(arena_choice);
            nm::built_stage() = -1;
            const int32_t v = arcade_choice_venue_native(arena_choice);
            if (v >= 0 && v < 10) nm::venue() = static_cast<u8>(v);
            break;
        }
    }

    ShowOpeningSpec spec{};
    spec.show_name = !ext.show_opening_name.empty() ? ext.show_opening_name
                   : (!rt.title.empty() ? rt.title : "WWF NO MERCY");
    spec.subtitle = ext.show_opening_subtitle;
    spec.theme_key = !ext.show_opening_theme.empty() ? ext.show_opening_theme : "raw";
    const char* ctag = (arena_choice >= 0) ? ::arcade_choice_comm_tag_native(arena_choice) : nullptr;
    std::string sn_lo = spec.show_name;
    for (char& ch : sn_lo) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    const bool is_wcw = (ctag && std::strcmp(ctag, "@wcw") == 0) ||
                        sn_lo.find("wcw") != std::string::npos || sn_lo.find("nitro") != std::string::npos ||
                        sn_lo.find("thunder") != std::string::npos || sn_lo.find("starrcade") != std::string::npos ||
                        sn_lo.find("havoc") != std::string::npos || sn_lo.find("bash at the beach") != std::string::npos ||
                        sn_lo.find("souled out") != std::string::npos || sn_lo.find("superbrawl") != std::string::npos ||
                        sn_lo.find("fall brawl") != std::string::npos || sn_lo.find("uncensored") != std::string::npos;
    if (is_wcw && (spec.theme_key.empty() || spec.theme_key == "raw" || spec.theme_key == "ppv" || spec.theme_key == "wcw")) {
        spec.theme_key = "nitro";
    }
    spec.arena_choice = arena_choice;
    spec.is_ppv = ext.show_opening_ppv;
    spec.handoff_to_cutscene = for_scene;
    show_opening_arm(spec);
    std::fprintf(stderr, "[story_opening] node %u armed show opening '%s' (when=%s, theme=%s, ppv=%d, arena=%d)\n",
                 unsigned(node_id), spec.show_name.c_str(), for_scene ? "scene" : "match",
                 spec.theme_key.c_str(), int(spec.is_ppv), arena_choice);
    std::fflush(stderr);
    return true;
}

void career_arm_node_match(uint16_t node_id) {
    career_disarm_node_match();
    const auto& rt = nm::state::story_rt();
    if (!rt.active) return;
    const auto it = rt.match_ext.find(node_id);
    if (it == rt.match_ext.end()) return;
    const auto& ext = it->second;
    if (ext.match_kind == "survivor" || ext.match_kind == "survivor_3v3" ||
        ext.match_kind == "survivor_4v4" || ext.match_kind == "survivor_5v5" ||
        ext.match_kind == "3v3" || ext.match_kind == "4v4" ||
        ext.match_kind == "6man" || ext.match_kind == "8man") {
        const int sz = std::clamp(ext.team_size > 0 ? ext.team_size : 4, 3, 5);
        const int extra_need = 2 * (sz - 2);
        uint16_t extra_ids[16]{};
        uint8_t extra_looks[16]{};
        int have = 0;
        for (size_t i = 4; i < ext.extra_slots.size() && have < extra_need; i++) {
            const uint8_t ecos = (i < ext.extra_costumes.size()) ? ext.extra_costumes[i] : 0xFFu;
            resolve_ext_slot(ext.extra_slots[i], ecos, extra_ids[have], extra_looks[have]);
            if (extra_ids[have] != 0u) have++;
        }
        if (have < extra_need) {
            uint16_t excl[16]{};
            int ne = 0;
            const P<s32> sids = nm::ptr<s32>(nm::addr::match_slot_superstars);
            for (int s = 0; s < 4 && ne < 16; s++) if (sids[s] > 0) excl[ne++] = static_cast<uint16_t>(sids[s]);
            for (int k = 0; k < have && ne < 16; k++) excl[ne++] = extra_ids[k];
            uint16_t drawn_ids[16]{}; uint8_t drawn_looks[16]{};
            const int got = logic_draw_lumberjacks(drawn_ids, drawn_looks, extra_need - have, excl, ne);
            for (int k = 0; k < got && have < extra_need; k++) {
                extra_ids[have] = drawn_ids[k];
                extra_looks[have] = static_cast<uint8_t>(drawn_looks[k] & 3u);
                have++;
            }
        }
        teams_arm_direct(sz, ext.elimination ? 1 : 0, extra_ids, extra_looks);
        g_career_armed_survivor = true;
        std::fprintf(stderr, "[career] node %u armed %dv%d team/survivor match (elim=%d, extras=%d)\n",
                     unsigned(node_id), sz, sz, int(ext.elimination), have);
        std::fflush(stderr);
    } else if (ext.match_kind == "lumberjack") {
        const int lj = std::clamp(ext.lumberjack_count > 0 ? ext.lumberjack_count : 8, 2, 28);
        uint16_t lj_ids[32]{};
        uint8_t lj_looks[32]{};
        int have = 0;
        for (size_t i = 2; i < ext.extra_slots.size() && have < lj; i++) {
            const uint8_t ecos = (i < ext.extra_costumes.size()) ? ext.extra_costumes[i] : 0xFFu;
            resolve_ext_slot(ext.extra_slots[i], ecos, lj_ids[have], lj_looks[have]);
            if (lj_ids[have] != 0u) have++;
        }
        if (have > 0) {
            lumberjack_arm_custom_direct(lj, lj_ids, lj_looks);
        } else {
            lumberjack_arm_qa_direct(lj);
        }
        g_career_armed_lumberjack = true;
        std::fprintf(stderr, "[career] node %u armed lumberjack match (%d lumberjacks, %d authored)\n",
                     unsigned(node_id), lj, have);
        std::fflush(stderr);
    } else if (ext.match_kind == "multiman" && ext.extra_slots.size() > 4) {
        uint16_t extra_ids[28]{};
        uint8_t extra_looks[28]{};
        int have = 0;
        for (size_t i = 4; i < ext.extra_slots.size() && have < 28; i++) {
            const uint8_t ecos = (i < ext.extra_costumes.size()) ? ext.extra_costumes[i] : 0xFFu;
            resolve_ext_slot(ext.extra_slots[i], ecos, extra_ids[have], extra_looks[have]);
            if (extra_ids[have] != 0u) have++;
        }
        if (have > 0) {
            slots_add_direct(have, extra_ids, extra_looks, 0, 0);
            std::fprintf(stderr, "[career] node %u armed multiman match (%d total wrestlers)\n",
                         unsigned(node_id), 4 + have);
            std::fflush(stderr);
        }
    }
}

void career_on_story_match_end(uint16_t node_id, bool player_won, bool is_draw, uint16_t next_node) {
    const auto& rt = nm::state::story_rt();
    if (!rt.active) return;

    // Collect player & opponent stable string IDs from live match wrestler records.
    std::vector<std::string> winners, losers;
    const uint16_t player_id = career_role_get(0u);
    const std::string player_sid = player_id ? arcade_wrestlers_sid_for_id(player_id) : "";
    const int nslots = std::clamp<int>(nm::six_current_count() > 4 ? nm::six_current_count() : 4, 2, nm::consts::Slots::kMaxWideSlots);
    for (int s = 0; s < nslots; s++) {
        const auto w = nm::view::WrestlerView(nm::addr::wrestler_records)[s];
        const s16 raw = w.superstar_s();
        if (raw <= 0) continue;
        const uint16_t wid = static_cast<uint16_t>(raw) & 0x0FFFu;
        const std::string sid = arcade_wrestlers_sid_for_id(wid);
        if (sid.empty()) continue;
        const bool is_player_side = (s == 0) || (player_id != 0u && wid == player_id);
        if (is_draw) {
            winners.push_back(sid);
        } else if ((player_won && is_player_side) || (!player_won && !is_player_side)) {
            winners.push_back(sid);
        } else {
            losers.push_back(sid);
        }
    }
    // Only record Career Mode Universe W-L-D stats when actually playing Career Mode (not standalone Custom Stories).
    if ((rt.story_id == "career_dynamic" || story_in_career_cutscene_mode()) && (!winners.empty() || !losers.empty())) {
        save_store_record_match_result(winners, losers, is_draw);
        const auto it_t = rt.match_ext.find(node_id);
        const std::string tid = (it_t != rt.match_ext.end()) ? it_t->second.commit_title_id : "";
        universe_record_match_outcome(winners, losers, is_draw, tid);
    }

    // Commit championship win/defense if this node has commit_title_id set.
    const auto it = rt.match_ext.find(node_id);
    if (it != rt.match_ext.end() && !it->second.commit_title_id.empty() && !is_draw) {
        const std::string& tid = it->second.commit_title_id;
        if (player_won && !player_sid.empty()) {
            const auto* tl = save_store().find_title(tid);
            const bool already_champ = tl && !tl->reigns.empty() && tl->reigns[0].active && tl->reigns[0].holder_id == player_sid;
            if (already_champ) {
                save_store_record_title_defense(tid);
            } else {
                const uint16_t partner_id = (tl && tl->is_tag) ? career_role_get(1u) : 0u;
                save_store_record_title_change(tid, player_sid, static_cast<int>(career_role_costume_get(0u)),
                                               partner_id ? arcade_wrestlers_sid_for_id(partner_id) : "",
                                               partner_id ? static_cast<int>(career_role_costume_get(1u)) : 0);
            }
        }
    }

    // Clear mid-run autosave if story ended (next_node == 0 or 0xFFFF).
    if (next_node == 0u || next_node == 0xFFFFu) {
        career_clear_story_save(rt.story_id);
    }
}

}  // namespace native
