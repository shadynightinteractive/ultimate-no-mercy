// native_commentary.cpp -- native match commentary observer migrated from mod/src/commentary.c.
//
// Watches wrestler state, damage bursts, pins, submissions, aerials, taunts, eliminations,
// entrances, and match results in RDRAM and calls arcade_commentary_* directly in C++.
// Groups: per-slot "Seen" tracking state, event helpers (say/say_move, attacker and move-class
// lookups), the damage-burst classifier hit_done, the per-frame observer commentary_frame_impl, and
// the settings/frame exports.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lift_mem.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "native_belts.h"
#include "native_comm_moves.inc"
#include "native_hiac.h"
#include "native_slots.h"
#include "native_weapons.h"
#include "../commentary/director.h"
#include "../wwe13/wwe13_cheer.h"

int arcade_commentary_event_native(int ev, int a, int b, int arg);
int arcade_commentary_tick_native(bool in_match);
void arcade_commentary_config_native(int on, int volume, int talk);
void arcade_commentary_set_context_native(uint32_t mode_mask, const char* arena_tag, const char* belt, int champ1, int champ2);
void arcade_commentary_set_field_native(const int* ids, const bool* female, int n);
void arcade_commentary_leave_native();
void arcade_commentary_set_booth_native(uint32_t booth_mask);
void arcade_commentary_reset_native();
const char* arcade_choice_comm_tag_native(int32_t choice);
namespace native {
uint32_t comm_resolve_booth_for_arena(int arena_choice, const char* arena_tag);
bool table2_is_intact(void);
}
wwe13_cheer::Cheer* arcade_view_cheer();

namespace {

using namespace comm;

static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler,
              "WrestlerView stride must match RecordSize::kWrestler");

constexpr u32 MSG_ROPE_BREAK    = nm::addr::hud_rope_break_message;
constexpr int SLOTS_CAP         = nm::consts::Slots::kMaxWideSlots;
constexpr u16 W_FLAG_OUTSIDE    = 0x0010u;  // Wrestler::match_flags low-byte bit 0x10
constexpr u8  W_METER_DANGER    = 0x01u;    // Wrestler::meter_flags danger bit

constexpr s32 ST_DOWN           = 0x4F;
constexpr s32 ST_STAND          = static_cast<s32>(nm::consts::WrestlerStateId::kIdle);

// Wrestler states the commentators call as they begin (the numbers are the game's own handlers').
enum : s32 {
    ST_WALL_CRASH      = 21,    // crash_into_wall
    ST_CORNER_SEATED   = 52,    // seated_in_corner
    ST_CORNER_WORKED   = 64,    // at_man_seated_in_corner
    ST_HELD            = 73,    // held (in a submission hold)
    ST_TIE_UP          = 81,    // grapple_attacker: the lock-up
    ST_TAGGING_OUT     = 148,   // tagging_out_at_corner
    ST_PARTNER_SAVE    = 167,   // partner_save: runs in to break up a pin or a hold
    ST_REACH_FOR_TAG   = 168,   // reach_for_tag
    ST_LADDER_MOUNT    = 170,   // mount_ladder
    ST_LADDER_TO_TOP   = 175,   // climb_to_ladder_top
    ST_LADDER_FALL_A   = 179,   // falling_off_ladder
    ST_LADDER_GRAB     = 180,   // grab_man_on_ladder
    ST_LADDER_FALL_B   = 181,   // falling_off_ladder
    ST_LADDER_STRIKE   = 183,   // strike_from_ladder_top
    ST_LADDER_DIVE     = 184,   // dive_from_ladder_top
    ST_LADDER_FALL_C   = 188,   // falling_with_ladder
    ST_CAGE_WHIPPED    = 195,   // cage_whip_corner_man
    ST_CAGE_TOP        = 196,   // climb_over_cage_top
    ST_CAGE_OUT        = 197,   // drop_from_cage_top
    ST_CAGE_CLIMB      = 200,   // climb_cage_from_ring
    ST_CAGE_PULLED_OFF = 206,   // pulled_off_cage
    ST_CAGE_DIVE       = 207,   // dive_off_cage_wall
};

// Finish codes in match_result_bits.
constexpr u32 RES_SUBMISSION       = 0x00002000u;
constexpr u32 RES_PINFALL          = 0x00004000u;
constexpr u32 RES_DQ               = 0x00020000u;
constexpr u32 RES_COUNT_OUT        = 0x00080000u;
constexpr u32 RES_DOUBLE_COUNT_OUT = 0x00100000u;

// Rule bits of match_rules the match's description needs.
constexpr u32 RULE_SUBMISSION      = 0x00000010u;
constexpr u32 RULE_PINFALL         = 0x00000020u;
constexpr u32 RULE_ALL_LEGAL       = 0x00000040u;
constexpr u32 RULE_FIRST_BLOOD     = 0x00001000u;
constexpr u32 RULE_DQ              = 0x00002000u;
constexpr u32 RULE_FALLS_ANYWHERE  = 0x00004000u;

constexpr s32 HOLD_MIN_FRAMES      = 45;   // a hold shorter than this is not worth an escape call
// The guest referee's count, in match steps (30 a second; the game's own referee counts one a second).
constexpr int REF_SLOW_GAP         = 60;   // from one to two: this long or longer is a slow count
constexpr int REF_FAST_GAP         = 20;   // ... this short or shorter a fast one
constexpr int REF_LATE_START       = 120;  // from the cover to one: this long or longer, he took his time to begin
constexpr int COUNTOUT_NEAR        = 7;    // the count on the men outside from which it "could end in a count-out"

struct Seen {
    s16 id = -1;
    s16 hp = 0;
    s32 state = 0;
    u8 special = 0, outside = 0, gone = 0, danger = 0;
    u16 last_move = 0;
    s32 move_at = -1000;
    s16 aerial_wait = 0;
    u8 aerial_hit = 0;
    s8 by = -1;
    u8 cls = 0, open = 0, quiet = 0;
    u16 move = 0xFFFF;
    s16 dmg = 0;
    s16 down_wait = 0;
    u8 down_cls = 0;
    s16 dealt = 0, took = 0;            // damage done and taken lately (it fades)
    s32 all_dealt = 0, all_took = 0;    // ... and in the whole match
    s32 beaten_at = -100000, dom_at = -100000;
    u8 hits_back = 0;
    u8 weapon_recent = 0;
    u8 held_weapon = 0;
    u8 blood = 0;
    u8 crowd_popped = 0;  // 0=none, 1=hyped pop already fired on impact, 2=finisher pop already fired on impact
    int weapon = HELD_OTHER;  // what he holds, or held last
    s32 hold_at = -1;         // frame the hold he is in went on
    u16 hold_breaks = 0;      // break flags seen during it
    s8 holder = -1;           // who has him in it
    s16 escape_wait = 0;      // frames until its end is called (a tap-out, rope break or save shows by then)
    u8 saving = 0;            // running in to break up 1 a pin, 2 a hold
    s32 save_at = -1000;
    u8 ran_in_hit = 0;        // the one who ran in has landed something

    // Forgets what the state watch knew about the man in the slot.
    void clear_watch() {
        weapon = HELD_OTHER;
        hold_at = -1;
        hold_breaks = 0;
        holder = -1;
        escape_wait = 0;
        saving = 0;
        save_at = -1000;
        ran_in_hit = 0;
    }
};

Seen g_sn[SLOTS_CAP];
int g_comm_audio = 1;
const bool g_crowd_qa = std::getenv("WCW_QA_STATE") != nullptr;
int g_was_match = 0;
int g_started = 0;
int g_bell_said = 0;
int g_result_said = 0;
int g_win_slot = -1;
int g_pin_slot = -1;
int g_pin_max = 0;
int g_n_slots = 4;
u32 g_last_msg = 0;
int g_frames_in = 0;
u32 g_rr_said[4]{};
u8 g_rr_walk[SLOTS_CAP]{};
int g_place = 0;
u32 g_last_mode_mask = 0xFFFFFFFFu;
u32 g_last_booth_mask = 0xFFFFFFFFu;
int g_last_arena_cur = -999;
int g_last_sub_frames = -1000;
int g_tired_at = 0;
u32 g_vi_start = 0, g_vi_fade = 0;
s32 g_last_step = -1;
u32 g_mode = 0;                     // comm::ModeBit of the match now
int g_referee = -1;                 // the guest referee's slot
s32 g_title = -100;                 // title_on_the_line as last read (-100 not read yet, -1 none)
const char* g_belt = "";            // its name in @belt: qualifiers
int g_champ[2] = { -1, -1 };        // who held it at the bell (two men for a tag title)
u32 g_field_key = 0;                // what the director was last told about who is in the match
int g_fall_slot = -1;               // the man last pinned to a three count, and when
s32 g_fall_at = -1000;
s32 g_pin_at = 0;                   // when the cover now on was made
s32 g_count_at[4]{};                // when the count reached 1, 2, 3 in it
s32 g_rope_at = -1000;              // when the last rope break was shown
s32 g_run_in_pop_at = -1000;        // when the crowd last reacted to someone coming in
s32 g_falls[4]{};                   // Iron Man: each man's falls
int g_last_minute = -1;             // match_minutes as last seen
int g_last_countout = 0;            // the count on the men outside as last seen
u32 g_bell_vi = 0;
int g_manager_said = 0;
int g_tables = 0;                   // bit 0 / 1: the first / second announce table stands
s32 g_table_at = -1000;
int g_result_wait = 0;              // frames the result has been up without its finish code
int g_title_call = 0;               // the title event still to be said after the result (0 none)
int g_title_slot = -1;
int g_signed_off = 0;
u32 g_result_vi = 0, g_talk_vi = 0; // when the result was called; when someone was last talking
int g_match_called = 0;             // the match is one the booth calls (not a demo's)
int g_closing = 0;                  // the arena was left before the booth had said it all: the title and good night to come

