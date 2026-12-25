// native_logic_rt.cpp -- native runtime & QA match services migrated from mod/src/logic.c:
//   - arcade_heap_service (extended heap region setup & periodic telemetry)
//   - ring_void_guard (+ qa_area_trace_step, qa_outfight_step)
//   - arcade_rr_hud (+ rr_hud_meters for >6-in-ring Royal Rumble power meters)
//   - qa_move_entry (+ Hollywood Hogan leg drop, Bret back-suplex / forced-move QA)
//   - qa_table_input (+ qa_headgrab_input)
//   - qa_bs_frame, qa_pspecial_pad/state, qa_ringstage_pad, qa_move_log, qa_camera_probe
#include "native_logic_rt.h"

#include <cstdint>
#include <cstring>

#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_log.h"
#include "nm_views.h"
#include "native_hd.h"
#include "native_hud_layout.h"
#include "native_logic_settings.h"
#include "native_slots.h"

int arcade_heap_test_native();
void arcade_heap_note_native(uint32_t low, uint32_t high, uint32_t big);
float native_ringstage_ground_at(float x, float z);
int native_ringstage_front();

namespace native {
s32 movex_chain_pick_direct(u32 w, s32 owner, s32 entry);
s32 movex_legdrop_entry_direct(s32 s);
s32 movex_qa_entry_direct(s32 late, s32 k);
s32 movex_qa_subs_direct(s32 s, s16* out, s32 max, s32 specials);
s32 movex_qa_own_direct(s32 s, s16* out, s32 max);
s32 movex_qa_same_place_direct(s32 a, s32 b);
}  // namespace native

namespace {

constexpr int NM_SLOTS_CAP = nm::consts::Slots::kMaxWideSlots;
constexpr int NM_SLOTS_MAX = nm::consts::Slots::kMaxEngineSlotCount;
constexpr int RR_LIVE      = 3;
constexpr int QA_MATCH     = 2;

constexpr u32 HEAP_MID         = 0x80910000u;
constexpr u32 HEAP_MID_UNITS   = 0x6F000u;
constexpr u32 HEAP_HIGH        = nm::consts::Memory::kHeapSecondRegionBase;
constexpr u32 HEAP_HIGH_UNITS  = 0xFFFFFFu;

constexpr u32 QA_STATE         = nm::addr::qa_state;
static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler);
static_assert(nm::view::Vec3fView::kStride == nm::consts::RecordSize::kVec3f);
static_assert(nm::view::HudSpriteView::kStride == nm::consts::RecordSize::kHudSprite);

constexpr u16 BTN_A  = 0x8000u;
constexpr u16 BTN_B  = 0x4000u;
constexpr u16 BTN_DU = 0x0800u;
constexpr u16 BTN_DL = 0x0200u;
constexpr u16 BTN_DR = 0x0100u;
constexpr u16 BTN_CU = 0x0008u;
constexpr u16 BTN_CD = 0x0004u;
constexpr u16 BTN_CR = 0x0001u;

// True when the address lies inside the emulated RAM window (mod-side data).
inline bool is_mod_ptr(u32 a) { return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd; }
// True when the address lies inside the emulated RAM window (game-side data).
inline bool game_ptr(u32 a) { return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd; }
// Typed view of slot s's wrestler record.
inline nm::view::WrestlerView wrestler(int s) { return nm::view::WrestlerView(nm::addr::wrestler_records)[s]; }
// Number of match slots from the HUD player-count byte; falls back to 4 when out of range.
inline int nm_slots() {
    const int n = static_cast<u8>(nm::hud_player_count());
    return (n < 1 || n > NM_SLOTS_CAP) ? nm::consts::Slots::kStockSlotCount : n;
}
// 1 when nobody occupies the slot (superstar id is 0xFFFF / -1).
inline int rr_absent(int s) { return static_cast<u16>(wrestler(s).superstar()) == nm::consts::Slots::kEmptySuperstar ? 1 : 0; }
// 1 when the slot is occupied and its eliminated bit is set.
inline int rr_out(int s) { return (!rr_absent(s) && (static_cast<u16>(wrestler(s).match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated)) ? 1 : 0; }
// 1 when the slot has no controller, i.e. it is CPU-driven.
inline int rr_cpu(int s) { return static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_controllers)[s]) == 0 ? 1 : 0; }

struct LogicRtShare {
    u32 rr_mode_addr;
    u32 qa_area_trace_addr;
    u32 qa_outfight_addr;
    u32 qa_of_a_addr;
    u32 qa_of_b_addr;
    u32 qa_of_wx_addr;
    u32 qa_of_stage_addr;
    u32 qa_void_off_addr;
    u32 dbg_void_drops_addr;
    u32 dbg_place_kept_addr;
    u32 qa_table_addr;
    u32 qa_headgrab_addr;
    u32 qa_pspecial_addr;
    u32 qa_ringstage_addr;
    u32 qa_bs_addr;
    u32 qa_fslot_addr;
    u32 qa_ffrom_addr;
    u32 qa_fto_addr;
    u32 qa_fas_addr;
    u32 qa_fcycle_addr;
    u32 qa_fsub_addr;
    u32 qa_forced_addr;
    u32 qa_last_entry_addr;
    u32 dbg_legdrops_addr;
    u32 qa_bs_tries_addr;
    u32 qa_bs_grabs_addr;
    u32 qa_bs_held_addr;
    u32 qa_stage_addr;
    u32 port_player_addr;
    u32 qa_cam_addr;
    u32 scratch_addr;
    u32 qa_gr_words_addr;
};

LogicRtShare g_sh{};
bool g_sh_ready = false;
nm::RemovalLog g_log;

// Appends text to the pending debug log line.
inline void removal_s(const char* s) { g_log.s(s); }
// Appends a number to the pending debug log line.
inline void removal_num(s32 v) { g_log.num(v); }
// Sends the pending debug log line.
inline void removal_say() { g_log.say(); }

// 1 while the arcade Rumble clock is live: shared mode is RR_LIVE, the front end is in a match and the
// Royal Rumble flag is set.
inline int rr_live() {
    if (!g_sh_ready) return 0;
    return static_cast<s32>(nm::ref<s32>(g_sh.rr_mode_addr)) == RR_LIVE &&
           static_cast<s32>(nm::front_end_mode()) == -2 &&
           (static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kEntrantRotation) != 0u;
}

// 1 when the float stored at the address is infinite or NaN (all exponent bits set).
inline int qa_fbad(u32 a) {
    const u32 bits = static_cast<u32>(static_cast<s32>(nm::view::Vec3iView(a).x()));
    return (bits & 0x7F800000u) == 0x7F800000u ? 1 : 0;
}
// Small polynomial sine used by the QA drivers; the angle is first folded into -pi/2..pi/2.
inline float qa_sin(float a) {
    constexpr float pi = 3.14159265f;
    while (a > pi) a -= 2.0f * pi;
    while (a < -pi) a += 2.0f * pi;
    if (a > pi * 0.5f) a = pi - a;
    else if (a < -pi * 0.5f) a = -pi - a;
    const float a2 = a * a;
    return a * (1.0f - a2 / 6.0f * (1.0f - a2 / 20.0f * (1.0f - a2 / 42.0f * (1.0f - a2 / 72.0f))));
}

// ---- 1. Extended heap service ----

// Adds a memory region to the game's heap: writes a block header of `units` and frees it into the free
// list.
void heap_add_region(u32 at, u32 units) {
    const nm::view::FreeBlockView blk(at);
    blk.next() = P<void>(0u);
    blk.units() = static_cast<s32>(units);
    blk.at<u32>(8) = 0u;
    blk.tag() = static_cast<s32>(0xCAFE4ABEu);
    nm::heap_blocks_in_use() += 1;
    native::mem_heap_free(static_cast<s32>(at + 16u));
}

// Size (in heap units) of the largest free block that lies below address `top`.
u32 heap_largest_below(u32 top) {
    u32 largest = 0u, first = static_cast<P<void>>(nm::heap_free_list()).a, p = first, n = 0u;
    do {
        const nm::view::FreeBlockView blk(p);
        const u32 u = static_cast<u32>(static_cast<s32>(blk.units()));
        if (p < top && u > largest) largest = u;
        p = static_cast<P<void>>(blk.next()).a;
    } while (p != first && ++n < 4000u);
    return largest;
}

// Test aid: allocates away the free blocks below `top` until the largest one is no bigger than keep +
// 1 units.
void heap_use_up(u32 top, u32 keep) {
    for (int i = 0; i < 1024; i++) {
        const u32 largest = heap_largest_below(top);
        if (largest <= keep + 1u) break;
        native::mem_heap_alloc((largest - keep - 1u) * 16u);
    }
}

int g_heap_regions_in = 0;
u32 g_heap_tick = 0u;

// Per-frame heap service. On first run adds the two extended heap regions (with optional test
// starvation), and every 900 calls reports low/high free totals and the largest low block.
void heap_service_impl(void) {
    if (!static_cast<P<void>>(nm::heap_free_list()).a) return;
    // One-time setup: add the mid and high regions; the test modes pre-fill parts of the heap.
    if (!g_heap_regions_in) {
        g_heap_regions_in = 1;
        const int test = arcade_heap_test_native();
        if (test == 3) heap_use_up(HEAP_MID, 1u);
        heap_add_region(HEAP_MID, HEAP_MID_UNITS);
        heap_add_region(HEAP_HIGH, HEAP_HIGH_UNITS);
        if (test == 1) heap_use_up(HEAP_HIGH, 1u);
        if (test == 2) heap_use_up(HEAP_HIGH, 0x800u);
    }
    // Periodic telemetry: walk the free list and total up the units below and above the high region.
    if (++g_heap_tick % 900u == 1u) {
        u32 low = 0u, high = 0u, big = 0u, p = static_cast<P<void>>(nm::heap_free_list()).a, first = p, n = 0u;
        do {
            const nm::view::FreeBlockView blk(p);
            const u32 u = static_cast<u32>(static_cast<s32>(blk.units()));
            if (p >= HEAP_HIGH) high += u;
            else { low += u; if (u > big) big = u; }
            p = static_cast<P<void>>(blk.next()).a;
        } while (p != first && ++n < 4000u);
        arcade_heap_note_native(low, high, big);
    }
}

