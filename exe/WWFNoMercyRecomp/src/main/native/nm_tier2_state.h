// nm_tier2_state.h -- Native host storage and RDRAM sync helpers for Phase C/D Tier 2
// simulation and UI record tables (RopePush, MatchInfo, StepContext, MatchObject,
// AiRecord, and heap-allocated MenuRow[512]).
//
// Kept separate from nm_native_state.h so host-boundary files that only need Tier 1
// scalars via nm_host_bridge.h do not pull in the full Phase C/D struct & sync headers.
#pragma once

#include <array>
#include <cstdint>

#include "lift_mem.h"
#include "nm_native_structs_draft.h"
#include "nm_rdram_sync_draft.h"

namespace nm::state {

// RopePush: 4 ring sides x 3 strands = 12 records of 0x28 bytes at 0x80084410..0x800845EF.
// Runs 100% in native host memory (0 external host readers, 0 bulk clears/copies).
inline constexpr u32 kRopePushBase = 0x80084410u;
inline constexpr u32 kRopePushStride = 0x28u;
inline constexpr u32 kRopePushCount = 12u;

// MatchInfo: up to 32 wrestler match slots x 0x40 bytes at 0x8051C360..0x8051CB5F (exact SIX_8009FE78 span).
// Runs in HybridMirror mode (native reads, mirrored writes + pull after ability/moveset unpack).
inline constexpr u32 kMatchInfoBase = 0x8051C360u;
inline constexpr u32 kMatchInfoStride = 0x40u;
inline constexpr u32 kMatchInfoCount = 32u;

// StepContext: 1 active wrestler-step record of 0x40 bytes at 0x80159080..0x801590BF (ovl_e BSS).
// Runs 100% in pure native host memory (Mirror == false: 2,915 StepContextView + 12 nm::step_* sites, zero RDRAM I/O).
inline constexpr u32 kStepContextBase = 0x80159080u;
inline constexpr u32 kStepContextStride = 0x40u;

// MatchObject: 7 live match props/weapons/ladders x 0xB4 bytes at 0x8016AE10..0x8016B2FB (ovl_e BSS).
// Runs in HybridMirror mode (native reads via MatchObjectView & ladder/match_object_3 globals,
// mirrored writes, plus automatic range pull on bulk mem/vec3 writes).
inline constexpr u32 kMatchObjectBase = 0x8016AE10u;
inline constexpr u32 kMatchObjectStride = 0xB4u;
inline constexpr u32 kMatchObjectCount = 7u;

// AiRecord: up to 32 wrestler CPU records x 0xB0 bytes at 0x8017E8F0..0x8017FEEF (exact ovl_e 32-slot span).
// Runs 100% in pure native host memory (Mirror == false: 2,395 AiRecordView sites, zero RDRAM I/O).
inline constexpr u32 kAiRecordBase = 0x8017E8F0u;
inline constexpr u32 kAiRecordStride = 0xB0u;
inline constexpr u32 kAiRecordCount = 32u;

// Wrestler: up to 32 active wrestler records x 0x358 bytes at 0x8017FEF0..0x801869EF (exact ovl_e 32-slot span).
// Runs in HybridMirror mode (native reads across all 7,894 WrestlerView call sites, mirrored writes,
// automatic range pull on bulk mem/vec3/body-point writes, and ActiveOverlay::OvlE exclusivity).
inline constexpr u32 kWrestlerBase = 0x8017FEF0u;
inline constexpr u32 kWrestlerStride = 0x358u;
inline constexpr u32 kWrestlerCount = 32u;

// MenuRow: 512 dynamic heap-allocated live menu rows x 0x88 bytes = 0x11000 bytes
// (allocated by menu_start_menus, freed by menu_free_buffers; 2,311 MenuRowView call sites).
// Runs in HybridMirror mode (native reads, mirrored writes, plus automatic range pull).
inline constexpr u32 kMenuRowStride = 0x88u;
inline constexpr u32 kMenuRowCount = 512u;

// SceneActor: 4 dynamic heap-allocated scene/entrance/editor actors x 0x318 bytes = 0xC60 bytes
// (allocated by ssd_allocate_scene_actors, freed by sh_free_scene_actors; 729 SceneActorView sites).
// Runs in HybridMirror mode (native reads, mirrored writes, plus automatic range pull).
inline constexpr u32 kSceneActorStride = 0x318u;
inline constexpr u32 kSceneActorCount = 4u;

// MenuScreen: 43 menu/front-end screen records x 0x138 bytes at 0x80158360..0x8015B7C7 (ovl_c BSS).
// Shares virtual address space with ovl_e match BSS (e.g. StepContext at 0x80159080), so
// active_overlay exclusivity ensures OvlC and OvlE tables never collide.
// EditorState: 1 active editor/SmackDown Mall state record of 0xCC8 bytes at 0x8014E100..0x8014EDC7 (ovl_d BSS),
// containing 28 embedded EditorPage records (0x14 bytes each) at 0x8014E120..0x8014E34F.
// Runs in HybridMirror mode (1,569 EditorStateView + EditorPageView call sites, ActiveOverlay::OvlD exclusivity).
inline constexpr u32 kEditorStateBase = 0x8014E100u;
inline constexpr u32 kEditorStateSize = 0xCC8u;
inline constexpr u32 kEditorPageBase = 0x8014E120u;
inline constexpr u32 kEditorPageStride = 0x14u;
inline constexpr u32 kEditorPageCount = 28u;

inline constexpr u32 kMenuScreenBase = 0x80158360u;
inline constexpr u32 kMenuScreenStride = 0x138u;
inline constexpr u32 kMenuScreenCount = 43u;

// ControlHistory: 32 per-slot combat input history rings x 0x38 bytes at 0x8017DD30..0x8017E42F (ovl_e BSS).
inline constexpr u32 kControlHistoryBase = 0x8017DD30u;
inline constexpr u32 kControlHistoryStride = 0x38u;
inline constexpr u32 kControlHistoryCount = 32u;

// SlotClock: 32 per-slot match timers x 0x3 bytes at 0x8018A010..0x8018A06F (ovl_e BSS).
inline constexpr u32 kSlotClockBase = 0x8018A010u;
inline constexpr u32 kSlotClockStride = 0x3u;
inline constexpr u32 kSlotClockCount = 32u;

// SpriteCacheEntry: 128 cached sprite/text picture slots x 0x10 bytes at 0x80104D30..0x8010552F.
inline constexpr u32 kSpriteCacheBase = 0x80104D30u;
inline constexpr u32 kSpriteCacheStride = 0x10u;
inline constexpr u32 kSpriteCacheCount = 128u;

// TitleRecord: 7 permanent championship title records x 0x34 bytes at 0x800A3EB0..0x800A401B.
inline constexpr u32 kTitleRecordBase = 0x800A3EB0u;
inline constexpr u32 kTitleRecordStride = 0x34u;
inline constexpr u32 kTitleRecordCount = 7u;

// PresetRecord: 25 permanent card/exhibition match presets x 0x22 bytes at 0x800BD5A8..0x800BD8F9
// (first 15 slots = 0x1FE bytes are the saved exhibition/card presets).
inline constexpr u32 kPresetRecordBase = 0x800BD5A8u;
inline constexpr u32 kPresetRecordStride = 0x22u;
inline constexpr u32 kPresetRecordCount = 25u;

// SoundChannel: up to 64 boot-allocated sound driver channel records x 0x13C bytes
// (allocated once by impl_init_sound_driver_host via aud_alloc(total_channels * 0x13C);
// default game config allocates 28 channels).
// Runs 100% in pure native host memory (Mirror == false: zero RDRAM reads or writes).
inline constexpr u32 kSoundChannelStride = 0x13Cu;
inline constexpr u32 kSoundChannelMaxCount = 64u;

// IntroLayer: 4 title/intro picture layers x 0xF0 bytes at 0x8015C908..0x8015CCC7 (ovl_b BSS).
// Embedded Bone (+0x00..+0xDB) stays in RDRAM for Classic RT64; simulation tail (+0xDC..+0xEF)
// runs Pure Native (Mirror == false) with ActiveOverlay::OvlB exclusivity.
inline constexpr u32 kIntroLayerBase = 0x8015C908u;
inline constexpr u32 kIntroLayerStride = 0xF0u;
inline constexpr u32 kIntroLayerCount = 4u;

// EffectRecord: 32 front-end/entrance visual effect records x 0xF4 bytes at 0x80150640..0x801524BF (ovl_b BSS).
// Embedded Bone (+0x08..+0xE3) stays in RDRAM (with bone_hidden at +0x20 HybridMirrored for native
// SceneFrame visibility checks); header (+0x00..+0x07) and tail (+0xE4..+0xF3) run Pure Native
// (Mirror == false) with ActiveOverlay::OvlB exclusivity.
inline constexpr u32 kEffectRecordBase = 0x80150640u;
inline constexpr u32 kEffectRecordStride = 0xF4u;
inline constexpr u32 kEffectRecordCount = 32u;

// EffectParticle: 32 live pyro/smoke/confetti particles x 0x178 bytes at 0x8014B730..0x8014E62F (ovl_b BSS).
// Embedded Bone (+0x00..+0xDB) and inline display lists (+0xE0..+0x15F) stay in RDRAM for Classic RT64;
// simulation tail (+0x160..+0x177) runs Pure Native (Mirror == false) with ActiveOverlay::OvlB exclusivity.
inline constexpr u32 kEffectParticleBase = 0x8014B730u;
inline constexpr u32 kEffectParticleStride = 0x178u;
inline constexpr u32 kEffectParticleCount = 32u;

// Widget: 238 pooled front-end/editor widgets (5 contiguous pools: 80 + 65 + 65 + 25 + 3 = 238 records
// at 0x80150810..0x80162DD7) plus 1 standalone root widget (widget_root_sprite at 0x8016CA78), x 0x13C bytes
// (ovl_d BSS). Embedded Bone (+0x08..+0xE3) stays in RDRAM for Classic RT64 (with mode at +0x20 HybridMirrored
// so Bone::hidden stays synced); header (+0x00..+0x07) and tail (+0xE4..+0x138) run Pure Native
// (Mirror == false) with ActiveOverlay::OvlD exclusivity.
inline constexpr u32 kWidgetPoolBase = 0x80150810u;
inline constexpr u32 kWidgetPoolCount = 238u;
inline constexpr u32 kWidgetRootAddr = 0x8016CA78u;
inline constexpr u32 kWidgetCount = 239u;
inline constexpr u32 kWidgetStride = 0x13Cu;

// ROM start addresses for the mutually-exclusive overlays loaded by orig_load_overlay.
inline constexpr u32 kOvlARomStart = 0x057310u;  // common front-end base (0x800D9960)
inline constexpr u32 kOvlBRomStart = 0x081210u;  // title / intro / entrances / cutscenes (0x80106760)
inline constexpr u32 kOvlCRomStart = 0x0AE390u;  // menus (0x80106760)
inline constexpr u32 kOvlDRomStart = 0x0FD250u;  // editor / SmackDown Mall (0x80106760)
inline constexpr u32 kOvlERomStart = 0x144BE0u;  // match engine (0x800D9960)

enum class ActiveOverlay : u8 {
    None = 0,
    OvlB = 1,
    OvlC = 2,
    OvlD = 3,
    OvlE = 4,
};

// Companion named scalars that sit in StepContext's +0x08..+0x13 and +0x18..+0x1F ranges
// (accessed via nm::step_team_mate_slot(), etc., outside StepContextView).
struct StepContextExtra {
    s32 team_mate_slot = 0;  // +0x08
    s32 link_slot = 0;       // +0x0C
    s32 partner_slot = 0;    // +0x10
    s32 stick_x = 0;         // +0x18
    s32 stick_y = 0;         // +0x1C
};

struct Tier2State {
    ActiveOverlay active_overlay = ActiveOverlay::None;
    std::array<nm::native_data::RopePush, kRopePushCount> rope_push{};
    std::array<nm::native_data::MatchInfo, kMatchInfoCount> match_info{};
    nm::native_data::StepContext step_ctx{};
    StepContextExtra step_extra{};
    std::array<nm::native_data::MatchObject, kMatchObjectCount> match_objects{};
    std::array<nm::native_data::AiRecord, kAiRecordCount> ai_records{};
    std::array<nm::native_data::Wrestler, kWrestlerCount> wrestlers{};
    std::array<nm::native_data::MenuScreen, kMenuScreenCount> menu_screens{};
    nm::native_data::EditorState editor_state{};
    u32 menu_rows_base = 0u;
    std::array<nm::native_data::MenuRow, kMenuRowCount> menu_rows{};
    u32 scene_actors_base = 0u;
    std::array<nm::native_data::SceneActor, kSceneActorCount> scene_actors{};
    std::array<nm::native_data::ControlHistory, kControlHistoryCount> control_histories{};
    std::array<nm::native_data::SlotClock, kSlotClockCount> slot_clocks{};
    std::array<nm::native_data::SpriteCacheEntry, kSpriteCacheCount> sprite_cache{};
    std::array<nm::native_data::TitleRecord, kTitleRecordCount> titles{};
    std::array<nm::native_data::PresetRecord, kPresetRecordCount> presets{};
    u32 sound_channels_base = 0u;
    u32 sound_channel_count = 0u;
    std::array<nm::native_data::SoundChannel, kSoundChannelMaxCount> sound_channels{};
    std::array<nm::native_data::IntroLayer, kIntroLayerCount> intro_layers{};
    std::array<nm::native_data::EffectRecord, kEffectRecordCount> effect_records{};
    std::array<nm::native_data::EffectParticle, kEffectParticleCount> effect_particles{};
    std::array<std::array<f32, 3>, kEffectParticleCount> effect_particle_world_pos{};
    std::array<nm::native_data::Widget, kWidgetCount> widgets{};
};

inline Tier2State& tier2() noexcept {
    static Tier2State instance{};
    return instance;
}

template <u32 Stride>
constexpr u32 trailing_zeros_u32() noexcept {
    static_assert(Stride != 0u, "Stride must be non-zero");
    u32 s = Stride, tz = 0u;
    while ((s & 1u) == 0u) { s >>= 1u; ++tz; }
    return tz;
}

template <u32 Odd>
constexpr u32 inv_odd_mod_2_32() noexcept {
    static_assert((Odd & 1u) == 1u, "Odd must be odd");
    u32 x = 1u;
    for (int i = 0; i < 5; ++i) x *= (2u - Odd * x);
    return x;
}

template <u32 Stride, u32 Count>
inline bool exact_stride_index(u32 off, u32& out_idx) noexcept {
    static_assert(Stride != 0u && Count != 0u, "Stride and Count must be non-zero");
    static_assert(static_cast<std::uint64_t>(Count) * static_cast<std::uint64_t>(Stride) <= 0xFFFFFFFFull,
                  "Count * Stride must fit in u32");
    constexpr u32 kTz = trailing_zeros_u32<Stride>();
    constexpr u32 kOdd = Stride >> kTz;
    constexpr u32 kInv = inv_odd_mod_2_32<kOdd>();
    static_assert(kOdd * kInv == 1u, "Modular inverse verification failed");
    if constexpr (kTz > 0u) {
        if ((off & ((1u << kTz) - 1u)) != 0u) return false;
    }
    const u32 idx = (off >> kTz) * kInv;
    if (idx >= Count) return false;
    out_idx = idx;
    return true;
}

template <u32 Base, u32 Stride, u32 Count>
inline bool exact_table_index(u32 guest_addr, u32& out_idx) noexcept {
    static_assert(static_cast<std::uint64_t>(Base) +
                      static_cast<std::uint64_t>(Count) * static_cast<std::uint64_t>(Stride) <=
                  0x100000000ull,
                  "Static table range must not wrap u32");
    return exact_stride_index<Stride, Count>(guest_addr - Base, out_idx);
}

inline nm::native_data::RopePush* rope_push_at(u32 guest_addr) noexcept {
    u32 idx = 0u;
    if (!exact_table_index<kRopePushBase, kRopePushStride, kRopePushCount>(guest_addr, idx)) return nullptr;
    return &tier2().rope_push[idx];
}

inline nm::native_data::RopePush& rope_push_ref(u32 guest_addr) noexcept {
    if (auto* rec = rope_push_at(guest_addr)) return *rec;
    static nm::native_data::RopePush fallback{};
    return fallback;
}

inline nm::native_data::MatchInfo* match_info_at(u32 guest_addr) noexcept {
    u32 idx = 0u;
    if (!exact_table_index<kMatchInfoBase, kMatchInfoStride, kMatchInfoCount>(guest_addr, idx)) return nullptr;
    return &tier2().match_info[idx];
}

inline nm::native_data::StepContext* step_context_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    return (t2.active_overlay == ActiveOverlay::OvlE && guest_addr == kStepContextBase) ? &t2.step_ctx : nullptr;
}