// Typed view of the wrestler record for match slot s.
inline nm::view::WrestlerView wrestler_of(int s) {
    return nm::view::WrestlerView(nm::addr::wrestler_records)[s];
}
// Number of match slots from the HUD player-count byte; falls back to 4 when out of range.
inline int nm_slots() {
    const int n = static_cast<int>(static_cast<u8>(nm::hud_player_count()));
    return (n < 1 || n > SLOTS_CAP) ? nm::consts::Slots::kStockSlotCount : n;
}
// True when the wrestler id's group byte (high byte) is one of the two women's groups.
inline bool is_female(s16 id) {
    const int g = (id >> 8) & 0xFF;
    return g == 7 || g == 8;
}

// What a match slot is there for.
enum class Role { kNone, kCompetitor, kReferee, kManager, kRunIn, kLumberjack };

// The slot of the guest referee, or -1: the last man of the match who is not on a side.
int find_referee(u32 mflags) {
    if ((mflags & nm::consts::MatchFlags::kBit80000) == 0u) return -1;
    for (int s = g_n_slots - 1; s >= 2; s--) {
        const nm::view::WrestlerView w = wrestler_of(s);
        if (static_cast<s16>(w.superstar_s()) < 0) continue;
        if ((static_cast<u8>(w.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kInPlay) == 0u) return s;
    }
    return -1;
}

Role role_of(int s) {
    using namespace nm::consts::WrestlerFlags;
    const nm::view::WrestlerView w = wrestler_of(s);
    if (static_cast<s16>(w.superstar_s()) < 0) return Role::kNone;
    if (native::lumberjack_armed_direct() != 0 && s >= native::lumberjack_competitors_direct()) return Role::kLumberjack;
    if (s == g_referee) return Role::kReferee;
    const u8 cf = static_cast<u8>(w.control_flags());
    if ((cf & ControlFlags::kManager) != 0u) return Role::kManager;
    if ((cf & ControlFlags::kRunIn) != 0u) return Role::kRunIn;
    return Role::kCompetitor;
}

// True for two men on the same side of a team match.
bool same_side(int s, int t) {
    constexpr u8 side = nm::consts::WrestlerFlags::ControlFlags::kSideSelect;
    return (static_cast<u8>(wrestler_of(s).control_flags()) & side) == (static_cast<u8>(wrestler_of(t).control_flags()) & side);
}

// Reads which title is on the line and who holds it going in (once a match: the holder changes when it is won).
void read_title() {
    const s32 t = static_cast<s32>(nm::title_on_the_line());
    if (t == g_title) return;
    g_title = t;
    g_belt = "";
    g_champ[0] = g_champ[1] = -1;
    if (t < 0) return;
    static constexpr const char* kStock[7] = { "world", "tag", "ic", "european", "hardcore", "lightheavy", "womens" };
    if (t < 7) g_belt = kStock[t];
    else if (const native::ImportedBeltInfo* b = native::belts_imported_at(t)) g_belt = b->id.c_str();
    u16 holder = 0, partner = 0;
    u8 holder_look = 0, partner_look = 0;
    if (native::belts_get_holder(t, holder, holder_look, partner, partner_look)) {
        g_champ[0] = holder;
        if (partner != 0u) g_champ[1] = partner;
    }
}

inline bool is_champion(int s) {
    const int id = static_cast<s16>(wrestler_of(s).superstar_s());
    return id >= 0 && (id == g_champ[0] || id == g_champ[1]);
}

// What kind of match this is (comm::ModeBit), from the match's flags and rules and who is a competitor in it: a guest
// referee, managers, run-ins and lumberjacks have slots too but do not make a one-on-one match a triple threat.
u32 match_mode(u32 mflags, u32 mrules) {
    using namespace nm::consts;
    u32 mm = MODE_NONE;
    const bool hiac = native::hiac_is_active();
    const bool cage = !hiac && (mflags & MatchFlags::kSteelCage) != 0u;
    if (hiac) mm |= MODE_HIAC;
    if (cage) mm |= MODE_CAGE;
    if ((mflags & MatchFlags::kExtraRingPiece) != 0u) mm |= MODE_LADDER;
    if ((mflags & MatchFlags::kBit80000) != 0u) mm |= MODE_GUESTREF;
    if (native::lumberjack_armed_direct() != 0) mm |= MODE_LUMBERJACK;

    // Men coming in one after another: the Royal Rumble itself, or the other modes built on it (Survival, the
    // Multi Play elimination matches).
    const u32 type = static_cast<u32>(static_cast<s32>(nm::match_type()));
    const bool rotation = (mflags & MatchFlags::kEntrantRotation) != 0u;
    const bool survival = (mrules & MatchRules::kRule100000) != 0u;
    const bool other_mode = (type & MatchType::kRoyalRumble) != 0u && (type & MatchType::kNoWideRumbleFillMask) != 0u;
    const bool rumble = rotation && !survival && !other_mode;
    const bool survivor = native::survivor_armed_direct() == 1;      // (2: a team match of the same size, one fall)
    if (rumble) mm |= MODE_RUMBLE;
    if (survivor) mm |= MODE_SURVIVOR;
    if (rotation || survivor) mm |= MODE_ELIM;

    // The sides.
    const u32 team = mflags & MatchFlags::kTeamMask;
    if (team == MatchFlags::kTeamHigh) {
        mm |= MODE_HANDICAP;
    } else if (team != 0u) {
        mm |= MODE_TAG;
        if ((mrules & RULE_ALL_LEGAL) != 0u) mm |= MODE_TORNADO;
    } else if ((mflags & MatchFlags::kSingles) != 0u) {
        mm |= MODE_SINGLES;
    } else if (!rotation) {
        int men = 0;
        for (int s = 0; s < g_n_slots; s++) if (role_of(s) == Role::kCompetitor) men++;
        if (men == 2) mm |= MODE_SINGLES;
        else if (men == 3) mm |= MODE_TRIPLE;
        else if (men >= 4) mm |= MODE_FATAL4;
    }

    // The rules.
    const bool backstage = static_cast<s32>(nm::match_area()) >= Area::kFirstBackstageArea;
    const bool dq = (mrules & RULE_DQ) != 0u;
    if (backstage) mm |= MODE_BACKSTAGE;
    if (backstage || (!dq && (mrules & RULE_FALLS_ANYWHERE) != 0u)) mm |= MODE_HARDCORE;
    if (!dq && !rotation) mm |= MODE_NODQ;
    if (static_cast<s8>(nm::count_out_kind()) == 0 && !rotation && !cage && !hiac) mm |= MODE_NOCOUNT;
    if ((mrules & RULE_FIRST_BLOOD) != 0u) mm |= MODE_FIRSTBLOOD;
    if ((mrules & MatchRules::kFallsRule) != 0u) mm |= MODE_IRONMAN;
    if ((mrules & RULE_SUBMISSION) != 0u && (mrules & RULE_PINFALL) == 0u) mm |= MODE_SUBMISSION;

    read_title();
    if (g_title >= 0) {
        mm |= MODE_TITLE;
        if (g_champ[0] < 0) mm |= MODE_VACANT;
    }
    return mm;
}

// Tells the director who is wrestling, when that has changed.
void sync_field() {
    int ids[SLOTS_CAP];
    bool fem[SLOTS_CAP];
    int n = 0;
    u32 key = 2166136261u;
    for (int s = 0; s < g_n_slots; s++) {
        const nm::view::WrestlerView w = wrestler_of(s);
        if (role_of(s) != Role::kCompetitor) continue;
        if ((static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) != 0u) continue;
        const s16 id = static_cast<s16>(w.superstar_s());
        ids[n] = id;
        fem[n] = is_female(id);
        n++;
        key = (key ^ static_cast<u16>(id)) * 16777619u;
    }
    key |= 1u;
    if (key == g_field_key) return;
    g_field_key = key;
    arcade_commentary_set_field_native(ids, fem, n);
}

// What a man has in his hands (comm::Held): the game's object kind, or what the object was made to look like.
int held_by(const nm::view::WrestlerView& w) {
    const s32 obj = static_cast<s32>(w.ladder());
    if (obj < 0) return HELD_OTHER;
    if (const char* id = native::weapons_slot_entry_id(obj)) {
        static constexpr struct { const char* part; int held; } kLooks[] = {
            { "guitar", HELD_GUITAR }, { "goblet", HELD_GOBLET }, { "boombox", HELD_BOOMBOX }, { "broom", HELD_BROOM },
            { "cane", HELD_CANE }, { "hockey", HELD_HOCKEY }, { "shovel", HELD_SHOVEL }, { "mallet", HELD_OTHER },
        };
        for (const auto& k : kLooks) if (std::strstr(id, k.part) != nullptr) return k.held;
    }
    static constexpr int kKinds[] = {
        HELD_BAT, HELD_SLEDGEHAMMER, HELD_NIGHTSTICK, HELD_BARBED, HELD_2X4, HELD_KENDO, HELD_POOLCUE, HELD_MICROPHONE,
        HELD_HEAD, HELD_BOTTLE, HELD_ROSES, HELD_CHAIR, HELD_TABLE, HELD_CHEESE, HELD_BELT, HELD_FOAM, HELD_FOAM,
        HELD_STOPSIGN, HELD_TRASHCAN, HELD_STEPS, HELD_CAN, HELD_BOOK, HELD_BRIEFCASE, HELD_BELL, HELD_EXTINGUISHER,
        HELD_LADDER,
    };
    const s32 kind = static_cast<s32>(nm::view::MatchObjectView(nm::addr::match_objects)[obj].kind());
    return (kind >= 0 && kind < static_cast<s32>(sizeof(kKinds) / sizeof(kKinds[0]))) ? kKinds[kind] : HELD_OTHER;
}

// Forwards a high-impact moment to the dynamic crowd excitement controller (even if commentary audio is off).
void crowd_moment(int ev, int arg) {
    if (wwe13_cheer::Cheer* c = arcade_view_cheer()) {
        const char* tag = nullptr;
        switch (ev) {
        case EV_MATCH_START:  c->match_start(); tag = "match_start"; break;
        case EV_FINISHER:     c->finisher(); tag = "finisher"; break;
        case EV_BIG_MOVE:     c->big_move(); tag = "big_move"; break;
        case EV_AERIAL:       c->aerial(); tag = "aerial"; break;
        case EV_TOP_ROPE:     c->top_rope(); tag = "top_rope"; break;
        case EV_WEAPON_HIT:   c->weapon_hit(arg >= 12); tag = "weapon_hit"; break;
        case EV_TABLE:        c->table_break(); tag = "table_break"; break;
        case EV_HIAC_WALL_BREAK:
        case EV_HIAC_THROW_OFF:
        case EV_HIAC_ROOF_BREAK:
        case EV_HIAC_ROOF_DIVE:
                              c->table_break(); tag = "hiac_spot"; break;
        case EV_COMEBACK:     c->comeback(); tag = "comeback"; break;
        case EV_REVERSAL:     c->reversal(); tag = "reversal"; break;
        case EV_TAUNT:        c->taunt(); tag = "taunt"; break;
        case EV_COUNT:        if (arg == 2) { c->pin_two(); tag = "pin_two"; } break;
        case EV_KICKOUT_2:    c->near_fall(); tag = "kickout_2"; break;
        case EV_ROPE_BREAK:   c->rope_break(); tag = "rope_break"; break;
        case EV_RUMBLE_ENTRY: c->run_in(); tag = "run_in"; break;
        case EV_RUN_IN:       // (the crowd may have seen him already as his slot was filled)
            if (g_frames_in - g_run_in_pop_at >= 120) { c->run_in(); tag = "run_in"; }
            break;
        case EV_PINNED_OUT:
        case EV_ELIMINATION:  c->elimination(); tag = "elimination"; break;
        case EV_FALL_AHEAD:
        case EV_FALL_TIED:    c->near_fall(); tag = "fall"; break;
        case EV_PINFALL:
        case EV_TAP_OUT:
        case EV_DQ:
        case EV_COUNT_OUT:
        case EV_DOUBLE_COUNT_OUT:
        case EV_DRAW:
        case EV_WIN:          c->end(true); tag = "win"; break;
        default: break;
        }
        if (tag && g_crowd_qa) {
            std::fprintf(stderr, "[crowd] comm %d %s arg=%d heat=%.1f tier=%d\n",
                         c->clock(), tag, arg, c->heat(), c->heat_tier());
        }
    }
}

// Whether a man in this state is in the corner.
bool in_corner(s32 state) {
    return state == ST_CORNER_SEATED || state == static_cast<s32>(nm::consts::WrestlerStateId::kTurnbuckle);
}

// Sends an event to the commentators for slots a and b, translated to their wrestler ids. cue: comm::CueBit, what is
// true of this event only. Returns the line said, or -1.
int call(int ev, int a, int b, int arg, u16 move, u32 cue) {
    if (g_comm_audio == 0) return -1;
    const int fa = (a >= 0 && a < g_n_slots) ? g_sn[a].id : -1;
    const int fb = (b >= 0 && b < g_n_slots) ? g_sn[b].id : -1;
    // he or she: the one it is about; if that is not known, the other one, or whoever is in the match
    int who = fa >= 0 ? fa : fb;
    for (int s = 0; s < g_n_slots && who < 0; s++) if (g_sn[s].id >= 0 && role_of(s) == Role::kCompetitor) who = g_sn[s].id;
    const u32 m = (move == 0xFFFFu) ? 0xFFFFu : static_cast<u32>(move / 10u);
    const int packed = static_cast<int>((static_cast<u32>(arg) & 0xFFu) |
                                        ((who >= 0 && is_female(static_cast<s16>(who))) ? 0x100u : 0u) |
                                        ((cue & 0x7Fu) << 9) |
                                        (m << 16));
    return arcade_commentary_event_native(ev, fa, fb, packed);
}

// Sends a commentary event for slots a and b and lets the crowd react to it.
int say_move(int ev, int a, int b, int arg, u16 move, u32 cue = CUE_NONE) {
    crowd_moment(ev, arg);
    return call(ev, a, b, arg, move, cue);
}

// Sends a commentary event that carries no move number.
inline int say(int ev, int a, int b, int arg) { return say_move(ev, a, b, arg, 0xFFFFu); }

// How the guest referee counted the cover that has just ended (comm::CueBit).
u32 count_cue() {
    if ((g_mode & MODE_GUESTREF) == 0u) return CUE_NONE;
    const s32 first = g_pin_max >= 1 ? g_count_at[1] : g_frames_in;
    if (first - g_pin_at >= REF_LATE_START) return CUE_SLOW;
    if (g_pin_max < 2) return CUE_NONE;
    const s32 gap = g_count_at[2] - g_count_at[1];
    return gap >= REF_SLOW_GAP ? CUE_SLOW : gap <= REF_FAST_GAP ? CUE_FAST : CUE_NONE;
}

// True when a wrestler state is neither standing, idle, down nor one of the passive states (0x2D,
// 0x30, 0x31), i.e. he is doing something.
inline bool attacking(s32 st) {
    return st != ST_STAND && st != 0 && st != 0x30 && st != 0x2D && st != ST_DOWN && st != 0x31;
}

// Works out who is hurting slot v: prefers a present wrestler targeting v who is mid-action, then
// anyone targeting v, and in a two-slot match simply the other slot. Returns -1 if unknown.
int who_hurt(int v) {
    int best = -1;
    for (int s = 0; s < g_n_slots; s++) {
        if (s == v || g_sn[s].id < 0 || g_sn[s].gone) continue;
        const nm::view::WrestlerView w = wrestler_of(s);
        const bool after = static_cast<s32>(w.target_slot()) == v;
        if (after && attacking(static_cast<s32>(w.state()))) return s;
        if (after && best < 0) best = s;
    }
    if (best < 0 && g_n_slots == 2) best = v ^ 1;
    return best;
}

// Commentary class of a move from the kCommMoveClass table (indexed by move / 10); MC_NONE for no move
// or an out-of-table one.
inline int move_class(u16 m) {
    return (m == 0xFFFFu || m / 10u >= COMM_MOVES_N) ? MC_NONE : static_cast<int>(kCommMoveClass[m / 10u]);
}

// Closes the open damage burst on slot v and calls it: picks the event (finisher, submission, aerial,
// reversal, outside hit, big move, big strike, grapple or plain strike) from the move class, damage
// and attacker state, then updates the dealt/took tallies that drive comeback and domination calls.
void hit_done(int v) {
    Seen* x = &g_sn[v];
    x->open = 0;
    const int a = x->by;
    const int d = x->dmg;
    const int c = x->cls;
    if (a < 0) return;
    const bool special = g_sn[a].special != 0u;
    // Choose the event from the move class, total damage and where the two wrestlers are.
    int ev;
    if (c == MC_FINISHER || (special && d >= 18 && (c == MC_BIG_MOVE || c == MC_SUBMISSION || c == MC_AERIAL || c == MC_DROP))) {
        ev = EV_FINISHER;
    } else if (c == MC_SUBMISSION) {
        ev = EV_SUBMISSION;
    } else if (c == MC_AERIAL) {
        ev = EV_AERIAL;
    } else if (c == MC_REVERSAL) {
        ev = EV_REVERSAL;
    } else if (g_sn[v].outside || g_sn[a].outside || c == MC_OUTSIDE) {
        ev = (d >= 5) ? EV_OUTSIDE_HIT : EV_STRIKE;
    } else if (c == MC_BIG_MOVE || d >= 14) {
        ev = EV_BIG_MOVE;
    } else if (c == MC_STRIKE_BIG || c == MC_DROP) {
        ev = EV_STRIKE_BIG;
    } else if (c == MC_GRAPPLE) {
        ev = (d >= 8) ? EV_BIG_MOVE : EV_GRAPPLE;
    } else {
        ev = EV_STRIKE;
    }
    // An attacker who was up top lands his move: call it as an aerial unless it was a finisher.
    if (g_sn[a].aerial_wait > 0) {
        g_sn[a].aerial_hit = 1;
        g_sn[a].aerial_wait = 0;
        if (c != MC_FINISHER) ev = EV_AERIAL;
    } else if (ev != EV_FINISHER && g_sn[a].weapon_recent > 0u) {
        ev = EV_WEAPON_HIT;
    }
    // Hell in a Cell rooftop brawling: surface dedicated HIAC roof-fight calls alongside standard combat.
    if (native::hiac_is_active() && ev != EV_FINISHER &&
        (native::hiac_slot_is_on_roof(a) || native::hiac_slot_is_on_roof(v)) &&
        (ev == EV_BIG_MOVE || ev == EV_STRIKE_BIG || ev == EV_GRAPPLE || ev == EV_OUTSIDE_HIT)) {
        say(EV_HIAC_ROOF_FIGHT, a, v, d > 255 ? 255 : d);
    }
    // The first thing the one who ran in does.
    if (g_sn[a].ran_in_hit == 0u && role_of(a) == Role::kRunIn) {
        g_sn[a].ran_in_hit = 1;
        say(EV_RUN_IN_ATTACK, a, v, 0);
    }
    // Where it happened: on the arena floor, or to a man in the corner; and whether it put him down hard.
    u32 cue = CUE_NONE;
    if (g_sn[v].outside != 0u && (g_mode & MODE_BACKSTAGE) == 0u) cue |= CUE_FLOOR;
    if (in_corner(x->state)) cue |= CUE_CORNER;
    if (c == MC_BIG_MOVE || c == MC_FINISHER || c == MC_AERIAL || c == MC_DROP || c == MC_OUTSIDE) cue |= CUE_SLAM;
    // Avoid firing duplicate delayed crowd pop if we already fired it instantaneously on the impact frame.
    const bool already_popped = (x->crowd_popped >= 2u) || (x->crowd_popped == 1u && ev != EV_FINISHER);
    if (!already_popped) crowd_moment(ev, d > 255 ? 255 : d);
    // (a weapon shot's lines ask what it was done with, the others' how hard it was)
    call(ev, a, v, ev == EV_WEAPON_HIT ? g_sn[a].weapon : (d > 255 ? 255 : d), x->move, cue);
    x->crowd_popped = 0u;
    if (ev == EV_SUBMISSION) g_last_sub_frames = g_frames_in;

    // Running totals; three answering hits soon after a beating is a comeback, lopsided totals are
    // domination.
    Seen* A = &g_sn[a];
    A->dealt = static_cast<s16>(A->dealt + d);
    A->all_dealt += d;
    x->all_took += d;
    x->took = static_cast<s16>(x->took + d);
    x->hits_back = 0;
    const s32 now = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::vi_count())) - g_vi_start);
    if (x->took >= 30 && x->dealt <= 4) x->beaten_at = now;
    if (now - A->beaten_at < 1200 && ++A->hits_back >= 3) {
        say(EV_COMEBACK, a, v, 0);
        A->beaten_at = -100000;
        A->hits_back = 0;
    } else if (A->dealt >= 30 && A->took <= 4 && now - A->dom_at > 900) {
        say(EV_DOMINATE, a, v, 0);
        A->dom_at = now;
    }
    // After a strike, watch briefly for the victim going down.
    x->down_wait = (ev == EV_STRIKE || ev == EV_STRIKE_BIG) ? 40 : 0;
}

