// caw_host.cpp -- see caw_host.h.
#include "caw_host.h"

#include <algorithm>

namespace caw {

namespace {
using C = CawCategory;

int slot_of(C c) { return c < C::Count ? category_info(c).part_slot : -1; }
}  // namespace

uint8_t token_first(CawCategory c) {
    if (c >= C::Count) return 0;
    const CawCategoryInfo& info = category_info(c);
    if (!info.ext_allowed || info.part_slot < 0) return 0;
    switch (c) {
    case C::RingAttire: case C::UpperBody: case C::Face: case C::Boots: return 0xC0;
    default: return 0x40;
    }
}
bool is_token(CawCategory c, uint8_t b) {
    const uint8_t first = token_first(c);
    return first && b >= first && int(b) < int(first) + kTokensPerCategory;
}
uint8_t plain_fallback(CawCategory c) {
    switch (c) {
    case C::UpperBody: return 0x7D;
    case C::Boots: return 1;
    default: return 0;
    }
}

void CawEditor::open(const CawPartRegistry* reg, uint16_t owner, uint8_t costume, const CawLooks& looks, const CawExtLooks* bound) {
    reg_ = reg; owner_ = owner; costume_ = costume;
    now_ = State{};
    if (bound) now_.ext = *bound;
    filter_ = CawMenuFilter{};
    for (auto& row : tokens_) row.fill(Token{});
    clock_ = 0;
    for (int c = 0; c < kCategories; c++) {
        const int s = slot_of(static_cast<C>(c));
        now_.under[size_t(c)] = s >= 0 ? looks.v[size_t(s)] : uint8_t(0);
        // (a choice the library no longer has is not a choice)
        if (now_.ext.part[size_t(c)] && !part(static_cast<C>(c), now_.ext.part[size_t(c)])) { now_.ext.part[size_t(c)] = 0; now_.ext.tint[size_t(c)] = 0; }
    }
    ext_ = now_.ext;
    seen_ = looks; seen_any_ = true;
    last_ok_ = false;
    snap_slot_ = -1;
    last_part_ = last_group_ = -1;
    served_.clear();
}
void CawEditor::close() {
    reg_ = nullptr;
    now_ = State{};
    ext_ = CawExtLooks{};
    seen_any_ = false;
    last_ok_ = false;
    snap_slot_ = -1;
    last_part_ = last_group_ = -1;
    served_.clear();
}

// ---- the part lists -----------------------------------------------------------------------------------------------------------
void CawEditor::list_stock_entry(int part_no, int group, uint8_t id) {
    if (part_no != last_part_ || group != last_group_) { last_part_ = part_no; last_group_ = group; served_.clear(); }
    served_.insert(id);
}
std::optional<CawCategory> CawEditor::list_category(int part_no, int group) const {
    const auto it = map_.find({ part_no, group });
    return it == map_.end() ? std::nullopt : std::optional<CawCategory>(it->second);
}
void CawEditor::set_list_category(int part_no, int group, CawCategory c) {
    if (c >= C::Count) return;
    const auto it = map_.find({ part_no, group });
    if (it != map_.end() && it->second == c) return;
    map_[{ part_no, group }] = c;
    map_dirty_ = true;
}
size_t CawEditor::list_count(CawCategory c) const {
    return (reg_ && token_first(c)) ? reg_->count(c, filter_) : 0;
}
bool CawEditor::list_entry(CawCategory c, size_t index, size_t max_chars, uint8_t& token, std::string& label) {
    if (!reg_ || !token_first(c)) return false;
    const CawExtPart* p = reg_->at(c, index, filter_);
    if (!p) return false;
    token = token_of(c, p->id);
    if (!token) return false;
    label = menu_label(tagged_label(p->source, p->label), max_chars);
    return true;
}
std::optional<size_t> CawEditor::list_index_of_choice(CawCategory c) const {
    if (!reg_ || c >= C::Count || !ext_[c]) return std::nullopt;
    return reg_->index_of(c, ext_[c], filter_);
}

std::string CawEditor::map_json() const {
    json::Value j = json::Value::make_object();
    j.set("format", 1);
    json::Value list = json::Value::make_array();
    for (const auto& [key, cat] : map_) {
        json::Value o = json::Value::make_object();
        o.set("part", key.first);
        o.set("group", key.second);
        o.set("category", category_info(cat).key);
        list.push(std::move(o));
    }
    j.set("lists", std::move(list));
    return json::dump(j, 1) + "\n";
}
bool CawEditor::map_from_json(std::string_view text, std::string* error) {
    json::Value j;
    std::string err;
    if (!json::parse(text, j, &err) || !j.get("lists") || !j.get("lists")->is_array()) {
        if (error) *error = err.empty() ? "no \"lists\" list" : err;
        return false;
    }
    std::map<std::pair<int, int>, CawCategory> read;
    for (const json::Value& o : j.get("lists")->array) {
        const json::Value *p = o.get("part"), *g = o.get("group"), *c = o.get("category");
        const auto cat = category_from_key(c ? c->as_string() : std::string());
        if (!p || !g || !cat || !token_first(*cat)) continue;       // (a line this build cannot use is left out)
        read[{ int(p->as_int(-1)), int(g->as_int(-1)) }] = *cat;
    }
    map_ = std::move(read);
    map_dirty_ = false;
    return true;
}

// ---- tokens -------------------------------------------------------------------------------------------------------------------
uint8_t CawEditor::token_of(CawCategory c, CawPartId id) {
    const uint8_t first = token_first(c);
    if (!reg_ || !first || !id) return 0;
    auto& row = tokens_[static_cast<size_t>(c)];
    for (int i = 0; i < kTokensPerCategory; i++)
        if (row[size_t(i)].id == id) { row[size_t(i)].used = ++clock_; return uint8_t(first + i); }
    // The one unused the longest -- never the current choice's, nor the one the edited looks hold.
    const int s = slot_of(c);
    const uint8_t held = (seen_any_ && s >= 0) ? seen_.v[size_t(s)] : uint8_t(0);
    int best = -1;
    for (int i = 0; i < kTokensPerCategory; i++) {
        const Token& t = row[size_t(i)];
        const uint8_t byte = uint8_t(first + i);
        const bool snapped = snap_slot_ >= 0 && s >= 0 && snap_looks_.v[size_t(s)] == byte;
        if (t.id && (t.id == ext_[c] || byte == held || snapped)) continue;
        if (best < 0 || t.used < row[size_t(best)].used) best = i;
    }
    if (best < 0) return 0;
    row[size_t(best)] = Token{ id, ++clock_ };
    return uint8_t(first + best);
}
CawPartId CawEditor::part_of(CawCategory c, uint8_t token) const {
    if (!is_token(c, token)) return 0;
    return tokens_[static_cast<size_t>(c)][size_t(token - token_first(c))].id;
}
void CawEditor::encode(CawLooks& looks) {
    if (!reg_) return;
    for (int c = 0; c < kCategories; c++) {
        const C cat = static_cast<C>(c);
        const int s = slot_of(cat);
        if (s < 0 || !now_.ext.part[size_t(c)]) continue;
        // (`under` is left as it is: if the game puts the old byte back over the token, the choice still stands)
        if (const uint8_t t = token_of(cat, now_.ext.part[size_t(c)])) looks.v[size_t(s)] = t;
    }
}

// ---- where the game builds or packs ---------------------------------------------------------------------------------------------
bool CawEditor::decode(const CawLooks& looks, CawMine mine, CawDecoded& out) {
    if (!reg_) return false;
    // Are these the edited costume's looks?
    bool has_token = false, all_kept = true;
    for (int c = 0; c < kCategories; c++) {
        const C cat = static_cast<C>(c);
        const int s = slot_of(cat);
        if (s < 0) continue;
        const uint8_t b = looks.v[size_t(s)];
        if (is_token(cat, b)) has_token = true;
        else if (now_.ext.part[size_t(c)] && b != now_.under[size_t(c)]) all_kept = false;
    }
    if (!(mine == CawMine::Certain || has_token || (mine == CawMine::SameOwner && now_.ext.any() && all_kept))) return false;
    if (last_ok_ && seen_any_ && looks == seen_) { out = last_; return true; }

    // The part fields that changed since the looks were last seen.
    int changed_slot = -1, changes = 0;
    if (seen_any_)
        for (const CawSlotInfo& si : slot_table()) {
            if (si.colour_no) continue;
            const size_t i = static_cast<size_t>(si.slot);
            if (looks.v[i] != seen_.v[i]) { changes++; changed_slot = int(i); }
        }
    // The lists' categories, from what the game itself wrote: one part field changed to a stock number that the list
    // last shown has.
    if (changes == 1 && last_part_ >= 0) {
        const C cat = slot_table()[size_t(changed_slot)].category;
        const uint8_t b = looks.v[size_t(changed_slot)];
        if (!is_token(cat, b) && served_.count(b) && token_first(cat)) set_list_category(last_part_, last_group_, cat);
    }

    // The state to decode from: the one before a choice was taken off, while only that one field differs from then.
    bool from_snap = false;
    if (snap_slot_ >= 0) {
        bool only_that = true;
        for (const CawSlotInfo& si : slot_table()) {
            const size_t i = static_cast<size_t>(si.slot);
            if (!si.colour_no && int(i) != snap_slot_ && looks.v[i] != snap_looks_.v[i]) only_that = false;
        }
        if (only_that) from_snap = true;
        else snap_slot_ = -1;
    }
    const State base = from_snap ? snap_ : now_;
    State st = base;

    // What each field says.
    std::array<CawPartId, kCategories> want = st.ext.part;
    for (int c = 0; c < kCategories; c++) {
        const C cat = static_cast<C>(c);
        const int s = slot_of(cat);
        if (s < 0) continue;                                            // (no field of its own: it stays as it is)
        const uint8_t b = looks.v[size_t(s)];
        if (is_token(cat, b)) {
            if (st.spent[size_t(c)] == b) { want[size_t(c)] = 0; continue; }        // (a token that stands for nothing now)
            st.spent[size_t(c)] = 0;
            const CawPartId id = part_of(cat, b);
            want[size_t(c)] = part(cat, id) ? id : CawPartId(0);
            continue;
        }
        st.spent[size_t(c)] = 0;
        if (st.ext.part[size_t(c)] && part(cat, st.ext.part[size_t(c)]) && b == st.under[size_t(c)]) continue;   // the choice stands
        want[size_t(c)] = 0;
    }
    // The choices, each change completed in turn.
    uint32_t completed = 0;
    for (int c = 0; c < kCategories; c++) {
        if (want[size_t(c)] == st.ext.part[size_t(c)]) continue;
        const C cat = static_cast<C>(c);
        if (completed & cat_bit(cat)) continue;         // (a field the completion of an earlier change has just set or cleared)
        st.ext.part[size_t(c)] = want[size_t(c)];
        if (!want[size_t(c)]) st.ext.tint[size_t(c)] = 0;
        completed |= reg_->complete_set(st.ext, cat);
    }
    bool taken_off = false;
    for (int c = 0; c < kCategories; c++) if (base.ext.part[size_t(c)] && !st.ext.part[size_t(c)]) taken_off = true;

    out = CawDecoded{};
    out.has_token = has_token;
    out.completed = completed;
    out.clean = looks;
    for (int c = 0; c < kCategories; c++) {
        const C cat = static_cast<C>(c);
        const int s = slot_of(cat);
        if (s < 0) continue;
        const uint8_t b = looks.v[size_t(s)];
        const CawExtPart* cur = part(cat, st.ext.part[size_t(c)]);
        if (cur) { out.clean.v[size_t(s)] = cur->fallback; st.under[size_t(c)] = b; }
        else if (is_token(cat, b)) out.clean.v[size_t(s)] = plain_fallback(cat);
        // A token whose part is not the choice (taken off with the body it belonged to) stands for nothing from here
        // on, so that the same looks decode the same way next time.
        if (is_token(cat, b) && part_of(cat, b) != st.ext.part[size_t(c)]) st.spent[size_t(c)] = b;
    }
    out.ext = st.ext;

    if (!from_snap && taken_off && changes == 1) { snap_ = base; snap_looks_ = seen_; snap_slot_ = changed_slot; }
    now_ = st;
    ext_ = st.ext;
    seen_ = looks; seen_any_ = true;
    last_ = out; last_ok_ = true;
    return true;
}

bool CawEditor::pack(CawBindings& bindings, CawLooks& looks, CawMine mine, const CawBindings::Taken& taken, bool* unique) {
    CawDecoded d;
    if (!decode(looks, mine, d)) return false;
    looks = d.clean;
    const bool ok = d.ext.any() ? bindings.bind_unique(looks, d.ext, *reg_, owner_, costume_, taken) : bindings.release(looks, owner_, costume_);
    if (unique) *unique = ok;
    return true;
}

}  // namespace caw
