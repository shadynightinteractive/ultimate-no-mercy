// native_rom_menus.cpp -- Native C++ ROM menu navigation, story, roster, and editor functions (Batch 51).
//
// This file holds a small number of very large menu routines, kept close to the shape of
// the original code, plus the helper types they need:
//   - story progress queries (percent seen, chapter of a node)
//   - the menus' "back" handler and the central menu action dispatcher
//   - the wrestler editor's part/appearance page, costume copying and part restoring
//   - preview actor placement and per-frame update in the menus
//   - the 100-opponent survival list builder and the transfer-pak wrestler import
// The impl_* functions do the work; the native::rom_* functions at the end are the
// public entry points that forward to them.

#include <cstdint>
#include "lift_call.h"
#include "lifted_overrides.h"
#include "native_story_rt.h"
#include "native_rom_direct.h"
#include "native_caw.h"
#include "nm_constants.h"
#include "nm_globals.h"
#include "nm_fields.h"
#include "nm_views.h"
#include "native_direct_call.h"
#include "native_roster.h"

// Helper types for values the original code leaves in CPU registers. LiftAbiOut writes
// an integer or game pointer into an integer register as a sign-extended 32-bit word.
struct LiftAbiOut {
    gpr& r;
    template <class T> const LiftAbiOut& operator=(T value) const {
        auto v = lift_plain(value);
        static_assert(!std::is_floating_point_v<decltype(v)>, "float in int reg");
        u32 word;
        if constexpr (std::is_class_v<decltype(v)>) word = v.a;
        else word = (u32)v;
        r = (gpr)(int64_t)(s32)word;
        return *this;
    }
};
// Writes a float's raw bits into the low half of a float register.
struct LiftAbiOutFloat {
    uint32_t& bits;
    const LiftAbiOutFloat& operator=(f32 value) const { bits = __builtin_bit_cast(uint32_t, value); return *this; }
};
// Writes a double's raw bits into both halves of a float register pair.
struct LiftAbiOutDouble {
    fpr& pair;
    const LiftAbiOutDouble& operator=(f64 value) const {
        const uint64_t bits = __builtin_bit_cast(uint64_t, value);
        pair.u32l = (uint32_t)bits;
        pair.u32h = (uint32_t)(bits >> 32);
        return *this;
    }
};
// Remembers an integer register on construction and puts the value back on destruction.
struct LiftAbiKeep {
    gpr& r;
    gpr was;
    explicit LiftAbiKeep(gpr& reg) : r(reg), was(reg) {}
    ~LiftAbiKeep() { r = was; }
};
// Same save/restore guard for the low half of a float register.
struct LiftAbiKeepFloat {
    uint32_t& bits;
    uint32_t was;
    explicit LiftAbiKeepFloat(uint32_t& b) : bits(b), was(b) {}
    ~LiftAbiKeepFloat() { bits = was; }
};

// Original (recompiled) routines still called by address.
extern "C" {
  void func_800E91A0(uint8_t* rdram, recomp_context* ctx);
  void func_8010ABD8(uint8_t* rdram, recomp_context* ctx);
  void func_8010D44C(uint8_t* rdram, recomp_context* ctx);
  void func_8011B47C(uint8_t* rdram, recomp_context* ctx);
  void func_80136784(uint8_t* rdram, recomp_context* ctx);
  void func_8013B24C(uint8_t* rdram, recomp_context* ctx);
}

// Unaligned words: the N64's lwl / lwr and swl / swr, which read and write a 32-bit word at any address, not only at a
// multiple of 4. WRITTEN BY tools/lift/lift.py (UNALIGNED_HELPERS). m2c writes an lwl at an address and the lwr at the
// address + 3 -- one word -- as lift_unaligned_load32 (an swl and its swr as lift_unaligned_store32): the four bytes there,
// the first the most significant, big-endian as all of the N64's memory is. An instruction without its partner is lift_lwl,
// lift_lwr, lift_swl or lift_swr: exactly the bytes that instruction reads or writes, the rest of the register kept.
#include <type_traits>

// The value in a register, as the instruction uses it -- a base address it adds its offset to, or the word it stores: a number,
// a game pointer (P), or either read from memory (Ref). A float is refused when this compiles: these are integer-register
// instructions, so a float there would mean m2c had the value's type wrong, and a C++ conversion would change its bits.
template <class X> inline u32 lift_word_bits(const X& x) {
    static_assert(std::is_integral_v<X>, "an unaligned access given a value that isn't a number or a game pointer");
    return (u32)x;
}
// Game pointer overload: the address itself.
template <class U> inline u32 lift_word_bits(const P<U>& x) { return x.a; }
// Pointer stored in memory: the address read from that location.
template <class U> inline u32 lift_word_bits(const Ref<P<U>>& x) { return static_cast<u32>(nm::ref<u32>(x.a)); }
template <class T> inline u32 lift_word_bits(const Ref<T>& x) {
    static_assert(std::is_integral_v<T>, "an unaligned access given a float");
    return (u32)(T)x;
}

// lwl at a, then lwr at a + 3: the word at a. Read the way those two instructions read it -- the aligned word holding a's byte,
// and the one holding a + 3's (the same word when a is a multiple of 4) -- so memory is reached as often as by the original.
inline u32 lift_unaligned_word(u32 a) {
    u32 shift = (a & 3) * 8;
    u32 first = nm::ref<u32>(a & ~3u);
    u32 last = nm::ref<u32>((a + 3) & ~3u);
    return shift == 0 ? first : (first << shift) | (last >> (32 - shift));
}
template <class B> inline u32 lift_unaligned_load32(const B& base, s32 offset) {
    return lift_unaligned_word(lift_word_bits(base) + (u32)offset);
}

// swl at a, then swr at a + 3: the word at a, its four bytes most significant first. Only those four bytes are written.
template <class B, class V> inline void lift_unaligned_store32(const B& base, s32 offset, const V& value) {
    u32 a = lift_word_bits(base) + (u32)offset;
    u32 v = lift_word_bits(value);
    nm::ref<u8>(a) = (u8)(v >> 24);
    nm::ref<u8>(a + 1) = (u8)(v >> 16);
    nm::ref<u8>(a + 2) = (u8)(v >> 8);
    nm::ref<u8>(a + 3) = (u8)v;
}

// An lwl alone: the bytes from a to the end of its aligned word go into the register from the top; the register's low (a & 3)
// bytes are kept. (What recomp.h's do_lwl does.)
template <class R, class B> inline u32 lift_lwl(const R& reg, const B& base, s32 offset) {
    u32 a = lift_word_bits(base) + (u32)offset;
    u32 shift = (a & 3) * 8;
    return (static_cast<u32>(nm::ref<u32>(a & ~3u)) << shift) | (lift_word_bits(reg) & ((1u << shift) - 1));
}
// An lwr alone: the bytes from the start of its aligned word up to a go into the register from the bottom; its high 3 - (a & 3)
// bytes are kept. (do_lwr.)
template <class R, class B> inline u32 lift_lwr(const R& reg, const B& base, s32 offset) {
    u32 a = lift_word_bits(base) + (u32)offset;
    u32 shift = (3 - (a & 3)) * 8;
    return (static_cast<u32>(nm::ref<u32>(a & ~3u)) >> shift) | (lift_word_bits(reg) & ~(0xFFFFFFFFu >> shift));
}
// An swl alone: the register's bytes from the top go to a and on to the end of its aligned word; the word's other bytes stay.
// Done as the instruction does it (do_swl): the aligned word read, merged and written back whole.
template <class B, class V> inline void lift_swl(const B& base, s32 offset, const V& value) {
    u32 a = lift_word_bits(base) + (u32)offset;
    u32 shift = (a & 3) * 8;
    u32 word = nm::ref<u32>(a & ~3u);
    nm::ref<u32>(a & ~3u) = (word & ~(0xFFFFFFFFu >> shift)) | (lift_word_bits(value) >> shift);
}
// An swr alone: the register's bytes from the bottom go to a and back to the start of its aligned word. (do_swr.)
template <class B, class V> inline void lift_swr(const B& base, s32 offset, const V& value) {
    u32 a = lift_word_bits(base) + (u32)offset;
    u32 shift = (3 - (a & 3)) * 8;
    u32 word = nm::ref<u32>(a & ~3u);
    nm::ref<u32>(a & ~3u) = (word & ~(0xFFFFFFFFu << shift)) | (lift_word_bits(value) << shift);
}

// The compiler's division checks, where the N64 code made them: a zero divisor, or the most negative number divided by -1,
// stops the game there, as the original's `break` does (tools/lift/lift.py DIVISION_HELPERS).
static inline void lift_div_check(s32 dividend, s32 divisor) {
    if (divisor == 0 || (divisor == -1 && dividend == (s32)0x80000000)) do_break(0);
}
// Macro forms of the division check for signed and unsigned divides.
#define LIFT_DIV_CHECK(p, q) lift_div_check((s32)(p), (s32)(q))
#define LIFT_DIVU_CHECK(q) lift_div_check(0, (s32)(q))