// The partner of slot v who ran in within the last seconds to break up a pin (what 1) or a hold (2); -1 none.
int find_saver(int v, int what) {
    for (int s = 0; s < g_n_slots; s++) {
        if (s != v && g_sn[s].saving == what && g_frames_in - g_sn[s].save_at < 120 && same_side(s, v)) return s;
    }
    return -1;
}

// Calls what slot s starts to do, as his state changes to st: tie-ups, tags, saves, run-ins, cage and ladder spots.
void state_started(int s, Seen* x, const nm::view::WrestlerView& w, s32 st) {
    const s32 t0 = static_cast<s32>(w.target_slot());
    const int t = (t0 >= 0 && t0 < g_n_slots && t0 != s) ? static_cast<int>(t0) : -1;
    switch (st) {
    case ST_TIE_UP:
        say(EV_LOCKUP, s, t, 0);
        break;
    case ST_HELD:
        x->hold_at = g_frames_in;
        x->hold_breaks = 0;
        x->holder = static_cast<s8>(t);
        break;
    case ST_TAGGING_OUT: {
        if ((g_mode & MODE_TAG) == 0u || (g_mode & MODE_TORNADO) != 0u) break;
        const s32 p0 = static_cast<s32>(w.partner_slot_c());
        const int p = (p0 >= 0 && p0 < g_n_slots && p0 != s) ? static_cast<int>(p0) : -1;
        if (!(x->danger != 0u && (g_frames_in & 1) != 0 && say(EV_PARTNER_HURT, p, s, 0) >= 0)) say(EV_TAG, s, p, 0);
        break;
    }
    case ST_REACH_FOR_TAG:
        if ((g_mode & MODE_TAG) != 0u && (g_mode & MODE_TORNADO) == 0u) say(EV_TAG_CALL, s, -1, 0);
        break;
    case ST_PARTNER_SAVE:
        x->saving = static_cast<s32>(nm::pin_count_man()) >= 0 ? 1 : 2;
        x->save_at = g_frames_in;
        break;
    case static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn):
        if (role_of(s) == Role::kRunIn) say(EV_RUN_IN, s, t, 0);
        break;
    case ST_WALL_CRASH:
        if ((g_mode & (MODE_CAGE | MODE_HIAC)) != 0u) say(EV_CAGE, who_hurt(s), s, 0);
        else if (x->outside != 0u && (g_mode & MODE_BACKSTAGE) == 0u) say_move(EV_OUTSIDE_HIT, who_hurt(s), s, 0, 0xFFFFu, CUE_WALL);
        break;
    case ST_CAGE_WHIPPED:    say(EV_CAGE, who_hurt(s), s, 0); break;
    case ST_CAGE_CLIMB:      say(EV_CAGE_CLIMB, s, t, 0); break;
    case ST_CAGE_TOP:        say(EV_CAGE_TOP, s, t, 0); break;
    case ST_CAGE_OUT:        say(EV_CAGE_OUT, s, t, 0); break;
    case ST_CAGE_PULLED_OFF: say(EV_CAGE_PULLED, s, t, 0); break;
    case ST_CAGE_DIVE:       say(EV_CAGE_DIVE, s, t, 0); break;
    case ST_LADDER_MOUNT:    say(EV_LADDER_CLIMB, s, t, 0); break;
    case ST_LADDER_TO_TOP:   say(EV_LADDER_TOP, s, t, 0); break;
    case ST_LADDER_GRAB:
    case ST_LADDER_STRIKE:   say(EV_LADDER, s, t, 0); break;
    case ST_LADDER_FALL_A:
    case ST_LADDER_FALL_B:
    case ST_LADDER_FALL_C:   say(EV_LADDER_FALL, s, t, 0); break;
    case ST_LADDER_DIVE:     say(EV_LADDER_DIVE, s, t, 0); break;
    default: break;
    }
}

