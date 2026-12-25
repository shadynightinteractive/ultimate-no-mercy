// native_slots.cpp -- native per-slot match model (32-slot extras, Lumberjack & Survivor Series jobs) migrated from mod/src/slots.c.
//
// Tracks the wrestler slots beyond the regular competitors (ringside extras, Lumberjack and team
// jobs): queues the requested Superstars, builds their match records, posts them around the ring,
// steers their targets each step, flags their HUD objects and empties the slots after the match.
// The file ends with the mod-callable exports and the native:: direct entry points for each hook.
#include "native_slots.h"

#include <cstdint>

#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_log.h"
#include "nm_views.h"
#include "native_roster.h"
#include "native_tron.h"
#include "native_variants.h"

extern "C" {
void func_8000BAD8(uint8_t* rdram, recomp_context* ctx);
void func_80134830(uint8_t* rdram, recomp_context* ctx);
}

namespace {

constexpr int NM_SLOTS_CAP       = nm::consts::Slots::kMaxWideSlots;
constexpr u32 MS_MATCH_RECORD    = 0x114u;
constexpr int MS_RECORDS_ROOM    = static_cast<int>(nm::consts::RecordSize::kMatchRecordTableSlots);
static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler);
static_assert(nm::view::Vec3fView::kStride == nm::consts::RecordSize::kVec3f);

enum { MS_EMPTY = 0, MS_COMPETITOR = 1, MS_EXTRA = 2 };
enum { MS_LEGAL = 0, MS_WAITING = 1, MS_ELIMINATED = 2 };
enum { MS_RULE_RINGSIDE = 0, MS_RULE_ELIMINATION = 1 };
enum { MS_JOB_NONE = 0, MS_JOB_LUMBERJACK = 1, MS_JOB_TEAM = 2 };

struct SlotsShare {
    u32 ms_live_addr;
    u32 fn_roster_ord_to_id;
    u32 fn_rr_eligible;
    u32 fn_lumberjack_on_records;
    u32 fn_teams_on_records;
    u32 fn_teams_armed;
    u32 fn_teams_live;
    u32 fn_tron_forget_patches;
};

SlotsShare g_sh{};
bool g_sh_ready = false;
nm::RemovalLog g_log;

// True if address a lies in the guest RAM range (rdram_min up to 0xA0000000).
inline bool is_mod_ptr(u32 a) { return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd; }

struct MatchSlots {
    u8 role[NM_SLOTS_CAP]{};
    u8 side[NM_SLOTS_CAP]{};
    u8 state[NM_SLOTS_CAP]{};
    s16 stamina0[NM_SLOTS_CAP]{};
    u8 acted[NM_SLOTS_CAP]{}, hit[NM_SLOTS_CAP]{}, grappled[NM_SLOTS_CAP]{};
    int competitors = 0, extras = 0, slots = 0, rule = 0, wait_steps = 0, steps = 0, retarget = 0, job = 0;
    u32 random = 0u, refused = 0u, eliminated = 0u, ai_calls = 0u;
};

MatchSlots ms{};
int ms_pending = 0, ms_pending_rule = 0, ms_pending_wait = 0, ms_pending_competitors = 0, ms_pending_job = 0;
int g_ms_live = 0;
u16 rq_id[NM_SLOTS_CAP]{};
u8 rq_look[NM_SLOTS_CAP]{};
int rq_n = 0, rq_base = 0;
u32 ms_area_changes = 0u;

// Sets the "extra slots are live" flag and mirrors it into the mod's shared variable when one was registered.
inline void set_ms_live(int v) {
    g_ms_live = v;
    if (g_sh_ready && is_mod_ptr(g_sh.ms_live_addr)) nm::ref<s32>(g_sh.ms_live_addr) = v;
}

// Appends text to the pending log line.
inline void removal_s(const char* s) { g_log.s(s); }
// Appends a number to the pending log line.
inline void removal_num(s32 v) { g_log.num(v); }
// Appends a Superstar (by id) to the pending log line.
inline void removal_who(u32 id) { g_log.who(id); }
// Emits the pending log line.
inline void removal_say() { g_log.say(); }

// Typed view of the wrestler record for slot s.
inline nm::view::WrestlerView ms_rec(int s) { return nm::view::WrestlerView(nm::addr::wrestler_records)[s]; }
// Steps the module's linear-congruential generator and returns its upper 24 bits.
inline u32 ms_rand() { ms.random = ms.random * 1103515245u + 12345u; return ms.random >> 8; }
// 1 if slot s's wrestler record carries an id (anything other than -1).
inline int ms_present(int s) { return static_cast<u16>(ms_rec(s).superstar()) != nm::consts::Slots::kEmptySuperstar ? 1 : 0; }
// Guest address of entrant match record n.
inline u32 ms_record(int n) { return nm::addr::entrant_match_records + MS_MATCH_RECORD * static_cast<u32>(n); }
// 1 if match record n was built successfully (the byte at +0xDC is non-zero).
inline int ms_record_ok(int n) { return static_cast<u8>(nm::ref<u8>(ms_record(n) + 0xDCu)) != 0u ? 1 : 0; }

// Fills the match record at `record` from a Superstar id and costume (native func_8000BAD8).
void call_func_8000BAD8(u32 id, u32 costume, u32 record) {
    native::gta_fill_match_record_from_superstar(static_cast<s32>(id), static_cast<s32>(costume), P<void>(record));
}

// Converts a roster ordinal into a Superstar id.
u32 call_roster_ord_to_id(s32 ord) {
    return native::roster_ord_to_id(ord);
}

