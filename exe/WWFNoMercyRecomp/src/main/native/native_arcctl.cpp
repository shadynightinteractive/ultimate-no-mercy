// native_arcctl.cpp -- native 6-button arcade controls mapper migrated from mod/src/arcctl.c.
//
// Maps cabinet joystick + 6 buttons (STRIKE, GRAPPLE, RUN, DEFEND, ACTION, SPECIAL, plus
// DEFEND+ACTION FOCUS chord with overhead target chevron) onto N64 controller inputs during matches.
#include <cstdint>
#include <cstring>

#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "lift_mem.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "native_draw.h"
#include "native_slots.h"

namespace {

constexpr int SLOTS_CAP = nm::consts::Slots::kMaxWideSlots;
static_assert(nm::view::WrestlerView::kStride == nm::consts::RecordSize::kWrestler);

constexpr u16 BTN_A            = 0x8000u;
constexpr u16 BTN_B            = 0x4000u;
constexpr u16 BTN_Z            = 0x2000u;
constexpr u16 BTN_START        = 0x1000u;
constexpr u16 BTN_DU           = 0x0800u;
constexpr u16 BTN_DD           = 0x0400u;
constexpr u16 BTN_DL           = 0x0200u;
constexpr u16 BTN_DR           = 0x0100u;
constexpr u16 BTN_L            = 0x0020u;
constexpr u16 BTN_R            = 0x0010u;
constexpr u16 BTN_CU           = 0x0008u;
constexpr u16 BTN_CD           = 0x0004u;
constexpr u16 BTN_CL           = 0x0002u;
constexpr u16 BTN_CR           = 0x0001u;

constexpr u32 PICKUP_VI        = 14u;
constexpr u32 FOCUS_TAP_VI     = 24u;
constexpr u32 ARROW_VI         = 180u;
constexpr u32 ARROW_FADE       = 36u;
constexpr int FLICK_N          = 4;
constexpr float HEAD_HEIGHT    = 80.0f;

enum : u8 { ACT_NONE = 0, ACT_PIN, ACT_ROPES, ACT_CLEFT };
enum : u8 { FR_NONE = 0, FR_TAP, FR_DIR };

struct PadState {
    u16 prev = 0;
    u8 chord = 0;
    u8 synth = 0;
    u8 synth_t = 0;
    s8 synth_x = 0;
    s8 synth_y = 0;
    u8 act = ACT_NONE;
    u32 act_vi = 0;
    u8 pin_out = 0;
    u8 focus_held = 0;
    u8 focus_dir_used = 0;
    u32 focus_vi = 0;
    u16 last_dirs = 0;
    u8 req = FR_NONE;
    u16 req_dirs = 0;
    s8 slot = -1;
    u8 down_close = 0;
    u8 down_first = 0;
    u8 ropes = 0;
    u8 session = 0;
    u8 order_n = 0;
    u8 order_i = 0;
    s8 order[8]{};
    s32 last_target = -1;
    u32 arrow_vi = 0;
};

PadState g_pads[4];

// Typed view of the wrestler record for match slot s.
inline nm::view::WrestlerView wrestler(int s) { return nm::view::WrestlerView(nm::addr::wrestler_records)[s]; }
// Current vertical-interrupt count; the timebase for every timing window in this file.
inline u32 vi_now() { return static_cast<u32>(static_cast<s32>(nm::vi_count())); }

// Number of wrestler slots in the match (HUD player count); falls back to 4 if the stored value is out of range.
inline int nm_slots() {
    const int n = static_cast<int>(static_cast<u8>(nm::hud_player_count()));
    if (n < 1 || n > SLOTS_CAP) return nm::consts::Slots::kStockSlotCount;
    return std::max(n, nm::consts::Slots::kStockSlotCount);
}

// True if slot s holds a wrestler who is taking part: has an id, is not flagged out,
// is not in state 0xA3 and does not have bit 0 of the +0xF1 flag byte set.
inline bool w_in(int s) {
    const nm::view::WrestlerView w = wrestler(s);
    const bool unspawned_walkin =
        static_cast<s32>(w.state()) == static_cast<s32>(nm::consts::WrestlerStateId::kWalkIn) &&
        static_cast<u8>(w.phase()) < 13u;
    return static_cast<u16>(w.superstar()) != nm::consts::Slots::kEmptySuperstar &&
           (static_cast<u16>(w.match_flags()) & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) == 0u &&
           !unspawned_walkin &&
           (static_cast<u8>(w.run_in_bits()) & nm::consts::WrestlerFlags::RunInBits::kReplacementQueued) == 0u;
}

// Area code (low 11 bits of the area word) that the wrestler in slot s currently occupies.
inline int w_area(int s) { return static_cast<int>(static_cast<u16>(wrestler(s).area_bits()) & 0x7FFu); }
// True if the wrestler in slot s has the lying-down flag (0x40) set.
inline bool w_lying(int s) { return (static_cast<u8>(wrestler(s).flags_8a_hi8()) & 0x40u) != 0u; }

// Finds the in-match wrestler slot driven by a controller port (0-based); returns -1 if there is none.
int slot_of_port(int port) {
    for (int s = 0, n = nm_slots(); s < n; s++) {
        if (static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_controllers)[s]) == port + 1 && w_in(s)) {
            return s;
        }
    }
    return -1;
}