// Watches the hold slot s is in, and calls how it ended once it is clear that it was not a tap-out or a rope break:
// a partner broke it up, or he got out himself. A hold simply let go is not called.
void watch_hold(int s, Seen* x, const nm::view::WrestlerView& w, s32 st) {
    if (st == ST_HELD) x->hold_breaks = static_cast<u16>(x->hold_breaks | static_cast<u16>(w.break_flags()));
    if (x->state == ST_HELD && st != ST_HELD && x->hold_at >= 0) {
        if (g_frames_in - x->hold_at >= HOLD_MIN_FRAMES) x->escape_wait = 12;
        x->hold_at = -1;
    }
    if (x->escape_wait <= 0 || --x->escape_wait != 0) return;
    if (static_cast<s16>(nm::result_up()) != 0 || g_frames_in - g_rope_at < 90 || g_frames_in - g_fall_at < 90) return;
    const int saver = find_saver(s, 2);
    if (saver >= 0) {
        g_sn[saver].saving = 0;
        say(EV_SAVE_HOLD, saver, s, 0);
    } else if ((x->hold_breaks & 1u) == 0u) {
        say(EV_ESCAPE, s, x->holder, 0);
    }
}

// Iron Man: calls each fall by what it does to the score.
void watch_falls() {
    int scorer = -1;
    s32 now[4];
    for (int s = 0; s < 4; s++) {
        now[s] = nm::ptr<s32>(nm::addr::slot_falls)[s];
        if (now[s] > g_falls[s]) scorer = s;
        g_falls[s] = now[s];
    }
    if (scorer < 0 || scorer >= g_n_slots) return;
    g_fall_at = g_frames_in;
    if (static_cast<s16>(nm::result_up()) != 0) return;
    // his side's falls against the best of the others'
    const bool teams = (g_mode & (MODE_TAG | MODE_HANDICAP)) != 0u;
    s32 mine = 0, theirs = 0;
    for (int s = 0; s < 4 && s < g_n_slots; s++) {
        if (role_of(s) != Role::kCompetitor) continue;
        if (s == scorer || (teams && same_side(s, scorer))) mine += now[s];
        else if (teams) theirs += now[s];
        else if (now[s] > theirs) theirs = now[s];
    }
    if (mine > theirs) say(EV_FALL_AHEAD, scorer, g_fall_slot, 0);
    else if (mine == theirs) say(EV_FALL_TIED, scorer, g_fall_slot, 0);
}

