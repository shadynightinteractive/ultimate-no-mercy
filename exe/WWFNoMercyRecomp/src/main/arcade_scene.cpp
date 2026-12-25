// [arcade] The first of the game's own functions rewritten native, by reading it: func_800028B4, which each frame turns the scene's draw items into the graphics commands that draw them.
//   s16 func_800028B4(u32* gfx, s16 slot, s16 first)
// The sorted list (0x80061D40, how many: 0x800619B4) is taken from `first` for as long as its items are of the first one's kind (item +0: 0 or 1). Each entry is a chain of items (+8). For the whole chain first: each item's matrix
// (its own, for this frame's slot: item + 0x38 + slot * 64) and its points; then, again along the chain, each item's light colours (unless its node's +0x19, the HUD's) and its list. Returns where it stopped.
// recomp_arcade_scene_check runs it beside the original and compares every word (QA, while it's being proved); recomp_arcade_scene_emit is it in the original's place.
#include <cstdint>
#include <cstdio>
#include <vector>

#include "ultramodern/ultramodern.hpp"
#include "librecomp/helpers.hpp"
#include "librecomp/overlays.hpp"
#include "six_layout.h"   // (the sorted list moves with the engine's layout: SIX_80061D40)
#include "wwe13/wwe13_wrestler.h"
#include "native/nm_host_bridge.h"
#include "native/nm_show_opening.h"
#include "native/native_tron.h"

namespace arcade_view { void note_scene_slot(int32_t slot); }     // [replayjit 2026-11-26] (arcade_view.cpp: the slot the items' matrices are written for, for Smooth Motion's keys)