// Absolute value of a float.
inline float fabsf_(float v) { return v < 0.0f ? -v : v; }
// World-space X position of the wrestler in slot s.
inline float wx(int s) { return wrestler(s).body_x(); }
// World-space Y (height) position of the wrestler in slot s.
inline float wy(int s) { return wrestler(s).body_y(); }
// World-space Z position of the wrestler in slot s.
inline float wz(int s) { return wrestler(s).body_z(); }

// Squared horizontal (X/Z plane) distance between the wrestlers in slots a and b.
inline float dist2(int a, int b) {
    const float dx = wx(a) - wx(b);
    const float dz = wz(a) - wz(b);
    return dx * dx + dz * dz;
}

// Converts an analog stick deflection into D-pad direction bits. Deflections under 28 on both
// axes are ignored; an axis counts when it is more than 40% of the other, so diagonals are possible.
u16 stick_dirs(s8 x, s8 y) {
    u16 b = 0;
    const int ax = x < 0 ? -static_cast<int>(x) : static_cast<int>(x);
    const int ay = y < 0 ? -static_cast<int>(y) : static_cast<int>(y);
    if (ax < 28 && ay < 28) return 0;
    if (ay * 5 > ax * 2) b |= (y > 0) ? BTN_DU : BTN_DD;
    if (ax * 5 > ay * 2) b |= (x > 0) ? BTN_DR : BTN_DL;
    return b;
}

// Starts an ACTION press at time `at` and picks its meaning from context: pin/pick-up when a
// downed opponent is close, a rope action when near the ropes, otherwise a plain C-left.
void act_begin(PadState* p, u32 at) {
    p->act_vi = at;
    p->act = p->down_close ? ACT_PIN : (p->ropes ? ACT_ROPES : ACT_CLEFT);
}

