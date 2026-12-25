// native_gameplay.cpp -- native gameplay overrides migrated from mod/src/gameplay.c:
//   1. gameplay_knocked_down_animation (func_8013FEF4): FAST GET UP rule.
//   2. gameplay_scene_world_matrices   (func_80002268): scene-graph world matrix NaN/overflow
//      guard and match wrestler position sanitizer.
//
// Both override proved originals in the originals tier (tools/lift/native_overrides.json,
// tier "original"; docs/DEVELOPING.md "Changing the game natively"), replacing their legacy
// RECOMP_PATCH entries in mod/recomp/hooks_recomp.c.
#include <array>
#include <atomic>
#include <cstring>
#include <cstdint>
#include <mutex>
#include "librecomp/helpers.hpp"
#include "native_direct_call.h"
#include "nm_constants.h"
#include "nm_fields.h"
#include "nm_globals.h"
#include "nm_views.h"
#include "librecomp/mods.hpp"
#include "librecomp/overlays.hpp"
#include "lifted_overrides.h"
#include "native_draw.h"
#include "native_logic_rt.h"
#include "native_save.h"
#include "native_tron.h"

int32_t arcade_scene_emit_native(uint8_t* rdram, uint32_t gfx, int32_t slot, int32_t first);

extern "C" {
void func_80001E08(uint8_t* rdram, recomp_context* ctx);  // mat4_mul(a, b, out)
}

namespace {

// ---- Game RAM bounds & Wrestler record layout (32-slot engine) ----
constexpr u32 WRESTLER_STRIDE = nm::consts::RecordSize::kWrestler;
constexpr int MAX_SLOTS       = nm::consts::Slots::kMaxWideSlots;

// Knockdown state & base animation IDs (level 0 = quick get-up)
constexpr s32 STATE_KNOCKED_DOWN   = 0x4F;
constexpr u16 ANIM_DOWN_UP_A       = 0x2F79u;
constexpr u16 ANIM_DOWN_UP_B       = 0x2F7Eu;
constexpr u16 ANIM_DOWN_FACEDOWN_A = 0x2FBCu;
constexpr u16 ANIM_DOWN_FACEDOWN_B = 0x2FD5u;

// Scene graph node matrix offsets (func_80002268)
constexpr u32 NODE_LOCAL  = nm::consts::RecordSize::kBoneMatrixOffset;             // f32[16]: local 4x4 transform matrix
constexpr u32 NODE_WORLD  = NODE_LOCAL + nm::consts::RecordSize::kMtxF;            // f32[16]: computed world 4x4 transform matrix
constexpr u32 MAT4_BYTES  = nm::consts::RecordSize::kMtxF;

// IEEE-754 thresholds for matrix / position corruption detection
constexpr u32 F32_EXP_MASK   = 0x7F800000u;
constexpr u32 F32_HUGE_EXP   = 0x49800000u;  // |v| >= 2^20 (arena coordinates are a few thousand)
constexpr u32 F32_ONE_BITS   = 0x3F800000u;  // 1.0f

constexpr int MAX_TREE_DEPTH = 64;
constexpr int ROOT_CACHE_CAP = 256;

std::atomic<bool> g_fast_getup{true};

struct GameplayShare {
    u32 save_sanitize_fn;
    u32 save_restore_fn;
    u32 qa_move_entry_fn;
    u32 roster_random_ord_fn;
    u32 variant_random_pick_fn;
    u32 cpu_pre_fn;
    u32 cpu_post_fn;
    u32 tron_scene_begin_fn;
    u32 tron_scene_end_fn;
    u32 draw_scene_end_fn;
    u32 heap_service_fn;
    u32 roster_service_fn;
    u32 pad_hook_fn;
    u32 roster_build_pages_fn;
    u32 roster_pages_from_save_fn;
    u32 hook_fns[36];
};

GameplayShare g_share{};
std::atomic<bool> g_shared{false};

// Returns true if an N64 virtual address falls within RDRAM or extended mod RAM.
inline bool is_mod_ptr(u32 a) {
    return a >= nm::consts::Memory::kRdramMin && a < nm::consts::Memory::kReadableEnd;
}

// Thin helper for sign-extending 32-bit values into MIPS 64-bit general-purpose registers.
struct AbiOut {
    gpr& reg;
    // Sign-extends a 32-bit signed integer into the bound MIPS guest register.
    void operator=(s32 v) const { reg = static_cast<gpr>(static_cast<int64_t>(v)); }
};

// Last known-good world matrix per scene root node so a corrupted root snaps back to its
// previous valid world transform instead of collapsing to the world origin.
struct RootCache {
    std::array<u32, ROOT_CACHE_CAP> node_addrs{};
    std::array<std::array<u32, 16>, ROOT_CACHE_CAP> matrices{};
    int next_evict = 0;

    // Looks up a cached scene root node address and returns its slot index, or -1 if absent.
    int find(u32 node) const {
        for (int i = 0; i < ROOT_CACHE_CAP; i++) {
            if (node_addrs[i] == node) return i;
        }
        return -1;
    }

    // Snapshots a root node's valid 4x4 world matrix into the ring cache, evicting FIFO when full.
    void save(u32 node, u32 mat_addr) {
        int idx = find(node);
        if (idx < 0) {
            idx = next_evict;
            next_evict = (next_evict + 1) % ROOT_CACHE_CAP;
            node_addrs[idx] = node;
        }
        for (u32 i = 0u; i < 16u; i++) {
            matrices[idx][i] = nm::ref<u32>(mat_addr + 4u * i);
        }
    }