// 1 if the Superstar may enter a Royal Rumble.
int call_rr_eligible(u32 id) {
    return native::wr_rumble_eligible(static_cast<s32>(id));
}

// Offers the records hook to the Lumberjack job; non-zero means it handled the match.
int call_lumberjack_on_records() {
    return native::lumberjack_on_records_direct();
}

// Offers the records hook to the team job; non-zero means it handled the match.
int call_teams_on_records() {
    return native::teams_on_records_direct();
}

// Returns the team job's armed state.
int call_teams_armed() {
    return native::teams_armed_direct();
}

// Non-zero while the team job is live.
int call_teams_live() {
    return native::teams_live_direct();
}

// Forwards to the tron module's forget-patches routine.
void call_tron_forget_patches() {
    native::tron_forget_patches();
}

// Stores id and costume at entrant-list position n and builds that match record.
// Returns 1 if the record was built.
int ms_build(int n, u32 id, u32 look) {
    nm::ptr<u16>(nm::addr::entrant_ids)[n] = static_cast<u16>(id);
    nm::ptr<u8>(nm::addr::entrant_costumes)[n] = static_cast<u8>(look);
    call_func_8000BAD8(id, look, ms_record(n));
    return ms_record_ok(n);
}

// 1 if Superstar id already occupies one of the first `upto` match slots, ignoring slot not_n.
int ms_in_match(u32 id, int upto, int not_n) {
    const P<s32> slot_wrestlers = nm::ptr<s32>(nm::addr::match_slot_superstars);
    for (int j = 0; j < upto && j < NM_SLOTS_CAP; j++)
        if (j != not_n && static_cast<u32>(static_cast<s32>(slot_wrestlers[j])) == id) return 1;
    return 0;
}

// Repairs the first `upto` (at most 4) competitor slots whose match record is missing: retries the
// build, then substitutes a stand-in (the variant's base Superstar, else the first roster Superstar
// not already in the match) and logs a warning either way.
void ms_fix_competitors(int upto) {
    const P<s32> slot_wrestlers = nm::ptr<s32>(nm::addr::match_slot_superstars);
    const P<s32> slot_costumes = nm::ptr<s32>(nm::addr::match_slot_costumes);
    for (int c = 0; c < upto && c < 4; c++) {
        const s32 id = slot_wrestlers[c];
        if (id <= 0 || ms_record_ok(c)) continue;
        const u32 look = static_cast<u32>(static_cast<s32>(slot_costumes[c])) & 3u;
        if (ms_build(c, static_cast<u32>(id), look)) continue;
        u32 got = 0u;
        const u32 base = native::variant_base_of(static_cast<u16>(id));
        if (base && base != static_cast<u32>(id) && !ms_in_match(base, 4, c) && ms_build(c, base, 0u)) got = base;
        for (s32 o = 1; !got && o < 0x54; o++) {
            const u32 t = call_roster_ord_to_id(o);
            if (t && t < 0x1000u && !ms_in_match(t, 4, c) && ms_build(c, t, 0u)) got = t;
        }
        removal_s("slots: WARNING slot "); removal_num(c); removal_s("'s Superstar "); removal_num(id);
        removal_s(" is not on this install's roster (no match record can be built for him): ");
        if (got) {
            slot_wrestlers[c] = static_cast<s32>(got);
            slot_costumes[c] = 0;
            removal_s("stand-in "); removal_num(static_cast<s32>(got));
        } else {
            removal_s("NO stand-in found");
        }
        removal_say();
    }
}

// 1 if Superstar id is on the entrant id list within the first `count` entries, ignoring entry not_n.
int ms_on_list(u32 id, int count, int not_n) {
    const P<u16> entrant_ids = nm::ptr<u16>(nm::addr::entrant_ids);
    for (int j = 0; j < count; j++)
        if (j != not_n && static_cast<u16>(entrant_ids[j]) == static_cast<u16>(id)) return 1;
    return 0;
}

// Royal Rumble counterpart of ms_fix_competitors: every listed entrant without a match record gets a
// Rumble-eligible stand-in, and match slots naming the old id are repointed. If no stand-in can be
// built the original id and costume are put back on the list.
void ms_fix_rumble_entrants() {
    int count = nm::entrant_list_count();
    if (count > MS_RECORDS_ROOM) count = MS_RECORDS_ROOM;
    const P<u16> entrant_ids = nm::ptr<u16>(nm::addr::entrant_ids);
    const P<u8> entrant_looks = nm::ptr<u8>(nm::addr::entrant_costumes);
    const P<s32> slot_wrestlers = nm::ptr<s32>(nm::addr::match_slot_superstars);
    const P<s32> slot_costumes = nm::ptr<s32>(nm::addr::match_slot_costumes);
    for (int n = 0; n < count; n++) {
        const u32 id = entrant_ids[n];
        const u32 look = entrant_looks[n];
        if (id == 0u || id >= 0x1000u || ms_record_ok(n)) continue;
        u32 got = 0u;
        const u32 base = native::variant_base_of(static_cast<u16>(id));
        if (base && base != id && !ms_on_list(base, count, n) && ms_build(n, base, 0u)) got = base;
        for (s32 o = 1; !got && o < 0x54; o++) {
            const u32 t = call_roster_ord_to_id(o);
            if (t && t < 0x1000u && !ms_on_list(t, count, n) && call_rr_eligible(t) && ms_build(n, t, 0u)) got = t;
        }
        removal_s("slots: WARNING Royal Rumble entrant "); removal_num(n); removal_s(", "); removal_who(id);
        removal_s(", is not on this install's roster (no match record can be built for him): ");
        if (got) {
            for (int s = 0; s < NM_SLOTS_CAP; s++) {
                if (static_cast<u32>(static_cast<s32>(slot_wrestlers[s])) == id) {
                    slot_wrestlers[s] = static_cast<s32>(got);
                    slot_costumes[s] = 0;
                }
            }
            removal_s("stand-in "); removal_who(got);
        } else {
            entrant_ids[n] = static_cast<u16>(id);
            entrant_looks[n] = static_cast<u8>(look);
            removal_s("NO stand-in found");
        }
        removal_say();
    }
}