inline nm::native_data::MatchObject* match_object_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlE) return nullptr;
    u32 idx = 0u;
    if (!exact_table_index<kMatchObjectBase, kMatchObjectStride, kMatchObjectCount>(guest_addr, idx)) return nullptr;
    return &t2.match_objects[idx];
}

inline void zero_match_object_at(u32 guest_addr) noexcept {
    if (auto* rec = match_object_at(guest_addr)) {
        *rec = {};
    }
}

inline nm::native_data::AiRecord* ai_record_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlE) return nullptr;
    u32 idx = 0u;
    if (!exact_table_index<kAiRecordBase, kAiRecordStride, kAiRecordCount>(guest_addr, idx)) return nullptr;
    return &t2.ai_records[idx];
}

inline void zero_ai_record_at(u32 guest_addr) noexcept {
    if (auto* rec = ai_record_at(guest_addr)) {
        *rec = {};
    } else if (guest_addr >= 0x80000400u && guest_addr + kAiRecordStride <= 0x80800000u) {
        for (u32 o = 0; o < kAiRecordStride; o += 4u) Ref<u32>(guest_addr + o) = 0u;
    }
}

inline f32* ai_corner_distance_ptr(u32 guest_addr, s32 idx) noexcept {
    auto* rec = ai_record_at(guest_addr);
    if (!rec) return nullptr;
    switch (idx) {
    case 0: return &rec->corner_distance;
    case 1: return &rec->corner_distance_1;
    case 2: return &rec->corner_distance_2;
    case 3: return &rec->corner_distance_3;
    default: return nullptr;
    }
}