namespace {

// func_800ECCF4 (story_championship_percent_seen)
// Returns how much of a story championship the player has seen, as a percentage
// (0..100): the share of its story nodes, from its first node up to its end node,
// that are marked seen in the save. Returns 0 for a championship with no nodes.
s32 impl_story_championship_percent_seen(s32 arg0) {
    s32 rt_pct = 0;
    if (native::story_percent_seen_override(arg0, &rt_pct)) {
        return rt_pct;
    }
    s32 is_seen;
    s32 scaled_seen;
    s32 seen_nodes;
    s32 total_nodes;
    s32 percent;
    u32 node_id;
    P<void> championship_entry;

    championship_entry = (arg0 * 0x1C) + nm::addr::story_championship_first_nodes;
    node_id = nm::ref<u16>(championship_entry.a + 4u);
    total_nodes = 0;
    seen_nodes = 0;
    if ((s32) node_id < (s32) static_cast<u16>(nm::ref<u16>(championship_entry.a + 0x18u))) {
        do {
            is_seen = native::save_story_node_seen((s32) node_id);
            seen_nodes += is_seen != 0;
            node_id += 1;
            total_nodes += 1;
        } while ((s32) node_id < (s32) static_cast<u16>(nm::ref<u16>(championship_entry.a + 0x18u)));
    }
    if (total_nodes == 0) {
        percent = 0;
    } else {
        scaled_seen = seen_nodes * 0x64;
        LIFT_DIV_CHECK(scaled_seen, total_nodes);
        percent = LIFT_DIV(scaled_seen, total_nodes);
    }
    return percent;
}

// func_800ECDCC (story_node_chapter)
// Returns which chapter a story node belongs to, encoded as championship * 16 +
// chapter (0..9), by finding the championship whose node range contains it and then
// the chapter range inside that. Returns 0 for node 0, nodes of 0x14E and above, or
// a node that is in no range.
s32 impl_story_node_chapter(s32 arg0) {
    s32 rt_ch = 0;
    if (native::story_node_chapter_override(arg0, &rt_ch)) {
        return rt_ch;
    }
    s32 chapter_index;
    s32 championship_index;
    P<void> championship_end_ptr;
    P<void> championship_entry;
    P<void> chapter_node_ptr;

    championship_entry = (P<void> )nm::addr::story_championship_first_nodes;
    championship_index = 0;
    if (((arg0 == 0) | (arg0 >= 0x14E)) != 0) {
        return 0;
    }
    championship_end_ptr = (P<void> )nm::addr::story_championship_end;
    for (;;) {
        if (arg0 >= (s32) static_cast<u16>(nm::ref<u16>(championship_end_ptr.a - 0x14u))) {
            if (arg0 < (s32) static_cast<u16>(nm::ref<u16>(championship_end_ptr.a))) {
                chapter_index = 0;
                chapter_node_ptr = championship_entry;
                while ((arg0 >= (s32) (nm::view::MenuCamStepView(chapter_node_ptr).y())) || (arg0 < (s32) (nm::view::MenuCamStepView(chapter_node_ptr).x()))) {
                    chapter_index += 1;
                    chapter_node_ptr += 2;
                    if (chapter_index >= 0xA) {
                        break;
                    }
                }
                if (chapter_index < 0xA) {
                    return (championship_index * 0x10) + chapter_index;
                }
            }
        }
        championship_index += 1;
        championship_end_ptr += 0x1C;
        championship_entry += 0x1C;
        if (championship_index >= 8) {
            return 0;
        }
    }
}

// func_8010D44C (menu_back_action)
// Handles "back" (B) for the current menu screen. Returns the screen to go to,
// 0x200 meaning "pop the screen history", or the same screen when the press was
// used up inside the page (for example moving the cursor to a different row).
// arg0 is the screen record, arg1 the focused row.
s32 impl_menu_back_action(P<void> arg0, P<void> arg1) {
    s32 updated_history_count;
    s32 saved_history_count;
    s32 remaining_history;
    s32 current_screen;
    s32 selected_row;
    s32 sound_screen;
    s32 next_screen;
    s32 target_row;
    s32 history_count;
    s32 menu_context;
    s32 ctx_ret;
    s32 screen12_context;
    s32 is_valid_screen;
    s32 in_label_range;
    s32 label_table_offset;
    s32 is_low_context;
    s32 popped_history_count;
    s32 is_upper_row;
    s32 has_label_bit_200;
    s32 has_label_bit_400;
    s32 has_label_bit_100;
    s32 dec_history_count;
    s32 row_def;
    s32 grid_column;
    s32 page_data;
    s32 has_bracket_flag;
    s32 active_context;
    s32 options_page;
    s32 tournament_action;
    s32 row_choice;
    s32 row_label;
    s32 button_label_flags;
    s32 story_moving;
    u32 label_offset;
    s32 prev_history_screen;

    next_screen = nm::menu_screen();
    target_row = -1;
    // Small local actions shared by several screens: drop one history entry, reopen
    // the main menu page the player came from, or open one of the options pages.
    auto dec_screen_history_if_pos = [&]() {
        if (history_count > 0) {
            dec_history_count = history_count - 1;
            nm::screen_history_count() = (s16) dec_history_count;
        }
    };
    auto open_pending_page = [&]() {
        native::otf_open_main_menu_page((s32) nm::pending_page_change());
        next_screen = nm::pending_page_change();
    };
    auto open_options_page_3 = [&]() {
        native::save_push_screen_history((s32) nm::menu_screen(), (s32) (nm::view::MenuScreenView(arg0).cursor()));
        options_page = 3;
        next_screen = native::pmc_open_options_page(options_page);
    };
    is_valid_screen = (u32) next_screen < 0x2BU;
    if (is_valid_screen != 0) {
        // Screens with no special handling simply pop the history.
        switch (next_screen) {                           
        case 41:                                    
        case 40:                                    
        case 39:                                    
        case 38:                                    
        case 37:                                    
        case 36:                                    
        case 35:                                    
        case 34:                                    
        case 33:                                    
        case 32:                                    
        case 31:                                    
        case 30:                                    
        case 28:                                    
        case 27:                                    
        case 26:                                    
            if (native::roster_sel_in_pack_wrestlers()) {
                next_screen = native::roster_sel_exit_to_pack_grid();
                break;
            }
            next_screen = 0x200;
            break;
        case 25:                                    
        case 24:                                    
        case 20:                                    
        case 19:                                    
        case 18:                                    
        case 17:                                    
        case 16:                                    
        case 14:                                    
        case 11:                                    
        case 8:                                     
        case 1:                                     
            next_screen = 0x200;
            break;
        // Results screen: collapse an open option first; otherwise award a title if one
        // was won, or move on to the after-match screen.
        case 29:                                    
            current_screen = nm::menu_screen();
            nm::actor_mode_3() = -1;
            nm::actor_mode_2() = -1;
            nm::actor_mode_1() = -1;
            nm::actor_modes() = -1;
            if ((current_screen == 0x18) && (row_choice = (nm::view::MenuRowView(arg1).choice()), (row_choice > 0))) {
                nm::view::MenuRowView(arg1).choice() = 0;
            } else if (native::gam_find_title_match_winner() != 0) {
                next_screen = nm_arg<s32>(native::ssd_award_title_after_match());
            } else {
                next_screen = native::glc_screen_after_match();
            }
            break;
        // Match and rules related pages: go back to the card page (screen 15) when the
        // menus are in card mode, otherwise to the main menu page.
        case 7:                                     
            menu_context = native::ovl_menu_context();
            next_screen = 0xF;
            if (menu_context == 2) {
                history_count = nm::screen_history_count();
                dec_screen_history_if_pos();
            } else {
                next_screen = 0x200;
                if (native::ovl_menu_context() != 2) {
                    open_pending_page();
                }
            }
            break;
        case 5:                                     
        case 9:                                     
            next_screen = 0x200;
            if (native::ovl_menu_context() != 2) {
                open_pending_page();
            }
            break;
        case 6:                                     
        case 13:                                    
        case 22:                                    
            open_pending_page();
            break;
        case 23:                                    
            story_moving = nm::story_page_moving();
            if (story_moving != 1) {
                if (story_moving == 2) {
                    open_pending_page();
                    break;
                }
            } else {
                native::save_push_screen_history((s32) nm::menu_screen(), (s32) (nm::view::MenuScreenView(arg0).cursor()));
                options_page = 2;
                next_screen = nm_arg<s32>(native::pmc_open_options_page(options_page));
            }
            break;
        // Tournament bracket page: back cancels the current bracket action, returns the
        // cursor to the bracket's command row, or leaves according to the focused row.
        case 10:                                    
            row_def = (static_cast<s32>(P<void>(nm::view::MenuRowView(arg1).def()).a));
            if ((s32) (nm::view::MenuRowDefView(row_def).action()) == 0x44B) {
                grid_column = nm::keyboard_grid_column();
                tournament_action = -0x44B;
                if (grid_column < 0) {
                    target_row = 0x14;
                    if ((s32) nm::tournament_phase() == 2) {
                        page_data = (static_cast<s32>(P<void>(nm::view::MenuScreenView(arg0).rows()).a));
                        has_bracket_flag = (s32) nm::view::MenuRowView(page_data).kind_data() != 0;
                        target_row = ((-has_bracket_flag) & 0x16) | 0x14;
                    }
                    nm::bracket_entrant_a() = -1;
                } else {
                    next_screen = native::gce_tournament_page_action(tournament_action);
                }
            } else {
                row_label = (nm::view::MenuRowView(arg1).label());
                label_offset = row_label - 0x619;
                in_label_range = label_offset < 0x31U;
                label_table_offset = label_offset * 4;
                if (in_label_range != 0) {
                    switch (row_label) {           
                    case 0x647:                     
                    case 0x646:                     
                    case 0x645:                     
                    case 0x644:                     
                    case 0x643:                     
                    case 0x641:                     
                    case 0x640:                     
                    case 0x63F:                     
                    case 0x63E:                     
                    case 0x63D:                     
                    case 0x63C:                     
                    case 0x63B:                     
                    case 0x63A:                     
                    case 0x639:                     
                    case 0x638:                     
                    case 0x637:                     
                    case 0x636:                     
                    case 0x635:                     
                    case 0x634:                     
                    case 0x633:                     
                    case 0x632:                     
                    case 0x631:                     
                    case 0x630:                     
                    case 0x62F:                     
                    case 0x62E:                     
                    case 0x62D:                     
                    case 0x62C:                     
                    case 0x62B:                     
                    case 0x62A:                     
                    case 0x629:                     
                    case 0x628:                     
                    case 0x627:                     
                    case 0x626:                     
                    case 0x625:                     
                    case 0x624:                     
                    case 0x623:                     
                    case 0x622:                     
                    case 0x621:                     
                    case 0x620:                     
                    case 0x61F:                     
                    case 0x61E:                     
                    case 0x61D:                     
                    case 0x61C:                     
                    case 0x61B:                     
                        open_options_page_3();
                        break;
                    case 0x61A:                     
                    case 0x619:                     
                        open_pending_page();
                        break;
                    case 0x642:                     
                    case 0x648:                     
                    case 0x649:                     
                        tournament_action = -0x44A;
                        next_screen = native::gce_tournament_page_action(tournament_action);
                        break;
                    }
                } else {
                    open_options_page_3();
                }
            }
            break;
        // Rules page: where back leads depends on the menu context (exhibition, card,
        // story, other).
        case 21:                                    
            ctx_ret = native::ovl_menu_context();
            active_context = ctx_ret;
            is_low_context = active_context < 4;
            if (active_context != 3) {
                if (is_low_context != 0) {
                    next_screen = 0xF;
                    if (active_context != 2) {
                        open_pending_page();
                        break;
                    }
                    saved_history_count = nm::screen_history_count();
                    if (saved_history_count > 0) {
                        nm::screen_history_count() = (s16) (saved_history_count - 1);
                    }
                    updated_history_count = nm::screen_history_count();
                    prev_history_screen = nm::ref<u8>(nm::addr::screen_history_prev + static_cast<u32>(updated_history_count * 2));
                    if (prev_history_screen == 7) {
                        popped_history_count = updated_history_count - 1;
                        if (updated_history_count > 0) {
                            nm::screen_history_count() = (s16) popped_history_count;
                        }
                    }
                } else {
                    if (active_context != 8) {
                        open_pending_page();
                        break;
                    }
                }
            } else {
                next_screen = 0x200;
                if (native::mn_previous_screen(0) != 0x12) {
                    open_pending_page();
                    break;
                }
            }
            break;
        case 12:                                    
            screen12_context = native::ovl_menu_context();
            next_screen = 0xF;
            if (screen12_context == 2) {
                history_count = nm::screen_history_count();
                dec_screen_history_if_pos();
            } else {
                open_pending_page();
            }
            break;
        // Card page: back first leaves an edit sub-mode (moving the cursor to row 9 or 10),
        // then asks the card edit action to back out, and only then leaves the page.
        case 15: {
            selected_row = (nm::view::MenuScreenView(arg0).cursor());
            is_upper_row = selected_row < 9;
            bool handled = false;
            if (is_upper_row != 0) {
                button_label_flags = nm::button_row_label_set();
                if (button_label_flags != 0) {
                    target_row = 9;
                    handled = true;
                }
            }
            if (!handled) {
                has_label_bit_200 = (s32) nm::button_row_label_set() & 0x200;
                if (has_label_bit_200 != 0) {
                    if (selected_row == 0xA) {
                        target_row = 9;
                        handled = true;
                    }
                }
            }
            if (!handled) {
                has_label_bit_400 = (s32) nm::button_row_label_set() & 0x400;
                if (has_label_bit_400 != 0) {
                    if ((nm::view::MenuScreenView(arg0).cursor()) == 9) {
                        target_row = 0xA;
                        handled = true;
                    }
                }
            }
            if (!handled) {
                has_label_bit_100 = (s32) nm::button_row_label_set() & 0x100;
                if (has_label_bit_100 != 0) {
                    native::save_push_screen_history((s32) nm::menu_screen(), (s32) (nm::view::MenuScreenView(arg0).cursor()));
                    next_screen = nm_arg<s32>(native::gce_card_page_edit_action(0x643));
                } else {
                    remaining_history = nm::screen_history_count();
                    next_screen = 0x200;
                    if (remaining_history == 0) {
                        native::save_push_screen_history((s32) nm::menu_screen(), (s32) (nm::view::MenuScreenView(arg0).cursor()));
                        options_page = 1;
                        next_screen = native::pmc_open_options_page(options_page);
                    }
                }
            }
            break;
        }
        }
    } else {
        next_screen = 0x200;
    }
    // Apply a cursor jump requested above and queue the "back" sound if the screen changes.
    if (target_row >= 0) {
        sound_screen = nm::menu_screen();
        nm::menu_sound() = 0x401;
        nm::view::MenuScreenView(nm::addr::menu_records)[sound_screen].cursor() = target_row;
    }
    if (next_screen != (s32) nm::menu_screen()) {
        nm::menu_sound() = 0x403;
    }
    return (s32) next_screen;
}

// func_8010DAF8 (do_menu_action)
// The central menu action dispatcher: performs the action code of a confirmed menu
// row (arg1, 0x400..0x464) for the screen record arg0 and returns the next screen
// (or 0x200 to go back). Covers the title screen, main menu pages, match type and
// rules pages, wrestler select, tournament, card, title history, data pages and the
// whole wrestler editor. A sound for the action is queued at the end.
s32 impl_do_menu_action(P<void> arg0, s32 arg1, s32 arg2) {
    s32 toggle_menu_screen;
    s32 data_tab_row;
    s32 belt_row;
    s32 cur_select_row;
    s32 list_menu_screen;
    s32 copy_superstar_id;
    s32 move_choice_history;
    s32 parts2_history;
    s32 parts1_history;
    s32 exit_parts_history;
    s32 number_history_count;
    s32 pick_row_idx;
    s32 next_free_costume;
    s32 active_select_row;
    s32 cur_menu_screen;
    s32 list_history_count;
    s32 toggle_history_count;
    s32 slide_speed_a;
    s32 bracket_speed_a;
    s32 slide_speed_b;
    s32 bracket_speed_b;
    s32 card_slot_active;
    s32 after_match_screen;
    s32 toggle_flag_history;
    s32 selected_row;
    s32 back_btn_history;
    s32 state4_history;
    s32 save_prompt_history;
    s32 edit_superstar_id;
    s32 no_edits_history;
    s32 preview_row_idx;
    s32 param_cancel_history;
    s32 card_history_count;
    s32 next_screen;
    s32 history_count_back;
    s32 history_count_pop;
    s32 placed_picks_count;
    s32 half_sliding_flag;
    s32 cur_save_kind;
    s32 rules_ctx_check;
    s32 rules_prev_screen;
    s32 rules_ctx_ret;
    s32 rules_no_win;
    s32 title_rules_no_win;
    s32 tournament_ret;
    s32 card_ctx_ret;
    s32 set_copy_pick_ret;
    s32 has_edits;
    s32 save_prompt_ret;
    s32 select_back_ret;
    s32 refresh_preview_ret;
    s32 move_choice_screen;
    s32 prev_screen;
    s32 arena_ctx_ret;
    s32 number_ctx_ret;
    s32 pick_menu_ctx;
    s32 free_costume_ret;
    s32 nearest_row_ret;
    s32 in_action_range;
    s32 preview_actor_mode;
    s32 dec_parts1_history;
    s32 next_param_mode;
    s32 dec_param_cancel_history;
    s32 arena_choice;
    s32 dec_history_back;
    s32 dec_card_history;
    s32 arena_page_memory;
    s32 is_low_number_ctx;
    s32 dec_number_history;
    s32 dec_history_pop;
    s32 row_locked_flags;
    s32 updated_row_flags;
    s32 screen_rel_1a;
    s32 is_roster_subscreen;
    s32 dec_list_history;
    s32 menu_palette_id;
    s32 is_special_match_rule;
    s32 is_low_rules_ctx;
    s32 is_team_match;
    s32 needs_no_team_sizes;
    s32 has_saved_tournament;
    s32 title_is_team_match;
    s32 title_few_picks;
    s32 cur_match_flags;
    s32 updated_match_flags;
    s32 has_more_slots;
    s32 in_subpage_range;
    s32 subpage_table_offset;
    s32 copy_pick_offset;
    s32 next_picks_placed;
    s32 dec_back_btn_history;
    s32 edit_pick_offset;
    s32 flagged_save_kind;
    s32 field_row_offset;
    s32 is_low_match_ctx;
    s32 choice_list_hi2_shifted;
    s32 part_row_offset;
    s32 rules_menu_ctx;
    s32 match_menu_ctx;
    s32 arena_menu_ctx;
    s32 number_menu_ctx;
    s32 rules_ctx;
    s32 pick_slot_offset;
    s32 reset_choices_from;
    s32 title_history_cmd;
    s32 title_save_cmd;
    s32 new_select_row;
    s32 sound_action;
    s32 pending_sound;
    s32 toggled_row_flags;
    s32 has_post_sound;
    s32 post_menu_sound;
    s32 pick_slot;
    s32 param_choice_s8;
    s32 row_choice_val;
    s32 card_match_idx;
    s32 card_slot_idx;
    s32 prev_remembered_choice;
    s32 player_row_label;
    s32 card_action_label;
    s32 card_edit_label;
    s32 costume_pick_slot;
    s32 editor_kind_data;
    s32 move_choice_id;
    s32 title_row_label;
    s32 data_row_label;
    s32 active_superstar;
    s32 select_row_label;
    s32 param_list_mode;
    s32 overlay_costume_word;
    s32 selected_superstar;
    u32 card_venue_row;
    s32 team_size_mode;
    s32 row_flags;
    u32 selected_costume_u16;
    s32 cur_card_mode;
    u32 card_edit_mode;
    u32 saved_card_history;
    s32 editor_subpage_label;
    u32 selected_row_u16;
    s32 profile_has_choice_list;
    s32 choice_list_hi;
    s32 choice_list_hi2;
    u32 remembered_player_row;
    s32 editor_row_flags;
    s32 copy_pick_slot;
    s32 choice_list_lo;
    s32 choice_list_lo2;
    s32 move_choice_base;
    u32 row_costume_masked;
    u32 field_editor_id;
    u32 action_offset;
    u32 subpage_label_offset;
    u32 sound_index;
    s32 saved_venue;
    s32 preview_submode;
    s32 move_choice_delta;
    s32 param_choice_u8;
    u32 pending_page_byte;
    s32 overlay_costume_byte;
    P<void> editor_rows_base;
    P<void> preview_rows_base;
    P<void> overlay_rows_a;
    P<void> profile_rows_p1;
    P<void> profile_rows_p2;
    P<void> rows_base;
    P<void> pick_row_ptr;
    P<void> editor_row_ptr;
    P<void> preview_row_ptr;
    P<void> preview_page_data;
    P<void> field_row_ptr;
    P<void> profile_rows_base;
    P<void> part_row_ptr;
    P<void> overlay_rows_b;
    P<void> selected_row_ptr;

    next_screen = nm::menu_screen();
    rows_base = nm::view::MenuScreenView(arg0).rows();
    action_offset = arg1 - 0x400;
    in_action_range = action_offset < 0x65U;
    sound_action = -1;
    enum class PostAction { FromS5, FromV1, AlreadyComputed };
    PostAction post_action = PostAction::FromS5;
    auto finish_sound = [&]() {
        nm::menu_sound() = pending_sound;
        post_action = PostAction::FromS5;
    };
    auto finish_pop_history_or_s5 = [&]() {
        if (history_count_pop > 0) {
            dec_history_pop = history_count_pop - 1;
            nm::screen_history_count() = (s16) dec_history_pop;
            sound_index = -0x403U;
            post_action = PostAction::FromV1;
        } else {
            post_action = PostAction::FromS5;
        }
    };
    auto finish_pop_history_back = [&]() {
        if (history_count_back > 0) {
            dec_history_back = history_count_back - 1;
            nm::screen_history_count() = (s16) dec_history_back;
        }
        next_screen = 0x200;
        post_action = PostAction::FromS5;
    };
    auto finish_open_field_editor = [&]() {
        next_screen = native::sls_open_field_editor((s32) field_editor_id);
        post_action = PostAction::FromS5;
    };
    auto finish_clear_actor_modes = [&]() {
        nm::actor_mode_3() = -1;
        nm::actor_mode_2() = -1;
        nm::actor_mode_1() = -1;
        nm::actor_modes() = -1;
        sound_index = -0x403U;
        post_action = PostAction::FromV1;
    };
    auto finish_rules_start_match = [&]() {
        next_screen = 0x19;
        native::gce_set_match_flags_from_kind();
        sound_index = -0x403U;
        post_action = PostAction::FromV1;
    };
    auto finish_rules_no_win = [&]() {
        native::title_save_screen(0x403, 0x1A);
        sound_index = -0x403U;
        post_action = PostAction::FromV1;
    };
    auto finish_category_8_unlock = [&]() {
        next_screen = native::lkd_layout_title_page_rows(0x1A);
        post_action = PostAction::FromS5;
    };
    auto finish_init_team_size_rows = [&]() {
        next_screen = native::ama_init_team_size_rows(0);
        post_action = PostAction::FromS5;
    };
    auto run_rules_fallback = [&]() {
        rules_ctx_ret = native::ovl_menu_context();
        rules_menu_ctx = rules_ctx_ret;
        if ((rules_menu_ctx == 2) && ((s32) nm::card_mode() == rules_menu_ctx)) {
            finish_rules_start_match();
            return;
        }
        nm::remembered_choice_3() = 1;
        native::gce_set_match_flags_from_kind();
        if (native::save_any_category_8_unlocked() == 0) {
            native::caa_apply_remembered_match_settings();
            rules_no_win = native::awa_rules_leave_no_way_to_win(nm::addr::rules_page_choices);
            if (rules_no_win == 0) {
                is_team_match = (s32) nm::match_type() & 0x10000;
                next_screen = 0x1A;
                if (is_team_match != 0) {
                    needs_no_team_sizes = (s32) nm::picks_wanted() < 5;
                    if (needs_no_team_sizes == 0) {
                        finish_init_team_size_rows();
                        return;
                    }
                }
                post_action = PostAction::FromS5;
                return;
            }
            finish_rules_no_win();
        } else {
            finish_category_8_unlock();
        }
    };
    if (in_action_range != 0) {
        // Dispatch on the action code. The first group of codes has no action of its own.
        switch (arg1) {                             
        case 0x463:                                 
        case 0x454:                                 
        case 0x453:                                 
        case 0x452:                                 
        case 0x451:                                 
        case 0x450:                                 
        case 0x44E:                                 
        case 0x449:                                 
        case 0x448:                                 
        case 0x447:                                 
        case 0x445:                                 
        case 0x436:                                 
        case 0x435:                                 
        case 0x434:                                 
        case 0x433:                                 
        case 0x42C:                                 
        case 0x42B:                                 
        case 0x42A:                                 
        case 0x426:                                 
        case 0x424:                                 
        case 0x423:                                 
        case 0x422:                                 
        case 0x421:                                 
        case 0x41D:                                 
        case 0x41A:                                 
        case 0x419:                                 
        case 0x418:                                 
        case 0x415:                                 
        case 0x414:                                 
        case 0x412:                                 
        case 0x411:                                 
        case 0x410:                                 
        case 0x40B:                                 
        case 0x40A:                                 
        case 0x409:                                 
            post_action = PostAction::FromS5;
            break;
        // 0x401: back to the pending main menu page.
        case 0x401:                                 
            next_screen = nm::pending_page_change();
            native::otf_open_main_menu_page((s32) next_screen);
            pending_page_byte = (u8) static_cast<u8>(nm::pending_page_change());
            nm::page_colour() = 1;
            menu_palette_id = pending_page_byte + 4;
            nm::menu_byte_9461() = (s8) menu_palette_id;
            sound_index = -0x403U;
            post_action = PostAction::FromV1;
            break;
        // 0x402 and 0x40D..0x40F, 0x404..0x406: main menu entries that start a mode. Each
        // sets the menu context, clears the picks and remembered choices, and goes to that
        // mode's first screen (tournament and story entries may resume saved progress).
        case 0x402:                                 
            nm::pending_page_change() = 2;
            nm::menu_context() = 0;
            next_screen = 7;
            native::eng_clear_picks();
            native::maf_reset_remembered_choices(0);
            sound_action = 0x402;
            post_action = PostAction::FromS5;
            break;
        case 0x40D:                                 
            nm::pending_page_change() = 2;
            nm::menu_context() = 4;
            next_screen = 7;
            native::eng_clear_picks();
            native::maf_reset_remembered_choices(0);
            sound_action = 0x40D;
            post_action = PostAction::FromS5;
            break;
        case 0x40E:                                 
            nm::pending_page_change() = 2;
            nm::menu_context() = 5;
            next_screen = 7;
            native::eng_clear_picks();
            native::maf_reset_remembered_choices(0);
            sound_action = 0x40E;
            post_action = PostAction::FromS5;
            break;
        case 0x40F:                                 
            nm::pending_page_change() = 2;
            nm::menu_context() = 6;
            next_screen = 7;
            native::eng_clear_picks();
            native::maf_reset_remembered_choices(0);
            sound_action = 0x40F;
            post_action = PostAction::FromS5;
            break;
        case 0x404:                                 
            nm::pending_page_change() = 2;
            nm::menu_context() = 1;
            next_screen = 7;
            native::eng_clear_picks();
            native::maf_reset_remembered_choices(0);
            sound_action = 0x404;
            post_action = PostAction::FromS5;
            break;
        case 0x405:                                 
            nm::pending_page_change() = 4;
            nm::front_end_sequence() = 0x70;
            nm::return_screen() = 4;
            sound_action = 0x405;
            post_action = PostAction::FromS5;
            break;
        case 0x408:                                 
            nm::pending_page_change() = 2;
            native::eng_clear_picks();
            nm::menu_context() = 3;
            has_saved_tournament = native::save_load_saved_progress();
            native::maf_reset_remembered_choices(0);
            next_screen = 7;
            if (has_saved_tournament != 0) {
                native::tfs_start_tournament();
                native::save_load_story_in_progress();
                next_screen = native::gce_tournament_page_action(-0x61A);
            } else {
                nm::entrant_count() = 0x10;
                nm::bracket_entrant_a() = 0;
                nm::bracket_entrant_b() = 0;
            }
            sound_index = 6;
            post_action = PostAction::FromV1;
            break;
        case 0x406:                                 
            nm::pending_page_change() = 2;
            native::maf_reset_remembered_choices(3);
            nm::front_end_sequence() = 0x74;
            native::eng_clear_picks();
            nm::page_to_open() = 0xF;
            sound_index = 4;
            post_action = PostAction::FromV1;
            break;
        case 0x403:                                 
            nm::pending_page_change() = 3;
            native::eng_clear_picks();
            pick_slot = 0;
            pick_slot_offset = 0;
            nm::menu_context() = 7;
            nm::match_type() = 0x20;
            do {
                if (pick_slot != 0) {
                    pick_slot += 1;
                    nm::ref<s8>(nm::addr::select_pick_controller + static_cast<u32>(pick_slot_offset)) = 0;
                } else {
                    pick_slot += 1;
                    nm::ref<s8>(nm::addr::select_pick_controller) = 1;
                }
                has_more_slots = pick_slot < 4;
                pick_slot_offset += 0xC;
            } while (has_more_slots != 0);
            next_screen = 5;
            sound_action = 0x403;
            post_action = PostAction::FromS5;
            break;
        // 0x407: options. 0x40C: resume a saved story. 0x429: run a story node.
        case 0x407:                                 
            nm::pending_page_change() = 4;
            sound_action = 0x407;
            native::eng_clear_picks();
            nm::menu_context() = 0xA;
            next_screen = native::pmc_open_options_page(0);
            post_action = PostAction::FromS5;
            break;
        case 0x40C:                                 
            nm::pending_page_change() = 3;
            native::eng_clear_picks();
            nm::menu_context() = 8;
            next_screen = native::save_resume_story();
            if (next_screen == 0x17) {
                native::tfs_set_button_row_labels(0x103);
            }
            native::aud_play_menu_sound(0x427);
            sound_index = -0x403U;
            post_action = PostAction::FromV1;
            break;
        case 0x429:                                 
            next_screen = native::gcf_run_story_node(arg2);
            post_action = PostAction::FromS5;
            break;
        // 0x413..0x417: match type chosen; set the type and continue to the player page or
        // the number page, then on to wrestler select.
        case 0x413:                                 
            nm::menu_context() = 0xF;
            nm::mode_number() = 0x10;
            nm::entrant_count() = 0x10;
            nm::title_on_the_line() = -1;
            next_screen = 7;
            native::eng_clear_picks();
            sound_index = -0x403U;
            post_action = PostAction::FromV1;
            break;
        case 0x416:                                 
            native::eng_clear_picks();
            native::menus_set_match_type();
            prev_remembered_choice = nm::remembered_choices();
            selected_row = nm::view::MenuScreenView(arg0).cursor();
            if (prev_remembered_choice != selected_row) {
                reset_choices_from = 2;
                if (native::ovl_menu_context() == 2) {
                    reset_choices_from = 4;
                }
                native::maf_reset_remembered_choices(reset_choices_from);
            }
            selected_row_u16 = (u16) static_cast<u16>(nm::view::MenuScreenView(arg0).cursor());
            nm::remembered_choices() = (s8) selected_row_u16;
            match_menu_ctx = native::ovl_menu_context();
            is_low_match_ctx = match_menu_ctx < 3;
            if (match_menu_ctx != 2) {
                if (is_low_match_ctx != 0) {
                    if (match_menu_ctx != 1) {
                        next_screen = nm_arg<s32>(native::agm_init_player_page());
                    } else {
                        next_screen = nm_arg<s32>(native::hooks_number_setup());
                    }
                } else {
                    if (match_menu_ctx != 3) {
                        next_screen = nm_arg<s32>(native::agm_init_player_page());
                    } else {
                        next_screen = nm_arg<s32>(native::hooks_number_setup());
                    }
                }
            } else {
                next_screen = 0x15;
            }
            post_action = PostAction::FromS5;
            break;
        case 0x417:                                 
            player_row_label = (nm::view::MenuRowView(arg2).label());
            next_screen = 5;
            native::ctrl_set_pick_controllers_and_reset_select((s32) player_row_label);
            remembered_player_row = (u16) static_cast<u16>(nm::view::MenuScreenView(arg0).cursor());
            nm::remembered_player() = (s8) remembered_player_row;
            sound_index = -0x403U;
            post_action = PostAction::FromV1;
            break;
        // 0x41E: leave the match set-up, back to wherever it was entered from.
        case 0x41E:                                 
            arena_choice = (s32) (nm::view::MenuRowView(arg2).label_index()) & 0xF;
            nm::ref<s8>(nm::addr::select_arena) = (s8) arena_choice;
            prev_screen = native::mn_previous_screen(1);
            if (prev_screen == 0x15) {
                history_count_back = nm::screen_history_count();
                finish_pop_history_back();
                break;
            }
            arena_ctx_ret = native::ovl_menu_context();
            arena_menu_ctx = arena_ctx_ret;
            if (arena_menu_ctx != 2) {
                next_screen = 0x15;
                if (arena_menu_ctx == 3) {
                    nm::menu_sound() = 0x402;
                }
            } else {
                card_venue_row = (u16) static_cast<u16>(nm::view::MenuScreenView(arg0).cursor());
                card_history_count = nm::screen_history_count();
                nm::ref<s8>(nm::addr::card_venue) = (s8) card_venue_row;
                if (card_history_count > 0) {
                    dec_card_history = card_history_count - 1;
                    nm::screen_history_count() = (s16) dec_card_history;
                }
                next_screen = native::gce_card_page_edit_action(-0x510E);
                nm::menu_sound() = 0x402;
            }
            arena_page_memory = (s32) (nm::view::MenuRowView(arg2).label_index()) & 0xF;
            nm::page_memory() = (s8) arena_page_memory;
            sound_index = -0x403U;
            post_action = PostAction::FromV1;
            break;
        // 0x455..0x459: title history and data page actions.
        case 0x455:                                 
            title_history_cmd = (nm::view::MenuRowView(arg2).label()) & 0x7F;
            next_screen = native::gla_title_history_action(title_history_cmd);
            post_action = PostAction::FromS5;
            break;
        case 0x456:                                 
            title_row_label = (nm::view::MenuRowView(arg2).label());
            nm::menu_sound() = 0x401;
            next_screen = native::gla_title_history_action((s32) title_row_label);
            sound_index = -0x403U;
            if (next_screen == 0x464) {
                next_screen = native::glc_screen_after_match();
                post_action = PostAction::FromS5;
            } else {
                post_action = PostAction::FromV1;
            }
            break;
        case 0x457:                                 
            title_history_cmd = 0xE;
            next_screen = native::gla_title_history_action(title_history_cmd);
            post_action = PostAction::FromS5;
            break;
        case 0x458:                                 
            data_row_label = (nm::view::MenuRowView(arg2).label());
            next_screen = native::lkd_data_page_action((s32) data_row_label);
            pending_sound = 0x402;
            finish_sound();
            break;
        case 0x459:                                 
            next_screen = native::lkd_data_page_action(5);
            post_action = PostAction::FromS5;
            break;
        // 0x41B/0x41C: team sizes and entrant count confirmed.
        case 0x41B:                                 
            team_size_mode = nm::view::MenuScreenView(arg0).moving();
            next_screen = 0x19;
            if (team_size_mode == 0) {
                next_screen = native::sls_store_team_sizes(-1);
            }
            post_action = PostAction::FromS5;
            break;
        case 0x41C:                                 
            native::hooks_number_confirm();
            number_ctx_ret = native::ovl_menu_context();
            number_menu_ctx = number_ctx_ret;
            is_low_number_ctx = number_menu_ctx < 3;
            if (number_menu_ctx != 2) {
                if (is_low_number_ctx != 0) {
                    sound_index = -0x403U;
                    if (number_menu_ctx == 1) {
                        next_screen = native::agm_init_player_page();
                        post_action = PostAction::FromS5;
                    } else {
                        post_action = PostAction::FromV1;
                    }
                } else {
                    if (number_menu_ctx == 3) {
                        next_screen = 5;
                        post_action = PostAction::FromS5;
                    } else {
                        sound_index = -0x403U;
                        post_action = PostAction::FromV1;
                    }
                }
            } else {
                number_history_count = nm::screen_history_count();
                if (number_history_count > 0) {
                    dec_number_history = number_history_count - 1;
                    nm::screen_history_count() = (s16) dec_number_history;
                }
                next_screen = 0x200;
                native::tfs_set_card_progress_buttons();
                pending_sound = 0x402;
                finish_sound();
            }
            break;
        // 0x427/0x428: choose a belt for a title match; start a new story.
        case 0x427:                                 
            belt_row = nm::view::MenuScreenView(arg0).cursor();
            next_screen = native::brc_choose_belt_and_go_to_select((s32) belt_row);
            post_action = PostAction::FromS5;
            break;
        case 0x428:                                 
            if (native::str_length(P<s8>(native::menu_superstar_name(0xC00, 0))) != 0) {
                nm::ref<s8>(nm::addr::story_belt) = 7;
                nm::ref<s16>(nm::addr::select_picks) = 0xC00;
                nm::ref<s8>(nm::addr::select_pick_costume) = 0;
                next_screen = native::lkd_start_new_story();
            }
            history_count_pop = nm::screen_history_count();
            finish_pop_history_or_s5();
            break;
        // 0x41F: a wrestler confirmed on Superstar Select (or a Game/Pack tile selected on Level 0).
        // Rejects a costume already taken, stores the pick, and either finishes the select or moves on to the next pick.
        case 0x41F:                                 
            selected_row_ptr = ((s32) nm::view::MenuScreenView(arg0).cursor() * 0x88) + rows_base;
            row_flags = nm::view::MenuRowView(selected_row_ptr).flags();
            selected_superstar = nm::view::MenuRowView(selected_row_ptr).kind_data();
            row_locked_flags = row_flags & 0xF;
            if (row_locked_flags == 0 && ((static_cast<u32>(selected_superstar) & 0xF000u) == 0xF000u)) {
                // Level 0 Game/Pack Grid: drill seamlessly into this pack's wrestlers (no screen_history push).
                history_count_pop = nm::screen_history_count();
                if (history_count_pop > 0) {
                    nm::screen_history_count() = (s16)(history_count_pop - 1);
                }
                next_screen = native::roster_sel_enter_pack(static_cast<s32>(static_cast<u32>(selected_superstar) & 0x0FFFu));
                pending_sound = 0x402;
                finish_sound();
                break;
            }
            if (row_locked_flags == 0) {
                if (native::chs_costume_taken((s32) selected_superstar, (s32) nm::select_costume()) == 0) {
                    pick_menu_ctx = native::ovl_menu_context();
                    if (pick_menu_ctx != 0xC) {
                        native::sh_set_pick(nm::picks_placed(), (s32) selected_superstar, (s32) nm::select_costume());
                    }
                    pick_row_idx = nm::view::MenuScreenView(arg0).cursor();
                    pick_row_ptr = rows_base + (pick_row_idx * 0x88);
                    next_screen = native::maf_finish_select_and_pick_next_screen();
                    // Item 7: Keep the current wrestler pack open for consecutive selections (do not
                    // kick back to Level-0 pack grid after each pick); Back (B) returns to pack list.
                    if (next_screen != nm::menu_screen() && (next_screen == 0x1A || next_screen == 0x1B)) {
                        nm::screen_changed() = 1;
                    }
                    free_costume_ret = native::gta_first_free_costume((s32) selected_superstar);
                    next_free_costume = free_costume_ret;
                    nm::select_costume() = next_free_costume;
                    if (next_free_costume & 0x8000) {
                        updated_row_flags = (s32) nm::view::MenuRowView(pick_row_ptr).flags() | 4;
                        nm::view::MenuRowView(pick_row_ptr).flags() = (u16) updated_row_flags;
                        cur_select_row = nm::view::MenuScreenView(arg0).cursor();
                        nearest_row_ret = native::brc_nearest_selectable_row((s32) cur_select_row, (s32) arg0);
                        new_select_row = nearest_row_ret;
                        if (new_select_row >= 0) {
                            nm::view::MenuScreenView(arg0).cursor() = (s16) new_select_row;                            new_select_row = -2;
                        }
                        active_select_row = nm::view::MenuScreenView(arg0).cursor();
                        active_superstar = nm::view::MenuRowView(nm::view::MenuScreenView(arg0).rows())[active_select_row].kind_data();
                        nm::select_costume() = nm_arg<s32>(native::gta_first_free_costume((s32) active_superstar));
                    } else {
                        row_costume_masked = nm::view::MenuRowView(pick_row_ptr).label() & 0xFFFC;
                        nm::view::MenuRowView(pick_row_ptr).label() = row_costume_masked;
                        selected_costume_u16 = static_cast<u16>(nm::select_costume());
                        nm::view::MenuRowView(pick_row_ptr).label() = (u16) (row_costume_masked | (s32) (selected_costume_u16 & 3));
                        new_select_row = nm::view::MenuScreenView(arg0).cursor();
                    }
                    screen_rel_1a = next_screen - 0x1A;
                    if (new_select_row == -1) {
                        is_roster_subscreen = (u32) screen_rel_1a < 2U;
                        if (is_roster_subscreen != 0) {
                            cur_menu_screen = nm::menu_screen();
                            if (next_screen == cur_menu_screen) {
                                next_screen = native::roster_select_step_page(1);
                                nm::select_half_sliding() = 1;
                            } else {
                                native::roster_select_step_page(2);
                            }
                        }
                    } else {
                    }
                    half_sliding_flag = nm::select_half_sliding();
                    native::awa_position_select_halves(half_sliding_flag);
                    pending_sound = 0x402;
                    finish_sound();
                    break;
                }
            }
            history_count_pop = nm::screen_history_count();
            finish_pop_history_or_s5();
            break;
        // 0x420: the select screen's name-list row.
        case 0x420:                                 
            select_row_label = (nm::view::MenuRowView(arg2).label());
            if ((select_row_label & 0xFF00) == 0x3200) {
                if ((select_row_label & 0x80) != 0) {
                    list_menu_screen = nm::menu_screen();
                    native::roster_select_page_list((s32) list_menu_screen);
                    list_history_count = nm::screen_history_count();
                    if (list_history_count > 0) {
                        dec_list_history = list_history_count - 1;
                        nm::screen_history_count() = (s16) dec_list_history;
                    }
                    next_screen = nm::menu_screen();
                    sound_index = -0x403U;
                    post_action = PostAction::FromV1;
                } else {
                    nm::actor_mode_3() = -1;
                    nm::actor_mode_2() = -1;
                    nm::actor_mode_1() = -1;
                    nm::actor_modes() = -1;
                    field_editor_id = 0x510B;
                    finish_open_field_editor();
                }
            } else {
                if ((nm::view::MenuRowView(arg2).kind_data()) == 0x8000) {
                    next_screen = native::maf_finish_select_and_pick_next_screen();
                    post_action = PostAction::FromS5;
                } else {
                    toggle_menu_screen = nm::menu_screen();
                    native::ssd_toggle_select_page_list((s32) toggle_menu_screen);
                    toggle_history_count = nm::screen_history_count();
                    if (toggle_history_count > 0) {
                        nm::screen_history_count() = (s16) (toggle_history_count - 1);
                    }
                    pending_sound = 0x402;
                    finish_sound();
                }
            }
            break;
        // 0x425: rules page confirmed; apply the rules and continue (refusing rule sets
        // that leave no way to win).
        case 0x425:                                 
            nm::menu_sound() = 0x402;
            native::hooks_rules_apply(0);
            is_special_match_rule = (s32) nm::match_type() & 0x100000;
            if (is_special_match_rule == 0) {
                rules_ctx_check = native::ovl_menu_context();
                rules_ctx = rules_ctx_check;
                is_low_rules_ctx = rules_ctx < 4;
                if (rules_ctx != 3) {
                    if (is_low_rules_ctx != 0) {
                        if (rules_ctx != 2) {
                            run_rules_fallback();
                        } else {
                            cur_card_mode = nm::card_mode();
                            if (cur_card_mode != rules_ctx) {
                                card_match_idx = nm::card_current_match();
                                nm::remembered_choice_3() = 1;
                                nm::state::copy_preset_rules_from_rdram(static_cast<u32>(card_match_idx), nm::addr::rules_page_choices);
                                if (native::save_any_category_8_unlocked() == 0) {
                                    if (native::awa_rules_leave_no_way_to_win(nm::addr::rules_page_choices) == 0) {
                                        next_screen = 0x1A;
                                        post_action = PostAction::FromS5;
                                    } else {
                                        finish_rules_no_win();
                                    }
                                } else {
                                    finish_category_8_unlock();
                                }
                            } else {
                                finish_rules_start_match();
                            }
                        }
                    } else {
                        if (rules_ctx == 8) {
                            next_screen = 0x19;
                            native::gce_set_match_flags_from_kind();
                            nm::screen_history_count() = 0;
                            sound_index = -0x403U;
                            post_action = PostAction::FromV1;
                        } else {
                            run_rules_fallback();
                        }
                    }
                } else {
                    rules_prev_screen = native::mn_previous_screen(1);
                    if (rules_prev_screen == 0x12) {
                        history_count_back = nm::screen_history_count();
                        finish_pop_history_back();
                    } else {
                        run_rules_fallback();
                    }
                }
            } else {
                finish_rules_start_match();
            }
            break;
        // 0x45A: title match chosen from the championship list.
        case 0x45A:                                 
            native::wr_set_match_title_from_label((s32) (nm::view::MenuRowView(arg2).label()));
            if (native::ovl_menu_context() != 2) {
                native::caa_apply_remembered_match_settings();
            }
            title_rules_no_win = native::awa_rules_leave_no_way_to_win(nm::addr::rules_page_choices);
            if (title_rules_no_win != 0) {
                finish_rules_no_win();
                break;
            }
            title_is_team_match = (s32) nm::match_type() & 0x10000;
            next_screen = 0x1A;
            if (title_is_team_match != 0) {
                title_few_picks = (s32) nm::picks_wanted() < 5;
                sound_index = -0x403U;
                if (title_few_picks == 0) {
                    finish_init_team_size_rows();
                } else {
                    post_action = PostAction::FromV1;
                }
            } else {
                post_action = PostAction::FromS5;
            }
            break;
        // 0x44A..0x44F: tournament page actions and starting the match from the VS card.
        case 0x44A:                                 
            slide_speed_a = nm::select_slide_speed();
            if ((slide_speed_a != 0) || (bracket_speed_a = nm::bracket_scroll_speed(), (bracket_speed_a != 0))) {
                history_count_pop = nm::screen_history_count();
                finish_pop_history_or_s5();
                break;
            }
            tournament_ret = native::gce_tournament_page_action((s32) (nm::view::MenuRowView(arg2).label()));
            next_screen = tournament_ret;
            if ((s32) nm::menu_sound() < 0) {
                pending_sound = 0x413;
                finish_sound();
            } else {
                post_action = PostAction::FromS5;
            }
            break;
        case 0x44B:                                 
        case 0x44C:                                 
            slide_speed_b = nm::select_slide_speed();
            if ((slide_speed_b != 0) || (bracket_speed_b = nm::bracket_scroll_speed(), (bracket_speed_b != 0))) {
                history_count_pop = nm::screen_history_count();
                finish_pop_history_or_s5();
                break;
            }
            next_screen = native::gce_tournament_page_action(arg1);
            post_action = PostAction::FromS5;
            break;
        case 0x44D:                                 
            next_screen = 0x2A;
            native::gce_set_match_flags_from_kind();
            sound_index = -0x403U;
            post_action = PostAction::FromV1;
            break;
        case 0x44F:                                 
            if ((s32) (nm::view::MenuRowView(arg2).label()) == 0x734) {
                cur_match_flags = nm::match_flags();
                nm::front_end_sequence() = 0x69;
                updated_match_flags = cur_match_flags | 0x08000000;
                nm::match_flags() = updated_match_flags;
            } else {
                nm::vs_card_cursor() = 0;
                native::ctrl_set_slot_controllers_from_player_option((s32) (nm::view::MenuRowView(arg2).label()));
                native::gea_init_vs_card(0);
            }
            sound_index = -0x403U;
            post_action = PostAction::FromV1;
            break;
        // 0x45B..0x464: card, seeding, data-tab and after-match actions.
        case 0x45E:                                 
        case 0x45F:                                 
            card_ctx_ret = native::ovl_menu_context();
            if ((card_ctx_ret == 2) && (card_edit_mode = nm::card_mode(), (card_edit_mode == 0))) {
                card_action_label = (nm::view::MenuRowView(arg2).label());
                next_screen = nm_arg<s32>(native::caa_card_page_action((s32) card_action_label));
            } else {
                card_edit_label = (nm::view::MenuRowView(arg2).label());
                next_screen = nm_arg<s32>(native::gce_card_page_edit_action(card_edit_label & 0xFF7F));
            }
            post_action = PostAction::FromS5;
            break;
        case 0x460:                                 
            card_slot_idx = nm::card_current_match();
            nm::menu_context() = 2;
            card_slot_active = nm::view::PresetRecordView(nm::addr::card_entries + static_cast<u32>(card_slot_idx * 0x22)).superstar(0u);
            if (card_slot_active != 0) {
                nm::view::MenuRowView(arg2).list_top() = (s16) card_slot_idx;
            } else {
                nm::view::MenuRowView(arg2).list_top() = -1;
            }
            saved_card_history = (u16) nm::ref<u16>(nm::addr::screen_history_count);
            nm::card_match_history_count() = saved_card_history;
            next_screen = 7;
            native::eng_clear_picks();
            nm::title_on_the_line() = -1;
            native::maf_reset_remembered_choices(3);
            sound_index = -0x403U;
            post_action = PostAction::FromV1;
            break;
        case 0x45B:                                 
            field_editor_id = 0x5118;
            finish_open_field_editor();
            break;
        case 0x45C:                                 
        case 0x45D:                                 
            next_screen = native::caa_seeding_page_action(arg1);
            post_action = PostAction::FromS5;
            break;
        case 0x461:                                 
            data_tab_row = nm::view::MenuScreenView(arg0).cursor();
            next_screen = native::gta_switch_data_page_tab((s32) data_tab_row);
            post_action = PostAction::FromS5;
            break;
        case 0x464:                                 
            after_match_screen = nm::menu_screen();
            nm::actor_mode_3() = -1;
            nm::actor_mode_2() = -1;
            nm::actor_mode_1() = -1;
            nm::actor_modes() = -1;
            if ((after_match_screen == 0x18) && (row_choice_val = (nm::view::MenuRowView(rows_base).choice()), (row_choice_val > 0))) {
                nm::view::MenuRowView(rows_base).choice() = 0;
                post_action = PostAction::FromS5;
            } else {
                if (native::gam_find_title_match_winner() != 0) {
                    next_screen = nm_arg<s32>(native::ssd_award_title_after_match());
                } else {
                    next_screen = native::glc_screen_after_match();
                }
                pending_sound = 0x403;
                finish_sound();
            }
            break;
        case 0x462:                                 
            saved_venue = nm::venue();
            nm::remembered_settings_slot() = -1;
            native::gce_set_up_match_slots(0);
            native::hooks_match_finalize(1);
            nm::menu_sound() = 0x402;
            nm::venue() = saved_venue;
            nm::match_venue() = saved_venue;
            next_screen = 0x19;
            post_action = PostAction::FromS5;
            break;
        // 0x42D..0x446: wrestler editor (profile, appearance parts, moves, parameters,
        // move choices) and its sub-menus.
        case 0x42D:                                 
            editor_rows_base = nm::view::MenuScreenView(arg0).rows();
            if ((s32) nm::view::MenuRowView(editor_rows_base)[7].kind_data() != 0) {
                editor_row_ptr = editor_rows_base + (((s32) nm::view::MenuScreenView(arg0).cursor() * 0x88) + 0x4C8);
                editor_row_flags = nm::view::MenuRowView(editor_row_ptr).flags();
                toggled_row_flags = editor_row_flags & 0xFFFB;
                if ((editor_row_flags & 4) == 0) {
                    toggled_row_flags = editor_row_flags | 4;
                }
                nm::view::MenuRowView(editor_row_ptr).flags() = (u16) toggled_row_flags;
                toggle_flag_history = nm::screen_history_count();
                if (toggle_flag_history > 0) {
                    nm::screen_history_count() = (s16) (toggle_flag_history - 1);
                }
                pending_sound = 0x404;
                finish_sound();
                break;
            }
            editor_subpage_label = (nm::view::MenuRowView(arg2).label());
            subpage_label_offset = editor_subpage_label - 0x669;
            in_subpage_range = subpage_label_offset < 5U;
            subpage_table_offset = subpage_label_offset * 4;
            if (in_subpage_range != 0) {
                switch (editor_subpage_label) {               
                case 0x669:                         
                    nm::actor_mode_3() = -1;
                    nm::actor_mode_2() = -1;
                    nm::actor_mode_1() = -1;
                    nm::actor_modes() = -1;
                    next_screen = native::maf_open_profile_page();
                    post_action = PostAction::FromS5;
                    break;
                case 0x66A:                         
                    next_screen = 0x21;
                    finish_clear_actor_modes();
                    break;
                case 0x66B:                         
                    next_screen = 0x22;
                    nm::moves_page_move() = 0u;
                    finish_clear_actor_modes();
                    break;
                case 0x66C:                         
                    next_screen = 0x23;
                    finish_clear_actor_modes();
                    break;
                case 0x66D:                         
                    next_screen = 0x24;
                    finish_clear_actor_modes();
                    break;
                }
            } else {
                post_action = PostAction::FromS5;
            }
            break;
        case 0x430:                                 
            copy_pick_slot = nm::view::MenuScreenView(arg0).moving();
            placed_picks_count = nm::picks_placed();
            overlay_rows_a = nm::frame_overlay_rows();
            copy_pick_offset = copy_pick_slot * 0xC;
            overlay_costume_word = nm::view::MenuRowView(overlay_rows_a)[10].label();
            copy_superstar_id = nm::ref<s16>(nm::addr::select_picks + static_cast<u32>(copy_pick_offset));
            native::sh_set_pick(placed_picks_count, (s32) copy_superstar_id, overlay_costume_word & 3); (void)set_copy_pick_ret;
            next_picks_placed = (s32) nm::picks_placed() + 1;
            nm::picks_placed() = next_picks_placed;
            native::gcf_superstar_editor_menu_action(2);
            sound_index = -0x403U;
            post_action = PostAction::FromV1;
            break;
        case 0x42F:                                 
            costume_pick_slot = nm::view::MenuScreenView(arg0).moving();
            overlay_rows_b = nm::frame_overlay_rows();
            next_screen = 0x1A;
            overlay_costume_byte = nm::view::MenuRowView(overlay_rows_b)[10].label_index();
            nm::ref<s8>(nm::addr::select_pick_costume + static_cast<u32>(costume_pick_slot * 0xC)) = (s8) (overlay_costume_byte & 3);
            nm::select_state() = 2;
            finish_clear_actor_modes();
            break;
        case 0x42E:                                 
            if ((s32) (nm::view::MenuRowView(arg2).label()) == 0x643) {
                back_btn_history = nm::screen_history_count();
                if (back_btn_history > 0) {
                    dec_back_btn_history = back_btn_history - 1;
                    nm::screen_history_count() = (s16) dec_back_btn_history;
                }
                next_screen = impl_menu_back_action(arg0, P<void>((u32)arg2));
                post_action = PostAction::FromS5;
                break;
            }
            if (nm::select_state() == 4) {
                state4_history = nm::screen_history_count();
                if (state4_history > 0) {
                    nm::screen_history_count() = (s16) (state4_history - 1);
                }
                next_screen = 0x200;
                pending_sound = 0x402;
                finish_sound();
                break;
            }
            editor_kind_data = (nm::view::MenuRowView(arg2).kind_data());
            if (editor_kind_data != 0) {
                native::gcf_superstar_editor_menu_action((s32) editor_kind_data);
                sound_index = -0x403U;
                post_action = PostAction::FromV1;
                break;
            }
            has_edits = native::caa_edited_superstar_changed();
            if (has_edits != 0) {
                cur_save_kind = nm::save_screen_kind();
                native::title_save_screen(0x404, cur_save_kind); (void)save_prompt_ret;
                save_prompt_history = nm::screen_history_count();
                if (save_prompt_history > 0) {
                    nm::screen_history_count() = (s16) (save_prompt_history - 1);
                }
                edit_pick_offset = (s32) nm::view::MenuScreenView(arg0).moving() * 0xC;
                edit_superstar_id = nm::ref<s16>(nm::addr::select_picks + static_cast<u32>(edit_pick_offset));
                nm::save_screen_kind() = (s32) edit_superstar_id;
                select_back_ret = native::roster_select_back(P<void>((u32) arg0));
                sound_index = -0x403U;
                if (select_back_ret == 0x1B) {
                    flagged_save_kind = (s32) nm::save_screen_kind() | 0x8000;
                    nm::save_screen_kind() = flagged_save_kind;
                    has_post_sound = -0x403U < 0xEU;
                    post_action = PostAction::AlreadyComputed;
                } else {
                    post_action = PostAction::FromV1;
                }
            } else {
                no_edits_history = nm::screen_history_count();
                if (no_edits_history > 0) {
                    nm::screen_history_count() = (s16) (no_edits_history - 1);
                }
                next_screen = 0x200;
                pending_sound = 0x402;
                finish_sound();
            }
            break;
        case 0x431:                                 
            nm::actor_mode_3() = -1;
            nm::actor_mode_2() = -1;
            nm::actor_mode_1() = -1;
            nm::actor_modes() = -1;
            field_row_offset = (s32) nm::view::MenuScreenView(arg0).cursor() * 0x88;
            field_row_ptr = field_row_offset + rows_base;
            field_editor_id = nm::view::MenuRowView(field_row_ptr).label();
            finish_open_field_editor();
            break;
        case 0x432:                                 
            if ((s32) (nm::view::MenuRowView(arg2).label()) != 0x643) {
                profile_rows_base = nm::view::MenuScreenView(arg0).rows();
                profile_has_choice_list = nm::view::MenuRowView(profile_rows_base)[8].kind_data();
                if (profile_has_choice_list != 0) {
                    nm::profile_page_cursor() = 8;
                    choice_list_hi = nm::choice_list_value_1();
                    choice_list_lo = nm::choice_list_kept_choice();
                    profile_rows_p1 = nm::view::MenuScreenView(arg0).rows();
                    nm::view::MenuRowView(profile_rows_p1)[8].word_78() = (s16) (choice_list_lo | (choice_list_hi << 8));
                    choice_list_hi2 = nm::choice_list_value_3();
                    choice_list_lo2 = nm::choice_list_value_2();
                    profile_rows_p2 = nm::view::MenuScreenView(arg0).rows();
                    choice_list_hi2_shifted = choice_list_hi2 << 8;
                    nm::view::MenuRowView(profile_rows_p2)[8].word_7a() = (s16) (choice_list_lo2 | choice_list_hi2_shifted);
                    native::glc_open_row_choice_list(0x20);
                } else {
                    native::gta_store_profile_page();
                }
                nm::menu_sound() = 0x413;
            }
            history_count_back = nm::screen_history_count();
            finish_pop_history_back();
            break;
        case 0x437:                                 
            part_row_offset = (s32) nm::view::MenuScreenView(arg0).cursor() * 0x88;
            part_row_ptr = part_row_offset + rows_base;
            native::maf_parts_page_action((s32) nm::view::MenuRowView(part_row_ptr).label_index());
            sound_index = -0x403U;
            post_action = PostAction::FromV1;
            break;
        case 0x438:                                 
            preview_row_idx = nm::view::MenuScreenView(arg0).cursor();
            preview_rows_base = nm::view::MenuScreenView(arg0).rows();
            preview_row_ptr = (preview_row_idx * 0x88) + preview_rows_base;
            preview_actor_mode = -0x14 - (s32) nm::view::MenuRowView(preview_row_ptr).label_index();
            nm::actor_mode() = preview_actor_mode;
            refresh_preview_ret = native::menu_refresh_part_preview();
            if (refresh_preview_ret == 0) {
                preview_page_data = nm::view::MenuScreenView(arg0).rows();
                preview_submode = nm::view::MenuRowView(preview_page_data)[10].flag_63();
                if (preview_submode != 0) {
                    native::maf_parts_page_action(-1);
                } else {
                    native::caa_open_parts_page(2);
                    parts2_history = nm::screen_history_count();
                    if (parts2_history > 0) {
                        nm::screen_history_count() = (s16) (parts2_history - 1);
                    }
                    next_screen = 0x200;
                }
                pending_sound = 0x413;
                finish_sound();
                break;
            }
            history_count_pop = nm::screen_history_count();
            finish_pop_history_or_s5();
            break;
        case 0x439:                                 
            native::caa_open_parts_page(1);
            parts1_history = nm::screen_history_count();
            if (parts1_history > 0) {
                dec_parts1_history = parts1_history - 1;
                nm::screen_history_count() = (s16) dec_parts1_history;
                if ((dec_parts1_history << 0x10) > 0) {
                    nm::screen_history_count() = (s16) (parts1_history - 2);
                }
            }
            next_screen = 0x200;
            pending_sound = 0x413;
            finish_sound();
            break;
        case 0x43A:                                 
            if (((s32) (nm::view::MenuRowView(arg2).kind_data()) == 0) && ((nm::view::MenuRowView(arg2).label()) != 0x643)) {
                nm::actor_mode_3() = -1;
                nm::actor_mode_2() = -1;
                nm::actor_mode_1() = -1;
                nm::actor_modes() = -1;
                nm::actor_mode() = -1;
            }
            exit_parts_history = nm::screen_history_count();
            if (exit_parts_history > 0) {
                nm::screen_history_count() = (s16) (exit_parts_history - 1);
            }
            next_screen = 0x200;
            pending_sound = 0x413;
            finish_sound();
            break;
        case 0x43B:                                 
        case 0x43C:                                 
        case 0x43D:                                 
            next_screen = native::cfg_moves_page_action(arg1);
            post_action = PostAction::FromS5;
            break;
        case 0x43E:                                 
            move_choice_id = (nm::view::MenuRowView(rows_base)[8].kind_data());
            (nm::view::MenuRowView(rows_base)[8].value()) = 1;
            move_choice_delta = (static_cast<u8>(nm::view::MenuRowView(rows_base)[8].choice()));
            move_choice_base = (static_cast<u16>(nm::view::MenuRowView(rows_base)[8].list_top()));
            move_choice_history = nm::screen_history_count();
            nm::view::MenuRowView(rows_base)[8].word_78() = static_cast<s16>(move_choice_id);
            (nm::view::MenuRowView(rows_base)[8].word_7a()) = (s16) (move_choice_base + ((s32) (s8) move_choice_delta));
            if (move_choice_history > 0) {
                nm::screen_history_count() = (s16) (move_choice_history - 1);
            }
            next_screen = 0x200;
            pending_sound = 0x402;
            finish_sound();
            break;
        case 0x43F:                                 
            if ((s32) (nm::view::MenuRowView(arg2).label()) != 0x643) {
                native::menu_store_edited_moves();
                nm::menu_sound() = 0x413;
            }
            history_count_back = nm::screen_history_count();
            finish_pop_history_back();
            break;
        case 0x441:                                 
            native::htm_parameters_page_action(0x441);
            history_count_pop = nm::screen_history_count();
            finish_pop_history_or_s5();
            break;
        case 0x440:                                 
            param_list_mode = (nm::view::MenuRowView(rows_base)[23].kind_data());
            if ((param_list_mode & 0xFFFF) == 2) {
                param_choice_u8 = (static_cast<u8>(nm::view::MenuRowView(rows_base)[23].choice()));
                param_choice_s8 = (s8) (nm::view::MenuRowView(rows_base)[23].choice());
                next_param_mode = param_list_mode + ((s32) (s8) param_choice_u8);
                (nm::view::MenuRowView(rows_base)[23].kind_data()) = (u16) next_param_mode;
                next_screen = native::ama_pick_superstar_from_choice_list((s32) param_choice_s8);
                post_action = PostAction::FromS5;
                break;
            }
            nm::view::MenuRowView(rows_base)[23].choice() = static_cast<s8>(0xFFu);
            param_cancel_history = nm::screen_history_count();
            nm::parameters_screen_cursor() = 0x15;
            nm::menu_sound() = 0x401;
            if (param_cancel_history > 0) {
                dec_param_cancel_history = param_cancel_history - 1;
                nm::screen_history_count() = (s16) dec_param_cancel_history;
                sound_index = -0x403U;
                post_action = PostAction::FromV1;
            } else {
                post_action = PostAction::FromS5;
            }
            break;
        case 0x442:                                 
        case 0x443:                                 
        case 0x444:                                 
            native::htm_parameters_page_action(arg1);
            sound_index = -0x403U;
            post_action = PostAction::FromV1;
            break;
        case 0x446:                                 
            move_choice_screen = native::gea_move_choice_page_action();
            next_screen = move_choice_screen;
            if (next_screen == (s32) nm::menu_screen()) {
                history_count_pop = nm::screen_history_count();
                finish_pop_history_or_s5();
            } else {
                post_action = PostAction::FromS5;
            }
            break;
        // 0x400: leaving the title screen; load options, open the main menu and check the
        // controller pak.
        case 0x400:                                 
            native::media_play_song(0, 0, 0x50);
            nm::title_idle() = 0;
            native::pmc_load_options_from_save();
            nm::screen_history_count() = 0;
            native::eng_clear_picks();
            native::otf_open_main_menu_page(2);
            nm::screen_history_count() = 0;
            title_save_cmd = 0x402;
            if (native::ctrl_check_controller_pak(0) == 0x40) {
                title_save_cmd = 0x401;
            }
            native::title_save_screen(title_save_cmd, 1);
            pending_sound = 0x417;
            finish_sound();
            break;
        }
    }
    // Queue the confirmation sound that belongs to the action.
    if (post_action == PostAction::FromS5) {
        sound_index = sound_action - 0x402;
        has_post_sound = sound_index < 0xEU;
    } else if (post_action == PostAction::FromV1) {
        has_post_sound = sound_index < 0xEU;
    }
    if (has_post_sound != 0) {
        switch (sound_index) {                           
        case 0:                                     
            post_menu_sound = 0x421;
            nm::menu_sound() = post_menu_sound;
            break;
        case 2:                                     
            post_menu_sound = 0x42B;
            nm::menu_sound() = post_menu_sound;
            break;
        case 4:                                     
            post_menu_sound = 0x422;
            nm::menu_sound() = post_menu_sound;
            break;
        case 6:                                     
            post_menu_sound = 0x42C;
            nm::menu_sound() = post_menu_sound;
            break;
        case 11:                                    
            post_menu_sound = 0x423;
            nm::menu_sound() = post_menu_sound;
            break;
        case 12:                                    
            post_menu_sound = 0x424;
            nm::menu_sound() = post_menu_sound;
            break;
        case 13:                                    
            post_menu_sound = 0x425;
            nm::menu_sound() = post_menu_sound;
            break;
        case 1:                                     
            post_menu_sound = 0x426;
            nm::menu_sound() = post_menu_sound;
            break;
        case 10:                                    
            post_menu_sound = 0x427;
            nm::menu_sound() = post_menu_sound;
            break;
        case 3:                                     
            post_menu_sound = 0x428;
            nm::menu_sound() = post_menu_sound;
            break;
        case 5:                                     
            post_menu_sound = 0x429;
            nm::menu_sound() = post_menu_sound;
            break;
        case 9:                                     
            post_menu_sound = 0x42A;
            nm::menu_sound() = post_menu_sound;
            break;
        }
    }
    return (s32) next_screen;
}

// func_80111FE0 (sum_move_tally)
// Sums the 30 {weight, value} byte pairs of a wrestler's move tally table: *arg1
// receives the total weight and *arg2 the sum of the second bytes divided by the
// total weight (0 when the total weight is 0).
void impl_sum_move_tally(P<void> arg0, P<s32> arg1, P<s32> arg2) {
    s32 entry_offset;
    s32 total_weight;
    s32 index;
    s32 weighted_sum;

    *arg1 = 0;
    weighted_sum = 0;
    index = 0;
    do {
        entry_offset = index * 2;
        const auto entry = nm::view::CharPairView(static_cast<u32>(nm::view::WrestlerView(arg0).move_tally()) + static_cast<u32>(entry_offset));
        total_weight = *arg1 + static_cast<s32>(entry.c0());
        *arg1 = total_weight;
        index += 1;
        weighted_sum += static_cast<s32>(entry.c1());
    } while (index < 0x1E);
    if (total_weight == 0) {
        *arg2 = 0;
        return;
    }
    LIFT_DIV_CHECK(weighted_sum, total_weight);
    *arg2 = LIFT_DIV(weighted_sum, total_weight);
}

// Host-buffer mirror of gam_find_part_option (func_8011BE74).
void part_edit_find_part_option_host(s32 part, s32 id, u8* out, size_t cap) {
    u32 file_base = (u32)native::qcs_load_page_text_file((s32)*P<s16>(nm::addr::page_streak_widget_files + (u32)(part * 2)));
    s32 group_count = nm::view::DataTableHeaderView(file_base).count_byte();
    u32 cur = file_base + 0xAu;

    u32 source = 0u;
    size_t dst_off = 0u;
    s32 copy_len = 0;
    bool found = false;

    for (s32 i = 0; i < group_count && !found; ++i) {
        while (*P<u8>(cur++) != 0u) {}
        u32 item_count = *P<u8>(cur);
        cur += 3u;

        for (s32 j = 0; j < (s32)item_count; ++j) {
            u32 name_ptr = cur + 1u;
            u32 item_id = *P<u8>(cur);

            u32 scan = name_ptr;
            while (*P<u8>(scan) != 0u) {
                scan += 1u;
            }
            u32 extra0 = nm::view::PartColourPairView(scan).col_a();
            u32 extra1 = nm::view::PartColourPairView(scan).col_b();
            cur = scan + 3u;

            if ((s32)(item_id & 0xFFu) == id) {
                out[0] = static_cast<u8>((s8)i);
                out[1] = (u8)extra0;
                out[2] = (u8)extra1;
                copy_len = native::str_length((s32)name_ptr);
                source = name_ptr;
                dst_off = 3u;
                found = true;
                break;
            }
        }
    }

    if (!found) {
        if (native::caw_find_option_host(part, (u8)(id & 0xFF), out, cap)) return;
        out[0] = static_cast<u8>(-1);
        out[1] = 0u;
        copy_len = native::str_length((s32)nm::addr::text_error2);
        source = nm::addr::text_error2;
        dst_off = 2u;
    }

    size_t max_copy = (dst_off < cap) ? (cap - dst_off - 1u) : 0u;
    size_t n = ((size_t)copy_len < max_copy) ? (size_t)copy_len : max_copy;
    for (size_t k = 0; k < n; ++k) {
        out[dst_off + k] = *P<u8>(source + (u32)k);
    }
    if (dst_off + n < cap) {
        out[dst_off + n] = 0u;
    }
}

// Host-buffer mirror of maf_part_option_info (func_8011B998).
void part_edit_part_option_info_host(s32 part, s32 n, u8* out, size_t cap) {
    s16 fid = *P<s16>(nm::addr::page_streak_widget_files + (u32)(part * 2));
    u32 base = (u32)native::qcs_load_page_text_file((s32)fid);
    u32 p = base + 0xAu;
    u8 count = nm::view::StoryMatchRoleView(base).b8();
    u8 b9 = nm::view::StoryMatchRoleView(base).b9();

    if (n == -1) {
        out[0] = count;
        return;
    }
    if (n == -2) {
        out[0] = b9;
        return;
    }

    if ((u32)(n + 4) < 2u) {
        u32 t0 = 0;
        u32 t1 = 0;
        for (s32 i = 0; i < (s32)count; ++i) {
            while (*P<u8>(p++) != 0) {}
            u8 sub_cnt = nm::view::ColourRgb8View(p).r();
            u8 b1 = nm::view::ColourRgb8View(p).g();
            u8 b2 = nm::view::ColourRgb8View(p).b();
            p += 3u;
            if (b1 != 0) t0 += 1u;
            if (b2 != 0) t1 += 1u;
            for (s32 j = 0; j < (s32)sub_cnt; ++j) {
                do {
                    p += 1u;
                } while (*P<u8>(p) != 0);
                p += 3u;
            }
        }
        if (n == -3) out[0] = (u8)t0;
        if (n == -4) out[0] = (u8)t1;
        return;
    }

    if (n >= (s32)count) {
        p = nm::addr::rom_label_error;
    } else if (n != 0) {
        s32 fmt_a2 = 0;
        s32 fmt_a3 = 0;
        do {
            while (*P<u8>(p++) != 0) {}
            u8 sub_cnt = *P<u8>(p);
            fmt_a3 = (s32)sub_cnt;
            p += 3u;
            fmt_a2 = 0;
            for (s32 k = 0; k < (s32)sub_cnt; ++k) {
                do {
                    p += 1u;
                } while (*P<u8>(p) != 0);
                fmt_a2 = k + 1;
                p += 3u;
            }
            n -= 1;
        } while (n != 0);
        native::eng_format_string_host(out, cap, (s32)p, fmt_a2, fmt_a3);
        return;
    }
    native::eng_format_string_host(out, cap, (s32)p, 0, 0);
}

// Host-buffer mirror of gwm_part_option_entry (func_8011BBD0).
void part_edit_part_option_entry_host(s32 part, s32 n, s32 arg2, s32 arg3, u8* out, size_t cap, s32 arg5, P<s16> arg6) {
    if (native::caw_game_picker_imported_only()) {
        if (native::caw_list_past_end_host(part, n, 0, arg2, out, cap)) return;
    }
    s32 remaining = arg2;
    s32 file = *P<s16>(nm::addr::page_streak_widget_files + (u32)(part * 2));
    u32 p = (u32)native::qcs_load_page_text_file(file) + 0xAu;
    s32 filter_count = (arg6 != P<s16>(0)) ? arg5 : 0;

    for (s32 skip_group = n - 1; skip_group != -1; --skip_group) {
        while (*P<u8>(p++) != 0u) {}
        u32 sub_count = *P<u8>(p);
        p += 3u;
        for (u32 i = 0; i < sub_count; ++i) {
            do {
                p += 1u;
            } while (*P<u8>(p) != 0u);
            p += 3u;
        }
    }

    while (*P<u8>(p++) != 0u) {}
    u32 entry_count = *P<u8>(p);
    u32 entry_ptr = p + 3u;

    bool found = false;
    u32 src = nm::addr::rom_label_error;
    size_t dst_off = 1u;

    for (u32 j = 0; j < entry_count; ++j) {
        u8 id_byte = *P<u8>(entry_ptr);
        u32 name_ptr = entry_ptr + 1u;
        u32 scan = name_ptr;
        while (*P<u8>(scan) != 0u) {
            scan += 1u;
        }
        u8 mask_byte = nm::view::PartColourPairView(scan).col_a();
        u8 extra_byte = nm::view::PartColourPairView(scan).col_b();
        entry_ptr = scan + 3u;

        if ((arg3 & (s32)mask_byte) != 0) {
            s32 excluded = 0;
            if (arg6 != P<s16>(0)) {
                for (s32 k = 0; k < filter_count; ++k) {
                    if (*P<s16>(arg6 + (k * 2)) == (s32)id_byte) {
                        excluded = 1;
                        break;
                    }
                }
                if (excluded == 0) {
                    u32 list1 = nm::ref<u32>(nm::addr::part_edit_upper_body_choice_list);
                    for (u32 k = 0; k < 0x16u; ++k) {
                        u8 v = *P<u8>(list1 + k);
                        if (v == 0u) break;
                        if (v == extra_byte) {
                            excluded = 1;
                            break;
                        }
                    }
                }
                if (excluded == 0) {
                    u32 list2 = nm::ref<u32>(nm::addr::part_edit_ring_attire_choice_list);
                    for (u32 k = 0; k < 0x16u; ++k) {
                        u8 v = *P<u8>(list2 + k);
                        if (v == 0u) break;
                        if (v == extra_byte) {
                            excluded = 1;
                            break;
                        }
                    }
                }
                if (excluded == 0) {
                    u32 list3 = nm::ref<u32>(nm::addr::part_edit_entrance_attire_choice_list);
                    for (u32 k = 0; k < 0x16u; ++k) {
                        u8 v = *P<u8>(list3 + k);
                        if (v == 0u) break;
                        if (v == extra_byte) {
                            excluded = 1;
                            break;
                        }
                    }
                }
            }
            if ((excluded & 0xFF) == 0) {
                remaining -= 1;
                if (remaining < 0) {
                    out[0] = id_byte;
                    out[1] = extra_byte;
                    src = name_ptr;
                    dst_off = 2u;
                    found = true;
                    break;
                }
            }
        }
    }

    if (!found) {
        if (native::caw_list_past_end_host(part, n, arg2 - remaining, remaining, out, cap)) return;
        out[0] = 0u;
        src = nm::addr::rom_label_error;
        dst_off = 1u;
    }

    size_t copy_len = static_cast<size_t>(native::str_length((s32)src));
    size_t max_copy = (dst_off < cap) ? (cap - dst_off - 1u) : 0u;
    size_t n_copy = (copy_len < max_copy) ? copy_len : max_copy;
    for (size_t k = 0; k < n_copy; ++k) {
        out[dst_off + k] = *P<u8>(src + (u32)k);
    }
    if (dst_off + n_copy < cap) {
        out[dst_off + n_copy] = 0u;
    }
}

// func_80116CC4 (part_edit_page_run)
// Runs one frame of the wrestler editor's appearance page (the list of body and
// costume parts with their options and colours) for editor state arg0. It is a
// small state machine kept in the menu scroll state:
//   state 0: moving between part rows, adjusting colours and shades in place;
//   state 1: an option list is open for the focused part;
//   state 2: the "change gender?" question is up.
// The preview model is updated as choices change, and the stick turns the model.
void impl_part_edit_page_run(P<void> arg0) {
    s32 widget_move_frames = 0;
    f32 widget_move_x = 0.0f;
    f32 widget_move_y = 0.0f;
    u8 part_option_buf[0x40] = {};
    s32 looks_slot_table[23];
    s32 preview_colours[2];
    f32 streak1_x;
    f32 streak2_x;
    f32 streak3_x;
    f32 streak4_x;
    f32 gender_move_x;
    f32 streak1_y;
    f32 streak2_y;
    f32 streak3_y;
    f32 gender_move_y;
    f32 stick_rotate_x;
    s32 list_confirm_load_cd;
    s32 a_check_load_cd;
    s32 down_load_cd;
    s32 up_load_cd;
    P<s32> state0_row_ptr;
    P<s32> state0_ns_row_ptr;
    P<s32> list_ns_row_ptr;
    P<s32> gender_ns_row_ptr;
    P<s32> cur_row_ptr;
    P<s32> mirror_row_ptr;
    P<s32> new_row_ptr;
    P<s32> cursor_row_ptr;
    P<s32> cam_row_ptr;
    P<s32> hide_cur_row_ptr;
    P<s32> hide_sel_row_ptr;
    P<s32> exit_state_ptr;
    P<s32> show_cur_row_ptr;
    P<s32> show_y_row_ptr;
    P<s32> confirm_label_row_ptr;
    P<s32> confirm_parent_row_ptr;
    P<s32> confirm_move_row_ptr;
    P<s32> revert_cur_row_ptr;
    P<s32> revert_y_row_ptr;
    P<s32> revert_pos_row_ptr;
    P<s32> revert_lbl_row_ptr;
    P<s32> gender_lbl_row_ptr;
    P<s32> gender_p1_row_ptr;
    P<s32> gender_p2_row_ptr;
    P<s32> gender_final_row_ptr;
    P<s32> reload_row_ptr;
    P<s32> done_row_ptr;
    P<s32> down_wrap_row_ptr;
    P<s32> down_read_row_ptr;
    P<s32> up_wrap_row_ptr;
    P<s32> up_read_row_ptr;
    P<s32> dec_row_ptr;
    P<s32> prev_row_ptr;
    P<s32> down_cur_row_ptr;
    P<s32> up_cur_row_ptr;
    P<s32> left_colour_ptr;
    P<s32> right_colour_ptr;
    P<s32> shade_dec_ptr;
    P<s32> shade_inc_ptr;
    P<s32> cam_row_part_ptr;
    P<s32> colour_val_ptr;
    P<s32> colour_shade_ptr;
    s32 mirror_marker_page;
    s32 state0_part_id;
    s32 recheck_marker_page;
    s32 cam_part_section;
    s32 cam_part_id;
    s32 cam_actor_x;
    s32 left_marker_page;
    s32 right_marker_page;
    s32 shaded_colour_val;
    s32 confirm_part_id;
    s32 open_list_part_id;
    s32 fill_rows_part_id;
    s32 group_hdr_part_id;
    s32 unaligned_word2;
    s32 aligned_word2;
    s32 tail_word2;
    s32 list_part_id;
    s32 prev_grp_part_a;
    s32 prev_grp_part_b;
    s32 prev_grp_fill_part;
    s32 prev_grp_hdr_part;
    s32 next_grp_part_a;
    s32 next_grp_part_b;
    s32 next_grp_fill_part;
    s32 next_grp_hdr_part;
    s32 preview_part_id;
    s32 confirm_marker_page;
    s32 confirm_entry_part;
    s32 revert_marker_page;
    s32 gender_fill_part;
    s32 gender_hdr_part;
    s32 gender_part1;
    s32 gender_part2;
    s32 cam_actor_y;
    s32 left_looks_val;
    s32 right_looks_val;
    s32 shade_dec_page;
    s32 shade_inc_page;
    s32 preview_page_kind;
    s32 looks_slot_idx;
    s32 group_hdr_group_id;
    s32 unaligned_word3;
    s32 aligned_word3;
    s32 prev_grp_id_a;
    s32 prev_grp_id_b;
    s32 prev_grp_fill_id;
    s32 prev_grp_hdr_id;
    s32 next_grp_id_a;
    s32 next_grp_id_b;
    s32 next_grp_fill_id;
    s32 next_grp_hdr_id;
    s32 preview_group_id;
    s32 confirm_page_kind;
    s32 confirm_looks_val;
    s32 confirm_entry_group;
    s32 revert_page_kind;
    s32 revert_looks_val;
    s32 gender_old_group;
    s32 gender_new_group;
    s32 gender_hdr_group;
    s32 gender_group1;
    s32 gender_group2;
    s32 mirror_page_kind;
    s32 mirror_looks_val;
    s32 recheck_page_kind;
    s32 recheck_looks_val;
    s32 mirror_next_screen_ptr;
    s32 cam_actor_z;
    s32 state0_next_screen_ptr;
    s32 left_second_colour;
    s32 right_second_colour;
    s32 shade_dec_opt1;
    s32 shade_inc_opt1;
    s32 preview_colour1;
    s32 fill_rows_cur_val;
    s32 list_next_screen_ptr;
    s32 confirm_opt1;
    s32 confirm_second_colour;
    s32 revert_opt1;
    s32 revert_second_colour;
    s32 gender_next_screen_ptr;
    s32 gender_looks_ptr;
    s32 mirror_opt1;
    s32 mirror_second_colour;
    s32 recheck_opt1;
    s32 recheck_second_colour;
    s32 bar1_shown;
    s32 down_row_parts_base;
    s32 up_row_parts_base;
    s32 cam_actor_facing;
    s32 shade_dec_opt2;
    s32 shade_inc_opt2;
    s32 preview_colour2;
    s32 prev_grp_body_kind;
    s32 prev_grp_body_u8;
    s32 next_grp_body_kind;
    s32 next_grp_body_u8;
    s32 confirm_opt2;
    s32 confirm_bars_u8;
    s32 revert_opt2;
    s32 revert_bars_u8;
    s32 mirror_widget_y;
    s32 mirror_opt2;
    s32 mirror_bars_u8;
    s32 recheck_opt2;
    s32 recheck_bars_u8;
    s32 down_body_locked;
    s32 up_last_row_idx;
    s32 gender_move_y_int;
    s32 gender_move_x_int;
    s32 colour_widget_ret;
    s32 cursor_move_ret;
    s32 hide_cursor_ret;
    s32 hide_row_cmd_ret;
    s32 list_pos_init;
    s32 prev_grp_male_ok;
    s32 prev_grp_female_ok;
    s32 hint_visible_ret;
    s32 next_grp_male_ok;
    s32 next_grp_female_ok;
    s32 cur_list_pos_ret;
    s32 confirm_bars_ret;
    s32 confirm_markers_ret;
    s32 confirm_list_pos_ret;
    s32 mirror_widget_cmd_ret;
    s32 confirm_label_cmd_ret;
    s32 revert_bars_ret;
    s32 revert_markers_ret;
    s32 gender_pos1_ret;
    s32 mirror_bars_ret;
    s32 gender_pos2_ret;
    s32 gender_lbl_cmd_ret;
    s32 recheck_bars_ret;
    s32 recheck_markers_ret;
    s32 mirror_widget_id;
    s32 prev_row_idx;
    s32 down_row_count;
    s32 up_read_row;
    s32 up_is_bar1_part;
    s32 new_row_idx;
    s32 cursor_widget_y;
    s32 cam_is_bar2_part;
    s32 cam_place_offset;
    s32 is_colour_part;
    s32 state0_ns_val;
    s32 repeating_left_btn;
    s32 left_is_lt_1d;
    s32 left_bar1_dec;
    s32 left_bar2_dec;
    s32 repeating_right_btn;
    s32 right_is_lt_1d;
    s32 scroll_state_init;
    s32 right_bar1_inc;
    s32 right_bar2_inc;
    s32 pressed_c_down_btn;
    s32 shade_dec_next;
    s32 shade_dec_marker1;
    s32 shade_dec_bars_mask;
    s32 pressed_c_up_btn;
    s32 shade_inc_next;
    s32 is_part_19;
    s32 shade_inc_in_range;
    s32 shade_inc_marker1;
    s32 shade_inc_bars_mask;
    s32 colour_loop_more;
    s32 direct_colour_val;
    s32 preview_colours_changed;
    s32 confirm_pressed_a;
    s32 prev_hint_part;
    s32 confirm_part_rel_1b;
    s32 confirm_is_bar1_part;
    s32 confirm_part_inv;
    s32 confirm_part_valid;
    s32 slot_index_nonneg_mask;
    s32 looks_byte_offset;
    s32 has_single_group;
    s32 hide_loop_more;
    s32 hide_cur_row_idx;
    s32 hide_sel_row_idx;
    s32 hide_bar1_shown;
    s32 hide_bar2_shown;
    s32 cancel_pressed_b;
    s32 cancel_actor;
    s32 looks_align_or;
    s32 unaligned_lwl_word;
    s32 tail_lwl_word;
    s32 tail_word0;
    s32 pressed_mirror_btn;
    s32 exit_next_state;
    s32 list_rep_down_btn;
    s32 list_rep_pgup_btn;
    s32 list_rep_pgdn_btn;
    s32 mirror_scroll_counter;
    s32 list_ns_val;
    s32 list_single_group;
    s32 prev_grp_skip_female;
    s32 prev_grp_idx;
    s32 next_grp_skip_female;
    s32 next_grp_idx;
    s32 next_grp_in_range;
    s32 cur_list_pos;
    s32 mirror_next_screen_val;
    s32 list_confirm_a;
    s32 list_confirm_scroll_cd;
    s32 list_confirm_actor;
    s32 show_loop_more;
    s32 show_row_stride;
    s32 is_upper_mirror_part;
    s32 show_cur_row_idx;
    s32 show_widget_y;
    s32 confirm_marker1;
    s32 mirror17_actor_a;
    s32 confirm_single_group;
    s32 confirm_list_pos;
    s32 confirm_label_row_idx;
    s32 confirm_move_y;
    s32 mirror17_actor_b;
    s32 list_cancel_b;
    s32 revert_loop_more;
    s32 revert_row_stride;
    s32 mirror1a_actor_a;
    s32 revert_cur_row_idx;
    s32 revert_widget_y;
    s32 revert_marker1;
    s32 revert_single_group;
    s32 mirror1a_actor_b;
    s32 revert_lbl_row_idx;
    s32 gender_ns_val;
    s32 gender_left_btn;
    s32 mirror19_actor_a;
    s32 gender_choice_left;
    s32 gender_right_btn;
    s32 gender_choice_right;
    s32 gender_confirm_a;
    s32 gender_cancel_b;
    s32 gender_choice_confirmed;
    s32 cur_body_kind;
    s32 gender_actor_restore;
    s32 mirror19_actor_b;
    s32 gender_pos1;
    s32 gender_pos2;
    s32 gender_lbl_row_idx;
    s32 gender_p1_row_idx;
    s32 gender_p1_parent;
    s32 mirrored_colour_first;
    s32 gender_p2_row_idx;
    s32 gender_p2_parent;
    s32 gender_final_y;
    s32 tail_scroll_counter;
    s32 tail_actor;
    s32 mirror18_actor_a;
    s32 mirror18_actor_b;
    s32 mirrored_colour_second;
    s32 mirror_widget_parent;
    s32 mirror_marker_row1;
    s32 is_scroll_idle;
    s32 recheck_marker_row1;
    s32 part_row_stride;
    s32 loop_is_bar1_part;
    s32 dec_row_cur;
    s32 dec_row_next;
    s32 reload_row_idx;
    s32 reloaded_part_id;
    s32 pressed_a_btn;
    s32 a_check_actor;
    s32 a_is_bar1_part;
    s32 repeating_a_down;
    s32 repeating_auto_down;
    s32 pressed_start_btn;
    s32 done_scan_part;
    s32 done_scan_more;
    s32 next_screen_ptr;
    s32 repeating_down_btn;
    s32 down_actor;
    s32 down_skip_locked_16;
    s32 down_cur_row;
    s32 down_next_row;
    s32 down_in_bounds;
    s32 page7_slot_idx;
    s32 down_read_row;
    s32 down_is_bar1_part;
    s32 repeating_up_btn;
    s32 up_actor;
    s32 up_row_count;
    s32 up_skip_locked_16;
    s32 up_cur_row;
    s32 up_next_row;
    s32 mirror_marker_row2;
    s32 scroll_state;
    s32 state0_part_section;
    s32 state0_row_idx;
    s32 recheck_marker_row2;
    s32 loop_part_id;
    s32 down_part_section;
    s32 down_part_id;
    s32 up_part_section;
    s32 up_part_id;
    s32 moved_part_id;
    s32 cursor_row_idx;
    s32 cam_row_idx;
    s32 cam_actor;
    s32 state0_ns_section;
    s32 state0_ns_row_idx;
    s32 left_part_id;
    s32 left_bar1_cur;
    s32 left_bar2_cur;
    s32 right_part_id;
    s32 right_bar1_cur;
    s32 scroll_counter;
    s32 right_bar2_cur;
    s32 shade_dec_part_id;
    s32 shade_dec_cur;
    s32 shade_dec_marker2;
    s32 shade_inc_part_id;
    s32 shade_inc_cur;
    s32 shade_inc_marker2;
    s32 colour_shade_val;
    s32 slot_index_raw;
    s32 open_list_actor;
    s32 unaligned_word1;
    s32 aligned_word1;
    s32 tail_word1;
    s32 cancel_next_screen_ptr;
    s32 list_ns_section;
    s32 list_ns_row_idx;
    s32 cur_part_section;
    s32 preview_unlocked_count;
    s32 show_row_part;
    s32 show_y_row_idx;
    s32 confirm_marker2;
    s32 confirm_unlocked_count;
    s32 confirm_parent_row_idx;
    s32 confirm_move_row_idx;
    s32 revert_part_val;
    s32 cur_row_idx;
    s32 revert_row_part;
    s32 revert_y_row_idx;
    s32 revert_marker2;
    s32 revert_pos_row_idx;
    s32 gender_ns_section;
    s32 gender_ns_row_idx;
    s32 gender_unlocked1;
    s32 hint_text_ptr;
    s32 gender_unlocked2;
    s32 gender_final_row_idx;
    s32 mirror_part_section;
    s32 mirror_row_idx;
    s32 mirror_query_part;
    s32 group_info_part_id;
    s32 group_info_query;
    s32 hide_cmd_widget;
    s32 revert_label_widget;
    s32 gender_actor;
    s32 row13_colour;
    s32 colour_widget_flags;
    s32 actor_looks_dst;
    s32 new_body_kind;
    s32 active_part_id;
    s32 done_row_idx;
    s32 colour_slot_idx;
    s32 hide_row_idx;
    s32 show_row_idx;
    s32 confirm_label_widget;
    s32 revert_row_idx;
    s32 hide_widget_id;
    s32 prev_list_pos;
    s32 show_widget_id;
    s32 revert_widget_id;
    s32 gender_label_widget;
    s32 streak_dir;
    s32 mirror_side_idx;
    s32 body_part_locked;
    s32 left_colour_wrap;
    s32 right_colour_in_range;
    s32 looks_copy_word;
    s32 mirrored_opt_first;
    s32 mirrored_opt_second;
    s32 done_row_offset;
    P<s8> revert_looks_ptr;
    P<s8> edited_looks_ptr;
    P<s8> preview_looks_ptr;
    P<s8> gender_edit_looks_ptr;
    s32 page7_part_val;
    s32 mirror17_byte1;
    s32 mirror1a_byte1;
    s32 mirror19_byte1;
    s32 mirror18_byte1;
    s32 saved_part_val;
    s32 tail_byte_c;
    s32 mirror17_byte2;
    s32 mirror1a_byte2;
    s32 mirror19_byte2;
    s32 mirror18_byte2;
    s32 saved_wanted_photo;
    s32 tail_byte_d;
    s32 tail_byte_e;
    s32 mirrored_part_val;
    s32 repeating_left_raw;
    s32 repeating_right_raw;
    s32 pressed_c_down_raw;
    s32 pressed_c_up_raw;
    s32 pressed_init;
    s32 list_rep_down_raw;
    s32 list_rep_pgup_raw;
    s32 list_rep_pgdn_raw;
    s32 list_pressed_prev_grp;
    s32 list_pressed_next_grp;
    s32 list_confirm_pressed;
    s32 list_cancel_pressed;
    s32 gender_left_raw;
    s32 gender_right_raw;
    s32 pressed_a_check;
    s32 repeating_a_cur;
    s32 repeating_auto_cur;
    s32 pressed_start_check;
    s32 repeating_down_raw;
    s32 repeating_up_raw;
    s32 confirm_pressed_raw;
    s32 gender_confirm_raw;
    u32 found_group_id;
    s32 left_bars_shown;
    s32 right_bars_shown;
    s32 fill_rows_body_kind;
    s32 preview_body_kind;
    s32 confirm_body_kind;
    s32 gender_body_u8;
    s32 gender_body1;
    s32 gender_body2;
    u32 total_group_count;
    s32 preview_bars_shown;
    u32 group_count_val;
    u32 preview_part_byte;
    u32 confirm_bars_mask;
    u32 revert_bars_mask;
    u32 gender_new_part_byte;
    u32 gender_saved_part_byte;
    u32 mirror_bars_mask;
    s32 recheck_flag;
    u32 recheck_bars_mask;
    s32 shown_bars_mask;
    s32 auto_step_flag;
    s32 down_bars_mask;
    s32 up_bars_mask;
    P<void> gender_unlock_table;
    P<void> backup_looks_end;
    P<void> preview_unlock_table;
    P<void> confirm_unlock_table;
    P<void> backup_looks_src;

    // Copy the table that maps part rows to looks slots onto the host stack.
    streak_dir = 0;
    for (s32 i = 0; i < 23; ++i) {
        looks_slot_table[i] = *P<s32>(nm::addr::part_edit_looks_slot_table + (u32)(i * 4));
    }
    // Count down the page's short scroll delay; while it runs no input is taken.
    scroll_counter = nm::ref<s32>(nm::addr::menu_scroll_counter);
    is_scroll_idle = scroll_counter < -2;
    if (is_scroll_idle == 0) {
        nm::ref<s32>(nm::addr::menu_scroll_counter) = scroll_counter - 1;
    }
    if ((s32) nm::ref<s32>(nm::addr::menu_scroll_counter) <= 0) {
        next_screen_ptr = (static_cast<s32>(nm::view::EditorStateView(arg0).next_screen_words()));
        nm::ref<s32>(static_cast<u32>(next_screen_ptr)) = 0;
    }
    // On page kind 7, grey out row 13 when the chosen body cannot use that part.
    body_part_locked = 0;
    if ((s32) nm::page_kind() == 7) {
        page7_slot_idx = looks_slot_table[17];
        page7_part_val = nm::ref<s8>(static_cast<u32>(page7_slot_idx * 3) + static_cast<u32>(nm::view::EditorStateView(arg0).actors()) + 0x2AFu);
        if (native::wh_slot_record_flag_40((s32) page7_part_val) == 0) {
            body_part_locked = 1;
            row13_colour = -0xC0C0C1;
        } else {
            row13_colour = -1;
        }
        native::gwm_menu_widget_command(1, 0x13, 8, row13_colour, 0, 1);
    }
    // Show or hide the colour bar widgets for the focused part, and the hint text for
    // the parts that can be mirrored.
    cur_part_section = nm::part_edit_part();
    cur_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
    cur_row_idx = nm::view::EditorPageView(cur_row_ptr).cursor();
    active_part_id = nm::ref<s32>(nm::addr::part_edit_row_parts + static_cast<u32>(cur_part_section * 0x14 + cur_row_idx * 4));
    is_colour_part = (u32) (active_part_id - 0x1C) < 2U;
    if (is_colour_part != 0) {
        native::gwm_menu_widget_command(1, 0x22, 0, 0x8005, 0, 0);
        native::gwm_menu_widget_command(1, 0x23, 0, 0x8005, 0, 0);
        colour_widget_flags = 0x8005;
    } else {
        native::gwm_menu_widget_command(1, 0x22, 0, 0x80, 0, 0);
        native::gwm_menu_widget_command(1, 0x23, 0, 0x80, 0, 0);
        colour_widget_flags = 0x80;
    }
    colour_widget_ret = native::gwm_menu_widget_command(1, 0x24, 0, colour_widget_flags, 0, 0);
    scroll_state_init = nm::ref<s32>(nm::addr::menu_scroll_state);
    bool show_widget_20 = false;
    if (scroll_state_init == 0) {
        is_part_19 = active_part_id == 0x19;
        if ((((u32) (active_part_id - 0x17) < 2U) | is_part_19) == 0) {
            if (active_part_id == 0x1A) {
                show_widget_20 = true;
            }
        } else {
            show_widget_20 = true;
        }
    } else {
    }
    if (show_widget_20) {
        hint_visible_ret = native::gwm_menu_widget_command(1, 0x20, 0x16, 0, 0, 0);
        if ((hint_visible_ret == 0) || (prev_hint_part = nm::ref<s32>(nm::addr::editor_prev_hint_part), (prev_hint_part != active_part_id))) {
            hint_text_ptr = nm::ptr<s32>(nm::addr::part_edit_hint_texts)[active_part_id];
            native::gwm_make_text_widget(1, 0x21, 0x113, 0xDA, 8, 0x10, hint_text_ptr, static_cast<u32>(5), -1, -1);
            native::gwm_menu_widget_command(1, 0x20, 0, 0x8005, 0, 0);
            native::gwm_menu_widget_command(1, 0x21, 0, 0x8005, 0, 0);
        }
    } else {
        active_part_id = 0;
        if (native::gwm_menu_widget_command(1, 0x20, 0x16, 0, 0, 0) != 0) {
            native::gwm_menu_widget_command(1, 0x20, 0, 0x80, 0, 0);
            native::gwm_menu_widget_command(1, 0x21, 0, 0x80, 0, 0);
            active_part_id = 0;
        }
    }
    // Common end of frame: block input while the scroll delay runs and turn the
    // preview model with the stick.
    auto run_part_edit_tail = [&]() {
        tail_scroll_counter = nm::ref<s32>(nm::addr::menu_scroll_counter);
        nm::ref<u8>(nm::addr::part_edit_recheck_flag) = 0U;
        if (tail_scroll_counter > 0) {
            nm::ref<s32>(nm::view::EditorStateView(arg0).next_screen_words()) = -0x13;
        }
        stick_rotate_x = (nm::view::EditorStateView(arg0).stick_x());
        tail_actor = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
        nm::view::SceneActorView(tail_actor).facing() = LIFT_TRUNC_W_S(((f32) (nm::view::SceneActorView(tail_actor).facing()) - (stick_rotate_x * 80.0f)));
    };
    pressed_init = (nm::view::EditorStateView(arg0).pressed());
    nm::ref<s32>(nm::addr::editor_prev_hint_part) = active_part_id;
    pressed_mirror_btn = pressed_init & 2;
    // C-left on a left/right paired part (elbow or knee pads): copy this side's choice
    // and colours to the other side and refresh that row's label and colour bars.
    if ((pressed_mirror_btn != 0) && (mirror_scroll_counter = nm::ref<s32>(nm::addr::menu_scroll_counter), (mirror_scroll_counter < 0)) && (active_part_id != 0)) {
        mirror_next_screen_ptr = (static_cast<s32>(nm::view::EditorStateView(arg0).next_screen_words()));
        mirror_part_section = nm::part_edit_part();
        mirror_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
        mirror_row_idx = nm::view::EditorPageView(mirror_row_ptr).cursor();
        mirror_next_screen_val = nm::ref<s32>(nm::addr::appearance_row_next_screen_words + static_cast<u32>(mirror_part_section * 0x14 + mirror_row_idx * 4));
        mirror_side_idx = 0;
        nm::ref<s32>(static_cast<u32>(mirror_next_screen_ptr)) = mirror_next_screen_val;
        nm::ref<s32>(nm::addr::menu_scroll_counter) = 5;
        mirrored_part_val = 0;
        if (active_part_id != 0x18) {
            is_upper_mirror_part = active_part_id < 0x19;
            if (is_upper_mirror_part != 0) {
                mirror_query_part = active_part_id;
                if (active_part_id == 0x17) {
                    mirror17_actor_a = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                    mirror17_byte1 = (nm::view::SceneActorView(mirror17_actor_a).wanted_right_elbow_colour());
                    mirror17_byte2 = (nm::view::SceneActorView(mirror17_actor_a).wanted_right_elbow_2());
                    (nm::view::SceneActorView(mirror17_actor_a).wanted_left_elbow()) = (s8) (nm::view::SceneActorView(mirror17_actor_a).wanted_right_elbow());
                    (nm::view::SceneActorView(mirror17_actor_a).wanted_left_elbow_colour()) = mirror17_byte1;
                    (nm::view::SceneActorView(mirror17_actor_a).wanted_left_elbow_2()) = mirror17_byte2;
                    mirror17_actor_b = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                    mirrored_opt_first = nm::part_edit_option_second();
                    mirrored_part_val = nm::view::SceneActorView(mirror17_actor_b).wanted_left_elbow();
                    mirrored_colour_first = nm::part_edit_second_colour();
                    nm::part_edit_option_first() = mirrored_opt_first;
                    nm::part_edit_looks_value() = mirrored_colour_first;
                    mirror_query_part = active_part_id;
                }
            } else if (active_part_id != 0x19) {
                mirror_query_part = active_part_id;
                if (active_part_id == 0x1A) {
                    mirror1a_actor_a = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                    mirror1a_byte1 = (nm::view::SceneActorView(mirror1a_actor_a).wanted_left_knee_colour());
                    mirror1a_byte2 = (nm::view::SceneActorView(mirror1a_actor_a).wanted_left_knee_2());
                    (nm::view::SceneActorView(mirror1a_actor_a).wanted_right_knee()) = (s8) (nm::view::SceneActorView(mirror1a_actor_a).wanted_left_knee());
                    (nm::view::SceneActorView(mirror1a_actor_a).wanted_right_knee_colour()) = mirror1a_byte1;
                    (nm::view::SceneActorView(mirror1a_actor_a).wanted_right_knee_2()) = mirror1a_byte2;
                    mirror1a_actor_b = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                    mirrored_opt_second = nm::part_edit_option_first();
                    mirrored_part_val = nm::view::SceneActorView(mirror1a_actor_b).wanted_right_knee();
                    mirrored_colour_second = nm::part_edit_looks_value();
                    mirror_side_idx = 1;
                    nm::part_edit_option_second() = mirrored_opt_second;
                    nm::part_edit_second_colour() = mirrored_colour_second;
                    mirror_query_part = active_part_id;
                }
            } else {
                mirror19_actor_a = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                mirror19_byte1 = (nm::view::SceneActorView(mirror19_actor_a).wanted_right_knee_colour());
                mirror19_byte2 = (nm::view::SceneActorView(mirror19_actor_a).wanted_right_knee_2());
                (nm::view::SceneActorView(mirror19_actor_a).wanted_left_knee()) = (s8) (nm::view::SceneActorView(mirror19_actor_a).wanted_right_knee());
                (nm::view::SceneActorView(mirror19_actor_a).wanted_left_knee_colour()) = mirror19_byte1;
                (nm::view::SceneActorView(mirror19_actor_a).wanted_left_knee_2()) = mirror19_byte2;
                mirror19_actor_b = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                mirrored_opt_first = nm::part_edit_option_second();
                mirrored_part_val = nm::view::SceneActorView(mirror19_actor_b).wanted_left_knee();
                mirrored_colour_first = nm::part_edit_second_colour();
                nm::part_edit_option_first() = mirrored_opt_first;
                nm::part_edit_looks_value() = mirrored_colour_first;
                mirror_query_part = active_part_id;
            }
        } else {
            mirror18_actor_a = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
            mirror18_byte1 = (nm::view::SceneActorView(mirror18_actor_a).wanted_left_elbow_colour());
            mirror18_byte2 = (nm::view::SceneActorView(mirror18_actor_a).wanted_left_elbow_2());
            (nm::view::SceneActorView(mirror18_actor_a).wanted_right_elbow()) = (s8) (nm::view::SceneActorView(mirror18_actor_a).wanted_left_elbow());
            (nm::view::SceneActorView(mirror18_actor_a).wanted_right_elbow_colour()) = mirror18_byte1;
            (nm::view::SceneActorView(mirror18_actor_a).wanted_right_elbow_2()) = mirror18_byte2;
            mirror18_actor_b = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
            mirrored_opt_second = nm::part_edit_option_first();
            mirrored_part_val = nm::view::SceneActorView(mirror18_actor_b).wanted_right_elbow();
            mirrored_colour_second = nm::part_edit_looks_value();
            mirror_side_idx = 1;
            nm::part_edit_option_second() = mirrored_opt_second;
            nm::part_edit_second_colour() = mirrored_colour_second;
            mirror_query_part = active_part_id;
        }
        part_edit_find_part_option_host(mirror_query_part, (s32) mirrored_part_val, part_option_buf, sizeof(part_option_buf));
        mirror_widget_id = mirror_side_idx + 0x17;
        mirror_widget_y = (mirror_side_idx * 0x28) + 0x55;
        mirror_widget_parent = (mirror_side_idx * 2) + 0x12;
        native::gla_make_text_and_picture_widget_host(1, mirror_widget_id, 0xA0, mirror_widget_y, 0xA, 0xC, part_option_buf + 3, 5u, 0, 1, 0x50, 0xA, 0x4A10u, 0x4A0Fu, mirror_widget_parent, -1);
        mirror_widget_cmd_ret = native::gwm_menu_widget_command(1, mirror_widget_id, 0, 0x8005, 0, 0);
        mirror_opt1 = nm::part_edit_option_first();
        mirror_opt2 = nm::part_edit_option_second();
        mirror_page_kind = nm::page_kind();
        mirror_marker_row1 = nm::part_edit_marker_row_widget();
        mirror_marker_row2 = nm::part_edit_second_marker_row_widget();
        mirror_bars_ret = native::cfg_update_part_colour_bars((s32) arg0, mirror_page_kind, mirror_opt1, mirror_opt2, mirror_marker_row1, mirror_marker_row2);
        mirror_bars_mask = mirror_bars_ret;
        mirror_marker_page = nm::page_kind();
        mirror_looks_val = nm::part_edit_looks_value();
        mirror_second_colour = nm::part_edit_second_colour();
        nm::ref<u8>(nm::addr::part_edit_colour_bars_shown) = mirror_bars_mask;
        mirror_bars_u8 = mirror_bars_mask & 0xFF;
        native::gam_place_part_colour_markers(mirror_marker_page, mirror_looks_val, mirror_second_colour, mirror_bars_u8);
    } else {
        scroll_state = nm::ref<s32>(nm::addr::menu_scroll_state);
        // State 0: row navigation.
        if (scroll_state == 0) {
            state0_part_section = nm::part_edit_part();
            state0_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
            state0_row_idx = nm::view::EditorPageView(state0_row_ptr).cursor();
            state0_part_id = nm::ref<s32>(nm::addr::part_edit_row_parts + static_cast<u32>(state0_part_section * 0x14 + state0_row_idx * 4));
            recheck_flag = nm::ref<u8>(nm::addr::part_edit_recheck_flag);
            nm::part_option_rows_part() = state0_part_id;
            // A re-check was requested: refresh the colour bars and step off rows whose bar is
            // not shown.
            if (recheck_flag != 0) {
                recheck_opt1 = nm::part_edit_option_first();
                recheck_opt2 = nm::part_edit_option_second();
                recheck_page_kind = nm::page_kind();
                recheck_marker_row1 = nm::part_edit_marker_row_widget();
                recheck_marker_row2 = nm::part_edit_second_marker_row_widget();
                recheck_bars_ret = native::cfg_update_part_colour_bars((s32) arg0, recheck_page_kind, recheck_opt1, recheck_opt2, recheck_marker_row1, recheck_marker_row2);
                recheck_bars_mask = recheck_bars_ret;
                recheck_marker_page = nm::page_kind();
                recheck_looks_val = nm::part_edit_looks_value();
                recheck_second_colour = nm::part_edit_second_colour();
                nm::ref<u8>(nm::addr::part_edit_colour_bars_shown) = recheck_bars_mask;
                recheck_bars_u8 = recheck_bars_mask & 0xFF;
                recheck_markers_ret = native::gam_place_part_colour_markers(recheck_marker_page, recheck_looks_val, recheck_second_colour, recheck_bars_u8);
                shown_bars_mask = nm::ref<u8>(nm::addr::part_edit_colour_bars_shown);
                bar1_shown = shown_bars_mask & 1;
                part_row_stride = (s32) nm::part_edit_part() * 0x14;
                for (;;) {
                    loop_part_id = nm::part_option_rows_part();
                    loop_is_bar1_part = (u32) (loop_part_id - 0x1B) < 2U;
                    if (((loop_is_bar1_part != 0) && (bar1_shown == 0)) || ((loop_part_id == 0x1D) && !(shown_bars_mask & 2))) {
                        dec_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                        dec_row_cur = nm::view::EditorPageView(dec_row_ptr).cursor();
                        dec_row_next = dec_row_cur - 1;
                        nm::view::EditorPageView(dec_row_ptr).cursor() = dec_row_next;
                        reload_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                        reload_row_idx = nm::view::EditorPageView(reload_row_ptr).cursor();
                        reloaded_part_id = nm::ref<s32>(nm::addr::part_edit_row_parts + static_cast<u32>(part_row_stride + reload_row_idx * 4));
                        nm::part_option_rows_part() = reloaded_part_id;
                        continue;
                    }
                    break;
                }
                nm::ref<u8>(nm::addr::part_edit_recheck_flag) = 0U;
            } else {
                prev_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                // A on a colour row, or an automatic step, moves down to the next row.
                pressed_a_check = (nm::view::EditorStateView(arg0).pressed());
                prev_row_idx = nm::view::EditorPageView(prev_row_ptr).cursor();
                pressed_a_btn = pressed_a_check & 0x8000;
                if ((pressed_a_btn != 0) && ((s32) nm::ref<s32>(nm::addr::menu_scroll_counter) < 0)) {
                    a_check_actor = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                    a_check_load_cd = (nm::view::SceneActorView(a_check_actor).load_countdown());
                    if (a_check_load_cd == 0) {
                        a_is_bar1_part = (u32) (state0_part_id - 0x1B) < 2U;
                        if ((a_is_bar1_part != 0) || ((state0_part_id == 0x1D))) {
                            if (!nm::state::zero_editor_pad_at(static_cast<u32>(arg0 + 4))) { native::mem_zero_bytes((s32) (arg0 + 4), 0x14); }
                            repeating_a_cur = (nm::view::EditorStateView(arg0).repeating());
                            repeating_a_down = repeating_a_cur | 0x400;
                            nm::view::EditorStateView(arg0).repeating() = (u16) repeating_a_down;
                        }
                    }
                }
                auto_step_flag = nm::ref<u8>(nm::addr::part_edit_auto_step_flag);
                if (auto_step_flag != 0) {
                    if (!nm::state::zero_editor_pad_at(static_cast<u32>(arg0 + 4))) { native::mem_zero_bytes((s32) (arg0 + 4), 0x14); }
                    repeating_auto_cur = (nm::view::EditorStateView(arg0).repeating());
                    nm::ref<u8>(nm::addr::part_edit_auto_step_flag) = 0U;
                    repeating_auto_down = repeating_auto_cur | 0x400;
                    nm::view::EditorStateView(arg0).repeating() = (u16) repeating_auto_down;
                }
                // Start jumps straight to the "done" row.
                pressed_start_check = (nm::view::EditorStateView(arg0).pressed());
                pressed_start_btn = pressed_start_check & 0x1000;
                if (pressed_start_btn != 0) {
                    if (!nm::state::zero_editor_pad_at(static_cast<u32>(arg0 + 4))) { native::mem_zero_bytes((s32) (arg0 + 4), 0x14); }
                    done_row_idx = 0;
                    done_row_offset = (s32) nm::part_edit_part() * 0x14;
                    for (;;) {
                        done_scan_part = nm::ref<s32>(nm::addr::part_edit_row_parts + static_cast<u32>(done_row_offset));
                        if (done_scan_part != 0x1E) {
                            done_row_idx += 1;
                            done_scan_more = done_row_idx < 5;
                            done_row_offset += 4;
                            if (done_scan_more != 0) {
                                continue;
                            }
                        } else {
                            done_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                            nm::view::EditorPageView(done_row_ptr).cursor() = done_row_idx;
                        }
                        break;
                    }
                }
                repeating_down_raw = (nm::view::EditorStateView(arg0).repeating());
                repeating_down_btn = repeating_down_raw & 0x400;
                if ((repeating_down_btn != 0) && ((s32) nm::ref<s32>(nm::addr::menu_scroll_counter) < 0)) {
                    down_actor = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                    down_load_cd = (nm::view::SceneActorView(down_actor).load_countdown());
                    if (down_load_cd == 0) {
                        down_row_count = nm::parameter_points_left();
                        down_part_section = nm::part_edit_part();
                        down_body_locked = body_part_locked != 0;
                        down_bars_mask = nm::ref<u8>(nm::addr::part_edit_colour_bars_shown);
                        down_row_parts_base = (down_part_section * 0x14) + nm::addr::part_edit_row_parts;
                        do {
                            for (;;) {
                                down_cur_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                down_cur_row = nm::view::EditorPageView(down_cur_row_ptr).cursor();
                                down_next_row = down_cur_row + 1;
                                nm::view::EditorPageView(down_cur_row_ptr).cursor() = down_next_row;
                                down_in_bounds = down_next_row < down_row_count;
                                if (down_in_bounds == 0) {
                                    down_wrap_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                    nm::view::EditorPageView(down_wrap_row_ptr).cursor() = 0;
                                }
                                down_read_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                down_read_row = nm::view::EditorPageView(down_read_row_ptr).cursor();
                                down_part_id = nm::ref<s32>(static_cast<u32>((down_read_row * 4) + down_row_parts_base));
                                down_is_bar1_part = (u32) (down_part_id - 0x1B) < 2U;
                                nm::part_option_rows_part() = down_part_id;
                                if ((down_is_bar1_part != 0) && !(down_bars_mask & 1)) {
                                    continue;
                                }
                                if ((down_part_id == 0x1D) && !(down_bars_mask & 2)) {
                                    continue;
                                }
                                break;
                            }
                            down_skip_locked_16 = (s32) (down_part_id == 0x16) & down_body_locked;
                        } while (down_skip_locked_16 != 0);
                        streak_dir = 2;
                    }
                }
                // Up/down move to the previous/next usable row, wrapping, and skipping colour rows
                // that are hidden and the locked body part row.
                repeating_up_raw = (nm::view::EditorStateView(arg0).repeating());
                repeating_up_btn = repeating_up_raw & 0x800;
                if ((repeating_up_btn != 0) && ((s32) nm::ref<s32>(nm::addr::menu_scroll_counter) < 0)) {
                    up_actor = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                    up_load_cd = (nm::view::SceneActorView(up_actor).load_countdown());
                    if (up_load_cd == 0) {
                        up_row_count = nm::parameter_points_left();
                        up_part_section = nm::part_edit_part();
                        up_last_row_idx = up_row_count - 1;
                        up_bars_mask = nm::ref<u8>(nm::addr::part_edit_colour_bars_shown);
                        up_row_parts_base = (up_part_section * 0x14) + nm::addr::part_edit_row_parts;
                        do {
                            for (;;) {
                                up_cur_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                up_cur_row = nm::view::EditorPageView(up_cur_row_ptr).cursor();
                                up_next_row = up_cur_row - 1;
                                nm::view::EditorPageView(up_cur_row_ptr).cursor() = up_next_row;
                                if (up_next_row < 0) {
                                    up_wrap_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                    nm::view::EditorPageView(up_wrap_row_ptr).cursor() = up_last_row_idx;
                                }
                                up_read_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                up_read_row = nm::view::EditorPageView(up_read_row_ptr).cursor();
                                up_part_id = nm::ref<s32>(static_cast<u32>((up_read_row * 4) + up_row_parts_base));
                                up_is_bar1_part = (u32) (up_part_id - 0x1B) < 2U;
                                nm::part_option_rows_part() = up_part_id;
                                if ((up_is_bar1_part != 0) && !(up_bars_mask & 1)) {
                                    continue;
                                }
                                if ((up_part_id == 0x1D) && !(up_bars_mask & 2)) {
                                    continue;
                                }
                                break;
                            }
                            up_skip_locked_16 = (s32) (up_part_id == 0x16) & (body_part_locked != 0);
                        } while (up_skip_locked_16 != 0);
                        streak_dir = 0;
                    }
                }
                // Row changed: play the tick and slide the cursor widget (with streak effects).
                new_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                new_row_idx = nm::view::EditorPageView(new_row_ptr).cursor();
                if (new_row_idx != prev_row_idx) {
                    native::menu_play_sound_panned(0x401, 0x80);
                    moved_part_id = nm::part_option_rows_part();
                    widget_move_frames = 1;
                    if (moved_part_id == 0x1E) {
                        widget_move_x = 62.0f;
                    } else if ((s32) ((u32) (moved_part_id - 0x1B) < 2U) == 0) {
                        if (moved_part_id == 0x1D) {
                            widget_move_x = 80.0f;
                        } else {
                            widget_move_x = 70.0f;
                        }
                    } else {
                        widget_move_x = 80.0f;
                    }
                    cursor_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                    cursor_row_idx = nm::view::EditorPageView(cursor_row_ptr).cursor();
                    cursor_widget_y = (cursor_row_idx * 0x14) + 0x55;
                    widget_move_y = (f32) cursor_widget_y;
                    cursor_move_ret = native::gwm_widget_glide_to(0, 0xA, widget_move_frames, widget_move_x, widget_move_y, 0);
                    streak1_x = widget_move_x;
                    streak1_y = widget_move_y;
                    native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(streak1_x), LIFT_TRUNC_W_S(streak1_y) - 7, 0, streak_dir);
                    streak2_x = widget_move_x;
                    streak2_y = widget_move_y;
                    native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(streak2_x), LIFT_TRUNC_W_S(streak2_y) + 6, 0, streak_dir);
                    streak3_x = widget_move_x;
                    streak3_y = widget_move_y;
                    native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(streak3_x) - 0x32, LIFT_TRUNC_W_S(streak3_y), 1, streak_dir);
                    streak4_x = widget_move_x;
                    native::gcf_spawn_page_streak(LIFT_TRUNC_W_S(streak4_x) + 0x33, LIFT_TRUNC_W_S(widget_move_y), 1, streak_dir);
                    cam_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                    cam_part_section = nm::part_edit_part();
                    cam_row_idx = nm::view::EditorPageView(cam_row_ptr).cursor();
                    cam_row_part_ptr = (cam_row_idx * 4) + (s32) ((cam_part_section * 0x14) + nm::addr::part_edit_row_parts);
                    do {
                        cam_part_id = *cam_row_part_ptr;
                        cam_is_bar2_part = cam_part_id == 0x1D;
                        cam_row_part_ptr -= 4;
                    } while ((((u32) (cam_part_id - 0x1B) < 2U) | cam_is_bar2_part) != 0);
                    cam_place_offset = cam_part_id * 0x10;
                    if (cam_part_id != 0x1E) {
                        cam_actor = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                        cam_actor_x = nm::ref<s32>(nm::addr::part_edit_actor_place_x + static_cast<u32>(cam_place_offset));
                        cam_actor_y = nm::ref<s32>(nm::addr::part_edit_actor_place_y + static_cast<u32>(cam_place_offset));
                        cam_actor_z = nm::ref<s32>(nm::addr::part_edit_actor_place_z + static_cast<u32>(cam_place_offset));
                        cam_actor_facing = nm::ref<s32>(nm::addr::part_edit_actor_place_facing + static_cast<u32>(cam_place_offset));
                        nm::view::SceneActorView(cam_actor).x_i() = cam_actor_x;
                        nm::view::SceneActorView(cam_actor).y_i() = cam_actor_y;
                        nm::view::SceneActorView(cam_actor).z_i() = cam_actor_z;
                        nm::view::SceneActorView(cam_actor).facing() = cam_actor_facing;
                    }
                }
                state0_next_screen_ptr = (static_cast<s32>(nm::view::EditorStateView(arg0).next_screen_words()));
                if ((s32) nm::ref<s32>(static_cast<u32>(state0_next_screen_ptr)) != -0x13) {
                    state0_ns_section = nm::part_edit_part();
                    state0_ns_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                    state0_ns_row_idx = nm::view::EditorPageView(state0_ns_row_ptr).cursor();
                    state0_ns_val = nm::ref<s32>(nm::addr::appearance_row_next_screen_words + static_cast<u32>(state0_ns_section * 0x14 + state0_ns_row_idx * 4));
                    nm::ref<s32>(static_cast<u32>(state0_next_screen_ptr)) = state0_ns_val;
                }
                if ((s32) nm::editor_view_only() == 0) {
                    repeating_left_raw = (nm::view::EditorStateView(arg0).repeating());
                    repeating_left_btn = repeating_left_raw & 0x200;
                    if (repeating_left_btn != 0) {
                        left_part_id = nm::part_option_rows_part();
                        left_is_lt_1d = left_part_id < 0x1D;
                        if (left_part_id != 0x1C) {
                            if (left_is_lt_1d != 0) {
                                if (left_part_id == 0x1B) {
                                    native::menu_play_sound_panned(0x404, 0x80);
                                    left_colour_ptr = (P<s32> )nm::addr::part_edit_looks_value;
                                    left_bar1_cur = nm::part_edit_looks_value();
                                    left_bar1_dec = left_bar1_cur - 1;
                                    if (left_bar1_cur != -1) {
                                        nm::part_edit_looks_value() = left_bar1_dec;
                                        if (left_bar1_dec < 0) {
                                            left_colour_wrap = 7;
                                            *left_colour_ptr = left_colour_wrap;
                                        }
                                    } else {
                                    }
                                }
                            } else {
                                if (left_part_id == 0x1D) {
                                    native::menu_play_sound_panned(0x404, 0x80);
                                    left_colour_ptr = (P<s32> )nm::addr::part_edit_second_colour;
                                    left_bar2_cur = *left_colour_ptr;
                                    left_bar2_dec = left_bar2_cur - 1;
                                    if (left_bar2_cur != -1) {
                                        *left_colour_ptr = left_bar2_dec;
                                        if (left_bar2_dec < 0) {
                                            left_colour_wrap = 0xB;
                                            *left_colour_ptr = left_colour_wrap;
                                        }
                                    } else {
                                    }
                                }
                            }
                        } else {
                            native::menu_play_sound_panned(0x404, 0x80);
                            left_colour_ptr = (P<s32> )nm::addr::part_edit_looks_value;
                            left_bar2_cur = *left_colour_ptr;
                            left_bar2_dec = left_bar2_cur - 1;
                            if (left_bar2_cur != -1) {
                                *left_colour_ptr = left_bar2_dec;
                                if (left_bar2_dec < 0) {
                                    left_colour_wrap = 0xB;
                                    *left_colour_ptr = left_colour_wrap;
                                }
                            } else {
                            }
                        }
                        left_marker_page = nm::page_kind();
                        left_looks_val = nm::part_edit_looks_value();
                        left_second_colour = nm::part_edit_second_colour();
                        left_bars_shown = nm::ref<u8>(nm::addr::part_edit_colour_bars_shown);
                        native::gam_place_part_colour_markers(left_marker_page, left_looks_val, left_second_colour, (s32) left_bars_shown);
                    }
                    repeating_right_raw = (nm::view::EditorStateView(arg0).repeating());
                    repeating_right_btn = repeating_right_raw & 0x100;
                    if (repeating_right_btn != 0) {
                        right_part_id = nm::part_option_rows_part();
                        right_is_lt_1d = right_part_id < 0x1D;
                        if (right_part_id != 0x1C) {
                            if (right_is_lt_1d != 0) {
                                if (right_part_id == 0x1B) {
                                    native::menu_play_sound_panned(0x404, 0x80);
                                    right_colour_ptr = (P<s32> )nm::addr::part_edit_looks_value;
                                    right_bar1_cur = nm::part_edit_looks_value();
                                    right_bar1_inc = right_bar1_cur + 1;
                                    if (right_bar1_cur != -1) {
                                        nm::part_edit_looks_value() = right_bar1_inc;
                                        right_colour_in_range = right_bar1_inc < 8;
                                        if (right_colour_in_range == 0) {
                                            *right_colour_ptr = 0;
                                        }
                                    } else {
                                    }
                                }
                            } else {
                                if (right_part_id == 0x1D) {
                                    native::menu_play_sound_panned(0x404, 0x80);
                                    right_colour_ptr = (P<s32> )nm::addr::part_edit_second_colour;
                                    right_bar2_cur = *right_colour_ptr;
                                    right_bar2_inc = right_bar2_cur + 1;
                                    if (right_bar2_cur != -1) {
                                        *right_colour_ptr = right_bar2_inc;
                                        right_colour_in_range = right_bar2_inc < 0xC;
                                        if (right_colour_in_range == 0) {
                                            *right_colour_ptr = 0;
                                        }
                                    } else {
                                    }
                                }
                            }
                        } else {
                            native::menu_play_sound_panned(0x404, 0x80);
                            right_colour_ptr = (P<s32> )nm::addr::part_edit_looks_value;
                            right_bar2_cur = *right_colour_ptr;
                            right_bar2_inc = right_bar2_cur + 1;
                            if (right_bar2_cur != -1) {
                                *right_colour_ptr = right_bar2_inc;
                                right_colour_in_range = right_bar2_inc < 0xC;
                                if (right_colour_in_range == 0) {
                                    *right_colour_ptr = 0;
                                }
                            } else {
                            }
                        }
                        right_marker_page = nm::page_kind();
                        right_looks_val = nm::part_edit_looks_value();
                        right_second_colour = nm::part_edit_second_colour();
                        right_bars_shown = nm::ref<u8>(nm::addr::part_edit_colour_bars_shown);
                        native::gam_place_part_colour_markers(right_marker_page, right_looks_val, right_second_colour, (s32) right_bars_shown);
                    }
                    pressed_c_down_raw = (nm::view::EditorStateView(arg0).pressed());
                    pressed_c_down_btn = pressed_c_down_raw & 4;
                    if (pressed_c_down_btn != 0) {
                        shade_dec_part_id = nm::part_option_rows_part();
                        if (shade_dec_part_id != 0x1C) {
                            if (shade_dec_part_id == 0x1D) {
                                native::menu_play_sound_panned(0x404, 0x80);
                                shade_dec_ptr = (P<s32> )nm::addr::part_edit_option_second;
                                shade_dec_cur = *shade_dec_ptr;
                                shade_dec_next = shade_dec_cur - 1;
                                if (shade_dec_cur != -1) {
                                    *shade_dec_ptr = shade_dec_next;
                                    if (shade_dec_next < 0) {
                                        *shade_dec_ptr = 2;
                                    }
                                }
                            }
                        } else {
                            native::menu_play_sound_panned(0x404, 0x80);
                            shade_dec_ptr = (P<s32> )nm::addr::part_edit_option_first;
                            shade_dec_cur = *shade_dec_ptr;
                            shade_dec_next = shade_dec_cur - 1;
                            if (shade_dec_cur != -1) {
                                *shade_dec_ptr = shade_dec_next;
                                if (shade_dec_next < 0) {
                                    *shade_dec_ptr = 2;
                                }
                            }
                        }
                        shade_dec_opt1 = nm::part_edit_option_first();
                        shade_dec_opt2 = nm::part_edit_option_second();
                        shade_dec_page = nm::page_kind();
                        shade_dec_marker1 = nm::part_edit_marker_row_widget();
                        shade_dec_marker2 = nm::part_edit_second_marker_row_widget();
                        shade_dec_bars_mask = native::cfg_update_part_colour_bars((s32) arg0, shade_dec_page, shade_dec_opt1, shade_dec_opt2, shade_dec_marker1, shade_dec_marker2);
                        nm::ref<u8>(nm::addr::part_edit_colour_bars_shown) = (u8) shade_dec_bars_mask;
                        native::gwm_menu_widget_command(1, 0x1C, 7, 0xFF, 0, 0);
                        native::gwm_menu_widget_command(1, 0x1D, 7, 0xFF, 0, 0);
                    }
                    pressed_c_up_raw = (nm::view::EditorStateView(arg0).pressed());
                    pressed_c_up_btn = pressed_c_up_raw & 8;
                    if (pressed_c_up_btn != 0) {
                        shade_inc_part_id = nm::part_option_rows_part();
                        if (shade_inc_part_id != 0x1C) {
                            if (shade_inc_part_id == 0x1D) {
                                native::menu_play_sound_panned(0x404, 0x80);
                                shade_inc_ptr = (P<s32> )nm::addr::part_edit_option_second;
                                shade_inc_cur = *shade_inc_ptr;
                                shade_inc_next = shade_inc_cur + 1;
                                if (shade_inc_cur != -1) {
                                    *shade_inc_ptr = shade_inc_next;
                                    shade_inc_in_range = shade_inc_next < 3;
                                    if (shade_inc_in_range == 0) {
                                        *shade_inc_ptr = 0;
                                    }
                                }
                            }
                        } else {
                            native::menu_play_sound_panned(0x404, 0x80);
                            shade_inc_ptr = (P<s32> )nm::addr::part_edit_option_first;
                            shade_inc_cur = *shade_inc_ptr;
                            shade_inc_next = shade_inc_cur + 1;
                            if (shade_inc_cur != -1) {
                                *shade_inc_ptr = shade_inc_next;
                                shade_inc_in_range = shade_inc_next < 3;
                                if (shade_inc_in_range == 0) {
                                    *shade_inc_ptr = 0;
                                }
                            }
                        }
                        shade_inc_opt1 = nm::part_edit_option_first();
                        shade_inc_opt2 = nm::part_edit_option_second();
                        shade_inc_page = nm::page_kind();
                        shade_inc_marker1 = nm::part_edit_marker_row_widget();
                        shade_inc_marker2 = nm::part_edit_second_marker_row_widget();
                        shade_inc_bars_mask = native::cfg_update_part_colour_bars((s32) arg0, shade_inc_page, shade_inc_opt1, shade_inc_opt2, shade_inc_marker1, shade_inc_marker2);
                        nm::ref<u8>(nm::addr::part_edit_colour_bars_shown) = (u8) shade_inc_bars_mask;
                        native::gwm_menu_widget_command(1, 0x1C, 7, 0xFF, 0, 0);
                        native::gwm_menu_widget_command(1, 0x1D, 7, 0xFF, 0, 0);
                    }
                    colour_slot_idx = 0;
                    colour_val_ptr = (P<s32> )nm::addr::part_edit_looks_value;
                    colour_shade_ptr = (P<s32> )nm::addr::part_edit_option_first;
                    do {
                        preview_colours[colour_slot_idx] = -1;
                        colour_shade_val = *colour_shade_ptr;
                        if (colour_shade_val == -1) {
                            direct_colour_val = *colour_val_ptr;
                            preview_colours[colour_slot_idx] = direct_colour_val;
                        } else {
                            shaded_colour_val = *colour_val_ptr;
                            if (shaded_colour_val == 0) {
                                preview_colours[colour_slot_idx] = 0;
                            } else if (shaded_colour_val == 0xB) {
                                preview_colours[colour_slot_idx] = 0x1F;
                            } else {
                                preview_colours[colour_slot_idx] = (colour_shade_val * 0xA) + shaded_colour_val;
                            }
                        }
                        colour_val_ptr += 4;
                        colour_shade_ptr += 4;
                        colour_slot_idx += 1;
                        colour_loop_more = colour_slot_idx < 2;
                    } while (colour_loop_more != 0);
                    preview_bars_shown = nm::ref<u8>(nm::addr::part_edit_colour_bars_shown);
                    preview_page_kind = nm::page_kind();
                    preview_colour1 = preview_colours[0];
                    preview_colour2 = preview_colours[1];
                    preview_colours_changed = native::gcf_set_preview_part_colours((s32) arg0, preview_page_kind, preview_colour1, preview_colour2, static_cast<u8>((s32) preview_bars_shown)) & 0xFF;
                    if (preview_colours_changed != 0) {
                        nm::ref<s32>(nm::addr::menu_scroll_counter) = 5;
                    }
                }
                // A pressed: on the "done" row leave the page; on a part row open its option list
                // (state 1), sliding the other rows away.
                confirm_pressed_raw = (nm::view::EditorStateView(arg0).pressed());
                confirm_pressed_a = confirm_pressed_raw & 0x8000;
                if (confirm_pressed_a != 0) {
                    confirm_part_id = nm::part_option_rows_part();
                    if (confirm_part_id == 0x1E) {
                        native::menu_play_sound_panned(0x402, 0x80);
                        exit_state_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                        exit_next_state = nm::view::EditorPageView(exit_state_ptr).back_page();
                        nm::view::EditorStateView(arg0).page() = exit_next_state;
                        run_part_edit_tail();
                    } else {
                        confirm_part_rel_1b = confirm_part_id - 0x1B;
                        if ((s32) nm::editor_view_only() == 0) {
                            confirm_is_bar1_part = (u32) confirm_part_rel_1b < 2U;
                            if ((confirm_is_bar1_part == 0) && (confirm_part_inv = ~confirm_part_id, confirm_part_valid = confirm_part_inv != 0, (((confirm_part_id != 0x1D) & confirm_part_valid) != 0))) {
                                native::menu_play_sound_panned(0x402, 0x80);
                                open_list_part_id = nm::part_option_rows_part();
                                slot_index_raw = open_list_part_id - 4;
                                slot_index_nonneg_mask = (~slot_index_raw) >> 0x1F;
                                looks_slot_idx = looks_slot_table[slot_index_raw & slot_index_nonneg_mask];
                                open_list_actor = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                                looks_byte_offset = (looks_slot_idx * 3) + 0x2AF;
                                edited_looks_ptr = open_list_actor + looks_byte_offset;
                                nm::ref<P<s8>>(nm::addr::part_edit_looks_ptr) = edited_looks_ptr;
                                saved_part_val = *edited_looks_ptr;
                                nm::ref<s32>(nm::addr::ai_plan_72_x_f64_330) = (s32) saved_part_val;
                                part_edit_find_part_option_host(open_list_part_id, (s32) saved_part_val, part_option_buf, sizeof(part_option_buf));
                                found_group_id = part_option_buf[0];
                                if (found_group_id != 0xFF) {
                                    fill_rows_part_id = nm::part_option_rows_part();
                                    fill_rows_cur_val = nm::ref<s32>(nm::addr::ai_plan_72_x_f64_330);
                                    fill_rows_body_kind = nm::part_edit_body_option_kind_low();
                                    nm::part_option_rows_group() = (s32) found_group_id;
                                    const bool open_game_picker = native::caw_game_picker_available(fill_rows_part_id);
                                    if (open_game_picker) {
                                        // Arena-style two-step Game Picker (state 3): pick a game first, then pick its parts.
                                        native::caw_game_picker_clear();
                                        const s32 g_count = native::caw_game_picker_count(fill_rows_part_id);
                                        const s32 g_init = native::caw_game_picker_initial_index(fill_rows_part_id, (u8)(fill_rows_cur_val & 0xFF));
                                        nm::ref<s32>(nm::addr::ai_plan_65_66_f64_50) = 1;
                                        nm::ref<s32>(nm::addr::menu_scroll_state) = 3;
                                        const u32 spec = nm::addr::scroll_list_items;
                                        *P<s32>(spec + 0x00u) = g_count;
                                        *P<s32>(spec + 0x04u) = 5;
                                        *P<s32>(spec + 0x08u) = 0x96;
                                        *P<s32>(spec + 0x0Cu) = 0x69;
                                        *P<s32>(spec + 0x10u) = 0x50;
                                        *P<s32>(spec + 0x14u) = 0x10;
                                        *P<s32>(spec + 0x18u) = g_init;
                                        *P<s32>(spec + 0x1Cu) = 0xCC;
                                        *P<s32>(spec + 0x20u) = 0;
                                        *P<s32>(spec + 0x24u) = 8;
                                        *P<s32>(spec + 0x28u) = 0;
                                        *P<u32>(spec + 0x2Cu) = arg0.a;
                                        *P<s32>(spec + 0x30u) = (s32)nm::addr::menu_effect_callback_addr;
                                        native::gla_set_up_scroll_list(P<s32>(spec));
                                        nm::page_input_delay() = 5;
                                        u8 sel_game_lbl[0x20] = "SELECT GAME";
                                        native::gla_make_text_and_picture_widget_host(1, 0x19, 0x41, 0x69, 0xA, 0xC, sel_game_lbl, 5u, 0, 1, 0x46, 0xA, 0x4A10u, 0x4A0Fu, -1, -1);
                                        native::gwm_menu_widget_command(1, 0x19, 0x10, 0xA, 0, 1);
                                    } else {
                                        native::cfg_fill_part_option_rows(fill_rows_part_id, (s32) found_group_id, fill_rows_cur_val, (s32) fill_rows_body_kind, arg0);
                                        group_info_part_id = nm::part_option_rows_part();
                                        if (group_info_part_id == 4) {
                                            group_info_part_id = 4;
                                            group_info_query = -1;
                                        } else {
                                            group_info_query = -4;
                                            if (nm::part_edit_body_option_kind() == 1) {
                                                group_info_query = -3;
                                            }
                                        }
                                        part_edit_part_option_info_host(group_info_part_id, group_info_query, part_option_buf, sizeof(part_option_buf));
                                        group_count_val = part_option_buf[0];
                                        nm::ref<s32>(nm::addr::ai_plan_65_66_f64_50) = (s32) group_count_val;
                                        has_single_group = (s32) group_count_val < 2;
                                        if (has_single_group == 0) {
                                            group_hdr_part_id = nm::part_option_rows_part();
                                            group_hdr_group_id = nm::part_option_rows_group();
                                            part_edit_part_option_info_host(group_hdr_part_id, group_hdr_group_id, part_option_buf, sizeof(part_option_buf));
                                            native::gla_make_text_and_picture_widget_host(1, 0x19, 0x41, 0x69, 0xA, 0xC, part_option_buf, 5u, 0, 1, 0x3C, 0xA, 0x4A10u, 0x4A0Fu, -1, -1);
                                            native::gla_make_picture_widget(1, 0x1A, 0x1C, 0x6A, 0xA, 0xA, 0x49B3u, 0x49B2u, 0x19, -1, 0x1000);
                                            native::gla_make_picture_widget(1, 0x1B, 0x66, 0x69, 0xA, 0xA, 0x49B3u, 0x49B2u, 0x19, -1, 0x1000);
                                            native::gwm_menu_widget_command(1, 0x1A, 5, 0x5A, 0, 0);
                                            native::gwm_menu_widget_command(1, 0x1B, 5, -0x5A, 0, 0);
                                            native::gwm_menu_widget_command(1, 0x1A, 0x28, 0, 0, 0);
                                            native::gwm_menu_widget_command(1, 0x1B, 0x28, 0, 0, 0);
                                            native::gwm_menu_widget_command(1, 0x19, 0x10, 0xA, 0, 1);
                                        }
                                    }
                                    hide_row_idx = 0;
                                    if ((s32) nm::parameter_points_left() > 0) {
                                        hide_widget_id = 0x12;
                                        do {
                                            hide_cur_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                            hide_cur_row_idx = nm::view::EditorPageView(hide_cur_row_ptr).cursor();
                                            if (hide_row_idx != hide_cur_row_idx) {
                                                hide_row_cmd_ret = native::gwm_menu_widget_command(1, hide_widget_id, 0xF, 5, 0, 1);
                                            } else {
                                                widget_move_frames = 5;
                                                widget_move_x = 70.0f;
                                                widget_move_y = 85.0f;
                                                native::gwm_widget_glide_to(1, hide_widget_id, widget_move_frames, widget_move_x, widget_move_y, 0);
                                                hide_cursor_ret = native::gwm_widget_glide_to(0, 0xA, widget_move_frames, widget_move_x, widget_move_y, 0);
                                                widget_move_x = 160.0f;
                                                hide_sel_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                                hide_sel_row_idx = nm::view::EditorPageView(hide_sel_row_ptr).cursor();
                                                hide_cmd_widget = 0x18;
                                                if (hide_sel_row_idx == 0) {
                                                    hide_cmd_widget = 0x17;
                                                }
                                                hide_row_cmd_ret = native::gwm_widget_glide_to(1, hide_cmd_widget, widget_move_frames, widget_move_x, widget_move_y, 0);
                                            }
                                            hide_widget_id += 1;
                                            hide_row_idx += 1;
                                            hide_loop_more = hide_row_idx < (s32) nm::parameter_points_left();
                                        } while (hide_loop_more != 0);
                                    }
                                    hide_bar1_shown = (s32) nm::ref<u8>(nm::addr::part_edit_colour_bars_shown) & 1;
                                    if (hide_bar1_shown != 0) {
                                        native::gwm_menu_widget_command(1, 0x1E, 0xF, 5, 0, 0);
                                    }
                                    hide_bar2_shown = (s32) nm::ref<u8>(nm::addr::part_edit_colour_bars_shown) & 2;
                                    if (hide_bar2_shown != 0) {
                                        native::gwm_menu_widget_command(1, 0x1F, 0xF, 5, 0, 0);
                                    }
                                    nm::ref<s32>(nm::addr::menu_scroll_state) = open_game_picker ? 3 : 1;
                                    run_part_edit_tail();
                                }
                            } else {
                                run_part_edit_tail();
                            }
                        } else {
                            run_part_edit_tail();
                        }
                    }
                } else {
                    cancel_pressed_b = confirm_pressed_raw & 0x4000;
                    if (cancel_pressed_b != 0) {
                        native::menu_play_sound_panned(0x403, 0x80);
                        cancel_actor = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                        backup_looks_src = arg0 + 0x2B6;
                        actor_looks_dst = cancel_actor + 0x2AF;
                        looks_align_or = (s32) backup_looks_src | actor_looks_dst;
                        looks_copy_word = looks_align_or & 3;
                        backup_looks_end = arg0 + 0x2E6;
                        if (looks_copy_word != 0) {
                            do {
                                unaligned_lwl_word = lift_lwl(looks_copy_word, backup_looks_src, 0);
                                looks_copy_word = lift_lwr(unaligned_lwl_word, backup_looks_src, 3);
                                unaligned_word1 = lift_unaligned_load32(backup_looks_src, 4);
                                unaligned_word2 = lift_unaligned_load32(backup_looks_src, 8);
                                unaligned_word3 = lift_unaligned_load32(backup_looks_src, 0xC);
                                lift_unaligned_store32(actor_looks_dst, 0, looks_copy_word);
                                lift_unaligned_store32(actor_looks_dst, 4, unaligned_word1);
                                lift_unaligned_store32(actor_looks_dst, 8, unaligned_word2);
                                lift_unaligned_store32(actor_looks_dst, 0xC, unaligned_word3);
                                backup_looks_src += 0x10;
                                actor_looks_dst += 0x10;
                            } while (backup_looks_src != backup_looks_end);
                        } else {
                            do {
                                looks_copy_word = nm::ref<s32>(backup_looks_src.a);
                                aligned_word1 = (nm::view::CostumeLooksChunkView(backup_looks_src).w4());
                                aligned_word2 = (nm::view::CostumeLooksChunkView(backup_looks_src).w8());
                                aligned_word3 = (nm::view::CostumeLooksChunkView(backup_looks_src).w12());
                                nm::ref<s32>(static_cast<u32>(actor_looks_dst)) = looks_copy_word;
                                (nm::view::CostumeLooksChunkView(actor_looks_dst).w4()) = aligned_word1;
                                (nm::view::CostumeLooksChunkView(actor_looks_dst).w8()) = aligned_word2;
                                (nm::view::CostumeLooksChunkView(actor_looks_dst).w12()) = aligned_word3;
                                backup_looks_src += 0x10;
                                actor_looks_dst += 0x10;
                            } while (backup_looks_src != backup_looks_end);
                        }
                        tail_lwl_word = lift_lwl(looks_copy_word, backup_looks_src, 0);
                        tail_word0 = lift_lwr(tail_lwl_word, backup_looks_src, 3);
                        tail_word1 = lift_unaligned_load32(backup_looks_src, 4);
                        tail_word2 = lift_unaligned_load32(backup_looks_src, 8);
                        tail_byte_c = (nm::view::CostumeLooksChunkView(backup_looks_src).b12());
                        lift_unaligned_store32(actor_looks_dst, 0, tail_word0);
                        lift_unaligned_store32(actor_looks_dst, 4, tail_word1);
                        lift_unaligned_store32(actor_looks_dst, 8, tail_word2);
                        (nm::view::CostumeLooksChunkView(actor_looks_dst).b12()) = tail_byte_c;
                        tail_byte_d = (nm::view::CostumeLooksChunkView(backup_looks_src).b13());
                        tail_byte_e = (nm::view::CostumeLooksChunkView(backup_looks_src).b14());
                        (nm::view::CostumeLooksChunkView(actor_looks_dst).b13()) = tail_byte_d;
                        (nm::view::CostumeLooksChunkView(actor_looks_dst).b14()) = tail_byte_e;
                        nm::state::on_rdram_write_range(static_cast<u32>(cancel_actor + 0x2AF), 0x3Fu);
                        cancel_next_screen_ptr = (static_cast<s32>(nm::view::EditorStateView(arg0).next_screen_words()));
                        nm::ref<s32>(static_cast<u32>(cancel_next_screen_ptr)) = -0xF;
                        exit_state_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                        exit_next_state = nm::view::EditorPageView(exit_state_ptr).back_page();
                        nm::view::EditorStateView(arg0).page() = exit_next_state;
                    }
                    run_part_edit_tail();
                }
            }
        } else {
            // State 1: the option list. Up/down and page keys scroll it, L/R switch option
            // groups, and each move previews the highlighted option on the model.
            if (scroll_state == 1) {
                list_part_id = nm::part_option_rows_part();
                part_edit_part_option_info_host(list_part_id, -1, part_option_buf, sizeof(part_option_buf));
                total_group_count = part_option_buf[0];
                list_pos_init = native::sls_scroll_list_input(6);
                prev_list_pos = list_pos_init;
                if ((nm::view::EditorStateView(arg0).repeating()) & 0x800) {
                    native::sls_scroll_list_input(0);
                }
                list_rep_down_raw = (nm::view::EditorStateView(arg0).repeating());
                list_rep_down_btn = list_rep_down_raw & 0x400;
                if (list_rep_down_btn != 0) {
                    native::sls_scroll_list_input(1);
                }
                list_rep_pgup_raw = (nm::view::EditorStateView(arg0).repeating());
                list_rep_pgup_btn = list_rep_pgup_raw & 8;
                if (list_rep_pgup_btn != 0) {
                    native::sls_scroll_list_input(2);
                }
                list_rep_pgdn_raw = (nm::view::EditorStateView(arg0).repeating());
                list_rep_pgdn_btn = list_rep_pgdn_raw & 4;
                if (list_rep_pgdn_btn != 0) {
                    native::sls_scroll_list_input(3);
                }
                list_next_screen_ptr = (static_cast<s32>(nm::view::EditorStateView(arg0).next_screen_words()));
                if ((s32) nm::ref<s32>(static_cast<u32>(list_next_screen_ptr)) != -0x13) {
                    list_ns_section = nm::part_edit_part();
                    list_ns_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                    list_ns_row_idx = nm::view::EditorPageView(list_ns_row_ptr).cursor();
                    list_ns_val = nm::ref<s32>(nm::addr::appearance_row_next_screen_words + static_cast<u32>(list_ns_section * 0x14 + list_ns_row_idx * 4));
                    nm::ref<s32>(static_cast<u32>(list_next_screen_ptr)) = list_ns_val;
                }
                list_single_group = (s32) nm::ref<s32>(nm::addr::ai_plan_65_66_f64_50) < 2;
                bool show_gender_question = false;
                bool run_scroll_list = false;
                if (list_single_group == 0) {
                    list_pressed_prev_grp = (nm::view::EditorStateView(arg0).pressed());
                    if ((list_pressed_prev_grp & 0x220) != 0) {
                        if (nm::part_option_rows_part() != 4) {
                            native::menu_play_sound_panned(0x401, 0x80);
                            do {
                                for (;;) {
                                    prev_grp_idx = (s32) nm::part_option_rows_group() - 1;
                                    nm::part_option_rows_group() = prev_grp_idx;
                                    if (prev_grp_idx < 0) {
                                        nm::part_option_rows_group() = (s32) (total_group_count - 1);
                                    }
                                    prev_grp_part_a = nm::part_option_rows_part();
                                    prev_grp_id_a = nm::part_option_rows_group();
                                    prev_grp_male_ok = static_cast<s32>(native::pmc_part_option_byte(prev_grp_part_a, prev_grp_id_a, 0));
                                    prev_grp_part_b = nm::part_option_rows_part();
                                    prev_grp_id_b = nm::part_option_rows_group();
                                    prev_grp_female_ok = static_cast<s32>(native::pmc_part_option_byte(prev_grp_part_b, prev_grp_id_b, 1));
                                    prev_grp_body_kind = nm::part_edit_body_option_kind();
                                    if (((s32) (prev_grp_body_kind == 1) & (prev_grp_male_ok == 0)) != 0) {
                                        continue;
                                    }
                                    break;
                                }
                                prev_grp_skip_female = (s32) (prev_grp_body_kind == 2) & (prev_grp_female_ok == 0);
                            } while (prev_grp_skip_female != 0);
                            prev_grp_fill_part = nm::part_option_rows_part();
                            prev_grp_fill_id = nm::part_option_rows_group();
                            prev_grp_body_u8 = prev_grp_body_kind & 0xFF;
                            native::cfg_fill_part_option_rows(prev_grp_fill_part, prev_grp_fill_id, -1, prev_grp_body_u8, arg0);
                            prev_grp_hdr_part = nm::part_option_rows_part();
                            prev_grp_hdr_id = nm::part_option_rows_group();
                            prev_list_pos = -1;
                            part_edit_part_option_info_host(prev_grp_hdr_part, prev_grp_hdr_id, part_option_buf, sizeof(part_option_buf));
                            native::gla_make_text_and_picture_widget_host(1, 0x19, 0x41, 0x69, 0xA, 0xC, part_option_buf, 5u, 0, 1, 0x3C, 0xA, 0x4A10u, 0x4A0Fu, -1, -1);
                            native::gwm_menu_widget_command(1, 0x19, 0, 0x8005, 0, 0);
                        } else {
                            show_gender_question = true;
                        }
                    }
                    if (!show_gender_question) {
                        list_pressed_next_grp = (nm::view::EditorStateView(arg0).pressed());
                        if ((list_pressed_next_grp & 0x110) != 0) {
                            if (nm::part_option_rows_part() == 4) {
                                show_gender_question = true;
                            } else {
                                native::menu_play_sound_panned(0x401, 0x80);
                                do {
                                    for (;;) {
                                        next_grp_idx = (s32) nm::part_option_rows_group() + 1;
                                        nm::part_option_rows_group() = next_grp_idx;
                                        next_grp_in_range = next_grp_idx < (s32) total_group_count;
                                        if (next_grp_in_range == 0) {
                                            nm::part_option_rows_group() = 0;
                                        }
                                        next_grp_part_a = nm::part_option_rows_part();
                                        next_grp_id_a = nm::part_option_rows_group();
                                        next_grp_male_ok = static_cast<s32>(native::pmc_part_option_byte(next_grp_part_a, next_grp_id_a, 0));
                                        next_grp_part_b = nm::part_option_rows_part();
                                        next_grp_id_b = nm::part_option_rows_group();
                                        next_grp_female_ok = static_cast<s32>(native::pmc_part_option_byte(next_grp_part_b, next_grp_id_b, 1));
                                        next_grp_body_kind = nm::part_edit_body_option_kind();
                                        if (((s32) (next_grp_body_kind == 1) & (next_grp_male_ok == 0)) != 0) {
                                            continue;
                                        }
                                        break;
                                    }
                                    next_grp_skip_female = (s32) (next_grp_body_kind == 2) & (next_grp_female_ok == 0);
                                } while (next_grp_skip_female != 0);
                                next_grp_fill_part = nm::part_option_rows_part();
                                next_grp_fill_id = nm::part_option_rows_group();
                                next_grp_body_u8 = next_grp_body_kind & 0xFF;
                                native::cfg_fill_part_option_rows(next_grp_fill_part, next_grp_fill_id, -1, next_grp_body_u8, arg0);
                                next_grp_hdr_part = nm::part_option_rows_part();
                                next_grp_hdr_id = nm::part_option_rows_group();
                                prev_list_pos = -1;
                                part_edit_part_option_info_host(next_grp_hdr_part, next_grp_hdr_id, part_option_buf, sizeof(part_option_buf));
                                native::gla_make_text_and_picture_widget_host(1, 0x19, 0x41, 0x69, 0xA, 0xC, part_option_buf, 5u, 0, 1, 0x3C, 0xA, 0x4A10u, 0x4A0Fu, -1, -1);
                                native::gwm_menu_widget_command(1, 0x19, 0, 0x8005, 0, 0);
                                run_scroll_list = true;
                            }
                        } else {
                            run_scroll_list = true;
                        }
                    }
                    // Changing between body groups of different gender asks for confirmation first.
                    if (show_gender_question) {
                        native::hfs_show_gender_change_question(1);
                        nm::ref<s32>(nm::addr::editor_gender_choice) = 0;
                        native::gwm_menu_widget_command(0, 0x48, 0x24, 0, 0, 0);
                        native::gwm_menu_widget_command(0, 0x49, 0x24, 1, 0, 0);
                        nm::ref<s32>(nm::addr::menu_scroll_state) = 2;
                    }
                } else {
                    run_scroll_list = true;
                }
                if (run_scroll_list) {
                    if (prev_list_pos != native::sls_scroll_list_input(6)) {
                        cur_list_pos_ret = native::sls_scroll_list_input(6);
                        cur_list_pos = cur_list_pos_ret;
                        preview_unlocked_count = (nm::view::EditorStateView(arg0).unlocked_count());
                        preview_part_id = nm::part_option_rows_part();
                        preview_group_id = nm::part_option_rows_group();
                        preview_body_kind = nm::part_edit_body_option_kind_low();
                        preview_unlock_table = arg0 + 0x4E0;
                        part_edit_part_option_entry_host(preview_part_id, preview_group_id, cur_list_pos, (s32) preview_body_kind, part_option_buf, sizeof(part_option_buf), preview_unlocked_count, P<s16>(preview_unlock_table.a));
                        preview_looks_ptr = nm::ref<P<s8>>(nm::addr::part_edit_looks_ptr);
                        preview_part_byte = part_option_buf[0];
                        nm::ref<u8>(preview_looks_ptr.a) = preview_part_byte;
                        nm::ref<s32>(nm::addr::menu_scroll_counter) = 5;
                    }
                    // A confirms the highlighted option: store it, relabel the row, refresh the colour
                    // bars and close the list.
                    list_confirm_pressed = (nm::view::EditorStateView(arg0).pressed());
                    list_confirm_a = list_confirm_pressed & 0x8000;
                    if ((list_confirm_a != 0) && (list_confirm_scroll_cd = nm::ref<s32>(nm::addr::menu_scroll_counter), (list_confirm_scroll_cd < 0)) && (list_confirm_actor = (static_cast<s32>(nm::view::EditorStateView(arg0).actors())), list_confirm_load_cd = nm::view::SceneActorView(list_confirm_actor).load_countdown(), (list_confirm_load_cd == 0))) {
                        nm::ref<u8>(nm::addr::part_edit_auto_step_flag) = 1U;
                        native::menu_play_sound_panned(0x402, 0x80);
                        show_row_idx = 0;
                        if ((s32) nm::parameter_points_left() > 0) {
                            show_widget_id = 0x12;
                            do {
                                show_row_stride = (s32) nm::part_edit_part() * 0x14;
                                show_row_part = nm::ref<s32>(nm::addr::part_edit_row_parts + static_cast<u32>(show_row_stride + show_row_idx * 4));
                                if (((s32) ((u32) (show_row_part - 0x1B) >= 2U) & (show_row_part != 0x1D)) != 0) {
                                    show_cur_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                    show_cur_row_idx = nm::view::EditorPageView(show_cur_row_ptr).cursor();
                                    if (show_row_idx != show_cur_row_idx) {
                                        native::gwm_menu_widget_command(1, show_widget_id, 0x10, 0xA, 0, 1);
                                    } else {
                                        widget_move_frames = 5;
                                        widget_move_x = 70.0f;
                                        show_y_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                        show_y_row_idx = nm::view::EditorPageView(show_y_row_ptr).cursor();
                                        show_widget_y = (show_y_row_idx * 0x14) + 0x55;
                                        widget_move_y = (f32) show_widget_y;
                                        native::gwm_widget_glide_to(1, show_widget_id, widget_move_frames, widget_move_x, widget_move_y, 0);
                                        native::gwm_widget_glide_to(0, 0xA, widget_move_frames, widget_move_x, widget_move_y, 0);
                                    }
                                }
                                show_row_idx += 1;
                                show_loop_more = show_row_idx < (s32) nm::parameter_points_left();
                                show_widget_id += 1;
                            } while (show_loop_more != 0);
                        }
                        confirm_opt1 = nm::part_edit_option_first();
                        confirm_opt2 = nm::part_edit_option_second();
                        confirm_page_kind = nm::page_kind();
                        confirm_marker1 = nm::part_edit_marker_row_widget();
                        confirm_marker2 = nm::part_edit_second_marker_row_widget();
                        confirm_bars_ret = native::cfg_update_part_colour_bars((s32) arg0, confirm_page_kind, confirm_opt1, confirm_opt2, confirm_marker1, confirm_marker2);
                        confirm_bars_mask = confirm_bars_ret;
                        confirm_marker_page = nm::page_kind();
                        confirm_looks_val = nm::part_edit_looks_value();
                        confirm_second_colour = nm::part_edit_second_colour();
                        nm::ref<u8>(nm::addr::part_edit_colour_bars_shown) = confirm_bars_mask;
                        confirm_bars_u8 = confirm_bars_mask & 0xFF;
                        confirm_markers_ret = native::gam_place_part_colour_markers(confirm_marker_page, confirm_looks_val, confirm_second_colour, confirm_bars_u8);
                        confirm_single_group = (s32) nm::ref<s32>(nm::addr::ai_plan_65_66_f64_50) < 2;
                        if (confirm_single_group == 0 || native::caw_game_picker_imported_only()) {
                            native::gwm_menu_widget_command(1, 0x19, 0xF, 5, 0, 1);
                        }
                        confirm_list_pos_ret = native::sls_scroll_list_input(6);
                        confirm_list_pos = confirm_list_pos_ret;
                        confirm_unlocked_count = (nm::view::EditorStateView(arg0).unlocked_count());
                        confirm_entry_part = nm::part_option_rows_part();
                        confirm_entry_group = nm::part_option_rows_group();
                        confirm_body_kind = nm::part_edit_body_option_kind_low();
                        confirm_unlock_table = arg0 + 0x4E0;
                        part_edit_part_option_entry_host(confirm_entry_part, confirm_entry_group, confirm_list_pos, (s32) confirm_body_kind, part_option_buf, sizeof(part_option_buf), confirm_unlocked_count, P<s16>(confirm_unlock_table.a));
                        widget_move_frames = 5;
                        widget_move_x = 160.0f;
                        widget_move_y = 85.0f;
                        confirm_label_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                        confirm_label_row_idx = nm::view::EditorPageView(confirm_label_row_ptr).cursor();
                        confirm_label_widget = 0x18;
                        if (confirm_label_row_idx == 0) {
                            confirm_label_widget = 0x17;
                        }
                        confirm_parent_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                        confirm_parent_row_idx = nm::view::EditorPageView(confirm_parent_row_ptr).cursor();
                        native::gla_make_text_and_picture_widget_host(1, confirm_label_widget, 0xA0, 0x55, 0xA, 0xC, part_option_buf + 2, 5u, 0, 1, 0x50, 0xA, 0x4A10u, 0x4A0Fu, confirm_parent_row_idx + 0x12, -1);
                        confirm_label_cmd_ret = native::gwm_menu_widget_command(1, confirm_label_widget, 0, 0x8005, 0, 0);
                        confirm_move_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                        confirm_move_row_idx = nm::view::EditorPageView(confirm_move_row_ptr).cursor();
                        confirm_move_y = (confirm_move_row_idx * 0x14) + 0x55;
                        widget_move_y = (f32) confirm_move_y;
                        native::gwm_widget_glide_to(1, confirm_label_widget, widget_move_frames, widget_move_x, widget_move_y, 0);
                        native::pmc_close_scroll_list_widgets();
                        native::caw_game_picker_clear();
                        nm::ref<s32>(nm::addr::menu_scroll_state) = 0;
                    } else {
                        // B cancels: if browsing a game via the Game Picker, return to the Game Picker list;
                        // otherwise put back the option that was set before the list was opened and exit to State 0.
                        list_cancel_pressed = (nm::view::EditorStateView(arg0).pressed());
                        list_cancel_b = list_cancel_pressed & 0x4000;
                        if (list_cancel_b != 0) {
                            native::menu_play_sound_panned(0x403, 0x80);
                            revert_looks_ptr = nm::ref<P<s8>>(nm::addr::part_edit_looks_ptr);
                            revert_part_val = nm::ref<s32>(nm::addr::ai_plan_72_x_f64_330);
                            *revert_looks_ptr = (s8) revert_part_val;
                            revert_single_group = (s32) nm::ref<s32>(nm::addr::ai_plan_65_66_f64_50) < 2;
                            if (revert_single_group == 0 || native::caw_game_picker_imported_only()) {
                                native::gwm_menu_widget_command(1, 0x19, 0xF, 5, 0, 1);
                            }
                            native::pmc_close_scroll_list_widgets();
                            if (native::caw_game_picker_is_active()) {
                                const s32 back_part = nm::part_option_rows_part();
                                const s32 back_idx = native::caw_game_picker_selected_index();
                                native::caw_game_picker_clear();
                                const s32 g_count = native::caw_game_picker_count(back_part);
                                nm::ref<s32>(nm::addr::ai_plan_65_66_f64_50) = 1;
                                nm::ref<s32>(nm::addr::menu_scroll_state) = 3;
                                const u32 spec = nm::addr::scroll_list_items;
                                *P<s32>(spec + 0x00u) = g_count;
                                *P<s32>(spec + 0x04u) = 5;
                                *P<s32>(spec + 0x08u) = 0x96;
                                *P<s32>(spec + 0x0Cu) = 0x69;
                                *P<s32>(spec + 0x10u) = 0x50;
                                *P<s32>(spec + 0x14u) = 0x10;
                                *P<s32>(spec + 0x18u) = (back_idx >= 0 && back_idx < g_count) ? back_idx : 0;
                                *P<s32>(spec + 0x1Cu) = 0xCC;
                                *P<s32>(spec + 0x20u) = 0;
                                *P<s32>(spec + 0x24u) = 8;
                                *P<s32>(spec + 0x28u) = 0;
                                *P<u32>(spec + 0x2Cu) = arg0.a;
                                *P<s32>(spec + 0x30u) = (s32)nm::addr::menu_effect_callback_addr;
                                native::gla_set_up_scroll_list(P<s32>(spec));
                                nm::page_input_delay() = 5;
                                u8 sel_game_lbl[0x20] = "SELECT GAME";
                                native::gla_make_text_and_picture_widget_host(1, 0x19, 0x41, 0x69, 0xA, 0xC, sel_game_lbl, 5u, 0, 1, 0x46, 0xA, 0x4A10u, 0x4A0Fu, -1, -1);
                                native::gwm_menu_widget_command(1, 0x19, 0x10, 0xA, 0, 1);
                            } else {
                                revert_row_idx = 0;
                                if ((s32) nm::parameter_points_left() > 0) {
                                    revert_widget_id = 0x12;
                                    do {
                                        revert_row_stride = (s32) nm::part_edit_part() * 0x14;
                                        revert_row_part = nm::ref<s32>(nm::addr::part_edit_row_parts + static_cast<u32>(revert_row_stride + revert_row_idx * 4));
                                        if (((s32) ((u32) (revert_row_part - 0x1B) >= 2U) & (revert_row_part != 0x1D)) != 0) {
                                            revert_cur_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                            revert_cur_row_idx = nm::view::EditorPageView(revert_cur_row_ptr).cursor();
                                            if (revert_row_idx != revert_cur_row_idx) {
                                                native::gwm_menu_widget_command(1, revert_widget_id, 0x10, 0xA, 0, 1);
                                            } else {
                                                widget_move_frames = 5;
                                                widget_move_x = 70.0f;
                                                revert_y_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                                revert_y_row_idx = nm::view::EditorPageView(revert_y_row_ptr).cursor();
                                                revert_widget_y = (revert_y_row_idx * 0x14) + 0x55;
                                                widget_move_y = (f32) revert_widget_y;
                                                native::gwm_widget_glide_to(1, revert_widget_id, widget_move_frames, widget_move_x, widget_move_y, 0);
                                                native::gwm_widget_glide_to(0, 0xA, widget_move_frames, widget_move_x, widget_move_y, 0);
                                            }
                                        }
                                        revert_row_idx += 1;
                                        revert_loop_more = revert_row_idx < (s32) nm::parameter_points_left();
                                        revert_widget_id += 1;
                                    } while (revert_loop_more != 0);
                                }
                                revert_opt1 = nm::part_edit_option_first();
                                revert_opt2 = nm::part_edit_option_second();
                                revert_page_kind = nm::page_kind();
                                revert_marker1 = nm::part_edit_marker_row_widget();
                                revert_marker2 = nm::part_edit_second_marker_row_widget();
                                revert_bars_ret = native::cfg_update_part_colour_bars((s32) arg0, revert_page_kind, revert_opt1, revert_opt2, revert_marker1, revert_marker2);
                                revert_bars_mask = revert_bars_ret;
                                revert_marker_page = nm::page_kind();
                                revert_looks_val = nm::part_edit_looks_value();
                                revert_second_colour = nm::part_edit_second_colour();
                                nm::ref<u8>(nm::addr::part_edit_colour_bars_shown) = revert_bars_mask;
                                revert_bars_u8 = revert_bars_mask & 0xFF;
                                revert_markers_ret = native::gam_place_part_colour_markers(revert_marker_page, revert_looks_val, revert_second_colour, revert_bars_u8);
                                widget_move_frames = 5;
                                widget_move_x = 160.0f;
                                revert_pos_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                revert_pos_row_idx = nm::view::EditorPageView(revert_pos_row_ptr).cursor();
                                widget_move_y = (f32) ((revert_pos_row_idx * 0x14) + 0x55);
                                revert_lbl_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                revert_lbl_row_idx = nm::view::EditorPageView(revert_lbl_row_ptr).cursor();
                                revert_label_widget = 0x18;
                                if (revert_lbl_row_idx == 0) {
                                    revert_label_widget = 0x17;
                                }
                                native::gwm_widget_glide_to(1, revert_label_widget, widget_move_frames, widget_move_x, widget_move_y, 0);
                                nm::ref<s32>(nm::addr::menu_scroll_state) = 0;
                            }
                        }
                    }
                    run_part_edit_tail();
                }
            } else {
                // State 2: the gender change question. Left/right choose, A confirms (loading the
                // preset looks for the new body and rebuilding the list) and B cancels.
                if (scroll_state == 2) {
                    gender_next_screen_ptr = (static_cast<s32>(nm::view::EditorStateView(arg0).next_screen_words()));
                    gender_ns_section = nm::part_edit_part();
                    gender_ns_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                    gender_ns_row_idx = nm::view::EditorPageView(gender_ns_row_ptr).cursor();
                    gender_ns_val = nm::ref<s32>(nm::addr::appearance_row_next_screen_words + static_cast<u32>(gender_ns_section * 0x14 + gender_ns_row_idx * 4));
                    nm::ref<s32>(static_cast<u32>(gender_next_screen_ptr)) = gender_ns_val;
                    gender_left_raw = (nm::view::EditorStateView(arg0).pressed());
                    gender_left_btn = gender_left_raw & 0x200;
                    if (gender_left_btn != 0) {
                        gender_choice_left = nm::ref<s32>(nm::addr::editor_gender_choice);
                        if (gender_choice_left == 0) {
                            native::menu_play_sound_panned(0x401, 0x80);
                            nm::ref<s32>(nm::addr::editor_gender_choice) = 1;
                            native::gwm_menu_widget_command(0, 0x48, 0x24, 1, 0, 0);
                            native::gwm_menu_widget_command(0, 0x49, 0x24, 0, 0, 0);
                        }
                    }
                    gender_right_raw = (nm::view::EditorStateView(arg0).pressed());
                    gender_right_btn = gender_right_raw & 0x100;
                    if (gender_right_btn != 0) {
                        gender_choice_right = nm::ref<s32>(nm::addr::editor_gender_choice);
                        if (gender_choice_right != 0) {
                            native::menu_play_sound_panned(0x401, 0x80);
                            nm::ref<s32>(nm::addr::editor_gender_choice) = 0;
                            native::gwm_menu_widget_command(0, 0x48, 0x24, 0, 0, 0);
                            native::gwm_menu_widget_command(0, 0x49, 0x24, 1, 0, 0);
                        }
                    }
                    gender_confirm_raw = (nm::view::EditorStateView(arg0).pressed());
                    gender_confirm_a = gender_confirm_raw & 0x8000;
                    gender_cancel_b = gender_confirm_raw & 0x4000;
                    if (gender_confirm_a != 0) {
                        gender_choice_confirmed = nm::ref<s32>(nm::addr::editor_gender_choice);
                        if (gender_choice_confirmed != 0) {
                            native::menu_play_sound_panned(0x413, 0x80);
                            cur_body_kind = nm::part_edit_body_option_kind();
                            if (cur_body_kind == 1) {
                                gender_actor = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                                nm::part_edit_body_option_kind() = 2;
                                new_body_kind = 2;
                            } else {
                                gender_actor = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                                new_body_kind = 1;
                                nm::part_edit_body_option_kind() = 1;
                            }
                            saved_wanted_photo = (nm::view::SceneActorView(gender_actor).wanted_photo());
                            gender_looks_ptr = gender_actor + 0x2AF;
                            native::hfs_fill_preset_looks(gender_looks_ptr, new_body_kind);
                            gender_actor_restore = (static_cast<s32>(nm::view::EditorStateView(arg0).actors()));
                            nm::view::SceneActorView(gender_actor_restore).wanted_photo() = saved_wanted_photo;
                            gender_fill_part = nm::part_option_rows_part();
                            gender_old_group = nm::part_option_rows_group();
                            gender_body_u8 = nm::part_edit_body_option_kind_low();
                            nm::part_edit_looks_value() = 0;
                            gender_new_group = gender_old_group ^ 1;
                            nm::part_option_rows_group() = gender_new_group;
                            native::cfg_fill_part_option_rows(gender_fill_part, gender_new_group, -1, (s32) gender_body_u8, arg0);
                            gender_hdr_part = nm::part_option_rows_part();
                            gender_hdr_group = nm::part_option_rows_group();
                            part_edit_part_option_info_host(gender_hdr_part, gender_hdr_group, part_option_buf, sizeof(part_option_buf));
                            native::gla_make_text_and_picture_widget_host(1, 0x19, 0x41, 0x69, 0xA, 0xC, part_option_buf, 5u, 0, 1, 0x3C, 0xA, 0x4A10u, 0x4A0Fu, -1, -1);
                            native::gwm_menu_widget_command(1, 0x19, 0, 0x8005, 0, 0);
                            gender_pos1_ret = native::sls_scroll_list_input(6);
                            gender_pos1 = gender_pos1_ret;
                            gender_unlocked1 = (nm::view::EditorStateView(arg0).unlocked_count());
                            gender_part1 = nm::part_option_rows_part();
                            gender_group1 = nm::part_option_rows_group();
                            gender_body1 = nm::part_edit_body_option_kind_low();
                            gender_unlock_table = arg0 + 0x4E0;
                            part_edit_part_option_entry_host(gender_part1, gender_group1, gender_pos1, (s32) gender_body1, part_option_buf, sizeof(part_option_buf), gender_unlocked1, P<s16>(gender_unlock_table.a));
                            gender_edit_looks_ptr = nm::ref<P<s8>>(nm::addr::part_edit_looks_ptr);
                            gender_new_part_byte = part_option_buf[0];
                            nm::ref<u8>(gender_edit_looks_ptr.a) = gender_new_part_byte;
                            gender_saved_part_byte = part_option_buf[0];
                            nm::ref<s32>(nm::addr::menu_scroll_state) = 1;
                            nm::ref<s32>(nm::addr::ai_plan_72_x_f64_330) = (s32) gender_saved_part_byte;
                            gender_pos2_ret = native::sls_scroll_list_input(6);
                            gender_pos2 = gender_pos2_ret;
                            gender_unlocked2 = (nm::view::EditorStateView(arg0).unlocked_count());
                            gender_part2 = nm::part_option_rows_part();
                            gender_group2 = nm::part_option_rows_group();
                            gender_body2 = nm::part_edit_body_option_kind_low();
                            part_edit_part_option_entry_host(gender_part2, gender_group2, gender_pos2, (s32) gender_body2, part_option_buf, sizeof(part_option_buf), gender_unlocked2, P<s16>(gender_unlock_table.a));
                            widget_move_frames = 5;
                            widget_move_x = 160.0f;
                            widget_move_y = 85.0f;
                            gender_lbl_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                            gender_lbl_row_idx = nm::view::EditorPageView(gender_lbl_row_ptr).cursor();
                            gender_label_widget = 0x18;
                            if (gender_lbl_row_idx == 0) {
                                gender_label_widget = 0x17;
                            }
                            gender_p1_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                            gender_p1_row_idx = nm::view::EditorPageView(gender_p1_row_ptr).cursor();
                            gender_p1_parent = gender_p1_row_idx + 0x12;
                            native::gla_make_text_and_picture_widget_host(1, gender_label_widget, 0xA0, 0x55, 0xA, 0xC, part_option_buf + 2, 5u, 0, 1, 0x50, 0xA, 0x4A10u, 0x4A0Fu, gender_p1_parent, -1);
                            gender_move_x = widget_move_x;
                            gender_move_y = widget_move_y;
                            gender_p2_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                            gender_p2_row_idx = nm::view::EditorPageView(gender_p2_row_ptr).cursor();
                            gender_move_x_int = LIFT_TRUNC_W_S(gender_move_x);
                            gender_move_y_int = LIFT_TRUNC_W_S(gender_move_y);
                            gender_p2_parent = gender_p2_row_idx + 0x12;
                            native::gla_make_text_and_picture_widget_host(1, gender_label_widget, gender_move_x_int, gender_move_y_int, 0xA, 0xC, part_option_buf + 2, 5u, 0, 1, 0x50, 0xA, 0x4A10u, 0x4A0Fu, gender_p2_parent, -1);
                            gender_lbl_cmd_ret = native::gwm_menu_widget_command(1, gender_label_widget, 0, 0x8005, 0, 0);
                            gender_final_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                            gender_final_row_idx = nm::view::EditorPageView(gender_final_row_ptr).cursor();
                            gender_final_y = (gender_final_row_idx * 0x14) + 0x55;
                            widget_move_y = (f32) gender_final_y;
                            native::gwm_widget_glide_to(1, gender_label_widget, widget_move_frames, widget_move_x, widget_move_y, 0);
                        } else {
                            native::menu_play_sound_panned(0x403, 0x80);
                        }
                        native::hfs_show_gender_change_question(0);
                        nm::ref<s32>(nm::addr::menu_scroll_state) = 1;
                    } else {
                        if (gender_cancel_b != 0) {
                            native::menu_play_sound_panned(0x403, 0x80);
                            native::hfs_show_gender_change_question(0);
                            nm::ref<s32>(nm::addr::menu_scroll_state) = 1;
                        }
                    }
                } else if (scroll_state == 3) {
                    // State 3: Arena-style two-step Game Picker for CAW parts.
                    // Up/Down scroll games; A enters that game's filtered part list (State 1); B cancels to State 0.
                    const u16 gp_rep = nm::view::EditorStateView(arg0).repeating();
                    const u16 gp_prs = nm::view::EditorStateView(arg0).pressed();
                    if ((gp_rep & 0x800u) != 0) {
                        native::sls_scroll_list_input(0);
                    } else if ((gp_rep & 0x400u) != 0) {
                        native::sls_scroll_list_input(1);
                    } else if ((gp_rep & 0x8u) != 0) {
                        native::sls_scroll_list_input(2);
                    } else if ((gp_rep & 0x4u) != 0) {
                        native::sls_scroll_list_input(3);
                    } else if ((gp_prs & 0x8000u) != 0) {
                        // A: enter the chosen game's part list.
                        native::menu_play_sound_panned(0x402, 0x80);
                        const s32 g_idx = native::sls_scroll_list_input(6);
                        const s32 gp_part = nm::part_option_rows_part();
                        const s32 gp_saved = nm::ref<s32>(nm::addr::ai_plan_72_x_f64_330);
                        const u8 gp_body = nm::part_edit_body_option_kind_low();
                        native::caw_game_picker_select(gp_part, g_idx);
                        native::pmc_close_scroll_list_widgets();
                        native::gwm_menu_widget_command(1, 0x19, 0xF, 5, 0, 1);
                        nm::ref<s32>(nm::addr::menu_scroll_state) = 1;

                        const bool is_cur_tok = native::caw_is_part_token(gp_part, (u8)(gp_saved & 0xFF));
                        if (native::caw_game_picker_imported_only()) {
                            nm::part_option_rows_group() = 0;
                            nm::ref<s32>(nm::addr::ai_plan_65_66_f64_50) = 1;
                            const bool match_game = is_cur_tok && (native::caw_game_picker_initial_index(gp_part, (u8)(gp_saved & 0xFF)) == g_idx);
                            native::cfg_fill_part_option_rows(gp_part, 0, match_game ? gp_saved : -1, (s32) gp_body, arg0);
                            u8 game_lbl[0x24] = {};
                            native::caw_game_picker_selected_label(game_lbl, sizeof(game_lbl));
                            native::gla_make_text_and_picture_widget_host(1, 0x19, 0x41, 0x69, 0xA, 0xC, game_lbl, 5u, 0, 1, 0x46, 0xA, 0x4A10u, 0x4A0Fu, -1, -1);
                            native::gwm_menu_widget_command(1, 0x19, 0x10, 0xA, 0, 1);
                            if (!match_game) {
                                // Preview the first part of the newly chosen game immediately.
                                const s32 ul_cnt = nm::view::EditorStateView(arg0).unlocked_count();
                                part_edit_part_option_entry_host(gp_part, 0, 0, (s32) gp_body, part_option_buf, sizeof(part_option_buf), ul_cnt, P<s16>((arg0 + 0x4E0).a));
                                P<s8> preview_looks_ptr = nm::ref<P<s8>>(nm::addr::part_edit_looks_ptr);
                                *preview_looks_ptr = (s8) part_option_buf[0];
                                nm::ref<s32>(nm::addr::menu_scroll_counter) = 5;
                            }
                        } else {
                            // WWF No Mercy (stock): restore normal stock group navigation with zero imported clutter.
                            s32 stk_grp = 0;
                            if (!is_cur_tok) {
                                part_edit_find_part_option_host(gp_part, gp_saved, part_option_buf, sizeof(part_option_buf));
                                if (part_option_buf[0] != 0xFFu) stk_grp = (s32) part_option_buf[0];
                            }
                            nm::part_option_rows_group() = stk_grp;
                            native::cfg_fill_part_option_rows(gp_part, stk_grp, is_cur_tok ? -1 : gp_saved, (s32) gp_body, arg0);
                            s32 q = (gp_part == 4) ? -1 : ((nm::part_edit_body_option_kind() == 1) ? -3 : -4);
                            part_edit_part_option_info_host(gp_part, q, part_option_buf, sizeof(part_option_buf));
                            const s32 gcnt = (s32) part_option_buf[0];
                            nm::ref<s32>(nm::addr::ai_plan_65_66_f64_50) = gcnt;
                            if (gcnt >= 2) {
                                part_edit_part_option_info_host(gp_part, stk_grp, part_option_buf, sizeof(part_option_buf));
                                native::gla_make_text_and_picture_widget_host(1, 0x19, 0x41, 0x69, 0xA, 0xC, part_option_buf, 5u, 0, 1, 0x3C, 0xA, 0x4A10u, 0x4A0Fu, -1, -1);
                                native::gla_make_picture_widget(1, 0x1A, 0x1C, 0x6A, 0xA, 0xA, 0x49B3u, 0x49B2u, 0x19, -1, 0x1000);
                                native::gla_make_picture_widget(1, 0x1B, 0x66, 0x69, 0xA, 0xA, 0x49B3u, 0x49B2u, 0x19, -1, 0x1000);
                                native::gwm_menu_widget_command(1, 0x1A, 5, 0x5A, 0, 0);
                                native::gwm_menu_widget_command(1, 0x1B, 5, -0x5A, 0, 0);
                                native::gwm_menu_widget_command(1, 0x1A, 0x28, 0, 0, 0);
                                native::gwm_menu_widget_command(1, 0x1B, 0x28, 0, 0, 0);
                                native::gwm_menu_widget_command(1, 0x19, 0x10, 0xA, 0, 1);
                            }
                            if (is_cur_tok) {
                                const s32 ul_cnt = nm::view::EditorStateView(arg0).unlocked_count();
                                part_edit_part_option_entry_host(gp_part, stk_grp, 0, (s32) gp_body, part_option_buf, sizeof(part_option_buf), ul_cnt, P<s16>((arg0 + 0x4E0).a));
                                P<s8> preview_looks_ptr = nm::ref<P<s8>>(nm::addr::part_edit_looks_ptr);
                                *preview_looks_ptr = (s8) part_option_buf[0];
                                nm::ref<s32>(nm::addr::menu_scroll_counter) = 5;
                            }
                        }
                    } else if ((gp_prs & 0x4000u) != 0) {
                        // B: cancel out of the Game Picker back to Appearance rows (State 0).
                        native::menu_play_sound_panned(0x403, 0x80);
                        revert_looks_ptr = nm::ref<P<s8>>(nm::addr::part_edit_looks_ptr);
                        revert_part_val = nm::ref<s32>(nm::addr::ai_plan_72_x_f64_330);
                        *revert_looks_ptr = (s8) revert_part_val;
                        native::caw_game_picker_clear();
                        native::gwm_menu_widget_command(1, 0x19, 0xF, 5, 0, 1);
                        native::pmc_close_scroll_list_widgets();
                        revert_row_idx = 0;
                        if ((s32) nm::parameter_points_left() > 0) {
                            revert_widget_id = 0x12;
                            do {
                                revert_row_stride = (s32) nm::part_edit_part() * 0x14;
                                revert_row_part = nm::ref<s32>(nm::addr::part_edit_row_parts + static_cast<u32>(revert_row_stride + revert_row_idx * 4));
                                if (((s32) ((u32) (revert_row_part - 0x1B) >= 2U) & (revert_row_part != 0x1D)) != 0) {
                                    revert_cur_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                    revert_cur_row_idx = nm::view::EditorPageView(revert_cur_row_ptr).cursor();
                                    if (revert_row_idx != revert_cur_row_idx) {
                                        native::gwm_menu_widget_command(1, revert_widget_id, 0x10, 0xA, 0, 1);
                                    } else {
                                        widget_move_frames = 5;
                                        widget_move_x = 70.0f;
                                        revert_y_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                                        revert_y_row_idx = nm::view::EditorPageView(revert_y_row_ptr).cursor();
                                        revert_widget_y = (revert_y_row_idx * 0x14) + 0x55;
                                        widget_move_y = (f32) revert_widget_y;
                                        native::gwm_widget_glide_to(1, revert_widget_id, widget_move_frames, widget_move_x, widget_move_y, 0);
                                        native::gwm_widget_glide_to(0, 0xA, widget_move_frames, widget_move_x, widget_move_y, 0);
                                    }
                                }
                                revert_row_idx += 1;
                                revert_loop_more = revert_row_idx < (s32) nm::parameter_points_left();
                                revert_widget_id += 1;
                            } while (revert_loop_more != 0);
                        }
                        revert_opt1 = nm::part_edit_option_first();
                        revert_opt2 = nm::part_edit_option_second();
                        revert_page_kind = nm::page_kind();
                        revert_marker1 = nm::part_edit_marker_row_widget();
                        revert_marker2 = nm::part_edit_second_marker_row_widget();
                        revert_bars_ret = native::cfg_update_part_colour_bars((s32) arg0, revert_page_kind, revert_opt1, revert_opt2, revert_marker1, revert_marker2);
                        revert_bars_mask = revert_bars_ret;
                        revert_marker_page = nm::page_kind();
                        revert_looks_val = nm::part_edit_looks_value();
                        revert_second_colour = nm::part_edit_second_colour();
                        nm::ref<u8>(nm::addr::part_edit_colour_bars_shown) = revert_bars_mask;
                        revert_bars_u8 = revert_bars_mask & 0xFF;
                        revert_markers_ret = native::gam_place_part_colour_markers(revert_marker_page, revert_looks_val, revert_second_colour, revert_bars_u8);
                        widget_move_frames = 5;
                        widget_move_x = 160.0f;
                        revert_pos_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                        revert_pos_row_idx = nm::view::EditorPageView(revert_pos_row_ptr).cursor();
                        widget_move_y = (f32) ((revert_pos_row_idx * 0x14) + 0x55);
                        revert_lbl_row_ptr = P<s32>(static_cast<u32>(nm::view::EditorStateView(arg0).page()));
                        revert_lbl_row_idx = nm::view::EditorPageView(revert_lbl_row_ptr).cursor();
                        revert_label_widget = 0x18;
                        if (revert_lbl_row_idx == 0) {
                            revert_label_widget = 0x17;
                        }
                        native::gwm_widget_glide_to(1, revert_label_widget, widget_move_frames, widget_move_x, widget_move_y, 0);
                        nm::ref<s32>(nm::addr::menu_scroll_state) = 0;
                    }
                }
                run_part_edit_tail();
            }
        }
    }
}