// ---- 2. Ring-void guard + area trace + outfight QA ----

constexpr float VOID_EDGE = 300.0f;
constexpr u8 VOID_STEPS = 30u;
u8 g_void_steps[NM_SLOTS_CAP]{};
u16 g_qa_area_was[NM_SLOTS_CAP]{};
s16 g_qa_area_an[NM_SLOTS_CAP]{};
u8 g_under_n[NM_SLOTS_CAP]{};
u32 g_qa_of_n = 0u;
u32 g_qa_of_last_p = 0xFFFFFFFFu;

// True for the free-standing states in which the void guard may put a wrestler back on the floor.
inline int void_free_state(s32 st) { return st == 1 || st == 2 || st == 3 || st == 0x31 || st == 0x32; }

// QA area trace: for each wrestler logs move starts in states 85/86, optional "under the ring" and
// "floating" samples, and every change of his area word, with his and his target's state and position.
void qa_area_trace_step() {
    if (!g_sh_ready) return;
    const int qa_area_trace = nm::ref<s32>(g_sh.qa_area_trace_addr);
    if (!qa_area_trace || static_cast<u16>(nm::match_frames()) == 0xFFFFu) return;
    int n = native::slots_count();
    if (n < nm_slots()) n = nm_slots();
    if (n > NM_SLOTS_CAP) n = NM_SLOTS_CAP;
    for (int s = 0; s < n; s++) {
        const nm::view::WrestlerView r = wrestler(s);
        if (static_cast<u16>(r.superstar()) == nm::consts::Slots::kEmptySuperstar) { g_qa_area_was[s] = 0xFFFFu; continue; }
        const u16 a = r.area_bits();
        const float x = r.x(), y = r.y(), z = r.z();
        // Log a new animation number while in state 85 or 86.
        {
            const s16 an = r.anim_file();
            const s32 st = r.state();
            if (an != g_qa_area_an[s] && (st == 85 || st == 86)) {
                removal_s("areatr move f "); removal_num(static_cast<s32>(static_cast<u16>(nm::match_frames())));
                removal_s(" s "); removal_num(s); removal_s(" st "); removal_num(st);
                removal_s(" an "); removal_num(an); removal_s(" el "); removal_num(r.end_level());
                removal_s(" mk "); removal_num(r.flag_2fc());
                removal_s(" mv "); removal_num(r.move()); removal_s(" en "); removal_num(r.move_index());
                removal_s(" ow "); removal_num(r.move_owner());
                removal_s(" id "); removal_num(r.superstar_s());
                const u32 kept = is_mod_ptr(g_sh.dbg_place_kept_addr) ? static_cast<u32>(nm::ref<u32>(g_sh.dbg_place_kept_addr)) : 0u;
                removal_s(" kept "); removal_num(static_cast<s32>(kept));
                removal_s(" a "); removal_num(static_cast<s32>(a));
                removal_s(" x "); removal_num(static_cast<s32>(x));
                removal_s(" y "); removal_num(static_cast<s32>(y));
                removal_s(" z "); removal_num(static_cast<s32>(z)); removal_say();
            }
            g_qa_area_an[s] = an;
        }
        // Distance from ring centre (larger of |x|, |z|) for the floating and under-ring checks.
        const float ax = x < 0.0f ? -x : x, az = z < 0.0f ? -z : z, d = ax > az ? ax : az;
        const int fl = (qa_area_trace & 2) && y > 60.0f && d > 300.0f && (a & 3u);
        {
            const int un = (qa_area_trace & 4) && y < 45.0f && d < 230.0f;
            if (!un) g_under_n[s] = 0u;
            else if (g_under_n[s]++ % 30u == 0u) {
                removal_s("areatr under f "); removal_num(static_cast<s32>(static_cast<u16>(nm::match_frames())));
                removal_s(" s "); removal_num(s);
                removal_s(" a "); removal_num(static_cast<s32>(a)); removal_s(" st "); removal_num(r.state());
                removal_s(" pv "); removal_num(r.prev_state());
                removal_s(" an "); removal_num(r.anim_file()); removal_s(" fr "); removal_num(r.anim_frame());
                removal_s(" el "); removal_num(r.end_level());
                removal_s(" x "); removal_num(static_cast<s32>(x)); removal_s(" y "); removal_num(static_cast<s32>(y));
                removal_s(" z "); removal_num(static_cast<s32>(z));
                removal_s(" rx "); removal_num(static_cast<s32>(static_cast<float>(r.body_x())));
                removal_s(" rz "); removal_num(static_cast<s32>(static_cast<float>(r.body_z())));
                removal_s(" mv "); removal_num(r.move()); removal_s(" en "); removal_num(r.move_index());
                removal_s(" id "); removal_num(r.superstar_s());
                removal_say();
            }
        }
        // Log only when the area changed or he is flagged as floating.
        if (a == g_qa_area_was[s] && !fl) continue;
        const s32 t = r.target_slot();
        const nm::view::WrestlerView tr = (t >= 0 && t < NM_SLOTS_CAP) ? wrestler(t) : r;
        removal_s(fl && a == g_qa_area_was[s] ? "areatr float f " : "areatr f ");
        removal_num(static_cast<s32>(static_cast<u16>(nm::match_frames())));
        removal_s(" s "); removal_num(s);
        removal_s(" a "); removal_num(g_qa_area_was[s] == 0xFFFFu ? -1 : static_cast<s32>(g_qa_area_was[s]));
        removal_s(" > "); removal_num(static_cast<s32>(a));
        removal_s(" st "); removal_num(r.state()); removal_s(" pv "); removal_num(r.prev_state());
        removal_s(" an "); removal_num(r.anim_file()); removal_s(" fr "); removal_num(r.anim_frame());
        removal_s(" el "); removal_num(r.end_level()); removal_s(" mk "); removal_num(r.flag_2fc());
        removal_s(" x "); removal_num(static_cast<s32>(x)); removal_s(" y "); removal_num(static_cast<s32>(y));
        removal_s(" z "); removal_num(static_cast<s32>(z));
        removal_s(" gf "); removal_num(r.grab_flags());
        removal_s(" | tg "); removal_num(t); removal_s(" st "); removal_num(tr.state());
        removal_s(" an "); removal_num(tr.anim_file());
        removal_s(" el "); removal_num(tr.end_level()); removal_s(" a "); removal_num(static_cast<s32>(static_cast<u16>(tr.area_bits())));
        removal_s(" gf "); removal_num(tr.grab_flags());
        removal_s(" x "); removal_num(static_cast<s32>(static_cast<float>(tr.x())));
        removal_s(" z "); removal_num(static_cast<s32>(static_cast<float>(tr.z())));
        removal_say();
        g_qa_area_was[s] = a;
    }
}

// QA outside-fight driver: every qa_outfight frames of an active match, teleports the two chosen
// wrestlers to the next ringside test spot facing each other (or, in stage mode, puts slot B on the
// ramp or stage) and logs it.
void qa_outfight_step() {
    if (!g_sh_ready) return;
    const int qa_outfight = nm::ref<s32>(g_sh.qa_outfight_addr);
    if (!qa_outfight || static_cast<u16>(nm::match_frames()) == 0xFFFFu ||
        static_cast<s32>(nm::match_phase_counter()) != static_cast<s32>(nm::consts::MatchPhase::kLive)) return;
    const u32 mf = nm::match_frames();
    const u32 per = mf / static_cast<u32>(qa_outfight);
    if (mf < 300u || per == g_qa_of_last_p) return;
    const int qa_of_a = nm::ref<s32>(g_sh.qa_of_a_addr);
    const int qa_of_b = nm::ref<s32>(g_sh.qa_of_b_addr);
    const int qa_of_stage = nm::ref<s32>(g_sh.qa_of_stage_addr);
    const int qa_of_wx = nm::ref<s32>(g_sh.qa_of_wx_addr);
    const nm::view::WrestlerView ra = wrestler(qa_of_a), rb = wrestler(qa_of_b);
    const s32 sa = ra.state(), sb = rb.state();
    if (static_cast<u16>(ra.superstar()) == nm::consts::Slots::kEmptySuperstar ||
        static_cast<u16>(rb.superstar()) == nm::consts::Slots::kEmptySuperstar ||
        (!qa_of_stage && sa != 1 && sa != 2) || (sb != 1 && sb != 2)) return;
    // Six ringside test spots: x/z for each wrestler and their facings.
    static const s16 spot[6][6] = {
        {   40, -400,   40, -455, 2048,    0 },
        {   40, -400,   40, -345,    0, 2048 },
        {  150,  470,  150,  525,    0, 2048 },
        { -400,   60, -455,   60, 3072, 1024 },
        { -400,   60, -345,   60, 1024, 3072 },
        {  400, -400,  439, -439, 1536, 3584 }
    };
    const s16 west[6] = { static_cast<s16>(55 - qa_of_wx), 60, static_cast<s16>(-qa_of_wx), 60, 3072, 1024 };
    const s16* p = qa_of_wx > 0 ? west : spot[g_qa_of_n % 6u];
    // Stage variant: only slot B is moved, alternating between the ramp and the stage.
    if (qa_of_stage) {
        const float front = static_cast<float>(native_ringstage_front());
        const float z = (g_qa_of_n & 1u) ? front + 80.0f : 530.0f + 0.5f * (front - 530.0f);
        const float y = native_ringstage_ground_at(0.0f, z);
        rb.x() = 0.0f; rb.y() = 0.0f; rb.z() = z;
        const nm::view::Vec3fView hist(rb.addr() + static_cast<u32>(nm::field::Wrestler::body_x));
        for (int i = 0; i < 5; i++) { hist[i].x() = 0.0f; hist[i].y() = 0.0f; hist[i].z() = z; }
        rb.area_bits() = static_cast<u16>((static_cast<u16>(rb.area_bits()) & 0xF800u) | nm::consts::WrestlerFlags::AreaBits::kBit2);
        rb.facing() = 2048;
        removal_s("areatr put f "); removal_num(static_cast<s32>(mf));
        removal_s((g_qa_of_n & 1u) ? " the stage" : " the ramp"); removal_s(" z "); removal_num(static_cast<s32>(z));
        removal_s(" ground "); removal_num(static_cast<s32>(y)); removal_s(" slot "); removal_num(qa_of_b); removal_say();
        g_qa_of_n++; g_qa_of_last_p = per;
        return;
    }
    // Place both wrestlers, zero their height, mark them outside and make them target each other.
    for (int k = 0; k < 2; k++) {
        const nm::view::WrestlerView r = k ? rb : ra;
        const float x = static_cast<float>(p[k ? 2 : 0]), z = static_cast<float>(p[k ? 3 : 1]);
        r.x() = x; r.y() = 0.0f; r.z() = z;
        const nm::view::Vec3fView hist(r.addr() + static_cast<u32>(nm::field::Wrestler::body_x));
        for (int i = 0; i < 5; i++) { hist[i].x() = x; hist[i].y() = 0.0f; hist[i].z() = z; }
        r.area_bits() = static_cast<u16>((static_cast<u16>(r.area_bits()) & 0xF800u) | nm::consts::WrestlerFlags::AreaBits::kBit2);
        r.facing() = p[k ? 5 : 4];
        r.target_slot() = k ? qa_of_a : qa_of_b;
    }
    removal_s("areatr put f "); removal_num(static_cast<s32>(mf)); removal_s(" spot "); removal_num(static_cast<s32>(g_qa_of_n % 6u));
    removal_s(" slots "); removal_num(qa_of_a); removal_s(" "); removal_num(qa_of_b); removal_say();
    g_qa_of_n++; g_qa_of_last_p = per;
}