    // Restores a cached root world matrix back into both the node's world and local transforms.
    void restore(int idx, u32 world_addr, u32 local_addr) const {
        for (u32 i = 0u; i < 16u; i++) {
            const u32 w = matrices[idx][i];
            nm::ref<u32>(world_addr + 4u * i) = w;
            nm::ref<u32>(local_addr + 4u * i) = w;
        }
    }
};

RootCache g_root_cache;
std::array<std::array<u32, 3>, MAX_SLOTS> g_last_good_pos{};

// Returns true if a guest virtual address points inside the readable guest RAM / extended heap window
// (0x80000400..0x9FFFFFFF, covering low RDRAM, HEAP_MID 0x80910000+, and HEAP_HIGH 0x90000000+).
inline bool is_rdram_ptr(u32 addr) {
    return addr >= nm::consts::Memory::kRdramMin && addr < nm::consts::Memory::kReadableEnd;
}

// Returns the active match wrestler slot count (1..32), defaulting to 4 if RAM holds an out-of-range value.
inline int active_match_slots() {
    const int n = static_cast<int>(static_cast<u8>(nm::hud_player_count()));
    return (n >= 1 && n <= MAX_SLOTS) ? n : nm::consts::Slots::kStockSlotCount;
}

// Tests raw IEEE-754 float bits for NaN, Inf, or extreme arena-breaking magnitude (|v| >= 2^20).
inline bool is_float_corrupt(u32 bits) {
    const u32 exp = bits & F32_EXP_MASK;
    return exp == F32_EXP_MASK || exp >= F32_HUGE_EXP;
}

// Scans all 16 entries of a 4x4 float matrix in RDRAM and returns true if any element is corrupt.
bool is_matrix_corrupt(u32 mat_addr) {
    for (u32 i = 0u; i < 16u; i++) {
        if (is_float_corrupt(nm::ref<u32>(mat_addr + 4u * i))) return true;
    }
    return false;
}

// Writes a 4x4 floating-point identity matrix into RDRAM as a safe fallback for broken scene nodes.
void write_identity_matrix(u32 mat_addr) {
    for (u32 i = 0u; i < 16u; i++) {
        nm::ref<u32>(mat_addr + 4u * i) = (i % 5u == 0u) ? F32_ONE_BITS : 0u;
    }
}

// Returns true if any other active wrestler with SPECIAL active is currently targeting `wrestler_addr`.
bool has_special_opponent_targeting(u32 wrestler_addr) {
    if (wrestler_addr < nm::addr::wrestler_records) return false;
    const u32 my_slot = (wrestler_addr - nm::addr::wrestler_records) / WRESTLER_STRIDE;
    const int slots = active_match_slots();
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);

    for (int s = 0; s < slots; s++) {
        if (static_cast<u32>(s) == my_slot) continue;
        const nm::view::WrestlerView other = wrestlers[s];
        if (static_cast<u16>(other.superstar()) == nm::consts::Slots::kEmptySuperstar) continue;
        const u8 spirit_flags = other.meter_flags();
        const s32 target = other.target_slot();
        if ((spirit_flags & 0x06u) != 0u && target == static_cast<s32>(my_slot)) {
            return true;
        }
    }
    return false;
}

// Protects active wrestler world coordinates from NaN / extreme-magnitude blowups before
// scene matrices are evaluated from them.
void sanitize_wrestler_positions() {
    const s32 mode = nm::front_end_mode();
    if (mode != -2 && mode != -6) return;

    const int span = active_match_slots();
    const int limit = span > nm::consts::Slots::kMaxEngineSlotCount ? span : nm::consts::Slots::kMaxEngineSlotCount;
    const nm::view::WrestlerView wrestlers(nm::addr::wrestler_records);
    for (int s = 0; s < limit && s < MAX_SLOTS; s++) {
        const nm::view::WrestlerView w = wrestlers[s];
        const u16 id = w.superstar();
        if (id == 0u || id == nm::consts::Slots::kEmptySuperstar) continue;

        const u32 cur[3] = {
            static_cast<u32>(static_cast<s32>(w.x_bits())),
            static_cast<u32>(static_cast<s32>(w.y_bits())),
            static_cast<u32>(static_cast<s32>(w.z_bits())),
        };
        const bool bad = is_float_corrupt(cur[0]) || is_float_corrupt(cur[1]) || is_float_corrupt(cur[2]);
        if (bad) {
            const auto& prev = g_last_good_pos[s];
            if ((prev[0] | prev[1] | prev[2]) != 0u) {
                w.x_bits() = static_cast<s32>(prev[0]);
                w.y_bits() = static_cast<s32>(prev[1]);
                w.z_bits() = static_cast<s32>(prev[2]);
            }
        } else {
            g_last_good_pos[s][0] = cur[0];
            g_last_good_pos[s][1] = cur[1];
            g_last_good_pos[s][2] = cur[2];
        }
    }
}

// Recursively evaluates scene-graph world matrices from local and parent transforms.
// Repairs corrupted world matrices from the root cache, parent transform, or identity and logs the fault.
void update_scene_tree(u32 node, int depth) {
    while (is_rdram_ptr(node) && depth < MAX_TREE_DEPTH) {
        const nm::view::BoneView bone(node);
        const u32 parent = static_cast<P<void>>(bone.parent()).a;
        const u32 local_mat = bone.addr() + NODE_LOCAL;
        const u32 world_mat = bone.addr() + NODE_WORLD;

        if (parent == 0u) {
            native::mem_copy_memory(local_mat, world_mat, static_cast<s32>(MAT4_BYTES));
        } else {
            native::nm_mtx_mul_f(local_mat, parent + NODE_WORLD, world_mat);
        }

        const bool bad = is_matrix_corrupt(world_mat);
        if (parent == 0u && !bad) {
            g_root_cache.save(node, world_mat);
        } else if (bad) {
            const int cached = (parent == 0u) ? g_root_cache.find(node) : -1;
            if (cached >= 0) {
                g_root_cache.restore(cached, world_mat, local_mat);
            } else if (is_rdram_ptr(parent) && !is_matrix_corrupt(parent + NODE_WORLD)) {
                native::mem_copy_memory(static_cast<s32>(parent + NODE_WORLD), world_mat, static_cast<s32>(MAT4_BYTES));
            } else {
                write_identity_matrix(world_mat);
            }
            // QA flight-recorder counter for bad matrices: [0]=count, [1]=last node, [2]=VI frame.
            nm::ref<u32>(nm::addr::flight_badmtx + 0u) += 1u;
            nm::ref<u32>(nm::addr::flight_badmtx + 4u) = node;
            nm::ref<u32>(nm::addr::flight_badmtx + 8u) = static_cast<u32>(static_cast<s32>(nm::vi_count()));
        }

        const u32 child = static_cast<P<void>>(bone.child()).a;
        if (child != 0u) {
            update_scene_tree(child, depth + 1);
        }
        node = static_cast<P<void>>(bone.next()).a;
    }
}