// func_8011B47C (place_menu_actor)
// Places preview actor arg0 for the current menu actor mode. In the interactive
// modes (-2, -15 and the part-view modes below -19) the stick turns the wrestler
// and zooms the view, and the actor eases towards the resulting position; mode -7
// uses the fixed line-up for the match layout and mode -13 places by the camera.
static void rom_move_point_toward_vec(u32 p, f32 tx, f32 ty, f32 tz, s32 step_length) {
    f32 px, py, pz;
    nm::state::read_vec3f(p, px, py, pz);
    f32 dx = tx - px;
    f32 dy = ty - py;
    f32 dz = tz - pz;
    f32 dist = native::math_sqrtf(static_cast<f32>(dx * dx + dy * dy + dz * dz));
    if (dist == 0.0f) {
        return;
    }
    f32 step = static_cast<f32>(step_length);
    if (dist < step) {
        nm::state::write_vec3f(p, tx, ty, tz);
    } else {
        nm::state::write_vec3f(p, px + (dx * step) / dist, py + (dy * step) / dist, pz + (dz * step) / dist);
    }
}

void impl_place_menu_actor(s32 arg0) {
    f32 target_x = 0.0f;
    f32 target_y = 0.0f;
    f32 target_z = 0.0f;
    s32 target_facing = 0;
    f32 position_mtx[4][4];
    f32 snap_x;
    f32 snap_y;
    f32 snap_z;
    f64 zoom_scale;
    s32 zoom_value;
    s32 cur_facing;
    s32 goal_facing;
    s32 preview_zoom;
    s32 next_zoom;
    s32 turned_facing;
    s32 snap_facing;
    s32 prev_actor_mode;
    s32 next_facing;
    s32 zoom_level;
    s32 actor_mode;
    s32 stick_y;
    s32 stick_x;
    s32 slot_offset;
    s32 interp_x;
    s32 scaled_z_pair;
    s32 interp_z;
    s32 scaled_y_single;
    s32 scaled_z_single;
    s32 raw_stick_x;
    s32 raw_stick_y;
    P<void> camera_preset;
    P<void> actor;

    stick_x = 0;
    stick_y = 0;
    // When the mode has just changed, reset the facing and zoom for the new mode.
    actor_mode = nm::actor_mode();
    actor = nm::ref<s32>(nm::addr::scene_actors) + (arg0 * 0x318);
    if ((actor_mode != -1) && (prev_actor_mode = nm::actor_mode_last_frame(), (prev_actor_mode != actor_mode))) {
        if (actor_mode != -0xF) {
            if (actor_mode < -0x13) {
                if (prev_actor_mode >= -0x13) {
                    nm::view::SceneActorView(actor).facing() = 0x900;
                }
                nm::move_preview_flags() = 0;
                slot_offset = arg0 * 4;
            } else {
                slot_offset = arg0 * 4;
                if (actor_mode == -2) {
                    slot_offset = arg0 * 4;
                    if (arg0 == nm::ref<s32>(nm::addr::menu_selected_slot)) {
                        nm::view::SceneActorView(actor).facing() = 0x900;
                        nm::move_preview_flags() = 0;
                        slot_offset = arg0 * 4;
                    }
                }
            }
        } else {
            if (arg0 != 0) {
                nm::view::SceneActorView(actor).facing() = 0x700;
            } else {
                nm::view::SceneActorView(actor).facing() = 0x900;
            }
            nm::move_preview_flags() = 0;
            slot_offset = arg0 * 4;
        }
    } else {
        slot_offset = arg0 * 4;
    }
    if (nm::ref<s32>(nm::addr::actor_modes + static_cast<u32>(slot_offset)) >= 0) {
        if (nm::actor_mode() < -0x13) {
            actor_mode = -0x14;
        }
        switch (actor_mode) {
        default:
            break;
        case -20:
        case -15:
        case -2:
            // Stick input with a small dead zone: X turns the actor, Y changes the zoom (0..128).
            raw_stick_x = nm::ref<u8>(nm::addr::pad_stick_x);
            if ((u32) ((raw_stick_x + 4) & 0xFF) >= 9U) {
                stick_x = (s32) (s8) raw_stick_x;
            }
            raw_stick_y = nm::ref<u8>(nm::addr::pad_stick_y);
            if ((u32) ((raw_stick_y + 4) & 0xFF) >= 9U) {
                stick_y = (s32) (s8) raw_stick_y;
            }
            zoom_scale = nm::ref<f64>(nm::addr::f64_menu_actor_zoom_scale);
            preview_zoom = nm::move_preview_flags();
            next_zoom = LIFT_TRUNC_W_D(((f64) preview_zoom - ((f64) stick_y * zoom_scale)));
            nm::move_preview_flags() = next_zoom;
            if (next_zoom < 0) {
                nm::move_preview_flags() = 0;
            }
            if (nm::move_preview_flags() >= 0x81) {
                nm::move_preview_flags() = 0x80;
            }
            next_facing = (nm::view::SceneActorView(actor).facing()) + (0 - stick_x);
            target_facing = next_facing;
            if (actor_mode == -0x14) {
                camera_preset = nm::addr::menu_actor_cam_preset_end - ((nm::actor_mode() + 0x14) * 8);
                native::math_gu_position_f_native(position_mtx, 0.0f, (f32) ((f64) (next_facing * 0x168) * static_cast<f64>(nm::ref<f64>(nm::addr::f64_menu_actor_y_scale))), 0.0f, 1.0f, (f32) static_cast<s16>(nm::ref<s16>(camera_preset.a)), (f32) (nm::view::FramePanelRecView(camera_preset).x()), (f32) (nm::view::FramePanelRecView(camera_preset).y()));
                native::math_mtx_transform_point_native(position_mtx, (f32) (nm::view::FramePanelRecView(camera_preset).w()), 0.0f, 0.0f, target_x, target_y, target_z);
            } else {
                if (nm::actor_mode() == -0xF) {
                    if (arg0 != 0) {
                        interp_x = ((s32) (nm::move_preview_flags() * 0x16) / 128) - 0x39;
                    } else {
                        interp_x = ((s32) -(nm::move_preview_flags() * 0x16) / 128) + 0x39;
                    }
                    target_x = (f32) interp_x;
                    zoom_level = nm::move_preview_flags();
                    scaled_z_pair = -(zoom_level * 0x90);
                    target_y = (f32) (((s32) -(zoom_level * 0x18) / 128) + 0x61);
                    if (scaled_z_pair < 0) {
                        scaled_z_pair += 0x7F;
                    }
                    interp_z = (scaled_z_pair >> 7) - 0x380;
                } else {
                    zoom_value = nm::move_preview_flags();
                    scaled_y_single = zoom_value * -0xF;
                    target_x = (f32) (((s32) -(zoom_value * 0xA) / 128) + 0x1E);
                    if (scaled_y_single < 0) {
                        scaled_y_single += 0x7F;
                    }
                    scaled_z_single = -(zoom_value * 0xB4);
                    target_y = (f32) ((scaled_y_single >> 7) + 0x64);
                    if (scaled_z_single < 0) {
                        scaled_z_single += 0x7F;
                    }
                    interp_z = (scaled_z_single >> 7) - 0x2EE;
                }
                target_z = (f32) interp_z;
            }
            // Snap into place while the model is still loading, otherwise ease towards it.
            if ((nm::view::SceneActorView(actor).load_countdown()) != 0) {
                snap_x = target_x;
                nm::view::SceneActorView(actor).x() = snap_x;
                snap_y = target_y;
                nm::view::SceneActorView(actor).y() = snap_y;
                snap_z = target_z;
                nm::view::SceneActorView(actor).z() = snap_z;
                snap_facing = target_facing;
                nm::view::SceneActorView(actor).facing() = snap_facing;
                return;
            }
            rom_move_point_toward_vec(actor.a + 0x254u, target_x, target_y, target_z, 0x1E);
            cur_facing = (nm::view::SceneActorView(actor).facing());
            goal_facing = target_facing;
            turned_facing = native::math_turn_menu_angle_toward(cur_facing, goal_facing, 0x80);
            nm::view::SceneActorView(actor).facing() = turned_facing;
            return;
        case -7:
            nm::view::SceneActorView(actor).x() = (f32) static_cast<s16>(nm::ref<s16>(nm::addr::scene_actor_layout_x + static_cast<u32>(((nm::match_men_layout() + arg0) * 8))));
            nm::view::SceneActorView(actor).y() = (f32) static_cast<s16>(nm::ref<s16>(nm::addr::scene_actor_layout_y + static_cast<u32>(((nm::match_men_layout() + arg0) * 8))));
            nm::view::SceneActorView(actor).z() = (f32) static_cast<s16>(nm::ref<s16>(nm::addr::scene_actor_layout_z + static_cast<u32>(((nm::match_men_layout() + arg0) * 8))));
            nm::view::SceneActorView(actor).facing() = (s32) static_cast<s16>(nm::ref<s16>(nm::addr::scene_actor_layout_facing + static_cast<u32>(((nm::match_men_layout() + arg0) * 8))));
            return;
        case -13:
            native::agm_place_preview_actor_by_camera(arg0, nm::scene_men_count());
            break;
        }
    }
}