// Runs the two QA steps, then the void guard: a wrestler who stays 30 frames standing free in a ring
// area, above height 60 but beyond the ring edge, is dropped to the floor and marked as outside.
void ring_void_guard_impl() {
    qa_area_trace_step();
    qa_outfight_step();
    if (static_cast<u16>(nm::match_frames()) == 0xFFFFu || (g_sh_ready && static_cast<s32>(nm::ref<s32>(g_sh.qa_void_off_addr)) != 0)) return;
    for (int s = 0, n = nm_slots(); s < n; s++) {
        const nm::view::WrestlerView w = wrestler(s);
        const float x = w.x(), y = w.y(), z = w.z();
        const u16 area = static_cast<u16>(w.area_bits()) & 0x7FFu;
        const int off = !rr_absent(s) && (area == 1u || area == 2u) && y > 60.0f &&
                        (x > VOID_EDGE || x < -VOID_EDGE || z > VOID_EDGE || z < -VOID_EDGE) &&
                        void_free_state(w.state());
        if (!off) { g_void_steps[s] = 0u; continue; }
        if (++g_void_steps[s] < VOID_STEPS) continue;
        g_void_steps[s] = 0u;
        w.y() = 0.0f;
        const nm::view::Vec3fView hist(w.addr() + static_cast<u32>(nm::field::Wrestler::body_x));
        for (int i = 0; i < 6; i++) hist[i].y() = 0.0f;
        w.area_bits() = nm::consts::WrestlerFlags::AreaBits::kBit2;
        if (g_sh_ready && is_mod_ptr(g_sh.dbg_void_drops_addr)) {
            nm::ref<u32>(g_sh.dbg_void_drops_addr) += 1u;
        }
    }
}

// ---- 3. Royal Rumble HUD & >6-in-ring power meters ----

constexpr int RR_METERS_MAX = 12;
constexpr u32 HUD_REC       = nm::addr::player_hud_slots;
constexpr u32 HUD_BONE_SIZE = nm::consts::RecordSize::kBone;
constexpr u32 HUD_PART_SIZE = nm::consts::RecordSize::kModelPart;
constexpr u32 HUD_T_B78     = nm::addr::player_hud_icon_x;
constexpr u32 HUD_T_BD0     = nm::addr::player_hud_panel_start_x;
constexpr u32 HUD_T_BD8     = nm::addr::player_hud_panel_start_y;
constexpr u32 HUD_T_BE0     = nm::addr::player_hud_name_plate_x;
constexpr u32 HUD_T_BE8     = nm::addr::player_hud_name_plate_y;
constexpr u32 RR_HUD_OBJ[4] = {
    nm::addr::player_hud_panel_bones,
    nm::addr::player_hud_spirit_bar_bones,
    nm::addr::player_hud_name_plate_bones,
    nm::addr::hud_special_quad_bones,
};

s8 g_rrm_place[NM_SLOTS_CAP]{};
s8 g_rrm_pic[NM_SLOTS_CAP]{};
u16 g_rrm_who[NM_SLOTS_CAP]{};
int g_rrm_on = 0;
bool g_rrm_wide = false;
bool g_rrm_compact = false;

// Reads one entry of a per-place HUD layout table.
inline s16 hud_t(u32 table, int place) { return nm::ptr<s16>(table)[place]; }

// 1 when the HUD panel position tables hold the expected six-place layout this code was written
// against.
int hud_tables_here() {
    static const s16 x[6] = { 48, 48, 335, 335, 192, 192 };
    static const s16 y[6] = { 20, 203, 20, 203, 20, 203 };
    for (int p = 0; p < 6; p++) if (hud_t(HUD_T_BD0, p) != x[p] || hud_t(HUD_T_BD8, p) != y[p]) return 0;
    return 1;
}

// Fills the 24-byte HUD sprite placement block: position, zero anchor, scale and opaque white.
void write_hud_sprite(u32 sp, s16 x, s16 y, float sx, float sy) {
    const nm::view::HudSpriteView sv(sp);
    sv.x() = x;
    sv.y() = y;
    sv.anchor_x() = 0.0f;
    sv.anchor_y() = 0.0f;
    sv.scale_x() = sx;
    sv.scale_y() = sy;
    sv.red() = 0xFFu;
    sv.green() = 0xFFu;
    sv.blue() = 0xFFu;
    sv.alpha() = 0xFFu;
}

// Moves slot s's HUD (panel, name plate, icon and left/right frame orientation) to meter place p
// by rewriting its record and re-placing the quads using the active 6-place or 8-place wide layout.
void rrm_put(int s, int p, bool wide_8, bool compact_12) {
    if (!g_sh_ready || !is_mod_ptr(g_sh.scratch_addr)) return;
    const u32 rec = HUD_REC + 0xCu * static_cast<u32>(s);
    const u32 bone = HUD_BONE_SIZE * static_cast<u32>(s);
    const u32 part = HUD_PART_SIZE * static_cast<u32>(s);
    const u32 sp = g_sh.scratch_addr;
    const native::HudPlaceLayout hl = native::hud_place_layout(static_cast<u32>(p), wide_8, compact_12);

    // Keep panel graphic orientation (left-facing pad_a for places 0,1,4,5; right-facing pad_b for 2,3,6,7)
    // matched to the column so the controller letter badge never collides with the spirit bar fill.
    const int side = (p & 2) ? 1 : 0;
    int pad = rr_cpu(s) ? 0 : static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_controllers)[s]);
    if (pad < 0 || pad > 7) pad = 0;
    const s8 want_pic = static_cast<s8>(side | (pad << 1));
    if (g_rrm_pic[s] != want_pic) {
        const u32 pad_table = side ? nm::addr::hud_panel_picture_by_pad_b : nm::addr::hud_panel_picture_by_pad_a;
        const s32 pic_file = static_cast<s32>(static_cast<s8>(nm::ref<u8>(pad_table + static_cast<u32>(pad)))) + 0x340;
        const u32 pal_file = nm::ref<u16>(nm::addr::hud_palette_table + static_cast<u32>(pad * 4));
        const u32 pair_dst = nm::addr::hud_player_picture_copies + static_cast<u32>(s) * 8u;
        native::sls_load_picture_and_palette(P<void>(pair_dst),
                                             static_cast<s32>(static_cast<s16>(pic_file)),
                                             static_cast<s32>(static_cast<s16>(pal_file)));
        native::core_set_part_picture_pointers(static_cast<s32>(nm::addr::player_hud_panel_parts + part),
                                               static_cast<s32>(pair_dst));
        g_rrm_pic[s] = want_pic;
    }

    nm::ref<u8>(rec) = static_cast<u8>((static_cast<u8>(nm::ref<u8>(rec)) & 0xC0u) | static_cast<u32>(p & 0xF));
    nm::ref<s16>(rec + 8u) = hl.panel_x;
    nm::ref<s16>(rec + 0xAu) = hl.panel_y;
    write_hud_sprite(sp, hl.panel_x, hl.panel_y, 1.0f, 1.0f);
    native::maf_place_hud_quad_points(static_cast<s32>(nm::addr::player_hud_panel_bones + bone), static_cast<s32>(nm::addr::player_hud_panel_parts + part), static_cast<s32>(sp));
    write_hud_sprite(sp, hl.plate_x, hl.plate_y, 0.95f, 0.6f);
    native::maf_place_hud_quad_points(static_cast<s32>(nm::addr::player_hud_name_plate_bones + bone), static_cast<s32>(nm::addr::player_hud_name_plate_parts + part), static_cast<s32>(sp));
    nm::ptr<u8>(nm::addr::player_hud_palette_choice)[s] = 0x14u;
    write_hud_sprite(sp, hl.icon_x, hl.panel_y, 2.0f, 1.0f);
    native::maf_place_hud_quad_points(static_cast<s32>(nm::addr::player_hud_icon_bones + bone), static_cast<s32>(nm::addr::hud_player_quad3_parts + part), static_cast<s32>(sp));
}

// 1 when a Rumble slot should have a power meter: present, not eliminated, and not still showing a
// wrestler who is being swapped out.
int rrm_wants(int s) {
    const nm::view::WrestlerView w = wrestler(s);
    if (rr_absent(s) || rr_out(s)) return 0;
    const u16 who = w.rumble_entrant();
    if (((static_cast<u8>(w.run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kReplacementQueued) ||
         static_cast<s32>(w.state()) == static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn)) &&
        (static_cast<u16>(w.superstar()) != who || static_cast<u16>(nm::ptr<u16>(nm::addr::match_slot_entrants)[s]) != who)) return 0;
    return 1;
}

// Meter priority: human-controlled slots first, then the lower entrant index.
int rrm_before(int a, int b) {
    const int ha = !rr_cpu(a), hb = !rr_cpu(b);
    if (ha != hb) return ha;
    return static_cast<u8>(wrestler(a).rumble_index()) < static_cast<u8>(wrestler(b).rumble_index());
}