// Applies the queued extra-slot request: writes each requested Superstar into the slots from
// rq_base upward, builds their records, drops any that cannot be built and raises the slot count.
// Leaves the result pending for match setup. Returns the total slots in use, or 0 if nothing applied.
int ms_apply() {
    ms_pending = 0;
    if (rq_n <= 0) return 0;
    // Not applied when match flag 0x4000 is set or there are no competitors to follow.
    if (static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kEntrantRotation) return 0;
    const int base = rq_base;
    if (base < 1) return 0;
    int n = rq_n;
    if (base + n > NM_SLOTS_CAP) n = NM_SLOTS_CAP - base;
    if (base + n > MS_RECORDS_ROOM) n = MS_RECORDS_ROOM - base;
    const P<s32> slot_wrestlers = nm::ptr<s32>(nm::addr::match_slot_superstars);
    const P<s32> slot_costumes = nm::ptr<s32>(nm::addr::match_slot_costumes);
    const P<s32> slot_pads = nm::ptr<s32>(nm::addr::match_slot_controllers);
    const P<u16> slot_levels = nm::ptr<u16>(nm::addr::slot_difficulty);
    const P<u16> entrant_ids = nm::ptr<u16>(nm::addr::entrant_ids);
    const P<u8> entrant_looks = nm::ptr<u8>(nm::addr::entrant_costumes);
    int k = 0;
    for (int i = 0; i < n; i++) {
        if (!rq_id[i]) continue;
        // In a team job an id of 0xFFFF reserves an empty slot.
        if (rq_id[i] == nm::consts::Slots::kEmptySuperstar && ms_pending_job == MS_JOB_TEAM) {
            const int e = base + k++;
            slot_wrestlers[e] = -1;
            slot_pads[e] = -1;
            slot_costumes[e] = 0;
            entrant_ids[e] = nm::consts::Slots::kEmptySuperstar;
            entrant_looks[e] = 0xFFu;
            continue;
        }
        // Fill the slot: Superstar, costume, no controller, slot 0's difficulty and a default extras block.
        const int s = base + k++;
        const u32 id = rq_id[i], look = rq_look[i];
        slot_wrestlers[s] = static_cast<s32>(id);
        slot_costumes[s] = static_cast<s32>(look);
        slot_pads[s] = 0;
        slot_levels[s] = slot_levels[0];
        {
            const nm::view::SlotExtrasView ex(nm::addr::slot_extras + 8u * static_cast<u32>(s));
            ex.spirit_rate() = static_cast<s8>(0xFFu);
            ex.stat_1() = 0x32;
            ex.stat_2() = 0x32;
            ex.stat_3() = 0x32;
            ex.stat_4() = 0x32;
            ex.stat_5() = 0x32;
            ex.flags_6() = 0;
            ex.flags_7() = 0;
        }
        if (s < 4) nm::match_flags() = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::match_flags())) | (1u << s));
        // The record could not be built: log it and empty the slot again.
        if (!ms_build(s, id, look)) {
            removal_s("slots: WARNING extra Superstar "); removal_num(static_cast<s32>(id)); removal_s(" is not on this install's roster (no match record): left out"); removal_say();
            slot_wrestlers[s] = -1;
            slot_pads[s] = -1;
            slot_costumes[s] = 0;
            entrant_ids[s] = nm::consts::Slots::kEmptySuperstar;
            entrant_looks[s] = 0xFFu;
            if (s < 4) nm::match_flags() = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::match_flags())) & ~(1u << s));
            k--;
        }
    }
    // Something was added: repair the competitors, publish the new count and remember what is pending.
    if (!k) return 0;
    ms_fix_competitors(base);
    const int slots = base + k;
    nm::six_match_count() = slots < 4 ? 4 : slots;
    ms_pending = k; ms_pending_competitors = base;
    removal_s("slots: extra slots asked: competitors "); removal_num(base); removal_s(", extras "); removal_num(k); removal_s(", count "); removal_num(nm::six_match_count()); removal_say();
    return slots;
}

// Queues n extras from host arrays to start at slot `base`, with the given rule, lead-in wait and
// job, then applies them at once. Returns ms_apply's result.
int match_slots_add_at_host(int base, int n, const u16* ids, const u8* looks, int rule, int wait, int job) {
    set_ms_live(0);
    ms_pending_competitors = 0;
    if (n > NM_SLOTS_CAP) n = NM_SLOTS_CAP;
    rq_n = n < 0 ? 0 : n;
    for (int i = 0; i < rq_n; i++) {
        rq_id[i] = ids ? ids[i] : 0u;
        rq_look[i] = looks ? looks[i] : 0u;
    }
    ms_pending_rule = rule; ms_pending_wait = wait; ms_pending_job = job;
    rq_base = base;
    return ms_apply();
}