namespace {

struct Mem {
    uint8_t* rdram;
    uint8_t* at(uint32_t a) const { return rdram + (a - nm::host::mem_addr::rdram_base); }
    uint32_t u32(uint32_t a) const { return *reinterpret_cast<uint32_t*>(at(a)); }
    int16_t s16(uint32_t a) const { return *reinterpret_cast<int16_t*>(at(a ^ 2u)); }
    uint8_t u8(uint32_t a) const { return *at(a ^ 3u); }
    void w32(uint32_t a, uint32_t v) const { *reinterpret_cast<uint32_t*>(at(a)) = v; }
};

constexpr uint32_t ITEMS = SIX_80061D40, ITEM_N = nm::host::scene_addr::draw_group_count, LIGHT_A = nm::host::scene_addr::colour_tint_amounts, LIGHT_B = nm::host::scene_addr::colour_tint_signs;

// A game address as a physical one: the low 29 bits.
inline uint32_t physical(uint32_t a) { return a & 0x1FFFFFFFu; }       // (func_80034AE0: osVirtualToPhysical, all of this in KSEG0)

// Returns slot (0..SIX_SLOTS-1) if `node` belongs to a wrestler slot's bone table; else -1.
inline int wrestler_bone_slot(uint32_t node) {
    if (node < SIX_80091CC0 || node >= SIX_80091CC0 + SIX_SLOTS * 0x1810u) return -1;
    return int((node - SIX_80091CC0) / 0x1810u);
}

// Returns slot (0..SIX_SLOTS-1) if `node` is a body bone (1..27) of a WWE '13 native 3D wrestler slot; else -1.
inline int w13_wrestler_node(const Mem& m, uint32_t node, uint32_t& out_bone, uint32_t& out_tag) {
    if (node < SIX_80091CC0 || node >= SIX_80091CC0 + SIX_SLOTS * 0x1810u) return -1;
    const uint32_t rel = node - SIX_80091CC0;
    const uint32_t slot = rel / 0x1810u;
    const uint32_t in_slot = rel % 0x1810u;
    if (in_slot % 0xDCu != 0u) return -1;
    const uint32_t bone = in_slot / 0xDCu;
    if (bone < 1u || bone > 27u) return -1;
    const uint32_t desc = SIX_800A8980 + slot * 0x270u;
    if (m.u32(desc + 0x268u) != wwe13_wrestler::W13W_MAGIC) return -1;
    out_bone = bone;
    out_tag = m.u32(desc + 0x264u);
    return int(slot);
}

// (Out: put(w0, w1), one command)
template <class Out>
int32_t build(const Mem& m, int32_t slot, int32_t first, Out&& put) {
    const int16_t s = static_cast<int16_t>(first);
    uint32_t idx = static_cast<uint16_t>(s) | (s < 0 ? 0xFFFF0000u : 0u);
    uint32_t e = ITEMS + (static_cast<uint32_t>(static_cast<int32_t>(s)) << 2);
    const uint32_t kind = m.u32(m.u32(e));
    const uint32_t mtx_at = (static_cast<uint32_t>(static_cast<int32_t>(static_cast<int16_t>(slot))) << 6) + 0x38u;
    const uint32_t tron_hide = native::tron_story_live_mask();
    const bool hide_overhead_rigs = native::show_opening_is_active();
    auto is_overhead_rig_node = [](uint32_t node) -> bool {
        if (node == nm::host::scene_addr::arena_screen_bone_2) return true;
        if (node >= nm::host::scene_addr::arena_light_flare_bones &&
            node < nm::host::scene_addr::arena_light_flare_bones + 12u * 0xDCu) {
            return true;
        }
        return false;
    };
    uint32_t w13_emitted = 0u;
    while (idx < static_cast<uint32_t>(static_cast<int32_t>(m.s16(ITEM_N)))) {
        const uint32_t head = m.u32(e);
        if (m.u32(head) != kind) break;
        for (uint32_t it = head; it; it = m.u32(it + 8u)) {
            const uint32_t node = m.u32(it + 4u);
            if (hide_overhead_rigs && is_overhead_rig_node(node)) continue;
            if (tron_hide) {
                const int bslot = wrestler_bone_slot(node);
                if (bslot >= 0 && bslot < 32 && ((tron_hide >> uint32_t(bslot)) & 1u) != 0u) continue;
            }
            uint32_t wbone = 0, wtag = 0;
            if (w13_wrestler_node(m, node, wbone, wtag) >= 0) continue;
            put(0xDC38000Eu, it + mtx_at - nm::host::mem_addr::rdram_base);
            put(0xDB0C0000u, 0x00010000u);
            const uint32_t v = m.u32(it + 0x30u);
            if (!v) continue;
            uint32_t a = physical(v), cnt = static_cast<uint32_t>(static_cast<int32_t>(m.s16(it + 0x2Cu))), f = static_cast<uint32_t>(static_cast<int32_t>(m.s16(it + 0x2Eu)));
            while (cnt > 32u) {
                f += 32u; cnt -= 32u;
                put(0x01020000u | ((f & 0x7Fu) << 1), a);
                a += 0x200u;
            }
            put(0x01000000u | ((cnt & 0xFFu) << 12) | (((f + cnt) & 0x7Fu) << 1), a);
        }
        for (uint32_t it = head; it; it = m.u32(it + 8u)) {
            const uint32_t node = m.u32(it + 4u);
            if (hide_overhead_rigs && is_overhead_rig_node(node)) continue;
            if (tron_hide) {
                const int bslot = wrestler_bone_slot(node);
                if (bslot >= 0 && bslot < 32 && ((tron_hide >> uint32_t(bslot)) & 1u) != 0u) continue;
            }
            uint32_t wbone = 0, wtag = 0;
            const int wslot = w13_wrestler_node(m, node, wbone, wtag);
            if (wslot >= 0) {
                if (wbone >= 1u && wbone <= 19u && !(w13_emitted & (1u << uint32_t(wslot)))) {
                    w13_emitted |= (1u << uint32_t(wslot));
                    put(0xDC38000Eu, it + mtx_at - nm::host::mem_addr::rdram_base);
                    const uint32_t w13_id = (wtag >> 8) & 0xFFFu;
                    const uint32_t costume = wtag & 0xFu;
                    const uint32_t payload = (uint32_t(wslot) << 24) | (wbone << 16) | (w13_id << 4) | costume;
                    put(wwe13_wrestler::G_EX_WWE13_WRESTLER, payload);
                }
                continue;
            }
            const uint32_t dl = m.u32(it + 0x34u);
            if (!dl) continue;
            if (!m.u8(node + 0x19u)) {
                const uint32_t c = ((m.u8(node + 0x1Au) & 0xFu) << 2) + (static_cast<uint32_t>(static_cast<int32_t>(nm::host::colour_tint_frame(m.rdram))) << 4);
                put(0xFA000000u, m.u32(LIGHT_A + c));
                put(0xFB000000u, m.u32(LIGHT_B + c));
            }
            put(0xDE000000u, dl - nm::host::mem_addr::rdram_base);
        }
        idx++; e += 4u;
    }
    return static_cast<int16_t>(idx);
}

} // namespace