// Power meters for Rumbles with more than six in the ring: keeps up to 6 (4:3 / 16:10) or 8
// (16:9+ widescreen, top & bottom using the widescreen sides) on-screen meter places assigned
// to the wrestlers who most need them and hides the HUD of everyone else.
void rr_hud_meters() {
    const int slots = nm_slots();
    const int live = static_cast<s32>(nm::front_end_mode()) == -2 &&
                     (static_cast<u32>(static_cast<s32>(nm::match_flags())) & nm::consts::MatchFlags::kEntrantRotation) != 0u &&
                     static_cast<u16>(nm::match_frames()) != 0xFFFFu &&
                     slots > NM_SLOTS_MAX && hud_tables_here();
    if (!live) {
        g_rrm_on = 0;
        g_rrm_compact = false;
        native::hud_set_active_meter_count(0);
        return;
    }
    const bool wide_8 = native::hud_wide_8_active();
    const int max_meters = wide_8 ? 12 : 6;
    int active_want = 0;
    for (int s = 0; s < slots; s++) {
        if (rrm_wants(s)) active_want++;
    }
    if (active_want > max_meters) active_want = max_meters;
    native::hud_set_active_meter_count(active_want);
    const bool compact_12 = wide_8 && native::hud_compact_12_active();
    bool layout_changed = false;
    if (!g_rrm_on) {
        for (int s = 0; s < NM_SLOTS_CAP; s++) { g_rrm_place[s] = -1; g_rrm_pic[s] = -1; g_rrm_who[s] = 0u; }
        g_rrm_on = 1;
        g_rrm_wide = wide_8;
        g_rrm_compact = compact_12;
    } else if (g_rrm_wide != wide_8 || g_rrm_compact != compact_12) {
        g_rrm_wide = wide_8;
        g_rrm_compact = compact_12;
        layout_changed = true;
    }
    u8 used[RR_METERS_MAX]{};
    // Keep existing assignments that are still valid, re-placing any whose HUD record drifted or
    // when the aspect ratio / compact-12 mode switched.
    for (int s = 0; s < slots; s++) {
        const int p = g_rrm_place[s];
        if (p < 0) continue;
        if (p >= max_meters || (!compact_12 && p >= 10) || !rrm_wants(s) || static_cast<u16>(wrestler(s).rumble_entrant()) != g_rrm_who[s]) {
            g_rrm_place[s] = -1;
            continue;
        }
        used[p] = 1u;
        if (layout_changed || (static_cast<u8>(nm::ref<u8>(HUD_REC + 0xCu * static_cast<u32>(s))) & 0xFu) != static_cast<u32>(p)) {
            rrm_put(s, p, wide_8, compact_12);
        }
    }
    // Populate exact stock 4:3 corners first (0=Top-Left, 3=Bottom-Right, 1=Bottom-Left, 2=Top-Right),
    // then stock 6-man center (4, 5), and ONLY spill into widescreen outer wings (8, 6, 9, 7) and
    // compact inner-right (10, 11) when active participants exceed the classic 4:3 layout capacity!
    static constexpr int kPlaceOrder[12] = { 0, 3, 1, 2, 4, 5, 8, 6, 9, 7, 10, 11 };
    const int avail_places = wide_8 ? (compact_12 ? 12 : 10) : 6;
    // Hand free places to waiting slots in priority order; a waiting human may take over the
    // lowest-priority CPU meter.
    for (;;) {
        int best = -1;
        for (int s = 0; s < slots; s++)
            if (g_rrm_place[s] < 0 && rrm_wants(s) && (best < 0 || rrm_before(s, best))) best = s;
        if (best < 0) break;
        int p = -1;
        for (int oi = 0; oi < avail_places; ++oi) {
            const int cand = kPlaceOrder[oi];
            if (cand < max_meters && !used[cand]) { p = cand; break; }
        }
        if (p < 0) {
            if (rr_cpu(best)) break;
            int last = -1;
            for (int s = 0; s < slots; s++)
                if (g_rrm_place[s] >= 0 && rr_cpu(s) && (last < 0 || rrm_before(last, s))) last = s;
            if (last < 0) break;
            p = g_rrm_place[last];
            g_rrm_place[last] = -1;
        }
        used[p] = 1u;
        g_rrm_place[best] = static_cast<s8>(p);
        g_rrm_who[best] = wrestler(best).rumble_entrant();
        rrm_put(best, p, wide_8, compact_12);
    }
    // Hide the HUD objects (including SPECIAL/DANGER quad) of slots that have no place.
    for (int s = 0; s < slots; s++) {
        if (g_rrm_place[s] >= 0) continue;
        for (int k = 0; k < 4; k++) {
            const u32 inst = static_cast<P<void>>(nm::view::BoneView(RR_HUD_OBJ[k] + HUD_BONE_SIZE * static_cast<u32>(s)).draw_object()).a;
            if (game_ptr(inst)) {
                const nm::view::DrawObjectView dobj(inst);
                dobj.flags() = static_cast<s32>(static_cast<u32>(static_cast<s32>(dobj.flags())) | nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
            }
        }
    }
}

// Per-frame Rumble HUD: runs the slot HUD update and the meters, then in a live arcade Rumble hides
// the HUD of empty slots and of slots whose next wrestler has not loaded yet.
void rr_hud_impl() {
    native::slots_hud_direct();
    rr_hud_meters();
    if (!rr_live()) return;
    for (int s = 0, slots = nm_slots(); s < slots; s++) {
        const nm::view::WrestlerView w = wrestler(s);
        const u16 who = w.rumble_entrant();
        const int unloaded = (((static_cast<u8>(w.run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kReplacementQueued) ||
                               static_cast<s32>(w.state()) == static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn)) &&
                              (static_cast<u16>(w.superstar()) != who || static_cast<u16>(nm::ptr<u16>(nm::addr::match_slot_entrants)[s]) != who)) ? 1 : 0;
        if (!rr_absent(s) && !unloaded) continue;
        for (int k = 0; k < 4; k++) {
            const u32 inst = static_cast<P<void>>(nm::view::BoneView(RR_HUD_OBJ[k] + HUD_BONE_SIZE * static_cast<u32>(s)).draw_object()).a;
            if (game_ptr(inst)) {
                const nm::view::DrawObjectView dobj(inst);
                dobj.flags() = static_cast<s32>(static_cast<u32>(static_cast<s32>(dobj.flags())) | nm::consts::WrestlerFlags::Misc::kDrawObjectHidden);
            }
        }
    }
}

// ---- 4. Bret back-suplex QA, table/headgrab QA, move entry + leg drop ----

constexpr s32 QA_BS_ENTRY = 73;
constexpr s16 LEGDROP_DOWN = 300;

int g_qa_bs_wait = 300;
int g_qa_bs_slot = -1;
int g_qa_bs_held = 0;

// 1 when a wrestler is usable for the back-suplex test: standing (or dazed, if allowed), with a valid
// position inside the ring.
int qa_bs_free(nm::view::WrestlerView w, int dazed_ok) {
    const u32 st = static_cast<u32>(static_cast<s32>(w.prev_state())) & 0xFFFFu;
    if (qa_fbad(w.addr() + static_cast<u32>(nm::field::Wrestler::x)) || qa_fbad(w.addr() + static_cast<u32>(nm::field::Wrestler::z))) return 0;
    const float x = w.x(), z = w.z();
    const int ok = (st == 1u || st == 3u || (dazed_ok && (st == 34u || st == 35u))) ? 1 : 0;
    return (ok && x > -205.0f && x < 205.0f && z > -205.0f && z < 205.0f && (x != 0.0f || z != 0.0f)) ? 1 : 0;
}

// 1 when slot s is in grapple state 80 with a dazed wrestler close in front of him and facing the same
// way (a back grapple).
int qa_bs_back_grapple(int s) {
    if (s < 0 || s >= NM_SLOTS_CAP) return 0;
    const nm::view::WrestlerView w = wrestler(s);
    if ((static_cast<u32>(static_cast<s32>(w.prev_state())) & 0xFFFFu) != 80u ||
        qa_fbad(w.addr() + static_cast<u32>(nm::field::Wrestler::x)) ||
        qa_fbad(w.addr() + static_cast<u32>(nm::field::Wrestler::z))) return 0;
    for (int v = 0; v < nm_slots(); v++) {
        const nm::view::WrestlerView vw = wrestler(v);
        const u32 vst = static_cast<u32>(static_cast<s32>(vw.prev_state())) & 0xFFFFu;
        if (v == s || (vst != 34u && vst != 35u) ||
            qa_fbad(vw.addr() + static_cast<u32>(nm::field::Wrestler::x)) ||
            qa_fbad(vw.addr() + static_cast<u32>(nm::field::Wrestler::z))) continue;
        const float dx = static_cast<float>(vw.x()) - static_cast<float>(w.x());
        const float dz = static_cast<float>(vw.z()) - static_cast<float>(w.z());
        const s32 df = (static_cast<s32>(vw.facing()) - static_cast<s32>(w.facing())) & 4095;
        if (dx * dx + dz * dz < 70.0f * 70.0f && (df < 341 || df > 4096 - 341)) return 1;
    }
    return 0;
}

// Back-suplex QA, once per frame for slot s: records whether a back grapple is held, and every so
// often teleports s directly behind a suitable opponent (dazed ones first) facing his back.
void qa_bs_frame_impl(int s) {
    const nm::view::WrestlerView w = wrestler(s);
    g_qa_bs_slot = s;
    const int held = qa_bs_back_grapple(s);
    if (held && !g_qa_bs_held && g_sh_ready) {
        nm::ref<u32>(g_sh.qa_bs_grabs_addr) += 1u;
    }
    g_qa_bs_held = held;
    if (g_sh_ready && is_mod_ptr(g_sh.qa_bs_held_addr)) nm::ref<s32>(g_sh.qa_bs_held_addr) = held;
    if (--g_qa_bs_wait > 0 || !qa_bs_free(w, 0)) return;
    // Pass 0 only accepts dazed opponents, pass 1 anyone usable.
    const P<s32> elim_sec = nm::ptr<s32>(nm::addr::slot_elimination_seconds);
    for (int pass = 0; pass < 2; pass++) for (int v = 0; v < nm_slots(); v++) {
        const nm::view::WrestlerView vw = wrestler(v);
        const u32 vst = static_cast<u32>(static_cast<s32>(vw.prev_state())) & 0xFFFFu;
        if (v == s || static_cast<s32>(elim_sec[v]) != -1 || !qa_bs_free(vw, 1)) continue;
        if (pass == 0 && vst != 34u && vst != 35u) continue;
        const s32 fc = vw.facing();
        const float f = static_cast<float>(fc) * (6.2831853f / 4096.0f), sn = qa_sin(f), cs = qa_sin(f + 1.5707963f);
        const float x = static_cast<float>(vw.x()) - 55.0f * sn;
        const float z = static_cast<float>(vw.z()) - 55.0f * cs;
        w.x() = x; w.z() = z;
        const nm::view::Vec3fView hist(w.addr() + static_cast<u32>(nm::field::Wrestler::body_x));
        for (int i = 0; i < 6; i++) { hist[i].x() = x; hist[i].z() = z; }
        w.facing() = fc;
        if (g_sh_ready) nm::ref<u32>(g_sh.qa_bs_tries_addr) += 1u;
        g_qa_bs_wait = 120;
        return;
    }
    g_qa_bs_wait = 20;
}

// Head-grab QA input for slot 0: when slot 1 is lying down, places slot 0 beyond his head for 24
// frames and taps A (or B in mode 2) near the end. Returns 1 while it is driving the pad.
int qa_headgrab_input(u16* held, u16* pressed) {
    static int t = 0, wait = 120;
    static float px = 0.0f, py = 0.0f, pz = 0.0f;
    static s32 pf = 0;
    const nm::view::WrestlerView me = wrestler(0), v = wrestler(1);
    const u32 st = static_cast<u32>(static_cast<s32>(me.prev_state())) & 0xFFFFu;
    const u32 vst = static_cast<u32>(static_cast<s32>(v.prev_state())) & 0xFFFFu;
    const int qa_headgrab = g_sh_ready ? static_cast<int>(nm::ref<s32>(g_sh.qa_headgrab_addr)) : 0;
    // Active: hold the position and press the button on the last frames.
    if (t > 0) {
        t--;
        if ((vst != 49u && vst != 50u) || (st != 1u && st != 2u && st != 3u)) { t = 0; return 0; }
        me.x() = px; me.y() = py; me.z() = pz;
        const nm::view::Vec3fView hist(me.addr() + static_cast<u32>(nm::field::Wrestler::body_x));
        for (int i = 0; i < 6; i++) { hist[i].x() = px; hist[i].y() = py; hist[i].z() = pz; }
        me.facing() = pf;
        const u16 bt = (qa_headgrab == 2) ? BTN_B : BTN_A;
        if (t == 2 || t == 1) { *held = bt; if (t == 2) *pressed = bt; }
        return 1;
    }
    // Idle: wait, then pick the spot 110 units out along the downed wrestler's facing.
    if (--wait > 0) return 0;
    if ((vst != 49u && vst != 50u) || (st != 1u && st != 2u && st != 3u)) return 0;
    if (qa_fbad(v.addr() + static_cast<u32>(nm::field::Wrestler::x)) ||
        qa_fbad(v.addr() + static_cast<u32>(nm::field::Wrestler::y)) ||
        qa_fbad(v.addr() + static_cast<u32>(nm::field::Wrestler::z))) return 0;
    const s32 f = static_cast<s32>(v.facing()) & 4095;
    const float a = static_cast<float>(f) * (6.2831853f / 4096.0f), sn = qa_sin(a), cs = qa_sin(a + 1.5707963f);
    px = static_cast<float>(v.x()) - 110.0f * sn;
    py = v.y();
    pz = static_cast<float>(v.z()) - 110.0f * cs;
    pf = f;
    t = 24; wait = 150;
    return 0;
}

// QA pad override for slot 0. Runs the head-grab test if enabled; otherwise the table test: mode 4
// places both wrestlers by the backstage table and taps A, other modes teleport slot 0 around and hold
// a D-pad direction with C-up. Returns 1 when `held`/`pressed` were supplied.
int qa_table_input_impl(s32 slot, u16* held, u16* pressed) {
    static int t = 0, k = 0;
    static int s = 0, wait3 = 240, wait = 300;
    if (!g_sh_ready) return 0;
    const s32 mode = nm::front_end_mode();
    const u16 mf = nm::match_frames();
    if (static_cast<s32>(nm::ref<s32>(g_sh.qa_headgrab_addr)) && slot == 0 && (mode == -2 || mode == -6) && mf != 0xFFFFu && mf >= 120u) {
        return qa_headgrab_input(held, pressed);
    }
    const int qa_table = nm::ref<s32>(g_sh.qa_table_addr);
    if (!qa_table || slot != 0 || (mode != -2 && mode != -6) || mf == 0xFFFFu || mf < 120u) return 0;
    const nm::view::WrestlerView w = wrestler(0);
    // Mode 4: needs the table intact; place both men beside it, then tap A on set frames.
    if (qa_table == 4) {
        if (!(static_cast<u8>(nm::backstage_intact_bits()) & 4u)) { s = 0; return 0; }
        const nm::view::WrestlerView v = wrestler(1);
        if (s == 0) {
            if (--wait3 > 0) return 0;
            const u32 st = static_cast<u32>(static_cast<s32>(w.prev_state())) & 0xFFFFu;
            const u32 vst = static_cast<u32>(static_cast<s32>(v.prev_state())) & 0xFFFFu;
            if ((st != 1u && st != 2u && st != 3u) || (vst != 1u && vst != 2u && vst != 3u) ||
                qa_fbad(w.addr() + static_cast<u32>(nm::field::Wrestler::x)) ||
                qa_fbad(v.addr() + static_cast<u32>(nm::field::Wrestler::x))) return 0;
            for (int m = 0; m < 2; m++) {
                const nm::view::WrestlerView o = m ? v : w;
                const float x = m ? 25.0f : -20.0f, y = 90.0f, z = -530.0f;
                o.x() = x; o.y() = y; o.z() = z;
                const nm::view::Vec3fView hist(o.addr() + static_cast<u32>(nm::field::Wrestler::body_x));
                for (int i = 0; i < 6; i++) { hist[i].x() = x; hist[i].y() = y; hist[i].z() = z; }
                o.facing() = m ? 3072 : 1024;
                o.area_bits() = 0x40u;
            }
            nm::ref<u32>(g_sh.qa_forced_addr) += 1u;
            s = 1; *held = 0u; *pressed = 0u;
            return 1;
        }
        s++;
        *held = 0u; *pressed = 0u;
        if (s == 4 || s == 12 || s == 20) { *held = BTN_A; *pressed = BTN_A; }
        if (s > 60) { s = 0; wait3 = 120; }
        return 1;
    }
    // Other modes: hold the direction plus C-up for 45 frames after each placement.
    if (t > 0) {
        t--;
        *held = (k & 1) ? BTN_DR : BTN_DL;
        if (t == 44) *pressed = BTN_CU;
        *held |= BTN_CU;
        return 1;
    }
    const u32 st = static_cast<u32>(static_cast<s32>(w.prev_state())) & 0xFFFFu;
    if (--wait > 0 || (st != 1u && st != 2u && st != 3u) ||
        qa_fbad(w.addr() + static_cast<u32>(nm::field::Wrestler::x)) ||
        qa_fbad(w.addr() + static_cast<u32>(nm::field::Wrestler::z))) return 0;
    k++;
    const float x = (k & 1) ? -190.0f : 190.0f, z = ((k >> 1) & 1) ? -500.0f : -650.0f;
    const s32 fc = (k & 1) ? 1024 : 3072;
    w.x() = x; w.y() = 0.0f; w.z() = z;
    const nm::view::Vec3fView hist(w.addr() + static_cast<u32>(nm::field::Wrestler::body_x));
    for (int i = 0; i < 6; i++) { hist[i].x() = x; hist[i].y() = 0.0f; hist[i].z() = z; }
    w.area_bits() = nm::consts::WrestlerFlags::AreaBits::kBit2;
    w.facing() = fc;
    nm::ref<u32>(g_sh.qa_forced_addr) += 1u;
    t = 45; wait = 200;
    return 0;
}

// Finds the nearest wrestler within 140 units who is lying down (or flagged as down) for a leg drop;
// returns his record address or 0.
u32 legdrop_man(u32 w_addr) {
    const nm::view::WrestlerView w(w_addr);
    u32 best = 0u;
    float bd = 140.0f * 140.0f;
    for (int i = 0; i < nm_slots(); i++) {
        const nm::view::WrestlerView v = wrestler(i);
        if (v.addr() == w_addr || static_cast<u16>(v.superstar()) == nm::consts::Slots::kEmptySuperstar) continue;
        const u32 st = static_cast<u32>(static_cast<s32>(v.state())) & 0xFFFFu;
        if (st != 49u && st != 50u && !(static_cast<u16>(v.flags_80()) & 8u)) continue;
        if (qa_fbad(v.addr() + static_cast<u32>(nm::field::Wrestler::body_x)) ||
            qa_fbad(v.addr() + static_cast<u32>(nm::field::Wrestler::body_z))) continue;
        const float dx = static_cast<float>(v.body_x()) - static_cast<float>(w.body_x());
        const float dz = static_cast<float>(v.body_z()) - static_cast<float>(w.body_z());
        const float d = dx * dx + dz * dz;
        if (d < bd) { bd = d; best = v.addr(); }
    }
    return best;
}

// 1 when wrestler w stands on the head side of the downed wrestler v (the side depends on whether v
// lies face up or face down).
int legdrop_at_head(u32 w_addr, u32 v_addr) {
    const nm::view::WrestlerView w(w_addr), v(v_addr);
    const float ux = static_cast<float>(v.body_x()) - static_cast<float>(w.body_x());
    const float uz = static_cast<float>(v.body_z()) - static_cast<float>(w.body_z());
    const float a = static_cast<float>(static_cast<s32>(v.facing()) & 4095) * (6.2831853f / 4096.0f);
    const float dot = ux * qa_sin(a) + uz * qa_sin(a + 1.5707963f);
    return (static_cast<u16>(v.flags_8a()) & 1u) ? (dot < 0.0f ? 1 : 0) : (dot > 0.0f ? 1 : 0);
}

// Move-entry override. Turns the two running-attack entries into the leg drop when the owner has it,
// is in special and stands at a downed man's head; then applies the QA overrides (back-suplex entry,
// forced entry range, cycling or substituted entries). Returns the entry to use.
s32 move_entry_impl(u32 w_addr, s32 owner, s32 entry) {
    const nm::view::WrestlerView w(w_addr);
    // Leg drop: spend the special, set the timers, keep the victim down long enough and return the
    // leg-drop entry.
    const s32 le = native::movex_legdrop_entry_direct(static_cast<s8>(owner));
    if (le > 0 && (static_cast<s16>(entry) == 209 || static_cast<s16>(entry) == 210) && (static_cast<u8>(w.meter_flags()) & 6u)) {
        const u32 v_addr = legdrop_man(w_addr);
        if (v_addr && legdrop_at_head(w_addr, v_addr)) {
            const nm::view::WrestlerView v(v_addr);
            if (!native::logic_always_special_applies(w_addr)) {
                w.meter_flags() &= static_cast<u8>(~6u);
                w.spirit() = 50;
                w.special_timer() = 120;
            }
            if (static_cast<s16>(v.down_timer()) < LEGDROP_DOWN) v.down_timer() = LEGDROP_DOWN;
            if (g_sh_ready) nm::ref<u32>(g_sh.dbg_legdrops_addr) += 1u;
            return le;
        }
    }
    if (!g_sh_ready) return entry;
    // QA bookkeeping and the forced back suplex.
    if (static_cast<s32>(nm::ref<s32>(g_sh.qa_headgrab_addr)) && static_cast<s8>(owner) == 0) {
        const u32 prev = nm::ref<u32>(g_sh.qa_last_entry_addr);
        nm::ref<u32>(g_sh.qa_last_entry_addr) = (((prev >> 16) + 1u) << 16) | (static_cast<u32>(entry) & 0xFFFFu);
    }
    if (static_cast<s32>(nm::ref<s32>(g_sh.qa_bs_addr)) && static_cast<s8>(owner) == g_qa_bs_slot &&
        static_cast<s16>(entry) < 292 && qa_bs_back_grapple(g_qa_bs_slot)) {
        nm::ref<u32>(g_sh.qa_forced_addr) += 1u;
        return QA_BS_ENTRY;
    }
    // Forced-move QA: applies only to the chosen slot and to entries inside the chosen range.
    const int qa_fslot = nm::ref<s32>(g_sh.qa_fslot_addr);
    const int qa_ffrom = nm::ref<s32>(g_sh.qa_ffrom_addr);
    const int qa_fto   = nm::ref<s32>(g_sh.qa_fto_addr);
    if (qa_fslot > 0 && static_cast<s8>(owner) == qa_fslot - 1 &&
        static_cast<s16>(entry) >= qa_ffrom && static_cast<s16>(entry) <= qa_fto) {
        const nm::view::WrestlerView me = wrestler(qa_fslot - 1);
        const u32 st = static_cast<u32>(static_cast<s32>(me.prev_state())) & 0xFFFFu;
        const int grab = (st == 80u || st == 81u) ? 1 : 0;
        int near_man = 0;
        for (int v = 0; v < nm_slots() && !near_man; v++) {
            const nm::view::WrestlerView vw = wrestler(v);
            if (vw.addr() == me.addr() ||
                qa_fbad(vw.addr() + static_cast<u32>(nm::field::Wrestler::x)) ||
                qa_fbad(vw.addr() + static_cast<u32>(nm::field::Wrestler::z))) continue;
            const float dx = static_cast<float>(vw.x()) - static_cast<float>(me.x());
            const float dz = static_cast<float>(vw.z()) - static_cast<float>(me.z());
            near_man = (dx * dx + dz * dz < 80.0f * 80.0f) ? 1 : 0;
        }
        // Cycle mode: step through entries, but only from a grapple with someone close.
        const int qa_fcycle = nm::ref<s32>(g_sh.qa_fcycle_addr);
        if (qa_fcycle > 0) {
            if (!grab || !near_man) return entry;
            const u32 forced = nm::ref<u32>(g_sh.qa_forced_addr);
            const s32 e = native::movex_qa_entry_direct(qa_fcycle, static_cast<s32>(forced));
            nm::ref<u32>(g_sh.qa_forced_addr) = forced + 1u;
            return e >= 0 ? e : entry;
        }
        const int qa_fsub = nm::ref<s32>(g_sh.qa_fsub_addr);
        const int qa_fas  = nm::ref<s32>(g_sh.qa_fas_addr);
        // Substitute mode: build the candidate list once, then swap in the next candidate that fits
        // the same situation.
        if (qa_fsub) {
            static s16 subs[64]{};
            static s32 nsub = -1, next = 0;
            if (nsub < 0) {
                if (qa_fsub == 4) { subs[0] = static_cast<s16>(qa_fas); nsub = 1; }
                else nsub = (qa_fsub == 3)
                    ? native::movex_qa_own_direct(qa_fslot - 1, subs, 64)
                    : native::movex_qa_subs_direct(qa_fslot - 1, subs, 64, qa_fsub == 2 ? 1 : 0);
                nm::ref<u32>(QA_STATE + 0x344u) = static_cast<u32>(nsub);
                const P<u16> qa_subs = nm::ptr<u16>(QA_STATE + 0x348u);
                for (s32 k = 0; k < nsub && k < 24; k++) qa_subs[k] = static_cast<u16>(subs[k]);
            }
            if (nsub <= 0 || (grab && !near_man) || static_cast<s16>(entry) >= 292) return entry;
            for (s32 k = 0; k < nsub; k++) {
                const s32 t = subs[(next + k) % nsub];
                if (t != static_cast<s16>(entry) && !native::movex_qa_same_place_direct(static_cast<s16>(entry), t)) continue;
                next = (next + k + 1) % nsub;
                const u32 forced = nm::ref<u32>(g_sh.qa_forced_addr);
                nm::ref<u32>(g_sh.qa_forced_addr) = ((forced & 0xFFFFu) + 1u) | (static_cast<u32>(t) << 16);
                return t;
            }
            return entry;
        }
        nm::ref<u32>(g_sh.qa_forced_addr) += 1u;
        return qa_fas;
    }
    return entry;
}

// Runs the override above and then lets the move-chain picker have the final say.
s32 qa_move_entry_impl(u32 w, s32 owner, s32 entry) {
    return native::movex_chain_pick_direct(w, static_cast<s8>(owner), move_entry_impl(w, owner, entry));
}

// ---- 5. QA pad/state/probe drivers ----

int g_qps_step = 0, g_qps_t = 300, g_qps_wait = 0, g_qps_tries = 0;

// Teleports a wrestler: writes position to all of his position copies and sets his facing.
void qps_put(nm::view::WrestlerView w, float x, float y, float z, s32 f) {
    w.x() = x; w.y() = y; w.z() = z;
    const nm::view::Vec3fView hist(w.addr() + static_cast<u32>(nm::field::Wrestler::body_x));
    for (int i = 0; i < 6; i++) { hist[i].x() = x; hist[i].y() = y; hist[i].z() = z; }
    w.facing() = f;
}

// Ring/stage QA pad driver: ORs scripted buttons into the player's pad, either a timed pattern, a walk
// up the ramp toward the stage, or an attack pattern once on the stage.
void qa_ringstage_pad_impl() {
    if (!g_sh_ready) return;
    const u16 mf = nm::match_frames();
    const s32 m = nm::front_end_mode();
    if ((m != -6 && m != -2) || mf == 0xFFFFu || mf < 60u || nm_slots() < 2) return;
    const int qa_ringstage = nm::ref<s32>(g_sh.qa_ringstage_addr);
    const u32 p0 = static_cast<u32>(static_cast<s32>(nm::ref<s32>(g_sh.port_player_addr)));
    const nm::view::WrestlerView me = wrestler(0);
    const nm::view::OSContPadView pad(nm::addr::controller_read_pads + 6u * p0);
    const float x = me.x(), y = me.y(), z = me.z();
    u16 b = 0u;
    if (qa_ringstage & 2) {
        const int t = mf % 900;
        if (t >= 320 && t < 332) b |= BTN_A;
        if (t >= 392 && t < 410) b |= BTN_CD;
        if (t >= 540 && t < 780) b |= BTN_DU | BTN_CD;
    } else if (z < static_cast<float>(native_ringstage_front()) + 60.0f) {
        b |= BTN_DU;
        if (x > 30.0f) b |= BTN_DL; else if (x < -30.0f) b |= BTN_DR;
        if (y >= 60.0f) { if (z > 175.0f && (mf % 90u) < 10u) b |= BTN_CU; }
        else if (z > 300.0f) b |= BTN_CD;
    } else if (qa_ringstage & 8) {
        const int t = mf % 240;
        if (t < 10) b |= BTN_A;
        if (t >= 60 && t < 70) b |= BTN_B;
        if ((qa_ringstage & 16) && t >= 120 && t < 130) b |= BTN_A;
        if ((qa_ringstage & 16) && t >= 180 && t < 195) b |= BTN_CD;
    }
    pad.button() |= b;
}

// Player-special QA pad driver for slot 0 against slot 1: optional orbiting debug camera, keeping the
// opponent dazed, a C-right stick-direction cycle, and a state machine that closes in, grapples and
// fires the special.
void qa_pspecial_pad_impl() {
    if (!g_sh_ready) return;
    const u16 mf = nm::match_frames();
    if (static_cast<s32>(nm::ref<s32>(g_sh.qa_stage_addr)) != QA_MATCH || static_cast<s32>(nm::front_end_mode()) != -6 || mf == 0xFFFFu || nm_slots() < 2) return;
    const int qa_pspecial = nm::ref<s32>(g_sh.qa_pspecial_addr);
    const u32 p0 = static_cast<u32>(static_cast<s32>(nm::ref<s32>(g_sh.port_player_addr)));
    const nm::view::WrestlerView me = wrestler(0), v = wrestler(1);
    const nm::view::OSContPadView pad(nm::addr::controller_read_pads + 6u * p0);
    if (qa_fbad(me.addr() + static_cast<u32>(nm::field::Wrestler::x)) ||
        qa_fbad(me.addr() + static_cast<u32>(nm::field::Wrestler::z)) ||
        qa_fbad(v.addr() + static_cast<u32>(nm::field::Wrestler::x)) ||
        qa_fbad(v.addr() + static_cast<u32>(nm::field::Wrestler::z))) return;
    const float mx = me.x(), mz = me.z();
    float vx = v.x(), vz = v.z();
    // Bit 16: orbit a debug camera around the pair.
    if ((qa_pspecial & 16) && is_mod_ptr(g_sh.qa_cam_addr)) {
        const float a = static_cast<float>((mf / 120u) % 3u) * 2.0943951f + 0.5f;
        const float cx = (mx + vx) * 0.5f, cz = (mz + vz) * 0.5f;
        const float y = qa_fbad(v.addr() + static_cast<u32>(nm::field::Wrestler::y)) ? 0.0f : static_cast<float>(v.y());
        const P<f32> cam = nm::ptr<f32>(g_sh.qa_cam_addr);
        cam[0] = 1.0f;
        cam[1] = cx + 210.0f * qa_sin(a);
        cam[2] = y + 150.0f;
        cam[3] = cz + 210.0f * qa_sin(a + 1.5707963f);
        cam[4] = cx;
        cam[5] = y + 25.0f;
        cam[6] = cz;
    }
    // Bit 32: keep the opponent dazed.
    if (qa_pspecial & 32) {
        v.stamina() = 0;
        if (!(static_cast<u8>(v.meter_flags()) & 1u)) {
            v.spirit() = 0; v.special_timer() = 300;
            v.meter_flags() |= 1u;
        }
    }
    // Bit 64: every so often hold C-right with the stick in the next of four directions.
    if ((qa_pspecial & 64) && mf >= 240u) {
        static int wait = 60, push = 0, n = 0;
        const u32 st0 = static_cast<u32>(static_cast<s32>(me.prev_state())) & 0xFFFFu;
        if (push > 0) {
            push--;
            pad.button() |= BTN_CR;
            pad.stick_x() = static_cast<u8>(static_cast<s8>(n == 2 ? -80 : n == 3 ? 80 : 0));
            pad.stick_y() = static_cast<u8>(static_cast<s8>(n == 0 ? 80 : n == 1 ? -80 : 0));
            if (!push) { n = (n + 1) & 3; wait = 150; }
        } else if (wait > 0) wait--;
        else if (st0 <= 3u) push = 8;
    }
    const int mode = qa_pspecial & 3;
    if (mode == 3 || mf < 240u) return;
    const u32 st = static_cast<u32>(static_cast<s32>(me.prev_state())) & 0xFFFFu;
    const u32 vst = static_cast<u32>(static_cast<s32>(v.prev_state())) & 0xFFFFu;
    u16 b = 0u; s8 sy = 0;
    if (g_qps_t > 0) g_qps_t--;
    // Steps: 0 get into range (teleporting in front of the opponent if it takes too long), 1 press A,
    // 2 wait for the grapple, 3 short pause, 4 fire the special.
    switch (g_qps_step) {
    case 0: {
        if (g_qps_t > 0) break;
        const int up = (static_cast<u8>(me.meter_flags()) & 6u) != 0u ? 1 : 0;
        if ((st != 1u && st != 2u && st != 3u) || (vst != 1u && vst != 2u && vst != 3u && vst != 34u && vst != 35u) || !up) { g_qps_wait = 0; break; }
        const float dx = vx - mx, dz = vz - mz;
        const s32 f = static_cast<s32>(me.facing()) & 4095;
        const float a = static_cast<float>(f) * (6.2831853f / 4096.0f);
        const float ahead = dx * qa_sin(a) + dz * qa_sin(a + 1.5707963f);
        if (dx * dx + dz * dz < 85.0f * 85.0f && ahead > 0.0f && ahead * ahead > 0.5f * (dx * dx + dz * dz)) {
            g_qps_step = 1; g_qps_t = 4; g_qps_tries++; break;
        }
        if (++g_qps_wait < 360) break;
        const s32 fv = static_cast<s32>(v.facing()) & 4095;
        const float av = static_cast<float>(fv) * (6.2831853f / 4096.0f), sn = qa_sin(av), cs = qa_sin(av + 1.5707963f);
        const float y = qa_fbad(v.addr() + static_cast<u32>(nm::field::Wrestler::y)) ? static_cast<float>(me.y()) : static_cast<float>(v.y());
        if (vx + 70.0f * sn < -170.0f || vx + 70.0f * sn > 170.0f || vz + 70.0f * cs < -170.0f || vz + 70.0f * cs > 170.0f) {
            vx = 0.0f; vz = 0.0f; qps_put(v, vx, y, vz, fv);
        }
        qps_put(me, vx + 70.0f * sn, y, vz + 70.0f * cs, (fv + 2048) & 4095);
        nm::ref<u32>(g_sh.qa_forced_addr) += 1u;
        g_qps_wait = 0; g_qps_t = 8;
        break;
    }
    case 1: b = BTN_A; if (g_qps_t == 0) { g_qps_step = 2; g_qps_t = 45; } break;
    case 2: if (st == 80u || st == 81u) { g_qps_step = 3; g_qps_t = 10; } else if (g_qps_t == 0) { g_qps_step = 0; g_qps_t = 120; } break;
    case 3: if (g_qps_t == 0) { g_qps_step = 4; g_qps_t = 5; } break;
    case 4: if (mode == 2) b = BTN_CR; else sy = 80; if (g_qps_t == 0) { g_qps_step = 0; g_qps_t = 900; } break;
    }
    if (b) pad.button() |= b;
    if (sy) pad.stick_y() = static_cast<u8>(sy);
}

// Publishes player-special QA telemetry: both move numbers, the closest hand-to-opponent-bone
// distance, the driver step and try count, and the pair's distance and relative facing.
void qa_pspecial_state_impl() {
    if (!g_sh_ready) return;
    const nm::view::WrestlerView w0 = wrestler(0), w1 = wrestler(1);
    const u32 m0 = static_cast<u16>(static_cast<s16>(w0.anim_file()));
    const u32 m1 = static_cast<u16>(static_cast<s16>(w1.anim_file()));
    nm::ref<u32>(QA_STATE + 0x220u) = m0 | (m1 << 16);
    // Find the opponent bone nearest to any of slot 0's four hand bones.
    const u32 b0 = nm::addr::model_slot_bones, b1 = b0 + 0x1810u;
    static const u8 hand[4] = { 9, 10, 17, 18 };
    float best = 1e9f; u32 bi = 0u;
    for (u32 i = 0u; i < 4u; i++) {
        const nm::view::BoneView hb(b0 + hand[i] * nm::consts::RecordSize::kBone);
        const nm::view::Vec3fView hp(hb.addr() + 0x8Cu);
        if (qa_fbad(hp.addr() + 0u) || qa_fbad(hp.addr() + 4u) || qa_fbad(hp.addr() + 8u)) continue;
        for (u32 k = 1u; k < 20u; k++) {
            const nm::view::BoneView qb(b1 + k * nm::consts::RecordSize::kBone);
            const nm::view::Vec3fView qp(qb.addr() + 0x8Cu);
            if (qa_fbad(qp.addr() + 0u) || qa_fbad(qp.addr() + 4u) || qa_fbad(qp.addr() + 8u)) continue;
            const float dx = static_cast<float>(qp.x()) - static_cast<float>(hp.x());
            const float dy = static_cast<float>(qp.y()) - static_cast<float>(hp.y());
            const float dz = static_cast<float>(qp.z()) - static_cast<float>(hp.z());
            const float d = dx * dx + dy * dy + dz * dz;
            if (d < best) { best = d; bi = k; }
        }
    }
    float d = 0.0f;
    if (best < 1e8f) {
        d = best;
        float r = d > 1.0f ? d * 0.5f : 1.0f;
        for (int i = 0; i < 12; i++) r = 0.5f * (r + d / r);
        d = r;
    }
    const u32 dh = best < 1e8f ? static_cast<u32>(d * 10.0f) : 0xFFFFu;
    nm::ref<u32>(QA_STATE + 0x224u) = (dh > 0xFFFFu ? 0xFFFFu : dh) | (bi << 16) | (static_cast<u32>(g_qps_step) << 24);
    nm::ref<u32>(QA_STATE + 0x228u) = static_cast<u16>(static_cast<s16>(w0.move_index())) | (static_cast<u32>(g_qps_tries) << 16);
    if (static_cast<s32>(nm::ref<s32>(g_sh.qa_pspecial_addr)) & 64) {
        nm::ref<u32>(QA_STATE + 0x224u) = native::hd_dbg_pose();
    }
    // Distance between the two wrestlers and their relative facing.
    if (!qa_fbad(w0.addr() + static_cast<u32>(nm::field::Wrestler::x)) &&
        !qa_fbad(w1.addr() + static_cast<u32>(nm::field::Wrestler::x)) &&
        !qa_fbad(w0.addr() + static_cast<u32>(nm::field::Wrestler::z)) &&
        !qa_fbad(w1.addr() + static_cast<u32>(nm::field::Wrestler::z))) {
        const float dx = static_cast<float>(w1.x()) - static_cast<float>(w0.x());
        const float dz = static_cast<float>(w1.z()) - static_cast<float>(w0.z());
        const float q = dx * dx + dz * dz;
        float r = q > 1.0f ? q * 0.5f : 1.0f;
        for (int i = 0; i < 12; i++) r = 0.5f * (r + q / r);
        s32 rel = (static_cast<s32>(w1.facing()) - static_cast<s32>(w0.facing()) - 2048) & 4095;
        if (rel > 2048) rel -= 4096;
        nm::ref<u32>(QA_STATE + 0x230u) = (static_cast<u32>(r * 10.0f) & 0xFFFFu) | (static_cast<u32>(static_cast<u16>(static_cast<s16>(rel))) << 16);
    }
}

// Logs each change of the first two slots' move word into a 256-entry ring in the QA state block.
void qa_move_log_impl() {
    static s16 last[2] = { -2, -2 };
    const u16 mf = nm::match_frames();
    if (mf == 0xFFFFu) return;
    for (int s = 0; s < 2; s++) {
        const nm::view::WrestlerView w = wrestler(s);
        const s16 m = w.move();
        if (m == last[s]) continue;
        last[s] = m;
        const u32 n = nm::ref<u32>(QA_STATE + 0x3FCu);
        const P<u32> at = nm::ptr<u32>(QA_STATE + 0x400u + 8u * (n & 255u));
        at[0] = (static_cast<u32>(mf) << 16) | (static_cast<u32>(s) << 8) | (static_cast<u8>(static_cast<s8>(w.move_owner())) & 0xFFu);
        at[1] = (static_cast<u32>(static_cast<u16>(m)) << 16) | static_cast<u16>(static_cast<s16>(w.move_index()));
        nm::ref<u32>(QA_STATE + 0x3FCu) = n + 1u;
    }
}

// Writes a camera snapshot (six final camera values, camera mode/shot words, referee count and four
// extra debug words) to the buffer at q.
void qa_camera_probe_impl(u32 q) {
    s16 c[6]{};
    const auto& cam = nm::state::tier1().camera_mode.final_cam;
    for (s32 k = 0; k < 6; k++) {
        const float v = cam[k];
        c[k] = (v == v && v > -32000.0f && v < 32000.0f) ? static_cast<s16>(v) : static_cast<s16>(0x7FFF);
    }
    const P<u32> out = nm::ptr<u32>(q);
    out[0] = static_cast<u32>(static_cast<u16>(c[0])) | (static_cast<u32>(static_cast<u16>(c[2])) << 16);
    out[1] = static_cast<u32>(static_cast<u16>(c[1])) | (static_cast<u32>(static_cast<u16>(c[4])) << 16);
    out[2] = static_cast<u32>(static_cast<u16>(c[3])) | (static_cast<u32>(static_cast<u16>(c[5])) << 16);
    out[3] = static_cast<u32>(static_cast<u16>(static_cast<s16>(nm::camera_mode()))) | (static_cast<u32>(static_cast<u16>(static_cast<s16>(nm::camera_shot()))) << 16);
    out[4] = static_cast<u32>(static_cast<u16>(nm::ref<u16>(nm::addr::camera_special_shot_mode))) | (static_cast<u32>(static_cast<u16>(static_cast<s16>(nm::referee_count()))) << 16);
    if (g_sh_ready && is_mod_ptr(g_sh.qa_gr_words_addr)) {
        const P<u32> gr = nm::ptr<u32>(g_sh.qa_gr_words_addr);
        for (s32 k = 0; k < 4; k++) out[5 + k] = gr[k];
    }
}

// ---- Mod-callable exports ----

// Export called by the mod with a table of 32 pointers; caches the shared-state addresses.
void logic_rt_bind_impl(const u32* tbl) {
    g_sh.rr_mode_addr        = tbl[0];
    g_sh.qa_area_trace_addr  = tbl[1];
    g_sh.qa_outfight_addr    = tbl[2];
    g_sh.qa_of_a_addr        = tbl[3];
    g_sh.qa_of_b_addr        = tbl[4];
    g_sh.qa_of_wx_addr       = tbl[5];
    g_sh.qa_of_stage_addr    = tbl[6];
    g_sh.qa_void_off_addr    = tbl[7];
    g_sh.dbg_void_drops_addr = tbl[8];
    g_sh.dbg_place_kept_addr = tbl[9];
    g_sh.qa_table_addr       = tbl[10];
    g_sh.qa_headgrab_addr    = tbl[11];
    g_sh.qa_pspecial_addr    = tbl[12];
    g_sh.qa_ringstage_addr   = tbl[13];
    g_sh.qa_bs_addr          = tbl[14];
    g_sh.qa_fslot_addr       = tbl[15];
    g_sh.qa_ffrom_addr       = tbl[16];
    g_sh.qa_fto_addr         = tbl[17];
    g_sh.qa_fas_addr         = tbl[18];
    g_sh.qa_fcycle_addr      = tbl[19];
    g_sh.qa_fsub_addr        = tbl[20];
    g_sh.qa_forced_addr      = tbl[21];
    g_sh.qa_last_entry_addr  = tbl[22];
    g_sh.dbg_legdrops_addr   = tbl[23];
    g_sh.qa_bs_tries_addr    = tbl[24];
    g_sh.qa_bs_grabs_addr    = tbl[25];
    g_sh.qa_bs_held_addr     = tbl[26];
    g_sh.qa_stage_addr       = tbl[27];
    g_sh.port_player_addr    = tbl[28];
    g_sh.qa_cam_addr         = tbl[29];
    g_sh.scratch_addr        = tbl[30];
    g_sh.qa_gr_words_addr    = tbl[31];
    g_sh_ready = true;
}

// Export wrapper: bind RDRAM and run the heap service.
void exp_logic_heap_service(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); heap_service_impl(); }
// Export wrapper: bind RDRAM and run the ring-void guard (with its QA trace steps).
void exp_logic_ring_void_guard(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); ring_void_guard_impl(); }
// Export wrapper: bind RDRAM and run the Rumble HUD update.
void exp_logic_rr_hud(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); rr_hud_impl(); }
// Export: move-entry override (record, owner, entry) returning the chosen entry.
void exp_logic_qa_move_entry(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    _return<s32>(ctx, qa_move_entry_impl(_arg<0, u32>(rdram, ctx), _arg<1, s32>(rdram, ctx), _arg<2, s32>(rdram, ctx)));
}
// Export: QA pad override; writes the held/pressed words back to game RAM when it drove the pad.
void exp_logic_qa_table_input(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 slot = _arg<0, s32>(rdram, ctx);
    const u32 h_addr = _arg<1, u32>(rdram, ctx);
    const u32 p_addr = _arg<2, u32>(rdram, ctx);
    u16 h = 0u, pr = 0u;
    const int r = qa_table_input_impl(slot, &h, &pr);
    if (r) {
        if (is_mod_ptr(h_addr)) nm::ref<u16>(h_addr) = h;
        if (is_mod_ptr(p_addr)) nm::ref<u16>(p_addr) = pr;
    }
    _return<s32>(ctx, r);
}
// Export wrapper: back-suplex QA frame for the slot in argument 0.
void exp_logic_qa_bs_frame(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); qa_bs_frame_impl(_arg<0, s32>(rdram, ctx)); }
// Export wrapper: player-special QA pad driver.
void exp_logic_qa_pspecial_pad(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); qa_pspecial_pad_impl(); }
// Export wrapper: player-special QA telemetry.
void exp_logic_qa_pspecial_state(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); qa_pspecial_state_impl(); }
// Export wrapper: ring/stage QA pad driver.
void exp_logic_qa_ringstage_pad(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); qa_ringstage_pad_impl(); }
// Export wrapper: QA move-change log.
void exp_logic_qa_move_log(uint8_t* rdram, recomp_context*) { lift_set_rdram(rdram); qa_move_log_impl(); }
// Export wrapper: camera snapshot into the buffer in argument 0.
void exp_logic_qa_camera_probe(uint8_t* rdram, recomp_context* ctx) { lift_set_rdram(rdram); qa_camera_probe_impl(_arg<0, u32>(rdram, ctx)); }

}  // namespace