// Same as match_slots_add_at_host, but the id and costume arrays are read from guest memory.
int match_slots_add_at_impl(int base, int n, u32 ids_addr, u32 looks_addr, int rule, int wait, int job) {
    set_ms_live(0);
    ms_pending_competitors = 0;
    if (n > NM_SLOTS_CAP) n = NM_SLOTS_CAP;
    rq_n = n < 0 ? 0 : n;
    for (int i = 0; i < rq_n; i++) {
        rq_id[i] = ids_addr ? static_cast<u16>(nm::ptr<u16>(ids_addr)[i]) : 0u;
        rq_look[i] = looks_addr ? static_cast<u8>(nm::ptr<u8>(looks_addr)[i]) : 0u;
    }
    ms_pending_rule = rule; ms_pending_wait = wait; ms_pending_job = job;
    rq_base = base;
    return ms_apply();
}

// Queues extras directly after the last occupied competitor slot (of the first four), with no job.
int match_slots_add_impl(int n, u32 ids_addr, u32 looks_addr, int rule, int wait) {
    int base = 0;
    const P<s32> slot_wrestlers = nm::ptr<s32>(nm::addr::match_slot_superstars);
    for (int s = 0; s < 4; s++) if (static_cast<s32>(slot_wrestlers[s]) > 0) base = s + 1;
    return match_slots_add_at_impl(base, n, ids_addr, looks_addr, rule, wait, MS_JOB_NONE);
}

// Records hook: repairs competitor records (unless match flag 0x4000) and Rumble entrants (match type
// bit 0x200), lets the Lumberjack and team jobs claim the match, and otherwise re-applies queued extras.
void match_slots_on_records_impl() {
    if (!(static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kEntrantRotation)) ms_fix_competitors(4);
    if (static_cast<u32>(static_cast<s32>(nm::match_type())) & nm::consts::MatchType::kRoyalRumble) ms_fix_rumble_entrants();
    if (call_lumberjack_on_records()) return;
    if (call_teams_on_records()) return;
    if (rq_n > 0) ms_apply();
}

// Memory hook: for each pending extra slot, clears the low two role bits and bit 1 of the +0xF1 flag byte.
void match_slots_on_memory_impl() {
    if (!ms_pending) return;
    for (int s = ms_pending_competitors; s < ms_pending_competitors + ms_pending && s < NM_SLOTS_CAP; s++) {
        const nm::view::WrestlerView r = ms_rec(s);
        r.control_flags() &= static_cast<u8>(~(nm::consts::WrestlerFlags::ControlFlags::kManager | nm::consts::WrestlerFlags::ControlFlags::kRunIn));
        r.run_in_bits() &= static_cast<u8>(~nm::consts::WrestlerFlags::RunInBits::kRunIn);
    }
}

// Approximates atan2(dx, dz) and returns it as a 12-bit game angle (0..4095).
s32 ms_facing(float dx, float dz) {
    const float ax = dx < 0.0f ? -dx : dx;
    const float az = dz < 0.0f ? -dz : dz;
    if (ax < 1e-3f && az < 1e-3f) return 0;
    const float t = ax < az ? ax / az : az / ax;
    float a = t * (0.7853982f + 0.2730f * (1.0f - t));
    if (ax > az) a = 1.5707963f - a;
    if (dz < 0.0f) a = 3.1415927f - a;
    if (dx < 0.0f) a = -a;
    const s32 f = static_cast<s32>(a * (4096.0f / 6.2831853f));
    return f & 4095;
}

// Stands slot s at (x, 0, z): sets its position, fills the position history with the same point,
// sets area 4 and turns it to face the ring centre.
void ms_place(int s, float x, float z) {
    const nm::view::WrestlerView r = ms_rec(s);
    r.x() = x; r.y() = 0.0f; r.z() = z;
    const nm::view::Vec3fView hist(r.addr() + static_cast<u32>(nm::field::Wrestler::body_x));
    for (int i = 0; i < 5; i++) {
        hist[i].x() = x; hist[i].y() = 0.0f; hist[i].z() = z;
    }
    r.area_bits() = nm::consts::WrestlerFlags::AreaBits::kBit2;
    r.facing() = ms_facing(-x, -z);
}

// Position of post i of n, spaced evenly around the perimeter of a square of half-side 360 centred
// on the ring; the four sides are walked in turn.
void ms_post(int i, int n, float* x, float* z) {
    const float h = 360.0f;
    const float u = (8.0f * h) * (static_cast<float>(i) + 0.5f) / static_cast<float>(n);
    if (u < 2.0f * h) { *x = -h + u; *z = -h; }
    else if (u < 4.0f * h) { *x = h; *z = -h + (u - 2.0f * h); }
    else if (u < 6.0f * h) { *x = h - (u - 4.0f * h); *z = h; }
    else { *x = -h; *z = h - (u - 6.0f * h); }
}

// Picks a random other slot that is occupied, present and not eliminated; returns s itself if there is none.
int ms_pick_target(int s) {
    int c[NM_SLOTS_CAP], n = 0;
    for (int t = 0; t < ms.slots; t++)
        if (t != s && ms.role[t] != MS_EMPTY && ms.state[t] != MS_ELIMINATED && ms_present(t)) c[n++] = t;
    return n ? c[ms_rand() % static_cast<u32>(n)] : s;
}