// Collects up to 8 nearest other in-match slots across all active slots into out[],
// insertion-sorted nearest first. Returns how many were found.
int opponents(int me, s8* out) {
    int n = 0;
    float d[8];
    s32 partner = wrestler(me).partner_slot_c();
    if ((static_cast<u32>(nm::match_flags()) & nm::consts::MatchFlags::kTeamLow) == 0u &&
        partner >= 0 && partner < nm_slots() &&
        (static_cast<u8>(wrestler(partner).control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kRunIn) != 0u &&
        (static_cast<u8>(wrestler(partner).control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kManager) == 0u) {
        partner = -1;
    }
    for (int s = 0, m = nm_slots(); s < m; s++) {
        if (s == me || s == partner || !w_in(s)) continue;
        const float ds = dist2(me, s);
        if (n == 8 && ds >= d[7]) continue;
        int i = (n < 8) ? n++ : 7;
        while (i > 0 && d[i - 1] > ds) {
            out[i] = out[i - 1];
            d[i] = d[i - 1];
            i--;
        }
        out[i] = static_cast<s8>(s);
        d[i] = ds;
    }
    return n;
}

// Projects a world point through the camera matrix to 640x480 screen coordinates (world X is
// mirrored first). Returns false when the point is behind or too close to the camera (w < 1).
bool to_screen(float x, float y, float z, float* sx, float* sy) {
    float m[16];
    const P<f32> cam = nm::ptr<f32>(nm::addr::camera_matrix);
    for (s32 i = 0; i < 16; i++) m[i] = cam[i];
    const float rx = -x;
    const float cx = rx * m[0] + y * m[4] + z * m[8] + m[12];
    const float cy = rx * m[1] + y * m[5] + z * m[9] + m[13];
    const float cw = rx * m[3] + y * m[7] + z * m[11] + m[15];
    if (cw < 1.0f) return false;
    *sx = (cx / cw * 0.5f + 0.5f) * 640.0f;
    *sy = (0.5f - cy / cw * 0.5f) * 480.0f;
    return true;
}

// Screen position of slot s's head: HEAD_HEIGHT above the feet, or 30 units when lying down.
bool head_on_screen(int s, float* sx, float* sy) {
    const float up = w_lying(s) ? 30.0f : HEAD_HEIGHT;
    return to_screen(wx(s), wy(s) + up, wz(s), sx, sy);
}

// Makes slot t the target of slot `me`, remembers it, and starts the overhead-arrow timer.
// The timestamp is forced odd so it can never be 0, which means "no arrow".
void focus_set(PadState* p, int me, int t) {
    wrestler(me).target_slot() = t;
    p->last_target = t;
    p->arrow_vi = (vi_now() - 1u) | 1u;
}

// Handles a FOCUS tap: cycles the target through the opponents, nearest first. The first tap of a
// session snapshots the order (skipping the nearest if already targeted); later taps step through it.
// The session ends if the chosen opponent has left the match.
void focus_tap(PadState* p, int me) {
    if (!p->session) {
        int n = opponents(me, p->order);
        if (native::teams_focus_nearest_4_enabled() && nm_slots() > 4 && n > 4) {
            n = 4;
        }
        p->order_n = static_cast<u8>(n);
        p->session = 1;
        if (!p->order_n) return;
        const s32 cur = wrestler(me).target_slot();
        p->order_i = static_cast<u8>((p->order[0] == cur && p->order_n > 1) ? 1 : 0);
    } else {
        if (!p->order_n) return;
        p->order_i = static_cast<u8>((p->order_i + 1) % p->order_n);
    }
    const int t = p->order[p->order_i];
    if (!w_in(t)) {
        p->session = 0;
        return;
    }
    focus_set(p, me, t);
}

// Handles FOCUS + direction: targets the opponent whose on-screen head lies best along the held
// direction from the player's own head (signed squared cosine, less a small distance penalty).
// Nothing changes unless the best score exceeds 0.1.
void focus_dir(PadState* p, int me, u16 dirs) {
    const float dx = static_cast<float>(((dirs & BTN_DR) != 0) - ((dirs & BTN_DL) != 0));
    const float dy = static_cast<float>(((dirs & BTN_DD) != 0) - ((dirs & BTN_DU) != 0));
    if (dx == 0.0f && dy == 0.0f) return;
    float mx = 0.0f, my = 0.0f;
    if (!head_on_screen(me, &mx, &my)) return;
    s8 o[8];
    const int n = opponents(me, o);
    int best = -1;
    float bs = -2.0f;
    for (int i = 0; i < n; i++) {
        float sx = 0.0f, sy = 0.0f;
        if (!head_on_screen(o[i], &sx, &sy)) continue;
        const float vx = sx - mx;
        const float vy = sy - my;
        const float len = vx * vx + vy * vy;
        if (len < 1.0f) continue;
        const float dot = vx * dx + vy * dy;
        const float dl = dx * dx + dy * dy;
        float c = dot * (dot < 0.0f ? -dot : dot) / (len * dl);
        c -= len * 0.0000004f;
        if (c > bs) {
            bs = c;
            best = o[i];
        }
    }
    if (best >= 0 && bs > 0.1f) {
        focus_set(p, me, best);
        p->session = 0;
    }
}

// Resets the mapper state of all four controller ports.
void arcctl_reset_impl() {
    for (int i = 0; i < 4; i++) {
        g_pads[i] = PadState{};
        g_pads[i].slot = -1;
        g_pads[i].last_target = -1;
    }
}

// Remaps one port's cabinet inputs (buttons `in`, stick sx/sy) to N64 buttons and stick for this poll.
// Only acts while the port is bound to a live match slot; otherwise it just records the buttons and
// leaves the outputs untouched. Results go to ob_out/ox_out/oy_out when those are non-null.
void arcctl_port_host(int port, u16 in, s8 sx, s8 sy, u16* ob_out, u8* ox_out, u8* oy_out) {
    if (port < 0 || port > 3) return;
    PadState* p = &g_pads[port];
    const int me = p->slot;
    if (me < 0 || me != slot_of_port(port)) {
        p->prev = in;
        return;
    }
    const u32 now = vi_now();
    const u16 edge = static_cast<u16>(in & ~p->prev);
    p->prev = in;
    // START, Z, L, C-up, A and B pass straight through.
    u16 out = static_cast<u16>(in & (BTN_START | BTN_Z | BTN_L | BTN_CU));
    s8 outx = 0, outy = 0;
    u16 dirs = static_cast<u16>((in & (BTN_DU | BTN_DD | BTN_DL | BTN_DR)) | stick_dirs(sx, sy));
    constexpr u16 DA = BTN_R | BTN_CL;

    out |= static_cast<u16>(in & (BTN_A | BTN_B));

    // C-right press: synthesize a short stick flick in the held direction (up if none held),
    // with diagonals scaled down to 56 per axis.
    if ((edge & BTN_CR) != 0u) {
        const s8 fx = static_cast<s8>((dirs & BTN_DR) ? 1 : (dirs & BTN_DL) ? -1 : 0);
        s8 fy = static_cast<s8>((dirs & BTN_DU) ? 1 : (dirs & BTN_DD) ? -1 : 0);
        if (!fx && !fy) fy = 1;
        const s8 m = (fx && fy) ? 56 : 80;
        p->synth = 1;
        p->synth_t = 0;
        p->synth_x = static_cast<s8>(fx * m);
        p->synth_y = static_cast<s8>(fy * m);
    }

    // FOCUS chord (R + C-left both down, at least one newly pressed): cancel any action in
    // progress and begin a focus hold.
    if (p->chord && (in & DA) == 0u) p->chord = 0;
    if (!p->chord && (in & DA) == DA && (edge & DA) != 0u) {
        p->chord = 1;
        p->act = ACT_NONE;
        p->pin_out = 0;
        p->focus_held = 1;
        p->focus_dir_used = 0;
        p->focus_vi = now;
        p->last_dirs = dirs;
    }
    // While the chord is held, a new direction (or one held for more than 6 VIs) queues a directional
    // retarget; releasing quickly without any direction queues a tap. Directions are swallowed meanwhile.
    if (p->focus_held) {
        const u16 newd = static_cast<u16>(dirs & ~p->last_dirs);
        if (dirs != 0u && (newd != 0u || (!p->focus_dir_used && now - p->focus_vi > 6u))) {
            if (newd != 0u || !p->focus_dir_used) {
                p->req = FR_DIR;
                p->req_dirs = dirs;
            }
            p->focus_dir_used = 1;
        }
        p->last_dirs = dirs;
        if ((in & DA) != DA) {
            p->focus_held = 0;
            if (!p->focus_dir_used && now - p->focus_vi <= FOCUS_TAP_VI) p->req = FR_TAP;
        }
        dirs = 0;
    }
    out |= dirs;
    out |= static_cast<u16>(in & BTN_CD);

    // R on its own (no nearer downed opponent, no chord) is sent as R+L.
    if ((in & BTN_R) != 0u && !p->down_first && !p->chord) out |= BTN_R | BTN_L;

    // C-left is the context action chosen by act_begin: for a pin, holding past PICKUP_VI sends R
    // while a quick release sends L for 4 polls; near the ropes it sends C-up; otherwise C-left.
    if ((edge & BTN_CL) != 0u && !p->chord) act_begin(p, now);
    if (p->act == ACT_PIN) {
        if ((in & BTN_CL) != 0u) {
            if (now - p->act_vi >= PICKUP_VI) out |= BTN_R;
        } else {
            if (now - p->act_vi < PICKUP_VI) p->pin_out = 4;
            p->act = ACT_NONE;
        }
    } else if (p->act == ACT_ROPES) {
        if ((in & BTN_CL) != 0u) out |= BTN_CU;
        else p->act = ACT_NONE;
    } else if (p->act == ACT_CLEFT) {
        if ((in & BTN_CL) != 0u) out |= BTN_CL;
        else p->act = ACT_NONE;
    }
    if (p->pin_out != 0u) {
        out |= BTN_L;
        p->pin_out--;
    }

    // Play out the synthesized stick flick: deflected for the first polls, then one neutral poll.
    if (p->synth != 0u) {
        if (p->synth_t < FLICK_N - 1) {
            outx = p->synth_x;
            outy = p->synth_y;
        }
        if (++p->synth_t >= FLICK_N) p->synth = 0;
    }

    if (ob_out) *ob_out = out;
    if (ox_out) *ox_out = static_cast<u8>(outx);
    if (oy_out) *oy_out = static_cast<u8>(outy);
}

// Guest-memory wrapper around arcctl_port_host: loads the current output buttons/stick from the
// given guest addresses, runs the mapper and writes the results back.
void arcctl_port_impl(int port, u16 in, s8 sx, s8 sy, u32 ob_addr, u32 ox_addr, u32 oy_addr) {
    u16 out = nm::ref<u16>(ob_addr);
    u8 ox = nm::ref<u8>(ox_addr);
    u8 oy = nm::ref<u8>(oy_addr);
    arcctl_port_host(port, in, sx, sy, &out, &ox, &oy);
    nm::ref<u16>(ob_addr) = out;
    nm::ref<u8>(ox_addr) = ox;
    nm::ref<u8>(oy_addr) = oy;
}

// Per-frame update. Rebinds each port to its match slot (only during a match with arcade controls
// on), refreshes the context flags, services queued focus requests and runs the arrow timer.
void arcctl_frame_impl(int arc_on) {
    const u32 now = vi_now();
    const bool in_match = arc_on != 0 && static_cast<s32>(nm::front_end_mode()) == -2 &&
                          static_cast<u16>(nm::match_frames()) != 0xFFFFu;
    for (int port = 0; port < 4; port++) {
        PadState* p = &g_pads[port];
        const int me = in_match ? slot_of_port(port) : -1;
        // The port's slot binding changed: drop all transient state and resync the remembered target.
        if (me != p->slot) {
            p->slot = static_cast<s8>(me);
            p->session = 0;
            p->chord = 0;
            p->act = ACT_NONE;
            p->synth = 0;
            p->focus_held = 0;
            p->pin_out = 0;
            p->req = FR_NONE;
            p->arrow_vi = 0;
            p->last_target = (me >= 0) ? static_cast<s32>(wrestler(me).target_slot()) : -1;
        }
        if (me < 0) continue;

        // Find the nearest lying and nearest standing opponents (the list is nearest-first).
        s8 o[8];
        const int n = opponents(me, o);
        int down = -1, standing = -1;
        for (int i = 0; i < n; i++) {
            if (w_lying(o[i])) {
                if (down < 0) down = o[i];
            } else if (standing < 0) {
                standing = o[i];
            }
        }
        // down_close: a downed opponent within 75 units, in the same area, while the player stands.
        // down_first: that downed opponent is nearer than any standing one.
        p->down_close = (down >= 0 && dist2(me, down) < 75.0f * 75.0f &&
                         w_area(me) == w_area(down) && !w_lying(me)) ? 1 : 0;
        p->down_first = (p->down_close && (standing < 0 || dist2(me, down) < dist2(me, standing))) ? 1 : 0;
        // Rope context from the area code and the distance to the ring edge (200 units from centre).
        const int area = w_area(me);
        const float ax = fabsf_(wx(me));
        const float az = fabsf_(wz(me));
        const float edge_d = 200.0f - (ax > az ? ax : az);
        p->ropes = (area == 2 || (area == 1 && edge_d < 40.0f) || (area != 1 && edge_d > -90.0f)) ? 1 : 0;

        // Service the focus request queued by the input poll.
        if (p->req == FR_TAP) focus_tap(p, me);
        else if (p->req == FR_DIR) focus_dir(p, me, p->req_dirs);
        p->req = FR_NONE;

        // Expire the arrow after ARROW_VI, then show it again whenever the game changes the target itself.
        if (p->arrow_vi != 0u && now - p->arrow_vi > ARROW_VI) {
            p->arrow_vi = 0u;
            p->session = 0;
        }
        const s32 tgt = wrestler(me).target_slot();
        if (tgt != p->last_target) {
            if (tgt >= 0 && tgt < nm_slots() && tgt != me && n > 1) p->arrow_vi = (now - 1u) | 1u;
            p->last_target = tgt;
            p->session = 0;
        }
    }
}

// Draws the target chevron above the head of the port's current target in colour rgb while the
// arrow timer is running: a downward-pointing triangle that bobs at first and fades out at the end.
void arcctl_draw_impl(int port, u32 rgb) {
    if (port < 0 || port > 3) return;
    PadState* p = &g_pads[port];
    if (p->arrow_vi == 0u || p->slot < 0) return;
    const u32 age = vi_now() - p->arrow_vi;
    if (age > ARROW_VI) return;
    const s32 t = wrestler(p->slot).target_slot();
    if (t < 0 || t >= nm_slots() || t == p->slot || !w_in(t)) return;
    float sx = 0.0f, sy = 0.0f;
    if (!head_on_screen(t, &sx, &sy)) return;
    if (sx < -20.0f || sx > 660.0f || sy < -20.0f || sy > 500.0f) return;

    // Fade the alpha over the last ARROW_FADE VIs; bob downwards during the first 40.
    u32 a = 230u;
    if (age > ARROW_VI - ARROW_FADE) a = 230u * (ARROW_VI - age) / ARROW_FADE;
    const int bob = (age < 40u) ? static_cast<int>((40u - age) / 8u) : 0;
    const int x = static_cast<int>(sx);
    const int y = static_cast<int>(sy) - 30 - bob;
    constexpr int W = 13;
    constexpr int H = 12;
    // Dark outline, one pixel larger than the fill.
    for (int r = 0; r < H + 2; r++) {
        int hw = W + 1 - (r * (W + 1)) / (H + 1);
        if (hw < 1) hw = 1;
        native::draw_fill(x - hw, y + r - 1, hw * 2, 1, 0x10101000u | (a * 7u / 10u));
    }
    // Coloured fill, with the top two rows brightened.
    for (int r = 0; r < H; r++) {
        const int hw = W - (r * W) / H;
        if (hw < 2) break;
        const u32 c = (r < 2) ? ((rgb | 0x404040u) & 0xFFFFFFu) : rgb;
        native::draw_fill(x - hw + 1, y + r, (hw - 1) * 2, 1, (c << 8) | a);
    }
}

// Export: resets the arcade controls mapper.
void exp_arcctl_reset(uint8_t*, recomp_context*) { arcctl_reset_impl(); }

// Export: remaps one port. Argument 1 packs the buttons (low 16 bits), stick X (bits 16-23) and
// stick Y (bits 24-31); the fifth argument (stick Y output address) comes from the guest stack.
void exp_arcctl_port(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    const s32 port    = _arg<0, s32>(rdram, ctx);
    const u32 packed  = _arg<1, u32>(rdram, ctx);
    const u32 ob_addr = _arg<2, u32>(rdram, ctx);
    const u32 ox_addr = _arg<3, u32>(rdram, ctx);
    const u32 oy_addr = nm::ref<u32>(static_cast<u32>(ctx->r29) + 0x10u);
    const u16 in = static_cast<u16>(packed & 0xFFFFu);
    const s8  sx = static_cast<s8>((packed >> 16) & 0xFFu);
    const s8  sy = static_cast<s8>((packed >> 24) & 0xFFu);
    arcctl_port_impl(port, in, sx, sy, ob_addr, ox_addr, oy_addr);
}

// Export: per-frame update; argument 0 says whether arcade controls are enabled.
void exp_arcctl_frame(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    arcctl_frame_impl(_arg<0, s32>(rdram, ctx));
}

// Export: draws the target chevron for a port (argument 0) in the given RGB colour (argument 1).
void exp_arcctl_draw(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    arcctl_draw_impl(_arg<0, s32>(rdram, ctx), _arg<1, u32>(rdram, ctx));
}

}  // namespace

namespace native {
// Direct native entry to the per-poll mapper, writing results through host pointers.
void arcctl_port_direct(int port, uint16_t in, int8_t sx, int8_t sy, uint16_t* ob, uint8_t* ox, uint8_t* oy) {
    arcctl_port_host(port, in, sx, sy, ob, ox, oy);
}
// Direct native entry to the per-frame update.
void arcctl_frame_direct(int on) { arcctl_frame_impl(on); }
// Direct native entry to the target chevron draw.
void arcctl_draw_direct(int port, uint32_t rgb) { arcctl_draw_impl(port, rgb); }
}  // namespace native

// Registers the arcade-controls exports so the mod can call them by name.
void arcade_arcctl_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_arcctl_reset", exp_arcctl_reset);
    recomp::overlays::register_base_export("recomp_arcade_arcctl_port", exp_arcctl_port);
    recomp::overlays::register_base_export("recomp_arcade_arcctl_frame", exp_arcctl_frame);
    recomp::overlays::register_base_export("recomp_arcade_arcctl_draw", exp_arcctl_draw);
}