inline nm::native_data::Wrestler* wrestler_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlE) return nullptr;
    u32 idx = 0u;
    if (!exact_table_index<kWrestlerBase, kWrestlerStride, kWrestlerCount>(guest_addr, idx)) return nullptr;
    return &t2.wrestlers[idx];
}

inline nm::native_data::Wrestler* wrestler_slot(u32 idx) noexcept {
    auto& t2 = tier2();
    return (t2.active_overlay == ActiveOverlay::OvlE && idx < kWrestlerCount) ? &t2.wrestlers[idx] : nullptr;
}

inline nm::native_data::ControlHistory* control_history_slot(u32 idx) noexcept {
    auto& t2 = tier2();
    return (t2.active_overlay == ActiveOverlay::OvlE && idx < kControlHistoryCount) ? &t2.control_histories[idx] : nullptr;
}

inline u16* control_history_u16_ptr(u32 addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlE ||
        addr < kControlHistoryBase || addr >= kControlHistoryBase + kControlHistoryCount * kControlHistoryStride) {
        return nullptr;
    }
    const u32 rel = addr - kControlHistoryBase;
    const u32 off = rel % kControlHistoryStride;
    if ((off & 1u) != 0u) return nullptr;
    auto& c = t2.control_histories[rel / kControlHistoryStride];
    if (off < 0x14u) return &c.held_ring[off / 2u];
    if (off < 0x28u) return &c.pressed_ring[(off - 0x14u) / 2u];
    if (off == 0x28u) return &c.held;
    if (off == 0x2Au) return &c.pressed;
    if (off == 0x36u) return &c.w36;
    return nullptr;
}

inline s16* control_history_s16_ptr(u32 addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlE ||
        addr < kControlHistoryBase || addr >= kControlHistoryBase + kControlHistoryCount * kControlHistoryStride) {
        return nullptr;
    }
    const u32 rel = addr - kControlHistoryBase;
    const u32 off = rel % kControlHistoryStride;
    auto& c = t2.control_histories[rel / kControlHistoryStride];
    switch (off) {
    case 0x2Cu: return &c.input_stick_x;
    case 0x2Eu: return &c.input_stick_y;
    case 0x32u: return &c.stick_x;
    case 0x34u: return &c.stick_y;
    default: return nullptr;
    }
}

inline s8* control_history_taunt_ptr(u32 addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlE) return nullptr;
    u32 idx = 0u;
    if (!exact_table_index<kControlHistoryBase + 0x30u, kControlHistoryStride, kControlHistoryCount>(addr, idx)) {
        return nullptr;
    }
    return &t2.control_histories[idx].taunt;
}

inline nm::native_data::SlotClock* slot_clock_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlE) return nullptr;
    u32 idx = 0u;
    if (!exact_table_index<kSlotClockBase, kSlotClockStride, kSlotClockCount>(guest_addr, idx)) return nullptr;
    return &t2.slot_clocks[idx];
}

inline nm::native_data::SlotClock* slot_clock_slot(u32 idx) noexcept {
    auto& t2 = tier2();
    return (t2.active_overlay == ActiveOverlay::OvlE && idx < kSlotClockCount) ? &t2.slot_clocks[idx] : nullptr;
}

inline nm::native_data::SpriteCacheEntry* sprite_cache_at(u32 guest_addr) noexcept {
    u32 idx = 0u;
    if (!exact_table_index<kSpriteCacheBase, kSpriteCacheStride, kSpriteCacheCount>(guest_addr, idx)) return nullptr;
    return &tier2().sprite_cache[idx];
}

inline nm::native_data::SpriteCacheEntry* sprite_cache_slot(u32 idx) noexcept {
    return (idx < kSpriteCacheCount) ? &tier2().sprite_cache[idx] : nullptr;
}

inline nm::native_data::TitleRecord* title_record_at(u32 guest_addr) noexcept {
    u32 idx = 0u;
    if (!exact_table_index<kTitleRecordBase, kTitleRecordStride, kTitleRecordCount>(guest_addr, idx)) return nullptr;
    return &tier2().titles[idx];
}

inline nm::native_data::TitleRecord* title_record_slot(u32 idx) noexcept {
    return (idx < kTitleRecordCount) ? &tier2().titles[idx] : nullptr;
}

inline nm::native_data::TitleHistoryEntry* title_history_entry_at(u32 guest_addr) noexcept {
    if (guest_addr < kTitleRecordBase) return nullptr;
    const u32 off = guest_addr - kTitleRecordBase;
    if (off >= kTitleRecordCount * kTitleRecordStride) return nullptr;
    const u32 rec_idx = off / kTitleRecordStride;
    const u32 rec_off = off % kTitleRecordStride;
    if (rec_off >= 0x30u || (rec_off & 7u) != 0u) return nullptr;
    return &tier2().titles[rec_idx].entries[rec_off / 8u];
}

inline void zero_all_titles() noexcept {
    for (auto& t : tier2().titles) t = {};
}

inline bool zero_title_at(u32 guest_addr) noexcept {
    if (auto* rec = title_record_at(guest_addr)) {
        *rec = {};
        return true;
    }
    return false;
}

inline void copy_title_entry(u32 title_idx, u32 dst_entry, u32 src_entry) noexcept {
    if (title_idx < kTitleRecordCount && dst_entry < 6u && src_entry < 6u) {
        tier2().titles[title_idx].entries[dst_entry] = tier2().titles[title_idx].entries[src_entry];
    }
}

inline void zero_title_entry(u32 title_idx, u32 entry_idx) noexcept {
    if (title_idx < kTitleRecordCount && entry_idx < 6u) {
        tier2().titles[title_idx].entries[entry_idx] = {};
    }
}

inline void backup_title_to_rdram(u32 title_idx, u32 dst_rdram_addr) noexcept {
    if (title_idx < kTitleRecordCount) {
        nm::sync::push(lift_rdram, dst_rdram_addr, tier2().titles[title_idx]);
    }
}

inline void restore_title_from_rdram(u32 title_idx, u32 src_rdram_addr) noexcept {
    if (title_idx < kTitleRecordCount) {
        nm::sync::pull(lift_rdram, src_rdram_addr, tier2().titles[title_idx]);
    }
}

inline void copy_rdram_to_title_entry(u32 src_rdram_addr, u32 dst_entry_addr) noexcept {
    if (auto* e = title_history_entry_at(dst_entry_addr)) {
        e->holder = lift_load<s16>(src_rdram_addr + 0u);
        e->b2 = lift_load<u8>(src_rdram_addr + 2u);
        e->b3 = lift_load<u8>(src_rdram_addr + 3u);
        e->b4 = lift_load<u8>(src_rdram_addr + 4u);
        e->b5 = lift_load<u8>(src_rdram_addr + 5u);
        e->days = lift_load<s16>(src_rdram_addr + 6u);
    } else {
        for (u32 i = 0; i < 8u; ++i) {
            lift_store<u8>(dst_entry_addr + i, lift_load<u8>(src_rdram_addr + i));
        }
    }
}

inline void read_title_record_raw(u32 addr, nm::native_data::TitleRecord& out) noexcept {
    if (auto* rec = title_record_at(addr)) {
        out = *rec;
    } else {
        nm::sync::pull(lift_rdram, addr, out);
    }
}

inline void write_title_record_raw(u32 addr, const nm::native_data::TitleRecord& in) noexcept {
    if (auto* rec = title_record_at(addr)) {
        *rec = in;
    } else {
        nm::sync::push(lift_rdram, addr, in);
    }
}