// func_8011B9E8_ovl_c (update_menu_actor)
// Per-frame update of menu preview actor arg0 showing wrestler arg1 in costume
// arg2: places the actor, steps the model load, chooses the idle or taunt animation
// for the current actor mode, restarts the animation stream when a model has just
// appeared, and sets whether the actor is drawn.
void impl_func_8011B9E8_ovl_c(s32 arg0, s32 arg1, s32 arg2) {
    s32 current_anim;
    s32 stream_anim_file;
    s32 stream_start_frame;
    s32 wanted_anim;
    s32 place_ret;
    s32 anim_length;
    s32 load_at_once;
    s32 phase_offset;
    s32 next_phase;
    s32 draw_actor_mode;
    s32 actor_mode;
    s32 idle_variant;
    s32 stream_actor_mode;
    s32 slot_offset;
    s32 item_flags;
    s32 prev_anim_file;
    u32 anim_file_id;
    P<void> actors_base;
    P<void> actor;

    actors_base = nm::scene_actors();
    actor = actors_base + (arg0 * 0x318);
    (void)place_ret;
    impl_place_menu_actor(arg0);
    load_at_once = nm::actors_load_at_once();
    nm::view::SceneActorView(actor).mode_value_268() = arg1;
    nm::view::SceneActorView(actor).mode_value_26e() = arg2;
    if (load_at_once != 0) {
        do {
            nm::actor_load_lock() = 0;
            native::lkd_step_actor_model_load(arg0);
        } while ((nm::view::SceneActorView(actor).load_countdown()) != 0);
    } else {
        native::lkd_step_actor_model_load(arg0);
    }
    // Choose the wanted animation for the actor mode.
    actor_mode = nm::actor_mode();
    if (actor_mode != -7) {
        if (actor_mode == -2) {
            item_flags = (nm::view::SceneActorView(actor).item_flags());
            nm::view::SceneActorView(actor).anim_change() = 2;
            if (item_flags & 0x1F00) {
                nm::view::SceneActorView(actor).wanted_animation() = -5;
            } else if (arg0 == nm::ref<s32>(nm::addr::menu_selected_slot)) {
                slot_offset = arg0 * 4;
                if (((nm::view::SceneActorView(actor).load_countdown()) == 0) && (slot_offset = arg0 * 4, (((nm::view::SceneActorView(actor).draw_flags()) & 0x80) == 0))) {
                    if ((nm::view::SceneActorView(actor).frame()) >= (nm::view::SceneActorView(actor).length())) {
                        if (((nm::view::SceneActorView(actor).wanted_animation()) == 0xE2) && ((nm::view::SceneActorView(actor).move_flags()) & 1)) {
                            nm::view::SceneActorView(actor).anim_change() = 0;
                            nm::view::SceneActorView(actor).wanted_animation() = -8;
                        } else {
                            phase_offset = arg0 * 4;
                            next_phase = nm::ref<s32>(nm::addr::entrance_actor_phases + static_cast<u32>(phase_offset)) + 1;
                            nm::ref<s32>(nm::addr::entrance_actor_phases + static_cast<u32>(phase_offset)) = next_phase;
                            if (next_phase >= 9) {
                                nm::ref<s32>(nm::addr::entrance_actor_phases + static_cast<u32>(phase_offset)) = 0;
                            }
                            if (nm::ref<s32>(nm::addr::entrance_actor_phases + static_cast<u32>(phase_offset)) == 8) {
                                idle_variant = native::math_next_random() % 3;
                                if (idle_variant != 1) {
                                    if (idle_variant >= 2) {
                                        if (idle_variant == 2) {
                                            nm::view::SceneActorView(actor).wanted_animation() = 0xE5;
                                        }
                                    } else if (idle_variant == 0) {
                                        nm::view::SceneActorView(actor).wanted_animation() = 0xE3;
                                    }
                                } else {
                                    nm::view::SceneActorView(actor).wanted_animation() = 0xE4;
                                }
                            } else {
                                if ((nm::view::SceneActorView(actor).wanted_animation()) != -1) {
                                    native::mn_update_preview_actor_place(arg0, 0);
                                }
                                nm::view::SceneActorView(actor).wanted_animation() = -1;
                            }
                        }
                    }
                } else {
                    nm::ref<s32>(nm::addr::entrance_actor_phases + static_cast<u32>(slot_offset)) = 0;
                    nm::view::SceneActorView(actor).wanted_animation() = -1;
                }
            } else {
                nm::view::SceneActorView(actor).wanted_animation() = -1;
            }
        } else {
            nm::view::SceneActorView(actor).frame() = 0;
        }
    } else {
        nm::view::SceneActorView(actor).wanted_animation() = 0x3089;
        nm::view::SceneActorView(actor).anim_change() = 0;
        nm::view::SceneActorView(actor).frame() = 0;
    }
    wanted_anim = (nm::view::SceneActorView(actor).wanted_animation());
    if ((nm::view::SceneActorView(actor).animation()) != wanted_anim) {
        prev_anim_file = (static_cast<u16>(nm::view::SceneActorView(actor).anim_file()));
        nm::view::SceneActorView(actor).animation() = wanted_anim;
        nm::view::SceneActorView(actor).frame() = 0;
        nm::view::SceneActorView(actor).last_file() = prev_anim_file;
    }
    // Hide the actor when there is nothing to show; otherwise start drawing once loaded.
    if ((arg1 < 0) || ((nm::view::SceneActorView(actor).loaded_superstar()) < 0)) {
        nm::view::SceneActorView(actor).draw_flags() = 0x80;
        return;
    }
    if ((nm::view::SceneActorView(actor).load_countdown()) == 0) {
        if ((nm::view::SceneActorView(actor).draw_flags()) == 0x80) {
            native::hfs_copy_slot_part_state((s32) (s16) arg0, static_cast<s32>((arg0 * 0x2A) + nm::addr::scene_actor_part_states));
            current_anim = (nm::view::SceneActorView(actor).animation());
            anim_file_id = static_cast<s32>(native::ssd_actor_animation_file((s32) actor, (s32) current_anim));
            nm::view::SceneActorView(actor).anim_file() = anim_file_id;
            anim_length = native::movex_anim_frames((s32) (s16) anim_file_id);
            stream_actor_mode = nm::actor_mode();
            nm::view::SceneActorView(actor).length() = anim_length;
            if (!((stream_actor_mode == -0xD) & (arg0 != 0))) {
                nm::view::SceneActorView(actor).frame() = 0;
            } else {
                nm::view::SceneActorView(actor).frame() = nm::view::SceneActorView(nm::scene_actors()).frame();
            }
            stream_anim_file = (s16) (nm::view::SceneActorView(actor).anim_file());
            stream_start_frame = (nm::view::SceneActorView(actor).frame());
            nm::view::SceneActorView(actor).start_frame() = (u16) (static_cast<u16>(nm::view::SceneActorView(actor).frame()));
            native::chs_start_animation_stream((s32) (s16) arg0, (s32) stream_anim_file, (s32) stream_start_frame);
            nm::view::SceneActorView(actor).light_request() = 1;
        }
        draw_actor_mode = nm::actor_mode();
        if (((draw_actor_mode == -8) | (draw_actor_mode == -0xA)) != 0) {
            nm::view::SceneActorView(actor).draw_flags() = 4;
            return;
        }
        nm::view::SceneActorView(actor).draw_flags() = 0;
    }
}

