// native_guestref.cpp -- native Guest Referee / player-1 QA pad driver migrated from mod/src/guestref.c.
// Scripted pad input for QA runs of Guest Referee matches. Each match frame it finds the wrestler
// slot driven by controller 1, then synthesises button and stick input so that slot plays either
// as a competitor (chase, strike, grapple, leave or re-enter the ring) or as the referee (follow
// the action, count pins). Counters describing what happened are packed into a guest word block.
// Groups: wrestler-record readers, steering helpers, the two role scripts, export glue.
#include <cstdint>

#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lift_mem.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"

namespace {

static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler,
              "WrestlerView stride must match RecordSize::kWrestler");

constexpr int GR_SLOTS        = nm::consts::Slots::kStockSlotCount;
constexpr u32 GR_FLAG         = nm::consts::MatchFlags::kBit80000;

constexpr float GR_ROPES      = 200.0f;
constexpr float GR_APRON      = 310.0f;
constexpr float GR_SIDE_ALONG = 180.0f;

constexpr u16 B_A             = 0x8000u;
constexpr u16 B_B             = 0x4000u;
constexpr u16 B_CUP           = 0x0008u;
constexpr u16 B_CLEFT         = 0x0002u;
constexpr u16 B_CRIGHT        = 0x0001u;
constexpr u16 B_MASH          = 0xC030u;

s16 g_last_stamina = -1;