inline nm::native_data::PresetRecord* preset_record_at(u32 guest_addr) noexcept {
    u32 idx = 0u;
    if (!exact_table_index<kPresetRecordBase, kPresetRecordStride, kPresetRecordCount>(guest_addr, idx)) return nullptr;
    return &tier2().presets[idx];
}

inline nm::native_data::PresetRecord* preset_record_slot(u32 idx) noexcept {
    return (idx < kPresetRecordCount) ? &tier2().presets[idx] : nullptr;
}

inline nm::native_data::PresetRecord* preset_result_at(u32 guest_addr) noexcept {
    if (guest_addr < kPresetRecordBase + 0x1Cu) return nullptr;
    return preset_record_at(guest_addr - 0x1Cu);
}

inline u8* preset_rules_byte_ptr(u32 guest_addr) noexcept {
    if (guest_addr < kPresetRecordBase) return nullptr;
    const u32 rel = guest_addr - kPresetRecordBase;
    if (rel >= kPresetRecordCount * kPresetRecordStride) return nullptr;
    const u32 rec_idx = rel / kPresetRecordStride;
    const u32 off = rel % kPresetRecordStride;
    if (off >= 0x0Fu && off < 0x1Bu) {
        return &tier2().presets[rec_idx].rules_bytes[off - 0x0Fu];
    }
    return nullptr;
}

inline void zero_presets(u32 count = 15u) noexcept {
    const u32 n = (count < kPresetRecordCount) ? count : kPresetRecordCount;
    for (u32 i = 0; i < n; ++i) {
        tier2().presets[i] = {};
    }
}

inline void copy_preset_rules_from_rdram(u32 preset_idx, u32 src_rdram_addr) noexcept {
    if (preset_idx < kPresetRecordCount) {
        auto& r = tier2().presets[preset_idx].rules_bytes;
        for (u32 i = 0; i < 12u; ++i) {
            r[i] = lift_load<u8>(src_rdram_addr + i);
        }
    }
}

inline void copy_preset_rules_to_rdram(u32 preset_idx, u32 dst_rdram_addr) noexcept {
    if (preset_idx < kPresetRecordCount) {
        const auto& r = tier2().presets[preset_idx].rules_bytes;
        for (u32 i = 0; i < 12u; ++i) {
            lift_store<u8>(dst_rdram_addr + i, r[i]);
        }
    }
}

inline void serialize_preset_bytes(u32 preset_idx, u8 out[0x22]) noexcept {
    if (preset_idx >= kPresetRecordCount) return;
    const auto& p = tier2().presets[preset_idx];
    out[0x00] = static_cast<u8>(p.title_slot);
    out[0x01] = p.pad_01;
    for (u32 i = 0; i < 4u; ++i) {
        const u16 v = static_cast<u16>(p.superstars[i]);
        out[0x02 + i * 2u] = static_cast<u8>((v >> 8) & 0xFFu);
        out[0x03 + i * 2u] = static_cast<u8>(v & 0xFFu);
    }
    for (u32 i = 0; i < 4u; ++i) out[0x0A + i] = p.costumes[i];
    out[0x0E] = p.mode;
    for (u32 i = 0; i < 12u; ++i) out[0x0F + i] = p.rules_bytes[i];
    out[0x1B] = p.pad_1b;
    out[0x1C] = static_cast<u8>(p.arena);
    out[0x1D] = static_cast<u8>(p.rules);
    out[0x1E] = p.kind;
    out[0x1F] = p.pad_1f;
    const u16 fl = static_cast<u16>(p.flags);
    out[0x20] = static_cast<u8>((fl >> 8) & 0xFFu);
    out[0x21] = static_cast<u8>(fl & 0xFFu);
}

inline u8* native_wrestler_move_rec_u8_ptr(u32 addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlE ||
        addr < kWrestlerBase || addr >= kWrestlerBase + kWrestlerCount * kWrestlerStride) {
        return nullptr;
    }
    const u32 rel = addr - kWrestlerBase;
    const u32 off = rel % kWrestlerStride;
    auto& w = t2.wrestlers[rel / kWrestlerStride];
    if (off >= 0x2E8u && off < 0x302u) return &w.anim_rec[off - 0x2E8u];
    if (off >= 0x320u && off < 0x33Cu) return &w.taken_rec[off - 0x320u];
    return nullptr;
}

inline s32* native_wrestler_move_rec_flags_ptr(u32 addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlE) return nullptr;
    u32 idx = 0u;
    if (!exact_table_index<kWrestlerBase + 0x340u, kWrestlerStride, kWrestlerCount>(addr, idx)) return nullptr;
    return &t2.wrestlers[idx].taken_record_flags;
}

inline nm::native_data::EditorState* editor_state_ptr() noexcept {
    auto& t2 = tier2();
    return (t2.active_overlay == ActiveOverlay::OvlD) ? &t2.editor_state : nullptr;
}

inline nm::native_data::EditorState* editor_state_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    return (t2.active_overlay == ActiveOverlay::OvlD && guest_addr == kEditorStateBase) ? &t2.editor_state : nullptr;
}

inline nm::native_data::EditorState* editor_pad_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    return (t2.active_overlay == ActiveOverlay::OvlD && guest_addr == kEditorStateBase + 4u) ? &t2.editor_state : nullptr;
}

inline bool is_editor_unmodeled_buffer(u32 off) noexcept {
    return (off >= 0x268u && off < 0x2B0u) ||
           (off >= 0x46Cu && off < 0x4B4u) ||
           (off >= 0x4E0u && off < 0xC5Au);
}

inline void zero_editor_state() noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay == ActiveOverlay::OvlD) {
        t2.editor_state = {};
        // Zero embedded unmodeled C-string / moveset byte buffers that remain in RDRAM.
        if (lift_rdram != nullptr) {
            for (u32 o = 0x268u; o < 0x2B0u; ++o) lift_store<u8>(kEditorStateBase + o, 0u);
            for (u32 o = 0x46Cu; o < 0x4B4u; ++o) lift_store<u8>(kEditorStateBase + o, 0u);
            for (u32 o = 0x4E0u; o < 0xC5Au; ++o) lift_store<u8>(kEditorStateBase + o, 0u);
        }
    }
}

inline bool zero_editor_pad_at(u32 pad_addr) noexcept {
    auto* e = editor_pad_at(pad_addr);
    if (!e) return false;
    e->stick_x = 0.0f;
    e->stick_y = 0.0f;
    e->held = 0u;
    e->pressed = 0u;
    e->released = 0;
    e->changed = 0u;
    e->slow_repeat = 0u;
    e->repeating = 0u;
    return true;
}

inline nm::native_data::EditorPage* editor_page_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlD) return nullptr;
    u32 idx = 0u;
    if (!exact_table_index<kEditorPageBase, kEditorPageStride, kEditorPageCount>(guest_addr, idx)) return nullptr;
    return &t2.editor_state.pages[idx];
}

// Indexed element resolvers for interior-offset EditorStateView(editor + i * stride) callers.
template <typename ElemT, std::size_t N>
inline ElemT* editor_array_elem(u32 view_base, u32 field_offset, u32 arr_offset,
                                std::array<ElemT, N>& arr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlD) return nullptr;
    const u32 addr = view_base + field_offset;
    const u32 base = kEditorStateBase + arr_offset;
    if (addr < base) return nullptr;
    const u32 off = addr - base;
    if (off >= static_cast<u32>(N) * sizeof(ElemT)) return nullptr;
    if ((off % sizeof(ElemT)) != 0u) return nullptr;
    return &arr[off / sizeof(ElemT)];
}

inline nm::native_data::MenuScreen* menu_screen_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlC) return nullptr;
    u32 idx = 0u;
    if (!exact_table_index<kMenuScreenBase, kMenuScreenStride, kMenuScreenCount>(guest_addr, idx)) return nullptr;
    return &t2.menu_screens[idx];
}

inline nm::native_data::MenuScreen* menu_screen_slot(u32 idx) noexcept {
    auto& t2 = tier2();
    return (t2.active_overlay == ActiveOverlay::OvlC && idx < kMenuScreenCount) ? &t2.menu_screens[idx] : nullptr;
}

inline nm::native_data::MenuRow* menu_row_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    const u32 base = t2.menu_rows_base;
    if (base == 0u || guest_addr < base) return nullptr;
    u32 idx = 0u;
    if (!exact_stride_index<kMenuRowStride, kMenuRowCount>(guest_addr - base, idx)) return nullptr;
    return &t2.menu_rows[idx];
}