// Mod export that toggles the FAST GET UP knockdown recovery rule from the first guest argument.
void gameplay_fast_getup_export(uint8_t* rdram, recomp_context* ctx) {
    g_fast_getup.store(_arg<0, int32_t>(rdram, ctx) != 0, std::memory_order_relaxed);
}

// ---- Royal Rumble CPU elimination AI (migrated from mod/src/gameplay.c) ----
constexpr float RR_EDGE       = 200.0f;
constexpr float RR_NEAR       = 68.0f;
constexpr float RR_CLOSE_EDGE = 46.0f;
constexpr float RR_RUNUP      = 92.0f;
constexpr float RR_HIT2       = 92.0f * 92.0f;
constexpr float RR_CLOSE2     = 96.0f * 96.0f;
constexpr s16   RR_LOW_SPIRIT = 38;      // 0..100 scale (strictly below starting 50: orange / red / DANGER)
constexpr u8    RR_HOLD       = 30;
constexpr u8    RR_FOCUS      = 15;
constexpr int   RR_MAX_FOCUS  = 3;       // Avoid swarming > 3 attackers onto a single opponent when others are open
constexpr int   RR_MAX_RUSH   = 2;       // At most 2 CPUs rush the same apron or rope-edge victim simultaneously
constexpr float RR_CROWD_R2   = 95.0f * 95.0f;
constexpr float RR_CLUMP_R2   = 85.0f * 85.0f;
constexpr u8    W_DANGER      = 0x01u;
constexpr u8    W_SPEC_READY  = 0x02u;
constexpr u8    W_SPEC_ACTIVE = 0x04u;
constexpr s32   W_ST_RUNNING  = 0x03;    // gla_wrestler_state_3_running
constexpr s32   W_ST_RUN_HIT  = 0x07;    // gce_wrestler_state_7_running_strike
constexpr s32   W_ST_STRIKING = 0x22;    // gce_wrestler_state_34_striking

enum : u8 {
    RP_NONE = 0,
    RP_RUN_UP,
    RP_RUN,
    RP_APRON,
    RP_APRON_STRIKE,
    RP_EDGE_STRIKE,
    RP_SPREAD
};
struct RRPlan { s8 prey = 0; u8 phase = RP_NONE, t = 0, cool = 0, focus = 0, hold = 0, spread_cool = 0; float goal_x = 0.0f, goal_z = 0.0f; };
RRPlan g_rr_plan[MAX_SLOTS];