// func_801256FC (copy_superstar_costume)
// Copies selected parts of one wrestler's data onto another (editor "copy"
// function). Source is wrestler arg2 costume arg3, destination wrestler arg0
// costume arg1. arg4 points to six flag bytes choosing what to copy: names and
// profile, looks, moves, and three groups of ability/parameter slots including the
// taunts. Both records are unpacked, patched and packed back.
void impl_copy_superstar_costume(s32 arg0, s32 arg1, s32 arg2, s32 arg3, P<void> arg4) {
    u8 src_looks[0x40];
    u8 dst_looks[0x40];
    s32 src_superstar_id = arg2;
    s32 src_id;
    s32 src_moves_buf;
    s32 alloc_src_moves;
    s32 alloc_dst_moves;
    s32 alloc_src_abilities;
    s32 alloc_dst_abilities;
    s32 src_short_name;
    s32 src_nick_name;
    s32 src_record;
    s32 src_abilities_buf;
    s32 dst_record;
    s32 dst_moves_buf;
    s32 copied_src_id;
    s32 dst_abilities_buf;
    s32 pack_moveset_ptr;
    s32 src_moveset_ptr;
    s32 dst_moveset_ptr;
    s32 src_taunt_ptr;
    s32 taunt_index;
    s32 dst_taunt_ptr;
    s32 taunt_entry;

    // Unpack looks, moves and abilities of both wrestlers into work buffers.
    alloc_src_moves = static_cast<s32>(native::mem_heap_alloc(0x6D8).a);
    src_moves_buf = alloc_src_moves;
    alloc_dst_moves = static_cast<s32>(native::mem_heap_alloc(0x6D8).a);
    dst_moves_buf = alloc_dst_moves;
    alloc_src_abilities = static_cast<s32>(native::mem_heap_alloc(0x6E).a);
    src_abilities_buf = alloc_src_abilities;
    alloc_dst_abilities = static_cast<s32>(native::mem_heap_alloc(0x6E).a);
    dst_abilities_buf = alloc_dst_abilities;
    src_id = src_superstar_id;
    src_record = native::mn_superstar_roster_record(src_id, arg3);
    dst_record = native::mn_superstar_roster_record(arg0, arg1);
    native::parts_unpack_host(src_record + 0x31, src_looks);
    native::parts_unpack_host(dst_record + 0x31, dst_looks);
    src_moveset_ptr = native::wh_superstar_moveset(src_superstar_id);
    native::hooks_roster_unpack(src_moveset_ptr, src_moves_buf, src_moveset_ptr + 0xB8, src_abilities_buf);
    dst_moveset_ptr = native::wh_superstar_moveset(arg0);
    native::hooks_roster_unpack(dst_moveset_ptr, dst_moves_buf, dst_moveset_ptr + 0xB8, dst_abilities_buf);
    // Flag 0: names, height, weight, voice and body build.
    if (nm::ref<s8>(arg4.a) == 1) {
        native::mem_copy_memory(src_record, dst_record, static_cast<s32>(native::str_length(src_record) + 1));
        src_short_name = src_record + 0x15;
        native::mem_copy_memory(src_short_name, dst_record + 0x15, static_cast<s32>(native::str_length(src_short_name) + 1));
        src_nick_name = src_record + 0x20;
        native::mem_copy_memory(src_nick_name, dst_record + 0x20, static_cast<s32>(native::str_length(src_nick_name) + 1));
        (nm::view::SuperstarProfileView(dst_record).height_u()) = (u16) (nm::view::SuperstarProfileView(src_record).height_u());
        (nm::view::SuperstarProfileView(dst_record).weight_a_u()) = (u8) (nm::view::SuperstarProfileView(src_record).weight_a_u());
        (nm::view::SuperstarProfileView(dst_record).weight_b()) = (u8) (nm::view::SuperstarProfileView(src_record).weight_b());
        (nm::view::SuperstarProfileView(dst_record).voice_u()) = (u8) (nm::view::SuperstarProfileView(src_record).voice_u());
        dst_looks[0x3C] = src_looks[0x3C];
        dst_looks[0x3D] = src_looks[0x3D];
        dst_looks[0x3E] = src_looks[0x3E];
    }
    // Flag 1: the whole looks block, keeping the destination's body build.
    if (nm::ref<s8>(arg4.a + 1u) == 1) {
        u8 saved_body_height = dst_looks[0x3C];
        u8 saved_body_weight = dst_looks[0x3D];
        u8 saved_body_style = dst_looks[0x3E];
        for (s32 i = 0; i < 0x3F; ++i) {
            dst_looks[i] = src_looks[i];
        }
        dst_looks[0x3C] = saved_body_height;
        dst_looks[0x3D] = saved_body_weight;
        dst_looks[0x3E] = saved_body_style;
    }
    // Flags 2..5: moves, then the ability groups and the taunts.
    if ((nm::view::MoveSlotEntryView(arg4).flag_2()) == 1) {
        native::mem_copy_memory(src_moves_buf, dst_moves_buf, 0x6D8);
    }
    if ((nm::view::MoveSlotEntryView(arg4).flag_3()) == 1) {
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_01() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_01());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_08() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_08());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_03() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_03());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_07() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_07());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_11() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_11());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_12() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_12());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_13() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_13());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_14() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_14());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_15() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_15());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_16() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_16());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_17() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_17());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_19() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_19());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_09() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_09());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_04() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_04());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_02() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_02());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_40() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_40());
    }
    if ((nm::view::MoveSlotEntryView(arg4).flag_4()) == 1) {
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_21() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_21());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_22() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_22());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_23() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_23());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_24() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_24());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_25() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_25());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_26() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_26());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_27() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_27());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_28() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_28());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_29() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_29());
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_30() = (u16) (nm::view::AbilitySlotBufView(src_abilities_buf).slot_30());
    }
    if ((s32) static_cast<s8>(nm::ref<s8>(arg4.a + 5u)) == 1) {
        taunt_index = 0;
        src_taunt_ptr = src_abilities_buf;
        dst_taunt_ptr = dst_abilities_buf;
        do {
            nm::ref<u16>(static_cast<u32>(dst_taunt_ptr) + 0x3Eu) = nm::ref<u16>(static_cast<u32>(src_taunt_ptr) + 0x3Eu);
            taunt_entry = nm::ref<u16>(static_cast<u32>(src_taunt_ptr) + 0x46u);
            taunt_index += 1;
            src_taunt_ptr += 2;
            nm::ref<u16>(static_cast<u32>(dst_taunt_ptr) + 0x46u) = taunt_entry;
            dst_taunt_ptr += 2;
        } while (taunt_index < 4);
    }
    // Pack the destination back and free the work buffers.
    copied_src_id = src_superstar_id;
    if (arg0 != copied_src_id) {
        nm::view::AbilitySlotBufView(dst_abilities_buf).slot_41() = 0;
    }
    native::gea_pack_looks_host(dst_looks, dst_record + 0x31);
    pack_moveset_ptr = native::wh_superstar_moveset(arg0);
    native::wh_pack_moveset(dst_moves_buf, pack_moveset_ptr, dst_abilities_buf, pack_moveset_ptr + 0xB8);
    if (src_moves_buf != 0) {
        native::mem_heap_free(src_moves_buf);
    }
    if (dst_moves_buf != 0) {
        native::mem_heap_free(dst_moves_buf);
    }
    if (src_abilities_buf != 0) {
        native::mem_heap_free(src_abilities_buf);
    }
    if (dst_abilities_buf != 0) {
        native::mem_heap_free(dst_abilities_buf);
    }
}