inline void on_menu_rows_alloc(u32 guest_base) noexcept {
    auto& t2 = tier2();
    t2.menu_rows_base = guest_base;
    if (guest_base != 0u && lift_rdram != nullptr) {
        for (u32 i = 0u; i < kMenuRowCount; ++i) {
            nm::sync::pull(lift_rdram, guest_base + i * kMenuRowStride, t2.menu_rows[i]);
        }
    } else {
        t2.menu_rows = {};
    }
}

inline void on_menu_rows_free() noexcept {
    tier2().menu_rows_base = 0u;
}

inline nm::native_data::SceneActor* scene_actor_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    const u32 base = t2.scene_actors_base;
    if (base == 0u || guest_addr < base) return nullptr;
    u32 idx = 0u;
    if (!exact_stride_index<kSceneActorStride, kSceneActorCount>(guest_addr - base, idx)) return nullptr;
    return &t2.scene_actors[idx];
}

inline void on_scene_actors_alloc(u32 guest_base) noexcept {
    auto& t2 = tier2();
    t2.scene_actors_base = guest_base;
    if (guest_base != 0u && lift_rdram != nullptr) {
        for (u32 i = 0u; i < kSceneActorCount; ++i) {
            nm::sync::pull(lift_rdram, guest_base + i * kSceneActorStride, t2.scene_actors[i]);
        }
    } else {
        t2.scene_actors = {};
    }
}

inline void on_scene_actors_free() noexcept {
    tier2().scene_actors_base = 0u;
}

inline nm::native_data::SoundChannel* sound_channel_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    const u32 base = t2.sound_channels_base;
    const u32 count = t2.sound_channel_count;
    if (base == 0u || count == 0u || guest_addr < base) return nullptr;
    u32 idx = 0u;
    if (!exact_stride_index<kSoundChannelStride, kSoundChannelMaxCount>(guest_addr - base, idx) || idx >= count) {
        return nullptr;
    }
    return &t2.sound_channels[idx];
}

inline nm::native_data::SoundChannel* sound_channel_slot(u32 idx) noexcept {
    auto& t2 = tier2();
    return (t2.sound_channels_base != 0u && idx < t2.sound_channel_count) ? &t2.sound_channels[idx] : nullptr;
}

template <typename ElemT, std::size_t N>
inline ElemT* sound_channel_loop_elem(u32 view_base, u32 field_offset, u32 arr_offset,
                                      std::array<ElemT, N> nm::native_data::SoundChannel::* member) noexcept {
    auto& t2 = tier2();
    const u32 base = t2.sound_channels_base;
    const u32 count = t2.sound_channel_count;
    const u32 addr = view_base + field_offset;
    if (base == 0u || count == 0u || addr < base) return nullptr;
    const u32 rel = addr - base;
    if (rel >= count * kSoundChannelStride) return nullptr;
    const u32 rec_idx = rel / kSoundChannelStride;
    const u32 rec_off = rel % kSoundChannelStride;
    if (rec_off < arr_offset) return nullptr;
    const u32 arr_off = rec_off - arr_offset;
    if (arr_off >= static_cast<u32>(N) * sizeof(ElemT)) return nullptr;
    if ((arr_off % sizeof(ElemT)) != 0u) return nullptr;
    return &(t2.sound_channels[rec_idx].*member)[arr_off / sizeof(ElemT)];
}

inline void on_sound_channels_init(u32 guest_base, u32 count) noexcept {
    auto& t2 = tier2();
    t2.sound_channels_base = guest_base;
    t2.sound_channel_count = (count <= kSoundChannelMaxCount) ? count : kSoundChannelMaxCount;
    t2.sound_channels = {};
}

inline void zero_sound_channel_at(u32 guest_addr) noexcept {
    if (auto* rec = sound_channel_at(guest_addr)) {
        *rec = {};
        return;
    }
    if (lift_rdram != nullptr) {
        for (u32 i = 0u; i < kSoundChannelStride; ++i) {
            lift_store<u8>(guest_addr + i, 0u);
        }
    }
}

inline nm::native_data::IntroLayer* intro_layer_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlB) return nullptr;
    u32 idx = 0u;
    if (!exact_table_index<kIntroLayerBase, kIntroLayerStride, kIntroLayerCount>(guest_addr, idx)) return nullptr;
    return &t2.intro_layers[idx];
}

inline nm::native_data::IntroLayer* intro_layer_slot(u32 idx) noexcept {
    auto& t2 = tier2();
    return (t2.active_overlay == ActiveOverlay::OvlB && idx < kIntroLayerCount) ? &t2.intro_layers[idx] : nullptr;
}

inline nm::native_data::EffectRecord* effect_record_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlB) return nullptr;
    u32 idx = 0u;
    if (!exact_table_index<kEffectRecordBase, kEffectRecordStride, kEffectRecordCount>(guest_addr, idx)) return nullptr;
    return &t2.effect_records[idx];
}

inline nm::native_data::EffectRecord* effect_record_slot(u32 idx) noexcept {
    auto& t2 = tier2();
    return (t2.active_overlay == ActiveOverlay::OvlB && idx < kEffectRecordCount) ? &t2.effect_records[idx] : nullptr;
}

inline nm::native_data::EffectParticle* effect_particle_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlB) return nullptr;
    u32 idx = 0u;
    if (!exact_table_index<kEffectParticleBase, kEffectParticleStride, kEffectParticleCount>(guest_addr, idx)) return nullptr;
    return &t2.effect_particles[idx];
}

inline nm::native_data::EffectParticle* effect_particle_slot(u32 idx) noexcept {
    auto& t2 = tier2();
    return (t2.active_overlay == ActiveOverlay::OvlB && idx < kEffectParticleCount) ? &t2.effect_particles[idx] : nullptr;
}

inline std::array<f32, 3>* effect_particle_world_pos_slot(u32 idx) noexcept {
    auto& t2 = tier2();
    return (t2.active_overlay == ActiveOverlay::OvlB && idx < kEffectParticleCount)
        ? &t2.effect_particle_world_pos[idx]
        : nullptr;
}

inline nm::native_data::Widget* widget_at(u32 guest_addr) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay != ActiveOverlay::OvlD) return nullptr;
    if (guest_addr == kWidgetRootAddr) return &t2.widgets[kWidgetPoolCount];
    u32 idx = 0u;
    if (exact_table_index<kWidgetPoolBase, kWidgetStride, kWidgetPoolCount>(guest_addr, idx)) {
        return &t2.widgets[idx];
    }
    return nullptr;
}

inline nm::native_data::Widget* widget_picture_pair_at(u32 pair_addr) noexcept {
    if (pair_addr < 0xE4u) return nullptr;
    return widget_at(pair_addr - 0xE4u);
}

inline void zero_widget_pools() noexcept {
    auto& t2 = tier2();
    for (u32 i = 0u; i < kWidgetPoolCount; ++i) {
        t2.widgets[i] = {};
    }
}

inline void pull_match_info_at(u32 guest_addr) noexcept {
    if (auto* rec = match_info_at(guest_addr)) {
        if (lift_rdram != nullptr) {
            nm::sync::pull(lift_rdram, guest_addr, *rec);
        }
    }
}

inline void push_match_info_at(u32 guest_addr) noexcept {
    if (auto* rec = match_info_at(guest_addr)) {
        if (lift_rdram != nullptr) {
            nm::sync::push(lift_rdram, guest_addr, *rec);
        }
    }
}

namespace detail {

template <class RecordT, std::size_t N>
inline void pull_overlapping_array(u32 addr, u32 end, u32 base, u32 stride,
                                   std::array<RecordT, N>& arr) noexcept {
    const u32 table_end = base + static_cast<u32>(N) * stride;
    if (end <= base || addr >= table_end) return;
    const u32 lo = (addr > base) ? (addr - base) / stride : 0u;
    const u32 hi = ((end < table_end ? end : table_end) - 1u - base) / stride;
    for (u32 i = lo; i <= hi; ++i) {
        nm::sync::pull(lift_rdram, base + i * stride, arr[i]);
    }
}

}  // namespace detail