namespace native {

// Direct native entry: heap service.
void logic_heap_service(void) { heap_service_impl(); }
// Direct native entry: ring-void guard.
void logic_ring_void_guard(void) { ring_void_guard_impl(); }
// Direct native entry: Rumble HUD update.
void logic_rr_hud() { rr_hud_impl(); }
// Direct native entry: move-entry override.
int32_t logic_qa_move_entry(uint32_t w, int32_t owner, int32_t entry) { return qa_move_entry_impl(w, owner, entry); }
// Direct native entry: QA pad override for a slot.
int logic_qa_table_input(int32_t slot, uint16_t* held, uint16_t* pressed) { return qa_table_input_impl(slot, held, pressed); }
// Direct native entry: back-suplex QA frame.
void logic_qa_bs_frame(int32_t s) { qa_bs_frame_impl(s); }
// Direct native entry: player-special QA pad driver.
void logic_qa_pspecial_pad() { qa_pspecial_pad_impl(); }
// Direct native entry: player-special QA telemetry.
void logic_qa_pspecial_state() { qa_pspecial_state_impl(); }
// Direct native entry: ring/stage QA pad driver.
void logic_qa_ringstage_pad() { qa_ringstage_pad_impl(); }
// Direct native entry: QA move-change log.
void logic_qa_move_log() { qa_move_log_impl(); }
// Direct native entry: camera snapshot.
void logic_qa_camera_probe(uint32_t q) { qa_camera_probe_impl(q); }
// Address of the shared QA camera block.
uint32_t logic_qa_cam_addr() { return g_sh.qa_cam_addr; }
void bind_logic_rt_share(const unsigned int* ptrs) { logic_rt_bind_impl(ptrs); }

}  // namespace native

