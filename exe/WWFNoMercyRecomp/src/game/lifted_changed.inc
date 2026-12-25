// lifted_changed.inc: the converted functions the mod (Ultimate No Mercy) changes or adds. WRITTEN BY tools/lift/lift.py:
// change that, not this.
//
// lifted.cpp has the game's own converted functions; this file has, written exactly as they would be there, the ones
// marked "Changed for new features" (a game function the mod patches with an edited copy of its MIPS, or hooks) and
// "New feature" (the mod's own C code, RECOMP_PATCH, converted), with the mod loader's tables for them. They are not the
// original game's behaviour: they are deliberate changes, tested against the mod's own versions, not the game's.
//
// Status: a non-matching decompilation in progress, 93.43% converted (converted and random-tested: the counted figure of
// tools/lift/lift.py score at this release). Non-matching: the C++ is not meant to build the original ROM again byte for
// byte; it is meant to behave as the original does.
//
// Each is a function of the original game, turned into C++ by m2c from its N64 instructions, in place of the translated
// version in RecompiledFuncs (those are weak symbols, so the one here is the one the program uses). Names and explanations
// come from tools/lift/names.json as each area's work is understood; until then a function keeps its N64 address for a name.
//
// The evidence for a function here: it passed the static checks in lift.py; it was tested against the translated original
// on random inputs (tools/lift/fuzz) -- at least 200,000 plain random inputs, no difference, and every instruction reached
// by a compared test except those the reviewed dead-code checker shows can never run (tools/lift/unreach.py,
// division_checks.py: they count as reached without a test); and the normal build passed the whole-game QA runs
// (qa_set.ps1). That is strong evidence, not a mathematical proof: random inputs can miss a case, and mod/NOTES.md 0.53.0
// has the limits. An in-play twin check (lift_twin.cpp: the converted and the translated function side by side in real
// play) exists, but its results are not in these notes yet: a note gives an in-play count only where there is one. The
// translated original stays in RecompiledFuncs until the whole program is converted.
//
// Not compiled on its own: lifted.cpp includes it at its end, so the compiler sees one translation unit, as it did when
// these were in lifted.cpp (compiled apart, the machine code of 382 functions changed: tools/lift/lift.py CHANGED_FILE).

namespace game {

}  // namespace game