// The clock, the count on the men outside, the announce tables and whoever is at ringside.
void watch_surroundings(u32 vi) {
    const int minute = static_cast<int>(static_cast<s32>(nm::match_minutes()));
    if (minute != g_last_minute) {
        g_last_minute = minute;
        const s32 limit = static_cast<s32>(static_cast<s8>(nm::time_limit()));
        if (limit > 0 && minute > 0) {
            const int left = static_cast<int>(nm::ptr<s8>(nm::addr::match_time_limit_minutes)[limit]) - minute;
            if (left > 0 && left <= 10) say(EV_TIME_LEFT, -1, -1, left);
        }
    }
    const int count = static_cast<s8>(nm::count_out_kind()) != 0 ? static_cast<int>(static_cast<s16>(nm::count_out_number())) : 0;
    if (count >= COUNTOUT_NEAR && g_last_countout < COUNTOUT_NEAR) {
        for (int s = 0; s < g_n_slots; s++) {
            if (g_sn[s].outside != 0u && g_sn[s].gone == 0u && role_of(s) == Role::kCompetitor) {
                say(EV_COUNTOUT_NEAR, s, -1, count);
                break;
            }
        }
    }
    g_last_countout = count;

    const bool ring = static_cast<s32>(nm::match_area()) < nm::consts::Area::kFirstBackstageArea;
    const int tables = ring ? (((nm::backstage_intact_bits() & 4u) != 0u ? 1 : 0) | (native::table2_is_intact() ? 2 : 0)) : 0;
    if (ring && (g_tables & ~tables) != 0 && g_frames_in > 30 && g_frames_in - g_table_at > 60) say(EV_TABLE, -1, -1, 0);
    g_tables = tables;

    if (g_manager_said == 0 && vi - g_bell_vi > 480u) {
        g_manager_said = 1;
        for (int s = 0; s < g_n_slots; s++) {
            if (role_of(s) == Role::kManager) { say(EV_MANAGER, s, -1, 0); break; }
        }
    }
}

// The match is over: calls how it ended -- by its finish code, not by what was going on last -- and works out what is
// to be said about the title afterwards.
void call_result() {
    const u32 r = static_cast<u32>(static_cast<s32>(nm::match_result_bits()));
    const u32 rw = static_cast<u32>(static_cast<s32>(nm::rw_wide_winner_bits()));
    int win = -1, lose = -1;
    bool champion_won = false, champion_in = false;
    for (int s = 0; s < g_n_slots && s < 32; s++) {
        const bool won = (s < nm::consts::Slots::kFirstWideSlot)
            ? ((r & (1u << s)) != 0u)
            : ((rw & (1u << (s - nm::consts::Slots::kFirstWideSlot))) != 0u);
        const bool lost = s < nm::consts::Slots::kFirstWideSlot && (r & (nm::consts::MatchResultBits::kLoserSlot0 << s)) != 0u;
        if (won && win < 0) win = s;
        if (lost && lose < 0) lose = s;
        if (role_of(s) == Role::kCompetitor && is_champion(s)) {
            champion_in = true;
            g_title_slot = s;
            if (won) champion_won = true;
        }
    }
    // in a team match: the one who got the fall, on the one who took it
    if (g_fall_slot >= 0 && g_frames_in - g_fall_at < 120) {
        lose = g_fall_slot;
        const int by = who_hurt(lose);
        if (by >= 0 && by < nm::consts::Slots::kFirstWideSlot && (r & (1u << by)) != 0u) win = by;
    }
    g_win_slot = win;

    int ev;
    if (win < 0) ev = (r & RES_DOUBLE_COUNT_OUT) != 0u ? EV_DOUBLE_COUNT_OUT : EV_DRAW;
    else if ((g_mode & (MODE_RUMBLE | MODE_IRONMAN)) != 0u) ev = EV_WIN;
    else if ((r & RES_DQ) != 0u) ev = EV_DQ;
    else if ((r & RES_COUNT_OUT) != 0u) ev = EV_COUNT_OUT;
    else if ((r & RES_PINFALL) != 0u) ev = EV_PINFALL;
    else if ((r & RES_SUBMISSION) != 0u) ev = EV_TAP_OUT;
    else ev = EV_WIN;
    if (ev == EV_DQ) say(ev, lose, win, 0);          // (about the one disqualified)
    else say(ev, win, lose, ev == EV_PINFALL ? 3 : 0);

    // The title: it does not change hands on a disqualification, a count-out or a draw.
    if (g_title >= 0) {
        const bool clean = win >= 0 && ev != EV_DQ && ev != EV_COUNT_OUT;
        if (champion_in && (champion_won || !clean)) {
            g_title_call = EV_TITLE_KEPT;
        } else if (clean) {
            g_title_call = EV_TITLE_WON;
            g_title_slot = win;
        }
    }
}

// After the result: the title, then good night, each when nobody is talking. In the arena while the men are still there,
// and as the show leaves it for what was not said by then (g_closing).
void after_result(u32 vi) {
    const u32 since = vi - g_result_vi, quiet = vi - g_talk_vi;
    if (g_title_call != 0) {
        if (since > 45u && quiet > 15u) {
            say(g_title_call, g_title_slot, -1, 0);
            g_title_call = 0;
            g_talk_vi = vi;
        }
    } else if (g_signed_off == 0 && since > 90u && quiet > 30u) {
        // (half a second after the call of the finish: the arena may be left five seconds after it, and a line begun is let end)
        g_signed_off = 1;
        // (a one-sided match: the winner did damage worth the name and took next to none)
        const Seen* w = (g_win_slot >= 0 && g_win_slot < g_n_slots) ? &g_sn[g_win_slot] : nullptr;
        const bool one_sided = w != nullptr && w->all_dealt >= 60 && w->all_took * 6 <= w->all_dealt;
        say_move(EV_SIGN_OFF, g_win_slot, -1, g_place, 0xFFFFu, one_sided ? CUE_ONE_SIDED : CUE_NONE);
    }
}