// Writes a wrestler slot's scene commands into the game's display list
// natively: the list pointer is read from gfx, the commands are appended as
// pairs of words, and the advanced pointer is written back. Returns what the
// builder returns.
int32_t arcade_scene_emit_native(uint8_t* rdram, uint32_t gfx, int32_t slot, int32_t first) {
    const Mem m{ rdram };
    arcade_view::note_scene_slot(slot);     // [replayjit 2026-11-26] (the slot these matrices are written for: Smooth Motion's keys)
    uint32_t p = m.u32(gfx);
    const int32_t r = build(m, slot, first, [&](uint32_t a, uint32_t b) { m.w32(p, a); m.w32(p + 4u, b); p += 8u; });
    m.w32(gfx, p);
    return r;
}

namespace {

// recomp_arcade_scene_emit(gfx, slot, first) -> where it stopped: in the original's place
void scene_emit(uint8_t* rdram, recomp_context* ctx) {
    const uint32_t gfx = _arg<0, uint32_t>(rdram, ctx);
    const int32_t slot = _arg<1, int32_t>(rdram, ctx), first = _arg<2, int32_t>(rdram, ctx);
    ctx->r2 = arcade_scene_emit_native(rdram, gfx, slot, first);
}

// recomp_arcade_scene_check(start, end, slot, first): what the original wrote from start to end against what this makes
uint64_t chk_calls, chk_words, chk_bad;
// Checking export: builds the same commands natively and compares them, word
// for word, with what the game's own code wrote between start and end.
void scene_check(uint8_t* rdram, recomp_context* ctx) {
    const Mem m{ rdram };
    const uint32_t start = _arg<0, uint32_t>(rdram, ctx), end = _arg<1, uint32_t>(rdram, ctx);
    const int32_t slot = _arg<2, int32_t>(rdram, ctx), first = _arg<3, int32_t>(rdram, ctx);
    arcade_view::note_scene_slot(slot);
    static std::vector<uint32_t> mine;
    mine.clear();
    build(m, slot, first, [&](uint32_t a, uint32_t b) { mine.push_back(a); mine.push_back(b); });
    const size_t theirs = (end - start) / 4u;
    bool bad = mine.size() != theirs;
    size_t where = 0;
    for (size_t i = 0; i < theirs && i < mine.size() && !bad; i++) if (mine[i] != m.u32(start + static_cast<uint32_t>(i) * 4u)) { bad = true; where = i; }
    chk_calls++; chk_words += theirs;
    if (bad) {
        chk_bad++;
        if (chk_bad <= 8) {
            fprintf(stderr, "[scene] DIFFERENT: call %llu slot %d first %d: %zu words, mine %zu; at word %zu: theirs %08X mine %08X\n", (unsigned long long)chk_calls, slot, first, theirs, mine.size(), where,
                    where < theirs ? m.u32(start + static_cast<uint32_t>(where) * 4u) : 0u, where < mine.size() ? mine[where] : 0u);
            fflush(stderr);
        }
    }
    if ((chk_calls % 2000u) == 0u) { fprintf(stderr, "[scene] %llu scene lists compared, %llu words, %llu different\n", (unsigned long long)chk_calls, (unsigned long long)chk_words, (unsigned long long)chk_bad); fflush(stderr); }
}

} // namespace

// Registers this file's functions under the names the mod imports them by.
void arcade_scene_register_exports() {
    recomp::overlays::register_base_export("recomp_arcade_scene_emit", scene_emit);
    recomp::overlays::register_base_export("recomp_arcade_scene_check", scene_check);
}