// func_80134C74 (build_hundred_opponent_list)
// Builds the list of 101 entrants for the 100-opponent survival mode: the player's
// pick first, then opponents drawn at random from two tables (skipping locked
// wrestlers and the player's own wrestler/costume), special opponents inserted at
// every tenth place while they are still locked, and a difficulty tier that rises
// with the position. Also fills the match records and the first four match slots.
void impl_build_hundred_opponent_list(void) {
    u16 pool_ids[0x40] = {};
    u8 pool_costumes[0x40] = {};
    u16 player_superstar_id;
    s32 player_costume;
    P<s16> unlock_record_ptr;
    s32 milestone_superstar_id;
    P<s32> match_superstar_ptr;
    s32 superstar_id;
    s32 unlock_check_ret;
    s32 rand_raw;
    s32 milestone_unlocked_ret;
    s32 pass_start_idx;
    s32 saved_player_costume;
    s32 rand_val;
    s32 shift_byte_offset;
    s32 slot_word_offset;
    s32 entrant_idx;
    s32 clear_idx;
    s32 table_row_idx;
    s32 remaining_pool;
    s32 milestone_slot;
    s32 slot_idx;
    s32 pool_count;
    s32 record_offset;
    s32 pass_idx;
    s32 shift_slot;
    s32 slot_diff_offset;
    s32 controller_offset;
    s32 added_offset;
    s32 is_active_slot;
    s32 pick_idx;
    P<s8> clear_ptr;
    P<u16> shift_entrant_src;
    P<u16> shift_entrant_dst;
    P<u16> entrant_id_write;
    P<u16> entrant_id_ptr;
    P<u16> milestone_id_ptr;
    P<u16> table_entry_ptr;
    u32 raw_superstar_id;
    u32 picked_superstar_id;
    u32 saved_player_id;
    s32 entry_flags;
    u32 costume_value;
    P<u8> difficulty_ptr;
    P<u8> costume_ptr;
    s32 picked_costume;
    s32 prev_difficulty;
    u32 tier_difficulty;
    P<void> milestone_entry_ptr;
    P<void> table_costume_ptr;

    // Reset team sizes and records; entrant 0 is the player's pick.
    nm::team_sizes() = 0;
    nm::team_sizes_1() = 0;
    nm::team_sizes_2() = 0;
    nm::team_sizes_3() = 0;
    native::mem_zero_bytes(nm::addr::entrant_match_records, 0x6CE4);
    clear_idx = 0x64;
    clear_ptr = (P<s8> )nm::addr::hundred_opponent_clear_buf;
    do {
        *clear_ptr = 0;
        clear_idx -= 1;
        clear_ptr -= 1;
    } while (clear_idx >= 0);
    picked_costume = nm::select_pick_costume();
    pool_count = 0;
    player_superstar_id = nm::select_picks();
    picked_superstar_id = player_superstar_id;
    pass_idx = 0;
    nm::entrant_list_count() = 0x65;
    player_costume = (s32) picked_costume;
    nm::entrant_costumes() = picked_costume;
    nm::entrant_ids() = picked_superstar_id;
    // Two passes, one per opponent table: collect the eligible wrestlers into a pool,
    // then deal the pool out in random order.
    do {
        table_entry_ptr = (P<u16> )nm::addr::ai_plan_127_129_f64_180;
        pass_start_idx = pool_count + 1;
        if (pass_idx == 0) {
            table_entry_ptr = (P<u16> )nm::addr::ai_plan_103_f64_230;
        }
        table_row_idx = 0;
        table_costume_ptr = table_entry_ptr + 2;
        s32 pool_write_idx = 0;
        for (;;) {
            raw_superstar_id = *table_entry_ptr;
            superstar_id = raw_superstar_id & 0xFFFF;
            if (superstar_id != 0xFFFF) {
                added_offset = pool_count - pass_start_idx;
                if (pool_count < 0x65) {
                    entry_flags = nm::ref<u16>(table_costume_ptr.a + 2u);
                    if (entry_flags & 1) {
                        unlock_check_ret = native::ovl_item_unlock_state(0, (s32) (s16) raw_superstar_id, 0);
                        if (unlock_check_ret & 0xFF) {
                            pool_ids[pool_write_idx] = *table_entry_ptr;
                            costume_value = nm::ref<u16>(table_costume_ptr.a);
                            pool_costumes[pool_write_idx] = (u8) costume_value;
                            pool_write_idx += 1;
                            pool_count += 1;
                        }
                    } else {
                        saved_player_id = player_superstar_id;
                        if (saved_player_id != superstar_id) {
                            pool_ids[pool_write_idx] = (u16) raw_superstar_id;
                            costume_value = nm::ref<u16>(table_costume_ptr.a);
                            pool_costumes[pool_write_idx] = (u8) costume_value;
                            pool_write_idx += 1;
                            pool_count += 1;
                        } else {
                            saved_player_costume = player_costume;
                            if (saved_player_costume != static_cast<u16>(nm::ref<u16>(table_costume_ptr.a))) {
                                pool_ids[pool_write_idx] = (u16) raw_superstar_id;
                                costume_value = nm::ref<u16>(table_costume_ptr.a);
                                pool_costumes[pool_write_idx] = (u8) costume_value;
                                pool_write_idx += 1;
                                pool_count += 1;
                            } else if (entry_flags & 2) {
                                pool_ids[pool_write_idx] = (u16) raw_superstar_id;
                                pool_costumes[pool_write_idx] = 0;
                                pool_write_idx += 1;
                                pool_count += 1;
                            } else if (entry_flags & 4) {
                                pool_ids[pool_write_idx] = (u16) raw_superstar_id;
                                costume_value = static_cast<u8>(nm::ref<u8>(table_costume_ptr.a + 1u)) ^ 1;
                                pool_costumes[pool_write_idx] = (u8) costume_value;
                                pool_write_idx += 1;
                                pool_count += 1;
                            } else {
                                pool_ids[pool_write_idx] = (u16) raw_superstar_id;
                                pool_costumes[pool_write_idx] = 3;
                                pool_write_idx += 1;
                                pool_count += 1;
                            }
                        }
                    }
                    table_costume_ptr += 6;
                    table_row_idx += 1;
                    table_entry_ptr += 6;
                    if (table_row_idx >= 0x3A) {
                        added_offset = pool_count - pass_start_idx;
                        break;
                    }
                    continue;
                }
            } else {
                added_offset = pool_count - pass_start_idx;
            }
            break;
        }
        remaining_pool = added_offset + 1;
        entrant_idx = pass_start_idx;
        if (remaining_pool > 0) {
            entrant_id_write = (entrant_idx * 2) + nm::addr::entrant_ids;
            do {
                rand_raw = native::math_next_random();
                rand_val = rand_raw;
                LIFT_DIV_CHECK(rand_val, remaining_pool);
                pick_idx = LIFT_REM(rand_val, remaining_pool);
                *entrant_id_write = pool_ids[pick_idx];
                nm::ptr<u8>(nm::addr::entrant_costumes)[entrant_idx] = pool_costumes[pick_idx];
                for (s32 s = pick_idx; s < remaining_pool; ++s) {
                    pool_ids[s] = pool_ids[s + 1];
                    pool_costumes[s] = pool_costumes[s + 1];
                }
                remaining_pool -= 1;
                entrant_id_write += 2;
                entrant_idx += 1;
            } while (remaining_pool > 0);
        }
        pass_idx += 1;
        milestone_slot = 0x14;
    } while (pass_idx < 2);
    // Milestone opponents: at every tenth place, insert the unlockable wrestler for
    // that place if the player has not unlocked him yet, shifting the rest down.
    unlock_record_ptr = (P<s16> )nm::addr::match_unlock_records;
    milestone_id_ptr = (P<u16> )nm::addr::hundred_milestone_ids;
    milestone_entry_ptr = (P<void> )nm::addr::hundred_milestone_entries;
    do {
        if (*unlock_record_ptr == milestone_slot) {
            milestone_superstar_id = nm::ref<s16>(milestone_entry_ptr.a - 4u);
            milestone_unlocked_ret = native::ovl_item_unlock_state(0, (s32) milestone_superstar_id, 0);
            if (!(milestone_unlocked_ret & 0xFF)) {
                if (entrant_idx >= 0x65) {
                    entrant_idx = 0x64;
                }
                shift_slot = entrant_idx;
                if (milestone_slot < entrant_idx) {
                    shift_byte_offset = entrant_idx * 2;
                    shift_entrant_dst = shift_byte_offset + nm::addr::entrant_ids;
                    shift_entrant_src = shift_byte_offset + nm::addr::hundred_entrant_shift_base;
                    do {
                        *shift_entrant_dst = *shift_entrant_src;
                        prev_difficulty = nm::ptr<u8>(nm::addr::entrant_difficulty_prev)[shift_slot];
                        shift_entrant_src -= 2;
                        nm::ptr<u8>(nm::addr::entrant_costumes)[shift_slot] = nm::ptr<u8>(nm::addr::entrant_costumes_prev)[shift_slot];
                        nm::ptr<u8>(nm::addr::entrant_difficulty)[shift_slot] = prev_difficulty;
                        shift_slot -= 1;
                        shift_entrant_dst -= 2;
                    } while (milestone_slot < shift_slot);
                }
                *milestone_id_ptr = nm::ref<u16>(milestone_entry_ptr.a - 4u);
                nm::ptr<s8>(nm::addr::entrant_costumes)[milestone_slot] = static_cast<s8>(static_cast<u16>(nm::ref<u16>(milestone_entry_ptr.a - 2u)));
                entrant_idx += 1;
                nm::ptr<u8>(nm::addr::entrant_difficulty)[milestone_slot] = nm::ref<u8>(milestone_entry_ptr.a);
            }
        }
        milestone_entry_ptr += 8;
        unlock_record_ptr += 8;
        milestone_slot += 0xA;
        milestone_id_ptr += 0x14;
    } while (milestone_slot < 0x65);
    // Build each entrant's match record and set the difficulty by position.
    slot_idx = 0;
    difficulty_ptr = (P<u8> )nm::addr::entrant_difficulty;
    controller_offset = 0;
    costume_ptr = (P<u8> )nm::addr::entrant_costumes;
    match_superstar_ptr = (P<s32> )nm::addr::match_slot_superstars;
    entrant_id_ptr = (P<u16> )nm::addr::entrant_ids;
    slot_diff_offset = 0;
    record_offset = 0;
    do {
        native::gta_fill_match_record_from_superstar((s32) *entrant_id_ptr, (s32) *costume_ptr, P<void>(record_offset + nm::addr::entrant_match_records));
        is_active_slot = slot_idx < 4;
        if (*difficulty_ptr == 0) {
            if (slot_idx < 6) {
                *difficulty_ptr = 0;
            } else {
                tier_difficulty = 1;
                if (slot_idx >= 0x1E) {
                    tier_difficulty = 2;
                    if (slot_idx >= 0x46) {
                        tier_difficulty = 3;
                        if (slot_idx >= 0x60) {
                            tier_difficulty = 4;
                        }
                    }
                }
                *difficulty_ptr = tier_difficulty;
            }
            is_active_slot = slot_idx < 4;
        }
        slot_word_offset = slot_idx * 4;
        if (is_active_slot != 0) {
            *match_superstar_ptr = (s32) *entrant_id_ptr;
            nm::ref<s32>(nm::addr::match_slot_costumes + static_cast<u32>(slot_word_offset)) = (s32) *costume_ptr;
            nm::ref<s32>(nm::addr::match_slot_controllers + static_cast<u32>(slot_word_offset)) = (s32) static_cast<u8>(nm::ref<u8>(nm::addr::select_pick_controller + static_cast<u32>(controller_offset)));
            nm::ref<s16>(nm::addr::slot_difficulty + static_cast<u32>(slot_diff_offset)) = (s16) *difficulty_ptr;
        }
        difficulty_ptr += 1;
        controller_offset += 0xC;
        costume_ptr += 1;
        match_superstar_ptr += 4;
        entrant_id_ptr += 2;
        slot_diff_offset += 2;
        slot_idx += 1;
        record_offset += 0x114;
    } while (slot_idx < 0x65);
}