// Typed view of the wrestler record for slot `s`.
inline nm::view::WrestlerView wrestler_of(int s) {
    return nm::view::WrestlerView(nm::addr::wrestler_records)[s];
}
// Absolute value without pulling in <cmath>.
inline float fabs_f(float v) { return v < 0.0f ? -v : v; }
// Ring X position of slot `s`.
inline float wx(int s) { return static_cast<float>(wrestler_of(s).x()); }
// Ring Z position of slot `s`.
inline float wz(int s) { return static_cast<float>(wrestler_of(s).z()); }
// Area bits of slot `s` (low 11 bits; 1 = in ring, 2 = apron, 4 = outside as used below).
inline int area(int s) { return static_cast<int>(static_cast<u16>(wrestler_of(s).area_bits()) & 0x7FFu); }
// True if the slot holds a wrestler (id != -1) whose result flag does not mark it as finished.
inline bool present(int s) {
    const nm::view::WrestlerView w = wrestler_of(s);
    return static_cast<u16>(w.superstar()) != nm::consts::Slots::kEmptySuperstar &&
           (static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) == 0u;
}
// Current state number of slot `s`.
inline s32 state_of(int s) { return static_cast<s32>(wrestler_of(s).state()); }
// True for the three neutral states (1-3) in which the wrestler can be steered freely.
inline bool free_state(s32 st) {
    return st == static_cast<s32>(nm::consts::WrestlerStateId::kIdle) ||
           st == 2 ||
           st == static_cast<s32>(nm::consts::WrestlerStateId::kRunning);
}
// True if the slot is present and carries the competitor role bit (0x10).
inline bool competitor(int s) {
    return present(s) &&
           (static_cast<u8>(wrestler_of(s).control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kInPlay) != 0u;
}

// Converts a direction vector to D-pad bits (up/down from dz, right/left from dx); the 0.414
// factor (tan 22.5 deg) makes near-diagonal directions press both axes.
u16 dpad_to(float dx, float dz) {
    const float ax = fabs_f(dx), az = fabs_f(dz);
    u16 b = 0;
    if (az > ax * 0.414f) b |= dz > 0.0f ? 0x0800u : 0x0400u;
    if (ax > az * 0.414f) b |= dx > 0.0f ? 0x0100u : 0x0200u;
    return b;
}

// Finds the nearest ring side from (x, z): writes the outward unit direction to nx/nz and
// returns the remaining distance to the ropes on that side.
float way_out(float x, float z, float* nx, float* nz) {
    if (fabs_f(x) >= fabs_f(z)) {
        *nx = x >= 0.0f ? 1.0f : -1.0f;
        *nz = 0.0f;
        return GR_ROPES - fabs_f(x);
    }
    *nx = 0.0f;
    *nz = z >= 0.0f ? 1.0f : -1.0f;
    return GR_ROPES - fabs_f(z);
}

// Pad input that brings an outside wrestler back in: walk along the ring side until clear of
// the corner zone, approach the apron, then press toward the ring while tapping C-Up.
u16 climb_in(int me, int t) {
    const float x = wx(me), z = wz(me);
    const bool along_x = fabs_f(x) < fabs_f(z);
    const float across = along_x ? fabs_f(z) : fabs_f(x);
    const float along  = along_x ? x : z;
    const float sg     = (along_x ? z : x) >= 0.0f ? 1.0f : -1.0f;
    const u16 in = along_x ? (sg > 0.0f ? 0x0400u : 0x0800u) : (sg > 0.0f ? 0x0200u : 0x0100u);
    if (fabs_f(along) > GR_SIDE_ALONG) {
        const float t_al = along > 0.0f ? GR_SIDE_ALONG - 20.0f : -(GR_SIDE_ALONG - 20.0f);
        const float t_ac = sg * (across > 420.0f ? across : 420.0f);
        return dpad_to((along_x ? t_al : t_ac) - x, (along_x ? t_ac : t_al) - z);
    }
    if (across > GR_APRON + 40.0f) return in;
    return static_cast<u16>(in | ((t & 15) < 13 ? B_CUP : 0u));
}

// Returns the present slot assigned to controller 1, or -1 if there is none.
int my_slot() {
    const P<s32> slot_pads = nm::ptr<s32>(nm::addr::match_slot_controllers);
    for (int s = 0; s < GR_SLOTS; s++) {
        if (present(s) && static_cast<s32>(slot_pads[s]) == 1) return s;
    }
    return -1;
}

// Competitor script. Picks the nearest other competitor, logs hits landed on it, and returns
// the buttons for this frame: follow the opponent in or out of the ring, close the distance,
// then alternate strikes and grapples. `t` is the match frame counter used for timing.
u16 play_competitor(int me, int t, u32 words_addr) {
    const P<u32> words = nm::ptr<u32>(words_addr);
    int o = -1;
    float best = 1e9f;
    // Pick the closest other competitor (Manhattan distance).
    for (int s = 0; s < GR_SLOTS; s++) {
        if (s == me || !competitor(s)) continue;
        const float d = fabs_f(wx(s) - wx(me)) + fabs_f(wz(s) - wz(me));
        if (d < best) { best = d; o = s; }
    }
    if (o < 0) return 0;
    // A stamina drop on the opponent counts as a landed hit: bump the in-ring or outside tally.
    {
        const s16 sta = static_cast<s16>(wrestler_of(o).stamina());
        if (g_last_stamina >= 0 && sta < g_last_stamina) {
            const u32 w0 = words[0];
            u32 in = w0 & 0xFFu;
            u32 out = (w0 >> 8) & 0xFFu;
            if ((area(o) & nm::consts::WrestlerFlags::AreaBits::kBit0) != 0) {
                if (in < 255u) in++;
            } else if (out < 255u) {
                out++;
            }
            words[0] = (w0 & 0xFFFF0000u) | in | (out << 8);
        }
        g_last_stamina = sta;
    }
    const s32 st = state_of(me);
    const float x = wx(me), z = wz(me), dx = wx(o) - x, dz = wz(o) - z;
    // Count frames spent outside the ring.
    if ((area(me) & nm::consts::WrestlerFlags::AreaBits::kBit2) != 0) {
        words[1] += 0x10000u;
    }
    // Free to act: sort out ring position first, then approach and attack.
    if (free_state(st)) {
        // Opponent is outside while we are in the ring: head for the nearest ropes and climb out.
        if ((area(o) & nm::consts::WrestlerFlags::AreaBits::kBit2) != 0 &&
            (area(me) & nm::consts::WrestlerFlags::AreaBits::kBit0) != 0) {
            float nx = 0.0f, nz = 0.0f;
            const float d = way_out(x, z, &nx, &nz);
            return static_cast<u16>(dpad_to(nx, nz) | (d < 40.0f && (t & 7) < 2 ? B_CUP : 0u));
        }
        // On the apron: step down if the opponent is outside, otherwise climb back in.
        if ((area(me) & 2) != 0) {
            if ((area(o) & nm::consts::WrestlerFlags::AreaBits::kBit2) != 0) {
                float nx = 0.0f, nz = 0.0f;
                way_out(x, z, &nx, &nz);
                return static_cast<u16>(dpad_to(nx, nz) | ((t & 15) < 2 ? B_CUP : 0u));
            }
            return static_cast<u16>((t & 15) < 13 ? B_CUP : 0u);
        }
        if ((area(me) & nm::consts::WrestlerFlags::AreaBits::kBit2) != 0 &&
            (area(o) & nm::consts::WrestlerFlags::AreaBits::kBit2) == 0) {
            return climb_in(me, t);
        }
        if (fabs_f(dx) + fabs_f(dz) > 75.0f) return dpad_to(dx, dz);
        // In range: tap A on a downed opponent, else cycle three B presses and one A.
        if ((static_cast<u16>(wrestler_of(o).flags_80()) & 8u) != 0u) return (t % 20) < 2 ? B_A : 0u;
        const int k = (t / 10) % 4;
        return (t % 10) < 2 ? (k == 3 ? B_A : B_B) : 0u;
    }
    // State 81: tap A. Held or pinned states: mash the full button set to escape.
    if (st == 81) return (t % 10) < 2 ? B_A : 0u;
    if ((st == 46 || st == 49 || st == 67 || st == 69 || st == 71 || st == 73 || st == 75) && (t % 4) < 2) {
        return B_MASH;
    }
    return 0;
}

// Referee script. Tracks the competitors' centre (or the pinned wrestler), walks toward the
// action, and when a cover is on turns to it and mashes C-Left to count; progress counters go
// to the word block.
u16 play_referee(int me, int t, u32 words_addr) {
    const P<u32> words = nm::ptr<u32>(words_addr);
    float tx = 0.0f, tz = 0.0f;
    int n = 0, pinned = -1, cover = -1;
    // Average the competitors' positions and note any pinned or covering wrestler.
    for (int s = 0; s < GR_SLOTS; s++) {
        if (s == me || !competitor(s)) continue;
        tx += wx(s);
        tz += wz(s);
        n++;
        const s32 st = state_of(s);
        if (st == 69 || st == 75) pinned = s;
        if (st == 68 || st == 74) cover = s;
    }
    if (n == 0) return 0;
    // A pin is on: head for the pinned wrestler and log the frame.
    if (pinned >= 0) {
        tx = wx(pinned);
        tz = wz(pinned);
        words[0] += 0x10000u;
    } else {
        tx /= static_cast<float>(n);
        tz /= static_cast<float>(n);
    }
    // Already in the counting state (166): keep mashing C-Left.
    if (state_of(me) == 166) {
        words[3] += 0x10000u;
        return (t & 1) ? B_CLEFT : 0u;
    }
    if (!free_state(state_of(me))) return 0;
    const float dx = tx - wx(me), dz = tz - wz(me), d = fabs_f(dx) + fabs_f(dz);
    // Stuck outside while the pin is inside: climb back into the ring.
    if ((area(me) & nm::consts::WrestlerFlags::AreaBits::kBit2) != 0 &&
        pinned >= 0 &&
        (area(pinned) & nm::consts::WrestlerFlags::AreaBits::kBit2) == 0) {
        return climb_in(me, t);
    }
    // Publish target slot, covering slot and own state for the QA log.
    words[2] = (static_cast<u32>(static_cast<s32>(wrestler_of(me).target_slot()) & 0xFF)) |
               (static_cast<u32>(cover & 0xFF) << 8) |
               (static_cast<u32>(state_of(me) & 0xFF) << 16);
    // Cover in progress: close in, cycle the target with C-Right until it is the covering
    // wrestler, then count with C-Left.
    if (cover >= 0) {
        const float cx = wx(cover) - wx(me), cz = wz(cover) - wz(me);
        if (fabs_f(cx) + fabs_f(cz) > 150.0f) return dpad_to(cx, cz);
        if (static_cast<s32>(wrestler_of(me).target_slot()) != cover) {
            words[3] += 1u;
            return (t % 30) < 2 ? B_CRIGHT : 0u;
        }
        words[3] += 0x10000u;
        return (t & 1) ? B_CLEFT : 0u;
    }
    return d > 110.0f ? dpad_to(dx, dz) : 0u;
}

// Per-frame entry point. When the QA option is on (and the match is a Guest Referee match,
// unless mode 4 forces it), ORs the scripted buttons into the pad at `pad`; `qa_gr_p1` == 2
// selects the referee script, and `qa_gr_taunt` adds a periodic stick flick as a taunt.
void guestref_qa_pad_impl(u32 pad, s32 qa_gr_p1, s32 qa_gr_taunt, u32 words_addr) {
    if (!qa_gr_p1 || ((static_cast<u32>(static_cast<s32>(nm::match_flags())) & GR_FLAG) == 0u && qa_gr_p1 != 4)) return;
    const u16 mf = static_cast<u16>(nm::match_frames());
    if (mf == 0xFFFFu) return;
    const int me = my_slot();
    if (me < 0) return;

    // Bump the 16-bit call counter kept in the low half of word 1.
    const P<u32> words = nm::ptr<u32>(words_addr);
    const u32 w1 = words[1];
    words[1] = (w1 & 0xFFFF0000u) | ((w1 + 1u) & 0xFFFFu);
    u16 b = (qa_gr_p1 == 2) ? play_referee(me, static_cast<int>(mf), words_addr)
                            : play_competitor(me, static_cast<int>(mf), words_addr);
    const nm::view::OSContPadView pad_view(pad);
    // Every taunt period, replace the buttons with a short stick push in a rotating direction.
    if (qa_gr_taunt > 0 && qa_gr_p1 != 2 && free_state(state_of(me))) {
        const int period = qa_gr_taunt * 30;
        const int k = static_cast<int>(mf) % period;
        const int way = (static_cast<int>(mf) / period) & 3;
        if (k < 3) {
            constexpr s8 sx[4] = {0, 0, 80, -80};
            constexpr s8 sy[4] = {80, -80, 0, 0};
            pad_view.stick_x() = static_cast<u8>(sx[way]);
            pad_view.stick_y() = static_cast<u8>(sy[way]);
            b = 0;
        }
    }
    pad_view.button() |= b;
}

// Export shim: unpacks the four guest arguments and runs the pad driver.
void exp_guestref_qa_pad(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    guestref_qa_pad_impl(_arg<0, u32>(rdram, ctx), _arg<1, s32>(rdram, ctx),
                         _arg<2, s32>(rdram, ctx), _arg<3, u32>(rdram, ctx));
}

}  // namespace

namespace native {
// Direct native entry to the pad driver for callers that already hold host-side values.
void guestref_qa_pad_direct(uint32_t pad, int32_t p1, int32_t taunt, uint32_t words_addr) {
    guestref_qa_pad_impl(pad, p1, taunt, words_addr);
}
}  // namespace native

// Registers the pad-driver export with the recomp overlay table.
void arcade_guestref_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_guestref_qa_pad", exp_guestref_qa_pad);
}