// Handles the match moving to another area while the slots are live: re-marks each extra's role
// bits and private team, passes the change on to the active job and logs the kept state.
void ms_area_change() {
    const s32 area = nm::match_area();
    const int ring = (area >= 0 && area < nm::consts::Area::kFirstBackstageArea) ? 1 : 0;
    ms_area_changes++;
    for (int s = ms.competitors; s < ms.slots && s < NM_SLOTS_CAP; s++) {
        if (ms.role[s] != MS_EXTRA || !ms_present(s)) continue;
        const nm::view::WrestlerView r = ms_rec(s);
        r.control_flags() = static_cast<u8>((static_cast<u8>(r.control_flags()) | nm::consts::WrestlerFlags::ControlFlags::kBit08) & ~0x16u);
        r.partner_slot_c() = 8 + s;
    }
    switch (ms.job) {
    case MS_JOB_LUMBERJACK: native::lumberjack_area_change_direct(ring); break;
    case MS_JOB_TEAM: native::teams_area_change_direct(); break;
    default: break;
    }
    removal_s("slots: the area changed (area "); removal_num(area); removal_s(ring ? ", a ring's world" : ", away from the ring");
    removal_s("): the match's slots kept -- count "); removal_num(nm::six_current_count()); removal_s(", competitors "); removal_num(ms.competitors);
    removal_s(", extras "); removal_num(ms.extras); removal_s(", job "); removal_num(ms.job); removal_s(", area changes "); removal_num(static_cast<s32>(ms_area_changes)); removal_say();
}

// Match setup hook. On an area change it only calls ms_area_change. Otherwise it builds the live
// slot model from the pending request (or a plain four-man model when the team job is armed),
// posts ringside extras around the ring and gives them their first targets.
void match_slots_setup_impl() {
    if ((static_cast<u8>(nm::match_start_flags()) & nm::consts::MatchWords::kStartAgain) && g_ms_live) { ms_area_change(); return; }
    set_ms_live(0); ms_area_changes = 0u;
    // Always clear any stale prior-match team state before setting up a new match
    // (prevents leftover Tag/Survivor team assignments from leaking into Royal Rumble or singles).
    native::teams_after_direct();
    native::teams_zone_reset_direct();
    // Team job armed without extra slots: standard four-man model with sides taken from slot pairs.
    if (!ms_pending && call_teams_armed() == 2 && static_cast<s32>(nm::six_current_count()) >= 4) {
        for (int s = 0; s < NM_SLOTS_CAP; s++) {
            ms.role[s] = (s < 4 && ms_present(s)) ? MS_COMPETITOR : MS_EMPTY;
            ms.side[s] = static_cast<u8>((s >> 1) & 1);
            ms.state[s] = MS_LEGAL;
        }
        ms.competitors = 4; ms.extras = 0; ms.slots = 4; ms.rule = MS_RULE_RINGSIDE; ms.wait_steps = 0; ms.steps = 0; ms.retarget = 0;
        ms.job = MS_JOB_TEAM; ms.refused = ms.eliminated = ms.ai_calls = 0u;
        set_ms_live(1);
        native::teams_setup_direct(4);
        if (!call_teams_live()) set_ms_live(0);
        return;
    }
    if (!ms_pending) return;
    // Give up if the game created fewer slots than were requested.
    const int count = nm::six_current_count();
    if (count < ms_pending_competitors + ms_pending) { ms_pending = 0; rq_n = 0; return; }
    // Reset the model and take over the pending request.
    for (int s = 0; s < NM_SLOTS_CAP; s++) {
        ms.role[s] = MS_EMPTY; ms.side[s] = 0u; ms.state[s] = MS_LEGAL;
        ms.acted[s] = ms.hit[s] = ms.grappled[s] = 0u;
    }
    ms.competitors = ms_pending_competitors; ms.extras = ms_pending; ms.slots = ms_pending_competitors + ms_pending;
    ms.rule = ms_pending_rule; ms.wait_steps = ms_pending_wait; ms.steps = 0; ms.retarget = 0; ms.job = ms_pending_job;
    ms.refused = ms.eliminated = ms.ai_calls = 0u; ms.random = 0x2545F491u;
    ms_pending = 0; rq_n = 0;
    for (int s = 0; s < ms.competitors; s++)
        if (ms_present(s)) { ms.role[s] = MS_COMPETITOR; ms.side[s] = static_cast<u8>(static_cast<s32>(ms_rec(s).partner_slot_c())); }
    // Team job: the added slots are full competitors, so no ringside placement is needed.
    if (ms.job == MS_JOB_TEAM) {
        for (int s = ms.competitors; s < ms.slots; s++)
            if (ms_present(s)) { ms.role[s] = MS_COMPETITOR; ms.side[s] = static_cast<u8>((s >> 1) & 1); ms.stamina0[s] = ms_rec(s).stamina(); }
        set_ms_live(1);
        native::teams_setup_direct(ms.slots);
        removal_s("slots: the match set up: count "); removal_num(count); removal_s(", competitors "); removal_num(ms.competitors); removal_s(", team slots "); removal_num(ms.extras); removal_say();
        return;
    }
    // Ringside extras: mark the role, give each a private team, post it around the ring and note its starting stamina.
    for (int i = 0; i < ms.extras; i++) {
        const int s = ms.competitors + i;
        const nm::view::WrestlerView r = ms_rec(s);
        if (!ms_present(s)) continue;
        ms.role[s] = MS_EXTRA; ms.side[s] = static_cast<u8>(8 + s);
        r.control_flags() = static_cast<u8>((static_cast<u8>(r.control_flags()) | nm::consts::WrestlerFlags::ControlFlags::kBit08) & ~0x16u);
        r.partner_slot_c() = 8 + s;
        float x, z; ms_post(i, ms.extras, &x, &z); ms_place(s, x, z);
        ms.stamina0[s] = r.stamina();
    }
    // First targets, chosen once every extra has its role.
    for (int i = 0; i < ms.extras; i++) {
        const int s = ms.competitors + i;
        if (ms.role[s] == MS_EXTRA) ms_rec(s).target_slot() = ms_pick_target(s);
    }
    set_ms_live(1);
    if (ms.job == MS_JOB_LUMBERJACK) native::lumberjack_setup_direct();
    removal_s("slots: the match set up: count "); removal_num(count); removal_s(", competitors "); removal_num(ms.competitors); removal_s(", extras "); removal_num(ms.extras); removal_say();
}