// Returns the absolute value of a float for Royal Rumble AI geometry calculations.
inline float rr_fabs(float v) { return v < 0.0f ? -v : v; }
// Reads a wrestler's current ring-plane world X coordinate from their wrestler record.
inline float rr_wx(nm::view::WrestlerView w) { return w.body_x(); }
// Reads a wrestler's current ring-plane world Z coordinate from their wrestler record.
inline float rr_wz(nm::view::WrestlerView w) { return w.body_z(); }
// Returns true if wrestler record `w` is an occupied, non-eliminated match participant.
inline bool rr_in(nm::view::WrestlerView w) {
    return static_cast<u16>(w.superstar()) != nm::consts::Slots::kEmptySuperstar &&
           (w.match_flags() & nm::consts::WrestlerFlags::SlotMatchFlags::kEliminated) == 0u;
}
// Returns true if wrestler `w` is currently standing inside the ring area.
inline bool rr_ring(nm::view::WrestlerView w) { return (w.area_bits() & 0x7FFu) == 1u; }
// Returns true if wrestler `w` is currently out on the ring apron.
inline bool rr_apron(nm::view::WrestlerView w) { return (w.area_bits() & 0x7FFu) == 2u; }
// Returns true if wrestler `w` has the DANGER spirit flag set.
inline bool rr_danger(nm::view::WrestlerView w) { return (w.meter_flags() & W_DANGER) != 0u; }
// Returns true if wrestler `w` is vulnerable to elimination (DANGER or low spirit <= 30/100).
inline bool rr_low_spirit(nm::view::WrestlerView w) {
    return rr_danger(w) || static_cast<s16>(w.spirit()) <= RR_LOW_SPIRIT;
}
// Returns true if wrestler `w` has Special ready (bit 2) or active (bit 4).
inline bool rr_has_special(nm::view::WrestlerView w) {
    return (w.meter_flags() & (W_SPEC_READY | W_SPEC_ACTIVE)) != 0u;
}
// Returns true if wrestler `w` has Special actively flashing/armed (bit 4).
inline bool rr_special_active(nm::view::WrestlerView w) {
    return (w.meter_flags() & W_SPEC_ACTIVE) != 0u;
}
// Returns true if wrestler `w` is lying down on the mat (not a standing/groggy target).
inline bool rr_lying(nm::view::WrestlerView w) {
    return (w.flags_80() & 8u) != 0u;
}
// Returns true if `a` and `b` are teammates in a team Battle Royal / Rumble.
inline bool rr_same_team(nm::view::WrestlerView a, nm::view::WrestlerView b) {
    const u32 mf = static_cast<u32>(static_cast<s32>(nm::match_flags()));
    if ((mf & (nm::consts::MatchFlags::kTeamLow | nm::consts::MatchFlags::kTeamHigh)) == 0u) return false;
    return (static_cast<u8>(a.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kSideSelect) ==
           (static_cast<u8>(b.control_flags()) & nm::consts::WrestlerFlags::ControlFlags::kSideSelect);
}
// Returns a typed view of wrestler record slot `s`.
inline nm::view::WrestlerView rr_wr(int s) { return nm::view::WrestlerView(nm::addr::wrestler_records)[s]; }

// Converts an XZ movement vector into an 8-way N64 D-pad input bitmask for Royal Rumble CPU steering.
u16 rr_dpad_to(float dx, float dz) {
    const float ax = rr_fabs(dx), az = rr_fabs(dz);
    u16 b = 0;
    if (az > ax * 0.414f) b |= dz > 0.0f ? 0x0800u : 0x0400u;
    if (ax > az * 0.414f) b |= dx > 0.0f ? 0x0100u : 0x0200u;
    return b;
}

// Finds the closest ring rope to wrestler `w`, stores its outward normal in `(nx, nz)`, and returns distance to the rope.
float rr_rope_of(nm::view::WrestlerView w, float* nx, float* nz) {
    const float x = rr_wx(w), z = rr_wz(w);
    if (rr_fabs(x) >= rr_fabs(z)) {
        *nx = x >= 0.0f ? 1.0f : -1.0f;
        *nz = 0.0f;
        return RR_EDGE - rr_fabs(x);
    }
    *nx = 0.0f;
    *nz = z >= 0.0f ? 1.0f : -1.0f;
    return RR_EDGE - rr_fabs(z);
}

// Computes Manhattan distance on the ring XZ plane between two wrestler records.
inline float rr_dist1(nm::view::WrestlerView a, nm::view::WrestlerView b) {
    return rr_fabs(rr_wx(a) - rr_wx(b)) + rr_fabs(rr_wz(a) - rr_wz(b));
}

// Counts how many other active in-ring wrestlers (human or CPU) are currently targeting slot `target`.
int rr_focus_count(int self_slot, int target) {
    int cnt = 0;
    const int n = active_match_slots();
    for (int k = 0; k < n; ++k) {
        if (k == self_slot || k == target) continue;
        const nm::view::WrestlerView w = rr_wr(k);
        if (!rr_in(w) || !rr_ring(w)) continue;
        const bool plan_on = (g_rr_plan[k].phase != RP_NONE && g_rr_plan[k].phase != RP_SPREAD &&
                              static_cast<int>(g_rr_plan[k].prey) == target);
        if (plan_on || static_cast<int>(w.target_slot()) == target) ++cnt;
    }
    return cnt;
}

// Counts how many other CPUs are already executing an active elimination rush on `target`.
int rr_rush_count(int self_slot, int target) {
    int cnt = 0;
    const int n = active_match_slots();
    for (int k = 0; k < n; ++k) {
        if (k == self_slot || k == target) continue;
        const u8 ph = g_rr_plan[k].phase;
        if (ph != RP_NONE && ph != RP_SPREAD && static_cast<int>(g_rr_plan[k].prey) == target) ++cnt;
    }
    return cnt;
}

// Counts how many other active in-ring wrestlers (excluding `skip_a` and `skip_b`) are within `r2` of `(x, z)`.
int rr_local_density(int skip_a, int skip_b, float x, float z, float r2) {
    int cnt = 0;
    const int n = active_match_slots();
    for (int k = 0; k < n; ++k) {
        if (k == skip_a || k == skip_b) continue;
        const nm::view::WrestlerView w = rr_wr(k);
        if (!rr_in(w) || !rr_ring(w)) continue;
        const float dx = rr_wx(w) - x, dz = rr_wz(w) - z;
        if (dx * dx + dz * dz < r2) ++cnt;
    }
    return cnt;
}

// Picks the least-crowded ring quadrant anchor point for anti-clump dispersion.
void rr_pick_open_quadrant(int slot, float mx, float mz, float* out_x, float* out_z) {
    static constexpr float kQuad[4][2] = {
        { -115.0f, -115.0f },
        {  115.0f, -115.0f },
        { -115.0f,  115.0f },
        {  115.0f,  115.0f }
    };
    int best = 0;
    float best_score = 1e9f;
    for (int q = 0; q < 4; ++q) {
        const float qx = kQuad[q][0], qz = kQuad[q][1];
        const int dens = rr_local_density(slot, -1, qx, qz, 130.0f * 130.0f);
        const float d = rr_fabs(qx - mx) + rr_fabs(qz - mz);
        // Prefer lowest wrestler density; break ties by moving away from our current clump (not too far).
        const float score = static_cast<float>(dens) * 180.0f + rr_fabs(d - 180.0f) * 0.35f;
        if (score < best_score) { best_score = score; best = q; }
    }
    *out_x = kQuad[best][0];
    *out_z = kQuad[best][1];
}

// Picks the highest-priority Royal Rumble target for CPU slot `slot` (human and CPU opponents alike,
// never targeting teammates). Balances elimination opportunities with target spreading and spatial
// density so CPUs form distinct brawls across the ring instead of swarming one opponent:
//   1. Uncrowded opponent on the apron (< RR_MAX_RUSH rushers, < RR_MAX_FOCUS focused).
//   2. Uncrowded standing/groggy opponent near the ropes who has low spirit / DANGER (or CPU has Special).
//   3. Best open opponent in the ring (penalizing targets with multiple attackers and dense clumps,
//      strictly avoiding targets with >= RR_MAX_FOCUS attackers whenever any less-crowded opponent exists).
// Sets `*elim_now` when an immediate elimination tactic should engage.
int rr_choose(int slot, nm::view::WrestlerView me, bool* elim_now) {
    int best_apron = -1, best_elim = -1, best_open = -1, best_any = -1;
    float ba = 1e9f, be = 1e9f, bo = 1e9f, bany = 1e9f;
    const bool me_spec = rr_special_active(me);
    const int cur_tgt = static_cast<int>(me.target_slot());
    for (int o = 0, n = active_match_slots(); o < n; o++) {
        if (o == slot) continue;
        const nm::view::WrestlerView w = rr_wr(o);
        if (!rr_in(w) || (!rr_ring(w) && !rr_apron(w))) continue;
        if (rr_same_team(me, w)) continue;
        const float d = rr_dist1(w, me);
        const int foc = rr_focus_count(slot, o);
        const int rsh = rr_rush_count(slot, o);
        if (rr_apron(w)) {
            if (rsh < RR_MAX_RUSH && foc < RR_MAX_FOCUS) {
                float k = d + static_cast<float>(rsh) * 90.0f;
                if (rr_danger(w)) k *= 0.45f;
                else if (rr_low_spirit(w)) k *= 0.70f;
                if (k < ba) { ba = k; best_apron = o; }
            }
            continue;
        }
        // Inside the ring: evaluate local crowd density, focus crowding, and elimination readiness.
        float nx = 0.0f, nz = 0.0f;
        const float edge = rr_rope_of(w, &nx, &nz);
        const int dens = rr_local_density(slot, o, rr_wx(w), rr_wz(w), RR_CROWD_R2);
        const bool weak = rr_low_spirit(w);
        if (!rr_lying(w) && edge <= RR_NEAR && (weak || me_spec) && rsh < RR_MAX_RUSH && foc < RR_MAX_FOCUS) {
            float k = d + edge * 1.5f + static_cast<float>(foc) * 70.0f + static_cast<float>(dens) * 45.0f;
            if (rr_danger(w)) k *= 0.55f;
            else if (weak) k *= 0.78f;
            if (k < be) { be = k; best_elim = o; }
        }
        const float sp = static_cast<float>(std::max<s16>(0, static_cast<s16>(w.spirit())));
        float focus_pen = 0.0f;
        if (foc == 1) focus_pen = 95.0f;
        else if (foc == 2) focus_pen = 240.0f;
        else if (foc >= RR_MAX_FOCUS) focus_pen = 500.0f + static_cast<float>(foc - RR_MAX_FOCUS) * 180.0f;
        float k = sp * 3.5f + d + focus_pen + static_cast<float>(dens) * 90.0f + (edge <= RR_NEAR ? -35.0f : 0.0f);
        if (o == cur_tgt && foc <= 2 && dens <= 3) k -= 55.0f;
        if (foc < RR_MAX_FOCUS && k < bo) { bo = k; best_open = o; }
        if (k < bany) { bany = k; best_any = o; }
    }
    if (best_apron >= 0) { *elim_now = true;  return best_apron; }
    if (best_elim >= 0)  { *elim_now = true;  return best_elim; }
    *elim_now = false;
    return best_open >= 0 ? best_open : best_any;
}

// Steps the Royal Rumble / Battle Royal CPU elimination AI for one CPU-controlled wrestler slot.
// Strictly gated on Over-The-Top-Rope rules (MatchRules::kBit400): breaks prolonged holds when
// pinfalls are off, prevents swarming by capping attackers per target and favoring open ring pockets,
// knocks opponents off the apron with Strong Strikes, and drives low-spirit / Special-targeted
// rope-edge opponents over the top rope.
void rumble_ai_step(s32 slot, bool enabled) {
    const int slots = active_match_slots();
    if (slot < 0 || slot >= slots) return;
    if (!enabled) return;
    RRPlan* p = &g_rr_plan[slot];
    const nm::view::WrestlerView me = rr_wr(slot);
    const nm::view::AiRecordView ai(static_cast<P<void>>(nm::ai_record_now()));
    const u32 rules = static_cast<u32>(static_cast<s32>(nm::match_rules()));
    if ((rules & nm::consts::MatchRules::kBit400) == 0u ||
        static_cast<s32>(nm::ptr<s32>(nm::addr::match_slot_controllers)[slot]) != 0 ||
        !is_mod_ptr(ai.addr()) || !rr_in(me) || !rr_ring(me)) {
        p->phase = RP_NONE;
        return;
    }
    const s32 st = me.state();
    constexpr s32 kIdleState = static_cast<s32>(nm::consts::WrestlerStateId::kIdle);
    if (p->cool != 0u) p->cool--;
    if (p->spread_cool != 0u) p->spread_cool--;
    // Release prolonged pin/submission holds when pinfalls are off.
    if ((st == 0x44 || st == 0x48 || st == 0x4A) && (rules & 0x10u) == 0u) {
        if (++p->hold > RR_HOLD) {
            ai.buttons_held() = 0x0010u;
            ai.buttons_pressed() = 0x0010u;
        }
        return;
    }
    p->hold = 0;

    // Immediate apron scan: snap onto any uncrowded nearby apron opponent (< RR_MAX_RUSH rushers).
    if ((p->phase == RP_NONE || p->phase == RP_RUN_UP || p->phase == RP_SPREAD) && st == kIdleState && p->cool == 0u) {
        int apron_o = -1;
        float best_d = 1e9f;
        for (int o = 0; o < slots; o++) {
            if (o == slot) continue;
            const nm::view::WrestlerView w = rr_wr(o);
            if (!rr_in(w) || !rr_apron(w) || rr_same_team(me, w)) continue;
            if (rr_rush_count(slot, o) >= RR_MAX_RUSH || rr_focus_count(slot, o) >= RR_MAX_FOCUS) continue;
            const float d = rr_dist1(w, me);
            if (d < best_d) { best_d = d; apron_o = o; }
        }
        if (apron_o >= 0) {
            me.target_slot() = apron_o;
            p->prey = static_cast<s8>(apron_o);
            p->phase = RP_APRON;
            p->t = 0;
            p->focus = 0;
        }
    }

    // Periodic target focus, anti-swarming check, and elimination plan selection.
    if (p->phase == RP_NONE && st == kIdleState && ++p->focus >= RR_FOCUS) {
        p->focus = 0;
        bool elim_now = false;
        const int o = rr_choose(slot, me, &elim_now);
        if (o >= 0) {
            me.target_slot() = o;
            const nm::view::WrestlerView tgt = rr_wr(o);
            // If CPU just earned Special (bit 2 ready, not yet activated), let stock AI activate it first unless target is on the apron.
            const bool waiting_spec_taunt = ((me.meter_flags() & W_SPEC_READY) != 0u) && !rr_apron(tgt);
            if (elim_now && p->cool == 0u && !waiting_spec_taunt) {
                p->prey = static_cast<s8>(o);
                p->t = 0;
                if (rr_apron(tgt)) {
                    p->phase = RP_APRON;
                } else {
                    float nx = 0.0f, nz = 0.0f;
                    const float edge = rr_rope_of(tgt, &nx, &nz);
                    const float dx = rr_wx(tgt) - rr_wx(me);
                    const float dz = rr_wz(tgt) - rr_wz(me);
                    const float d2 = dx * dx + dz * dz;
                    const float inward = (rr_wx(tgt) - rr_wx(me)) * nx + (rr_wz(tgt) - rr_wz(me)) * nz;
                    if (edge <= RR_CLOSE_EDGE && d2 <= RR_CLOSE2 && inward > 10.0f) {
                        p->phase = RP_EDGE_STRIKE;
                    } else {
                        p->phase = RP_RUN_UP;
                    }
                }
            } else if (p->spread_cool == 0u && !waiting_spec_taunt) {
                // Anti-clump dispersion: if idle inside a tight pileup (>= 4 other wrestlers within 85u)
                // and our target is also buried in a dense clump, step out toward the least-crowded quadrant.
                const float mx = rr_wx(me), mz = rr_wz(me);
                const int my_clump = rr_local_density(slot, -1, mx, mz, RR_CLUMP_R2);
                const int tgt_clump = rr_local_density(slot, o, rr_wx(tgt), rr_wz(tgt), RR_CLUMP_R2);
                if (my_clump >= 4 && tgt_clump >= 3) {
                    rr_pick_open_quadrant(slot, mx, mz, &p->goal_x, &p->goal_z);
                    p->phase = RP_SPREAD;
                    p->t = 0;
                }
            }
        }
    }
    if (p->phase == RP_NONE) return;

    if (p->phase == RP_SPREAD) {
        if (st != kIdleState || ++p->t > 24) {
            p->phase = RP_NONE;
            p->spread_cool = 75;
            return;
        }
        const float ex = p->goal_x - rr_wx(me), ez = p->goal_z - rr_wz(me);
        if (rr_fabs(ex) + rr_fabs(ez) <= 32.0f) {
            p->phase = RP_NONE;
            p->spread_cool = 75;
            return;
        }
        ai.buttons_held() = rr_dpad_to(ex, ez);
        ai.buttons_pressed() = 0u;
        return;
    }

    const nm::view::WrestlerView v = rr_wr(p->prey);
    float nx = 0.0f, nz = 0.0f;
    const float edge = rr_rope_of(v, &nx, &nz);
    const bool still_elim_target =
        rr_in(v) && !rr_same_team(me, v) &&
        (rr_apron(v) || (rr_ring(v) && !rr_lying(v) && (rr_low_spirit(v) || rr_special_active(me))));
    if (!still_elim_target) {
        p->phase = RP_NONE;
        return;
    }

    const float vx = rr_wx(v), vz = rr_wz(v), mx = rr_wx(me), mz = rr_wz(me);
    const float dx = vx - mx, dz = vz - mz;
    const float d2 = dx * dx + dz * dz;
    u16 held = 0, pressed = 0;

    switch (p->phase) {
    case RP_RUN_UP: {
        if (st != kIdleState) return;
        if (rr_apron(v)) { p->phase = RP_APRON; p->t = 0; return; }
        if (edge > RR_NEAR || ++p->t > 160) { p->phase = RP_NONE; p->cool = 24; return; }
        // If we are already close on the inward side of a rope-edge target, hit a Strong Strike directly.
        const float inward = dx * nx + dz * nz;
        if (edge <= RR_CLOSE_EDGE && d2 <= RR_CLOSE2 && inward > 10.0f) {
            p->phase = RP_EDGE_STRIKE;
            p->t = 0;
            return;
        }
        const float ex = vx - nx * RR_RUNUP - mx;
        const float ez = vz - nz * RR_RUNUP - mz;
        if (rr_fabs(ex) + rr_fabs(ez) > 26.0f) {
            held = rr_dpad_to(ex, ez);
            break;
        }
        // Start running toward the opponent using C-Down (0x0004) in held + pressed!
        me.target_slot() = static_cast<s32>(p->prey);
        const u16 dir = rr_dpad_to(dx, dz);
        held = static_cast<u16>(dir | 0x0004u);
        pressed = 0x0004u;
        p->phase = RP_RUN;
        p->t = 0;
        break;
    }
    case RP_RUN: {
        // State 3 = gla_wrestler_state_3_running, state 7 = gce_wrestler_state_7_running_strike.
        if (++p->t > 85) { p->phase = RP_NONE; p->cool = 36; return; }
        if (st == W_ST_RUN_HIT) {
            // Running strike is already executing; let it finish cleanly.
            if (p->t > 24) { p->phase = RP_NONE; p->cool = 30; }
            return;
        }
        if (st != W_ST_RUNNING && p->t > 8) { p->phase = RP_NONE; p->cool = 30; return; }
        const u16 dir = rr_dpad_to(dx, dz);
        held = (st == W_ST_RUNNING) ? dir : static_cast<u16>(dir | 0x0004u);
        if (d2 < RR_HIT2) {
            held = static_cast<u16>(dir | 0x4000u);
            pressed = 0x4000u;
        }
        break;
    }
    case RP_APRON: {
        if (!rr_apron(v)) { p->phase = RP_NONE; return; }
        if (st != kIdleState) return;
        if (++p->t > 180) { p->phase = RP_NONE; p->cool = 30; return; }
        // Stand inside the ring directly opposite the opponent on the apron.
        float ix = vx, iz = vz;
        if (nx != 0.0f) ix = nx * (RR_EDGE - 26.0f);
        else iz = nz * (RR_EDGE - 26.0f);
        const float ex = ix - mx, ez = iz - mz;
        if (rr_fabs(ex) + rr_fabs(ez) > 22.0f) {
            held = rr_dpad_to(ex, ez);
            break;
        }
        // Launch a Strong Strike (hold B = 0x4000 toward opponent -> guaranteed 100% apron knock-off!).
        me.target_slot() = static_cast<s32>(p->prey);
        const u16 dir = rr_dpad_to(dx, dz);
        held = static_cast<u16>(dir | 0x4000u);
        pressed = 0x4000u;
        p->phase = RP_APRON_STRIKE;
        p->t = 0;
        break;
    }
    case RP_APRON_STRIKE: {
        if (++p->t > 45) { p->phase = RP_NONE; p->cool = 18; return; }
        // Hold B while in striking state (0x22) for ~14 frames so the engine executes a Strong Strike (0x4418 -> rope_bit 0x800).
        if (st == W_ST_STRIKING && p->t <= 16) {
            held = static_cast<u16>(rr_dpad_to(dx, dz) | 0x4000u);
            break;
        }
        if (st == kIdleState && p->t > 6) {
            p->phase = rr_apron(v) ? RP_APRON : RP_NONE;
            p->t = 0;
            p->cool = rr_apron(v) ? 6 : 24;
        }
        return;
    }
    case RP_EDGE_STRIKE: {
        if (rr_apron(v)) { p->phase = RP_APRON; p->t = 0; return; }
        if (++p->t > 70) { p->phase = RP_NONE; p->cool = 24; return; }
        if (st == W_ST_STRIKING && p->t <= 20) {
            held = static_cast<u16>(rr_dpad_to(dx, dz) | 0x4000u);
            break;
        }
        if (st != kIdleState) {
            if (p->t > 28) { p->phase = RP_NONE; p->cool = 24; }
            return;
        }
        // Align squarely inward along the rope normal (52u in front of target) so the victim faces
        // within the +-20 deg window required by phys_at_ropes_back_square to go over the top rope.
        const float ex = vx - nx * 52.0f - mx;
        const float ez = vz - nz * 52.0f - mz;
        if (rr_fabs(ex) + rr_fabs(ez) > 22.0f) {
            held = rr_dpad_to(ex, ez);
            break;
        }
        me.target_slot() = static_cast<s32>(p->prey);
        const u16 dir = rr_dpad_to(dx, dz);
        held = static_cast<u16>(dir | 0x4000u);
        pressed = 0x4000u;
        break;
    }
    }
    ai.buttons_held() = held;
    ai.buttons_pressed() = pressed;
}

// Mod export wrapper that binds guest RDRAM and runs one Royal Rumble CPU elimination AI step.
void gameplay_rumble_ai_export(uint8_t* rdram, recomp_context* ctx) {
    lift_set_rdram(rdram);
    rumble_ai_step(_arg<0, s32>(rdram, ctx), _arg<1, s32>(rdram, ctx) != 0);
}

}  // namespace