// ---- The game functions the mods hook, converted with the hook calls in (tools/lift/hooks.py, 2026-11-12) ----
// Each hook place compiled into a converted function below (its entry, before its frame is made; its return, after the
// frame is released and the result set: where the loader's own hooked copy has them). The game's mod loader (librecomp
// mods.cpp, lift_link_hooked_functions) reads them through lift_hook_place_table. For a function with places here, when
// the hooks waiting on it are exactly these places it gives each its slot and leaves the function's entry as it is, so the
// converted function runs with its hooks. Otherwise the slots stay empty (no hook runs from here) and the loader's own
// hooked copy, linked (Stage 1) or translated live, takes the function's entry, as for any function, so it runs instead.
// A converted copy of the mod's (modrep_func_X: the mod replaces func_X, and something hooks it too) has func_X's places
// here, with the copy as the function (2026-11-12, kindd). The loader gives those their slots where it takes the copy in
// place of the mod's own (load_mod_code's replacements, lift_builtin_replacement), only when the hooks on func_X are
// exactly these; otherwise the mod's own copy, with the loader's hook calls in it, runs, and these slots stay empty.
struct LiftHookPlace {
    uint32_t section_vrom;     // The hooked game function: its section's ROM address,
    uint32_t vram;             // its address,
    uint32_t at_return;        // and the place: 0 its entry, 1 its return.
    void (*func)(uint8_t* rdram, recomp_context* ctx);     // the converted function (its entry, for the loader's checks)
    size_t slot;               // The loader's hook slot for the place, or (size_t)-1: none, no hook runs.
};
extern "C" void func_8000073C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800012B0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80002730(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800037BC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80005EFC(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800DD5A4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800DEDE0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E299C(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E2AC0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E2B44(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800E8A14(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800EBF70(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800EC268(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800EC554(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_800EF478(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80106AB0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_801079B4(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010CE74(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010DD38(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8010F0A8(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80113E30(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80117714(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80117A84(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011D400(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8011E488(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012E934(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_8012E9F0(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80134140(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80136784(uint8_t* rdram, recomp_context* ctx);
extern "C" void func_80136CC8(uint8_t* rdram, recomp_context* ctx);
extern "C" {
LiftHookPlace lift_hook_places[39] = {
    {0x00001050u, 0x8000073Cu, 1, func_8000073C, (size_t)-1},
    {0x00001050u, 0x800012B0u, 0, func_800012B0, (size_t)-1},
    {0x00001050u, 0x80002730u, 0, func_80002730, (size_t)-1},
    {0x00001050u, 0x80002730u, 1, func_80002730, (size_t)-1},
    {0x00001050u, 0x800037BCu, 0, func_800037BC, (size_t)-1},
    {0x00001050u, 0x80005EFCu, 0, func_80005EFC, (size_t)-1},
    {0x00001050u, 0x80005EFCu, 1, func_80005EFC, (size_t)-1},
    {0x00057310u, 0x800DD5A4u, 0, func_800DD5A4, (size_t)-1},
    {0x00144BE0u, 0x800DEDE0u, 1, func_800DEDE0, (size_t)-1},
    {0x00057310u, 0x800E299Cu, 0, func_800E299C, (size_t)-1},
    {0x00057310u, 0x800E299Cu, 1, func_800E299C, (size_t)-1},
    {0x00057310u, 0x800E2AC0u, 0, func_800E2AC0, (size_t)-1},
    {0x00057310u, 0x800E2AC0u, 1, func_800E2AC0, (size_t)-1},
    {0x00057310u, 0x800E2B44u, 0, func_800E2B44, (size_t)-1},
    {0x00057310u, 0x800E2B44u, 1, func_800E2B44, (size_t)-1},
    {0x00057310u, 0x800E8A14u, 0, func_800E8A14, (size_t)-1},
    {0x00057310u, 0x800EBF70u, 0, func_800EBF70, (size_t)-1},
    {0x00057310u, 0x800EC268u, 0, func_800EC268, (size_t)-1},
    {0x00057310u, 0x800EC554u, 0, func_800EC554, (size_t)-1},
    {0x00057310u, 0x800EF478u, 1, func_800EF478, (size_t)-1},
    {0x00081210u, 0x80106AB0u, 0, func_80106AB0, (size_t)-1},
    {0x000AE390u, 0x801079B4u, 0, func_801079B4, (size_t)-1},
    {0x000AE390u, 0x801079B4u, 1, func_801079B4, (size_t)-1},
    {0x000AE390u, 0x8010CE74u, 0, func_8010CE74, (size_t)-1},
    {0x00081210u, 0x8010DD38u, 0, func_8010DD38, (size_t)-1},
    {0x000AE390u, 0x8010F0A8u, 0, func_8010F0A8, (size_t)-1},
    {0x000AE390u, 0x8010F0A8u, 1, func_8010F0A8, (size_t)-1},
    {0x00144BE0u, 0x80113E30u, 1, func_80113E30, (size_t)-1},
    {0x000AE390u, 0x80117714u, 0, func_80117714, (size_t)-1},
    {0x000AE390u, 0x80117A84u, 0, func_80117A84, (size_t)-1},
    {0x00144BE0u, 0x8011D400u, 0, func_8011D400, (size_t)-1},
    {0x000FD250u, 0x8011E488u, 0, func_8011E488, (size_t)-1},
    {0x000AE390u, 0x8012E934u, 0, func_8012E934, (size_t)-1},
    {0x000AE390u, 0x8012E934u, 1, func_8012E934, (size_t)-1},
    {0x000AE390u, 0x8012E9F0u, 1, func_8012E9F0, (size_t)-1},
    {0x000AE390u, 0x80134140u, 1, func_80134140, (size_t)-1},
    {0x000AE390u, 0x80136784u, 0, func_80136784, (size_t)-1},
    {0x000AE390u, 0x80136784u, 1, func_80136784, (size_t)-1},
    {0x000AE390u, 0x80136CC8u, 1, func_80136CC8, (size_t)-1},
};
// The loader's run_hook (librecomp mod_hooks.cpp), set by the loader with the slots.
void (*lift_hook_runner)(uint8_t* rdram, recomp_context* ctx, size_t slot) = nullptr;
// The places, how many there are, and where the loader puts its run_hook.
LiftHookPlace* lift_hook_place_table(int* count, void (***runner)(uint8_t* rdram, recomp_context* ctx, size_t slot)) {
    *count = 39;
    *runner = &lift_hook_runner;
    return lift_hook_places;
}
}
static LiftHookPlace& lift_hook_8000073C_return = lift_hook_places[0];
static LiftHookPlace& lift_hook_800012B0_entry = lift_hook_places[1];
static LiftHookPlace& lift_hook_80002730_entry = lift_hook_places[2];
static LiftHookPlace& lift_hook_80002730_return = lift_hook_places[3];
static LiftHookPlace& lift_hook_800037BC_entry = lift_hook_places[4];
static LiftHookPlace& lift_hook_80005EFC_entry = lift_hook_places[5];
static LiftHookPlace& lift_hook_80005EFC_return = lift_hook_places[6];
static LiftHookPlace& lift_hook_800DD5A4_entry = lift_hook_places[7];
static LiftHookPlace& lift_hook_800DEDE0_return = lift_hook_places[8];
static LiftHookPlace& lift_hook_800E299C_entry = lift_hook_places[9];
static LiftHookPlace& lift_hook_800E299C_return = lift_hook_places[10];
static LiftHookPlace& lift_hook_800E2AC0_entry = lift_hook_places[11];
static LiftHookPlace& lift_hook_800E2AC0_return = lift_hook_places[12];
static LiftHookPlace& lift_hook_800E2B44_entry = lift_hook_places[13];
static LiftHookPlace& lift_hook_800E2B44_return = lift_hook_places[14];
static LiftHookPlace& lift_hook_800E8A14_entry = lift_hook_places[15];
static LiftHookPlace& lift_hook_800EBF70_entry = lift_hook_places[16];
static LiftHookPlace& lift_hook_800EC268_entry = lift_hook_places[17];
static LiftHookPlace& lift_hook_800EC554_entry = lift_hook_places[18];
static LiftHookPlace& lift_hook_800EF478_return = lift_hook_places[19];
static LiftHookPlace& lift_hook_80106AB0_entry = lift_hook_places[20];
static LiftHookPlace& lift_hook_801079B4_entry = lift_hook_places[21];
static LiftHookPlace& lift_hook_801079B4_return = lift_hook_places[22];
static LiftHookPlace& lift_hook_8010CE74_entry = lift_hook_places[23];
static LiftHookPlace& lift_hook_8010DD38_entry = lift_hook_places[24];
static LiftHookPlace& lift_hook_8010F0A8_entry = lift_hook_places[25];
static LiftHookPlace& lift_hook_8010F0A8_return = lift_hook_places[26];
static LiftHookPlace& lift_hook_80113E30_return = lift_hook_places[27];
static LiftHookPlace& lift_hook_80117714_entry = lift_hook_places[28];
static LiftHookPlace& lift_hook_80117A84_entry = lift_hook_places[29];
static LiftHookPlace& lift_hook_8011D400_entry = lift_hook_places[30];
static LiftHookPlace& lift_hook_8011E488_entry = lift_hook_places[31];
static LiftHookPlace& lift_hook_8012E934_entry = lift_hook_places[32];
static LiftHookPlace& lift_hook_8012E934_return = lift_hook_places[33];
static LiftHookPlace& lift_hook_8012E9F0_return = lift_hook_places[34];
static LiftHookPlace& lift_hook_80134140_return = lift_hook_places[35];
static LiftHookPlace& lift_hook_80136784_entry = lift_hook_places[36];
static LiftHookPlace& lift_hook_80136784_return = lift_hook_places[37];
static LiftHookPlace& lift_hook_80136CC8_return = lift_hook_places[38];
// A hook place's call: the hooks the loader put in its slot, with the context as it is here (run_hook puts it back after).
static inline void lift_run_hook(uint8_t* rdram, recomp_context* ctx, const LiftHookPlace& place) {
    if (place.slot != (size_t)-1 && lift_hook_runner != nullptr) lift_hook_runner(rdram, ctx, place.slot);
}

// The way in from code that's still translated: from the N64's registers to parameters, and the result back.

extern "C" __attribute__((noinline)) void func_8000073C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hooks_load_overlay(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 20)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 24)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 28)), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 32)));   // (native override: the original is game::orig::load_overlay)
    lift_run_hook(rdram, ctx, lift_hook_8000073C_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_800012B0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_800012B0_entry);   // (the mods' hook at its entry, before its frame is made)
    native::hooks_frame_submit(lift_arg<P<void>>(ctx->r4));   // (native override: the original is game::orig::wait_framebuffer_free)
}

extern "C" __attribute__((noinline)) void func_80002730(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_80002730_entry);   // (the mods' hook at its entry, before its frame is made)
    native::hooks_frame_take(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::queue_frame_draw_passes)
    lift_run_hook(rdram, ctx, lift_hook_80002730_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_800037BC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_800037BC_entry);   // (the mods' hook at its entry, before its frame is made)
    native::hooks_music_stop(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::stop_music)
}

extern "C" __attribute__((noinline)) void func_80005EFC(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_80005EFC_entry);   // (the mods' hook at its entry, before its frame is made)
    native::hooks_roster_unpack(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::unpack_moveset)
    lift_run_hook(rdram, ctx, lift_hook_80005EFC_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_800DD5A4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_800DD5A4_entry);   // (the mods' hook at its entry, before its frame is made)
    ctx->r2 = lift_ret<s32>(native::hooks_sprite_request(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7), lift_arg<s32>((u32)*P<u32>((u32)ctx->r29 + 16))));   // (native override: the original is game::orig::request_text_item)
}

extern "C" __attribute__((noinline)) void func_800DEDE0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hooks_update_hud();   // (native override: the original is game::orig::update_hud_panels)
    lift_run_hook(rdram, ctx, lift_hook_800DEDE0_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_800E299C(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_800E299C_entry);   // (the mods' hook at its entry, before its frame is made)
    native::hooks_pack_record(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::pack_costume_for_save)
    lift_run_hook(rdram, ctx, lift_hook_800E299C_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_800E2AC0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_800E2AC0_entry);   // (the mods' hook at its entry, before its frame is made)
    native::hooks_pack_moves(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::copy_moveset_to_save)
    lift_run_hook(rdram, ctx, lift_hook_800E2AC0_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_800E2B44(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_800E2B44_entry);   // (the mods' hook at its entry, before its frame is made)
    native::hooks_load_rules_preset(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::load_rules_preset)
    lift_run_hook(rdram, ctx, lift_hook_800E2B44_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_800E8A14(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_800E8A14_entry);   // (the mods' hook at its entry, before its frame is made)
    ctx->r2 = lift_ret<s32>(native::hooks_page_wait(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::show_message_and_read_answer)
}

extern "C" __attribute__((noinline)) void func_800EBF70(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_800EBF70_entry);   // (the mods' hook at its entry, before its frame is made)
    ctx->r2 = lift_ret<u32>(native::hooks_story_rival(/*ctx*/ lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::pick_belt_challenger)
}

extern "C" __attribute__((noinline)) void func_800EC268(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_800EC268_entry);   // (the mods' hook at its entry, before its frame is made)
    ctx->r2 = lift_ret<u32>(native::hooks_story_pick(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::pick_free_story_superstar)
}

extern "C" __attribute__((noinline)) void func_800EC554(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_800EC554_entry);   // (the mods' hook at its entry, before its frame is made)
    native::hooks_story_part(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::cast_story_part)
}

extern "C" __attribute__((noinline)) void func_800EF478(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hooks_demo_setup(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::set_up_demo_match)
    lift_run_hook(rdram, ctx, lift_hook_800EF478_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_80106AB0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_80106AB0_entry);   // (the mods' hook at its entry, before its frame is made)
    ctx->r2 = lift_ret<s32>(native::hooks_intro_frame());   // (native override: the original is game::orig::run_scene_overlay_frame)
}

extern "C" __attribute__((noinline)) void func_801079B4(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_801079B4_entry);   // (the mods' hook at its entry, before its frame is made)
    native::hooks_update_menu_row(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<P<void>>(ctx->r6), __builtin_bit_cast(f32, (u32)ctx->r7), lift_arg<P<void>>((u32)*P<u32>((u32)ctx->r29 + 16)));   // (native override: the original is game::orig::update_menu_row)
    lift_run_hook(rdram, ctx, lift_hook_801079B4_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_8010CE74(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_8010CE74_entry);   // (the mods' hook at its entry, before its frame is made)
    ctx->r2 = lift_ret<s32>(native::hooks_pages_skip(lift_arg<P<void>>(ctx->r4), lift_arg<s32>(ctx->r5)));   // (native override: the original is game::orig::menu_start_skip_ahead)
}

extern "C" __attribute__((noinline)) void func_8010DD38(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_8010DD38_entry);   // (the mods' hook at its entry, before its frame is made)
    native::hooks_scene_request(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::build_pending_scene_stage)
}

extern "C" __attribute__((noinline)) void func_8010F0A8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_8010F0A8_entry);   // (the mods' hook at its entry, before its frame is made)
    ctx->r2 = lift_ret<s32>(native::hooks_menu_action(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5), lift_arg<s32>(ctx->r6)));   // (native override: the original is game::orig::run_menu_action)
    lift_run_hook(rdram, ctx, lift_hook_8010F0A8_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_80113E30(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hooks_match_memory_setup(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::set_up_match_memory)
    lift_run_hook(rdram, ctx, lift_hook_80113E30_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_80117714(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_80117714_entry);   // (the mods' hook at its entry, before its frame is made)
    native::hooks_sprite_draw(lift_arg<P<P<void>>>(ctx->r4), lift_arg<P<void>>(ctx->r5), lift_arg<s32>(ctx->r6), lift_arg<s32>(ctx->r7));   // (native override: the original is game::orig::draw_text_request)
}

extern "C" __attribute__((noinline)) void func_80117A84(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_80117A84_entry);   // (the mods' hook at its entry, before its frame is made)
    native::hooks_menu_sprites(lift_arg<s32>(ctx->r4), lift_arg<s32>(ctx->r5));   // (native override: the original is game::orig::draw_menu_text_queue)
}

extern "C" __attribute__((noinline)) void func_8011D400(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_8011D400_entry);   // (the mods' hook at its entry, before its frame is made)
    native::hooks_rumble_frame();   // (native override: the original is game::orig::start_run_ins_and_rumble_entrances)
}

extern "C" __attribute__((noinline)) void func_8011E488(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_8011E488_entry);   // (the mods' hook at its entry, before its frame is made)
    native::hooks_menu_video(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::show_menu_video_preview)
}

extern "C" __attribute__((noinline)) void func_8012E934(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_8012E934_entry);   // (the mods' hook at its entry, before its frame is made)
    ctx->r2 = lift_ret<s32>(native::hooks_number_setup());   // (native override: the original is game::orig::set_up_number_page)
    lift_run_hook(rdram, ctx, lift_hook_8012E934_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_8012E9F0(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    ctx->r2 = lift_ret<s32>(native::hooks_number_confirm());   // (native override: the original is game::orig::confirm_number_page)
    lift_run_hook(rdram, ctx, lift_hook_8012E9F0_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_80134140(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hooks_rules_apply(lift_arg<s32>(ctx->r4));   // (native override: the original is game::orig::apply_match_type_rules)
    lift_run_hook(rdram, ctx, lift_hook_80134140_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_80136784(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    lift_run_hook(rdram, ctx, lift_hook_80136784_entry);   // (the mods' hook at its entry, before its frame is made)
    ctx->r2 = lift_ret<s32>(native::hooks_match_finalize(lift_arg<s32>(ctx->r4)));   // (native override: the original is game::orig::set_up_match_from_picks)
    lift_run_hook(rdram, ctx, lift_hook_80136784_return);   // (the mods' hook at its return: its frame released, its result set)
}

extern "C" __attribute__((noinline)) void func_80136CC8(uint8_t* rdram, recomp_context* ctx) {
    lift_rdram = rdram;
    native::hooks_build_match_records();   // (native override: the original is game::orig::build_match_records)
    lift_run_hook(rdram, ctx, lift_hook_80136CC8_return);   // (the mods' hook at its return: its frame released, its result set)
}