// After-match hook: once the match clock reads 0xFFFF, empties the extra slots (Superstar,
// controller, costume, entrant list and player flag), notifies the jobs and drops the live flag.
void match_slots_after_impl() {
    if (!g_ms_live) return;
    if (static_cast<u16>(nm::match_frames()) != 0xFFFFu) return;
    const P<s32> slot_wrestlers = nm::ptr<s32>(nm::addr::match_slot_superstars);
    const P<s32> slot_pads = nm::ptr<s32>(nm::addr::match_slot_controllers);
    const P<s32> slot_costumes = nm::ptr<s32>(nm::addr::match_slot_costumes);
    const P<u16> entrant_ids = nm::ptr<u16>(nm::addr::entrant_ids);
    const P<u8> entrant_looks = nm::ptr<u8>(nm::addr::entrant_costumes);
    for (int s = ms.competitors; s < ms.slots && s < NM_SLOTS_CAP; s++) {
        if (ms.role[s] != MS_EXTRA && ms.job != MS_JOB_TEAM) continue;
        slot_wrestlers[s] = -1;
        slot_pads[s] = -1;
        slot_costumes[s] = 0;
        if (s < MS_RECORDS_ROOM) {
            entrant_ids[s] = nm::consts::Slots::kEmptySuperstar;
            entrant_looks[s] = 0xFFu;
        }
        if (s < 4) nm::match_flags() = static_cast<s32>(static_cast<u32>(static_cast<s32>(nm::match_flags())) & ~(1u << s));
    }
    native::tron_forget_patches();
    if (ms.job == MS_JOB_LUMBERJACK) native::lumberjack_after_direct();
    if (ms.job == MS_JOB_TEAM) native::teams_after_direct();
    set_ms_live(0);
    removal_s("slots: the match is over: the extra slots emptied"); removal_say();
}

// Per-slot CPU hook. Passes to the active job if there is one; for a plain extra it zeroes the CPU's
// two input words during the lead-in wait or once eliminated, and otherwise notes that the extra acted.
void match_slots_cpu_impl(s32 s) {
    if (g_ms_live && ms.job == MS_JOB_LUMBERJACK) { native::lumberjack_cpu_direct(s); return; }
    if (g_ms_live && ms.job == MS_JOB_TEAM) { native::teams_cpu_direct(s); return; }
    if (!g_ms_live || s < 0 || s >= ms.slots || ms.role[s] != MS_EXTRA) return;
    const u32 ai_addr = static_cast<P<void>>(nm::ai_record_now()).a;
    if (ai_addr < nm::consts::Memory::kRdramBase || ai_addr >= nm::consts::Memory::kRdramWatchEnd) return;
    const nm::view::AiRecordView ai(ai_addr);
    if (ms.steps < ms.wait_steps || ms.state[s] == MS_ELIMINATED) {
        ai.buttons_held() = 0u; ai.buttons_pressed() = 0u;
        return;
    }
    ms.ai_calls++;
    if (static_cast<u16>(ai.buttons_pressed()) || static_cast<u16>(ai.buttons_held())) ms.acted[s] = 1u;
}

// Per-frame step hook: runs the Lumberjack lead-in, settles pin counts that involve an extra, hands
// over to the active job, and otherwise retargets the extras and records the QA hit/grapple flags.
void match_slots_step_impl() {
    if (!g_ms_live) return;
    if (ms.job == MS_JOB_LUMBERJACK) native::lumberjack_lead_in_direct();
    if (static_cast<u16>(nm::match_frames()) == 0xFFFFu) return;
    ms.steps++;
    // A pin count on an extra: under the ringside rule (or once eliminated) it is thrown out; under
    // the elimination rule the extra is eliminated when the count fields reach their thresholds.
    const s32 man = nm::pin_count_man();
    if (man >= 0 && man < ms.slots && ms.role[man] == MS_EXTRA) {
        const nm::view::ClockView t(nm::addr::pin_count_clocks + 12u * static_cast<u32>(man));
        int stop = 0;
        if (ms.rule == MS_RULE_RINGSIDE || ms.state[man] == MS_ELIMINATED) {
            stop = 1;
            if (static_cast<s32>(t.sub_steps()) == 1 && static_cast<s32>(t.seconds()) == 0) ms.refused++;
        } else if (static_cast<s32>(t.seconds()) >= 2 && static_cast<s32>(t.sub_steps()) >= 28) {
            stop = 1; ms.state[man] = MS_ELIMINATED; ms.eliminated++;
            ms_rec(man).control_flags() &= static_cast<u8>(~nm::consts::WrestlerFlags::ControlFlags::kInPlay);
        }
        if (stop) { nm::pin_count_man() = -1; t.minutes() = 0; t.seconds() = 0; t.sub_steps() = 0; }
    }
    if (ms.job == MS_JOB_LUMBERJACK) { native::lumberjack_step_direct(); return; }
    if (ms.job == MS_JOB_TEAM) { native::teams_step_direct(); return; }
    // Plain extras: pick a new target when the current one is invalid or on a staggered 240-step
    // cycle, and note stamina loss and grapple states (80/81) for QA.
    if (++ms.retarget >= 240) ms.retarget = 0;
    for (int s = ms.competitors; s < ms.slots; s++) {
        if (ms.role[s] != MS_EXTRA) continue;
        const nm::view::WrestlerView r = ms_rec(s);
        const s32 tg = r.target_slot();
        if (tg < 0 || tg >= ms.slots || tg == s || ms.state[tg] == MS_ELIMINATED || (ms.retarget == (s * 7) % 240 && ms.steps > ms.wait_steps))
            r.target_slot() = ms_pick_target(s);
        const s16 st = r.stamina();
        if (st < ms.stamina0[s]) ms.hit[s] = 1u;
        const s32 state = r.state();
        if (state == 80 || state == 81) ms.grappled[s] = 1u;
    }
}