// Per-frame commentary observer. Announces entrances on the entrance screen, resets at match start,
// then watches every slot for new moves, damage, specials, ring-outs, eliminations, pins, rope breaks
// and the final result. dbg_on gates all speech, arena_cur guards the venue line and rr_num_offset
// shifts Rumble entry numbers.
void commentary_frame_impl(int dbg_on, int arena_cur, int rr_num_offset) {
    g_comm_audio = dbg_on;
    // Entrance screen (screen 42): sync arena booth first, then announce the wrestler on step 5 or 11.
    const s32 step = (static_cast<s16>(nm::menu_screen()) == static_cast<s16>(nm::consts::MenuScreenId::kEntrance))
                         ? static_cast<s32>(nm::front_end_sequence())
                         : -1;
    if (step != g_last_step && (step == 5 || step == 11) && dbg_on != 0) {
        const char* atag = arcade_choice_comm_tag_native(arena_cur);
        const u32 bmask = native::comm_resolve_booth_for_arena(arena_cur, atag);
        if (bmask != g_last_booth_mask) {
            g_last_booth_mask = bmask;
            arcade_commentary_set_booth_native(bmask);
            std::fprintf(stderr, "[commentary] booth resolved: arena_choice=%d tag='%s' mask=0x%02X (JR=%d King=%d Cole=%d Tony=%d Bobby=%d)\n",
                         arena_cur, atag ? atag : "", unsigned(bmask),
                         int((bmask & 1u) != 0u), int((bmask & 2u) != 0u), int((bmask & 4u) != 0u),
                         int((bmask & 8u) != 0u), int((bmask & 16u) != 0u));
        }
        // only the arena is known here: nothing of the match before it holds any more
        g_closing = 0;
        arcade_commentary_leave_native();
        arcade_commentary_set_context_native(MODE_NONE, atag, "", -1, -1);
        const s32 id = static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_superstars)[step == 5 ? 0 : 1]);
        if (id > 0) {
            arcade_commentary_event_native(EV_ENTRANCE, id, -1,
                static_cast<int>(0xFFFF0000u | (is_female(static_cast<s16>(id)) ? 0x100u : 0u)));
        }
    }
    g_last_step = step;

    // Outside a match: tick the commentator, and on leaving one let the last line end (result was called) or
    // reset. Support both regular matches (-2) and quickmatch/demo matches (-6) so crowd events fire
    // in every match mode; gate commentary speech on mode -2 + dbg_on.
    const s32 fem = static_cast<s32>(nm::front_end_mode());
    const bool in_match = (fem == -2 || fem == -6) &&
                          static_cast<u16>(nm::match_frames()) != 0xFFFFu;
    if (fem != -2) g_comm_audio = 0;
    const u32 vi_now = static_cast<u32>(static_cast<s32>(nm::vi_count()));
    if (arcade_commentary_tick_native(in_match && g_started != 0 && g_result_said == 0) != 0) g_talk_vi = vi_now;
    if (!in_match) {
        if (g_was_match != 0) {
            // (a match nobody called, a demo's, has no closing words either)
            if (g_result_said != 0 && g_match_called != 0 && g_signed_off == 0) g_closing = 1;
            else if (g_result_said != 0) arcade_commentary_leave_native();
            else arcade_commentary_reset_native();
            g_was_match = 0;
        }
        if (g_closing != 0) {
            g_comm_audio = dbg_on;
            after_result(vi_now);
            if (g_signed_off != 0 || dbg_on == 0) {
                g_closing = 0;
                arcade_commentary_leave_native();
            }
        }
        return;
    }
    g_match_called = fem == -2 ? 1 : 0;

    g_n_slots = nm_slots();
    // First frame of a new match: clear all tracking state.
    if (g_was_match == 0) {
        g_was_match = 1;
        g_closing = 0;
        g_started = 0;
        g_bell_said = 0;
        g_result_said = 0;
        g_win_slot = -1;
        g_pin_slot = -1;
        g_pin_max = 0;
        g_frames_in = 0;
        g_last_msg = 0;
        g_last_sub_frames = -1000;
        arcade_commentary_reset_native();
        for (int s = 0; s < SLOTS_CAP; s++) {
            g_sn[s].id = -1;
            g_sn[s].open = 0;
            g_sn[s].down_wait = 0;
            g_sn[s].weapon_recent = 0;
            g_sn[s].held_weapon = 0;
            g_sn[s].blood = 0;
            g_sn[s].clear_watch();
            g_rr_walk[s] = 0;
        }
        g_mode = 0u;
        g_referee = -1;
        g_title = -100;
        g_field_key = 0u;
        g_fall_slot = -1;
        g_fall_at = g_rope_at = g_run_in_pop_at = g_table_at = -1000;
        g_falls[0] = g_falls[1] = g_falls[2] = g_falls[3] = 0;
        g_last_minute = -1;
        g_last_countout = 0;
        g_manager_said = 0;
        g_tables = 0;
        g_result_wait = 0;
        g_title_call = 0;
        g_title_slot = -1;
        g_signed_off = 0;
        g_last_mode_mask = 0xFFFFFFFFu;
        g_last_booth_mask = 0xFFFFFFFFu;
        g_last_arena_cur = -999;
        g_tired_at = 0;
        g_vi_start = g_vi_fade = static_cast<u32>(static_cast<s32>(nm::vi_count()));
    }

    g_frames_in++;
    const u32 mflags = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    const u32 mrules = static_cast<u32>(static_cast<s32>(nm::match_rules()));

    // Keep Director's @mode bitmask, @arena tag, belt and field synced with live match state.
    if (g_referee < 0) g_referee = find_referee(mflags);
    {
        const u32 mm = match_mode(mflags, mrules);
        g_mode = mm;
        const char* atag = arcade_choice_comm_tag_native(arena_cur);
        if (mm != g_last_mode_mask || arena_cur != g_last_arena_cur) {
            g_last_mode_mask = mm;
            g_last_arena_cur = arena_cur;
            arcade_commentary_set_context_native(mm, atag, g_belt, g_champ[0], g_champ[1]);
            std::fprintf(stderr, "[commentary] match: mode=0x%06X flags=0x%08X rules=0x%08X type=0x%05X slots=%d referee=%d title=%d belt='%s' tag='%s'\n",
                         unsigned(mm), unsigned(mflags), unsigned(mrules), unsigned(static_cast<s32>(nm::match_type())),
                         g_n_slots, g_referee, int(g_title), g_belt, atag ? atag : "");
        }
        sync_field();
        const u32 bmask = native::comm_resolve_booth_for_arena(arena_cur, atag);
        if (bmask != g_last_booth_mask) {
            g_last_booth_mask = bmask;
            arcade_commentary_set_booth_native(bmask);
            std::fprintf(stderr, "[commentary] booth resolved: arena_choice=%d tag='%s' mask=0x%02X (JR=%d King=%d Cole=%d Tony=%d Bobby=%d)\n",
                         arena_cur, atag ? atag : "", unsigned(bmask),
                         int((bmask & 1u) != 0u), int((bmask & 2u) != 0u), int((bmask & 4u) != 0u),
                         int((bmask & 8u) != 0u), int((bmask & 16u) != 0u));
        }
    }
    // Slot refresh: a changed wrestler id means a new man in the slot, so re-seed his tracking record;
    // in a Rumble also call his entry number and entrance.
    for (int s = 0; s < g_n_slots; s++) {
        const nm::view::WrestlerView w = wrestler_of(s);
        const s16 id = static_cast<s16>(w.superstar_s());
        if (id != g_sn[s].id) {
            g_sn[s].id = id;
            g_sn[s].hp = static_cast<s16>(w.stamina());
            g_sn[s].state = static_cast<s32>(w.state());
            g_sn[s].special = (static_cast<u8>(w.meter_flags()) & nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04) != 0u ? 1 : 0;
            g_sn[s].outside = (static_cast<u16>(w.match_flags()) & W_FLAG_OUTSIDE) != 0u ? 1 : 0;
            g_sn[s].gone = (static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) != 0u ? 1 : 0;
            g_sn[s].open = 0;
            g_sn[s].down_wait = 0;
            g_sn[s].danger = (static_cast<u8>(w.meter_flags()) & W_METER_DANGER) != 0u ? 1 : 0;
            g_sn[s].blood = (static_cast<u8>(w.look_bits()) & 0x02u) != 0u ? 1u : 0u;
            g_sn[s].held_weapon = ((static_cast<u32>(w.held_flags()) & 1u) != 0u) ? 1u : 0u;
            g_sn[s].last_move = static_cast<u16>(static_cast<s16>(w.move()));
            g_sn[s].move_at = -1000;
            g_sn[s].aerial_wait = 0;
            g_sn[s].dealt = g_sn[s].took = 0;
            g_sn[s].all_dealt = g_sn[s].all_took = 0;
            g_sn[s].beaten_at = g_sn[s].dom_at = -100000;
            g_sn[s].hits_back = 0;
            g_sn[s].clear_watch();
            if (id >= 0 && g_started != 0 && (mflags & nm::consts::MatchFlags::kEntrantRotation) != 0u) {
                const int li = static_cast<int>(static_cast<u8>(w.rumble_index()));
                if ((g_mode & MODE_RUMBLE) != 0u && li >= 2 && li < 128 && (g_rr_said[li >> 5] & (1u << (li & 31))) == 0u) {
                    g_rr_said[li >> 5] |= 1u << (li & 31);
                    const int num = li + 1 + rr_num_offset;
                    say(EV_RUMBLE_ENTRY, -1, -1, (num > 0 && num < 100) ? num : 0);
                    g_rr_walk[s] = 1;
                }
                if (g_rr_walk[s] != 0u && id == static_cast<s16>(static_cast<u16>(w.rumble_entrant()))) {
                    g_rr_walk[s] = 0;
                    if (wwe13_cheer::Cheer* c = arcade_view_cheer()) c->run_in();
                    if (dbg_on != 0) {
                        arcade_commentary_event_native(EV_ENTRANCE, id, -1,
                            static_cast<int>(0xFFFF0000u | (is_female(id) ? 0x100u : 0u)));
                    }
                }
            } else {
                if (id >= 0 && g_started != 0 && g_frames_in > 60) {
                    if (wwe13_cheer::Cheer* c = arcade_view_cheer()) {
                        c->run_in();
                        g_run_in_pop_at = g_frames_in;
                        if (g_crowd_qa) {
                            std::fprintf(stderr, "[crowd] comm %d run_in_slot slot=%d heat=%.1f tier=%d\n",
                                         c->clock(), s, c->heat(), c->heat_tier());
                        }
                    }
                }
                g_rr_walk[s] = 0;
            }
        }
    }

    // Wait for the match clock to get going, then call the opening bell with venue and Rumble flag.
    const u16 mf = static_cast<u16>(nm::match_frames());
    if (g_started == 0) {
        if (mf <= 8u) return;
        g_started = 1;
    }
    if (g_bell_said == 0 && mf > 20u) {
        g_bell_said = 1;
        const u8 venue = static_cast<u8>(nm::match_venue());
        g_place = ((venue < static_cast<u8>(nm::consts::Area::kFirstBackstageArea) &&
                    arena_cur < nm::consts::Area::kFirstBackstageArea) ? static_cast<int>(venue) + 1 : 0) |
                  ((g_mode & MODE_RUMBLE) != 0u ? 0x80 : 0);
        g_rr_said[0] = 3u;
        g_rr_said[1] = g_rr_said[2] = g_rr_said[3] = 0u;
        g_bell_vi = vi_now;
        // the opening may be about any one of them, not only the first
        int men[SLOTS_CAP];
        int n = 0;
        for (int s = 0; s < g_n_slots; s++) if (role_of(s) == Role::kCompetitor) men[n++] = s;
        const int first = n > 0 ? static_cast<int>(vi_now % static_cast<u32>(n)) : 0;
        say(EV_MATCH_START, n > 0 ? men[first] : 0, n > 1 ? men[(first + 1) % n] : 1, g_place);
    }

    if (g_result_said != 0) {
        after_result(vi_now);
        return;
    }

    // Once a second fade the dealt/took tallies; in a long, quiet one-on-one match say they are
    // tiring.
    const u32 vi = vi_now;
    if (vi - g_vi_fade >= 60u) {
        g_vi_fade = vi;
        for (int s = 0; s < g_n_slots; s++) {
            g_sn[s].dealt = static_cast<s16>(g_sn[s].dealt * 15 / 16);
            g_sn[s].took = static_cast<s16>(g_sn[s].took * 15 / 16);
        }
    }
    if (static_cast<s32>(vi - g_vi_start) > 18000 && g_tired_at == 0 && (g_mode & MODE_SINGLES) != 0u) {
        bool quiet = true;
        for (int s = 0; s < g_n_slots; s++) {
            if (g_sn[s].open != 0u || g_sn[s].took > 8) quiet = false;
        }
        if (quiet || static_cast<s32>(vi - g_vi_start) > 19800) {
            g_tired_at = static_cast<s32>(vi - g_vi_start);
            if (quiet) say(EV_TIRED, 0, 1, 0);
        }
    }

    // Per-wrestler watch: new move, missed aerial, elimination, special/danger, in and out of the
    // ring, damage bursts and knockdowns.
    for (int s = 0; s < g_n_slots; s++) {
        Seen* x = &g_sn[s];
        if (x->id < 0) continue;
        const nm::view::WrestlerView w = wrestler_of(s);
        const s32 st = static_cast<s32>(w.state());
        const s16 hp = static_cast<s16>(w.stamina());
        const int special = (static_cast<u8>(w.meter_flags()) & nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04) != 0u ? 1 : 0;
        const int outside = (static_cast<u16>(w.match_flags()) & W_FLAG_OUTSIDE) != 0u ? 1 : 0;
        const int gone = (static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) != 0u ? 1 : 0;
        const u16 mv = static_cast<u16>(static_cast<s16>(w.move()));
        // (a manager, the guest referee and the lumberjacks are not called for being where they are)
        const Role role = role_of(s);
        // (nor is anyone for what he already was when the bell rang: until then it is only noted)
        const bool rung = g_bell_said != 0 && vi_now != g_bell_vi;
        const bool in_it = rung && (role == Role::kCompetitor || role == Role::kRunIn);
        const u8 has_weap = ((static_cast<u32>(w.held_flags()) & 1u) != 0u) ? 1u : 0u;
        if (has_weap != 0u) {
            x->weapon = held_by(w);
            if (x->held_weapon == 0u && in_it) say(EV_WEAPON, s, -1, x->weapon);
            x->weapon_recent = 35u;
        } else if (x->weapon_recent > 0u) {
            x->weapon_recent--;
        }
        x->held_weapon = has_weap;
        // Read the engine's authoritative bleeding flag (Wrestler::look_bits bit 0x02, cleared on fresh
        // wrestler init and set only when bleeding starts) rather than model_slot_blood_level (which persists
        // across matches and also carries non-blood mist/extinguisher face overlays). Gate on post-bell in_it.
        const u8 bld = (static_cast<u8>(w.look_bits()) & 0x02u) != 0u ? 1u : 0u;
        if (bld != 0u && x->blood == 0u && in_it) {
            say(EV_BLOOD, s, who_hurt(s), 7);
        }
        x->blood = bld;
        // A new move number: call taunts, climbs to the top rope and finisher attempts right away.
        if (mv != x->last_move) {
            x->last_move = mv;
            x->move_at = g_frames_in;
            const int mc = move_class(mv);
            if (!in_it) {
                // nothing to call
            } else if (mc == MC_TAUNT) {
                say(EV_TAUNT, s, -1, 0);
            } else if (mc == MC_AERIAL && outside == 0) {
                say(EV_TOP_ROPE, s, static_cast<s32>(w.target_slot()), 0);
                x->aerial_wait = 200;
                x->aerial_hit = 0;
            } else if (mc == MC_FINISHER) {
                const int t = static_cast<s32>(w.target_slot());
                const bool cornered = t >= 0 && t < g_n_slots && in_corner(g_sn[t].state);
                call(EV_SPECIAL, s, t, 0, 0xFFFFu, cornered ? CUE_CORNER : CUE_NONE);
            }
        }
        if (x->aerial_wait > 0 && --x->aerial_wait == 0 && x->aerial_hit == 0u && x->outside == 0u) {
            const int t = static_cast<s32>(w.target_slot());
            say(EV_AERIAL_MISS, s, (t >= 0 && t < g_n_slots) ? t : -1, 0);
        }
        if (gone != 0 && x->gone == 0u && (g_mode & MODE_ELIM) != 0u && static_cast<s16>(nm::result_up()) == 0) {
            // by a fall, or over the top rope
            const bool by_fall = (g_mode & MODE_SURVIVOR) != 0u || (mrules & nm::consts::MatchRules::kRule100000) != 0u ||
                                 (g_fall_slot == s && g_frames_in - g_fall_at < 120) || x->state == ST_HELD;
            say(by_fall ? EV_PINNED_OUT : EV_ELIMINATION, s, -1, 0);
        }
        x->gone = static_cast<u8>(gone);
        if (gone != 0) {
            x->state = st;
            x->hp = hp;
            continue;
        }
        if (special != 0 && x->special == 0u && in_it) say(EV_SPECIAL, s, -1, 0);
        const int danger = (static_cast<u8>(w.meter_flags()) & W_METER_DANGER) != 0u ? 1 : 0;
        if (danger != 0 && x->danger == 0u && in_it) {
            // the legal man of a team has a partner to tag
            const bool can_tag = (g_mode & MODE_TAG) != 0u && (g_mode & MODE_TORNADO) == 0u &&
                                 (static_cast<u8>(w.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kInPlay) != 0u;
            if (!can_tag || say(EV_TAG_NEEDED, s, -1, 0) < 0) say(EV_DANGER, s, -1, 0);
        }
        x->danger = static_cast<u8>(danger);
        if (outside != static_cast<int>(x->outside) && in_it) say(outside ? EV_OUTSIDE : EV_BACK_IN, s, -1, 0);
        if (st != x->state && g_frames_in > 5 && in_it) state_started(s, x, w, st);
        watch_hold(s, x, w, st);

        // Health dropped (and he is not the one being pinned): open or extend a damage burst; a burst
        // closes after 24 quiet frames for commentary, while big impacts notify the crowd IMMEDIATELY on impact.
        if (hp < x->hp && g_pin_slot != s) {
            const int a = who_hurt(s);
            if (x->open == 0u || a != x->by) {
                if (x->open != 0u) hit_done(s);
                x->open = 1;
                x->by = static_cast<s8>(a);
                x->dmg = 0;
                x->crowd_popped = 0u;
                x->move = (a >= 0 && g_frames_in - g_sn[a].move_at < 300) ? g_sn[a].last_move : 0xFFFFu;
                x->cls = static_cast<u8>(move_class(x->move));
            }
            x->dmg = static_cast<s16>(x->dmg + (x->hp - hp));
            x->quiet = 0;
            // Instant impact-frame crowd reaction (no 24-frame quiet delay!):
            if (a >= 0 && x->crowd_popped < 2u) {
                if (wwe13_cheer::Cheer* c = arcade_view_cheer()) {
                    const bool sp = g_sn[a].special != 0u;
                    const int cls = x->cls;
                    if (cls == MC_FINISHER || (sp && x->dmg >= 16 && (cls == MC_BIG_MOVE || cls == MC_SUBMISSION || cls == MC_AERIAL || cls == MC_DROP))) {
                        c->finisher();
                        x->crowd_popped = 2u;
                        if (g_crowd_qa) std::fprintf(stderr, "[crowd] instant %d finisher dmg=%d heat=%.1f tier=%d\n", c->clock(), x->dmg, c->heat(), c->heat_tier());
                    } else if (x->crowd_popped == 0u) {
                        if (g_sn[a].aerial_wait > 0 || cls == MC_AERIAL) {
                            c->aerial();
                            x->crowd_popped = 1u;
                            if (g_crowd_qa) std::fprintf(stderr, "[crowd] instant %d aerial dmg=%d heat=%.1f tier=%d\n", c->clock(), x->dmg, c->heat(), c->heat_tier());
                        } else if (g_sn[a].weapon_recent > 0u) {
                            c->weapon_hit(x->dmg >= 12);
                            x->crowd_popped = 1u;
                            if (g_crowd_qa) std::fprintf(stderr, "[crowd] instant %d weapon dmg=%d heat=%.1f tier=%d\n", c->clock(), x->dmg, c->heat(), c->heat_tier());
                        } else if (cls == MC_BIG_MOVE || x->dmg >= 14) {
                            c->big_move();
                            x->crowd_popped = 1u;
                            if (g_crowd_qa) std::fprintf(stderr, "[crowd] instant %d big_move dmg=%d heat=%.1f tier=%d\n", c->clock(), x->dmg, c->heat(), c->heat_tier());
                        }
                    }
                }
            }
        } else if (x->open != 0u && ++x->quiet > 24) {
            hit_done(s);
        }
        if (x->down_wait > 0) {
            x->down_wait--;
            if (st == ST_DOWN && x->state != ST_DOWN) {
                say(EV_KNOCKDOWN, who_hurt(s), s, 0);
                x->down_wait = 0;
            }
        }
        x->state = st;
        x->hp = hp;
        x->special = static_cast<u8>(special);
        x->outside = static_cast<u8>(outside);
    }

    // Pin tracking: call the cover and each count, then the fall, rope break or kick-out when the pin
    // ends.
    const s32 p = static_cast<s32>(nm::pin_count_man());
    if (p >= 0 && p < g_n_slots) {
        if (g_pin_slot != p) {
            g_pin_slot = p;
            g_pin_max = 0;
            g_pin_at = g_frames_in;
            say(EV_PIN, who_hurt(p), p, 0);
        }
        const s16 c = static_cast<s16>(nm::referee_count());
        if (c > g_pin_max && c <= 3) {
            g_pin_max = c;
            g_count_at[c] = g_frames_in;
            say(EV_COUNT, who_hurt(p), p, c);
        }
    } else if (g_pin_slot >= 0) {
        const int v = g_pin_slot;
        const int a = who_hurt(v);
        const bool out = (static_cast<u16>(wrestler_of(v).match_flags()) &
                          nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) != 0u;
        if (g_pin_max >= 3 || out || static_cast<s16>(nm::result_up()) != 0) {
            // A fall. If it ends the match the result says so (below); if not -- Iron Man, an elimination -- the match
            // goes on and so do we.
            g_fall_slot = v;
            g_fall_at = g_frames_in;
        } else if (g_last_msg == MSG_ROPE_BREAK) {
            say(EV_ROPE_BREAK, v, a, g_pin_max);
        } else if (const int saver = find_saver(v, 1); saver >= 0) {
            g_sn[saver].saving = 0;
            if (g_pin_max == 2) crowd_moment(EV_KICKOUT_2, 2);
            say(EV_SAVE, saver, v, g_pin_max);
        } else if (g_pin_max == 2) {
            say_move(EV_KICKOUT_2, v, a, 2, 0xFFFFu, count_cue());
        } else {
            say_move(EV_KICKOUT_1, v, a, g_pin_max, 0xFFFFu, count_cue());
        }
        g_pin_slot = -1;
        g_pin_max = 0;
    }

    // A rope-break HUD message shortly after a submission call is a rope break on the hold.
    const u32 msg = static_cast<u32>(static_cast<s32>(nm::hud_message()));
    if (msg != 0u && msg != g_last_msg && msg == MSG_ROPE_BREAK && g_pin_slot < 0 &&
        g_frames_in - g_last_sub_frames < 400) {
        say(EV_ROPE_BREAK, -1, -1, 0);
    }
    if (msg == MSG_ROPE_BREAK) g_rope_at = g_frames_in;
    if (msg != 0u) g_last_msg = msg;

    if ((g_mode & MODE_IRONMAN) != 0u) watch_falls();
    watch_surroundings(vi);

    // The result is up: call it once its winner or finish code is known.
    if (static_cast<s16>(nm::result_up()) != 0) {
        if (static_cast<u32>(static_cast<s32>(nm::match_result_bits())) == 0u && ++g_result_wait < 10) return;
        g_result_said = 1;
        g_result_vi = g_talk_vi = vi;
        call_result();
    }
}

