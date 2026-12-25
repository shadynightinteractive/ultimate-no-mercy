// lift_bases.h: the table bases of the relocated-table transform. WRITTEN BY tools/lift/table_bases.py from
// tools/lift/native_overrides.json "bases": change that, not this.
//
// A converted function reads a listed table through LIFT_BASE: its base plus the address's place in the table. Each base
// starts at the table's own address, so the converted code reads the game's table until the exe moves it.
#pragma once
#include <cstdint>

#ifdef LIFT_BASES_FIXED
// (the proof build: every base a constant at its default -- the machine code must be the untransformed code's)
namespace lift_bases_fixed {
inline constexpr uint32_t arena_lists = 0x80050000u;
inline constexpr uint32_t arena_close = 0x80050000u;
inline constexpr uint32_t arena_table = 0x80050000u;
inline constexpr uint32_t arena_zone_top = 0x80147E20u;
inline constexpr uint32_t arena_zone_t28 = 0x80147E28u;
inline constexpr uint32_t arena_zone_t30 = 0x80147E30u;
inline constexpr uint32_t arena_zone_plane = 0x80147B7Cu;
inline constexpr uint32_t arena_zone_aisle = 0x80147408u;
inline constexpr uint32_t arena_rec_top = 0x80147E38u;
inline constexpr uint32_t arena_brk_val = 0x80147218u;
inline constexpr uint32_t arena_brk_at = 0x80147214u;
inline constexpr uint32_t arena_brk_zone = 0x8014CACCu;
inline constexpr uint32_t arena_zone_table = 0x8014D290u;
inline constexpr uint32_t arena_zone_fix0 = 0x80147BB4u;
inline constexpr uint32_t arena_zone_fix4 = 0x80147BF4u;
inline constexpr uint32_t arena_zone_fix1 = 0x80147BC4u;
inline constexpr uint32_t arena_zone_fix5 = 0x80147C04u;
inline constexpr uint32_t arena_zone_fix2 = 0x80147BD4u;
inline constexpr uint32_t arena_zone_fix6 = 0x80147C14u;
inline constexpr uint32_t arena_zone_fix3 = 0x80147BE4u;
inline constexpr uint32_t arena_zone_fix7 = 0x80147C24u;
inline constexpr uint32_t roster_pages_tab = 0x800A9990u;
}
#define LIFT_BASE(base, start, address) ((uint32_t)(lift_bases_fixed::base + ((uint32_t)(address) - (uint32_t)(start))))
#else
struct LiftBases {
    uint32_t arena_lists = 0x80050000u;   // the arena's ring, crowd, truss, apron and rope lists: the game's arena data read in place (mod/src/arena.c arena_lists)
    uint32_t arena_close = 0x80050000u;   // the arena's entrance close-up scene: the game's arena data read in place (mod/src/arena.c arena_close)
    uint32_t arena_table = 0x80050000u;   // the arena's announce table and steps (mod/src/arena.c arena_table)
    uint32_t arena_zone_top = 0x80147E20u;   // the announce table top's zone list (mod/src/arena.c arena_zone_top)
    uint32_t arena_zone_t28 = 0x80147E28u;   // the announce table's first plane zone list (mod/src/arena.c arena_zone_t28)
    uint32_t arena_zone_t30 = 0x80147E30u;   // the announce table's second plane zone list (mod/src/arena.c arena_zone_t30)
    uint32_t arena_zone_plane = 0x80147B7Cu;   // the far plane's zone list (mod/src/arena.c arena_zone_plane)
    uint32_t arena_zone_aisle = 0x80147408u;   // the aisle's zone list (mod/src/arena.c arena_zone_aisle)
    uint32_t arena_rec_top = 0x80147E38u;   // the table top's record (mod/src/arena.c arena_rec_top)
    uint32_t arena_brk_val = 0x80147218u;   // the table broken: the record its link is set to (mod/src/arena.c arena_brk_val)
    uint32_t arena_brk_at = 0x80147214u;   // the table broken: the link it sets (mod/src/arena.c arena_brk_at)
    uint32_t arena_brk_zone = 0x8014CACCu;   // the table broken: the floor zone it clears (mod/src/arena.c arena_brk_zone)
    uint32_t arena_zone_table = 0x8014D290u;   // the ring's zone table (19 rows of 4 quadrant lists): the arena's own copy, row 0 its own lists (src/main/native/native_arena_walls.cpp)
    uint32_t arena_zone_fix0 = 0x80147BB4u;   // func_80140FD4's fixed zone list 0: the arena's own (src/main/native/native_arena_walls.cpp)
    uint32_t arena_zone_fix4 = 0x80147BF4u;   // func_80140FD4's fixed zone list 4: the arena's own (src/main/native/native_arena_walls.cpp)
    uint32_t arena_zone_fix1 = 0x80147BC4u;   // func_80140FD4's fixed zone list 1: the arena's own (src/main/native/native_arena_walls.cpp)
    uint32_t arena_zone_fix5 = 0x80147C04u;   // func_80140FD4's fixed zone list 5: the arena's own (src/main/native/native_arena_walls.cpp)
    uint32_t arena_zone_fix2 = 0x80147BD4u;   // func_80140FD4's fixed zone list 2: the arena's own (src/main/native/native_arena_walls.cpp)
    uint32_t arena_zone_fix6 = 0x80147C14u;   // func_80140FD4's fixed zone list 6: the arena's own (src/main/native/native_arena_walls.cpp)
    uint32_t arena_zone_fix3 = 0x80147BE4u;   // func_80140FD4's fixed zone list 3: the arena's own (src/main/native/native_arena_walls.cpp)
    uint32_t arena_zone_fix7 = 0x80147C24u;   // func_80140FD4's fixed zone list 7: the arena's own (src/main/native/native_arena_walls.cpp)
    uint32_t roster_pages_tab = 0x800A9990u;   // expanded Superstar Select pages table (mod/src/roster.c roster_pages_tab, set in src/main/native/native_roster.cpp)
};
extern LiftBases lift_bases;
#define LIFT_BASE(base, start, address) ((uint32_t)(lift_bases.base + ((uint32_t)(address) - (uint32_t)(start))))
#endif