// Registers this module's exports with the overlay system.
void arcade_logic_rt_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_logic_heap_service", exp_logic_heap_service);
    recomp::overlays::register_base_export("recomp_arcade_logic_ring_void_guard", exp_logic_ring_void_guard);
    recomp::overlays::register_base_export("recomp_arcade_logic_rr_hud", exp_logic_rr_hud);
    recomp::overlays::register_base_export("recomp_arcade_logic_qa_move_entry", exp_logic_qa_move_entry);
    recomp::overlays::register_base_export("recomp_arcade_logic_qa_table_input", exp_logic_qa_table_input);
    recomp::overlays::register_base_export("recomp_arcade_logic_qa_bs_frame", exp_logic_qa_bs_frame);
    recomp::overlays::register_base_export("recomp_arcade_logic_qa_pspecial_pad", exp_logic_qa_pspecial_pad);
    recomp::overlays::register_base_export("recomp_arcade_logic_qa_pspecial_state", exp_logic_qa_pspecial_state);
    recomp::overlays::register_base_export("recomp_arcade_logic_qa_ringstage_pad", exp_logic_qa_ringstage_pad);
    recomp::overlays::register_base_export("recomp_arcade_logic_qa_move_log", exp_logic_qa_move_log);
    recomp::overlays::register_base_export("recomp_arcade_logic_qa_camera_probe", exp_logic_qa_camera_probe);
}