namespace native {
void gameplay_mark_shared() {
    g_shared.store(true, std::memory_order_release);
}
// Direct native setter for the FAST GET UP knockdown recovery toggle.
void gameplay_set_fast_getup_direct(int on) {
    g_fast_getup.store(on != 0, std::memory_order_relaxed);
}
// Direct native entry point for stepping the Royal Rumble CPU elimination AI for a wrestler slot.
void gameplay_rumble_ai_direct(int32_t slot, bool enabled) {
    rumble_ai_step(slot, enabled);
}
}  // namespace native

// Registers gameplay module base exports with the overlay runtime.
void arcade_gameplay_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_gameplay_set_fast_getup", gameplay_fast_getup_export);
    recomp::overlays::register_base_export("recomp_arcade_gameplay_rumble_ai", gameplay_rumble_ai_export);
}

// Returns the mod callback address for picking a random roster ordinal, or 0 if not yet shared.
u32 native_gameplay_random_ord_fn() {
    return g_shared.load(std::memory_order_acquire) ? g_share.roster_random_ord_fn : 0u;
}

// Returns the mod callback address for choosing a random Superstar costume variant, or 0 if not yet shared.
u32 native_gameplay_variant_random_pick_fn() {
    return g_shared.load(std::memory_order_acquire) ? g_share.variant_random_pick_fn : 0u;
}