// func_801366E4 (import_gb_superstar_as_c00)
// Imports a wrestler read from a Game Boy game through the transfer pak as created
// wrestler 0xC00. arg0 is the Game Boy data, arg1 its slot and arg2 the editor
// state. The appearance is imported for all four costumes, a moveset template is
// picked from the strongest offence and defence stats, the stats are scaled to
// 1..5 parameters, flags unlock extras, and listed moves are mapped across.
void impl_import_gb_superstar_as_c00(P<void> arg0, s32 arg1, P<void> arg2) {
    P<void> editor_state;
    s32 moveset_ptr;
    P<s16> offense_ability_ptr;
    P<s16> defense_ability_ptr;
    s32 mapped_move_id;
    s32 scaled_offense;
    s32 scaled_defense;
    s32 unpack_moveset_ptr;
    s32 actor_ptr;
    s32 move_map_data;
    s32 defense_rem;
    s32 alloc_moves;
    s32 alloc_abilities;
    s32 text_file_ret;
    s32 template_row_offset;
    s32 moveset_abilities_ptr;
    s32 abilities_buf;
    s32 moves_buf;
    s32 offense_rand;
    s32 defense_rand;
    s32 map_idx;
    s32 max_offense_ties;
    s32 max_defense_ties;
    s32 costume_idx;
    s32 delay_counter;
    s32 offense_scan_idx;
    s32 offense_tie_idx;
    s32 offense_pick_idx;
    s32 defense_scan_idx;
    s32 defense_tie_idx;
    s32 defense_pick_idx;
    s32 stat_idx;
    s32 gb_move_idx;
    s32 max_offense;
    s32 max_defense;
    s32 gb_move_key;
    s32 slot_lo;
    s32 raw_offense;
    s32 raw_defense;
    s32 map_entry_count;
    s32 offense_stat;
    s32 defense_stat;
    s32 slot_hi;
    P<void> entry_p1;
    P<void> entry_p2;
    P<void> entry_p3;
    P<void> offense_scan_ptr;
    P<void> defense_scan_ptr;
    P<void> stat_ptr;
    P<void> map_entry_ptr;
    P<void> offense_pick_ptr;
    P<void> defense_pick_ptr;
    P<void> offense_tie_ptr;
    P<void> defense_tie_ptr;

    editor_state = arg2;
    alloc_moves = static_cast<s32>(native::mem_heap_alloc(0x6D8).a);
    moves_buf = alloc_moves;
    alloc_abilities = static_cast<s32>(native::mem_heap_alloc(0x6E).a);
    abilities_buf = alloc_abilities;
    text_file_ret = native::qcs_load_page_text_file(0x49B4);
    move_map_data = text_file_ret;
    costume_idx = 0;
    moveset_ptr = native::wh_superstar_moveset(0xC00);
    do {
        native::brc_import_gb_superstar((s32) (s8) arg1, native::mn_superstar_roster_record(0xC00, costume_idx));
        costume_idx += 1;
    } while (costume_idx < 4);
    // Find the best offence stat and pick one of the ties at random (same for defence).
    max_offense = 0;
    offense_scan_idx = 0;
    offense_scan_ptr = arg0;
    do {
        offense_stat = (nm::view::GbSuperstarEntryView(offense_scan_ptr).offense_stat());
        if (max_offense < (s32) offense_stat) {
            max_offense = offense_stat;
        }
        offense_scan_idx += 1;
        offense_scan_ptr += 2;
    } while (offense_scan_idx < 5);
    max_offense_ties = 0;
    offense_tie_idx = 0;
    offense_tie_ptr = arg0;
    do {
        offense_tie_idx += 1;
        max_offense_ties += max_offense == (nm::view::GbSuperstarEntryView(offense_tie_ptr).offense_stat());
        offense_tie_ptr += 2;
    } while (offense_tie_idx < 5);
    offense_pick_idx = 0;
    offense_pick_ptr = arg0;
    for (;;) {
        bool advance = false;
        if (max_offense == (nm::view::GbSuperstarEntryView(offense_pick_ptr).offense_stat())) {
            offense_rand = native::math_next_random();
            LIFT_DIV_CHECK(offense_rand, max_offense_ties);
            if (LIFT_REM(offense_rand, max_offense_ties) != 0) {
                max_offense_ties -= 1;
                advance = true;
            }
        } else {
            advance = true;
        }
        if (advance) {
            offense_pick_idx += 1;
            offense_pick_ptr += 2;
            if (offense_pick_idx < 5) {
                continue;
            }
        }
        break;
    }
    max_defense = 0;
    defense_scan_idx = 0;
    defense_scan_ptr = arg0;
    do {
        defense_stat = (nm::view::GbSuperstarEntryView(defense_scan_ptr).defense_stat());
        if (max_defense < (s32) defense_stat) {
            max_defense = defense_stat;
        }
        defense_scan_idx += 1;
        defense_scan_ptr += 2;
    } while (defense_scan_idx < 5);
    max_defense_ties = 0;
    defense_tie_idx = 0;
    defense_tie_ptr = arg0;
    do {
        defense_tie_idx += 1;
        max_defense_ties += max_defense == (nm::view::GbSuperstarEntryView(defense_tie_ptr).defense_stat());
        defense_tie_ptr += 2;
    } while (defense_tie_idx < 5);
    defense_pick_idx = 0;
    defense_pick_ptr = arg0;
    for (;;) {
        if ((max_defense != (nm::view::GbSuperstarEntryView(defense_pick_ptr).defense_stat())) || (defense_rand = native::math_next_random(), defense_rem = LIFT_REM(defense_rand, max_defense_ties), LIFT_DIV_CHECK(defense_rand, max_defense_ties), max_defense_ties -= 1, (defense_rem != 0))) {
            defense_pick_idx += 1;
            defense_pick_ptr += 2;
            if (defense_pick_idx < 5) {
                continue;
            }
        }
        break;
    }
    // Load the moveset template chosen by those two picks.
    template_row_offset = (s32) (s8) offense_pick_idx * 5;
    (void)native::files_read_native(static_cast<s32>(((s32) (s8) defense_pick_idx + (template_row_offset + 0x2A6)) & 0xFFFF), moveset_ptr);
    moveset_abilities_ptr = moveset_ptr + 0xB8;
    (void)native::files_read_native(static_cast<s32>(((s32) (s8) defense_pick_idx + (template_row_offset + 0x28D)) & 0xFFFF), moveset_abilities_ptr);
    unpack_moveset_ptr = moveset_ptr;
    native::hooks_roster_unpack(unpack_moveset_ptr, moves_buf, moveset_abilities_ptr, abilities_buf);
    // Scale the five offence and five defence stats (divide by 10, clamp to 1..5).
    stat_idx = 0;
    stat_ptr = arg0;
    do {
        raw_offense = (nm::view::GbSuperstarEntryView(stat_ptr).offense_stat());
        offense_ability_ptr = ((stat_idx + 0x15) * 2) + abilities_buf;
        scaled_offense = ((u8) (nm::view::GbSuperstarEntryView(stat_ptr).offense_stat()) / 10U) & 0xFF;
        *offense_ability_ptr = scaled_offense;
        if (scaled_offense < 2) {
            *offense_ability_ptr = 1;
        }
        if (*offense_ability_ptr >= 5) {
            *offense_ability_ptr = 5;
        }
        raw_defense = (nm::view::GbSuperstarEntryView(stat_ptr).defense_stat());
        defense_ability_ptr = ((stat_idx + 0x1A) * 2) + abilities_buf;
        scaled_defense = ((u8) (nm::view::GbSuperstarEntryView(stat_ptr).defense_stat()) / 10U) & 0xFF;
        *defense_ability_ptr = scaled_defense;
        if (scaled_defense < 2) {
            *defense_ability_ptr = 1;
        }
        if (*defense_ability_ptr >= 5) {
            *defense_ability_ptr = 5;
        }
        stat_idx += 1;
        stat_ptr += 2;
    } while (stat_idx < 5);
    (nm::view::AbilitiesRecordView(abilities_buf).stat_0()) = nm::ref<u16>(nm::addr::gb_ability_stat_0 + static_cast<u32>(((nm::view::GbSuperstarEntryView(arg0).ability_preset()) * 0x10)));
    (nm::view::AbilitiesRecordView(abilities_buf).stat_1()) = nm::ref<u16>(nm::addr::gb_ability_stat_1 + static_cast<u32>(((nm::view::GbSuperstarEntryView(arg0).ability_preset()) * 0x10)));
    (nm::view::AbilitiesRecordView(abilities_buf).stat_2()) = nm::ref<u16>(nm::addr::gb_ability_stat_2 + static_cast<u32>(((nm::view::GbSuperstarEntryView(arg0).ability_preset()) * 0x10)));
    (nm::view::AbilitiesRecordView(abilities_buf).stat_3()) = nm::ref<u16>(nm::addr::gb_ability_stat_3 + static_cast<u32>(((nm::view::GbSuperstarEntryView(arg0).ability_preset()) * 0x10)));
    (nm::view::AbilitiesRecordView(abilities_buf).stat_4()) = nm::ref<u16>(nm::addr::gb_ability_stat_4 + static_cast<u32>(((nm::view::GbSuperstarEntryView(arg0).ability_preset()) * 0x10)));
    (nm::view::AbilitiesRecordView(abilities_buf).stat_5()) = nm::ref<u16>(nm::addr::gb_ability_stat_5 + static_cast<u32>(((nm::view::GbSuperstarEntryView(arg0).ability_preset()) * 0x10)));
    (nm::view::AbilitiesRecordView(abilities_buf).stat_6()) = nm::ref<u16>(nm::addr::gb_ability_stat_6 + static_cast<u32>(((nm::view::GbSuperstarEntryView(arg0).ability_preset()) * 0x10)));
    (nm::view::AbilitiesRecordView(abilities_buf).stat_7()) = nm::ref<u16>(nm::addr::gb_ability_stat_7 + static_cast<u32>(((nm::view::GbSuperstarEntryView(arg0).ability_preset()) * 0x10)));
    // Flag bits: ally, manager and unlock flags.
    if ((nm::view::GbSuperstarEntryView(arg0).flags()) & 0x20) {
        (nm::view::AbilitiesRecordView(abilities_buf).ally_id_3()) = 1;
        (nm::view::AbilitiesRecordView(abilities_buf).ally_role_3()) = 3;
    }
    if ((nm::view::GbSuperstarEntryView(arg0).flags()) & 2) {
        (nm::view::AbilitiesRecordView(abilities_buf).manager_flag()) = 1;
    } else {
        (nm::view::AbilitiesRecordView(abilities_buf).manager_flag()) = 0;
    }
    if ((nm::view::GbSuperstarEntryView(arg0).flags()) & 4) {
        native::core_set_flag_bit(0xA4);
        native::core_set_flag_bit(0xA5);
    }
    if ((nm::view::GbSuperstarEntryView(arg0).flags()) & 0x10) {
        native::core_set_flag_bit(0xA2);
        native::core_set_flag_bit(0xA3);
    }
    actor_ptr = (static_cast<s32>(nm::view::EditorStateView(editor_state).actors()));
    gb_move_idx = 0;
    native::glc_unlock_parts_of_looks(P<void>(actor_ptr + 0x2AF));
    // Map each of the 16 Game Boy move bytes to a move slot through the mapping file.
    do {
        map_entry_count = nm::ref<u8>(static_cast<u32>(move_map_data) + 8u);
        map_entry_ptr = move_map_data + 9;
        map_idx = 0;
        if ((s32) map_entry_count > 0) {
            do {
                gb_move_key = nm::ref<u8>(map_entry_ptr.a);
                entry_p1 = map_entry_ptr + 1;
                entry_p2 = entry_p1 + 1;
                entry_p3 = entry_p2 + 1;
                slot_hi = nm::ref<u8>(entry_p2.a + 1u);
                mapped_move_id = static_cast<u8>(nm::ref<u8>(entry_p1.a + 1u)) | (static_cast<u8>(nm::ref<u8>(map_entry_ptr.a + 1u)) << 8);
                slot_lo = nm::ref<u8>(entry_p3.a + 1u);
                map_entry_ptr = entry_p3 + 1 + 1;
                if (gb_move_key == static_cast<u8>(nm::ref<u8>(static_cast<u32>(gb_move_idx + arg0) + 0x50u))) {
                    nm::ref<s16>(static_cast<u32>(((s32) (s16) ((slot_hi << 8) | slot_lo) * 6) + moves_buf)) = mapped_move_id;
                }
                map_idx += 1;
            } while (map_idx < (s32) map_entry_count);
        }
        gb_move_idx += 1;
    } while (gb_move_idx < 0x10);
    delay_counter = 0x123;
    do {
        delay_counter -= 1;
    } while (delay_counter >= 0);
    // Pack and save the new wrestler.
    native::wh_pack_moveset(moves_buf, moveset_ptr, abilities_buf, moveset_ptr + 0xB8);
    native::roster_save_one(0xC00);
    if (moves_buf != 0) {
        native::mem_heap_free(moves_buf);
    }
    if (abilities_buf != 0) {
        native::mem_heap_free(abilities_buf);
    }
}