// HUD hook: sets flag 0x80 on the panel, spirit-bar and name-plate object instances of every extra
// slot, unless the team job draws its own HUD.
void match_slots_hud_impl() {
    static constexpr u32 obj[3] = {
        nm::addr::player_hud_panel_bones,
        nm::addr::player_hud_spirit_bar_bones,
        nm::addr::player_hud_name_plate_bones,
    };
    if (!g_ms_live) return;
    if (ms.job == MS_JOB_TEAM && native::teams_hud_direct()) return;
    for (int s = ms.competitors; s < ms.slots; s++) {
        if (ms.role[s] != MS_EXTRA && ms.job != MS_JOB_TEAM) continue;
        for (int k = 0; k < 3; k++) {
            const nm::view::BoneView bone(obj[k] + nm::consts::RecordSize::kBone * static_cast<u32>(s));
            const u32 inst = static_cast<P<void>>(bone.draw_object()).a;
            if (inst >= nm::consts::Memory::kRdramMin && inst < nm::consts::Memory::kRdramWatchEnd) {
                const nm::view::DrawObjectView dobj(inst);
                dobj.flags() = static_cast<s32>(static_cast<u32>(static_cast<s32>(dobj.flags())) | nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
            }
        }
    }
}

// Writes three packed QA words at q: counts of present/acted/hit/grappled extras; refused pins and
// eliminations; and slot count, competitor count, rule and whether the lead-in wait has passed.
void match_slots_qa_impl(u32 q) {
    u32 present = 0u, acted = 0u, hit = 0u, grappled = 0u;
    for (int s = ms.competitors; s < ms.slots; s++) {
        if (ms.role[s] != MS_EXTRA || !ms_present(s)) continue;
        present++; acted += ms.acted[s]; hit += ms.hit[s]; grappled += ms.grappled[s];
    }
    const P<u32> out = nm::ptr<u32>(q);
    out[0] = present | acted << 8 | hit << 16 | grappled << 24;
    out[1] = (ms.refused & 0xFFFFu) | ms.eliminated << 16;
    out[2] = static_cast<u32>(static_cast<s32>(nm::six_current_count())) | static_cast<u32>(ms.competitors) << 8 |
             static_cast<u32>(ms.rule) << 16 | (ms.steps >= ms.wait_steps ? 1u : 0u) << 24;
}

// ---- Mod-callable exports ----

// Export: receives the mod's share table (live-flag address followed by seven callback addresses).
void slots_bind_impl(const u32* tbl) {
    g_sh.ms_live_addr             = tbl[0];
    g_sh.fn_roster_ord_to_id      = tbl[1];
    g_sh.fn_rr_eligible           = tbl[2];
    g_sh.fn_lumberjack_on_records = tbl[3];
    g_sh.fn_teams_on_records      = tbl[4];
    g_sh.fn_teams_armed           = tbl[5];
    g_sh.fn_teams_live            = tbl[6];
    g_sh.fn_tron_forget_patches   = tbl[7];
    g_sh_ready = true;
}

// Export: queue extras at a given base slot. Arguments 4-6 (rule, wait, job) come from the guest stack.
void exp_slots_add_at(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 base = _arg<0, s32>(rdram, ctx);
    const s32 n = _arg<1, s32>(rdram, ctx);
    const u32 ids = _arg<2, u32>(rdram, ctx);
    const u32 looks = _arg<3, u32>(rdram, ctx);
    const u32 sp = static_cast<u32>(ctx->r29);
    const s32 rule = nm::ref<s32>(sp + 0x10u);
    const s32 wait = nm::ref<s32>(sp + 0x14u);
    const s32 job = nm::ref<s32>(sp + 0x18u);
    const s32 r = match_slots_add_at_impl(base, n, ids, looks, rule, wait, job);
    _return<s32>(ctx, r);
}

// Export: queue extras after the competitors. The fifth argument (wait) comes from the guest stack.
void exp_slots_add(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 n = _arg<0, s32>(rdram, ctx);
    const u32 ids = _arg<1, u32>(rdram, ctx);
    const u32 looks = _arg<2, u32>(rdram, ctx);
    const s32 rule = _arg<3, s32>(rdram, ctx);
    const s32 wait = nm::ref<s32>(static_cast<u32>(ctx->r29) + 0x10u);
    const s32 r = match_slots_add_impl(n, ids, looks, rule, wait);
    _return<s32>(ctx, r);
}

// Export: records hook.
void exp_slots_on_records(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); match_slots_on_records_impl(); }
// Export: memory hook.
void exp_slots_on_memory(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); match_slots_on_memory_impl(); }
// Export: match setup hook.
void exp_slots_setup(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); match_slots_setup_impl(); }
// Export: after-match hook.
void exp_slots_after(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); match_slots_after_impl(); }
// Export: CPU hook for slot argument 0.
void exp_slots_cpu(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); match_slots_cpu_impl(_arg<0, s32>(rdram, ctx)); }
// Export: per-frame step hook.
void exp_slots_step(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); match_slots_step_impl(); }
// Export: HUD hook.
void exp_slots_hud(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); match_slots_hud_impl(); }
// Export: writes the QA words to the guest address in argument 0.
void exp_slots_qa(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); match_slots_qa_impl(_arg<0, u32>(rdram, ctx)); }
// Export: number of live slots (0 when not live).
void exp_slots_count(uint8_t*, recomp_context* ctx) { _return<s32>(ctx, g_ms_live ? ms.slots : 0); }
// Export: number of competitor slots.
void exp_slots_competitors(uint8_t*, recomp_context* ctx) { _return<s32>(ctx, ms.competitors); }
// Export: 1 if the given slot is a live ringside extra.
void exp_slots_is_extra(uint8_t* rdram, recomp_context* ctx) {
    const s32 s = _arg<0, s32>(rdram, ctx);
    _return<s32>(ctx, (g_ms_live && s >= 0 && s < ms.slots && ms.role[s] == MS_EXTRA) ? 1 : 0);
}
// Export: steps counted since the match began.
void exp_slots_steps(uint8_t*, recomp_context* ctx) { _return<s32>(ctx, ms.steps); }

}  // namespace