int g_last_settings_key = -1;

// Export wrapper: bind RDRAM and run the per-frame observer with the three arguments.
void exp_comm_frame(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    commentary_frame_impl(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx), _arg<2, s32>(rdram, ctx));
}

// Export: forwards the on/volume/talk settings to the commentator, but only when they changed since
// the last call.
void exp_comm_settings(uint8_t* rdram, recomp_context* ctx) {
    const int on     = _arg<0, s32>(rdram, ctx);
    const int volume = _arg<1, s32>(rdram, ctx);
    const int talk   = _arg<2, s32>(rdram, ctx);
    const int key = (on ? 1 : 0) | (volume << 1) | (talk << 9);
    if (key == g_last_settings_key) return;
    g_last_settings_key = key;
    arcade_commentary_config_native(on, volume, talk);
}

}  // namespace

namespace native {
// Direct native entry for the settings update (same change-only filter as the export).
void comm_settings_direct(int on, int volume, int talk) {
    const int key = (on ? 1 : 0) | (volume << 1) | (talk << 9);
    if (key == g_last_settings_key) return;
    g_last_settings_key = key;
    arcade_commentary_config_native(on, volume, talk);
}
// Direct native entry for the per-frame observer.
void comm_frame_direct(int dbg_on, int arena_cur, int rr_offset) {
    commentary_frame_impl(dbg_on, arena_cur, rr_offset);
}
// Direct native emitter for specialized match modules (HIAC spots, Royal Rumble Final Four, tables, etc.).
void comm_emit_event(int ev, int slot_a, int slot_b, int arg) {
    if (ev == EV_TABLE) g_table_at = g_frames_in;     // (the watch on the tables leaves this one alone)
    say(ev, slot_a, slot_b, arg);
}
}  // namespace native

// Registers the frame and settings exports with the overlay system.
void arcade_commentary_native_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_comm_frame", exp_comm_frame);
    recomp::overlays::register_base_export("recomp_arcade_comm_settings", exp_comm_settings);
}