// Resolves any 4-byte-aligned float field inside Pure-Native Tier 2 records (SceneActor,
// Wrestler, MatchObject, AiRecord) to its host f32*, or nullptr if outside/inactive.
inline f32* native_f32_ptr(u32 addr) noexcept {
    if ((addr & 3u) != 0u) return nullptr;
    auto& t2 = tier2();
    if (t2.scene_actors_base != 0u &&
        addr >= t2.scene_actors_base &&
        addr < t2.scene_actors_base + kSceneActorCount * kSceneActorStride) {
        const u32 rel = addr - t2.scene_actors_base;
        const u32 off = rel % kSceneActorStride;
        auto& sa = t2.scene_actors[rel / kSceneActorStride];
        if (off == 0x254u) return &sa.x;
        if (off == 0x258u) return &sa.y;
        if (off == 0x25Cu) return &sa.z;
        return nullptr;
    }
    if (t2.active_overlay == ActiveOverlay::OvlE) {
        if (addr >= kWrestlerBase && addr < kWrestlerBase + kWrestlerCount * kWrestlerStride) {
            const u32 rel = addr - kWrestlerBase;
            const u32 off = rel % kWrestlerStride;
            auto& w = t2.wrestlers[rel / kWrestlerStride];
            if (off >= 0x120u && off < 0x264u) return &w.body_pts[(off - 0x120u) >> 2];
            if (off >= 0x2C4u && off < 0x2DCu) return &w.body_part_health[(off - 0x2C4u) >> 2];
            switch (off) {
            case 0x0FCu: return &w.x;
            case 0x100u: return &w.y;
            case 0x104u: return &w.z;
            case 0x114u: return &w.body_quad_x;
            case 0x118u: return &w.pos_y_118;
            case 0x11Cu: return &w.body_quad_z;
            case 0x264u: return &w.walk_target_x;
            case 0x268u: return &w.walk_target_y;
            case 0x26Cu: return &w.walk_target_z;
            case 0x270u: return &w.walk_mid_x;
            case 0x274u: return &w.walk_mid_y;
            case 0x278u: return &w.walk_mid_z;
            case 0x27Cu: return &w.walk_end_x;
            case 0x280u: return &w.walk_end_y;
            case 0x284u: return &w.walk_end_z;
            case 0x288u: return &w.slide_x;
            case 0x28Cu: return &w.dive_height_step;
            case 0x290u: return &w.slide_z;
            case 0x2A0u: return &w.landing_x;
            case 0x2A4u: return &w.landing_y;
            case 0x2A8u: return &w.landing_z;
            case 0x2B8u: return &w.target_distance;
            case 0x2BCu: return &w.walk_progress;
            case 0x2C0u: return &w.walk_progress_step;
            case 0x2DCu: return &w.vertical_speed;
            case 0x2E0u: return &w.gravity;
            default: return nullptr;
            }
        }
        if (addr >= kMatchObjectBase && addr < kMatchObjectBase + kMatchObjectCount * kMatchObjectStride) {
            const u32 rel = addr - kMatchObjectBase;
            const u32 off = rel % kMatchObjectStride;
            auto& mo = t2.match_objects[rel / kMatchObjectStride];
            switch (off) {
            case 0x28u: return &mo.wobble_x;
            case 0x2Cu: return &mo.wobble_y;
            case 0x30u: return &mo.wobble_z;
            case 0x44u: return &mo.x;
            case 0x48u: return &mo.y;
            case 0x4Cu: return &mo.z;
            case 0x60u: return &mo.velocity_x;
            case 0x64u: return &mo.velocity_y;
            case 0x68u: return &mo.velocity_z;
            case 0x78u: return &mo.spin;
            case 0x7Cu: return &mo.gravity;
            case 0x80u: return &mo.unknown_80;
            case 0x84u: return &mo.unknown_84;
            case 0x88u: return &mo.spin_step_88;
            case 0x8Cu: return &mo.spin_step_8c;
            case 0x98u: return &mo.effect_speed_98;
            case 0x9Cu: return &mo.effect_speed_9c;
            case 0xA0u: return &mo.effect_speed_a0;
            case 0xA4u: return &mo.effect_speed_a0_step;
            case 0xA8u: return &mo.kept_x;
            case 0xACu: return &mo.kept_y;
            case 0xB0u: return &mo.kept_z;
            default: return nullptr;
            }
        }
        if (addr >= kAiRecordBase && addr < kAiRecordBase + kAiRecordCount * kAiRecordStride) {
            const u32 rel = addr - kAiRecordBase;
            const u32 off = rel % kAiRecordStride;
            auto& ai = t2.ai_records[rel / kAiRecordStride];
            if (off == 0xA4u) return &ai.plan_point_x;
            if (off == 0xACu) return &ai.plan_point_z;
        }
    }
    return nullptr;
}

inline void zero_wrestler_at(u32 guest_addr) noexcept {
    if (auto* w = wrestler_at(guest_addr)) {
        *w = {};
        return;
    }
    if (lift_rdram != nullptr) {
        for (u32 i = 0u; i < kWrestlerStride; ++i) lift_store<u8>(guest_addr + i, 0u);
    }
}

inline void copy_taken_move_record(u32 src_guest, u32 dst_wrestler_addr) noexcept {
    if (auto* w = wrestler_at(dst_wrestler_addr)) {
        for (u32 i = 0u; i < 0x1Cu; ++i) w->taken_rec[i] = lift_load<u8>(src_guest + i);
        w->alt_damage_move_id = lift_load<s16>(src_guest + 0x1Cu);
        w->gap_33e[0] = lift_load<u8>(src_guest + 0x1Eu);
        w->gap_33e[1] = lift_load<u8>(src_guest + 0x1Fu);
        w->taken_record_flags = lift_load<s32>(src_guest + 0x20u);
        return;
    }
    for (u32 i = 0u; i < 0x24u; ++i) lift_store<u8>(dst_wrestler_addr + 0x320u + i, lift_load<u8>(src_guest + i));
}

struct NativeVec3fPtrs {
    f32* x = nullptr;
    f32* y = nullptr;
    f32* z = nullptr;
};

// Resolves a guest address to a contiguous 3-float host vector inside Pure-Native Tier 2
// records (SceneActor, Wrestler, MatchObject), or nullptr fields if outside/inactive.
// AiRecord::plan_point_x (+0xA4) is handled separately because plan_point_y (+0xA8) is s32.
inline NativeVec3fPtrs native_vec3f_ptrs(u32 addr) noexcept {
    if ((addr & 3u) != 0u) return {};
    auto& t2 = tier2();
    if (t2.scene_actors_base != 0u && addr >= t2.scene_actors_base + 0x254u) {
        u32 idx = 0u;
        if (exact_stride_index<kSceneActorStride, kSceneActorCount>(addr - (t2.scene_actors_base + 0x254u), idx)) {
            auto& sa = t2.scene_actors[idx];
            return { &sa.x, &sa.y, &sa.z };
        }
    }
    if (t2.active_overlay == ActiveOverlay::OvlE) {
        if (addr >= kWrestlerBase && addr < kWrestlerBase + kWrestlerCount * kWrestlerStride) {
            const u32 rel = addr - kWrestlerBase;
            const u32 off = rel % kWrestlerStride;
            auto& w = t2.wrestlers[rel / kWrestlerStride];
            if (off >= 0x120u && off <= 0x258u) {
                const u32 i = (off - 0x120u) >> 2;
                return { &w.body_pts[i], &w.body_pts[i + 1u], &w.body_pts[i + 2u] };
            }
            if (off >= 0x2C4u && off <= 0x2D0u) {
                const u32 i = (off - 0x2C4u) >> 2;
                return { &w.body_part_health[i], &w.body_part_health[i + 1u], &w.body_part_health[i + 2u] };
            }
            switch (off) {
            case 0x0FCu: return { &w.x, &w.y, &w.z };
            case 0x114u: return { &w.body_quad_x, &w.pos_y_118, &w.body_quad_z };
            case 0x264u: return { &w.walk_target_x, &w.walk_target_y, &w.walk_target_z };
            case 0x270u: return { &w.walk_mid_x, &w.walk_mid_y, &w.walk_mid_z };
            case 0x27Cu: return { &w.walk_end_x, &w.walk_end_y, &w.walk_end_z };
            case 0x288u: return { &w.slide_x, &w.dive_height_step, &w.slide_z };
            case 0x2A0u: return { &w.landing_x, &w.landing_y, &w.landing_z };
            case 0x2B8u: return { &w.target_distance, &w.walk_progress, &w.walk_progress_step };
            default: return {};
            }
        }
        if (addr >= kMatchObjectBase && addr < kMatchObjectBase + kMatchObjectCount * kMatchObjectStride) {
            const u32 rel = addr - kMatchObjectBase;
            const u32 off = rel % kMatchObjectStride;
            auto& mo = t2.match_objects[rel / kMatchObjectStride];
            switch (off) {
            case 0x28u: return { &mo.wobble_x, &mo.wobble_y, &mo.wobble_z };
            case 0x44u: return { &mo.x, &mo.y, &mo.z };
            case 0x60u: return { &mo.velocity_x, &mo.velocity_y, &mo.velocity_z };
            case 0x7Cu: return { &mo.gravity, &mo.unknown_80, &mo.unknown_84 };
            case 0xA8u: return { &mo.kept_x, &mo.kept_y, &mo.kept_z };
            default: return {};
            }
        }
    }
    return {};
}

