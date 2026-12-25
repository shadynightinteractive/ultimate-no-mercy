// native_entrance_taunt.cpp -- play imported World Tour / VPW64 / VPW2 wrestlers' own main taunt
// on the entrance stage when their stage taunt slot (0x7F / slot 224) is the generic placeholder
// 13300 (0x43B1) or 13310 (0x43B8). Native override of superstar_move_query (func_8000ADC8).
#include "lifted_overrides.h"

namespace {

constexpr u32 ANIM_GENERIC_STAGE = 0x43B1u;  // move 13300 (GENERIC 01 stage taunt)
constexpr u32 ANIM_FEMALE_STAGE  = 0x43B8u;  // move 13310 (FEMALE 01 stage taunt)
constexpr u32 ANIM_MIN           = 0x2DD9u;  // actor_animation_file lower bound
constexpr u32 ANIM_SPAN          = 0x1E2Au;  // actor_animation_file valid span

// Returns true if superstar ID `sid` belongs to an imported AKI game range (Revenge, World Tour, VPW64, VPW2).
bool is_aki_import_id(u32 sid) {
    return (sid >= 0x0105u && sid <= 0x0119u) ||   // Built-in Revenge ports
           (sid >= 0x0340u && sid <= 0x03FFu) ||   // Imported Revenge folder wrestlers
           (sid >= 0x060Du && sid <= 0x060Fu) ||   // Bret Hart / Jim Neidhart Revenge ports
           (sid >= 0x041Cu && sid <= 0x04FFu) ||   // World Tour (0x041C..0x0446)
           (sid >= 0x051Cu && sid <= 0x05FFu) ||   // VPW64      (0x051C..0x057E)
           (sid >= 0x061Cu && sid <= 0x06FFu);     // VPW2       (0x061C..0x067D)
}

}  // namespace

namespace native {

// Overrides superstar move queries so imported AKI wrestlers whose entrance stage taunt (slot 0x7F)
// is a generic placeholder substitute their own Special/Main Taunt (0x82) or Taunt 001 (0x83) when valid.
s32 entrance_stage_taunt_query(s32 id, s32 index) {
    const s32 orig_ret = native::orig_superstar_move_query(id, index);
    if (index != 0x7F) return orig_ret;
    const u32 sid = (u32)id & 0xFFFFu;
    if (!is_aki_import_id(sid)) return orig_ret;
    const u32 anim = (u32)orig_ret & 0xFFFFu;
    if (anim != ANIM_GENERIC_STAGE && anim != ANIM_FEMALE_STAGE) return orig_ret;

    // Prefer Special/Main Taunt (query 0x82 = slot 227), fallback to Taunt 001 (query 0x83 = slot 228).
    for (s32 q : { 0x82, 0x83 }) {
        const s32 q_ret = native::orig_superstar_move_query(id, q);
        const u32 t = (u32)q_ret & 0xFFFFu;
        if (t >= ANIM_MIN && (t - ANIM_MIN) < ANIM_SPAN) return q_ret;
    }
    return (s32)anim;
}

}  // namespace native