// Returns the mod callback address invoked before a CPU AI decision step, or 0 if not yet shared.
u32 native_gameplay_cpu_pre_fn() {
    return g_shared.load(std::memory_order_acquire) ? g_share.cpu_pre_fn : 0u;
}

// Returns the mod callback address invoked after a CPU AI decision step, or 0 if not yet shared.
u32 native_gameplay_cpu_post_fn() {
    return g_shared.load(std::memory_order_acquire) ? g_share.cpu_post_fn : 0u;
}

// Returns the mod callback address for servicing the extended heap, or 0 if not yet shared.
u32 native_gameplay_heap_service_fn() {
    return g_shared.load(std::memory_order_acquire) ? g_share.heap_service_fn : 0u;
}

// Returns the mod callback address for servicing the extended roster subsystem, or 0 if not yet shared.
u32 native_gameplay_roster_service_fn() {
    return g_shared.load(std::memory_order_acquire) ? g_share.roster_service_fn : 0u;
}

// Returns the mod callback address for controller input hook processing, or 0 if not yet shared.
u32 native_gameplay_pad_hook_fn() {
    return g_shared.load(std::memory_order_acquire) ? g_share.pad_hook_fn : 0u;
}

// Returns the mod callback address that builds custom character-select roster pages, or 0 if not yet shared.
u32 native_gameplay_roster_build_pages_fn() {
    return g_shared.load(std::memory_order_acquire) ? g_share.roster_build_pages_fn : 0u;
}