// Reads a 3-float vector from a guest address, resolving Pure-Native Tier 2 vector
// fields (SceneActor, Wrestler, MatchObject, AiRecord) from host storage and falling
// back to RDRAM for all other addresses.
inline void read_vec3f(u32 addr, f32& x, f32& y, f32& z) noexcept {
    if (const auto v = native_vec3f_ptrs(addr); v.x != nullptr) {
        x = *v.x;
        y = *v.y;
        z = *v.z;
        return;
    }
    // AiRecord::plan_point_y is stored as s32 at +0xA8.
    auto& t2 = tier2();
    if (t2.active_overlay == ActiveOverlay::OvlE) {
        u32 idx = 0u;
        if (exact_table_index<kAiRecordBase + 0xA4u, kAiRecordStride, kAiRecordCount>(addr, idx)) {
            const auto& ai = t2.ai_records[idx];
            x = ai.plan_point_x;
            y = std::bit_cast<f32>(ai.plan_point_y);
            z = ai.plan_point_z;
            return;
        }
    }
    x = lift_load<f32>(addr);
    y = lift_load<f32>(addr + 4u);
    z = lift_load<f32>(addr + 8u);
}

// On-demand push hook for bulk RDRAM readers/partial writers (mem_copy_memory,
// mem_copy_bytes, hooks_roster_unpack) that touch Pure-Native EditorState memory.
inline void on_rdram_pre_access_range(u32 addr, u32 len) noexcept {
    if (len == 0u || lift_rdram == nullptr) return;
    const u32 end = addr + len;
    if (end < addr) return;
    auto& t2 = tier2();
    if (t2.active_overlay == ActiveOverlay::OvlD &&
        addr < kEditorStateBase + kEditorStateSize && end > kEditorStateBase) {
        nm::sync::push(lift_rdram, kEditorStateBase, t2.editor_state);
    }
}

// Universal pull hook for bulk memory / vector helpers (mem_copy_memory, mem_zero_bytes,
// math_vec3_*, math_turn_angle_toward, etc.) that write raw bytes into RDRAM. Any Tier 2
// HybridMirror record overlapping [addr, addr + len) is immediately pulled back into host state.
inline void on_rdram_write_range(u32 addr, u32 len) noexcept {
    if (len == 0u || lift_rdram == nullptr) return;
    const u32 end = addr + len;
    if (end < addr) return;

    auto& t2 = tier2();
    if (t2.menu_rows_base != 0u) {
        // Only the leading +0x00..+0x3F matrix words (row_word_8, row_word_18) remain mirrored in MenuRow.
        const u32 rows_end = t2.menu_rows_base + kMenuRowCount * kMenuRowStride;
        if (addr < rows_end && end > t2.menu_rows_base) {
            const u32 first = (addr > t2.menu_rows_base) ? ((addr - t2.menu_rows_base) / kMenuRowStride) : 0u;
            const u32 last_exc = ((end < rows_end ? end : rows_end) - t2.menu_rows_base + kMenuRowStride - 1u) / kMenuRowStride;
            for (u32 i = first; i < last_exc && i < kMenuRowCount; ++i) {
                const u32 rbase = t2.menu_rows_base + i * kMenuRowStride;
                if (addr < rbase + 0x0Cu && end > rbase + 0x08u) t2.menu_rows[i].row_word_8 = lift_load<s32>(rbase + 0x08u);
                if (addr < rbase + 0x1Cu && end > rbase + 0x18u) t2.menu_rows[i].row_word_18 = lift_load<s32>(rbase + 0x18u);
            }
        }
    }
    if (t2.scene_actors_base != 0u) {
        // Only the embedded looks blocks (+0x270..+0x2ED) remain mirrored in SceneActor.
        const u32 sa_end = t2.scene_actors_base + kSceneActorCount * kSceneActorStride;
        if (addr < sa_end && end > t2.scene_actors_base) {
            const u32 first = (addr > t2.scene_actors_base) ? ((addr - t2.scene_actors_base) / kSceneActorStride) : 0u;
            const u32 last_exc = ((end < sa_end ? end : sa_end) - t2.scene_actors_base + kSceneActorStride - 1u) / kSceneActorStride;
            for (u32 i = first; i < last_exc && i < kSceneActorCount; ++i) {
                const u32 base = t2.scene_actors_base + i * kSceneActorStride;
                if (addr < base + 0x2EEu && end > base + 0x270u) {
                    nm::native_data::SceneActor tmp{};
                    nm::sync::pull(lift_rdram, base, tmp);
                    auto& dst = t2.scene_actors[i];
                    dst.built_looks = tmp.built_looks;
                    dst.built_weapon = tmp.built_weapon;
                    dst.built_photo = tmp.built_photo;
                    dst.wanted_looks = tmp.wanted_looks;
                    dst.wanted_ring_attire = tmp.wanted_ring_attire;
                    dst.wanted_ring_attire_colour_1 = tmp.wanted_ring_attire_colour_1;
                    dst.wanted_ring_attire_colour_2 = tmp.wanted_ring_attire_colour_2;
                    dst.wanted_upper_body = tmp.wanted_upper_body;
                    dst.wanted_entrance_attire = tmp.wanted_entrance_attire;
                    dst.wanted_left_elbow = tmp.wanted_left_elbow;
                    dst.wanted_left_elbow_colour = tmp.wanted_left_elbow_colour;
                    dst.wanted_left_elbow_2 = tmp.wanted_left_elbow_2;
                    dst.wanted_right_elbow = tmp.wanted_right_elbow;
                    dst.wanted_right_elbow_colour = tmp.wanted_right_elbow_colour;
                    dst.wanted_right_elbow_2 = tmp.wanted_right_elbow_2;
                    dst.wanted_left_knee = tmp.wanted_left_knee;
                    dst.wanted_left_knee_colour = tmp.wanted_left_knee_colour;
                    dst.wanted_left_knee_2 = tmp.wanted_left_knee_2;
                    dst.wanted_right_knee = tmp.wanted_right_knee;
                    dst.wanted_right_knee_colour = tmp.wanted_right_knee_colour;
                    dst.wanted_right_knee_2 = tmp.wanted_right_knee_2;
                    dst.weapon = tmp.weapon;
                    dst.wanted_looks_3a = tmp.wanted_looks_3a;
                    dst.wanted_looks_3b = tmp.wanted_looks_3b;
                    dst.wanted_photo = tmp.wanted_photo;
                }
            }
        }
    }

    // Fast-path reject for addresses outside all static HybridMirror Tier 2 tables.
    constexpr u32 kMinAddr = kEditorStateBase;
    constexpr u32 kMaxAddr = kWrestlerBase + kWrestlerCount * kWrestlerStride;
    if (end <= kMinAddr || addr >= kMaxAddr) return;

    if (t2.active_overlay == ActiveOverlay::OvlB) {
        // Only bone_hidden (+0x20) remains mirrored in EffectRecord; pull if overlapped.
        constexpr u32 er_end = kEffectRecordBase + kEffectRecordCount * kEffectRecordStride;
        if (addr < er_end && end > kEffectRecordBase) {
            const u32 first = (addr > kEffectRecordBase) ? ((addr - kEffectRecordBase) / kEffectRecordStride) : 0u;
            const u32 last_inc = ((end < er_end ? end : er_end) - 1u - kEffectRecordBase) / kEffectRecordStride;
            for (u32 i = first; i <= last_inc; ++i) {
                const u32 bh_addr = kEffectRecordBase + i * kEffectRecordStride + 0x20u;
                if (addr <= bh_addr && end > bh_addr) {
                    t2.effect_records[i].bone_hidden = lift_load<u8>(bh_addr);
                }
            }
        }
    } else if (t2.active_overlay == ActiveOverlay::OvlC) {
        // Only bone/draw_state (+0x58..+0x133) remains mirrored in MenuScreen; pull only if overlapping +0x5C.
        constexpr u32 ms_end = kMenuScreenBase + kMenuScreenCount * kMenuScreenStride;
        if (addr < ms_end && end > kMenuScreenBase) {
            const u32 first = (addr > kMenuScreenBase) ? ((addr - kMenuScreenBase) / kMenuScreenStride) : 0u;
            const u32 last_inc = ((end < ms_end ? end : ms_end) - 1u - kMenuScreenBase) / kMenuScreenStride;
            for (u32 i = first; i <= last_inc; ++i) {
                const u32 ds_addr = kMenuScreenBase + i * kMenuScreenStride + 0x5Cu;
                if (addr < ds_addr + 4u && end > ds_addr) {
                    t2.menu_screens[i].draw_state = lift_load<s32>(ds_addr);
                }
            }
        }
    } else if (t2.active_overlay == ActiveOverlay::OvlD) {
        if (addr < kEditorStateBase + kEditorStateSize && end > kEditorStateBase) {
            nm::sync::pull(lift_rdram, kEditorStateBase, t2.editor_state);
        }
        // Only mode (+0x20) remains mirrored in Widget; pull if overlapped.
        constexpr u32 wp_end = kWidgetPoolBase + kWidgetPoolCount * kWidgetStride;
        if (addr < wp_end && end > kWidgetPoolBase) {
            const u32 first = (addr > kWidgetPoolBase) ? ((addr - kWidgetPoolBase) / kWidgetStride) : 0u;
            const u32 last_inc = ((end < wp_end ? end : wp_end) - 1u - kWidgetPoolBase) / kWidgetStride;
            for (u32 i = first; i <= last_inc; ++i) {
                const u32 mode_addr = kWidgetPoolBase + i * kWidgetStride + 0x20u;
                if (addr <= mode_addr && end > mode_addr) {
                    t2.widgets[i].mode = lift_load<s8>(mode_addr);
                }
            }
        }
        const u32 root_mode_addr = kWidgetRootAddr + 0x20u;
        if (addr <= root_mode_addr && end > root_mode_addr) {
            t2.widgets[kWidgetPoolCount].mode = lift_load<s8>(root_mode_addr);
        }
    }
}

