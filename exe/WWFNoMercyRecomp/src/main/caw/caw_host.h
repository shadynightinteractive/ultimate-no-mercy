// caw_host.h -- the editor's glue for the Extended CAW Part Library: what CAW_HOOK_BLUEPRINT.md's hooks call.
//
// The game's Edit Superstar keeps the costume being edited as 38 looks bytes and knows nothing wider. This file lets
// it carry an extended part through its own code unchanged:
//   * a TOKEN: while a costume is being edited, an extended part chosen in a part list stands in that part's looks byte
//     as a number above every stock number of the category (64 tokens a category, handed out as the lists ask). The
//     game's list code then does what it does for its own parts: it remembers the choice, puts the cursor back on it
//     and builds the mannequin again when it changes;
//   * decode(): where the mannequin is built and where the costume is packed, the tokens are taken out again -- the
//     game's builder and packer only ever get stock numbers (each part's fallback) -- and the choices come out as a
//     CawExtLooks for CawPartRegistry::resolve / CawBindings;
//   * the part lists' categories, learned from the game's own writes (which looks byte a list changes) and kept in a
//     small file, so that no table of the game's editor pages has to be typed in by hand.
//
// Nothing here touches the game or its memory: the hooks pass plain bytes in and write plain bytes back.
// C++20, standard library only (and caw_ext_parts.h).
#pragma once

#include "caw_ext_parts.h"

#include <set>

namespace caw {

inline constexpr int kTokensPerCategory = 64;
// The first token byte of a category, or 0 if it takes none (no extended parts, or no looks byte of its own).
// 0xC0 for the categories whose stock numbers already pass 0x40 (ring attire, upper body, face, boots); 0x40 for the
// others, so that a token there is still positive read as a signed byte.
uint8_t token_first(CawCategory c);
bool is_token(CawCategory c, uint8_t b);
// The stock number a category's looks byte goes back to when it must hold one and no part says which (the importers'
// "tame" values: no upper body 0x7D, the plain boots 1, else 0).
uint8_t plain_fallback(CawCategory c);

// How sure the caller is that the looks it passes are the edited costume's.
enum class CawMine : uint8_t {
    Unknown = 0,     // some looks: the edited costume's only if they hold a token
    SameOwner = 1,   // a model of the edited wrestler: his if every extended choice's byte is still as it was
    Certain = 2,     // the editor's own buffer or record
};

struct CawDecoded {
    CawLooks clean;            // a stock number in every field: what the game's builder and packer get
    CawExtLooks ext;           // the extended choices
    bool has_token = false;
    uint32_t completed = 0;    // cat_bit()s of the categories changed to keep the body whole (CawPartRegistry::complete_set)
};

class CawEditor {
public:
    // A costume is loaded into the editor: `bound` its extended parts so far (CawBindings::find), or null.
    void open(const CawPartRegistry* reg, uint16_t owner, uint8_t costume, const CawLooks& looks, const CawExtLooks* bound);
    void close();
    bool is_open() const { return reg_ != nullptr; }
    uint16_t owner() const { return owner_; }
    uint8_t costume() const { return costume_; }
    const CawExtLooks& ext() const { return ext_; }
    CawMenuFilter& filter() { return filter_; }
    const CawMenuFilter& filter() const { return filter_; }

    // ---- the part lists ----
    // The game served one of its own entries of list (page `part`, group `group`): its part number.
    void list_stock_entry(int part, int group, uint8_t id);
    // The category of a list, once known (learned, or given).
    std::optional<CawCategory> list_category(int part, int group) const;
    void set_list_category(int part, int group, CawCategory c);
    // How many library entries a list of this category gets (the source filter applied).
    size_t list_count(CawCategory c) const;
    // Library entry `index` of a list: the token to hand the game as its part number, and its label cut to
    // `max_chars` ("[WM2000] Kane Mask"). False past the end, or when the category takes no tokens.
    bool list_entry(CawCategory c, size_t index, size_t max_chars, uint8_t& token, std::string& label);
    // The index (among the library's entries) of the category's current choice: where the cursor belongs.
    std::optional<size_t> list_index_of_choice(CawCategory c) const;
    // The learned lists as text, to keep beside the library: {"format": 1, "lists": [{"part": 4, "group": 0, "category": "mask"}]}
    std::string map_json() const;
    bool map_from_json(std::string_view text, std::string* error = nullptr);
    bool map_dirty() const { return map_dirty_; }
    void map_saved() { map_dirty_ = false; }

    // ---- tokens ----
    // The token standing for a part now (one is given if it has none); 0 when the category takes none.
    uint8_t token_of(CawCategory c, CawPartId id);
    CawPartId part_of(CawCategory c, uint8_t token) const;
    // Writes a token into the field of every category with an extended choice (the editor's buffer as a costume is
    // loaded, so that each list opens on the current choice).
    void encode(CawLooks& looks);

    // ---- where the game builds or packs ----
    // False (and `out` untouched) when no costume is being edited or these are not its looks.
    bool decode(const CawLooks& looks, CawMine mine, CawDecoded& out);
    // The costume is packed: decode, then bind (CawBindings::bind_unique / release). `looks` comes back clean -- and
    // with one colour of an absent accessory changed if that was needed to tell the costume apart. False when these
    // are not the edited costume's looks (nothing is changed then) .
    bool pack(CawBindings& bindings, CawLooks& looks, CawMine mine, const CawBindings::Taken& taken = {}, bool* unique = nullptr);

private:
    struct Token { CawPartId id = 0; uint64_t used = 0; };
    // What stands beside the looks: the choices, the looks byte each was last seen over, and the token bytes that
    // stand for nothing now (their part was taken off when another choice changed the body).
    struct State {
        CawExtLooks ext{};
        std::array<uint8_t, kCategories> under{};
        std::array<uint8_t, kCategories> spent{};
    };
    const CawExtPart* part(CawCategory c, CawPartId id) const { return (reg_ && id) ? reg_->find(c, id) : nullptr; }

    const CawPartRegistry* reg_ = nullptr;
    uint16_t owner_ = 0;
    uint8_t costume_ = 0;
    CawExtLooks ext_{};                                 // = now_.ext (what ext() returns)
    State now_{};
    CawMenuFilter filter_{};
    std::array<std::array<Token, kTokensPerCategory>, kCategories> tokens_{};
    uint64_t clock_ = 0;
    CawLooks seen_{};                                   // the edited costume's looks as last decoded
    bool seen_any_ = false;
    CawDecoded last_{};                                 // ... and what they decoded to (the same looks decode the same)
    bool last_ok_ = false;
    // The state before a choice was taken off by a change in one field: while only that field differs from then, the
    // looks are decoded from that state (moving on through a list, or backing out of it, brings the choice back).
    State snap_{};
    CawLooks snap_looks_{};
    int snap_slot_ = -1;
    // the learner
    int last_part_ = -1, last_group_ = -1;
    std::set<uint8_t> served_;                          // the stock numbers the last list has shown
    std::map<std::pair<int, int>, CawCategory> map_;
    bool map_dirty_ = false;
};

}  // namespace caw