// Returns the mod callback address that restores character-select roster pages from save data, or 0 if not yet shared.
u32 native_gameplay_roster_pages_from_save_fn() {
    return g_shared.load(std::memory_order_acquire) ? g_share.roster_pages_from_save_fn : 0u;
}

// Returns the indexed mod hook callback address (`0..35`) from the shared table, or 0 if out of range or unshared.
u32 native_gameplay_hook_fn(int idx) {
    if (!g_shared.load(std::memory_order_acquire) || idx < 0 || idx >= 36) return 0u;
    return g_share.hook_fns[idx];
}

namespace native {

// Knocked-down lying animation selector (func_8013FEF4):
// When FAST GET UP is enabled and no opponent with SPECIAL is targeting this wrestler,
// clamp state-0x4F knockdown animations to damage level 0 (the stock quick get-up animation).
// Otherwise delegate verbatim to the proved original native::orig_func_8013FEF4.
s32 gameplay_knocked_down_animation(P<void> wrestler) {
    const nm::view::WrestlerView w(wrestler);
    if (!g_fast_getup.load(std::memory_order_relaxed) || !is_rdram_ptr(w.addr())) {
        return native::orig_func_8013FEF4(wrestler);
    }

    const bool special_down = (w.meter_flags() & nm::consts::WrestlerFlags::Misc::kMeterFlagsBit04) != 0u;
    const s32 state = w.state();
    if (special_down || state != STATE_KNOCKED_DOWN || has_special_opponent_targeting(w.addr())) {
        return native::orig_func_8013FEF4(wrestler);
    }

    const bool face_down = (w.flags_80() & 0x10u) != 0u;
    const bool alt       = (w.flags_8a() & 0x01u) != 0u;
    const u16 base_anim  = face_down ? (alt ? ANIM_DOWN_FACEDOWN_B : ANIM_DOWN_FACEDOWN_A)
                                     : (alt ? ANIM_DOWN_UP_B : ANIM_DOWN_UP_A);
    return static_cast<s32>(static_cast<s16>(base_anim));
}

// Scene graph world-matrix evaluator (func_80002268) with NaN / overflow protection.
void gameplay_scene_world_matrices(s32 root_node) {
    sanitize_wrestler_positions();
    update_scene_tree(static_cast<u32>(root_node), 0);
}

// Save image writer (func_80004EE8): sanitize added Superstars before write, restore after.
s32 gameplay_save_write(void) {
    s32 write_result = -1;
    if (static_cast<s32>(nm::flash_save_image()) != 0) {
        native::save_sanitize();
        const s32 header_block_count = static_cast<s16>(nm::flash_header_block_count());
        const u32 next_write_count = static_cast<u32>(nm::flash_header_write_count()) + 1u;
        const u32 next_generation = static_cast<u32>(static_cast<s32>(nm::flash_header_generation())) +
                                    (next_write_count == 0u ? 1u : 0u);
        nm::flash_header_generation() = static_cast<s32>(next_generation);
        nm::flash_header_write_count() = next_write_count;
        if (header_block_count == 0) {
            write_result = native::sls_write_save_to_flash(static_cast<s16>(nm::flash_oldest_page()));
        } else {
            write_result = native::gea_commit_save_to_flash();
        }
        if (write_result == -1) {
            for (s32 s1 = 0; ; ) {
                const s32 slot = static_cast<s16>(native::save_move_flash_write_to_next_sector());
                write_result = native::sls_write_save_to_flash(slot);
                s1 += 1;
                if (write_result != 0 && static_cast<s16>(s1) < 4) continue;
                break;
            }
            if (write_result == -1) {
                native::brc_find_flash_header();
            }
        }
        native::ssd_map_flash_save_blocks();
        native::save_restore();
    }
    return write_result;
}

// Wrestler moveset entry start (func_800EC698): pass entry through qa_move_entry / movex_chain_pick first.
void gameplay_wrestler_set_move(s32 arg0, s32 arg1, s32 arg2) {
    arg2 = native::logic_qa_move_entry(static_cast<u32>(arg0), arg1, arg2);
    const nm::view::WrestlerView w(arg0);
    const u16 prev_30c = w.move_variant();
    const s16 prev_308 = w.move_index();
    w.move_30e() = prev_30c;
    const u16 repeat_cnt = (prev_308 == arg2) ? static_cast<u16>(static_cast<u16>(w.move_306()) + 1u) : 1u;
    w.move_306() = repeat_cnt;
    w.move_owner() = static_cast<s8>(arg1);
    const u32 owner_448 = static_cast<u32>(arg1 * 0x448);
    const u32 rec_ptr = nm::addr::slot_move_record_table + static_cast<u32>(arg1 * 0x4D10) + static_cast<u32>(arg2 * 0x24);
    w.move_record() = P<void>(rec_ptr);
    const u32 off2 = static_cast<u32>(arg2 * 2);
    w.move_index() = static_cast<s16>(arg2);
    w.move() = nm::ref<s16>(nm::addr::slot_moveset_move_ids + owner_448 + off2);
    w.move_variant() = nm::ref<u16>(nm::addr::slot_move_variant_table + owner_448 + off2);
    const nm::view::MoveRecordView rec_now(static_cast<P<void>>(w.move_record()));
    u16 f8c = w.flags_8c();
    if ((static_cast<u32>(static_cast<s32>(rec_now.flags())) & 0x8000u) != 0u) f8c |= 1u;
    else f8c &= 0xFFFEu;
    w.flags_8c() = f8c;
    const nm::view::AbilityProfileView p2e4(static_cast<P<void>>(w.match_info()));
    const s16 cur_308 = w.move_index();
    const s16 m1c = static_cast<s16>(static_cast<u16>(p2e4.move_word_0()));
    bool hit_special = (cur_308 == m1c);
    if (!hit_special) {
        const s16 m20 = static_cast<s16>(static_cast<u16>(p2e4.move_word_1()));
        hit_special = (cur_308 == m20);
    }
    f8c = w.flags_8c();
    if (hit_special) f8c |= 2u;
    else f8c &= 0xFFFDu;
    w.flags_8c() = f8c;
    const s16 cur_308_2 = w.move_index();
    f8c = w.flags_8c();
    if (cur_308_2 == 0x46 || cur_308_2 == 0x51) f8c |= 4u;
    else f8c &= 0xFFFBu;
    w.flags_8c() = f8c;
}

// Scene draw-item emitter (func_800028B4): brackets native scene display-list emission with
// TitanTron scene begin/end hooks and final draw-overlay submission.
s32 gameplay_scene_emit(P<P<void>> arg0, s32 arg1, s32 arg2) {
    const u32 gfxp = arg0.a;
    native::tron_scene_begin(gfxp, arg1, arg2);
    const s32 r = arcade_scene_emit_native(lift_rdram, gfxp, arg1, arg2);
    native::tron_scene_end(gfxp);
    native::draw_scene_end(gfxp);
    return r;
}

}  // namespace native