// Writes a 3-float vector to a guest address, routing Pure-Native Tier 2 vector fields
// directly to host storage and mirroring RDRAM writes through on_rdram_write_range.
inline void write_vec3f(u32 addr, f32 x, f32 y, f32 z) noexcept {
    if (const auto v = native_vec3f_ptrs(addr); v.x != nullptr) {
        *v.x = x;
        *v.y = y;
        *v.z = z;
        return;
    }
    auto& t2 = tier2();
    if (t2.active_overlay == ActiveOverlay::OvlE) {
        u32 idx = 0u;
        if (exact_table_index<kAiRecordBase + 0xA4u, kAiRecordStride, kAiRecordCount>(addr, idx)) {
            auto& ai = t2.ai_records[idx];
            ai.plan_point_x = x;
            ai.plan_point_y = std::bit_cast<s32>(y);
            ai.plan_point_z = z;
            return;
        }
    }
    lift_store<f32>(addr, x);
    lift_store<f32>(addr + 4u, y);
    lift_store<f32>(addr + 8u, z);
    on_rdram_write_range(addr, 12u);
}

// Writes only the X and Z components of a 3-float vector (used by math_rotate_offset_xz).
inline void write_vec2_xz(u32 addr, f32 x, f32 z) noexcept {
    if (const auto v = native_vec3f_ptrs(addr); v.x != nullptr) {
        *v.x = x;
        *v.z = z;
        return;
    }
    auto& t2 = tier2();
    if (t2.active_overlay == ActiveOverlay::OvlE) {
        u32 idx = 0u;
        if (exact_table_index<kAiRecordBase + 0xA4u, kAiRecordStride, kAiRecordCount>(addr, idx)) {
            auto& ai = t2.ai_records[idx];
            ai.plan_point_x = x;
            ai.plan_point_z = z;
            return;
        }
    }
    lift_store<f32>(addr, x);
    lift_store<f32>(addr + 8u, z);
    on_rdram_write_range(addr, 12u);
}

// Writes a single coordinate float into a Pure-Native point field (SceneActor, Wrestler,
// MatchObject, AiRecord) or falls back to RDRAM + on_rdram_write_range.
inline void write_f32_point_coord(u32 addr, f32 val) noexcept {
    if (auto* p = native_f32_ptr(addr)) {
        *p = val;
        return;
    }
    auto& t2 = tier2();
    if (t2.active_overlay == ActiveOverlay::OvlE) {
        u32 idx = 0u;
        if (exact_table_index<kAiRecordBase + 0xA8u, kAiRecordStride, kAiRecordCount>(addr, idx)) {
            t2.ai_records[idx].plan_point_y = std::bit_cast<s32>(val);
            return;
        }
    }
    lift_store<f32>(addr, val);
    on_rdram_write_range(addr, 4u);
}

inline s32* native_s32_angle_ptr(u32 addr) noexcept {
    if ((addr & 3u) != 0u) return nullptr;
    auto& t2 = tier2();
    if (t2.scene_actors_base != 0u && addr >= t2.scene_actors_base + 0x260u) {
        u32 idx = 0u;
        if (exact_stride_index<kSceneActorStride, kSceneActorCount>(addr - (t2.scene_actors_base + 0x260u), idx)) {
            return &t2.scene_actors[idx].facing;
        }
    }
    if (t2.active_overlay == ActiveOverlay::OvlE) {
        if (addr >= kWrestlerBase && addr < kWrestlerBase + kWrestlerCount * kWrestlerStride) {
            const u32 rel = addr - kWrestlerBase;
            const u32 off = rel % kWrestlerStride;
            auto& w = t2.wrestlers[rel / kWrestlerStride];
            switch (off) {
            case 0x024u: return &w.travel_angle;
            case 0x028u: return &w.run_heading;
            case 0x02Cu: return &w.wanted_facing;
            case 0x108u: return &w.angle_108;
            case 0x10Cu: return &w.facing;
            case 0x110u: return &w.angle_110;
            case 0x2B0u: return &w.join_heading;
            default: return nullptr;
            }
        }
        if (addr >= kMatchObjectBase && addr < kMatchObjectBase + kMatchObjectCount * kMatchObjectStride) {
            const u32 rel = addr - kMatchObjectBase;
            const u32 off = rel % kMatchObjectStride;
            auto& mo = t2.match_objects[rel / kMatchObjectStride];
            switch (off) {
            case 0x34u: return &mo.kept_angle_34;
            case 0x38u: return &mo.kept_angle_38;
            case 0x3Cu: return &mo.kept_angle_3c;
            case 0x40u: return &mo.kept_angle_40;
            case 0x50u: return &mo.angle_50;
            case 0x54u: return &mo.angle_54;
            case 0x58u: return &mo.angle_58;
            case 0x5Cu: return &mo.angle_5c;
            default: return nullptr;
            }
        }
    }
    return nullptr;
}

inline s32 read_s32_angle(u32 addr) noexcept {
    if (auto* p = native_s32_angle_ptr(addr)) return *p;
    return lift_load<s32>(addr);
}

inline void write_s32_angle(u32 addr, s32 val) noexcept {
    if (auto* p = native_s32_angle_ptr(addr)) { *p = val; return; }
    lift_store<s32>(addr, val);
    on_rdram_write_range(addr, 4u);
}

inline void write_u8_or_wrestler_attack_input(u32 addr, u8 val) noexcept {
    auto& t2 = tier2();
    if (t2.active_overlay == ActiveOverlay::OvlE) {
        u32 idx = 0u;
        if (exact_table_index<kWrestlerBase + 0xEDu, kWrestlerStride, kWrestlerCount>(addr, idx)) {
            t2.wrestlers[idx].attack_input = val;
            return;
        }
    }
    lift_store<u8>(addr, val);
    on_rdram_write_range(addr, 1u);
}

// Tracks active overlay residency and mirrors N64 overlay BSS zeroing for overlay-resident
// Tier 2 records (ovl_c MenuScreen[43], ovl_e StepContext/MatchObject/AiRecord/Wrestler).
inline void on_overlay_load_tier2(u32 rom_start, u32 bss_start, u32 bss_end) noexcept {
    auto& t2 = tier2();
    if (kSpriteCacheBase >= bss_start && kSpriteCacheBase < bss_end) {
        t2.sprite_cache = {};
    }
    if (rom_start == kOvlARomStart) {
        t2.active_overlay = ActiveOverlay::None;
    } else if (rom_start == kOvlBRomStart) {
        t2.active_overlay = ActiveOverlay::OvlB;
        t2.intro_layers = {};
        t2.effect_records = {};
        t2.effect_particles = {};
        t2.effect_particle_world_pos = {};
    } else if (rom_start == kOvlCRomStart) {
        t2.active_overlay = ActiveOverlay::OvlC;
        if (kMenuScreenBase >= bss_start && kMenuScreenBase < bss_end) {
            t2.menu_screens = {};
        }
    } else if (rom_start == kOvlDRomStart) {
        t2.active_overlay = ActiveOverlay::OvlD;
        t2.editor_state = {};
        t2.widgets = {};
    } else if (rom_start == kOvlERomStart) {
        t2.active_overlay = ActiveOverlay::OvlE;
        t2.step_ctx = {};
        t2.step_extra = {};
        t2.match_objects = {};
        t2.ai_records = {};
        t2.wrestlers = {};
        t2.control_histories = {};
        t2.slot_clocks = {};
    }
}

}  // namespace nm::state