namespace native {

void bind_slots_share(const unsigned int* ptrs) {
    slots_bind_impl(ptrs);
}

// Direct native records hook.
void slots_on_records(void) {
    match_slots_on_records_impl();
}

// Direct native memory hook.
void slots_on_memory(void) {
    match_slots_on_memory_impl();
}

// Direct native match setup hook.
void slots_setup_direct(void) {
    match_slots_setup_impl();
}

// Direct native after-match hook.
void slots_after_direct(void) {
    match_slots_after_impl();
}

// Direct native per-frame step hook; does nothing unless the slots are live.
void slots_step_direct(void) {
    if (!g_ms_live) return;
    match_slots_step_impl();
}

// Direct native CPU hook for slot s; does nothing unless the slots are live.
void slots_cpu_direct(int32_t s) {
    if (!g_ms_live) return;
    match_slots_cpu_impl(s);
}

// 1 while the extra slots are live.
int slots_is_live() { return g_ms_live ? 1 : 0; }

// Direct native HUD hook.
void slots_hud_direct(void) {
    match_slots_hud_impl();
}

// Direct native form of the add-at request, taking host arrays of ids and costumes.
int slots_add_at_direct(int base, int n, const uint16_t* ids, const uint8_t* looks, int rule, int wait, int job) {
    return match_slots_add_at_host(base, n, ids, looks, rule, wait, job);
}

// Direct native form of the add request: extras start after the last occupied competitor slot.
int slots_add_direct(int n, const uint16_t* ids, const uint8_t* looks, int rule, int wait) {
    int base = 0;
    const P<s32> slot_wrestlers = nm::ptr<s32>(nm::addr::match_slot_superstars);
    for (int s = 0; s < 4; s++) if (static_cast<s32>(slot_wrestlers[s]) > 0) base = s + 1;
    return match_slots_add_at_host(base, n, ids, looks, rule, wait, MS_JOB_NONE);
}

// Direct native QA dump to guest address q.
void slots_qa_direct(uint32_t q) {
    match_slots_qa_impl(q);
}

// Number of live slots (0 when not live).
int slots_count() { return g_ms_live ? ms.slots : 0; }
// Number of competitor slots.
int slots_competitors() { return ms.competitors; }
// 1 if slot s is a live ringside extra.
int slots_is_extra(int s) { return (g_ms_live && s >= 0 && s < ms.slots && ms.role[s] == MS_EXTRA) ? 1 : 0; }
// Steps counted since the match began.
int slots_steps() { return ms.steps; }

}  // namespace native

// Registers the slot-model exports so the mod can call them by name.
void arcade_slots_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_slots_add_at", exp_slots_add_at);
    recomp::overlays::register_base_export("recomp_arcade_slots_add", exp_slots_add);
    recomp::overlays::register_base_export("recomp_arcade_slots_on_records", exp_slots_on_records);
    recomp::overlays::register_base_export("recomp_arcade_slots_on_memory", exp_slots_on_memory);
    recomp::overlays::register_base_export("recomp_arcade_slots_setup", exp_slots_setup);
    recomp::overlays::register_base_export("recomp_arcade_slots_after", exp_slots_after);
    recomp::overlays::register_base_export("recomp_arcade_slots_cpu", exp_slots_cpu);
    recomp::overlays::register_base_export("recomp_arcade_slots_step", exp_slots_step);
    recomp::overlays::register_base_export("recomp_arcade_slots_hud", exp_slots_hud);
    recomp::overlays::register_base_export("recomp_arcade_slots_qa", exp_slots_qa);
    recomp::overlays::register_base_export("recomp_arcade_slots_count", exp_slots_count);
    recomp::overlays::register_base_export("recomp_arcade_slots_competitors", exp_slots_competitors);
    recomp::overlays::register_base_export("recomp_arcade_slots_is_extra", exp_slots_is_extra);
    recomp::overlays::register_base_export("recomp_arcade_slots_steps", exp_slots_steps);
}