// func_8013B24C (after_match_next_screen)
// Chooses where the menus go once a match is over. arg0 non-zero means a queued
// follow-up kind is being added. A finished special match with the top rating
// queues its unlock scene, then the pending target screen is restored; otherwise
// control passes to the after-match screen arg1 with its two parameters. Returns
// the next screen (arg4 when nothing changes).
s32 impl_after_match_next_screen(s32 arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4) {
    s32 menu_context;
    s32 special_entry_ptr;
    s32 match_type_val;
    s32 cur_match_type;
    s32 cleared_match_type;
    s32 has_queued_kind;
    s32 is_not_screen_9;
    s32 match_type_bit_200;
    s32 slot0_controller;
    s32 slot1_controller;
    s32 slot2_controller;
    s32 special_match_type;
    s32 special_match_flag;
    s32 dest_screen;
    s32 queue_count;
    s32 target_screen;
    s32 screen_param1;
    s32 screen_param2;
    s32 next_screen;
    s32 result_screen;
    s32 special_match_kind;

    next_screen = arg4;
    target_screen = arg1;
    screen_param1 = arg2;
    screen_param2 = arg3;
    bool run_block_9 = false;
    bool run_block_16 = false;
    bool run_block_19_direct = false;
    if (arg0 == 0) {
        menu_context = native::ovl_menu_context();
        if ((menu_context != 2) && (match_type_val = nm::match_type(), match_type_bit_200 = match_type_val & static_cast<s32>(nm::consts::MatchType::kRoyalRumble), (match_type_bit_200 == 0)) && (slot0_controller = nm::match_slot_controllers(), (slot0_controller <= 0)) && (slot1_controller = nm::match_slot_controller_1(), (slot1_controller <= 0)) && (slot2_controller = nm::match_slot_controller_2(), (slot2_controller <= 0))) {
            if ((s32) nm::match_slot_controller_3() <= 0) {
                result_screen = next_screen;
                if (target_screen != 9) {
                    dest_screen = target_screen;
                    run_block_19_direct = true;
                } else {
                }
            } else {
                run_block_9 = true;
            }
        } else {
            run_block_9 = true;
        }
    } else {
        queue_count = 0;
        run_block_16 = true;
    }
    if (run_block_9) {
        queue_count = 0;
        if ((arg0 == 0) && (special_match_type = nm::match_type(), special_match_flag = special_match_type & 0x100000, (special_match_flag != 0))) {
            if (native::ssd_story_match_rating() == 2) {
                special_entry_ptr = native::wr_special_match_entry_for_slot_0();
                special_match_kind = nm::ref<u8>(static_cast<u32>(special_entry_ptr));
                nm::ref<u8>(nm::addr::after_match_kind_queue) = special_match_kind;
                queue_count = native::rom_after_match_next_screen(5, 1, 0, 0, 0);
            }
            screen_param1 = nm::ref<u8>(nm::addr::pending_menu_screen_param_1);
            target_screen = nm::ref<u8>(nm::addr::pending_menu_target_screen);
            screen_param2 = nm::ref<u8>(nm::addr::pending_menu_screen_param_2);
            cur_match_type = nm::match_type();
            nm::match_result_bits() = 0;
            cleared_match_type = cur_match_type & 0xFFEFFFFF;
            nm::match_type() = cleared_match_type;
        }
        run_block_16 = true;
    }
    if (run_block_19_direct) {
        next_screen = native::wr_go_to_after_match_screen(dest_screen, screen_param1, screen_param2);
        result_screen = next_screen;
    } else if (run_block_16) {
        nm::ptr<s8>(nm::addr::after_match_kind_queue)[queue_count] = static_cast<s8>(0xFF);
        has_queued_kind = -((s32) (queue_count != 0) & (0 == 0));
        if (0 != 0) {
            nm::ref<u8>(nm::addr::pending_menu_screen_param_1) = (u8) screen_param1;
            nm::ref<u8>(nm::addr::pending_menu_target_screen) = (u8) target_screen;
            nm::ref<u8>(nm::addr::pending_menu_screen_param_2) = (u8) screen_param2;
            next_screen = native::agm_start_special_superstar_match(-1);
        } else {
            is_not_screen_9 = target_screen != 9;
            dest_screen = target_screen;
            if ((((u32) has_queued_kind >> 0x1F) | is_not_screen_9) != 0) {
                next_screen = native::wr_go_to_after_match_screen(dest_screen, screen_param1, screen_param2);
            }
        }
        result_screen = next_screen;
    }
    return result_screen;
}

void copy_rdram_to_host_buf(u32 src, u8* dst, u32 len) {
    nm::state::on_rdram_pre_access_range(src, len);
    for (u32 i = 0; i < len; ++i) {
        dst[i] = *P<u8>(src + i);
    }
}

void copy_host_buf_to_rdram(const u8* src, u32 dst, u32 len) {
    nm::state::on_rdram_pre_access_range(dst, len);
    for (u32 i = 0; i < len; ++i) {
        *P<u8>(dst + i) = src[i];
    }
    nm::state::on_rdram_write_range(dst, len);
}

// func_801405C8 (restore_editor_parts)
// Editor "restore": reloads chosen sections of wrestler arg0 into the editor's
// working copies. arg1 is the source costume (-1 = all four), arg2 the destination
// costume slot (-1 = same), and arg3 a bit mask of sections: bit 0 names, bit 1
// looks, bits 3 and 4 two ranges of ability slots; bit 7 takes the data from the
// ROM defaults instead of the current roster.
void impl_restore_editor_parts(s32 arg0, s32 arg1, s32 arg2, s32 arg3) {
    u8 costume_records[4][0x4E]{};
    u16 unpacked_abilities[0x36]{};
    s32 editor_abilities_ptr;
    s32 moveset_copy_ptr;
    s32 actor_looks_ptr;
    s32 name_dst_offset;
    s32 ability_end;
    s32 name_dst_slot;
    s32 looks_dst_slot;
    s32 ability_idx;
    s32 build_idx;
    s32 copy_idx;
    s32 name_costume_idx;
    s32 looks_costume_idx;
    s32 end_costume;
    s32 start_costume;
    s32 remaining_mask;
    P<u16> ability_dst_ptr;
    u32 section_bit;

    start_costume = arg1;
    if (arg1 < 0) {
        start_costume = 0;
        end_costume = 4;
    } else {
        end_costume = start_costume + 1;
    }
    editor_abilities_ptr = nm::editor_abilities();
    moveset_copy_ptr = nm::moveset_copy();
    // Source: the original defaults from the roster files, or the current records.
    // Stage temporary moveset/ability unpack through the editor's own buffers and restore moveset_copy.
    if (arg3 & 0x80) {
        u8 saved_moveset[0xD8]{};
        copy_rdram_to_host_buf(static_cast<u32>(moveset_copy_ptr), saved_moveset, 0xD8u);
        build_idx = 0;
        native::menu_load_roster_files();
        native::roster_load_moves(arg0, moveset_copy_ptr);
        do {
            native::roster_build_record_host(arg0, build_idx, costume_records[build_idx]);
            build_idx += 1;
        } while (build_idx < 4);
        native::menu_free_roster_files();
        native::mem_zero_bytes(editor_abilities_ptr, 0x6C);
        native::wh_unpack_moveset_abilities(editor_abilities_ptr, moveset_copy_ptr + 0xB8);
        for (s32 idx = 0; idx < 0x36; ++idx) {
            unpacked_abilities[idx] = nm::ref<u16>(static_cast<u32>(editor_abilities_ptr) + static_cast<u32>(idx * 2));
        }
        copy_host_buf_to_rdram(saved_moveset, static_cast<u32>(moveset_copy_ptr), 0xD8u);
    } else {
        const s32 src_moveset = native::wh_superstar_moveset(arg0);
        copy_idx = 0;
        do {
            copy_rdram_to_host_buf(static_cast<u32>(native::mn_superstar_roster_record(arg0, copy_idx)), costume_records[copy_idx], 0x4Eu);
            copy_idx += 1;
        } while (copy_idx < 4);
        native::mem_zero_bytes(editor_abilities_ptr, 0x6C);
        native::wh_unpack_moveset_abilities(editor_abilities_ptr, src_moveset + 0xB8);
        for (s32 idx = 0; idx < 0x36; ++idx) {
            unpacked_abilities[idx] = nm::ref<u16>(static_cast<u32>(editor_abilities_ptr) + static_cast<u32>(idx * 2));
        }
    }
    section_bit = 0;
    native::wh_unpack_moveset_abilities(editor_abilities_ptr, moveset_copy_ptr + 0xB8);
    remaining_mask = arg3 >> 0;
    // Copy each requested section.
    do {
        if (remaining_mask & 1) {
            switch (section_bit) {
            default:
                break;
            case 0:
                name_costume_idx = start_costume;
                if (name_costume_idx < end_costume) {
                    do {
                        name_dst_slot = name_costume_idx;
                        if (arg2 >= 0) {
                            name_dst_slot = arg2 & 3;
                        }
                        name_dst_offset = name_dst_slot * 0x4E;
                        copy_host_buf_to_rdram(costume_records[name_costume_idx], static_cast<u32>(nm::costume_copies() + name_dst_offset), 0x15u);
                        copy_host_buf_to_rdram(costume_records[name_costume_idx] + 0x15u, static_cast<u32>(nm::costume_copies() + name_dst_offset + 0x15), 0xBu);
                        name_costume_idx += 1;
                    } while (name_costume_idx < end_costume);
                }
                break;
            case 1:
                looks_costume_idx = start_costume;
                if (looks_costume_idx < end_costume) {
                    do {
                        looks_dst_slot = looks_costume_idx;
                        if (arg2 >= 0) {
                            looks_dst_slot = arg2 & 3;
                        }
                        copy_host_buf_to_rdram(costume_records[looks_costume_idx] + 0x31u, static_cast<u32>(nm::costume_copies() + (looks_dst_slot * 0x4E) + 0x31), 0x17u);
                        looks_costume_idx += 1;
                    } while (looks_costume_idx < end_costume);
                }
                break;
            case 3:
            case 4:
                ability_idx = 0x29;
                if (section_bit == 3) {
                    ability_idx = 0;
                    ability_end = 0x29;
                } else {
                    ability_end = 0x36;
                }
                if (ability_idx < ability_end) {
                    ability_dst_ptr = (ability_idx * 2) + nm::editor_abilities();
                    do {
                        *ability_dst_ptr = unpacked_abilities[ability_idx];
                        ability_idx += 1;
                        ability_dst_ptr += 2;
                    } while (ability_idx < ability_end);
                }
                break;
            }
        }
        section_bit += 1;
        remaining_mask = arg3 >> (section_bit & 31);
    } while ((s32) section_bit < 5);
    // Repack and refresh the editor's unpacked moves and looks.
    native::wh_pack_moveset_abilities(nm::editor_abilities(), static_cast<s32>(nm::moveset_copy() + 0xB8));
    native::wh_unpack_moveset_moves(nm::editor_moves(), nm::moveset_copy());
    native::parts_unpack(static_cast<s32>(nm::edit_costume_record() + 0x31), P<void>(nm::ref<s32>(nm::addr::editor_looks)));
    actor_looks_ptr = native::util_actor_looks(0);
    native::mem_copy_memory(nm::ref<s32>(nm::addr::editor_looks), actor_looks_ptr, 0x3F);
}

}  // namespace

namespace native {

// Public entry: percentage of a story championship seen.
s32 rom_story_championship_percent_seen(s32 arg0) {
    return impl_story_championship_percent_seen(arg0);
}

// Public entry: chapter code of a story node.
s32 rom_story_node_chapter(s32 arg0) {
    return impl_story_node_chapter(arg0);
}

// Public entry: "back" handling for the current menu screen.
s32 rom_menu_back_action(P<void> arg0, P<void> arg1) {
    return impl_menu_back_action(arg0, arg1);
}

// Public entry: perform a menu row's action code.
s32 rom_do_menu_action(P<void> arg0, s32 arg1, s32 arg2) {
    return impl_do_menu_action(arg0, arg1, arg2);
}

// Public entry: totals of a wrestler's move tally table.
void rom_sum_move_tally(P<void> arg0, P<s32> arg1, P<s32> arg2) {
    impl_sum_move_tally(arg0, arg1, arg2);
}

// Native host-reference overload of rom_sum_move_tally (avoids LiftFrame scratch slots).
void rom_sum_move_tally_native(P<void> arg0, s32& out_hits, s32& out_avg) {
    s32 total_weight = 0;
    s32 weighted_sum = 0;
    for (s32 index = 0; index < 0x1E; ++index) {
        const auto entry = nm::view::CharPairView(static_cast<u32>(nm::view::WrestlerView(arg0).move_tally()) + static_cast<u32>(index * 2));
        total_weight += static_cast<s32>(entry.c0());
        weighted_sum += static_cast<s32>(entry.c1());
    }
    out_hits = total_weight;
    if (total_weight == 0) {
        out_avg = 0;
        return;
    }
    LIFT_DIV_CHECK(weighted_sum, total_weight);
    out_avg = LIFT_DIV(weighted_sum, total_weight);
}

// Public entry: one frame of the editor's appearance page.
void rom_part_edit_page_run(P<void> arg0) {
    impl_part_edit_page_run(arg0);
}

// Public entry: place a menu preview actor.
void rom_place_menu_actor(s32 arg0) {
    impl_place_menu_actor(arg0);
}

// Public entry: per-frame update of a menu preview actor.
void rom_update_menu_actor(s32 arg0, s32 arg1, s32 arg2) {
    impl_func_8011B9E8_ovl_c(arg0, arg1, arg2);
}

// Public entry: copy parts of one wrestler's data to another.
void rom_copy_superstar_costume(s32 arg0, s32 arg1, s32 arg2, s32 arg3, P<void> arg4) {
    impl_copy_superstar_costume(arg0, arg1, arg2, arg3, arg4);
}

// Public entry: build the 100-opponent survival list.
void rom_build_hundred_opponent_list(void) {
    impl_build_hundred_opponent_list();
}

// Public entry: import a transfer-pak wrestler as created wrestler 0xC00.
void rom_import_gb_superstar_as_c00(P<void> arg0, s32 arg1, P<void> arg2) {
    impl_import_gb_superstar_as_c00(arg0, arg1, arg2);
}

// Public entry: choose the screen after a match.
s32 rom_after_match_next_screen(s32 arg0, s32 arg1, s32 arg2, s32 arg3, s32 arg4) {
    return impl_after_match_next_screen(arg0, arg1, arg2, arg3, arg4);
}

// Public entry: restore sections of a wrestler in the editor.
void rom_restore_editor_parts(s32 arg0, s32 arg1, s32 arg2, s32 arg3) {
    impl_restore_editor_parts(arg0, arg1, arg2, arg3);
}

}  // namespace native
